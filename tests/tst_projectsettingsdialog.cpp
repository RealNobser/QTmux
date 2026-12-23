// Dialog „Projekteinstellungen“ (qml/dialogs/ProjectSettingsDialog.qml) aus dem echten Modul am echten
// ProjectSettingsSetup, mit Aufbau und Auftragsbuch in einem Temp-Ordner (QTMUX-170).
//
// Wird rot, wenn
//   1. der Dialog etwas anderes speichert als den gezeigten Entwurf, oder mehr als das Geänderte;
//   2. die Folgen nicht dastehen, bevor gespeichert wird, oder eine schwere Folge ohne Häkchen durchgeht;
//   3. ein umbenanntes Prüfprofil sein Tor verliert;
//   4. eine Änderung von außen zwischen Anzeige und Klick überschrieben wird;
//   5. im niedrigen oder schmalen Fenster die Knöpfe fehlen.
#include "gate_helpers.h"
#include "HierarchyStore.h"
#include "ProjectSettingsSetup.h"
#include "TaskBookStore.h"
#include "DialogSettled.h"
#include "SceneStill.h"
#include "UiTestEnv.h"
#include "UpdateBridge.h"

#include <QSignalSpy>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTranslator>
#include <QtQml/QQmlExtensionPlugin>

#include <memory>

Q_IMPORT_QML_PLUGIN(QTmuxPlugin)

using namespace qtmux;
using namespace qtmux::hierarchy;

class TestProjectSettingsDialog : public QObject {
    Q_OBJECT
    QTemporaryDir m_settings;

    struct Rig {
        QTemporaryDir dir;
        HierarchyStore store{dir.filePath(QStringLiteral("h.json")), dir.filePath(QStringLiteral("a.jsonl"))};
        TaskBookStore book{dir.filePath(QStringLiteral("t.json"))};
        UpdateBridge updates{[] {   // UpdateButton fragt den Kontext „Updates“ der App
            UpdateBridge::Wiring w;
            w.language = QStringLiteral("de");
            w.requestQuit = [] { return false; };
            return w;
        }()};
        std::unique_ptr<QQmlApplicationEngine> engine;
        QQuickWindow *win = nullptr;
        QObject *dlg = nullptr;

        ~Rig()
        {
            engine.reset();
            HierarchyStore::setInstance(nullptr);
            TaskBookStore::setInstance(nullptr);
        }
        const Project &p() const { return *store.hierarchy().project(QStringLiteral("P1")); }
        static void collect(QQuickItem *it, const QString &name, QList<QQuickItem *> &out)
        {
            if (!it) return;
            if (it->objectName() == name) out << it;
            for (QQuickItem *c : it->childItems()) collect(c, name, out);
        }
        QQuickItem *item(const char *name, int n = 0) const
        {
            QList<QQuickItem *> out;
            collect(dlg->property("contentItem").value<QQuickItem *>(), QString::fromLatin1(name), out);
            return out.value(n);
        }
        int count(const char *name) const
        {
            QList<QQuickItem *> out;
            collect(dlg->property("contentItem").value<QQuickItem *>(), QString::fromLatin1(name), out);
            return int(out.size());
        }
        void click(const char *name, int n = 0)
        {
            QQuickItem *b = item(name, n);
            QVERIFY2(dialogsSettled(dlg), name);
            QVERIFY2(b && b->isEnabled() && b->isVisible(), name);
            QVERIFY(QMetaObject::invokeMethod(b, "clicked"));
        }
        void type(const char *name, const QString &text, int n = 0)
        {
            QQuickItem *f = item(name, n);
            QVERIFY2(f, name);
            f->setProperty("text", text);
            QVERIFY(QMetaObject::invokeMethod(f, "textEdited"));
        }
        QString text(const char *name) const { return item(name)->property("text").toString(); }
        bool canApply() const { return item("settingsApply")->isEnabled(); }
    };
    // Projekt mit den Toren Test und Review intern (`gates`) oder ohne Prüfkette.
    void load(Rig &r, bool gates)
    {
        r.store.setSaveDelayMs(0);
        r.store.load();
        r.book.setSaveDelayMs(0);
        r.book.load();
        Hierarchy h;
        Project p;
        p.id = p.shortName = QStringLiteral("P1");
        p.name = QStringLiteral("Alpha <b>");
        if (gates) {
            p.reviewProfiles = QStringList{QStringLiteral("intern"), QStringLiteral("extern")};
            p.gates = {Gate{GateKind::Test, {}}, Gate{GateKind::Review, QStringLiteral("intern")}};
        }
        h.upsertProject(p);
        h.setMembership({QStringLiteral("t1"), {NodeKind::Project, QStringLiteral("P1")}, Role::Tester, {}});
        h.setMembership({QStringLiteral("c1"), {NodeKind::Project, QStringLiteral("P1")}, Role::Coordinator, {}});
        r.store.replace(h);
        r.book.followHierarchy(&r.store);
        HierarchyStore::setInstance(&r.store);
        TaskBookStore::setInstance(&r.book);
        r.engine = std::make_unique<QQmlApplicationEngine>();
        r.engine->rootContext()->setContextProperty(QStringLiteral("Updates"), &r.updates);
        r.engine->loadData(R"qml(
            import QtQuick
            import QtQuick.Controls.Basic
            import QTmux
            ApplicationWindow {
                width: 700; height: 760; visible: true
                color: Theme.bgMain
                palette.text: Theme.textBright
                palette.windowText: Theme.textBright
                palette.buttonText: Theme.textBright
                property alias dlg: d
                ProjectSettingsDialog { id: d; setup: ProjectSettingsSetup {} }
            })qml");
        QVERIFY(!r.engine->rootObjects().isEmpty());
        r.win = qobject_cast<QQuickWindow *>(r.engine->rootObjects().first());
        QVERIFY(r.win && QTest::qWaitForWindowExposed(r.win));
        r.dlg = r.win->property("dlg").value<QObject *>();
        open(r);
    }
    static void open(Rig &r)
    {
        QVariant why;
        QVERIFY(QMetaObject::invokeMethod(r.dlg, "openFor", Q_RETURN_ARG(QVariant, why), Q_ARG(QVariant, QStringLiteral("P1"))));
        QCOMPARE(why.toString(), QString());
        QTRY_VERIFY(r.dlg->property("opened").toBool());
        QVERIFY(dialogsSettled(r.dlg));
    }
#define LOAD(r, gates) load(r, gates); if (QTest::currentTestFailed()) return

private slots:
    void initTestCase()
    {
        qtmux_test::applyWideFontIfAsked();
        QStandardPaths::setTestModeEnabled(true);
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settings.path());
        QCoreApplication::setOrganizationName(QStringLiteral("QTmuxTest"));
        QCoreApplication::setApplicationName(QStringLiteral("QTmux-projectsettingsdialog-test"));
    }
    void init() { QTest::failOnWarning(QRegularExpression(QStringLiteral("ReferenceError|TypeError|is not defined|Unable to assign|Binding loop"))); }

    // Ohne Prüfkette: Angebot „Test und Review“, die Folgen stehen da, bevor gespeichert wird.
    void suggestionFillsTheChain()
    {
        Rig r;
        LOAD(r, false);
        QVERIFY(r.item("chainEmpty")->isVisible() && !r.canApply());
        QVERIFY(!r.item("planText")->isVisible());
        QCOMPARE(r.dlg->property("title").toString(), QStringLiteral("Projekteinstellungen: Alpha <b>"));
        r.click("suggestChain");
        QTRY_COMPARE(r.count("gateRow"), 2);
        QVERIFY(r.item("planText")->isVisible() && r.text("planText").contains(QStringLiteral("noch keinen Prüfer")));
        QVERIFY(r.p().gates.isEmpty());   // nur Entwurf
        r.click("settingsApply");
        QCOMPARE(gatehelp::shape(r.p().gates), (QStringList{"test", "review"}));
        QTRY_VERIFY(!r.dlg->property("visible").toBool());
    }

    // Umbenennen nimmt das Tor mit, auch wenn der Name beim Tippen kurz dem anderen gleicht.
    void renamingAProfileKeepsItsGate()
    {
        Rig r;
        LOAD(r, true);
        // Die Prüferzahl folgt dem Tor des Entwurfs: umbenannt gibt es dafür noch keine Auskunft.
        QCOMPARE(r.text("gateJudges"), QStringLiteral("1 Prüfer"));
        QQuickItem *judges = r.item("gateJudges", 1);
        QCOMPARE(judges->property("text").toString(), QStringLiteral("noch kein Prüfer"));
        r.type("profileName", QStringLiteral("anders"));
        QCOMPARE(judges->property("text").toString(), QString());
        r.type("profileName", QStringLiteral("intern"));
        QCOMPARE(judges->property("text").toString(), QStringLiteral("noch kein Prüfer"));
        r.type("profileName", QStringLiteral("extern"));       // kurz gleich dem zweiten
        QVERIFY(!r.canApply() && r.item("settingsError")->isVisible());
        r.type("profileName", QStringLiteral("extern-neu"));
        QVERIFY(r.canApply() && !r.item("settingsError")->isVisible());
        r.click("settingsApply");
        QCOMPARE(r.p().reviewProfiles, (QStringList{QStringLiteral("extern-neu"), QStringLiteral("extern")}));
        QCOMPARE(r.p().gates.at(1).profile, QStringLiteral("extern-neu"));
        QCOMPARE(r.p().gates.size(), 2);
    }

    void orderProfileMaximumAndRelease()
    {
        Rig r;
        LOAD(r, true);
        r.click("gateUp", 1);
        QMetaObject::invokeMethod(r.item("gateProfile", 0), "activated", Q_ARG(int, 2));
        r.type("maxSessions", QStringLiteral("7"));
        QCOMPARE(r.dlg->property("change").toMap().keys(), (QStringList{QStringLiteral("gates"), QStringLiteral("maxSessions")}));
        QMetaObject::invokeMethod(r.item("release"), "activated", Q_ARG(int, 0));
        if (r.item("severeCheck")->isVisible()) r.item("severeCheck")->setProperty("checked", true);
        r.click("settingsApply");
        QCOMPARE(gatehelp::shape(r.p().gates), (QStringList{"review:extern", "test"}));
        QCOMPARE(r.p().maxSessions, 7);
        QCOMPARE(r.p().release, ReleaseRule::NextHigher);
        // Zurück auf den alten Stand: keine Änderung, nichts zu speichern.
        QTRY_VERIFY(!r.dlg->property("visible").toBool());
        open(r);
        r.type("maxSessions", QStringLiteral("8"));
        QVERIFY(r.canApply());
        r.type("maxSessions", QStringLiteral("7"));
        QVERIFY(!r.canApply() && !r.item("planText")->isVisible());
    }

    // Eine leere Kette gibt offene Aufträge ungeprüft frei: nur mit Häkchen, und das gilt nicht für andere
    // Folgen weiter.
    void severeNeedsTheCheck()
    {
        Rig r;
        LOAD(r, true);
        QCOMPARE(r.p().release, ReleaseRule::HumanOnly);
        QMetaObject::invokeMethod(r.item("release"), "activated", Q_ARG(int, 0));   // Agenten geben frei
        const bool severe = r.dlg->property("severe").toBool();
        QCOMPARE(r.item("severeCheck")->isVisible(), severe);
        QVERIFY2(severe, "Positivkontrolle: Diese Änderung sollte schwer sein");
        QVERIFY(!r.canApply());
        // Ohne Häkchen speichert auch Enter nicht, weder aus einem Feld noch über das Kürzel.
        const auto unsaved = [&] { return r.p().release == ReleaseRule::HumanOnly && r.dlg->property("visible").toBool(); };
        QVERIFY(QMetaObject::invokeMethod(r.dlg, "apply"));
        QVERIFY(unsaved());
        if (qtmux_test::keysArrive(r.win)) {
            r.item("maxSessions")->forceActiveFocus();
            QTest::keyClick(r.win, Qt::Key_Return);
            r.item("severeCheck")->forceActiveFocus(Qt::TabFocusReason);
            QTest::keyClick(r.win, Qt::Key_Return);
            QVERIFY(unsaved());
        }
        r.item("severeCheck")->setProperty("checked", true);
        QVERIFY(r.canApply());
        // Eine Änderung ohne eigene Zeile im Text erbt das Häkchen nicht.
        const QString before = r.text("planText");
        r.type("profileName", QStringLiteral("extern-neu"), 1);   // ein Schritt, sonst fiele es durch den Zwischenstand
        QCOMPARE(r.text("planText"), before);
        QVERIFY(!r.item("severeCheck")->property("checked").toBool() && !r.canApply());
        r.item("severeCheck")->setProperty("checked", true);
        r.type("maxSessions", QStringLiteral("1"));   // andere Folgen
        QVERIFY(!r.item("severeCheck")->property("checked").toBool() && !r.canApply());
        r.item("severeCheck")->setProperty("checked", true);
        r.click("settingsApply");
        QCOMPARE(r.p().release, ReleaseRule::NextHigher);
    }

    // Zwischen Anzeige und Klick ändert jemand anderes den Aufbau: nichts wird überschrieben.
    void aChangeFromOutsideIsNotOverwritten()
    {
        Rig r;
        LOAD(r, true);
        r.type("maxSessions", QStringLiteral("5"));
        Project other = r.p();
        other.name = QStringLiteral("Beta");
        QVERIFY(r.store.upsertProject(other));
        r.click("settingsApply");
        QCOMPARE(r.p().maxSessions, 0);
        // Der zweite Klick eines Doppelklicks: Knopf gesperrt, und der Weg dahinter tut nichts.
        QVERIFY(!r.canApply());
        QVERIFY(QMetaObject::invokeMethod(r.dlg, "apply"));
        QCOMPARE(r.p().maxSessions, 0);
        QVERIFY(r.dlg->property("visible").toBool() && r.item("settingsError")->isVisible());
        QVERIFY(r.text("planText").contains(QStringLiteral("Beta")));
        r.click("settingsApply");   // jetzt gesehen
        QCOMPARE(r.p().maxSessions, 5);
        QCOMPARE(r.p().name, QStringLiteral("Beta"));
    }

    // Während der Sperrzeit speichert weder Enter noch die Funktion dahinter, auch wenn der Entwurf gültig ist.
    // Und ein anderer Knopftext verschiebt den Knopf: Auch dann ist er kurz gesperrt.
    void nothingIsSavedWhileLocked()
    {
        Rig r;
        LOAD(r, true);
        QVERIFY(sceneStill(r.win));
        QObject *lock = r.dlg->property("settleLock").value<QObject *>();
        r.type("maxSessions", QStringLiteral("5"));
        QVERIFY(dialogsSettled(r.dlg));
        lock->setProperty("interval", 60000);
        QVERIFY(QMetaObject::invokeMethod(r.dlg, "settle"));
        QVERIFY(r.dlg->property("canApply").toBool() && !r.canApply());
        QVERIFY(QMetaObject::invokeMethod(r.dlg, "apply"));
        QCOMPARE(r.p().maxSessions, 0);
        if (qtmux_test::keysArrive(r.win)) {
            r.item("maxSessions")->forceActiveFocus();
            QTest::keyClick(r.win, Qt::Key_Return);
            QCOMPARE(r.p().maxSessions, 0);
        }
        QVERIFY(dialogsSettled(r.dlg));
        const QString before = r.text("settingsApply");
        QMetaObject::invokeMethod(r.item("release"), "activated", Q_ARG(int, 0));   // schwere Folge
        QVERIFY(r.text("settingsApply") != before);
        QTRY_VERIFY(r.dlg->property("settling").toBool());
    }

    // Ein von außen geändertes Tor überschreibt auch der zweite Klick nicht: Der Dialog lädt neu, gibt die
    // eigene Prüfkette auf und sagt es; was nicht kollidiert, bleibt im Entwurf.
    void aGateChangedOutsideWins()
    {
        Rig r;
        LOAD(r, true);
        r.click("gateRemove", 0);                          // mein Entwurf: ohne Test
        r.type("maxSessions", QStringLiteral("6"));
        if (r.item("severeCheck")->isVisible()) r.item("severeCheck")->setProperty("checked", true);
        Project other = r.p();
        other.gates = {Gate{GateKind::Test, {}}, Gate{GateKind::Review, QStringLiteral("extern")}};
        QVERIFY(r.store.upsertProject(other));
        r.store.setMembership({QStringLiteral("t2"), {NodeKind::Project, QStringLiteral("P1")}, Role::Tester, {}});
        r.click("settingsApply");
        // Auch das Häkchen gilt erst wieder, wenn man die neuen Folgen lesen konnte.
        QVERIFY(r.dlg->property("settling").toBool() && !r.item("severeCheck")->isEnabled());
        QCOMPARE(gatehelp::shape(r.p().gates), gatehelp::shape(other.gates));
        QCOMPARE(r.p().maxSessions, 0);
        QVERIFY2(r.text("settingsError").contains(QStringLiteral("aus Ihrem Entwurf genommen: Prüfkette und Prüfprofile.")), qPrintable(r.text("settingsError")));
        QTRY_COMPARE(r.count("gateRow"), 2);
        QCOMPARE(r.text("gateJudges"), QStringLiteral("2 Prüfer"));
        QCOMPARE(r.text("sessionsNow"), QStringLiteral("Heute: 3 Sitzungen"));
        QCOMPARE(r.text("maxSessions"), QStringLiteral("6"));
        r.click("settingsApply");
        QCOMPARE(gatehelp::shape(r.p().gates), gatehelp::shape(other.gates));
        QCOMPARE(r.p().maxSessions, 6);
    }

    // Enter: der Knopf mit Fokusring, sonst der Hauptknopf. Esc ändert nichts.
    void enterAndEscape()
    {
        Rig r;
        LOAD(r, true);
        NEEDS_ACTIVE_WINDOW(r.win);
        r.item("addTest")->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(r.win, Qt::Key_Return);
        QTRY_COMPARE(r.count("gateRow"), 3);
        QVERIFY(r.dlg->property("visible").toBool());
        QTest::keyClick(r.win, Qt::Key_Escape);
        QTRY_VERIFY(!r.dlg->property("visible").toBool());
        QCOMPARE(r.p().gates.size(), 2);
        open(r);
        QCOMPARE(r.count("gateRow"), 2);   // der verworfene Entwurf ist fort
        r.item("maxSessions")->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(r.win, Qt::Key_9);
        // Eine zugeklappte Liste öffnet sich, statt zu speichern; darin wählt Enter.
        r.item("release")->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(r.win, Qt::Key_Return);
        QObject *list = r.item("release")->property("popup").value<QObject *>();
        QTRY_VERIFY(list->property("opened").toBool());
        QTest::keyClick(r.win, Qt::Key_Return);
        QTRY_VERIFY(!list->property("visible").toBool());
        QCOMPARE(r.p().maxSessions, 0);
        r.item("maxSessions")->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(r.win, Qt::Key_Return);
        QTRY_COMPARE(r.p().maxSessions, 9);
    }

    // Enter in einem Feld geht an das Kürzel des Dialogs, nicht an das Feld; gehalten speichert es
    // höchstens einmal, und nach einem Neuladen (Aufbau inzwischen geändert) gar nicht.
    void heldEnterSavesOnce_data()
    {
        QTest::addColumn<QString>("field");
        QTest::addColumn<bool>("moved");
        for (const char *f : {"maxSessions", "profileName"})
            for (const bool moved : {false, true}) QTest::addRow("%s%s", f, moved ? "-neu-geladen" : "") << QString::fromLatin1(f) << moved;
    }
    void heldEnterSavesOnce()
    {
        QFETCH(QString, field);
        QFETCH(bool, moved);
        Rig r;
        LOAD(r, true);
        NEEDS_ACTIVE_WINDOW(r.win);
        QQuickItem *f = r.item(field.toLatin1().constData());
        QVERIFY(f);
        f->forceActiveFocus(Qt::TabFocusReason);
        QTRY_VERIFY(f->hasActiveFocus());
        r.type("maxSessions", QStringLiteral("7"));
        QVERIFY(r.canApply());
        QSignalSpy fieldTook(f, SIGNAL(accepted()));
        QSignalSpy written(&r.store, &HierarchyStore::changed);
        if (moved) {
            Project other = r.p();
            other.name = QStringLiteral("Beta");
            QVERIFY(r.store.upsertProject(other));
            written.clear();
        }
        const auto press = [&](bool repeat) { qt_handleKeyEvent(r.win, QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"), repeat); };
        press(false);
        for (int i = 0; i < 5; ++i) press(true);
        QTest::qWait(50);
        for (int i = 0; i < 5; ++i) press(true);
        QTest::keyRelease(r.win, Qt::Key_Return);
        QCOMPARE(fieldTook.size(), 0);
        QCOMPARE(written.size(), moved ? 0 : 1);
        QCOMPARE(r.p().maxSessions, moved ? 0 : 7);
        QCOMPARE(r.dlg->property("visible").toBool(), moved);
        if (!moved) return;
        QVERIFY(dialogsSettled(r.dlg));
        QTest::keyClick(r.win, Qt::Key_Return);   // ein neuer Druck, jetzt mit den neuen Folgen vor Augen
        QTRY_COMPARE(r.p().maxSessions, 7);
        QCOMPARE(r.p().name, QStringLiteral("Beta"));
    }

    void fitsAndPictures_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::addColumn<bool>("english");
        QTest::addColumn<int>("theme");
        QTest::newRow("de-hell") << QSize(700, 760) << false << 1;
        QTest::newRow("de-dunkel") << QSize(700, 760) << false << 2;
        QTest::newRow("en-hell") << QSize(700, 760) << true << 1;
        QTest::newRow("en-dunkel") << QSize(700, 760) << true << 2;
        QTest::newRow("niedrig") << QSize(560, 220) << false << 1;
        QTest::newRow("schmal") << QSize(340, 700) << true << 1;
    }
    void fitsAndPictures()
    {
        QFETCH(QSize, size);
        QFETCH(bool, english);
        QFETCH(int, theme);
        QTranslator en;
        if (english) {
            QVERIFY(en.load(QStringLiteral(QTMUX_EN_QM)));
            QCoreApplication::installTranslator(&en);
        }
        Rig r;
        LOAD(r, true);
        QObject *t = r.engine->singletonInstance<QObject *>("QTmux", "Theme");
        QVERIFY(t && t->setProperty("mode", theme));
        const QString dir = qEnvironmentVariable("QTMUX_ROLES_SHOT_DIR");
        QTest::qWait(100);
        if (!dir.isEmpty() && size.height() == 760) QVERIFY(r.win->grabWindow().save(dir + QStringLiteral("/projekteinstellungen-offen-") + QLatin1String(QTest::currentDataTag()) + QStringLiteral(".png")));
        r.click("gateRemove", 1);
        r.click("gateRemove", 0);   // Kette leer: die schwerste Folge
        r.win->resize(size);
        QTRY_COMPARE(r.win->size(), size);
        QTest::qWait(100);
        // Im Dialog, nicht nur im Fenster: Er reicht bis 8 px an dessen Rand.
        const QRectF window = QRectF(0, 0, size.width(), size.height()).adjusted(8, 8, -8, -8);
        for (const char *n : {"settingsApply", "settingsCancel", "severeCheck", "planText"}) {
            QQuickItem *it = r.item(n);
            QRectF s = it->mapRectToScene(QRectF(0, 0, it->width(), qMin(it->height(), 16.0)));
            QVERIFY2(window.contains(s), qPrintable(QStringLiteral("%1: %2,%3 bis %4,%5").arg(QLatin1String(n)).arg(s.left()).arg(s.top()).arg(s.right()).arg(s.bottom())));
        }
        if (!dir.isEmpty()) QVERIFY(r.win->grabWindow().save(dir + QStringLiteral("/projekteinstellungen-") + QLatin1String(QTest::currentDataTag()) + QStringLiteral(".png")));
    }
};

QTEST_MAIN(TestProjectSettingsDialog)
#include "tst_projectsettingsdialog.moc"
