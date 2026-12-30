// QTMUX-253, am ECHTEN Main.qml: Verbindungen, Geheimnisse und andere selbst angelegte Dinge gehen nie still verloren. Zurücksetzen
// fragt, wenn es so etwas löscht; ein vergebener Name ersetzt nichts; scheitert das Schreiben des Tresors, steht es da, und gezeigt
// wird, was gespeichert ist. Der Tresor liegt im Testordner von Qt unter einem Namen, der nur diesem Lauf gehört.
#include "DialogSettled.h"
#include "RoleSetup.h"
#include "SceneStill.h"
#include "Theme.h"
#include "UiTestEnv.h"
#include "UnseenMain.h"

#include <QDir>
#include <QFile>
#include <QQmlExpression>
#include <QStandardPaths>
#include <QtQml/QQmlExtensionPlugin>

Q_IMPORT_QML_PLUGIN(QTmuxPlugin)

using namespace qtmux;

namespace {
QQuickItem *itemNamed(QQuickItem *root, const QString &name)
{
    if (!root) return nullptr;
    if (root->objectName() == name && root->isVisible()) return root;
    for (QQuickItem *c : root->childItems())
        if (QQuickItem *hit = itemNamed(c, name)) return hit;
    return nullptr;
}
QQuickItem *itemWithText(QQuickItem *root, const QString &text)
{
    if (!root) return nullptr;
    if (root->property("text").toString() == text) return root;
    for (QQuickItem *c : root->childItems())
        if (QQuickItem *hit = itemWithText(c, text)) return hit;
    return nullptr;
}
QStringList shownTexts(QQuickItem *root)
{
    QStringList out;
    if (!root || !root->isVisible()) return out;
    if (const QVariant t = root->property("text"); t.isValid() && !t.toString().isEmpty()) out << t.toString();
    for (QQuickItem *c : root->childItems()) out << shownTexts(c);
    return out;
}
/// Wo SecretsVault seine Datei ablegt (dort nicht öffentlich).
QString vaultFile() { return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/vault.json"); }
SecretsVault *vault() { return SecretsVault::instance(); }
ConnectionProfileRegistry *profiles() { return ConnectionProfileRegistry::instance(); }
const QString kMaster = QStringLiteral("nur-fuer-den-test");
}  // namespace

class TestSilentLoss : public QObject {
    Q_OBJECT
    UnseenMain m_main;
    QQuickWindow *m_prefs = nullptr;

    QVariant js(const QString &code) const
    {
        QQmlExpression e(qmlContext(m_main.win), m_main.win, code);
        const QVariant v = e.evaluate();
        if (e.hasError()) qWarning().noquote() << code << e.error().toString();
        return v;
    }
    void start(const QString &lang = QStringLiteral("de"))
    {
        m_main.stop();
        m_main.start(lang);
        if (QTest::currentTestFailed()) return;
        m_prefs = qobject_cast<QQuickWindow *>(m_main.named("prefs"));
        QVERIFY(m_prefs);
        m_main.win->resize(1000, 700);
        m_main.win->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_main.win));
    }
    void openPrefs(const QString &page)
    {
        QVERIFY(QMetaObject::invokeMethod(m_prefs, "open", Q_ARG(QVariant, page), Q_ARG(QVariant, QString())));
        QVERIFY(QTest::qWaitForWindowExposed(m_prefs) && sceneStill(m_prefs));
    }
    static void click(QQuickItem *i)
    {
        QVERIFY(i && i->isEnabled());
        const QPoint at = i->mapToScene(QPointF(i->width() / 2, i->height() / 2)).toPoint();
        QVERIFY(QRect(QPoint(), i->window()->size()).contains(at));
        QTest::mouseClick(i->window(), Qt::LeftButton, {}, at);
    }
    void shot(QQuickWindow *w, const QString &name)
    {
        const QString d = qEnvironmentVariable("QTMUX_FIX_SHOT_DIR");
        if (d.isEmpty()) return;
        Theme *t = qmlEngine(m_main.win)->singletonInstance<Theme *>("QTmux", "Theme");
        for (const Theme::Mode m : {Theme::Light, Theme::Dark}) {
            t->setMode(m);
            QVERIFY(sceneStill(w) && w->grabWindow().save(d + u'/' + name + (m == Theme::Light ? u"-hell.png" : u"-dunkel.png")));
        }
    }

    // --- Zurücksetzen ---
    QObject *question() const { return m_prefs->property("resetAskDialog").value<QObject *>(); }
    bool asking() const { return question() && question()->property("opened").toBool(); }
    QString questionText() const { return shownTexts(question()->property("contentItem").value<QQuickItem *>()).join(u'\n'); }
    QQuickItem *button(const char *name) const { return itemNamed(question()->property("contentItem").value<QQuickItem *>(), QString::fromLatin1(name)); }
    void resetPage() { QVERIFY(QMetaObject::invokeMethod(m_prefs, "resetPage")); }
    static QStringList names()
    {
        QStringList out;
        for (const ConnectionProfile &p : profiles()->profiles()) out << p.name + u'@' + p.host;
        return out;
    }
    static void profile(const QString &name, const QString &host) { profiles()->saveProfile({{"name", name}, {"type", 1}, {"host", host}}); }
    static constexpr const char *kPages[] = {"verbindungen", "erscheinungsbild", "hotkeys", "rollensatz"};
    /// Etwas Selbstangelegtes für diese Seite.
    void own(const QString &page)
    {
        if (page == u"verbindungen") {
            profile(QStringLiteral("eins"), QStringLiteral("a.example.org"));
            profile(QStringLiteral("zwei"), QStringLiteral("b.example.org"));
        } else if (page == u"erscheinungsbild") {
            QTemporaryDir d;
            QFile f(d.filePath(QStringLiteral("Eigenes.conf")));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("background = 101010\nforeground = e0e0e0\npalette = 0=#111111\npalette = 1=#ff0000\n");
            f.close();
            QVERIFY(!ColorSchemeRegistry::instance()->importFile(f.fileName()).isEmpty());
        } else if (page == u"hotkeys") {
            HotkeyRegistry::instance()->setBinding(QStringLiteral("actFind"), QStringLiteral("Ctrl+Alt+F9"));
        } else {
            auto *setup = m_main.win->findChild<RoleSetup *>();
            QVERIFY(setup);
            QCOMPARE(setup->setRoleSetTemplate(setup->roleSetTemplate()), QString());
        }
    }
    static bool stillThere(const QString &page)
    {
        if (page == u"verbindungen") return names().size() == 2;
        if (page == u"erscheinungsbild") return !QSettings().value(QStringLiteral("colorSchemes/imported")).toStringList().isEmpty();
        if (page == u"hotkeys") return HotkeyRegistry::instance()->isCustom(QStringLiteral("actFind"));
        return QSettings().contains(QStringLiteral("roles/roleSetTemplate"));
    }

    // --- Tresor ---
    /// Hält das Schreiben auf, für jeden Benutzer: Wo die Datei liegt, liegt so lange ein Ordner.
    static void block() { QVERIFY(QFile::rename(vaultFile(), vaultFile() + QStringLiteral(".weg")) && QDir().mkdir(vaultFile())); }
    static void unblock() { QVERIFY(QDir().rmdir(vaultFile()) && QFile::rename(vaultFile() + QStringLiteral(".weg"), vaultFile())); }
    static QVariantMap shown()
    {
        QVariantMap out;
        for (const QString &n : vault()->secretNames()) out.insert(n, vault()->secret(n));
        return out;
    }
    static QVariantMap stored()
    {
        vault()->lock();
        return vault()->unlock(kMaster) ? shown() : QVariantMap{{QStringLiteral("nicht zu öffnen"), 1}};
    }
    QString texts(const char *dialog) const { return shownTexts(js(QString::fromLatin1(dialog) + QStringLiteral(".contentItem")).value<QQuickItem *>()).join(u'\n'); }
    bool open(const char *dialog) const { return js(QString::fromLatin1(dialog) + QStringLiteral(".visible")).toBool(); }
    bool canSave(const char *dialog) const { return js(QString::fromLatin1(dialog) + QStringLiteral(".standardButton(Dialog.Ok).enabled")).toBool(); }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        m_main.prepare(QStringLiteral("QTmux-Test-silentloss-%1").arg(QCoreApplication::applicationPid()));
        QVERIFY(vaultFile().contains(QCoreApplication::applicationName()));
        QVERIFY(!vault()->exists() && vault()->create(kMaster));
    }
    void cleanupTestCase()
    {
        m_main.stop();
        QDir(QFileInfo(vaultFile()).absolutePath()).removeRecursively();   // trägt den Namen dieses Laufs
    }
    void cleanup()
    {
        m_main.stop();
        SettingsIo io;
        for (const char *p : kPages) io.resetCategory(QString::fromLatin1(p));
        if (QFileInfo(vaultFile()).isDir()) unblock();
        QVERIFY(vault()->isUnlocked() || vault()->unlock(kMaster));
        for (const QString &n : vault()->secretNames()) QVERIFY(vault()->removeSecret(n));
    }

    // --- 1 --------------------------------------------------------------------------------------
    void resetAsksFirst_data()
    {
        QTest::addColumn<QString>("page");
        QTest::addColumn<bool>("all");
        for (const char *p : kPages) {
            QTest::addRow("%s, diese Seite", p) << QString::fromLatin1(p) << false;
            QTest::addRow("%s, alles", p) << QString::fromLatin1(p) << true;
        }
    }
    void resetAsksFirst()
    {
        QFETCH(QString, page);
        QFETCH(bool, all);
        start();
        if (QTest::currentTestFailed()) return;
        own(page);
        if (QTest::currentTestFailed()) return;
        openPrefs(all ? QStringLiteral("allgemein") : page);
        const auto ask = [&] {
            if (all) QVERIFY(QMetaObject::invokeMethod(m_prefs, "askResetAll"));
            else resetPage();
        };
        ask();
        QVERIFY(stillThere(page));
        QTRY_VERIFY(asking());
        const QHash<QString, QString> says{{"verbindungen", "Verbindungsprofile: 2"}, {"erscheinungsbild", "Eingelesene Farbschemata: 1"},
                                           {"hotkeys", "Eigene Tastenkürzel: 1"}, {"rollensatz", "Vorlage des Rollensatzes"}};
        for (auto it = says.cbegin(); it != says.cend(); ++it) QCOMPARE(questionText().contains(it.value()), it.key() == page);
        QVERIFY(!button("resetAskConfirm")->isEnabled());   // der zweite Klick eines Doppelklicks
        QVERIFY(question()->property("settling").toBool() && QMetaObject::invokeMethod(question(), "confirm"));
        QVERIFY(asking() && stillThere(page));
        NEEDS_ACTIVE_WINDOW(m_prefs);
        QVERIFY(dialogsSettled(question()) && button("resetAskCancel")->hasActiveFocus());
        QTest::keyClick(m_prefs, Qt::Key_Return);
        QTRY_VERIFY(!asking());
        QVERIFY(stillThere(page));
        ask();
        QTRY_VERIFY(asking());
        QVERIFY(dialogsSettled(question()) && sceneStill(m_prefs));
        button("resetAskConfirm")->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(m_prefs, Qt::Key_Enter);            // auch dort bricht Enter ab
        QTRY_VERIFY(!asking());
        QVERIFY(stillThere(page));
        ask();
        QTRY_VERIFY(asking());
        QVERIFY(dialogsSettled(question()) && sceneStill(m_prefs));
        click(button("resetAskConfirm"));
        QTRY_VERIFY(!asking());
        QVERIFY(!stillThere(page));
    }
    /// Die Knöpfe auf den Seiten selbst löschen dasselbe.
    void theButtonsOnThePagesAsk_data()
    {
        QTest::addColumn<QString>("page");
        QTest::addColumn<QString>("name");
        QTest::newRow("Kürzel") << "hotkeys" << "resetAllKeys";
        QTest::newRow("Rollensatz") << "rollensatz" << "templateReset";
    }
    void theButtonsOnThePagesAsk()
    {
        QFETCH(QString, page);
        QFETCH(QString, name);
        start();
        if (QTest::currentTestFailed()) return;
        own(page);
        openPrefs(page);
        QQuickItem *b = itemNamed(m_prefs->contentItem(), name);
        QVERIFY(b && QMetaObject::invokeMethod(b, "clicked"));
        QVERIFY(stillThere(page));
        QTRY_VERIFY(asking());
        QVERIFY(dialogsSettled(question()) && sceneStill(m_prefs));
        click(button("resetAskConfirm"));
        QTRY_VERIFY(!asking());
        QVERIFY(!stillThere(page));
    }
    void switchesAloneDoNotAsk()
    {
        start();
        if (QTest::currentTestFailed()) return;
        m_main.win->setProperty("copyOnSelect", true);
        m_main.settingsIo()->writeValues({{QStringLiteral("window/copyOnSelect"), true}, {QStringLiteral("colorSchemes/dark"), QStringLiteral("QTmux Hell")}});
        openPrefs(QStringLiteral("eingabe"));
        resetPage();
        QVERIFY(!asking());
        QCOMPARE(m_main.win->property("copyOnSelect").toBool(), false);
        openPrefs(QStringLiteral("erscheinungsbild"));
        resetPage();
        QVERIFY(!asking());
        QCOMPARE(ColorSchemeRegistry::instance()->darkScheme(), QStringLiteral("QTmux Dunkel"));
    }
    /// Gelöscht wird nur, was die Frage genannt hat.
    void theCountChangesMeanwhile_data()
    {
        QTest::addColumn<QString>("page");
        QTest::addColumn<bool>("all");
        for (const char *p : kPages) {
            QTest::addRow("%s, diese Seite", p) << QString::fromLatin1(p) << false;
            QTest::addRow("%s, alles", p) << QString::fromLatin1(p) << true;
        }
    }
    void theCountChangesMeanwhile()
    {
        QFETCH(QString, page);
        start();
        if (QTest::currentTestFailed()) return;
        QFETCH(bool, all);
        own(page);
        openPrefs(page);
        if (all) QVERIFY(QMetaObject::invokeMethod(m_prefs, "askResetAll"));
        else resetPage();
        QTRY_VERIFY(asking());
        if (page == u"verbindungen") profile(QStringLiteral("zwei"), QStringLiteral("anders.example.org"));
        else own(page);
        if (page == u"hotkeys") HotkeyRegistry::instance()->setBinding(QStringLiteral("actFind"), QStringLiteral("Ctrl+Alt+F8"));
        QTRY_VERIFY(!asking());
        QTRY_VERIFY(!question()->property("settling").toBool());   // sonst hielte schon die Sperrzeit den Klick auf
        QVERIFY(QMetaObject::invokeMethod(question(), "confirm"));
        QVERIFY(stillThere(page));
    }

    /// Eine Datei mit weniger Profilen oder Farbschemata: Die Vorschau nennt, was dadurch verschwindet.
    void anImportNamesWhatItDrops()
    {
        start();
        if (QTest::currentTestFailed()) return;
        QTemporaryDir d;
        const QUrl none = QUrl::fromLocalFile(d.filePath(QStringLiteral("leer.json")));
        const QUrl one = QUrl::fromLocalFile(d.filePath(QStringLiteral("eins.json")));
        const QUrl full = QUrl::fromLocalFile(d.filePath(QStringLiteral("alles.json")));
        SettingsIo *io = m_main.settingsIo();
        own(QStringLiteral("erscheinungsbild"));
        io->resetCategory(QStringLiteral("erscheinungsbild"));
        ColorSchemeRegistry::instance()->setDarkScheme(QStringLiteral("QTmux Hell"));   // schreibt die leere Liste
        profile(QStringLiteral("eins"), QStringLiteral("c.example.org"));
        QVERIFY(io->exportToFile(one));
        profiles()->removeProfile(QStringLiteral("eins"));
        QVERIFY(io->exportToFile(none));
        own(QStringLiteral("verbindungen"));
        own(QStringLiteral("erscheinungsbild"));
        QVERIFY(io->exportToFile(full));
        const QString scheme = ColorSchemeRegistry::instance()->names().last();
        const auto lost = [&](const QUrl &u) { QStringList l; QMetaObject::invokeMethod(io, "importLosses", Q_RETURN_ARG(QStringList, l), Q_ARG(QUrl, u)); return l; };
        QCOMPARE(lost(none), (QStringList{"eins", "zwei", scheme}));
        QCOMPARE(lost(one), (QStringList{"zwei", scheme}));
        QCOMPARE(lost(full), QStringList());
        openPrefs(QStringLiteral("allgemein"));
        QVERIFY(QMetaObject::invokeMethod(m_prefs, "previewImport", Q_ARG(QVariant, QVariant::fromValue(one))));
        QObject *dialog = m_prefs->property("importPreviewDialog").value<QObject *>();
        QTRY_VERIFY(dialog && dialog->property("opened").toBool());
        const QString text = shownTexts(dialog->property("contentItem").value<QQuickItem *>()).join(u'\n');
        QVERIFY2(text.contains(QStringLiteral("zwei, ") + scheme), qPrintable(text));
        shot(m_prefs, QStringLiteral("import-verlust-de"));
        QCOMPARE(names().size(), 2);
        QVERIFY(QMetaObject::invokeMethod(dialog, "accept"));
        QCOMPARE(names(), QStringList{"eins@c.example.org"});
    }

    // --- 2 --------------------------------------------------------------------------------------
    void aTakenProfileName_data()
    {
        QTest::addColumn<QString>("from");      // leer: neues Profil
        QTest::addColumn<QString>("to");
        QTest::addColumn<QStringList>("after"); // leer: Speichern gesperrt
        QTest::newRow("neu, vergeben") << "" << "eins" << QStringList();
        QTest::newRow("neu, vergeben mit Leerzeichen") << "" << "  eins " << QStringList();
        QTest::newRow("neu, andere Schreibung") << "" << "Eins" << QStringList{"eins@a.example.org", "zwei@b.example.org", "Eins@neu.example.org"};
        QTest::newRow("umbenannt, vergeben") << "zwei" << "eins" << QStringList();
        QTest::newRow("umbenannt, vergeben mit Leerzeichen") << "zwei" << " eins" << QStringList();
        QTest::newRow("umbenannt, frei") << "eins" << "drei" << QStringList{"drei@neu.example.org", "zwei@b.example.org"};
        QTest::newRow("eigener Name") << "eins" << "eins" << QStringList{"eins@neu.example.org", "zwei@b.example.org"};
        QTest::newRow("eigener Name, andere Schreibung") << "eins" << "EINS" << QStringList{"EINS@neu.example.org", "zwei@b.example.org"};
        QTest::newRow("ohne Namen") << "" << "  " << QStringList();
    }
    void aTakenProfileName()
    {
        QFETCH(QString, from);
        QFETCH(QString, to);
        QFETCH(QStringList, after);
        start();
        if (QTest::currentTestFailed()) return;
        own(QStringLiteral("verbindungen"));
        const QStringList before = names();
        js(from.isEmpty() ? QStringLiteral("profileEditDialog.openNew()") : QStringLiteral("profileEditDialog.openEdit(Profiles.profile('%1'))").arg(from));
        QTRY_VERIFY(open("profileEditDialog"));
        js(QStringLiteral("pType.currentIndex = 1; pName.text = '%1'; pHost.text = 'neu.example.org'").arg(to));
        QCOMPARE(canSave("profileEditDialog"), !after.isEmpty());
        QCOMPARE(texts("profileEditDialog").contains(QStringLiteral("gibt es schon")), after.isEmpty() && !to.trimmed().isEmpty());
        QSignalSpy changed(profiles(), &ConnectionProfileRegistry::changed);
        if (after.isEmpty()) {
            // Auch Enter speichert nicht, und das Getippte bleibt stehen.
            NEEDS_ACTIVE_WINDOW(m_main.win);
            QTRY_VERIFY(js(QStringLiteral("profileEditDialog.opened")).toBool());
            js(QStringLiteral("pName.forceActiveFocus()"));
            QSignalSpy accepted(js(QStringLiteral("profileEditDialog")).value<QObject *>(), SIGNAL(accepted()));
            QVERIFY(accepted.isValid());
            QTest::keyClick(m_main.win, Qt::Key_Return);
            QCOMPARE(accepted.size(), 0);
            QVERIFY(open("profileEditDialog"));
            js(QStringLiteral("profileEditDialog.accept()"));   // ein Klick, der schon unterwegs war
            QCOMPARE(names(), before);
            QTRY_VERIFY(open("profileEditDialog"));
            QCOMPARE(js(QStringLiteral("pHost.text")).toString(), QStringLiteral("neu.example.org"));
            js(QStringLiteral("profileEditDialog.reject()"));
            QCOMPARE(names(), before);
            QCOMPARE(changed.size(), 0);
            return;
        }
        js(QStringLiteral("profileEditDialog.accept()"));
        QCOMPARE(names(), after);
        QCOMPARE(changed.size(), 1);
        profiles()->reload();
        QCOMPARE(names(), after);
    }
    void theNameIsTakenWhileTyping()
    {
        start();
        if (QTest::currentTestFailed()) return;
        js(QStringLiteral("profileEditDialog.openNew(); pName.text = 'eins'"));
        QTRY_VERIFY(canSave("profileEditDialog"));
        own(QStringLiteral("verbindungen"));
        QVERIFY(!canSave("profileEditDialog"));
        js(QStringLiteral("profileEditDialog.reject(); secretEditDialog.openNew(); sName.text = 'ssh/x'"));
        QTRY_VERIFY(canSave("secretEditDialog"));
        QVERIFY(vault()->setSecret(QStringLiteral("ssh/x"), QStringLiteral("alt")));
        QVERIFY(!canSave("secretEditDialog"));
    }
    void aTakenSecretName()
    {
        start();
        if (QTest::currentTestFailed()) return;
        QVERIFY(vault()->setSecret(QStringLiteral("ssh/x"), QStringLiteral("alt")));
        for (const char *n : {"ssh/x", "  ssh/x ", ""}) {
            js(QStringLiteral("secretEditDialog.openNew(); sName.text = '%1'; sValue.text = 'neu'").arg(QString::fromLatin1(n)));
            QTRY_VERIFY(open("secretEditDialog"));
            QCOMPARE(canSave("secretEditDialog"), false);
            QCOMPARE(texts("secretEditDialog").contains(QStringLiteral("gibt es schon")), *n != 0);
            js(QStringLiteral("sName.accepted(); sValue.accepted(); secretEditDialog.accept()"));
            QCOMPARE(shown(), (QVariantMap{{"ssh/x", "alt"}}));
            QTRY_VERIFY(open("secretEditDialog"));
            js(QStringLiteral("secretEditDialog.reject()"));
        }
        js(QStringLiteral("secretEditDialog.openNew(); sName.text = 'SSH/x'; sValue.text = 'neu'; secretEditDialog.accept()"));
        QCOMPARE(stored(), (QVariantMap{{"ssh/x", "alt"}, {"SSH/x", "neu"}}));
        js(QStringLiteral("secretEditDialog.openEdit('ssh/x'); sValue.text = 'geändert'"));
        QVERIFY(canSave("secretEditDialog"));
        js(QStringLiteral("secretEditDialog.accept()"));
        QCOMPARE(stored(), (QVariantMap{{"ssh/x", "geändert"}, {"SSH/x", "neu"}}));
    }

    // --- 3 --------------------------------------------------------------------------------------
    void theVaultCannotBeWritten_data()
    {
        QTest::addColumn<QString>("what");
        for (const char *w : {"neu", "geändert", "gelöscht", "Master-Passwort"}) QTest::newRow(w) << QString::fromUtf8(w);
    }
    void theVaultCannotBeWritten()
    {
        QFETCH(QString, what);
        start();
        if (QTest::currentTestFailed()) return;
        QVERIFY(vault()->setSecret(QStringLiteral("ssh/x"), QStringLiteral("alt")));
        const QVariantMap before = shown();
        const QString says = QStringLiteral("ließ sich nicht speichern");
        openPrefs(QStringLiteral("vault"));
        block();
        if (QTest::currentTestFailed()) return;
        if (what == u"gelöscht") {
            QObject *ask = m_prefs->property("deleteEntryDialog").value<QObject *>();
            QVERIFY(QMetaObject::invokeMethod(ask, "askSecret", Q_ARG(QVariant, QStringLiteral("ssh/x"))));
            QTRY_VERIFY(ask->property("opened").toBool());
            QVERIFY(dialogsSettled(ask) && QMetaObject::invokeMethod(ask, "confirm"));
            QVERIFY(ask->property("visible").toBool());
            QVERIFY(shownTexts(ask->property("contentItem").value<QQuickItem *>()).join(u' ').contains(says));
            shot(m_prefs, QStringLiteral("vault-loeschen-scheitert-de"));
            QCOMPARE(shown(), before);
            unblock();
            QVERIFY(dialogsSettled(ask) && QMetaObject::invokeMethod(ask, "confirm"));   // ein zweiter Versuch gelingt
            QTRY_VERIFY(!ask->property("visible").toBool());
            QCOMPARE(stored(), QVariantMap());
            return;
        } else if (what == u"Master-Passwort") {
            js(QStringLiteral("vaultChangePwDialog.open()"));
            js(QStringLiteral("cpOld.text = '%1'; cpNew.text = 'anderes'; cpConfirm.text = 'anderes'").arg(kMaster));
            QQuickItem *b = itemWithText(js(QStringLiteral("vaultChangePwDialog.contentItem")).value<QQuickItem *>(), QStringLiteral("Ändern"));
            QVERIFY(b && QMetaObject::invokeMethod(b, "clicked"));
            QVERIFY(open("vaultChangePwDialog") && texts("vaultChangePwDialog").contains(says));
        } else {
            js(what == u"neu" ? QStringLiteral("secretEditDialog.openNew(); sName.text = 'ssh/y'") : QStringLiteral("secretEditDialog.openEdit('ssh/x')"));
            js(QStringLiteral("sValue.text = 'neu'; secretEditDialog.accept()"));
            QTRY_VERIFY(open("secretEditDialog"));   // das Getippte ist nicht verloren
            QCOMPARE(js(QStringLiteral("sValue.text")).toString(), QStringLiteral("neu"));
            QVERIFY(texts("secretEditDialog").contains(says));
            if (what == u"neu") shot(m_main.win, QStringLiteral("vault-speichern-scheitert-de"));
        }
        QCOMPARE(shown(), before);
        unblock();
        if (what == u"Master-Passwort") {
            // Auch die Schlüssel sind wieder die alten. Erst speichern, dann lesen: `stored` holt sie neu aus dem Passwort.
            QVERIFY(vault()->setSecret(QStringLiteral("ssh/z"), QStringLiteral("danach")));
            QCOMPARE(stored(), (QVariantMap{{"ssh/x", "alt"}, {"ssh/z", "danach"}}));
            return;
        }
        QCOMPARE(stored(), before);
        if (what != u"neu") return;
        js(QStringLiteral("secretEditDialog.accept()"));   // jetzt geht es, ohne neu zu tippen
        QVERIFY(!open("secretEditDialog"));
        QCOMPARE(stored(), (QVariantMap{{"ssh/x", "alt"}, {"ssh/y", "neu"}}));
    }
    void theVaultIsLockedMeanwhile()
    {
        start();
        if (QTest::currentTestFailed()) return;
        js(QStringLiteral("secretEditDialog.openNew(); sName.text = 'ssh/y'; sValue.text = 'neu'"));
        vault()->lock();
        js(QStringLiteral("secretEditDialog.accept()"));
        QTRY_VERIFY(open("secretEditDialog"));
        QVERIFY(texts("secretEditDialog").contains(QStringLiteral("gesperrt")));
        QVERIFY(vault()->unlock(kMaster));
    }

    // --- Bilder ---------------------------------------------------------------------------------
    void pictures_data()
    {
        QTest::addColumn<QString>("lang");
        QTest::newRow("de") << "de";
        QTest::newRow("en") << "en";
    }
    void pictures()
    {
        QFETCH(QString, lang);
        start(lang);
        if (QTest::currentTestFailed()) return;
        for (const char *p : kPages) own(QString::fromLatin1(p));
        for (const bool all : {false, true}) {
            openPrefs(all ? QStringLiteral("allgemein") : QStringLiteral("verbindungen"));
            QVERIFY(QMetaObject::invokeMethod(m_prefs, all ? "askResetAll" : "resetPage"));
            QTRY_VERIFY(asking());
            const QString text = questionText();
            QVERIFY2(text.contains(lang == u"de" ? QStringLiteral("Verbindungsprofile: 2") : QStringLiteral("Connection profiles: 2")), qPrintable(text));
            QVERIFY(dialogsSettled(question()));
            const QString name = QStringLiteral("zuruecksetzen-") + (all ? u"alles-" : u"seite-");
            shot(m_prefs, name + lang);
            const QSize was = m_prefs->size();
            m_prefs->resize(m_prefs->minimumSize());
            QVERIFY(sceneStill(m_prefs));
            shot(m_prefs, name + QStringLiteral("schmal-") + lang);
            m_prefs->resize(was);
            QVERIFY(QMetaObject::invokeMethod(question(), "close"));
            QTRY_VERIFY(!asking());
        }
        m_prefs->close();
        js(QStringLiteral("profileEditDialog.openEdit(Profiles.profile('zwei')); pName.text = 'eins'"));
        QTRY_VERIFY(open("profileEditDialog"));
        QVERIFY(texts("profileEditDialog").contains(lang == u"de" ? QStringLiteral("gibt es schon") : QStringLiteral("already exists")));
        shot(m_main.win, QStringLiteral("name-vergeben-") + lang);
        m_main.win->resize(m_main.win->minimumSize());
        QVERIFY(sceneStill(m_main.win));
        shot(m_main.win, QStringLiteral("name-vergeben-schmal-") + lang);
        js(QStringLiteral("profileEditDialog.reject()"));
    }
};

int main(int argc, char **argv)
{
    if (argc > 1 && qstrcmp(argv[1], "--test-shell") == 0) return testShell();
#ifdef Q_OS_WIN
    endChildrenWithThisProcess();
#endif
    QTEST_SET_MAIN_SOURCE_PATH
    qputenv("QTMUX_NO_GPU", "1");
    qputenv("QTMUX_REDUCE_MOTION", "1");
    QGuiApplication app(argc, argv);
    qtmux_test::applyWideFontIfAsked();
    TestSilentLoss t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_silentloss.moc"
