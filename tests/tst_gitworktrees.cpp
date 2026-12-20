#include <QtTest>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>

#ifdef Q_OS_UNIX
#include <sys/stat.h>
#include <sys/types.h>
#endif

#include "GitWorktrees.h"

using namespace qtmux::gitrepo;

/// Tests für Git-Wurzel, Hauptwurzel und Worktrees (QTMUX-167).
///
/// Die Strukturen entstehen von Hand in echten temporären Verzeichnissen, wie in
/// `tst_gitinfo`. Dass sie der Wirklichkeit entsprechen, belegt `realGitMatchesHandBuilt`
/// gegen echtes `git` (übersprungen, wenn es fehlt).
class TestGitWorktrees : public QObject {
    Q_OBJECT

private:
    static void writeFile(const QString &path, const QByteArray &content) {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile f(path);
        QVERIFY2(f.open(QIODevice::WriteOnly), qPrintable(path));
        QCOMPARE(f.write(content), qint64(content.size()));
    }

    /// Ein Git-Verzeichnis mit den drei Marken (HEAD, objects/, refs/).
    static void makeGitDir(const QString &gitDir) {
        writeFile(gitDir + "/HEAD", "ref: refs/heads/main\n");
        QVERIFY(QDir().mkpath(gitDir + "/objects"));
        QVERIFY(QDir().mkpath(gitDir + "/refs/heads"));
    }

    /// Repo mit `.git`-Verzeichnis; Rückgabe: Wurzel.
    static QString makeRepo(const QString &root) {
        QDir().mkpath(root);
        makeGitDir(root + "/.git");
        return root;
    }

    /// Verlinkter Worktree `wt` des Repos `main` mit Eintragsnamen `name`, beide Zeiger absolut.
    static void addWorktree(const QString &main, const QString &wt, const QString &name) {
        const QString entry = main + "/.git/worktrees/" + name;
        writeFile(entry + "/HEAD", "ref: refs/heads/" + name.toUtf8() + "\n");
        writeFile(entry + "/commondir", "../..\n");
        writeFile(entry + "/gitdir", (wt + "/.git\n").toUtf8());
        writeFile(wt + "/.git", ("gitdir: " + entry + "\n").toUtf8());
    }

    static QString canon(const QString &p) { return QFileInfo(p).canonicalFilePath(); }

private slots:
    // --- Normalfälle ------------------------------------------------------

    void plainRepo() {
        QTemporaryDir tmp;
        const QString root = makeRepo(tmp.filePath("repo"));
        const Location l = locate(root);
        QVERIFY(l.valid);
        QVERIFY(l.error.isEmpty());
        QVERIFY(!l.bare);
        QVERIFY(!l.submodule);
        QCOMPARE(l.kind, TreeKind::Main);
        QCOMPARE(l.workTreeRoot, canon(root));
        QCOMPARE(l.mainRoot, canon(root));
        QCOMPARE(l.commonDir, canon(root + "/.git"));
        const WorkTreeList w = workTrees(l);
        QCOMPARE(w.trees.size(), 1);
        QCOMPARE(w.trees.first(), (WorkTree{canon(root), TreeKind::Main, true}));
        QVERIFY(!w.truncated);
    }

    void deepDirectory() {
        QTemporaryDir tmp;
        const QString root = makeRepo(tmp.filePath("repo"));
        QVERIFY(QDir().mkpath(root + "/a/b/c"));
        const Location l = locate(root + "/a/b/c");
        QVERIFY(l.valid);
        QCOMPARE(l.workTreeRoot, canon(root));
        QCOMPARE(l.mainRoot, canon(root));
    }

    void worktreeFindsMainRootAndSiblings() {
        QTemporaryDir tmp;
        const QString main = makeRepo(tmp.filePath("main"));
        const QString wt1 = tmp.filePath("wt1");
        const QString wt2 = tmp.filePath("wt2");
        addWorktree(main, wt1, "wt1");
        addWorktree(main, wt2, "wt2");
        QVERIFY(QDir().mkpath(wt1 + "/src/deep"));

        const Location l = locate(wt1 + "/src/deep");
        QVERIFY2(l.valid, qPrintable(l.error));
        QCOMPARE(l.kind, TreeKind::Linked);
        QCOMPARE(l.workTreeRoot, canon(wt1));
        QCOMPARE(l.mainRoot, canon(main));
        QCOMPARE(l.commonDir, canon(main + "/.git"));
        QCOMPARE(l.gitDir, canon(main + "/.git/worktrees/wt1"));
        QVERIFY(!l.submodule);

        const WorkTreeList w = workTrees(l);
        QCOMPARE(w.trees.size(), 3);
        QCOMPARE(w.trees[0], (WorkTree{canon(main), TreeKind::Main, true}));
        QCOMPARE(w.trees[1], (WorkTree{canon(wt1), TreeKind::Linked, true}));
        QCOMPARE(w.trees[2], (WorkTree{canon(wt2), TreeKind::Linked, true}));

        // Von der Hauptwurzel aus dieselbe Liste.
        QCOMPARE(workTrees(locate(main)).trees, w.trees);
    }

    void submoduleIsItsOwnRepository() {
        // 🔑 Die `.git`-Datei eines Submoduls sieht aus wie die eines Worktrees. Unterschied:
        // Das Ziel `…/.git/modules/sub` hat kein `commondir`. Die Suche darf nicht zum
        // Superprojekt hochsteigen, und dessen Worktrees gehören nicht zum Submodul.
        QTemporaryDir tmp;
        const QString super = makeRepo(tmp.filePath("super"));
        addWorktree(super, tmp.filePath("super-wt"), "super-wt");
        makeGitDir(super + "/.git/modules/sub");
        writeFile(super + "/sub/.git", "gitdir: ../.git/modules/sub\n");
        QVERIFY(QDir().mkpath(super + "/sub/inner"));

        const Location l = locate(super + "/sub/inner");
        QVERIFY2(l.valid, qPrintable(l.error));
        QVERIFY(l.submodule);
        QCOMPARE(l.kind, TreeKind::Main);
        QCOMPARE(l.workTreeRoot, canon(super + "/sub"));
        QCOMPARE(l.mainRoot, canon(super + "/sub"));
        QCOMPARE(l.commonDir, canon(super + "/.git/modules/sub"));

        const WorkTreeList w = workTrees(l);
        QCOMPARE(w.trees.size(), 1);
        QCOMPARE(w.trees.first().path, canon(super + "/sub"));

        // Gegenrichtung: Das Superprojekt bleibt, was es ist.
        QCOMPARE(locate(super).mainRoot, canon(super));
        QCOMPARE(workTrees(locate(super)).trees.size(), 2);
    }

    void bareRepository() {
        QTemporaryDir tmp;
        const QString bare = tmp.filePath("proj.git");
        makeGitDir(bare);
        const Location l = locate(bare);
        QVERIFY(l.valid);
        QVERIFY(l.bare);
        QVERIFY(l.workTreeRoot.isEmpty());
        QCOMPARE(l.mainRoot, canon(bare));

        // Ein Worktree eines bare-Repositories: Hauptwurzel ist das bare-Verzeichnis.
        const QString wt = tmp.filePath("feature");
        const QString entry = bare + "/worktrees/feature";
        writeFile(entry + "/HEAD", "ref: refs/heads/feature\n");
        writeFile(entry + "/commondir", "../..\n");
        writeFile(entry + "/gitdir", (wt + "/.git\n").toUtf8());
        writeFile(wt + "/.git", ("gitdir: " + entry + "\n").toUtf8());
        const Location lw = locate(wt);
        QVERIFY2(lw.valid, qPrintable(lw.error));
        QCOMPARE(lw.kind, TreeKind::Linked);
        QCOMPARE(lw.mainRoot, canon(bare));
        QCOMPARE(workTrees(lw).trees.size(), 2);
    }

    void insideDotGitDirectory() {
        QTemporaryDir tmp;
        const QString root = makeRepo(tmp.filePath("repo"));
        const Location l = locate(root + "/.git/refs");
        QVERIFY(l.valid);
        QVERIFY(!l.bare);
        QCOMPARE(l.mainRoot, canon(root));
    }

    void noRepository() {
        QTemporaryDir tmp;
        QVERIFY(QDir().mkpath(tmp.filePath("plain/sub")));
        const Location l = locate(tmp.filePath("plain/sub"));
        QVERIFY(!l.valid);
        QVERIFY(l.error.isEmpty());              // „kein Repo“ ist kein Fehler
        QVERIFY(!locate(tmp.filePath("gibt-es-nicht")).valid);
        QVERIFY(!locate(QString()).valid);
        QVERIFY(workTrees(l).trees.isEmpty());
    }

    void brokenOrEmptyGitFileStopsTheSearch() {
        // Ein kaputter Zeiger ist ein Fehler, kein Weitersuchen: Sonst landete ein Submodul mit
        // kaputter `.git`-Datei still im Superprojekt.
        QTemporaryDir tmp;
        const QString super = makeRepo(tmp.filePath("super"));
        writeFile(super + "/garbage/.git", "das ist kein zeiger\n");
        writeFile(super + "/empty/.git", "");
        writeFile(super + "/nowhere/.git", "gitdir: ../.git/modules/fehlt\n");
        writeFile(super + "/blank/.git", "gitdir:   \n");
        for (const char *sub : {"garbage", "empty", "nowhere", "blank"}) {
            const Location l = locate(super + "/" + sub);
            QVERIFY2(!l.valid, sub);
            QVERIFY2(!l.error.isEmpty(), sub);
            QVERIFY2(l.mainRoot.isEmpty(), sub);
        }
    }

    void relativeGitdirPointers() {
        QTemporaryDir tmp;
        const QString main = makeRepo(tmp.filePath("main"));
        const QString wt = tmp.filePath("wt1");
        const QString entry = main + "/.git/worktrees/wt1";
        writeFile(entry + "/HEAD", "ref: refs/heads/wt1\n");
        writeFile(entry + "/commondir", "../..\n");
        // worktree.useRelativePaths: beide Richtungen relativ.
        writeFile(entry + "/gitdir", "../../../../wt1/.git\n");
        writeFile(wt + "/.git", "gitdir: ../main/.git/worktrees/wt1\r\n");   // mit CRLF
        const Location l = locate(wt);
        QVERIFY2(l.valid, qPrintable(l.error));
        QCOMPARE(l.mainRoot, canon(main));
        const WorkTreeList w = workTrees(l);
        QCOMPARE(w.trees.size(), 2);
        QCOMPARE(w.trees[1], (WorkTree{canon(wt), TreeKind::Linked, true}));
    }

    void vanishedWorktreeIsListedAsGone() {
        QTemporaryDir tmp;
        const QString main = makeRepo(tmp.filePath("main"));
        const QString gone = tmp.filePath("gone");
        addWorktree(main, gone, "gone");
        QVERIFY(QDir(gone).removeRecursively());
        // Ein Eintrag ohne lesbares `gitdir` wird übersprungen, ohne die Liste zu beenden.
        QVERIFY(QDir().mkpath(main + "/.git/worktrees/kaputt"));

        const WorkTreeList w = workTrees(locate(main));
        QCOMPARE(w.trees.size(), 2);
        // Normalisiert wie die übrigen Pfade: der vorhandene Elternteil aufgelöst.
        QCOMPARE(w.trees[1].path, canon(tmp.path()) + "/gone");
        QCOMPARE(w.trees[1].kind, TreeKind::Linked);
        QVERIFY(!w.trees[1].exists);
    }

    void vanishedWorktreeBehindSymlinkedParent() {
#ifdef Q_OS_WIN
        QSKIP("QFile::link erzeugt auf Windows eine .lnk-Verknuepfung, keinen Symlink");
#else
        // Der Eintrag nennt den Pfad über einen Symlink (wie `/var` → `/private/var` unter macOS).
        QTemporaryDir tmp;
        QVERIFY(QDir().mkpath(tmp.filePath("real")));
        QVERIFY(QFile::link(tmp.filePath("real"), tmp.filePath("link")));
        const QString main = makeRepo(tmp.filePath("main"));
        const QString entry = main + "/.git/worktrees/gone";
        writeFile(entry + "/gitdir", (tmp.filePath("link") + "/gone/.git\n").toUtf8());
        const WorkTreeList w = workTrees(locate(main));
        QCOMPARE(w.trees.size(), 2);
        QCOMPARE(w.trees[1].path, canon(tmp.filePath("real")) + "/gone");
        QCOMPARE(normalizePath(tmp.filePath("link") + "/a/b/"), canon(tmp.filePath("real")) + "/a/b");
#endif
    }

    void trailingSlash() {
        QTemporaryDir tmp;
        const QString root = makeRepo(tmp.filePath("repo"));
        QVERIFY(QDir().mkpath(root + "/sub"));
        QCOMPARE(locate(root + "/").mainRoot, canon(root));
        QCOMPARE(locate(root + "/sub/").workTreeRoot, canon(root));
        QCOMPARE(normalizePath(root + "/sub/"), canon(root + "/sub"));
    }

    void symlinkIntoRepository() {
#ifdef Q_OS_WIN
        QSKIP("QFile::link erzeugt auf Windows eine .lnk-Verknuepfung, keinen Symlink");
#else
        // 🔑 `link` liegt NEBEN dem Repo und zeigt hinein. Ohne Auflösung des Symlinks fände die
        // Aufwärtssuche von `link` aus nie `repo/.git`.
        QTemporaryDir tmp;
        const QString root = makeRepo(tmp.filePath("repo"));
        QVERIFY(QDir().mkpath(root + "/sub"));
        const QString link = tmp.filePath("link");
        QVERIFY(QFile::link(root + "/sub", link));
        const Location l = locate(link);
        QVERIFY(l.valid);
        QCOMPARE(l.mainRoot, canon(root));
        QCOMPARE(normalizePath(link + "/"), canon(root + "/sub"));
#endif
    }

    // --- Nachbesserung: Zeigerziele, core.worktree, Tiefe, Submodul im Worktree ---------

    void pointerToArbitraryDirectoryIsNoRepository() {
        // Befund 3: Ein Zeiger auf irgendeinen Ordner ergibt kein Repository.
        QTemporaryDir tmp;
        QVERIFY(QDir().mkpath(tmp.filePath("plain")));
        const QString home = tmp.filePath("w");
        writeFile(home + "/to-plain/.git", ("gitdir: " + tmp.filePath("plain") + "\n").toUtf8());
        writeFile(home + "/to-self/.git", "gitdir: .\n");
        writeFile(home + "/to-root/.git", "gitdir: /\n");
        for (const char *sub : {"to-plain", "to-self", "to-root"}) {
            const Location l = locate(home + "/" + sub);
            QVERIFY2(!l.valid, sub);
            QVERIFY2(!l.error.isEmpty(), sub);
            QVERIFY2(l.mainRoot.isEmpty(), sub);
        }
        // `commondir` auf einen beliebigen Ordner: ebenso ungültig.
        const QString main = makeRepo(tmp.filePath("main"));
        const QString wt = tmp.filePath("wt");
        addWorktree(main, wt, "wt");
        QVERIFY(locate(wt).valid);                                // Gegenprobe
        writeFile(main + "/.git/worktrees/wt/commondir", (tmp.filePath("plain") + "\n").toUtf8());
        const Location l = locate(wt);
        QVERIFY(!l.valid);
        QVERIFY(!l.error.isEmpty());
    }

    void submoduleWorktreeUsesCoreWorktree() {
        // Befund 4: Ein Worktree eines Submoduls kennt die Hauptwurzel nur über `core.worktree`
        // (das gemeinsame Git-Verzeichnis heißt `…/modules/sub`, nicht `.git`).
        QTemporaryDir tmp;
        const QString super = makeRepo(tmp.filePath("super"));
        const QString mod = super + "/.git/modules/sub";
        makeGitDir(mod);
        writeFile(mod + "/config", "[core]\n\tbare = false\n\tworktree = ../../../sub\n");
        writeFile(super + "/sub/.git", "gitdir: ../.git/modules/sub\n");
        const QString swt = tmp.filePath("sub-wt");
        writeFile(mod + "/worktrees/sw/HEAD", "ref: refs/heads/x\n");
        writeFile(mod + "/worktrees/sw/commondir", "../..\n");
        writeFile(mod + "/worktrees/sw/gitdir", (swt + "/.git\n").toUtf8());
        writeFile(swt + "/.git", ("gitdir: " + mod + "/worktrees/sw\n").toUtf8());

        const Location l = locate(swt);
        QVERIFY2(l.valid, qPrintable(l.error));
        QCOMPARE(l.kind, TreeKind::Linked);
        QVERIFY(l.submodule);
        QCOMPARE(l.mainRoot, canon(super + "/sub"));
        const WorkTreeList w = workTrees(l);
        QCOMPARE(w.trees.size(), 2);
        QCOMPARE(w.trees[0].path, canon(super + "/sub"));
        QCOMPARE(w.trees[1].path, canon(swt));

        // `config` zu groß: nicht gelesen, die Hauptwurzel ist unbekannt (kein stilles bare).
        writeFile(mod + "/config", "[core]\n\tworktree = ../../../sub\n"
                                       + QByteArray(int(limits::kConfigFile), '#'));
        const Location big = locate(swt);
        QVERIFY(!big.valid);
        QVERIFY(!big.error.isEmpty());
#ifdef Q_OS_UNIX
        QFile::remove(mod + "/config");
        QVERIFY(::mkfifo(QFile::encodeName(mod + "/config").constData(), 0600) == 0);
        const Location fifo = locate(swt);
        QVERIFY(!fifo.valid);
        QVERIFY(!fifo.error.isEmpty());
#endif
    }

    void searchDepthLimitGivesAReason() {
        // Befund 9: tiefer als die Grenze → Fehlergrund, nicht still „kein Repo“.
        QTemporaryDir tmp;
        const QString root = makeRepo(tmp.filePath("r"));
        QString deep = root;
        for (int i = 0; i < limits::kMaxDepth; ++i)
            deep += "/d";
        QVERIFY(QDir().mkpath(deep));
        const QString inside = deep.left(deep.size() - 2);       // kMaxDepth - 1 Ebenen tief
        QVERIFY(locate(inside).valid);
        const Location l = locate(deep);                          // kMaxDepth Ebenen tief
        QVERIFY(!l.valid);
        QVERIFY(!l.error.isEmpty());
        // Ohne Repository irgendwo darüber endet die Suche an der Wurzel ohne Fehler.
        QVERIFY(QDir().mkpath(tmp.filePath("flat/a")));
        QVERIFY(locate(tmp.filePath("flat/a")).error.isEmpty());
    }

    void submoduleInsideLinkedWorktree() {
        // Befund 10: In einem verlinkten Worktree liegt das Git-Verzeichnis eines Submoduls unter
        // `<common>/worktrees/<n>/modules/<name>`.
        QTemporaryDir tmp;
        const QString super = makeRepo(tmp.filePath("super"));
        const QString w = tmp.filePath("w");
        addWorktree(super, w, "w");
        const QString mod = super + "/.git/worktrees/w/modules/sub";
        makeGitDir(mod);
        writeFile(w + "/sub/.git", ("gitdir: " + mod + "\n").toUtf8());
        const Location l = locate(w + "/sub");
        QVERIFY2(l.valid, qPrintable(l.error));
        QVERIFY(l.submodule);
        QCOMPARE(l.mainRoot, canon(w + "/sub"));
        QVERIFY(!locate(w).submodule);                            // der Worktree selbst nicht
    }

    void worktreeListCountsFilesAndDropsDuplicates() {
        // Befund 11: Dateien unter `worktrees/` zählen zur Grenze, doppelte Ziele erscheinen einmal.
        QTemporaryDir tmp;
        const QString main = makeRepo(tmp.filePath("main"));
        const QString wt = tmp.filePath("wt");
        addWorktree(main, wt, "a");
        writeFile(main + "/.git/worktrees/b/gitdir", (wt + "/.git\n").toUtf8());   // dasselbe Ziel
        WorkTreeList w = workTrees(locate(main));
        QCOMPARE(w.trees.size(), 2);
        QVERIFY(!w.truncated);
        for (int i = 0; i < limits::kMaxWorkTrees + 4; ++i)
            writeFile(main + QStringLiteral("/.git/worktrees/f%1").arg(i), "x");
        w = workTrees(locate(main));
        QVERIFY(w.truncated);
    }

    void spacesAndUmlauts() {
        QTemporaryDir tmp;
        const QString main = makeRepo(tmp.filePath(QStringLiteral("Mein Projekt ä")));
        const QString wt = tmp.filePath(QStringLiteral("Wörk tree ß"));
        addWorktree(main, wt, QStringLiteral("w"));
        const Location l = locate(wt);
        QVERIFY2(l.valid, qPrintable(l.error));
        QCOMPARE(l.mainRoot, canon(main));
        QVERIFY(l.mainRoot.endsWith(QStringLiteral("Mein Projekt ä")));
        const WorkTreeList w = workTrees(l);
        QCOMPARE(w.trees.size(), 2);
        QCOMPARE(w.trees[1].path, canon(wt));
    }

    // --- Schutzregeln (Eingabe von außen) --------------------------------

    void oversizedPointerFileIsNotRead() {
        QTemporaryDir tmp;
        const QString main = makeRepo(tmp.filePath("main"));
        const QString wt = tmp.filePath("wt");
        addWorktree(main, wt, "wt");
        QVERIFY(locate(wt).valid);               // Gegenprobe: so geht es

        // Gültiger Zeiger, aber über der Grenze: nicht gelesen.
        QByteArray big = "gitdir: " + (main + "/.git/worktrees/wt").toUtf8() + "\n";
        big += QByteArray(int(limits::kPointerFile), '#');
        writeFile(wt + "/.git", big);
        const Location l = locate(wt);
        QVERIFY(!l.valid);
        QVERIFY(!l.error.isEmpty());

        // Dasselbe für `commondir`.
        writeFile(wt + "/.git", ("gitdir: " + main + "/.git/worktrees/wt\n").toUtf8());
        QVERIFY(locate(wt).valid);
        writeFile(main + "/.git/worktrees/wt/commondir",
                  "../..\n" + QByteArray(int(limits::kPointerFile), ' '));
        QVERIFY(!locate(wt).valid);
    }

    void deviceAndFifoAreNotRead() {
#ifndef Q_OS_UNIX
        QSKIP("Geräte und FIFOs nur unter Unix nachstellbar");
#else
        // 🔑 `/dev/zero` und ein FIFO melden `size() == 0`: Eine reine Größenprüfung ließe sie
        // durch, `/dev/zero` fräße Speicher, das FIFO blockierte für immer. Die Antwort muss
        // sofort kommen (die ctest-Zeitgrenze fängt einen Hänger ab).
        QTemporaryDir tmp;
        QElapsedTimer t;
        t.start();

        QVERIFY(QDir().mkpath(tmp.filePath("dev")));
        QVERIFY(QFile::link("/dev/zero", tmp.filePath("dev/.git")));
        const Location ld = locate(tmp.filePath("dev"));
        QVERIFY(!ld.valid);
        QVERIFY(!ld.error.isEmpty());

        QVERIFY(QDir().mkpath(tmp.filePath("fifo")));
        QVERIFY(::mkfifo(QFile::encodeName(tmp.filePath("fifo/.git")).constData(), 0600) == 0);
        const Location lf = locate(tmp.filePath("fifo"));
        QVERIFY(!lf.valid);
        QVERIFY(!lf.error.isEmpty());

        // FIFO als `commondir` und als `gitdir` eines Worktree-Eintrags.
        const QString main = makeRepo(tmp.filePath("main"));
        const QString wt = tmp.filePath("wt");
        addWorktree(main, wt, "wt");
        QFile::remove(main + "/.git/worktrees/wt/gitdir");
        QVERIFY(::mkfifo(QFile::encodeName(main + "/.git/worktrees/wt/gitdir").constData(), 0600) == 0);
        QCOMPARE(workTrees(locate(main)).trees.size(), 1);   // Eintrag übersprungen
        QFile::remove(main + "/.git/worktrees/wt/commondir");
        QVERIFY(::mkfifo(QFile::encodeName(main + "/.git/worktrees/wt/commondir").constData(), 0600) == 0);
        QVERIFY(!locate(wt).valid);

        QVERIFY2(t.elapsed() < 5000, "Lesen hat blockiert");
#endif
    }

    void networkPointerIsNotFollowed() {
        QTemporaryDir tmp;
        writeFile(tmp.filePath("net/.git"), "gitdir: //server/share/repo/.git\n");
        const Location l = locate(tmp.filePath("net"));
        QVERIFY(!l.valid);
        QVERIFY(!l.error.isEmpty());
    }

    void worktreeEntriesAreLimited() {
        QTemporaryDir tmp;
        const QString main = makeRepo(tmp.filePath("main"));
        const int n = limits::kMaxWorkTrees + 8;
        for (int i = 0; i < n; ++i) {
            const QString entry = QStringLiteral("%1/.git/worktrees/w%2").arg(main).arg(i, 4, 10, QChar('0'));
            writeFile(entry + "/gitdir", (tmp.filePath(QStringLiteral("w%1").arg(i)) + "/.git\n").toUtf8());
        }
        const WorkTreeList w = workTrees(locate(main));
        QVERIFY(w.truncated);
        QCOMPARE(w.trees.size(), 1 + limits::kMaxWorkTrees);
    }

    // --- Gegen echtes git ----------------------------------------------------

    void realGitMatchesHandBuilt() {
        const QString git = QStandardPaths::findExecutable("git");
        if (git.isEmpty())
            QSKIP("git nicht gefunden");
        QTemporaryDir tmp;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert("GIT_CONFIG_NOSYSTEM", "1");
        env.insert("GIT_CONFIG_GLOBAL", tmp.filePath("gitconfig"));   // gibt es nicht: leer
        env.insert("HOME", tmp.path());
        const auto run = [&](const QString &cwd, const QStringList &args) {
            QProcess p;
            p.setProcessEnvironment(env);
            p.setWorkingDirectory(cwd);
            p.start(git, QStringList{"-c", "user.name=t", "-c", "user.email=t@example.invalid",
                                     "-c", "init.defaultBranch=main",
                                     "-c", "protocol.file.allow=always"} + args);
            const bool ok = p.waitForFinished(60000) && p.exitStatus() == QProcess::NormalExit
                            && p.exitCode() == 0;
            if (!ok)
                qWarning().noquote() << args.join(' ') << p.readAllStandardError();
            return ok;
        };

        const QString main = tmp.filePath("main");
        const QString subSrc = tmp.filePath("subsrc");
        QVERIFY(QDir().mkpath(main));
        QVERIFY(QDir().mkpath(subSrc));
        QVERIFY(run(subSrc, {"init", "-q"}));
        QVERIFY(run(subSrc, {"commit", "-q", "--allow-empty", "-m", "s"}));
        QVERIFY(run(main, {"init", "-q"}));
        QVERIFY(run(main, {"commit", "-q", "--allow-empty", "-m", "m"}));
        QVERIFY(run(main, {"worktree", "add", "-q", "-b", "b1", tmp.filePath("wt 1")}));
        QVERIFY(run(main, {"submodule", "add", "-q", subSrc, "sub"}));

        // Die Strukturen, die die Handtests nachbauen:
        QVERIFY(QFileInfo(main + "/.git").isDir());
        QVERIFY(QFileInfo(tmp.filePath("wt 1/.git")).isFile());
        // Der Eintragsname ist nicht der Ordnername: git ersetzt das Leerzeichen („wt-1“).
        const QStringList entries =
            QDir(main + "/.git/worktrees").entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        QCOMPARE(entries.size(), 1);
        const QString entry = main + "/.git/worktrees/" + entries.first();
        QVERIFY(QFileInfo(entry + "/commondir").isFile());
        QVERIFY(QFileInfo(entry + "/gitdir").isFile());
        QFile cd(entry + "/commondir");
        QVERIFY(cd.open(QIODevice::ReadOnly));
        QCOMPARE(cd.readAll().trimmed(), QByteArray("../.."));      // wie in addWorktree
        QVERIFY(QFileInfo(main + "/sub/.git").isFile());
        QVERIFY(QFileInfo(main + "/.git/modules/sub").isDir());
        QVERIFY(!QFileInfo(main + "/.git/modules/sub/commondir").exists());

        const Location lm = locate(main);
        QVERIFY(lm.valid);
        QCOMPARE(lm.mainRoot, canon(main));
        const Location lw = locate(tmp.filePath("wt 1"));
        QVERIFY2(lw.valid, qPrintable(lw.error));
        QCOMPARE(lw.kind, TreeKind::Linked);
        QCOMPARE(lw.mainRoot, canon(main));
        const WorkTreeList w = workTrees(lw);
        QCOMPARE(w.trees.size(), 2);
        QCOMPARE(w.trees[1].path, canon(tmp.filePath("wt 1")));
        QVERIFY(w.trees[1].exists);

        const Location ls = locate(main + "/sub");
        QVERIFY2(ls.valid, qPrintable(ls.error));
        QVERIFY(ls.submodule);
        QCOMPARE(ls.mainRoot, canon(main + "/sub"));
        QCOMPARE(workTrees(ls).trees.size(), 1);

        // Worktree des Submoduls: git trägt `core.worktree` ein, darüber findet sich die Wurzel.
        QVERIFY(run(main + "/sub", {"worktree", "add", "-q", "-b", "sb", tmp.filePath("sub wt")}));
        QFile cfg(main + "/.git/modules/sub/config");
        QVERIFY(cfg.open(QIODevice::ReadOnly));
        QVERIFY(cfg.readAll().contains("worktree = "));
        const Location lsw = locate(tmp.filePath("sub wt"));
        QVERIFY2(lsw.valid, qPrintable(lsw.error));
        QCOMPARE(lsw.kind, TreeKind::Linked);
        QVERIFY(lsw.submodule);
        QCOMPARE(lsw.mainRoot, canon(main + "/sub"));
        const WorkTreeList wsub = workTrees(lsw);
        QCOMPARE(wsub.trees.size(), 2);
        QCOMPARE(wsub.trees[1].path, canon(tmp.filePath("sub wt")));
    }
};

QTEST_GUILESS_MAIN(TestGitWorktrees)
#include "tst_gitworktrees.moc"
