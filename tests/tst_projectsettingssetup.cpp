#include <QtTest>
#include "gate_helpers.h"
#include "TestSpeaks.h"
#include <QTemporaryDir>

#include "HierarchyStore.h"
#include "ProjectSettingsSetup.h"
#include "TaskBookStore.h"

/// Projekt löschen (QTMUX-170): Geschehen darf nur, was der Mensch gesehen hat und was gespeichert ist. Die
/// Einstellungen prüft tst_projectsettingsdraft.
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
}  // namespace

class TestProjectSettingsSetup : public QObject {
    Q_OBJECT

    /// P1 in F1 mit den Prüfschritten Test und Review intern; m1 über c1 über w1; t1, r1 prüfen am Projekt,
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
        bool told(const char *to, const char *kind, const TaskRef &ref) const
        {
            return std::any_of(notices.cbegin(), notices.cend(), [&](const taskbook::Notice &n) {
                return n.toUid == QLatin1String(to) && n.kind == QLatin1String(kind) && n.ref == ref;
            });
        }
    };

private slots:
    void longListNamesTheFirst()
    {
        Rig rig;
        for (int i = 0; i < 10; ++i) rig.task(State::InReview);
        const QString text = rig.setup.planRemove("P1").value("text").toString();
        QVERIFY2(text.contains(QStringLiteral("zurückgezogen: 10 (A-1 ")) && text.contains(QStringLiteral("und 2 weitere)")),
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

};

}  // namespace qtmux

QTEST_GUILESS_MAIN(qtmux::TestProjectSettingsSetup)
#include "tst_projectsettingssetup.moc"
