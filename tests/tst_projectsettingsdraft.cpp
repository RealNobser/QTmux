#include <QtTest>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QSignalSpy>
#include <QMap>
#include <QTemporaryDir>

#include "HierarchyStore.h"
#include "ProjectDraft.h"
#include "ProjectSettingsDraft.h"
#include "TaskBookStore.h"

namespace qtmux {

using namespace hierarchy;
using taskbook::Op;
using taskbook::OpArgs;
using taskbook::State;
using taskbook::TaskRef;
using taskbook::Verdict;

namespace {
const QString A = QStringLiteral("aaaaaaa1111");

QVariantMap at(const QVariantList &list, const char *key, const QString &value)
{
    for (const QVariant &v : list)
        if (v.toMap().value(QString::fromLatin1(key)).toString() == value) return v.toMap();
    return {};
}
QStringList column(const QVariantList &list, const char *key)
{
    QStringList out;
    for (const QVariant &v : list) out << v.toMap().value(QString::fromLatin1(key)).toString();
    return out;
}
}  // namespace

/// Entwurf der Projekteinstellungen (QTMUX-187) am echten Aufbau und Auftragsbuch.
class TestProjectSettingsDraft : public QObject {
    Q_OBJECT

    /// P1 in F1: „Unit-Tests“ (u), „Lesen“ (s, verlangt intern). t1, r1 am Projekt, rf (intern) an der Familie.
    struct Rig {
        QTemporaryDir dir;
        HierarchyStore store;
        TaskBookStore book;
        ProjectSettingsDraft draft;
        Rig() : store(dir.filePath("h.json"), dir.filePath("a.jsonl")), book(dir.filePath("t.json"))
        {
            store.setSaveDelayMs(0);
            store.load();
            book.setSaveDelayMs(0);
            book.setRetryDelayMs(0);
            book.load();
            Hierarchy h;
            h.upsertFamily({"F1", "Werkzeuge"});
            Project p;
            p.id = QStringLiteral("P1");
            p.name = QStringLiteral("Alpha");
            p.familyId = QStringLiteral("F1");
            p.reviewProfiles = QStringList{"intern", "extern"};
            p.gates = {Gate{GateKind::Test, {}, "u", "Unit-Tests", "Alle Tests."}, Gate{GateKind::Review, "intern", "s", "Lesen", {}}};
            p.release = ReleaseRule::HumanOnly;
            h.upsertProject(p);
            const NodeRef P{NodeKind::Project, "P1"}, F{NodeKind::Family, "F1"};
            h.setMembership({"m1", F, Role::MetaCoordinator, {}});
            h.setMembership({"rf", F, Role::Reviewer, "intern"});
            h.setMembership({"c1", P, Role::Coordinator, {}});
            h.setMembership({"w1", P, Role::Worker, {}});
            h.setMembership({"t1", P, Role::Tester, {}});
            h.setMembership({"r1", P, Role::Reviewer, "intern"});
            store.replace(h);
            book.followHierarchy(&store);
            draft.m_storeForTest = &store;
            draft.m_bookForTest = &book;
            draft.watch();
        }
        const Hierarchy &h() const { return store.hierarchy(); }
        const Project &p() const { return *h().project("P1"); }
        QString pid(const char *name) const { return p().profileDetails.value(QString::fromLatin1(name)).id; }
        QString profileOf(const char *uid) const { return h().membershipOf(QString::fromLatin1(uid))->reviewProfile; }
        /// Der Entwurf, wie ihn der Dialog aus `load` baut.
        QVariantMap open() const
        {
            const QVariantMap s = draft.load("P1");
            QVariantList steps, profiles;
            for (const QVariant &v : s.value("steps").toList()) {
                const QVariantMap m = v.toMap();
                steps << QVariantMap{{"id", m["id"]}, {"isNew", false}, {"name", m["name"]}, {"kind", m["kind"]},
                                     {"profile", m["profile"]}, {"instructions", m["instructions"]}};
            }
            for (const QVariant &v : s.value("profiles").toList()) {
                const QVariantMap m = v.toMap();
                profiles << QVariantMap{{"id", m["id"]}, {"isNew", false}, {"name", m["name"]}, {"description", m["description"]}};
            }
            return {{"base", s["base"]}, {"steps", steps}, {"profiles", profiles}, {"maxSessions", s["maxSessions"]}, {"release", s["release"]}};
        }
        QVariantMap plan(const QVariantMap &d) const { return draft.plan("P1", d); }
        QVariantMap save(const QVariantMap &d, bool ack = false)
        {
            return draft.save("P1", d, plan(d).value("confirm").toString(), ack);
        }
        void must(const char *who, const TaskRef &r, Op op, const OpArgs &a = {})
        {
            const taskbook::Result x = book.apply(h(), roleaccess::Caller::session(QString::fromLatin1(who)), r, op, a);
            if (!x.ok) qFatal("%s: %s", qPrintable(taskbook::opKey(op)), qPrintable(x.message()));
        }
        TaskRef task(State s, const QString &title = QStringLiteral("Titel"))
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
        State state(const TaskRef &r) const { return book.book().find(r)->state; }
    };
    static void edit(QVariantMap *d, const char *list, int i, const char *key, const QVariant &value)
    {
        QVariantList l = d->value(QString::fromLatin1(list)).toList();
        QVariantMap m = l.at(i).toMap();
        m.insert(QString::fromLatin1(key), value);
        l[i] = m;
        d->insert(QString::fromLatin1(list), l);
    }
    static void removeAt(QVariantMap *d, const char *list, int i)
    {
        QVariantList l = d->value(QString::fromLatin1(list)).toList();
        l.removeAt(i);
        d->insert(QString::fromLatin1(list), l);
    }
    static void add(QVariantMap *d, const char *list, const QVariantMap &m)
    {
        QVariantList l = d->value(QString::fromLatin1(list)).toList();
        l << m;
        d->insert(QString::fromLatin1(list), l);
    }
    static QVariantMap newStep(const char *id, const char *name, const char *kind = "test", const QString &profile = {})
    {
        return {{"id", id}, {"isNew", true}, {"name", QString::fromUtf8(name)}, {"kind", kind}, {"profile", profile}, {"instructions", ""}};
    }
    static QStringList kinds(const QVariantMap &plan) { return column(plan.value("consequences").toList(), "kind"); }
    static QStringList dropped(const QVariantMap &plan) { return column(plan.value("dropped").toList(), "what"); }

private slots:
    void loadNamesCheckersAndProfiles()
    {
        Rig rig;
        const QVariantMap s = rig.draft.load("P1");
        QVERIFY(s.value("ok").toBool());
        const QVariantList steps = s.value("steps").toList();
        QCOMPARE(column(steps, "name"), (QStringList{"Unit-Tests", "Lesen"}));
        QCOMPARE(steps.at(0).toMap().value("instructions").toString(), QStringLiteral("Alle Tests."));
        QCOMPARE(steps.at(1).toMap().value("profile").toString(), rig.pid("intern"));
        const QVariantList who = steps.at(1).toMap().value("checkers").toList();
        QCOMPARE(column(who, "uid"), (QStringList{"r1", "rf"}));
        QCOMPARE(who.at(0).toMap().value("family").toBool(), false);
        QCOMPARE(who.at(1).toMap().value("family").toBool(), true);
        QCOMPARE(who.at(1).toMap().value("role").toString(), QStringLiteral("reviewer"));
        const QVariantMap intern = at(s.value("profiles").toList(), "name", "intern");
        QCOMPARE(intern.value("requiredBy").toStringList(), QStringList{"s"});
        QCOMPARE(column(intern.value("reviewers").toList(), "uid"), (QStringList{"r1", "rf"}));
        QCOMPARE(s.value("sessions").toInt(), 4);
        QCOMPARE(rig.draft.load("weg").value("error").toString(), QStringLiteral("project-gone"));
        QCOMPARE(rig.draft.plan("weg", rig.open()).value("error").toString(), QStringLiteral("project-gone"));
        QCOMPARE(rig.draft.save("weg", rig.open(), "x").value("error").toString(), QStringLiteral("project-gone"));
    }

    // Was der Dialog vor dem Speichern über Prüfer und Prüfprofile sagt, gilt danach genauso. Verglichen wird unter
    // den Namen: Die Kennung eines neuen Prüfprofils entsteht erst beim Speichern.
    void whatIsShownBeforeSavingHoldsAfterwards_data()
    {
        QTest::addColumn<QString>("what");
        QTest::addColumn<QStringList>("step");      // wer danach über „Lesen“ urteilen kann
        const auto row = [](const char *what, const QStringList &step) { QTest::newRow(what) << QString::fromUtf8(what) << step; };
        row("neu, Träger an der Familie", {"rf"});
        row("neu, Träger am Projekt", {"r1"});
        row("neu, Name mit Rand", {"rf"});
        row("neu, niemand trägt es", {});
        row("umbenannt", {"r1", "rf"});
        row("umbenannt, neues unter dem alten Namen", {});
        row("entfernt und neu angelegt", {"r1", "rf"});
        row("umbenannt, ein anderes Projekt führt es noch", {"r1"});
        row("so, und neues unter dem alten Namen", {"rf"});
        row("zwei tauschen den Namen", {"r1", "rf"});
        row("umbenannt auf einen Namen, den jemand schon trägt", {"r1", "r9", "rf"});
        row("entfernt, Schritt nimmt jeden", {"r1", "rf"});
    }
    void whatIsShownBeforeSavingHoldsAfterwards()
    {
        QFETCH(QString, what);
        QFETCH(QStringList, step);
        Rig rig;
        const NodeRef P{NodeKind::Project, "P1"}, F{NodeKind::Family, "F1"};
        const auto carries = [&](const char *uid, const NodeRef &at, const char *profile) {
            QVERIFY(rig.store.setMembership({QString::fromLatin1(uid), at, Role::Reviewer, QString::fromLatin1(profile)}));
        };
        if (what.contains(u"anderes Projekt") || what.startsWith(u"so, ")) {
            Project other;
            other.id = QStringLiteral("P2");
            other.name = QStringLiteral("Beta");
            other.familyId = QStringLiteral("F1");
            other.reviewProfiles = QStringList{"intern"};
            QVERIFY(rig.store.upsertProject(other));
        }
        if (what.contains(u"an der Familie") || what.contains(u"mit Rand")) carries("rf", F, "Familie");
        if (what.contains(u"am Projekt")) carries("r1", P, "Familie");
        if (what.contains(u"schon trägt")) carries("r9", P, "alt");

        QVariantMap d = rig.open();
        const auto fresh = [&](const char *name) {
            add(&d, "profiles", {{"id", "new-1"}, {"isNew", true}, {"name", name}, {"description", ""}});
            edit(&d, "steps", 1, "profile", "new-1");
        };
        if (what.startsWith(u"neu")) fresh(what.contains(u"Rand") ? "  Familie " : "Familie");
        if (what.startsWith(u"umbenannt") || what.startsWith(u"so, "))
            edit(&d, "profiles", 0, "name", what.contains(u"schon trägt") ? "alt" : "sicher");
        if (what.startsWith(u"zwei")) { edit(&d, "profiles", 0, "name", "extern"); edit(&d, "profiles", 1, "name", "intern"); }
        if (what.startsWith(u"entfernt")) removeAt(&d, "profiles", 0);
        if (what.contains(u"alten Namen") || what.contains(u"neu angelegt")) fresh("intern");
        if (what.contains(u"jeden")) edit(&d, "steps", 1, "profile", "");

        const auto sorted = [](const QVariant &list) { QStringList l = column(list.toList(), "uid"); l.sort(); return l; };
        QMap<QString, QStringList> before, after;
        const QVariantMap staff = rig.draft.staff("P1", d);
        QVERIFY(staff.value("ok").toBool());
        for (const char *list : {"steps", "profiles"})
            for (const QVariant &v : d.value(QString::fromLatin1(list)).toList())
                before.insert(list + v.toMap().value("name").toString().trimmed(),
                              sorted(staff.value(QString::fromLatin1(list)).toMap().value(v.toMap().value("id").toString())));
        QCOMPARE(before.value("stepsLesen"), step);
        const auto stray = [&](const QVariantMap &of) {
            QStringList out;
            for (const QVariant &v : of.value("strayProfiles").toList()) out << v.toMap().value("name").toString() + ": " + sorted(v.toMap().value("reviewers")).join(' ');
            return out;
        };
        const QStringList strayBefore = stray(staff);
        if (what.contains(u"jeden")) QCOMPARE(strayBefore.size(), 1);       // r1 trägt das entfernte weiter

        QVERIFY(rig.save(d, true).value("ok").toBool());
        const QVariantMap now = rig.draft.load("P1");
        for (const QVariant &v : now.value("steps").toList())
            after.insert("steps" + v.toMap().value("name").toString(), sorted(v.toMap().value("checkers")));
        for (const QVariant &v : now.value("profiles").toList())
            after.insert("profiles" + v.toMap().value("name").toString(), sorted(v.toMap().value("reviewers")));
        QCOMPARE(before, after);
        QCOMPARE(strayBefore, stray(now));
    }

    // Gefragt wird bei jedem Zeichen, auch solange der Entwurf Fehler hat.
    void staffNeedsNoValidDraft()
    {
        Rig rig;
        QVariantMap d = rig.open();
        const auto of = [&](const char *list, const QString &id) {
            const QVariantMap r = rig.draft.staff("P1", d);
            return r.value("ok").toBool() ? column(r.value(QString::fromLatin1(list)).toMap().value(id).toList(), "uid") : QStringList{"Fehler"};
        };
        const QString intern = rig.pid("intern"), external = rig.pid("extern");
        const QStringList both{"r1", "rf"};
        QCOMPARE(of("steps", "u"), QStringList{"t1"});
        QCOMPARE(of("steps", "s"), both);
        QCOMPARE(of("profiles", external), QStringList{});
        edit(&d, "steps", 0, "name", "");               // anderswo wird gerade getippt
        d.insert("maxSessions", -1);
        QCOMPARE(of("steps", "s"), both);
        edit(&d, "profiles", 0, "name", "");            // ein gespeichertes behält seine Reviewer
        QCOMPARE(of("steps", "s"), both);
        edit(&d, "profiles", 0, "name", "extern");      // doppelt: So wird nichts gespeichert
        QCOMPARE(of("profiles", intern), both);
        QCOMPARE(of("profiles", external), QStringList{});
        edit(&d, "profiles", 0, "name", "intern");
        add(&d, "profiles", {{"id", "new-1"}, {"isNew", true}, {"name", ""}, {"description", ""}});
        edit(&d, "steps", 1, "profile", "new-1");
        QCOMPARE(of("steps", "s"), QStringList{});      // ohne Namen heißt nicht „jeder Reviewer“
        edit(&d, "profiles", 2, "name", "Intern");
        QCOMPARE(of("steps", "s"), QStringList{});
        QCOMPARE(of("profiles", intern), both);
        edit(&d, "steps", 1, "profile", "new-9");       // gibt es im Entwurf nicht
        QCOMPARE(of("steps", "s"), QStringList{});
        edit(&d, "steps", 1, "profile", "missing:intern");
        QCOMPARE(of("steps", "s"), both);
        edit(&d, "steps", 1, "profile", "missing:nix");
        QCOMPARE(of("steps", "s"), QStringList{});
        edit(&d, "steps", 1, "profile", "");
        QCOMPARE(of("steps", "s"), both);
        edit(&d, "steps", 1, "kind", "lesen");
        QCOMPARE(of("steps", "s"), QStringList{"Fehler"});
    }

    // „fällt weg, Reviewer tragen es noch“ gilt nur, wenn es den Namen danach nicht mehr gibt.
    void aRemovedProfileUnderItsOldNameLosesNobody()
    {
        Rig rig;
        QVariantMap d = rig.open();
        removeAt(&d, "profiles", 0);
        edit(&d, "steps", 1, "profile", "");
        QCOMPARE(at(rig.plan(d).value("consequences").toList(), "kind", "profile-removed").value("count").toInt(), 2);
        add(&d, "profiles", {{"id", "new-1"}, {"isNew", true}, {"name", "intern"}, {"description", ""}});
        // Den Namen gibt es danach wieder, mit denselben Reviewern: Es fällt nichts weg.
        QVERIFY(rig.plan(d).value("ok").toBool());
        QVERIFY(at(rig.plan(d).value("consequences").toList(), "kind", "profile-removed").isEmpty());
    }

    void unchangedAndHarmless()
    {
        Rig rig;
        QVariantMap d = rig.open();
        QVariantMap r = rig.plan(d);
        QVERIFY(r.value("ok").toBool());
        QCOMPARE(r.value("line").toMap().value("kind").toString(), QStringLiteral("unchanged"));
        QCOMPARE(r.value("weight").toString(), QStringLiteral("none"));
        edit(&d, "steps", 0, "name", "  Unit-Tests ");                // nur Rand: keine Änderung
        QCOMPARE(rig.plan(d).value("line").toMap().value("kind").toString(), QStringLiteral("unchanged"));
        d.insert("maxSessions", 7);
        r = rig.plan(d);
        QCOMPARE(r.value("line").toMap().value("kind").toString(), QStringLiteral("none"));
        QCOMPARE(kinds(r), QStringList{});
        QVERIFY(rig.save(d).value("ok").toBool());
        QCOMPARE(rig.p().maxSessions, 7);
    }

    void everyInputErrorAtOnce()
    {
        Rig rig;
        QVariantMap d = rig.open();
        edit(&d, "steps", 0, "name", "lesen");                        // wie der andere, ohne Groß und klein
        edit(&d, "steps", 1, "instructions", QString(2001, 'x'));
        add(&d, "steps", newStep("n1", "   "));
        add(&d, "steps", newStep("n2", "Neu", "review", "gibt-es-nicht"));
        add(&d, "steps", newStep("n3", "a\u202Eb"));
        add(&d, "profiles", {{"id", "p1"}, {"isNew", true}, {"name", "INTERN"}, {"description", QString(301, 'd')}});
        d.insert("maxSessions", -1);
        const QVariantMap r = rig.plan(d);
        QVERIFY(r.value("ok").toBool());
        QCOMPARE(r.value("line").toMap().value("kind").toString(), QStringLiteral("input-error"));
        QVERIFY(r.value("consequences").toList().isEmpty() && r.value("confirm").toString().isEmpty());
        QStringList got;
        for (const QVariant &v : r.value("errors").toList()) {
            const QVariantMap e = v.toMap();
            got << QStringLiteral("%1 %2 %3 %4 %5").arg(e["kind"].toString(), e["place"].toString(), e["id"].toString(),
                                                       e["field"].toString(), e["other"].toString());
        }
        QCOMPARE(got, (QStringList{"name-duplicate step u name 2", "name-duplicate step s name 1", "name-empty step n1 name 0",
                                   "bad-characters step n3 name 0", "text-too-long step s instructions 0",
                                   "profile-missing step n2 profile 0",
                                   QStringLiteral("name-duplicate profile %1 name 3").arg(rig.pid("intern")),
                                   "name-duplicate profile p1 name 1", "text-too-long profile p1 description 0",
                                   "out-of-range maxSessions   0"}));
        QCOMPARE(rig.draft.save("P1", d, "x", true).value("error").toString(), QStringLiteral("input-error"));
    }

    void malformedDraftsAreRefused_data()
    {
        QTest::addColumn<QString>("key");
        QTest::addColumn<QVariant>("value");
        QTest::newRow("unbekanntes Feld") << "gates" << QVariant(QVariantList{});
        QTest::newRow("kein base") << "base" << QVariant("");
        QTest::newRow("base fremd") << "base" << QVariant("{}");
        QTest::newRow("steps kein Feld") << "steps" << QVariant(3);
        QTest::newRow("Schritt unvollstaendig") << "steps" << QVariant(QVariantList{QVariantMap{{"id", "u"}}});
        QTest::newRow("Kennung doppelt") << "steps" << QVariant(QVariantList{newStep("a", "x"), newStep("a", "y")});
        QTest::newRow("Art unbekannt") << "steps" << QVariant(QVariantList{newStep("a", "x", "lesen")});
        QTest::newRow("Zahl als Text") << "maxSessions" << QVariant("3");
        QTest::newRow("Zahl gebrochen") << "maxSessions" << QVariant(1.5);
        QTest::newRow("Regel unbekannt") << "release" << QVariant("alle");
    }
    void malformedDraftsAreRefused()
    {
        QFETCH(QString, key);
        QFETCH(QVariant, value);
        Rig rig;
        QVariantMap d = rig.open();
        d.insert(key, value);
        QCOMPARE(rig.plan(d).value("error").toString(), QStringLiteral("malformed"));
    }

    /// Mehreres auf einmal; neue Kennungen vergibt der Kern, die des Dialogs kommt in den Folgen wieder.
    void severalChangesInOneGo()
    {
        Rig rig;
        QVariantMap d = rig.open();
        edit(&d, "steps", 0, "name", "Schnelle Tests");
        edit(&d, "steps", 0, "instructions", "Neu:\r\n\tNur die schnellen.");
        add(&d, "profiles", {{"id", "p-neu"}, {"isNew", true}, {"name", " Stil "}, {"description", "Achtet auf Stil."}});
        add(&d, "steps", newStep("n1", "Stil-Review", "review", "p-neu"));
        removeAt(&d, "profiles", 1);                                  // extern
        const QVariantMap r = rig.plan(d);
        QCOMPARE(kinds(r), (QStringList{"step-without-checker", "profile-removed"}));   // keine offenen Aufträge
        QCOMPARE(at(r.value("consequences").toList(), "kind", "step-without-checker").value("id").toString(), QStringLiteral("n1"));
        QCOMPARE(r.value("weight").toString(), QStringLiteral("severe"));
        QCOMPARE(rig.p().gates.size(), 2);                            // nur geplant
        QVERIFY(rig.save(d, true).value("ok").toBool());
        const Project &p = rig.p();
        QCOMPARE(p.gates.at(0).id, QStringLiteral("u"));
        QCOMPARE(p.gates.at(0).instructions, QStringLiteral("Neu:\n  Nur die schnellen."));
        QCOMPARE(p.gates.at(2).profile, QStringLiteral("Stil"));
        QVERIFY(!p.gates.at(2).id.isEmpty() && p.gates.at(2).id != QLatin1String("n1"));
        QCOMPARE(p.reviewProfiles, (QStringList{"intern", "Stil"}));
        QCOMPARE(p.profileDetails.value("Stil").description, QStringLiteral("Achtet auf Stil."));
        QVERIFY(p.profileDetails.value("Stil").id != QLatin1String("p-neu"));
    }

    void renamingAProfileTakesStepsAndReviewersAlong()
    {
        Rig rig;
        const TaskRef ref = rig.task(State::Approved);
        const QString id = rig.pid("intern");
        QVariantMap d = rig.open();
        // Zwei tauschen die Namen: Jeder Verweis folgt der Kennung, keiner dem Zwischenstand.
        edit(&d, "profiles", 0, "name", "extern");
        edit(&d, "profiles", 1, "name", "intern");
        QCOMPARE(kinds(rig.plan(d)), QStringList{});                  // nichts verliert seinen Prüfer
        QVERIFY(rig.save(d).value("ok").toBool());
        QCOMPARE(rig.p().profileDetails.value("extern").id, id);
        QCOMPARE(rig.p().gates.at(1).profile, QStringLiteral("extern"));
        QCOMPARE(rig.profileOf("r1"), QStringLiteral("extern"));
        QCOMPARE(rig.profileOf("rf"), QStringLiteral("extern"));
        QCOMPARE(rig.state(ref), State::Approved);
    }

    void aFamilyReviewerSharedWithAnotherProjectKeepsTheName()
    {
        Rig rig;
        Project other;
        other.id = QStringLiteral("P2");
        other.name = QStringLiteral("Beta");
        other.familyId = QStringLiteral("F1");
        other.reviewProfiles = QStringList{"intern"};
        QVERIFY(rig.store.upsertProject(other));
        rig.store.setMembership({"r2", {NodeKind::Project, "P2"}, Role::Reviewer, "intern"});
        QVariantMap d = rig.open();
        edit(&d, "profiles", 0, "name", "sicher");
        const QVariantMap c = at(rig.plan(d).value("consequences").toList(), "kind", "profile-left-behind");
        QCOMPARE(c.value("weight").toString(), QStringLiteral("confirm"));
        QCOMPARE(c.value("sessions").toStringList(), QStringList{"rf"});
        QCOMPARE(c.value("id").toString(), rig.pid("intern"));
        QCOMPARE(c.value("name").toString(), QStringLiteral("sicher"));
        QVERIFY(rig.save(d).value("ok").toBool());
        QCOMPARE(rig.profileOf("r1"), QStringLiteral("sicher"));
        QCOMPARE(rig.profileOf("rf"), QStringLiteral("intern"));
        QCOMPARE(rig.profileOf("r2"), QStringLiteral("intern"));      // ein anderes Projekt geht es nichts an
    }

    void changingTheKindIsANewStep()
    {
        Rig rig;
        const TaskRef ref = rig.task(State::Approved);
        QVariantMap d = rig.open();
        edit(&d, "steps", 0, "kind", "review");
        const QVariantMap r = rig.plan(d);
        QCOMPARE(kinds(r), (QStringList{"back-to-review", "verdicts-unused", "profile-joined", "step-stays-passed"}));
        const QVariantList cs = r.value("consequences").toList();
        QCOMPARE(at(cs, "kind", "verdicts-unused").value("steps").toStringList(), QStringList{"Unit-Tests"});
        QCOMPARE(at(cs, "kind", "back-to-review").value("steps").toStringList(), QStringList{"Unit-Tests"});
        QCOMPARE(r.value("line").toMap(), (QVariantMap{{"kind", "tasks"}, {"count", 1}}));   // ein Auftrag, zwei Kästen
        QVERIFY(rig.save(d).value("ok").toBool());
        QCOMPARE(rig.state(ref), State::InReview);
        QVERIFY(rig.p().gates.at(0).id != QLatin1String("u"));
        QCOMPARE(rig.p().gates.at(0).instructions, QStringLiteral("Alle Tests."));
    }

    /// H1: Ändert sich, wer das Review machen darf, zählt ein Urteil von vorher nicht mehr.
    void changingTheRequiredProfileIsANewStep_data()
    {
        QTest::addColumn<QString>("from");
        QTest::addColumn<QString>("to");
        QTest::addColumn<bool>("same");
        QTest::newRow("anderes Profil") << "intern" << "extern" << false;
        QTest::newRow("jeder zu Profil") << "" << "intern" << false;
        QTest::newRow("Profil zu jeder") << "intern" << "" << false;
        QTest::newRow("dasselbe") << "intern" << "intern" << true;
    }
    void changingTheRequiredProfileIsANewStep()
    {
        QFETCH(QString, from);
        QFETCH(QString, to);
        QFETCH(bool, same);
        Rig rig;
        Project p = rig.p();
        p.gates[1].profile = from;
        p.release = ReleaseRule::NextHigher;
        QVERIFY(rig.store.upsertProject(p));
        const TaskRef ref = rig.task(State::Approved);
        QVariantMap d = rig.open();
        edit(&d, "steps", 1, "profile", to.isEmpty() ? QString() : rig.pid(qPrintable(to)));
        d.insert("maxSessions", 9);
        const QVariantMap r = rig.plan(d);
        const bool alone = to == QLatin1String("extern");             // trägt niemand
        QVERIFY(rig.save(d, alone).value("ok").toBool());
        QCOMPARE(rig.p().gates.at(1).id == QLatin1String("s"), same);
        QCOMPARE(rig.state(ref), same ? State::Approved : State::InReview);
        QCOMPARE(kinds(r).contains("verdicts-unused") && kinds(r).contains("back-to-review"), !same);
        if (same) return;
        QCOMPARE(r.value("weight").toString(), alone ? QStringLiteral("severe") : QStringLiteral("confirm"));
        QCOMPARE(at(r.value("consequences").toList(), "kind", "verdicts-unused").value("steps").toStringList(), QStringList{"Lesen"});
        QCOMPARE(rig.p().gates.at(1).name, QStringLiteral("Lesen"));
    }

    /// Verlangt ein Schritt danach ein anderes oder kein Prüfprofil, dürfen andere über ihn urteilen. Auch das
    /// wird gesagt, sobald es einen offenen Auftrag gibt, ob dort schon geurteilt ist oder nicht.
    void anotherRequiredProfileTellsWhoJoins_data()
    {
        QTest::addColumn<bool>("judged");
        QTest::addColumn<bool>("any");
        QTest::newRow("noch kein Urteil, anderes Profil") << false << false;
        QTest::newRow("noch kein Urteil, kein Profil") << false << true;
        QTest::newRow("schon ein Urteil, anderes Profil") << true << false;
        QTest::newRow("schon ein Urteil, kein Profil") << true << true;
    }
    void anotherRequiredProfileTellsWhoJoins()
    {
        QFETCH(bool, judged);
        QFETCH(bool, any);
        Rig rig;
        rig.store.setMembership({"rx", {NodeKind::Project, "P1"}, Role::Reviewer, "extern"});
        const auto draft = [&] {
            QVariantMap d = rig.open();
            edit(&d, "steps", 1, "profile", any ? QString() : rig.pid("extern"));
            return d;
        };
        QCOMPARE(kinds(rig.plan(draft())), QStringList{});              // ohne offenen Auftrag trifft es nichts
        rig.task(judged ? State::Approved : State::InReview);
        const QVariantMap r = rig.plan(draft());
        const QVariantMap c = at(r.value("consequences").toList(), "kind", "profile-joined");
        QCOMPARE(c.value("weight").toString(), QStringLiteral("confirm"));
        QCOMPARE(c.value("sessions").toStringList(), QStringList{"rx"});
        QCOMPARE(c.value("steps").toStringList(), QStringList{"Lesen"});
        QCOMPARE(c.value("name").toString(), any ? QString() : QStringLiteral("extern"));
        QCOMPARE(c.value("id").toString(), any ? QString() : rig.pid("extern"));
        QCOMPARE(kinds(r).contains("verdicts-unused"), judged);
        QCOMPARE(kinds(r).contains("back-to-review"), judged);
        QCOMPARE(r.value("weight").toString(), QStringLiteral("confirm"));
    }

    /// Umbenennen und Wechsel zugleich: Gezählt wird die Kennung des Prüfprofils, nicht der Name.
    void aSwappedNameDoesNotHideAChangedProfile()
    {
        Rig rig;
        const TaskRef ref = rig.task(State::Approved);
        QVariantMap d = rig.open();
        edit(&d, "profiles", 0, "name", "extern");
        edit(&d, "profiles", 1, "name", "intern");
        edit(&d, "steps", 1, "profile", rig.pid("extern"));           // heißt danach „intern“ wie vorher
        QVERIFY(rig.save(d, true).value("ok").toBool());
        QCOMPARE(rig.p().gates.at(1).profile, QStringLiteral("intern"));
        QVERIFY(rig.p().gates.at(1).id != QLatin1String("s"));
        QCOMPARE(rig.state(ref), State::InReview);
    }

    void supplyingAMissingProfileKeepsTheStep()
    {
        Rig rig;
        Project p = rig.p();
        p.gates[1].profile = QStringLiteral("weg");
        QVERIFY(rig.store.upsertProject(p));
        QVariantMap d = rig.open();
        add(&d, "profiles", {{"id", "n"}, {"isNew", true}, {"name", "weg"}, {"description", ""}});
        edit(&d, "steps", 1, "profile", "n");
        QVERIFY(rig.save(d).value("ok").toBool());
        QCOMPARE(rig.p().gates.at(1).id, QStringLiteral("s"));
    }

    /// K1: Ein Schritt vor einem bestandenen: Er bleibt bestanden, und die Folgen sagen es.
    void aPassedStepBehindAnOpenOneIsNamed()
    {
        Rig rig;
        rig.task(State::Approved, QStringLiteral("fertig"));
        const TaskRef open = rig.task(State::InReview, QStringLiteral("offen"));
        OpArgs a;
        a.commit = A;
        a.gate = QStringLiteral("u");
        rig.must("t1", open, Op::Verdict, a);
        QVariantMap d = rig.open();
        QVariantList l = d.value("steps").toList();
        l.prepend(newStep("n", "Zuerst"));
        d.insert("steps", l);
        const QVariantMap r = rig.plan(d);
        QStringList stays;
        for (const QVariant &v : r.value("consequences").toList())
            if (const QVariantMap c = v.toMap(); c.value("kind").toString() == QLatin1String("step-stays-passed"))
                stays << c.value("name").toString() + c.value("count").toString() + c.value("weight").toString() + c.value("id").toString();
        QCOMPARE(stays, (QStringList{"Unit-Tests2infou", "Lesen1infos"}));
        QCOMPARE(r.value("line").toMap().value("count").toInt(), 1);  // betroffen ist nur der freigegebene
    }

    /// K2: Der neue Name gilt in einem anderen Projekt der Familie schon: Dessen Prüfer prüfen hier mit.
    void renamingIntoAnotherProjectsNameIsTold()
    {
        Rig rig;
        Project other;
        other.id = QStringLiteral("P2");
        other.name = QStringLiteral("Beta");
        other.familyId = QStringLiteral("F1");
        other.reviewProfiles = QStringList{"sicher"};
        QVERIFY(rig.store.upsertProject(other));
        rig.store.setMembership({"fremd", {NodeKind::Family, "F1"}, Role::Reviewer, "sicher"});
        QVariantMap d = rig.open();
        edit(&d, "profiles", 0, "name", "sicher");
        const QVariantMap c = at(rig.plan(d).value("consequences").toList(), "kind", "profile-joined");
        QCOMPARE(c.value("weight").toString(), QStringLiteral("confirm"));
        QCOMPARE(c.value("sessions").toStringList(), QStringList{"fremd"});
        QCOMPARE(c.value("name").toString(), QStringLiteral("sicher"));
        QVERIFY(rig.save(d).value("ok").toBool());
        QCOMPARE(rig.profileOf("rf"), QStringLiteral("sicher"));
        // Verlangt es kein Schritt, wird auch niemand zum Prüfer.
        QCOMPARE(kinds(rig.plan([&] { QVariantMap e = rig.open(); edit(&e, "profiles", 1, "name", "aussen"); return e; }())), QStringList{});
    }

    /// Der Kreis der Prüfer wächst nie still, gleich auf welchem Weg.
    void aGrowingCircleOfCheckersIsAlwaysTold_data()
    {
        QTest::addColumn<bool>("missing");
        QTest::newRow("Reviewer am Projekt traegt noch den Namen") << false;
        QTest::newRow("fehlendes Profil, durch Umbenennen gefuellt") << true;
    }
    void aGrowingCircleOfCheckersIsAlwaysTold()
    {
        QFETCH(bool, missing);
        Rig rig;
        rig.store.setMembership({"rx", {NodeKind::Project, "P1"}, Role::Reviewer, "alt"});    // „alt“ führt niemand mehr
        QVariantMap d;
        if (missing) {
            Project p = rig.p();
            p.gates[1].profile = QStringLiteral("alt");
            QVERIFY(rig.store.upsertProject(p));
            d = rig.open();
            edit(&d, "profiles", 0, "name", "alt");
            edit(&d, "steps", 1, "profile", rig.pid("intern"));
        } else {
            d = rig.open();
            edit(&d, "profiles", 0, "name", "alt");
        }
        const QVariantMap c = at(rig.plan(d).value("consequences").toList(), "kind", "profile-joined");
        QCOMPARE(c.value("weight").toString(), QStringLiteral("confirm"));
        QCOMPARE(c.value("sessions").toStringList(), missing ? (QStringList{"r1", "rf"}) : QStringList{"rx"});
        QCOMPARE(c.value("steps").toStringList(), QStringList{"Lesen"});
        QCOMPARE(c.value("name").toString(), QStringLiteral("alt"));
        QCOMPARE(c.value("id").toString(), rig.pid("intern"));
        QVERIFY(rig.save(d).value("ok").toBool());
        QCOMPARE(rig.p().gates.at(1).id, QStringLiteral("s"));
    }

    /// Bestätigt ist, was dastand: Ein anderer Auftrag bei gleicher Zahl macht die Bestätigung ungültig.
    void theConfirmationCoversWhatIsShown()
    {
        Rig rig;
        const TaskRef one = rig.task(State::InReview, QStringLiteral("eins")), two = rig.task(State::InReview, QStringLiteral("zwei"));
        OpArgs a;
        a.commit = A;
        a.gate = QStringLiteral("u");
        rig.must("t1", one, Op::Verdict, a);
        QVariantMap d = rig.open();
        QVariantList l = d.value("steps").toList();
        l.prepend(newStep("n", "Zuerst"));
        d.insert("steps", l);
        const QVariantMap before = rig.plan(d);
        rig.must("c1", one, Op::Withdraw);
        rig.must("t1", two, Op::Verdict, a);
        const QVariantMap after = rig.plan(d);
        const auto stays = [](const QVariantMap &p) { return at(p.value("consequences").toList(), "kind", "step-stays-passed"); };
        QCOMPARE(kinds(before), kinds(after));                        // dieselben Arten, dieselbe Zahl
        QCOMPARE(stays(before).value("count"), stays(after).value("count"));
        QCOMPARE(column(stays(after).value("tasks").toList(), "title"), QStringList{"zwei"});
        QCOMPARE(rig.draft.save("P1", d, before.value("confirm").toString(), true).value("error").toString(), QStringLiteral("changed"));
        QCOMPARE(rig.p().gates.size(), 2);
        // Ein Schrittname, anderswo geändert.
        const QString then = after.value("confirm").toString();
        Project p = rig.p();
        p.gates[0].name = QStringLiteral("Umbenannt");
        QVERIFY(rig.store.upsertProject(p));
        QCOMPARE(rig.draft.save("P1", d, then, true).value("error").toString(), QStringLiteral("changed"));
        QCOMPARE(rig.p().gates.size(), 2);
    }

    /// M3: Ein neuer Schritt bekommt nie die Kennung, die die Übernahme für einen alten berechnet hätte.
    void aNewStepNeverRevivesAnOldVerdict()
    {
        Rig rig;
        Project p = rig.p();
        p.gates = {Gate{GateKind::Test, {}}};
        QVERIFY(rig.store.upsertProject(p));
        QVERIFY(rig.p().gates.first().id != derivedGateId("P1", "test"));
        QVariantMap d = rig.open();
        removeAt(&d, "steps", 0);
        add(&d, "steps", newStep("n", "Test"));
        QVERIFY(rig.save(d, true).value("ok").toBool());
        QVERIFY(rig.p().gates.first().id != derivedGateId("P1", "test"));
    }

    // --- Jede Art von Folge ------------------------------------------------------------

    void consequencesOfRemovingEveryStep()
    {
        Rig rig;
        rig.task(State::InReview, QStringLiteral("offen"));
        rig.task(State::Rework, QStringLiteral("beanstandet"));
        QVariantMap d = rig.open();
        d.insert("steps", QVariantList{});
        d.insert("release", "next-higher");
        const QVariantMap r = rig.plan(d);
        QCOMPARE(kinds(r), (QStringList{"chain-emptied", "agent-releases", "approved-now", "flag-dropped", "verdicts-unused",
                                        "release-changed"}));
        QCOMPARE(r.value("weight").toString(), QStringLiteral("severe"));
        QCOMPARE(r.value("line").toMap().value("kind").toString(), QStringLiteral("chain-emptied"));   // die erste schwere
        const QVariantList now = at(r.value("consequences").toList(), "kind", "approved-now").value("tasks").toList();
        QCOMPARE(column(now, "title"), (QStringList{"offen", "beanstandet"}));
        QCOMPARE(column(now, "label"), (QStringList{"A-1", "A-2"}));
        QCOMPARE(column(now, "node"), (QStringList{"project:P1", "project:P1"}));
        // Schwer heißt: nicht ohne ausdrückliches Ja.
        const QVariantMap no = rig.save(d);
        QCOMPARE(no.value("error").toString(), QStringLiteral("not-acknowledged"));
        QCOMPARE(no.value("plan").toMap().value("confirm"), r.value("confirm"));
        QCOMPARE(rig.p().gates.size(), 2);
        QVERIFY(rig.save(d, true).value("ok").toBool());
        QVERIFY(rig.p().gates.isEmpty());
    }

    void consequencesForOpenTasks()
    {
        Rig rig;
        const TaskRef open = rig.task(State::InReview);
        OpArgs a;
        a.gate = QStringLiteral("s");
        a.text = QStringLiteral("eilt");
        rig.must("w1", open, Op::RequestException, a);
        QVariantMap d = rig.open();
        removeAt(&d, "steps", 1);                                     // „Lesen“ mit erbetener Ausnahme
        edit(&d, "steps", 0, "instructions", "Anders.");
        add(&d, "steps", newStep("n", "Fremd", "review", rig.pid("extern")));
        const QVariantMap r = rig.plan(d);
        QCOMPARE(kinds(r), (QStringList{"step-without-checker", "unstaffed", "request-dropped", "texts-apply-next"}));
        QCOMPARE(column(r.value("consequences").toList(), "weight"), (QStringList{"severe", "confirm", "info", "info"}));
        QCOMPARE(r.value("line").toMap(), (QVariantMap{{"kind", "step-without-checker"}, {"count", 0}}));

        // Zurück zum Menschen: nur eine Auskunft und die Aufträge, über die jemand anderes entscheidet.
        d = rig.open();
        d.insert("release", "next-higher");
        QVERIFY(rig.save(d, true).value("ok").toBool());
        d = rig.open();
        d.insert("release", "human-only");
        QCOMPARE(kinds(rig.plan(d)), (QStringList{"release-changed", "human-releases"}));
    }

    /// Hat ein Prüfschritt danach keinen Prüfer mehr, ist das schwer, auch ohne offene Aufträge und gleich, wodurch.
    /// Wer ohnehin keinen hatte, hält eine andere Änderung nicht auf.
    void aStepWithoutCheckerIsSevere()
    {
        for (const char *cause : {"neu", "anderes Prüfprofil"}) {
            Rig rig;
            QVariantMap d = rig.open();
            if (QLatin1String(cause) == QLatin1String("neu")) add(&d, "steps", newStep("n", "Fremd", "review", rig.pid("extern")));
            else edit(&d, "steps", 1, "profile", rig.pid("extern"));
            const QVariantMap r = rig.plan(d);
            QCOMPARE(kinds(r).first(), QStringLiteral("step-without-checker"));
            QCOMPARE(r.value("weight").toString(), QStringLiteral("severe"));
            QCOMPARE(rig.save(d).value("error").toString(), QStringLiteral("not-acknowledged"));
            QVERIFY2(rig.save(d, true).value("ok").toBool(), cause);
            d = rig.open();
            d.insert("maxSessions", 7);
            QCOMPARE(rig.plan(d).value("weight").toString(), QStringLiteral("none"));
            QVERIFY2(rig.save(d).value("ok").toBool(), cause);
        }
    }

    /// Was die Vorschau sagt, geschieht, und wer dadurch etwas zu tun hat, erfährt es: genau einmal.
    void whoHasToActIsToldAfterSaving()
    {
        Rig rig;
        QList<taskbook::Notice> notices;
        connect(&rig.book, &TaskBookStore::noticesRaised, this, [&](const QList<taskbook::Notice> &n) { notices += n; });
        const auto told = [&](const char *to, const char *kind, const TaskRef &ref) {
            return std::count_if(notices.cbegin(), notices.cend(), [&](const taskbook::Notice &n) {
                return n.toUid == QLatin1String(to) && n.kind == QLatin1String(kind) && n.ref == ref;
            });
        };
        const TaskRef approved = rig.task(State::Approved), open = rig.task(State::InReview);
        QVariantMap d = rig.open();
        d.insert("release", "next-higher");
        notices.clear();
        QVERIFY(rig.save(d, true).value("ok").toBool());
        QCOMPARE(told("m1", "approved", approved), 1);
        QCOMPARE(told("m1", "approved", open), 0);
        QCOMPARE(notices.size(), 1);
        // Eine andere Änderung danach wiederholt nichts.
        d = rig.open();
        d.insert("maxSessions", 9);
        notices.clear();
        QVERIFY(rig.save(d).value("ok").toBool());
        QVERIFY(notices.isEmpty());
        d = rig.open();
        add(&d, "steps", newStep("n", "Zweites Lesen", "review", rig.pid("intern")));
        QVERIFY(rig.save(d).value("ok").toBool());
        QCOMPARE(rig.state(approved), State::InReview);
        QCOMPARE(told("rf", "review-requested", approved), 1);
    }

    /// Lässt sich der Aufbau nicht schreiben, hat sich nichts geändert; danach gilt dieselbe Bestätigung.
    void doneMeansSaved()
    {
        Rig rig;
        const TaskRef approved = rig.task(State::Approved);
        QVariantMap d = rig.open();
        add(&d, "steps", newStep("n", "Zweites Lesen", "review", rig.pid("intern")));
        const QString confirm = rig.plan(d).value("confirm").toString();
        const Hierarchy before = rig.h();
        rig.store.setWriterForTest([](const QString &, const QByteArray &, QString *why) {
            if (why) *why = QStringLiteral("Platte voll");
            return false;
        });
        const QVariantMap r = rig.draft.save("P1", d, confirm);
        QCOMPARE(r.value("error").toString(), QStringLiteral("write-failed"));
        QVERIFY(r.value("problem").toString().contains(QStringLiteral("Platte voll")));
        QCOMPARE(rig.h(), before);
        QCOMPARE(rig.state(approved), State::Approved);
        rig.store.setWriterForTest(nullptr);
        QVERIFY(rig.draft.save("P1", d, confirm).value("ok").toBool());
        HierarchyStore again(rig.store.filePath());
        again.load();
        QCOMPARE(again.hierarchy(), rig.h());
    }

    void backToReworkIsTold()
    {
        Rig rig;
        // Ein Schritt mit derselben Kennung kehrt zurück (etwa aus einer Sicherung des Aufbaus).
        const TaskRef ref = rig.task(State::Rework);
        const Project full = rig.p();
        Hierarchy before = rig.h();
        Project less = full;
        less.gates.removeLast();
        QVERIFY(before.upsertProject(less));
        taskbook::Book b = rig.book.book();
        b.reevaluate(before, 1);
        QCOMPARE(b.find(ref)->state, State::Approved);
        const auto c = projectdraft::consequences(before, rig.h(), "P1", projectdraft::fromProject(full), {}, b, 2);
        QCOMPARE(c.all.first().kind, QStringLiteral("back-to-rework"));
        QCOMPARE(c.all.first().weight, projectdraft::Weight::Confirm);
    }

    void aRemovedProfileNamesWhoStillCarriesIt()
    {
        Rig rig;
        QVariantMap d = rig.open();
        edit(&d, "steps", 1, "profile", "");
        const QString id = rig.pid("intern");
        removeAt(&d, "profiles", 0);
        const QVariantMap c = at(rig.plan(d).value("consequences").toList(), "kind", "profile-removed");
        QCOMPARE(c.value("name").toString(), QStringLiteral("intern"));
        QCOMPARE(c.value("id").toString(), id);
        QCOMPARE(c.value("count").toInt(), 2);
        QCOMPARE(c.value("sessions").toStringList(), (QStringList{"r1", "rf"}));
        QVERIFY(rig.save(d).value("ok").toBool());
        // Danach stehen sie als „nicht geführt“ da.
        const QVariantMap stray = at(rig.draft.load("P1").value("strayProfiles").toList(), "name", "intern");
        QCOMPARE(column(stray.value("reviewers").toList(), "uid"), (QStringList{"r1", "rf"}));
        QVERIFY(stray.value("steps").toStringList().isEmpty());
    }

    /// Ein Schritt, dessen Prüfprofil schon heute fehlt, hält eine andere Änderung nicht auf.
    void aProfileMissingBeforeIsNoError()
    {
        Rig rig;
        Project p = rig.p();
        p.gates[1].profile = QStringLiteral("weg");
        QVERIFY(rig.store.upsertProject(p));
        QVariantMap d = rig.open();
        QCOMPARE(d.value("steps").toList().at(1).toMap().value("profile").toString(), QStringLiteral("missing:weg"));
        d.insert("maxSessions", 3);
        QVERIFY(rig.plan(d).value("errors").toList().isEmpty());
        QVERIFY(rig.save(d).value("ok").toBool());
        QCOMPARE(rig.p().gates.at(1).profile, QStringLiteral("weg"));
        // Neu erzeugt der Entwurf es nicht.
        d = rig.open();
        edit(&d, "steps", 1, "profile", "missing:anderes");
        QCOMPARE(column(rig.plan(d).value("errors").toList(), "kind"), QStringList{"profile-missing"});
        // Prüfprofil entfernt, aber noch verlangt: ebenso.
        p.gates[1].profile = QStringLiteral("intern");
        QVERIFY(rig.store.upsertProject(p));
        d = rig.open();
        removeAt(&d, "profiles", 0);
        QCOMPARE(column(rig.plan(d).value("errors").toList(), "kind"), QStringList{"profile-missing"});
    }

    // --- Von anderer Stelle geändert -----------------------------------------------------

    void whatOthersChangedWins()
    {
        Rig rig;
        QVariantMap d = rig.open();
        const QString confirm = rig.plan(d).value("confirm").toString();
        edit(&d, "steps", 0, "name", "Meiner");                       // kollidiert
        edit(&d, "steps", 0, "instructions", "Meine Anweisung.");     // nicht
        edit(&d, "profiles", 1, "name", "aussen");                    // Prüfprofil wird anderswo entfernt
        add(&d, "steps", newStep("n", "Neu"));
        d.insert("maxSessions", 4);
        d.insert("release", "next-higher");
        Project p = rig.p();
        p.gates[0].name = QStringLiteral("Ihrer");
        p.gates.insert(1, Gate{GateKind::Test, {}, "x", "Dazwischen", {}});
        p.reviewProfiles.removeAll(QStringLiteral("extern"));
        p.maxSessions = 9;
        QVERIFY(rig.store.upsertProject(p));

        const QVariantMap r = rig.plan(d);
        QVERIFY(r.value("changedElsewhere").toBool());
        QCOMPARE(dropped(r), (QStringList{"profile", "step-name", "maxSessions"}));
        QCOMPARE(at(r.value("dropped").toList(), "what", "step-name").value("id").toString(), QStringLiteral("u"));
        const QVariantMap next = r.value("draft").toMap();
        QCOMPARE(column(next.value("steps").toList(), "name"), (QStringList{"Ihrer", "Dazwischen", "Lesen", "Neu"}));
        QCOMPARE(next.value("steps").toList().at(0).toMap().value("instructions").toString(), QStringLiteral("Meine Anweisung."));
        QCOMPARE(next.value("maxSessions").toInt(), 9);
        QCOMPARE(next.value("release").toString(), QStringLiteral("next-higher"));

        // Mit dem alten Entwurf wird nichts gespeichert, auch nicht mit der Bestätigung für den neuen.
        QCOMPARE(rig.draft.save("P1", d, r.value("confirm").toString(), true).value("error").toString(), QStringLiteral("changed"));
        QCOMPARE(rig.draft.save("P1", d, confirm, true).value("error").toString(), QStringLiteral("changed"));
        QCOMPARE(rig.p().gates.size(), 3);
        // Der neue rechnet sich gleich und lässt sich speichern.
        const QVariantMap again = rig.plan(next);
        QVERIFY(!again.value("changedElsewhere").toBool());
        QCOMPARE(kinds(again), kinds(r));
        QCOMPARE(again.value("confirm"), r.value("confirm"));
        QVERIFY(rig.draft.save("P1", next, again.value("confirm").toString(), true).value("ok").toBool());
        QCOMPARE(rig.p().gates.size(), 4);
    }

    void orderIsMergedNotLost_data()
    {
        QTest::addColumn<QStringList>("mine");      // Reihenfolge im Entwurf, „n“ = neu
        QTest::addColumn<QStringList>("theirs");    // im Aufbau, „x“ = dort hinzugekommen
        QTest::addColumn<QStringList>("result");
        QTest::addColumn<bool>("lost");
        using L = QStringList;
        QTest::newRow("nur ich") << L{"b", "a", "c"} << L{"a", "x", "b", "c"} << L{"b", "a", "x", "c"} << false;
        QTest::newRow("nur andere") << L{"a", "b", "n", "c"} << L{"c", "a", "b"} << L{"c", "a", "b", "n"} << false;
        QTest::newRow("beide gleich") << L{"b", "a", "c"} << L{"b", "a", "c"} << L{"b", "a", "c"} << false;
        QTest::newRow("beide verschieden") << L{"b", "a", "c"} << L{"a", "c", "b"} << L{"a", "c", "b"} << true;
        QTest::newRow("neu am Anfang") << L{"n", "a", "b", "c"} << L{"a", "b", "c", "x"} << L{"n", "a", "b", "c", "x"} << false;
        QTest::newRow("entfernt") << L{"a", "c"} << L{"c", "b", "a"} << L{"c", "a"} << false;
    }
    void orderIsMergedNotLost()
    {
        QFETCH(QStringList, mine);
        QFETCH(QStringList, theirs);
        QFETCH(QStringList, result);
        QFETCH(bool, lost);
        const auto chain = [](const QStringList &ids) {
            projectdraft::Draft d;
            for (const QString &id : ids) {
                projectdraft::Step s;
                s.id = s.name = id;
                s.isNew = id == QLatin1String("n");
                d.steps << s;
            }
            return d;
        };
        const auto r = projectdraft::rebase(chain({"a", "b", "c"}), chain(mine), chain(theirs));
        QStringList got;
        for (const auto &s : r.draft.steps) got << s.id;
        QCOMPARE(got, result);
        QCOMPARE(std::any_of(r.dropped.cbegin(), r.dropped.cend(), [](const auto &x) { return x.what == QLatin1String("order"); }), lost);
    }

    void removalsMeetChanges()
    {
        const auto step = [](const char *id, const char *name) {
            projectdraft::Step s;
            s.id = QString::fromLatin1(id);
            s.name = QString::fromUtf8(name);
            return s;
        };
        projectdraft::Draft base, mine, now;
        base.steps = {step("a", "A"), step("b", "B"), step("c", "C")};
        mine.steps = {step("a", "A neu")};                            // b und c entfernt, a umbenannt
        now.steps = {step("b", "B geändert"), step("c", "C")};        // a entfernt, b geändert
        const auto r = projectdraft::rebase(base, mine, now);
        QCOMPARE(r.draft.steps.size(), 1);
        QCOMPARE(r.draft.steps.first().name, QStringLiteral("B geändert"));
        QStringList what;
        for (const auto &x : r.dropped) what << x.what + QLatin1Char(' ') + x.id;
        QCOMPARE(what, (QStringList{"step a", "step-removal b"}));
    }

    /// Mitgliedschaften und Aufträge gehören nicht zum Entwurf, aber zur Bestätigung.
    void theConfirmationCoversTheRest()
    {
        Rig rig;
        QVariantMap d = rig.open();
        edit(&d, "steps", 0, "kind", "review");
        const QString first = rig.plan(d).value("confirm").toString();
        QCOMPARE(rig.plan(d).value("confirm").toString(), first);
        rig.task(State::Approved);
        const QString second = rig.plan(d).value("confirm").toString();
        QVERIFY(second != first);
        rig.store.clearMembership("t1");
        const QVariantMap r = rig.plan(d);
        QVERIFY(!r.value("changedElsewhere").toBool());
        QVERIFY(r.value("confirm").toString() != second);
        const QVariantMap no = rig.draft.save("P1", d, second, true);
        QCOMPARE(no.value("error").toString(), QStringLiteral("changed"));
        QCOMPARE(no.value("plan").toMap().value("confirm"), r.value("confirm"));
        QCOMPARE(rig.p().gates.at(0).kind, GateKind::Test);
    }

    void changesOutsideAreCounted()
    {
        Rig rig;
        QSignalSpy spy(&rig.draft, &ProjectSettingsDraft::changed);
        const int before = rig.draft.revision();
        rig.store.setMembership({"t2", {NodeKind::Project, "P1"}, Role::Tester, {}});
        QVERIFY(spy.size() >= 1 && rig.draft.revision() > before);
        const int then = rig.draft.revision();
        rig.task(State::InReview);
        QVERIFY(rig.draft.revision() > then);
    }

    void aLockedBookBlocksOnlyWhatConcernsIt()
    {
        Rig rig;
        rig.task(State::InReview);
        rig.book.setWriterForTest([](const QString &, const QByteArray &, QString *err) { *err = QStringLiteral("voll"); return false; });
        rig.book.assign(rig.h(), roleaccess::Caller::session("c1"), "w1", "noch einer", {});
        QVERIFY(!rig.book.acceptsChanges());
        QVariantMap d = rig.open();
        d.insert("maxSessions", 5);
        edit(&d, "steps", 0, "instructions", "Neu.");
        QVERIFY(rig.plan(d).value("ok").toBool());
        removeAt(&d, "steps", 1);
        const QVariantMap r = rig.plan(d);
        QCOMPARE(r.value("error").toString(), QStringLiteral("book-unavailable"));
        QVERIFY(!r.value("problem").toString().isEmpty());
    }

    /// So, wie der Dialog es ruft: Objekte und Zahlen aus JavaScript.
    void worksFromQml()
    {
        Rig rig;
        QQmlEngine engine;
        engine.rootContext()->setContextProperty("setup", &rig.draft);
        QQmlComponent c(&engine);
        c.setData(R"(import QtQml
QtObject {
    readonly property var s: setup.load("P1")
    function pick(o, keys) { const r = {}; keys.forEach(k => r[k] = o[k]); return r }
    function build() {
        return { base: s.base, maxSessions: 6, release: s.release,
                 steps: s.steps.map(x => Object.assign(pick(x, ["id", "name", "kind", "profile", "instructions"]), { isNew: false }))
                          .concat([{ id: "n", isNew: true, name: "Neu", kind: "test", profile: "", instructions: "" }]),
                 profiles: s.profiles.map(x => Object.assign(pick(x, ["id", "name", "description"]), { isNew: false })) }
    }
    function run() {
        const d = build(), p = setup.plan("P1", d)
        if (!p.ok) return p.error
        const r = setup.save("P1", d, p.confirm, true)
        return r.ok ? "" : r.error
    }
})", QUrl());
        QScopedPointer<QObject> o(c.create());
        QVERIFY2(o, qPrintable(c.errorString()));
        QVariant out;
        QVERIFY(QMetaObject::invokeMethod(o.data(), "run", Q_RETURN_ARG(QVariant, out)));
        QCOMPARE(out.toString(), QString());
        QCOMPARE(rig.p().gates.size(), 3);
        QCOMPARE(rig.p().maxSessions, 6);
    }
};

}  // namespace qtmux

QTEST_MAIN(qtmux::TestProjectSettingsDraft)
#include "tst_projectsettingsdraft.moc"
