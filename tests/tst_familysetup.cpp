#include <QtTest>
#include <QTemporaryDir>

#include "FamilySetup.h"
#include "HierarchyStore.h"
#include "TaskBookStore.h"

/// Handgriffe an der Familien-Ebene (QTMUX-170, G3): anlegen, umbenennen, Projekt zuordnen mit
/// Auskunft vorher und Bestätigung genau dieses Stands.
namespace qtmux {

using namespace hierarchy;
using roleaccess::Caller;

class TestFamilySetup : public QObject {
    Q_OBJECT

    struct Rig {
        QTemporaryDir dir;
        HierarchyStore store;
        TaskBookStore book;
        FamilySetup setup;
        Rig()
            : store(dir.filePath(QStringLiteral("h.json")), dir.filePath(QStringLiteral("a.jsonl"))),
              book(dir.filePath(QStringLiteral("t.json")))
        {
            store.setSaveDelayMs(0);
            store.load();
            book.setSaveDelayMs(0);
            book.load();
            Hierarchy h;
            h.upsertFamily({"F1", "Werkzeuge"});
            h.upsertFamily({"F2", "andere"});
            Project p;
            p.id = p.shortName = QStringLiteral("P1");
            p.name = QStringLiteral("Alpha");
            p.familyId = QStringLiteral("F1");
            p.gates = {Gate{GateKind::Test, {}}};
            p.release = ReleaseRule::NextHigher;
            h.upsertProject(p);
            h.setMembership({"m1", {NodeKind::Family, "F1"}, Role::MetaCoordinator, {}});
            h.setMembership({"tf", {NodeKind::Family, "F1"}, Role::Tester, {}});
            h.setMembership({"c1", {NodeKind::Project, "P1"}, Role::Coordinator, {}});
            h.setMembership({"w1", {NodeKind::Project, "P1"}, Role::Worker, {}});
            store.replace(h);
            setup.m_storeForTest = &store;
            setup.m_bookForTest = &book;
        }
        QString familyOf(const char *p) const { return store.hierarchy().project(QString::fromLatin1(p))->familyId; }
    };

private slots:
    void createAndRename()
    {
        Rig rig;
        QVariantList f = rig.setup.families();
        QCOMPARE(f.size(), 2);
        QCOMPARE(f.first().toMap().value("name").toString(), QStringLiteral("andere"));
        QCOMPARE(f.last().toMap().value("projects").toInt(), 1);
        QCOMPARE(f.last().toMap().value("sessions").toInt(), 2);
        const QVariantMap made = rig.setup.createFamily(" Neu ");
        QVERIFY(made.value("ok").toBool());
        QCOMPARE(rig.store.hierarchy().family(made.value("familyId").toString())->name, QStringLiteral("Neu"));
        const QVariantMap twice = rig.setup.createFamily("neu");
        QVERIFY(!twice.value("ok").toBool() && !twice.value("error").toString().isEmpty());
        QCOMPARE(rig.store.hierarchy().families().size(), 3);
        QVERIFY(!rig.setup.renameFamily("F2", "werkzeuge").value("ok").toBool());
        QVERIFY(rig.setup.renameFamily("F2", "Zwei").value("ok").toBool());
        QCOMPARE(rig.store.hierarchy().family("F2")->name, QStringLiteral("Zwei"));
        // Übersteht den Neustart.
        HierarchyStore again(rig.store.filePath());
        again.load();
        QCOMPARE(again.hierarchy(), rig.store.hierarchy());
    }

    /// H5: „Gelungen“ heißt gespeichert. Scheitert das Schreiben, steht der alte Stand wieder da.
    void nothingIsReportedAsDoneThatIsNotSaved()
    {
        Rig rig;
        const Hierarchy before = rig.store.hierarchy();
        const QString confirm = rig.setup.planMove("P1", "F2").value("confirm").toString();
        QSignalSpy changed(&rig.store, &HierarchyStore::changed);
        rig.store.setWriterForTest([](const QString &, const QByteArray &, QString *why) {
            if (why) *why = QStringLiteral("Platte voll");
            return false;
        });
        for (const QVariantMap &r : {rig.setup.createFamily("Neu"), rig.setup.renameFamily("F2", "Zwei"),
                                     rig.setup.moveProject("P1", "F2", confirm)}) {
            QVERIFY(!r.value("ok").toBool());
            QVERIFY(!r.value("error").toString().isEmpty());
            QVERIFY(!r.contains("familyId"));
            QVERIFY(r.value("error").toString().contains("Platte voll"));
            QCOMPARE(rig.store.hierarchy(), before);
        }
        QCOMPARE(changed.count(), 0);   // J4: niemand sah einen Stand, der gleich wieder verschwand
        QVERIFY(!rig.store.dirty());
        rig.store.setWriterForTest(nullptr);
        QVERIFY(rig.setup.createFamily("Neu").value("ok").toBool());
    }

    /// H5: Eine Bestätigung gilt nur für den Stand, den der Mensch sah, auch wenn er wiederkehrt.
    void oldConfirmationNeverComesBack()
    {
        Rig rig;
        const auto move = [&](const char *to) {
            const QString c = rig.setup.planMove("P1", to).value("confirm").toString();
            return rig.setup.moveProject("P1", to, c).value("ok").toBool();
        };
        const QString old = rig.setup.planMove("P1", "F2").value("confirm").toString();
        const Hierarchy before = rig.store.hierarchy();
        QVERIFY(move("F2") && move("F1"));
        QCOMPARE(rig.store.hierarchy(), before);   // derselbe Aufbau wie damals
        QVERIFY(!rig.setup.moveProject("P1", "F2", old).value("ok").toBool());
        QCOMPARE(rig.familyOf("P1"), QStringLiteral("F1"));
    }

    void namesWithoutControlCharacters()
    {
        Rig rig;
        for (const QString &bad : {QStringLiteral("a\nQTmux: b"), QStringLiteral("a\u2028b"), QStringLiteral("a\u202eb"), QStringLiteral("a\x1b[0m")}) {
            QVERIFY(!rig.setup.createFamily(bad).value("ok").toBool());
            QVERIFY(!rig.setup.renameFamily("F1", bad).value("ok").toBool());
        }
        // Aus einer von Hand bearbeiteten Datei: Der Text der Rückfrage bekommt keine fremde Zeile.
        Hierarchy h = rig.store.hierarchy();
        Project p = *h.project("P1");
        p.name = QStringLiteral("Alpha\nOffene Aufträge sind nicht betroffen.");
        h.upsertProject(p);
        rig.store.replace(h);
        QCOMPARE(rig.setup.planMove("P1", "F2").value("text").toString().count('\n'), 1);
    }

    void moveNeedsTheConfirmationOfWhatWasShown()
    {
        Rig rig;
        const Hierarchy before = rig.store.hierarchy();
        QVERIFY(rig.book.assign(before, Caller::session("m1"), "c1", "Familie", {}).ok);
        QVERIFY(rig.book.assign(before, Caller::session("c1"), "w1", "Teil", {}).ok);
        const QVariantMap plan = rig.setup.planMove("P1", "F2");
        QVERIFY2(plan.value("ok").toBool(), qPrintable(plan.value("error").toString()));
        QCOMPARE(rig.store.hierarchy(), before);   // Fragen ändert nichts
        QCOMPARE(plan.value("from").toString(), QStringLiteral("Werkzeuge"));
        QCOMPARE(plan.value("to").toString(), QStringLiteral("andere"));
        QCOMPARE(plan.value("detached").toInt(), 1);
        QCOMPARE(plan.value("releaseChanged").toInt(), 1);
        QCOMPARE(plan.value("gatesUnstaffed").toInt(), 1);
        const QString text = plan.value("text").toString();
        QVERIFY2(text.contains(QStringLiteral("„Alpha“")) && text.contains(QStringLiteral("verwaist")), qPrintable(text));
        QVERIFY(!text.contains(QStringLiteral("nicht betroffen")));

        // Ohne, mit falscher und mit veralteter Bestätigung: nichts geschieht.
        QVERIFY(!rig.setup.moveProject("P1", "F2", {}).value("ok").toBool());
        QVERIFY(!rig.setup.moveProject("P1", {}, plan.value("confirm").toString()).value("ok").toBool());
        QVERIFY(rig.book.assign(before, Caller::session("c1"), "w1", "Dazwischen", {}).ok);
        const QVariantMap stale = rig.setup.moveProject("P1", "F2", plan.value("confirm").toString());
        QVERIFY(!stale.value("ok").toBool());
        QVERIFY(stale.value("error").toString().contains(QStringLiteral("noch einmal")));
        QCOMPARE(rig.familyOf("P1"), QStringLiteral("F1"));
        // Auch ein Tausch bei gleicher Zahl gilt als Änderung.
        const QString seen = rig.setup.planMove("P1", "F2").value("confirm").toString();
        QVERIFY(rig.book.apply(before, Caller::session("c1"), taskbook::TaskRef{{NodeKind::Project, "P1"}, 1},
                               taskbook::Op::Withdraw, {}).ok);
        QVERIFY(rig.book.assign(before, Caller::session("c1"), "w1", "Tausch", {}).ok);
        QVERIFY(!rig.setup.moveProject("P1", "F2", seen).value("ok").toBool());

        QVERIFY(rig.setup.moveProject("P1", "F2", rig.setup.planMove("P1", "F2").value("confirm").toString()).value("ok").toBool());
        QCOMPARE(rig.familyOf("P1"), QStringLiteral("F2"));
        QVERIFY(!rig.setup.planMove("P1", "F2").value("ok").toBool());   // steht schon dort
        // Herausnehmen, ohne betroffene Aufträge der zweiten Familie.
        const QVariantMap out = rig.setup.planMove("P1", {});
        QVERIFY(out.value("ok").toBool());
        QVERIFY(out.value("text").toString().contains(QStringLiteral("nicht betroffen")));
        QVERIFY(rig.setup.moveProject("P1", {}, out.value("confirm").toString()).value("ok").toBool());
        QCOMPARE(rig.familyOf("P1"), QString());
        QVERIFY(!rig.setup.planMove("P0", "F1").value("ok").toBool());
        QVERIFY(!rig.setup.planMove("P1", "F0").value("ok").toBool());
    }

    static QStringList ids(std::initializer_list<const char *> l) { QStringList o; for (const char *c : l) o << QString::fromLatin1(c); return o; }
    static void addProject(Rig &rig, const char *id, const char *family)
    {
        Project p;
        p.id = p.shortName = QString::fromLatin1(id);
        p.name = QStringLiteral("Projekt %1").arg(p.id);
        p.familyId = QString::fromLatin1(family);
        QVERIFY(rig.store.upsertProject(p));
    }
    static QVariantMap apply(Rig &rig, const QString &family, const QString &name, const QStringList &projects)
    {
        return rig.setup.applyFamily(family, name, projects, rig.setup.planFamily(family, projects).value("confirm").toString());
    }

    /// F3: Name und Projekte in einem Schritt, mit null, einem und mehreren Projekten.
    void familyWithItsProjectsInOneStep()
    {
        Rig rig;
        addProject(rig, "P2", "");
        addProject(rig, "P3", "");
        QVariantMap r = apply(rig, {}, "Leer", {});
        QVERIFY(r.value("ok").toBool());
        QVERIFY(rig.store.hierarchy().family(r.value("familyId").toString()));
        r = apply(rig, {}, "Eins", ids({"P2"}));
        const QString one = r.value("familyId").toString();
        QCOMPARE(rig.familyOf("P2"), one);
        // Mehrere, eines davon aus einer anderen Familie: Das steht vorher da.
        const QVariantMap plan = rig.setup.planFamily({}, ids({"P1", "P2", "P3"}));
        QCOMPARE(plan.value("text").toString(), QStringLiteral("Projekte, die dafür eine andere Familie verlassen: 2 (Alpha aus „Werkzeuge“, Projekt P2 aus „Eins“)"));
        QCOMPARE(rig.familyOf("P1"), QStringLiteral("F1"));
        r = apply(rig, {}, "Alle", ids({"P1", "P2", "P3"}));
        const QString all = r.value("familyId").toString();
        for (const char *p : {"P1", "P2", "P3"}) QCOMPARE(rig.familyOf(p), all);
        // Umbenennen und Häkchen weg im selben Schritt.
        QVERIFY(rig.setup.planFamily(all, ids({"P3"})).value("text").toString().contains(QStringLiteral("zu keiner Familie gehören: 2 (Alpha, Projekt P2)")));
        QVERIFY(apply(rig, all, "Rest", ids({"P3"})).value("ok").toBool());
        QCOMPARE(rig.familyOf("P1"), QString());
        QCOMPARE(rig.familyOf("P3"), all);
        QCOMPARE(rig.store.hierarchy().family(all)->name, QStringLiteral("Rest"));
        // Nichts Bemerkenswertes: kein Text.
        QCOMPARE(rig.setup.planFamily(all, ids({"P2", "P3"})).value("text").toString(), QString());
        HierarchyStore again(rig.store.filePath());
        again.load();
        QCOMPARE(again.hierarchy(), rig.store.hierarchy());
    }

    /// F3: Scheitert etwas mittendrin, ist nichts geschehen, und die Antwort nennt das Projekt.
    void aFailureInTheMiddleChangesNothing()
    {
        Rig rig;
        addProject(rig, "P2", "");
        const Hierarchy before = rig.store.hierarchy();
        const auto untouched = [&] { return rig.store.hierarchy() == before; };
        QVariantMap r = rig.setup.planFamily({}, ids({"P2", "weg"}));
        QCOMPARE(r.value("projectId").toString(), QStringLiteral("weg"));
        QVERIFY(!r.value("ok").toBool() && !r.value("error").toString().isEmpty());
        r = rig.setup.applyFamily({}, "Neu", ids({"P2", "weg"}), "x");
        QCOMPARE(r.value("projectId").toString(), QStringLiteral("weg"));
        QVERIFY(untouched());
        QVERIFY(!apply(rig, {}, "werkzeuge", ids({"P2"})).value("ok").toBool() && untouched());   // Name vergeben
        QVERIFY(!apply(rig, "F0", "Neu", ids({"P2"})).value("ok").toBool() && untouched());
        const QString confirm = rig.setup.planFamily({}, ids({"P2"})).value("confirm").toString();
        QVERIFY(!rig.setup.applyFamily({}, "Neu", ids({"P1"}), confirm).value("ok").toBool() && untouched());   // andere Häkchen
        QVERIFY(!rig.setup.applyFamily({}, "Neu", ids({"P2"}), {}).value("ok").toBool() && untouched());
        rig.store.setWriterForTest([](const QString &, const QByteArray &, QString *why) { *why = QStringLiteral("Platte voll"); return false; });
        r = rig.setup.applyFamily({}, "Neu", ids({"P2"}), confirm);
        QVERIFY(r.value("error").toString().contains("Platte voll") && untouched());
        rig.store.setWriterForTest(nullptr);
        QVERIFY(rig.setup.applyFamily({}, "Neu", ids({"P2"}), confirm).value("ok").toBool());
        // Seither hat sich der Aufbau geändert: Die alte Bestätigung gilt nicht mehr.
        const QString old = rig.setup.planFamily("F2", ids({"P1"})).value("confirm").toString();
        addProject(rig, "P4", "");
        QVERIFY(!rig.setup.applyFamily("F2", "andere", ids({"P1"}), old).value("ok").toBool());
        QCOMPARE(rig.familyOf("P1"), QStringLiteral("F1"));
    }

    void projectsNameTheirFamily()
    {
        Rig rig;
        addProject(rig, "P2", "");
        const QVariantList l = rig.setup.projects();
        QCOMPARE(l.size(), 2);
        QCOMPARE(l.first().toMap().value("label").toString(), QStringLiteral("Alpha (in der Familie „Werkzeuge“)"));
        QCOMPARE(l.last().toMap().value("label").toString(), QStringLiteral("Projekt P2"));
    }

    /// F7: Projekte bleiben, Sitzungen an der Familie verlieren den Platz, offene Aufträge der
    /// Familie werden zurückgezogen. Danach steht keiner ohne Knoten im Buch, auch nach einem Neustart.
    void dissolvingLeavesNothingBehind()
    {
        Rig rig;
        rig.book.followHierarchy(&rig.store);
        const auto &h = [&]() -> const Hierarchy & { return rig.store.hierarchy(); };
        for (int i = 1; i <= 10; ++i)
            QVERIFY(rig.book.assign(h(), Caller::session("m1"), "c1", QStringLiteral("Familie %1").arg(i), {}).ok);
        const auto own = rig.book.assign(h(), Caller::session("c1"), "w1", "Im Projekt", {});
        QVERIFY(own.ok);
        const QVariantMap plan = rig.setup.planDissolve("F1", {{"m1", "#4 <b>Meta</b>"}});
        const QString text = plan.value("text").toString();
        QVERIFY2(text.contains(QStringLiteral("„Werkzeuge“")) && text.contains(QStringLiteral("gehören: 1 (Alpha)")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("weiterlaufen: 2 (")) && text.contains(QStringLiteral("#4 <b>Meta</b> als Meta-Coordinator")), qPrintable(text));
        for (int i = 1; i <= 10; ++i) QVERIFY2(text.contains(QStringLiteral("„Familie %1“").arg(i)), qPrintable(text));   // jeder einzeln
        QVERIFY2(text.contains(QStringLiteral("„Im Projekt“")) && !text.contains(QStringLiteral("verwaist")), qPrintable(text));
        QCOMPARE(plan.value("familyTasks").toInt(), 10);
        QCOMPARE(h().families().size(), 2);   // noch nichts geschehen
        QVERIFY(!rig.setup.dissolveFamily("F1", {}).value("ok").toBool());

        // Ein neuer Titel macht die Bestätigung nicht ungültig, ein neuer Auftrag schon.
        QCOMPARE(rig.setup.planDissolve("F1", {{"m1", "anders"}}).value("confirm"), plan.value("confirm"));
        QVERIFY(rig.book.assign(h(), Caller::session("m1"), "c1", "Später", {}).ok);
        QVERIFY(!rig.setup.dissolveFamily("F1", plan.value("confirm").toString()).value("ok").toBool());
        QVERIFY(h().family("F1"));

        // Lässt sich der Aufbau nicht speichern, bleibt alles, auch die Aufträge.
        rig.store.setWriterForTest([](const QString &, const QByteArray &, QString *why) { *why = QStringLiteral("Platte voll"); return false; });
        const QString confirm = rig.setup.planDissolve("F1").value("confirm").toString();
        QVERIFY(!rig.setup.dissolveFamily("F1", confirm).value("ok").toBool());
        QCOMPARE(rig.book.book().openCount(), 12);
        rig.store.setWriterForTest(nullptr);

        QVERIFY(rig.setup.dissolveFamily("F1", confirm).value("ok").toBool());
        QVERIFY(!h().family("F1") && h().family("F2"));
        QCOMPARE(rig.familyOf("P1"), QString());
        QVERIFY(!h().membershipOf("m1") && !h().membershipOf("tf") && h().membershipOf("c1"));
        const auto noneLost = [](const taskbook::Book &b, const Hierarchy &x) {
            for (const taskbook::Task &t : b.tasks())
                if (!taskbook::isClosed(t.state) && !x.hasNode(t.ref.node)) return false;
            return true;
        };
        QVERIFY(noneLost(rig.book.book(), h()));
        QCOMPARE(rig.book.book().openCount(), 1);   // der im Projekt läuft weiter
        HierarchyStore h2(rig.store.filePath());
        h2.load();
        TaskBookStore b2(rig.dir.filePath(QStringLiteral("t.json")));
        b2.load();
        QCOMPARE(h2.hierarchy(), h());
        QVERIFY(noneLost(b2.book(), h2.hierarchy()));
        QCOMPARE(b2.book().openCount(), 1);
    }

    void dissolvingAnEmptyFamily()
    {
        Rig rig;
        const QVariantMap plan = rig.setup.planDissolve("F2");
        QCOMPARE(plan.value("text").toString(), QStringLiteral("Die Familie „andere“ wird aufgelöst. Ihre Projekte bleiben, und keine Sitzung wird beendet.\nOffene Aufträge sind nicht betroffen."));
        QVERIFY(rig.setup.dissolveFamily("F2", plan.value("confirm").toString()).value("ok").toBool());
        QVERIFY(!rig.store.hierarchy().family("F2"));
        QVERIFY(!rig.setup.planDissolve("F2").value("ok").toBool());
    }
};

}  // namespace qtmux

QTEST_GUILESS_MAIN(qtmux::TestFamilySetup)
#include "tst_familysetup.moc"
