// QTMUX-252, am ECHTEN Main.qml: Quake-Taste im Dialog, Einfügen an alle, Löschen mit Rückfrage, „MCP-Server aktiv“ über einen
// Neustart und die Pfeiltasten der Seitenleiste der Einstellungen. Je Fall ein eigener Programmstart. Der Tresor liegt im
// Testordner von Qt unter einem Namen, der nur diesem Lauf gehört.
#include "DialogSettled.h"
#include "ITerminalBackend.h"
#include "McpServer.h"
#include "SceneStill.h"
#include "Session.h"
#include "Theme.h"
#include "UiTestEnv.h"
#include "UnseenMain.h"

#include <QClipboard>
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
class CaptureBackend final : public ITerminalBackend {
public:
    bool start(int, int) override { setState(BackendState::Running); return true; }
    void write(const QByteArray &d) override { captured += d; }
    void resize(int, int) override {}
    void terminate() override { setState(BackendState::Closed); }
    void feed(const QByteArray &d) { emit dataReceived(d); }
    QByteArray captured;
};
}  // namespace

class TestSettingsFixes : public QObject {
    Q_OBJECT
    UnseenMain m_main;
    SessionModel *m_sessions = nullptr;
    McpServer *m_mcp = nullptr;
    QQuickWindow *m_prefs = nullptr;
    QHash<int, CaptureBackend *> m_out;   // Sitzung → ihr Mitschnitt
    QSet<int> m_framed;                   // Sitzungen, deren Programm Modus 2004 eingeschaltet hat

    QVariant js(const QString &code) const
    {
        QQmlExpression e(qmlContext(m_main.win), m_main.win, code);
        const QVariant v = e.evaluate();
        if (e.hasError()) qWarning().noquote() << code << e.error().toString();
        return v;
    }
    void start(const QString &lang = QStringLiteral("de"), bool fresh = true)
    {
        m_main.stop();
        m_out.clear();
        m_framed.clear();
        if (fresh) {
            QSettings s;
            const QVariant shell = s.value(QStringLiteral("window/defaultShellProgram"));
            s.clear();
            s.setValue(QStringLiteral("window/defaultShellProgram"), shell);
            s.setValue(QStringLiteral("window/restoreSessionMode"), 0);
            s.setValue(QStringLiteral("window/confirmQuit"), false);
        }
        m_main.start(lang);
        if (QTest::currentTestFailed()) return;
        m_sessions = m_main.win->findChild<SessionModel *>();
        m_mcp = m_main.win->findChild<McpServer *>();
        m_prefs = qobject_cast<QQuickWindow *>(m_main.named("prefs"));
        QVERIFY(m_sessions && m_mcp && m_prefs);
        m_main.win->resize(1000, 700);
        m_main.win->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_main.win));
        QTRY_VERIFY(m_sessions->count() == 1 && js(QStringLiteral("activeTerminal !== null")).toBool());
    }
    void openPrefs(const char *page, const char *anchor = "")
    {
        QVERIFY(QMetaObject::invokeMethod(m_prefs, "open", Q_ARG(QVariant, QString::fromLatin1(page)), Q_ARG(QVariant, QString::fromLatin1(anchor))));
        QVERIFY(QTest::qWaitForWindowExposed(m_prefs) && sceneStill(m_prefs));
    }
    QQuickItem *inPrefs(const char *name) const { return itemNamed(m_prefs->contentItem(), QString::fromLatin1(name)); }
    static void click(QQuickItem *i)
    {
        QVERIFY(i);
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

    // --- E2 ---
    /// `n` Sitzungen mit Mitschnitt statt Programm; jede zweite kennt den Rahmen für Einfügungen (Modus 2004).
    void capture(int n)
    {
        while (m_sessions->count() < n) js(QStringLiteral("newSession(true)"));
        QTRY_COMPARE(m_sessions->count(), n);
        int i = 0;
        for (Session *s : m_sessions->sessions()) {
            auto *b = new CaptureBackend;
            s->attachBackend(b, Session::Type::Shell, 80, 24);
            s->start(80, 24);
            if (i++ % 2 == 0) { b->feed("\x1b[?2004h"); m_framed.insert(s->id()); }
            b->captured.clear();
            m_out.insert(s->id(), b);
        }
        QTRY_VERIFY(js(QStringLiteral("activeTerminal !== null")).toBool());
    }
    bool warned() const { return m_main.named("pasteWarnDialog")->property("visible").toBool(); }
    QString warning() const { return shownTexts(m_main.named("pasteWarnDialog")->property("contentItem").value<QQuickItem *>()).join(u' '); }
    void paste(const QString &text)
    {
        QGuiApplication::clipboard()->setText(text);
        js(QStringLiteral("activeTerminal.paste()"));
    }
    void answer(const char *how)
    {
        QVERIFY(QMetaObject::invokeMethod(m_main.named("pasteWarnDialog"), how));
        QTRY_VERIFY(!warned());
    }
    QByteArray expected(int sid, const QByteArray &text) const
    {
        return m_framed.contains(sid) ? "\x1b[200~" + text + "\x1b[201~" : text;
    }

    // --- E3 ---
    QObject *question() const { return m_prefs->property("deleteEntryDialog").value<QObject *>(); }
    bool asking() const { return question()->property("visible").toBool(); }
    QQuickItem *answerButton(const char *name) const { return itemNamed(question()->property("contentItem").value<QQuickItem *>(), QString::fromLatin1(name)); }
    static QStringList names()
    {
        QStringList out;
        for (const ConnectionProfile &p : ConnectionProfileRegistry::instance()->profiles()) out << p.name;
        return out;
    }
    static void profile(const QString &name, const QString &host)
    {
        ConnectionProfileRegistry::instance()->saveProfile({{"name", name}, {"type", 1}, {"host", host}});
    }
    void profilesWithQuestion()
    {
        profile(QStringLiteral("eins"), QStringLiteral("eins.example.org"));
        openPrefs("verbindungen");
        click(inPrefs("deleteProfile"));
        QTRY_VERIFY(asking() && question()->property("opened").toBool());
        QCOMPARE(names(), QStringList{QStringLiteral("eins")});   // der Klick allein löscht nichts
    }
    static void noProfiles() { for (const QString &n : names()) ConnectionProfileRegistry::instance()->removeProfile(n); }

    // --- E4 ---
    QVariant storedChoice() const { return QSettings().value(QStringLiteral("window/mcpEnabled")); }
    QString toast() const { return m_main.named("toast")->property("text").toString(); }
    QObject *bar(const char *type) const
    {
        for (QObject *o : m_main.win->findChildren<QObject *>())
            if (QByteArray(o->metaObject()->className()).startsWith(type)) return o;
        return nullptr;
    }
    void toggle(const QString &way)
    {
        if (way == u"Dialog") {
            openPrefs("agenten", "agenten.mcp");
            click(inPrefs("swMcp"));
        } else if (way == u"Menü") {
            js(QStringLiteral("actMcpToggle.trigger()"));
        } else if (way == u"Palette") {
            QVERIFY(js(QStringLiteral("(function(){ const c = paletteCommands().filter(c => c.title === 'MCP-Server umschalten'); if (c.length !== 1) return false; c[0].run(); return true })()")).toBool());
        } else {
            QObject *b = bar(way == u"Kopfleiste" ? "HeaderBar_QMLTYPE" : "StatusBar_QMLTYPE");
            QVERIFY(b && QMetaObject::invokeMethod(b, "mcpToggleRequested"));
        }
    }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        m_main.prepare(QStringLiteral("QTmux-Test-settingsfixes-%1").arg(QCoreApplication::applicationPid()));
        QVERIFY(vaultFile().contains(QCoreApplication::applicationName()));
        QVERIFY(!SecretsVault::instance()->exists());
    }
    void cleanupTestCase()
    {
        m_main.stop();
        QFile::remove(vaultFile());
        QDir().rmdir(QFileInfo(vaultFile()).absolutePath());
    }
    void cleanup() { noProfiles(); }

    // --- E1 -------------------------------------------------------------------------------------
    void thePageNamesTheKey_data()
    {
        QTest::addColumn<QString>("lang");
        QTest::addColumn<QString>("german");
        QTest::addColumn<QString>("us");
        QTest::addColumn<QString>("refused");
        QTest::newRow("de") << "de" << "Strg+^" << "Strg+`" << "ließ sich nicht anmelden";
        QTest::newRow("en") << "en" << "Ctrl+^" << "Ctrl+`" << "could not be registered";
    }
    void thePageNamesTheKey()
    {
#ifndef Q_OS_MACOS
        QSKIP("Den Quake-Modus gibt es nur unter macOS.");
#endif
        QFETCH(QString, lang);
        QFETCH(QString, german);
        QFETCH(QString, us);
        QFETCH(QString, refused);
        SilentHotkey *h = m_main.quake();
        h->setEnabled(false);
        h->accepts = true;
        h->board = SilentHotkey().board;
        h->refresh();
        start(lang);
        if (QTest::currentTestFailed()) return;
        openPrefs("allgemein");
        const auto says = [&](const QString &t) { return shownTexts(m_prefs->contentItem()).join(u'\n').contains(t); };
        QVERIFY(says(german) && !says(us) && !says(refused));
        click(inPrefs("cbQuake"));
        QCOMPARE(h->registered, QList<int>{0x0A});
        shot(m_prefs, QStringLiteral("quake-") + lang);
        h->board.keys = {{0x0A, QStringLiteral("§")}, {0x32, QStringLiteral("`")}};
        h->refresh();
        QCOMPARE(h->registered, QList<int>{0x32});
        QTRY_VERIFY(says(us) && !says(german));
        click(inPrefs("cbQuake"));
        h->accepts = false;
        click(inPrefs("cbQuake"));
        QTRY_VERIFY(says(refused) && says(us));
        shot(m_prefs, QStringLiteral("quake-abgelehnt-") + lang);
        click(inPrefs("cbQuake"));
        QTRY_VERIFY(!says(refused));
    }

    // --- E2 -------------------------------------------------------------------------------------
    void pasteToAll_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QByteArray>("arrives");
        QTest::addColumn<bool>("asks");
        QTest::newRow("eine Zeile") << "echo eins" << QByteArray("echo eins") << false;
        QTest::newRow("Umbruch nur am Ende") << "echo eins\n" << QByteArray("echo eins\r") << true;
        QTest::newRow("drei Zeilen") << "echo eins\necho zwei\r\necho drei" << QByteArray("echo eins\recho zwei\recho drei") << true;
        QTest::newRow("eingeschleustes Endzeichen") << "harmlos\x1b[201~\nrm -rf nichts" << QByteArray("harmlos\rrm -rf nichts") << true;
        QTest::newRow("verschachteltes Endzeichen") << "harmlos\x1b[20\x1b[201~1~\nrm -rf nichts" << QByteArray("harmlos\rrm -rf nichts") << true;
        QTest::newRow("Endzeichen in einer Zeile") << "harmlos\x1b[201~danach" << QByteArray("harmlosdanach") << false;
    }
    /// Einfügen an alle ist in jeder Sitzung dasselbe wie Einfügen in sie allein: Rückfrage, Rahmen, Endzeichen, Merker.
    void pasteToAll()
    {
        QFETCH(QString, text);
        QFETCH(QByteArray, arrives);
        QFETCH(bool, asks);
        start();
        if (QTest::currentTestFailed()) return;
        capture(3);
        // Jede für sich, als Maßstab.
        QHash<int, QByteArray> alone;
        QHash<int, bool> typing;
        for (Session *s : m_sessions->sessions()) {
            js(QStringLiteral("loadWindow(sessions.sessionAt(%1).windowId)").arg(m_sessions->rowForId(s->id())));
            QTRY_VERIFY(js(QStringLiteral("activeTerminal && activeTerminal.session && activeTerminal.session.sessionId === %1").arg(s->id())).toBool());
            paste(text);
            QCOMPARE(warned(), asks);
            if (asks) { QVERIFY(!warning().contains(QStringLiteral("Terminals"))); answer("accept"); }
            alone.insert(s->id(), m_out.value(s->id())->captured);
            typing.insert(s->id(), s->ownerTyping());
            s->writeFromUser("\r");   // Merker zurück
            QVERIFY(!s->ownerTyping());
        }
        for (Session *s : m_sessions->sessions()) {
            // Ohne Rahmen gibt es kein Endzeichen, aus dem etwas ausbrechen könnte; was dann ankommt, legt der Vergleich mit
            // „in sie allein“ fest.
            if (m_framed.contains(s->id()) || !text.contains(u'\x1b')) QCOMPARE(alone.value(s->id()), expected(s->id(), arrives));
            m_out.value(s->id())->captured.clear();
        }
        m_main.win->setProperty("broadcastInput", true);
        paste(text);
        QCOMPARE(warned(), asks);
        if (asks) {
            QVERIFY2(warning().contains(QStringLiteral("3 Terminals")), qPrintable(warning()));
            for (CaptureBackend *b : std::as_const(m_out)) QCOMPARE(b->captured, QByteArray());
            answer("accept");
        }
        for (Session *s : m_sessions->sessions()) {
            QCOMPARE(m_out.value(s->id())->captured, alone.value(s->id()));
            QCOMPARE(s->ownerTyping(), typing.value(s->id()));
        }
    }
    void pasteToAllCancelledOrUnasked()
    {
        start();
        if (QTest::currentTestFailed()) return;
        capture(2);
        m_main.win->setProperty("broadcastInput", true);
        paste(QStringLiteral("a\nb"));
        QVERIFY(warned());
        answer("reject");
        for (CaptureBackend *b : std::as_const(m_out)) QCOMPARE(b->captured, QByteArray());
        m_main.win->setProperty("pasteWarnMultiline", false);   // abgeschaltet heißt auch hier: keine Frage
        paste(QStringLiteral("a\nb"));
        QVERIFY(!warned());
        for (auto it = m_out.cbegin(); it != m_out.cend(); ++it) QCOMPARE(it.value()->captured, expected(it.key(), "a\rb"));
        for (CaptureBackend *b : std::as_const(m_out)) b->captured.clear();
        js(QStringLiteral("activeTerminal.forceActiveFocus()"));   // getippte Tasten bleiben, wie sie sind
        js(QStringLiteral("broadcastWrite('x')"));
        for (CaptureBackend *b : std::as_const(m_out)) QCOMPARE(b->captured, QByteArray("x"));
    }
    void whatChangesMeanwhile_data()
    {
        QTest::addColumn<bool>("all");
        QTest::addColumn<QString>("change");
        for (const bool all : {true, false})
            for (const char *c : {"opens", "closes", "switch", "pane"}) QTest::addRow("%s, %s", all ? "an alle" : "an eine", c) << all << QString::fromLatin1(c);
    }
    /// Während die Frage offen ist, kommt nie ein Terminal dazu, und es wird kein anderes daraus.
    void whatChangesMeanwhile()
    {
        QFETCH(bool, all);
        QFETCH(QString, change);
        start();
        if (QTest::currentTestFailed()) return;
        capture(2);
        const int mine = js(QStringLiteral("activeTerminal.session.sessionId")).toInt();
        m_main.win->setProperty("broadcastInput", all);
        paste(QStringLiteral("a\nb"));
        QVERIFY(warned());
        QCOMPARE(warning().contains(QStringLiteral("2 Terminals")), all);
        QSet<int> want = all ? QSet<int>(m_out.keyBegin(), m_out.keyEnd()) : QSet<int>{mine};
        if (change == u"opens") {
            js(QStringLiteral("newSession(false)"));
            QTRY_COMPARE(m_sessions->count(), 3);
            Session *s = m_sessions->sessions().last();
            auto *b = new CaptureBackend;
            s->attachBackend(b, Session::Type::Shell, 80, 24);
            s->start(80, 24);
            m_out.insert(s->id(), b);
        } else if (change == u"closes") {
            const auto keys = m_out.keys();
            const int other = keys.at(0) == mine ? keys.at(1) : keys.at(0);
            m_out.remove(other);
            m_sessions->closeSession(m_sessions->rowForId(other));
            want.remove(other);
        } else if (change == u"switch") {
            m_main.win->setProperty("broadcastInput", !all);
        } else {
            const auto keys = m_out.keys();   // das Pane zeigt inzwischen eine andere Sitzung
            js(QStringLiteral("loadWindow(sessions.sessionAt(%1).windowId)").arg(m_sessions->rowForId(keys.at(0) == mine ? keys.at(1) : keys.at(0))));
        }
        for (CaptureBackend *b : std::as_const(m_out)) b->captured.clear();
        answer("accept");
        for (auto it = m_out.cbegin(); it != m_out.cend(); ++it)
            QCOMPARE(it.value()->captured, want.contains(it.key()) ? expected(it.key(), "a\rb") : QByteArray());
    }
    void theWarningAsPicture_data()
    {
        QTest::addColumn<QString>("lang");
        QTest::newRow("de") << "de";
        QTest::newRow("en") << "en";
    }
    void theWarningAsPicture()
    {
        QFETCH(QString, lang);
        start(lang);
        if (QTest::currentTestFailed()) return;
        capture(3);
        m_main.win->setProperty("broadcastInput", true);
        paste(QStringLiteral("a\nb\nc"));
        QVERIFY(warned() && warning().contains(u'3'));
        shot(m_main.win, QStringLiteral("einfuegen-") + lang);
        m_main.win->resize(m_main.win->minimumSize());
        QVERIFY(sceneStill(m_main.win));
        shot(m_main.win, QStringLiteral("einfuegen-schmal-") + lang);
        answer("reject");
    }

    // --- E3 -------------------------------------------------------------------------------------
    void deletingAProfileAsks()
    {
        start();
        if (QTest::currentTestFailed()) return;
        profilesWithQuestion();
        if (QTest::currentTestFailed()) return;
        const QString text = shownTexts(question()->property("contentItem").value<QQuickItem *>()).join(u'\n');
        QVERIFY(text.contains(QStringLiteral("eins")) && !text.contains(QStringLiteral("example.org")));
        // Der zweite Klick eines Doppelklicks trifft nichts, Abbrechen und Enter löschen nichts.
        QVERIFY(!answerButton("deleteEntryConfirm")->isEnabled());
        click(answerButton("deleteEntryCancel"));
        QTRY_VERIFY(!asking());
        QCOMPARE(names(), QStringList{QStringLiteral("eins")});
        click(inPrefs("deleteProfile"));
        QTRY_VERIFY(asking());
        QVERIFY(dialogsSettled(question()) && sceneStill(m_prefs));
        click(answerButton("deleteEntryConfirm"));
        QTRY_VERIFY(!asking());
        QCOMPARE(names(), QStringList());
    }
    void enterDeletesNothing()
    {
        start();
        if (QTest::currentTestFailed()) return;
        profilesWithQuestion();
        if (QTest::currentTestFailed()) return;
        NEEDS_ACTIVE_WINDOW(m_prefs);
        QVERIFY(dialogsSettled(question()));
        QVERIFY(answerButton("deleteEntryCancel")->hasActiveFocus());
        QTest::keyClick(m_prefs, Qt::Key_Return);
        QTRY_VERIFY(!asking());
        QCOMPARE(names(), QStringList{QStringLiteral("eins")});
        // Auch mit dem Fokus auf „Löschen“.
        click(inPrefs("deleteProfile"));
        QTRY_VERIFY(asking());
        QVERIFY(dialogsSettled(question()));
        answerButton("deleteEntryConfirm")->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(m_prefs, Qt::Key_Enter);
        QTRY_VERIFY(!asking());
        QCOMPARE(names(), QStringList{QStringLiteral("eins")});
    }
    void theProfileChangesMeanwhile_data()
    {
        QTest::addColumn<QString>("change");
        for (const char *c : {"weg", "umbenannt, ein anderer heißt jetzt so", "geändert"}) QTest::newRow(c) << QString::fromUtf8(c);
    }
    void theProfileChangesMeanwhile()
    {
        QFETCH(QString, change);
        start();
        if (QTest::currentTestFailed()) return;
        profilesWithQuestion();
        if (QTest::currentTestFailed()) return;
        auto *reg = ConnectionProfileRegistry::instance();
        if (change != u"geändert") reg->removeProfile(QStringLiteral("eins"));
        if (change != u"weg") profile(QStringLiteral("eins"), QStringLiteral("zwei.example.org"));
        QTRY_VERIFY(!asking());
        // Selbst ein Klick, der schon unterwegs war, löscht nichts mehr.
        // Die Sperrzeit läuft auch im geschlossenen Dialog weiter und hielte den Klick sonst an seiner Stelle auf.
        QTRY_VERIFY(!question()->property("settling").toBool());
        QVERIFY(QMetaObject::invokeMethod(question(), "confirm"));
        QCOMPARE(names(), change == u"weg" ? QStringList() : QStringList{QStringLiteral("eins")});
    }
    void deletingASecretAsks_data()
    {
        QTest::addColumn<QString>("lang");
        QTest::newRow("de") << "de";
        QTest::newRow("en") << "en";
    }
    void deletingASecretAsks()
    {
        QFETCH(QString, lang);
        SecretsVault *v = SecretsVault::instance();
        QVERIFY(v->exists() ? v->unlock(QStringLiteral("nur-fuer-den-test")) : v->create(QStringLiteral("nur-fuer-den-test")));
        QVERIFY(v->setSecret(QStringLiteral("ssh/muster"), QStringLiteral("INHALT-4711")));
        start(lang);
        if (QTest::currentTestFailed()) return;
        profile(QStringLiteral("Beispielserver mit einem langen Namen, der im Dialog umbrechen muss, statt über den Rand zu laufen"), QStringLiteral("a.example.org"));
        openPrefs("verbindungen");
        click(inPrefs("deleteProfile"));
        QTRY_VERIFY(asking());
        QVERIFY(dialogsSettled(question()));
        shot(m_prefs, QStringLiteral("loeschen-profil-") + lang);
        const QSize was = m_prefs->size();
        m_prefs->resize(m_prefs->minimumSize());
        QVERIFY(sceneStill(m_prefs));
        shot(m_prefs, QStringLiteral("loeschen-profil-schmal-") + lang);
        m_prefs->resize(was);
        QVERIFY(sceneStill(m_prefs));
        click(answerButton("deleteEntryCancel"));
        QTRY_VERIFY(!asking());

        openPrefs("vault");
        click(inPrefs("deleteSecret"));
        QTRY_VERIFY(asking());
        QCOMPARE(v->secretNames(), QStringList{QStringLiteral("ssh/muster")});
        const QString all = shownTexts(m_prefs->contentItem()).join(u'\n') + question()->property("title").toString()
                            + shownTexts(question()->property("contentItem").value<QQuickItem *>()).join(u'\n');
        QVERIFY(all.contains(QStringLiteral("ssh/muster")) && !all.contains(QStringLiteral("INHALT-4711")));
        QVERIFY(dialogsSettled(question()));
        shot(m_prefs, QStringLiteral("loeschen-geheimnis-") + lang);
        // Gesperrt, während die Frage offen ist: Sie verschwindet, und es fehlt nichts.
        v->lock();
        QTRY_VERIFY(!asking());
        QVERIFY(v->unlock(QStringLiteral("nur-fuer-den-test")));
        QCOMPARE(v->secretNames(), QStringList{QStringLiteral("ssh/muster")});
        QVERIFY(sceneStill(m_prefs));
        click(inPrefs("deleteSecret"));
        QTRY_VERIFY(asking());
        QVERIFY(v->setSecret(QStringLiteral("ssh/muster"), QStringLiteral("ein anderer Inhalt")));
        QTRY_VERIFY(!asking());
        QVERIFY(sceneStill(m_prefs));
        click(inPrefs("deleteSecret"));
        QTRY_VERIFY(asking());
        QVERIFY(dialogsSettled(question()) && sceneStill(m_prefs));
        click(answerButton("deleteEntryConfirm"));
        QTRY_VERIFY(!asking());
        QCOMPARE(v->secretNames(), QStringList());
    }

    // --- E4 -------------------------------------------------------------------------------------
    void theServerStaysOff_data()
    {
        QTest::addColumn<QString>("way");
        for (const char *w : {"Dialog", "Menü", "Kopfleiste", "Statusleiste", "Palette"}) QTest::newRow(w) << QString::fromUtf8(w);
    }
    void theServerStaysOff()
    {
        QFETCH(QString, way);
        start();
        if (QTest::currentTestFailed()) return;
        QVERIFY(m_mcp->listening());   // ohne gespeicherten Wert läuft er
        toggle(way);
        if (QTest::currentTestFailed()) return;
        QVERIFY(!m_mcp->listening());
        QVERIFY2(toast().contains(QStringLiteral("nicht verständigen")) && toast().contains(QStringLiteral("nach dem nächsten Start")), qPrintable(toast()));
        if (way == u"Dialog") {
            QVERIFY(shownTexts(m_prefs->contentItem()).contains(toast()));   // und dort bleibt es stehen
            shot(m_prefs, QStringLiteral("mcp-aus-de"));
        }
        start(QStringLiteral("de"), false);
        if (QTest::currentTestFailed()) return;
        QVERIFY(!m_mcp->listening());
        openPrefs("agenten", "agenten.mcp");
        QVERIFY(!inPrefs("swMcp")->property("checked").toBool());
        QVERIFY(shownTexts(m_prefs->contentItem()).join(u'\n').contains(QStringLiteral("nicht verständigen")));
        m_prefs->close();
        toggle(way);
        if (QTest::currentTestFailed()) return;
        QVERIFY(m_mcp->listening());
        start(QStringLiteral("de"), false);
        if (QTest::currentTestFailed()) return;
        QVERIFY(m_mcp->listening());
        QCOMPARE(storedChoice().toBool(), true);
    }
    /// Ein belegter Port und das Anhalten beim Übernehmen sind keine Wahl.
    void aFailureIsNotAChoice()
    {
        const quint16 port = qEnvironmentVariableIntValue("QTMUX_MCP_PORT");
        m_main.stop();
        QTcpServer other;
        QVERIFY(other.listen(QHostAddress::LocalHost, port));
        start();
        if (QTest::currentTestFailed()) return;
        QVERIFY(!m_mcp->listening() && !m_mcp->lastError().isEmpty());
        openPrefs("agenten", "agenten.mcp");
        QVERIFY(inPrefs("swMcp")->property("checked").toBool());   // gewollt, und daneben der Grund
        QVERIFY(shownTexts(m_prefs->contentItem()).contains(m_mcp->lastError()));
        QObject *page = inPrefs("swMcp");
        while (page && page->metaObject()->indexOfMethod("applyMcpPort(QVariant)") < 0) page = qobject_cast<QQuickItem *>(page)->parentItem();
        QVERIFY(page);
        const auto apply = [&](int p) {
            QVERIFY(QMetaObject::invokeMethod(page, "applyMcpPort", Q_ARG(QVariant, QVariantMap({{"text", QString::number(p)}}))));
        };
        QTcpServer probe;
        QVERIFY(probe.listen(QHostAddress::LocalHost, 0));
        const int free = probe.serverPort();
        probe.close();
        apply(free);
        QVERIFY(m_mcp->listening() && m_mcp->port() == free);   // der neue Port ist der nächste Versuch
        apply(port);
        QVERIFY(!m_mcp->listening());
        QVERIFY(QMetaObject::invokeMethod(page, "applyMcpBind", Q_ARG(QVariant, QStringLiteral("127.0.0.1"))));
        m_main.stop();
        QVERIFY(storedChoice().toBool());
        other.close();
        start(QStringLiteral("de"), false);
        if (QTest::currentTestFailed()) return;
        QVERIFY(m_mcp->listening());
        // Ein neuer Port aus einer Datei oder Sicht ist nach einem Fehlschlag ebenso der nächste Versuch.
        m_mcp->stop();
        SettingsIo *io = m_main.settingsIo();
        QCOMPARE(io->writeValues({{QStringLiteral("mcp/port"), int(port)}}).size(), 1);
        QVERIFY(m_mcp->listening());
        // Ausgeschaltet bleibt er beim Übernehmen aus, auch aus einer Datei.
        js(QStringLiteral("setMcpEnabled(false)"));
        openPrefs("agenten", "agenten.mcp");
        page = inPrefs("swMcp");
        while (page && page->metaObject()->indexOfMethod("applyMcpPort(QVariant)") < 0) page = qobject_cast<QQuickItem *>(page)->parentItem();
        apply(port);
        QVERIFY(!m_mcp->listening());
        io->writeValues({{QStringLiteral("mcp/port"), int(port)}});
        QVERIFY(!m_mcp->listening());
    }
    void resetTurnsItOnAgain_data()
    {
        QTest::addColumn<bool>("all");
        QTest::newRow("diese Seite") << false;
        QTest::newRow("alles") << true;
    }
    void resetTurnsItOnAgain()
    {
        QFETCH(bool, all);
        start();
        if (QTest::currentTestFailed()) return;
        js(QStringLiteral("setMcpEnabled(false)"));
        QTRY_COMPARE(storedChoice().toString(), QStringLiteral("false"));
        SettingsIo io;
        QVERIFY(!io.exportJson().contains("mcpEnabled"));
        QVERIFY(io.writeValues({{QStringLiteral("window/mcpEnabled"), true}}).isEmpty());   // Sicht und Import schreiben ihn nicht
        js(all ? QStringLiteral("SettingsIo.resetAll()") : QStringLiteral("SettingsIo.resetCategory('agenten')"));
        QVERIFY(m_mcp->listening() && js(QStringLiteral("mcpEnabled")).toBool());
        start(QStringLiteral("de"), false);
        if (QTest::currentTestFailed()) return;
        QVERIFY(m_mcp->listening());
    }
    void theNoticeInEnglish()
    {
        start(QStringLiteral("en"));
        if (QTest::currentTestFailed()) return;
        js(QStringLiteral("setMcpEnabled(false)"));
        QVERIFY2(toast().contains(QStringLiteral("cannot")) && toast().contains(QStringLiteral("next start")), qPrintable(toast()));
        openPrefs("agenten", "agenten.mcp");
        shot(m_prefs, QStringLiteral("mcp-aus-en"));
    }

    // --- Pfeiltasten ----------------------------------------------------------------------------
    void arrowsFollowTheRail()
    {
        start();
        if (QTest::currentTestFailed()) return;
        openPrefs("allgemein");
        NEEDS_ACTIVE_WINDOW(m_prefs);
        QQuickItem *rail = inPrefs("prefsRail");
        QVERIFY(rail);
        rail->forceActiveFocus();
        // Gesperrt setzt die Tresorseite den Fokus in ihr Passwortfeld; beim Durchgehen mit den Pfeilen darf sie das nicht.
        SecretsVault::instance()->lock();
        // Was dasteht, von oben nach unten: die Titel der Kacheln.
        QStringList shown;
        QVariant v;
        const auto label = [&] {
            QMetaObject::invokeMethod(m_prefs, "categoryLabel", Q_RETURN_ARG(QVariant, v), Q_ARG(QVariant, m_prefs->property("category")));
            return v.toString();
        };
        QStringList labels;
        for (const QVariant &c : m_prefs->property("categories").value<QJSValue>().toVariant().toList()) labels << c.toMap().value(QStringLiteral("label")).toString();
        for (const QString &t : shownTexts(rail)) if (labels.contains(t)) shown << t;
        QCOMPARE(shown.size(), labels.size());
        QCOMPARE(shown.at(5), QStringLiteral("Tastenkürzel"));
        QStringList down{label()}, up;
        for (int i = 1; i < shown.size(); ++i) { QTest::keyClick(m_prefs, Qt::Key_Down); down << label(); }
        QCOMPARE(down, shown);
        QTest::keyClick(m_prefs, Qt::Key_Down);   // am Ende stehen bleiben
        QCOMPARE(label(), shown.last());
        up << label();
        for (int i = 1; i < shown.size(); ++i) { QTest::keyClick(m_prefs, Qt::Key_Up); up.prepend(label()); }
        QCOMPARE(up, shown);
        QTest::keyClick(m_prefs, Qt::Key_Up);
        QCOMPARE(label(), shown.first());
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
    TestSettingsFixes t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_settingsfixes.moc"
