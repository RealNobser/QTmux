#include <QtTest>
#include "gate_helpers.h"
#include "TestSpeaks.h"
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QTemporaryDir>

#include <memory>

#include "HierarchyStore.h"
#include "ProjectSettingsSetup.h"
#include "TaskBookStore.h"

/// Einstellungen eines Projekts (QTMUX-170): Die Vorschau sagt genau das, was danach geschieht;
/// geändert wird nur, was der Mensch gesehen hat und was gespeichert ist.
namespace qtmux {

using namespace hierarchy;
using roleaccess::Caller;
using taskbook::Op;
using taskbook::OpArgs;
using taskbook::State;
using taskbook::TaskRef;
using taskbook::Verdict;

namespace {
const QString A = QStringLiteral("aaaaaaaaaaaaaaaa");

QVariantMap gate(const char *kind, const char *profile = "")
{
    return {{"kind", QString::fromLatin1(kind)}, {"profile", QString::fromLatin1(profile)}};
}
QVariantMap chain(const QVariantList &gates) { return {{"gates", gates}}; }
}  // namespace

class TestProjectSettingsSetup : public QObject {
    Q_OBJECT

    /// P1 in F1 mit den Toren Test und Review intern; m1 über c1 über w1; t1, r1 prüfen am Projekt,
    /// rf (extern) an der Familie.
    struct Rig {
        QTemporaryDir dir;
        HierarchyStore store;
        TaskBookStore book;
        ProjectSettingsSetup setup;
        QList<taskbook::Notice> notices;
        explicit Rig(ReleaseRule release = ReleaseRule::NextHigher)
            : store(dir.filePath(QStringLiteral("h.json")), dir.filePath(QStringLiteral("a.jsonl"))),
              book(dir.filePath(QStringLiteral("t.json")))
        {
            store.setSaveDelayMs(0);
            store.load();
            book.setSaveDelayMs(0);
            book.setRetryDelayMs(0);
            book.load();
            Hierarchy h;
            h.upsertFamily({"F1", "Werkzeuge"});
            Project p;
            p.id = p.shortName = QStringLiteral("P1");
            p.name = QStringLiteral("Alpha");
            p.familyId = QStringLiteral("F1");
            p.reviewProfiles = QStringList{"intern", "extern"};
            p.gates = {Gate{GateKind::Test, {}}, Gate{GateKind::Review, "intern"}};
            p.release = release;
            h.upsertProject(gatehelp::old(p));
            h.setMembership({"m1", {NodeKind::Family, "F1"}, Role::MetaCoordinator, {}});
            h.setMembership({"rf", {NodeKind::Family, "F1"}, Role::Reviewer, "extern"});
            h.setMembership({"c1", {NodeKind::Project, "P1"}, Role::Coordinator, {}});
            h.setMembership({"w1", {NodeKind::Project, "P1"}, Role::Worker, {}});
            h.setMembership({"t1", {NodeKind::Project, "P1"}, Role::Tester, {}});
            h.setMembership({"r1", {NodeKind::Project, "P1"}, Role::Reviewer, "intern"});
            store.replace(h);
            book.followHierarchy(&store);
            QObject::connect(&book, &TaskBookStore::noticesRaised, &book,
                             [this](const QList<taskbook::Notice> &n) { notices += n; });
            setup.m_storeForTest = &store;
            setup.m_bookForTest = &book;
        }
        const Hierarchy &h() const { return store.hierarchy(); }
        const Project &p() const { return *h().project("P1"); }
        State state(const TaskRef &r) const { return book.book().find(r)->state; }
        void must(const char *who, const TaskRef &r, Op op, const OpArgs &a = {})
        {
            const taskbook::Result x = book.apply(h(), Caller::session(QString::fromLatin1(who)), r, op, a);
            if (!x.ok) qFatal("%s: %s", qPrintable(taskbook::opKey(op)), qPrintable(taskbook::reasonKey(x.reason)));
        }
        static OpArgs judged(const char *g, Verdict v)
        {
            OpArgs a;
            a.commit = A;
            a.gate = QString::fromLatin1(g);
            a.verdict = v;
            return a;
        }
        static OpArgs commit()
        {
            OpArgs a;
            a.commit = A;
            return a;
        }
        TaskRef task(State s)
        {
            const taskbook::Result r = book.assign(h(), Caller::session("c1"), "w1", "Titel", {});
            if (!r.ok) qFatal("assign");
            const TaskRef ref = r.task.ref;
            if (s == State::Assigned) return ref;
            must("w1", ref, Op::Start);
            must("w1", ref, Op::Submit, commit());
            if (s == State::InReview) return ref;
            if (s == State::Rework) { must("t1", ref, Op::Verdict, judged("test", Verdict::Flagged)); return ref; }
            must("t1", ref, Op::Verdict, judged("test", Verdict::Passed));
            must("r1", ref, Op::Verdict, judged("review:intern", Verdict::Passed));
            if (s == State::Approved) return ref;
            must("m1", ref, Op::ApproveRelease, commit());
            return ref;
        }
        QVariantMap plan(const QVariantMap &c) const { return setup.planChange("P1", c); }
        /// Vorschau, dann Handgriff; prüft, dass die Zahlen genau das vorhersagten, was geschah.
        QVariantMap run(const QVariantMap &c)
        {
            const taskbook::Book old = book.book();
            const QVariantMap r = plan(c);
            if (!r.value("ok").toBool()) qFatal("plan: %s", qPrintable(r.value("error").toString()));
            notices.clear();
            const QVariantMap did = setup.applyChange("P1", c, r.value("confirm").toString(), r.value("severe").toBool());
            if (!did.value("ok").toBool()) qFatal("apply: %s", qPrintable(did.value("error").toString()));
            int review = 0, rework = 0, approved = 0;
            for (const taskbook::Task &t : old.tasks()) {
                const State now = state(t.ref);
                if (now == t.state) continue;
                review += now == State::InReview;
                rework += now == State::Rework;
                approved += now == State::Approved;
            }
            if (review != r.value("backToReview").toInt() || rework != r.value("backToRework").toInt()
                || approved != r.value("approvedNow").toInt())
                qFatal("Vorschau weicht von der Wirkung ab: %d/%d/%d", review, rework, approved);
            return r;
        }
        bool told(const char *to, const char *kind, const TaskRef &ref) const
        {
            return std::any_of(notices.cbegin(), notices.cend(), [&](const taskbook::Notice &n) {
                return n.toUid == QLatin1String(to) && n.kind == QLatin1String(kind) && n.ref == ref;
            });
        }
    };

private slots:
    void settingsDescribeTheProject()
    {
        Rig rig;
        const QVariantMap s = rig.setup.settings("P1");
        QVERIFY(s.value("ok").toBool());
        QCOMPARE(s.value("project").toString(), QStringLiteral("Alpha"));
        const QVariantList g = s.value("gates").toList();
        QCOMPARE(g.size(), 2);
        QCOMPARE(g.at(0).toMap().value("kind").toString(), QStringLiteral("test"));
        QCOMPARE(g.at(1).toMap().value("key").toString(), gatehelp::id("P1", "review:intern"));
        QCOMPARE(g.at(1).toMap().value("judges").toInt(), 1);
        const QVariantList pr = s.value("profiles").toList();
        QCOMPARE(pr.at(0).toMap().value("usedByGate").toBool(), true);
        QCOMPARE(pr.at(1).toMap().value("usedByGate").toBool(), false);
        QCOMPARE(pr.at(1).toMap().value("reviewers").toInt(), 1);   // der an der Familie
        QCOMPARE(s.value("sessions").toInt(), 4);
        QCOMPARE(s.value("maxSessions").toInt(), 0);
        QCOMPARE(s.value("release").toString(), QStringLiteral("next-higher"));
        QVERIFY(s.value("findings").toStringList().isEmpty());
        QVERIFY(s.value("suggestion").toMap().isEmpty());   // es gibt schon eine Kette
        QVERIFY(!rig.setup.settings("P0").value("ok").toBool());

        Hierarchy h = rig.h();
        Project p = rig.p();
        p.gates << Gate{GateKind::Review, "weg"} << Gate{GateKind::Test, {}, "neu", "test"};
        p.maxSessions = 3;
        h.upsertProject(gatehelp::old(p));
        h.setMembership({"r1", {NodeKind::Project, "P1"}, Role::Reviewer, "fort"});
        rig.store.replace(h);
        QCOMPARE(rig.setup.settings("P1").value("findings").toStringList().size(), 4);
    }

    /// P2: Ein Projekt ohne Prüfkette bekommt den Vorschlag „Test und Review“, mit einem Klick.
    void suggestionForAnEmptyChain()
    {
        Rig rig;
        rig.run(chain({}));
        QVariantMap s = rig.setup.settings("P1").value("suggestion").toMap();
        QCOMPARE(s.value("label").toString(), QStringLiteral("Test und Review"));
        QCOMPARE(s.value("testers").toInt(), 1);
        QCOMPARE(s.value("reviewers").toInt(), 2);
        QVERIFY(s.value("staffed").toBool() && s.value("hint").toString().isEmpty());
        rig.store.clearMembership("t1");
        s = rig.setup.settings("P1").value("suggestion").toMap();
        QVERIFY(!s.value("staffed").toBool() && s.value("hint").toString().contains(QStringLiteral("Tester")));
        const QVariantMap plan = rig.run(s.value("change").toMap());
        QVERIFY(plan.value("text").toString().contains(QStringLiteral("Für den Prüfschritt „Test“ gibt es noch keinen Prüfer")));
        QCOMPARE(gatehelp::shape(rig.p().gates), (QStringList{"test", "review"}));
        QVERIFY(rig.setup.settings("P1").value("suggestion").toMap().isEmpty());
    }

    void newGateTakesBackWhatWasApproved()
    {
        Rig rig;
        const TaskRef approved = rig.task(State::Approved), released = rig.task(State::ReleaseApproved);
        const TaskRef open = rig.task(State::InReview);
        const QVariantMap r = rig.run(chain({gate("test"), gate("review", "intern"), gate("review", "extern")}));
        QCOMPARE(r.value("backToReview").toInt(), 2);
        QVERIFY(r.value("needsConfirm").toBool() && !r.value("severe").toBool());
        QVERIFY(r.value("text").toString().contains(QStringLiteral("A-1 „Titel“, A-2 „Titel“")));
        QCOMPARE(r.value("gatesUnstaffed").toInt(), 0);   // rf an der Familie
        QVERIFY(!rig.book.book().find(released)->release);
        QVERIFY(rig.told("rf", "review-requested", approved));
        QCOMPARE(rig.state(open), State::InReview);
    }

    /// PS-1: Fällt das Tor weg, das beanstandet hat, ist der Auftrag ohne Nachbesserung frei.
    void droppedGateFreesAFlaggedTask()
    {
        Rig rig;
        const TaskRef flagged = rig.task(State::Rework);   // Test beanstandet, Review noch nicht an der Reihe
        const TaskRef both = rig.task(State::InReview);
        rig.must("t1", both, Op::Verdict, Rig::judged("test", Verdict::Passed));
        rig.must("r1", both, Op::Verdict, Rig::judged("review:intern", Verdict::Flagged));
        const QVariantMap r = rig.run(chain({gate("test")}));
        QCOMPARE(r.value("approvedNow").toInt(), 1);
        QCOMPARE(r.value("flagsDropped").toInt(), 1);
        QVERIFY(r.value("severe").toBool() && r.value("needsConfirm").toBool());
        QVERIFY(r.value("text").toString().contains(QStringLiteral("Sind sofort freigegeben: 1 (A-2 „Titel“)")));
        QCOMPARE(rig.state(both), State::Approved);
        QCOMPARE(rig.state(flagged), State::Rework);   // der Test ist weiter beanstandet

        // Kommt ein solcher Schritt wieder, ist es ein neuer: Das alte Urteil lebt nicht auf.
        const QVariantMap back = rig.run(chain({gate("test"), gate("review", "intern")}));
        QCOMPARE(back.value("backToReview").toInt(), 1);
        QCOMPARE(rig.state(both), State::InReview);
        QVERIFY(rig.told("r1", "review-requested", both) && rig.told("c1", "gates-changed", both));
    }

    /// Fällt das Tor weg, zu dem eine Ausnahme erbeten ist, sagt es die Rückfrage.
    void droppedGateSettlesARequest()
    {
        Rig rig;
        const TaskRef asked = rig.task(State::InReview);
        OpArgs a;
        a.gate = QStringLiteral("review:intern");
        a.text = QStringLiteral("eilt");
        rig.must("w1", asked, Op::RequestException, a);
        const QVariantMap r = rig.plan(chain({gate("test")}));
        QCOMPARE(r.value("requestsDropped").toInt(), 1);
        QVERIFY(r.value("needsConfirm").toBool() && !r.value("severe").toBool());
        QVERIFY(r.value("text").toString().contains(QStringLiteral("erbetene Ausnahme, die sich damit erledigt: 1 (A-1 „Titel“)")));
        QCOMPARE(rig.plan(chain({gate("review", "intern")})).value("requestsDropped").toInt(), 0);
    }

    void emptyChainIsSevereEvenWithoutTasks()
    {
        Rig rig;
        QVariantMap r = rig.plan(chain({}));
        QVERIFY(r.value("severe").toBool() && r.value("needsConfirm").toBool());
        QVERIFY(r.value("text").toString().contains(QStringLiteral("Prüfkette ist danach leer")));
        const TaskRef open = rig.task(State::InReview);
        r = rig.run(chain({}));
        QCOMPARE(r.value("approvedNow").toInt(), 1);
        QCOMPARE(rig.state(open), State::Approved);
    }

    /// PS-2: Ein umbenanntes Prüfprofil ist ein neues Tor; die Urteile gehen nicht mit.
    void renamedProfileIsANewGate()
    {
        Rig rig;
        const TaskRef approved = rig.task(State::Approved);
        const QVariantMap change{{"profiles", QStringList{"innen", "extern"}},
                                 {"gates", QVariantList{gate("test"), gate("review", "innen")}}};
        const QVariantMap r = rig.run(change);
        QCOMPARE(r.value("verdictsUnused").toInt(), 1);
        QCOMPARE(r.value("backToReview").toInt(), 1);
        QCOMPARE(r.value("gatesUnstaffed").toInt(), 1);   // r1 trägt noch „intern“
        const QString text = r.value("text").toString();
        QVERIFY2(text.contains(QStringLiteral("„intern“ fällt weg, Reviewer tragen es noch: 1")), qPrintable(text));
        QVERIFY(text.contains(QStringLiteral("Für den Prüfschritt „Review innen“ gibt es noch keinen Prüfer")));
        // Heißt es wieder wie vorher, ist es wieder ein neuer Schritt; das alte Urteil zählt nicht.
        const QVariantMap again = rig.run({{"profiles", QStringList{"intern", "extern"}},
                                           {"gates", QVariantList{gate("test"), gate("review", "intern")}}});
        QCOMPARE(again.value("approvedNow").toInt(), 0);
        QCOMPARE(rig.state(approved), State::InReview);
    }

    /// M3: Mehrere gleichartige Schritte kann dieser Weg nicht unterscheiden; er lehnt ab, statt den
    /// falschen zu treffen. Was die Kette nicht berührt, geht weiter.
    void alikeStepsAreRefusedNotGuessed()
    {
        Rig rig;
        Project p = rig.p();
        p.gates = {Gate{GateKind::Test, {}, "u", "Unit"}, Gate{GateKind::Test, {}, "g", "Gerät"}, Gate{GateKind::Review, "intern", "s", "Lesen"}};
        QVERIFY(rig.store.upsertProject(p));
        const QVariantMap r = rig.plan(chain({gate("test"), gate("review", "intern")}));
        QVERIFY(!r.value("ok").toBool());
        QVERIFY2(r.value("error").toString().contains(QStringLiteral("mehrere gleichartige")), qPrintable(r.value("error").toString()));
        rig.run({{"maxSessions", 5}});
        QCOMPARE(rig.p().gates, p.gates);
    }

    void orderAndLimitNeedNoConfirmation()
    {
        Rig rig;
        rig.task(State::Approved);
        rig.task(State::Rework);
        const QVariantMap r = rig.run(chain({gate("review", "intern"), gate("test")}));
        QVERIFY(!r.value("needsConfirm").toBool() && !r.value("severe").toBool());
        QVERIFY(r.value("text").toString().contains(QStringLiteral("nicht betroffen")));
        const QVariantMap m = rig.run({{"maxSessions", 2}});
        QVERIFY(!m.value("needsConfirm").toBool());
        QVERIFY(m.value("text").toString().contains(QStringLiteral("schon 4 Sitzungen")));
        QCOMPARE(rig.p().maxSessions, 2);
        QCOMPARE(rig.h().memberships().size(), 6);   // geschlossen wird keine
    }

    /// Ändert sich nur die Auslieferungsregel, erfährt die neue Stelle, was auf sie wartet.
    void releaseRuleTellsTheNewApprover()
    {
        Rig rig(ReleaseRule::HumanOnly);
        const TaskRef approved = rig.task(State::Approved), open = rig.task(State::InReview);
        const QVariantMap r = rig.run({{"release", "next-higher"}});
        QVERIFY(r.value("severe").toBool());
        QCOMPARE(r.value("releaseChanged").toInt(), 2);
        QVERIFY(rig.told("m1", "approved", approved));
        QVERIFY(!rig.told("m1", "approved", open));
        QCOMPARE(rig.notices.size(), 1);
        QCOMPARE(rig.state(approved), State::Approved);
        // Eine andere Änderung danach wiederholt nichts.
        rig.run({{"maxSessions", 9}});
        QVERIFY(rig.notices.isEmpty());
        // Zurück: weniger Rechte, nicht „severe“; eine erteilte Freigabe bleibt.
        const TaskRef granted = rig.task(State::ReleaseApproved);
        const QVariantMap back = rig.run({{"release", "human-only"}});
        QVERIFY(!back.value("severe").toBool() && back.value("needsConfirm").toBool());
        QCOMPARE(back.value("releaseChanged").toInt(), 2);
        QCOMPARE(rig.state(granted), State::ReleaseApproved);
        QVERIFY(rig.notices.isEmpty());
    }

    void refusals_data()
    {
        QTest::addColumn<QVariantMap>("change");
        const auto profiles = [](const QStringList &l) { return QVariantMap{{"profiles", l}}; };
        QTest::newRow("same gate twice") << chain({gate("test"), gate("test")});
        QTest::newRow("unknown profile") << chain({gate("review", "nirgends")});
        QTest::newRow("profile still used") << profiles({"extern"});
        QTest::newRow("empty profile") << profiles({"intern", " "});
        QTest::newRow("profile twice") << profiles({"intern", "Intern"});
        QTest::newRow("control character") << profiles({"intern", QStringLiteral("a\nb")});
        QTest::newRow("control character in a gate") << chain({gate("test", "a\nb")});
        QTest::newRow("limit below zero") << QVariantMap{{"maxSessions", -1}};
        QTest::newRow("limit too high") << QVariantMap{{"maxSessions", 4097}};
        QTest::newRow("limit with a fraction") << QVariantMap{{"maxSessions", 1.5}};
        QTest::newRow("limit is not a number") << QVariantMap{{"maxSessions", "viel"}};
        QTest::newRow("limit is NaN") << QVariantMap{{"maxSessions", qQNaN()}};
        QTest::newRow("unknown rule") << QVariantMap{{"release", "anyone"}};
        QTest::newRow("unknown gate kind") << chain({gate("audit")});
        QTest::newRow("unknown field") << QVariantMap{{"gate", QVariantList{}}};
        QTest::newRow("chain is not a list") << QVariantMap{{"gates", 3}};
        QTest::newRow("nothing") << QVariantMap{};
        QTest::newRow("nothing new") << QVariantMap{{"release", "next-higher"}};
    }
    void refusals()
    {
        QFETCH(QVariantMap, change);
        Rig rig;
        const Hierarchy before = rig.h();
        const QVariantMap r = rig.plan(change);
        QVERIFY(!r.value("ok").toBool());
        QVERIFY(!r.value("error").toString().isEmpty());
        QVERIFY(!rig.setup.applyChange("P1", change, "x").value("ok").toBool());
        QCOMPARE(rig.h(), before);
    }

    /// Zwei Test-Tore mit verschiedener Beschriftung sind zwei Tore, über beide urteilt jeder Tester.
    void labelledTestGates()
    {
        Rig rig;
        const TaskRef open = rig.task(State::InReview);
        rig.run(chain({gate("test", "Einheit"), gate("test", "Ende")}));
        for (const QVariant &g : rig.setup.settings("P1").value("gates").toList()) QCOMPARE(g.toMap().value("judges").toInt(), 1);
        rig.must("t1", open, Op::Verdict, Rig::judged("test:Einheit", Verdict::Passed));
        QCOMPARE(rig.state(open), State::InReview);
        rig.must("t1", open, Op::Verdict, Rig::judged("test:Ende", Verdict::Passed));
        QCOMPARE(rig.state(open), State::Approved);
    }

    /// Ein alter Befund an der Prüfkette hält eine andere Einstellung nicht auf.
    void oldFindingDoesNotBlockTheLimit()
    {
        Rig rig;
        Hierarchy h = rig.h();
        Project p = rig.p();
        p.gates << Gate{GateKind::Review, "weg"};
        h.upsertProject(gatehelp::old(p));
        rig.store.replace(h);
        QVERIFY(rig.plan({{"maxSessions", 9}}).value("ok").toBool());
        QVERIFY(!rig.plan({{"profiles", QStringList{"intern"}}}).value("ok").toBool());
    }

    void confirmationHoldsForWhatWasShown()
    {
        Rig rig;
        const QVariantMap change = chain({gate("test")});
        const Hierarchy before = rig.h();
        QString seen = rig.plan(change).value("confirm").toString();
        QCOMPARE(rig.h(), before);   // Fragen ändert nichts
        QVERIFY(!rig.setup.applyChange("P1", change, {}).value("ok").toBool());
        QVERIFY(!rig.setup.applyChange("P1", chain({}), seen).value("ok").toBool());
        // Dieselbe Rückfrage, aber eine andere Änderung (Name eines Profils): gilt nicht.
        const QVariantMap one{{"profiles", QStringList{"intern", "extern", "x"}}}, two{{"profiles", QStringList{"intern", "extern", "y"}}};
        QVERIFY(!rig.setup.applyChange("P1", two, rig.plan(one).value("confirm").toString()).value("ok").toBool());
        // Ein Auftrag ändert seinen Zustand.
        const TaskRef open = rig.task(State::InReview);
        rig.must("t1", open, Op::Verdict, Rig::judged("test", Verdict::Passed));
        QVERIFY(!rig.setup.applyChange("P1", change, seen).value("ok").toBool());
        // Auch, wenn der Text derselbe bliebe: Der Auftrag ist inzwischen freigegeben.
        const QVariantMap human{{"release", "human-only"}};
        const TaskRef moving = rig.task(State::InReview);
        rig.must("t1", moving, Op::Verdict, Rig::judged("test", Verdict::Passed));
        const QVariantMap first = rig.plan(human);
        rig.must("r1", moving, Op::Verdict, Rig::judged("review:intern", Verdict::Passed));
        QCOMPARE(rig.plan(human).value("text"), first.value("text"));
        QVERIFY(!rig.setup.applyChange("P1", human, first.value("confirm").toString()).value("ok").toBool());
        // Der Aufbau ändert sich und kehrt zurück.
        seen = rig.plan(change).value("confirm").toString();
        const Hierarchy same = rig.h();
        rig.store.clearMembership("t1");
        rig.store.replace(same);
        const QVariantMap stale = rig.setup.applyChange("P1", change, seen);
        QVERIFY(!stale.value("ok").toBool() && stale.value("error").toString().contains(QStringLiteral("noch einmal")));
        QCOMPARE(rig.h(), before);
        rig.run(change);
        QCOMPARE(rig.state(open), State::Approved);
    }

    /// Z8: Bei schweren Folgen genügt der Schlüssel nicht; der Aufrufer sagt ausdrücklich, dass der
    /// Mensch sie bestätigt hat. Sonst geht ein Aufruf ohne diese Angabe wie bisher.
    void severeNeedsAnExplicitWord()
    {
        Rig rig;
        const auto apply = [&](const QVariantMap &c, auto... more) {
            return rig.setup.applyChange("P1", c, rig.plan(c).value("confirm").toString(), more...);
        };
        const Hierarchy before = rig.h();
        QVERIFY(rig.plan(chain({})).value("severe").toBool());
        QVariantMap r = apply(chain({}));
        QVERIFY(!r.value("ok").toBool() && r.value("error").toString().contains(QStringLiteral("ausdrücklich")));
        QVERIFY(!apply(chain({}), false).value("ok").toBool());
        QCOMPARE(rig.h(), before);
        QVERIFY(!rig.setup.applyChange("P1", chain({}), "falsch", true).value("ok").toBool());   // ersetzt den Schlüssel nicht
        QCOMPARE(rig.h(), before);
        QVERIFY(apply({{"maxSessions", 9}}).value("ok").toBool());
        QVERIFY(apply(chain({}), true).value("ok").toBool());
        QVERIFY(rig.p().gates.isEmpty());
    }

    void doneMeansSaved()
    {
        Rig rig;
        const TaskRef approved = rig.task(State::Approved);
        const QVariantMap change = chain({gate("test"), gate("review", "intern"), gate("review")});
        const QString confirm = rig.plan(change).value("confirm").toString();
        const Hierarchy before = rig.h();
        rig.store.setWriterForTest([](const QString &, const QByteArray &, QString *why) {
            if (why) *why = QStringLiteral("Platte voll");
            return false;
        });
        const QVariantMap r = rig.setup.applyChange("P1", change, confirm);
        QVERIFY(!r.value("ok").toBool() && r.value("error").toString().contains("Platte voll"));
        QCOMPARE(rig.h(), before);
        QCOMPARE(rig.state(approved), State::Approved);
        rig.store.setWriterForTest(nullptr);
        QVERIFY(rig.setup.applyChange("P1", change, confirm).value("ok").toBool());
        HierarchyStore again(rig.store.filePath());
        again.load();
        QCOMPARE(again.hierarchy(), rig.h());
    }

    /// Nimmt das Buch nichts an, ändert sich keine Kette; die Höchstzahl braucht es nicht.
    void bookThatTakesNothing()
    {
        Rig rig;
        rig.book.setWriterForTest([](const QString &, const QByteArray &, QString *why) {
            if (why) *why = QStringLiteral("Platte voll");
            return false;
        });
        QVERIFY(rig.book.assign(rig.h(), Caller::session("c1"), "w1", "x", {}).ok);
        QVERIFY(!rig.book.acceptsChanges());
        for (const QVariantMap &c : {chain({gate("test")}), QVariantMap{{"release", "human-only"}}}) {
            const QVariantMap r = rig.plan(c);
            QVERIFY(!r.value("ok").toBool() && r.value("error").toString().contains("Platte voll"));
        }
        QVERIFY(rig.plan({{"maxSessions", 9}}).value("ok").toBool());
    }

    void longListNamesTheFirst()
    {
        Rig rig;
        for (int i = 0; i < 10; ++i) rig.task(State::InReview);
        const QString text = rig.plan(chain({})).value("text").toString();
        QVERIFY2(text.contains(QStringLiteral("Sind sofort freigegeben: 10 (A-1 ")) && text.contains(QStringLiteral("und 2 weitere)")),
                 qPrintable(text));
        QVERIFY(!text.contains(QStringLiteral("A-9")));
        for (const char *uid : {"c1", "w1", "t1", "r1"}) QVERIFY(!text.contains(QLatin1String(uid)));
    }

    /// R2-9: Mit dem Projekt enden seine Aufträge; beide Seiten erfahren es, keiner bleibt ohne Projekt.
    void removingAProjectWithdrawsItsTasks()
    {
        Rig rig;
        const TaskRef open = rig.task(State::InReview), granted = rig.task(State::ReleaseApproved);
        const taskbook::Result fam = rig.book.assign(rig.h(), Caller::session("m1"), "c1", "Ganzes", {});
        QVERIFY(fam.ok);
        const taskbook::Result part = rig.book.assign(rig.h(), Caller::session("c1"), "w1", "Teil", {}, {}, fam.task.ref);
        QVERIFY(part.ok);
        const TaskRef closed = rig.task(State::Assigned);
        rig.must("c1", closed, Op::Withdraw);
        Hierarchy h = rig.h();   // ein zweites Projekt bleibt unberührt
        Project other = rig.p();
        other.id = other.name = other.shortName = QStringLiteral("P2");
        h.upsertProject(gatehelp::old(other));
        h.setMembership({"c2", {NodeKind::Project, "P2"}, Role::Coordinator, {}});
        h.setMembership({"w2", {NodeKind::Project, "P2"}, Role::Worker, {}});
        rig.store.replace(h);
        const TaskRef elsewhere = rig.book.assign(rig.h(), Caller::session("c2"), "w2", "Woanders", {}).task.ref;

        const QVariantMap plan = rig.setup.planRemove("P1");
        QVERIFY2(plan.value("ok").toBool(), qPrintable(plan.value("error").toString()));
        QCOMPARE(plan.value("openTasks").toInt(), 3);
        QCOMPARE(plan.value("familyTasks").toInt(), 1);
        QCOMPARE(plan.value("sessions").toInt(), 4);
        const QString text = plan.value("text").toString();
        QVERIFY2(text.contains(QStringLiteral("„Teil“")) && text.contains(QStringLiteral("„Ganzes“")) && !text.contains(QStringLiteral("Woanders")), qPrintable(text));
        // Nur, was der Mensch gesehen hat.
        QVERIFY(!rig.setup.removeProject("P1", {}).value("ok").toBool());
        rig.must("c1", part.task.ref, Op::Withdraw);
        QVERIFY(!rig.setup.removeProject("P1", plan.value("confirm").toString()).value("ok").toBool());
        QVERIFY(rig.h().project("P1"));

        rig.notices.clear();
        rig.book.setSaveDelayMs(60000);   // gespeichert ist es trotzdem gleich
        QVERIFY(rig.setup.removeProject("P1", rig.setup.planRemove("P1").value("confirm").toString()).value("ok").toBool());
        QVERIFY(!rig.h().project("P1") && rig.h().project("P2"));
        QVERIFY(!rig.h().membershipOf("w1"));
        for (const TaskRef &r : {open, granted, fam.task.ref}) {
            QCOMPARE(rig.state(r), State::Withdrawn);
            QCOMPARE(rig.book.book().find(r)->history.last().detail, QStringLiteral("Projekt gelöscht"));
        }
        QCOMPARE(rig.state(elsewhere), State::Assigned);
        QVERIFY(rig.told("w1", "closed", open) && rig.told("c1", "closed", open));
        QVERIFY(rig.told("m1", "closed", fam.task.ref) && rig.told("c1", "closed", fam.task.ref));
        for (const taskbook::Notice &n : std::as_const(rig.notices)) QVERIFY(n.final);
        for (const taskbook::Task &t : rig.book.book().tasks())
            QVERIFY(taskbook::isClosed(t.state) || rig.h().project(t.projectId));
        // Gespeichert: Nach einem Neustart steht nichts ohne Projekt da.
        TaskBookStore again(rig.book.filePath());
        again.load();
        QCOMPARE(again.book().openCount(), 1);
        QVERIFY(!rig.setup.planRemove("P1").value("ok").toBool());
    }

    /// Lässt sich etwas nicht speichern, bleibt alles; ein leerer Aufbau beim Start zieht nichts zurück.
    void removingFailsWhole()
    {
        Rig rig;
        const TaskRef open = rig.task(State::InReview);
        const QString confirm = rig.setup.planRemove("P1").value("confirm").toString();
        rig.store.setWriterForTest([](const QString &, const QByteArray &, QString *) { return false; });
        QVERIFY(!rig.setup.removeProject("P1", confirm).value("ok").toBool());
        QVERIFY(rig.h().project("P1"));
        QCOMPARE(rig.state(open), State::InReview);
        rig.store.setWriterForTest(nullptr);
        HierarchyStore empty(rig.dir.filePath(QStringLiteral("fehlt.json")));
        empty.load();
        TaskBookStore again(rig.book.filePath());
        again.load();
        again.followHierarchy(&empty);
        QVERIFY(empty.upsertFamily({"F9", "Neu"}));   // auch die nächste Änderung nicht
        QCOMPARE(again.book().find(open)->state, State::InReview);
        // Nimmt das Buch nichts an, bleibt auch das Projekt.
        rig.book.setWriterForTest([](const QString &, const QByteArray &, QString *) { return false; });
        QVERIFY(rig.book.assign(rig.h(), Caller::session("c1"), "w1", "x", {}).ok);
        QVERIFY(!rig.setup.planRemove("P1").value("ok").toBool());
    }

    /// Der Dialog ruft aus QML: verschachtelte Objekte und Listen kommen richtig an.
    void callFromQml()
    {
        Rig rig;
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("setup", &rig.setup);
        QQmlComponent c(&engine);
        c.setData(R"(import QtQml
QtObject {
    readonly property var change: ({ gates: [{ kind: "test", profile: "" }, { kind: "review", profile: "neu" }],
                                     profiles: ["intern", "neu"], maxSessions: 7, release: "human-only" })
    readonly property var plan: setup.planChange("P1", change)
    readonly property bool done: setup.applyChange("P1", change, plan.confirm).ok
    readonly property var kinds: setup.settings("P1").gates.map(g => g.key)
})", {});
        std::unique_ptr<QObject> o(c.create());
        QVERIFY2(o, qPrintable(c.errorString()));
        const QVariantMap plan = o->property("plan").toMap();
        QVERIFY2(plan.value("ok").toBool(), qPrintable(plan.value("error").toString()));
        QVERIFY(o->property("done").toBool());
        QCOMPARE(rig.p().maxSessions, 7);
        QCOMPARE(rig.p().release, ReleaseRule::HumanOnly);
        QCOMPARE(rig.p().reviewProfiles, (QStringList{"intern", "neu"}));
        QCOMPARE(gatehelp::shape(rig.p().gates).last(), QStringLiteral("review:neu"));
    }
};

}  // namespace qtmux

QTEST_GUILESS_MAIN(qtmux::TestProjectSettingsSetup)
#include "tst_projectsettingssetup.moc"
