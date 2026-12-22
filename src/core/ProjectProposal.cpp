#include "ProjectProposal.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QSet>

namespace qtmux::proposal {
namespace {

using hierarchy::DirKind;
using hierarchy::Hierarchy;

/// Ein Repository, wie es die Sitzungen sehen: Hauptwurzel, Verzeichnisse, gehört schon wohin?
struct Repo {
    QString root;
    QList<ProposedDir> dirs;
    bool inProject = false;
    bool bare = false;
};

/// Sammelt einmal je Lauf, was die Platte weiß. Jedes Arbeitsverzeichnis wird einmal gesucht,
/// jedes Repository einmal nach Worktrees gefragt.
class Survey {
public:
    Survey(const QList<SessionInfo> &sessions, const Hierarchy &existing, const GitSource &git)
        : m_existing(existing), m_git(git)
    {
        for (const SessionInfo &s : sessions) {
            if (s.uid.isEmpty() || existing.membershipOf(s.uid))
                continue;   // schon zugeordnet: nicht noch einmal vorschlagen
            m_free.append(s);
            m_rootOf.insert(s.uid, rootFor(s.workingDir));
        }
    }

    const QList<SessionInfo> &freeSessions() const { return m_free; }
    QString rootOf(const QString &uid) const { return m_rootOf.value(uid); }
    const Repo &repo(const QString &root) const
    {
        static const Repo kNone;
        const auto it = m_repos.constFind(root);
        return it == m_repos.cend() ? kNone : it.value();
    }
    QString normalize(const QString &p) const { return m_git.normalize(p); }

private:
    QString rootFor(const QString &dir)
    {
        if (dir.isEmpty())
            return QString();
        const auto cached = m_dirCache.constFind(dir);
        if (cached != m_dirCache.cend())
            return cached.value();
        const gitrepo::Location loc = m_git.locate(dir);
        QString root = loc.valid ? loc.mainRoot : QString();
        // Die Dateisystemwurzel und das Heimatverzeichnis sind nie ein Projekt.
        if (!root.isEmpty()
            && (QDir(root).isRoot() || (!m_git.homeDir.isEmpty()
                                        && m_git.normalize(root) == m_git.normalize(m_git.homeDir))))
            root.clear();
        if (!root.isEmpty() && !m_repos.contains(root))
            m_repos.insert(root, describe(loc));
        m_dirCache.insert(dir, root);
        return root;
    }

    Repo describe(const gitrepo::Location &loc) const
    {
        Repo r;
        r.root = loc.mainRoot;
        r.bare = loc.bare;
        const gitrepo::WorkTreeList list = m_git.workTrees(loc);
        bool haveMain = false;
        for (const gitrepo::WorkTree &t : list.trees) {
            if (!t.exists)
                continue;   // fortgefallener Worktree: nicht vorschlagen
            if (!m_existing.projectForDirectory(t.path, m_git.normalize).isEmpty())
                r.inProject = true;
            if (t.kind == gitrepo::TreeKind::Main)
                haveMain = true;
            r.dirs.append({t.path, t.kind == gitrepo::TreeKind::Main ? DirKind::GitRoot
                                                                     : DirKind::Worktree});
        }
        // Ohne Worktree-Liste (oder wenn die Hauptwurzel darin fehlt) steht wenigstens die Wurzel da.
        if (!haveMain) {
            r.dirs.prepend({loc.mainRoot, DirKind::GitRoot});
            if (!m_existing.projectForDirectory(loc.mainRoot, m_git.normalize).isEmpty())
                r.inProject = true;
        }
        return r;
    }

    const Hierarchy &m_existing;
    const GitSource &m_git;
    QList<SessionInfo> m_free;
    QHash<QString, QString> m_rootOf;     // uid → Hauptwurzel (leer = kein Repo)
    QHash<QString, QString> m_dirCache;   // Arbeitsverzeichnis → Hauptwurzel
    QHash<QString, Repo> m_repos;
};

QString nameForRoot(const Repo &r)
{
    QString name = QFileInfo(r.root).fileName();
    if (r.bare && name.endsWith(QLatin1String(".git")) && name.size() > 4)
        name.chop(4);
    return name;
}

/// Kürzel setzen und als vergeben merken; ohne freies Kürzel bleibt es leer, mit Kennzeichen.
void assignShortName(Proposal &p, QStringList *taken)
{
    p.shortName = suggestShortName(p.name, *taken);
    if (p.shortName.isEmpty())
        p.occasions |= Occasion::NoFreeShortName;
    else
        taken->append(p.shortName);
}

QStringList takenShortNames(const Hierarchy &existing)
{
    QStringList taken;
    for (const hierarchy::Project &p : existing.projects()) {
        if (!p.shortName.isEmpty())
            taken.append(p.shortName);
    }
    return taken;
}

QList<Proposal> gitRootProposals(const Survey &sv, const QStringList &rejectedRoots,
                                 const QSet<QString> &skipRoots, QStringList *taken)
{
    QSet<QString> rejected;
    for (const QString &r : rejectedRoots)
        rejected.insert(sv.normalize(r));

    QList<Proposal> out;
    QHash<QString, qsizetype> index;   // Wurzel → Position in out
    for (const SessionInfo &s : sv.freeSessions()) {
        const QString root = sv.rootOf(s.uid);
        if (root.isEmpty() || rejected.contains(sv.normalize(root)) || skipRoots.contains(root))
            continue;
        const Repo &repo = sv.repo(root);
        if (repo.inProject)
            continue;
        auto it = index.find(root);
        if (it == index.end()) {
            Proposal p;
            p.source = Source::GitRoot;
            p.name = nameForRoot(repo);
            if (p.name.isEmpty())
                continue;   // ohne Namen kein Vorschlag
            assignShortName(p, taken);
            p.repoRoots = {root};
            p.dirs = repo.dirs;
            out.append(p);
            it = index.insert(root, out.size() - 1);
        }
        out[it.value()].sessionUids.append(s.uid);
    }
    return out;
}

QList<Proposal> groupProposals(const Survey &sv, QStringList *taken)
{
    // Gruppen in der Reihenfolge ihres ersten Auftretens; je Wurzel: welche Gruppen nutzen sie?
    QStringList groups;
    QHash<QString, QStringList> groupsOfRoot;
    QHash<QString, QStringList> ungroupedOfRoot;
    for (const SessionInfo &s : sv.freeSessions()) {
        const QString root = sv.rootOf(s.uid);
        if (s.group.isEmpty()) {
            if (!root.isEmpty())
                ungroupedOfRoot[root].append(s.uid);
            continue;
        }
        if (!groups.contains(s.group))
            groups.append(s.group);
        if (!root.isEmpty() && !groupsOfRoot[root].contains(s.group))
            groupsOfRoot[root].append(s.group);
    }

    QList<Proposal> out;
    for (const QString &g : std::as_const(groups)) {
        Proposal p;
        p.source = Source::Group;
        p.name = g;
        p.groupName = g;
        QStringList roots;
        for (const SessionInfo &s : sv.freeSessions()) {
            if (s.group != g)
                continue;
            p.sessionUids.append(s.uid);
            const QString root = sv.rootOf(s.uid);
            if (!root.isEmpty() && !roots.contains(root))
                roots.append(root);
        }
        if (roots.isEmpty())
            p.occasions |= Occasion::GroupWithoutRepo;
        if (roots.size() > 1)
            p.occasions |= Occasion::GroupSpansRepos;
        for (const QString &root : std::as_const(roots)) {
            const Repo &repo = sv.repo(root);
            if (repo.inProject) {
                p.occasions |= Occasion::RootAlreadyInProject;
                continue;
            }
            p.repoRoots.append(root);
            p.dirs += repo.dirs;
            for (const QString &other : groupsOfRoot.value(root)) {
                if (other != g && !p.sharedWithGroups.contains(other)) {
                    p.sharedWithGroups.append(other);
                    p.occasions |= Occasion::RootSharedByGroups;
                }
            }
            for (const QString &uid : ungroupedOfRoot.value(root)) {
                if (!p.sessionUids.contains(uid)) {
                    p.sessionUids.append(uid);
                    p.ungroupedSessionUids.append(uid);
                    p.occasions |= Occasion::RepoSplitAcrossGroup;
                }
            }
        }
        assignShortName(p, taken);
        out.append(p);
    }

    // Eine mitgenommene Sitzung ohne Gruppe in mehr als einem Vorschlag: kennzeichnen.
    QHash<QString, int> ungroupedCount;
    for (const Proposal &p : std::as_const(out)) {
        for (const QString &uid : p.ungroupedSessionUids)
            ++ungroupedCount[uid];
    }
    for (Proposal &p : out) {
        for (const QString &uid : std::as_const(p.ungroupedSessionUids)) {
            if (ungroupedCount.value(uid) > 1)
                p.occasions |= Occasion::UngroupedInSeveralGroups;
        }
    }
    return out;
}

}  // namespace

GitSource GitSource::disk()
{
    GitSource g;
    g.locate = [](const QString &dir) { return gitrepo::locate(dir); };
    g.workTrees = [](const gitrepo::Location &loc) { return gitrepo::workTrees(loc); };
    g.normalize = hierarchy::diskNormalizer;
    g.homeDir = QDir::homePath();
    return g;
}

QList<Proposal> fromGitRoots(const QList<SessionInfo> &sessions, const Hierarchy &existing,
                             const QStringList &rejectedRoots, const GitSource &git)
{
    const Survey sv(sessions, existing, git);
    QStringList taken = takenShortNames(existing);
    return gitRootProposals(sv, rejectedRoots, {}, &taken);
}

QList<Proposal> fromGroups(const QList<SessionInfo> &sessions, const Hierarchy &existing,
                           const GitSource &git)
{
    const Survey sv(sessions, existing, git);
    QStringList taken = takenShortNames(existing);
    return groupProposals(sv, &taken);
}

QList<Proposal> proposeAll(const QList<SessionInfo> &sessions, const Hierarchy &existing,
                           const QStringList &rejectedRoots, const GitSource &git)
{
    const Survey sv(sessions, existing, git);
    QStringList taken = takenShortNames(existing);
    QList<Proposal> out = groupProposals(sv, &taken);
    QSet<QString> covered;
    for (const Proposal &p : std::as_const(out)) {
        for (const QString &r : p.repoRoots)
            covered.insert(r);
    }
    out += gitRootProposals(sv, rejectedRoots, covered, &taken);
    return out;
}

DirectoryProposal forDirectory(const QString &dirIn, const QList<SessionInfo> &sessions,
                               const Hierarchy &existing, const GitSource &git)
{
    using R = DirectoryProposal::Refusal;
    DirectoryProposal r;
    const QString dir = dirIn.trimmed().isEmpty() ? QString() : git.normalize(dirIn);
    if (dir.isEmpty()) {
        r.refusal = R::NoDirectory;
        return r;
    }
    if (QDir(dir).isRoot() || (!git.homeDir.isEmpty() && dir == git.normalize(git.homeDir))) {
        r.refusal = R::HomeOrRoot;
        return r;
    }
    if (const QString pid = existing.projectForDirectory(dir, git.normalize); !pid.isEmpty()) {
        r.refusal = R::InProject;
        r.projectId = pid;
        return r;
    }
    // Das Verzeichnis läuft als gedachte Sitzung durch dieselbe Erhebung wie die echten.
    const QString probe = QStringLiteral("#verzeichnis");   // eine Session::uid ist eine UUID, nie so
    QList<SessionInfo> all = sessions;
    all.append(SessionInfo{probe, dir, {}});
    const Survey sv(all, existing, git);
    const QString root = sv.rootOf(probe);
    Proposal &p = r.proposal;
    p.source = Source::GitRoot;
    if (!root.isEmpty()) {
        const Repo &repo = sv.repo(root);
        if (repo.inProject) {
            for (const ProposedDir &d : repo.dirs) {
                if (const QString pid = existing.projectForDirectory(d.path, git.normalize); !pid.isEmpty()) {
                    r.refusal = R::InProject;
                    r.projectId = pid;
                    return r;
                }
            }
        }
        p.name = nameForRoot(repo);
        p.repoRoots = {root};
        p.dirs = repo.dirs;
    }
    if (p.name.isEmpty()) {
        // Kein Repository (oder eines ohne Namen): das Verzeichnis selbst (Art „Git-Wurzel“,
        // wie beim Rollensatz; das Modell kennt keine dritte).
        p.name = QFileInfo(dir).fileName();
        p.repoRoots.clear();
        p.dirs = {ProposedDir{dir, DirKind::GitRoot}};
    }
    for (const SessionInfo &s : sv.freeSessions()) {
        if (s.uid == probe)
            continue;
        const bool inside = !root.isEmpty() && !p.repoRoots.isEmpty()
                                ? sv.rootOf(s.uid) == root
                                : (!s.workingDir.isEmpty() && hierarchy::pathIsInside(git.normalize(s.workingDir), dir));
        if (inside)
            p.sessionUids.append(s.uid);
    }
    QStringList taken = takenShortNames(existing);
    assignShortName(p, &taken);
    return r;
}

QString suggestShortName(const QString &name, const QStringList &taken)
{
    QString letters;
    for (const QChar c : name) {
        if (c.isLetterOrNumber())
            letters.append(c.toUpper());
    }
    if (letters.isEmpty())
        letters = QStringLiteral("PR");

    const auto isTaken = [&](const QString &s) {
        for (const QString &t : taken) {
            if (t.compare(s, Qt::CaseInsensitive) == 0)
                return true;
        }
        return false;
    };

    QStringList candidates;
    if (letters.size() >= 2)
        candidates.append(letters.left(2));
    for (qsizetype i = 2; i < letters.size(); ++i)
        candidates.append(QString(letters[0]) + letters[i]);
    for (int d = 2; d <= 9; ++d)
        candidates.append(QString(letters[0]) + QString::number(d));
    const QString alnum = QStringLiteral("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
    for (qsizetype i = 0; i < 26; ++i)
        candidates.append(QString(letters[0]) + alnum[i]);
    for (const QChar a : alnum) {
        for (const QChar b : alnum)
            candidates.append(QString(a) + b);
    }
    for (const QString &c : std::as_const(candidates)) {
        if (!isTaken(c))
            return c;
    }
    return QString();   // alles vergeben: kein freies Kürzel, der Mensch setzt es im Dialog
}

}  // namespace qtmux::proposal
