// QTMUX-167/172, Stufe 2, Tranche 6: die Dialoge „Projekt anlegen“ und „Rollensatz anlegen“.
//
// Der Test lädt die ECHTEN Dateien (byte-gleich kopiert) in ein Attrappen-Modul „QTmux“ mit
// Theme-Stub, wie test_sidebarqml, und gibt ihnen statt RoleSetup eine Attrappe in QML, die jeden
// Aufruf mitschreibt. Er wird rot, wenn
//   1. eine Datei fehlt oder nicht lädt, oder eine Warnung mit ReferenceError/TypeError fällt;
//   2. der Dialog den Kern anders aufruft (Schlüssel, Auswahl der Häkchen, „Später“, „Nicht mehr
//      vorschlagen“, Zurückholen, Verzeichnis ohne Vorschlag, Plan vor Ausführen);
//   3. Enter, Esc oder das Warten auf `roleSetPlaced` anders wirken (schließen, nicht schließen);
//   4. der Dialog aus dem Fenster wächst (viele Sitzungen scrollen);
//   5. ein Text seine englische Fassung verliert (Abfrage mit der GEBAUTEN qtmux_en.qm).
// Ob die Dateien in QML_FILES stehen, prüft test_updatequit (echte App, echtes Main.qml).
// Ohne Schrift-, Breiten- oder Zeilenende-Annahmen; läuft offscreen auf allen drei Systemen.
#include "DialogSettled.h"
#include "SceneStill.h"
#include "UiTestEnv.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QStyleHints>
#include <QTemporaryDir>
#include <QTranslator>
#include <QtTest>

class tst_roledialogsqml : public QObject {
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    QStringList m_types;

    bool writeFile(const QString &rel, const QByteArray &content) {
        QFile f(m_dir.filePath(rel));
        if (!f.open(QIODevice::WriteOnly)) return false;
        return f.write(content) == content.size();
    }
    bool copyReal(const QString &source) {
        QFile real(QStringLiteral(QTMUX_SOURCE_DIR "/") + source);
        if (!real.open(QIODevice::ReadOnly)) return false;
        m_types << QFileInfo(source).completeBaseName();
        return writeFile(QStringLiteral("QTmux/") + QFileInfo(source).fileName(), real.readAll());
    }

    // Attrappe für RoleSetup: schreibt jeden Aufruf in `calls` (als Text) und liefert, was der
    // Test in `next*` vorgibt.
    static QByteArray mockQml() {
        return
            "  QtObject { id: m\n"
            "    property var calls: []\n"
            "    property var items: []\n"
            "    property var rejectedKeys: []\n"
            "    property string acceptAnswer: \"\"\n"
            "    property bool live: false\n"   // Entscheidungen wirken wie bei RoleSetup
            "    function drop(key) { if (live) items = items.filter(p => p.key !== key) }\n"
            "    property var dirAnswer: ({})\n"
            "    property var plan: null\n"
            "    property var execAnswer: ({ok: true, error: \"\", projectId: \"p1\", sessions: [{id: 1}, {id: 2}, {id: 3}], placement: \"pending\"})\n"
            "    signal roleSetPlaced(var result)\n"
            "    function log(t) { const c = calls.slice(); c.push(t); calls = c }\n"
            "    function proposals() { return items }\n"
            "    function rejectedProposals() { return rejectedKeys }\n"
            "    function refreshProposals() { log(\"refresh\") }\n"
            "    function acceptProposal(key, name, shortName, family, dirs, sessions, join) {\n"
            "      if (join !== undefined) { log(\"join \" + join + \" \" + key + \" \" + JSON.stringify(sessions)); return acceptAnswer }\n"
            "      log(\"accept \" + key + \" \" + name + \" \" + shortName + \" n=\" + arguments.length\n"
            "          + \" dirs=\" + (dirs === undefined ? \"*\" : JSON.stringify(dirs))\n"
            "          + \" sessions=\" + (sessions === undefined ? \"*\" : JSON.stringify(sessions)))\n"
            "      drop(key); return acceptAnswer }\n"
            "    function postponeProposal(key) { log(\"postpone \" + key)\n"
            "      if (live) items = items.map(p => p.key === key ? Object.assign({}, p, {postponed: true}) : p) }\n"
            "    function rejectProposal(key) { log(\"reject \" + key); drop(key) }\n"
            "    function unrejectProposal(key) { log(\"unreject \" + key)\n"
            "      rejectedKeys = rejectedKeys.filter(function(k) { return k !== key }) }\n"
            "    function proposalForDirectory(dir) { log(\"dir \" + dir); return dirAnswer }\n"
            "    property var families: []\n"
            "    function familyNames() { return families }\n"
            "    function planRoleSet(dir) { log(\"plan \" + dir); return plan }\n"
            "    property var familyPlan: null\n"
            "    function planFamilySet(id, dir) { log(\"famplan \" + id + \" \" + (dir || \"\")); return familyPlan }\n"
            "    function executeFamilySet(id, dir, fp) { log(\"famexec \" + id + \" \" + dir + \" \" + fp)\n"
            "      return {ok: true, error: \"\", familyId: id, sessions: [{id: 9}], placement: \"pending\"} }\n"
            "    function executeRoleSet(dir, fp, name, shortName, family) {\n"
            "      log(\"exec \" + dir + \" \" + fp + \" \" + name + \" \" + shortName); return execAnswer }\n"
            "  }\n";
    }
    static QVariantMap proposal(const QString &key, const QString &source, const QString &name,
                                int sessions, const QStringList &occasions = {}) {
        QVariantList ss;
        for (int i = 0; i < sessions; ++i)
            ss << QVariantMap{{"id", i + 1}, {"uid", QStringLiteral("u%1").arg(i + 1)},
                              {"title", QStringLiteral("Sitzung %1").arg(i + 1)}};
        return QVariantMap{{"key", key}, {"source", source}, {"name", name}, {"shortName", "QT"},
                           {"family", ""}, {"groupName", source == "group" ? name : QString()},
                           {"dirs", QVariantList{QVariantMap{{"path", "/w/qt"}, {"worktree", false}},
                                                 QVariantMap{{"path", "/w/qt-b"}, {"worktree", true}}}},
                           {"sessions", ss}, {"occasions", QVariant(occasions)}};
    }
    // Ohne „refresh“: Vor jeder Handlung vergleicht der Projektdialog mit dem heutigen Stand.
    static QStringList calls(QObject *mock) {
        QStringList out = mock->property("calls").toStringList();
        out.removeAll(QStringLiteral("refresh"));
        return out;
    }
    QObject *create(QQmlEngine &engine, const QByteArray &dialog) {
        QQmlComponent comp(&engine);
        comp.setData("import QtQuick\nimport QtQuick.Controls.Basic\nimport QTmux\n"
                     "Window { width: 800; height: 600; visible: true\n"
                     "  property alias mock: m\n  property alias dlg: d\n"
                     + mockQml() + "  " + dialog + "\n}\n",
                     QUrl::fromLocalFile(m_dir.filePath(QStringLiteral("probe.qml"))));
        QObject *o = comp.create();
        if (!o) qWarning().noquote() << "Laden scheiterte:" << comp.errorString();
        return o;
    }
    // Kinder über den Item-Baum des Inhalts (Delegaten von ListView und Repeater hängen nicht
    // als QObject-Kinder am Dialog).
    static void collect(QQuickItem *it, const QString &name, QList<QObject *> &out) {
        if (!it) return;
        if (it->objectName() == name) out << it;
        for (QQuickItem *c : it->childItems()) collect(c, name, out);
    }
    static QList<QObject *> all(QObject *dlg, const char *name) {
        QList<QObject *> out;
        collect(dlg->property("contentItem").value<QQuickItem *>(), QString::fromLatin1(name), out);
        return out;
    }
    // Kürzel-Spalte: 64 px wie im Entwurf, breiter nur, wenn es ihre Beschriftung ist. Mit echten
    // Schriften ist die deutsche immer schmaler.
    static qreal shortWidth(QObject *dlg) {
        qreal label = 0;
        for (QQuickItem *c : qobject_cast<QQuickItem *>(child(dlg, "shortColumn"))->childItems())
            if (c->inherits("QQuickText")) label = c->implicitWidth();
        return qtmux_test::realFonts() ? 64.0 : qMax(64.0, qreal(qCeil(label)));
    }
    static QObject *child(QObject *dlg, const char *name) {
        const QList<QObject *> l = all(dlg, name);
        return l.isEmpty() ? nullptr : l.first();
    }
    static bool click(QObject *dlg, const char *name) {
        QObject *b = child(dlg, name);
        return b && dialogsSettled(dlg) && b->property("enabled").toBool() && b->property("visible").toBool()
               && QMetaObject::invokeMethod(b, "clicked");
    }
    static bool isOpen(QObject *dlg) { return dlg->property("opened").toBool() || dlg->property("visible").toBool(); }

private slots:
    void initTestCase() {
        qtmux_test::applyWideFontIfAsked();
        QVERIFY(m_dir.isValid());
        QVERIFY(QDir(m_dir.path()).mkpath(QStringLiteral("QTmux")));
        for (const char *f : {"qml/Ui/AppDialog.qml", "qml/Ui/UpdateButton.qml",
                              "qml/Ui/DialogField.qml", "qml/Ui/DialogCheck.qml", "qml/Ui/DialogFocusGuard.qml", "qml/Ui/DialogBody.qml",
                              "qml/Ui/AppComboBox.qml", "qml/Ui/AppPopupBg.qml", "qml/Ui/NoticeBox.qml", "qml/Ui/FirstSetupNote.qml",
                              "qml/dialogs/ProjectCreateDialog.qml", "qml/dialogs/RoleSetDialog.qml"})
            QVERIFY2(copyReal(QString::fromLatin1(f)), f);
        // UpdateIcon liest den Kontext „Updates“ der App; die Dialoge zeigen keine Zeichen,
        // darum hier eine leere Fassung mit derselben Schnittstelle.
        QVERIFY(writeFile(QStringLiteral("QTmux/UpdateIcon.qml"),
                          "import QtQuick\nItem { property string name: \"\"; property color color; property int size: 20 }\n"));
        m_types << QStringLiteral("UpdateIcon");
        // Den Hinweis zum ersten Aufbau prüft `tst_rolesetupqml` mit dem echten Typ.
        QVERIFY(writeFile(QStringLiteral("QTmux/RoleRights.qml"),
                          "import QtQuick\nQtObject { property bool firstSetupEnforces: false; signal firstSetupChanged() }\n"));
        m_types << QStringLiteral("RoleRights");
        QByteArray qmldir = "module QTmux\nsingleton Theme 1.0 Theme.qml\n";
        for (const QString &t : std::as_const(m_types))
            qmldir += t.toUtf8() + " 1.0 " + t.toUtf8() + ".qml\n";
        QVERIFY(writeFile(QStringLiteral("QTmux/qmldir"), qmldir));
        QVERIFY(writeFile(QStringLiteral("QTmux/Theme.qml"),
                          "pragma Singleton\nimport QtQuick\nQtObject {\n"
                          "  property color accent: \"#2266dd\"\n"
                          "  property color accentText: \"#ffffff\"\n"
                          "  property color bgElevated: \"#ffffff\"\n"
                          "  property color bgMain: \"#fafafa\"\n"
                          "  property color border: \"#d0d0d0\"\n"
                          "  property color danger: \"#cc2222\"\n"
                          "  property color muted: \"#888888\"\n"
                          "  property color sidebarHover: \"#e0e0e0\"\n"
                          "  property color sidebarSelected: \"#c8d8f8\"\n"
                          "  property color textBright: \"#111111\"\n"
                          "  property color textDim: \"#666666\"\n"
                          "  property color warn: \"#cc8800\"\n"
                          "}\n"));
    }
    void init() {
        QTest::failOnWarning(QRegularExpression(QStringLiteral("ReferenceError|TypeError|Unable to assign|"
                                                               "is not defined|Cannot read property")));
    }

    // Vorschlag annehmen mit Enter im Namensfeld: alles angehakt → keine Auswahl an den Kern,
    // der geänderte Name geht mit, der Dialog schließt und meldet projectCreated.
    void acceptWithEnter() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine,
            "ProjectCreateDialog { id: d; setup: m; prettyPath: function(p) { return p.replace('/w', '~') } }"));
        QVERIFY(win);
        auto *w = qobject_cast<QQuickWindow *>(win.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        mock->setProperty("items", QVariantList{proposal("root:/w/qt", "root", "QTmux", 3)});
        QSignalSpy created(dlg, SIGNAL(projectCreated(QString)));
        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, false)));
        QTRY_VERIFY(dlg->property("opened").toBool());

        QCOMPARE(child(dlg, "sourceText")->property("text").toString(),
                 QStringLiteral("QTmux hat in ~/qt ein Git-Projekt erkannt."));
        QObject *name = child(dlg, "nameField");
        QCOMPARE(name->property("text").toString(), QStringLiteral("QTmux"));
        QTRY_VERIFY(name->property("activeFocus").toBool());
        // Kürzel 64 px wie im Entwurf, auch bei kurzem Namen (ein Layout füllt sonst von selbst).
        QTRY_VERIFY(child(dlg, "nameField")->property("width").toReal() > 300.0);
        QCOMPARE(child(dlg, "shortColumn")->property("width").toReal(), shortWidth(dlg));
        QVERIFY(!child(dlg, "pager")->property("visible").toBool());
        QVERIFY(!child(dlg, "otherDirButton")->property("visible").toBool());
        for (char c : {'N', 'e', 'u'}) QTest::keyClick(w, c);   // ganzer Name markiert → ersetzt
        QVERIFY(dialogsSettled(dlg));
        QTest::keyClick(w, Qt::Key_Return);
        QTRY_COMPARE(created.count(), 1);
        QCOMPARE(created.at(0).at(0).toString(), QStringLiteral("Neu"));
        QCOMPARE(calls(mock), QStringList{QStringLiteral("accept root:/w/qt Neu QT n=6 dirs=[\"/w/qt\",\"/w/qt-b\"] sessions=[\"u1\",\"u2\",\"u3\"]")});
        QTRY_VERIFY(!dlg->property("visible").toBool());
    }

    // Häkchen: eine Sitzung abgewählt → sessions mit den übrigen uids, dirs bleibt „alles“.
    // Eine Ablehnung des Kerns bleibt im Dialog stehen, der Dialog bleibt offen.
    void checkboxesAndError() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine, "ProjectCreateDialog { id: d; setup: m }"));
        QVERIFY(win);
        QVERIFY(QTest::qWaitForWindowExposed(qobject_cast<QQuickWindow *>(win.data())));
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        mock->setProperty("items", QVariantList{proposal("group:Alpha", "group", "Alpha", 3)});
        mock->setProperty("acceptAnswer", QStringLiteral("Das Kürzel QT ist vergeben."));
        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, false)));
        QTRY_VERIFY(dlg->property("opened").toBool());
        QCOMPARE(child(dlg, "sourceText")->property("text").toString(),
                 QStringLiteral("Die Gruppe „Alpha“ kann ein Projekt werden."));

        QList<QObject *> checks;
        QTRY_COMPARE((checks = all(dlg, "sessionCheck")).size(), 3);
        QCOMPARE(all(dlg, "dirCheck").size(), 2);
        QObject *second = nullptr;
        for (QObject *c : checks)
            if (c->property("text").toString() == QStringLiteral("#2 Sitzung 2")) second = c;
        QVERIFY(second);
        QVERIFY(second->property("checked").toBool());
        QVERIFY(QMetaObject::invokeMethod(second, "toggle"));
        QVERIFY(QMetaObject::invokeMethod(second, "toggled"));
        QVERIFY(!second->property("checked").toBool());

        QVERIFY(click(dlg, "createButton"));
        QCOMPARE(calls(mock),
                 QStringList{QStringLiteral("accept group:Alpha Alpha QT n=6 dirs=[\"/w/qt\",\"/w/qt-b\"] sessions=[\"u1\",\"u3\"]")});
        QObject *err = child(dlg, "errorText");
        QCOMPARE(err->property("text").toString(), QStringLiteral("Das Kürzel QT ist vergeben."));
        QVERIFY(err->property("visible").toBool());
        QVERIFY(dlg->property("visible").toBool());
    }

    // „Später“, „Nicht mehr vorschlagen“ und Esc: je der passende Aufruf, Esc ohne Aufruf;
    // ein leerer Name sperrt den Hauptknopf.
    void laterNeverEscape() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine, "ProjectCreateDialog { id: d; setup: m }"));
        QVERIFY(win);
        auto *w = qobject_cast<QQuickWindow *>(win.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        mock->setProperty("items", QVariantList{proposal("root:/w/qt", "root", "QTmux", 1)});

        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, false)));
        QTRY_VERIFY(dlg->property("opened").toBool());
        QVERIFY(click(dlg, "laterButton"));
        QTRY_VERIFY(!dlg->property("visible").toBool());

        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, false)));
        QTRY_VERIFY(dlg->property("opened").toBool());
        QVERIFY(click(dlg, "neverButton"));
        QTRY_VERIFY(!dlg->property("visible").toBool());

        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, false)));
        QTRY_VERIFY(dlg->property("opened").toBool());
        child(dlg, "nameField")->setProperty("text", QString());
        QVERIFY(!child(dlg, "createButton")->property("enabled").toBool());
        QTest::keyClick(w, Qt::Key_Escape);
        QTRY_VERIFY(!dlg->property("visible").toBool());
        QCOMPARE(calls(mock), (QStringList{QStringLiteral("postpone root:/w/qt"),
                                           QStringLiteral("reject root:/w/qt")}));
    }

    // „Später“ räumt nur den Hinweis weg: Über den Hinweis fehlt der zurückgestellte Vorschlag, über Menü,
    // Palette und Übersicht steht er wieder da.
    void postponedShowsWhenAskedFor() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine, "ProjectCreateDialog { id: d; setup: m }"));
        QVERIFY(win);
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        QVariantMap later = proposal("root:/w/geraet", "root", "geraet", 1);
        later["postponed"] = true;
        mock->setProperty("items", QVariantList{later, proposal("root:/w/qt", "root", "QTmux", 1)});
        for (const bool asked : {false, true}) {
            QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, asked)));
            QTRY_VERIFY(dlg->property("opened").toBool());
            QCOMPARE(dlg->property("items").toList().size(), asked ? 2 : 1);
            // Beginn beim ersten noch nicht zurückgestellten; der andere ist mit ‹ zu erreichen.
            QCOMPARE(child(dlg, "nameField")->property("text").toString(), QStringLiteral("QTmux"));
            if (asked) {
                QVERIFY(QMetaObject::invokeMethod(child(dlg, "prevButton"), "clicked"));
                QCOMPARE(child(dlg, "nameField")->property("text").toString(), QStringLiteral("geraet"));
            }
            QVERIFY(QMetaObject::invokeMethod(dlg, "close"));
            QTRY_VERIFY(!dlg->property("visible").toBool());
        }
    }

    // Befund des Owners: Der Dialog zeigte „1 von 2“ und schloss nach „Später“. Er führt durch alle.
    void walksThroughEveryProposal() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine, "ProjectCreateDialog { id: d; setup: m }"));
        QVERIFY(win);
        auto *w = qobject_cast<QQuickWindow *>(win.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        const auto name = [&] { return child(dlg, "nameField")->property("text").toString(); };
        const auto shown = [&](const char *n) { return child(dlg, n)->property("visible").toBool(); };
        const auto note = [&] { return shown("noteText") ? child(dlg, "noteText")->property("text").toString() : QString(); };
        const auto pager = [&] {
            const auto *row = qobject_cast<QQuickItem *>(child(dlg, "pager"));
            return row->isVisible() ? row->childItems().first()->property("text").toString() : QString();
        };
        const auto open = [&](bool asked) {
            return QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, asked))
                   && QTest::qWaitFor([&] { return dlg->property("opened").toBool(); });
        };
        const auto closed = [&] { return QTest::qWaitFor([&] { return !dlg->property("visible").toBool(); }); };
        const auto three = [&] {
            mock->setProperty("live", true);
            mock->setProperty("items", QVariantList{proposal("root:/w/a", "root", "a", 1), proposal("root:/w/b", "root", "b", 1),
                                                    proposal("root:/w/c", "root", "c", 1)});
            mock->setProperty("calls", QStringList{});
        };

        // Blättern und Schließen entscheiden nichts.
        three();
        QVERIFY(open(false));
        QCOMPARE(pager(), QStringLiteral("Vorschlag 1 von 3 · noch 3 offen"));
        QVERIFY(QMetaObject::invokeMethod(child(dlg, "nextButton"), "clicked"));
        QCOMPARE(name(), QStringLiteral("b"));
        QVERIFY(QMetaObject::invokeMethod(child(dlg, "nextButton"), "clicked"));
        QVERIFY(!child(dlg, "nextButton")->property("enabled").toBool());
        QVERIFY(QMetaObject::invokeMethod(child(dlg, "prevButton"), "clicked"));
        QCOMPARE(pager(), QStringLiteral("Vorschlag 2 von 3 · noch 3 offen"));
        QVERIFY(click(dlg, "closeButton"));
        QVERIFY(closed());
        QCOMPARE(calls(mock), QStringList{});

        // Später, anlegen, nicht mehr vorschlagen: jedes Mal steht der nächste da, nach dem letzten ist Schluss.
        QVERIFY(open(false));
        QVERIFY(click(dlg, "laterButton"));
        QVERIFY(dlg->property("visible").toBool());
        QCOMPARE(name(), QStringLiteral("b"));
        QCOMPARE(pager(), QStringLiteral("Vorschlag 2 von 3 · noch 2 offen"));
        QCOMPARE(note(), QStringLiteral("„a“ ist zurückgestellt. Hier steht der nächste Vorschlag."));
        // Ein Doppelklick oder ein zweites Enter trifft den neuen Vorschlag nicht.
        QVERIFY(dlg->property("settling").toBool());
        QVERIFY(QMetaObject::invokeMethod(dlg, "createProject"));
        QVERIFY(QMetaObject::invokeMethod(dlg, "later"));
        QTest::keyClick(w, Qt::Key_Return);
        QCOMPARE(calls(mock), QStringList{QStringLiteral("postpone root:/w/a")});
        QCOMPARE(name(), QStringLiteral("b"));
        QVERIFY(click(dlg, "createButton"));
        QCOMPARE(name(), QStringLiteral("c"));
        QCOMPARE(pager(), QStringLiteral("Vorschlag 3 von 3 · noch 1 offen"));   // die Nummer bleibt, auch wenn „b“ fort ist
        QCOMPARE(note(), QStringLiteral("Projekt „b“ angelegt. Hier steht der nächste Vorschlag."));
        QVERIFY(click(dlg, "neverButton"));
        QVERIFY(closed());
        QCOMPARE(calls(mock).size(), 3);
        QCOMPARE(calls(mock).last(), QStringLiteral("reject root:/w/c"));

        // Enter gehalten, länger als die Sperrzeit: ein Projekt, nicht alle.
        three();
        QVERIFY(open(false));
        QVERIFY(dialogsSettled(dlg));
        QTest::keyPress(w, Qt::Key_Return);
        QCOMPARE(calls(mock).size(), 1);
        QVERIFY(dialogsSettled(dlg));
        for (int i = 0; i < 3; ++i) QTest::simulateEvent(w, true, Qt::Key_Return, Qt::NoModifier, QString(), true);
        QCOMPARE(calls(mock).size(), 1);
        QCOMPARE(name(), QStringLiteral("b"));
        QTest::keyRelease(w, Qt::Key_Return);
        QTest::keyClick(w, Qt::Key_Return);   // Positivkontrolle: Neu gedrückt wirkt es.
        QCOMPARE(calls(mock).size(), 2);
        QVERIFY(QMetaObject::invokeMethod(dlg, "close"));
        QVERIFY(closed());

        // Ein ausgelassener kommt nach dem letzten an die Reihe.
        three();
        QVERIFY(open(false));
        QVERIFY(QMetaObject::invokeMethod(child(dlg, "nextButton"), "clicked"));
        QVERIFY(click(dlg, "laterButton"));
        QCOMPARE(name(), QStringLiteral("c"));
        QVERIFY(click(dlg, "laterButton"));
        QCOMPARE(name(), QStringLiteral("a"));
        QCOMPARE(pager(), QStringLiteral("Vorschlag 1 von 3 · noch 1 offen"));
        QTest::keyClick(w, Qt::Key_Escape);
        QVERIFY(closed());
        QCOMPARE(calls(mock), (QStringList{QStringLiteral("postpone root:/w/b"), QStringLiteral("postpone root:/w/c")}));
        // Über das Menü: beim offenen beginnen, alle drei erreichbar.
        QVERIFY(open(true));
        QCOMPARE(name(), QStringLiteral("a"));
        QCOMPARE(pager(), QStringLiteral("Vorschlag 1 von 1 · noch 1 offen"));
        QVERIFY(QMetaObject::invokeMethod(child(dlg, "nextButton"), "clicked"));
        QCOMPARE(name(), QStringLiteral("b"));
        QCOMPARE(pager(), QStringLiteral("Schon zurückgestellt"));
        QVERIFY(QMetaObject::invokeMethod(child(dlg, "prevButton"), "clicked"));
        QVERIFY(click(dlg, "laterButton"));
        QVERIFY(closed());
        // Alle zurückgestellt: Das Menü geht sie noch einmal durch.
        QVERIFY(open(true));
        for (const char *n : {"a", "b", "c"}) {
            QCOMPARE(name(), QString::fromLatin1(n));
            QVERIFY(click(dlg, "laterButton"));
        }
        QVERIFY(closed());
    }

    // Kam seit dem Zeigen etwas dazu, stellt „Später“ nichts zurück und „Nicht mehr vorschlagen“ lehnt nichts ab,
    // was niemand gesehen hat: Der Dialog zeigt es zuerst.
    void laterAndNeverOnlyForWhatWasShown() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine, "ProjectCreateDialog { id: d; setup: m }"));
        QVERIFY(win);
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        for (const char *button : {"laterButton", "neverButton"}) {
            mock->setProperty("calls", QStringList{});
            QVariantMap p = proposal("root:/w/qt", "root", "QTmux", 1);
            mock->setProperty("items", QVariantList{p});
            QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, false)));
            QTRY_VERIFY(dlg->property("opened").toBool());
            QVariantList dirs = p["dirs"].toList();
            dirs << QVariantMap{{"path", "/w/neu"}, {"worktree", true}};
            p["dirs"] = dirs;
            mock->setProperty("items", QVariantList{p});
            QVERIFY(click(dlg, button));
            QCOMPARE(calls(mock), QStringList{});
            QVERIFY(dlg->property("visible").toBool());
            const QString why = child(dlg, "errorText")->property("text").toString();
            QVERIFY2(why.contains(QStringLiteral("/w/neu")) && why.endsWith(QStringLiteral("Bitte entscheiden Sie noch einmal.")), qPrintable(why));
            QVERIFY(dlg->property("settling").toBool());
            QVERIFY(click(dlg, button));
            QTRY_VERIFY(!dlg->property("visible").toBool());
            QCOMPARE(calls(mock).size(), 1);
        }
    }

    // Neu laden hält den Vorschlag, nicht seine Stelle, und der Satz vom letzten Schritt bleibt nicht stehen.
    void reloadKeepsTheProposal() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine, "ProjectCreateDialog { id: d; setup: m }"));
        QVERIFY(win);
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        const auto name = [&] { return child(dlg, "nameField")->property("text").toString(); };
        const auto note = [&] { return dlg->property("noteText").toString(); };
        const QVariantMap a = proposal("root:/w/a", "root", "a", 1), b = proposal("root:/w/b", "root", "b", 1),
                          c = proposal("root:/w/c", "root", "c", 1), x = proposal("root:/w/x", "root", "x", 1);
        mock->setProperty("live", true);
        mock->setProperty("rejectedKeys", QStringList{QStringLiteral("root:/w/x")});
        mock->setProperty("items", QVariantList{a, b, c});
        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, true)));
        QTRY_VERIFY(dlg->property("opened").toBool());
        QVERIFY(click(dlg, "createButton"));
        QCOMPARE(name(), QStringLiteral("b"));
        QVERIFY(!note().isEmpty());
        // Der zurückgeholte steht vorn, und „b“ bleibt stehen.
        mock->setProperty("items", QVariantList{x, b, c});
        QVERIFY(QMetaObject::invokeMethod(dlg, "unreject", Q_ARG(QVariant, QStringLiteral("root:/w/x"))));
        QCOMPARE(name(), QStringLiteral("b"));
        QCOMPARE(note(), QString());
        QCOMPARE(dlg->property("counterText").toString(), QStringLiteral("Vorschlag 2 von 4 · noch 3 offen"));
        // In diesem Durchgang abgelehnt und zurückgeholt: wieder offen.
        QVERIFY(click(dlg, "neverButton"));
        QCOMPARE(name(), QStringLiteral("c"));
        mock->setProperty("items", QVariantList{x, b, c});
        QVERIFY(QMetaObject::invokeMethod(dlg, "unreject", Q_ARG(QVariant, QStringLiteral("root:/w/b"))));
        QCOMPARE(name(), QStringLiteral("c"));
        QCOMPARE(dlg->property("openCount").toInt(), 3);
        // Der gezeigte ist fort: Meldung statt Satz.
        QVERIFY(click(dlg, "laterButton"));
        QVERIFY(!note().isEmpty());
        const QString gone = name();
        mock->setProperty("items", QVariantList{gone == QStringLiteral("x") ? b : x});
        QVERIFY(click(dlg, "createButton"));
        QCOMPARE(note(), QString());
        QVERIFY(child(dlg, "errorText")->property("text").toString().startsWith(QStringLiteral("Diesen Vorschlag gibt es nicht mehr.")));
        // Auch ein bloßer Fehler räumt den Satz weg.
        dlg->setProperty("noteText", QStringLiteral("alt"));
        dlg->setProperty("errorText", QStringLiteral("Fehler"));
        QCOMPARE(note(), QString());
    }

    // Aus „Rolle und Zugehörigkeit“: genau dieses Verzeichnis, kein Blättern, kein „Später“ und kein „Nicht mehr
    // vorschlagen“; geht es nicht, stehen Meldung und Rückweg da, nie ein fremder Vorschlag.
    void nestedWayKeepsToItsDirectory() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine, "ProjectCreateDialog { id: d; setup: m }"));
        QVERIFY(win);
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        const auto shown = [&](const char *n) { return child(dlg, n)->property("visible").toBool(); };
        mock->setProperty("live", true);
        mock->setProperty("items", QVariantList{proposal("root:/w/fremd", "root", "fremd", 1), proposal("root:/w/auch", "root", "auch", 1)});
        mock->setProperty("rejectedKeys", QStringList{QStringLiteral("root:/w/x")});
        mock->setProperty("dirAnswer", proposal("root:/w/qt", "root", "QTmux", 1));
        const auto open = [&] {
            return QMetaObject::invokeMethod(dlg, "startFor", Q_ARG(QVariant, QStringLiteral("/w/qt")))
                   && QTest::qWaitFor([&] { return dlg->property("opened").toBool(); });
        };
        QVERIFY(open());
        QCOMPARE(child(dlg, "nameField")->property("text").toString(), QStringLiteral("QTmux"));
        for (const char *n : {"pager", "neverButton", "closeButton", "otherDirButton", "rejectedBox"}) QVERIFY2(!shown(n), n);
        QCOMPARE(child(dlg, "laterButton")->property("text").toString(), QStringLiteral("Abbrechen"));
        QVERIFY(click(dlg, "laterButton"));
        QTRY_VERIFY(!dlg->property("visible").toBool());
        for (const QString &c : calls(mock)) QVERIFY2(c.startsWith(QStringLiteral("dir ")), qPrintable(c));

        // Angelegt: Schluss, auch wenn es weitere Vorschläge gibt.
        QVERIFY(open());
        QVERIFY(click(dlg, "createButton"));
        QTRY_VERIFY(!dlg->property("visible").toBool());

        mock->setProperty("calls", QStringList{});
        mock->setProperty("dirAnswer", QVariantMap{{"error", QStringLiteral("Gehört schon zu „X“.")}});
        QVERIFY(open());
        QCOMPARE(dlg->property("items").toList().size(), 0);
        QVERIFY(shown("emptyText"));
        QCOMPARE(child(dlg, "emptyText")->property("text").toString(), QStringLiteral("Aus diesem Verzeichnis wird gerade kein Projekt."));
        QCOMPARE(child(dlg, "errorText")->property("text").toString(), QStringLiteral("Gehört schon zu „X“."));
        QVERIFY(dialogsSettled(dlg));
        QVERIFY(QMetaObject::invokeMethod(dlg, "enterPressed"));
        QTRY_VERIFY(!dlg->property("visible").toBool());
        for (const QString &c : calls(mock)) QVERIFY2(c.startsWith(QStringLiteral("dir ")), qPrintable(c));

        // Der gewöhnliche Weg danach zeigt wieder alles.
        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, true)));
        QTRY_VERIFY(dlg->property("opened").toBool());
        QCOMPARE(dlg->property("items").toList().size(), 2);
        QVERIFY(shown("pager") && shown("neverButton"));
    }

    // Passt nur der Name, bietet der Dialog das Projekt an, wählt es aber nicht vor, und sagt es.
    void joinByNameOnlyIsNotPreset() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine, "ProjectCreateDialog { id: d; setup: m }"));
        QVERIFY(win);
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        const auto shown = [&](const char *n) { return child(dlg, n)->property("visible").toBool(); };
        QVariantMap p = proposal("group:geraet", "group", "geraet", 1, {"root-already-in-project"});
        p["joinProjectId"] = "p1";
        p["joinProjectName"] = "geraet";
        for (const bool nameOnly : {true, false}) {
            p["joinNameOnly"] = nameOnly;
            p["dirsElsewhere"] = nameOnly;
            mock->setProperty("items", QVariantList{p});
            QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, false)));
            QTRY_VERIFY(dlg->property("opened").toBool());
            QCOMPARE(dlg->property("joining").toBool(), !nameOnly);
            QCOMPARE(child(dlg, "joinCheck")->property("checked").toBool(), !nameOnly);
            QCOMPARE(shown("nameOnlyText"), nameOnly);
            QCOMPARE(shown("nameField"), nameOnly);
            QVERIFY(child(dlg, "joinCheck")->property("activeFocus").toBool() || !qobject_cast<QQuickWindow *>(win.data())->isActive());
            // Ein Verzeichnis in einem ANDEREN Projekt wird auch beim Hinzufügen genannt.
            dlg->setProperty("joinOn", true);
            QTRY_COMPARE(all(dlg, "occasion").size(), nameOnly ? 1 : 0);
            QVERIFY(QMetaObject::invokeMethod(dlg, "close"));
            QTRY_VERIFY(!dlg->property("visible").toBool());
        }
        // Hing das Ziel am Verzeichnis und passt jetzt nur noch der Name, hält der Dialog an und hakt ab.
        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, false)));
        QTRY_VERIFY(dlg->property("opened").toBool());
        QVERIFY(dlg->property("joining").toBool());
        p["joinNameOnly"] = true;
        mock->setProperty("items", QVariantList{p});
        QVERIFY(click(dlg, "createButton"));
        QVERIFY(dlg->property("visible").toBool() && !dlg->property("joining").toBool());
        QVERIFY(child(dlg, "errorText")->property("text").toString().startsWith(QStringLiteral("Zu diesem Projekt passt nur noch der Name.")));
        QCOMPARE(calls(mock), QStringList{});
    }

    // Passt der Vorschlag zu einem vorhandenen Projekt, geht er dorthin; ohne das Häkchen wie sonst.
    void joinsAnExistingProject() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine, "ProjectCreateDialog { id: d; setup: m }"));
        QVERIFY(win);
        auto *w = qobject_cast<QQuickWindow *>(win.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        QVariantMap p = proposal("group:geraet", "group", "geraet", 1, {"group-without-repo"});
        p["joinProjectId"] = "p1";
        p["joinProjectName"] = "<b>geraet</b>";
        mock->setProperty("items", QVariantList{p});
        QSignalSpy joined(dlg, SIGNAL(projectJoined(QString))), created(dlg, SIGNAL(projectCreated(QString)));

        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, false)));
        QTRY_VERIFY(dlg->property("opened").toBool());
        QCOMPARE(child(dlg, "headline")->property("text").toString(), QStringLiteral("Zu Projekt hinzufügen"));
        QVERIFY(child(dlg, "joinCheck")->property("text").toString().contains(QStringLiteral("„<b>geraet</b>“")));
        QVERIFY(!child(dlg, "nameField")->property("visible").toBool());
        QCOMPARE(all(dlg, "occasion").size(), 0);
        QCOMPARE(child(dlg, "createButton")->property("text").toString(), QStringLiteral("Hinzufügen"));
        QVERIFY(click(dlg, "createButton"));
        QTRY_VERIFY(!dlg->property("visible").toBool());
        QCOMPARE(calls(mock), QStringList{QStringLiteral("join p1 group:geraet [\"u1\"]")});
        QCOMPARE(joined.count(), 1);
        QCOMPARE(created.count(), 0);

        mock->setProperty("calls", QStringList{});
        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, false)));
        QTRY_VERIFY(dlg->property("opened").toBool());
        QObject *check = child(dlg, "joinCheck");
        QVERIFY(check->property("checked").toBool());
        QVERIFY(QMetaObject::invokeMethod(check, "toggle"));
        QVERIFY(QMetaObject::invokeMethod(check, "toggled"));
        QTRY_VERIFY(child(dlg, "nameField")->property("visible").toBool());
        QTRY_COMPARE(all(dlg, "occasion").size(), 1);
        QVERIFY(click(dlg, "createButton"));
        QTRY_COMPARE(created.count(), 1);
        QVERIFY(calls(mock).value(0).startsWith(QStringLiteral("accept group:geraet geraet QT n=6")));
    }

    // Der zweite Klick eines Doppelklicks: Der erste wurde abgelehnt, oder der Vorschlag war fort und ein anderer
    // steht da. Keiner der drei Knöpfe wirkt, auch die Funktion dahinter nicht; danach schon.
    void theSecondClickDoesNothing_data() {
        QTest::addColumn<QByteArray>("button");
        QTest::addColumn<QByteArray>("call");
        QTest::addColumn<QString>("done");
        QTest::newRow("anlegen") << QByteArray("createButton") << QByteArray("createProject") << "accept";
        QTest::newRow("spaeter") << QByteArray("laterButton") << QByteArray("later") << "postpone";
        QTest::newRow("nie") << QByteArray("neverButton") << QByteArray("never") << "reject";
    }
    void theSecondClickDoesNothing() {
        QFETCH(QByteArray, button);
        QFETCH(QByteArray, call);
        QFETCH(QString, done);
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine, "ProjectCreateDialog { id: d; setup: m }"));
        QVERIFY(win);
        QVERIFY(QTest::qWaitForWindowExposed(qobject_cast<QQuickWindow *>(win.data())));
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        mock->setProperty("items", QVariantList{proposal("group:Alpha", "group", "Alpha", 1), proposal("group:Beta", "group", "Beta", 1)});
        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, false)));
        QTRY_VERIFY(dlg->property("opened").toBool());
        QVERIFY(dialogsSettled(dlg));
        QObject *lock = dlg->property("settleLock").value<QObject *>();
        lock->setProperty("interval", 60000);   // sonst entschiede ein langsamer Rechner
        const auto count = [&] { return int(calls(mock).filter(done).size()); };
        for (const bool gone : {true, false}) {
            if (!gone && done != QLatin1String("accept")) break;   // nur das Anlegen lehnt der Kern ab
            if (gone) mock->setProperty("items", QVariantList{proposal("group:Beta", "group", "Beta", 1)});
            else { mock->setProperty("acceptAnswer", QStringLiteral("Das Kürzel ist vergeben.")); lock->setProperty("running", false); }
            const int before = count() + (gone ? 0 : 1);
            QVERIFY(QMetaObject::invokeMethod(child(dlg, button.constData()), "clicked"));
            QCOMPARE(count(), before);
            QVERIFY(!child(dlg, "errorText")->property("text").toString().isEmpty());
            QVERIFY2(!child(dlg, button.constData())->property("enabled").toBool(), "der Knopf ist sofort wieder frei");
            QVERIFY(QMetaObject::invokeMethod(dlg, call.constData()));
            QCOMPARE(count(), before);
            QVERIFY(dlg->property("visible").toBool());
        }
        mock->setProperty("acceptAnswer", QString());
        lock->setProperty("running", false);
        const int before = count();
        QVERIFY(QMetaObject::invokeMethod(child(dlg, button.constData()), "clicked"));
        QCOMPARE(count(), before + 1);
        QTRY_VERIFY(!dlg->property("visible").toBool());
    }

    // Schmales Fenster und sehr breite Zeichen: Die Knopftexte brechen um, statt über den Knopf zu laufen.
    void buttonTextsAreWhole_data() { buttonsStayWithLongMessages_data(); }
    void buttonTextsAreWhole() {
        QFETCH(QByteArray, dialog);
        const QFont before = QGuiApplication::font();
        const auto restore = qScopeGuard([&] { QGuiApplication::setFont(before); });
        QFont wide = before;
        wide.setLetterSpacing(QFont::AbsoluteSpacing, 14);
        QGuiApplication::setFont(wide);
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine, dialog + " { id: d; setup: m }"));
        QVERIFY(win);
        auto *w = qobject_cast<QQuickWindow *>(win.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        const bool project = dialog.startsWith("Project");
        mock->setProperty("items", QVariantList{proposal("group:Beta", "group", "Beta", 2, {})});
        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, project ? QVariant(true) : QVariant(QStringLiteral("/w/p")))));
        QTRY_VERIFY(dlg->property("opened").toBool());
        w->resize(300, 500);
        QTRY_COMPARE(w->width(), 300);
        QVERIFY(sceneStill(w));
        for (const char *n : project ? QList<const char *>{"neverButton", "laterButton", "createButton"} : QList<const char *>{"cancelButton", "runButton"}) {
            auto *b = qobject_cast<QQuickItem *>(child(dlg, n));
            QQuickItem *text = nullptr;
            for (QQuickItem *c : b->property("contentItem").value<QQuickItem *>()->childItems()) if (c->inherits("QQuickText")) text = c;
            QVERIFY(text);
            QVERIFY2(text->property("contentWidth").toReal() <= b->width() && text->property("contentHeight").toReal() <= b->height(),
                     qPrintable(QStringLiteral("%1: Text %2 x %3, Knopf %4 x %5").arg(QLatin1String(n)).arg(text->property("contentWidth").toReal())
                                    .arg(text->property("contentHeight").toReal()).arg(b->width()).arg(b->height())));
            const QRectF r = b->mapRectToScene(QRectF(0, 0, b->width(), b->height()));
            QVERIFY2(r.left() >= 8 && r.right() <= 292 && r.top() >= 0 && r.bottom() <= 492, n);
        }
    }

    // Mehrere Vorschläge blättern; Grenzfälle je ein Satz; viele Sitzungen scrollen, der
    // Dialog bleibt im Fenster.
    void pagerOccasionsManySessions() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine, "ProjectCreateDialog { id: d; setup: m }"));
        QVERIFY(win);
        QVERIFY(QTest::qWaitForWindowExposed(qobject_cast<QQuickWindow *>(win.data())));
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        const QStringList cases = {"root-shared-by-groups", "group-spans-repos", "group-without-repo",
                                 "repo-split-across-group", "root-already-in-project",
                                 "ungrouped-in-several-groups", "no-free-short-name"};
        mock->setProperty("items", QVariantList{proposal("root:/w/qt", "root", "QTmux", 40),
                                                proposal("group:Beta", "group", "Beta", 1, cases)});
        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, false)));
        QTRY_VERIFY(dlg->property("opened").toBool());
        QVERIFY(child(dlg, "pager")->property("visible").toBool());
        QObject *list = child(dlg, "sessionList");
        QTRY_VERIFY(list->property("contentHeight").toReal() > list->property("height").toReal());
        QVERIFY(list->property("interactive").toBool());
        QVERIFY(dlg->property("height").toReal() <= 600.0);
        QVERIFY(!child(dlg, "prevButton")->property("enabled").toBool());

        QVERIFY(click(dlg, "nextButton"));
        QCOMPARE(dlg->property("index").toInt(), 1);
        QCOMPARE(child(dlg, "nameField")->property("text").toString(), QStringLiteral("Beta"));
        QStringList texts;
        QTRY_COMPARE(all(dlg, "occasion").size(), cases.size());
        for (QObject *o : all(dlg, "occasion")) {
            const QString t = o->property("text").toString();
            QVERIFY2(t.size() > 10 && !texts.contains(t), qPrintable(t));   // jeder Fall eigener Satz
            texts << t;
        }
    }

    // Weg über das Menü: abgelehnte Vorschläge zurückholen, ein Verzeichnis ohne Vorschlag
    // (Ablehnung des Kerns als Satz, sonst wird es der angezeigte Vorschlag).
    void menuModeRejectedAndDirectory() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine, "ProjectCreateDialog { id: d; setup: m }"));
        QVERIFY(win);
        QVERIFY(QTest::qWaitForWindowExposed(qobject_cast<QQuickWindow *>(win.data())));
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        mock->setProperty("rejectedKeys", QStringList{QStringLiteral("group:Alt")});
        QSignalSpy choose(dlg, SIGNAL(chooseFolderRequested()));
        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, true)));
        QTRY_VERIFY(dlg->property("opened").toBool());
        QVERIFY(child(dlg, "emptyText")->property("visible").toBool());
        QVERIFY(child(dlg, "rejectedBox")->property("visible").toBool());
        QVERIFY(click(dlg, "otherDirButton"));
        QCOMPARE(choose.count(), 1);
        QTRY_VERIFY(child(dlg, "unrejectButton"));
        QVERIFY(click(dlg, "unrejectButton"));
        QTRY_VERIFY(!child(dlg, "rejectedBox")->property("visible").toBool());

        mock->setProperty("dirAnswer", QVariantMap{{"error", QStringLiteral("Dieses Verzeichnis gehört schon zum Projekt „X“.")},
                                                   {"projectId", "x"}, {"projectName", "X"}});
        QVERIFY(QMetaObject::invokeMethod(dlg, "useDirectory", Q_ARG(QVariant, QStringLiteral("/w/x"))));
        QCOMPARE(child(dlg, "errorText")->property("text").toString(),
                 QStringLiteral("Dieses Verzeichnis gehört schon zum Projekt „X“."));
        QVariantMap p = proposal("dir:/w/neu", "root", "neu", 0);
        p.insert("error", QString());
        mock->setProperty("dirAnswer", p);
        QVERIFY(QMetaObject::invokeMethod(dlg, "useDirectory", Q_ARG(QVariant, QStringLiteral("/w/neu"))));
        QCOMPARE(child(dlg, "nameField")->property("text").toString(), QStringLiteral("neu"));
        QVERIFY(!child(dlg, "errorText")->property("visible").toBool());
        QVERIFY(click(dlg, "createButton"));
        QCOMPARE(calls(mock), (QStringList{QStringLiteral("unreject group:Alt"),
                                           QStringLiteral("dir /w/x"), QStringLiteral("dir /w/neu"),
                                           QStringLiteral("dir /w/neu"),   // heutiger Stand vor dem Anlegen
                                           QStringLiteral("accept dir:/w/neu neu QT n=6 dirs=[\"/w/qt\",\"/w/qt-b\"] sessions=[]")}));
    }

    // Rollensatz: Plan beim Öffnen, Ausführen erst auf den Hauptknopf, dann warten (Esc schließt
    // nicht), ein fremdes Ergebnis ändert nichts, das passende schließt und meldet.
    void roleSetSuccess() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine, "RoleSetDialog { id: d; setup: m }"));
        QVERIFY(win);
        auto *w = qobject_cast<QQuickWindow *>(win.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        auto slot = [](int n, const QString &role, bool skipped) {
            return QVariantMap{{"slot", n}, {"role", role}, {"roleName", role}, {"agent", "claude"},
                               {"model", n == 0 ? QString() : QStringLiteral("opus")},
                               {"title", role}, {"line", "claude"}, {"extraArgs", ""}, {"skipped", skipped}};
        };
        mock->setProperty("plan", QVariantMap{
            {"dir", "/w/p"}, {"projectExists", false}, {"name", "p"}, {"shortName", "PP"},
            {"executable", true}, {"fingerprint", "f1"},
            {"sessions", QVariantList{slot(0, "Coordinator", false), slot(1, "Reviewer", false),
                                      slot(2, "Tester", true)}},
            {"issues", QVariantList{QVariantMap{{"kind", "x"}, {"slot", 2}, {"text", QStringLiteral("Grund.")},
                                                {"blocking", false}}}}});
        QSignalSpy created(dlg, SIGNAL(roleSetCreated(QString,int)));
        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, QStringLiteral("/w/p"))));
        QTRY_VERIFY(dlg->property("opened").toBool());
        QCOMPARE(calls(mock), QStringList{QStringLiteral("plan /w/p")});
        QTRY_COMPARE(all(dlg, "slotNote").size(), 3);
        QTRY_VERIFY(child(dlg, "nameField")->property("width").toReal() > 300.0);
        QCOMPARE(child(dlg, "shortColumn")->property("width").toReal(), shortWidth(dlg));
        bool skipShown = false;
        for (QObject *n : all(dlg, "slotNote"))
            skipShown |= n->property("text").toString() == QStringLiteral("Wird übersprungen: Grund.");
        QVERIFY(skipShown);
        // Enter im Verzeichnisfeld plant nur neu, führt nicht aus.
        QTRY_VERIFY(child(dlg, "dirField")->property("activeFocus").toBool());
        QTest::keyClick(w, Qt::Key_Return);
        QCOMPARE(calls(mock).size(), 2);
        QCOMPARE(calls(mock).last(), QStringLiteral("plan /w/p"));

        QVERIFY(click(dlg, "runButton"));
        QCOMPARE(calls(mock).last(), QStringLiteral("exec /w/p f1 p PP"));
        QVERIFY(dlg->property("busy").toBool());
        QVERIFY(child(dlg, "busyText")->property("visible").toBool());
        QVERIFY(!child(dlg, "runButton")->property("enabled").toBool());
        QTest::keyClick(w, Qt::Key_Escape);
        QVERIFY(dlg->property("visible").toBool());
        const QVariant other = QVariantMap{{"ok", true}, {"projectId", "anders"}};
        const QVariant mine = QVariantMap{{"ok", true}, {"projectId", "p1"}};
        QVERIFY(QMetaObject::invokeMethod(mock, "roleSetPlaced", Q_ARG(QVariant, other)));
        QVERIFY(dlg->property("busy").toBool());
        QVERIFY(QMetaObject::invokeMethod(mock, "roleSetPlaced", Q_ARG(QVariant, mine)));
        QCOMPARE(created.count(), 1);
        QCOMPARE(created.at(0), (QVariantList{QStringLiteral("p"), 3}));
        QTRY_VERIFY(!dlg->property("visible").toBool());
    }

    // Gehaltenes Enter führt den Rollensatz höchstens einmal aus: Scheitert er und zeigt der Dialog einen neuen
    // Plan, startet keine Wiederholung diesen, auch nicht nach der Sperrzeit. Ebenso der zweite Klick eines
    // Doppelklicks.
    void aNewPlanIsNotRunByHolding_data() {
        QTest::addColumn<bool>("key");
        QTest::newRow("enter-gehalten") << true;
        QTest::newRow("doppelklick") << false;
    }
    void aNewPlanIsNotRunByHolding() {
        QFETCH(bool, key);
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine, "RoleSetDialog { id: d; setup: m }"));
        QVERIFY(win);
        auto *w = qobject_cast<QQuickWindow *>(win.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        if (key) NEEDS_ACTIVE_WINDOW(w);
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        QVariantMap plan{{"dir", "/w/p"}, {"projectExists", false}, {"name", "P"}, {"shortName", "PP"}, {"executable", true},
                         {"fingerprint", "f1"}, {"sessions", QVariantList{}}, {"issues", QVariantList{}}};
        mock->setProperty("plan", plan);
        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, QStringLiteral("/w/p"))));
        QTRY_VERIFY(dlg->property("opened").toBool());
        qobject_cast<QQuickItem *>(child(dlg, "nameField"))->forceActiveFocus(Qt::TabFocusReason);
        QVERIFY(dialogsSettled(dlg));
        plan.insert("fingerprint", "f2");   // inzwischen gilt ein anderer Plan
        mock->setProperty("plan", plan);
        mock->setProperty("execAnswer", QVariantMap{{"ok", false}, {"error", QStringLiteral("Der Plan hat sich geändert.")}});
        const auto runs = [&] { return int(calls(mock).filter(QRegularExpression(QStringLiteral("^exec "))).size()); };
        const auto press = [&](bool repeat) { qt_handleKeyEvent(w, QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"), repeat); };
        if (key) press(false);
        else QVERIFY(click(dlg, "runButton"));
        QCOMPARE(runs(), 1);
        if (key) {
            for (int i = 0; i < 5; ++i) press(true);
            QVERIFY(dialogsSettled(dlg));
            for (int i = 0; i < 5; ++i) press(true);
            QTest::keyRelease(w, Qt::Key_Return);
        } else {
            // Der Knopf ist gesperrt, und auch der Weg dahinter tut nichts.
            QVERIFY(!child(dlg, "runButton")->property("enabled").toBool());
            QVERIFY(QMetaObject::invokeMethod(dlg, "execute"));
        }
        QCOMPARE(runs(), 1);
        QVERIFY(click(dlg, "runButton"));
        QCOMPARE(runs(), 2);
        QCOMPARE(calls(mock).filter(QRegularExpression(QStringLiteral("^exec "))).last(), QStringLiteral("exec /w/p f2 P PP"));
    }

    // Rollensatz: blockierender Befund sperrt; Ablehnung beim Ausführen und Rücknahme nach dem
    // Warten stehen im Klartext, der Dialog bleibt offen und schließt selbst nichts.
    void roleSetFailures() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine, "RoleSetDialog { id: d; setup: m }"));
        QVERIFY(win);
        QVERIFY(QTest::qWaitForWindowExposed(qobject_cast<QQuickWindow *>(win.data())));
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        QVariantMap plan{{"dir", "/w/p"}, {"projectExists", true}, {"name", "P"}, {"shortName", "PP"},
                         {"executable", false}, {"fingerprint", "f1"}, {"sessions", QVariantList{}},
                         {"issues", QVariantList{QVariantMap{{"kind", "k"}, {"slot", -1},
                                                             {"text", QStringLiteral("Sperre.")}, {"blocking", true}}}}};
        mock->setProperty("plan", plan);
        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, QStringLiteral("/w/p"))));
        QTRY_VERIFY(dlg->property("opened").toBool());
        QVERIFY(!child(dlg, "runButton")->property("enabled").toBool());
        QVERIFY(child(dlg, "existingText")->property("visible").toBool());
        QTRY_VERIFY(child(dlg, "blockingText"));
        QCOMPARE(child(dlg, "blockingText")->property("text").toString(), QStringLiteral("Sperre."));

        plan.insert("executable", true);
        plan.insert("issues", QVariantList{});
        mock->setProperty("plan", plan);
        QVERIFY(QMetaObject::invokeMethod(dlg, "replan", Q_ARG(QVariant, false)));
        mock->setProperty("execAnswer", QVariantMap{{"ok", false}, {"error", QStringLiteral("Zeile 2 scheiterte; zurückgenommen.")}});
        QVERIFY(click(dlg, "runButton"));
        QCOMPARE(child(dlg, "errorText")->property("text").toString(),
                 QStringLiteral("Zeile 2 scheiterte; zurückgenommen."));
        QVERIFY(!dlg->property("busy").toBool());
        QVERIFY(dlg->property("visible").toBool());

        mock->setProperty("execAnswer", QVariantMap{{"ok", true}, {"projectId", "p1"}, {"sessions", QVariantList{}}});
        QVERIFY(click(dlg, "runButton"));
        QVERIFY(dlg->property("busy").toBool());
        const QVariant failed = QVariantMap{{"ok", false}, {"projectId", "p1"}, {"rolledBack", true},
                                            {"projectKept", true}, {"error", QStringLiteral("Kein Fenster.")}};
        QVERIFY(QMetaObject::invokeMethod(mock, "roleSetPlaced", Q_ARG(QVariant, failed)));
        QVERIFY(!dlg->property("busy").toBool());
        QVERIFY(dlg->property("visible").toBool());
        QCOMPARE(child(dlg, "errorText")->property("text").toString(),
                 QStringLiteral("Kein Fenster."));
        for (const QString &c : calls(mock)) QVERIFY2(!c.startsWith(QLatin1String("close")), qPrintable(c));
    }

    // Tab und Backtab wandern durch die Felder beider Dialoge (unter macOS springt Tab nach der
    // Vorgabe des Systems nur zwischen Textfeldern; Knöpfe erreicht man dort mit Tab nur bei
    // eingeschalteter Tastatursteuerung). Der Fokus bleibt im Dialog.
    // Rollensatz für eine Familie: Vorgabe ist das gemeinsame Elternverzeichnis, ausgeführt wird der
    // gezeigte Plan, und fertig ist er erst mit dem Signal für DIESE Familie.
    void familySet() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine, "RoleSetDialog { id: d; setup: m }"));
        QVERIFY(win);
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        mock->setProperty("familyPlan", QVariantMap{
            {"dir", "/w"}, {"suggestedDir", "/w"}, {"familyId", "f1"}, {"projectExists", false}, {"name", "Planname"}, {"shortName", ""},
            {"family", "Werk"}, {"executable", true}, {"fingerprint", "ff"},
            {"sessions", QVariantList{QVariantMap{{"slot", 0}, {"role", "meta-coordinator"}, {"roleName", "Meta-Coordinator"}, {"agent", "claude"},
                                                  {"model", "opus"}, {"title", "M"}, {"line", "claude --model opus"}, {"extraArgs", ""}, {"skipped", false}}}},
            {"issues", QVariantList{QVariantMap{{"kind", "home-or-root"}, {"slot", -1}, {"text", "Hinweis"}, {"blocking", false}}}}});
        QSignalSpy family(dlg, SIGNAL(familySetCreated(QString,int))), project(dlg, SIGNAL(roleSetCreated(QString,int)));
        QVERIFY(QMetaObject::invokeMethod(dlg, "startFamily", Q_ARG(QVariant, QStringLiteral("f1"))));
        QTRY_VERIFY(dlg->property("opened").toBool());
        QCOMPARE(child(dlg, "dirField")->property("text").toString(), QStringLiteral("/w"));
        QVERIFY(!child(dlg, "nameField")->parent()->property("visible").toBool() || !qobject_cast<QQuickItem *>(child(dlg, "nameField"))->isVisible());
        QTRY_VERIFY(child(dlg, "planHint") && child(dlg, "planHint")->property("text").toString() == QStringLiteral("Hinweis"));
        QVERIFY(click(dlg, "runButton"));
        QVERIFY(calls(mock).contains(QStringLiteral("famexec f1 /w ff")));
        QVERIFY(dlg->property("busy").toBool());
        QVERIFY(QMetaObject::invokeMethod(mock, "roleSetPlaced", Q_ARG(QVariant, (QVariantMap{{"ok", true}, {"familyId", "f2"}}))));
        QVERIFY(dlg->property("busy").toBool());   // eine andere Familie
        QVERIFY(QMetaObject::invokeMethod(mock, "roleSetPlaced", Q_ARG(QVariant, (QVariantMap{{"ok", true}, {"familyId", "f1"}}))));
        QTRY_VERIFY(!dlg->property("visible").toBool());
        QCOMPARE(family.size(), 1);
        QCOMPARE(family.first().at(0).toString(), QStringLiteral("Werk"));
        QCOMPARE(project.size(), 0);
        // Danach wieder für ein Verzeichnis: nichts von der Familie bleibt hängen.
        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, QStringLiteral("/w/p"))));
        QVERIFY(calls(mock).last() == QStringLiteral("plan /w/p"));
    }

    // Die Startzeile steht im Plan, ungekürzt, auch wenn die Zusatzoptionen mit dem Modellwort enden; ohne sie bleibt sie weg.
    void extraOptionsAreShownBeforeTheStart() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine, "RoleSetDialog { id: d; setup: m }"));
        QVERIFY(win);
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        const QString extra = QStringLiteral("claude --model opus --option-") + QString(80, QLatin1Char('x'));
        const auto slot = [](int n, const QString &model, const QString &line, const QString &extraArgs = {}) {
            return QVariantMap{{"slot", n}, {"role", "tester"}, {"roleName", "Tester"}, {"agent", "claude"}, {"model", model},
                               {"title", "T"}, {"line", line}, {"extraArgs", extraArgs}, {"skipped", false}};
        };
        mock->setProperty("plan", QVariantMap{{"dir", "/w/p"}, {"projectExists", false}, {"name", "p"}, {"shortName", "PP"},
            {"executable", true}, {"fingerprint", "f1"}, {"issues", QVariantList{}},
            {"sessions", QVariantList{slot(0, "opus", "claude --model opus"), slot(1, "opus", extra, "--option-x"),
                                      slot(2, "opus", "claude --model opus --z opus", "--z opus"), slot(3, "", "claude --y", "--y")}}});
        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, QStringLiteral("/w/p"))));
        QTRY_COMPARE(all(dlg, "slotLine").size(), 4);
        const QList<QObject *> lines = all(dlg, "slotLine");
        QTRY_VERIFY(!lines[0]->property("visible").toBool());
        for (int i = 1; i < 4; ++i) QVERIFY(lines[i]->property("visible").toBool());
        // Der Hinweis oben steht auch dann im Bild, wenn die Zeile selbst erst hinuntergerollt sichtbar wird.
        QVERIFY(child(dlg, "extraHint")->property("visible").toBool());
        QVERIFY(lines[2]->property("text").toString().endsWith(QStringLiteral("claude --model opus --z opus")));
        QVERIFY(lines[1]->property("text").toString().endsWith(extra));
        QVERIFY(!lines[1]->property("truncated").toBool());
        // Eine übersprungene Zeile startet nichts, für sie allein gibt es keinen Hinweis.
        QVariantMap skipped = slot(0, "opus", "claude --model opus --y", "--y");
        skipped["skipped"] = true;
        QVariantMap plan = mock->property("plan").toMap();
        plan["sessions"] = QVariantList{skipped, slot(1, "opus", "claude --model opus")};
        mock->setProperty("plan", plan);
        QVERIFY(QMetaObject::invokeMethod(dlg, "replan", Q_ARG(QVariant, false)));
        QTRY_VERIFY(!child(dlg, "extraHint")->property("visible").toBool());
        // Abgelehnte Zusatzoptionen: Die Angabe selbst steht da (in `line` fehlt sie) und der Grund des Kerns.
        QVariantMap refused = slot(0, "opus", "claude --model opus", "--a $(id)");
        refused["skipped"] = true;
        plan["sessions"] = QVariantList{refused, slot(1, "opus", "claude --model opus")};
        plan["issues"] = QVariantList{QVariantMap{{"kind", "bad-extra-args"}, {"slot", 0}, {"text", "Grund des Kerns."}, {"blocking", false}}};
        mock->setProperty("plan", plan);
        QVERIFY(QMetaObject::invokeMethod(dlg, "replan", Q_ARG(QVariant, false)));
        QTRY_COMPARE(all(dlg, "slotLine").value(0)->property("text").toString(), QStringLiteral("Zusätzliche Optionen: --a $(id)"));
        QVERIFY(all(dlg, "slotLine").first()->property("visible").toBool());
        QCOMPARE(all(dlg, "slotNote").first()->property("text").toString(), QStringLiteral("Wird übersprungen: Grund des Kerns."));
    }

    void tabMovesThroughFields() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine,
            "ProjectCreateDialog { id: d; setup: m }\n"
            "  RoleSetDialog { id: r; objectName: \"roleDlg\"; setup: m }\n"
            "  property alias roleDlg: r"));
        QVERIFY(win);
        auto *w = qobject_cast<QQuickWindow *>(win.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        NEEDS_ACTIVE_WINDOW(w);
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        mock->setProperty("items", QVariantList{proposal("root:/w/qt", "root", "QTmux", 2)});
        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, false)));
        QTRY_VERIFY(child(dlg, "nameField")->property("activeFocus").toBool());
        QTest::keyClick(w, Qt::Key_Tab);
        QTRY_VERIFY(child(dlg, "shortField")->property("activeFocus").toBool());
        QTest::keyClick(w, Qt::Key_Backtab);
        QTRY_VERIFY(child(dlg, "nameField")->property("activeFocus").toBool());
        QVERIFY(dlg->property("visible").toBool());
        QTest::keyClick(w, Qt::Key_Escape);
        QTRY_VERIFY(!dlg->property("visible").toBool());

        QObject *rd = win->property("roleDlg").value<QObject *>();
        mock->setProperty("plan", QVariantMap{
            {"dir", "/w/p"}, {"projectExists", false}, {"name", "p"}, {"shortName", "PP"},
            {"executable", true}, {"fingerprint", "f1"}, {"sessions", QVariantList{}}, {"issues", QVariantList{}}});
        QVERIFY(QMetaObject::invokeMethod(rd, "start", Q_ARG(QVariant, QStringLiteral("/w/p"))));
        QTRY_VERIFY(child(rd, "dirField")->property("activeFocus").toBool());
        // Bis zum nächsten Textfeld höchstens drei Schritte (dazwischen ggf. „Auswählen …“).
        for (int i = 0; i < 3 && !child(rd, "nameField")->property("activeFocus").toBool(); ++i)
            QTest::keyClick(w, Qt::Key_Tab);
        QTRY_VERIFY(child(rd, "nameField")->property("activeFocus").toBool());
        QTest::keyClick(w, Qt::Key_Tab);
        QTRY_VERIFY(child(rd, "shortField")->property("activeFocus").toBool());
        QVERIFY(rd->property("visible").toBool());
    }

    // Fokus zurück in den offenen Dialog: Ein Fenster, das währenddessen entsteht oder
    // verschwindet, legt den Fokus ins Terminal (hier ein Feld außerhalb). Der Dialog holt ihn sofort
    // zurück; auch beim Warten kommt dort kein Tastendruck an. Ein Popup darüber behält ihn.
    void focusComesBack() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine,
            "RoleSetDialog { id: d; setup: m }\n"
            "  ProjectCreateDialog { id: p; objectName: \"projectDlg\"; setup: m }\n"
            "  property int outsideKeys: 0\n"
            "  TextInput { id: outside; objectName: \"outside\"; width: 50; height: 20\n"
            "    Keys.onPressed: (e) => { outsideKeys++; e.accepted = false } }\n"
            "  Popup { id: over; objectName: \"over\"; focus: true; width: 60; height: 30\n"
            "    TextInput { objectName: \"overField\"; width: 50; height: 20 } }\n"
            "  property alias outside: outside\n  property alias projectDlg: p\n  property alias over: over"));
        QVERIFY(win);
        auto *w = qobject_cast<QQuickWindow *>(win.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        NEEDS_ACTIVE_WINDOW(w);
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        auto *outside = win->property("outside").value<QQuickItem *>();
        QVERIFY(outside);
        mock->setProperty("plan", QVariantMap{
            {"dir", "/w/p"}, {"projectExists", false}, {"name", "p"}, {"shortName", "PP"},
            {"executable", true}, {"fingerprint", "f1"},
            {"sessions", QVariantList{QVariantMap{{"slot", 0}, {"role", "Coordinator"}, {"roleName", "Coordinator"},
                                                  {"agent", "claude"}, {"model", "opus"}, {"title", "C"},
                                                  {"line", "claude"}, {"extraArgs", ""}, {"skipped", false}}}},
            {"issues", QVariantList{}}});
        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, QStringLiteral("/w/p"))));
        QTRY_VERIFY(dlg->property("opened").toBool());
        QObject *dirField = child(dlg, "dirField");
        QTRY_VERIFY(dirField->property("activeFocus").toBool());
        outside->forceActiveFocus();
        QTRY_VERIFY(dirField->property("activeFocus").toBool());

        // Beim Warten: Der Fokus wird nach außen gelegt (wie von einem neuen Fenster), aber kein
        // Tastendruck kommt dort an. Enter und Esc lösen im Dialog nichts aus.
        QVERIFY(click(dlg, "runButton"));
        QVERIFY(dlg->property("busy").toBool());
        const int before = int(calls(mock).size());
        outside->setProperty("text", QString());
        outside->forceActiveFocus();
        QTest::keyClick(w, 'y');
        QTest::keyClick(w, Qt::Key_Return);
        QTest::keyClick(w, Qt::Key_Escape);
        QCOMPARE(outside->property("text").toString(), QString());
        QCOMPARE(win->property("outsideKeys").toInt(), 0);
        QVERIFY(dlg->property("visible").toBool());
        QCOMPARE(int(calls(mock).size()), before);
        // Gegenprobe des Messwegs: Ohne offenen Dialog kommen Tasten dort an (unten).
        const QVariant failed = QVariantMap{{"ok", false}, {"projectId", "p1"}, {"rolledBack", true},
                                            {"error", QStringLiteral("Zurückgenommen.")}};
        QVERIFY(QMetaObject::invokeMethod(mock, "roleSetPlaced", Q_ARG(QVariant, failed)));
        QTRY_VERIFY(dirField->property("activeFocus").toBool());
        QTest::keyClick(w, Qt::Key_Escape);
        QTRY_VERIFY(!dlg->property("visible").toBool());
        outside->forceActiveFocus();
        QTest::keyClick(w, 'y');
        QCOMPARE(outside->property("text").toString(), QStringLiteral("y"));
        QVERIFY(win->property("outsideKeys").toInt() > 0);
        outside->setProperty("text", QString());

        // Projektdialog: Fokus zurück ins Namensfeld; ein Popup darüber behält seinen Fokus.
        QObject *pd = win->property("projectDlg").value<QObject *>();
        mock->setProperty("items", QVariantList{proposal("root:/w/qt", "root", "qt", 1)});
        QVERIFY(QMetaObject::invokeMethod(pd, "start", Q_ARG(QVariant, false)));
        QTRY_VERIFY(pd->property("opened").toBool());
        QObject *nameField = child(pd, "nameField");
        QTRY_VERIFY(nameField->property("activeFocus").toBool());
        outside->forceActiveFocus();
        QTest::keyClick(w, 'z');
        QCOMPARE(outside->property("text").toString(), QString());
        QTRY_VERIFY(nameField->property("activeFocus").toBool());
        QObject *over = win->property("over").value<QObject *>();
        QVERIFY(QMetaObject::invokeMethod(over, "open"));
        QTRY_VERIFY(over->property("opened").toBool());
        QQuickItem *overField = nullptr;
        for (QObject *o : all(over, "overField")) overField = qobject_cast<QQuickItem *>(o);
        if (!overField) overField = over->findChild<QQuickItem *>(QStringLiteral("overField"));
        QVERIFY(overField);
        overField->forceActiveFocus();
        QTest::qWait(50);
        QVERIFY(overField->hasActiveFocus());
    }

    // Niedriges Fenster (S5): Die Knopfzeile bleibt ganz im Fenster, der Inhalt darüber rollt, und
    // was den Fokus bekommt, rollt in Sicht. Auch mit breiteren Zeichen (+50 %, statt einer großen
    // Schrift: die Dialoge setzen ihre Größe fest). Läuft auch ohne Schriften (Windows-Runner).
    void buttonsStayVisibleInALowWindow_data() {
        QTest::addColumn<QByteArray>("dialog");
        QTest::addColumn<bool>("wide");
        for (const bool wide : {false, true}) {
            QTest::newRow(wide ? "Projekt, breite Zeichen" : "Projekt") << QByteArray("ProjectCreateDialog") << wide;
            QTest::newRow(wide ? "Rollensatz, breite Zeichen" : "Rollensatz") << QByteArray("RoleSetDialog") << wide;
        }
    }
    void buttonsStayVisibleInALowWindow() {
        QFETCH(QByteArray, dialog);
        QFETCH(bool, wide);
        const QFont before = QGuiApplication::font();
        if (wide) {
            QFont f = before;
            f.setLetterSpacing(QFont::PercentageSpacing, 150);
            QGuiApplication::setFont(f);
        }
        const auto done = qScopeGuard([&] { QGuiApplication::setFont(before); });
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine, dialog + " { id: d; setup: m }"));
        QVERIFY(win);
        auto *w = qobject_cast<QQuickWindow *>(win.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        NEEDS_ACTIVE_WINDOW(w);
        w->resize(360, 420);
        QTRY_COMPARE(w->height(), 420);
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        const bool project = dialog.startsWith("Project");
        mock->setProperty("items", QVariantList{proposal("group:Beta", "group", "Beta", 12,
                                                         {"root-shared-by-groups", "group-spans-repos", "group-without-repo"})});
        mock->setProperty("rejectedKeys", QStringList{"group:A", "group:B", "group:C"});
        QVariantList slots_;
        for (int i = 0; i < 8; ++i)
            slots_ << QVariantMap{{"slot", i}, {"role", "worker"}, {"roleName", "Worker"}, {"agent", "claude"}, {"model", "opus"},
                                  {"title", "W"}, {"line", "claude"}, {"extraArgs", ""}, {"skipped", false}};
        mock->setProperty("plan", QVariantMap{{"dir", "/w/p"}, {"projectExists", false}, {"name", "p"}, {"shortName", "PP"},
            {"executable", true}, {"fingerprint", "f1"}, {"sessions", slots_}, {"issues", QVariantList{}}});
        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, project ? QVariant(true) : QVariant(QStringLiteral("/w/p")))));
        QTRY_VERIFY(dlg->property("opened").toBool());
        auto *body = qobject_cast<QQuickItem *>(child(dlg, "body"));
        QTRY_VERIFY(body && body->property("interactive").toBool());          // es ist wirklich zu niedrig
        const QRectF window(0, 0, w->width(), w->height());
        const auto sceneOf = [](QObject *o) { auto *i = qobject_cast<QQuickItem *>(o); return i->mapRectToScene(QRectF(0, 0, i->width(), i->height())); };
        const QStringList buttons = project ? QStringList{"neverButton", "laterButton", "createButton"} : QStringList{"cancelButton", "runButton"};
        for (const QString &b : buttons) {
            QTRY_VERIFY2(window.contains(sceneOf(child(dlg, b.toLatin1().constData()))), qPrintable(b));
            QVERIFY2(sceneOf(child(dlg, b.toLatin1().constData())).top() >= sceneOf(body).bottom(), qPrintable(b));
        }
        // Die Bildlaufleiste steht rechts neben dem Inhalt, im Rand des Dialogs und so hoch wie er.
        const QRectF bar = sceneOf(child(dlg, "bodyScrollBar")), area = sceneOf(body);
        QVERIFY(qobject_cast<QQuickItem *>(child(dlg, "bodyScrollBar"))->isVisible());
        QVERIFY(bar.left() >= area.right() && bar.right() <= area.right() + 20);
        QVERIFY(qAbs(bar.top() - area.top()) < 1.0 && qAbs(bar.height() - area.height()) < 1.0);
        QVERIFY(body->height() >= 40);                                        // und vom Inhalt sieht man etwas
        // Fokus auf ein Feld unterhalb des Sichtbaren und zurück nach oben.
        auto *low = qobject_cast<QQuickItem *>(child(dlg, project ? "otherDirButton" : "shortField"));
        auto *high = qobject_cast<QQuickItem *>(child(dlg, project ? "nameField" : "dirField"));
        for (QQuickItem *it : {low, high, low}) {
            it->forceActiveFocus(Qt::TabFocusReason);
            // Die Höhe gilt überall. Die Breite nur mit echten Schriften: Knopftexte kürzen nie, und
            // mit Kästchen statt Zeichen ist einer breiter als dieses 360 px schmale Fenster.
            QTRY_VERIFY2(sceneOf(it).top() >= sceneOf(body).top() - 1 && sceneOf(it).bottom() <= sceneOf(body).bottom() + 1,
                         qPrintable(it->objectName()));
            if (qtmux_test::realFonts())
                QVERIFY2(sceneOf(body).adjusted(-3, -1, 3, 1).contains(sceneOf(it)), qPrintable(it->objectName()));
        }
    }

    // Sehr niedriges Fenster und eine lange Meldung: Die Knöpfe bleiben trotzdem im Bild.
    void buttonsStayWithLongMessages_data() {
        QTest::addColumn<QByteArray>("dialog");
        QTest::newRow("Projekt") << QByteArray("ProjectCreateDialog");
        QTest::newRow("Rollensatz") << QByteArray("RoleSetDialog");
    }
    void buttonsStayWithLongMessages() {
        QFETCH(QByteArray, dialog);
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine, dialog + " { id: d; setup: m }"));
        QVERIFY(win);
        auto *w = qobject_cast<QQuickWindow *>(win.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        const bool project = dialog.startsWith("Project");
        mock->setProperty("items", QVariantList{proposal("group:Beta", "group", "Beta", 2, {})});
        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, project ? QVariant(true) : QVariant(QStringLiteral("/w/p")))));
        QTRY_VERIFY(dlg->property("opened").toBool());
        QStringList five;
        for (int i = 1; i <= 5; ++i) five << QStringLiteral("Folge %1: Ein offener Auftrag verliert mit dieser Änderung seinen Prüfer und wartet.").arg(i);
        dlg->setProperty("errorText", five.join(QLatin1Char('\n')));
        w->resize(560, 220);
        QTRY_COMPARE(w->height(), 220);
        const QStringList buttons = project ? QStringList{"neverButton", "laterButton", "createButton"} : QStringList{"cancelButton", "runButton"};
        for (const QString &n : buttons) {
            auto *b = qobject_cast<QQuickItem *>(child(dlg, n.toLatin1().constData()));
            const auto bottom = [&] { return b->mapToScene(QPointF(0, b->height())).y(); };
            QTRY_VERIFY2(bottom() <= 220 - 8 && bottom() - b->height() >= 0, qPrintable(QStringLiteral("%1 endet bei %2").arg(n).arg(bottom())));
        }
        // Von der Meldung sieht man den Anfang; mit Bild ab und Bild auf auch den Rest.
        auto *area = qobject_cast<QQuickItem *>(child(dlg, "messages"));
        auto *text = qobject_cast<QQuickItem *>(child(dlg, "errorText"));
        QVERIFY(area && text);
        const auto top = [&] { return text->mapToItem(area, QPointF(0, 0)).y(); };
        QTRY_VERIFY(area->property("interactive").toBool());
        QVERIFY2(area->height() >= 28 && qAbs(top()) < 1, qPrintable(QStringLiteral("%1 px, beginnt bei %2").arg(area->height()).arg(top())));
        NEEDS_ACTIVE_WINDOW(w);
        for (int i = 0; i < 20; ++i) QTest::keyClick(w, Qt::Key_PageDown);
        QTRY_VERIFY2(qAbs(top() + text->height() - area->height()) < 1, "Bild ab erreicht das Ende der Meldung nicht");
        for (int i = 0; i < 20; ++i) QTest::keyClick(w, Qt::Key_PageUp);
        QTRY_VERIFY(qAbs(top()) < 1);
    }

    // Kam seit dem Vorschlag etwas dazu, legt der erste Klick nichts an und sagt es. Der Satz steht auch
    // im niedrigen Fenster im Bild, sonst legte ein zweiter Klick ungesehen an.
    void aChangeIsSeenBeforeTheSecondClick() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine, "ProjectCreateDialog { id: d; setup: m }"));
        QVERIFY(win);
        auto *w = qobject_cast<QQuickWindow *>(win.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        w->resize(560, 220);
        QTRY_COMPARE(w->height(), 220);
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        mock->setProperty("items", QVariantList{proposal("group:Beta", "group", "Beta", 2, {})});
        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, false)));
        QTRY_VERIFY(dlg->property("opened").toBool());
        mock->setProperty("items", QVariantList{proposal("group:Beta", "group", "Beta", 3, {})});
        QVERIFY(click(dlg, "createButton"));
        QVERIFY(calls(mock).filter(QStringLiteral("accept")).isEmpty());
        auto *text = qobject_cast<QQuickItem *>(child(dlg, "errorText"));
        QVERIFY(text && text->property("text").toString().contains(QStringLiteral("Neu und nicht angehakt")));
        // Sichtbar ist, was in jeder beschneidenden Fläche darüber liegt.
        const auto seen = [&] {
            QRectF r = text->mapRectToScene(QRectF(0, 0, text->width(), text->height()));
            for (QQuickItem *p = text->parentItem(); p; p = p->parentItem())
                if (p->clip()) r = r.intersected(p->mapRectToScene(QRectF(0, 0, p->width(), p->height())));
            return r.intersected(QRectF(0, 0, w->width(), w->height())).height();
        };
        QTest::qWait(50);
        qInfo() << "von der Meldung sichtbar:" << seen() << "von" << text->height() << "px";
        QTRY_VERIFY2(seen() >= 28 || seen() >= text->height() - 1, qPrintable(QStringLiteral("nur %1 px der Meldung im Bild").arg(seen())));
    }

    // Lange Liste (S6): Tab erreicht jedes Häkchen, auch weit unterhalb des Sichtbaren, und die Liste
    // rollt mit, sodass die Zeile mit dem Fokusring zu sehen ist.
    void tabReachesEveryRow() {
        // macOS springt nach der Vorgabe des Systems nur zwischen Textfeldern; hier zu allem.
        const Qt::TabFocusBehavior was = QGuiApplication::styleHints()->tabFocusBehavior();
        QGuiApplication::styleHints()->setTabFocusBehavior(Qt::TabFocusAllControls);
        const auto done = qScopeGuard([&] { QGuiApplication::styleHints()->setTabFocusBehavior(was); });
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine, "ProjectCreateDialog { id: d; setup: m }"));
        QVERIFY(win);
        auto *w = qobject_cast<QQuickWindow *>(win.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        NEEDS_ACTIVE_WINDOW(w);
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        const int n = 60;
        mock->setProperty("items", QVariantList{proposal("root:/w/qt", "root", "QTmux", n)});
        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, false)));
        QTRY_VERIFY(child(dlg, "nameField")->property("activeFocus").toBool());
        QTRY_COMPARE(all(dlg, "sessionCheck").size(), n);
        auto *list = qobject_cast<QQuickItem *>(child(dlg, "sessionList"));
        QSet<int> reached;
        for (int i = 0; i < n + 20 && reached.size() < n; ++i) {
            QTest::keyClick(w, Qt::Key_Tab);
            QQuickItem *f = w->activeFocusItem();
            QVERIFY(f);
            if (f->objectName() != QLatin1String("sessionCheck")) continue;
            const int row = f->property("row").toInt();
            reached << row;
            const QRectF r = f->mapRectToItem(list, QRectF(0, 0, f->width(), f->height()));
            QVERIFY2(r.top() >= -0.5 && r.bottom() <= list->height() + 0.5, qPrintable(QStringLiteral("Zeile %1").arg(row)));
        }
        QCOMPARE(int(reached.size()), n);
        // Die Bildlaufleiste liegt neben den Zeilen, nicht darüber.
        QVERIFY(all(dlg, "sessionCheck").first()->property("width").toReal() <= list->width() - 10);
    }

    // Maße: Das Kürzel-Feld ragt auch englisch nicht über den Inhalt; in einem schmalen Fenster
    // wird der Dialog schmaler; viele Grenzfälle und abgelehnte Vorschläge scrollen, die Knöpfe
    // bleiben im Fenster; der Tastaturfokus ist an einem angehakten Kästchen zu sehen.
    void sizesAndFocusRing() {
        QTranslator en;
        QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)));
        QCoreApplication::installTranslator(&en);
        const auto done = qScopeGuard([&] { QCoreApplication::removeTranslator(&en); });
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine, "ProjectCreateDialog { id: d; setup: m }"));
        QVERIFY(win);
        auto *w = qobject_cast<QQuickWindow *>(win.data());
        QVERIFY(QTest::qWaitForWindowExposed(w));
        NEEDS_ACTIVE_WINDOW(w);
        QObject *mock = win->property("mock").value<QObject *>();
        QObject *dlg = win->property("dlg").value<QObject *>();
        const QStringList cases = {"root-shared-by-groups", "group-spans-repos", "group-without-repo",
                                   "repo-split-across-group", "root-already-in-project",
                                   "ungrouped-in-several-groups", "no-free-short-name"};
        mock->setProperty("items", QVariantList{proposal("group:Beta", "group", "Beta", 40, cases)});
        QStringList gone;
        for (int i = 0; i < 30; ++i) gone << QStringLiteral("group:G%1").arg(i);
        mock->setProperty("rejectedKeys", gone);
        QVERIFY(QMetaObject::invokeMethod(dlg, "start", Q_ARG(QVariant, true)));
        QTRY_VERIFY(dlg->property("opened").toBool());
        auto *content = dlg->property("contentItem").value<QQuickItem *>();
        const auto rightOf = [&](const char *name) {
            auto *it = qobject_cast<QQuickItem *>(child(dlg, name));
            return it->mapRectToItem(content, QRectF(0, 0, it->width(), it->height())).right();
        };
        QTRY_VERIFY(child(dlg, "nameField")->property("width").toReal() > 200.0);
        QVERIFY2(rightOf("shortField") <= dlg->property("availableWidth").toReal() + 0.5, qPrintable(QString::number(rightOf("shortField"))));
        for (const char *list : {"occasionList", "rejectedList", "sessionList"}) {
            QObject *l = child(dlg, list);
            QTRY_VERIFY2(l->property("contentHeight").toReal() > l->property("height").toReal(), list);
            QVERIFY2(l->property("height").toReal() <= 180.0, list);
        }
        auto *check = qobject_cast<QQuickItem *>(child(dlg, "dirCheck"));
        QVERIFY(check && check->property("checked").toBool());
        QQuickItem *ring = nullptr;
        for (QObject *o : all(dlg, "focusRing"))
            if (auto *r = qobject_cast<QQuickItem *>(o); check->isAncestorOf(r)) ring = r;
        QVERIFY(ring && !ring->isVisible());
        check->forceActiveFocus(Qt::TabFocusReason);
        QTRY_VERIFY(ring->isVisible());
        NEEDS_REAL_FONTS();
        w->resize(360, 600);
        QTRY_VERIFY(dlg->property("width").toReal() <= 360 - 32);
        for (const char *b : {"neverButton", "laterButton", "createButton", "nameField", "shortField"})
            QTRY_VERIFY2(rightOf(b) <= dlg->property("availableWidth").toReal() + 0.5, b);
    }

    // Englische Texte aus der gebauten qtmux_en.qm (Kontext = Dateiname), Entwurfstexte wörtlich.
    void englishTexts() {
        QTranslator en;
        QVERIFY2(en.load(QStringLiteral(QTMUX_EN_QM)), QTMUX_EN_QM);
        auto t = [&](const char *ctx, const char *src) { return en.translate(ctx, src); };
        QCOMPARE(t("ProjectCreateDialog", "Projekt anlegen"), QStringLiteral("Create project"));
        QCOMPARE(t("ProjectCreateDialog", "QTmux hat in %1 ein Git-Projekt erkannt."), QStringLiteral("QTmux found a Git project in %1."));
        QCOMPARE(t("ProjectCreateDialog", "Kürzel"), QStringLiteral("Short name"));
        QCOMPARE(t("ProjectCreateDialog", "Verzeichnisse"), QStringLiteral("Directories"));
        QCOMPARE(t("ProjectCreateDialog", "Git-Wurzel"), QStringLiteral("Git root"));
        QCOMPARE(t("ProjectCreateDialog", "Sitzungen, die dazugehören würden"), QStringLiteral("Sessions that would belong to it"));
        QCOMPARE(t("ProjectCreateDialog", "Die Sitzungen bekommen noch keine Rolle. Rollen vergeben Sie danach hier im Kontextmenü oder in der Übersicht."),
                 QStringLiteral("The sessions don't get a role yet. Assign roles afterwards from the context menu or in the overview."));
        QCOMPARE(t("ProjectCreateDialog", "Nicht mehr vorschlagen"), QStringLiteral("Don't suggest again"));
        QCOMPARE(t("ProjectCreateDialog", "Später"), QStringLiteral("Later"));
        QCOMPARE(t("ProjectHint", "Projekt erkannt: %1"), QStringLiteral("Project detected: %1"));
        QCOMPARE(t("ProjectHint", "Ansehen …"), QStringLiteral("View …"));
        QCOMPARE(t("RoleSetDialog", "Rollensatz anlegen"), QStringLiteral("Create role set"));
        QCOMPARE(t("RoleSetDialog", "Die Sitzungen werden angelegt …"), QStringLiteral("Creating the sessions …"));
        QCOMPARE(t("WindowContextMenu", "Rollensatz anlegen …"), QStringLiteral("Create role set …"));
        QCOMPARE(t("Main", "Projekt: %1"), QStringLiteral("Project: %1"));
    }
};

QTEST_MAIN(tst_roledialogsqml)
#include "tst_roledialogsqml.moc"
