// Dialog „Projekteinstellungen“ (qml/dialogs/ProjectSettingsDialog.qml, qml/dialogs/settings/) aus dem echten Modul
// am echten Kern (ProjectSettingsDraft), mit Aufbau und Auftragsbuch in einem Temp-Ordner (QTMUX-187).
//
// Wird rot, wenn
//   1. der Dialog etwas anderes speichert als den gezeigten Entwurf;
//   2. ein offener Auftrag betroffen ist und ohne die Folgenseite gespeichert wird, oder eine schwere Folge ohne
//      Häkchen durchgeht;
//   3. eine Änderung von außen überschrieben wird oder ungesagt bleibt;
//   4. Entferntes nicht mit allem zurückkommt, oder ein Entwurf still verloren geht;
//   5. im kleinen Fenster Knöpfe oder Seiten nicht erreichbar sind.
#include "ButtonArea.h"
#include "DialogSettled.h"
#include "HierarchyStore.h"
#include "ProjectSettingsDraft.h"
#include "SceneStill.h"
#include "TaskBookStore.h"
#include "UiTestEnv.h"
#include "UpdateBridge.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QTranslator>
#include <QtQml/QQmlExtensionPlugin>

#include <functional>
#include <memory>

Q_IMPORT_QML_PLUGIN(QTmuxPlugin)

using namespace qtmux;
using namespace qtmux::hierarchy;
using namespace qtmux::taskbook;

class TestProjectSettingsDialog : public QObject {
    Q_OBJECT
    QTemporaryDir m_settings;
    static inline const QString A = QString(40, QLatin1Char('a'));

    /// P1 in F1: „Unit-Tests“ (u), „Lesen“ (s, verlangt intern). t1, r1 am Projekt, rf (intern) an der Familie.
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
        const Hierarchy &h() const { return store.hierarchy(); }
        const Project &p() const { return *h().project(QStringLiteral("P1")); }
        QStringList chain() const
        {
            QStringList out;
            for (const Gate &g : p().gates) out << g.name;
            return out;
        }
        void change(const std::function<void(Project &)> &f)
        {
            Project x = p();
            f(x);
            QVERIFY(store.upsertProject(x));
        }
        void must(const char *who, const TaskRef &r, Op op, const OpArgs &a = {})
        {
            const taskbook::Result x = book.apply(h(), roleaccess::Caller::session(QString::fromLatin1(who)), r, op, a);
            if (!x.ok) qFatal("%s: %s", qPrintable(opKey(op)), qPrintable(x.message()));
        }
        TaskRef task(State s, const QString &title)
        {
            const TaskRef ref = book.assign(h(), roleaccess::Caller::session("c1"), "w1", title, {}).task.ref;
            OpArgs a;
            a.commit = A;
            must("w1", ref, Op::Start);
            must("w1", ref, Op::Submit, a);
            if (s == State::InReview) return ref;
            a.gate = QStringLiteral("u");
            a.verdict = Verdict::Passed;
            must("t1", ref, Op::Verdict, a);
            a.gate = QStringLiteral("s");
            a.verdict = s == State::Rework ? Verdict::Flagged : Verdict::Passed;
            must("r1", ref, Op::Verdict, a);
            return ref;
        }

        static void collect(QQuickItem *it, const QString &name, bool shown, QList<QQuickItem *> &out)
        {
            if (!it || (shown && !it->isVisible())) return;
            if (it->objectName() == name) out << it;
            for (QQuickItem *c : it->childItems()) collect(c, name, shown, out);
        }
        QList<QQuickItem *> items(const char *name, bool shown = true) const
        {
            QList<QQuickItem *> out;
            collect(dlg->property("contentItem").value<QQuickItem *>(), QString::fromLatin1(name), shown, out);
            return out;
        }
        /// Nur, was zu sehen ist.
        QQuickItem *item(const char *name, int n = 0) const { return items(name).value(n); }
        int count(const char *name) const { return int(items(name).size()); }
        void click(const char *name, int n = 0)
        {
            QVERIFY2(dialogsSettled(dlg), name);
            QQuickItem *b = item(name, n);
            QVERIFY2(b && b->isEnabled(), name);
            QVERIFY(QMetaObject::invokeMethod(b, "clicked"));
            QCoreApplication::processEvents();
        }
        /// Eine Zeile der linken Spalte: ein Schritt nach seinem Namen, sonst nach `objectName`.
        QQuickItem *row(const QString &what) const
        {
            for (QQuickItem *r : items("stepRow"))
                if (r->property("name").toString() == what) return r;
            return item(what.toUtf8().constData());
        }
        /// Mit der Maus, dort, wo der Knopf zu sehen ist. `click` löst nur sein Signal aus.
        void mouse(const char *name)
        {
            QVERIFY2(dialogsSettled(dlg), name);
            QQuickItem *b = item(name);
            QVERIFY2(b && b->isEnabled() && b->width() >= 14 && b->height() >= 14, name);
            for (QQuickItem *p = b->parentItem(); p; p = p->parentItem())      // in die Sicht rollen
                if (p->inherits("QQuickFlickable")) {
                    const double top = b->mapToItem(p, QPointF(0, 0)).y(), room = p->height() - b->height() - 8;
                    if (top < 0 || top > room) p->setProperty("contentY", p->property("contentY").toDouble() + top - room);
                }
            QVERIFY(sceneStill(win));
            const QPointF at = b->mapToScene(QPointF(b->width() / 2, b->height() / 2));
            QVERIFY2(QRectF(QPointF(0, 0), win->size()).contains(at), name);
            // Erst hinfahren: Ohne Bewegung weiß der Dialog nicht, dass die Maus über ihm steht, und hielte den Druck für
            // einen daneben. Zwei Schritte, weil eine Bewegung auf dieselbe Stelle keine ist.
            QTest::mouseMove(win, at.toPoint() - QPoint(3, 0));
            QTest::mouseMove(win, at.toPoint());
            QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier, at.toPoint());
            QCoreApplication::processEvents();
        }
        void choose(const QString &what)
        {
            QQuickItem *r = row(what);
            QVERIFY2(r, qPrintable(what));
            QVERIFY(QMetaObject::invokeMethod(item("pathList"), "press", Q_ARG(QVariant, r->property("sid"))));
            QCoreApplication::processEvents();
        }
        void type(const char *name, const QString &text, int n = 0)
        {
            QQuickItem *f = item(name, n);
            QVERIFY2(f, name);
            if (f->property("field").value<QQuickItem *>()) { QMetaObject::invokeMethod(f, "edited", Q_ARG(QString, text)); return; }
            f->setProperty("text", text);
            QVERIFY(QMetaObject::invokeMethod(f, "textEdited"));
        }
        QString text(const char *name, int n = 0) const { QQuickItem *i = item(name, n); return i ? i->property("text").toString() : QStringLiteral("<fehlt>"); }
        QString main() const { return text("settingsApply"); }
        QString line() const { return text("consequenceLine"); }
        bool mainFree() const { QQuickItem *b = item("settingsApply"); return dialogsSettled(dlg) && b && b->isEnabled(); }
        /// Leer, wenn jeder Knopf eine Fläche hat.
        QString smallButton() const { sceneStill(win); return buttonWithoutArea(dlg->property("contentItem").value<QQuickItem *>()); }
        bool open() const { return dlg->property("visible").toBool(); }
        QStringList shownConsequences() const
        {
            QStringList out;
            const std::function<void(QQuickItem *)> walk = [&](QQuickItem *i) {
                if (!i->isVisible()) return;
                if (i->objectName().startsWith(QLatin1String("consequence-"))) out << i->objectName().mid(12);
                for (QQuickItem *c : i->childItems()) walk(c);
            };
            walk(dlg->property("contentItem").value<QQuickItem *>());
            return out;
        }
    };
    void load(Rig &r, bool chain, QSize size = {900, 760})
    {
        r.store.setSaveDelayMs(0);
        r.store.load();
        r.book.setSaveDelayMs(0);
        r.book.setRetryDelayMs(0);
        r.book.load();
        Hierarchy h;
        h.upsertFamily({"F1", "Werkzeuge"});
        Project p;
        p.id = QStringLiteral("P1");
        p.name = QStringLiteral("Alpha <b>");
        p.familyId = QStringLiteral("F1");
        p.release = ReleaseRule::HumanOnly;
        if (chain) {
            p.reviewProfiles = QStringList{"intern", "extern"};
            p.gates = {Gate{GateKind::Test, {}, "u", "Unit-Tests", "Alle Tests."}, Gate{GateKind::Review, "intern", "s", "Lesen", {}}};
        }
        h.upsertProject(p);
        const NodeRef P{NodeKind::Project, "P1"}, F{NodeKind::Family, "F1"};
        h.setMembership({"m1", F, Role::MetaCoordinator, {}});
        h.setMembership({"c1", P, Role::Coordinator, {}});
        h.setMembership({"w1", P, Role::Worker, {}});
        h.setMembership({"t1", P, Role::Tester, {}});
        if (chain) {
            h.setMembership({"rf", F, Role::Reviewer, "intern"});
            h.setMembership({"r1", P, Role::Reviewer, "intern"});
        }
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
                width: 900; height: 760; visible: true
                color: Theme.bgMain
                palette.text: Theme.textBright
                palette.windowText: Theme.textBright
                palette.buttonText: Theme.textBright
                property alias dlg: d
                ProjectSettingsDialog {
                    id: d
                    core: ProjectSettingsDraft {}
                    // Steht für RoleOverview: Titel und Nummer je Sitzung, „weg“ läuft nicht.
                    overview: QtObject {
                        property int revision: 0
                        readonly property var ids: ({ c1: 1, w1: 2, t1: 3, r1: 4, rf: 9, x7: 7, x8: 8 })
                        function session(uid) {
                            const n = ids[uid]
                            if (uid.startsWith("fort")) return ({})     // kennt die Übersicht gar nicht
                            return n === undefined ? { uid: uid, id: -1, title: "Sitzung läuft nicht" } : { uid: uid, id: n, title: "Lauf %2 " + uid }
                        }
                        function sessionsWithoutRole(p) { return [{ uid: "x7", inProject: true }, { uid: "x8", inProject: false }] }
                    }
                }
            })qml");
        QVERIFY(!r.engine->rootObjects().isEmpty());
        r.win = qobject_cast<QQuickWindow *>(r.engine->rootObjects().first());
        QVERIFY(r.win && QTest::qWaitForWindowExposed(r.win));
        r.win->resize(size);
        QTRY_COMPARE(r.win->size(), size);
        r.dlg = r.win->property("dlg").value<QObject *>();
        open(r);
    }
    /// Danach ist geschehen, was ein Ereignis eben für „gleich“ vorgemerkt hat (`Qt.callLater`, 0-ms-Zeitgeber),
    /// auch was das wieder vormerkt: Diese Zeitgeber kommen hinter allem, was schon in der Schleife steht.
    static void afterwards()
    {
        for (int i = 0; i < 5; ++i) {
            bool over = false;
            QTimer::singleShot(0, qApp, [&over] { over = true; });
            QTRY_VERIFY(over);
        }
    }
    static void open(Rig &r)
    {
        QVariant why;
        QVERIFY(QMetaObject::invokeMethod(r.dlg, "openFor", Q_RETURN_ARG(QVariant, why), Q_ARG(QVariant, QStringLiteral("P1"))));
        QCOMPARE(why.toString(), QString());
        QTRY_VERIFY(r.dlg->property("opened").toBool());
        QVERIFY(dialogsSettled(r.dlg));
    }
#define LOAD(r, ...) load(r, __VA_ARGS__); if (QTest::currentTestFailed()) return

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

    // --- Bearbeiten -------------------------------------------------------------------------
    void emptyChainOffersTestAndReview()
    {
        Rig r;
        LOAD(r, false);
        QVERIFY(r.item("chainEmpty") && r.item("emptyTitle"));
        QCOMPARE(r.dlg->property("title").toString(), QStringLiteral("Projekteinstellungen · Alpha <b>"));
        QCOMPARE(r.line(), QStringLiteral("Keine Änderungen."));
        QVERIFY(!r.mainFree());
        r.click("suggestChain");
        QCOMPARE(r.count("stepRow"), 2);
        QCOMPARE(r.text("stepTitle"), QStringLiteral("Prüfschritt 1 von 2"));
        QVERIFY(r.p().gates.isEmpty());                 // nur Entwurf
        QCOMPARE(r.text("rowSub", 1), QStringLiteral("kein Prüfer, hält alles an"));
        // „Review“ hat hier keinen Prüfer: nicht ohne Folgenseite und Häkchen.
        QCOMPARE(r.line(), QStringLiteral("Schwere Folge: Mindestens ein Prüfschritt hat danach keinen Prüfer."));
        QCOMPARE(r.main(), QStringLiteral("Folgen ansehen …"));
        r.click("settingsApply");
        QVERIFY(r.shownConsequences().contains(QStringLiteral("step-without-checker")) && !r.mainFree());
        r.item("severeCheck")->setProperty("checked", true);
        QVERIFY(r.p().gates.isEmpty());
        r.click("settingsApply");
        QCOMPARE(r.chain(), (QStringList{"Test", "Review"}));
        QTRY_VERIFY(!r.open());
    }

    void aStepIsNamedDescribedAndMoved()
    {
        Rig r;
        LOAD(r, true);
        QCOMPARE(r.text("rowSub"), QStringLiteral("Tester #3"));
        QCOMPARE(r.text("rowSub", 1), QStringLiteral("Reviewer #4, #9 · ohne Anweisung"));
        QCOMPARE(r.count("checkerChip"), 1);
        QMetaObject::invokeMethod(r.dlg, "addStep", Q_ARG(QVariant, "test"), Q_ARG(QVariant, "Test"));
        QTRY_COMPARE(r.text("stepTitle"), QStringLiteral("Prüfschritt 3 von 3"));
        QTRY_COMPARE(r.item("stepName")->property("selectedText").toString(), QStringLiteral("Test"));
        r.type("stepName", QStringLiteral("Unit-Tests"));
        QCOMPARE(r.text("stepNameError"), QStringLiteral("Diesen Namen trägt schon Prüfschritt 1."));
        QCOMPARE(r.line(), QStringLiteral("Bitte zuerst die markierte Eingabe berichtigen."));
        QVERIFY(!r.mainFree());
        r.type("stepName", QString());
        QCOMPARE(r.text("stepNameError"), QStringLiteral("Bitte einen Namen eingeben."));
        r.type("stepName", QStringLiteral("Am Gerät <i>"));
        QVERIFY(!r.item("stepNameError"));
        QCOMPARE(r.text("instructionsHint"), QStringLiteral("Ohne Prüfanweisung prüft der Agent nach eigenem Ermessen."));
        r.click("useTemplate");
        QVERIFY(!r.item("useTemplate"));
        QCOMPARE(r.text("instructionsHint"), QStringLiteral("Geht wörtlich an den Agenten, der prüft."));
        r.type("stepInstructions", QStringLiteral("Flashen."));
        r.click("stepUp");
        r.click("stepUp");
        QCOMPARE(r.text("stepTitle"), QStringLiteral("Prüfschritt 1 von 3"));
        QVERIFY(!r.item("stepUp")->isEnabled() && r.item("stepDown")->isEnabled());
        r.click("settingsApply");
        QCOMPARE(r.chain(), (QStringList{"Am Gerät <i>", "Unit-Tests", "Lesen"}));
        QCOMPARE(r.p().gates.at(0).instructions, QStringLiteral("Flashen."));
        QCOMPARE(r.p().gates.at(1).id, QStringLiteral("u"));
    }

    void removedStepComesBackWithEverything()
    {
        Rig r;
        LOAD(r, true);
        r.choose(QStringLiteral("Lesen"));
        r.type("stepInstructions", QStringLiteral("Genau lesen."));
        r.click("stepRemove");
        QCOMPARE(r.text("stepTitle"), QStringLiteral("Prüfschritt 1 von 1"));    // der Nachbar ist gewählt
        QCOMPARE(r.count("stepRow"), 2);
        QCOMPARE(r.text("rowSub", 1), QStringLiteral("entfernt"));
        r.click("stepUndo");
        QCOMPARE(r.text("stepTitle"), QStringLiteral("Prüfschritt 2 von 2"));
        r.click("settingsApply");
        QCOMPARE(r.chain(), (QStringList{"Unit-Tests", "Lesen"}));
        QCOMPARE(r.p().gates.at(1).profile, QStringLiteral("intern"));
        QCOMPARE(r.p().gates.at(1).instructions, QStringLiteral("Genau lesen."));
    }

    void profileChosenCreatedAndDropped()
    {
        Rig r;
        LOAD(r, true);
        r.choose(QStringLiteral("Lesen"));
        QQuickItem *box = r.item("stepProfile");
        const auto titles = [&] {
            QStringList out;
            for (const QVariant &v : box->property("options").toList()) out << v.toMap().value("title").toString();
            return out;
        };
        QCOMPARE(titles(), (QStringList{"Jeder Reviewer", "Nur Reviewer mit Prüfprofil „intern“", "Nur Reviewer mit Prüfprofil „extern“", "Neues Prüfprofil …"}));
        QCOMPARE(box->property("currentIndex").toInt(), 1);
        QCOMPARE(r.count("checkerChip"), 2);
        QMetaObject::invokeMethod(box, "activated", Q_ARG(int, 2));
        QTRY_COMPARE(box->property("currentIndex").toInt(), 2);
        QCOMPARE(r.count("checkerChip"), 0);
        QVERIFY(r.item("noChecker")->property("title").toString().startsWith(QStringLiteral("Kein Reviewer trägt das Prüfprofil „extern“.")));
        QVERIFY(r.item("makeChecker")->isEnabled());
        // „Neues Prüfprofil …“ wählt nichts, sondern öffnet den Kasten.
        box->setProperty("currentIndex", 3);            // so steht die Liste nach der Wahl durch den Menschen
        QMetaObject::invokeMethod(box, "activated", Q_ARG(int, 3));
        QTRY_VERIFY(r.item("profileCreateBox"));
        QCOMPARE(box->property("currentIndex").toInt(), 2);
        r.type("newProfileName", QStringLiteral("Intern"));
        QVERIFY(r.item("newProfileError") && !r.item("newProfileCreate")->isEnabled());
        r.type("newProfileName", QStringLiteral("Sicherheit"));
        r.type("newProfileAbout", QStringLiteral("Kennt %1."));
        r.mouse("newProfileCreate");
        QVERIFY(!r.item("profileCreateBox"));
        QTRY_COMPARE(box->property("currentIndex").toInt(), 3);
        QCOMPARE(r.text("stepProfileAbout"), QStringLiteral("Kennt %1."));
        // Der Rollen-Dialog kennt das neue Prüfprofil noch nicht.
        QVERIFY(!r.item("makeChecker")->isEnabled() && r.item("saveProfileFirst"));
        // „intern“ verlangt niemand mehr, zwei tragen es noch: Rückfrage, Fokus auf „Behalten“.
        r.choose(QStringLiteral("profilesRow"));
        QCOMPARE(r.count("profileRow"), 3);
        QCOMPARE(r.text("profileUsed"), QStringLiteral("Von keinem Prüfschritt verlangt"));
        QCOMPARE(r.text("profileWorn"), QStringLiteral("Reviewer: Lauf %2 r1 #4, Lauf %2 rf #9"));
        r.click("profileRemove");
        QCOMPARE(r.item("profileStillUsed")->property("text").toString(), QStringLiteral("Reviewer, die es noch tragen: 2."));
        QCOMPARE(r.smallButton(), QString());
        r.click("profileKeep");
        QVERIFY(!r.item("profileStillUsed"));
        r.click("profileRemove");
        r.click("profileDrop");
        QTRY_VERIFY(r.item("profileUndo"));
        r.click("settingsApply");                       // „Lesen“ hat danach keinen Prüfer: erst die Folgenseite
        QVERIFY(r.shownConsequences().contains(QStringLiteral("step-without-checker")));
        r.item("severeCheck")->setProperty("checked", true);
        r.click("settingsApply");
        QCOMPARE(r.p().reviewProfiles, (QStringList{"extern", "Sicherheit"}));
        QCOMPARE(r.p().gates.at(1).profile, QStringLiteral("Sicherheit"));
        QCOMPARE(r.p().profileDetails.value(QStringLiteral("Sicherheit")).description, QStringLiteral("Kennt %1."));
    }

    // Trägt ein Reviewer den Namen des neuen Prüfprofils schon, steht er da, bevor gespeichert ist; die Warnung
    // folgt dem Namen beim Tippen.
    void aNewProfileKnowsWhoAlreadyCarriesIt()
    {
        Rig r;
        LOAD(r, true);
        QVERIFY(r.store.setMembership({"rf", {NodeKind::Family, "F1"}, Role::Reviewer, "Familie"}));
        r.choose(QStringLiteral("Lesen"));
        QTRY_COMPARE(r.text("rowSub", 1), QStringLiteral("Reviewer #4 · ohne Anweisung"));
        const auto pick = [&] {
            QMetaObject::invokeMethod(r.item("stepProfile"), "activated", Q_ARG(int, 3));
            QTRY_VERIFY(r.item("profileCreateBox"));
        };
        pick();
        if (QTest::currentTestFailed()) return;
        r.type("newProfileName", QStringLiteral("Familie"));
        r.mouse("newProfileCreate");
        if (QTest::currentTestFailed()) return;
        const auto seen = [&] {
            r.choose(QStringLiteral("Lesen"));
            QStringList out{r.text("rowSub", 1), QString::number(r.count("checkerChip")), r.item("noChecker") ? "Warnung" : ""};
            r.choose(QStringLiteral("profilesRow"));
            out << r.text("profileWorn", 2);
            r.choose(QStringLiteral("Lesen"));
            return out;
        };
        const QStringList before = seen();
        QCOMPARE(before, (QStringList{"Reviewer #9 · ohne Anweisung", "1", "", "Reviewer: Lauf %2 rf #9"}));
        // Ein anderer Name: niemand, mit Warnung. Und zurück.
        r.choose(QStringLiteral("profilesRow"));
        r.type("profileName", QStringLiteral("Familien"), 2);
        QCOMPARE(seen(), (QStringList{"kein Prüfer, hält alles an", "0", "Warnung", "Noch kein Reviewer"}));
        r.choose(QStringLiteral("profilesRow"));
        r.type("profileName", QStringLiteral("Familie"), 2);
        r.choose(QStringLiteral("Lesen"));
        r.click("settingsApply");
        if (r.open()) r.click("settingsApply");         // Folgenseite
        QCOMPARE(r.p().gates.at(1).profile, QStringLiteral("Familie"));
        QTRY_VERIFY(!r.open());
        open(r);
        r.choose(QStringLiteral("Lesen"));
        QCOMPARE(seen(), before);
    }

    // Ein entferntes Prüfprofil lässt den Schritt jeden Reviewer nehmen; zurückgeholt verlangt er es wieder.
    void droppedProfileFreesTheStep()
    {
        Rig r;
        LOAD(r, true);
        r.choose(QStringLiteral("profilesRow"));
        r.click("profileRemove");
        QCOMPARE(r.item("profileStillUsed")->property("text").toString(),
                 QStringLiteral("„Lesen“ nimmt danach jeden Reviewer. Reviewer, die es noch tragen: 2."));
        r.click("profileDrop");
        r.choose(QStringLiteral("Lesen"));
        QCOMPARE(r.item("stepProfile")->property("currentIndex").toInt(), 0);
        r.choose(QStringLiteral("profilesRow"));
        r.click("profileUndo");
        r.choose(QStringLiteral("Lesen"));
        QCOMPARE(r.item("stepProfile")->property("currentIndex").toInt(), 1);
        QCOMPARE(r.line(), QStringLiteral("Keine Änderungen."));
    }

    void renamedProfileTakesStepAndReviewers()
    {
        Rig r;
        LOAD(r, true);
        r.choose(QStringLiteral("profilesRow"));
        r.type("profileName", QStringLiteral("extern"));
        QCOMPARE(r.text("profileNameError"), QStringLiteral("Dieses Prüfprofil gibt es schon."));
        r.type("profileName", QStringLiteral("extern-neu"));
        r.click("settingsApply");
        if (r.open()) r.click("settingsApply");         // Folgenseite
        QCOMPARE(r.p().reviewProfiles, (QStringList{"extern-neu", "extern"}));
        QCOMPARE(r.p().gates.at(1).profile, QStringLiteral("extern-neu"));
        QCOMPARE(r.h().membershipOf(QStringLiteral("r1"))->reviewProfile, QStringLiteral("extern-neu"));
    }

    void missingProfileIsNamedWhereItMatters()
    {
        Rig r;
        LOAD(r, true);
        r.change([](Project &p) { p.reviewProfiles = QStringList{"extern"}; });
        QMetaObject::invokeMethod(r.dlg, "close");
        QTRY_VERIFY(!r.open());
        open(r);
        r.choose(QStringLiteral("Lesen"));
        QCOMPARE(r.text("stepProfileAbout"), QStringLiteral("Verlangt das Prüfprofil „intern“, das es im Projekt nicht gibt."));
        QVERIFY(r.item("strayMark"));
        r.choose(QStringLiteral("profilesRow"));
        QCOMPARE(r.text("strayProfile"), QStringLiteral("Lauf %2 r1 #4, Lauf %2 rf #9 tragen das Prüfprofil „intern“, das es im Projekt nicht gibt."));
    }

    // Wer prüfen kann: höchstens drei Nummern links, fünf Marken rechts; was nicht läuft, zählt nur.
    void manyCheckers()
    {
        Rig r;
        LOAD(r, true);
        Hierarchy h = r.h();
        const NodeRef P{NodeKind::Project, "P1"};
        for (const char *uid : {"x7", "x8", "weg1", "weg2"}) h.setMembership({QString::fromLatin1(uid), P, Role::Reviewer, "intern"});
        r.store.replace(h);
        QTRY_COMPARE(r.text("rowSub", 1), QStringLiteral("Reviewer #4, #9, #7 +1, 2 laufen nicht · ohne Anweisung"));
        r.choose(QStringLiteral("Lesen"));
        QCOMPARE(r.count("checkerChip"), 5);
        QCOMPARE(r.text("moreCheckers"), QStringLiteral("1 weitere"));
        r.click("moreCheckers");
        QCOMPARE(r.count("checkerChip"), 6);
        QCOMPARE(r.text("moreCheckers"), QStringLiteral("Weniger zeigen"));
    }

    // Wer nicht läuft, steht da, zählt aber nicht: Läuft keiner, gilt der Schritt als unbesetzt wie einer ohne Prüfer.
    void checkersThatDoNotRunDoNotCount()
    {
        Rig r;
        LOAD(r, true);
        r.choose(QStringLiteral("Lesen"));
        const auto staff = [&](const QStringList &uids) {
            Hierarchy h = r.h();
            for (const char *uid : {"r1", "rf", "weg1", "weg2"}) h.clearMembership(QString::fromLatin1(uid));
            for (const QString &uid : uids) h.setMembership({uid, {NodeKind::Project, "P1"}, Role::Reviewer, "intern"});
            r.store.replace(h);
        };
        const auto notice = [&] { QQuickItem *n = r.item("noChecker"); return n ? n->property("title").toString() : QString(); };
        staff({"weg1", "weg2"});
        QTRY_COMPARE(notice(), QStringLiteral("Keiner der 2 Prüfer dieses Schritts läuft. Bis einer läuft, bleibt jeder Auftrag hier stehen."));
        QCOMPARE(r.count("checkerChip"), 2);
        QVERIFY(r.item("makeChecker"));
        QCOMPARE(r.text("rowSub", 1), QStringLiteral("kein Prüfer läuft, hält alles an"));
        staff({"weg1"});
        QTRY_COMPARE(notice(), QStringLiteral("Der einzige Prüfer dieses Schritts läuft nicht. Bis er läuft, bleibt jeder Auftrag hier stehen."));
        // Einer läuft: besetzt, und er steht vorn.
        staff({"weg1", "r1"});
        QTRY_VERIFY(!r.item("noChecker"));
        QCOMPARE(r.item("checkerChip")->property("label").toString(), QStringLiteral("Lauf %2 r1 #4"));
        QCOMPARE(r.text("rowSub", 1), QStringLiteral("Reviewer #4, 1 läuft nicht · ohne Anweisung"));
        // Es geht nur um die Anzeige: Speichern hält das nicht auf, solange jemand urteilen darf.
        staff({"weg1"});
        QTRY_VERIFY(r.item("noChecker"));
        r.type("stepName", QStringLiteral("Umbenannt"));
        QCOMPARE(r.main(), QStringLiteral("Speichern"));
    }

    // Kein Prüfer: der Weg zu „Rolle und Zugehörigkeit“ und zurück, der Entwurf bleibt; die Rolle gilt sofort.
    void theWayToTheRoleAndBack()
    {
        Rig r;
        LOAD(r, true);
        Hierarchy h = r.h();
        h.clearMembership(QStringLiteral("t1"));
        r.store.replace(h);
        QTRY_VERIFY(r.item("noChecker"));
        QCOMPARE(r.text("makeChecker"), QStringLiteral("Sitzung zum Tester machen …"));
        r.type("stepName", QStringLiteral("Umbenannt"));
        r.click("makeChecker");
        QObject *menu = nullptr;
        for (QObject *o : r.dlg->findChildren<QObject *>(QStringLiteral("makeCheckerMenu"))) if (o->property("visible").toBool()) menu = o;
        QVERIFY(menu);
        QCOMPARE(menu->property("count").toInt(), 3);           // zwei Sitzungen und der Satz darunter
        QQuickItem *entry = nullptr;
        QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem *, entry), Q_ARG(int, 0));
        QVERIFY(entry);
        QCOMPARE(entry->property("label").toString(), QStringLiteral("Lauf %2 x7 #7"));
        QSignalSpy asked(r.dlg, SIGNAL(roleRequested(QString, QString, QString)));
        QVERIFY(QMetaObject::invokeMethod(entry, "triggered"));
        QTRY_COMPARE(asked.size(), 1);
        QCOMPARE(asked.first(), (QVariantList{"x7", "tester", ""}));
        QTRY_VERIFY(!r.open());
        h.setMembership({QStringLiteral("x7"), {NodeKind::Project, "P1"}, Role::Tester, {}});
        r.store.replace(h);
        QVERIFY(QMetaObject::invokeMethod(r.dlg, "resume"));
        QTRY_VERIFY(r.dlg->property("opened").toBool());
        QCOMPARE(r.text("stepName"), QStringLiteral("Umbenannt"));
        QTRY_VERIFY(!r.item("noChecker"));
        QCOMPARE(r.count("checkerChip"), 1);
        r.click("settingsApply");
        QCOMPARE(r.chain().first(), QStringLiteral("Umbenannt"));
        // Aus dem Rollen-Dialog gekommen: kein zweiter Weg dorthin.
        QTRY_VERIFY(!r.open());
        h.clearMembership(QStringLiteral("x7"));
        r.store.replace(h);
        r.dlg->setProperty("roleOffered", false);
        open(r);
        QVERIFY(r.item("noChecker") && !r.item("makeChecker"));
    }

    // Eine Kennung steht nie an der Oberfläche, auch nicht, wenn die Übersicht eine Sitzung nicht kennt.
    void noRawIdOfACheckerIsShown()
    {
        for (const bool family : {false, true}) {
            Rig r;
            LOAD(r, true);
            Hierarchy h = r.h();
            for (const char *uid : {"r1", "rf"}) h.clearMembership(QString::fromLatin1(uid));
            const NodeRef at = family ? NodeRef{NodeKind::Family, "F1"} : NodeRef{NodeKind::Project, "P1"};
            h.setMembership({QStringLiteral("fort-4711"), at, Role::Reviewer, "intern"});
            r.store.replace(h);
            QTRY_COMPARE(r.text("rowSub", 1), QStringLiteral("kein Prüfer läuft, hält alles an"));
            r.choose(QStringLiteral("Lesen"));
            QCOMPARE(r.count("checkerChip"), 1);
            QCOMPARE(r.item("checkerChip")->property("label").toString(), QStringLiteral("Sitzung läuft nicht"));
            r.choose(QStringLiteral("profilesRow"));
            QStringList all;
            const std::function<void(QQuickItem *)> walk = [&](QQuickItem *i) {
                all << i->property("text").toString();
                for (QQuickItem *c : i->childItems()) walk(c);
            };
            walk(r.dlg->property("contentItem").value<QQuickItem *>());
            QVERIFY2(all.filter(QStringLiteral("4711")).isEmpty(), qPrintable(all.filter(QStringLiteral("4711")).join(u'|')));
        }
    }

    void limitAndRelease()
    {
        Rig r;
        LOAD(r, true);
        r.choose(QStringLiteral("maxRow"));
        QCOMPARE(r.text("maxValue"), QStringLiteral("keine Grenze"));
        QCOMPARE(r.text("sessionsNow"), QStringLiteral("Heute: 4 Sitzungen"));
        r.type("maxSessions", QStringLiteral("99999"));
        QVERIFY(r.text("limitError").startsWith(QStringLiteral("Höchstens ")) && !r.mainFree());
        r.type("maxSessions", QStringLiteral("2"));
        QVERIFY(r.text("limitOver").startsWith(QStringLiteral("Das Projekt hat schon 4 Sitzungen.")));
        QCOMPARE(r.text("maxValue"), QStringLiteral("4 von 2"));
        QCOMPARE(r.main(), QStringLiteral("Speichern"));
        r.choose(QStringLiteral("releaseRow"));
        QVERIFY(!r.item("releaseWarning"));
        QMetaObject::invokeMethod(r.item("release"), "activated", Q_ARG(QString, "next-higher"));
        QVERIFY(r.item("releaseWarning"));
        QCOMPARE(r.text("releaseSub"), QStringLiteral("Freigabe durch einen Agenten"));
        QCOMPARE(r.line(), QStringLiteral("Schwere Folge: Ein Agent gibt künftig die Auslieferung frei."));
        r.click("settingsApply");
        QVERIFY(r.open());                              // zuerst die Folgen
        QCOMPARE(r.p().maxSessions, 0);
        QCOMPARE(r.main(), QStringLiteral("Trotzdem speichern"));
        QVERIFY(!r.mainFree());
        r.item("severeCheck")->setProperty("checked", true);
        r.click("settingsApply");
        QCOMPARE(r.p().maxSessions, 2);
        QCOMPARE(r.p().release, ReleaseRule::NextHigher);
    }

    // --- Folgen ----------------------------------------------------------------------------------
    void consequencesAreShownBeforeSaving()
    {
        Rig r;
        LOAD(r, true);
        r.task(State::Approved, QStringLiteral("Protokoll <b>"));
        QMetaObject::invokeMethod(r.dlg, "addStep", Q_ARG(QVariant, "review"), Q_ARG(QVariant, "Review"));
        QCOMPARE(r.line(), QStringLiteral("1 offener Auftrag ist betroffen."));
        QCOMPARE(r.main(), QStringLiteral("Folgen ansehen …"));
        QVERIFY(r.mainFree());
        r.click("settingsApply");
        QVERIFY2(r.shownConsequences().contains(QStringLiteral("back-to-review")), qPrintable(r.shownConsequences().join(u' ')));
        QCOMPARE(r.chain().size(), 2);
        QVERIFY(!r.item("severeCheck"));
        QCOMPARE(r.main(), QStringLiteral("Speichern"));
        // Zurück behält den Entwurf.
        r.click("settingsCancel");
        QVERIFY(r.item("stepTitle") && r.open());
        QCOMPARE(r.count("stepRow"), 3);
        r.click("settingsApply");
        r.click("settingsApply");
        QCOMPARE(r.chain(), (QStringList{"Unit-Tests", "Lesen", "Review"}));
        QTRY_VERIFY(!r.open());
    }

    // Der zweite Klick eines Doppelklicks auf „Folgen ansehen …“ trifft den Knopf, der dort jetzt „Speichern“ heißt.
    void doubleClickDoesNotSave()
    {
        Rig r;
        LOAD(r, true);
        r.task(State::Approved, QStringLiteral("T"));
        QMetaObject::invokeMethod(r.dlg, "addStep", Q_ARG(QVariant, "review"), Q_ARG(QVariant, "Review"));
        QVERIFY(dialogsSettled(r.dlg));
        r.dlg->property("settleLock").value<QObject *>()->setProperty("interval", 60000);
        QVERIFY(QMetaObject::invokeMethod(r.dlg, "main"));
        QVERIFY(r.dlg->property("planning").toBool());
        QVERIFY(QMetaObject::invokeMethod(r.dlg, "main"));
        QVERIFY(!r.item("settingsApply")->isEnabled());
        QCOMPARE(r.chain().size(), 2);
        QVERIFY(r.open());
    }

    void severeNeedsTheCheck()
    {
        Rig r;
        LOAD(r, true);
        r.task(State::InReview, QStringLiteral("offen"));
        r.task(State::Rework, QStringLiteral("beanstandet"));
        r.click("stepRemove");
        r.click("stepRemove");
        QVERIFY(r.item("chainEmpty") && r.item("emptyTitle"));
        QCOMPARE(r.line(), QStringLiteral("Schwere Folge: Künftig wird nichts mehr geprüft."));
        r.click("settingsApply");
        QCOMPARE(r.shownConsequences().value(0), QStringLiteral("chain-emptied"));
        QVERIFY(!r.mainFree() && !r.item("severeCheck")->property("checked").toBool());
        QVERIFY(QMetaObject::invokeMethod(r.dlg, "main"));
        QCOMPARE(r.chain().size(), 2);
        r.item("severeCheck")->setProperty("checked", true);
        // Zurück und wieder her: Das Häkchen von eben gilt nicht mehr.
        r.click("settingsCancel");
        r.click("settingsApply");
        QVERIFY(!r.item("severeCheck")->property("checked").toBool() && !r.mainFree());
        r.item("severeCheck")->setProperty("checked", true);
        r.click("settingsApply");
        QCOMPARE(r.chain().size(), 0);
    }

    // Jeder Weg auf die Folgenseite beginnt ohne Häkchen, auch der über den Klick daneben. Der wirkt dort wie Esc:
    // zurück zum Bearbeiten, noch keine Rückfrage.
    void everyWayToTheConsequencesStartsUnticked()
    {
        Rig r;
        LOAD(r, true);
        const auto beside = [&] { QTest::mouseMove(r.win, QPoint(10, 10)); QTest::mouseClick(r.win, Qt::LeftButton, Qt::NoModifier, QPoint(10, 10)); };
        const auto planning = [&] { return r.dlg->property("planning").toBool(); };
        r.choose(QStringLiteral("releaseRow"));
        QMetaObject::invokeMethod(r.item("release"), "activated", Q_ARG(QString, "next-higher"));
        r.click("settingsApply");
        QVERIFY(planning());
        r.item("severeCheck")->setProperty("checked", true);
        QVERIFY(r.mainFree());
        beside();
        QTRY_VERIFY(!planning());
        QVERIFY(r.line() != QStringLiteral("Änderungen verwerfen?"));
        beside();
        QTRY_COMPARE(r.line(), QStringLiteral("Änderungen verwerfen?"));
        r.click("settingsCancel");                      // „Weiter bearbeiten“
        r.click("settingsApply");
        QVERIFY(planning());
        QVERIFY(!r.item("severeCheck")->property("checked").toBool() && !r.mainFree());
        // Fenster schließen, „Weiter bearbeiten“: dieselbe Seite, das Häkchen beginnt neu.
        r.item("severeCheck")->setProperty("checked", true);
        QVariant held;
        QVERIFY(QMetaObject::invokeMethod(r.dlg, "holdsWindow", Q_RETURN_ARG(QVariant, held)));
        QVERIFY(held.toBool());
        r.click("settingsCancel");
        QVERIFY(planning());
        QVERIFY(!r.item("severeCheck")->property("checked").toBool() && !r.mainFree());
        // Auch wer die Seite auf einem künftigen Weg zeigt, bringt kein Häkchen mit.
        r.item("severeCheck")->setProperty("checked", true);
        r.dlg->setProperty("planning", false);
        r.dlg->setProperty("planning", true);
        QVERIFY(!r.item("severeCheck")->property("checked").toBool());
        QCOMPARE(r.p().release, ReleaseRule::HumanOnly);
    }

    void manyTasksFoldAfterThree()
    {
        for (const int n : {4, 5}) {
            Rig r;
            LOAD(r, true);
            for (int i = 0; i < n; ++i) r.task(State::Approved, QStringLiteral("Auftrag %1").arg(i));
            QMetaObject::invokeMethod(r.dlg, "addStep", Q_ARG(QVariant, "test"), Q_ARG(QVariant, "Test"));
            QCOMPARE(r.line(), QStringLiteral("%1 offene Aufträge sind betroffen.").arg(n));
            r.click("settingsApply");
            const int boxes = int(r.shownConsequences().size());
            QVERIFY(boxes > 0);
            QCOMPARE(r.smallButton(), QString());
            QCOMPARE(r.item("consequenceMore") != nullptr, n == 5);
            QCOMPARE(r.count("consequenceTask"), boxes * (n == 4 ? 4 : 3));
            if (n == 4) continue;
            QCOMPARE(r.text("consequenceMore"), QStringLiteral("und 2 weitere zeigen"));
            const int before = r.count("consequenceTask");
            r.click("consequenceMore");
            QCOMPARE(r.count("consequenceTask"), before + 2);
        }
    }

    // Jede Folge des Kerns hat ihren Satz; eine unbekannte fällt nicht weg.
    void everyConsequenceHasItsSentence()
    {
        Rig r;
        LOAD(r, true);
        QQmlComponent c(r.engine.get());
        c.setData("import QtQuick\nimport QTmux\nConsequencesPage { width: 500 }", QUrl(QStringLiteral("qrc:/t.qml")));
        std::unique_ptr<QObject> page(c.createWithInitialProperties({{"host", QVariant::fromValue(r.dlg)}}));
        QVERIFY2(page, qPrintable(c.errorString()));
        const auto sentence = [&](const QVariantMap &m) {
            QVariant out;
            QMetaObject::invokeMethod(page.get(), "headline", Q_RETURN_ARG(QVariant, out), Q_ARG(QVariant, m));
            return out.toString();
        };
        const QString other = sentence({{"kind", "x-neu"}});
        QVERIFY(other.contains(QStringLiteral("weitere Folge")));
        QSet<QString> seen{other};
        for (const char *k : {"chain-emptied", "agent-releases", "approved-now", "flag-dropped", "back-to-review", "back-to-rework",
                              "unstaffed", "verdicts-unused", "release-changed", "profile-left-behind", "profile-joined", "request-dropped",
                              "step-stays-passed", "human-releases", "step-without-checker", "profile-removed", "texts-apply-next"}) {
            const QString s = sentence({{"kind", k}, {"name", "%2 <b>"}, {"count", 3}, {"sessions", QStringList{"r1"}}, {"steps", QStringList{}}});
            QVERIFY2(!s.isEmpty() && !seen.contains(s) && !s.contains(QStringLiteral("undefined")), k);
            seen << s;
        }
        QCOMPARE(sentence({{"kind", "step-stays-passed"}, {"name", "%2"}, {"count", 1}}),
                 QStringLiteral("„%2“ ist bei 1 Auftrag schon bestanden oder ausgenommen und wird nicht wiederholt."));
        QCOMPARE(sentence({{"kind", "profile-joined"}, {"name", "genau"}, {"sessions", QStringList{"r1"}}, {"steps", QStringList{"%1 A", "B"}}}),
                 QStringLiteral("Auch diese Prüfer dürfen danach über „%1 A“, „B“ urteilen, weil sie das Prüfprofil „genau“ tragen: Lauf %2 r1 #4."));
        QCOMPARE(sentence({{"kind", "profile-joined"}, {"name", ""}, {"sessions", QStringList{"r1"}}, {"steps", QStringList{"A"}}}),
                 QStringLiteral("Auch diese Sitzungen dürfen danach über „A“ urteilen: Lauf %2 r1 #4."));
        QCOMPARE(sentence({{"kind", "verdicts-unused"}, {"steps", QStringList{"A", "B"}}}),
                 QStringLiteral("Haben Urteile oder Ausnahmen zu „A“, „B“, die nicht mehr zählen"));
    }

    // --- von anderer Stelle geändert -------------------------------------------------------------------
    void aChangeElsewhereWinsAndIsSaid()
    {
        Rig r;
        LOAD(r, true);
        r.type("stepName", QStringLiteral("Meine Tests"));
        r.choose(QStringLiteral("maxRow"));
        r.type("maxSessions", QStringLiteral("6"));
        r.change([](Project &p) { p.gates[0].name = QStringLiteral("Andere Tests"); });
        r.click("settingsApply");
        QVERIFY(r.open());
        QCOMPARE(r.chain().first(), QStringLiteral("Andere Tests"));
        QCOMPARE(r.p().maxSessions, 0);
        QVERIFY(r.dlg->property("planning").toBool());
        const QString box = r.item("movedBox")->property("text").toString();
        QVERIFY2(box.contains(QStringLiteral("Name von „")) && box.contains(QStringLiteral("Unten stehen die Folgen")), qPrintable(box));
        QCOMPARE(r.main(), QStringLiteral("Speichern"));
        r.click("settingsApply");
        QCOMPARE(r.p().maxSessions, 6);
        QCOMPARE(r.chain().first(), QStringLiteral("Andere Tests"));
    }

    // Der eigene Text, den jemand anderes überholt hat, lässt sich holen, auch nach „Zurück“ und weiterem Tippen.
    void lostTextCanBeCopied()
    {
        Rig r;
        LOAD(r, true);
        const QString mine = QStringLiteral("Meine <b>lange</b> Anweisung,\nzweite Zeile %1.");
        r.type("stepInstructions", mine);
        r.choose(QStringLiteral("profilesRow"));
        r.type("profileAbout", QStringLiteral("Meine Beschreibung"));
        r.choose(QStringLiteral("maxRow"));
        r.type("maxSessions", QStringLiteral("6"));
        r.change([](Project &p) {
            p.gates[0].instructions = QStringLiteral("Andere.");
            p.profileDetails[QStringLiteral("intern")].description = QStringLiteral("Andere Beschreibung");
        });
        r.click("settingsApply");
        QVERIFY(r.dlg->property("planning").toBool());
        QCOMPARE(r.count("copyLostText"), 2);
        QGuiApplication::clipboard()->clear();
        r.click("copyLostText", 1);                     // der Kern nennt die Prüfprofile zuerst
        QCOMPARE(QGuiApplication::clipboard()->text(), mine);
        QCOMPARE(r.text("copyLostText", 1), QStringLiteral("Kopiert"));
        r.click("settingsCancel");
        r.choose(QStringLiteral("maxRow"));
        r.type("maxSessions", QStringLiteral("7"));
        QCOMPARE(r.count("copyLostText"), 2);
        r.click("copyLostText");
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("Meine Beschreibung"));
        r.click("settingsApply");
        QCOMPARE(r.p().maxSessions, 7);
        QCOMPARE(r.p().gates.at(0).instructions, QStringLiteral("Andere."));
    }

    // Zwei Mal überholt: Beide eigenen Fassungen bleiben, die jüngere zuerst. Solange eine nicht kopiert ist, schließt
    // nichts ohne Rückfrage, auch wenn vom Entwurf nichts übrig ist und auch nicht nach dem Speichern.
    void rescuedTextsStayUntilCopied()
    {
        Rig r;
        LOAD(r, true);
        const auto overtake = [&](const QString &mine, const QString &theirs) {
            r.type("stepInstructions", mine);
            r.change([&](Project &p) { p.gates[0].instructions = theirs; });
            r.click("settingsApply");
        };
        overtake(QStringLiteral("  Meine erste "), QStringLiteral("A"));
        QCOMPARE(r.count("copyLostText"), 1);
        overtake(QStringLiteral("Meine zweite"), QStringLiteral("B"));
        QCOMPARE(r.count("copyLostText"), 2);
        QCOMPARE(r.smallButton(), QString());
        QVERIFY(!r.dlg->property("draft").value<QObject *>()->property("dirty").toBool());
        // Am Entwurf ist nichts mehr offen; gefragt wird nach dem, was wirklich verloren ginge.
        r.click("settingsCancel");
        QCOMPARE(r.line(), QStringLiteral("Ihren nicht kopierten Text verwerfen?"));
        r.click("settingsCancel");
        QVERIFY(r.open());
        r.click("copyLostText");
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("Meine zweite"));
        // Gespeichert wird, aber der Dialog bleibt für den zweiten Text.
        r.choose(QStringLiteral("maxRow"));
        r.type("maxSessions", QStringLiteral("6"));
        QVERIFY(r.item("movedBox")->property("title").toString().startsWith(QStringLiteral("Nicht gespeichert")));
        r.click("settingsCancel");
        QCOMPARE(r.line(), QStringLiteral("Änderungen und nicht kopierten Text verwerfen?"));
        r.click("settingsCancel");
        r.click("settingsApply");
        QCOMPARE(r.p().maxSessions, 6);
        QVERIFY(r.open() && r.count("copyLostText") == 2);
        QCOMPARE(r.line(), QStringLiteral("Gespeichert. Der Dialog bleibt offen, bis Sie Ihren Text kopiert oder verworfen haben."));
        QCOMPARE(r.item("movedBox")->property("title").toString(), QStringLiteral("Ihr Text, der nicht übernommen wurde"));
        QCOMPARE(r.text("settingsCancel"), QStringLiteral("Schließen"));
        r.click("copyLostText", 1);
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("  Meine erste "));      // Zeichen für Zeichen
        r.click("settingsCancel");
        QTRY_VERIFY(!r.open());
        open(r);
        QCOMPARE(r.count("copyLostText"), 0);
    }

    // Angeboten wird nur, was der Mensch selbst schrieb: Wer bloß den Namen änderte, hat keinen Text verloren.
    void onlyOwnTextIsOffered()
    {
        for (const bool wrote : {false, true}) {
            Rig r;
            LOAD(r, true);
            r.type("stepName", QStringLiteral("Anders"));
            if (wrote) r.type("stepInstructions", QStringLiteral("Meine."));
            r.change([](Project &p) { p.gates.removeFirst(); });
            r.click("settingsApply");
            QVERIFY(r.item("movedBox"));
            QCOMPARE(r.count("copyLostText"), wrote ? 1 : 0);
        }
    }

    // Einspaltig ist die Seite rechts nicht zu sehen: Der Kasten steht dann über der Liste. Sein Satz nennt, was er zeigt.
    void rescuedTextIsReachableInOneColumn()
    {
        Rig r;
        LOAD(r, true, QSize(480, 640));
        r.choose(QStringLiteral("Unit-Tests"));
        const auto overtake = [&](const char *field, const QString &mine, const std::function<void(Project &)> &theirs) {
            if (r.item("toList")) r.click("toList");
            r.choose(r.p().gates.first().name);
            r.type(field, mine);
            r.change(theirs);
            r.click("settingsApply");
        };
        overtake("stepInstructions", QStringLiteral("Meine"), [](Project &p) { p.gates[0].instructions = QStringLiteral("A"); });
        overtake("stepName", QStringLiteral("Mein Name"), [](Project &p) { p.gates[0].name = QStringLiteral("Anders"); });
        if (r.item("toList")) r.click("toList");
        QVERIFY(r.item("pathList") && !r.item("stepTitle") && r.item("movedBox"));
        const QString box = r.item("movedBox")->property("text").toString();
        QVERIFY2(box.contains(QStringLiteral("Name von „")) && box.contains(QStringLiteral("Prüfanweisung von „")), qPrintable(box));
        QCOMPARE(r.count("copyLostText"), 1);
        r.click("copyLostText");
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("Meine"));
        r.click("settingsCancel");
        QTRY_VERIFY(!r.open());
    }

    // Ein angefangenes „Neues Prüfprofil“ übersteht den Wechsel der Stelle und Esc, hält Speichern auf und fragt beim
    // Schließen. Fort ist es erst mit „Abbrechen“ im Kasten.
    void aTypedProfileIsNotLost()
    {
        Rig r;
        LOAD(r, true);
        r.choose(QStringLiteral("maxRow"));
        r.type("maxSessions", QStringLiteral("5"));
        r.choose(QStringLiteral("Lesen"));
        QMetaObject::invokeMethod(r.item("stepProfile"), "activated", Q_ARG(int, 3));
        QTRY_VERIFY(r.item("profileCreateBox"));
        QVERIFY(r.mainFree());                          // noch leer: nichts zu verlieren
        r.type("newProfileName", QStringLiteral("Neu %1"));
        r.type("newProfileAbout", QStringLiteral("Angefangen"));
        const auto kept = [&] {
            return r.item("profileCreateBox") && r.text("newProfileName") == QStringLiteral("Neu %1")
                   && r.item("newProfileAbout")->property("value").toString() == QStringLiteral("Angefangen");
        };
        const QString held = QStringLiteral("Das neue Prüfprofil an „Lesen“ ist angefangen. Bitte anlegen oder abbrechen.");
        QCOMPARE(r.line(), held);
        QVERIFY(!r.mainFree());
        r.choose(QStringLiteral("maxRow"));
        r.type("maxSessions", QString());
        QCOMPARE(r.line(), held);
        QCOMPARE(r.text("rowSub", 1), QStringLiteral("neues Prüfprofil angefangen"));
        r.choose(QStringLiteral("Lesen"));
        QVERIFY(kept());
        // Eine Stufe zurück schließt den Kasten; ein Druck auf die Zeile holt ihn wieder.
        QVERIFY(QMetaObject::invokeMethod(r.dlg, "back"));
        QVERIFY(!r.item("profileCreateBox"));
        r.choose(QStringLiteral("Lesen"));
        QVERIFY(kept());
        // Es gehört zu seinem Schritt: Wer an einem anderen Review beginnt, landet dort.
        QMetaObject::invokeMethod(r.dlg, "addStep", Q_ARG(QVariant, "review"), Q_ARG(QVariant, "Zweites"));
        QTRY_COMPARE(r.text("stepTitle"), QStringLiteral("Prüfschritt 3 von 3"));
        QMetaObject::invokeMethod(r.item("stepProfile"), "activated", Q_ARG(int, 3));
        QTRY_COMPARE(r.text("stepTitle"), QStringLiteral("Prüfschritt 2 von 3"));
        QVERIFY(kept());
        r.choose(QStringLiteral("Zweites"));
        r.click("stepRemove");
        r.choose(QStringLiteral("Lesen"));
        // Fenster schließen hält es ebenso auf wie ein geänderter Entwurf.
        QVariant holds;
        QVERIFY(QMetaObject::invokeMethod(r.dlg, "holdsWindow", Q_RETURN_ARG(QVariant, holds)));
        QVERIFY(holds.toBool());
        QCOMPARE(r.line(), QStringLiteral("Das angefangene Prüfprofil verwerfen?"));
        r.click("settingsCancel");
        QVERIFY(kept());
        r.mouse("newProfileCancel");
        QVERIFY(!r.dlg->property("unsaved").toBool() && !r.item("profileCreateBox"));
        QMetaObject::invokeMethod(r.item("stepProfile"), "activated", Q_ARG(int, 3));
        QTRY_VERIFY(r.item("profileCreateBox"));
        QCOMPARE(r.text("newProfileName"), QString());
    }

    // Mit dem Wechsel auf Test und mit dem Entfernen des Schritts ist das dort Angefangene verworfen, ganz.
    void aTypedProfileGoesWithItsStep()
    {
        for (const bool removed : {false, true}) {
            Rig r;
            LOAD(r, true);
            r.choose(QStringLiteral("Lesen"));
            QMetaObject::invokeMethod(r.item("stepProfile"), "activated", Q_ARG(int, 3));
            QTRY_VERIFY(r.item("profileCreateBox"));
            r.type("newProfileName", QStringLiteral("Neu"));
            r.type("newProfileAbout", QStringLiteral("Text"));
            if (removed) r.click("stepRemove");
            else QMetaObject::invokeMethod(r.item("stepKind"), "activated", Q_ARG(QString, QStringLiteral("test")));
            QVERIFY(!r.dlg->property("typedProfile").toBool());
            QCOMPARE(r.dlg->property("newName").toString() + r.dlg->property("newAbout").toString(), QString());
            if (removed) r.click("stepUndo");
            else QMetaObject::invokeMethod(r.item("stepKind"), "activated", Q_ARG(QString, QStringLiteral("review")));
            r.choose(QStringLiteral("Lesen"));
            QVERIFY(!r.item("profileCreateBox"));
            QMetaObject::invokeMethod(r.item("stepProfile"), "activated", Q_ARG(int, 3));
            QTRY_VERIFY(r.item("profileCreateBox"));
            QCOMPARE(r.text("newProfileName"), QString());
        }
    }

    // Die Folgenzeile nennt einen Schritt ohne Namen nach seiner Nummer.
    void aStepWithoutNameIsCalledByItsNumber()
    {
        Rig r;
        LOAD(r, true);
        r.choose(QStringLiteral("Lesen"));
        QMetaObject::invokeMethod(r.item("stepProfile"), "activated", Q_ARG(int, 3));
        QTRY_VERIFY(r.item("profileCreateBox"));
        r.type("newProfileName", QStringLiteral("Neu"));
        // Der fehlende Name ist für sich eine Fehleingabe; hier zählt nur der Satz.
        r.type("stepName", QStringLiteral(" "));
        QCOMPARE(r.line(), QStringLiteral("Das neue Prüfprofil an „Prüfschritt 2“ ist angefangen. Bitte anlegen oder abbrechen."));
    }

    // Gescheitert heißt: Der Grund steht da, nichts gibt Entwarnung, und ein zweiter Versuch geht.
    void failedSavingSaysWhy()
    {
        Rig r;
        LOAD(r, true);
        r.task(State::Approved, QStringLiteral("T"));
        QMetaObject::invokeMethod(r.dlg, "addStep", Q_ARG(QVariant, "review"), Q_ARG(QVariant, "Review"));
        r.click("settingsApply");
        r.store.setWriterForTest([](const QString &, const QByteArray &, QString *why) { if (why) *why = QStringLiteral("Platte voll"); return false; });
        r.click("settingsApply");
        QVERIFY(r.open() && !r.dlg->property("planning").toBool());
        QVERIFY2(r.line().contains(QStringLiteral("Platte voll")), qPrintable(r.line()));
        QVERIFY(!r.item("planHarmless"));
        QCOMPARE(r.count("stepRow"), 3);
        r.store.setWriterForTest(nullptr);
        // Ein neuer fremder Stand geht dem alten Fehler vor.
        r.change([](Project &p) { p.maxSessions = 3; });
        QTRY_COMPARE(r.line(), QStringLiteral("Inzwischen hat sich an anderer Stelle etwas geändert."));
        r.click("settingsApply");
        QVERIFY(r.dlg->property("planning").toBool());
        r.click("settingsApply");
        QCOMPARE(r.chain().size(), 3);
        QTRY_VERIFY(!r.open());

        // Das Projekt verschwindet, während die Folgen dastehen.
        open(r);
        r.click("stepRemove");
        r.click("settingsApply");
        QVERIFY(r.dlg->property("planning").toBool());
        if (r.item("severeCheck")) r.item("severeCheck")->setProperty("checked", true);
        Hierarchy h = r.h();
        h.removeProject(QStringLiteral("P1"));
        r.store.replace(h);
        r.click("settingsApply");
        QCOMPARE(r.line(), QStringLiteral("Dieses Projekt gibt es nicht mehr."));
        QVERIFY(!r.item("planHarmless") && !r.mainFree());
    }

    // Während der Sperrzeit speichert auch Enter aus einem Feld nicht, obwohl die Änderung harmlos ist.
    void nothingIsSavedWhileLocked()
    {
        Rig r;
        LOAD(r, true);
        NEEDS_ACTIVE_WINDOW(r.win);
        r.choose(QStringLiteral("maxRow"));
        r.type("maxSessions", QStringLiteral("5"));
        QVERIFY(r.mainFree());
        r.item("maxSessions")->forceActiveFocus(Qt::TabFocusReason);
        QObject *lock = r.dlg->property("settleLock").value<QObject *>();
        lock->setProperty("interval", 60000);
        QVERIFY(QMetaObject::invokeMethod(r.dlg, "settle"));
        QVERIFY(!r.item("settingsApply")->isEnabled());
        QTest::keyClick(r.win, Qt::Key_Return);
        QVERIFY(QMetaObject::invokeMethod(r.dlg, "main"));
        QCOMPARE(r.p().maxSessions, 0);
        QVERIFY(dialogsSettled(r.dlg));
        QTest::keyClick(r.win, Qt::Key_Return);         // Positivkontrolle
        QTRY_COMPARE(r.p().maxSessions, 5);
    }

    void nothingLeftOfTheDraftShowsTheEditor()
    {
        Rig r;
        LOAD(r, true);
        r.type("stepName", QStringLiteral("Meine Tests"));
        r.change([](Project &p) { p.gates[0].name = QStringLiteral("Andere Tests"); });
        QTRY_COMPARE(r.line(), QStringLiteral("Inzwischen hat sich an anderer Stelle etwas geändert."));
        r.click("settingsApply");
        QVERIFY(r.open() && !r.dlg->property("planning").toBool());
        QVERIFY(r.item("movedBox"));
        QCOMPARE(r.text("stepName"), QStringLiteral("Andere Tests"));      // das Feld liest den neuen Stand
        QCOMPARE(r.line(), QStringLiteral("Keine Änderungen."));
    }

    // Ändert sich auf der Folgenseite etwas, bleibt sie stehen; gespeichert wird erst, was der Mensch gesehen hat.
    void changedWhileReadingTheConsequences()
    {
        Rig r;
        LOAD(r, true);
        r.click("stepRemove");
        r.click("stepRemove");
        r.click("settingsApply");
        r.item("severeCheck")->setProperty("checked", true);
        r.task(State::InReview, QStringLiteral("neu"));
        QVERIFY(!r.shownConsequences().contains(QStringLiteral("approved-now")));
        r.click("settingsApply");
        QCOMPARE(r.chain().size(), 2);
        QVERIFY(r.item("movedBox") && r.shownConsequences().contains(QStringLiteral("approved-now")));
        QVERIFY(!r.item("severeCheck")->property("checked").toBool() && !r.mainFree());
        r.item("severeCheck")->setProperty("checked", true);
        r.click("settingsApply");
        QCOMPARE(r.chain().size(), 0);
    }

    void projectGoneLeavesOnlyClosing()
    {
        Rig r;
        LOAD(r, true);
        r.type("stepName", QStringLiteral("x"));
        Hierarchy h = r.h();
        h.removeProject(QStringLiteral("P1"));
        r.store.replace(h);
        QTRY_COMPARE(r.line(), QStringLiteral("Dieses Projekt gibt es nicht mehr."));
        QVERIFY(!r.mainFree());
    }

    // --- Tastatur -----------------------------------------------------------------------------------------
    void theListWithTheKeyboard()
    {
        Rig r;
        LOAD(r, true);
        NEEDS_ACTIVE_WINDOW(r.win);
        QQuickItem *list = r.item("pathList");
        QTRY_VERIFY(list->hasActiveFocus());
        const auto key = [&](Qt::Key k, Qt::KeyboardModifiers m = Qt::NoModifier) { QTest::keyClick(r.win, k, m); QCoreApplication::processEvents(); };
        const auto place = [&] { return r.dlg->property("place").toString(); };
        QCOMPARE(place(), QStringLiteral("u"));
        key(Qt::Key_Down);
        QCOMPARE(place(), QStringLiteral("s"));
        QVERIFY(list->hasActiveFocus());
        key(Qt::Key_Up, Qt::AltModifier);
        QCOMPARE(r.text("stepTitle"), QStringLiteral("Prüfschritt 1 von 2"));
        key(Qt::Key_Down, Qt::AltModifier);
        QCOMPARE(r.line(), QStringLiteral("Keine Änderungen."));
        key(Qt::Key_Delete);
        QCOMPARE(r.count("stepUndo"), 1);
        QCOMPARE(place(), QStringLiteral("u"));
        key(Qt::Key_Return);                            // steht noch auf dem entfernten: holt ihn zurück
        QCOMPARE(r.count("stepUndo"), 0);
        QCOMPARE(place(), QStringLiteral("s"));
        key(Qt::Key_Down);                              // „hinzufügen“: wählt nichts, Enter öffnet das Menü
        QCOMPARE(place(), QStringLiteral("s"));
        key(Qt::Key_Return);
        QTRY_VERIFY(list->property("menuOpen").toBool());
        key(Qt::Key_Escape);
        QTRY_VERIFY(!list->property("menuOpen").toBool());
        QVERIFY(r.open());
        QTRY_VERIFY(list->hasActiveFocus());
        for (const char *p : {"@release", "@profiles", "@max"}) {
            key(Qt::Key_Down);
            QCOMPARE(place(), QString::fromLatin1(p));
        }
        key(Qt::Key_Return);                            // ins erste Feld rechts
        QTRY_VERIFY(r.item("maxSessions")->hasActiveFocus());
        key(Qt::Key_Tab, Qt::ShiftModifier);
        QTRY_VERIFY(list->hasActiveFocus());
    }

    void enterAndEscape()
    {
        Rig r;
        LOAD(r, true);
        NEEDS_ACTIVE_WINDOW(r.win);
        r.task(State::Approved, QStringLiteral("T"));
        // Enter im mehrzeiligen Feld schreibt; mit Strg löst es den Hauptknopf aus.
        QQuickItem *area = r.item("stepInstructions")->property("field").value<QQuickItem *>();
        area->forceActiveFocus(Qt::TabFocusReason);
        QTest::keyClick(r.win, Qt::Key_Return);
        QVERIFY(r.open() && !r.dlg->property("planning").toBool());
        QCOMPARE(r.p().gates.at(0).instructions, QStringLiteral("Alle Tests."));
        QMetaObject::invokeMethod(r.dlg, "addStep", Q_ARG(QVariant, "review"), Q_ARG(QVariant, "Review"));
        QTRY_VERIFY(r.item("stepName")->hasActiveFocus());
        QTest::keyClick(r.win, Qt::Key_Return);         // einzeiliges Feld: Hauptknopf, zeigt die Folgen
        QTRY_VERIFY(r.dlg->property("planning").toBool());
        QVERIFY(r.item("settingsCancel")->hasActiveFocus());
        // Dort speichert Enter nur mit Fokusring auf dem Hauptknopf.
        QVERIFY(dialogsSettled(r.dlg));
        r.dlg->property("contentItem").value<QQuickItem *>()->forceActiveFocus();
        QTest::keyClick(r.win, Qt::Key_Return);
        QCOMPARE(r.chain().size(), 2);
        // Esc: zurück, dann die Rückfrage, dann weiter bearbeiten.
        QTest::keyClick(r.win, Qt::Key_Escape);
        QTRY_VERIFY(!r.dlg->property("planning").toBool());
        QTest::keyClick(r.win, Qt::Key_Escape);
        QCOMPARE(r.line(), QStringLiteral("Änderungen verwerfen?"));
        QVERIFY(r.item("settingsCancel")->hasActiveFocus());
        QCOMPARE(r.text("settingsCancel"), QStringLiteral("Weiter bearbeiten"));
        QTest::keyClick(r.win, Qt::Key_Escape);
        QVERIFY(r.open() && r.line() != QStringLiteral("Änderungen verwerfen?"));
        QCOMPARE(r.count("stepRow"), 3);
        QTest::keyClick(r.win, Qt::Key_Escape);
        // Ohne Fokusring auf einem Knopf bearbeitet auch Enter weiter; es verwirft nie.
        QVERIFY(dialogsSettled(r.dlg));
        r.dlg->property("contentItem").value<QQuickItem *>()->forceActiveFocus();
        QTest::keyClick(r.win, Qt::Key_Return);
        QVERIFY(r.open() && r.line() != QStringLiteral("Änderungen verwerfen?"));
        QTest::keyClick(r.win, Qt::Key_Escape);
        r.click("settingsApply");                       // „Verwerfen“
        QTRY_VERIFY(!r.open());
        QCOMPARE(r.chain().size(), 2);
        // Ohne Änderung schließt Esc sofort.
        open(r);
        QCOMPARE(r.count("stepRow"), 2);
        QTest::keyClick(r.win, Qt::Key_Escape);
        QTRY_VERIFY(!r.open());
    }

    void pressBesideTheDialog()
    {
        for (const bool dirty : {false, true}) {
            Rig r;
            // Wie eine Maus: erst hinfahren, dann drücken.
            const auto press = [&](const QPoint &at) { QTest::mouseMove(r.win, at); QTest::mouseClick(r.win, Qt::LeftButton, Qt::NoModifier, at); };
            LOAD(r, true);
            if (dirty) r.type("stepName", QStringLiteral("anders"));
            // Ein Druck IM Dialog fragt nichts, auch nicht im Titel.
            const QRectF box = r.dlg->property("contentItem").value<QQuickItem *>()->parentItem()->mapRectToScene(
                QRectF(0, 0, r.dlg->property("width").toReal(), r.dlg->property("height").toReal()));
            for (const QPointF &p : {box.topLeft() + QPointF(30, 20), box.center(), box.bottomLeft() + QPointF(30, -10)}) {
                press(p.toPoint());
                afterwards();
                QVERIFY(r.open() && r.line() != QStringLiteral("Änderungen verwerfen?"));
            }
            // Ein Druck auf einen Knopf, danach einer in ein Feld.
            r.choose(QStringLiteral("profilesRow"));
            if (dirty) {
                const auto at = [&](const char *name) { sceneStill(r.win); QQuickItem *i = r.item(name); return i->mapToScene({i->width() / 2, i->height() / 2}).toPoint(); };
                for (int round = 0; round < 2; ++round)
                    for (const char *name : {"addProfile", "profileName"}) {
                        press(at(name));
                        afterwards();
                        QVERIFY2(r.line() != QStringLiteral("Änderungen verwerfen?"), name);
                    }
            }
            press(QPoint(10, 10));
            if (!dirty) { QTRY_VERIFY(!r.open()); continue; }
            QTRY_COMPARE(r.line(), QStringLiteral("Änderungen verwerfen?"));
            QVERIFY(r.open());
            press(QPoint(10, 10));
            afterwards();
            QVERIFY(r.open());
        }
    }

    // Gehaltenes Enter speichert höchstens einmal, und nach einem Neuladen gar nicht.
    void heldEnterSavesOnce()
    {
        for (const bool moved : {false, true}) {
            Rig r;
            LOAD(r, true);
            NEEDS_ACTIVE_WINDOW(r.win);
            r.choose(QStringLiteral("maxRow"));
            r.type("maxSessions", QStringLiteral("7"));
            r.item("maxSessions")->forceActiveFocus(Qt::TabFocusReason);
            QVERIFY(r.mainFree());
            QSignalSpy written(&r.store, &HierarchyStore::changed);
            if (moved) {
                r.change([](Project &p) { p.gates[0].name = QStringLiteral("Beta"); });
                QVERIFY(dialogsSettled(r.dlg));
                written.clear();
            }
            const auto press = [&](bool repeat) { qt_handleKeyEvent(r.win, QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r"), repeat); };
            press(false);
            for (int i = 0; i < 5; ++i) press(true);
            QVERIFY(dialogsSettled(r.dlg));        // die Sperrzeit ist vorbei, die Taste noch unten
            for (int i = 0; i < 5; ++i) press(true);
            QTest::keyRelease(r.win, Qt::Key_Return);
            afterwards();
            QCOMPARE(written.size(), moved ? 0 : 1);
            QCOMPARE(r.p().maxSessions, moved ? 0 : 7);
            QCOMPARE(r.open(), moved);
        }
    }

    void draggingReorders()
    {
        Rig r;
        LOAD(r, true);
        QVERIFY(sceneStill(r.win));
        const auto middle = [&](const char *name) { QQuickItem *i = r.row(QString::fromLatin1(name)); return i->mapToScene({i->width() / 2, i->height() / 2}).toPoint(); };
        const auto drag = [&](bool cancel) {
            const QPoint from = middle("Unit-Tests"), to = middle("Lesen") + QPoint(0, 6);
            QTest::mousePress(r.win, Qt::LeftButton, Qt::NoModifier, from);
            for (int i = 1; i <= 8; ++i) QTest::mouseMove(r.win, from + (to - from) * i / 8, 5);
            QTRY_VERIFY(r.item("pathList")->property("dragging").toBool());
            if (cancel) QVERIFY(QMetaObject::invokeMethod(r.dlg, "back"));
            QTest::mouseRelease(r.win, Qt::LeftButton, Qt::NoModifier, to);
            QTRY_VERIFY(!r.item("pathList")->property("dragging").toBool());
        };
        drag(true);
        QCOMPARE(r.line(), QStringLiteral("Keine Änderungen."));
        drag(false);
        QVERIFY(r.line() != QStringLiteral("Keine Änderungen."));
        r.click("settingsApply");
        QCOMPARE(r.chain(), (QStringList{"Lesen", "Unit-Tests"}));
    }

    // --- Fenstergrößen, Bilder ---------------------------------------------------------------------------------
    void fitsAndPictures_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::addColumn<bool>("english");
        QTest::addColumn<int>("theme");
        QTest::newRow("de-hell") << QSize(900, 760) << false << 1;
        QTest::newRow("de-dunkel") << QSize(900, 760) << false << 2;
        QTest::newRow("en-hell") << QSize(900, 760) << true << 1;
        QTest::newRow("kleinstes") << QSize(720, 620) << false << 1;
        QTest::newRow("kleinstes-en") << QSize(720, 620) << true << 2;
        QTest::newRow("einspaltig") << QSize(640, 480) << false << 1;
        QTest::newRow("schmal") << QSize(360, 640) << true << 1;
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
        LOAD(r, true, size);
        QObject *t = r.engine->singletonInstance<QObject *>("QTmux", "Theme");
        QVERIFY(t && t->setProperty("mode", theme));
        const QString dir = qEnvironmentVariable("QTMUX_ROLES_SHOT_DIR");
        const QRectF window = QRectF(QPointF(0, 0), size).adjusted(8, 8, -8, -8);
        const auto shoot = [&](const char *what) {
            // Layouts rechnen erst vor dem nächsten Bild. Auf einem langsamen Rechner kam es nach 60 ms noch nicht, und ein
            // eben eingeblendetes Häkchen hatte noch seine einzeilige Breite (Lauf 51459802342). `grabWindow` rechnet sofort.
            QVERIFY(!r.win->grabWindow().isNull() && sceneStill(r.win) && !r.win->grabWindow().isNull());
            for (const char *n : {"settingsApply", "settingsCancel"}) {
                QQuickItem *it = r.item(n);
                QVERIFY2(it && window.contains(it->mapRectToScene(QRectF(0, 0, it->width(), it->height()))), what);
            }
            const QString bad = buttonWithoutArea(r.dlg->property("contentItem").value<QQuickItem *>());
            QVERIFY2(bad.isEmpty(), qPrintable(QString::fromLatin1(what) + u' ' + bad));
            // Nichts auf der Seite ragt seitlich hinaus.
            const std::function<void(QQuickItem *, QRectF)> inside = [&](QQuickItem *i, QRectF area) {
                if (!i->isVisible() || i->objectName() == QLatin1String("focusRing") || i->objectName() == QLatin1String("cursorRing")) return;
                const QRectF s = i->mapRectToScene(QRectF(0, 0, i->width(), 1));
                if (i->inherits("QQuickText") && i->width() > 0)
                    QVERIFY2(s.left() >= area.left() - 1 && s.right() <= area.right() + 1,
                             qPrintable(QString::fromLatin1(what) + u' ' + i->property("text").toString() + QStringLiteral(" %1..%2").arg(s.left()).arg(s.right())));
                for (QQuickItem *c : i->childItems()) inside(c, area);
            };
            inside(r.dlg->property("contentItem").value<QQuickItem *>(), window);
            if (!dir.isEmpty())
                QVERIFY(r.win->grabWindow().save(dir + u'/' + QLatin1String(QTest::currentDataTag()) + u'-' + QLatin1String(what) + QStringLiteral(".png")));
        };
#define SHOOT(what) shoot(what); if (QTest::currentTestFailed()) return
        r.task(State::Approved, QStringLiteral("Kalibrierung Temperaturfühler"));
        for (int i = 0; i < 5; ++i) r.task(State::InReview, QStringLiteral("Auftrag %1 mit einem längeren Titel, der umbrechen darf").arg(i));
        SHOOT("schritt");
        r.choose(QStringLiteral("Lesen"));
        if (!r.item("stepTitle")) QFAIL("Seite fehlt");
        SHOOT("review");
        QMetaObject::invokeMethod(r.item("stepProfile"), "activated", Q_ARG(int, 3));
        SHOOT("profil-neu");
        if (r.item("newProfileCancel")) r.click("newProfileCancel");
        for (const char *p : {"profilesRow", "maxRow", "releaseRow"}) {
            if (r.item("toList")) r.click("toList");
            r.choose(QString::fromLatin1(p));
            SHOOT(p);
        }
        QMetaObject::invokeMethod(r.item("release"), "activated", Q_ARG(QString, "next-higher"));
        SHOOT("agent");
        if (r.item("toList")) r.click("toList");
        r.choose(QStringLiteral("Unit-Tests"));
        r.click("stepRemove");
        SHOOT("entfernt");
        r.click("settingsApply");
        SHOOT("folgen");
        QQuickItem *check = r.item("severeCheck");
        QVERIFY(check && window.contains(check->mapRectToScene(QRectF(0, 0, check->width(), check->height()))));
        r.click("settingsCancel");
        r.click("settingsCancel");
        SHOOT("verwerfen");
    }
};

QTEST_MAIN(TestProjectSettingsDialog)
#include "tst_projectsettingsdialog.moc"
