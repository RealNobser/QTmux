// QTMUX-167, Stufe 2, Tranche 4: Die Seitenleiste steht in eigenen Dateien unter qml/sidebar/.
//
// Der Test lädt die ECHTEN Dateien (byte-gleich kopiert) in ein Attrappen-Modul „QTmux“ mit
// Theme- und App-Stub, wie test_execopendialog und test_combowidth. Er wird rot, wenn
//   1. eine Datei fehlt oder nicht lädt (Tippfehler in einer Eigenschaft, falscher Typ,
//      fehlender Import): QQmlComponent meldet einen Fehler, oder eine Warnung mit
//      ReferenceError/TypeError/„Unable to assign“ fällt (failOnWarning);
//   2. die Schnittstelle sich ändert (Eigenschaften, Signale und ihre Argumente);
//   3. ein gewanderter Text seine englische Fassung verliert: Die Texte tragen den Dateinamen
//      als Kontext, und der Test fragt sie mit der GEBAUTEN qtmux_en.qm ab.
// Ob die Datei auch in QML_FILES steht, prüft er nicht (das Modul hier ist ein eigenes); das
// tut test_updatequit, der die echte App mit dem echten Main.qml startet.
#include "BarWarnings.h"
#include "UiTestEnv.h"

#include <QAccessible>
#include <QDir>
#include <functional>
#include <algorithm>
#include <QDirIterator>
#include <QFile>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlProperty>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSet>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTranslator>
#include <QtTest>

#include "SceneStill.h"
#include "SessionAlert.h"
#include "KeyedListModel.h"

class tst_sidebarqml : public QObject {
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    QStringList m_types;

    bool writeFile(const QString &rel, const QByteArray &content) {
        QFile f(m_dir.filePath(rel));
        if (!f.open(QIODevice::WriteOnly))
            return false;
        return f.write(content) == content.size();
    }
    bool copyReal(const QString &source) {
        QFile real(QStringLiteral(QTMUX_SOURCE_DIR "/") + source);
        if (!real.open(QIODevice::ReadOnly))
            return false;
        const QString base = QFileInfo(source).fileName();
        m_types << QFileInfo(source).completeBaseName();
        return writeFile(QStringLiteral("QTmux/") + base, real.readAll());
    }

    // Erzeugt ein Objekt aus QML-Text im Attrappen-Modul; nullptr mit Meldung bei Fehlern.
    QObject *create(QQmlEngine &engine, const QByteArray &qml) {
        QQmlComponent comp(&engine);
        comp.setData("import QtQuick\nimport QtQuick.Controls.Basic\nimport QTmux\n" + qml,
                     QUrl::fromLocalFile(m_dir.filePath(QStringLiteral("probe.qml"))));
        QObject *o = comp.create();
        if (!o)
            qWarning().noquote() << "Laden scheiterte:" << comp.errorString();
        return o;
    }

    static QObject *menuItem(QObject *menu, int i) {
        QQuickItem *it = nullptr;
        QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, it), Q_ARG(int, i));
        return it;
    }
    // Texte eines Menüs der Reihe nach (Trenner als „—“).
    static QStringList menuTexts(QObject *menu) {
        QStringList out;
        const int n = menu->property("count").toInt();
        for (int i = 0; i < n; ++i) {
            QObject *it = menuItem(menu, i);
            if (!it) { out << QStringLiteral("?"); continue; }
            const QString cls = QString::fromLatin1(it->metaObject()->className());
            out << (cls.contains(QLatin1String("MenuSeparator")) ? QStringLiteral("—")
                                                                   : it->property("text").toString());
        }
        return out;
    }

    static const char *oneTileQml() {
        return
            "Window { id: root; width: 300; height: 100; visible: true\n"
            "  property alias tile: t\n  property var place: ({})\n  property var task: null\n  property var progress: null\n  property int panes: 1\n  property string name: \"T\"\n  property var others: []\n  property var wait: null\n"
            "  SidebarTile { id: t; width: 240; windowObject: null; index: 0; windowId: 1; group: \"\"; activeRow: 0\n"
            "    place: root.place\n"
            "    info: ({ title: root.name, dir: \"/d\", prettyDir: \"~/d\", branch: \"main\", detached: false, queuedN: 0,\n"
            "             queueNote: \"\", queueSid: -1, paneN: root.panes, runState: 1, attention: false, controller: false,\n"
            "             activeSid: 1, typingSid: -1, icon: \"robot\", others: root.others, wait: root.wait, task: root.task, progress: root.progress }) } }\n";
    }
    // Alle ToolTips an den Items eines Baums (sie hängen als QObject an ihrem Item).
    static QList<QObject *> tooltipsOf(QQuickItem *it) {
        QList<QObject *> out;
        for (QObject *c : it->children())
            if (c->inherits("QQuickToolTip")) out << c;
        for (QQuickItem *c : it->childItems()) out << tooltipsOf(c);
        return out;
    }

private slots:
    // Kopfmenü: Bei einer Familie fehlen die Einträge fürs Projekt, und kein Trenner steht doppelt oder am Rand.
    void nodeMenuHasNoLooseSeparator_data() {
        QTest::addColumn<QString>("kind");
        QTest::addColumn<int>("entries");
        QTest::newRow("projekt") << QStringLiteral("project") << 6;
        QTest::newRow("familie") << QStringLiteral("family") << 6;
        QTest::newRow("gruppe") << QStringLiteral("group") << 3;
    }
    void nodeMenuHasNoLooseSeparator() {
        QFETCH(QString, kind);
        QFETCH(int, entries);
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QQmlComponent comp(&engine);
        comp.setData("import QtQuick\nimport QtQuick.Controls.Basic\nimport QTmux\n"
                     "ApplicationWindow { width: 400; height: 400; visible: true; property alias menu: m\n"
                     "  NodeContextMenu { id: m; nodeId: \"x\"; dir: \"/w\" } }\n", QUrl(QStringLiteral("file:///nodemenu.qml")));
        QScopedPointer<QObject> win(comp.create());
        QVERIFY2(win, qPrintable(comp.errorString()));
        auto *menu = win->property("menu").value<QObject *>();
        menu->setProperty("kind", kind);
        QVERIFY(QMetaObject::invokeMethod(menu, "open"));
        QTRY_VERIFY(menu->property("opened").toBool());
        QStringList seen;
        qreal hidden = 0;
        for (int i = 0; i < menu->property("count").toInt(); ++i) {
            QQuickItem *it = nullptr;
            QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, it), Q_ARG(int, i));
            QVERIFY(it);
            if (!it->isVisible()) { hidden += it->height(); continue; }
            seen << (it->inherits("QQuickMenuSeparator") ? QStringLiteral("-") : it->property("text").toString());
        }
        QCOMPARE(hidden, 0.0);
        QCOMPARE(seen.size() - seen.count(QStringLiteral("-")), entries);
        QVERIFY2(seen.first() != QLatin1String("-") && seen.last() != QLatin1String("-"), qPrintable(seen.join('|')));
        QVERIFY2(!seen.join('|').contains(QLatin1String("-|-")), qPrintable(seen.join('|')));
    }

    // Das Familien-Untermenü am Projekt: keine, eine, mehrere Familien; frei oder schon in einer. Dasselbe
    // Menü wird für jedes Projekt neu befüllt, also auch hier nacheinander.
    void nodeMenuOffersTheRightFamilies() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QQmlComponent comp(&engine);
        comp.setData("import QtQuick\nimport QtQuick.Controls.Basic\nimport QTmux\n"
                     "ApplicationWindow { width: 400; height: 600; visible: true; property alias menu: m; property var said: []\n"
                     "  NodeContextMenu { id: m; nodeId: \"x\"; dir: \"/w\"; kind: \"project\"\n"
                     "    onFamilyMoveRequested: (p, f) => said = said.concat([p + '>' + f])\n"
                     "    onFamilyCreateRequested: (p) => said = said.concat(['neu ' + p]) } }\n", QUrl(QStringLiteral("file:///nodefamilies.qml")));
        QScopedPointer<QObject> win(comp.create());
        QVERIFY2(win, qPrintable(comp.errorString()));
        auto *menu = win->property("menu").value<QObject *>();
        const auto entries = [](QObject *m) {
            QList<QQuickItem *> out;
            for (int i = 0; i < m->property("count").toInt(); ++i) {
                QQuickItem *it = nullptr;
                QMetaObject::invokeMethod(m, "itemAt", Q_RETURN_ARG(QQuickItem *, it), Q_ARG(int, i));
                if (it && it->isVisible()) out << it;
            }
            return out;
        };
        const auto textsOf = [&](QObject *m) {
            QStringList out;
            for (QQuickItem *i : entries(m)) {
                const QString label = i->property("label").toString();
                out << (i->inherits("QQuickMenuSeparator") ? QStringLiteral("-") : label.isEmpty() ? i->property("text").toString() : label);
            }
            return out;
        };
        const auto fam = [](const char *id, const char *name) { return QVariantMap{{"id", QString::fromUtf8(id)}, {"name", QString::fromUtf8(name)}}; };
        struct Case { QVariantList families; QString own; QStringList top; QStringList sub; };
        const QString add = QStringLiteral("Zu Familie hinzufügen"), move = QStringLiteral("In andere Familie verschieben"),
                      fresh = QStringLiteral("Neue Familie …"), first = QStringLiteral("Zu neuer Familie hinzufügen …"), leave = QStringLiteral("Aus der Familie nehmen");
        const QList<Case> cases = {
            {{}, {}, {first}, {}},
            {{fam("a", "<b>A</b> & Co")}, {}, {add}, {"<b>A</b> & Co", "-", fresh}},
            {{fam("a", "A"), fam("b", "B"), fam("c", "C")}, {}, {add}, {"A", "B", "C", "-", fresh}},
            {{fam("a", "A"), fam("b", "B"), fam("c", "C")}, "b", {move, leave}, {"A", "C", "-", fresh}},
            {{fam("a", "A")}, "a", {move, leave}, {fresh}},
            {{}, {}, {first}, {}},
        };
        for (const Case &c : cases) {
            menu->setProperty("families", c.families);
            menu->setProperty("familyId", c.own);
            QVERIFY(QMetaObject::invokeMethod(menu, "open"));
            QTRY_VERIFY(menu->property("opened").toBool());
            QStringList top;
            for (const QString &t : textsOf(menu)) if (QStringList{add, move, fresh, first, leave}.contains(t)) top << t;
            QCOMPARE(top, c.top);
            QObject *subMenu = nullptr;
            for (QQuickItem *i : entries(menu)) if (auto *m = i->property("subMenu").value<QObject *>()) subMenu = m;
            QCOMPARE(subMenu != nullptr, !c.sub.isEmpty());
            if (subMenu) {
                QVERIFY(QMetaObject::invokeMethod(subMenu, "open"));
                QTRY_VERIFY(subMenu->property("opened").toBool());
                QCOMPARE(textsOf(subMenu), c.sub);
                QQuickItem *hit = entries(subMenu).first();
                QVERIFY(QMetaObject::invokeMethod(hit, "triggered"));
                QMetaObject::invokeMethod(subMenu, "close");
            }
            QMetaObject::invokeMethod(menu, "close");
            QTRY_VERIFY(!menu->property("visible").toBool());
        }
        QCOMPARE(win->property("said").value<QVariantList>(), (QVariantList{"x>a", "x>a", "x>a", "neu x"}));
    }

    void initTestCase() {
        qtmux_test::applyWideFontIfAsked();
        qmlRegisterType<qtmux::KeyedListModel>("QTmux", 1, 0, "KeyedListModel");   // für TaskChecks
        QVERIFY(m_dir.isValid());
        QVERIFY(QDir(m_dir.path()).mkpath(QStringLiteral("QTmux")));
        // Echte Bausteine, die die Leiste benutzt.
        for (const char *f : {"qml/Ui/ThemedMenu.qml", "qml/Ui/DialogFocusGuard.qml", "qml/Ui/AppMenuItem.qml", "qml/Ui/NameMenuItem.qml", "qml/Ui/ProjectFamilyMenu.qml",
                              "qml/Ui/ShortcutMenuItem.qml", "qml/Ui/AppPopupBg.qml",
                              "qml/Ui/AppToolTip.qml", "qml/Ui/RoleGlyph.qml", "qml/Ui/FoldTriangle.qml", "qml/Ui/UpdateButton.qml", "qml/overview/TaskChecks.qml"})
            QVERIFY2(copyReal(QString::fromLatin1(f)), f);
        // Alle Dateien der Leiste. Die erwarteten müssen da sein (eine gelöschte Datei wird
        // rot), weitere werden mitgeladen.
        const QStringList expected = {QStringLiteral("GroupContextMenu.qml"),
                                       QStringLiteral("WindowContextMenu.qml"),
                                       QStringLiteral("SidebarGroupHeader.qml"),
                                       QStringLiteral("SidebarTile.qml"),
                                       QStringLiteral("SidebarFlyout.qml"),
                                       QStringLiteral("Sidebar.qml"),
                                       QStringLiteral("ProjectHint.qml"),
                                       QStringLiteral("SidebarNodeHeader.qml"),
                                       QStringLiteral("SidebarNodeHeads.qml"),
                                       QStringLiteral("NodeContextMenu.qml"),
                                       QStringLiteral("SidebarStateSign.qml"),
                                       QStringLiteral("BroadcastBand.qml")};
        QStringList found;
        for (QDirIterator it(QStringLiteral(QTMUX_SOURCE_DIR "/qml/sidebar"), {QStringLiteral("*.qml")},
                             QDir::Files); it.hasNext();) {
            it.next();
            found << it.fileName();
            QVERIFY2(copyReal(QStringLiteral("qml/sidebar/") + it.fileName()), qPrintable(it.fileName()));
        }
        for (const QString &e : expected)
            QVERIFY2(found.contains(e), qPrintable(QStringLiteral("fehlt: qml/sidebar/") + e));

        // Das echte Zeichen fragt den Kontext „Updates“ der App; im Flyout hat kein Knopf eines.
        QVERIFY(writeFile(QStringLiteral("QTmux/UpdateIcon.qml"),
                          "import QtQuick\nItem { property string name; property color color; property int size: 14 }\n"));
        m_types << QStringLiteral("UpdateIcon");
        QByteArray qmldir = "module QTmux\nsingleton Theme 1.0 Theme.qml\nsingleton App 1.0 App.qml\n";
        for (const QString &t : std::as_const(m_types))
            qmldir += t.toUtf8() + " 1.0 " + t.toUtf8() + ".qml\n";
        QVERIFY(writeFile(QStringLiteral("QTmux/qmldir"), qmldir));
        QVERIFY(writeFile(QStringLiteral("QTmux/Theme.qml"),
                          "pragma Singleton\nimport QtQuick\nQtObject {\n"
                          "  property bool dark: false\n"
                          "  property color accent: \"#2266dd\"\n"
                          "  property color accentText: \"#ffffff\"\n"
                          "  property color bgElevated: \"#ffffff\"\n"
                          "  property color bgSidebar: \"#f0f0f0\"\n"
                          "  property color bgMain: \"#ffffff\"\n"
                          "  function roleColor(r) { return r === \"worker\" ? \"#0000ff\" : r === \"coordinator\" ? \"#aa00aa\" : \"#777777\" }\n"
                          "  property color border: \"#d0d0d0\"\n"
                          "  property color danger: \"#cc2222\"\n"
                          "  property color menuIcon: \"#333333\"\n"
                          "  property color muted: \"#888888\"\n"
                          "  property color ok: \"#22aa44\"\n"
                          "  property color sidebarHover: \"#e0e0e0\"\n"
                          "  property color sidebarSelected: \"#c8d8f8\"\n"
                          "  property color textBright: \"#111111\"\n"
                          "  property color textDim: \"#666666\"\n"
                          "  property color warn: \"#cc8800\"\n"
                          "}\n"));
        QVERIFY(writeFile(QStringLiteral("QTmux/App.qml"),
                          "pragma Singleton\nimport QtQuick\nQtObject {\n"
                          "  property bool reduceMotion: true\n"
                          "  property string language: \"de\"\n"
                          "  function shortcutText(s) { return String(s) }\n"
                          "  function copyToClipboard(t) {}\n"
                          "}\n"));
    }

    void init() {
        // Ein stiller Bindungsfehler zeigt sich nur als Warnung; hier wird er rot.
        failOnBarWarnings();
        QTest::failOnWarning(QRegularExpression(QStringLiteral("ReferenceError|TypeError|Unable to assign|"
                                                               "is not defined|Cannot read property")));
    }

    // Gruppenmenü: vier Einträge und ein Trenner in fester Reihenfolge, jeder Eintrag meldet
    // genau sein Signal mit dem Gruppennamen.
    void groupContextMenu() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> menu(create(engine, "GroupContextMenu { groupName: \"Alpha\" }\n"));
        QVERIFY(menu);
        QCOMPARE(menuTexts(menu.data()),
                 (QStringList{QStringLiteral("Gruppe nach oben"), QStringLiteral("Gruppe nach unten"),
                              QStringLiteral("—"), QStringLiteral("Gruppe umbenennen …"),
                              QStringLiteral("Gruppe auflösen")}));

        QSignalSpy move(menu.data(), SIGNAL(moveRequested(QString,int)));
        QSignalSpy rename(menu.data(), SIGNAL(renameRequested(QString)));
        QSignalSpy dissolve(menu.data(), SIGNAL(dissolveRequested(QString)));
        QVERIFY(move.isValid() && rename.isValid() && dissolve.isValid());
        for (int i : {0, 1, 3, 4})
            QVERIFY(QMetaObject::invokeMethod(menuItem(menu.data(), i), "triggered"));
        QCOMPARE(move.count(), 2);
        QCOMPARE(move.at(0), (QVariantList{QStringLiteral("Alpha"), -1}));
        QCOMPARE(move.at(1), (QVariantList{QStringLiteral("Alpha"), 1}));
        QCOMPARE(rename.count(), 1);
        QCOMPARE(rename.at(0).at(0).toString(), QStringLiteral("Alpha"));
        QCOMPARE(dissolve.count(), 1);
        QCOMPARE(dissolve.at(0).at(0).toString(), QStringLiteral("Alpha"));

        QObject *x = menuItem(menu.data(), 4);
        QVERIFY(x);
        QCOMPARE(QQmlProperty::read(x, QStringLiteral("icon.source")).toUrl(),
                 QUrl(QStringLiteral("qrc:/icons/x.svg")));
    }

    // Fenster im Projekt: Der Grund steht unter „Gruppe“, ganz lesbar, und nichts davon ist wählbar.
    void groupsAreLockedWithTheReason() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine,
            "Window { width: 500; height: 900; visible: true\n"
            "  property alias menu: m\n"
            "  WindowContextMenu { id: m; windowId: 3; groupList: [\"A\"] } }\n"));
        QVERIFY(win);
        auto *menu = win->property("menu").value<QObject *>();
        QVERIFY(menu);
        const QStringList texts = menuTexts(menu);
        const int a = int(texts.indexOf(QStringLiteral("A"))), fresh = int(texts.indexOf(QStringLiteral("Neue Gruppe …")));
        QVERIFY(a > 0 && fresh > a);
        auto *head = qobject_cast<QQuickItem *>(menuItem(menu, a - 1));
        QVERIFY(head);
        const auto open = [&] { return menuItem(menu, a)->property("enabled").toBool() && menuItem(menu, fresh)->property("enabled").toBool(); };
        QVERIFY(open());
        QCOMPARE(head->height(), 26.0);
        const QString why = QStringLiteral("Dieses Fenster gehört zum Projekt „<b>Kiosk</b>“ und kann deshalb in keine Gruppe.");
        menu->setProperty("groupLock", why);
        QVERIFY(QMetaObject::invokeMethod(menu, "open"));
        QTRY_VERIFY(menu->property("opened").toBool());
        QVERIFY(!menuItem(menu, a)->property("enabled").toBool() && !menuItem(menu, fresh)->property("enabled").toBool());
        QQuickItem *line = nullptr;
        for (QQuickItem *i : head->property("contentItem").value<QQuickItem *>()->childItems())
            if (i->objectName() == QLatin1String("groupLockText")) line = i;
        QVERIFY(line && line->isVisible());
        QCOMPARE(line->property("text").toString(), why);
        QVERIFY(line->property("lineCount").toInt() >= 2);
        // Die Spalte setzt ihre Höhe im nächsten Bild.
        QTRY_VERIFY(head->height() > 26 && line->mapToItem(head, QPointF(0, line->height())).y() <= head->height());
        QVERIFY(line->property("contentWidth").toReal() <= line->width());
        menu->setProperty("groupLock", QString());
        QVERIFY(open());
        QTRY_COMPARE(head->height(), 26.0);
    }

    // Main.qml setzt `groupList` vor jedem Öffnen, also lange nach dem Erzeugen des Menüs. Die Gruppen
    // stehen trotzdem unter der Kopfzeile „Gruppe“, in ihrer Reihenfolge, und alte verschwinden.
    void groupsStayUnderTheirHeading() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> win(create(engine,
            "Window { width: 500; height: 900; visible: true\n"
            "  property alias menu: m\n"
            "  WindowContextMenu { id: m; windowId: 3; currentGroup: \"B\" } }\n"));
        QVERIFY(win);
        auto *menu = win->property("menu").value<QObject *>();
        QVERIFY(menu);
        QSignalSpy group(menu, SIGNAL(groupRequested(int,QString)));
        const QStringList plain = menuTexts(menu);
        const int head = int(plain.indexOf(QString()));   // die Kopfzeile hat keinen `text`
        QVERIFY(head > 0);
        QCOMPARE(plain.at(head + 1), QStringLiteral("Neue Gruppe …"));
        for (const QStringList &groups : {QStringList{"A", "B"}, QStringList{"C"}, QStringList{}, QStringList{"B", "D", "E"}}) {
            menu->setProperty("groupList", groups);
            QStringList want = plain;
            for (int i = 0; i < groups.size(); ++i) want.insert(head + 1 + i, groups.at(i));
            QTRY_COMPARE(menuTexts(menu), want);
            QVERIFY(QMetaObject::invokeMethod(menu, "open"));
            QTRY_VERIFY(menu->property("opened").toBool());
            QCOMPARE(menuTexts(menu), want);
            for (int i = 0; i < groups.size(); ++i)
                QCOMPARE(menuItem(menu, head + 1 + i)->property("checked").toBool(), groups.at(i) == QLatin1String("B"));
            QVERIFY(QMetaObject::invokeMethod(menu, "close"));
            QTRY_VERIFY(!menu->property("visible").toBool());
        }
        QVERIFY(QMetaObject::invokeMethod(menuItem(menu, head + 2), "triggered"));
        QCOMPARE(group.count(), 1);
        QCOMPARE(group.at(0), (QVariantList{3, QStringLiteral("D")}));
    }

    // Window-Menü: Einträge in fester Reihenfolge, die Gruppen aus groupList als Haken-Einträge,
    // `enabled` aus den Eigenschaften, der Controller-Eintrag nur bei isController, und jeder
    // Eintrag meldet sein Signal mit den Werten, die beim Öffnen gesetzt waren.
    void windowContextMenu() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        // In einem Fenster und GEÖFFNET: `visible` eines Eintrags ist die wirksame Sichtbarkeit,
        // bei geschlossenem Menü also immer falsch (eine Prüfung darauf wäre blind).
        QScopedPointer<QObject> win(create(engine,
            "Window { width: 500; height: 900; visible: true\n"
            "  property alias menu: m\n"
            "  WindowContextMenu { id: m; windowId: 7; currentName: \"Build\"; currentGroup: \"Beta\";\n"
            "    groupList: [\"Alpha\", \"Beta\"]; currentDir: \"/tmp/x\"; queueSid: 4; typingSid: -1 } }\n"));
        QVERIFY(win);
        QPointer<QObject> m = win->property("menu").value<QObject *>();
        QVERIFY(m);
        QObject *menu = m.data();
        QVERIFY(QMetaObject::invokeMethod(menu, "open"));
        QTRY_VERIFY(menu->property("opened").toBool());
        const QStringList base = {QStringLiteral("Wartende Nachrichten …"),
                                  QStringLiteral("Eingabe freigeben (Zeile ist leer)"), QStringLiteral("—"),
                                  QStringLiteral("Umbenennen …"), QStringLiteral("Automatischer Name"),
                                  QStringLiteral("—"), QStringLiteral("Arbeitsverzeichnis öffnen"),
                                  QStringLiteral("Pfad kopieren"), QStringLiteral("Rollensatz anlegen …"),
                                  QStringLiteral("Rolle und Zugehörigkeit …"), QStringLiteral("Verschieben nach"),
                                  QStringLiteral("—"), QString(),
                                  QStringLiteral("Alpha"), QStringLiteral("Beta"),
                                  QStringLiteral("Neue Gruppe …"), QStringLiteral("Aus Gruppe entfernen"),
                                  QStringLiteral("—"), QStringLiteral("Fenster schließen"),
                                  QStringLiteral("—"), QStringLiteral("Controller-Markierung entfernen")};
        QTRY_COMPARE(menuTexts(menu), base);
        // Die Kopfzeile „Gruppe“ ist ein deaktivierter Eintrag mit eigenem Text-Inhalt.
        QObject *hdr = menuItem(menu, 12);
        QVERIFY(hdr);
        QCOMPARE(hdr->property("enabled").toBool(), false);
        QObject *hdrText = hdr->property("contentItem").value<QQuickItem *>()->childItems().value(0);
        QVERIFY(hdrText);
        QCOMPARE(hdrText->property("text").toString(), QStringLiteral("Gruppe"));

        auto enabledAt = [&](int i) { QObject *it = menuItem(menu, i); return it && it->property("enabled").toBool(); };
        auto visibleAt = [&](int i) { QObject *it = menuItem(menu, i); return it && it->property("visible").toBool(); };
        QVERIFY(enabledAt(0));    // queueSid 4
        QVERIFY(!enabledAt(1));   // typingSid -1
        QVERIFY(enabledAt(4));    // Name gesetzt
        QVERIFY(enabledAt(6) && enabledAt(7) && enabledAt(8));
        QVERIFY(enabledAt(16));   // in einer Gruppe
        QVERIFY(!visibleAt(19) && !visibleAt(20));
        // „Rolle und Zugehörigkeit …“ steht nur da, wenn das Fenster eine Sitzung hat; sonst
        // nimmt der Eintrag auch keinen Platz. „Verschieben nach“ braucht dazu Ziele.
        QVERIFY(!visibleAt(9));
        QCOMPARE(menuItem(menu, 9)->property("height").toReal(), 0.0);
        QVERIFY(!visibleAt(10));
        QCOMPARE(menuItem(menu, 10)->property("height").toReal(), 0.0);
        menu->setProperty("roleSid", 12);
        // „Verschieben nach“: der zweite Weg neben dem Ziehen. Gesperrte Ziele stehen grau da.
        auto target = [](const char *kind, const char *id, const char *label, bool ok) {
            return QVariantMap{{"kind", QString::fromLatin1(kind)}, {"id", QString::fromLatin1(id)}, {"label", QString::fromUtf8(label)}, {"allowed", ok}};
        };
        menu->setProperty("moveTargets", QVariantList{target("none", "", "Kein Projekt", true), target("project", "p", "<b>P</b>", false)});
        QVERIFY(visibleAt(10));
        QVERIFY(menuItem(menu, 10)->property("height").toReal() > 10);
        {
            auto *sub = menu->findChild<QObject *>(QStringLiteral("moveMenu"));
            QVERIFY(sub);
            QCOMPARE(sub->property("count").toInt(), 2);
            QCOMPARE(menuItem(sub, 0)->property("text").toString(), QStringLiteral("Kein Projekt"));
            QVERIFY(menuItem(sub, 0)->property("enabled").toBool() && !menuItem(sub, 1)->property("enabled").toBool());
            // Ein Name mit spitzen Klammern steht wörtlich da: was gezeichnet wird, nicht nur `text`.
            QObject *drawn = menuItem(sub, 1)->property("contentItem").value<QObject *>();
            QVERIFY(drawn);
            QCOMPARE(drawn->property("text").toString(), QStringLiteral("<b>P</b>"));
            QVERIFY(drawn->property("textFormat").isValid());   // fehlte sie, wäre 0 == PlainText
            QCOMPARE(drawn->property("textFormat").toInt(), int(Qt::PlainText));
            auto *drawnItem = qobject_cast<QQuickItem *>(drawn);
            QFontMetricsF fm(drawn->property("font").value<QFont>());
            QVERIFY2(drawnItem->implicitWidth() >= fm.horizontalAdvance(QStringLiteral("<b>P</b>")) - 2, "der Name ist gedeutet statt gezeichnet");
        }
        QVERIFY(visibleAt(9));
        QVERIFY(menuItem(menu, 9)->property("height").toReal() > 10);
        // Der Eintrag des Untermenüs sieht aus wie der darüber: Zeichen und Text an derselben Stelle,
        // der Pfeil rechts vom Text.
        {
            const auto part = [&](int i, const char *cls) -> QQuickItem * {
                auto *label = menuItem(menu, i)->property("contentItem").value<QQuickItem *>();
                if (label)
                    for (QQuickItem *c : label->childItems())
                        if (c->inherits(cls)) return c;
                return nullptr;
            };
            const auto place = [&](QQuickItem *x, int i) { return x->mapRectToItem(qobject_cast<QQuickItem *>(menuItem(menu, i)), x->boundingRect()); };
            for (const char *cls : {"QQuickIconImage", "QQuickMnemonicLabel"})
                QTRY_VERIFY(part(9, cls) && part(10, cls));
            QTRY_COMPARE(part(9, "QQuickIconImage")->size(), QSizeF(16, 16));
            QCOMPARE(place(part(10, "QQuickIconImage"), 10), place(part(9, "QQuickIconImage"), 9));
            QCOMPARE(part(10, "QQuickIconImage")->property("color"), part(9, "QQuickIconImage")->property("color"));
            QCOMPARE(place(part(10, "QQuickMnemonicLabel"), 10).topLeft(), place(part(9, "QQuickMnemonicLabel"), 9).topLeft());
            auto *arrow = menuItem(menu, 10)->property("arrow").value<QQuickItem *>();
            QVERIFY(arrow && arrow->isVisible());
            QVERIFY(place(arrow, 10).left() >= place(part(10, "QQuickMnemonicLabel"), 10).right());
            const QString dir = qEnvironmentVariable("QTMUX_SIDEBAR_SHOT_DIR");
            if (!dir.isEmpty()) qobject_cast<QQuickWindow *>(win.data())->grabWindow().save(dir + QStringLiteral("/kachelmenue.png"));
        }
        menu->setProperty("isController", true);
        QVERIFY(visibleAt(19) && visibleAt(20));
        menu->setProperty("currentName", QString());
        menu->setProperty("currentDir", QString());
        menu->setProperty("currentGroup", QString());
        QVERIFY(!enabledAt(4) && !enabledAt(6) && !enabledAt(7) && !enabledAt(8) && !enabledAt(16));
        menu->setProperty("currentName", QStringLiteral("Build"));
        menu->setProperty("currentDir", QStringLiteral("/tmp/x"));
        menu->setProperty("dirSid", 21);
        menu->setProperty("currentGroup", QStringLiteral("Beta"));
        menu->setProperty("typingSid", 5);

        QSignalSpy queue(menu, SIGNAL(queueViewRequested(int)));
        QSignalSpy release(menu, SIGNAL(releaseDraftRequested(int)));
        QSignalSpy rename(menu, SIGNAL(renameRequested(int,QString)));
        QSignalSpy autoName(menu, SIGNAL(autoNameRequested(int)));
        QSignalSpy openDir(menu, SIGNAL(openDirRequested(QString)));
        QSignalSpy copyPath(menu, SIGNAL(copyPathRequested(QString)));
        QSignalSpy group(menu, SIGNAL(groupRequested(int,QString)));
        QSignalSpy newGroup(menu, SIGNAL(newGroupRequested(int)));
        QSignalSpy close(menu, SIGNAL(closeRequested(int)));
        QSignalSpy ctrl(menu, SIGNAL(clearControllerRequested(int)));
        QSignalSpy roleSet(menu, SIGNAL(roleSetRequested(QString,int)));
        QSignalSpy role(menu, SIGNAL(roleRequested(int)));
        for (QSignalSpy *s : {&queue, &release, &rename, &autoName, &openDir, &copyPath, &group,
                              &newGroup, &close, &ctrl, &roleSet, &role})
            QVERIFY(s->isValid());
        for (int i : {0, 1, 3, 4, 6, 7, 8, 9, 13, 14, 15, 16, 18, 20})
            QVERIFY2(QMetaObject::invokeMethod(menuItem(menu, i), "triggered"), qPrintable(QString::number(i)));
        QCOMPARE(queue.count(), 1);    QCOMPARE(queue.at(0).at(0).toInt(), 4);
        QCOMPARE(release.count(), 1);  QCOMPARE(release.at(0).at(0).toInt(), 5);
        QCOMPARE(rename.count(), 1);
        QCOMPARE(rename.at(0), (QVariantList{7, QStringLiteral("Build")}));
        QCOMPARE(autoName.count(), 1); QCOMPARE(autoName.at(0).at(0).toInt(), 7);
        QCOMPARE(openDir.count(), 1);  QCOMPARE(openDir.at(0).at(0).toString(), QStringLiteral("/tmp/x"));
        QCOMPARE(copyPath.count(), 1); QCOMPARE(copyPath.at(0).at(0).toString(), QStringLiteral("/tmp/x"));
        QCOMPARE(roleSet.count(), 1);  QCOMPARE(roleSet.at(0), (QVariantList{QStringLiteral("/tmp/x"), 21}));
        QCOMPARE(role.count(), 1);     QCOMPARE(role.at(0).at(0).toInt(), 12);
        QSignalSpy moved(menu, SIGNAL(moveRequested(int,int,QString,QString)));
        QVERIFY(QMetaObject::invokeMethod(menuItem(menu->findChild<QObject *>(QStringLiteral("moveMenu")), 0), "triggered"));
        QCOMPARE(moved.count(), 1);
        QCOMPARE(moved.at(0), (QVariantList{7, 12, QStringLiteral("none"), QString()}));
        // Alpha (nicht die eigene) setzt Alpha, Beta (die eigene) nimmt heraus, „Aus Gruppe
        // entfernen“ ebenso.
        QCOMPARE(group.count(), 3);
        QCOMPARE(group.at(0), (QVariantList{7, QStringLiteral("Alpha")}));
        QCOMPARE(group.at(1), (QVariantList{7, QString()}));
        QCOMPARE(group.at(2), (QVariantList{7, QString()}));
        QCOMPARE(newGroup.count(), 1); QCOMPARE(newGroup.at(0).at(0).toInt(), 7);
        QCOMPARE(close.count(), 1);    QCOMPARE(close.at(0).at(0).toInt(), 7);
        QCOMPARE(ctrl.count(), 1);     QCOMPARE(ctrl.at(0).at(0).toInt(), 7);

        QObject *x = menuItem(menu, 18);
        QCOMPARE(QQmlProperty::read(x, QStringLiteral("icon.source")).toUrl(),
                 QUrl(QStringLiteral("qrc:/icons/x.svg")));
    }

    // Gruppenkopf in einem echten Fenster, bedient mit QTest-Maus-Ereignissen ans Fenster:
    // Klick → toggleRequested, Rechtsklick → menuRequested, Ziehen → dropRequested mit dem
    // y-Mittelpunkt der gezogenen Lage; eingeklappte Leiste → 9 px Trenner, leere Gruppe → 0.
    void groupHeaderInWindow() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> obj(create(engine,
            "Window { width: 240; height: 300; visible: true\n"
            "  property alias header: h\n"
            "  SidebarGroupHeader { id: h; y: 100; width: 240; section: \"Alpha\"; groupCount: 3;\n"
            "    groupColor: \"red\" } }\n"));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(win);
        QVERIFY(QTest::qWaitForWindowExposed(win));
        QObject *h = obj->property("header").value<QObject *>();
        QVERIFY(h);
        QCOMPARE(h->property("height").toReal(), 26.0);
        QVERIFY(h->property("visible").toBool());
        // Inhalt: Dreieck, Name, Anzahl
        QStringList texts;
        for (QQuickItem *t : h->findChildren<QQuickItem *>())
            if (QString::fromLatin1(t->metaObject()->className()).startsWith(QLatin1String("QQuickText"))
                && t->isVisible())
                texts << t->property("text").toString();
        QCOMPARE(texts, (QStringList{QStringLiteral("Alpha"), QStringLiteral("3")}));
        // Das sichtbare Dreieck im Bild gemessen, in Punkten: lange Seite 9 bis 10, offen quer und zu hochkant. Der
        // Name bleibt beim Umschalten, wo er war.
        auto *mark = h->findChild<QQuickItem *>(QStringLiteral("foldMark"));
        QVERIFY(mark);
        const auto seen = [&]() -> QSizeF {
            if (!sceneStill(win)) return {};
            const QImage img = win->grabWindow();
            const QRectF at = mark->mapRectToScene(QRectF(0, 0, mark->width(), mark->height())).adjusted(-3, -3, 3, 3);
            const qreal k = img.devicePixelRatio();
            QRect box;
            for (int y = int(at.top() * k); y < at.bottom() * k; ++y)
                for (int x = int(at.left() * k); x < at.right() * k; ++x)
                    if (const QColor c = img.pixelColor(x, y); c.red() - c.green() > 40 && c.red() - c.blue() > 40) box |= QRect(x, y, 1, 1);
            return QSizeF(box.size()) / k;
        };
        const qreal nameX = visibleText(win, QStringLiteral("Alpha"))->mapToScene(QPointF(0, 0)).x();
        const QSizeF open = seen();
        QVERIFY2(open.width() >= 9 && open.width() <= 10 && open.height() >= 5.5 && open.height() <= 7.5, qPrintable(QStringLiteral("%1 x %2").arg(open.width()).arg(open.height())));
        h->setProperty("collapsed", true);
        const QSizeF shut = seen();
        QVERIFY2(shut.height() >= 9 && shut.height() <= 10 && shut.width() >= 5.5 && shut.width() <= 7.5, qPrintable(QStringLiteral("%1 x %2").arg(shut.width()).arg(shut.height())));
        QCOMPARE(visibleText(win, QStringLiteral("Alpha"))->mapToScene(QPointF(0, 0)).x(), nameX);
        QCOMPARE(h->property("height").toReal(), 26.0);

        QSignalSpy toggle(h, SIGNAL(toggleRequested()));
        QSignalSpy menu(h, SIGNAL(menuRequested()));
        QSignalSpy drop(h, SIGNAL(dropRequested(double)));
        QVERIFY(toggle.isValid() && menu.isValid() && drop.isValid());
        const QPoint mid(120, 100 + 13);
        QTest::mouseClick(win, Qt::LeftButton, {}, mid);
        QTRY_COMPARE(toggle.count(), 1);
        QVERIFY(sceneStill(win));
        QTest::mouseClick(win, Qt::RightButton, {}, mid);
        QTRY_COMPARE(menu.count(), 1);
        QCOMPARE(toggle.count(), 1);
        QCOMPARE(drop.count(), 0);

        // Ziehen um 80 px nach unten, in Schritten wie ein Mensch.
        QVERIFY(sceneStill(win));
        QTest::mousePress(win, Qt::LeftButton, {}, mid);
        for (int dy = 4; dy <= 80; dy += 4) {
            QTest::mouseMove(win, mid + QPoint(0, dy), 16);
        }
        QTRY_VERIFY(h->property("dragDy").toReal() > 40);
        QTest::mouseRelease(win, Qt::LeftButton, {}, mid + QPoint(0, 80));
        QTRY_COMPARE(drop.count(), 1);
        // y 100 + Versatz (≈ 80 minus Ziehschwelle) + halbe Höhe 13
        const double cy = drop.at(0).at(0).toDouble();
        QVERIFY2(cy > 100 + 13 + 40 && cy <= 100 + 13 + 80, qPrintable(QString::number(cy)));
        QCOMPARE(h->property("dragDy").toReal(), 0.0);
        QCOMPARE(toggle.count(), 1);

        // Eingeklappte Leiste: Trenner von 9 px; ohne Gruppe: unsichtbar, Höhe 0.
        h->setProperty("compact", true);
        QCOMPARE(h->property("height").toReal(), 9.0);
        h->setProperty("section", QString());
        QCOMPARE(h->property("height").toReal(), 0.0);
        QVERIFY(!h->property("visible").toBool());
    }

    // Alle sichtbaren Textinhalte unter einem Item (rekursiv über childItems, damit auch das
    // Overlay mit offenen Popups erfasst wird).
    static void collectTexts(QQuickItem *it, QList<QQuickItem *> &out) {
        if (!it) return;
        // inherits statt Klassenname: Knöpfe zeichnen ihren Text über QQuickMnemonicLabel.
        if (it->inherits("QQuickText") && it->isVisible())
            out << it;
        for (QQuickItem *c : it->childItems())
            collectTexts(c, out);
    }
    static QQuickItem *visibleText(QQuickWindow *win, const QString &text) {
        QList<QQuickItem *> all;
        collectTexts(win->contentItem(), all);
        for (QQuickItem *t : std::as_const(all))
            if (t->property("text").toString() == text && t->isVisible()) {
                // sichtbar heißt hier auch: alle Vorfahren sichtbar und nicht eingeklappt
                bool ok = true;
                for (QQuickItem *p = t; p; p = p->parentItem())
                    if (!p->isVisible() || p->opacity() <= 0.0) { ok = false; break; }
                if (ok) return t;
            }
        return nullptr;
    }
    static QPoint centerOf(QQuickItem *it) {
        return it->mapToScene(QPointF(it->width() / 2, it->height() / 2)).toPoint();
    }

    // Kacheln in einer echten ListView, bedient mit Maus-Ereignissen ans Fenster: Klick,
    // Rechtsklick, Abzeichen der Warteschlange, Schließen, Ziehen mit Klemme an beiden Enden
    // (die Klemme liest die Inhaltshöhe über das ListView-Anhängsel der Kachel), eingeklappt
    // das Hover-Flyout rechts neben der Kachel.
    void tileInList() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> obj(create(engine,
            "Window { id: root; width: 560; height: 400; visible: true\n"
            "  property alias list: lv\n"
            "  property bool compact: false\n"
            "  property var log: []\n"
            "  function add(s) { log = log.concat([s]) }\n"
            "  ListView { id: lv; width: 240; height: 400; interactive: false\n"
            "    model: ListModel {\n"
            "      ListElement { windowId: 11; group: \"\" }\n"
            "      ListElement { windowId: 12; group: \"\" }\n"
            "      ListElement { windowId: 13; group: \"Alpha\" } }\n"
            "    delegate: SidebarTile { id: t; windowObject: null; activeRow: 0; compact: root.compact\n"
            "      info: ({ title: \"T\" + t.windowId, dir: \"/d\" + t.windowId, prettyDir: \"~/d\" + t.windowId,\n"
            "               branch: \"main\", detached: false, queuedN: t.windowId === 12 ? 2 : 0,\n"
            "               queueNote: \"\", queueSid: t.windowId === 12 ? 5 : -1, paneN: 1, runState: 1,\n"
            "               attention: false, controller: false, activeSid: t.windowId - 10, typingSid: -1,\n"
            "               icon: \"robot\" })\n"
            "      stateText: function(sid) { return \"Zustand \" + sid }\n"
            "      onActivateRequested: root.add(\"act \" + t.index)\n"
            "      onContextMenuRequested: root.add(\"ctx \" + t.index)\n"
            "      onCloseRequested: root.add(\"close \" + t.index)\n"
            "      onQueueViewRequested: (sid) => root.add(\"queue \" + sid)\n"
            "      onDropRequested: (cy) => root.add(\"drop \" + t.index + \" \" + Math.round(cy)) } } }\n"));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(win);
        QVERIFY(QTest::qWaitForWindowExposed(win));
        auto log = [&] { return obj->property("log").toStringList(); };
        auto *lv = obj->property("list").value<QQuickItem *>();
        QVERIFY(lv);
        QTRY_COMPARE(lv->property("count").toInt(), 3);
        QCOMPARE(lv->property("contentHeight").toReal(), 156.0);

        QVERIFY(visibleText(win, QStringLiteral("T11")));
        QVERIFY(visibleText(win, QStringLiteral("~/d12")));
        QVERIFY(visibleText(win, QStringLiteral("⎇ main")));
        QVERIFY(visibleText(win, QStringLiteral("#3")));

        QTest::mouseClick(win, Qt::LeftButton, {}, QPoint(120, 26));
        QTRY_COMPARE(log(), QStringList{QStringLiteral("act 0")});
        QVERIFY(sceneStill(win));
        QTest::mouseClick(win, Qt::RightButton, {}, QPoint(120, 78));
        QTRY_VERIFY(log().contains(QStringLiteral("ctx 1")));

        QQuickItem *badge = visibleText(win, QStringLiteral("⏱ 2"));
        QVERIFY(badge);
        QVERIFY(sceneStill(win));
        QTest::mouseClick(win, Qt::LeftButton, {}, centerOf(badge));
        QTRY_VERIFY(log().contains(QStringLiteral("queue 5")));

        // Schließen: auf der ausgewählten Kachel (Zeile 0) sichtbar, ganz rechts.
        QVERIFY(sceneStill(win));
        QTest::mouseClick(win, Qt::LeftButton, {}, QPoint(240 - 10 - 10, 26));
        QTRY_VERIFY(log().contains(QStringLiteral("close 0")));

        // Ziehen: Zeile 0 um 150 px nach unten → geklemmt auf contentHeight − Höhe − y = 104.
        auto itemAt = [&](int i) {
            QQuickItem *it = nullptr;
            QMetaObject::invokeMethod(lv, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, it), Q_ARG(int, i));
            return it;
        };
        QQuickItem *tile0 = itemAt(0);
        QQuickItem *tile2 = itemAt(2);
        QVERIFY(tile0 && tile2);
        QVERIFY(sceneStill(win));
        obj->setProperty("log", QVariantList{});
        QPoint p(120, 26);
        QTest::mousePress(win, Qt::LeftButton, {}, p);
        for (int dy = 5; dy <= 150; dy += 5)
            QTest::mouseMove(win, p + QPoint(0, dy), 16);
        QTRY_COMPARE(tile0->property("dragDy").toReal(), 104.0);
        QTest::mouseRelease(win, Qt::LeftButton, {}, p + QPoint(0, 150));
        QTRY_COMPARE(log(), QStringList{QStringLiteral("drop 0 130")});
        QCOMPARE(tile0->property("dragDy").toReal(), 0.0);

        // Letzte Zeile (y 104) um 200 px nach oben → geklemmt auf −y = −104.
        QVERIFY(sceneStill(win));
        obj->setProperty("log", QVariantList{});
        p = QPoint(120, 130);
        QTest::mousePress(win, Qt::LeftButton, {}, p);
        for (int dy = 5; dy <= 200; dy += 5)
            QTest::mouseMove(win, p - QPoint(0, dy), 16);
        QTRY_COMPARE(tile2->property("dragDy").toReal(), -104.0);
        QTest::mouseRelease(win, Qt::LeftButton, {}, p - QPoint(0, 200));
        QTRY_COMPARE(log(), QStringList{QStringLiteral("drop 2 26")});

        // Eingeklappt: 44 px je Kachel, Hover öffnet nach 350 ms das Flyout rechts daneben.
        obj->setProperty("compact", true);
        QTRY_COMPARE(tile0->height(), 44.0);
        QVERIFY(!visibleText(win, QStringLiteral("T11")));
        QVERIFY(sceneStill(win));
        QTest::mouseMove(win, QPoint(120, 22));
        QQuickItem *state = nullptr;
        QTRY_VERIFY((state = visibleText(win, QStringLiteral("Zustand 1"))));
        QVERIFY(visibleText(win, QStringLiteral("T11")));
        QCOMPARE(qRound(state->mapToScene(QPointF(0, 0)).x()) >= 240 + 8, true);
        QTest::mouseMove(win, QPoint(400, 390));
        QTRY_VERIFY(!visibleText(win, QStringLiteral("Zustand 1")));
    }

    // Die ganze Leiste mit Attrappen-Modell: Kopfzeile, Gruppenkopf, Kacheln, Neu-Knopfzeile.
    // Jede Handlung kommt als Signal mit den richtigen Werten heraus; die Leiste ruft nichts
    // selbst auf. rowNearestTo wohnt jetzt hier und liest die eigene Liste.
    // Texte von Programmen (Sitzungs- und Fenstertitel, Verzeichnis, Branch, Notiz, Gruppe)
    // zeigt die Seitenleiste wörtlich: Jedes Text-Element in Kachel, Flyout, Gruppenkopf und
    // Tooltip steht auf PlainText, auch die gerade unsichtbaren (eingeklappt, Flyout zu). Ein
    // Titel wie „<img src=…>“ würde sonst als Rich Text gelesen und lüde eine Adresse.
    static void collectAllTexts(QQuickItem *it, QList<QQuickItem *> &out) {
        if (!it) return;
        if (QByteArray(it->metaObject()->className()) == "QQuickText") out << it;
        for (QQuickItem *c : it->childItems()) collectAllTexts(c, out);
    }
    void programTextsArePlain() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> obj(create(engine,
            "Window { width: 300; height: 200; visible: true\n"
            "  property alias tile: t\n  property alias header: h\n"
            "  SidebarTile { id: t; width: 240; windowObject: null; index: 0; windowId: 1; group: \"\"; activeRow: 0; compact: false\n"
            "    info: ({ title: \"<b>Titel</b>\", dir: \"/d\", prettyDir: \"<i>~/d</i>\",\n"
            "             branch: \"<u>main</u>\", detached: false, queuedN: 1, queueNote: \"<s>Notiz</s>\",\n"
            "             queueSid: 2, paneN: 2, runState: 1, attention: false, controller: false, activeSid: 1,\n"
            "             typingSid: -1, icon: \"robot\", projectLine: \"<b>Projekt</b>\",\n"
            "             task: { hasTask: true, taskId: \"<b>A-1</b>\", title: \"<b>x</b>\", state: \"<b>neu</b>\", gates: [],\n"
            "                     gateCount: 0, passed: 0, showCount: false } })\n"
            "    stateText: function(sid) { return \"<b>Zustand</b>\" } }\n"
            "  SidebarGroupHeader { id: h; y: 120; width: 240; section: \"<b>Alpha</b>\"; groupCount: 2 }\n"
            "  property alias node: nh\n"
            "  SidebarNodeHeader { id: nh; y: 150; width: 240;\n"
            "    head: ({ hierarchy: true, familyId: \"f\", familyName: \"<b>Fam</b>\", familyShort: \"FA\", familyCount: 1,\n"
            "             firstOfFamily: true, projectId: \"p\", projectName: \"<b>Proj</b>\", projectShort: \"PR\", projectCount: 1 }) } }\n"));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(QTest::qWaitForWindowExposed(win));
        QQuickItem *tile = obj->property("tile").value<QQuickItem *>();
        QQuickItem *header = obj->property("header").value<QQuickItem *>();
        QVERIFY(tile && header);
        QList<QQuickItem *> texts;
        collectAllTexts(tile, texts);
        collectAllTexts(header, texts);
        collectAllTexts(obj->property("node").value<QQuickItem *>(), texts);
        int popups = 0;
        for (QObject *o : tile->findChildren<QObject *>()) {
            if (!o->inherits("QQuickPopup")) continue;
            ++popups;
            QQuickItem *ci = o->property("contentItem").value<QQuickItem *>();
            QVERIFY2(ci, o->metaObject()->className());
            collectAllTexts(ci, texts);
            if (o->inherits("QQuickToolTip"))
                QCOMPARE(o->property("textFormat").toInt(), int(Qt::PlainText));
        }
        QVERIFY2(popups >= 2, "Flyout und Tooltip der Kachel nicht gefunden");
        QStringList seen;
        for (QQuickItem *t : std::as_const(texts)) {
            const QString txt = t->property("text").toString();
            seen << txt;
            QVERIFY2(t->property("textFormat").toInt() == int(Qt::PlainText), qPrintable(txt));
        }
        // Die Prüfung erreicht die Stellen, um die es geht (sonst wäre sie blind).
        for (const char *want : {"<b>Titel</b>", "<i>~/d</i>", "<b>Alpha</b>", "<b>Projekt</b>",
                                 "<b>A-1</b>", "<b>Fam</b>", "<b>Proj</b>"})
            QVERIFY2(!seen.filter(QString::fromUtf8(want)).isEmpty(), want);
        // Das Flyout der schmalen Leiste nennt auch die Stufe des Auftrags.
        auto *line = tile->findChild<QObject *>(QStringLiteral("projectLine"));
        QVERIFY(line);
        QCOMPARE(line->property("text").toString(), QStringLiteral("<b>Projekt</b>\n<b>A-1</b> · Stand unbekannt"));
    }

    // Dieselbe Regel in der ganzen Leiste (Kopf, Hinweis, Neu-Knopf) und im Kontextmenü: Namen von
    // Projekten und Gruppen kommen auch über MCP herein. Das Standard-Label eines Menüeintrags
    // läse Auszeichnung und verschluckte ein „&“.
    void sidebarAndMenuTextsArePlain() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> obj(create(engine,
            "Window { width: 500; height: 700; visible: true\n"
            "  property alias bar: sb\n  property alias menu: m\n  ListModel { id: lm }\n"
            "  Sidebar { id: sb; width: 240; height: 400; windowModel: lm; activeRow: -1\n"
            "    newTypeLabel: \"<b>Zsh</b>\"; toggleShortcutText: \"Ctrl+B\"; proposalName: \"<b>P</b>\"\n"
            "    describeWindow: function(w) { return {} }\n"
            "    isGroupCollapsed: function(n) { return false }\n    groupSize: function(n) { return 0 } }\n"
            "  WindowContextMenu { id: m; windowId: 1; groupList: [\"<b>Beta</b> & Co\"] } }\n"));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(QTest::qWaitForWindowExposed(win));
        QList<QQuickItem *> texts;
        collectAllTexts(obj->property("bar").value<QQuickItem *>(), texts);
        bool hint = false;
        for (QQuickItem *t : std::as_const(texts)) {
            const QString txt = t->property("text").toString();
            hint |= txt.contains(QStringLiteral("<b>P</b>"));
            QVERIFY2(t->property("textFormat").toInt() == int(Qt::PlainText), qPrintable(txt));
        }
        QVERIFY2(hint, "Der Hinweis wurde nicht erreicht");

        QObject *menu = obj->property("menu").value<QObject *>();
        QVERIFY(QMetaObject::invokeMethod(menu, "open"));
        QTRY_VERIFY(menu->property("opened").toBool());
        QObject *item = nullptr;
        for (int i = 0; i < menu->property("count").toInt(); ++i)
            if (menuItem(menu, i)->property("text").toString().contains(QStringLiteral("Beta"))) item = menuItem(menu, i);
        QVERIFY(item);
        auto *label = item->property("contentItem").value<QQuickItem *>();
        QVERIFY(label);
        QCOMPARE(label->property("textFormat").toInt(), int(Qt::PlainText));
        QCOMPARE(label->property("text").toString(), QStringLiteral("<b>Beta</b> & Co"));
        // Für die native Leiste mit verdoppelter Marke, der Name für Bedienungshilfen ohne.
        QCOMPARE(item->property("text").toString(), QStringLiteral("<b>Beta</b> && Co"));
        QCOMPARE(QQmlProperty::read(item, QStringLiteral("Accessible.name"), qmlContext(item)).toString(),
                 QStringLiteral("<b>Beta</b> & Co"));
        QSignalSpy group(menu, SIGNAL(groupRequested(int,QString)));
        QVERIFY(QMetaObject::invokeMethod(item, "triggered"));
        QCOMPARE(group.value(0).value(1).toString(), QStringLiteral("<b>Beta</b> & Co"));
    }

    // Zustände einer Kachel, die sich zur Laufzeit ändern (Durchsicht Tranche 4): `info` neu
    // gesetzt → neuer Titel; Aufmerksamkeit OHNE reduceMotion → Puls läuft, endet wieder bei
    // voller Deckkraft, ohne Konsolenmeldung (failOnWarning); Vorhersage ≠ 0 im Flyout;
    // eingeklappte Gruppe → Kachel ohne Höhe und unsichtbar.
    void tileRuntimeStates() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> obj(create(engine,
            "Window { id: root; width: 600; height: 200; visible: true\n"
            "  property string title: \"Erst\"\n  property bool attention: false\n"
            "  property int prediction: 1\n  property bool motion: false\n"
            "  onMotionChanged: App.reduceMotion = !motion\n"
            "  Component.onDestruction: App.reduceMotion = true\n"
            "  ListView { width: 240; height: 200; interactive: false\n"
            "    model: ListModel { ListElement { windowId: 1; group: \"Alpha\" } }\n"
            "    delegate: SidebarTile { id: t; windowObject: null; activeRow: 0; compact: false\n"
            "      groupCollapsed: false\n"
            "      info: ({ title: root.title, dir: \"/d\", prettyDir: \"~/d\", branch: \"\", detached: false,\n"
            "               queuedN: 0, queueNote: \"\", queueSid: -1, paneN: 1, runState: 1,\n"
            "               attention: root.attention, controller: false, activeSid: 1, typingSid: -1, icon: \"robot\" })\n"
            "      restorePrediction: function(sid) { return root.prediction }\n"
            "      restoreReason: function(p) { return p === 1 ? \"\" : \"Grund \" + p } } } }\n"));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(QTest::qWaitForWindowExposed(win));
        QTRY_VERIFY(visibleText(win, QStringLiteral("Erst")));
        obj->setProperty("title", QStringLiteral("Zweit"));
        QTRY_VERIFY(visibleText(win, QStringLiteral("Zweit")));
        QVERIFY(!visibleText(win, QStringLiteral("Erst")));

        // Puls: irgendein Teil der Kachel sinkt unter volle Deckkraft und kommt zurück.
        obj->setProperty("motion", true);
        obj->setProperty("attention", true);
        QList<QQuickItem *> parts;
        std::function<void(QQuickItem *)> walk = [&](QQuickItem *it) {
            if (!it) return;
            parts << it;
            for (QQuickItem *c : it->childItems()) walk(c);
        };
        walk(win->contentItem());
        auto dimmed = [&] {
            for (QQuickItem *it : std::as_const(parts)) if (it->isVisible() && it->opacity() < 0.9) return true;
            return false;
        };
        QTRY_VERIFY_WITH_TIMEOUT(dimmed(), 3000);
        obj->setProperty("attention", false);
        // alwaysRunToEnd: der begonnene Zyklus läuft fertig (höchstens 1,2 s), dann 1.0.
        QTRY_VERIFY_WITH_TIMEOUT(!dimmed(), 3000);
        // Auch die unsichtbar gewordenen Teile (Rahmen) laufen ihren Zyklus zu Ende.
        auto allFull = [&] {
            for (QQuickItem *it : std::as_const(parts)) if (it->opacity() < 0.999) return false;
            return true;
        };
        QTRY_VERIFY_WITH_TIMEOUT(allFull(), 3000);

        // Flyout: Vorhersage 1 → „Exakt wiederherstellbar“, 3 → „Nicht exakt …“ mit Grund.
        QQuickItem *t = nullptr;
        // Ein Delegat ist von außen nicht per Alias erreichbar: über den Titel suchen.
        for (QQuickItem *p = visibleText(win, QStringLiteral("Zweit")); p; p = p->parentItem())
            if (p->property("groupCollapsed").isValid()) { t = p; break; }
        QVERIFY(t);
        QObject *fly = nullptr;
        for (QObject *o : t->findChildren<QObject *>())
            if (o->inherits("QQuickPopup") && !o->inherits("QQuickToolTip")) fly = o;
        QVERIFY(fly);
        QVERIFY(QMetaObject::invokeMethod(fly, "open"));
        QTRY_VERIFY(fly->property("opened").toBool());
        QTRY_VERIFY(visibleText(win, QStringLiteral("Exakt wiederherstellbar")));
        obj->setProperty("prediction", 3);
        QTRY_VERIFY(visibleText(win, QStringLiteral("Nicht exakt wiederherstellbar")));
        QTRY_VERIFY(visibleText(win, QStringLiteral("Grund 3")));
        QVERIFY(QMetaObject::invokeMethod(fly, "close"));
        QTRY_VERIFY(!fly->property("visible").toBool());

        // Eingeklappte Gruppe: Kachel ohne Höhe, unsichtbar.
        QCOMPARE(t->height(), 52.0);
        t->setProperty("groupCollapsed", true);
        QTRY_COMPARE(t->height(), 0.0);
        QVERIFY(!t->isVisible());
        QVERIFY(!visibleText(win, QStringLiteral("Zweit")));
    }

    // Einmal mit der Liste der Fenster allein, einmal über `orderModel` wie in der App: Dort sind
    // die Zeilen der Leiste andere als die der Fenster (hier um 100 versetzt).
    void sidebarInWindow_data() {
        QTest::addColumn<bool>("ordered");
        QTest::newRow("windowModel") << false;
        QTest::newRow("orderModel") << true;
    }
    void sidebarInWindow() {
        QFETCH(bool, ordered);
        const int off = ordered ? 100 : 0;
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> obj(create(engine,
            "Window { id: root; width: 560; height: 420; visible: true\n"
            "  property alias bar: sb\n"
            "  property var log: []\n"
            "  function add(s) { log = log.concat([s]) }\n"
            "  ListModel { id: lm\n"
            "    property int revision: 0\n"
            "    property bool hasStructure: false\n    property bool hasNodes: false\n    function stops() { return [] }\n"
            "    function sourceRow(r) { return r + 100 }\n"
            "    function rowForSource(r) { return r - 100 }\n"
            "    function place(r) { return { inHierarchy: false, nested: false, collapsed: false, role: \"\", nodeKind: \"\", nodeId: \"\", uid: \"\", sid: -1 } }\n"
            "    function header(s) { return { hierarchy: false } }\n"
            "    function groupSize(s) { return s === \"Alpha\" ? 1 : 0 }\n"
            "    ListElement { windowId: 11; group: \"\"; section: \"\"; windowObject: 11 }\n"
            "    ListElement { windowId: 12; group: \"\"; section: \"\"; windowObject: 12 }\n"
            "    ListElement { windowId: 13; group: \"Alpha\"; section: \"Alpha\"; windowObject: 13 } }\n"
            "  Sidebar { id: sb; width: 240; height: 420; windowModel: lm; " + QByteArray(ordered ? "orderModel: lm; activeRow: 100" : "activeRow: 0") + "\n"
            "    newTypeLabel: \"Zsh\"; toggleShortcutText: \"Ctrl+B\"\n"
            "    describeWindow: function(w) { return { title: \"T\" + w, dir: \"\", prettyDir: \"~/d\" + w,\n"
            "      branch: \"\", detached: false, queuedN: 0, queueNote: \"\", queueSid: -1, paneN: 1,\n"
            "      runState: 1, attention: false, controller: false, activeSid: w - 10, typingSid: -1,\n"
            "      icon: \"robot\" } }\n"
            "    isGroupCollapsed: function(name) { return false }\n"
            "    groupSize: function(name) { return name === \"Alpha\" ? 1 : 0 }\n"
            "    onToggleRequested: root.add(\"toggle\")\n"
            "    onNewSessionRequested: root.add(\"new\")\n"
            "    onTypeMenuRequested: (a) => root.add(\"type \" + (a ? Math.round(a.height) : -1))\n"
            "    onGroupToggleRequested: (n) => root.add(\"gtoggle \" + n)\n"
            "    onGroupMenuRequested: (n) => root.add(\"gmenu \" + n)\n"
            "    onGroupMoveRequested: (n, r) => root.add(\"gmove \" + n + \" \" + r)\n"
            "    onWindowActivated: (r) => root.add(\"act \" + r)\n"
            "    onWindowCloseRequested: (r) => root.add(\"close \" + r)\n"
            "    onWindowMoveRequested: (f, t) => root.add(\"move \" + f + \" \" + t)\n"
            "    onWindowContextMenuRequested: (t) => root.add(\"ctx \" + t.index + \" \" + t.windowId)\n"
            "    onQueueViewRequested: (s) => root.add(\"queue \" + s) } }\n"));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(win);
        QVERIFY(QTest::qWaitForWindowExposed(win));
        auto log = [&] { return obj->property("log").toStringList(); };
        auto clear = [&] { obj->setProperty("log", QVariantList{}); QVERIFY(sceneStill(win)); };
        QObject *bar = obj->property("bar").value<QObject *>();
        QVERIFY(bar);

        QVERIFY(visibleText(win, QStringLiteral("QTmux")));
        QTRY_VERIFY(visibleText(win, QStringLiteral("T11")));
        QVERIFY(visibleText(win, QStringLiteral("T13")));
        QVERIFY(visibleText(win, QStringLiteral("Alpha")));

        QQuickItem *t12 = visibleText(win, QStringLiteral("T12"));
        QVERIFY(t12);
        QTest::mouseClick(win, Qt::LeftButton, {}, centerOf(t12));
        QTRY_COMPARE(log(), QStringList{QStringLiteral("act %1").arg(1 + off)});
        clear();
        QTest::mouseClick(win, Qt::RightButton, {}, centerOf(t12));
        QTRY_COMPARE(log(), QStringList{QStringLiteral("ctx 1 12")});
        clear();
        QTest::mouseClick(win, Qt::LeftButton, {}, centerOf(visibleText(win, QStringLiteral("Alpha"))));
        QTRY_COMPARE(log(), QStringList{QStringLiteral("gtoggle Alpha")});
        clear();
        QTest::mouseClick(win, Qt::RightButton, {}, centerOf(visibleText(win, QStringLiteral("Alpha"))));
        QTRY_COMPARE(log(), QStringList{QStringLiteral("gmenu Alpha")});
        clear();
        QQuickItem *zsh = visibleText(win, QStringLiteral("Zsh"));
        QVERIFY(zsh);
        QTest::mouseClick(win, Qt::LeftButton, {}, centerOf(zsh));
        QTRY_COMPARE(log(), QStringList{QStringLiteral("new")});
        clear();
        // Caret rechts neben dem Neu-Knopf (32 px breit, gleiche Zeile)
        const QPoint caret(240 - 12 - 16, centerOf(zsh).y());
        QTest::mouseClick(win, Qt::LeftButton, {}, caret);
        QTRY_VERIFY(log().value(0).startsWith(QStringLiteral("type ")));
        QVERIFY(log().value(0) != QStringLiteral("type -1"));
        clear();
        // Chevron oben rechts in der Kopfzeile
        QTest::mouseClick(win, Qt::LeftButton, {}, QPoint(240 - 12 - 11, 12 + 11));
        QTRY_COMPARE(log(), QStringList{QStringLiteral("toggle")});
        clear();

        // Ziehen: erste Kachel deutlich nach unten → Zeile aus rowNearestTo der Leiste.
        QQuickItem *t11 = visibleText(win, QStringLiteral("T11"));
        QVERIFY(t11);
        const QPoint p = centerOf(t11);
        QTest::mousePress(win, Qt::LeftButton, {}, p);
        for (int dy = 5; dy <= 120; dy += 5)
            QTest::mouseMove(win, p + QPoint(0, dy), 16);
        QTest::mouseRelease(win, Qt::LeftButton, {}, p + QPoint(0, 120));
        QTRY_VERIFY(log().value(0).startsWith(QStringLiteral("move %1 ").arg(off)));
        QVERIFY(log().value(0) != QStringLiteral("move %1 %1").arg(off));
        clear();

        // Eingeklappt: Schriftzug weg, Neu-Knopf ohne Text.
        bar->setProperty("compact", true);
        QTRY_VERIFY(!visibleText(win, QStringLiteral("QTmux")));
        QVERIFY(!visibleText(win, QStringLiteral("Zsh")));
    }

    static QQuickItem *named(QQuickItem *root, const QString &name, bool visibleOnly = true) {
        if (!root || (visibleOnly && !root->isVisible())) return nullptr;
        if (root->objectName() == name) return root;
        for (QQuickItem *c : root->childItems())
            if (QQuickItem *hit = named(c, name, visibleOnly)) return hit;
        return nullptr;
    }
    static int countNamed(QQuickItem *root, const QString &name) {
        if (!root || !root->isVisible()) return 0;
        int n = root->objectName() == name;
        for (QQuickItem *c : root->childItems()) n += countNamed(c, name);
        return n;
    }

    // Leiste mit Aufbau (ein Projekt „Beta“, das nichts aufnimmt, und „Gamma“, das aufnimmt),
    // darüber eine Kachel ohne Projekt und eine in der Gruppe „Alpha“. `keys` bekommt, was die
    // Leiste nicht selbst verbraucht (in der App: das Terminal).
    QObject *structuredBar(QQmlEngine &engine, bool compact) {
        engine.addImportPath(m_dir.path());
        return create(engine,
            "Window { id: root; width: 560; height: 520; visible: true\n"
            "  property alias bar: sb\n  property var log: []\n"
            "  function add(s) { log = log.concat([s]) }\n"
            "  function dropRow(r) { lm.remove(r) }\n"
            "  Item { id: keys; focus: true; Keys.onPressed: (e) => root.add(\"key \" + e.key) }\n"
            "  ListModel { id: lm\n"
            "    property int revision: 0\n    property bool hasStructure: true\n    property bool hasNodes: true\n"
            "    function heads(s) { return s[0] === \"_\" ? [header(s)] : [] }\n"
            // Hinter der letzten Kachel eine Familie mit einem Projekt, beide ohne Fenster.
            "    function trailingHeads() { return [\n"
            "      { hierarchy: true, familyId: \"fam\", familyName: \"Leerfam\", familyShort: \"LE\", familyCount: 0, firstOfFamily: true, projectId: \"\" },\n"
            "      { hierarchy: true, familyId: \"fam\", firstOfFamily: false, projectId: \"leer\", projectName: \"Leer\", projectShort: \"LR\", projectCount: 0 } ] }\n"
            "    function toggleCollapsed(k, i) { root.add(\"toggle \" + k + \" \" + i) }\n"
            "    property bool betaClosed: false\n"
            "    function stops() { const w = (r, g) => ({ kind: \"window\", id: String(11 + r), row: r, collapsed: false, group: g })\n"
            "      const h = (k, i, r, c, f) => ({ kind: k, id: i, row: r, collapsed: c, familyId: f })\n"
            "      return [w(0, \"\"), h(\"group\", \"Alpha\", 1, false, \"\"), w(1, \"Alpha\"), h(\"project\", \"beta\", 2, betaClosed, \"\"), w(2, \"\"),\n"
            "              h(\"project\", \"gamma\", 3, false, \"\"), w(3, \"\"), h(\"family\", \"fam\", -1, false, \"\"), h(\"project\", \"leer\", -1, false, \"fam\")] }\n"
            "    function sourceRow(r) { return r }\n    function rowForSource(r) { return r }\n"
            "    function place(r) { const s = r >= 0 && r < count ? get(r).section : \"\"; const h = s[0] === \"_\"\n"
            "      return { inHierarchy: h, nested: h, collapsed: false, role: h ? \"worker\" : \"none\", nodeKind: h ? \"project\" : \"none\", nodeId: h ? s.substring(1) : \"\" } }\n"
            "    function header(s) { const h = s[0] === \"_\"; const n = s === \"_beta\" ? \"Beta\" : \"Gamma\"\n"
            "      return h ? { hierarchy: true, familyId: \"\", firstOfFamily: false, projectId: s.substring(1), projectName: n, projectShort: n.substring(0, 2), projectCount: 1 } : { hierarchy: false } }\n"
            "    function waiting(k, i) { return { count: 0, loose: 0, attention: 0, text: \"\" } }\n"
            "    function groupSize(s) { return 1 }\n"
            "    function moveInNode(a, b) { root.add(\"node \" + a + \" \" + b); return true }\n"
            "    ListElement { windowId: 11; group: \"\"; section: \"\"; windowObject: 11 }\n"
            "    ListElement { windowId: 12; group: \"Alpha\"; section: \"Alpha\"; windowObject: 12 }\n"
            "    ListElement { windowId: 13; group: \"\"; section: \"_beta\"; windowObject: 13 }\n"
            "    ListElement { windowId: 14; group: \"\"; section: \"_gamma\"; windowObject: 14 } }\n"
            "  Sidebar { id: sb; compact: " + QByteArray(compact ? "true; width: 52" : "false; width: 240") + "; height: 520; windowModel: lm; orderModel: lm; activeRow: 0\n"
            "    describeWindow: function(w) { return { title: \"T\" + w, dir: \"\", prettyDir: \"\", branch: \"\", detached: false,\n"
            "      queuedN: 0, queueNote: \"\", queueSid: -1, paneN: 1, runState: 1, attention: false, controller: false,\n"
            "      activeSid: w, typingSid: -1, icon: \"robot\" } }\n"
            "    dropCheck: function(row, k, id) { return id === \"beta\" ? { allowed: false, text: \"Nicht möglich: voll\" } : { allowed: true, text: \"Kommt zu Gamma\" } }\n"
            "    onNodeDropRequested: (r, k, i) => root.add(\"drop \" + r + \" \" + i)\n"
            "    onNodeDropRefused: (t) => root.add(\"refused\")\n"
            "    onGroupMoveRequested: (n, r) => root.add(\"gmove\")\n"
            "    onGroupToggleRequested: (n) => root.add(\"gtoggle \" + n)\n"
            "    onGroupMenuRequested: (n) => root.add(\"gmenu \" + n + \" \" + (sb.menuAnchor !== null))\n"
            "    onNodeMenuRequested: (k, i) => root.add(\"nmenu \" + k + \" \" + i + \" \" + (sb.menuAnchor !== null))\n"
            "    onWindowContextMenuRequested: (t) => root.add(\"wmenu \" + t.windowId + \" \" + (sb.menuAnchor !== null))\n"
            "    onWindowActivated: (r) => root.add(\"act \" + r)\n"
            "    onNavigationLeft: { root.add(\"left\"); keys.forceActiveFocus() }\n"
            "    onNewSessionRequested: root.add(\"new\")\n"
            "    onTypeMenuRequested: (a) => root.add(\"type \" + (a ? Math.round(a.height) : -1))\n"
            "    onWindowMoveRequested: (f, t) => root.add(\"move \" + f + \" \" + t) } }\n");
    }
    static QQuickItem *findByLabel(QQuickItem *root, const QString &name, const QString &label) {
        if (!root || !root->isVisible()) return nullptr;
        if (root->objectName() == name && root->property("label").toString() == label) return root;
        for (QQuickItem *c : root->childItems())
            if (QQuickItem *hit = findByLabel(c, name, label)) return hit;
        return nullptr;
    }

    // V5: Über einem Ziel sagen Zeiger UND Satz, ob es geht, auch in der schmalen Leiste; Esc
    // bricht ab, das Loslassen legt dann nichts ab. Ohne Ziehen gehört Esc dem Terminal.
    void dragSaysNoAndEscapeStopsIt_data() {
        QTest::addColumn<bool>("compact");
        QTest::addColumn<bool>("byKey");
        QTest::newRow("breit-taste") << false << true;
        QTest::newRow("schmal-taste") << true << true;
        QTest::newRow("breit-ohne-aktives-fenster") << false << false;   // dieselbe Wirkung ohne Taste
    }
    void dragSaysNoAndEscapeStopsIt() {
        QFETCH(bool, compact);
        QFETCH(bool, byKey);
        QQmlEngine engine;
        QScopedPointer<QObject> obj(structuredBar(engine, compact));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(QTest::qWaitForWindowExposed(win));
        auto *bar = obj->property("bar").value<QQuickItem *>();
        auto log = [&] { return obj->property("log").toStringList(); };
        QQuickItem *beta = nullptr, *gamma = nullptr;
        QTRY_VERIFY((beta = findByLabel(bar, QStringLiteral("projectHead"), QStringLiteral("Beta"))));
        QTRY_VERIFY((gamma = findByLabel(bar, QStringLiteral("projectHead"), QStringLiteral("Gamma"))));
        const QPoint from(compact ? 26 : 100, centerOf(beta).y() - (compact ? 80 : 110));   // Kachel ohne Projekt
        auto dragTo = [&](QQuickItem *head) {
            const QPoint to(from.x(), centerOf(head).y());
            QTest::mousePress(win, Qt::LeftButton, {}, from);
            for (int i = 1; i <= 15; ++i) QTest::mouseMove(win, from + (to - from) * i / 15, 5);
            return to;
        };
        auto *tip = bar->findChild<QObject *>(QStringLiteral("compactDropHint"));
        QVERIFY(tip);
        auto verdict = [&]() -> QString {
            if (compact) return tip->property("visible").toBool() ? tip->property("text").toString() : QString();
            QQuickItem *t = named(bar, QStringLiteral("nodeDropText"));
            return t ? t->property("text").toString() : QString();
        };
        // Gesperrt: Satz mit Zeichen und der Zeiger „nicht erlaubt“; losgelassen ändert nichts.
        QPoint at = dragTo(beta);
        QTRY_COMPARE(verdict(), QStringLiteral("✕ Nicht möglich: voll"));
        QTest::mouseMove(win, at + QPoint(1, 0));
        QTRY_COMPARE(win->cursor().shape(), Qt::ForbiddenCursor);
        if (compact) QVERIFY(tip->property("x").toReal() >= 52);
        QTest::mouseRelease(win, Qt::LeftButton, {}, at);
        QTRY_COMPARE(log(), QStringList{QStringLiteral("refused")});
        QTRY_COMPARE(verdict(), QString());
        obj->setProperty("log", QVariantList{});

        // Erlaubt, dann Esc: Die Kachel steht wieder an ihrem Platz, die Taste geht nirgends hin.
        at = dragTo(gamma);
        QTRY_COMPARE(verdict(), QStringLiteral("✓ Kommt zu Gamma"));
        auto *held = bar->property("dragItem").value<QQuickItem *>();
        QVERIFY(held);
        QVERIFY(held->property("dragDy").toReal() > 20);
        if (byKey) {
            QVERIFY(QTest::qWaitForWindowActive(win));
            QTest::keyClick(win, Qt::Key_Escape);
        } else {
            QVERIFY(QMetaObject::invokeMethod(held, "abortDrag"));
        }
        QTRY_VERIFY(!held->property("dragging").toBool());
        QCOMPARE(held->property("dragDy").toReal(), 0.0);
        QCOMPARE(verdict(), QString());
        QTest::mouseMove(win, at - QPoint(0, 8));   // noch gedrückt: nichts lebt wieder auf
        QCOMPARE(held->property("dragDy").toReal(), 0.0);
        QCOMPARE(verdict(), QString());
        QTest::mouseRelease(win, Qt::LeftButton, {}, at - QPoint(0, 8));
        QTRY_VERIFY(!bar->property("dragItem").value<QQuickItem *>());
        QCoreApplication::processEvents();
        QCOMPARE(log(), QStringList());
        // Positivkontrolle: dieselbe Bewegung ohne Esc legt ab, und Esc danach geht weiter.
        at = dragTo(gamma);
        QTest::mouseRelease(win, Qt::LeftButton, {}, at);
        QTRY_COMPARE(log(), QStringList{QStringLiteral("drop 0 gamma")});
        if (byKey) {
            QTest::keyClick(win, Qt::Key_Escape);
            QTRY_COMPARE(log().size(), 2);
            QCOMPARE(log().last(), QStringLiteral("key %1").arg(int(Qt::Key_Escape)));
        }
    }

    // V7: Ein Projekt ohne Fenster hat einen Kopf und ist ein Ziel.
    void emptyProjectIsATarget() {
        QQmlEngine engine;
        QScopedPointer<QObject> obj(structuredBar(engine, false));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(QTest::qWaitForWindowExposed(win));
        auto *bar = obj->property("bar").value<QQuickItem *>();
        QQuickItem *leer = nullptr;
        QTRY_VERIFY((leer = findByLabel(bar, QStringLiteral("projectHead"), QStringLiteral("Leer"))));
        QQuickItem *fam = findByLabel(bar, QStringLiteral("familyHead"), QStringLiteral("Leerfam"));
        QVERIFY(fam && centerOf(fam).y() < centerOf(leer).y());
        QVERIFY(centerOf(visibleText(win, QStringLiteral("T14"))).y() < centerOf(fam).y());
        const QPoint from = centerOf(visibleText(win, QStringLiteral("T11")));
        const QPoint to(from.x(), centerOf(leer).y());
        QTest::mousePress(win, Qt::LeftButton, {}, from);
        for (int i = 1; i <= 15; ++i) QTest::mouseMove(win, from + (to - from) * i / 15, 5);
        QTest::mouseRelease(win, Qt::LeftButton, {}, to);
        QTRY_COMPARE(obj->property("log").toStringList(), QStringList{QStringLiteral("drop 0 leer")});
        QTest::mouseClick(win, Qt::RightButton, {}, centerOf(leer));
        QTRY_COMPARE(obj->property("log").toStringList().last(), QStringLiteral("nmenu project leer false"));
    }

    // V7: Köpfe und Kacheln ohne Maus. Die Tasten gehen direkt an das Element, der Fall braucht
    // also kein aktives Fenster; geprüft wird, was die Leiste meldet und wo der Rahmen steht.
    void keyboardWalksTheSidebar() {
        QQmlEngine engine;
        QScopedPointer<QObject> obj(structuredBar(engine, false));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(QTest::qWaitForWindowExposed(win));
        auto *bar = obj->property("bar").value<QQuickItem *>();
        auto *nav = bar->findChild<QQuickItem *>(QStringLiteral("sidebarNavigator"));
        QVERIFY(nav);
        QTRY_VERIFY(visibleText(win, QStringLiteral("T14")));
        auto press = [&](Qt::Key k, Qt::KeyboardModifiers m = {}) {
            QKeyEvent e(QEvent::KeyPress, k, m), up(QEvent::KeyRelease, k, m);
            QCoreApplication::sendEvent(nav, &e);
            QCoreApplication::sendEvent(nav, &up);
            return e.isAccepted();
        };
        auto at = [&] { return bar->property("navKey").toString(); };
        auto last = [&] { return obj->property("log").toStringList().value(obj->property("log").toStringList().size() - 1); };
        QCOMPARE(at(), QString());
        QCOMPARE(countNamed(bar, "navFrame"), 0);
        QVERIFY(QMetaObject::invokeMethod(bar, "enterNavigation"));
        QCOMPARE(at(), QStringLiteral("w:11"));           // die aktive Kachel
        QCOMPARE(countNamed(bar, "navFrame"), 1);
        QStringList way;
        for (int i = 0; i < 9; ++i) { QVERIFY(press(Qt::Key_Down)); way << at(); }
        QCOMPARE(way.join(QLatin1Char(' ')), QStringLiteral("g:Alpha w:12 p:beta w:13 p:gamma w:14 f:fam p:leer b:new"));
        QCOMPARE(countNamed(bar, "navFrame"), 0);         // auf einem Kopf: dessen eigener Rahmen
        press(Qt::Key_Home);
        QCOMPARE(at(), QStringLiteral("w:11"));
        press(Qt::Key_End);
        QCOMPARE(at(), QStringLiteral("p:leer"));
        // ←: offener Kopf klappt zu; eine Kachel geht zu ihrem Kopf.
        press(Qt::Key_Left);
        QCOMPARE(last(), QStringLiteral("toggle project leer"));
        for (int i = 0; i < 4; ++i) press(Qt::Key_Up);
        QCOMPARE(at(), QStringLiteral("w:13"));
        press(Qt::Key_Left);
        QCOMPARE(at(), QStringLiteral("p:beta"));
        // →: ein geschlossener Kopf klappt auf, ein offener führt hinein.
        auto *lm = bar->property("orderModel").value<QObject *>();
        lm->setProperty("betaClosed", true);
        press(Qt::Key_Right);
        QCOMPARE(last(), QStringLiteral("toggle project beta"));
        QCOMPARE(at(), QStringLiteral("p:beta"));
        lm->setProperty("betaClosed", false);
        press(Qt::Key_Right);
        QCOMPARE(at(), QStringLiteral("w:13"));
        // Enter öffnet die Kachel; Menütaste und Umschalt+F10 öffnen das Menü an der Zeile.
        press(Qt::Key_Return);
        QCOMPARE(last(), QStringLiteral("act 2"));
        press(Qt::Key_Menu);
        QCOMPARE(last(), QStringLiteral("wmenu 13 true"));
        press(Qt::Key_Up);
        press(Qt::Key_F10, Qt::ShiftModifier);
        QCOMPARE(last(), QStringLiteral("nmenu project beta true"));
        QVERIFY(!press(Qt::Key_F10));                     // ohne Umschalt gehört F10 nicht der Leiste
        press(Qt::Key_Home);
        press(Qt::Key_Down);
        press(Qt::Key_Menu);
        QCOMPARE(last(), QStringLiteral("gmenu Alpha true"));
        press(Qt::Key_Space);
        QCOMPARE(last(), QStringLiteral("gtoggle Alpha"));
        QVERIFY(!press(Qt::Key_A));
        // Esc gibt den Fokus ab, der Rahmen geht.
        press(Qt::Key_Escape);
        QCOMPARE(last(), QStringLiteral("left"));
        QTRY_COMPARE(at(), QString());
        // Unter der Liste: der Neu-Knopf und sein Pfeil, sonst mit der Tastatur nicht zu erreichen (QTMUX-204).
        QVERIFY(QMetaObject::invokeMethod(bar, "enterNavigation"));
        press(Qt::Key_End);
        press(Qt::Key_Down);
        QCOMPARE(at(), QStringLiteral("b:new"));
        QCOMPARE(countNamed(bar, "navButtonFrame"), 1);
        press(Qt::Key_Return);
        QCOMPARE(last(), QStringLiteral("new"));
        press(Qt::Key_Right);
        QCOMPARE(at(), QStringLiteral("b:type"));
        press(Qt::Key_Down);
        QCOMPARE(at(), QStringLiteral("b:type"));
        press(Qt::Key_Space);
        QVERIFY2(last().startsWith(QStringLiteral("type ")), qPrintable(last()));
        press(Qt::Key_Left);
        QCOMPARE(at(), QStringLiteral("b:new"));
        press(Qt::Key_Up);
        QCOMPARE(at(), QStringLiteral("p:leer"));
        QCOMPARE(countNamed(bar, "navButtonFrame"), 0);
        QSignalSpy tab(bar, SIGNAL(stationRequested(bool)));
        QVERIFY(press(Qt::Key_Tab) && press(Qt::Key_Backtab, Qt::ShiftModifier));
        QCOMPARE(tab.size(), 2);
        QVERIFY(tab.at(0).at(0).toBool() && !tab.at(1).at(0).toBool());
        press(Qt::Key_Escape);
        QTRY_COMPARE(at(), QString());
        // Schmale Leiste: ohne Gruppenköpfe, die gibt es dort nicht.
        bar->setProperty("compact", true);
        QVERIFY(QMetaObject::invokeMethod(bar, "enterNavigation"));
        press(Qt::Key_Down);
        QCOMPARE(at(), QStringLiteral("w:12"));
        press(Qt::Key_End);
        press(Qt::Key_Down);
        press(Qt::Key_Right);
        QCOMPARE(at(), QStringLiteral("b:new"));          // schmal gibt es den Pfeil nicht
    }

    // Bricht das System das Ziehen ab (hier: Touch-Abbruch), wird nichts abgelegt, nichts umsortiert
    // und kein Urteil bleibt stehen. Ein Loslassen danach legt wieder ab.
    void systemCancelNeverDrops_data() {
        QTest::addColumn<QString>("what");
        QTest::addColumn<int>("dy");
        QTest::addColumn<QString>("dropped");
        QTest::newRow("kachel") << QStringLiteral("T11") << 110 << QStringLiteral("drop 0 gamma");
        QTest::newRow("gruppe") << QStringLiteral("Alpha") << -60 << QStringLiteral("gmove");
    }
    void systemCancelNeverDrops() {
        QFETCH(QString, what);
        QFETCH(int, dy);
        QFETCH(QString, dropped);
        QQmlEngine engine;
        QScopedPointer<QObject> obj(structuredBar(engine, false));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(QTest::qWaitForWindowExposed(win));
        auto *bar = obj->property("bar").value<QQuickItem *>();
        QQuickItem *name = nullptr;
        QTRY_VERIFY((name = visibleText(win, what)));
        QVERIFY(sceneStill(win));
        const QPoint from = centerOf(name);
        QPoint to = from + QPoint(0, dy);
        if (dy > 0) to = QPoint(from.x(), centerOf(visibleText(win, QStringLiteral("Gamma"))).y());
        static QPointingDevice *touch = QTest::createTouchDevice();
        for (const bool cancel : {true, false}) {
            QTest::touchEvent(win, touch).press(0, from);
            for (int i = 1; i <= 15; ++i) { QTest::touchEvent(win, touch).move(0, from + (to - from) * i / 15); QTest::qWait(5); }
            auto *held = bar->property("dragItem").value<QQuickItem *>();
            QVERIFY(held && qAbs(held->property("dragDy").toReal()) > 20);
            if (cancel) { QTouchEvent lost(QEvent::TouchCancel, touch); QCoreApplication::sendEvent(win, &lost); }
            else QTest::touchEvent(win, touch).release(0, to);
            QTRY_VERIFY(!bar->property("dragItem").value<QQuickItem *>());
            QVERIFY(sceneStill(win));
            QCOMPARE(held->property("dragDy").toReal(), 0.0);
            if (QQuickItem *t = named(bar, QStringLiteral("nodeDropText"))) QVERIFY2(!t->isVisible(), "das Urteil bleibt stehen");
            QCOMPARE(obj->property("log").toStringList(), cancel ? QStringList() : QStringList{dropped});
        }
    }

    // Verschwindet die Kachel, während man sie zieht (ihr Fenster schließt), geht das Urteil am Ziel mit.
    void vanishedTileTakesTheHintAlong() {
        QQmlEngine engine;
        QScopedPointer<QObject> obj(structuredBar(engine, false));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(QTest::qWaitForWindowExposed(win));
        auto *bar = obj->property("bar").value<QQuickItem *>();
        QQuickItem *name = nullptr;
        QTRY_VERIFY((name = visibleText(win, QStringLiteral("T11"))));
        QVERIFY(sceneStill(win));
        const QPoint from = centerOf(name);
        const QPoint to(from.x(), centerOf(visibleText(win, QStringLiteral("Gamma"))).y());
        QTest::mousePress(win, Qt::LeftButton, {}, from);
        for (int i = 1; i <= 15; ++i) QTest::mouseMove(win, from + (to - from) * i / 15, 5);
        QVERIFY2(!bar->property("dropKey").toString().isEmpty(), "Positivkontrolle: Ein Ziel muss markiert sein");
        QPointer<QQuickItem> held = bar->property("dragItem").value<QQuickItem *>();
        QVERIFY(held);
        QVERIFY(QMetaObject::invokeMethod(obj.data(), "dropRow", Q_ARG(QVariant, held->property("index"))));
        QTRY_VERIFY(!held);
        QTRY_COMPARE(bar->property("dropKey").toString(), QString());
        QTest::mouseRelease(win, Qt::LeftButton);
        QCOMPARE(obj->property("log").toStringList(), QStringList());
    }

    // Dasselbe für den Kopf einer Gruppe.
    void escapeStopsAGroupDrag() {
        QQmlEngine engine;
        QScopedPointer<QObject> obj(structuredBar(engine, false));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(QTest::qWaitForWindowExposed(win));
        auto *bar = obj->property("bar").value<QQuickItem *>();
        QQuickItem *name = nullptr;
        QTRY_VERIFY((name = visibleText(win, QStringLiteral("Alpha"))));
        const QPoint from = centerOf(name);
        for (const bool esc : {true, false}) {
            QTest::mousePress(win, Qt::LeftButton, {}, from);
            for (int dy = 5; dy <= 60; dy += 5) QTest::mouseMove(win, from - QPoint(0, dy), 5);
            auto *held = bar->property("dragItem").value<QQuickItem *>();
            QVERIFY(held);
            if (esc) {
                QVERIFY(QTest::qWaitForWindowActive(win));
                QTest::keyClick(win, Qt::Key_Escape);
                QTRY_COMPARE(held->property("dragDy").toReal(), 0.0);
            }
            QTest::mouseRelease(win, Qt::LeftButton, {}, from - QPoint(0, 60));
            QTRY_VERIFY(!bar->property("dragItem").value<QQuickItem *>());
            QCOMPARE(obj->property("log").toStringList(), esc ? QStringList() : QStringList{QStringLiteral("gmove")});
        }
    }

    // QTMUX-168, Teil B: Rolle, Auftrag und Fortschritt an der Kachel; ohne sie zeichnet nichts.
    void tileRoleTaskProgress() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> obj(create(engine, oneTileQml()));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(QTest::qWaitForWindowExposed(win));
        auto *tile = obj->property("tile").value<QQuickItem *>();
        auto has = [&](const char *n) { return named(tile, QString::fromLatin1(n)) != nullptr; };
        for (const char *n : {"roleStrip", "roleGlyph", "taskId", "taskStage", "gateMark", "gateCount",
                              "otherNodes", "progressTrack", "tileFrame"})
            QVERIFY2(!has(n), n);
        QCOMPARE(tile->property("groupIndent").toReal(), 0.0);
        QVERIFY(visibleText(win, QStringLiteral("~/d")));

        // Rolle: Streifen in der Rollenfarbe und Zeichen; eingerückt unter dem Coordinator.
        obj->setProperty("place", QVariantMap{{"inHierarchy", true}, {"nested", true}, {"collapsed", false},
                                              {"role", "worker"}, {"nodeKind", "project"}, {"nodeId", "p"}});
        const QVariantList others{QVariantMap{{"sid", 7}, {"title", "<b>x</b>"}, {"role", "tester"}, {"roleName", "Tester"}, {"place", "Beta"},
                                              {"task", QVariantMap{{"taskId", "B-2"}, {"state", "in-progress"}}}}};
        obj->setProperty("others", others);
        QTRY_VERIFY(has("roleStrip") && has("roleGlyph"));
        QCOMPARE(tile->property("othersText").toString(), QStringLiteral("#7 <b>x</b> · Tester · Beta · B-2 · in Arbeit"));
        QCOMPARE(named(tile, "roleStrip")->property("color").value<QColor>(), QColor("#0000ff"));
        QCOMPARE(named(tile, "roleGlyph")->property("role").toString(), QStringLiteral("worker"));
        const qreal nested = tile->property("groupIndent").toReal();
        QCOMPARE(named(tile, "otherNodes")->property("text").toString(), QStringLiteral("+1"));
        obj->setProperty("others", QVariantList{});
        QTRY_VERIFY(!has("otherNodes"));
        obj->setProperty("place", QVariantMap{{"inHierarchy", true}, {"nested", false}, {"role", "none"}});
        QTRY_VERIFY(!has("roleStrip") && !has("roleGlyph"));
        QCOMPARE(nested - tile->property("groupIndent").toReal(), 12.0);

        // V6: Farbe ist nie der einzige Träger. Jeder Torzustand hat sein eigenes Zeichen, und der
        // Tooltip nennt jedes Tor beim Namen mit seinem Zustand; ein fremder Zustand steht nie roh da.
        {
            QVariantList gates;
            for (const char *s : {"passed", "flagged", "waived", "open", "x-neu"})
                gates << QVariantMap{{"gate", "review:g"}, {"name", QStringLiteral("Review %1").arg(gates.size())}, {"state", QString::fromLatin1(s)}};
            QVariantMap t{{"hasTask", true}, {"taskId", "A-1"}, {"title", "Titel"}, {"state", "in-review"}, {"gates", gates},
                          {"gateCount", 5}, {"passed", 1}, {"showCount", false}, {"waitsForYou", false}};
            obj->setProperty("task", t);
            QTRY_COMPARE(countNamed(tile, "gateMark"), 5);
            QStringList signs;
            const std::function<void(QQuickItem *)> collect = [&](QQuickItem *i) {
                if (i->objectName() == QLatin1String("gateSign")) signs << i->property("text").toString();
                for (QQuickItem *c : i->childItems()) collect(c);
            };
            collect(tile);
            QCOMPARE(signs.size(), 5);
            QCOMPARE(QSet<QString>(signs.cbegin(), signs.cend()).size(), 5);
            auto *tip = tile->findChild<QObject *>(QStringLiteral("tileTip"));
            QVERIFY(tip);
            const QString text = tip->property("text").toString();
            for (const char *line : {"Prüfschritte: 1 von 5 bestanden", "✓ Review 0: bestanden", "✕ Review 1: beanstandet",
                                     "– Review 2: ausgenommen", "○ Review 3: offen", "? Review 4: Stand unbekannt"})
                QVERIFY2(text.contains(QString::fromUtf8(line)), line);
            QVERIFY(!text.contains(QStringLiteral("x-neu")));
            // Alle Zeilen haben Platz: nichts fällt der Kürzung in der Mitte zum Opfer.
            QVERIFY(QMetaObject::invokeMethod(tip, "open"));
            QTRY_VERIFY(tip->property("opened").toBool());
            auto *content = tip->property("contentItem").value<QQuickItem *>();
            QVERIFY(content);
            QVERIFY(!content->property("truncated").toBool());
            QVERIFY(content->property("lineCount").toInt() >= text.count(QLatin1Char('\n')) + 1);
            QVERIFY(QMetaObject::invokeMethod(tip, "close"));
            // Eine lange Prüfkette sprengt den Tooltip nicht.
            for (int i = 0; i < 15; ++i) gates << gates.first();
            t["gates"] = gates;
            obj->setProperty("task", t);
            QTRY_VERIFY(tip->property("text").toString().contains(QStringLiteral("… und 8 weitere Prüfschritte")));
            // Das Flyout zeigt dieselben Prüfschritte, ohne Aufklapper, und ist dafür breiter.
            {
                QVariantList waits = gates.mid(0, 4);
                QVariantMap w = waits.at(3).toMap();
                w["waitsFor"] = 2;
                waits[3] = w;
                t["gates"] = waits;
                obj->setProperty("task", t);
                auto *checks = tile->findChild<QQuickItem *>(QStringLiteral("flyoutChecks"));
                QVERIFY(checks);
                QObject *fly = checks;
                while (fly && !fly->inherits("QQuickPopup")) fly = fly->parent();
                QVERIFY(fly);
                QCOMPARE(fly->property("width").toInt(), 320);
                QStringList words;
                int toggles = 0;
                const std::function<void(QQuickItem *)> read = [&](QQuickItem *i) {
                    if (i->objectName() == QLatin1String("checkState")) words << i->property("text").toString();
                    // Im geschlossenen Flyout ist nichts sichtbar; darum die Bedingung, nicht `visible`.
                    if (i->objectName() == QLatin1String("checkToggle")) ++toggles;
                    for (QQuickItem *c : i->childItems()) read(c);
                };
                read(checks);
                QCOMPARE(words, (QStringList{QStringLiteral("bestanden"), QStringLiteral("beanstandet"), QStringLiteral("ausgenommen"), QStringLiteral("wartet auf Schritt 2")}));
                QCOMPARE(toggles, 4);
                // Nichts ragt hinaus, auch nicht mit breiten Zeichen.
                QVERIFY(QMetaObject::invokeMethod(fly, "open"));
                QTRY_VERIFY(fly->property("opened").toBool() && checks->width() > 0);
                QTest::qWait(50);
                const std::function<void(QQuickItem *)> inside = [&](QQuickItem *i) {
                    if (!i->isVisible()) return;
                    const double right = i->mapRectToItem(checks, QRectF(0, 0, i->width(), 1)).right();
                    if (i->inherits("QQuickText"))
                        QVERIFY2(right <= checks->width() + 1, qPrintable(i->property("text").toString() + QStringLiteral(" bis %1 von %2").arg(right).arg(checks->width())));
                    for (QQuickItem *c : i->childItems()) inside(c);
                };
                inside(checks);
                QVERIFY(QMetaObject::invokeMethod(fly, "close"));
                QTRY_VERIFY(!fly->property("visible").toBool());
                QVERIFY(!checks->property("expandable").toBool());
                QVERIFY(tip->property("text").toString().contains(QStringLiteral("○ Review 3: wartet auf Schritt 2")));
            }
            t["gates"] = gates.mid(0, 13);
            obj->setProperty("task", t);
            QTRY_VERIFY(tip->property("text").toString().contains(QStringLiteral("… und 1 weiterer Prüfschritt")));
            t["state"] = QStringLiteral("x-stufe");
            obj->setProperty("task", t);
            QTRY_COMPARE(named(tile, "taskStage")->property("text").toString(), QStringLiteral("· Stand unbekannt"));
            QVERIFY(!tip->property("text").toString().contains(QStringLiteral("x-stufe")));
        }

        // Auftrag: Stufe statt Pfad; „zur Prüfung“ mit Toren, ab fünf als Zahl.
        auto gate = [](const char *st) { return QVariantMap{{"gate", "test"}, {"state", QString::fromLatin1(st)}}; };
        QVariantMap task{{"hasTask", true}, {"taskId", "alpha-3"}, {"title", "Titel"}, {"state", "in-review"},
                         {"gates", QVariantList{gate("passed"), gate("flagged"), gate("open")}},
                         {"gateCount", 3}, {"passed", 1}, {"showCount", false}, {"waitsForYou", false}};
        obj->setProperty("task", task);
        QTRY_COMPARE(countNamed(tile, "gateMark"), 3);
        QVERIFY(has("taskId"));
        QCOMPARE(named(tile, "taskId")->property("text").toString(), QStringLiteral("alpha-3"));
        QCOMPARE(named(tile, "taskStage")->property("text").toString(), QStringLiteral("· zur Prüfung"));
        QCOMPARE(countNamed(tile, "gateMark"), 3);
        QVERIFY(!has("gateCount"));
        QVERIFY(!visibleText(win, QStringLiteral("~/d")));
        task["showCount"] = true; task["gateCount"] = 6; task["passed"] = 2;
        obj->setProperty("task", task);
        QTRY_VERIFY(has("gateCount"));
        // Die Kurzform verschweigt weder „beanstandet“ noch eine Ausnahme.
        QCOMPARE(named(tile, "gateCount")->property("text").toString(), QStringLiteral("2 von 6 ✕"));
        QCOMPARE(named(tile, "gateCount")->property("color").value<QColor>(), QColor("#cc2222"));
        task["gates"] = QVariantList{gate("passed"), gate("flagged"), gate("waived")};
        obj->setProperty("task", task);
        QTRY_COMPARE(named(tile, "gateCount")->property("text").toString(), QStringLiteral("2 von 6 ✕ –"));
        task["gates"] = QVariantList{gate("passed"), gate("open")};
        obj->setProperty("task", task);
        QTRY_COMPARE(named(tile, "gateCount")->property("text").toString(), QStringLiteral("2 von 6"));
        QCOMPARE(countNamed(tile, "gateMark"), 0);
        const QList<QPair<QString, QString>> stages{{"assigned", "beauftragt"}, {"in-progress", "in Arbeit"},
            {"rework", "Nachbesserung"}, {"approved", "freigegeben"}, {"release-approved", "darf ausliefern"}};
        for (const auto &[key, text] : stages) {
            task["state"] = key;
            obj->setProperty("task", task);
            // Fertig: Haken; fett sind „darf ausliefern“ und „Nachbesserung“, der Rest normal.
            const bool done = key.endsWith(QLatin1String("approved"));
            QTRY_COMPARE(named(tile, "taskStage")->property("text").toString(), (done ? QStringLiteral("✓ ") : QStringLiteral("· ")) + text);
            QCOMPARE(named(tile, "taskStage")->property("font").value<QFont>().bold(),
                     key == QLatin1String("release-approved") || key == QLatin1String("rework"));
            QVERIFY(!has("gateCount") && !has("gateMark") && !has("tileFrame"));
        }
        // Wartet auf den Menschen: geht jeder Stufe vor, mit Rahmen.
        // Ausnahme am eigenen Auftrag in der Prüfung: Die Tore bleiben stehen.
        task["state"] = "in-review"; task["showCount"] = false;
        task["gates"] = QVariantList{gate("passed"), gate("flagged"), gate("open")};
        obj->setProperty("task", task);
        obj->setProperty("wait", QVariantMap{{"count", 1}, {"sid", 1}, {"taskId", "alpha-3"}, {"text", "#1 alpha-3: Ausnahme"}});
        QTRY_VERIFY(has("tileFrame"));
        QCOMPARE(named(tile, "taskStage")->property("text").toString(), QStringLiteral("· wartet auf Sie"));
        QCOMPARE(named(tile, "taskId")->property("text").toString(), QStringLiteral("alpha-3"));
        QCOMPARE(countNamed(tile, "gateMark"), 3);
        // Bittet ein anderer Pane, nennt die Zeile ihn; auch ohne eigenen Auftrag der Kachel.
        const QVariantMap other{{"count", 2}, {"sid", 7}, {"taskId", "B-2"}, {"text", "#7 B-2: Ausnahme\n#7 B-3: Auslieferung"}};
        obj->setProperty("wait", other);
        QTRY_COMPARE(named(tile, "taskId")->property("text").toString(), QStringLiteral("#7 B-2"));
        QCOMPARE(named(tile, "taskStage")->property("text").toString(), QStringLiteral("· wartet auf Sie (2)"));
        QCOMPARE(countNamed(tile, "gateMark"), 0);
        obj->setProperty("task", QVariant());
        QTRY_VERIFY(tile->property("task").isNull());
        QVERIFY(has("tileFrame") && has("taskStage"));
        obj->setProperty("wait", QVariant());
        QTRY_VERIFY(!has("tileFrame") && !has("taskStage"));
        obj->setProperty("task", task);

        // Fortschritt: Breite nach Wert (geklemmt), Farbe nach Zustand, unbestimmt ohne Bewegung voll.
        auto bar = [&] { return named(tile, "progressBar"); };
        obj->setProperty("progress", QVariantMap{{"active", true}, {"state", 1}, {"value", 40}});
        QTRY_VERIFY(has("progressTrack"));
        const qreal full = named(tile, "progressTrack")->width();
        QVERIFY(full > 100);
        QCOMPARE(bar()->width(), full * 0.4);
        QCOMPARE(bar()->property("color").value<QColor>(), QColor("#2266dd"));
        obj->setProperty("progress", QVariantMap{{"active", true}, {"state", 2}, {"value", 250}});
        QTRY_COMPARE(bar()->width(), full);
        QCOMPARE(bar()->property("color").value<QColor>(), QColor("#cc2222"));
        obj->setProperty("progress", QVariantMap{{"active", true}, {"state", 4}, {"value", 10}});
        QTRY_COMPARE(bar()->property("color").value<QColor>(), QColor("#cc8800"));
        obj->setProperty("progress", QVariantMap{{"active", true}, {"state", 3}, {"value", 0}});
        QTRY_COMPARE(bar()->width(), full);   // App.reduceMotion der Attrappe ist an
        QCOMPARE(bar()->x(), 0.0);
        obj->setProperty("progress", QVariant());
        QTRY_VERIFY(!has("progressTrack"));

        // Eingeklappter Knoten: Kachel ohne Höhe.
        obj->setProperty("place", QVariantMap{{"inHierarchy", true}, {"role", "worker"}, {"collapsed", true}});
        QTRY_COMPARE(tile->height(), 0.0);
        QVERIFY(!tile->isVisible());
    }

    // Schmalste Leiste: Mit Einzug, zwei Panes, zweitem Knoten und Auswahl bleibt Platz für den
    // Namen. Das ist eine Aussage über Schriftmaße, darum nur mit einer echten Schrift.
    void narrowTileKeepsRoomForTheName() {
        if (QFontDatabase::families().isEmpty()) QSKIP("Keine Schriften auf diesem Rechner; Breiten von Text sagen hier nichts.");
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> obj(create(engine, oneTileQml()));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(QTest::qWaitForWindowExposed(win));
        auto *tile = obj->property("tile").value<QQuickItem *>();
        tile->setWidth(156);
        tile->setProperty("monoFamily", QFontDatabase::systemFont(QFontDatabase::FixedFont).family());   // wie in der App
        obj->setProperty("name", QStringLiteral("Ein langer Name, der Platz braucht"));
        obj->setProperty("place", QVariantMap{{"inHierarchy", true}, {"nested", true}, {"collapsed", false},
                                              {"role", "worker"}, {"nodeKind", "project"}, {"nodeId", "p"}});
        obj->setProperty("panes", 2);
        obj->setProperty("others", QVariantList{QVariantMap{{"sid", 7}, {"title", "x"}, {"role", "tester"}, {"roleName", "Tester"}, {"place", "Beta"}}});
        QTRY_VERIFY(named(tile, "otherNodes"));
        // Die Maus nicht über der Kachel: Dort nähme das „×“ dem Namen Platz.
        QTest::mouseMove(win, QPoint(280, 90));
        QTRY_VERIFY(named(tile, "tileTitle")->width() > 12);
        QVERIFY(sceneStill(win));
        const qreal w = named(tile, "tileTitle")->width();
        QVERIFY2(w >= 45, qPrintable(QString::number(w)));
        QVERIFY(!visibleText(win, QStringLiteral("▦ 2")));
        tile->setWidth(240);
        QTRY_VERIFY(visibleText(win, QStringLiteral("▦ 2")));
    }

    // --- Kleines Fenster (QTMUX-204) ---------------------------------------------------------

    // Leiste mit einem Projekt (dessen Kopf auf den Menschen wartet) und einer Kachel, die alles zu sagen hat.
    // `focus`: ein Feld, das für das Terminal steht.
    QObject *fullBar(QQmlEngine &engine, int width) {
        engine.addImportPath(m_dir.path());
        return create(engine,
            "Window { id: root; width: 700; height: 420; visible: true\n"
            "  property alias bar: sb\n  property var log: []\n  function add(s) { log = log.concat([s]) }\n"
            "  property var alerts: ({})\n  property bool attention: false\n  property string branch: \"kalibrierung-temperaturfuehler\"\n  property bool alone: false\n  property bool crowded: true\n  property int sid: 12\n"
            "  TextInput { objectName: \"terminal\"; focus: true; x: 500; width: 50; height: 20 }\n"
            "  ListModel { id: lm\n    property int revision: 0\n    property bool hasStructure: !root.alone\n    property bool hasNodes: !root.alone\n"
            "    function heads(s) { return [{ hierarchy: true, familyId: \"\", firstOfFamily: false, projectId: \"p\", projectName: \"Messgerät mit langem Namen\", projectShort: \"MG\", projectCount: 5 }] }\n"
            "    function trailingHeads() { return [] }\n    function stops() { return [] }\n    function sourceRow(r) { return r }\n    function rowForSource(r) { return r }\n"
            "    function place(r) { return root.alone ? {} : { inHierarchy: true, nested: true, collapsed: false, role: \"worker\", nodeKind: \"project\", nodeId: \"p\" } }\n"
            "    function waiting(k, i) { return { count: 2, loose: 1, attention: 0, text: \"#7 B-2: Ausnahme\" } }\n    function groupSize(s) { return 1 }\n"
            "    ListElement { windowId: 11; group: \"\"; section: \"_p\"; windowObject: 11 } }\n"
            "  Sidebar { id: sb; width: " + QByteArray::number(width) + "; targetWidth: " + QByteArray::number(width) + "; compact: width === 52; height: 420; windowModel: lm; orderModel: lm; activeRow: 0\n"
            "    monoFamily: \"Menlo\"; newTypeLabel: \"Shell\"; toggleShortcutText: \"Ctrl+B\"; proposalName: \"Kalibrierstand\"\n"
            "    describeWindow: function(w) { return { title: \"Kalibrierung Temperaturfühler\", dir: \"/w/messgeraet/firmware\", prettyDir: \"~/w/messgeraet/firmware\",\n"
            "      branch: root.branch, detached: false, queuedN: root.crowded ? 2 : 0, queueNote: \"\", queueSid: 3, paneN: root.crowded ? 2 : 1, runState: 1, attention: root.attention, controller: false,\n"
            "      others: root.crowded ? [{ sid: 7, title: \"x\", role: \"tester\", roleName: \"Tester\", place: \"Beta\" }] : [],\n"
            "      activeSid: root.sid, typingSid: -1, icon: \"robot\", projectLine: \"Projekt: Messgerät · Worker\", alerts: root.alerts } }\n"
            "    onProposalViewRequested: root.add(\"ansehen\")\n    onProposalDismissRequested: root.add(\"ausblenden\")\n    onWindowCloseRequested: (r) => root.add(\"zu\")\n    onWindowActivated: (r) => root.add(\"auf\")\n"
            "    onNewSessionRequested: root.add(\"neu\")\n    onTypeMenuRequested: (a) => root.add(\"art\") } }\n");
    }
    // Angaben wie aus SessionModel::alertFor; den dringlichsten bestimmt die Regel des Kerns.
    static QVariantMap alertsOf(bool error, bool waiting, bool stalled) {
        qtmux::SessionAlerts a;
        a.error = error; a.waiting = waiting; a.stalled = stalled;
        return {{"alert", int(a.worst())}, {"errors", int(error)}, {"waiting", int(waiting)}, {"stalled", int(stalled)}};
    }

    // Zeichen je Zustand, breit und eingeklappt; es geht dem blauen Punkt vor.
    void stateSignAtTheTile() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        for (const int width : {240, 52}) {
            QScopedPointer<QObject> obj(fullBar(engine, width));
            QVERIFY(obj);
            auto *win = qobject_cast<QQuickWindow *>(obj.data());
            QVERIFY(QTest::qWaitForWindowExposed(win));
            const char *where = width == 52 ? "compactState" : "tileState";
            QTRY_VERIFY(named(win->contentItem(), where));
            QQuickItem *sign = named(win->contentItem(), where);
            const QPointF title = width == 52 ? QPointF() : named(win->contentItem(), "tileTitle")->mapToScene({});
            for (int bits = 0; bits < 8; ++bits)
                for (const bool attention : {false, true}) {
                    const bool e = bits & 4, w = bits & 2, s = bits & 1;
                    obj->setProperty("alerts", alertsOf(e, w, s));
                    obj->setProperty("attention", attention);
                    const QByteArray at = QByteArray::number(width) + (e ? " Fehler" : "") + (w ? " wartet" : "") + (s ? " still" : "") + (attention ? " Aufmerksamkeit" : "");
                    const QString icon = QString::fromLatin1(e ? "x-circle-bold" : w ? "chat-circle-bold" : s ? "pause-circle-bold" : "");
                    QVERIFY2(sign->property("iconName").toString() == icon, at);
                    QVERIFY2((named(sign, "stateIcon") != nullptr) == (bits != 0), at);
                    QQuickItem *dot = named(sign, "stateDot");
                    QVERIFY2((dot != nullptr) == (bits == 0), at);
                    if (dot) QVERIFY2(dot->property("color").value<QColor>() == QColor(attention ? "#2266dd" : "#22aa44"), at);
                    else QVERIFY2(named(sign, "stateIcon")->property("color").value<QColor>() == QColor(e ? "#cc2222" : "#cc8800"), at);
                    QCOMPARE(sign->opacity(), 1.0);   // weniger Bewegung: kein Puls
                    QVERIFY(sceneStill(win));
                    if (width != 52) QCOMPARE(named(win->contentItem(), "tileTitle")->mapToScene({}), title);   // der Name rückt nicht
                }
            const QRectF r = sign->mapRectToScene(QRectF(0, 0, sign->width(), sign->height()));
            if (width == 52) QVERIFY(r.right() <= 52 - 6 && r.top() > 0);
        }
    }

    // Ob es pulst, sagt der Kern (tst_sessionalert); das Zeichen folgt.
    void theSignPulsesWhenTold() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> obj(create(engine, "Window { id: root; width: 100; height: 100; visible: true\n  property alias sign: s\n"
            "  Component.onCompleted: App.reduceMotion = false\n  Component.onDestruction: App.reduceMotion = true\n"
            "  SidebarStateSign { id: s; width: 12; height: 12; alert: 2; attention: true } }\n"));
        QVERIFY(obj);
        QVERIFY(QTest::qWaitForWindowExposed(qobject_cast<QQuickWindow *>(obj.data())));
        auto *sign = obj->property("sign").value<QQuickItem *>();
        QTest::qWait(200);
        QCOMPARE(sign->opacity(), 1.0);
        sign->setProperty("pulses", true);
        QTRY_VERIFY(sign->opacity() < 0.9);
        sign->setProperty("pulses", false);
        QTRY_COMPARE(sign->opacity(), 1.0);
        // Unsichtbar läuft nichts: Jede Kachel trägt zwei Zeichen.
        sign->setVisible(false);
        sign->setProperty("pulses", true);
        QTest::qWait(250);
        QCOMPARE(sign->opacity(), 1.0);
    }

    // Was in welcher Breite an der Kachel steht. Der vorgelesene Name ist in jeder gleich.
    void widthDecidesWhatStands_data() {
        QTest::addColumn<int>("width");
        QTest::addColumn<bool>("alone");
        for (const int w : {52, 180, 200, 209, 210, 240})
            for (const bool alone : {false, true}) QTest::addRow("%d %s", w, alone ? "ohne Aufbau" : "im Aufbau") << w << alone;
    }
    void widthDecidesWhatStands() {
        QFETCH(int, width);
        QFETCH(bool, alone);
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> obj(fullBar(engine, width));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(QTest::qWaitForWindowExposed(win));
        obj->setProperty("alone", alone);
        obj->setProperty("alerts", alertsOf(false, true, false));
        QQuickItem *all = win->contentItem();
        QTest::mouseMove(win, QPoint(600, 400));
        QVERIFY(sceneStill(win));
        const bool open = width != 52, wide = width >= 210;
        const auto stands = [&](const char *n) { return named(all, n) != nullptr; };
        QCOMPARE(stands("tileTitle"), open);
        QCOMPARE(stands("tileBranch"), open);
        QCOMPARE(stands("tileDir"), wide);
        QCOMPARE(visibleText(win, QStringLiteral("▦ 2")) != nullptr, width >= 240 && alone);   // neben der Warteschlange erst ab 240, im Aufbau ab 300
        QCOMPARE(visibleText(win, QStringLiteral("⏱ 2")) != nullptr, open);
        QCOMPARE(visibleText(win, QStringLiteral("#12")) != nullptr, open);
        QCOMPARE(stands("otherNodes"), width >= 240 && alone);       // ebenso
        QCOMPARE(stands("tileClose"), wide);                         // gewählt: breit immer, schmal nur unter dem Zeiger
        QCOMPARE(stands(open ? "tileState" : "compactState"), true);
        if (!alone) {
            QCOMPARE(stands("nodeWaitingBell"), open && !wide);
            QCOMPARE(visibleText(win, QStringLiteral("2 wartet")) != nullptr, wide);
            QCOMPARE(stands("nodeWaitingMark"), !open);
            QCOMPARE(QAccessible::queryAccessibleInterface(findByLabel(all, "projectHead", "Messgerät mit langem Namen"))->text(QAccessible::Name).section(u'\n', 0, 0),
                     QStringLiteral("Projekt Messgerät mit langem Namen, 2 wartet"));
        }
        QQuickItem *tile = named(all, open ? "tileState" : "compactState");
        while (tile && !tile->property("spokenName").isValid()) tile = tile->parentItem();
        QVERIFY(tile);
        QCOMPARE(tile->property("spokenName").toString(), QStringLiteral("#12 Kalibrierung Temperaturfühler, 1 Sitzung wartet auf Eingabe, Projekt: Messgerät · Worker"));
        if (open) {
            // Ohne Branch steht auch schmal das Verzeichnis.
            obj->setProperty("branch", QString());
            QTRY_VERIFY(stands("tileDir") && !stands("tileBranch"));
            obj->setProperty("crowded", false);
            QVERIFY(sceneStill(win));
            QTest::mouseMove(win, centerOf(tile));
            QTRY_VERIFY(stands("tileClose"));
            QVERIFY(sceneStill(win));
            QTest::mouseClick(win, Qt::LeftButton, {}, centerOf(named(all, "tileClose")));
            QTRY_VERIFY(obj->property("log").toStringList().contains(QStringLiteral("zu")));
        }
    }

    // Nichts ragt hinaus, nichts liegt aufeinander, der Name behält Platz.
    void nothingLeavesTheSidebar_data() {
        QTest::addColumn<int>("width");
        QTest::addColumn<bool>("english");
        for (const int w : {52, 180, 209, 210, 240, 420})
            for (const bool en : {false, true}) QTest::addRow("%d %s", w, en ? "en" : "de") << w << en;
    }
    void nothingLeavesTheSidebar() {
        QFETCH(int, width);
        QFETCH(bool, english);
        QTranslator en;
        if (english) QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)) && QCoreApplication::installTranslator(&en));
        const auto back = qScopeGuard([&] { QCoreApplication::removeTranslator(&en); });
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> obj(fullBar(engine, width));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(QTest::qWaitForWindowExposed(win));
        obj->setProperty("alerts", alertsOf(true, true, true));
        obj->setProperty("sid", 1234);
        QTest::mouseMove(win, QPoint(600, 400));
        QVERIFY(sceneStill(win));
        auto *bar = obj->property("bar").value<QQuickItem *>();
        QList<QQuickItem *> texts;
        collectAllTexts(bar, texts);
        const bool spaced = qEnvironmentVariableIsSet("QTMUX_TEST_WIDE_FONT");
        const auto shown = [](QQuickItem *i) { for (; i; i = i->parentItem()) if (!i->isVisible()) return false; return true; };
        QList<QPair<QRectF, QString>> boxes;
        for (QQuickItem *t : std::as_const(texts)) {
            if (!shown(t) || t->width() <= 0 || t->property("text").toString().isEmpty()) continue;
            // Was gezeichnet wird, nicht nur, was das Layout zuteilt.
            // (Mit gesperrter Schrift rechnet Qt gekürzten Text zu schmal; dort zählt die Zuteilung.)
            const qreal drawn = spaced ? t->width() : qMax(t->width(), t->property("contentWidth").toReal());
            QRectF r = t->mapRectToItem(bar, QRectF(0, 0, drawn, t->height()));
            if (!qtmux_test::realFonts()) r = r.intersected(QRectF(0, 0, width, bar->height()));   // die Leiste schneidet ab
            if (r.isEmpty()) continue;
            QVERIFY2(r.left() >= 0 && r.right() <= width, qPrintable(t->property("text").toString() + QStringLiteral(" %1–%2").arg(r.left()).arg(r.right())));
            for (const auto &[o, name] : std::as_const(boxes))
                QVERIFY2(!r.adjusted(0.5, 2, -0.5, -2).intersects(o), qPrintable(t->property("text").toString() + u'|' + name));
            boxes << qMakePair(r, t->property("text").toString());
        }
        QVERIFY(boxes.size() >= (width == 52 ? 2 : 6));
        // Vierstellige Nummer, Warteschlange, Teilfenster, Einzug: Etwas vom Namen bleibt auch dann. Mit Zeichen, die alle 12
        // und mehr breit sind, bleibt nichts; überlappen darf trotzdem nichts.
        if (width != 52 && qtmux_test::realFonts())
            QVERIFY2(named(bar, "tileTitle")->width() >= 16, qPrintable(QString::number(named(bar, "tileTitle")->width())));
    }

    // Was die enge Kachel weglässt, steht im ToolTip, und zwar ganz; eingeklappt nennt das Flyout die Zustände.
    void tooltipAndFlyoutSayTheRest() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> obj(fullBar(engine, 200));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(QTest::qWaitForWindowExposed(win));
        obj->setProperty("alone", true);
        obj->setProperty("alerts", QVariantMap{{"alert", 3}, {"errors", 2}, {"waiting", 1}, {"stalled", 3}});
        QQuickItem *tile = named(win->contentItem(), "tileState");
        while (tile && !tile->property("spokenName").isValid()) tile = tile->parentItem();
        QVERIFY(tile);
        const QString lines = QStringLiteral("2 Sitzungen melden einen Fehler\n1 Sitzung wartet auf Eingabe\n3 Sitzungen stehen still");
        QObject *tip = tile->findChild<QObject *>(QStringLiteral("tileTip")), *fly = nullptr;
        for (QObject *o : tile->findChildren<QObject *>()) if (o->objectName() == QLatin1String("flyoutAlerts")) fly = o;
        QVERIFY(tip && fly);
        const QString text = tip->property("text").toString();
        for (const QString &want : {QStringLiteral("(2 Panes)"), lines, QStringLiteral("/w/messgeraet/firmware"), QStringLiteral("Branch: kalibrierung-temperaturfuehler"),
                                    QStringLiteral("Projekt: Messgerät · Worker"), QStringLiteral("#7 x")})
            QVERIFY2(text.contains(want), qPrintable(want));
        QVERIFY(tip->property("maxLines").toInt() >= text.count(u'\n') + 1);
        QCOMPARE(fly->property("text").toString(), lines);
        obj->setProperty("alerts", QVariantMap{{"alert", 2}, {"errors", 1}, {"waiting", 4}, {"stalled", 1}});
        QCOMPARE(fly->property("text").toString(), QStringLiteral("1 Sitzung meldet einen Fehler\n4 Sitzungen warten auf Eingabe\n1 Sitzung steht still"));
        obj->setProperty("crowded", false);            // ein Pane: nur das Wort, und im Flyout steht es schon
        QCOMPARE(tile->property("alertText").toString(), QStringLiteral("Fehler\nwartet auf Eingabe\nsteht still"));
        QVERIFY(tip->property("maxLines").toInt() >= tip->property("text").toString().count(u'\n') + 1);
        QCOMPARE(fly->property("text").toString(), QString());
    }

    // Eingeklappt bietet der Knopf „Projekt erkannt“ per Rechtsklick dasselbe wie das Band: ansehen und ausblenden.
    void theCollapsedProposalCanBeDismissed() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> obj(fullBar(engine, 52));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(QTest::qWaitForWindowExposed(win));
        QVERIFY(sceneStill(win));
        QQuickItem *hint = named(win->contentItem(), "projectHint");
        QObject *menu = hint->findChild<QObject *>(QStringLiteral("hintMenu"));
        QVERIFY(menu);
        for (const auto &[row, says] : {std::pair{0, "ansehen"}, std::pair{1, "ausblenden"}}) {
            obj->setProperty("log", QVariantList{});
            QTest::mouseClick(win, Qt::RightButton, {}, centerOf(hint));
            QTRY_VERIFY(menu->property("opened").toBool());
            QVERIFY(sceneStill(win));
            QCOMPARE(menuItem(menu, 1)->property("text").toString(), QStringLiteral("Bis zum nächsten Start ausblenden"));
            QTest::mouseClick(win, Qt::LeftButton, {}, centerOf(qobject_cast<QQuickItem *>(menuItem(menu, row))));
            QTRY_VERIFY(!menu->property("visible").toBool());
            QCOMPARE(obj->property("log").toStringList(), QStringList{QString::fromLatin1(says)});
        }
        // Am Band selbst öffnet der Rechtsklick nichts; dort steht das „×“.
        QScopedPointer<QObject> wide(fullBar(engine, 240));
        auto *w2 = qobject_cast<QQuickWindow *>(wide.data());
        QVERIFY(w2 && QTest::qWaitForWindowExposed(w2));
        QVERIFY(sceneStill(w2));
        QTest::mouseClick(w2, Qt::RightButton, {}, centerOf(named(w2->contentItem(), "projectHint")));
        QTest::qWait(50);
        QVERIFY(!named(w2->contentItem(), "projectHint")->findChild<QObject *>(QStringLiteral("hintMenu"))->property("visible").toBool());
    }

    // Eng ist, was am Ende eng ist: Beim Ausklappen läuft die Breite von 52 herauf, die Kachel bleibt dabei in ihrer Fassung.
    void narrowFollowsTheTargetWidth() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> obj(fullBar(engine, 240));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(QTest::qWaitForWindowExposed(win));
        auto *bar = obj->property("bar").value<QQuickItem *>();
        QVERIFY(sceneStill(win));
        bar->setWidth(120);                      // mitten in der Bewegung
        QVERIFY(!bar->property("narrow").toBool());
        QVERIFY(named(win->contentItem(), "tileDir"));
        bar->setProperty("targetWidth", 200);
        QVERIFY(bar->property("narrow").toBool());
        QTRY_VERIFY(!named(win->contentItem(), "tileDir"));
    }

    // „Projekt erkannt“ als Knopf in der schmalen Leiste; kein Klick in der Leiste nimmt dem Terminal die Tastatur. Unter
    // Windows und Linux nähme ein Knopf sie (StrongFocus), darum zählt hier die Regel des Knopfs, nicht nur dieses System.
    void clicksInTheNarrowSidebar() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        for (const int width : {52, 240}) {
            QScopedPointer<QObject> obj(fullBar(engine, width));
            QVERIFY(obj);
            auto *win = qobject_cast<QQuickWindow *>(obj.data());
            QVERIFY(QTest::qWaitForWindowExposed(win));
            win->requestActivate();
            const bool active = QTest::qWaitForWindowActive(win);
            QVERIFY(sceneStill(win));
            QQuickItem *hint = named(win->contentItem(), "projectHint");
            QVERIFY(hint);
            QCOMPARE(hint->width(), width == 52 ? 40.0 : 216.0);
            QCOMPARE(hint->height(), width == 52 ? 36.0 : 24.0);
            QCOMPARE(named(hint, "hintIcon") != nullptr, width == 52);
            QCOMPARE(named(hint, "hintName") != nullptr, width != 52);
            QCOMPARE(hint->property("spokenName").toString(), QStringLiteral("Projekt erkannt: Kalibrierstand. Klick: ansehen"));
            QTest::mouseClick(win, Qt::LeftButton, {}, centerOf(hint));
            QTRY_COMPARE(obj->property("log").toStringList(), QStringList{QStringLiteral("ansehen")});
            QList<QQuickItem *> parts{win->contentItem()};
            int buttons = 0;
            for (qsizetype i = 0; i < parts.size(); ++i) {
                parts << parts.at(i)->childItems();
                if (!parts.at(i)->inherits("QQuickAbstractButton")) continue;
                QCOMPARE(parts.at(i)->property("focusPolicy").toInt(), int(Qt::NoFocus));
                ++buttons;
                if (parts.at(i)->isVisible()) QTest::mouseClick(win, Qt::LeftButton, {}, centerOf(parts.at(i)));
            }
            QCOMPARE(buttons, 2);
            QVERIFY(obj->property("log").toStringList().contains(QStringLiteral("neu")));
            if (active) QCOMPARE(win->activeFocusItem()->objectName(), QStringLiteral("terminal"));
        }
    }

    // Das Band über dem Terminal: unter 480 der kurze Satz, immer mit dem Kürzel, das gerade gilt.
    void broadcastBand() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> band(create(engine, "BroadcastBand { width: 480; shortcutText: \"⇧⌘B\" }\n"));
        QVERIFY(band);
        QQuickItem *text = named(qobject_cast<QQuickItem *>(band.data()), "bandText");
        const auto says = [&] { return text->property("text").toString(); };
        QCOMPARE(says(), QStringLiteral("⟫ Eingabe geht an ALLE Sessions — ⇧⌘B zum Beenden"));
        band->setProperty("width", 479);
        QCOMPARE(says(), QStringLiteral("⟫ Eingabe an ALLE Sessions · ⇧⌘B beendet"));
        band->setProperty("shortcutText", QString());
        QCOMPARE(says(), QStringLiteral("⟫ Eingabe an ALLE Sessions"));
        band->setProperty("width", 900);
        QCOMPARE(says(), QStringLiteral("⟫ Eingabe geht an ALLE Sessions"));
        QVERIFY(text->x() >= 8 && text->x() + text->width() <= 900 - 8);
    }

    // Kopf für Familie und Projekt: Zähler, „wartet“ nur eingeklappt, Klick und Rechtsklick je
    // Zeile, Knoten unter der Maus, schmale Leiste mit Kürzel.
    void nodeHeaderInWindow() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> obj(create(engine,
            "Window { id: root; width: 300; height: 200; visible: true\n"
            "  property alias node: nh\n  property var log: []\n  property bool famC: false\n  property bool projC: false\n  property int famLoose: 0\n"
            "  SidebarNodeHeader { id: nh; width: 240; familyWait: ({ count: 2, loose: root.famLoose, attention: 1, text: \"x\" });\n"
            "    projectWait: ({ count: 1, loose: 0, attention: 0, text: \"#7 B-2: Ausnahme\" })\n"
            "    head: ({ hierarchy: true, familyId: \"f\", familyName: \"Werkstatt\", familyShort: \"WE\", familyCount: 5,\n"
            "             familyCollapsed: root.famC, firstOfFamily: true, projectId: \"p\", projectName: \"Alpha\",\n"
            "             projectShort: \"AL\", projectCount: 3, projectCollapsed: root.projC })\n"
            "    onToggleRequested: (k, i) => root.log = root.log.concat([\"toggle \" + k + \" \" + i])\n"
            "    onMenuRequested: (k, i) => root.log = root.log.concat([\"menu \" + k + \" \" + i]) } }\n"));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(QTest::qWaitForWindowExposed(win));
        auto *node = obj->property("node").value<QQuickItem *>();
        QCOMPARE(node->height(), 62.0);
        QVERIFY(visibleText(win, QStringLiteral("Werkstatt")) && visibleText(win, QStringLiteral("5")));
        QVERIFY(visibleText(win, QStringLiteral("Alpha")) && visibleText(win, QStringLiteral("3")));
        QCOMPARE(countNamed(node, "nodeWaiting"), 0);   // offen: die Kacheln zeigen es selbst
        QCOMPARE(countNamed(node, "nodeAttention"), 0);
        obj->setProperty("famLoose", 1);                // was an keiner Kachel steht, sagt der Kopf
        QTRY_VERIFY(visibleText(win, QStringLiteral("2 wartet")));
        obj->setProperty("famLoose", 0);
        QTRY_COMPARE(countNamed(node, "nodeWaiting"), 0);
        QTest::mouseClick(win, Qt::LeftButton, {}, centerOf(visibleText(win, QStringLiteral("Alpha"))));
        QTest::mouseClick(win, Qt::RightButton, {}, centerOf(visibleText(win, QStringLiteral("Werkstatt"))));
        QTRY_COMPARE(obj->property("log").toStringList(),
                     (QStringList{QStringLiteral("toggle project p"), QStringLiteral("menu family f")}));
        auto keyAt = [&](qreal y) {
            QVariant v;
            QMetaObject::invokeMethod(node, "keyAt", Q_RETURN_ARG(QVariant, v), Q_ARG(QVariant, y));
            return v.toString();
        };
        QCOMPARE(keyAt(10), QStringLiteral("f:f"));
        QCOMPARE(keyAt(40), QStringLiteral("p:p"));
        QCOMPARE(keyAt(80), QString());
        obj->setProperty("projC", true);
        QTRY_VERIFY(visibleText(win, QStringLiteral("1 wartet")));
        // Familie eingeklappt: nur ihre Zeile bleibt.
        obj->setProperty("famC", true);
        QTRY_COMPARE(node->height(), 34.0);
        QVERIFY(visibleText(win, QStringLiteral("2 wartet")));
        QVERIFY(visibleText(win, QStringLiteral("● 1")));
        QVERIFY(!visibleText(win, QStringLiteral("Alpha")));
        obj->setProperty("famC", false);
        node->setProperty("compact", true);
        QTRY_COMPARE(node->height(), 36.0);
        QCOMPARE(countNamed(node, "nodeWaitingMark"), 2);
        QVERIFY(visibleText(win, QStringLiteral("WE")) && visibleText(win, QStringLiteral("AL")));
        QCOMPARE(countNamed(node, "foldMarkCompact"), 1);     // Alpha ist zu, die Familie offen
        QVERIFY(!visibleText(win, QStringLiteral("Werkstatt")));
    }

    // Befund des Owners: Gruppe und Projekt gleichen Namens sahen gleich aus. Neben Projekten trägt die
    // Gruppe das Wort „Gruppe“, das Projekt sein Kürzel im Kästchen; ohne Projekte bleibt der Gruppenkopf,
    // wie er war. Die Zeichen gehen in einer schmalen Leiste mit langem Namen nicht verloren.
    void groupAndProjectLookDifferent() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> obj(create(engine,
            "Window { id: root; width: 300; height: 200; visible: true\n"
            "  property alias grp: g\n  property alias node: nh\n  property alias plain: p\n"
            "  SidebarGroupHeader { id: g; width: 156; section: \"geraet mit einem langen Namen\"; groupCount: 1; named: true }\n"
            "  SidebarGroupHeader { id: p; y: 40; width: 156; section: \"geraet\"; groupCount: 1 }\n"
            "  SidebarNodeHeader { id: nh; y: 80; width: 156; head: ({ hierarchy: true, familyId: \"f\", familyName: \"Fam\", familyShort: \"FA\",\n"
            "    firstOfFamily: true, projectId: \"p\", projectName: \"geraet mit einem langen Namen\", projectShort: \"GE\", projectCount: 2 }) } }\n"));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(QTest::qWaitForWindowExposed(win));
        auto item = [&](const char *n) { return obj->property(n).value<QQuickItem *>(); };
        QQuickItem *word = named(item("grp"), "groupWord");
        QVERIFY(word && word->isVisible() && word->width() > 0);
        QVERIFY(word->mapToItem(item("grp"), QPointF(word->width(), 0)).x() <= 156);
        // `named` findet nur Sichtbares.
        QVERIFY(!named(item("plain"), "groupWord"));
        QVERIFY(named(item("node"), "familyHead") && !named(named(item("node"), "familyHead"), "nodeBadge"));
        QQuickItem *badge = named(named(item("node"), "projectHead"), "nodeBadge");
        QVERIFY(badge && badge->width() > 0);
        QVERIFY(visibleText(win, QStringLiteral("GE")));
        if (const QString dir = qEnvironmentVariable("QTMUX_ROLEUI_SHOT_DIR"); !dir.isEmpty())
            win->grabWindow().save(dir + QStringLiteral("/koepfe.png"));
    }

    // V7: Ein gekürzter Name hat auch in der breiten Leiste einen Tooltip mit dem ganzen Namen,
    // ein ungekürzter keinen. Gilt für Familie, Projekt und den Hinweis.
    void shortenedNamesHaveATooltip() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> obj(create(engine,
            "Window { id: root; width: 440; height: 200; visible: true\n"
            "  property alias node: nh\n  property alias hint: ph\n  property string n: \"Kurz\"\n  property var log: []\n"
            "  SidebarNodeHeader { id: nh; width: 200; head: ({ hierarchy: true, familyId: \"f\", familyName: \"F\" + root.n, familyShort: \"F\",\n"
            "    familyCount: 1, familyCollapsed: false, firstOfFamily: true, projectId: \"p\", projectName: \"P\" + root.n, projectShort: \"P\",\n"
            "    projectCount: 1, projectCollapsed: false }) }\n"
            "  ProjectHint { id: ph; y: 100; width: 420; name: root.n; onViewRequested: root.log = root.log.concat([\"view\"])\n"
            "    onDismissRequested: root.log = root.log.concat([\"dismiss\"]) } }\n"));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(QTest::qWaitForWindowExposed(win));
        auto *node = obj->property("node").value<QQuickItem *>();
        auto *hint = obj->property("hint").value<QQuickItem *>();
        struct Case { QQuickItem *area; QString tip, prefix; };
        const QList<Case> cases{{named(node, "familyHead"), QStringLiteral("nodeTip"), QStringLiteral("Familie F")},
                                {named(node, "projectHead"), QStringLiteral("nodeTip"), QStringLiteral("Projekt P")},
                                {hint, QStringLiteral("hintTip"), QStringLiteral("Projekt erkannt: ")}};
        const QString longName = QStringLiteral("Ein Name, der in keine Leiste dieser Breite passt und gekürzt wird");
        for (const Case &c : cases) {
            QVERIFY(c.area);
            auto *tip = c.area->findChild<QObject *>(c.tip);
            QVERIFY(tip);
            QTest::mouseMove(win, QPoint(430, 190));
            obj->setProperty("n", longName);
            QTest::mouseMove(win, c.area->mapToScene(QPointF(40, c.area->height() - 10)).toPoint());
            QTRY_VERIFY2(tip->property("opened").toBool(), qPrintable(c.prefix));
            QVERIFY(tip->property("text").toString().startsWith(c.prefix + longName));
            obj->setProperty("n", QStringLiteral("K"));
            QTRY_VERIFY2(!tip->property("visible").toBool(), qPrintable(c.prefix));
        }
        // × blendet aus und öffnet nicht zugleich; daneben öffnet der Klick wie bisher.
        QQuickItem *close = named(hint, "hintClose");
        QVERIFY(close);
        QTest::mouseClick(win, Qt::LeftButton, {}, centerOf(close));
        QTRY_COMPARE(obj->property("log").toStringList(), QStringList{QStringLiteral("dismiss")});
        QTest::mouseClick(win, Qt::LeftButton, {}, centerOf(named(hint, "hintName")));
        QTRY_COMPARE(obj->property("log").toStringList(), (QStringList{QStringLiteral("dismiss"), QStringLiteral("view")}));
    }

    // QTMUX-174: Endet der Puls, setzt er die Deckkraft des EIGENEN Teils zurück. Eine Animation
    // hat kein `parent`; der Name fand den Elternteil der Kachel, also die Fläche der Liste.
    void pulseStopTouchesOnlyItself() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> obj(create(engine,
            "Window { id: root; width: 300; height: 200; visible: true\n"
            "  property alias list: lv\n  property bool attention: true\n"
            "  Component.onCompleted: App.reduceMotion = false\n"
            "  Component.onDestruction: App.reduceMotion = true\n"
            "  ListView { id: lv; width: 240; height: 200; model: ListModel { ListElement { windowId: 1; group: \"\" } }\n"
            "    delegate: SidebarTile { windowObject: null; activeRow: 0; compact: true\n"
            "      info: ({ title: \"T\", dir: \"\", prettyDir: \"\", branch: \"\", detached: false, queuedN: 0,\n"
            "               queueNote: \"\", queueSid: -1, paneN: 1, runState: 1, attention: root.attention,\n"
            "               controller: false, activeSid: 1, typingSid: -1, icon: \"robot\" }) } } }\n"));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(QTest::qWaitForWindowExposed(win));
        auto *lv = obj->property("list").value<QQuickItem *>();
        auto *area = lv->property("contentItem").value<QQuickItem *>();
        QVERIFY(area);
        QTRY_COMPARE(lv->property("count").toInt(), 1);
        area->setOpacity(0.5);
        // Der Puls läuft: Mindestens ein Teil ist gedimmt. Danach läuft der Umlauf zu Ende, und
        // jeder Teil steht wieder auf voller Deckkraft; erst dann hat das Ende etwas gesetzt.
        QList<QQuickItem *> parts;
        const std::function<void(QQuickItem *)> walk = [&](QQuickItem *i) {
            for (QQuickItem *c : i->childItems()) { parts << c; walk(c); }
        };
        walk(area);
        const auto dimmed = [&] {
            return std::count_if(parts.cbegin(), parts.cend(), [](QQuickItem *i) { return i->isVisible() && i->opacity() < 0.95; });
        };
        QTRY_VERIFY(dimmed() > 0);
        obj->setProperty("attention", false);
        QTRY_COMPARE(dimmed(), 0);
        QTRY_VERIFY(std::all_of(parts.cbegin(), parts.cend(), [](QQuickItem *i) { return !i->isVisible() || i->opacity() == 1.0; }));
        QVERIFY(sceneStill(win));
        QCOMPARE(area->opacity(), 0.5);
    }

    // Der ruhende Zeiger und der Hinweis (Befund der Tranche 6): Ohne Hinweis liegt die erste
    // Kachel unter dem Zeiger und zeigt ihren ToolTip oberhalb. Kommt der Hinweis zurück, rückt
    // die Kachel weg, der ToolTip muss zugehen, und der erste Klick trifft den Hinweis.
    void restingPointerHitsTheHint() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> obj(create(engine,
            "Window { id: root; width: 560; height: 420; visible: true\n"
            "  property alias bar: sb\n  property int views: 0\n  property int acts: 0\n"
            "  ListModel { id: lm\n"
            "    ListElement { windowId: 11; group: \"\"; windowObject: 11 }\n"
            "    ListElement { windowId: 12; group: \"\"; windowObject: 12 } }\n"
            "  Sidebar { id: sb; width: 240; height: 420; windowModel: lm; activeRow: 0\n"
            "    newTypeLabel: \"Zsh\"; toggleShortcutText: \"Ctrl+B\"; proposalName: \"P\"\n"
            "    describeWindow: function(w) { return { title: \"T\" + w, dir: \"/a/ein/langes/verzeichnis/mit/vielen/ebenen/projekt\", prettyDir: \"~/d\",\n"
            "      branch: \"main\", detached: false, queuedN: 0, queueNote: \"\", queueSid: -1, paneN: 2,\n"
            "      runState: 1, attention: false, controller: false, activeSid: w - 10, typingSid: -1,\n"
            "      icon: \"robot\" } }\n"
            "    isGroupCollapsed: function(name) { return false }\n"
            "    groupSize: function(name) { return 0 }\n"
            "    onProposalViewRequested: root.views++\n"
            "    onWindowActivated: (r) => root.acts++ } }\n"));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(QTest::qWaitForWindowExposed(win));
        QObject *bar = obj->property("bar").value<QObject *>();
        // Offener ToolTip einer Kachel (sein Text beginnt mit dem Titel).
        auto openTip = [&]() -> QObject * {
            for (QObject *o : tooltipsOf(win->contentItem()))
                if (o->property("visible").toBool() && o->property("opened").toBool()
                    && o->property("text").toString().startsWith(QStringLiteral("T1"))) return o;
            return nullptr;
        };
        QQuickItem *view = visibleText(win, QStringLiteral("Ansehen …"));
        QVERIFY(view);
        const QPoint p = centerOf(view);
        QTest::mouseMove(win, p + QPoint(-20, 0));
        QTest::mouseMove(win, p);
        const int withHint = centerOf(visibleText(win, QStringLiteral("T11"))).y();
        bar->setProperty("proposalName", QString());
        // In der App meldet Qt das Überfahren je Bild auch ohne Bewegung; offscreen braucht die
        // nachgerückte Kachel dafür eine. Danach ruht der Zeiger.
        QTRY_VERIFY(centerOf(visibleText(win, QStringLiteral("T11"))).y() < withHint);
        QTest::mouseMove(win, p + QPoint(1, 0));
        QTest::mouseMove(win, p);
        QTRY_VERIFY(openTip());                      // Kachel nachgerückt, ToolTip offen
        QObject *tip = openTip();
        auto *tipItem = tip->property("contentItem").value<QQuickItem *>()->parentItem();
        bar->setProperty("proposalName", QStringLiteral("P"));
        QTRY_VERIFY(visibleText(win, QStringLiteral("Ansehen …")));
        // Vorbedingung des Befunds: Der ToolTip liegt an der Stelle des Klicks (hängt an Schriftmaßen).
        const QRectF r = tipItem->mapRectToScene(QRectF(0, 0, tipItem->width(), tipItem->height()));
        if (!qtmux_test::realFonts() && !(r.left() <= p.x() && p.x() <= r.right()))
            QSKIP("Ohne echte Schriftmaße liegt der ToolTip nicht über dem Hinweis; der Befund lässt sich so nicht nachstellen.");
        QVERIFY2(r.left() <= p.x() && p.x() <= r.right(), "ToolTip liegt nicht über dem Hinweis");
        QTRY_VERIFY(!tip->property("visible").toBool());
        QTest::mouseClick(win, Qt::LeftButton, {}, p);
        QTRY_COMPARE(obj->property("views").toInt(), 1);
        QCOMPARE(obj->property("acts").toInt(), 0);
        // Eine echte Bewegung auf der Kachel zeigt den ToolTip wieder.
        const QPoint t = centerOf(visibleText(win, QStringLiteral("T11")));
        QTest::mouseMove(win, t);
        QTest::mouseMove(win, t + QPoint(6, 2));
        QTRY_VERIFY(openTip());
    }

    // Ein ToolTip nimmt nie einen Klick an, der einem Element darunter gilt.
    void toolTipLetsClicksThrough() {
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> obj(create(engine,
            "Window { id: root; width: 300; height: 200; visible: true\n"
            "  property int taps: 0\n  property int clicks: 0\n  property alias tip: tip\n"
            "  Item { width: 150; height: 200; TapHandler { onTapped: root.taps++ } }\n"
            "  MouseArea { x: 150; width: 150; height: 200; onClicked: root.clicks++ }\n"
            "  Item { id: anchor; y: 150; width: 300; height: 20\n"
            "    AppToolTip { id: tip; delay: 0; x: 0; y: -120; width: 300; height: 100; text: \"Tipp\" } } }\n"));
        QVERIFY(obj);
        auto *win = qobject_cast<QQuickWindow *>(obj.data());
        QVERIFY(QTest::qWaitForWindowExposed(win));
        QObject *tip = obj->property("tip").value<QObject *>();
        for (const QPoint &p : {QPoint(75, 80), QPoint(225, 80)}) {
            QVERIFY(QMetaObject::invokeMethod(tip, "open"));
            QTRY_VERIFY(tip->property("opened").toBool());
            auto *it = tip->property("contentItem").value<QQuickItem *>()->parentItem();
            QVERIFY(it->mapRectToScene(QRectF(0, 0, it->width(), it->height())).contains(p));
            QTest::mouseClick(win, Qt::LeftButton, {}, p);
        }
        QCOMPARE(obj->property("taps").toInt(), 1);
        QCOMPARE(obj->property("clicks").toInt(), 1);
    }

    // Die gewanderten Texte kommen mit der gebauten englischen Übersetzung englisch heraus.
    // Kontext = Dateiname; ein neuer Kontext ohne Übersetzung bliebe sonst still deutsch.
    void englishTexts_data() {
        QTest::addColumn<QString>("context");
        QTest::addColumn<QString>("source");
        QTest::addColumn<QString>("english");
        auto row = [](const char *ctx, const char *src, const char *en) {
            QTest::newRow((QByteArray(ctx) + ": " + src).constData())
                << QString::fromUtf8(ctx) << QString::fromUtf8(src) << QString::fromUtf8(en);
        };
        row("GroupContextMenu", "Gruppe nach oben", "Move Group Up");
        row("GroupContextMenu", "Gruppe nach unten", "Move Group Down");
        row("GroupContextMenu", "Gruppe umbenennen …", "Rename group …");
        row("GroupContextMenu", "Gruppe auflösen", "Dissolve group");
        row("WindowContextMenu", "Wartende Nachrichten …", "Waiting messages …");
        row("WindowContextMenu", "Eingabe freigeben (Zeile ist leer)", "Release input (line is empty)");
        row("WindowContextMenu", "Umbenennen …", "Rename …");
        row("WindowContextMenu", "Automatischer Name", "Automatic Name");
        row("WindowContextMenu", "Arbeitsverzeichnis öffnen", "Open working directory");
        row("WindowContextMenu", "Pfad kopieren", "Copy path");
        row("WindowContextMenu", "Gruppe", "Group");
        row("WindowContextMenu", "Neue Gruppe …", "New group …");
        row("WindowContextMenu", "Aus Gruppe entfernen", "Remove from group");
        row("WindowContextMenu", "Fenster schließen", "Close Window");
        row("WindowContextMenu", "Controller-Markierung entfernen", "Remove Controller Marker");
        row("SidebarTile", "%1 Panes", "%1 panes");
        row("SidebarTile", "Commit: %1", "Commit: %1");
        row("SidebarTile", "Branch: %1", "Branch: %1");
        row("SidebarTile", "Klick auf ⏱ zeigt den Text", "click ⏱ to see the text");
        row("SidebarFlyout", "%1 Panes", "%1 panes");
        row("SidebarTile", "wartet auf Sie", "waiting for you");
        row("SidebarTile", "beauftragt", "assigned");
        row("SidebarTile", "in Arbeit", "in progress");
        row("SidebarTile", "zur Prüfung", "in review");
        row("SidebarTile", "Nachbesserung", "rework");
        row("SidebarTile", "freigegeben", "approved");
        row("SidebarTile", "darf ausliefern", "cleared to ship");
        row("SidebarTile", "Weitere Sitzungen hier:", "Other sessions here:");
        row("SidebarTile", "Prüfschritte: %1 von %2 bestanden", "Checks: %1 of %2 passed");
        row("SidebarTile", "… und %1 weitere Prüfschritte", "… and %1 more checks");
        row("SidebarTile", "… und 1 weiterer Prüfschritt", "… and 1 more check");
        row("SidebarTile", "ausgenommen", "skipped");
        row("SidebarNodeHeader", "%1 wartet", "%1 waiting");
        row("NodeContextMenu", "Ausklappen", "Expand");
        row("NodeContextMenu", "Einklappen", "Collapse");
        row("NodeContextMenu", "Übersicht öffnen", "Open overview");
        row("NodeContextMenu", "Rollensatz anlegen …", "Create role set …");
        row("NodeContextMenu", "Projekteinstellungen …", "Project settings …");
        row("NodeContextMenu", "Projekt löschen …", "Delete project …");
        row("WindowContextMenu", "Rolle und Zugehörigkeit …", "Role and membership …");
        row("Sidebar", "Seitenleiste ausklappen (%1)", "Expand sidebar (%1)");
        row("Sidebar", "Seitenleiste einklappen (%1)", "Collapse sidebar (%1)");
        row("SidebarFlyout", "Gruppe: %1", "Group: %1");
        row("SidebarFlyout", "Exakt wiederherstellbar", "Can be restored exactly");
        row("SidebarFlyout", "Nicht exakt wiederherstellbar", "Can't be restored exactly");
    }
    void englishTexts() {
        QFETCH(QString, context);
        QFETCH(QString, source);
        QFETCH(QString, english);
        QTranslator en;
        QVERIFY2(en.load(QStringLiteral(QTMUX_EN_QM)), QTMUX_EN_QM);
        QCOMPARE(en.translate(context.toUtf8().constData(), source.toUtf8().constData()), english);
    }

    // Und im geladenen Objekt: Mit dem Übersetzer installiert zeigt das Menü Englisch.
    void englishAtRuntime() {
        QTranslator en;
        QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)));
        QVERIFY(QCoreApplication::installTranslator(&en));
        QQmlEngine engine;
        engine.addImportPath(m_dir.path());
        QScopedPointer<QObject> menu(create(engine, "GroupContextMenu {}\n"));
        QCoreApplication::removeTranslator(&en);
        QVERIFY(menu);
        QCOMPARE(menuTexts(menu.data()).first(), QStringLiteral("Move Group Up"));
    }
};

int main(int argc, char **argv) {
    // Ohne Display lauffähig (CI, SSH): offscreen, sofern nichts anderes verlangt ist.
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    tst_sidebarqml t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_sidebarqml.moc"
