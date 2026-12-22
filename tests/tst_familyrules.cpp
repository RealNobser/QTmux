#include "FamilyRules.h"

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
