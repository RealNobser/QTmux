#include <QtTest>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "Hierarchy.h"
#include "TaskBook.h"
#include "gate_helpers.h"

using namespace qtmux;
using namespace qtmux::hierarchy;
using namespace qtmux::taskbook;
using qtmux::roleaccess::Caller;

/// Auftragsbuch an der Familie (QTMUX-170, Stufe 5), ohne Platte.
///
///   Familie F1 ── m1 Meta-Coordinator, rf Reviewer „intern“, rx Reviewer „extern“,
///   │             tf Tester, nf ohne Rolle
///     ├─ P1 (Tore: test, review:intern; nächsthöhere Stelle) ── c1, w1, r1 Reviewer „intern“
///     └─ P2 (Tor: test; nur der Mensch) ── c2, w2
///   Familie F2 ── m2 Meta-Coordinator, r9 Reviewer „intern“, t9 Tester
///     └─ P4 (Tore: test, review:intern; nächsthöhere Stelle) ── c4, w4
///   P3 ohne Familie (Tor: test; nächsthöhere Stelle) ── c3, w3; kein Tester
///   Familie F3 ohne Meta-Coordinator └─ P5 (keine Tore; nächsthöhere Stelle) ── c5, w5
///
/// 🔑 Erwartungen als eigene Listen, nicht aus `whoMay` abgeleitet.
class TestTaskBookFamily : public QObject {
    Q_OBJECT

    static constexpr qint64 kT0 = 1'800'000'000'000;
    const QString A = QStringLiteral("aaaaaaa1111");
    const QString B = QStringLiteral("bbbbbbb2222");

    static Project project(const QString &id, const QString &family, QList<Gate> gates, ReleaseRule rule)
    {
        Project p;
        p.id = id;
        p.name = QStringLiteral("Projekt ") + id;
        p.shortName = id;
        p.familyId = family;
        p.gates = gates;
        p.reviewProfiles = {QStringLiteral("intern"), QStringLiteral("extern")};
        p.release = rule;
        return p;
    }
    static Gate test() { return Gate{GateKind::Test, {}}; }
    static Gate intern() { return Gate{GateKind::Review, QStringLiteral("intern")}; }
    static Membership at(const char *uid, NodeKind k, const char *node, Role r, const QString &profile = {})
    {
        return Membership{QString::fromLatin1(uid), NodeRef{k, QString::fromLatin1(node)}, r, profile};
    }
    static Hierarchy fixture()
    {
        Hierarchy h;
        h.upsertFamily({"F1", "Familie Eins"});
        h.upsertFamily({"F2", "Familie Zwei"});
        h.upsertFamily({"F3", "Familie Drei"});
        h.upsertProject(gatehelp::old(project("P1", "F1", {test(), intern()}, ReleaseRule::NextHigher)));
        h.upsertProject(gatehelp::old(project("P2", "F1", {test()}, ReleaseRule::HumanOnly)));
        h.upsertProject(gatehelp::old(project("P3", {}, {test()}, ReleaseRule::NextHigher)));
        h.upsertProject(gatehelp::old(project("P4", "F2", {test(), intern()}, ReleaseRule::NextHigher)));
        h.upsertProject(gatehelp::old(project("P5", "F3", {}, ReleaseRule::NextHigher)));
        const auto P = NodeKind::Project, F = NodeKind::Family;
        for (const Membership &m :
             {at("m1", F, "F1", Role::MetaCoordinator), at("rf", F, "F1", Role::Reviewer, "intern"),
              at("rx", F, "F1", Role::Reviewer, "extern"), at("tf", F, "F1", Role::Tester),
              at("nf", F, "F1", Role::None), at("c1", P, "P1", Role::Coordinator), at("w1", P, "P1", Role::Worker),
              at("r1", P, "P1", Role::Reviewer, "intern"), at("c2", P, "P2", Role::Coordinator),
              at("w2", P, "P2", Role::Worker), at("m2", F, "F2", Role::MetaCoordinator),
              at("r9", F, "F2", Role::Reviewer, "intern"), at("t9", F, "F2", Role::Tester),
              at("c4", P, "P4", Role::Coordinator), at("w4", P, "P4", Role::Worker),
              at("c3", P, "P3", Role::Coordinator), at("w3", P, "P3", Role::Worker),
              at("c5", P, "P5", Role::Coordinator), at("w5", P, "P5", Role::Worker)})
            h.setMembership(m);
        return h;
    }
    static Caller S(const char *uid) { return Caller::session(QString::fromLatin1(uid)); }
    static OpArgs commit(const QString &c) { OpArgs a; a.commit = c; return a; }
    static OpArgs verdict(const QString &gate, const QString &c, Verdict v)
    {
        OpArgs a;
        a.gate = gate;
        a.commit = c;
        a.verdict = v;
        return a;
    }
    /// Vergibt coordinator → worker und meldet Commit A zur Prüfung.
    TaskRef inReview(Book &b, const Hierarchy &h, const char *coordinator, const char *worker)
    {
        const Result r = b.assign(h, S(coordinator), QString::fromLatin1(worker), QStringLiteral("Titel"), {}, kT0);
        if (!r.ok) qFatal("assign: %s", qPrintable(reasonKey(r.reason)));
        if (!b.apply(h, S(worker), r.task.ref, Op::Start, {}, kT0).ok) qFatal("start");
        if (!b.apply(h, S(worker), r.task.ref, Op::Submit, commit(A), kT0).ok) qFatal("submit");
        return r.task.ref;
    }

    /// Die Tests nennen einen Schritt über seinen alten Schlüssel (`gate_helpers.h`).
    static GateState gateState(const Task &t, const QString &key) { return taskbook::gateState(t, gatehelp::id(t.projectId, key)); }
    static QStringList gateJudges(const Hierarchy &h, const Task &t, const QString &key)
    {
        return taskbook::gateJudges(h, t, gatehelp::id(t.projectId, key));
    }

private slots:
    /// Wer über welches Tor urteilen darf: am Projekt ODER an dessen Familie, mit passendem
    /// Prüfprofil; nie aus einer anderen Familie, nie über ein Projekt ohne Familie.
    void verdictTable_data()
    {
        QTest::addColumn<QString>("project");   // Coordinator/Worker des Auftrags: c<n>/w<n>
        QTest::addColumn<QString>("judge");
        QTest::addColumn<QString>("gate");
        QTest::addColumn<QString>("reason");
        QTest::newRow("Tester an der Familie, test") << "1" << "tf" << "test" << "none";
        QTest::newRow("Reviewer an der Familie, review:intern") << "1" << "rf" << "review:intern" << "none";
        QTest::newRow("Reviewer am Projekt, review:intern") << "1" << "r1" << "review:intern" << "none";
        QTest::newRow("Reviewer an der Familie, falsches Profil") << "1" << "rx" << "review:intern" << "not-a-judge";
        QTest::newRow("Reviewer an der Familie, Test-Tor") << "1" << "rf" << "test" << "not-a-judge";
        QTest::newRow("Tester einer anderen Familie") << "1" << "t9" << "test" << "not-on-node";
        QTest::newRow("Reviewer einer anderen Familie") << "1" << "r9" << "review:intern" << "not-on-node";
        QTest::newRow("Tester an der Familie, zweites Projekt") << "2" << "tf" << "test" << "none";
        QTest::newRow("Tester an der Familie, Projekt ohne Familie") << "3" << "tf" << "test" << "not-on-node";
        QTest::newRow("Tester von F2 in F2") << "4" << "t9" << "test" << "none";
        QTest::newRow("Reviewer von F1 in F2") << "4" << "rf" << "review:intern" << "not-on-node";
        QTest::newRow("Meta-Coordinator urteilt nicht") << "1" << "m1" << "test" << "not-a-judge";
        QTest::newRow("ohne Rolle an der Familie") << "1" << "nf" << "test" << "not-member";
    }
    void verdictTable()
    {
        QFETCH(QString, project);
        QFETCH(QString, judge);
        QFETCH(QString, gate);
        QFETCH(QString, reason);
        const Hierarchy h = fixture();
        Book b;
        const TaskRef ref = inReview(b, h, qPrintable("c" + project), qPrintable("w" + project));
        // Vor dem Review steht der Test; hier geht es nur darum, wer darf.
        if (gate != QLatin1String("test")) {
            OpArgs a;
            a.gate = QStringLiteral("test");
            QVERIFY(b.apply(h, Caller::human(), ref, Op::GrantException, a, kT0).ok);
        }
        const Result r = b.apply(h, Caller::session(judge), ref, Op::Verdict, verdict(gate, A, Verdict::Passed), kT0);
        QCOMPARE(reasonKey(r.reason), reason);
        QCOMPARE(reasonKey(whoMay(h, Caller::session(judge), Op::Verdict, *b.find(ref), gate)), reason);
    }

    /// Wann ein Tor besetzt ist und wer zuständig ist (B2: jeder passende, ein Urteil genügt).
    void gateJudgesAndOneVerdictSuffices()
    {
        const Hierarchy h = fixture();
        Book b;
        const TaskRef p1 = inReview(b, h, "c1", "w1");
        const Task &t1 = *b.find(p1);
        QCOMPARE(gateJudges(h, t1, "test"), QStringList{"tf"});
        QCOMPARE(gateJudges(h, t1, "review:intern"), (QStringList{"r1", "rf"}));
        QCOMPARE(gateJudges(h, t1, "review:extern"), QStringList{});   // nicht in der Kette
        // P3 (ohne Familie, kein Tester): Tor unbesetzt.
        const TaskRef p3 = inReview(b, h, "c3", "w3");
        QCOMPARE(gateJudges(h, *b.find(p3), "test"), QStringList{});
        // P4: nur die eigene Familie.
        const TaskRef p4 = inReview(b, h, "c4", "w4");
        QCOMPARE(gateJudges(h, *b.find(p4), "review:intern"), QStringList{"r9"});
        // Ein Urteil je Tor genügt: tf und rf, nicht auch r1.
        QVERIFY(b.apply(h, S("tf"), p1, Op::Verdict, verdict("test", A, Verdict::Passed), kT0).ok);
        const Result r = b.apply(h, S("rf"), p1, Op::Verdict, verdict("review:intern", A, Verdict::Passed), kT0);
        QVERIFY(r.ok);
        QCOMPARE(r.task.state, State::Approved);
        // Prüfer an der Familie bekommen die Bitte um Prüfung mit.
        Book b2;
        const Result a = b2.assign(h, S("c1"), "w1", "x", {}, kT0);
        QVERIFY(b2.apply(h, S("w1"), a.task.ref, Op::Start, {}, kT0).ok);
        const Result sub = b2.apply(h, S("w1"), a.task.ref, Op::Submit, commit(A), kT0);
        QStringList asked;
        for (const Notice &n : sub.notices)
            if (n.kind == QLatin1String("review-requested")) asked << n.toUid;
        asked.sort();
        QCOMPARE(asked, (QStringList{"tf"}));
    }

    /// Sehen: Prüfer an der Familie sehen die Aufträge der Projekte darin, nicht die einer
    /// anderen Familie; ein Familien-Auftrag gehört seiner Familie.
    void visibility()
    {
        const Hierarchy h = fixture();
        Book b;
        const TaskRef p1 = inReview(b, h, "c1", "w1");
        const TaskRef p2 = inReview(b, h, "c2", "w2");
        const TaskRef p3 = inReview(b, h, "c3", "w3");
        const TaskRef p4 = inReview(b, h, "c4", "w4");
        const Result fam = b.assign(h, S("m1"), "c1", "Familie", {}, kT0);
        QVERIFY(fam.ok);
        struct Row { const char *who; QList<TaskRef> sees; };
        const QList<Row> rows{
            {"m1", {p1, p2, fam.task.ref}}, {"rf", {p1, p2, fam.task.ref}}, {"tf", {p1, p2, fam.task.ref}},
            {"m2", {p4}}, {"r9", {p4}}, {"t9", {p4}}, {"c1", {p1, fam.task.ref}}, {"c3", {p3}},
            {"w1", {p1}}, {"c4", {p4}}, {"nf", {}}};
        for (const Row &row : rows)
            for (const Task &t : b.tasks())
                QVERIFY2(mayView(h, S(row.who), t) == row.sees.contains(t.ref),
                         qPrintable(QStringLiteral("%1 / %2").arg(QString::fromLatin1(row.who), t.label())));
    }

    /// Aufträge an der Familie (B3): vom Meta-Coordinator an Coordinators seiner Familie, ohne
    /// Tore, Auslieferung nur durch den Menschen (B4).
    void familyTasks()
    {
        const Hierarchy h = fixture();
        Book b;
        // Wer an wen.
        QCOMPARE(reasonKey(b.assign(h, S("m1"), "c4", "x", {}, kT0).reason), QStringLiteral("recipient-not-allowed"));
        QCOMPARE(reasonKey(b.assign(h, S("m1"), "c3", "x", {}, kT0).reason), QStringLiteral("recipient-not-allowed"));
        QCOMPARE(reasonKey(b.assign(h, S("m1"), "w1", "x", {}, kT0).reason), QStringLiteral("recipient-not-allowed"));
        QCOMPARE(reasonKey(b.assign(h, S("m1"), "rf", "x", {}, kT0).reason), QStringLiteral("recipient-not-allowed"));
        QCOMPARE(reasonKey(b.assign(h, S("c1"), "c2", "x", {}, kT0).reason), QStringLiteral("recipient-not-allowed"));
        QCOMPARE(reasonKey(b.assign(h, S("c1"), "w4", "x", {}, kT0).reason), QStringLiteral("recipient-not-allowed"));
        QCOMPARE(reasonKey(b.assign(h, S("rf"), "w1", "x", {}, kT0).reason), QStringLiteral("assign-not-permitted"));
        const Result r = b.assign(h, S("m1"), "c1", "Gleicher Stand", {}, kT0);
        QVERIFY(r.ok);
        QVERIFY(isFamilyTask(r.task));
        QCOMPARE(r.task.ref.node, (NodeRef{NodeKind::Family, "F1"}));
        QCOMPARE(r.task.projectId, QStringLiteral("P1"));
        QVERIFY(gatesOf(h, r.task).isEmpty());
        // Keine Tore: mit der Meldung sofort freigegeben (E16); urteilen kann niemand.
        QVERIFY(b.apply(h, S("c1"), r.task.ref, Op::Start, {}, kT0).ok);
        const Result sub = b.apply(h, S("c1"), r.task.ref, Op::Submit, commit(A), kT0);
        QCOMPARE(sub.task.state, State::Approved);
        QCOMPARE(reasonKey(whoMay(h, S("r1"), Op::Verdict, sub.task, "test")), QStringLiteral("not-on-node"));
        // Über dem Meta-Coordinator steht nur der Mensch.
        QCOMPARE(releaseApprovers(h, sub.task).sessions, QStringList{});
        QCOMPARE(reasonKey(b.apply(h, S("m1"), r.task.ref, Op::ApproveRelease, {}, kT0).reason),
                 QStringLiteral("not-release-approver"));
        QVERIFY(b.apply(h, Caller::human(), r.task.ref, Op::ApproveRelease, commit(A), kT0).ok);
        QVERIFY(b.apply(h, S("m1"), r.task.ref, Op::MarkReleased, {}, kT0).ok);
        // Die Rückmeldung geht an den Meta-Coordinator.
        Book b2;
        const Result r2 = b2.assign(h, S("m1"), "c1", "y", {}, kT0);
        QVERIFY(b2.apply(h, S("c1"), r2.task.ref, Op::Start, {}, kT0).ok);
        const Result s2 = b2.apply(h, S("c1"), r2.task.ref, Op::Submit, commit(A), kT0);
        bool toMeta = false;
        for (const Notice &n : s2.notices) toMeta |= n.toUid == QLatin1String("m1");
        QVERIFY(toMeta);
    }

    /// „Gehört zu“: nur ein offener Familien-Auftrag an den Vergebenden.
    void partOf()
    {
        const Hierarchy h = fixture();
        Book b;
        const TaskRef fam = b.assign(h, S("m1"), "c1", "Familie", {}, kT0).task.ref;
        const TaskRef fam2 = b.assign(h, S("m1"), "c2", "Familie 2", {}, kT0).task.ref;
        const Result part = b.assign(h, S("c1"), "w1", "Teil", {}, kT0, {}, fam);
        QVERIFY(part.ok);
        QCOMPARE(*part.task.partOf, fam);
        QCOMPARE(b.partsOf(fam), QList<TaskRef>{part.task.ref});
        const QJsonObject pj = b.taskJson(h, *b.find(part.task.ref));
        QCOMPARE(pj.value("partOf").toObject().value("id").toString(), QStringLiteral("A-1"));
        QCOMPARE(pj.value("partOf").toObject().value("node").toObject().value("kind").toString(), QStringLiteral("family"));
        const QJsonArray parts = b.taskJson(h, *b.find(fam)).value("parts").toArray();
        QCOMPARE(parts.size(), 1);
        QVERIFY(!b.taskJson(h, *b.find(fam2)).contains("parts"));
        // Abgelehnt: fremder Familien-Auftrag, Projekt-Auftrag, unbekannt, der Mensch, abgeschlossen.
        auto refused = [&](const Caller &c, const char *to, const TaskRef &ref) {
            return reasonKey(b.assign(h, c, QString::fromLatin1(to), "x", {}, kT0, {}, ref).reason);
        };
        QCOMPARE(refused(S("c1"), "w1", fam2), QStringLiteral("part-of-not-allowed"));
        QCOMPARE(refused(S("c1"), "w1", part.task.ref), QStringLiteral("part-of-not-allowed"));
        QCOMPARE(refused(S("c1"), "w1", TaskRef{NodeRef{NodeKind::Family, "F1"}, 99}), QStringLiteral("part-of-not-allowed"));
        QCOMPARE(refused(Caller::human(), "w1", fam), QStringLiteral("part-of-not-allowed"));
        QVERIFY(b.apply(h, S("m1"), fam, Op::Withdraw, {}, kT0).ok);
        QCOMPARE(refused(S("c1"), "w1", fam), QStringLiteral("part-of-not-allowed"));
        // Kein Recht hängt am Verweis: Der Teil läuft durch die Kette seines Projekts.
        QCOMPARE(gatesOf(h, *b.find(part.task.ref)).size(), 2);
    }

    /// K5-4: Ein Familien-Auftrag ist erst fertig, wenn jeder Teil ausgeliefert oder zurückgezogen
    /// ist; geprüft bei jeder Meldung auf dem Weg dorthin. Ohne Teile geht es sofort.
    void familyTaskWaitsForItsParts()
    {
        const Hierarchy h = fixture();
        Book b;
        const TaskRef lone = b.assign(h, S("m1"), "c2", "Ohne Teile", {}, kT0).task.ref;
        QVERIFY(b.apply(h, S("c2"), lone, Op::Start, {}, kT0).ok);
        QCOMPARE(b.apply(h, S("c2"), lone, Op::Submit, commit(A), kT0).task.state, State::Approved);

        const TaskRef fam = b.assign(h, S("m1"), "c1", "Familie", {}, kT0).task.ref;
        QVERIFY(b.apply(h, S("c1"), fam, Op::Start, {}, kT0).ok);
        const TaskRef p1 = b.assign(h, S("c1"), "w1", "Erster", {}, kT0, {}, fam).task.ref;
        const TaskRef p2 = b.assign(h, S("c1"), "w1", "Zweiter", {}, kT0, {}, fam).task.ref;
        QVERIFY(b.assign(h, S("c1"), "w1", "Ohne Bezug", {}, kT0).ok);
        const QByteArray before = b.toJson();
        Result r = b.apply(h, S("c1"), fam, Op::Submit, commit(A), kT0);
        QCOMPARE(reasonKey(r.reason), QStringLiteral("parts-open"));
        QVERIFY2(r.message().endsWith(QStringLiteral("Offene Teile: 2 (A-1 „Erster“, A-2 „Zweiter“).")), qPrintable(r.message()));
        for (const char *uid : {"w1", "c1", "m1"}) QVERIFY(!r.message().contains(QLatin1String(uid)));
        QCOMPARE(b.toJson(), before);
        // Wer nicht melden darf, erfährt auch die Zahl nicht.
        QCOMPARE(b.apply(h, S("c2"), fam, Op::Submit, commit(A), kT0).detail, QString());

        // Zur Prüfung gemeldet genügt nicht, ausgeliefert ja.
        QVERIFY(b.apply(h, S("w1"), p1, Op::Start, {}, kT0).ok);
        QVERIFY(b.apply(h, S("w1"), p1, Op::Submit, commit(A), kT0).ok);
        QVERIFY(b.apply(h, S("tf"), p1, Op::Verdict, verdict("test", A, Verdict::Passed), kT0).ok);
        QVERIFY(b.apply(h, S("r1"), p1, Op::Verdict, verdict("review:intern", A, Verdict::Passed), kT0).ok);
        QVERIFY(b.apply(h, S("m1"), p1, Op::ApproveRelease, commit(A), kT0).ok);
        QCOMPARE(b.openPartsOf(fam), (QList<TaskRef>{p1, p2}));
        QVERIFY(b.apply(h, S("c1"), p1, Op::MarkReleased, {}, kT0).ok);
        QCOMPARE(b.openPartsOf(fam), QList<TaskRef>{p2});
        QCOMPARE(b.apply(h, S("c1"), fam, Op::Submit, commit(A), kT0).reason, Reason::PartsOpen);
        QVERIFY(b.apply(h, S("c1"), p2, Op::Withdraw, {}, kT0).ok);
        QCOMPARE(b.apply(h, S("c1"), fam, Op::Submit, commit(A), kT0).task.state, State::Approved);

        // Ein Teil, der nach der Meldung dazukommt, hält Freigabe und „ausgeliefert“ auf.
        const TaskRef late = b.assign(h, S("c1"), "w1", "Nachzügler", {}, kT0, {}, fam).task.ref;
        QCOMPARE(b.apply(h, Caller::human(), fam, Op::ApproveRelease, commit(A), kT0).reason, Reason::PartsOpen);
        QVERIFY(b.apply(h, S("c1"), late, Op::Withdraw, {}, kT0).ok);
        QVERIFY(b.apply(h, Caller::human(), fam, Op::ApproveRelease, commit(A), kT0).ok);
        const TaskRef last = b.assign(h, S("c1"), "w1", "Noch einer", {}, kT0, {}, fam).task.ref;
        r = b.apply(h, S("m1"), fam, Op::MarkReleased, {}, kT0);
        QCOMPARE(r.reason, Reason::PartsOpen);
        QVERIFY(r.message().contains(QStringLiteral("„Noch einer“")));   // m1 sieht das Projekt
        QVERIFY(b.apply(h, S("c1"), last, Op::Withdraw, {}, kT0).ok);
        QCOMPARE(b.apply(h, S("m1"), fam, Op::MarkReleased, {}, kT0).task.state, State::Released);
    }

    /// Verwaiste Bezüge: Aus keinem Zustand führt nur Handarbeit. Einen Familien-Auftrag zieht
    /// sein Meta-Coordinator immer zurück, einen Teil der Coordinator des Projekts.
    void partsLeaveNoDeadEnd_data()
    {
        QTest::addColumn<QString>("stage");   // Zustand des Familien-Auftrags
        QTest::addColumn<QString>("change");  // was mit dem Aufbau geschieht
        for (const char *stage : {"in-progress", "approved", "release-approved"})
            for (const char *change : {"andere Familie", "keine Familie", "neuer Coordinator", "Projekt gelöscht"})
                QTest::addRow("%s, %s", stage, change) << stage << QString::fromUtf8(change);
    }
    void partsLeaveNoDeadEnd()
    {
        QFETCH(QString, stage);
        QFETCH(QString, change);
        Hierarchy h = fixture();
        Book b;
        const TaskRef fam = b.assign(h, S("m1"), "c1", "Familie", {}, kT0).task.ref;
        QVERIFY(b.apply(h, S("c1"), fam, Op::Start, {}, kT0).ok);
        if (stage != QLatin1String("in-progress"))
            QVERIFY(b.apply(h, S("c1"), fam, Op::Submit, commit(A), kT0).ok);
        if (stage == QLatin1String("release-approved"))
            QVERIFY(b.apply(h, Caller::human(), fam, Op::ApproveRelease, commit(A), kT0).ok);
        const TaskRef part = b.assign(h, S("c1"), "w1", "Geheim", {}, kT0, {}, fam).task.ref;
        QCOMPARE(stateKey(b.find(fam)->state), stage);

        const Hierarchy original = h;
        QString lead = QStringLiteral("c1");
        if (change == QLatin1String("neuer Coordinator")) {
            h.clearMembership("c1");
            h.setMembership(at("cn", NodeKind::Project, "P1", Role::Coordinator));
            lead = QStringLiteral("cn");
        } else if (change == QString::fromUtf8("Projekt gelöscht")) {
            h.removeProject("P1");
            lead.clear();
        } else {
            Project p = *h.project("P1");
            p.familyId = change == QLatin1String("andere Familie") ? QStringLiteral("F2") : QString();
            h.upsertProject(gatehelp::old(p));
        }
        b.reevaluate(h, kT0 + 1);
        QVERIFY(orphansOf(h, *b.find(fam)).any());
        // Der offene Teil hält ihn auf; ist das Projekt fort, nennt die Ablehnung nur die Zahl.
        if (stage == QLatin1String("release-approved")) {
            const Result r = b.apply(h, S("m1"), fam, Op::MarkReleased, {}, kT0 + 2);
            QCOMPARE(r.reason, Reason::PartsOpen);
            QVERIFY(r.message().contains(QStringLiteral("Offene Teile: 1")));
            QCOMPARE(r.message().contains(QStringLiteral("Geheim")), change == QLatin1String("neuer Coordinator"));
        }
        // Weg 1: Der Teil geht zu Ende, ohne den Menschen (nur im gelöschten Projekt sitzt niemand
        // mehr, der ihn beenden könnte), danach ist der Familien-Auftrag wieder frei.
        Book one = b;
        QVERIFY(one.apply(h, lead.isEmpty() ? Caller::human() : Caller::session(lead), part, Op::Withdraw, {}, kT0 + 3).ok);
        QVERIFY(one.openPartsOf(fam).isEmpty());
        if (stage == QLatin1String("release-approved"))
            QVERIFY(one.apply(h, S("m1"), fam, Op::MarkReleased, {}, kT0 + 4).ok);
        // Weg 2: Der Meta-Coordinator zieht zurück, ohne auf den Teil zu warten. Der bleibt, wie er
        // ist, und läuft in seinem Projekt weiter.
        QVERIFY(b.apply(h, S("m1"), fam, Op::Withdraw, {}, kT0 + 5).ok);
        QCOMPARE(b.find(part)->state, State::Assigned);
        QCOMPARE(b.find(part)->partOf, std::optional<TaskRef>(fam));
        if (!lead.isEmpty()) QVERIFY(b.apply(h, S("w1"), part, Op::Start, {}, kT0 + 6).ok);
        // Weg 3: Kehrt der alte Aufbau zurück, geht es mit beiden normal weiter.
        QVERIFY(b.apply(original, S("c1"), part, Op::Withdraw, {}, kT0 + 7).ok);
    }

    /// Auslieferung (Punkt 4): Projekt in einer Familie → deren Meta-Coordinator; ohne Familie
    /// oder Familie ohne Meta-Coordinator → der Mensch; „nur der Mensch“ bleibt einstellbar.
    void releaseRules()
    {
        const Hierarchy h = fixture();
        Book b;
        auto approved = [&](const char *c, const char *w) {
            const TaskRef ref = inReview(b, h, c, w);
            for (const Gate &g : gatesOf(h, *b.find(ref))) {
                const QString k = gateKey(g);
                const QString judge = taskbook::gateJudges(h, *b.find(ref), k).value(0);
                if (judge.isEmpty()) qFatal("Tor %s unbesetzt", qPrintable(k));
                if (!b.apply(h, Caller::session(judge), ref, Op::Verdict, verdict(k, A, Verdict::Passed), kT0).ok)
                    qFatal("verdict");
            }
            if (b.find(ref)->state != State::Approved) qFatal("nicht freigegeben");
            return ref;
        };
        const TaskRef p1 = approved("c1", "w1");
        QCOMPARE(releaseApprovers(h, *b.find(p1)).sessions, QStringList{"m1"});
        QCOMPARE(reasonKey(whoMay(h, S("m2"), Op::ApproveRelease, *b.find(p1))), QStringLiteral("not-release-approver"));
        QCOMPARE(reasonKey(whoMay(h, S("rf"), Op::ApproveRelease, *b.find(p1))), QStringLiteral("not-release-approver"));
        const TaskRef p2 = approved("c2", "w2");
        QCOMPARE(reasonKey(whoMay(h, S("m1"), Op::ApproveRelease, *b.find(p2))), QStringLiteral("release-human-only"));
        const TaskRef p4 = approved("c4", "w4");
        QCOMPARE(releaseApprovers(h, *b.find(p4)).sessions, QStringList{"m2"});
        Book b5;
        const Result r5 = b5.assign(h, S("c5"), "w5", "x", {}, kT0);
        QVERIFY(b5.apply(h, S("w5"), r5.task.ref, Op::Start, {}, kT0).ok);
        const Result s5 = b5.apply(h, S("w5"), r5.task.ref, Op::Submit, commit(A), kT0);
        QCOMPARE(s5.task.state, State::Approved);
        QCOMPARE(releaseApprovers(h, s5.task).sessions, QStringList{});   // F3 ohne Meta-Coordinator
        QVERIFY(b5.apply(h, Caller::human(), r5.task.ref, Op::ApproveRelease, commit(A), kT0).ok);

        // D2: Die Auskunft nennt die freigebende Stelle nur dem, der sie kennt. c1 meldet an m1,
        // w1 kennt ihn nicht (sieht nur die Rolle), der Mensch alles; ebenso nach der Freigabe.
        const auto releaseBy = [&](const Caller *v) {
            return b.taskJson(h, *b.find(p1), {}, v).value("releaseBy").toObject().value("sessions").toArray()
                .first().toObject();
        };
        const Caller c1 = S("c1"), w1 = S("w1");
        QCOMPARE(releaseBy(nullptr).value("uid").toString(), QStringLiteral("m1"));
        QCOMPARE(releaseBy(&c1).value("uid").toString(), QStringLiteral("m1"));
        const QJsonObject masked = releaseBy(&w1);
        QCOMPARE(masked, (QJsonObject{{"role", "meta-coordinator"}}));
        QVERIFY(b.apply(h, S("m1"), p1, Op::ApproveRelease, commit(A), kT0).ok);
        QCOMPARE(b.taskJson(h, *b.find(p1), {}, &w1).value("release").toObject().value("byRole").toString(),
                 QStringLiteral("meta-coordinator"));
        QVERIFY(!b.taskJson(h, *b.find(p1), {}, &w1).value("release").toObject().contains("by"));
        QCOMPARE(b.taskJson(h, *b.find(p1), {}, &c1).value("release").toObject().value("by").toString(),
                 QStringLiteral("m1"));
    }

    /// Projekt wechselt die Familie mit offenen Aufträgen (B6): Der Familien-Auftrag bleibt an
    /// der alten Familie und ist gekennzeichnet; die Freigabe eines Projekt-Auftrags folgt der
    /// Kette von heute; nichts wird gelöscht oder umgehängt.
    void projectChangesFamily()
    {
        Hierarchy h = fixture();
        Book b;
        const TaskRef fam = b.assign(h, S("m1"), "c1", "Familie", {}, kT0).task.ref;
        const TaskRef p1 = inReview(b, h, "c1", "w1");
        QVERIFY(!orphansOf(h, *b.find(fam)).any());
        Project moved = *h.project("P1");
        moved.familyId = QStringLiteral("F2");
        h.upsertProject(gatehelp::old(moved));
        const Orphans o = orphansOf(h, *b.find(fam));
        QVERIFY(o.family);
        QVERIFY(!o.project && !o.node && !o.assigner);
        QVERIFY(o.recipient);   // G2: er sitzt jetzt in der anderen Familie
        // Der Empfänger sieht und bedient ihn nicht mehr, und kein neuer Teil hängt sich an.
        QVERIFY(!mayView(h, S("c1"), *b.find(fam)));
        QCOMPARE(b.apply(h, S("c1"), fam, Op::Start, {}, kT0).reason, Reason::NotOnNode);
        QCOMPARE(b.assign(h, S("c1"), "w1", "Teil", {}, kT0, {}, fam).reason, Reason::PartOfNotAllowed);
        QCOMPARE(b.taskJson(h, *b.find(fam)).value("orphans").toObject().value("family").toBool(), true);
        // Der alte Meta-Coordinator sieht und zieht zurück; der neue sieht ihn nicht.
        QVERIFY(mayView(h, S("m1"), *b.find(fam)));
        QVERIFY(!mayView(h, S("m2"), *b.find(fam)));
        // Der Projekt-Auftrag: Prüfer und Freigabe folgen der neuen Familie.
        QCOMPARE(gateJudges(h, *b.find(p1), "test"), QStringList{"t9"});
        QCOMPARE(reasonKey(whoMay(h, S("tf"), Op::Verdict, *b.find(p1), "test")), QStringLiteral("not-on-node"));
        QVERIFY(mayView(h, S("m2"), *b.find(p1)));
        QVERIFY(!mayView(h, S("m1"), *b.find(p1)));
        QVERIFY(b.apply(h, S("m1"), fam, Op::Withdraw, {}, kT0).ok);
        // Projekt verlässt die Familie ganz: ein Projekt-Auftrag hat dann niemanden darüber.
        moved.familyId.clear();
        h.upsertProject(gatehelp::old(moved));
        QCOMPARE(gateJudges(h, *b.find(p1), "test"), QStringList{});
        QCOMPARE(releaseApprovers(h, *b.find(p1)).sessions, QStringList{});
    }

    /// Ablage: Ein Buch ohne Bezüge bleibt bytegleich, „gehört zu“ übersteht Speichern und
    /// Laden, ein kaputter Verweis wird abgelehnt.
    void storage()
    {
        const Hierarchy h = fixture();
        Book plain;
        inReview(plain, h, "c1", "w1");
        const QByteArray j = plain.toJson();
        QVERIFY(!j.contains("partOf"));
        Book back;
        QVERIFY(Book::fromJson(j, &back).ok());
        QCOMPARE(back.toJson(), j);
        Book withPart;
        const TaskRef fam = withPart.assign(h, S("m1"), "c1", "F", {}, kT0).task.ref;
        const TaskRef part = withPart.assign(h, S("c1"), "w1", "T", {}, kT0, {}, fam).task.ref;
        Book again;
        QVERIFY(Book::fromJson(withPart.toJson(), &again).ok());
        QCOMPARE(again, withPart);
        QCOMPARE(*again.find(part)->partOf, fam);
        QByteArray broken = withPart.toJson();
        broken.replace("\"number\":1}", "\"number\":0}");
        QVERIFY(broken != withPart.toJson());
        Book bad;
        QVERIFY(!Book::fromJson(broken, &bad).ok());
    }
};

QTEST_GUILESS_MAIN(TestTaskBookFamily)
#include "tst_taskbookfamily.moc"
