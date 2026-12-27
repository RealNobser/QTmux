#include <QElapsedTimer>
#include <QtTest>
#include "TestSpeaks.h"

#include "SavedViewPaths.h"

/// Ordner einer gespeicherten Sicht auf einem anderen Rechner (QTMUX-210).
namespace qtmux {

using namespace savedview;
using Rules = QList<FolderRule>;

class TestSavedViewPaths : public QObject {
    Q_OBJECT

    static SavedView viewOf(const QStringList &dirs)
    {
        SavedView v;
        SavedWindow w;
        for (const QString &d : dirs) {
            SessionEntry s;
            s.uid = QStringLiteral("s%1").arg(w.sessions.size());
            s.workingDir = d;
            w.sessions << s;
        }
        v.windows << w;
        return v;
    }

private slots:
    void replaces_data()
    {
        QTest::addColumn<QString>("path");
        QTest::addColumn<Rules>("rules");
        QTest::addColumn<QString>("expected");
        const Rules home{{"/home/anna", "/Users/ben"}};
        QTest::newRow("below") << "/home/anna/projekt/x" << home << "/Users/ben/projekt/x";
        QTest::newRow("itself") << "/home/anna" << home << "/Users/ben";
        QTest::newRow("trailing slash") << "/home/anna/" << home << "/Users/ben";
        QTest::newRow("slash in the rule") << "/home/anna/a" << Rules{{"/home/anna/", "/Users/ben/"}} << "/Users/ben/a";
        QTest::newRow("only at a folder") << "/home/annabell/a" << home << "/home/annabell/a";
        QTest::newRow("not in the middle") << "/srv/home/anna" << home << "/srv/home/anna";
        QTest::newRow("way back out") << "/home/anna/../ben/a" << home << "/home/anna/../ben/a";
        QTest::newRow("unix case") << "/Home/Anna/a" << home << "/Home/Anna/a";
        QTest::newRow("longest") << "/home/anna/arbeit/x" << Rules{{"/home/anna", "/a"}, {"/home/anna/arbeit", "/b"}} << "/b/x";
        QTest::newRow("longest first") << "/home/anna/arbeit/x" << Rules{{"/home/anna/arbeit", "/b"}, {"/home/anna", "/a"}} << "/b/x";
        QTest::newRow("no chain") << "/a/x" << Rules{{"/a", "/b"}, {"/b", "/c"}} << "/b/x";
        QTest::newRow("swap") << "/b/x" << Rules{{"/a", "/b"}, {"/b", "/a"}} << "/a/x";
        QTest::newRow("from root") << "/x/y" << Rules{{"/", "/mnt/alt"}} << "/mnt/alt/x/y";
        QTest::newRow("to root") << "/mnt/alt/x" << Rules{{"/mnt/alt", "/"}} << "/x";
        QTest::newRow("windows case") << "c:/users/ANNA/a" << Rules{{"C:\\Users\\Anna", "D:\\Ben"}} << "D:\\Ben\\a";
        QTest::newRow("windows to unix") << "C:\\Users\\anna\\a\\b" << Rules{{"C:\\Users\\anna", "/home/anna"}} << "/home/anna/a/b";
        QTest::newRow("unix to windows") << "/home/anna/a/b" << Rules{{"/home/anna", "C:\\Users\\anna"}} << "C:\\Users\\anna\\a\\b";
        QTest::newRow("windows with slashes") << "/home/anna/a" << Rules{{"/home/anna", "C:/Users/anna"}} << "C:/Users/anna/a";
        QTest::newRow("drive") << "C:\\a\\b" << Rules{{"C:\\", "D:\\"}} << "D:\\a\\b";
        QTest::newRow("bare drive") << "C:\\a" << Rules{{"C:", "D:"}} << "D:\\a";
        QTest::newRow("drive itself") << "C:\\" << Rules{{"C:\\", "D:"}} << "D:\\";
        QTest::newRow("drive is no folder") << "C:\\a" << Rules{{"/", "/x"}} << "C:\\a";
        QTest::newRow("share") << "\\\\server\\teil\\a" << Rules{{"\\\\SERVER\\teil", "/mnt/teil"}} << "/mnt/teil/a";
        QTest::newRow("to share") << "/mnt/teil/a" << Rules{{"/mnt/teil", "\\\\server\\teil"}} << "\\\\server\\teil\\a";
        QTest::newRow("backslash in a unix name") << "/home/anna/a\\b" << home << "/Users/ben/a\\b";
        QTest::newRow("relative") << "projekt/a" << home << "projekt/a";
        QTest::newRow("empty") << "" << home << "";
    }
    void replaces()
    {
        QFETCH(QString, path);
        QFETCH(Rules, rules);
        QCOMPARE(rulesProblem(rules), QString());
        QTEST(replacedFolder(path, rules).value_or("?"), "expected");
    }

    void whatCannotBeWritten()
    {
        // Unter Windows wären das zwei Ordner.
        QVERIFY(!replacedFolder("/home/anna/a\\b", {{"/home/anna", "C:\\x"}}));
        QVERIFY(!replacedFolder("/a/" + QString(100, 'n'), {{"/a", "/" + QString(limits::kMaxPath - 50, 'm')}}));
        const FolderReplacement r = replaceFolders(viewOf({"/home/anna/a\\b"}), {{"/home/anna", "C:\\x"}});
        QVERIFY(r.problem.isEmpty() && r.changes.isEmpty());
        QCOMPARE(r.untouched, (QList<FolderReplacement::Untouched>{{"s0", {}, "workingDir", "/home/anna/a\\b"}}));
        QVERIFY(r.view == viewOf({"/home/anna/a\\b"}));
    }

    void badRules()
    {
        const SavedView v = viewOf({"/a/x"});
        for (const Rules &bad : {Rules{{"/a", "/b\nc"}}, Rules{{"/a", QStringLiteral("/b") + QChar(0x202e)}}, Rules{{QStringLiteral("/a") + QChar(0x1b), "/b"}},
                                 Rules{{"/a", ""}}, Rules{{"", "/b"}}, Rules{{"a", "/b"}}, Rules{{"/a", "~/b"}}, Rules{{"/a", QString(limits::kMaxPath + 1, '/')}},
                                 Rules{{"/a", "/b"}, {"/a/", "/c"}}, Rules{{"C:\\a", "/b"}, {"c:/A", "/c"}}}) {
            QVERIFY(!rulesProblem(bad).isEmpty());
            const FolderReplacement r = replaceFolders(v, bad);
            QVERIFY(!r.problem.isEmpty() && r.changes.isEmpty());
            QVERIFY(r.view == v);
        }
    }

    void whatRunsIsNamedAndNotChanged()
    {
        SavedView v = viewOf({"/home/anna/a", ""});
        v.windows[0].sessions[1].uid = "ssh";
        v.windows[0].sessions[1].kind = SessionKind::Ssh;
        v.windows[0].sessions[1].identity = "/home/anna/.ssh/id";
        v.windows[0].sessions[1].workingDir = "/home/anna/dort";       // ein Ordner auf dem anderen Rechner
        SessionEntry &s = v.windows[0].sessions[0];
        s.program = "/home/anna/bin/sh --login";
        s.agentCommand = "claude --add-dir='/home/anna/b'";
        hierarchy::Project p;
        p.id = "P";
        p.dirs = {{"/home/anna/p", hierarchy::DirKind::GitRoot}, {"/srv/p", hierarchy::DirKind::Worktree}};
        v.structure.emplace();
        QVERIFY(v.structure->upsertProject(p));
        const FolderReplacement r = replaceFolders(v, {{"/home/anna", "/Users/ben"}});
        QCOMPARE(r.problem, QString());
        QCOMPARE(r.changes, (QList<FolderReplacement::Change>{{"s0", {}, "/home/anna/a", "/Users/ben/a"}, {{}, "P", "/home/anna/p", "/Users/ben/p"}}));
        QCOMPARE(r.untouched, (QList<FolderReplacement::Untouched>{{"s0", {}, "program", s.program}, {"s0", {}, "agentCommand", s.agentCommand},
                                                                  {"ssh", {}, "workingDir", "/home/anna/dort"}, {"ssh", {}, "identity", "/home/anna/.ssh/id"}}));
        SavedView expected = v;
        expected.windows[0].sessions[0].workingDir = "/Users/ben/a";
        p.dirs[0].path = "/Users/ben/p";
        QVERIFY(expected.structure->upsertProject(p));
        QVERIFY(r.view == expected);
    }

    void mentions_data()
    {
        QTest::addColumn<QString>("line");
        QTest::addColumn<QString>("folder");
        QTest::addColumn<bool>("named");
        QTest::newRow("argument") << "claude --add-dir /home/anna/x" << "/home/anna" << true;
        QTest::newRow("glued") << "cc -I/home/anna/x" << "/home/anna" << true;
        QTest::newRow("end") << "ls /home/anna" << "/home/anna" << true;
        QTest::newRow("escaped") << "/home/anna/a\\ b/run" << "/home/anna/a b" << true;
        QTest::newRow("other user") << "ls /home/annabell" << "/home/anna" << false;
        QTest::newRow("elsewhere") << "ls /mnt/home/anna" << "/home/anna" << false;
        QTest::newRow("windows") << "\"c:\\users\\anna\\t.exe\" -x" << "C:\\Users\\Anna" << true;
        QTest::newRow("file url") << "open file:///home/anna/x" << "/home/anna" << true;
        QTest::newRow("file url, host") << "open \"FILE://localhost/home/anna/x\"" << "/home/anna" << true;
        QTest::newRow("file url, encoded") << "open file:///home/anna/a%20b/%C3%BC" << "/home/anna/a b" << true;
        QTest::newRow("file url, windows") << "start file:///C:/Users/Anna/x" << "C:\\Users\\Anna" << true;
        QTest::newRow("file url, other user") << "open file:///home/annabell" << "/home/anna" << false;
        QTest::newRow("file url, elsewhere") << "open file:///mnt/home/anna" << "/home/anna" << false;
        QTest::newRow("web") << "open https://x.example/home/anna" << "/home/anna" << false;
        QTest::newRow("name only") << "claude" << "/home/anna" << false;
    }
    void mentions()
    {
        QFETCH(QString, line);
        QFETCH(QString, folder);
        SavedView v = viewOf({""});
        v.windows[0].sessions[0].agentCommand = line;
        const FolderReplacement r = replaceFolders(v, {{folder, "/neu"}});
        QTEST(!r.untouched.isEmpty(), "named");
        QVERIFY(r.view == v);
    }

    void missing()
    {
        const QSet<QString> disk{"/", "/home", "/home/ben", "/home/ben/da", "/srv"};
        QStringList asked;
        FolderQuestions ask;
        ask.host = PathSystem::Posix;
        ask.topMissing = [&](const QString &p) {
            asked << p;
            for (qsizetype end = p.indexOf('/', 1);; end = p.indexOf('/', end + 1)) {
                if (!disk.contains(end < 0 ? p : p.first(end))) return end < 0 ? p : p.first(end);
                if (end < 0) return QString();
            }
        };
        SavedView v = viewOf({"/home/anna/arbeit/a", "/home/ben/da", "/home/anna/arbeit/b/c", "//server/teil", "/srv/weg", "/home/anna/arbeit/a/", "", "\\\\server\\x"});
        SessionEntry ssh;
        ssh.kind = SessionKind::Ssh;
        ssh.workingDir = "/fern";
        v.windows[0].sessions << ssh;
        hierarchy::Project p;
        p.id = "P";
        p.dirs = {{"/home/anna/privat", hierarchy::DirKind::GitRoot}, {"C:\\Projekte\\a", hierarchy::DirKind::Worktree}, {"c:\\projekte\\b", hierarchy::DirKind::Worktree}};
        v.structure.emplace();
        QVERIFY(v.structure->upsertProject(p));
        const MissingFolders m = missingFolders(v, ask);
        QCOMPARE(m.groups, (QList<MissingFolders::Group>{{"/home/anna", {"/home/anna/arbeit/a", "/home/anna/arbeit/b/c", "/home/anna/privat"}},
                                                        {"/srv/weg", {"/srv/weg"}},
                                                        {"C:\\Projekte", {"C:\\Projekte\\a", "c:\\projekte\\b"}}}));
        QCOMPARE(m.notAsked, (QStringList{"//server/teil", "\\\\server\\x"}));
        for (const QString &a : std::as_const(asked)) QVERIFY2(a.startsWith('/') && !a.startsWith("//"), qPrintable(a));
        QCOMPARE(QSet<QString>(asked.cbegin(), asked.cend()).size(), asked.size());        // keiner zweimal

        // Der Vorschlag passt als Regel auf jeden seiner Ordner.
        for (const auto &g : m.groups)
            for (const QString &f : g.folders) QVERIFY(replacedFolder(f, {{g.beginning, "/neu"}}).value_or(f) != f);

        asked.clear();
        ask.host = PathSystem::Windows;
        QCOMPARE(missingFolders(viewOf({"/home/anna"}), ask).groups.size(), 1);
        QVERIFY(asked.isEmpty());      // vom anderen System: fehlt, ohne zu fragen

        ask.host = PathSystem::Posix;
        ask.outside = true;
        QCOMPARE(missingFolders(viewOf({"/net/server/teil"}), ask).notAsked, QStringList{"/net/server/teil"});
        QVERIFY(asked.isEmpty());
        int left = 2;
        ask.giveUp = [&left] { return left-- == 0; };
        QCOMPARE(missingFolders(viewOf({"/a", "/b", "/c"}), ask).groups.size(), 2);
    }

    // Von außen ist auch `/net/…` ein anderer Rechner: Dort hängt autofs ihn ein, sobald jemand fragt.
    void autofsIsAnotherComputer()
    {
        for (const char *path : {"/net/server", "/net/server/teil", "//./net/server", "/net//server/", "/./net/server", "/x/../net/server", "/net/server/../../home", "/NET/server", "/System/Volumes/Data/net/server", "/System//Volumes/Data/net/server",
                                 "/./System/Volumes/Data/net/server", "/x/../system/volumes/data/net/server", "/System/Volumes/Data/net/server/../.."})
            QVERIFY2(reachesOut(path, true), path);
        for (const char *path : {"/net", "/net/", "/network/a", "/home/net/a", "/net/../home/a", "/System/Volumes/Data/home/a", "/System/Volumes/Data/net", "net/server", "C:\\net\\server", "/"})
            QVERIFY2(!reachesOut(path, true), path);
        QVERIFY(!reachesOut("/net/server", false));       // eine eigene Sicht
        QVERIFY(reachesOut("//server/teil", false));
    }

    // Aufwand je Regel und Zeile, nicht je Regel mal Länge mal Treffer.
    void manyDeepRules()
    {
        const QString steps = QStringLiteral("/a").repeated(2000);
        QList<FolderRule> rules;
        SavedView v = viewOf(QStringList(256, QStringLiteral("/a")));
        for (int i = 0; i < 100; ++i) rules << FolderRule{QStringLiteral("/q%1").arg(i, 3, 10, QLatin1Char('0')) + steps, QStringLiteral("/neu")};
        rules << FolderRule{QStringLiteral("/a"), QStringLiteral("/b")};
        for (int i = 0; i < 256; ++i) {
            v.windows[0].sessions[i].workingDir = QStringLiteral("/q%1").arg(i, 3, 10, QLatin1Char('0')) + steps;
            v.windows[0].sessions[i].agentCommand = u'x' + QStringLiteral("/a").repeated(4000);
        }
        QElapsedTimer t;
        t.start();
        const FolderReplacement r = replaceFolders(v, rules);
        qInfo("%lld ms", t.elapsed());
        QVERIFY2(t.elapsed() < 5000, qPrintable(QString::number(t.elapsed())));
        QCOMPARE(r.changes.size(), 100);
        QCOMPARE(r.view.windows[0].sessions[99].workingDir, QStringLiteral("/neu"));
        QVERIFY(r.untouched.isEmpty());
    }

    /// Die Regeln werden einmal zerlegt, nicht je Pfad. Verglichen mit dem Weg, der es je Pfad tut, nicht mit der Uhr.
    void aReplacerReadsTheRulesOnce()
    {
        const QString steps = QStringLiteral("/a").repeated(2000);
        QList<FolderRule> rules;
        for (int i = 0; i < 100; ++i) rules << FolderRule{QStringLiteral("/q%1").arg(i, 3, 10, QLatin1Char('0')) + steps, QStringLiteral("/neu")};
        const QString path = QStringLiteral("/anders/a");
        constexpr int kPaths = 20;
        QElapsedTimer t;
        t.start();
        for (int i = 0; i < kPaths; ++i) QCOMPARE(replacedFolder(path, rules), std::optional<QString>(path));
        const qint64 each = t.nsecsElapsed();
        t.restart();
        const auto replaced = folderReplacer(rules);
        for (int i = 0; i < kPaths; ++i) QCOMPARE(replaced(path), std::optional<QString>(path));
        const qint64 once = t.nsecsElapsed();
        qInfo("je Pfad %.1f ms, einmal %.1f ms", double(each) / 1e6, double(once) / 1e6);
        QVERIFY(once < each / 4);
    }

    void netPathsAreReplacedWithoutAsking()
    {
        const FolderReplacement r = replaceFolders(viewOf({"//server/teil/a"}), {{"//server/teil", "/mnt"}});
        QCOMPARE(r.view.windows[0].sessions[0].workingDir, QStringLiteral("/mnt/a"));
        QVERIFY(!mayAskFor("//server/teil") && !mayAskFor("\\\\server\\teil"));
        QVERIFY(!mayAskFor("/home/anna", PathSystem::Windows) && !mayAskFor("C:\\a", PathSystem::Posix) && !mayAskFor("a", PathSystem::Posix));
        QVERIFY(mayAskFor("/home/anna", PathSystem::Posix) && mayAskFor("C:\\a", PathSystem::Windows));
    }
};

}  // namespace qtmux

QTEST_GUILESS_MAIN(qtmux::TestSavedViewPaths)
#include "tst_savedviewpaths.moc"
