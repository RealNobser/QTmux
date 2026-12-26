#include "SavedViewPaths.h"

#include "LinkDetector.h"
#include "PlainText.h"

#include <QCoreApplication>
#include <QHash>
#include <QSet>
#include <QUrl>

// Übersetzung: Kontext ausdrücklich, Grund in Hierarchy.cpp.
namespace qtmux::savedview {
namespace {

constexpr QChar kSlash = u'/';
constexpr QChar kBackslash = u'\\';

bool isSeparator(QChar c) { return c == kSlash || c == kBackslash; }

struct Parts {
    PathSystem system = PathSystem::Unknown;
    QString root;                   ///< `/`, `C:` oder `//` (Netz); leer = relativ
    QStringList names;

    bool absolute() const { return !root.isEmpty(); }
    Qt::CaseSensitivity cs(const Parts &other) const
    {
        return system == PathSystem::Windows || other.system == PathSystem::Windows ? Qt::CaseInsensitive : Qt::CaseSensitive;
    }
    /// Ist dieser Ordner `path` selbst oder einer darüber?
    bool holds(const Parts &path) const
    {
        const Qt::CaseSensitivity c = cs(path);
        if (!absolute() || root.compare(path.root, c) != 0 || names.size() > path.names.size()) return false;
        for (qsizetype i = 0; i < names.size(); ++i)
            if (names.at(i).compare(path.names.at(i), c) != 0) return false;
        return true;
    }
};

Parts partsOf(const QString &path)
{
    Parts p;
    p.system = systemOf(path);
    QString rest = path;
    if (LinkDetector::isNetworkPath(path)) {
        p.root = QStringLiteral("//");
    } else if (p.system == PathSystem::Windows) {
        p.root = path.first(2).toUpper();
        rest = path.mid(2);
    } else if (p.system == PathSystem::Posix) {
        p.root = kSlash;
    } else {
        return p;
    }
    if (p.root != kSlash) rest.replace(kBackslash, kSlash);   // unter Unix gehört `\` zum Namen
    for (const QString &name : rest.split(kSlash, Qt::SkipEmptyParts)) {
        if (name == QLatin1String(".")) continue;
        if (name != QLatin1String("..")) p.names.append(name);
        else if (!p.names.isEmpty()) p.names.removeLast();
    }
    return p;
}

QString joined(const Parts &p)
{
    const QString names = p.names.join(kSlash);
    return p.root.endsWith(kSlash) ? p.root + names : p.root + kSlash + names;
}

/// Regeln, die auf `path` passen, die mit dem längsten Anfang; -1 = keine.
int ruleFor(const Parts &path, const QList<Parts> &from)
{
    int best = -1;
    for (int i = 0; i < from.size(); ++i)
        if (from.at(i).holds(path) && (best < 0 || from.at(i).names.size() > from.at(best).names.size())) best = i;
    return best;
}

/// Steht ein Pfad unter diesem Ordner irgendwo in der Zeile?
bool mentions(const QString &line, const Parts &folder)
{
    QString text = line;
    if (folder.root != kSlash) text.replace(kBackslash, kSlash);
    const Qt::CaseSensitivity cs = folder.system == PathSystem::Windows ? Qt::CaseInsensitive : Qt::CaseSensitive;
    const auto endsToken = [](QChar c) { return c.isSpace() || QStringLiteral("\"'`=:,;()<>|&").contains(c); };
    const auto continuesName = [&](QChar c) {
        return c != kSlash && !endsToken(c);
    };
    QStringList spellings{joined(folder)};
    if (folder.root == kSlash && spellings.first().contains(u' ')) {
        QString escaped = spellings.first();
        spellings << escaped.replace(QStringLiteral(" "), QStringLiteral("\\ "));   // wie in einer Shell geschrieben
    }
    const QString encoded = QString::fromLatin1(QUrl::toPercentEncoding(spellings.first(), "/:"));
    if (!spellings.contains(encoded)) spellings << encoded;                               // wie in `file:///home/anna/a%20b`
    // Steht der Pfad in einer Datei-URL? Vor `C:/` steht dort ein Schrägstrich mehr.
    const auto afterFileUrl = [&](qsizetype at) {
        const QStringView before = QStringView(text).first(at);
        for (const QLatin1String start : {QLatin1String("file://"), QLatin1String("file://localhost"), QLatin1String("file:/")})
            if (before.endsWith(start, Qt::CaseInsensitive)
                || (folder.root != kSlash && before.endsWith(QString(start + kSlash), Qt::CaseInsensitive))) return true;
        return false;
    };
    for (const QString &wanted : std::as_const(spellings)) {
        for (qsizetype at = text.indexOf(wanted, 0, cs); at >= 0; at = text.indexOf(wanted, at + 1, cs)) {
            const qsizetype after = at + wanted.size();
            if (!folder.names.isEmpty() && after < text.size() && continuesName(text.at(after))) continue;
            // Davor beginnt ein Wort, oder es klebt an einem Schalter (`-I/home/anna`).
            qsizetype start = at;
            while (start > 0 && !endsToken(text.at(start - 1))) --start;
            const QStringView before = QStringView(text).mid(start, at - start);
            if (before.isEmpty() || (before.startsWith(u'-') && !before.contains(kSlash)) || afterFileUrl(at)) return true;
        }
    }
    return false;
}

QString cut(const Parts &p, qsizetype names)
{
    Parts shorter = p;
    shorter.names = p.names.first(names);
    QString out = joined(shorter);
    if (p.system == PathSystem::Windows) out.replace(kSlash, kBackslash);
    return out;
}

}  // namespace

PathSystem systemOf(const QString &path)
{
    if (path.size() >= 2 && path.at(1) == u':' && path.at(0).unicode() < 128 && path.at(0).isLetter()
        && (path.size() == 2 || isSeparator(path.at(2))))
        return PathSystem::Windows;
    if (path.startsWith(kBackslash)) return LinkDetector::isNetworkPath(path) ? PathSystem::Windows : PathSystem::Unknown;
    if (LinkDetector::isNetworkPath(path)) return PathSystem::Unknown;
    return path.startsWith(kSlash) ? PathSystem::Posix : PathSystem::Unknown;
}

PathSystem hostSystem()
{
#if defined(Q_OS_WIN)
    return PathSystem::Windows;
#else
    return PathSystem::Posix;
#endif
}

bool mayAskFor(const QString &path, PathSystem host) { return systemOf(path) == host && !LinkDetector::isNetworkPath(path); }

QString pathKey(const QString &path)
{
    const Parts p = partsOf(path);
    if (!p.absolute()) return path;
    return p.system == PathSystem::Windows ? joined(p).toLower() : joined(p);
}

QString rulesProblem(const QList<FolderRule> &rules)
{
    QList<Parts> seen;
    for (const FolderRule &r : rules) {
        for (const QString &path : {r.from, r.to}) {
            if (path.size() > limits::kMaxPath)
                return QCoreApplication::translate("qtmux::savedview", "Der Ordner ist zu lang (%1 Zeichen, erlaubt sind %2).")
                    .arg(path.size()).arg(limits::kMaxPath);
            if (plaintext::hasForbidden(path, false))
                return QCoreApplication::translate("qtmux::savedview", "Der Ordner enthält einen Zeilenumbruch oder ein anderes "
                                                                       "Steuer-, Format- oder Richtungszeichen.");
            if (!partsOf(path).absolute())
                return QCoreApplication::translate("qtmux::savedview", "Geben Sie beide Ordner vollständig an, etwa „%1“.")
                    .arg(hostSystem() == PathSystem::Windows ? QStringLiteral("C:\\Projekte") : QStringLiteral("/home/anna/projekte"));
        }
        const Parts from = partsOf(r.from);
        for (const Parts &other : std::as_const(seen))
            if (other.holds(from) && from.holds(other))
                return QCoreApplication::translate("qtmux::savedview", "Für „%1“ stehen zwei neue Ordner da.").arg(r.from);
        seen.append(from);
    }
    return {};
}

std::optional<QString> replacedFolder(const QString &path, const QList<FolderRule> &rules)
{
    const Parts parts = partsOf(path);
    if (!parts.absolute()) return path;
    QList<Parts> from;
    for (const FolderRule &r : rules) from.append(partsOf(r.from));
    const int rule = ruleFor(parts, from);
    if (rule < 0) return path;

    QString out = rules.at(rule).to;
    const Parts to = partsOf(out);
    // Getrennt wird, wie der neue Ordner geschrieben ist.
    const QChar separator = to.root == kSlash || (out.contains(kSlash) && !out.contains(kBackslash)) ? kSlash : kBackslash;
    while (out.size() > 1 && (out.endsWith(kSlash) || (to.root != kSlash && out.endsWith(kBackslash)))) out.chop(1);
    if (out.size() == 2 && to.root.size() == 2 && to.system == PathSystem::Windows && !LinkDetector::isNetworkPath(rules.at(rule).to))
        out += separator;   // `D:` allein hieße „aktueller Ordner auf D:“
    for (const QString &name : parts.names.mid(from.at(rule).names.size())) {
        if (to.root != kSlash && name.contains(kBackslash)) return std::nullopt;
        if (!isSeparator(out.back())) out += separator;
        out += name;
    }
    if (out.size() > limits::kMaxPath) return std::nullopt;
    return out;
}

FolderReplacement replaceFolders(const SavedView &view, const QList<FolderRule> &rules)
{
    FolderReplacement out;
    out.view = view;
    out.problem = rulesProblem(rules);
    if (!out.problem.isEmpty()) return out;
    QList<Parts> from;
    for (const FolderRule &r : rules) from.append(partsOf(r.from));

    /// Ersetzt an Ort und Stelle und hält fest, was geschah.
    const auto replace = [&](QString *path, const QString &uid, const QString &project, const char *field) {
        const auto now = replacedFolder(*path, rules);
        if (!now) {
            out.untouched.append({uid, project, QLatin1String(field), *path});
        } else if (*now != *path) {
            out.changes.append({uid, project, *path, *now});
            *path = *now;
        }
    };
    for (SavedWindow &w : out.view.windows)
        for (SessionEntry &s : w.sessions) {
            if (s.kind == SessionKind::Shell) replace(&s.workingDir, s.uid, {}, "workingDir");
            else if (ruleFor(partsOf(s.workingDir), from) >= 0) out.untouched.append({s.uid, {}, QStringLiteral("workingDir"), s.workingDir});
            for (const auto &[field, text] : {std::pair{"program", &s.program}, std::pair{"agentCommand", &s.agentCommand}, std::pair{"identity", &s.identity}}) {
                bool hit = ruleFor(partsOf(*text), from) >= 0;
                for (const Parts &f : std::as_const(from)) hit = hit || mentions(*text, f);
                if (hit) out.untouched.append({s.uid, {}, QLatin1String(field), *text});
            }
        }
    if (out.view.structure) {
        const QList<hierarchy::Project> projects = out.view.structure->projects();
        for (hierarchy::Project p : projects) {
            const QList<hierarchy::ProjectDir> before = p.dirs;
            for (hierarchy::ProjectDir &d : p.dirs) replace(&d.path, {}, p.id, "dirs");
            if (p.dirs == before) continue;
            QString why;
            if (!out.view.structure->upsertProject(p, &why)) {
                FolderReplacement failed;
                failed.view = view;
                failed.problem = why;
                return failed;
            }
        }
    }
    return out;
}

MissingFolders missingFolders(const SavedView &view, const std::function<bool(const QString &)> &directoryExists, PathSystem host)
{
    MissingFolders out;
    QStringList all;
    for (const SavedWindow &w : view.windows)
        for (const SessionEntry &s : w.sessions)
            if (s.kind == SessionKind::Shell && !s.workingDir.isEmpty()) all.append(s.workingDir);
    if (view.structure)
        for (const hierarchy::Project &p : view.structure->projects())
            for (const hierarchy::ProjectDir &d : p.dirs) all.append(d.path);

    QHash<QString, bool> known;
    const auto exists = [&](const QString &path) {
        if (!mayAskFor(path, host) || !directoryExists) return false;
        const QString key = pathKey(path);
        if (const auto it = known.constFind(key); it != known.cend()) return *it;
        return *known.insert(key, directoryExists(path));
    };

    struct Open { Parts top; Parts common; MissingFolders::Group group; };
    QList<Open> groups;
    QSet<QString> seen;
    for (const QString &path : std::as_const(all)) {
        const QString key = pathKey(path);
        if (seen.contains(key)) continue;
        seen.insert(key);
        if (LinkDetector::isNetworkPath(path)) {
            out.notAsked.append(path);
            continue;
        }
        if (exists(path)) continue;
        const Parts parts = partsOf(path);
        // Zusammen gehört, was unter demselben obersten fehlenden Ordner liegt: Ab dort ist der Rechner ein anderer.
        Parts top = parts;
        while (top.names.size() > 1 && !exists(cut(top, top.names.size() - 1))) top.names.removeLast();
        Open *mine = nullptr;
        for (Open &g : groups)
            if (parts.absolute() && g.top.holds(top) && top.holds(g.top)) mine = &g;
        if (!mine) {
            groups.append({top, parts, {path, {path}}});
            continue;
        }
        const Qt::CaseSensitivity cs = parts.cs(mine->common);
        qsizetype same = 0;
        while (same < qMin(parts.names.size(), mine->common.names.size()) && parts.names.at(same).compare(mine->common.names.at(same), cs) == 0) ++same;
        mine->common.names = mine->common.names.first(same);
        mine->group.beginning = cut(mine->common, same);
        mine->group.folders.append(path);
    }
    for (const Open &g : std::as_const(groups)) out.groups.append(g.group);
    return out;
}

}  // namespace qtmux::savedview
