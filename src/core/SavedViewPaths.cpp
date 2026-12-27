#include "SavedViewPaths.h"

#include "LinkDetector.h"
#include "PlainText.h"

#include <QCoreApplication>
#include <QHash>
#include <QSet>
#include <QUrl>

#include <algorithm>
#include <array>

// Übersetzung: Kontext ausdrücklich, Grund in Hierarchy.cpp.
namespace qtmux::savedview {
namespace {

constexpr QChar kSlash = u'/';
constexpr QChar kBackslash = u'\\';

bool isSeparator(QChar c) { return c == kSlash || c == kBackslash; }

struct Parts {
    PathSystem system = PathSystem::Unknown;
    QString root;                   ///< `/`, `C:` oder `//` (Netz); leer = relativ
    /// Worauf `names` zeigt. Je Ordner ein eigener Text wäre bei 2000 Ordnern je Pfad der größte Teil der Rechnung.
    QString text;
    QList<QStringView> names;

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
    QString &rest = p.text;
    rest = path;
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
    for (const QStringView name : QStringView(std::as_const(rest)).tokenize(kSlash, Qt::SkipEmptyParts)) {
        if (name == u".") continue;
        if (name != u"..") p.names.append(name);
        else if (!p.names.isEmpty()) p.names.removeLast();
    }
    return p;
}

/// Die ersten `count` Ordner; ohne Angabe alle.
QString joined(const Parts &p, qsizetype count = -1)
{
    QString out = p.root;
    out.reserve(p.root.size() + p.text.size() + 1);
    if (!out.endsWith(kSlash)) out += kSlash;
    for (qsizetype i = 0; i < (count < 0 ? p.names.size() : count); ++i) {
        if (i > 0) out += kSlash;
        out += p.names.at(i);
    }
    return out;
}

/// Ein ersetzter Ordner, wie er in einer Zeile stehen kann. Einmal je Regel gerechnet, nicht je Zeile.
struct Folder {
    Parts parts;
    QStringList spellings;
};
Folder folderOf(const QString &path)
{
    Folder f{partsOf(path), {}};
    f.spellings << joined(f.parts);
    if (f.parts.root == kSlash && f.spellings.first().contains(u' ')) {
        QString escaped = f.spellings.first();
        f.spellings << escaped.replace(QStringLiteral(" "), QStringLiteral("\\ "));   // wie in einer Shell geschrieben
    }
    const QString encoded = QString::fromLatin1(QUrl::toPercentEncoding(f.spellings.first(), "/:"));
    if (!f.spellings.contains(encoded)) f.spellings << encoded;                               // wie in `file:///home/anna/a%20b`
    return f;
}

/// Regeln, die auf `path` passen, die mit dem längsten Anfang; -1 = keine.
int ruleFor(const Parts &path, const QList<Folder> &from)
{
    int best = -1;
    for (int i = 0; i < from.size(); ++i)
        if (from.at(i).parts.holds(path) && (best < 0 || from.at(i).parts.names.size() > from.at(best).parts.names.size())) best = i;
    return best;
}

bool endsToken(QChar c) { return c.isSpace() || QStringView(u"\"'`=:,;()<>|&").contains(c); }

/// Eine Zeile und die Stellen, an denen ein Pfad beginnen kann. Einmal je Zeile gerechnet, nicht je Regel.
class Line {
public:
    /// `anySeparator`: `\` trennt wie `/`, für Ordner von Windows und aus dem Netz.
    Line(const QString &line, bool anySeparator) : m_text(line)
    {
        if (anySeparator) m_text.replace(kBackslash, kSlash);
        qsizetype start = 0;
        bool slash = false;
        for (qsizetype at = 0; at < m_text.size(); ++at) {
            // Hier beginnt ein Wort, oder der Pfad klebt an einem Schalter (`-I/home/anna`).
            if (at == start || (m_text.at(start) == u'-' && !slash) || afterFileUrl(at, anySeparator)) m_starts.append(at);
            if (endsToken(m_text.at(at))) {
                start = at + 1;
                slash = false;
            } else if (m_text.at(at) == kSlash) {
                slash = true;
            }
        }
    }
    /// Steht ein Pfad unter diesem Ordner irgendwo in der Zeile?
    bool mentions(const Folder &folder) const
    {
        const Qt::CaseSensitivity cs = folder.parts.system == PathSystem::Windows ? Qt::CaseInsensitive : Qt::CaseSensitive;
        for (const QString &wanted : folder.spellings)
            for (const qsizetype at : m_starts) {
                if (!QStringView(m_text).sliced(at).startsWith(wanted, cs)) continue;
                const qsizetype after = at + wanted.size();
                if (folder.parts.names.isEmpty() || after >= m_text.size() || m_text.at(after) == kSlash || endsToken(m_text.at(after))) return true;
            }
        return false;
    }

private:
    /// Steht der Pfad in einer Datei-URL? Vor `C:/` steht dort ein Schrägstrich mehr.
    bool afterFileUrl(qsizetype at, bool anySeparator) const
    {
        if (at == 0 || (m_text.at(at - 1) != kSlash && m_text.at(at - 1).toLower() != u't')) return false;
        const QStringView before = QStringView(m_text).first(at);
        for (const QLatin1String start : {QLatin1String("file://"), QLatin1String("file://localhost"), QLatin1String("file:/")})
            if (before.endsWith(start, Qt::CaseInsensitive) || (anySeparator && before.endsWith(kSlash) && before.chopped(1).endsWith(start, Qt::CaseInsensitive)))
                return true;
        return false;
    }

    QString m_text;
    QList<qsizetype> m_starts;
};

QString cut(const Parts &p, qsizetype names)
{
    QString out = joined(p, names);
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

bool reachesOut(const QString &path, bool outside)
{
    if (LinkDetector::isNetworkPath(path)) return true;
    if (!outside || systemOf(path) != PathSystem::Posix || !path.contains(QLatin1String("net"), Qt::CaseInsensitive)) return false;
    // Stufe für Stufe: `/net/rechner/../..` endet woanders, fragt aber unterwegs dort nach. Unter macOS liegt dasselbe auch
    // auf dem Datenträger der Benutzerdaten.
    static const QList<QList<QStringView>> kNet{{u"net"}, {u"System", u"Volumes", u"Data", u"net"}};
    std::array<QStringView, 4> top;                 // tiefer entscheidet nichts mehr
    std::size_t depth = 0;
    for (const QStringView name : QStringView(path).tokenize(kSlash, Qt::SkipEmptyParts)) {
        if (name == u".") continue;
        if (name == u"..") {
            if (depth > 0) --depth;
            continue;
        }
        if (depth < top.size()) top[depth] = name;
        ++depth;
        for (const QList<QStringView> &net : kNet)
            if (depth == std::size_t(net.size()) + 1
                && std::equal(net.cbegin(), net.cend(), top.cbegin(), [](QStringView a, QStringView b) { return a.compare(b, Qt::CaseInsensitive) == 0; }))
                return true;
    }
    return false;
}

bool mayAskFor(const QString &path, PathSystem host) { return systemOf(path) == host && !LinkDetector::isNetworkPath(path); }

namespace {
QString keyOf(const Parts &p) { return p.system == PathSystem::Windows ? joined(p).toLower() : joined(p); }
}  // namespace

QString pathKey(const QString &path)
{
    const Parts p = partsOf(path);
    return p.absolute() ? keyOf(p) : path;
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

namespace {
QList<Folder> foldersOf(const QList<FolderRule> &rules)
{
    QList<Folder> from;
    for (const FolderRule &r : rules) from.append(folderOf(r.from));
    return from;
}

/// `from` = `foldersOf(rules)`.
std::optional<QString> replacedBy(const QString &path, const QList<FolderRule> &rules, const QList<Folder> &from)
{
    const Parts parts = partsOf(path);
    if (!parts.absolute()) return path;
    const int rule = ruleFor(parts, from);
    if (rule < 0) return path;

    QString out = rules.at(rule).to;
    const Parts to = partsOf(out);
    // Getrennt wird, wie der neue Ordner geschrieben ist.
    const QChar separator = to.root == kSlash || (out.contains(kSlash) && !out.contains(kBackslash)) ? kSlash : kBackslash;
    while (out.size() > 1 && (out.endsWith(kSlash) || (to.root != kSlash && out.endsWith(kBackslash)))) out.chop(1);
    if (out.size() == 2 && to.root.size() == 2 && to.system == PathSystem::Windows && !LinkDetector::isNetworkPath(rules.at(rule).to))
        out += separator;   // `D:` allein hieße „aktueller Ordner auf D:“
    for (const QStringView name : parts.names.mid(from.at(rule).parts.names.size())) {
        if (to.root != kSlash && name.contains(kBackslash)) return std::nullopt;
        if (!isSeparator(out.back())) out += separator;
        out += name;
    }
    if (out.size() > limits::kMaxPath) return std::nullopt;
    return out;
}
}  // namespace

std::optional<QString> replacedFolder(const QString &path, const QList<FolderRule> &rules) { return replacedBy(path, rules, foldersOf(rules)); }
std::function<std::optional<QString>(const QString &)> folderReplacer(const QList<FolderRule> &rules)
{
    return [rules, from = foldersOf(rules)](const QString &path) { return replacedBy(path, rules, from); };
}

FolderReplacement replaceFolders(const SavedView &view, const QList<FolderRule> &rules)
{
    FolderReplacement out;
    out.view = view;
    out.problem = rulesProblem(rules);
    if (!out.problem.isEmpty()) return out;
    const QList<Folder> from = foldersOf(rules);

    /// Ersetzt an Ort und Stelle und hält fest, was geschah.
    const auto replace = [&](QString *path, const QString &uid, const QString &project, const char *field) {
        const auto now = replacedBy(*path, rules, from);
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
                if (!hit && !text->isEmpty()) {
                    const Line posix(*text, false), other(*text, true);
                    for (const Folder &f : from) hit = hit || (f.parts.root == kSlash ? posix : other).mentions(f);
                }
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

MissingFolders missingFolders(const SavedView &view, const FolderQuestions &ask)
{
    MissingFolders out;
    QStringList all;
    for (const SavedWindow &w : view.windows)
        for (const SessionEntry &s : w.sessions)
            if (s.kind == SessionKind::Shell && !s.workingDir.isEmpty()) all.append(s.workingDir);
    if (view.structure)
        for (const hierarchy::Project &p : view.structure->projects())
            for (const hierarchy::ProjectDir &d : p.dirs) all.append(d.path);

    QHash<QString, qsizetype> byTop;        // Vergleichsform des obersten fehlenden Ordners
    QSet<QString> seen;
    for (const QString &path : std::as_const(all)) {
        if (ask.giveUp && ask.giveUp()) break;
        const Parts parts = partsOf(path);
        const QString key = parts.absolute() ? keyOf(parts) : path;
        if (seen.contains(key)) continue;
        seen.insert(key);
        if (reachesOut(path, ask.outside)) {
            out.notAsked.append(path);
            continue;
        }
        // Zusammen gehört, was unter demselben obersten fehlenden Ordner liegt: Ab dort ist der Rechner ein anderer.
        QString top;
        if (mayAskFor(path, ask.host) && ask.topMissing) {
            top = ask.topMissing(path);
            if (top.isEmpty()) continue;
        } else {
            top = parts.absolute() ? cut(parts, qMin<qsizetype>(1, parts.names.size())) : path;
        }
        const QString topKey = pathKey(top);
        const auto known = byTop.constFind(topKey);
        if (!parts.absolute() || known == byTop.cend()) {
            if (parts.absolute()) byTop.insert(topKey, out.groups.size());
            out.groups.append({path, {path}});
            continue;
        }
        // Der gemeinsame Anfang bleibt Text: Zerlegt kostete ein Pfad mit 2000 Ordnern das Vielfache.
        MissingFolders::Group &mine = out.groups[*known];
        const Parts common = partsOf(mine.beginning);
        const Qt::CaseSensitivity cs = parts.cs(common);
        qsizetype same = 0;
        while (same < qMin(parts.names.size(), common.names.size()) && parts.names.at(same).compare(common.names.at(same), cs) == 0) ++same;
        mine.beginning = cut(common, same);
        mine.folders.append(path);
    }
    return out;
}

}  // namespace qtmux::savedview
