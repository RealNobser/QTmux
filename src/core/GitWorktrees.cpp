#include "GitWorktrees.h"

#include "LinkDetector.h"
#include "SafeFileRead.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

// Übersetzung: Jeder Text nennt seinen Kontext ausdrücklich (`QCoreApplication::translate("qtmux::gitrepo", …)`).
// Ein `tr()` ohne Klasse ließe lupdate den Kontext aus der umgebenden Stelle ableiten (Namensraum,
// Klasse oder Hilfs-Struct, je Aufruf verschieden), während der Aufruf zur Laufzeit einen
// anderen nannte: Die Übersetzung stand dann im Katalog und griff nie. Wächter:
// `tests/tst_coretranslations.cpp` gegen die gebaute englische Übersetzung.
namespace qtmux::gitrepo {
namespace {

/// Ergebnis einer Zeiger-Lesung: entweder ein aufgelöster Pfad oder ein Grund.
struct Pointer {
    QString path;
    QString error;
};

/// Erste Zeile einer kleinen Datei, über `safefile::read` (Gerät, FIFO, übergroß → Fehler).
/// Leerraum und CR (Windows) am Rand fallen weg.
bool readFirstLine(const QString &path, qint64 limit, QString *line, QString *error)
{
    const safefile::Result r = safefile::read(path, limit);
    if (!r.ok) {
        *error = r.error;
        return false;
    }
    const qsizetype nl = r.data.indexOf('\n');
    *line = QString::fromUtf8(nl < 0 ? r.data : r.data.left(nl)).trimmed();
    return true;
}

/// Löst einen gelesenen Pfad gegen `base` auf (relativ ist erlaubt und bei Submodulen der
/// Normalfall). Netzpfade werden nicht verfolgt — vor und nach `cleanPath` geprüft, weil das
/// unter POSIX aus `//x` ein `/x` macht und ein relativer Pfad mit genug `..` die Wurzel
/// erreicht.
Pointer resolvePointer(const QString &target, const QString &base)
{
    if (target.isEmpty())
        return {QString(), QCoreApplication::translate("qtmux::gitrepo", "Der Zeiger ist leer.")};
    if (LinkDetector::isNetworkPath(target))
        return {QString(), QCoreApplication::translate("qtmux::gitrepo", "Der Zeiger führt auf einen Netzpfad und wird nicht verfolgt.")};
    const QString resolved = QDir::cleanPath(QDir(base).absoluteFilePath(target));
    if (LinkDetector::isNetworkPath(resolved))
        return {QString(), QCoreApplication::translate("qtmux::gitrepo", "Der Zeiger führt auf einen Netzpfad und wird nicht verfolgt.")};
    return {resolved, QString()};
}

/// Liest eine Zeigerdatei mit Inhalt `<vorsatz><pfad>` (Vorsatz leer = die ganze Zeile).
Pointer readPointer(const QString &file, const QString &prefix)
{
    QString line;
    QString error;
    if (!readFirstLine(file, limits::kPointerFile, &line, &error))
        return {QString(), error};
    if (!prefix.isEmpty()) {
        if (!line.startsWith(prefix))
            return {QString(), QCoreApplication::translate("qtmux::gitrepo", "Die Datei „%1“ ist kein Git-Zeiger.").arg(file)};
        line = line.mid(prefix.size()).trimmed();
    }
    return resolvePointer(line, QFileInfo(file).absolutePath());
}

/// Dieselbe Heuristik wie `GitInfo` (und git selbst, `is_git_directory`): alle drei Marken.
bool looksLikeGitDir(const QString &d)
{
    return QFileInfo(d + QStringLiteral("/HEAD")).isFile()
        && QFileInfo(d + QStringLiteral("/objects")).isDir()
        && QFileInfo(d + QStringLiteral("/refs")).isDir();
}

/// Das Git-Verzeichnis eines Worktrees (`<common>/worktrees/<n>`) hat keine eigenen `objects`
/// und `refs`, dafür `HEAD` und `commondir`.
bool looksLikeWorktreeGitDir(const QString &d)
{
    const QFileInfo c(d + QStringLiteral("/commondir"));
    return QFileInfo(d + QStringLiteral("/HEAD")).isFile() && (c.exists() || c.isSymLink());
}

/// Wert von `core.<key>` aus der `config` des gemeinsamen Git-Verzeichnisses. Ein kleiner
/// Leser für genau diesen Zweck: Abschnitt `[core]`, Zeilen `key = wert`, Anführungszeichen
/// fallen weg, der letzte Eintrag gewinnt (wie bei git).
/// Keine `config` → true mit leerem Wert. Eine `config`, die es gibt, die sich aber nicht lesen
/// lässt (Gerät, FIFO, übergroß) → false mit Grund: Dann ist auch die Hauptwurzel unbekannt.
bool coreConfigValue(const QString &commonDir, const QString &key, QString *value, QString *error)
{
    value->clear();
    const QString path = commonDir + QStringLiteral("/config");
    const QFileInfo fi(path);
    if (!fi.exists() && !fi.isSymLink())
        return true;
    const safefile::Result r = safefile::read(path, limits::kConfigFile);
    if (!r.ok) {
        *error = r.error;
        return false;
    }
    bool inCore = false;
    const QList<QByteArray> lines = r.data.split('\n');
    for (const QByteArray &raw : lines) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (line.startsWith(u'[')) {
            inCore = line.compare(QLatin1String("[core]"), Qt::CaseInsensitive) == 0;
            continue;
        }
        if (!inCore || line.startsWith(u'#') || line.startsWith(u';'))
            continue;
        const qsizetype eq = line.indexOf(u'=');
        if (eq < 0)
            continue;
        if (line.left(eq).trimmed().compare(key, Qt::CaseInsensitive) != 0)
            continue;
        QString v = line.mid(eq + 1).trimmed();
        if (v.size() >= 2 && v.startsWith(u'"') && v.endsWith(u'"'))
            v = v.mid(1, v.size() - 2);
        *value = v;
    }
    return true;
}

/// Hauptwurzel zu einem gemeinsamen Git-Verzeichnis, wenn man sie nicht aus dem eigenen
/// Arbeitsbaum kennt (also von einem Worktree aus):
/// 1. `core.worktree` in der `config` (so legt git es bei Submodulen an),
/// 2. heißt das Verzeichnis `.git`, ist es der Ordner darüber (der Normalfall),
/// 3. sonst bare: Die Hauptwurzel ist das Verzeichnis selbst.
/// Leerer Pfad = unbekannt, `error` nennt den Grund.
Pointer mainRootOfCommonDir(const QString &commonDir)
{
    QString wt;
    QString error;
    if (!coreConfigValue(commonDir, QStringLiteral("worktree"), &wt, &error))
        return {QString(), error};
    if (!wt.isEmpty()) {
        const Pointer p = resolvePointer(wt, commonDir);
        if (p.path.isEmpty())
            return p;
        return {normalizePath(p.path), QString()};
    }
    if (QFileInfo(commonDir).fileName() == QLatin1String(".git"))
        return {normalizePath(QFileInfo(commonDir).absolutePath()), QString()};
    return {normalizePath(commonDir), QString()};
}

/// Liegt ein Git-Verzeichnis unter `…/.git/modules/`? So legt git Submodule ab — in einem
/// verlinkten Worktree des Superprojekts unter `…/.git/worktrees/<n>/modules/`.
bool isModuleGitDir(const QString &gitDir)
{
    static const QRegularExpression re(QStringLiteral("/\\.git/(worktrees/[^/]+/)?modules/"));
    return re.match(gitDir).hasMatch();
}

/// Füllt `loc` für ein gefundenes Git-Verzeichnis `gitDir`, das zum Arbeitsbaum `workTree`
/// gehört (`workTree` leer = bare). Hier fällt die Unterscheidung Worktree ↔ Submodul.
void fillFromGitDir(Location &loc, const QString &gitDir, const QString &workTree)
{
    loc.gitDir = normalizePath(gitDir);
    loc.workTreeRoot = workTree.isEmpty() ? QString() : normalizePath(workTree);
    loc.submodule = isModuleGitDir(loc.gitDir);

    const QString commondirFile = gitDir + QStringLiteral("/commondir");
    const QFileInfo cfi(commondirFile);
    if (cfi.exists() || cfi.isSymLink()) {
        // 🔑 Ein `commondir` gibt es nur in einem Worktree-Git-Verzeichnis. Ein Submodul hat
        // keines; es ist sein eigenes gemeinsames Git-Verzeichnis.
        const Pointer p = readPointer(commondirFile, QString());
        if (p.path.isEmpty()) {
            loc.error = p.error;
            return;
        }
        // Ein Zeiger auf irgendeinen Ordner (die Wurzel, das eigene Verzeichnis) ist kein
        // Repository: Das Ziel braucht die drei Marken.
        if (!looksLikeGitDir(p.path)) {
            loc.error = QCoreApplication::translate("qtmux::gitrepo", "Das gemeinsame Git-Verzeichnis „%1“ von „%2“ ist keines.")
                            .arg(p.path, loc.gitDir);
            return;
        }
        loc.commonDir = normalizePath(p.path);
        loc.kind = TreeKind::Linked;
        loc.submodule = loc.submodule || isModuleGitDir(loc.commonDir);
        const Pointer root = mainRootOfCommonDir(loc.commonDir);
        if (root.path.isEmpty()) {
            loc.error = root.error;
            return;
        }
        loc.mainRoot = root.path;
        loc.valid = true;
        return;
    }

    loc.commonDir = loc.gitDir;
    loc.kind = TreeKind::Main;
    if (loc.workTreeRoot.isEmpty()) {
        loc.bare = true;
        loc.mainRoot = loc.gitDir;
    } else {
        // Den eigenen Arbeitsbaum kennen wir sicher: Wir stehen darin. Bei einem Submodul ist
        // das das Submodul-Verzeichnis, nicht das Superprojekt.
        loc.mainRoot = loc.workTreeRoot;
    }
    loc.valid = true;
}

/// `a` + `/` + `b`, ohne doppelten Trenner an einer Wurzel (`/` oder `C:/`).
QString joinPath(const QString &a, const QString &b)
{
    if (b.isEmpty())
        return a;
    return a.endsWith(u'/') ? a + b : a + u'/' + b;
}

}  // namespace

QString normalizePath(const QString &path)
{
    if (path.isEmpty())
        return QString();
    const QString abs = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    const QString canonical = QFileInfo(abs).canonicalFilePath();
    if (!canonical.isEmpty())
        return canonical;
    // Den Pfad gibt es nicht (ein fortgefallener Worktree): den längsten vorhandenen Elternteil
    // auflösen und den Rest anhängen. So passt `/var/…/gone` unter macOS zu `/private/var/…`.
    QString head = abs;
    QString tail;
    for (int guard = 0; guard < 4096; ++guard) {
        const QFileInfo hi(head);
        const QString parent = hi.absolutePath();
        if (parent == head || QDir(head).isRoot())
            break;
        tail = tail.isEmpty() ? hi.fileName() : hi.fileName() + u'/' + tail;
        head = parent;
        const QString c = QFileInfo(head).canonicalFilePath();
        if (!c.isEmpty())
            return joinPath(c, tail);
    }
    return abs;
}

Location locate(const QString &dir)
{
    Location loc;
    if (dir.isEmpty() || LinkDetector::isNetworkPath(dir))
        return loc;

    // 🔑 Symlinks ZUERST auflösen: Zeigt `/link` auf `/repo/sub`, fände die Aufwärtssuche von
    // `/link` aus nie `/repo/.git` (der Ordner über `/link` ist `/`).
    QString cur = normalizePath(dir);
    if (!QFileInfo(cur).isDir())
        return loc;

    for (int depth = 0; depth < limits::kMaxDepth; ++depth) {
        const QString dotGit = joinPath(cur, QStringLiteral(".git"));
        const QFileInfo fi(dotGit);
        if (fi.isDir()) {
            // Ein `.git`-Verzeichnis ohne die drei Marken ist kaputt, kein Grund weiterzusuchen.
            if (!looksLikeGitDir(dotGit)) {
                loc.error = QCoreApplication::translate("qtmux::gitrepo", "„%1“ ist kein vollständiges Git-Verzeichnis.").arg(dotGit);
                return loc;
            }
            fillFromGitDir(loc, dotGit, cur);
            return loc;
        }
        if (fi.isFile()) {
            // Worktree oder Submodul: Zeiger `gitdir: <pfad>`. Ein kaputter Zeiger ist ein
            // Fehler, KEIN Weitersuchen nach oben (sonst landete ein Submodul mit kaputter
            // `.git`-Datei still im Superprojekt).
            const Pointer p = readPointer(dotGit, QStringLiteral("gitdir:"));
            if (p.path.isEmpty()) {
                loc.error = p.error;
                return loc;
            }
            // Das Ziel muss ein Git-Verzeichnis sein: das eines Submoduls (drei Marken) oder das
            // eines Worktrees (`HEAD` und `commondir`). Ein beliebiger Ordner ist keins.
            if (!looksLikeGitDir(p.path) && !looksLikeWorktreeGitDir(p.path)) {
                loc.error = QCoreApplication::translate("qtmux::gitrepo", "„%1“ zeigt auf „%2“, und das ist kein Git-Verzeichnis.")
                                .arg(dotGit, p.path);
                return loc;
            }
            fillFromGitDir(loc, p.path, cur);
            return loc;
        }
        if (fi.exists() || fi.isSymLink()) {
            // Ein `.git`, das weder Datei noch Verzeichnis ist (Gerät, FIFO, toter Symlink):
            // nicht lesen, nicht weitersuchen.
            loc.error = QCoreApplication::translate("qtmux::gitrepo", "„%1“ ist weder Datei noch Verzeichnis.").arg(dotGit);
            return loc;
        }
        if (looksLikeGitDir(cur)) {
            if (QFileInfo(cur).fileName() == QLatin1String(".git")) {
                // Wir stehen IM `.git`-Verzeichnis eines gewöhnlichen Repositories.
                fillFromGitDir(loc, cur, QFileInfo(cur).absolutePath());
            } else {
                fillFromGitDir(loc, cur, QString());   // bare
            }
            return loc;
        }
        const QString up = QFileInfo(cur).absolutePath();
        if (up == cur || QDir(cur).isRoot())
            return loc;                        // Wurzel erreicht: kein Repository
        cur = up;
    }
    // Tiefer als `kMaxDepth` Ebenen: nicht still „kein Repo“, sondern ein Grund.
    loc.error = QCoreApplication::translate("qtmux::gitrepo", "Die Suche nach dem Git-Verzeichnis wurde nach %1 Ebenen abgebrochen.")
                    .arg(limits::kMaxDepth);
    return loc;
}

WorkTreeList workTrees(const Location &loc)
{
    WorkTreeList out;
    if (!loc.valid || loc.commonDir.isEmpty())
        return out;

    if (!loc.mainRoot.isEmpty())
        out.trees.append({loc.mainRoot, TreeKind::Main, QFileInfo(loc.mainRoot).isDir()});

    const QString wtDir = loc.commonDir + QStringLiteral("/worktrees");
    if (!QFileInfo(wtDir).isDir())
        return out;

    QList<WorkTree> linked;
    QSet<QString> seenPaths{loc.mainRoot};
    // Die Grenze zählt JEDEN Eintrag, auch Dateien: Ein Ordner mit Millionen Dateien soll nicht
    // unbegrenzt durchlaufen werden, nur weil keine davon ein Worktree ist.
    QDirIterator it(wtDir, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    int seen = 0;
    while (it.hasNext()) {
        const QString entry = it.next();
        if (++seen > limits::kMaxWorkTrees) {
            out.truncated = true;
            break;
        }
        if (!it.fileInfo().isDir())
            continue;
        // Inhalt: Pfad der `.git`-Datei im Worktree, absolut oder (worktree.useRelativePaths)
        // relativ zum Eintrag.
        const Pointer p = readPointer(entry + QStringLiteral("/gitdir"), QString());
        if (p.path.isEmpty())
            continue;
        const QFileInfo gfi(p.path);
        const QString wt = gfi.fileName() == QLatin1String(".git") ? gfi.absolutePath() : p.path;
        const QString norm = normalizePath(wt);
        if (seenPaths.contains(norm))
            continue;   // nie die Hauptwurzel doppelt, nie zwei Einträge mit demselben Ziel
        seenPaths.insert(norm);
        linked.append({norm, TreeKind::Linked, QFileInfo(norm).isDir()});
    }
    std::sort(linked.begin(), linked.end(),
              [](const WorkTree &a, const WorkTree &b) { return a.path < b.path; });
    out.trees += linked;
    return out;
}

}  // namespace qtmux::gitrepo
