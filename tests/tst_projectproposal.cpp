#include <QtTest>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include "ProjectProposal.h"

using namespace qtmux;
using namespace qtmux::proposal;
using hierarchy::DirKind;
using hierarchy::Hierarchy;

/// Tests für den Projektvorschlag (QTMUX-167). Bis auf `diskSourceEndToEnd` ohne Platte: Die
/// Repositories beschreibt eine Attrappe (`FakeGit`), die `GitSource` bedient.
class TestProjectProposal : public QObject {
    Q_OBJECT

private:
    struct FakeRepo {
        QString root;
        QList<gitrepo::WorkTree> linked;   // Worktrees (exists frei wählbar)
        bool bare = false;
        bool submodule = false;
    };

    /// Attrappe: Ein Verzeichnis gehört zu dem Repo, dessen Wurzel oder Worktree es am längsten
    /// enthält (so wie die echte Aufwärtssuche bei verschachtelten Repos die innere `.git` findet).
    struct FakeGit {
        QList<FakeRepo> repos;
        mutable QStringList locateCalls;

        GitSource source() const {
            GitSource g;
            g.normalize = hierarchy::lexicalNormalizer;
            g.locate = [this](const QString &dir) {
                locateCalls.append(dir);
                const QString d = hierarchy::lexicalNormalizer(dir);
                gitrepo::Location best;
                qsizetype bestLen = -1;
                for (const FakeRepo &r : repos) {
                    QList<gitrepo::WorkTree> trees{{r.root, gitrepo::TreeKind::Main, true}};
                    trees += r.linked;
                    for (const gitrepo::WorkTree &t : trees) {
                        if (!t.exists || !hierarchy::pathIsInside(d, t.path) || t.path.size() <= bestLen)
                            continue;
                        bestLen = t.path.size();
                        best = gitrepo::Location();
                        best.valid = true;
                        best.bare = r.bare;
                        best.submodule = r.submodule;
                        best.kind = t.kind;
                        best.workTreeRoot = r.bare && t.kind == gitrepo::TreeKind::Main ? QString() : t.path;
                        best.mainRoot = r.root;
                        best.commonDir = r.root + "/.git";
                        best.gitDir = best.commonDir;
                    }
                }
                return best;
            };
            g.workTrees = [this](const gitrepo::Location &loc) {
                gitrepo::WorkTreeList out;
                for (const FakeRepo &r : repos) {
                    if (r.root != loc.mainRoot)
                        continue;
                    out.trees.append({r.root, gitrepo::TreeKind::Main, true});
                    out.trees += r.linked;
                }
                return out;
            };
            return g;
        }
    };

    static gitrepo::WorkTree wt(const QString &p, bool exists = true) {
        return {p, gitrepo::TreeKind::Linked, exists};
    }

    /// Standard-Landschaft: alpha mit Worktree (und einem fortgefallenen), beta, ein Submodul.
    static FakeGit landscape() {
        FakeGit g;
        g.repos.append(FakeRepo{"/w/alpha", {wt("/w/alpha-wt"), wt("/w/alpha-gone", false)}});
        g.repos.append(FakeRepo{"/w/beta", {}});
        g.repos.append(FakeRepo{"/w/super", {}});
        g.repos.append(FakeRepo{"/w/super/sub", {}, false, true});
        return g;
    }

    static QList<ProposedDir> dirs(std::initializer_list<std::pair<const char *, DirKind>> l) {
        QList<ProposedDir> out;
        for (const auto &[p, k] : l)
            out.append({QString::fromUtf8(p), k});
        return out;
    }

private slots:
    // --- Aus Git-Wurzeln --------------------------------------------------------

    void gitRootCollectsWorktreesAndSubdirectories() {
        const FakeGit g = landscape();
        const QList<SessionInfo> s{{"s1", "/w/alpha/src", ""},
                                   {"s2", "/w/alpha-wt/deep", "G"},
                                   {"s3", "/tmp/kein-repo", ""}};
        const QList<Proposal> p = fromGitRoots(s, Hierarchy(), {}, g.source());
        QCOMPARE(p.size(), 1);
        QCOMPARE(p[0].source, Source::GitRoot);
        QCOMPARE(p[0].name, QStringLiteral("alpha"));
        QCOMPARE(p[0].shortName, QStringLiteral("AL"));
        QCOMPARE(p[0].repoRoots, QStringList{"/w/alpha"});
        // Der fortgefallene Worktree fehlt.
        QCOMPARE(p[0].dirs, dirs({{"/w/alpha", DirKind::GitRoot}, {"/w/alpha-wt", DirKind::Worktree}}));
        QCOMPARE(p[0].sessionUids, (QStringList{"s1", "s2"}));
        QVERIFY(!p[0].occasions);
    }

    void submoduleGetsItsOwnProposal() {
        const FakeGit g = landscape();
        const QList<SessionInfo> s{{"a", "/w/super/sub/x", ""}, {"b", "/w/super/doc", ""}};
        const QList<Proposal> p = fromGitRoots(s, Hierarchy(), {}, g.source());
        QCOMPARE(p.size(), 2);
        QCOMPARE(p[0].repoRoots, QStringList{"/w/super/sub"});
        QCOMPARE(p[0].sessionUids, QStringList{"a"});
        QCOMPARE(p[0].name, QStringLiteral("sub"));
        QCOMPARE(p[1].repoRoots, QStringList{"/w/super"});
        QCOMPARE(p[1].sessionUids, QStringList{"b"});
    }

    void rejectedRootIsNotProposed() {
        const FakeGit g = landscape();
        const QList<SessionInfo> s{{"s1", "/w/alpha", ""}, {"s2", "/w/beta/x", ""}};
        const QList<Proposal> p = fromGitRoots(s, Hierarchy(), {"/w/alpha/"}, g.source());
        QCOMPARE(p.size(), 1);
        QCOMPARE(p[0].repoRoots, QStringList{"/w/beta"});
    }

    void rootAlreadyInProjectIsNotProposed() {
        const FakeGit g = landscape();
        const QList<SessionInfo> s{{"s1", "/w/alpha", ""}, {"s2", "/w/beta", ""}};
        Hierarchy h;
        hierarchy::Project pr;
        pr.id = "X";
        pr.dirs = {{"/w/alpha-wt", DirKind::Worktree}};   // nur ein Worktree eingetragen
        h.upsertProject(pr);
        hierarchy::Project pb;
        pb.id = "Y";
        pb.dirs = {{"/w", DirKind::GitRoot}};             // umfasst beta, aber auch alpha
        QCOMPARE(fromGitRoots(s, h, {}, g.source()).size(), 1);
        h.upsertProject(pb);
        QVERIFY(fromGitRoots(s, h, {}, g.source()).isEmpty());
    }

    void sessionsWithMembershipAreLeftOut() {
        const FakeGit g = landscape();
        const QList<SessionInfo> s{{"s1", "/w/alpha", ""}, {"s2", "/w/alpha-wt", ""}};
        Hierarchy h;
        h.setMembership({"s1", {hierarchy::NodeKind::Project, "irgendwo"}, hierarchy::Role::Worker, {}});
        QList<Proposal> p = fromGitRoots(s, h, {}, g.source());
        QCOMPARE(p.size(), 1);
        QCOMPARE(p[0].sessionUids, QStringList{"s2"});
        h.setMembership({"s2", {hierarchy::NodeKind::Project, "irgendwo"}, hierarchy::Role::None, {}});
        QVERIFY(fromGitRoots(s, h, {}, g.source()).isEmpty());
    }

    void bareRepositoryNameDropsSuffix() {
        FakeGit g;
        g.repos.append(FakeRepo{"/srv/proj.git", {wt("/w/proj-feature")}, true});
        const QList<Proposal> p =
            fromGitRoots({{"s", "/w/proj-feature/src", ""}}, Hierarchy(), {}, g.source());
        QCOMPARE(p.size(), 1);
        QCOMPARE(p[0].name, QStringLiteral("proj"));
        QCOMPARE(p[0].dirs, dirs({{"/srv/proj.git", DirKind::GitRoot},
                                  {"/w/proj-feature", DirKind::Worktree}}));
    }

    void eachDirectoryIsLookedUpOnce() {
        const FakeGit g = landscape();
        const QList<SessionInfo> s{{"s1", "/w/alpha", ""}, {"s2", "/w/alpha", ""}, {"s3", "/w/beta", ""}};
        fromGitRoots(s, Hierarchy(), {}, g.source());
        QCOMPARE(g.locateCalls, (QStringList{"/w/alpha", "/w/beta"}));
    }

    // --- Aus Gruppen (Umstieg) ------------------------------------------------------

    void groupWithOneRepository() {
        const FakeGit g = landscape();
        const QList<SessionInfo> s{{"s1", "/w/alpha", "Mein Projekt"}, {"s2", "/w/alpha-wt", "Mein Projekt"}};
        const QList<Proposal> p = fromGroups(s, Hierarchy(), g.source());
        QCOMPARE(p.size(), 1);
        QCOMPARE(p[0].source, Source::Group);
        QCOMPARE(p[0].name, QStringLiteral("Mein Projekt"));
        QCOMPARE(p[0].groupName, QStringLiteral("Mein Projekt"));
        QCOMPARE(p[0].shortName, QStringLiteral("ME"));
        QCOMPARE(p[0].repoRoots, QStringList{"/w/alpha"});
        QCOMPARE(p[0].sessionUids, (QStringList{"s1", "s2"}));
        QVERIFY(!p[0].occasions);
    }

    void groupSpanningRepositories() {
        const FakeGit g = landscape();
        const QList<SessionInfo> s{{"s1", "/w/alpha", "G"}, {"s2", "/w/beta", "G"}};
        const QList<Proposal> p = fromGroups(s, Hierarchy(), g.source());
        QCOMPARE(p.size(), 1);
        QCOMPARE(p[0].occasions, Occasions(Occasion::GroupSpansRepos));
        QCOMPARE(p[0].repoRoots, (QStringList{"/w/alpha", "/w/beta"}));
        QCOMPARE(p[0].dirs, dirs({{"/w/alpha", DirKind::GitRoot}, {"/w/alpha-wt", DirKind::Worktree},
                                  {"/w/beta", DirKind::GitRoot}}));
    }

    void groupWithoutRepository() {
        const FakeGit g = landscape();
        const QList<Proposal> p = fromGroups({{"s1", "/tmp/a", "Server"}, {"s2", "", "Server"}},
                                             Hierarchy(), g.source());
        QCOMPARE(p.size(), 1);
        QCOMPARE(p[0].occasions, Occasions(Occasion::GroupWithoutRepo));
        QVERIFY(p[0].dirs.isEmpty());
        QCOMPARE(p[0].sessionUids, (QStringList{"s1", "s2"}));
    }

    void twoGroupsShareARoot() {
        const FakeGit g = landscape();
        const QList<SessionInfo> s{{"s1", "/w/alpha", "Eins"}, {"s2", "/w/alpha-wt", "Zwei"}};
        const QList<Proposal> p = fromGroups(s, Hierarchy(), g.source());
        QCOMPARE(p.size(), 2);
        for (const Proposal &x : p) {
            QVERIFY(x.occasions.testFlag(Occasion::RootSharedByGroups));
            QCOMPARE(x.repoRoots, QStringList{"/w/alpha"});
        }
        QCOMPARE(p[0].sharedWithGroups, QStringList{"Zwei"});
        QCOMPARE(p[1].sharedWithGroups, QStringList{"Eins"});
        QCOMPARE(p[0].sessionUids, QStringList{"s1"});
        QCOMPARE(p[1].sessionUids, QStringList{"s2"});
    }

    void repositorySplitBetweenGroupAndNoGroup() {
        const FakeGit g = landscape();
        const QList<SessionInfo> s{{"s1", "/w/alpha", "G"}, {"s2", "/w/alpha-wt", ""},
                                   {"s3", "/w/beta", ""}};
        const QList<Proposal> p = fromGroups(s, Hierarchy(), g.source());
        QCOMPARE(p.size(), 1);
        QCOMPARE(p[0].occasions, Occasions(Occasion::RepoSplitAcrossGroup));
        QCOMPARE(p[0].sessionUids, (QStringList{"s1", "s2"}));
        QCOMPARE(p[0].ungroupedSessionUids, QStringList{"s2"});
    }

    void groupRootAlreadyInProject() {
        const FakeGit g = landscape();
        Hierarchy h;
        hierarchy::Project pr;
        pr.id = "X";
        pr.shortName = "GE";
        pr.dirs = {{"/w/alpha", DirKind::GitRoot}};
        h.upsertProject(pr);
        const QList<Proposal> p =
            fromGroups({{"s1", "/w/alpha", "Gemeinsam"}, {"s2", "/w/beta", "Gemeinsam"}}, h, g.source());
        QCOMPARE(p.size(), 1);
        QCOMPARE(p[0].occasions, Occasions(Occasion::RootAlreadyInProject) | Occasion::GroupSpansRepos);
        QCOMPARE(p[0].repoRoots, QStringList{"/w/beta"});
        QCOMPARE(p[0].shortName, QStringLiteral("GM"));   // „GE“ ist vergeben
    }

    // --- Zusammen ------------------------------------------------------------------

    void proposeAllPrefersGroups() {
        const FakeGit g = landscape();
        const QList<SessionInfo> s{{"s1", "/w/alpha", "G"}, {"s2", "/w/beta", ""},
                                   {"s3", "/w/alpha-wt", ""}};
        const QList<Proposal> p = proposeAll(s, Hierarchy(), {}, g.source());
        QCOMPARE(p.size(), 2);
        QCOMPARE(p[0].source, Source::Group);
        QCOMPARE(p[0].repoRoots, QStringList{"/w/alpha"});
        QCOMPARE(p[1].source, Source::GitRoot);
        QCOMPARE(p[1].repoRoots, QStringList{"/w/beta"});   // alpha kein zweites Mal
    }

    // --- Kürzel ---------------------------------------------------------------------

    void shortNames() {
        QCOMPARE(suggestShortName("alpha", {}), QStringLiteral("AL"));
        QCOMPARE(suggestShortName("alpha", {"al"}), QStringLiteral("AP"));
        QCOMPARE(suggestShortName("alpha", {"AL", "AP", "AH"}), QStringLiteral("AA"));
        QCOMPARE(suggestShortName("ab", {"AB"}), QStringLiteral("A2"));
        QCOMPARE(suggestShortName("Q", {}), QStringLiteral("Q2"));
        QCOMPARE(suggestShortName("rollen-s2", {}), QStringLiteral("RO"));
        QCOMPARE(suggestShortName(QStringLiteral("ärger"), {}), QStringLiteral("ÄR"));
        QCOMPARE(suggestShortName("--", {}), QStringLiteral("PR"));
        QCOMPARE(suggestShortName("123", {}), QStringLiteral("12"));
        // Vorschläge in einem Lauf nehmen einander das Kürzel nicht weg.
        FakeGit g;
        g.repos.append(FakeRepo{"/w/alpha", {}});
        g.repos.append(FakeRepo{"/x/alpine", {}});
        const QList<Proposal> p =
            fromGitRoots({{"a", "/w/alpha", ""}, {"b", "/x/alpine", ""}}, Hierarchy(), {}, g.source());
        QCOMPARE(p.size(), 2);
        QCOMPARE(p[0].shortName, QStringLiteral("AL"));
        QCOMPARE(p[1].shortName, QStringLiteral("AP"));
    }

    // --- Mit der echten Platte ----------------------------------------------------

    void diskSourceEndToEnd() {
        QTemporaryDir tmp;
        const QString main = tmp.filePath("main");
        const QString wtPath = tmp.filePath("main-wt");
        const auto write = [](const QString &path, const QByteArray &c) {
            QDir().mkpath(QFileInfo(path).absolutePath());
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(c);
        };
        write(main + "/.git/HEAD", "ref: refs/heads/main\n");
        QDir().mkpath(main + "/.git/objects");
        QDir().mkpath(main + "/.git/refs");
        write(main + "/.git/worktrees/w/commondir", "../..\n");
        write(main + "/.git/worktrees/w/HEAD", "ref: refs/heads/w\n");
        write(main + "/.git/worktrees/w/gitdir", (wtPath + "/.git\n").toUtf8());
        write(wtPath + "/.git", ("gitdir: " + main + "/.git/worktrees/w\n").toUtf8());
        QDir().mkpath(main + "/src");

        const QList<Proposal> p = fromGitRoots({{"a", main + "/src", ""}, {"b", wtPath, ""}},
                                               Hierarchy(), {}, GitSource::disk());
        QCOMPARE(p.size(), 1);
        QCOMPARE(p[0].name, QStringLiteral("main"));
        QCOMPARE(p[0].dirs.size(), 2);
        QCOMPARE(p[0].dirs[0].path, QFileInfo(main).canonicalFilePath());
        QCOMPARE(p[0].dirs[1].path, QFileInfo(wtPath).canonicalFilePath());
        QCOMPARE(p[0].dirs[1].kind, DirKind::Worktree);
        QCOMPARE(p[0].sessionUids, (QStringList{"a", "b"}));
    }
};

QTEST_GUILESS_MAIN(TestProjectProposal)
#include "tst_projectproposal.moc"
