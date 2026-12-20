#include "GitWorktrees.h"

#include "LinkDetector.h"
#include "SafeFileRead.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>

#include <algorithm>

namespace qtmux::gitrepo {
namespace {

/// Ergebnis einer Zeiger-Lesung: entweder ein aufgelöster Pfad oder ein Grund.
struct Pointer {
    QString path;
    QString error;
};

QString tr(const char *text)
{
    return QCoreApplication::translate("GitWorktrees", text);
}

/// Erste Zeile einer kleinen Datei, über `safefile::read` (Gerät, FIFO, übergroß → Fehler).
/// Leerraum und CR (Windows) am Rand fallen weg.
bool readFirstLine(const QString &path, qint64 limit, QString *line, QString *error)
{
    const safefile::Result r = safefile::read(path, limit);
    if (!r.ok) {
        *error = r.error;
        return false;
    }
    const int nl = r.data.indexOf('\n');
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
        return {QString(), tr("Der Zeiger ist leer.")};
    if (LinkDetector::isNetworkPath(target))
        return {QString(), tr("Der Zeiger führt auf einen Netzpfad und wird nicht verfolgt.")};
    const QString resolved = QDir::cleanPath(QDir(base).absoluteFilePath(target));
    if (LinkDetector::isNetworkPath(resolved))
        return {QString(), tr("Der Zeiger führt auf einen Netzpfad und wird nicht verfolgt.")};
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
            return {QString(), tr("Die Datei „%1“ ist kein Git-Zeiger.").arg(file)};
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

/// Wert von `core.<key>` aus der `config` des gemeinsamen Git-Verzeichnisses. Ein kleiner
/// Leser für genau diesen Zweck: Abschnitt `[core]`, Zeilen `key = wert`, Anführungszeichen
/// fallen weg. Unlesbar oder nicht vorhanden → leer.
QString coreConfigValue(const QString &commonDir, const QString &key)
{
    const safefile::Result r =
        safefile::read(commonDir + QStringLiteral("/config"), limits::kConfigFile);
    if (!r.ok)
        return QString();
    bool inCore = false;
    QString value;
    const QList<QByteArray> lines = r.data.split('\n');
    for (const QByteArray &raw : lines) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (line.startsWith(u'[')) {
            inCore = line.compare(QLatin1String("[core]"), Qt::CaseInsensitive) == 0;
            continue;
        }
        if (!inCore || line.startsWith(u'#') || line.startsWith(u';'))
            continue;
        const int eq = line.indexOf(u'=');
        if (eq < 0)
            continue;
        if (line.left(eq).trimmed().compare(key, Qt::CaseInsensitive) != 0)
            continue;
        value = line.mid(eq + 1).trimmed();
        if (value.size() >= 2 && value.startsWith(u'"') && value.endsWith(u'"'))
            value = value.mid(1, value.size() - 2);
        // Der letzte Eintrag gewinnt, wie bei git.
    }
    return value;
}

/// Hauptwurzel zu einem gemeinsamen Git-Verzeichnis, wenn man sie nicht aus dem eigenen
/// Arbeitsbaum kennt (also von einem Worktree aus):
/// 1. `core.worktree` in der `config` (so legt git es bei Submodulen an),
/// 2. heißt das Verzeichnis `.git`, ist es der Ordner darüber (der Normalfall),
/// 3. `core.bare = true` oder ein Verzeichnis, das nicht `.git` heißt und wie ein Git-Verzeichnis
///    aussieht: bare-Repository, die Hauptwurzel ist das Verzeichnis selbst.
QString mainRootOfCommonDir(const QString &commonDir, bool *bare)
{
    *bare = false;
    const QString wt = coreConfigValue(commonDir, QStringLiteral("worktree"));
    if (!wt.isEmpty()) {
        const Pointer p = resolvePointer(wt, commonDir);
        if (!p.path.isEmpty())
            return normalizePath(p.path);
    }
    if (QFileInfo(commonDir).fileName() == QLatin1String(".git"))
        return normalizePath(QFileInfo(commonDir).absolutePath());
    *bare = true;
    return normalizePath(commonDir);
}

/// Liegt ein Git-Verzeichnis unter `…/.git/modules/`? So legt git Submodule ab.
bool isModuleGitDir(const QString &gitDir)
{
    return gitDir.contains(QLatin1String("/.git/modules/"));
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
        if (p.path.isEmpty() || !QFileInfo(p.path).isDir()) {
            loc.error = p.error.isEmpty()
                ? tr("Das gemeinsame Git-Verzeichnis von „%1“ gibt es nicht.").arg(loc.gitDir)
                : p.error;
            return;
        }
        loc.commonDir = normalizePath(p.path);
        loc.kind = TreeKind::Linked;
        loc.submodule = isModuleGitDir(loc.commonDir);
        bool bare = false;
        loc.mainRoot = mainRootOfCommonDir(loc.commonDir, &bare);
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

}  // namespace

QString normalizePath(const QString &path)
{
    if (path.isEmpty())
        return QString();
    const QFileInfo fi(path);
    const QString canonical = fi.canonicalFilePath();   // leer, wenn es den Pfad nicht gibt
    return canonical.isEmpty() ? QDir::cleanPath(fi.absoluteFilePath()) : canonical;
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
        const QString dotGit = cur + (cur.endsWith(u'/') ? QString() : QStringLiteral("/"))
                               + QStringLiteral(".git");
        const QFileInfo fi(dotGit);
        if (fi.isDir()) {
            // Ein `.git`-Verzeichnis ohne die drei Marken ist kaputt, kein Grund weiterzusuchen.
            if (!looksLikeGitDir(dotGit)) {
                loc.error = tr("„%1“ ist kein vollständiges Git-Verzeichnis.").arg(dotGit);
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
            if (!QFileInfo(p.path).isDir()) {
                loc.error = tr("Das Git-Verzeichnis „%1“ gibt es nicht.").arg(p.path);
                return loc;
            }
            fillFromGitDir(loc, p.path, cur);
            return loc;
        }
        if (fi.exists() || fi.isSymLink()) {
            // Ein `.git`, das weder Datei noch Verzeichnis ist (Gerät, FIFO, toter Symlink):
            // nicht lesen, nicht weitersuchen.
            loc.error = tr("„%1“ ist weder Datei noch Verzeichnis.").arg(dotGit);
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
            break;
        cur = up;
    }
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
    QDirIterator it(wtDir, QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden);
    int seen = 0;
    while (it.hasNext()) {
        const QString entry = it.next();
        if (++seen > limits::kMaxWorkTrees) {
            out.truncated = true;
            break;
        }
        // Inhalt: Pfad der `.git`-Datei im Worktree, absolut oder (worktree.useRelativePaths)
        // relativ zum Eintrag.
        const Pointer p = readPointer(entry + QStringLiteral("/gitdir"), QString());
        if (p.path.isEmpty())
            continue;
        const QFileInfo gfi(p.path);
        const QString wt = gfi.fileName() == QLatin1String(".git") ? gfi.absolutePath() : p.path;
        const QString norm = normalizePath(wt);
        if (norm == loc.mainRoot)
            continue;   // nie die Hauptwurzel doppelt
        linked.append({norm, TreeKind::Linked, QFileInfo(norm).isDir()});
    }
    std::sort(linked.begin(), linked.end(),
              [](const WorkTree &a, const WorkTree &b) { return a.path < b.path; });
    out.trees += linked;
    return out;
}

}  // namespace qtmux::gitrepo
