#include "FamilyRules.h"

#include <QElapsedTimer>
#include <QtTest>

using namespace qtmux;
using namespace qtmux::hierarchy;
using familyrules::Impact;
using taskbook::Book;
using taskbook::Op;
using taskbook::OpArgs;
using taskbook::TaskRef;
using roleaccess::Caller;

/// Aufbau der Familien-Ebene (QTMUX-170): anlegen, umbenennen, Projekt zuordnen, und was das
/// für offene Aufträge heißt.
class TestFamilyRules : public QObject {
    Q_OBJECT

    static Project project(const char *id, const char *family)
    {
        Project p;
        p.id = QString::fromLatin1(id);
        p.name = p.shortName = p.id;
        p.familyId = QString::fromLatin1(family);
        p.gates = {Gate{GateKind::Test, {}}};
        p.release = ReleaseRule::NextHigher;
        return p;
    }
    /// F1 mit Meta-Coordinator m1 und Tester tf; F2 leer; P1 in F1 mit c1 und w1, P3 ohne Familie.
    static Hierarchy fixture()
    {
        Hierarchy h;
        h.upsertFamily({"F1", "Eins"});
        h.upsertFamily({"F2", "Zwei"});
        h.upsertProject(project("P1", "F1"));
        h.upsertProject(project("P3", ""));
        h.setMembership({"m1", {NodeKind::Family, "F1"}, Role::MetaCoordinator, {}});
        h.setMembership({"tf", {NodeKind::Family, "F1"}, Role::Tester, {}});
        h.setMembership({"c1", {NodeKind::Project, "P1"}, Role::Coordinator, {}});
        h.setMembership({"w1", {NodeKind::Project, "P1"}, Role::Worker, {}});
        return h;
    }

private slots:
    void names()
    {
        const Hierarchy before = fixture();
        Hierarchy h = before;
        QString why;
        for (const char *bad : {"", "   ", "Eins", " eins ", "ZWEI"}) {
            why.clear();
            QVERIFY2(!familyrules::create(&h, "F9", QString::fromLatin1(bad), &why), bad);
            QVERIFY(!why.isEmpty());
            QCOMPARE(h, before);
        }
        QVERIFY(!familyrules::create(&h, "F1", "Neu", &why));   // Kennung vergeben: nichts überschreiben
        QCOMPARE(h, before);
        QVERIFY(familyrules::create(&h, "F9", "  Neun ", &why));
        QCOMPARE(h.family("F9")->name, QStringLiteral("Neun"));
        QCOMPARE(familyrules::familyByName(h, " neun"), QStringLiteral("F9"));
        QCOMPARE(familyrules::familyByName(h, "gibt es nicht"), QString());
        QCOMPARE(familyrules::familyByName(h, " "), QString());
        // Umbenennen: der eigene Name (auch anders geschrieben) ist frei, ein fremder nicht.
        QVERIFY(familyrules::rename(&h, "F9", "NEUN", &why));
        QVERIFY(!familyrules::rename(&h, "F9", "zwei", &why));
        QVERIFY(!familyrules::rename(&h, "F0", "Null", &why));
        QCOMPARE(h.family("F9")->name, QStringLiteral("NEUN"));
        QVERIFY(!h.family("F0"));
    }

    /// Wer einem Schritt den letzten Prüfer nimmt: an der Familie, durch ein anderes Prüfprofil, an mehreren Projekten.
    void stepsThatLoseTheirLastChecker()
    {
        Hierarchy h;
        QVERIFY(h.upsertFamily({"F", "Fam"}));
        for (const char *id : {"A", "B"}) {
            Project p;
            p.id = p.name = p.shortName = QString::fromLatin1(id);
            p.familyId = QStringLiteral("F");
            p.reviewProfiles = {"genau", "anders"};
            p.gates = {Gate{GateKind::Review, "genau", "r", "Lesen %2", {}}, Gate{GateKind::Test, {}, "t", "Test", {}}};
            QVERIFY(h.upsertProject(p));
        }
        QVERIFY(h.setMembership({"rf", {NodeKind::Family, "F"}, Role::Reviewer, "genau"}));
        QVERIFY(h.setMembership({"rb", {NodeKind::Project, "B"}, Role::Reviewer, "genau"}));
        using familyrules::LostStep;
        using familyrules::stepsLosingCheckers;
        QCOMPARE(stepsLosingCheckers(h, h), QList<LostStep>());                 // „Test“ hatte nie jemanden
        Hierarchy other = h;
        QVERIFY(other.setMembership({"rf", {NodeKind::Family, "F"}, Role::Reviewer, "anders"}));
        QCOMPARE(stepsLosingCheckers(h, other), (QList<LostStep>{{"A", "Lesen %2"}}));       // B hat einen eigenen
        other = h;
        other.clearMembership("rf");
        other.clearMembership("rb");
        const auto lost = stepsLosingCheckers(h, other);
        QCOMPARE(lost, (QList<LostStep>{{"A", "Lesen %2"}, {"B", "Lesen %2"}}));
        QCOMPARE(familyrules::lostStepsText(other, lost),
                 QStringLiteral("Diese Prüfschritte haben danach keinen Prüfer mehr: Lesen %2 (A), Lesen %2 (B). Jeder Auftrag bleibt daran stehen."));
        QCOMPARE(familyrules::lostStepsText(other, {}), QString());
    }

    /// Läuft bei jeder Wahl im Rollen-Dialog. Ein voller Bestand darf ihn nicht spürbar aufhalten.
    void losingCheckersIsCheapInALargeSetup()
    {
        Hierarchy h;
        for (int i = 0; i < 200; ++i) {
            Project p;
            p.id = p.name = p.shortName = QStringLiteral("P%1").arg(i);
            for (int g = 0; g < 20; ++g) p.gates << Gate{GateKind::Test, {}, QStringLiteral("g%1").arg(g), QStringLiteral("Schritt %1").arg(g), {}};
            QVERIFY(h.upsertProject(p));
            QVERIFY(h.setMembership({QStringLiteral("t%1").arg(i), {NodeKind::Project, p.id}, Role::Tester, {}}));
        }
        Hierarchy after = h;
        after.clearMembership("t7");
        QElapsedTimer t;
        t.start();
        const auto lost = familyrules::stepsLosingCheckers(h, after);
        const double ms = t.nsecsElapsed() / 1e6;
        qInfo() << "200 Projekte zu je 20 Schritten:" << ms << "ms";
        QCOMPARE(lost.size(), 20);
        QVERIFY2(ms < 500, "hält den Dialog spürbar auf");       // gemessen wenige ms; die Grenze lässt langsamen Rechnern Luft
    }

    void moveProject()
    {
        const Hierarchy before = fixture();
        Hierarchy h = before;
        QString why;
        QVERIFY(!familyrules::moveProject(&h, "P0", "F1", &why));
        QVERIFY(!familyrules::moveProject(&h, "P1", "F0", &why));   // sonst entstünde ein Befund in check()
        QVERIFY(!why.isEmpty());
        QCOMPARE(h, before);
        QVERIFY(familyrules::moveProject(&h, "P3", "F2"));
        QCOMPARE(h.project("P3")->familyId, QStringLiteral("F2"));
        QCOMPARE(h.project("P3")->gates.size(), 1);   // die Einstellungen bleiben
        QVERIFY(familyrules::moveProject(&h, "P3", {}));
        QCOMPARE(h, before);
        QVERIFY(h.membershipOf("w1"));
    }

    void impactOnOpenTasks()
    {
        const Hierarchy h = fixture();
        Book b;
        const TaskRef fam = b.assign(h, Caller::session("m1"), "c1", "Familie", {}, 1).task.ref;
        const TaskRef part = b.assign(h, Caller::session("c1"), "w1", "Teil", {}, 1).task.ref;
        const TaskRef closed = b.assign(h, Caller::session("c1"), "w1", "zu", {}, 1).task.ref;
        QVERIFY(b.apply(h, Caller::session("c1"), closed, Op::Withdraw, {}, 2).ok);
        QCOMPARE(familyrules::impactBetween(h, h, b), Impact{});
        QVERIFY(!familyrules::impactBetween(h, h, b).any());

        Hierarchy out = h;
        QVERIFY(familyrules::moveProject(&out, "P1", {}));
        const Impact i = familyrules::impactBetween(h, out, b);
        QCOMPARE(i.detached, 1);         // der Familien-Auftrag
        QCOMPARE(i.releaseChanged, 1);   // der Projekt-Auftrag: m1 entscheidet nicht mehr
        QCOMPARE(i.gatesUnstaffed, 1);   // sein Tor: tf fällt weg
        QVERIFY(i.any());

        // Ein schon bestandenes Tor braucht keinen Prüfer mehr.
        OpArgs a;
        a.commit = "aaaaaaa1111";
        QVERIFY(b.apply(h, Caller::session("w1"), part, Op::Start, {}, 3).ok);
        QVERIFY(b.apply(h, Caller::session("w1"), part, Op::Submit, a, 4).ok);
        a.gate = "test";
        a.verdict = taskbook::Verdict::Passed;
        QVERIFY(b.apply(h, Caller::session("tf"), part, Op::Verdict, a, 5).ok);
        QCOMPARE(familyrules::impactBetween(h, out, b).gatesUnstaffed, 0);

        // Die ganze Familie löschen: ihr Meta-Coordinator fällt mit weg.
        Hierarchy gone = h;
        QVERIFY(gone.removeFamily("F1"));
        QCOMPARE(familyrules::impactBetween(h, gone, b).detached, 1);
        // Ein fremdes Projekt zu verschieben betrifft keinen Auftrag.
        Hierarchy other = h;
        QVERIFY(familyrules::moveProject(&other, "P3", "F2"));
        QVERIFY(!familyrules::impactBetween(h, other, b).any());
        Q_UNUSED(fam);
    }
};

QTEST_GUILESS_MAIN(TestFamilyRules)
#include "tst_familyrules.moc"
