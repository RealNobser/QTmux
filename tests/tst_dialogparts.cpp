// Bausteine der Dialoge aus dem echten Modul (QTMUX-187): DialogTextArea, KindSwitch, OptionList, NoticeBox und
// die zweite Zeile der AppComboBox.
//
// Wird rot, wenn
//   1. Tab im mehrzeiligen Feld einen Tabulator schreibt statt es zu verlassen, Enter darin keine neue Zeile
//      macht oder ⌘/Strg+Enter nicht (oder gehalten mehrfach) meldet;
//   2. das Feld mehr als die Höchstlänge annimmt oder beim Kürzen Text verliert, der schon dastand;
//   3. ein gesetzter Wert als Eingabe des Menschen gemeldet wird oder die Bindung reißt;
//   4. die Auswahlen mehr als eine Station für Tab sind, die Pfeiltasten nicht wählen oder `currentId`
//      selbst geschrieben wird;
//   5. Namen als Formatierung gedeutet werden;
//   6. eine Liste ohne zweite Zeile anders hoch ist als vorher;
//   7. ein Klick verloren geht, weil unter dem Druck die Knopfreihe rückt oder der Inhalt rollt, oder einer
//      wirkt, obwohl der Knopf gesperrt wurde oder der Inhalt gewechselt hat.
#include "DialogSettled.h"
#include "SceneStill.h"
#include "UiTestEnv.h"

#include <QGuiApplication>
#include <QClipboard>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QtQml/QQmlExtensionPlugin>

#include <memory>

Q_IMPORT_QML_PLUGIN(QTmuxPlugin)

/// Steht für `Updates` aus main.cpp: UpdateButton fragt dort nach Icons, hier gibt es keine.
class NoIcons : public QObject {
    Q_OBJECT
public:
    Q_INVOKABLE QUrl iconSource(const QString &) const { return {}; }
};

class TestDialogParts : public QObject {
    Q_OBJECT
    QTemporaryDir m_settings;
    NoIcons m_icons;
    std::unique_ptr<QQmlApplicationEngine> m_engine;
    QQuickWindow *m_win = nullptr;

    QObject *prop(const char *n) const { return m_win->property(n).value<QObject *>(); }
    QQuickItem *item(const char *n) const { return qobject_cast<QQuickItem *>(prop(n)); }
    static QQuickItem *named(QQuickItem *root, const QString &name)
    {
        if (!root) return nullptr;
        if (root->objectName() == name) return root;
        for (QQuickItem *c : root->childItems())
            if (QQuickItem *f = named(c, name)) return f;
        return nullptr;
    }
    QQuickItem *area() const { return named(item("area"), QStringLiteral("textArea")); }
    QString value() const { return m_win->property("value").toString(); }
    void focus(QQuickItem *i) { i->forceActiveFocus(Qt::TabFocusReason); QTRY_VERIFY(i->hasActiveFocus()); }
    void clickAt(QQuickItem *i)
    {
        QVERIFY(i);
        QTest::mouseClick(m_win, Qt::LeftButton, {}, i->mapToScene(QPointF(i->width() / 2, i->height() / 2)).toPoint());
    }

    /// Ein Dialog mit rollendem Inhalt und Knopfreihe, eigene Szene. `height` ist die Höhe des Dialogs.
    void loadHeldDialog(int height)
    {
        m_engine = std::make_unique<QQmlApplicationEngine>();
        m_engine->rootContext()->setContextProperty(QStringLiteral("Updates"), &m_icons);
        m_engine->loadData(R"qml(
            import QtQuick
            import QtQuick.Controls.Basic
            import QtQuick.Layouts
            import QTmux
            ApplicationWindow {
                id: win
                width: 500; height: 600; visible: true
                property int free: 0
                property int locked: 0
                property int inRow: 0
                property string rowText: "Gut"
                property alias dlg: d
                property alias body: b
                AppDialog {
                    id: d
                    property string content: "eins"
                    shownState: content
                    width: 400
                    header: null
                    buttonArea: row
                    contentItem: ColumnLayout {
                        DialogBody {
                            id: b
                            spacing: 8
                            Item { implicitHeight: 60 }
                            UpdateButton { objectName: "free"; text: "Frei"; onClicked: ++win.free }
                            UpdateButton { objectName: "locked"; text: "Gesperrt"; enabled: !d.settling; onClicked: ++win.locked }
                            Item { implicitHeight: 200 }
                            DialogField { objectName: "field"; Layout.fillWidth: true }
                            Item { implicitHeight: 200 }
                            UpdateButton { objectName: "last"; text: "Unten" }
                        }
                        RowLayout {
                            id: row
                            UpdateButton { text: win.rowText }
                            UpdateButton { objectName: "inRow"; text: "Abbrechen"; onClicked: ++win.inRow }
                        }
                    }
                }
            }
        )qml");
        QVERIFY(!m_engine->rootObjects().isEmpty());
        m_win = qobject_cast<QQuickWindow *>(m_engine->rootObjects().constFirst());
        QVERIFY(m_win);
        QObject *d = prop("dlg");
        d->setProperty("height", height);
        QMetaObject::invokeMethod(d, "open");
        QTRY_VERIFY(d->property("opened").toBool());
        QVERIFY(dialogsSettled(d));
        QVERIFY(sceneStill(m_win));
        lock()->setProperty("interval", 60000);   // ab hier entscheidet nicht das Tempo des Rechners
    }
    QObject *lock() const { return prop("dlg")->property("settleLock").value<QObject *>(); }
    QQuickItem *held(const char *n) const { return named(m_win->contentItem()->parentItem() ? m_win->contentItem()->parentItem() : m_win->contentItem(), QString::fromLatin1(n)); }
    QQuickItem *flick() const
    {
        QQuickItem *i = held("free");
        while (i && !i->inherits("QQuickFlickable")) i = i->parentItem();
        return i;
    }
    static QPoint centre(QQuickItem *i) { return i->mapToScene(QPointF(i->width() / 2, i->height() / 2)).toPoint(); }

private slots:
    void initTestCase()
    {
        QVERIFY(m_settings.isValid());
        QStandardPaths::setTestModeEnabled(true);
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settings.path());
        QCoreApplication::setOrganizationName(QStringLiteral("QTmuxTest"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_dialogparts"));
        qtmux_test::applyWideFontIfAsked();
    }
    void init()
    {
        QTest::failOnWarning(QRegularExpression(QStringLiteral("ReferenceError|TypeError|is not defined|Unable to assign|Binding loop")));
        m_engine = std::make_unique<QQmlApplicationEngine>();
        m_engine->loadData(R"qml(
            import QtQuick
            import QtQuick.Controls.Basic
            import QtQuick.Layouts
            import QTmux
            ApplicationWindow {
                id: win
                width: 460; height: 860; visible: true
                color: Theme.bgMain
                palette.text: Theme.textBright
                palette.windowText: Theme.textBright
                palette.buttonText: Theme.textBright
                palette.button: Theme.bgElevated
                property string value: ""
                property string wanted: "one"
                property string kind: "test"
                property bool takes: true
                property int submits: 0
                property int edits: 0
                property list<string> asked: []
                property alias before: beforeField
                property alias area: a
                property alias sw: s
                property alias options: o
                property alias warnBox: w
                property alias combo: c
                property alias plain: p
                ColumnLayout {
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 16 }
                    spacing: 12
                    DialogField { id: beforeField; Layout.fillWidth: true; text: "Unit-Tests" }
                    DialogTextArea {
                        id: a
                        Layout.fillWidth: true
                        maximumLength: 40
                        value: win.value
                        accessibleName: "Anweisung"
                        onEdited: (t) => { ++win.edits; win.value = t }
                        onSubmitted: ++win.submits
                    }
                    KindSwitch {
                        id: s
                        model: [{ id: "test", label: "Test", role: "tester" }, { id: "review", label: "Review", role: "reviewer" }]
                        currentId: win.kind
                        accessibleName: "Art"
                        onActivated: (id) => { win.asked.push(id); if (win.takes) win.kind = id }
                    }
                    OptionList {
                        id: o
                        Layout.fillWidth: true
                        model: [{ id: "you", title: "Nur <b>Sie</b>", sub: "Jede Auslieferung wartet unter „Wartet auf Sie“ auf Ihre Freigabe." },
                                { id: "agent", title: "Ein Agent: die nächsthöhere Stelle", sub: "Der Coordinator gibt für seine Worker frei, der Meta-Coordinator für den Coordinator." }]
                        currentId: win.wanted
                        accessibleName: "Freigabe"
                        onActivated: (id) => { win.asked.push(id); if (win.takes) win.wanted = id }
                    }
                    NoticeBox { id: w; Layout.fillWidth: true; level: "severe"; title: "Dann geht Arbeit hinaus, ohne dass <i>Sie</i> gefragt werden."; text: "Push, Tag und Release lassen sich danach meist nicht zurücknehmen." }
                    NoticeBox { Layout.fillWidth: true; level: "warn"; title: "Niemand im Projekt oder in der Familie ist Tester. Jeder Auftrag bleibt an diesem Schritt stehen."
                                Button { text: "Sitzung zum Tester machen …"; implicitHeight: 28 } }
                    NoticeBox { Layout.fillWidth: true; text: "Für den Prüfschritt „Datenschutz-Review“ gibt es noch keinen Prüfer." }
                    NoticeBox { Layout.fillWidth: true; level: "plain"; title: "Neues Prüfprofil"
                                DialogField { Layout.fillWidth: true; text: "Datenschutz" } }
                    AppComboBox {
                        id: c
                        Layout.fillWidth: true
                        implicitHeight: 28
                        textRole: "label"; subRole: "sub"
                        model: [{ label: "Jeder Reviewer", sub: "Der Schritt verlangt kein Prüfprofil." },
                                { label: "Nur Reviewer mit Prüfprofil „Sicherheit“", sub: "Kennt die Schutzregeln für Eingaben von außen." },
                                { label: "Neues Prüfprofil …", sub: "" }]
                    }
                    AppComboBox { id: p; Layout.fillWidth: true; textRole: "label"; model: [{ label: "eins", sub: "zwei" }] }
                }
            })qml");
        QVERIFY(!m_engine->rootObjects().isEmpty());
        m_win = qobject_cast<QQuickWindow *>(m_engine->rootObjects().first());
        QVERIFY(m_win && QTest::qWaitForWindowExposed(m_win));
    }
    void cleanup() { m_engine.reset(); m_win = nullptr; }

    void tabLeavesAndEnterStays()
    {
        NEEDS_ACTIVE_WINDOW(m_win);
        focus(item("before"));
        QTest::keyClick(m_win, Qt::Key_Tab);
        QTRY_VERIFY(area()->hasActiveFocus());
        QTest::keyClick(m_win, 'a');
        QTest::keyClick(m_win, Qt::Key_Return);
        QTest::keyClick(m_win, 'b');
        QCOMPARE(value(), QStringLiteral("a\nb"));
        QCOMPARE(m_win->property("submits").toInt(), 0);
        QTest::keyClick(m_win, Qt::Key_Tab);
        QTRY_VERIFY(item("sw")->hasActiveFocus());
        QVERIFY(item("sw")->property("visualFocus").toBool());
        QTest::keyClick(m_win, Qt::Key_Backtab, Qt::ShiftModifier);
        QTRY_VERIFY(area()->hasActiveFocus());
        QTest::keyClick(m_win, Qt::Key_Backtab, Qt::ShiftModifier);
        QTRY_VERIFY(item("before")->hasActiveFocus());
        QCOMPARE(value(), QStringLiteral("a\nb"));
    }

    void controlEnterSubmitsOnce()
    {
        NEEDS_ACTIVE_WINDOW(m_win);
        focus(area());
        for (const int key : {Qt::Key_Return, Qt::Key_Enter}) {
            m_win->setProperty("submits", 0);
            qt_handleKeyEvent(m_win, QEvent::KeyPress, Qt::Key(key), Qt::ControlModifier, QStringLiteral("\r"), false);
            for (int i = 0; i < 4; ++i) qt_handleKeyEvent(m_win, QEvent::KeyPress, Qt::Key(key), Qt::ControlModifier, QStringLiteral("\r"), true);
            QTest::keyRelease(m_win, Qt::Key(key), Qt::ControlModifier);
            QCOMPARE(m_win->property("submits").toInt(), 1);
            QCOMPARE(value(), QString());
        }
    }

    void neverLongerThanAllowed()
    {
        NEEDS_ACTIVE_WINDOW(m_win);
        const QString before = QStringLiteral("0123456789012345678901234567890123456");   // 37 von 40
        m_win->setProperty("value", before);
        QCOMPARE(area()->property("text").toString(), before);
        QCOMPARE(m_win->property("edits").toInt(), 0);   // gesetzt, nicht getippt
        focus(area());
        area()->setProperty("cursorPosition", 3);
        QGuiApplication::clipboard()->setText(QStringLiteral("abcdefgh"));
        QVERIFY(QMetaObject::invokeMethod(area(), "paste"));
        QCOMPARE(value(), QStringLiteral("012abc") + before.mid(3));   // Eingefügtes gekürzt, Altes ganz
        QTest::keyClick(m_win, 'x');
        QCOMPARE(value().size(), 40);
        QVERIFY(!value().contains(QLatin1Char('x')));
        // Kein halbes Zeichen am Ende des Eingefügten.
        m_win->setProperty("value", before);
        area()->setProperty("cursorPosition", 37);
        QGuiApplication::clipboard()->setText(QStringLiteral("ab") + QString::fromUcs4(U"\U0001F600"));
        QVERIFY(QMetaObject::invokeMethod(area(), "paste"));
        QCOMPARE(value(), before + QStringLiteral("ab"));
        // Die Bindung hält: Der Dialog setzt den Text auch danach noch.
        m_win->setProperty("value", QStringLiteral("neu"));
        QCOMPARE(area()->property("text").toString(), QStringLiteral("neu"));
    }

    void arrowsChoose_data()
    {
        QTest::addColumn<QString>("part");
        QTest::addColumn<QString>("state");
        QTest::addColumn<QStringList>("ids");
        QTest::addColumn<int>("next");
        QTest::addColumn<int>("back");
        QTest::newRow("Art") << "sw" << "kind" << QStringList{"test", "review"} << int(Qt::Key_Right) << int(Qt::Key_Left);
        QTest::newRow("Freigabe") << "options" << "wanted" << QStringList{"you", "agent"} << int(Qt::Key_Down) << int(Qt::Key_Up);
    }
    void arrowsChoose()
    {
        QFETCH(QString, part);
        QFETCH(QString, state);
        QFETCH(QStringList, ids);
        QFETCH(int, next);
        QFETCH(int, back);
        NEEDS_ACTIVE_WINDOW(m_win);
        const QByteArray st = state.toLatin1();
        m_win->setProperty(st, ids.first());
        QQuickItem *p = item(part.toLatin1());
        focus(p);
        QTest::keyClick(m_win, Qt::Key(next));
        QCOMPARE(m_win->property(st).toString(), ids.last());
        QTest::keyClick(m_win, Qt::Key(next));   // am Ende bleibt es stehen
        QCOMPARE(m_win->property(st).toString(), ids.last());
        QTest::keyClick(m_win, Qt::Key(back));
        QCOMPARE(m_win->property(st).toString(), ids.first());
        // Nimmt der Aufrufer die Wahl nicht an, zeigt der Baustein weiter dessen Stand.
        m_win->setProperty("takes", false);
        QTest::keyClick(m_win, Qt::Key(next));
        QCOMPARE(p->property("currentId").toString(), ids.first());
        m_win->setProperty("takes", true);
        // Eine Station: Tab geht hinaus, nicht zum nächsten Wert.
        QTest::keyClick(m_win, Qt::Key_Tab);
        QTRY_VERIFY(!p->hasActiveFocus());
        for (QQuickItem *f = m_win->activeFocusItem(); f; f = f->parentItem()) QVERIFY(f != p);
        QTest::keyClick(m_win, Qt::Key_Backtab, Qt::ShiftModifier);   // und von selbst wieder herein
        QTRY_VERIFY(p->hasActiveFocus());
        QVERIFY(p->property("visualFocus").toBool());
    }

    void clicksChoose()
    {
        clickAt(named(item("sw"), QStringLiteral("kind-review")));
        QTRY_COMPARE(m_win->property("kind").toString(), QStringLiteral("review"));
        QVERIFY(item("sw")->hasActiveFocus() && !item("sw")->property("visualFocus").toBool());   // Ring nur bei Tastatur
        clickAt(named(item("options"), QStringLiteral("option-agent")));
        QVERIFY(item("options")->hasActiveFocus() && !item("options")->property("visualFocus").toBool());
        QTRY_COMPARE(m_win->property("wanted").toString(), QStringLiteral("agent"));
        clickAt(named(item("options"), QStringLiteral("option-agent")));   // schon gewählt: keine zweite Meldung
        QCOMPARE(m_win->property("asked").toStringList(), (QStringList{"review", "agent"}));
    }

    void namesAreShownAsTheyAre()
    {
        QCOMPARE(named(item("warnBox"), QStringLiteral("noticeTitle"))->property("textFormat").toInt(), int(Qt::PlainText));
        QQuickItem *opt = named(item("options"), QStringLiteral("option-you"));
        QList<QQuickItem *> all{opt};
        int texts = 0;
        for (int i = 0; i < all.size(); ++i) {
            all << all.at(i)->childItems();
            const QVariant f = all.at(i)->property("textFormat");
            if (f.isValid()) { ++texts; QCOMPARE(f.toInt(), int(Qt::PlainText)); }
        }
        QCOMPARE(texts, 2);
    }

    /// Was unter dem Druck geschieht, und ob der Klick danach zählt.
    void aHeldButton_data()
    {
        QTest::addColumn<QString>("button");
        QTest::addColumn<QString>("change");
        QTest::addColumn<int>("clicks");
        QTest::newRow("nothing happens") << "free" << "" << 1;
        QTest::newRow("the row moves, the button stays free") << "free" << "row" << 1;
        QTest::newRow("the row moves and locks the button") << "locked" << "row" << 0;
        QTest::newRow("the row moves with the button in it") << "inRow" << "row" << 0;
        QTest::newRow("the content changes") << "free" << "content" << 0;
        QTest::newRow("the content changes, then the row") << "free" << "content row" << 0;
        QTest::newRow("the row moves, then the content") << "free" << "row content" << 0;
        QTest::newRow("the content changes and locks the button") << "locked" << "content" << 0;
    }
    void aHeldButton()
    {
        QFETCH(QString, button);
        QFETCH(QString, change);
        QFETCH(int, clicks);
        loadHeldDialog(520);
        if (QTest::currentTestFailed()) return;
        NEEDS_ACTIVE_WINDOW(m_win);   // hier, nicht im Helfer: Ein QSKIP verließe nur ihn
        QObject *d = prop("dlg");
        const QByteArray name = button.toLatin1();
        QQuickItem *b = held(name.constData());
        QVERIFY(b && b->isEnabled());
        const QPoint at = centre(b);
        QTest::mousePress(m_win, Qt::LeftButton, {}, at);
        QVERIFY(b->property("pressed").toBool());
        QVERIFY(!d->property("settling").toBool());
        for (const QString &c : change.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
            const QString was = d->property("buttonLines").toString();
            if (c == QLatin1String("row")) {
                m_win->setProperty("rowText", QStringLiteral("Ein viel längerer Text"));
                QTRY_VERIFY(d->property("buttonLines").toString() != was);
            } else {
                d->setProperty("content", QStringLiteral("zwei"));
            }
            QVERIFY(d->property("settling").toBool());   // die Sperrzeit beginnt in jedem Fall
        }
        QTest::mouseRelease(m_win, Qt::LeftButton, {}, at);
        QCOMPARE(m_win->property(name.constData()).toInt(), clicks);
        if (button != QLatin1String("locked")) return;

        // Der gesperrte Knopf hat den Fokus abgelegt und nimmt ihn nicht zurück, sobald er wieder frei ist.
        QVERIFY(!b->isEnabled() && !b->hasFocus());
        lock()->setProperty("running", false);
        QTRY_VERIFY(b->isEnabled());
        QVERIFY(!b->hasActiveFocus());
        for (const Qt::Key k : {Qt::Key_Return, Qt::Key_Space}) QTest::keyClick(m_win, k);
        QCOMPARE(m_win->property("locked").toInt(), 0);
    }

    /// Ein halb hinausgerollter Knopf: Die Maus trifft ihn dort, wo er steht; Tab und Kürzel rollen ihn in Sicht.
    void aHalfHiddenButton()
    {
        loadHeldDialog(260);
        if (QTest::currentTestFailed()) return;
        NEEDS_ACTIVE_WINDOW(m_win);   // hier, nicht im Helfer: Ein QSKIP verließe nur ihn
        QQuickItem *b = held("free"), *f = flick();
        QVERIFY(b && f && f->property("interactive").toBool());
        const auto y = [&] { return f->property("contentY").toDouble(); };
        // Oben schaut nur das untere Drittel heraus.
        const double top = b->mapToItem(f, QPointF()).y() + y();
        const double hidden = top + b->height() * 2 / 3;
        const auto hide = [&] {
            f->setProperty("contentY", hidden);
            return sceneStill(m_win) && qAbs(y() - hidden) < 0.5;
        };
        QVERIFY(hide());
        const QPoint at = b->mapToScene(QPointF(b->width() / 2, b->height() * 5 / 6)).toPoint();
        QTest::mousePress(m_win, Qt::LeftButton, {}, at);
        QVERIFY(b->hasActiveFocus());
        QVERIFY(sceneStill(m_win));
        QCOMPARE(y(), hidden);
        QTest::mouseMove(m_win, at + QPoint(1, 0));   // so ruhig hält keine Hand
        QTest::mouseRelease(m_win, Qt::LeftButton, {}, at + QPoint(1, 0));
        QCOMPARE(m_win->property("free").toInt(), 1);

        for (const Qt::FocusReason why : {Qt::TabFocusReason, Qt::BacktabFocusReason, Qt::ShortcutFocusReason, Qt::OtherFocusReason}) {
            held("last")->forceActiveFocus(Qt::OtherFocusReason);
            QVERIFY(sceneStill(m_win));
            QVERIFY(hide());
            b->forceActiveFocus(why);
            QTRY_VERIFY2(y() <= top, qPrintable(QString::number(int(why))));
        }
        // Mit der echten Taste, vom Knopf darunter zurück.
        held("locked")->forceActiveFocus(Qt::OtherFocusReason);
        QVERIFY(sceneStill(m_win));
        QVERIFY(hide());
        QTest::keyClick(m_win, Qt::Key_Tab, Qt::ShiftModifier);
        QVERIFY(b->hasActiveFocus());
        QTRY_VERIFY(y() <= top);

        // Ein Feld rollt auch nach einem Mausklick ganz in Sicht: Dort wird gleich getippt.
        QQuickItem *e = held("field");
        const double eTop = e->mapToItem(f, QPointF()).y() + y();
        f->setProperty("contentY", eTop + e->height() / 2);
        QVERIFY(sceneStill(m_win));
        QTest::mouseClick(m_win, Qt::LeftButton, {}, e->mapToScene(QPointF(e->width() / 2, e->height() * 3 / 4)).toPoint());
        QTRY_VERIFY(y() <= eTop);
    }

    void comboSecondLine()
    {
        const auto rows = [&](const char *box) {
            QObject *pop = prop(box)->property("popup").value<QObject *>();
            QVERIFY(QMetaObject::invokeMethod(pop, "open"));
            QTRY_VERIFY(pop->property("opened").toBool());
        };
        const auto row = [&](const char *box, int i) {
            QQuickItem *list = prop(box)->property("popup").value<QObject *>()->property("contentItem").value<QQuickItem *>();
            QQuickItem *r = nullptr;
            QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, r), Q_ARG(int, i));
            return r;
        };
        rows("combo");
        if (QTest::currentTestFailed()) return;
        QTRY_VERIFY(row("combo", 2));
        QCOMPARE(named(row("combo", 1), QStringLiteral("comboSub"))->property("text").toString(), QStringLiteral("Kennt die Schutzregeln für Eingaben von außen."));
        const qreal two = row("combo", 0)->height(), one = row("combo", 2)->height();
        QVERIFY(two > one + 10);
        const QString dir = qEnvironmentVariable("QTMUX_ROLES_SHOT_DIR");
        if (!dir.isEmpty()) shots(dir, QStringLiteral("liste"));
        QVERIFY(QMetaObject::invokeMethod(prop("combo")->property("popup").value<QObject *>(), "close"));
        if (!dir.isEmpty()) {
            item("options")->forceActiveFocus(Qt::TabFocusReason);
            shots(dir, QStringLiteral("bausteine"));
        }
        // Ohne `subRole` bleibt der Eintrag eine Zeile, auch wenn das Modell mehr weiß.
        rows("plain");
        if (QTest::currentTestFailed()) return;
        QTRY_VERIFY(row("plain", 0));
        QCOMPARE(row("plain", 0)->height(), one);
        QVERIFY(!named(row("plain", 0), QStringLiteral("comboSub"))->isVisible());
    }

private:
    void shots(const QString &dir, const QString &what)
    {
        m_win->setProperty("value", QStringLiteral("Alle Tests im Release-Bau ausführen."));
        m_win->setProperty("wanted", QStringLiteral("agent"));
        QObject *t = m_engine->singletonInstance<QObject *>("QTmux", "Theme");
        for (const int mode : {1, 2}) {
            t->setProperty("mode", mode);
            QTest::qWait(150);
            QVERIFY(m_win->grabWindow().save(dir + QStringLiteral("/%1-%2.png").arg(what, mode == 1 ? "hell" : "dunkel")));
        }
    }
};

QTEST_MAIN(TestDialogParts)
#include "tst_dialogparts.moc"
