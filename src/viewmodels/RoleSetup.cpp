#include "RoleSetup.h"

#include "FamilyRules.h"
#include "HierarchyStore.h"
#include "RoleBrief.h"
#include "Session.h"
#include "SessionModel.h"
#include "Window.h"

#include <QCoreApplication>
#include <QSettings>
#include <QSet>
#include <QTimer>
#include <QUuid>

#include <algorithm>
#include <memory>

namespace qtmux {

using hierarchy::Membership;
using hierarchy::NodeKind;
using hierarchy::NodeRef;
using hierarchy::Role;

namespace {

const char *kSuggestKey = "roles/suggestMode";
const char *kRejectedKey = "roles/rejectedProposals";
const char *kTemplateKey = "roles/roleSetTemplate";

QString tr(const char *text)
{
    return QCoreApplication::translate("qtmux::RoleSetup", text);
}

QStringList occasionKeys(proposal::Occasions o)
{
    using proposal::Occasion;
    QStringList out;
    if (o.testFlag(Occasion::RootSharedByGroups)) out << QStringLiteral("root-shared-by-groups");
    if (o.testFlag(Occasion::GroupSpansRepos)) out << QStringLiteral("group-spans-repos");
    if (o.testFlag(Occasion::GroupWithoutRepo)) out << QStringLiteral("group-without-repo");
    if (o.testFlag(Occasion::RepoSplitAcrossGroup)) out << QStringLiteral("repo-split-across-group");
    if (o.testFlag(Occasion::RootAlreadyInProject)) out << QStringLiteral("root-already-in-project");
    if (o.testFlag(Occasion::UngroupedInSeveralGroups)) out << QStringLiteral("ungrouped-in-several-groups");
    if (o.testFlag(Occasion::NoFreeShortName)) out << QStringLiteral("no-free-short-name");
    return out;
}

/// Unter welchem Namen ein Ergebnis den Knoten nennt.
QString nodeField(const NodeRef &n) { return n.kind == NodeKind::Family ? QStringLiteral("familyId") : QStringLiteral("projectId"); }

QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

}  // namespace

RoleSetup::RoleSetup(QObject *parent) : QObject(parent)
{
    m_refreshTimer = new QTimer(this);
    m_refreshTimer->setSingleShot(true);
    connect(m_refreshTimer, &QTimer::timeout, this, [this] {
        if (suggestMode() != QLatin1String("never")) refreshProposals();
    });
}

void RoleSetup::scheduleRefresh()
{
    // Neu anstoßen: Die Wiederherstellung fügt ihre Sitzungen in einem Schwall ein, gezählt
    // wird nach dem letzten (N10). Die Git-Suche liest von der Platte; sie läuft so nicht auf
    // dem Weg, der das Fenster beim Start aufhält.
    m_refreshTimer->start(m_refreshDelayMs);
}

void RoleSetup::setWindows(WindowModel *w)
{
    if (w == m_windows) return;
    if (m_windows) disconnect(m_windows, nullptr, this, nullptr);
    m_windows = w;
    // Z5: Die Gruppen sitzen an den Fenstern; ändern sie sich (auch beim Wiederherstellen der
    // Fenster nach den Sitzungen), wird neu gezählt.
    if (m_windows) connect(m_windows, &WindowModel::groupsChanged, this, [this] { scheduleRefresh(); });
    emit windowsChanged();
}

HierarchyStore *RoleSetup::store() const
{
    return m_storeForTest ? m_storeForTest : HierarchyStore::instance();
}

void RoleSetup::setSessions(SessionModel *m)
{
    if (m == m_sessions) return;
    if (m_sessions) disconnect(m_sessions, nullptr, this, nullptr);
    m_sessions = m;
    if (HierarchyStore *st = store())
        connect(st, &HierarchyStore::briefStateChanged, this, &RoleSetup::roleBriefStateChanged,
                Qt::UniqueConnection);
    // N10: Wird vor dem Wiederherstellen gebunden, ist das Modell noch leer. Gezählt wird
    // darum nach jeder Einfügung neu, gebündelt nach einer Ruhezeit.
    if (m_sessions)
        connect(m_sessions, &QAbstractItemModel::rowsInserted, this, [this] { scheduleRefresh(); });
    emit sessionsChanged();
    // Beim Start nur zählen, nie etwas öffnen.
    scheduleRefresh();
}

QString RoleSetup::suggestMode() const
{
    const QString v = QSettings().value(kSuggestKey).toString();
    return v == QLatin1String("never") ? v : QStringLiteral("start");
}

void RoleSetup::setSuggestMode(const QString &mode)
{
    const QString v = mode == QLatin1String("never") ? mode : QStringLiteral("start");
    if (v == suggestMode()) return;
    QSettings().setValue(kSuggestKey, v);
    emit suggestModeChanged();
}

// --- Vorschläge -------------------------------------------------------------------

QList<proposal::SessionInfo> RoleSetup::sessionInfos() const
{
    if (m_infosForTest) return m_infosForTest();
    QList<proposal::SessionInfo> out;
    if (!m_sessions) return out;
    // Z5: Die Gruppe einer Sitzung ist die Gruppe ihres Fensters (seit dem Window-Modell setzen
    // Oberfläche und `set_window_group` nur sie); `Session::group()` ist Bestand von vorher und
    // keine zweite Quelle.
    for (Session *s : m_sessions->sessions()) {
        const Window *w = m_windows ? m_windows->windowById(s->windowId()) : nullptr;
        out << proposal::SessionInfo{s->uid(), s->workingDirectory(), w ? w->group() : QString()};
    }
    return out;
}

roleset::Origin RoleSetup::originOf(const QString &uid) const
{
    roleset::Origin o;
    o.uid = uid;
    if (uid.isEmpty() || !m_sessions) return o;
    for (const Session *s : m_sessions->sessions()) {
        if (s->uid() != uid) continue;
        o.exists = true;
        // Der Pfad eines fremden Rechners sagt nichts über ein Verzeichnis hier.
        if (s->workingDirectoryIsRemote()) break;
        for (const proposal::SessionInfo &i : sessionInfos())
            if (i.uid == uid) o.workingDir = i.workingDir;
        break;
    }
    return o;
}

QString RoleSetup::keyOf(const proposal::Proposal &p)
{
    if (p.source == proposal::Source::Group) return QStringLiteral("group:") + p.groupName;
    if (p.repoRoots.isEmpty() && !p.dirs.isEmpty()) return QStringLiteral("dir:") + p.dirs.first().path;
    return QStringLiteral("root:") + p.repoRoots.value(0);
}

const proposal::Proposal *RoleSetup::findProposal(const QString &key) const
{
    // M3: Es gilt, was der Mensch zuletzt gezeigt bekam, solange es den Vorschlag noch gibt.
    const auto known = [&key](const proposal::Proposal &x) { return keyOf(x) == key; };
    if (const auto shown = m_shown.constFind(key); shown != m_shown.cend()
        && (std::any_of(m_proposals.cbegin(), m_proposals.cend(), known)
            || std::any_of(m_dirProposals.cbegin(), m_dirProposals.cend(), known)))
        return &*shown;
    for (const proposal::Proposal &x : m_proposals)
        if (keyOf(x) == key) return &x;
    for (const proposal::Proposal &x : m_dirProposals)
        if (keyOf(x) == key) return &x;
    return nullptr;
}

int RoleSetup::failAtForTest()
{
    // Nie im Standardprofil: Ein vergessener Eintrag in der Umgebung darf dem Menschen keinen
    // Rollensatz verderben.
    if (qEnvironmentVariable("QTMUX_PROFILE").trimmed().isEmpty()) return -1;
    bool ok = false;
    const int n = qEnvironmentVariable("QTMUX_ROLESET_FAIL_AT").trimmed().toInt(&ok);
    return ok && n > 0 ? n : -1;
}

QString RoleSetup::titleOf(const QString &uid) const
{
    if (m_sessions)
        for (const Session *s : m_sessions->sessions())
            if (s->uid() == uid && !s->title().isEmpty()) return m_sessions->displayName(s);
    return m_knownTitles.value(uid);
}

void RoleSetup::rememberTitles(const proposal::Proposal &p)
{
    for (const QString &uid : p.sessionUids)
        if (const QString t = titleOf(uid); !t.isEmpty()) m_knownTitles.insert(uid, t);
}

int RoleSetup::proposalCount() const
{
    return int(std::count_if(m_proposals.cbegin(), m_proposals.cend(),
                             [this](const proposal::Proposal &p) { return !m_postponed.contains(p); }));
}

RoleSetup::JoinTarget RoleSetup::joinTarget(const proposal::Proposal &p) const
{
    const HierarchyStore *st = store();
    if (!st || st->hierarchy().projects().isEmpty()) return {};
    // Zuerst das Verzeichnis; arbeiten die Sitzungen in mehreren Projekten, entscheidet es nichts.
    QSet<QString> byDir;
    for (const proposal::SessionInfo &s : sessionInfos())
        if (p.sessionUids.contains(s.uid))
            if (const QString id = projectIdOfDirectory(s.workingDir); !id.isEmpty()) byDir.insert(id);
    JoinTarget t;
    if (byDir.size() == 1) t.id = *byDir.cbegin();
    for (const hierarchy::Project &x : st->hierarchy().projects())
        if (t.id.isEmpty() && x.name.trimmed().compare(p.name.trimmed(), Qt::CaseInsensitive) == 0) t.id = x.id;
    t.nameOnly = !t.id.isEmpty() && !byDir.contains(t.id);
    t.dirsElsewhere = !(byDir - QSet<QString>{t.id}).isEmpty();
    return t;
}

void RoleSetup::refreshProposals()
{
    const HierarchyStore *st = store();
    const bool had = hasProposals();
    const int count = proposalCount();
    m_proposals.clear();
    // Nur, was ein noch gültiger Verzeichnisvorschlag nennt, überlebt die neue Zählung.
    const QHash<QString, QString> old = std::exchange(m_knownTitles, {});
    for (const proposal::Proposal &d : std::as_const(m_dirProposals))
        for (const QString &uid : d.sessionUids)
            if (old.contains(uid)) m_knownTitles.insert(uid, old.value(uid));
    if (st && m_sessions) {
        const QStringList rejected = rejectedProposals();
        QStringList rejectedRoots;
        for (const QString &k : rejected)
            if (k.startsWith(QLatin1String("root:"))) rejectedRoots << k.mid(5);
        const proposal::GitSource git = m_envForTest ? m_envForTest().git : proposal::GitSource::disk();
        for (const proposal::Proposal &p : proposal::proposeAll(sessionInfos(), st->hierarchy(), rejectedRoots, git)) {
            const QString key = keyOf(p);
            // ANNAHME (Frage an den Owner): „Nicht mehr vorschlagen“ gilt auch für Gruppen.
            if (rejected.contains(key)) continue;
            if (p.sessionUids.isEmpty()) continue;
            m_proposals << p;
            m_join.insert(key, joinTarget(p));
            rememberTitles(p);
        }
    }
    m_shown.removeIf([this](const auto &it) {
        const auto same = [&it](const proposal::Proposal &x) { return keyOf(x) == it.key(); };
        return std::none_of(m_proposals.cbegin(), m_proposals.cend(), same)
               && std::none_of(m_dirProposals.cbegin(), m_dirProposals.cend(), same);
    });
    if (had != hasProposals() || count != proposalCount() || !m_proposals.isEmpty()) emit proposalsChanged();
}

QVariantList RoleSetup::proposals() const
{
    QVariantList out;
    for (const proposal::Proposal &p : m_proposals) {
        out << proposalMap(p);
        m_shown.insert(keyOf(p), p);
    }
    return out;
}

proposal::DirectoryProposal RoleSetup::forDirectory(const QString &dir) const
{
    proposal::DirectoryProposal none;
    none.refusal = proposal::DirectoryProposal::Refusal::NoDirectory;
    const HierarchyStore *st = store();
    const roleset::Environment env = environment();
    if (!st || dir.trimmed().isEmpty() || !env.isDirectory || !env.isDirectory(dir)) return none;
    return proposal::forDirectory(dir, sessionInfos(), st->hierarchy(), env.git);
}

QVariantMap RoleSetup::projectOfferFor(const QString &uid) const
{
    for (const proposal::SessionInfo &s : sessionInfos()) {
        if (s.uid != uid) continue;
        const proposal::DirectoryProposal d = forDirectory(s.workingDir);
        if (d.refusal != proposal::DirectoryProposal::Refusal::None) return {};
        return QVariantMap{{"name", d.proposal.name}, {"dir", s.workingDir}};
    }
    return {};
}

QString RoleSetup::projectIdOfDirectory(const QString &dir) const
{
    return forDirectory(dir).projectId;
}

QVariantMap RoleSetup::proposalForDirectory(const QString &dir)
{
    using R = proposal::DirectoryProposal::Refusal;
    HierarchyStore *st = store();
    if (!st) return QVariantMap{{"error", tr("Der Aufbau ist nicht verfügbar.")}};
    const proposal::DirectoryProposal d = forDirectory(dir);
    switch (d.refusal) {
    case R::None:
        break;
    case R::NoDirectory:
        return QVariantMap{{"error", tr("Dieses Verzeichnis gibt es nicht.")}};
    case R::HomeOrRoot:
        return QVariantMap{{"error", tr("Das Heimatverzeichnis und die Wurzel des Dateisystems werden kein Projekt.")}};
    case R::InProject: {
        const hierarchy::Project *pr = st->hierarchy().project(d.projectId);
        const QString name = pr ? pr->name : d.projectId;
        return QVariantMap{{"error", tr("Dieses Verzeichnis gehört schon zum Projekt „%1“.").arg(name)},
                           {"projectId", d.projectId}, {"projectName", name}};
    }
    }
    const QString key = keyOf(d.proposal);
    for (qsizetype i = m_dirProposals.size() - 1; i >= 0; --i)
        if (keyOf(m_dirProposals.at(i)) == key) m_dirProposals.removeAt(i);
    m_dirProposals << d.proposal;
    m_join.insert(key, joinTarget(d.proposal));
    m_shown.insert(key, d.proposal);
    rememberTitles(d.proposal);
    QVariantMap m = proposalMap(d.proposal);
    m.insert("error", QString());
    return m;
}

QVariantMap RoleSetup::proposalMap(const proposal::Proposal &p) const
{
    {
        QVariantList dirs;
        for (const proposal::ProposedDir &d : p.dirs)
            dirs << QVariantMap{{"path", d.path}, {"worktree", d.kind == hierarchy::DirKind::Worktree}};
        QVariantList sessions;
        for (const QString &uid : p.sessionUids) {
            Session *s = nullptr;
            if (m_sessions)
                for (Session *x : m_sessions->sessions())
                    if (x->uid() == uid) s = x;
            sessions << QVariantMap{{"uid", uid}, {"id", s ? s->id() : -1}, {"title", s ? m_sessions->displayName(s) : QString()}};
        }
        const HierarchyStore *st = store();
        const hierarchy::Project *join = st ? st->hierarchy().project(m_join.value(keyOf(p)).id) : nullptr;
        return QVariantMap{{"key", keyOf(p)},
                           {"source", p.source == proposal::Source::Group ? "group" : "root"},
                           {"name", p.name},
                           {"shortName", p.shortName},
                           {"family", QString()},
                           {"groupName", p.groupName},
                           {"dirs", dirs},
                           {"sessions", sessions},
                           {"occasions", occasionKeys(p.occasions)},
                           {"postponed", m_postponed.contains(p)},
                           {"dismissed", m_dismissed.contains(p)},
                           {"joinNameOnly", join && m_join.value(keyOf(p)).nameOnly},
                           {"dirsElsewhere", m_join.value(keyOf(p)).dirsElsewhere},
                           {"joinProjectId", join ? join->id : QString()},
                           {"joinProjectName", join ? join->name : QString()}};
    }
}

QString RoleSetup::acceptProposal(const QString &key, const QString &nameIn, const QString &shortIn,
                                  const QString &familyName, const QVariant &dirsIn,
                                  const QVariant &sessionsIn, const QString &joinProjectId)
{
    HierarchyStore *st = store();
    if (!st) return tr("Der Aufbau ist nicht verfügbar.");
    const proposal::Proposal *found = findProposal(key);
    if (!found) return tr("Diesen Vorschlag gibt es nicht mehr.");
    const proposal::Proposal prop = *found;   // Kopie: refreshProposals() ersetzt die Liste
    const proposal::Proposal *p = &prop;
    const auto given = [](const QVariant &v) { return v.isValid() && !v.isNull(); };

    // Z1: Auswahl der Verzeichnisse.
    QList<proposal::ProposedDir> dirs = p->dirs;
    if (given(dirsIn)) {
        dirs.clear();
        for (const QString &path : dirsIn.toStringList()) {
            const auto it = std::find_if(p->dirs.cbegin(), p->dirs.cend(),
                                         [&](const proposal::ProposedDir &d) { return d.path == path; });
            if (it == p->dirs.cend()) return tr("Das Verzeichnis „%1“ gehört nicht zu diesem Vorschlag.").arg(path);
            if (!dirs.contains(*it)) dirs << *it;
        }
    }

    // N6: Der Vorschlag ist gemerkt; inzwischen geschlossene Sitzungen bekämen sonst eine
    // Zugehörigkeit, die niemand mehr entfernt (nur das Schließen nimmt sie weg). Abgleich
    // gegen die laufenden Sitzungen.
    QSet<QString> running;
    for (const proposal::SessionInfo &i : sessionInfos()) running.insert(i.uid);
    QStringList members;
    if (given(sessionsIn)) {
        // Z1: Auswahl der Sitzungen; eine ausgewählte, die nicht mehr läuft, lehnt ab.
        for (const QString &uid : sessionsIn.toStringList()) {
            // Keine Meldung nennt dem Menschen eine Kennung: der Titel, sonst ein Satz ohne Namen.
            const QString title = titleOf(uid);
            if (!p->sessionUids.contains(uid))
                return title.isEmpty() ? tr("Eine ausgewählte Sitzung gehört nicht zu diesem Vorschlag.")
                                       : tr("Die Sitzung „%1“ gehört nicht zu diesem Vorschlag.").arg(title);
            if (!running.contains(uid))
                return title.isEmpty() ? tr("Eine ausgewählte Sitzung läuft nicht mehr.")
                                       : tr("Die ausgewählte Sitzung „%1“ läuft nicht mehr.").arg(title);
            if (!members.contains(uid)) members << uid;
        }
    } else {
        for (const QString &uid : p->sessionUids)
            if (running.contains(uid)) members << uid;
        // Ein Vorschlag aus einem Verzeichnis darf ohne Sitzungen kommen (Z2); einer, dessen
        // Sitzungen alle fort sind, nicht.
        if (members.isEmpty() && !p->sessionUids.isEmpty()) {
            refreshProposals();
            return tr("Die Sitzungen dieses Vorschlags laufen nicht mehr.");
        }
    }

    hierarchy::Hierarchy h = st->hierarchy();
    hierarchy::Project pr;
    if (!joinProjectId.isEmpty()) {
        const hierarchy::Project *there = h.project(joinProjectId);
        if (!there) return tr("Das Projekt gibt es nicht mehr.");
        pr = *there;
    } else {
        pr.id = newId();
        pr.name = nameIn.trimmed().isEmpty() ? p->name : nameIn.trimmed();
        pr.shortName = shortIn.trimmed().isEmpty() ? p->shortName : shortIn.trimmed();
        if (const QString bad = familyrules::projectNameProblem(pr.name, pr.shortName); !bad.isEmpty()) return bad;
    }
    const auto dirsBefore = pr.dirs.size();
    for (const proposal::ProposedDir &d : std::as_const(dirs))
        if (std::none_of(pr.dirs.cbegin(), pr.dirs.cend(), [&d](const hierarchy::ProjectDir &x) { return x.path == d.path; }))
            pr.dirs << hierarchy::ProjectDir{d.path, d.kind};
    // Nichts Neues: kein Erfolg melden, wo sich nichts ändert.
    if (!joinProjectId.isEmpty() && pr.dirs.size() == dirsBefore
        && std::all_of(members.cbegin(), members.cend(), [&h](const QString &uid) { return h.membershipOf(uid).has_value(); }))
        return tr("Es ändert sich nichts: Die ausgewählten Sitzungen gehören schon zu einem Projekt oder einer Familie, und neue Verzeichnisse sind nicht dabei.");
    QString why;
    if (joinProjectId.isEmpty() && !familyName.trimmed().isEmpty()) {
        pr.familyId = familyrules::familyByName(h, familyName);
        if (pr.familyId.isEmpty()) {
            pr.familyId = newId();
            if (!familyrules::create(&h, pr.familyId, familyName, &why)) return why;
        }
    }
    if (!h.upsertProject(pr, &why)) return why;
    // Ohne Rolle (Auftrag: „Sitzungen ohne Rolle zugeordnet“); Sitzungen, die schon woanders
    // hängen, bleiben dort.
    for (const QString &uid : std::as_const(members)) {
        if (h.membershipOf(uid)) continue;
        if (!h.setMembership(Membership{uid, NodeRef{NodeKind::Project, pr.id}, Role::None, {}}, &why)) return why;
    }
    const auto problems = h.check();
    Q_UNUSED(problems);   // Befunde zeigt die Oberfläche über den Aufbau; sie verhindern nichts.
    if (!st->commitSetup(h, &why)) return why;
    m_dirProposals.removeIf([&key](const proposal::Proposal &x) { return keyOf(x) == key; });
    m_shown.remove(key);
    refreshProposals();
    return {};
}

void RoleSetup::Quiet::add(const proposal::Proposal &p)
{
    keys.insert(keyOf(p));
    for (const proposal::ProposedDir &d : p.dirs) dirs.insert(d.path);
    for (const QString &uid : p.sessionUids) sessions.insert(uid);
}

bool RoleSetup::Quiet::contains(const proposal::Proposal &p) const
{
    if (keys.contains(keyOf(p))) return true;
    const bool dirsSeen = std::all_of(p.dirs.cbegin(), p.dirs.cend(), [this](const proposal::ProposedDir &d) { return dirs.contains(d.path); });
    const bool sessionsSeen = !p.sessionUids.isEmpty()
        && std::all_of(p.sessionUids.cbegin(), p.sessionUids.cend(), [this](const QString &uid) { return sessions.contains(uid); });
    return dirsSeen && (sessionsSeen || (dirsAlone && !p.dirs.isEmpty()));
}

void RoleSetup::dismissProposals()
{
    for (const proposal::Proposal &p : std::as_const(m_proposals)) m_dismissed.add(p);
    emit proposalsChanged();
}

void RoleSetup::postponeProposal(const QString &key)
{
    if (const proposal::Proposal *p = findProposal(key)) m_postponed.add(*p);
    refreshProposals();
}

QStringList RoleSetup::rejectedProposals() const
{
    return QSettings().value(kRejectedKey).toStringList();
}

void RoleSetup::rejectProposal(const QString &key)
{
    QStringList r = rejectedProposals();
    if (key.isEmpty() || r.contains(key)) return;
    r << key;
    QSettings().setValue(kRejectedKey, r);
    refreshProposals();
}

void RoleSetup::unrejectProposal(const QString &key)
{
    QStringList r = rejectedProposals();
    if (!r.removeAll(key)) return;
    if (r.isEmpty()) QSettings().remove(kRejectedKey);
    else QSettings().setValue(kRejectedKey, r);
    refreshProposals();
}

// --- Rollensatz ------------------------------------------------------------------------

roleset::Template RoleSetup::currentTemplate() const
{
    const QByteArray json = QSettings().value(kTemplateKey).toByteArray();
    roleset::Template t;
    if (json.isEmpty() || !roleset::fromJson(json, &t)) return roleset::defaultTemplate();
    return t;
}

QString RoleSetup::roleSetTemplate() const
{
    return QString::fromUtf8(roleset::toJson(currentTemplate()));
}

QString RoleSetup::setRoleSetTemplate(const QString &json)
{
    roleset::Template t;
    QString why;
    if (!roleset::fromJson(json.toUtf8(), &t, &why)) return why;
    // M4: Erst geschrieben und zurückgelesen ist es gespeichert; sonst gilt weiter die alte Vorlage.
    const QByteArray data = roleset::toJson(t);
    QSettings s;
    const QVariant old = s.value(kTemplateKey);
    s.setValue(kTemplateKey, data);
    s.sync();
    if (m_settingsFailForTest || s.status() != QSettings::NoError || QSettings().value(kTemplateKey).toByteArray() != data) {
        if (old.isValid()) s.setValue(kTemplateKey, old);
        else s.remove(kTemplateKey);
        return tr("Die Vorlage ließ sich nicht speichern.");
    }
    emit roleSetTemplateChanged();
    return {};
}

void RoleSetup::resetRoleSetTemplate()
{
    QSettings().remove(kTemplateKey);
    emit roleSetTemplateChanged();
}

roleset::Environment RoleSetup::environment() const
{
    roleset::Environment e = m_envForTest ? m_envForTest() : roleset::Environment::disk();
    if (!e.sessionNumber)
        e.sessionNumber = [this](const QString &uid) {
            if (m_sessions)
                for (Session *s : m_sessions->sessions())
                    if (s->uid() == uid) return s->id();
            return -1;
        };
    if (!e.windowNames)
        e.windowNames = [this] {
            QStringList out;
            if (m_windows)
                for (const Window *w : m_windows->windows())
                    if (!w->name().isEmpty()) out << w->name();
            return out;
        };
    return e;
}

QStringList RoleSetup::familyNames() const
{
    QStringList out;
    if (const HierarchyStore *st = store())
        for (const hierarchy::Family &f : st->hierarchy().families()) out << f.name;
    out.sort(Qt::CaseInsensitive);
    return out;
}

QVariantMap RoleSetup::planRoleSet(const QString &dir, const QString &originUid) const
{
    static const hierarchy::Hierarchy kEmpty;
    const HierarchyStore *st = store();
    return planMap(roleset::plan(dir, currentTemplate(), st ? st->hierarchy() : kEmpty, environment(), originOf(originUid)));
}

QVariantMap RoleSetup::planFamilySet(const QString &familyId, const QString &dir) const
{
    static const hierarchy::Hierarchy kEmpty;
    const HierarchyStore *st = store();
    const hierarchy::Hierarchy &h = st ? st->hierarchy() : kEmpty;
    const roleset::Environment env = environment();
    QVariantMap m = planMap(roleset::planFamily(familyId, dir, currentTemplate(), h, env));
    m.insert("familyId", familyId);
    m.insert("suggestedDir", roleset::familyDirectory(h, familyId, env));
    return m;
}

QVariantMap RoleSetup::planMap(const roleset::Plan &p) const
{
    const HierarchyStore *st = store();
    QVariantList sessions;
    for (const roleset::PlannedSession &s : p.sessions)
        sessions << QVariantMap{{"slot", s.slot}, {"role", hierarchy::roleKey(s.role)},
                                {"roleName", rolebrief::roleName(s.role)}, {"agent", s.agentId},
                                {"model", s.model}, {"extraArgs", s.extraArgs}, {"title", s.title}, {"line", s.baseLine},
                                {"skipped", s.skipped}};
    QVariantList issues;
    for (const roleset::Issue &i : p.issues)
        issues << QVariantMap{{"kind", roleset::problemKey(i.kind)}, {"slot", i.slot},
                              {"text", roleset::issueText(i)}, {"blocking", i.blocking}};
    QVariantMap origin;
    if (!p.origin.uid.isEmpty()) {
        QString label;
        if (m_sessions)
            for (const Session *s : m_sessions->sessions())
                if (s->uid() == p.origin.uid) label = tr("„%1“ (#%2)").arg(m_sessions->displayName(s), QString::number(s->id()));
        origin = {{"uid", p.origin.uid}, {"joins", p.origin.joins()}, {"text", roleset::originText(p.origin, label)}};
    }
    return QVariantMap{{"origin", origin}, {"dir", p.dir}, {"dirUnchecked", p.dirUnchecked},
                       {"dirNote", p.dirUnchecked ? roleset::uncheckedDirText() : QString()}, {"projectExists", p.projectExists}, {"name", p.name},
                       {"shortName", p.shortName}, {"family", p.familyName}, {"executable", p.executable() && st && m_sessions},
                       {"fingerprint", QString::fromLatin1(p.fingerprint())},
                       {"sessions", sessions}, {"issues", issues}};
}

QVariantMap RoleSetup::executeRoleSet(const QString &dir, const QString &fingerprint,
                                      const QString &nameIn, const QString &shortIn,
                                      const QString &familyIn, const QString &originUid)
{
    auto fail = [](const QString &why) { return QVariantMap{{"ok", false}, {"error", why}}; };
    HierarchyStore *st = store();
    if (!st || !m_sessions) return fail(tr("Der Aufbau ist nicht verfügbar."));
    roleset::Plan p = roleset::plan(dir, currentTemplate(), st->hierarchy(), environment(), originOf(originUid));
    if (QString::fromLatin1(p.fingerprint()) != fingerprint)
        return fail(tr("Seit der Anzeige hat sich etwas geändert. Bitte den Rollensatz neu ansehen."));
    if (!p.executable()) return fail(tr("Der Rollensatz lässt sich so nicht anlegen."));
    // J8: Einen Netzpfad hat der Plan nicht angefasst; jetzt hat der Mensch ausdrücklich angelegt.
    if (const roleset::Environment env = environment(); p.dirUnchecked && (!env.isDirectory || !env.isDirectory(p.dir)))
        return fail(tr("Dieses Verzeichnis gibt es nicht."));

    if (p.projectExists && !familyIn.trimmed().isEmpty()
        && familyIn.trimmed().compare(p.familyName.trimmed(), Qt::CaseInsensitive) != 0)
        return fail(tr("Das Projekt gibt es schon. Der Rollensatz ändert seine Familie nicht."));

    hierarchy::Hierarchy h = st->hierarchy();
    QString projectId = p.projectId;
    QString createdFamilyId;
    QString why;
    if (!p.projectExists) {
        hierarchy::Project pr;
        pr.id = newId();
        pr.name = nameIn.trimmed().isEmpty() ? p.name : nameIn.trimmed();
        pr.shortName = shortIn.trimmed().isEmpty() ? p.shortName : shortIn.trimmed();
        if (const QString bad = familyrules::projectNameProblem(pr.name, pr.shortName); !bad.isEmpty()) return fail(bad);
        if (pr.shortName != p.shortName) {   // die Fenster heißen nach dem Kürzel, das der Mensch wählte
            p.shortName = pr.shortName;
            roleset::nameSessions(&p, environment());
        }
        pr.dirs = p.dirs;
        if (!familyIn.trimmed().isEmpty()) {
            pr.familyId = familyrules::familyByName(h, familyIn);
            if (pr.familyId.isEmpty()) {
                pr.familyId = createdFamilyId = newId();
                if (!familyrules::create(&h, createdFamilyId, familyIn, &why)) return fail(why);
            }
        }
        if (!h.upsertProject(pr, &why)) return fail(why);
        projectId = pr.id;
    }
    return runPlan(p, h, NodeRef{NodeKind::Project, projectId}, !p.projectExists, createdFamilyId);
}

QVariantMap RoleSetup::executeFamilySet(const QString &familyId, const QString &dir, const QString &fingerprint)
{
    auto fail = [](const QString &why) { return QVariantMap{{"ok", false}, {"error", why}}; };
    HierarchyStore *st = store();
    if (!st || !m_sessions) return fail(tr("Der Aufbau ist nicht verfügbar."));
    const roleset::Environment env = environment();
    const roleset::Plan p = roleset::planFamily(familyId, dir, currentTemplate(), st->hierarchy(), env);
    if (QString::fromLatin1(p.fingerprint()) != fingerprint)
        return fail(tr("Seit der Anzeige hat sich etwas geändert. Bitte den Rollensatz neu ansehen."));
    if (!p.executable()) return fail(tr("Der Rollensatz lässt sich so nicht anlegen."));
    if (p.dirUnchecked && (!env.isDirectory || !env.isDirectory(p.dir))) return fail(tr("Dieses Verzeichnis gibt es nicht."));
    return runPlan(p, st->hierarchy(), NodeRef{NodeKind::Family, familyId}, false, {});
}

QVariantMap RoleSetup::runPlan(const roleset::Plan &p, hierarchy::Hierarchy h, const NodeRef &node, bool projectCreated,
                               const QString &createdFamilyId)
{
    auto fail = [](const QString &why) { return QVariantMap{{"ok", false}, {"error", why}}; };
    HierarchyStore *st = store();
    const hierarchy::Hierarchy snapshot = st->hierarchy();
    QString why;

    QList<int> created;
    QVariantList createdMaps;          // {id, title, role} jeder angelegten, auch der gescheiterten
    QStringList plannedUids;
    const QString joined = p.origin.joins() ? p.origin.uid : QString();
    auto rollback = [&](const QString &reason) {
        // Die Ausgangssitzung gehört wieder nirgends hin, auch wenn unten eine andere stehen bleibt.
        if (!joined.isEmpty()) h.clearMembership(joined);
        // N7 (a): JEDE angelegte Sitzung schließen (auch eine mit falscher Kennung) und jeden
        // Start-Merker räumen.
        QVariantList undone, stubborn;
        for (const QVariant &v : std::as_const(createdMaps)) {
            const int id = v.toMap().value("id").toInt();
            const int row = m_sessions->rowForId(id);
            if (row < 0) continue;
            if (m_closeForTest) m_closeForTest(row);
            else m_sessions->closeSession(row);
            if (m_sessions->sessionById(id)) stubborn << v;
            else undone << QVariantMap{{"kind", "session"}, {"id", QString::number(id)},
                                       {"name", tr("Sitzung „%1“").arg(v.toMap().value("title").toString())}};
        }
        if (!stubborn.isEmpty()) {
            // H7: Eine Sitzung läuft noch. Ohne Zugehörigkeit wäre sie frei; sie behält Rolle und
            // Projekt des Satzes, und das Ergebnis nennt beides, wie bei der Rücknahme nach Z6.
            m_sessions->setNextSessionUid(QString());
            QStringList uids = plannedUids;
            for (const QVariant &v : std::as_const(stubborn)) {
                const QString uid = m_sessions->sessionById(v.toMap().value("id").toInt())->uid();
                if (!uids.contains(uid)) uids << uid;
                if (!h.membershipOf(uid)) {
                    const auto role = hierarchy::roleFromKey(v.toMap().value("role").toString());
                    h.setMembership(Membership{uid, node, role.value_or(Role::Worker), {}});
                }
            }
            // M2: Im Aufbau steht ab jetzt nur, was bleibt, nie der ganze Satz.
            for (const QString &uid : std::as_const(plannedUids)) {
                const bool stays = std::any_of(stubborn.cbegin(), stubborn.cend(), [&](const QVariant &v) {
                    return m_sessions->sessionById(v.toMap().value("id").toInt())->uid() == uid;
                });
                if (!stays) h.clearMembership(uid);
            }
            st->replace(h);
            QVariantMap r = rollBackRoleSet(stubborn, uids, node, projectCreated, createdFamilyId, reason,
                                            joined, /*wasSaved=*/false);
            r.insert("undone", undone + r.value("undone").toList());
            r.insert("ok", false);
            refreshProposals();
            return r;
        }
        for (const QString &uid : std::as_const(plannedUids)) st->takeExpectsStartBrief(uid);
        m_sessions->setNextSessionUid(QString());
        // N7 (b): Der Bestand wird erst am Ende geschrieben. Nur wenn er sich dennoch geändert
        // hat (closeSession räumt Zugehörigkeiten), wird er zurückgesetzt; sonst schreibt der
        // Rückweg nichts und meldet keine Änderung.
        if (!(st->hierarchy() == snapshot)) st->replace(snapshot);
        // M3: Der Satz steht hier wie bei jeder anderen Rücknahme, die Dialoge ergänzen nichts.
        QVariantMap r = fail(undone.isEmpty() ? reason : reason + QLatin1Char(' ') + tr("Der Rollensatz wurde zurückgenommen."));
        r.insert("onDisk", QStringLiteral("before"));
        r.insert("rolledBack", true);
        r.insert("undone", undone);
        r.insert("remaining", QVariantList());
        r.insert("saved", true);   // der Satz stand noch nie in der Ablage
        return r;
    };

    QVariantList out;
    const int failAt = failAtForTest();
    for (const roleset::PlannedSession &ps : p.sessions) {
        if (ps.skipped) continue;
        const QString uid = newId();
        // Zugehörigkeit VOR dem Start: Der Agent verbindet sich gleich und bekommt den Brief
        // beim Verbinden (Weg 1) und beim Gesprächsbeginn (Weg 2), keine Nachricht (Weg 3).
        if (!h.setMembership(Membership{uid, node, ps.role, {}}, &why))
            return rollback(why);
        plannedUids << uid;
        st->expectStartBrief(uid);
        m_sessions->setNextSessionUid(uid);
        // Der Weg der exakten Wiederherstellung: Startzeile mit vorgegebener Kennung als
        // Startskript; QTmux erkennt den Agenten daran und vermerkt Kennung und Modell.
        const int row = m_createForTest ? m_createForTest(p.dir, ps.startLine)
                                        : m_sessions->createShellSession(p.dir, QString(), ps.startLine);
        m_sessions->setNextSessionUid(QString());
        Session *s = row >= 0 ? qobject_cast<Session *>(m_sessions->sessionAt(row)) : nullptr;
        if (s) {
            created << s->id();
            s->setTitle(ps.title);   // vor jeder Prüfung: Auch die Rücknahme nennt sie beim Titel
            createdMaps << QVariantMap{{"id", s->id()}, {"title", ps.title}, {"role", hierarchy::roleKey(ps.role)}};
        }
        if (!s || s->uid() != uid) return rollback(tr("Eine Sitzung ließ sich nicht anlegen."));
        if (!ps.ref.isEmpty()) m_sessions->setAgentSessionRef(m_sessions->rowForId(s->id()), ps.ref);
        if (!ps.model.isEmpty()) m_sessions->setAgentModel(m_sessions->rowForId(s->id()), ps.model, AgentModelSource::Chosen);
        out << QVariantMap{{"id", s->id()}, {"uid", uid}, {"title", ps.title}, {"role", hierarchy::roleKey(ps.role)}};
        if (failAt == ps.slot + 1)
            return rollback(tr("Testhilfe: Der Rollensatz scheitert absichtlich an Zeile %1.").arg(failAt));
    }
    // QTMUX-209: ohne Rolle, also auch ohne Brief; an der Sitzung selbst ändert der Lauf nichts.
    if (!joined.isEmpty() && !h.setMembership(Membership{joined, node, Role::None, {}}, &why)) return rollback(why);
    // J4: Erst gespeichert ist es gelungen; sonst nimmt sich der Lauf ganz zurück.
    if (!st->commitSetup(h, &why)) return rollback(why);
    refreshProposals();
    // N1: Das Window entsteht erst nach der Rückkehr; die Platzierung meldet `roleSetPlaced`.
    watchPlacement(created, plannedUids, node, projectCreated, createdFamilyId, out, joined);
    return QVariantMap{{"ok", true}, {"error", QString()}, {nodeField(node), node.id}, {"sessions", out},
                       {"placement", QStringLiteral("pending")}};
}

void RoleSetup::watchPlacement(const QList<int> &ids, const QStringList &uids,
                               const NodeRef &node, bool projectCreated, const QString &createdFamilyId,
                               const QVariantList &sessions, const QString &joined)
{
    struct Watch {
        QSet<int> waiting;
        bool done = false;
        QList<QMetaObject::Connection> conns;
        QTimer *timer = nullptr;
    };
    auto w = std::make_shared<Watch>();
    for (int id : ids) w->waiting.insert(id);
    auto finish = [this, w, ids, uids, node, projectCreated, createdFamilyId, sessions, joined](bool ok) {
        if (w->done) return;
        w->done = true;
        for (const auto &c : std::as_const(w->conns)) disconnect(c);
        if (w->timer) w->timer->deleteLater();
        QVariantList unplaced, closed;
        for (int id : std::as_const(w->waiting)) unplaced << id;
        // Z6: was der Mensch inzwischen geschlossen hat, vor jeder Rücknahme festgehalten.
        for (int id : ids)
            if (!m_sessions || m_sessions->rowForId(id) < 0) closed << id;
        QVariantMap r{{"ok", ok}, {nodeField(node), node.id}, {"sessions", sessions}, {"unplaced", unplaced},
                      {"closed", closed}, {"rolledBack", false}, {"error", QString()}};
        if (!ok) {
            const QVariantMap back = rollBackRoleSet(sessions, uids, node, projectCreated, createdFamilyId,
                                                     tr("Eine Sitzung bekam kein Fenster."), joined);
            for (auto it = back.cbegin(); it != back.cend(); ++it) r.insert(it.key(), it.value());
            refreshProposals();
        }
        emit roleSetPlaced(r);
    };
    QHash<int, QString> names;
    for (const QVariant &v : sessions) names.insert(v.toMap().value("id").toInt(), v.toMap().value("title").toString());
    // Prüft eine Sitzung; hat sie ein Window, heißt es nach der Rolle. Der Titel der Sitzung wechselt
    // mit dem Agenten; der Name des Fensters bleibt, auch über einen Neustart, bis der Mensch ihn
    // ändert. Eine Gruppe bekommt es nicht: Im Projekt gibt es keine (QTMUX-168).
    auto check = [this, w, names, finish](int id) {
        if (w->done || !w->waiting.contains(id)) return;
        Session *s = m_sessions ? m_sessions->sessionById(id) : nullptr;
        if (!s) {
            // Z6: Der Mensch hat sie geschlossen. Das ist kein Zeitablauf; der Rest bleibt.
            w->waiting.remove(id);
            if (w->waiting.isEmpty()) finish(true);
            return;
        }
        if (s->windowId() < 0) return;
        if (Window *win = m_windows ? m_windows->windowById(s->windowId()) : nullptr; win && win->name().isEmpty())
            win->setName(names.value(id));
        w->waiting.remove(id);
        if (w->waiting.isEmpty()) finish(true);
    };
    for (int id : ids) {
        Session *s = m_sessions ? m_sessions->sessionById(id) : nullptr;
        if (!s) continue;
        w->conns << connect(s, &Session::windowIdChanged, this, [check, id] { check(id); });
    }
    if (m_sessions)
        w->conns << connect(m_sessions, &QAbstractItemModel::rowsRemoved, this, [ids, check] {
            for (int id : ids) check(id);
        });
    w->timer = new QTimer(this);
    w->timer->setSingleShot(true);
    connect(w->timer, &QTimer::timeout, this, [finish] { finish(false); });
    w->timer->start(m_placementTimeoutMs);
    // Schon platzierte Sitzungen (oder keine) nach der Rückkehr melden, nie davor: Wer das
    // Ergebnis abwartet, verbindet sich erst nach `executeRoleSet` mit dem Signal.
    QTimer::singleShot(0, this, [ids, check, w, finish] {
        for (int id : ids) check(id);
        if (w->waiting.isEmpty()) finish(true);
    });
}

QVariantMap RoleSetup::rollBackRoleSet(const QVariantList &sessions, const QStringList &uids, const NodeRef &node,
                                      bool projectCreated, const QString &createdFamilyId, const QString &reason,
                                      const QString &joined, bool wasSaved)
{
    // Z3 (Annahme, Owner-Frage): nichts halb stehen lassen. Zurück nimmt der Lauf nur, was ER
    // angelegt hat; was der Mensch inzwischen dazugetan hat, bleibt. Z6: Danach wird nachgesehen,
    // was wirklich fort ist; gemeldet wird das, nicht die Absicht.
    QVariantList undone, remaining;
    QStringList names;
    const auto entry = [](const char *kind, const QString &id, const QString &name) {
        return QVariantMap{{"kind", QString::fromLatin1(kind)}, {"id", id}, {"name", name}};
    };
    const auto remains = [&](const char *kind, const QString &id, const QString &name) {
        remaining << entry(kind, id, name);
        names << name;
    };
    QSet<QString> stillRunning;
    if (m_sessions) {
        for (const QVariant &v : sessions) {
            const int id = v.toMap().value("id").toInt();
            const int row = m_sessions->rowForId(id);
            if (row < 0) continue;   // hat der Mensch geschlossen (`closed`)
            // Der Name von jetzt: Der Mensch kann umbenannt haben.
            const QString title = m_sessions->displayName(m_sessions->sessionById(id));
            const QString name = title.isEmpty() ? v.toMap().value("title").toString() : title;
            if (m_closeForTest) m_closeForTest(row);
            else m_sessions->closeSession(row);
            if (const Session *s = m_sessions->sessionById(id)) {
                stillRunning.insert(s->uid());
                remains("session", QString::number(id), tr("Sitzung „%1“").arg(name));
            } else {
                undone << entry("session", QString::number(id), tr("Sitzung „%1“").arg(name));
            }
        }
    }
    bool kept = false, saved = true;
    if (HierarchyStore *st = store()) {
        const QString projectId = projectCreated ? node.id : QString();
        hierarchy::Hierarchy h = st->hierarchy();
        const hierarchy::Hierarchy before = h;
        for (const QString &uid : uids) {
            // Eine Sitzung, die noch läuft, behält ihren Platz: ohne ihn wäre sie frei.
            if (stillRunning.contains(uid)) continue;
            st->takeExpectsStartBrief(uid);
            if (const auto m = h.membershipOf(uid); m && m->node == node) h.clearMembership(uid);
        }
        // Hat der Mensch ihr inzwischen eine Rolle gegeben oder sie verschoben, gilt das.
        if (const auto m = h.membershipOf(joined); m && m->node == node && m->role == Role::None) h.clearMembership(joined);
        if (projectCreated && h.project(projectId) && h.sessionsOf(node).isEmpty()) h.removeProject(projectId);
        // Auch die Familie, die dieser Lauf angelegt hat, wenn sie noch leer ist.
        if (!createdFamilyId.isEmpty() && h.family(createdFamilyId)
            && h.sessionsOf(NodeRef{NodeKind::Family, createdFamilyId}).isEmpty()
            && std::none_of(h.projects().cbegin(), h.projects().cend(),
                            [&](const hierarchy::Project &x) { return x.familyId == createdFamilyId; }))
            h.removeFamily(createdFamilyId);
        if (!(h == st->hierarchy())) st->replace(h);
        // Gleich schreiben: Der angelegte Stand kann schon auf der Platte sein, und ein
        // gescheitertes Schreiben brächte ihn beim nächsten Start zurück. Einen Bestand, den QTmux
        // gar nicht schreiben darf, hat auch das Anlegen nicht erreicht.
        saved = !st->writable() || st->saveNow();
        // War es der erste Aufbau, steht auch die Stufe der Rechte wieder wie vorher.
        if (wasSaved) st->revertFirstSetup();
        const hierarchy::Hierarchy &now = st->hierarchy();
        if (projectCreated)
            if (const hierarchy::Project *p = before.project(projectId)) {
                const QString name = tr("Projekt „%1“").arg(p->name);
                kept = now.project(projectId) != nullptr;
                if (kept) remains("project", projectId, name);
                else undone << entry("project", projectId, name);
            }
        if (!createdFamilyId.isEmpty())
            if (const hierarchy::Family *f = before.family(createdFamilyId)) {
                const QString name = tr("Familie „%1“").arg(f->name);
                if (now.family(createdFamilyId)) remains("family", createdFamilyId, name);
                else undone << entry("family", createdFamilyId, name);
            }
    }
    QString text = reason;
    text += QLatin1Char(' ');
    text += remaining.isEmpty() ? tr("Der Rollensatz wurde zurückgenommen.")
                                : tr("Der Rollensatz wurde nur zum Teil zurückgenommen. Es bleiben: %1.")
                                      .arg(names.join(QStringLiteral(", ")));
    // M2: Was auf der Platte steht, hängt davon ab, ob der Satz je gespeichert war.
    if (!saved)
        text += QLatin1Char(' ')
                + (wasSaved ? tr("Die Rücknahme ließ sich nicht speichern; nach einem Neustart kann der alte Stand wieder da sein.")
                            : tr("Das ließ sich nicht speichern: Gespeichert ist der Stand von vorher, nach einem Neustart "
                                 "fehlt, was hier geblieben ist."));
    return QVariantMap{{"rolledBack", remaining.isEmpty() && saved}, {"undone", undone}, {"remaining", remaining}, {"saved", saved},
                       {"onDisk", saved ? QStringLiteral("current") : wasSaved ? QStringLiteral("role-set") : QStringLiteral("before")},
                       {"projectKept", kept}, {"error", text}};
}

QString RoleSetup::roleBriefState(int row) const
{
    const HierarchyStore *st = store();
    Session *s = m_sessions && row >= 0 ? qobject_cast<Session *>(m_sessions->sessionAt(row)) : nullptr;
    if (!st || !s) return rolebrief::stateKey(rolebrief::State::None);
    // N9: gegen die Grundlage ohne Laufzeit, wie der Server.
    return rolebrief::stateKey(st->briefState(s->uid()));
}

}  // namespace qtmux
