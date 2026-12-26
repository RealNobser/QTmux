#include <QtTest>
#include "OwnSettings.h"
#include "TestSpeaks.h"

#include "HierarchyStore.h"
#include "SavedViewStructure.h"
#include "TaskBookStore.h"

/// Aufbau einer gespeicherten Sicht gegen den hiesigen (QTMUX-210): vergleichen, übernehmen, Stufe der Rechte.
namespace qtmux {

using namespace savedview;
using namespace hierarchy;
using roleaccess::Caller;
using taskbook::Op;
using What = Difference::What;
using CK = Conflict::Kind;

namespace {

Project project(const char *id, const char *dir, const char *family = "")
{
    Project p;
    p.id = QString::fromLatin1(id);
    p.name = p.shortName = p.id;
    p.familyId = QString::fromLatin1(family);
    p.dirs = {{QString::fromLatin1(dir), DirKind::GitRoot}, {QString::fromLatin1(dir) + "-baum", DirKind::Worktree}};
    p.reviewProfiles = {"genau", "schnell"};
    p.profileDetails = {{"genau", {"rp1", "liest alles"}}, {"schnell", {"rp2", "liest quer"}}};
    p.gates = {Gate{GateKind::Test, {}, "g1", "Bauen", "Alles bauen"}, Gate{GateKind::Review, "genau", "g2", "Lesen", "Alles lesen"}};
    p.release = ReleaseRule::NextHigher;
    return p;
}
/// Familie F1 mit P1 (samt Leuten) und P2; Familie F2.
Hierarchy base()
{
    Hierarchy h;
    bool ok = h.upsertFamily({"F1", "Eins"}) && h.upsertFamily({"F2", "Zwei"}) && h.upsertProject(project("P1", "/home/anna/p1", "F1"))
        && h.upsertProject(project("P2", "/home/anna/p2", "F1"))
        && h.setMembership({"m1", {NodeKind::Family, "F1"}, Role::MetaCoordinator, {}})
        && h.setMembership({"c1", {NodeKind::Project, "P1"}, Role::Coordinator, {}})
        && h.setMembership({"w1", {NodeKind::Project, "P1"}, Role::Worker, {}})
        && h.setMembership({"t1", {NodeKind::Project, "P1"}, Role::Tester, {}})
        && h.setMembership({"r1", {NodeKind::Project, "P1"}, Role::Reviewer, "genau"});
    if (!ok) qFatal("base");
    return h;
}
Hierarchy withoutPeople(const Hierarchy &h)
{
    Hierarchy out;
    for (const Family &f : h.families()) out.upsertFamily(f);
    for (const Project &p : h.projects()) out.upsertProject(p);
    return out;
}
SavedView viewOf(const Hierarchy &h)
{
    SavedView v;
    v.structure = withoutPeople(h);
    return v;
}
SavedView viewWith(const Project &p)
{
    Hierarchy h = withoutPeople(base());
    if (!h.upsertProject(p)) qFatal("viewWith");
    return viewOf(h);
}
StructureInput inputOf(const Hierarchy &h, const taskbook::Book *book = nullptr)
{
    StructureInput in;
    in.here = h;
    in.book = book;
    in.nowMs = 1000;
    in.normalize = lexicalNormalizer;
    return in;
}
const ProjectComparison &of(const StructureComparison &c, const QString &id)
{
    for (const ProjectComparison &p : c.projects)
        if (p.id == id) return p;
    qFatal("project not compared");
}
const FamilyComparison &familyOf(const StructureComparison &c, const QString &id)
{
    for (const FamilyComparison &f : c.families)
        if (f.id == id) return f;
    qFatal("family not compared");
}
QStringList kinds(const projectdraft::Consequences &c)
{
    QStringList out;
    for (const auto &x : c.all) out << x.kind;
    return out;
}

using Edit = std::function<void(Project *)>;

}  // namespace

class TestSavedViewStructure : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QVERIFY(qtmux_test::useOwnSettings("savedviewstructure")); }

    void equalMissingAndOnlyHere()
    {
        Hierarchy there = withoutPeople(base());
        QVERIFY(there.removeProject("P2") && there.removeFamily("F2"));
        QVERIFY(there.upsertFamily({"F3", "Drei"}) && there.upsertProject(project("P3", "/home/anna/p3", "F3")));
        const StructureComparison c = compareStructure(viewOf(there), inputOf(base()));
        QCOMPARE(c.families.size(), 2);        // was es nur hier gibt, steht nirgends
        QCOMPARE(c.projects.size(), 2);
        QCOMPARE(familyOf(c, "F1").match, Match::Equal);
        QCOMPARE(familyOf(c, "F3").match, Match::MissingHere);
        QCOMPARE(of(c, "P1").match, Match::Equal);
        QVERIFY(of(c, "P1").differences.isEmpty() && of(c, "P1").conflicts.isEmpty());
        QCOMPARE(of(c, "P3").match, Match::MissingHere);
        QCOMPARE(of(c, "P3").needsFamily, QStringLiteral("F3"));
        QVERIFY(!c.nothingHere);

        QVERIFY(compareStructure(viewOf(there), inputOf({})).nothingHere);
        // Ein Aufbau, der nur noch Zugehörigkeiten hat, ist nicht leer.
        Hierarchy leftOver;
        QVERIFY(leftOver.setMembership({"w1", {hierarchy::NodeKind::Project, "weg"}, hierarchy::Role::Worker, {}}));
        QVERIFY(leftOver.families().isEmpty() && leftOver.projects().isEmpty());
        QVERIFY(!compareStructure(viewOf(there), inputOf(leftOver)).nothingHere);
        QVERIFY(compareStructure(SavedView(), inputOf(base())).projects.isEmpty());
    }

    void everyDifferenceIsNamed_data()
    {
        QTest::addColumn<Edit>("edit");
        QTest::addColumn<QList<Difference>>("expected");
        const auto row = [](const char *name, const Edit &e, const QList<Difference> &d) { QTest::newRow(name) << e << d; };
        row("name", [](Project *p) { p->name = "Neu"; }, {{What::Name, {}, {}, "P1", "Neu"}});
        row("short", [](Project *p) { p->shortName = "N"; }, {{What::ShortName, {}, {}, "P1", "N"}});
        row("family", [](Project *p) { p->familyId = "F2"; }, {{What::Family, {}, {}, "Eins", "Zwei"}});
        row("no family", [](Project *p) { p->familyId.clear(); }, {{What::Family, {}, {}, "Eins", {}}});
        row("release", [](Project *p) { p->release = ReleaseRule::HumanOnly; }, {{What::Release, {}, {}, "next-higher", "human-only"}});
        row("max sessions", [](Project *p) { p->maxSessions = 3; }, {{What::MaxSessions, {}, {}, "0", "3"}});
        row("directory moved", [](Project *p) { p->dirs[1].path = "/srv/x"; },
            {{What::DirectoryOnlyHere, "/home/anna/p1-baum", "/home/anna/p1-baum", "/home/anna/p1-baum", {}},
             {What::DirectoryOnlyThere, "/srv/x", "/srv/x", {}, "/srv/x"}});
        row("directory kind", [](Project *p) { p->dirs[1].kind = DirKind::GitRoot; },
            {{What::DirectoryKind, "/home/anna/p1-baum", "/home/anna/p1-baum", "worktree", "git-root"}});
        row("directory order", [](Project *p) { p->dirs.swapItemsAt(0, 1); },
            {{What::DirectoryOrder, {}, {}, "/home/anna/p1\n/home/anna/p1-baum", "/home/anna/p1-baum\n/home/anna/p1"}});
        row("step gone", [](Project *p) { p->gates.removeAt(0); }, {{What::StepOnlyHere, "g1", "Bauen", "Alles bauen", {}}});
        row("step added", [](Project *p) { p->gates << Gate{GateKind::Test, {}, "g3", "Messen", "Zwei\nZeilen"}; },
            {{What::StepOnlyThere, "g3", "Messen", {}, "Zwei\nZeilen"}});
        row("step order", [](Project *p) { p->gates.swapItemsAt(0, 1); }, {{What::StepOrder, {}, {}, "Bauen\nLesen", "Lesen\nBauen"}});
        row("step name", [](Project *p) { p->gates[0].name = "Bau"; }, {{What::StepName, "g1", "Bauen", "Bauen", "Bau"}});
        row("instructions", [](Project *p) { p->gates[1].instructions = "Nur <b>quer</b>"; },
            {{What::StepInstructions, "g2", "Lesen", "Alles lesen", "Nur <b>quer</b>"}});
        row("step profile", [](Project *p) { p->gates[1].profile = "schnell"; }, {{What::StepProfile, "g2", "Lesen", "genau", "schnell"}});
        row("profile gone", [](Project *p) { p->reviewProfiles.removeAt(1); p->profileDetails.remove("schnell"); },
            {{What::ProfileOnlyHere, "rp2", "schnell", "liest quer", {}}});
        row("profile added", [](Project *p) { p->reviewProfiles << "tief"; p->profileDetails.insert("tief", {"rp3", "gräbt"}); },
            {{What::ProfileOnlyThere, "rp3", "tief", {}, "gräbt"}});
        row("profile name", [](Project *p) { p->reviewProfiles[1] = "flott"; p->profileDetails.insert("flott", p->profileDetails.take("schnell")); },
            {{What::ProfileName, "rp2", "schnell", "schnell", "flott"}});
        row("profile text", [](Project *p) { p->profileDetails["schnell"].description = "liest"; },
            {{What::ProfileDescription, "rp2", "schnell", "liest quer", "liest"}});
        row("profile order", [](Project *p) { p->reviewProfiles.swapItemsAt(0, 1); },
            {{What::ProfileOrder, {}, {}, "genau\nschnell", "schnell\ngenau"}});
    }
    void everyDifferenceIsNamed()
    {
        QFETCH(Edit, edit);
        QFETCH(QList<Difference>, expected);
        Project p = project("P1", "/home/anna/p1", "F1");
        edit(&p);
        const SavedView v = viewWith(p);
        const StructureInput in = inputOf(base());
        const StructureComparison seen = compareStructure(v, in);
        QCOMPARE(of(seen, "P1").differences, expected);
        QCOMPARE(of(seen, "P2").match, Match::Equal);
        const bool other = QByteArray(QTest::currentDataTag()) == "step profile";   // verlangt andere Prüfer
        QCOMPARE(of(seen, "P1").match, other ? Match::Conflict : Match::Differs);
        if (other) return;

        // Übernommen ist es danach gleich; ohne Wahl bleibt alles, wie es ist.
        QCOMPARE(adoptStructure(v, in, seen, {}).structure, in.here);
        const StructureAdoption a = adoptStructure(v, in, seen, {{}, {"P1"}});
        QVERIFY2(a.ok(), qPrintable(a.message));
        QCOMPARE(of(compareStructure(v, inputOf(a.structure)), "P1").match, Match::Equal);
        QCOMPARE(a.structure.memberships(), in.here.memberships());
        QCOMPARE(*a.structure.project("P2"), *in.here.project("P2"));
    }

    void directoryConflicts_data()
    {
        QTest::addColumn<QString>("path");
        QTest::addColumn<bool>("conflict");
        QTest::newRow("same") << "/home/anna/p2" << true;
        QTest::newRow("same place") << "/home/anna/x/../p2/" << true;
        QTest::newRow("neighbour") << "/home/anna/p22" << false;
        QTest::newRow("below") << "/home/anna/p2/unter" << false;
    }
    void directoryConflicts()
    {
        QFETCH(QString, path);
        QFETCH(bool, conflict);
        Hierarchy there;
        Project p = project("P9", "/home/anna/p9");
        p.dirs[0].path = path;
        QVERIFY(there.upsertProject(p));
        const SavedView v = viewOf(there);
        const StructureInput in = inputOf(base());
        const StructureComparison c = compareStructure(v, in);
        QCOMPARE(of(c, "P9").match, conflict ? Match::Conflict : Match::MissingHere);
        if (conflict) QCOMPARE(of(c, "P9").conflicts, (QList<Conflict>{{CK::Directory, "P2", "P2", path}}));

        // Ein Konflikt wird nie übernommen, auch wenn er gewählt ist.
        const StructureAdoption a = adoptStructure(v, in, c, {{}, {"P9"}});
        QVERIFY(a.ok());
        QCOMPARE(a.structure.project("P9") == nullptr, conflict);
        QCOMPARE(a.conflicts, conflict ? QStringList{"P9"} : QStringList{});
    }

    void networkAndOtherSystemsAreNotAskedFor()
    {
        Hierarchy here, there;
        Project a = project("A", "//server/teil"), b = project("B", "\\\\SERVER\\Teil"), w = project("W", "/home/anna/w");
#if defined(Q_OS_WIN)
        const QString foreign = QStringLiteral("/home/anna/w");
#else
        const QString foreign = QStringLiteral("C:\\Projekte\\w");
#endif
        w.dirs = {{foreign, DirKind::GitRoot}};
        QVERIFY(here.upsertProject(a) && there.upsertProject(b) && there.upsertProject(w));
        StructureInput in = inputOf(here);
        QStringList asked;
        in.normalize = [&](const QString &p) { asked << p; return p; };
        const StructureComparison c = compareStructure(viewOf(there), in);
        QCOMPARE(asked, QStringList());
        QCOMPARE(of(c, "B").match, Match::Conflict);     // derselbe Ordner auf dem Server, am Text erkannt
        QCOMPARE(of(c, "W").match, Match::MissingHere);
    }

    void familyConflicts()
    {
        Hierarchy there;
        QVERIFY(there.upsertFamily({"F9", " eins "}) && there.upsertFamily({"F1", "Zwei"}) && there.upsertFamily({"F8", "Neu"})
                && there.upsertFamily({"F7", "neu"}) && there.upsertFamily({"F2", "Umbenannt"}));
        QVERIFY(there.upsertProject(project("P9", "/home/anna/p9", "F9")));
        const SavedView v = viewOf(there);
        const StructureInput in = inputOf(base());
        const StructureComparison c = compareStructure(v, in);
        QCOMPARE(familyOf(c, "F9").conflicts, (QList<Conflict>{{CK::FamilyName, "F1", "Eins", {}}}));
        QCOMPARE(familyOf(c, "F1").conflicts, (QList<Conflict>{{CK::FamilyName, "F2", "Zwei", {}}}));
        QCOMPARE(familyOf(c, "F8").match, Match::MissingHere);
        QCOMPARE(familyOf(c, "F7").match, Match::Conflict);        // heißt wie eine weiter vorn
        QCOMPARE(familyOf(c, "F2").differences, (QList<Difference>{{What::Name, {}, {}, "Zwei", "Umbenannt"}}));
        // Ohne seine Familie kommt das Projekt nicht.
        QCOMPARE(of(c, "P9").conflicts, (QList<Conflict>{{CK::FamilyUnavailable, "F9", " eins ", {}}}));

        const StructureAdoption a = adoptStructure(v, in, c, {{"F9", "F1", "F8", "F7", "F2"}, {"P9"}});
        QVERIFY(a.ok());
        QCOMPARE(a.conflicts, (QStringList{"F9", "F1", "F7", "P9"}));
        QCOMPARE(a.structure.families().size(), 3);
        QCOMPARE(a.structure.family("F1")->name, QStringLiteral("Eins"));
        QCOMPARE(a.structure.family("F2")->name, QStringLiteral("Umbenannt"));
    }

    void badNamesAreAConflict()
    {
        Project p = project("P9", "/home/anna/p9");
        p.name = QStringLiteral("  ");
        const StructureComparison c = compareStructure(viewWith(p), inputOf(base()));
        QCOMPARE(of(c, "P9").conflicts.size(), 1);
        QCOMPARE(of(c, "P9").conflicts[0].kind, CK::BadName);
        QVERIFY(!of(c, "P9").conflicts[0].detail.isEmpty());
    }

    /// Ein altes Urteil gälte sonst für einen Schritt, den andere prüfen müssten.
    void aStepThatMeansOtherCheckersIsAConflict()
    {
        const Edit edits[] = {[](Project *p) { p->gates[0].kind = GateKind::Review; }, [](Project *p) { p->gates[1].profile.clear(); },
                              [](Project *p) { p->gates[1].profile = "schnell"; }};
        for (const Edit &edit : edits) {
            Project p = project("P1", "/home/anna/p1", "F1");
            edit(&p);
            const StructureComparison c = compareStructure(viewWith(p), inputOf(base()));
            QCOMPARE(of(c, "P1").conflicts.size(), 1);
            QCOMPARE(of(c, "P1").conflicts[0].kind, CK::StepMeansOther);
        }
        // Heißt nur das Prüfprofil anders, meint der Schritt dieselben. Wer es hier trägt, behält den alten Namen.
        Project p = project("P1", "/home/anna/p1", "F1");
        p.reviewProfiles[0] = p.gates[1].profile = "sorgfältig";
        p.profileDetails.insert("sorgfältig", p.profileDetails.take("genau"));
        const StructureComparison c = compareStructure(viewWith(p), inputOf(base()));
        QCOMPARE(of(c, "P1").match, Match::Differs);
        QCOMPARE(of(c, "P1").keepOldProfile, (QList<QPair<QString, QStringList>>{{"sorgfältig", {"r1"}}}));
        QVERIFY(kinds(of(c, "P1").consequences).contains("step-without-checker"));
    }

    void consequencesForOpenTasks()
    {
        const Hierarchy here = base();
        taskbook::Book book;
        const auto one = book.assign(here, Caller::session("c1"), "w1", "Erster", {}, 1);
        QVERIFY(one.ok);
        Project p = project("P1", "/home/anna/p1", "F1");
        p.release = ReleaseRule::HumanOnly;
        p.gates << Gate{GateKind::Test, {}, "g3", "Messen", {}};
        SavedView v = viewWith(p);
        StructureComparison c = compareStructure(v, inputOf(here, &book));

        // Dieselben Folgen wie in den Projekteinstellungen.
        Hierarchy after = here;
        QVERIFY(after.upsertProject(p));
        projectdraft::Applied same;
        for (const Gate &g : p.gates) same.stepOf.insert(g.id, g.id);
        const auto expected = projectdraft::consequences(here, after, "P1", projectdraft::fromProject(p), same, book, 1000);
        QVERIFY(!expected.all.isEmpty());
        QCOMPARE(kinds(of(c, "P1").consequences), kinds(expected));
        QCOMPARE(of(c, "P1").consequences.affected, expected.affected);
        QVERIFY(kinds(expected).contains("human-releases"));
        QVERIFY(of(c, "P2").consequences.all.isEmpty());

        // Andere Familie: Ein Auftrag der Familie verliert sein Projekt.
        QVERIFY(book.assign(here, Caller::session("m1"), "c1", "Familie", {}, 2).ok);
        v = viewWith(project("P1", "/home/anna/p1", "F2"));
        c = compareStructure(v, inputOf(here, &book));
        QCOMPARE(of(c, "P1").familyImpact.detached, 1);
        QCOMPARE(of(c, "P1").familyImpact.affected.size(), 2);       // dazu der im Projekt: Ihn gäbe jemand anderes frei
        // Statt seiner ein anderer: gleiche Zahl, anderer Abdruck.
        QVERIFY(book.apply(here, Caller::session("m1"), book.tasks()[1].ref, Op::Withdraw, {}, 3).ok);
        QVERIFY(book.assign(here, Caller::session("m1"), "c1", "Anderer", {}, 4).ok);
        const StructureComparison later = compareStructure(v, inputOf(here, &book));
        QCOMPARE(of(later, "P1").familyImpact.detached, 1);
        QVERIFY(later.stamp != c.stamp);
    }

    void adoptEverythingAndNothing()
    {
        Hierarchy there = withoutPeople(base());
        Project p1 = project("P1", "/home/anna/p1", "F2");
        p1.gates << Gate{GateKind::Test, {}, "g3", "Messen", {}};
        QVERIFY(there.removeProject("P2") && there.upsertFamily({"F1", "Erste"}) && there.upsertFamily({"F3", "Drei"}) && there.upsertProject(p1)
                && there.upsertProject(project("P3", "/home/anna/p3", "F3")) && there.upsertProject(project("P4", "/home/anna/p2")));
        const SavedView v = viewOf(there);
        const StructureInput in = inputOf(base());
        const StructureComparison seen = compareStructure(v, in);

        const StructureAdoption none = adoptStructure(v, in, seen, {});
        QVERIFY(none.ok());
        QCOMPARE(none.structure, in.here);

        const StructureAdoption all = adoptStructure(v, in, seen, {{"F1", "F2", "F3"}, {"P1", "P3", "P4"}});
        QVERIFY2(all.ok(), qPrintable(all.message));
        QCOMPARE(all.conflicts, QStringList{"P4"});
        const StructureComparison after = compareStructure(v, inputOf(all.structure));
        for (const FamilyComparison &f : after.families) QCOMPARE(f.match, Match::Equal);
        for (const ProjectComparison &p : after.projects) QCOMPARE(p.match, p.id == "P4" ? Match::Conflict : Match::Equal);
        QCOMPARE(all.structure.memberships(), in.here.memberships());
        QCOMPARE(*all.structure.project("P2"), *in.here.project("P2"));    // gibt es nur hier
        QVERIFY(Hierarchy::fromJson(all.structure.toJson(), std::make_unique<Hierarchy>().get()).ok());
    }

    void allOrNothing()
    {
        using Error = StructureAdoption::Error;
        Hierarchy there;
        QVERIFY(there.upsertFamily({"F3", "Drei"}) && there.upsertProject(project("P3", "/home/anna/p3")) && there.upsertProject(project("P4", "/home/anna/p4", "F3"))
                && there.upsertProject(project("P5", "/home/anna/p3")));
        const SavedView v = viewOf(there);
        const StructureInput in = inputOf(base());
        const StructureComparison seen = compareStructure(v, in);
        const auto refused = [&](const StructureAdoption &a, Error e) { return a.error == e && !a.message.isEmpty() && a.structure == in.here && a.conflicts.isEmpty(); };
        // P3 ginge jeweils; was danach kommt, nicht.
        QVERIFY(refused(adoptStructure(v, in, seen, {{}, {"P3", "P4"}}), Error::FamilyNotChosen));
        QVERIFY(refused(adoptStructure(v, in, seen, {{}, {"P3", "P5"}}), Error::Refused));          // dasselbe Verzeichnis
        QVERIFY(refused(adoptStructure(v, in, seen, {{}, {"P3", "gibt es nicht"}}), Error::UnknownChoice));
        QVERIFY(refused(adoptStructure(v, in, seen, {{"P3"}, {"P3"}}), Error::UnknownChoice));
        QVERIFY(adoptStructure(v, in, seen, {{"F3"}, {"P3", "P4"}}).ok());

        // Der Aufbau hier ist fast voll: Das zweite Projekt passt nicht mehr hinein.
        Hierarchy full = in.here;
        for (int i = int(full.projects().size()); i < hierarchy::limits::kMaxProjects - 1; ++i) {
            Project p;
            p.id = p.name = p.shortName = QStringLiteral("voll%1").arg(i);
            QVERIFY(full.upsertProject(p));
        }
        const StructureInput tight = inputOf(full);
        const StructureAdoption a = adoptStructure(v, tight, compareStructure(v, tight), {{"F3"}, {"P3", "P4"}});
        QCOMPARE(a.error, Error::Refused);
        QCOMPARE(a.structure, full);
    }

    /// Beide Systeme auf jedem Rechner: Ein Verzeichnis des eigenen wird nachgeschlagen, eines vom anderen nie, auch wenn
    /// `normalize` darin den Ordner eines hiesigen Projekts fände.
    void onlyPathsOfTheOwnSystemAreLookedUp_data()
    {
        QTest::addColumn<bool>("windows");
        QTest::addColumn<QString>("path");
        QTest::addColumn<QString>("known");
        QTest::addColumn<bool>("own");
        QTest::newRow("own, Unix") << false << "/home/anna/p7" << "/home/anna/p8" << true;
        QTest::newRow("own, Windows") << true << "C:\\anna\\p7" << "C:\\anna\\p8" << true;
        QTest::newRow("from Windows on Unix") << false << "C:\\anna\\p7" << "/home/anna/p8" << false;
        QTest::newRow("from Unix on Windows") << true << "/home/anna/p7" << "C:\\anna\\p8" << false;
    }
    void onlyPathsOfTheOwnSystemAreLookedUp()
    {
        QFETCH(bool, windows);
        QFETCH(QString, path);
        QFETCH(QString, known);
        QFETCH(bool, own);
        QCOMPARE(StructureInput().system, hostSystem());       // ohne Angabe gilt das System dieses Rechners
        Hierarchy here = base(), there;
        QVERIFY(here.upsertProject(project("P8", qPrintable(known))) && there.upsertProject(project("P7", qPrintable(path))));
        const SavedView v = viewOf(there);
        StructureInput in = inputOf(here);
        in.system = windows ? PathSystem::Windows : PathSystem::Posix;
        const StructureComparison before = compareStructure(v, in);
        QCOMPARE(of(before, "P7").match, Match::MissingHere);
        QVERIFY(adoptStructure(v, in, before, {{}, {"P7"}}).ok());

        // Das Verzeichnis ist inzwischen ein Verweis auf das eines anderen Projekts: derselbe Aufbau, ein anderer Fall.
        int asked = 0;
        in.normalize = [&](const QString &d) { asked += d == path; return d == path ? known : d; };
        const StructureComparison now = compareStructure(v, in);
        const StructureAdoption a = adoptStructure(v, in, before, {{}, {"P7"}});
        QCOMPARE(asked > 0, own);
        QCOMPARE(of(now, "P7").match, own ? Match::Conflict : Match::MissingHere);
        QCOMPARE(now.stamp != before.stamp, own);
        QCOMPARE(a.error, own ? StructureAdoption::Error::Changed : StructureAdoption::Error::None);
        QCOMPARE(a.structure.project("P7") != nullptr, !own);
    }

    void aStaleComparisonIsRefused()
    {
        using Error = StructureAdoption::Error;
        const Hierarchy here = base();
        Project p = project("P1", "/home/anna/p1", "F1");
        p.release = ReleaseRule::HumanOnly;
        const SavedView v = viewWith(p);
        taskbook::Book book;
        const StructureComparison seen = compareStructure(v, inputOf(here, &book));
        const StructureChoice choice{{}, {"P1"}};
        QVERIFY(adoptStructure(v, inputOf(here, &book), seen, choice).ok());

        Hierarchy moved = here;
        QVERIFY(moved.clearMembership("w1"));
        const StructureAdoption a = adoptStructure(v, inputOf(moved, &book), seen, choice);
        QCOMPARE(a.error, Error::Changed);
        QCOMPARE(a.structure, moved);
        QVERIFY(adoptStructure(v, inputOf(moved, &book), a.comparison, choice).ok());      // mit dem neuen Vergleich geht es

        // Der Aufbau ist gleich, aber inzwischen träfe es einen Auftrag; oder die Sicht selbst ist eine andere.
        const auto task = book.assign(here, Caller::session("c1"), "w1", "Neu", {}, 1);
        QVERIFY(task.ok);
        const StructureComparison now = compareStructure(v, inputOf(here, &book));
        QVERIFY(now.stamp != seen.stamp);
        QCOMPARE(adoptStructure(v, inputOf(here, &book), seen, choice).error, Error::Changed);
        // Gleich viele Aufträge, aber andere: Auch das hat der Mensch so nicht gesehen.
        Project bare = project("P1", "/home/anna/p1", "F1");
        bare.gates.clear();
        const SavedView w = viewWith(bare);
        taskbook::OpArgs args;
        args.commit = "abcdef0123456789";
        QVERIFY(book.assign(here, Caller::session("c1"), "w1", "Zweiter", {}, 2).ok);
        const auto refs = {book.tasks()[0].ref, book.tasks()[1].ref};
        const auto waiting = [&](const taskbook::TaskRef &ref) {
            taskbook::Book b = book;
            if (!b.apply(here, Caller::session("w1"), ref, Op::Start, args, 3).ok || !b.apply(here, Caller::session("w1"), ref, Op::Submit, args, 4).ok) qFatal("submit");
            return compareStructure(w, inputOf(here, &b));
        };
        const StructureComparison a1 = waiting(*refs.begin()), a2 = waiting(*(refs.begin() + 1));
        QCOMPARE(kinds(of(a1, "P1").consequences), kinds(of(a2, "P1").consequences));
        QVERIFY(a1.stamp != a2.stamp);

        // Die Rechte sind inzwischen andere.
        StructureInput in = inputOf(here);
        const QByteArray plain = compareStructure(v, in).stamp;
        in.rights.mode = in.rights.mode == roleaudit::Mode::Enforce ? roleaudit::Mode::Off : roleaudit::Mode::Enforce;
        QVERIFY(compareStructure(v, in).stamp != plain);
        // Dass ein Verzeichnis inzwischen zu einem anderen Projekt führt, prüft `onlyPathsOfTheOwnSystemAreLookedUp`.

        p.shortName = "X";
        QCOMPARE(adoptStructure(viewWith(p), inputOf(here, &book), now, choice).error, Error::Changed);
    }

    /// Geschrieben wird der Wert über die vorhandenen Wege, und offene Aufträge folgen dort.
    void theResultGoesThroughBothWaysOfWriting()
    {
        QTemporaryDir dir;
        HierarchyStore store(dir.filePath("h.json"), dir.filePath("audit.jsonl"));
        store.setSaveDelayMs(0);
        store.setSwitchableForTest(true);
        store.load();
        TaskBookStore book(dir.filePath("t.json"));
        book.setSaveDelayMs(0);
        book.load();
        book.followHierarchy(&store);
        QVERIFY(store.enforcesFirstSetup());

        // Erster Aufbau hier: `commitSetup`.
        const SavedView first = viewOf(base());
        StructureInput in = inputOf(store.hierarchy(), &book.book());
        StructureComparison seen = compareStructure(first, in);
        QVERIFY(seen.nothingHere);
        StructureAdoption a = adoptStructure(first, in, seen, {{"F1", "F2"}, {"P1", "P2"}});
        QVERIFY(a.ok());
        QString why;
        QVERIFY2(store.commitSetup(a.structure, &why), qPrintable(why));
        QCOMPARE(store.checkMode(), roleaudit::Mode::Enforce);
        QCOMPARE(withoutPeople(store.hierarchy()), withoutPeople(base()));

        // Danach: `commit`. Ein zur Prüfung gemeldeter Auftrag, dessen Prüfschritte wegfallen, ist damit durch.
        for (const Membership &m : base().memberships()) QVERIFY(store.setMembership(m));
        const auto task = book.assign(store.hierarchy(), Caller::session("c1"), "w1", "Auftrag", {});
        QVERIFY(task.ok);
        const auto ref = book.book().tasks().first().ref;
        taskbook::OpArgs args;
        QVERIFY(book.apply(store.hierarchy(), Caller::session("w1"), ref, Op::Start, args).ok);
        args.commit = "abcdef0123456789";
        QVERIFY(book.apply(store.hierarchy(), Caller::session("w1"), ref, Op::Submit, args).ok);
        QCOMPARE(book.book().find(ref)->state, taskbook::State::InReview);
        Project p = project("P1", "/home/anna/p1", "F1");
        p.gates.clear();
        const SavedView second = viewWith(p);
        in = inputOf(store.hierarchy(), &book.book());
        seen = compareStructure(second, in);
        QVERIFY(kinds(of(seen, "P1").consequences).contains("approved-now"));
        a = adoptStructure(second, in, seen, {{}, {"P1"}});
        QVERIFY(a.ok());
        QCOMPARE(book.book().find(ref)->state, taskbook::State::InReview);     // gerechnet ist nichts geschehen
        QVERIFY(store.commit(a.structure, &why));
        QCOMPARE(book.book().find(ref)->state, taskbook::State::Approved);
        QCOMPARE(store.hierarchy().memberships(), base().memberships());
    }

    void rightsAreComparedAndNeverChanged()
    {
        using M = roleaudit::Mode;
        using U = roleenforce::UnknownCaller;
        using R = RightsComparison::Relation;
        const Rights mid{M::Log, U::Read};
        QCOMPARE(compareRights(std::nullopt, mid).relation, R::NotSaved);
        QCOMPARE(compareRights(mid, mid).relation, R::Same);
        QCOMPARE(compareRights(Rights{M::Enforce, U::Read}, mid).relation, R::Stricter);
        QCOMPARE(compareRights(Rights{M::Log, U::Deny}, mid).relation, R::Stricter);
        QCOMPARE(compareRights(Rights{M::Enforce, U::Deny}, mid).relation, R::Stricter);
        QCOMPARE(compareRights(Rights{M::Off, U::Read}, mid).relation, R::Weaker);
        QCOMPARE(compareRights(Rights{M::Log, U::Allow}, mid).relation, R::Weaker);
        QCOMPARE(compareRights(Rights{M::Off, U::Deny}, mid).relation, R::Mixed);
        QCOMPARE(compareRights(Rights{M::Enforce, U::Allow}, mid).relation, R::Mixed);

        // Vergleichen, übernehmen und schreiben lässt die Stufe stehen, wo es schon einen Aufbau gibt.
        QTemporaryDir dir;
        HierarchyStore store(dir.filePath("h.json"), dir.filePath("audit.jsonl"));
        store.setSwitchableForTest(true);
        store.load();
        store.replace(base());
        QVERIFY(store.saveRights(M::Log, U::Read));
        Project p = project("P1", "/home/anna/p1", "F1");
        p.name = "Neu";
        for (const Rights there : {Rights{M::Off, U::Allow}, Rights{M::Enforce, U::Deny}}) {
            SavedView v = viewWith(p);
            v.rights = there;
            StructureInput in = inputOf(store.hierarchy());
            in.rights = {store.checkMode(), store.unknownCaller()};
            const StructureComparison c = compareStructure(v, in);
            QVERIFY(c.rights.relation != R::Same);
            QVERIFY(c.rights.there == there);
            const StructureAdoption a = adoptStructure(v, in, c, {{}, {"P1"}});
            QVERIFY(a.ok() && store.commit(a.structure) && store.commitSetup(a.structure));
            store.reloadSettings();
            QCOMPARE(store.checkMode(), M::Log);
            QCOMPARE(store.unknownCaller(), U::Read);
            p.name += "er";
        }
    }

    /// Der Dialog soll auch bei vielen Projekten aufgehen.
    void manyProjectsAreCompared()
    {
        Hierarchy here, there;
        for (int i = 0; i < 100; ++i) {
            Project p = project(qPrintable(QStringLiteral("P%1").arg(i)), qPrintable(QStringLiteral("/home/anna/%1").arg(i)));
            QVERIFY(here.upsertProject(p) && here.setMembership({p.id + "w", {NodeKind::Project, p.id}, Role::Worker, {}}));
            p.gates[0].name = "Anders";
            QVERIFY(there.upsertProject(p));
        }
        QElapsedTimer t;
        t.start();
        const StructureComparison c = compareStructure(viewOf(there), inputOf(here));
        qInfo() << "100 abweichende Projekte:" << t.elapsed() << "ms";
        QCOMPARE(c.projects.size(), 100);
        for (const ProjectComparison &p : c.projects) QCOMPARE(p.match, Match::Differs);
    }
};

}  // namespace qtmux

QTEST_GUILESS_MAIN(qtmux::TestSavedViewStructure)
#include "tst_savedviewstructure.moc"
