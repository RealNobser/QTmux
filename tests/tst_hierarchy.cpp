#include <QtTest>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include "Hierarchy.h"

using namespace qtmux::hierarchy;

/// Tests für das Datenmodell Familie, Projekt, Rolle und Zugehörigkeit (QTMUX-167).
///
/// Alles außer den Symlink-Fällen läuft ohne Platte (`lexicalNormalizer`).
class TestHierarchy : public QObject {
    Q_OBJECT

private:
    /// JSON mit einfachen Anführungszeichen schreiben (lesbarer in Tests; Raw-Strings
    /// verträgt das moc mancher Qt-Fassungen nicht und übersieht dann die ganze Klasse).
    static QByteArray j(const char *text) { return QByteArray(text).replace('\'', '"'); }

    static Membership member(const QString &uid, NodeKind kind, const QString &node, Role role,
                             const QString &profile = QString()) {
        return Membership{uid, NodeRef{kind, node}, role, profile};
    }

    static Project project(const QString &id, const QString &family = QString(),
                           const QStringList &dirs = {}) {
        Project p;
        p.id = id;
        p.name = id;
        p.shortName = id.left(2).toUpper();
        p.familyId = family;
        for (const QString &d : dirs)
            p.dirs.append({d, DirKind::GitRoot});
        return p;
    }

    /// Der volle Fall: Familie F mit Meta-Coordinator und Familien-Reviewer; Projekt P in F mit
    /// Coordinator, Worker, Reviewer, Tester; Projekt Q ohne Familie; Projekt V ohne Coordinator.
    static Hierarchy fullCase() {
        Hierarchy h;
        h.upsertFamily({"F", "Familie"});
        Project p = project("P", "F", {"/w/p"});
        p.reviewProfiles = {"intern"};
        p.gates = {{GateKind::Test, {}}, {GateKind::Review, "intern"}};
        h.upsertProject(p);
        h.upsertProject(project("Q", {}, {"/w/q"}));
        h.upsertProject(project("V", "F", {"/w/v"}));
        h.setMembership(member("meta", NodeKind::Family, "F", Role::MetaCoordinator));
        h.setMembership(member("frev", NodeKind::Family, "F", Role::Reviewer));
        h.setMembership(member("coord", NodeKind::Project, "P", Role::Coordinator));
        h.setMembership(member("work", NodeKind::Project, "P", Role::Worker));
        h.setMembership(member("rev", NodeKind::Project, "P", Role::Reviewer, "intern"));
        h.setMembership(member("test", NodeKind::Project, "P", Role::Tester));
        h.setMembership(member("plain", NodeKind::Project, "P", Role::None));
        h.setMembership(member("qcoord", NodeKind::Project, "Q", Role::Coordinator));
        h.setMembership(member("qwork", NodeKind::Project, "Q", Role::Worker));
        h.setMembership(member("vcoord", NodeKind::Project, "V", Role::Coordinator));
        h.setMembership(member("vwork", NodeKind::Project, "V", Role::Worker));
        return h;
    }

    static QList<Finding::Kind> kinds(const QList<Finding> &f) {
        QList<Finding::Kind> k;
        for (const Finding &x : f)
            k.append(x.kind);
        return k;
    }

    static Superior human(Superior::Irregularity i = Superior::Irregularity::None) {
        return {Superior::Kind::Human, QString(), i};
    }
    static Superior session(const QString &uid) {
        return {Superior::Kind::Session, uid, Superior::Irregularity::None};
    }

private slots:
    // --- Rollen --------------------------------------------------------------

    void roleKeysAreFixed() {
        // Die Schlüssel stehen in der Ablage: Sie dürfen sich nie ändern.
        QCOMPARE(roleKey(Role::None), QStringLiteral("none"));
        QCOMPARE(roleKey(Role::MetaCoordinator), QStringLiteral("meta-coordinator"));
        QCOMPARE(roleKey(Role::Coordinator), QStringLiteral("coordinator"));
        QCOMPARE(roleKey(Role::Worker), QStringLiteral("worker"));
        QCOMPARE(roleKey(Role::Reviewer), QStringLiteral("reviewer"));
        QCOMPARE(roleKey(Role::Tester), QStringLiteral("tester"));
        QCOMPARE(allRoles().size(), 6);
        for (const Role r : allRoles())
            QCOMPARE(roleFromKey(roleKey(r)), std::optional<Role>(r));
        QVERIFY(!roleFromKey("observer"));     // kommt später, heute unbekannt
        QVERIFY(!roleFromKey("Worker"));       // Schreibung zählt
    }

    void roleTraitsDescribePlacement() {
        QVERIFY(traits(Role::MetaCoordinator).atFamily && !traits(Role::MetaCoordinator).atProject);
        QVERIFY(traits(Role::Coordinator).atProject && !traits(Role::Coordinator).atFamily);
        QVERIFY(traits(Role::Worker).atProject && !traits(Role::Worker).atFamily);
        QVERIFY(traits(Role::Reviewer).atProject && traits(Role::Reviewer).atFamily);
        QVERIFY(traits(Role::Tester).atProject && traits(Role::Tester).atFamily);
        QVERIFY(traits(Role::Reviewer).usesReviewProfile);
        QVERIFY(!traits(Role::Tester).usesReviewProfile);
    }

    // --- Bestand und Zugehörigkeit -------------------------------------------

    void exactlyOneNodePerSession() {
        Hierarchy h;
        h.upsertProject(project("A"));
        h.upsertProject(project("B"));
        QVERIFY(h.setMembership(member("s1", NodeKind::Project, "A", Role::Worker)));
        QVERIFY(h.setMembership(member("s1", NodeKind::Project, "B", Role::Tester)));
        QCOMPARE(h.memberships().size(), 1);
        QCOMPARE(h.membershipOf("s1")->node.id, QStringLiteral("B"));
        QCOMPARE(h.membershipOf("s1")->role, Role::Tester);
        QVERIFY(h.sessionsOf({NodeKind::Project, "A"}).isEmpty());
        QCOMPARE(h.sessionsOf({NodeKind::Project, "B"}), QStringList{"s1"});
        QVERIFY(h.clearMembership("s1"));
        QVERIFY(!h.membershipOf("s1"));
        QVERIFY(!h.clearMembership("s1"));
    }

    void emptyIdsAreRejected() {
        Hierarchy h;
        QVERIFY(!h.upsertFamily({"", "x"}));
        QVERIFY(!h.upsertProject(project("")));
        QVERIFY(!h.setMembership(member("", NodeKind::Project, "A", Role::Worker)));
        QVERIFY(!h.setMembership(member("s", NodeKind::Project, "", Role::Worker)));
        QVERIFY(h == Hierarchy());
    }

    void upsertReplacesById() {
        Hierarchy h;
        h.upsertProject(project("A"));
        Project a = project("A");
        a.name = "Neu";
        h.upsertProject(a);
        QCOMPARE(h.projects().size(), 1);
        QCOMPARE(h.project("A")->name, QStringLiteral("Neu"));
    }

    void sessionsOfListsOnlyDirectMembers() {
        const Hierarchy h = fullCase();
        QCOMPARE(h.sessionsOf({NodeKind::Family, "F"}), (QStringList{"frev", "meta"}));
        QCOMPARE(h.sessionsOf({NodeKind::Project, "P"}),
                 (QStringList{"coord", "plain", "rev", "test", "work"}));
    }

    void removingProjectFreesItsSessions() {
        Hierarchy h = fullCase();
        QVERIFY(h.removeProject("P"));
        QVERIFY(!h.project("P"));
        for (const char *uid : {"coord", "work", "rev", "test", "plain"})
            QVERIFY2(!h.membershipOf(uid), uid);
        QVERIFY(h.membershipOf("qwork"));
        QVERIFY(!h.removeProject("P"));
    }

    void removingFamilyKeepsProjectsAtTopLevel() {
        Hierarchy h = fullCase();
        QVERIFY(h.removeFamily("F"));
        QVERIFY(!h.family("F"));
        QVERIFY(h.project("P"));
        QVERIFY(h.project("P")->familyId.isEmpty());
        QVERIFY(h.project("V")->familyId.isEmpty());
        QVERIFY(!h.membershipOf("meta"));
        QVERIFY(!h.membershipOf("frev"));
        QVERIFY(h.membershipOf("coord"));      // Projekt-Sitzungen bleiben
        QVERIFY(h.check(lexicalNormalizer).isEmpty());
    }

    // --- Verzeichnisse -------------------------------------------------------

    void prefixTrap() {
        // 🔑 `/a/b` darf nicht auf `/a/bc` passen.
        QVERIFY(pathIsInside("/a/b", "/a/b"));
        QVERIFY(pathIsInside("/a/b/c", "/a/b"));
        QVERIFY(!pathIsInside("/a/bc", "/a/b"));
        QVERIFY(!pathIsInside("/a/bc/d", "/a/b"));
        QVERIFY(!pathIsInside("/a", "/a/b"));
        QVERIFY(pathIsInside("/x", "/"));
        QVERIFY(!pathIsInside("", "/a"));
        QVERIFY(!pathIsInside("/a", ""));

        Hierarchy h;
        h.upsertProject(project("B", {}, {"/a/b"}));
        QCOMPARE(h.projectForDirectory("/a/b/src", lexicalNormalizer), QStringLiteral("B"));
        QVERIFY(h.projectForDirectory("/a/bc", lexicalNormalizer).isEmpty());
        QVERIFY(h.projectForDirectory("/a/bc/src", lexicalNormalizer).isEmpty());
    }

    void longestDirectoryWins() {
        Hierarchy h;
        h.upsertProject(project("Outer", {}, {"/w/repo"}));
        h.upsertProject(project("Inner", {}, {"/w/repo/sub"}));
        h.upsertProject(project("Other", {}, {"/w/other", "/w/repo/sub/deep"}));
        QCOMPARE(h.projectForDirectory("/w/repo/x", lexicalNormalizer), QStringLiteral("Outer"));
        QCOMPARE(h.projectForDirectory("/w/repo/sub/x", lexicalNormalizer), QStringLiteral("Inner"));
        QCOMPARE(h.projectForDirectory("/w/repo/subway", lexicalNormalizer), QStringLiteral("Outer"));
        QCOMPARE(h.projectForDirectory("/w/repo/sub/deep/y", lexicalNormalizer), QStringLiteral("Other"));
        QCOMPARE(h.projectForDirectory("/w/repo/sub/", lexicalNormalizer), QStringLiteral("Inner"));
        QCOMPARE(h.projectForDirectory("/w/repo/./sub/../sub", lexicalNormalizer), QStringLiteral("Inner"));
        QVERIFY(h.projectForDirectory("/w", lexicalNormalizer).isEmpty());
    }

    void directoryThroughSymlinkAndTrailingSlash() {
        QTemporaryDir tmp;
        QVERIFY(QDir().mkpath(tmp.filePath("real/repo/src")));
        QVERIFY(QFile::link(tmp.filePath("real/repo"), tmp.filePath("link")));
        Hierarchy h;
        // Eingetragen über den Symlink und mit Schrägstrich am Ende.
        h.upsertProject(project("P", {}, {tmp.filePath("link") + "/"}));
        QCOMPARE(h.projectForDirectory(tmp.filePath("real/repo/src")), QStringLiteral("P"));
        QCOMPARE(h.projectForDirectory(tmp.filePath("link/src/")), QStringLiteral("P"));
        QVERIFY(h.projectForDirectory(tmp.filePath("real")).isEmpty());
    }

    // --- Befehlskette ----------------------------------------------------------

    void superiorFollowsStrictChain() {
        const Hierarchy h = fullCase();
        QCOMPARE(h.superiorOf("work"), session("coord"));
        QCOMPARE(h.superiorOf("rev"), session("coord"));
        QCOMPARE(h.superiorOf("test"), session("coord"));
        QCOMPARE(h.superiorOf("coord"), session("meta"));
        QCOMPARE(h.superiorOf("vcoord"), session("meta"));
        QCOMPARE(h.superiorOf("meta"), human());
        QCOMPARE(h.superiorOf("qcoord"), human());           // ohne Familie: der Mensch
        QCOMPARE(h.superiorOf("qwork"), session("qcoord"));
        QCOMPARE(h.superiorOf("frev"), session("meta"));     // Familien-Reviewer
        QCOMPARE(h.superiorOf("plain"), Superior());         // ohne Rolle: keine Kette
        QCOMPARE(h.superiorOf("unbekannt"), Superior());
    }

    void superiorIrregularities() {
        using I = Superior::Irregularity;
        Hierarchy h = fullCase();
        // Coordinator fehlt.
        h.clearMembership("vcoord");
        QCOMPARE(h.superiorOf("vwork"), human(I::Vacant));
        // Zwei Coordinators: kein Raten.
        h.setMembership(member("coord2", NodeKind::Project, "P", Role::Coordinator));
        QCOMPARE(h.superiorOf("work"), human(I::Ambiguous));
        // Familie ohne Meta-Coordinator: regulär der Mensch.
        h.clearMembership("meta");
        QCOMPARE(h.superiorOf("qcoord"), human());
        h.setMembership(member("vcoord", NodeKind::Project, "V", Role::Coordinator));
        QCOMPARE(h.superiorOf("vcoord"), human());
        QCOMPARE(h.superiorOf("frev"), human(I::Vacant));
        // Falscher Knoten und fehlender Knoten.
        h.setMembership(member("m2", NodeKind::Project, "Q", Role::MetaCoordinator));
        QCOMPARE(h.superiorOf("m2"), human(I::Misplaced));
        h.setMembership(member("w2", NodeKind::Family, "F", Role::Worker));
        QCOMPARE(h.superiorOf("w2"), human(I::Misplaced));
        h.setMembership(member("lost", NodeKind::Project, "gibt-es-nicht", Role::Worker));
        QCOMPARE(h.superiorOf("lost"), human(I::UnknownNode));
    }

    // --- Bestandsprüfung ---------------------------------------------------------

    void cleanCaseHasNoFindings() {
        QCOMPARE(fullCase().check(lexicalNormalizer), QList<Finding>());
    }

    void findingSeveralCoordinators() {
        Hierarchy h = fullCase();
        h.setMembership(member("coord2", NodeKind::Project, "P", Role::Coordinator));
        const QList<Finding> f = h.check(lexicalNormalizer);
        QCOMPARE(f.size(), 1);
        QCOMPARE(f[0].kind, Finding::Kind::SeveralCoordinators);
        QCOMPARE(f[0].node, (NodeRef{NodeKind::Project, "P"}));
        QCOMPARE(f[0].sessionUids, (QStringList{"coord", "coord2"}));
    }

    void findingSeveralMetaCoordinators() {
        Hierarchy h = fullCase();
        h.setMembership(member("meta2", NodeKind::Family, "F", Role::MetaCoordinator));
        const QList<Finding> f = h.check(lexicalNormalizer);
        QCOMPARE(kinds(f), QList<Finding::Kind>{Finding::Kind::SeveralMetaCoordinators});
        QCOMPARE(f[0].sessionUids, (QStringList{"meta", "meta2"}));
    }

    void findingTooManySessions() {
        Hierarchy h = fullCase();
        Project q = *h.project("Q");
        q.maxSessions = 2;
        h.upsertProject(q);
        QVERIFY(h.check(lexicalNormalizer).isEmpty());   // genau 2: erlaubt
        h.setMembership(member("q3", NodeKind::Project, "Q", Role::Worker));
        const QList<Finding> f = h.check(lexicalNormalizer);
        QCOMPARE(kinds(f), QList<Finding::Kind>{Finding::Kind::TooManySessions});
        QCOMPARE(f[0].detail, QStringLiteral("3/2"));
    }

    void findingUnknownNodeAndFamily() {
        Hierarchy h = fullCase();
        h.setMembership(member("lost", NodeKind::Family, "weg", Role::Tester));
        h.upsertProject(project("Z", "keine-familie"));
        const QList<Finding> f = h.check(lexicalNormalizer);
        QCOMPARE(kinds(f), (QList<Finding::Kind>{Finding::Kind::UnknownNode,
                                                 Finding::Kind::UnknownFamily}));
        QCOMPARE(f[0].sessionUids, QStringList{"lost"});
        QCOMPARE(f[1].node.id, QStringLiteral("Z"));
        QCOMPARE(f[1].detail, QStringLiteral("keine-familie"));
    }

    void findingMisplacedRole() {
        Hierarchy h = fullCase();
        h.setMembership(member("m2", NodeKind::Project, "Q", Role::MetaCoordinator));
        h.setMembership(member("c2", NodeKind::Family, "F", Role::Coordinator));
        h.setMembership(member("w2", NodeKind::Family, "F", Role::Worker));
        const QList<Finding> f = h.check(lexicalNormalizer);
        QCOMPARE(kinds(f), (QList<Finding::Kind>(3, Finding::Kind::MisplacedRole)));
        QCOMPARE(f[0].sessionUids, QStringList{"c2"});
        QCOMPARE(f[0].detail, QStringLiteral("coordinator"));
        QCOMPARE(f[1].sessionUids, QStringList{"m2"});
        QCOMPARE(f[2].sessionUids, QStringList{"w2"});
        // Ein falsch platzierter Meta-Coordinator an einem Projekt zählt nicht als Coordinator,
        // ein falsch platzierter Coordinator an einer Familie nicht als Meta-Coordinator.
    }

    void findingSharedDirectory() {
        Hierarchy h = fullCase();
        h.upsertProject(project("Dup", {}, {"/w/p/"}));        // Schrägstrich am Ende: derselbe
        h.upsertProject(project("Nested", {}, {"/w/p/sub"}));  // darin: kein Befund
        const QList<Finding> f = h.check(lexicalNormalizer);
        QCOMPARE(kinds(f), QList<Finding::Kind>{Finding::Kind::SharedDirectory});
        QCOMPARE(f[0].projectIds, (QStringList{"P", "Dup"}));
        QCOMPARE(f[0].detail, QStringLiteral("/w/p"));
    }

    void findingSharedDirectoryThroughSymlink() {
        QTemporaryDir tmp;
        QVERIFY(QDir().mkpath(tmp.filePath("real")));
        QVERIFY(QFile::link(tmp.filePath("real"), tmp.filePath("link")));
        Hierarchy h;
        h.upsertProject(project("A", {}, {tmp.filePath("real")}));
        h.upsertProject(project("B", {}, {tmp.filePath("link")}));
        QVERIFY(h.check(lexicalNormalizer).isEmpty());          // ohne Auflösung verschieden
        QCOMPARE(kinds(h.check()), QList<Finding::Kind>{Finding::Kind::SharedDirectory});
    }

    void findingUnknownReviewProfile() {
        Hierarchy h = fullCase();
        h.setMembership(member("rev", NodeKind::Project, "P", Role::Reviewer, "geheim"));
        const QList<Finding> f = h.check(lexicalNormalizer);
        QCOMPARE(kinds(f), QList<Finding::Kind>{Finding::Kind::UnknownReviewProfile});
        QCOMPARE(f[0].detail, QStringLiteral("geheim"));
    }

    // --- Ablage ----------------------------------------------------------------------

    void jsonRoundTrip() {
        Hierarchy h = fullCase();
        Project p = *h.project("P");
        p.release = ReleaseRule::HumanOnly;
        p.maxSessions = 7;
        p.dirs.append({"/w/p-wt", DirKind::Worktree});
        p.shortName = QStringLiteral("Ää");
        h.upsertProject(p);
        const QByteArray json = h.toJson();
        Hierarchy back;
        const LoadResult r = Hierarchy::fromJson(json, &back);
        QVERIFY2(r.ok(), qPrintable(r.message));
        QCOMPARE(r.version, kFormatVersion);
        QVERIFY(back == h);
        QCOMPARE(back.toJson(), json);
    }

    void emptyHierarchyRoundTrip() {
        Hierarchy back;
        back.upsertFamily({"x", "y"});
        QVERIFY(Hierarchy::fromJson(Hierarchy().toJson(), &back).ok());
        QVERIFY(back == Hierarchy());
    }

    void newerVersionIsNeitherReadNorOverwritten() {
        QJsonObject root = QJsonDocument::fromJson(fullCase().toJson()).object();
        root["version"] = kFormatVersion + 1;
        Hierarchy out = fullCase();
        const Hierarchy before = out;
        const LoadResult r = Hierarchy::fromJson(QJsonDocument(root).toJson(), &out);
        QCOMPARE(r.error, LoadResult::Error::NewerVersion);
        QVERIFY(!r.mayOverwrite());
        QCOMPARE(r.version, kFormatVersion + 1);
        QVERIFY(r.message.contains(QString::number(kFormatVersion + 1)));
        QVERIFY(out == before);                 // unverändert
        // Gegenprobe: die bekannte Fassung darf überschrieben werden.
        QVERIFY(Hierarchy::fromJson(fullCase().toJson(), &out).mayOverwrite());
    }

    void brokenOrForeignInputFailsCleanly_data() {
        QTest::addColumn<QByteArray>("json");
        QTest::addColumn<int>("error");
        using E = LoadResult::Error;
        const auto e = [](E x) { return int(x); };
        QTest::newRow("leer") << QByteArray() << e(E::NotJson);
        QTest::newRow("kaputt") << QByteArray("{\"format\":") << e(E::NotJson);
        QTest::newRow("liste") << QByteArray("[]") << e(E::NotJson);
        QTest::newRow("fremd") << QByteArray("{\"version\":1}") << e(E::Foreign);
        QTest::newRow("andere-kennung") << j("{'format':'x','version':1}") << e(E::Foreign);
        QTest::newRow("ohne-version") << j("{'format':'qtmux-hierarchy'}") << e(E::BadVersion);
        QTest::newRow("version-text") << j("{'format':'qtmux-hierarchy','version':'1'}") << e(E::BadVersion);
        QTest::newRow("version-bruch") << j("{'format':'qtmux-hierarchy','version':1.5}") << e(E::BadVersion);
        QTest::newRow("version-null") << j("{'format':'qtmux-hierarchy','version':0}") << e(E::BadVersion);
        QTest::newRow("familien-kein-array") << j("{'format':'qtmux-hierarchy','version':1,'families':{}}") << e(E::Invalid);
        QTest::newRow("familie-ohne-id") << j("{'format':'qtmux-hierarchy','version':1,'families':[{'name':'x'}]}") << e(E::Invalid);
        QTest::newRow("familie-kein-objekt") << j("{'format':'qtmux-hierarchy','version':1,'families':[3]}") << e(E::Invalid);
        QTest::newRow("familie-doppelt") << j("{'format':'qtmux-hierarchy','version':1,'families':[{'id':'a'},{'id':'a'}]}") << e(E::Invalid);
        QTest::newRow("projekt-doppelt") << j("{'format':'qtmux-hierarchy','version':1,'projects':[{'id':'a'},{'id':'a'}]}") << e(E::Invalid);
        QTest::newRow("name-zahl") << j("{'format':'qtmux-hierarchy','version':1,'projects':[{'id':'a','name':5}]}") << e(E::Invalid);
        QTest::newRow("dir-art-unbekannt") << j("{'format':'qtmux-hierarchy','version':1,'projects':[{'id':'a','dirs':[{'path':'/x','kind':'svn'}]}]}") << e(E::Invalid);
        QTest::newRow("dir-ohne-pfad") << j("{'format':'qtmux-hierarchy','version':1,'projects':[{'id':'a','dirs':[{'kind':'worktree'}]}]}") << e(E::Invalid);
        QTest::newRow("tor-unbekannt") << j("{'format':'qtmux-hierarchy','version':1,'projects':[{'id':'a','gates':[{'kind':'lint'}]}]}") << e(E::Invalid);
        QTest::newRow("hoechstzahl-negativ") << j("{'format':'qtmux-hierarchy','version':1,'projects':[{'id':'a','maxSessions':-1}]}") << e(E::Invalid);
        QTest::newRow("hoechstzahl-text") << j("{'format':'qtmux-hierarchy','version':1,'projects':[{'id':'a','maxSessions':'3'}]}") << e(E::Invalid);
        QTest::newRow("regel-unbekannt") << j("{'format':'qtmux-hierarchy','version':1,'projects':[{'id':'a','release':'egal'}]}") << e(E::Invalid);
        QTest::newRow("profil-zahl") << j("{'format':'qtmux-hierarchy','version':1,'projects':[{'id':'a','reviewProfiles':[1]}]}") << e(E::Invalid);
        QTest::newRow("rolle-unbekannt") << j("{'format':'qtmux-hierarchy','version':1,'members':[{'session':'s','node':'project','nodeId':'a','role':'observer'}]}") << e(E::Invalid);
        QTest::newRow("knotenart-unbekannt") << j("{'format':'qtmux-hierarchy','version':1,'members':[{'session':'s','node':'team','nodeId':'a'}]}") << e(E::Invalid);
        QTest::newRow("sitzung-doppelt") << j("{'format':'qtmux-hierarchy','version':1,'members':[{'session':'s','nodeId':'a'},{'session':'s','nodeId':'b'}]}") << e(E::Invalid);
        QTest::newRow("ohne-knoten") << j("{'format':'qtmux-hierarchy','version':1,'members':[{'session':'s'}]}") << e(E::Invalid);
    }

    void brokenOrForeignInputFailsCleanly() {
        QFETCH(QByteArray, json);
        QFETCH(int, error);
        Hierarchy out = fullCase();
        const Hierarchy before = out;
        const LoadResult r = Hierarchy::fromJson(json, &out);
        QCOMPARE(int(r.error), error);
        QVERIFY(!r.message.isEmpty());
        QVERIFY(out == before);
    }

    void unknownFieldsDoNotDisturb() {
        const QByteArray json = j("{'format':'qtmux-hierarchy','version':1,'neu':{'x':1}, 'families':[{'id':'F','name':'f','farbe':'rot'}], 'projects':[{'id':'P','family':'F','zukunft':[1,2],'dirs':[{'path':'/p','extra':true}]}], 'members':[{'session':'s','node':'project','nodeId':'P','role':'worker','steckbrief':{}}]}");
        Hierarchy h;
        const LoadResult r = Hierarchy::fromJson(json, &h);
        QVERIFY2(r.ok(), qPrintable(r.message));
        QCOMPARE(h.project("P")->familyId, QStringLiteral("F"));
        QCOMPARE(h.project("P")->dirs.first().kind, DirKind::GitRoot);   // Vorgabe
        QCOMPARE(h.project("P")->release, ReleaseRule::NextHigher);       // Vorgabe
        QCOMPARE(h.membershipOf("s")->role, Role::Worker);
    }

    void sizeAndCountLimits() {
        Hierarchy h;
        // Größe
        QByteArray big = j("{'format':'qtmux-hierarchy','version':1,'x':'");
        big += QByteArray(int(limits::kMaxJsonBytes), 'a');
        big += "\"}";
        QCOMPARE(Hierarchy::fromJson(big, &h).error, LoadResult::Error::TooLarge);

        // Anzahl
        QJsonArray members;
        for (int i = 0; i <= limits::kMaxMembers; ++i)
            members.append(QJsonObject{{"session", QString::number(i)}, {"nodeId", "P"}});
        QJsonObject root{{"format", "qtmux-hierarchy"}, {"version", 1}, {"members", members}};
        QCOMPARE(Hierarchy::fromJson(QJsonDocument(root).toJson(QJsonDocument::Compact), &h).error,
                 LoadResult::Error::TooMany);
        members.removeLast();
        root["members"] = members;
        QVERIFY(Hierarchy::fromJson(QJsonDocument(root).toJson(QJsonDocument::Compact), &h).ok());

        // Textlänge
        const QString longName(limits::kMaxTextLength + 1, u'n');
        QJsonObject r2{{"format", "qtmux-hierarchy"}, {"version", 1},
                       {"families", QJsonArray{QJsonObject{{"id", "F"}, {"name", longName}}}}};
        QCOMPARE(Hierarchy::fromJson(QJsonDocument(r2).toJson(), &h).error, LoadResult::Error::Invalid);

        // Tore: über der Schutzgrenze abgelehnt, darunter beliebig viele (mehr als vier).
        QJsonArray gates;
        for (int i = 0; i < 9; ++i)
            gates.append(QJsonObject{{"kind", "test"}});
        QJsonObject r3{{"format", "qtmux-hierarchy"}, {"version", 1},
                       {"projects", QJsonArray{QJsonObject{{"id", "P"}, {"gates", gates}}}}};
        Hierarchy g;
        QVERIFY(Hierarchy::fromJson(QJsonDocument(r3).toJson(), &g).ok());
        QCOMPARE(g.project("P")->gates.size(), 9);
    }
};

QTEST_GUILESS_MAIN(TestHierarchy)
#include "tst_hierarchy.moc"
