#include "RoleOverview.h"
#include "Revision.h"
#include "MembershipInfo.h"

#include "FamilyRules.h"
#include "HierarchyStore.h"
#include "RoleAccess.h"
#include "RoleBrief.h"
#include "Session.h"
#include "TaskBookStore.h"

#include <QUuid>
#include <QJsonObject>
#include <QTimer>
#include <QSet>

#include <algorithm>

namespace qtmux {

using hierarchy::Finding;
using hierarchy::Hierarchy;
using hierarchy::Membership;
using hierarchy::NodeKind;
using hierarchy::NodeRef;
using hierarchy::Project;
using hierarchy::Role;

namespace {

QString nodeKindKey(NodeKind k) { return k == NodeKind::Family ? QStringLiteral("family") : QStringLiteral("project"); }

std::optional<NodeRef> nodeFrom(const QString &kind, const QString &id)
{
    if (kind == QLatin1String("project")) return NodeRef{NodeKind::Project, id};
    if (kind == QLatin1String("family")) return NodeRef{NodeKind::Family, id};
    return std::nullopt;   // „none“ und Leeres: keine Zugehörigkeit
}

std::optional<Role> roleFrom(const QString &key)
{
    if (key.isEmpty()) return Role::None;
    return hierarchy::roleFromKey(key);
}

// Ist `f` neu gegenüber `before`? Befunde, die Sitzungen nennen, gelten als vorhanden, wenn es
// vorher einen gleicher Art am gleichen Knoten gab, der mindestens dieselben Sitzungen nannte:
// So sperrt ein Befund, den es schon gibt, nicht seine Behebung (eine Sitzung weniger), wohl
// aber jede Verschlimmerung (eine Sitzung mehr).
bool isNew(const Finding &f, const QList<Finding> &before)
{
    for (const Finding &b : before) {
        if (b.kind != f.kind || !(b.node == f.node)) continue;
        if (f.sessionUids.isEmpty() && b.sessionUids.isEmpty()) {
            if (b.detail == f.detail && b.projectIds == f.projectIds) return false;
            continue;
        }
        bool covered = true;
        for (const QString &u : f.sessionUids)
            if (!b.sessionUids.contains(u)) { covered = false; break; }
        if (covered) return false;
    }
    return true;
}

}  // namespace

RoleOverview::RoleOverview(QObject *parent) : QObject(parent)
{
    connectStore();
}

HierarchyStore *RoleOverview::store() const
{
    return m_storeForTest ? m_storeForTest : HierarchyStore::instance();
}
TaskBookStore *RoleOverview::book() const { return m_bookForTest ? m_bookForTest : TaskBookStore::instance(); }

void RoleOverview::setStoreForTest(HierarchyStore *s)
{
    m_storeForTest = s;
    connectStore();
    bump();
}

void RoleOverview::connectStore()
{
    HierarchyStore *st = store();
    if (st == m_connected) return;
    if (m_connected) disconnect(m_connected, nullptr, this, nullptr);
    m_connected = st;
    m_canonical.clear();
    if (!st) return;
    connect(st, &HierarchyStore::changed, this, [this] { m_canonical.clear(); });
    connect(st, &HierarchyStore::changed, this, &RoleOverview::bump);
    connect(st, &HierarchyStore::briefStateChanged, this, &RoleOverview::bump);
}

void RoleOverview::bump()
{
    m_dirty = true;
    if (!m_active || m_pending) return;
    m_pending = true;
    QTimer::singleShot(0, this, [this] { flush(); });
}

void RoleOverview::flush()
{
    m_pending = false;
    if (!m_dirty || !m_active) return;
    m_dirty = false;
    m_revision = nextRevision(m_revision);
    emit changed();
}

void RoleOverview::setActive(bool on)
{
    if (m_active == on) return;
    m_active = on;
    emit activeChanged();
    // Beim Einschalten sofort, damit Übersicht bzw. Dialog den Stand des Augenblicks zeigen.
    if (on && m_dirty) flush();
}

bool RoleOverview::namesChanged(int first, int last)
{
    bool any = false;
    const QList<Session *> all = liveSessions();
    QSet<const Session *> rows;
    QSet<int> windows;
    for (int r = qMax(0, first); first >= 0 && r <= last && r < all.size(); ++r) {
        rows.insert(all.at(r));
        if (all.at(r)->windowId() >= 0) windows.insert(all.at(r)->windowId());
    }
    for (const Session *s : all) {
        if (first >= 0 && !rows.contains(s) && !windows.contains(s->windowId())) continue;
        const QString n = m_sessions->displayName(s);
        auto it = m_names.find(s->uid());
        if (it == m_names.end()) { m_names.insert(s->uid(), n); any = true; continue; }
        if (*it != n) { *it = n; any = true; }
    }
    return any;
}

void RoleOverview::setSessions(SessionModel *m)
{
    if (m_sessions == m) return;
    if (m_sessions) disconnect(m_sessions, nullptr, this, nullptr);
    m_sessions = m;
    if (m) {
        connect(m, &QAbstractItemModel::rowsInserted, this,
                [this] {
                    namesChanged();   // die neuen merken
                    bump();
                });
        connect(m, &QAbstractItemModel::rowsRemoved, this, &RoleOverview::bump);
        connect(m, &QAbstractItemModel::modelReset, this, [this] {
            m_names.clear();
            namesChanged();
            bump();
        });
        connect(m, &QAbstractItemModel::dataChanged, this,
                [this](const QModelIndex &tl, const QModelIndex &br, const QList<int> &roles) {
                    // Nur der Name geht in die Übersicht ein (die Nummer ändert sich nie).
                    // SessionModel meldet TitleRole bei JEDEM Zustandswechsel mit; gezählt wird
                    // darum nur ein wirklich anderer Name.
                    if (!roles.isEmpty() && !roles.contains(SessionModel::TitleRole)) return;
                    if (namesChanged(tl.row(), br.row())) bump();
                });
        connect(m, &SessionModel::displayNamesChanged, this, [this] { if (namesChanged()) bump(); });
    }
    m_names.clear();
    namesChanged();
    connectStore();
    emit sessionsChanged();
    bump();
}

bool RoleOverview::hasStructure() const
{
    const HierarchyStore *st = store();
    return st && (!st->hierarchy().projects().isEmpty() || !st->hierarchy().families().isEmpty());
}

QList<Session *> RoleOverview::liveSessions() const
{
    QList<Session *> out;
    if (!m_sessions) return out;
    for (int r = 0; r < m_sessions->rowCount(); ++r)
        if (auto *s = qobject_cast<Session *>(m_sessions->sessionAt(r))) out << s;
    return out;
}

Session *RoleOverview::live(const QString &uid) const
{
    if (uid.isEmpty()) return nullptr;
    for (Session *s : liveSessions())
        if (s->uid() == uid) return s;
    return nullptr;
}

QString RoleOverview::labelOf(const QString &uid) const
{
    if (Session *s = live(uid)) return tr("%1 (#%2)").arg(m_sessions->displayName(s), QString::number(s->id()));
    return tr("Sitzung läuft nicht");
}

QString RoleOverview::roleName(const QString &role) const
{
    for (Role r : {Role::MetaCoordinator, Role::Coordinator, Role::Worker, Role::Reviewer, Role::Tester})
        if (hierarchy::roleKey(r) == role) return membershipinfo::roleName(r);
    return tr("ohne Rolle");
}

QString RoleOverview::nodeName(const Hierarchy &h, const NodeRef &n) const
{
    if (n.kind == NodeKind::Project) {
        if (const Project *p = h.project(n.id)) return p->name;
    } else if (const hierarchy::Family *f = h.family(n.id)) {
        return f->name;
    }
    return n.id;
}

QVariantMap RoleOverview::sessionEntry(const QString &uid, const Membership *m) const
{
    Session *s = live(uid);
    const HierarchyStore *st = store();
    // Rolle und Platz aus der EINEN Lesart, die auch Seitenleiste und Flyout nehmen.
    const QVariantMap place = m && st ? membershipinfo::entry(st->hierarchy(), uid) : QVariantMap();
    const QString role = place.value(QStringLiteral("role"), QStringLiteral("none")).toString();
    return QVariantMap{
        {QStringLiteral("uid"), uid},
        {QStringLiteral("id"), s ? s->id() : -1},
        {QStringLiteral("title"), s ? m_sessions->displayName(s) : tr("Sitzung läuft nicht")},
        {QStringLiteral("label"), labelOf(uid)},
        {QStringLiteral("role"), role},
        {QStringLiteral("roleName"), roleName(role)},
        {QStringLiteral("running"), s != nullptr},
        {QStringLiteral("briefState"),
         st ? rolebrief::stateKey(st->briefState(uid)) : QStringLiteral("none")},
        {QStringLiteral("reviewProfile"), m ? m->reviewProfile : QString()},
        {QStringLiteral("nodeKind"), place.value(QStringLiteral("nodeKind"), QStringLiteral("none"))},
        {QStringLiteral("nodeId"), place.value(QStringLiteral("nodeId"), QString())},
    };
}

QVariantMap RoleOverview::session(const QString &uid) const
{
    const HierarchyStore *st = store();
    std::optional<Membership> m;
    if (st) m = st->hierarchy().membershipOf(uid);
    if (!m && !live(uid)) return {};
    return sessionEntry(uid, m ? &*m : nullptr);
}

QString RoleOverview::uidForId(int sessionId) const
{
    for (Session *s : liveSessions())
        if (s->id() == sessionId) return s->uid();
    return {};
}

QString RoleOverview::findingText(const Hierarchy &h, const Finding &f, const QString &uid,
                                  bool asDrop) const
{
    using FK = Finding::Kind;
    // Der andere Inhaber (bei mehrfach besetzten Stellen): erste genannte Sitzung, die nicht
    // die betroffene ist.
    QString other;
    for (const QString &u : f.sessionUids)
        if (u != uid) { other = u; break; }
    const Session *os = live(other);
    const QString otherNr = os ? QStringLiteral("#%1").arg(os->id()) : tr("läuft nicht");
    const QString node = nodeName(h, f.node);
    switch (f.kind) {
    case FK::SeveralCoordinators:
        return asDrop ? tr("Nicht möglich: „%1“ hat schon einen Coordinator (%2).").arg(node, otherNr)
                      : tr("Projekt hat schon einen (%1)").arg(otherNr);
    case FK::SeveralMetaCoordinators:
        return asDrop ? tr("Nicht möglich: „%1“ hat schon einen Meta-Coordinator (%2).").arg(node, otherNr)
                      : tr("Familie hat schon einen (%1)").arg(otherNr);
    case FK::MisplacedRole: {
        const std::optional<Membership> m = h.membershipOf(uid);
        const bool wantsFamily = m && hierarchy::traits(m->role).atFamily
                                 && !hierarchy::traits(m->role).atProject;
        if (asDrop)
            return wantsFamily ? tr("Nicht möglich: Ein %1 gehört an eine Familie.").arg(roleName(hierarchy::roleKey(m->role)))
                               : tr("Nicht möglich: Ein %1 gehört an ein Projekt.").arg(roleName(m ? hierarchy::roleKey(m->role) : QString()));
        return wantsFamily ? tr("nur an einer Familie") : tr("nur an einem Projekt");
    }
    case FK::TooManySessions: {
        const Project *p = h.project(f.node.id);
        const int max = p ? p->maxSessions : 0;
        return asDrop ? tr("Nicht möglich: „%1“ hat schon %2 Sitzungen, mehr erlaubt das Projekt nicht.").arg(node).arg(max)
                      : tr("Höchstzahl erreicht (%1)").arg(max);
    }
    case FK::UnknownReviewProfile:
        return tr("Prüfprofil „%1“ gibt es in „%2“ nicht").arg(f.detail, node);
    case FK::UnknownNode:
        return tr("Diesen Knoten gibt es nicht.");
    default:
        return tr("Der Aufbau hätte danach einen Befund.");
    }
}

QString RoleOverview::probe(const Hierarchy &h, const QString &uid,
                            const std::optional<NodeRef> &node, Role role,
                            const QString &reviewProfile, bool asDrop) const
{
    if (!node && role != Role::None) return tr("nur mit Projekt oder Familie");
    if (node && !h.hasNode(*node)) return tr("Diesen Knoten gibt es nicht.");
    Hierarchy trial = h;
    QString why;
    if (node) {
        if (!trial.setMembership({uid, *node, role, role == Role::Reviewer ? reviewProfile : QString()}, &why))
            return why;
    } else {
        trial.clearMembership(uid);
    }
    // Verzeichnisse lexikalisch: Die Probe vergleicht nur Zugehörigkeiten, vorher und nachher
    // gleich bereitet; die Platte braucht es dafür nicht.
    const QList<Finding> before = h.check(hierarchy::lexicalNormalizer);
    for (const Finding &f : trial.check(hierarchy::lexicalNormalizer))
        if (isNew(f, before)) return findingText(trial, f, uid, asDrop);
    return {};
}

QVariantList RoleOverview::roleOptions(const QString &uid, const QString &nodeKind,
                                       const QString &nodeId) const
{
    QVariantList out;
    const HierarchyStore *st = store();
    const std::optional<NodeRef> node = nodeFrom(nodeKind, nodeId);
    QList<Role> roles = hierarchy::allRoles();
    roles.removeAll(Role::None);
    roles.append(Role::None);   // „ohne Rolle“ zuletzt, wie im Entwurf
    for (const Role r : roles) {
        const QString key = hierarchy::roleKey(r);
        QString reason;
        if (!st) reason = tr("Der Aufbau ist nicht geladen.");
        else {
            // Bei einem Reviewer zählt das bisherige Prüfprofil, sofern es am Ziel gilt.
            QString profile;
            if (r == Role::Reviewer) {
                const auto m = st->hierarchy().membershipOf(uid);
                if (m && reviewProfiles(nodeKind, nodeId).contains(m->reviewProfile))
                    profile = m->reviewProfile;
            }
            reason = probe(st->hierarchy(), uid, node, r, profile, false);
        }
        out << QVariantMap{{QStringLiteral("role"), key},
                           {QStringLiteral("name"), roleName(key)},
                           {QStringLiteral("allowed"), reason.isEmpty()},
                           {QStringLiteral("reason"), reason}};
    }
    return out;
}

QVariantMap RoleOverview::dropCheck(const QString &uid, const QString &nodeKind,
                                    const QString &nodeId, const QString &role) const
{
    const HierarchyStore *st = store();
    if (!st) return {{QStringLiteral("allowed"), false}, {QStringLiteral("text"), tr("Der Aufbau ist nicht geladen.")}};
    const Hierarchy &h = st->hierarchy();
    const std::optional<Membership> m = h.membershipOf(uid);
    std::optional<NodeRef> node;
    if (nodeKind.isEmpty()) {
        if (m) node = m->node;
    } else {
        node = nodeFrom(nodeKind, nodeId);
    }
    std::optional<Role> r = role.isEmpty() ? std::optional<Role>(m ? m->role : Role::None)
                                           : roleFrom(role);
    if (!r) return {{QStringLiteral("allowed"), false}, {QStringLiteral("text"), tr("Unbekannte Rolle.")}};
    // Ohne Knoten bleibt nur „ohne Rolle“.
    if (!node) {
        if (!role.isEmpty() && *r != Role::None)
            return {{QStringLiteral("allowed"), false},
                    {QStringLiteral("text"), tr("Nicht möglich: Die Sitzung gehört zu keinem Projekt.")}};
        r = Role::None;
    }
    QString profile = (m && *r == Role::Reviewer) ? m->reviewProfile : QString();
    if (node && !reviewProfiles(nodeKindKey(node->kind), node->id).contains(profile)) profile.clear();
    const QString why = probe(h, uid, node, *r, profile, true);
    if (!why.isEmpty()) {
        // Nachbesserung P10: Eine Sitzung (ohne vorgegebene Rolle) auf einen Knoten, an dem ihre
        // bisherige Rolle nicht geht (Coordinator auf ein Projekt mit Coordinator): Geht sie
        // dort ohne Rolle, ist das Ziel nicht gesperrt, sondern das Ablegen öffnet den Dialog
        // mit dem Ziel vorbelegt und ohne Rolle (`chooseRole`).
        if (role.isEmpty() && !nodeKind.isEmpty() && node && *r != Role::None
            && probe(h, uid, node, Role::None, QString(), true).isEmpty())
            return {{QStringLiteral("allowed"), true},
                    {QStringLiteral("chooseRole"), true},
                    {QStringLiteral("text"),
                     tr("Loslassen: in „%1“ aufnehmen, andere Rolle wählen …").arg(nodeName(h, *node))}};
        return {{QStringLiteral("allowed"), false}, {QStringLiteral("text"), why}};
    }
    QString text;
    if (!node)
        text = tr("Loslassen: aus dem Projekt nehmen …");
    else if (!role.isEmpty() && !nodeKind.isEmpty())
        text = tr("Loslassen: in „%1“ als %2 aufnehmen …").arg(nodeName(h, *node), roleName(role));
    else if (!role.isEmpty())
        text = tr("Loslassen: Rolle %1 wählen …").arg(roleName(role));
    else
        text = tr("Loslassen: in „%1“ aufnehmen, Rolle wählen …").arg(nodeName(h, *node));
    return {{QStringLiteral("allowed"), true}, {QStringLiteral("text"), text}};
}

QStringList RoleOverview::capabilities(const QString &uid, const QString &nodeKind,
                                       const QString &nodeId, const QString &role) const
{
    return capabilityLines(uid, nodeKind, nodeId, role, [this](const QString &u) { return labelOf(u); });
}

QStringList RoleOverview::capabilityState(const QString &uid, const QString &nodeKind,
                                          const QString &nodeId, const QString &role) const
{
    return capabilityLines(uid, nodeKind, nodeId, role, [](const QString &u) { return u; });
}

QStringList RoleOverview::capabilityLines(const QString &uid, const QString &nodeKind, const QString &nodeId,
                                          const QString &role, const std::function<QString(const QString &)> &nameOf) const
{
    const std::optional<Role> r = roleFrom(role);
    if (!r || *r == Role::None) return {tr("Eine Sitzung wie bisher.")};
    const HierarchyStore *st = store();
    const std::optional<NodeRef> node = nodeFrom(nodeKind, nodeId);
    if (!st || !node) return {};
    Hierarchy trial = st->hierarchy();
    if (!trial.setMembership({uid, *node, *r, QString()})) return {};
    const roleaccess::Caller me = roleaccess::Caller::session(uid);
    const QJsonObject who = roleaccess::whoAmI(trial, me);
    const QJsonObject rights = who.value(QStringLiteral("rights")).toObject();
    auto right = [&](const char *action, const char *scope) {
        return rights.value(QLatin1String(action)).toObject().value(QLatin1String(scope)).toString();
    };
    const bool atFamily = node->kind == NodeKind::Family;
    const QString ownNode = atFamily ? tr("die Sitzungen der Familie") : tr("die Sitzungen des Projekts");
    const QString partNode = atFamily ? tr("einen Teil der Sitzungen der Familie")
                                      : tr("einen Teil der Sitzungen des Projekts");
    const QString others = atFamily ? tr("die Sitzungen der Projekte darin") : tr("weitere Sitzungen");
    // `whoAmI` fasst alles außerhalb des eigenen Platzes zu einem „einen Teil“ zusammen. Ob ein Worker in
    // einem Projekt der Familie dazugehört, sagt erst die Regel selbst, an einer Probe (QTMUX-168).
    const auto reachesWorkers = [&](roleaccess::Action action) {
        Hierarchy probe = trial;
        hierarchy::Project p;
        p.id = p.name = QUuid::createUuid().toString(QUuid::WithoutBraces);
        p.familyId = node->id;
        const QString worker = QUuid::createUuid().toString(QUuid::WithoutBraces);
        return probe.upsertProject(p) && probe.setMembership({worker, {NodeKind::Project, p.id}, Role::Worker, {}})
            && roleaccess::decide(probe, me, action, roleaccess::Target::session(worker)).allowed;
    };

    QStringList superiors;
    for (const QString &u : roleaccess::reportTargets(trial, uid)) superiors << nameOf(u);

    QStringList out;
    // Der Satz des Entwurfs (Texttabelle „Was darf“).
    switch (*r) {
    case Role::MetaCoordinator:
        out << tr("Hält die Projekte der Familie auf gleichem Stand. Sieht und liest alles in der Familie, weist nur Coordinators an und gibt Auslieferungen frei.");
        break;
    case Role::Coordinator:
        out << tr("Führt das Projekt. Erschafft, startet, stoppt und löscht Sitzungen des Projekts und vergibt Aufträge.");
        break;
    case Role::Worker:
        out << (superiors.isEmpty()
                    ? tr("Setzt einen Auftrag um und steuert nur sich selbst. Meldet an Sie. Erschafft, startet und stoppt keine Sitzungen.")
                    : tr("Setzt einen Auftrag um und steuert nur sich selbst. Meldet an %1. Erschafft, startet und stoppt keine Sitzungen.")
                          .arg(superiors.join(QStringLiteral(", "))));
        break;
    case Role::Reviewer:
        out << tr("Prüft gegen das Prüfprofil. Liest Sitzungen und Aufträge, schreibt Befunde und ein Urteil. Ändern ist Sache des Workers.");
        break;
    case Role::Tester:
        out << tr("Prüft, ob es läuft. Liest Sitzungen und Aufträge, schreibt Befunde und ein Urteil. Ändern ist Sache des Workers.");
        break;
    case Role::None:
        break;
    }
    // Abgeleitet aus der Rechte-Regel.
    auto scopes = [&](const char *action, roleaccess::Action rule) {
        QStringList parts;
        if (right(action, "self") == QLatin1String("yes")) parts << tr("sich selbst");
        const QString n = right(action, "node");
        if (n == QLatin1String("yes")) parts << ownNode;
        else if (n == QLatin1String("some")) parts << partNode;
        const QString o = right(action, "other");
        if (o == QLatin1String("yes") || o == QLatin1String("some"))
            parts << (!atFamily || reachesWorkers(rule) ? others : tr("die Coordinators der Projekte darin"));
        return parts;
    };
    const QStringList sees = scopes("read-screen", roleaccess::Action::ReadScreen);
    if (!sees.isEmpty()) out << tr("Sieht und liest: %1").arg(sees.join(QStringLiteral(", ")));
    const QStringList steers = scopes("send-input", roleaccess::Action::SendInput);
    out << (steers.isEmpty() ? tr("Steuert: nichts") : tr("Steuert: %1").arg(steers.join(QStringLiteral(", "))));
    const QString create = right("create-session", "node");
    out << (create == QLatin1String("yes") ? tr("Erschafft Sitzungen: ja, an diesem Platz")
                                           : tr("Erschafft Sitzungen: nein"));
    out << (superiors.isEmpty() ? tr("Meldet an: Sie") : tr("Meldet an: %1").arg(superiors.join(QStringLiteral(", "))));
    if (right("change-structure", "general") == QLatin1String("no") && right("focus", "general") == QLatin1String("no"))
        out << tr("Aufbau und Fokus ändern nur Sie.");
    return out;
}

QVariantList RoleOverview::nodeChoices() const
{
    QVariantList out;
    out << QVariantMap{{QStringLiteral("kind"), QStringLiteral("none")}, {QStringLiteral("id"), QString()},
                       {QStringLiteral("label"), tr("Kein Projekt")}};
    const HierarchyStore *st = store();
    if (!st) return out;
    const Hierarchy &h = st->hierarchy();
    for (const Project &p : h.projects()) {
        const hierarchy::Family *f = p.familyId.isEmpty() ? nullptr : h.family(p.familyId);
        out << QVariantMap{{QStringLiteral("kind"), QStringLiteral("project")}, {QStringLiteral("id"), p.id},
                           {QStringLiteral("label"), f ? tr("%1 (%2)").arg(p.name, f->name) : p.name}};
    }
    for (const hierarchy::Family &f : h.families())
        out << QVariantMap{{QStringLiteral("kind"), QStringLiteral("family")}, {QStringLiteral("id"), f.id},
                           {QStringLiteral("label"), tr("Familie %1").arg(f.name)}};
    return out;
}

QStringList RoleOverview::reviewProfiles(const QString &nodeKind, const QString &nodeId) const
{
    const HierarchyStore *st = store();
    if (!st) return {};
    const Hierarchy &h = st->hierarchy();
    QStringList out;
    if (nodeKind == QLatin1String("project")) {
        if (const Project *p = h.project(nodeId)) out = p->reviewProfiles;
    } else if (nodeKind == QLatin1String("family")) {
        for (const Project &p : h.projects())
            if (p.familyId == nodeId)
                for (const QString &x : p.reviewProfiles)
                    if (!out.contains(x)) out << x;
    }
    out.prepend(QString());   // leer = ohne Prüfprofil (jedes Review-Tor ohne Profil)
    return out;
}

QVariantList RoleOverview::sessionsWithoutRole(const QString &projectId) const
{
    const HierarchyStore *st = store();
    if (!st || !st->hierarchy().project(projectId)) return {};
    const Hierarchy &h = st->hierarchy();
    const auto disk = [this](const QString &path) {
        const auto it = m_canonical.constFind(path);
        if (it != m_canonical.constEnd()) return *it;
        ++m_diskLookups;
        return *m_canonical.insert(path, hierarchy::diskNormalizer(path));
    };
    QVariantList here, elsewhere;
    for (Session *s : liveSessions()) {
        const auto m = h.membershipOf(s->uid());
        const bool member = m && m->node == NodeRef{NodeKind::Project, projectId};
        // Wer anderswo hingehört, gehört dorthin, auch ohne Rolle.
        if (m && (m->role != Role::None || !member)) continue;
        const QString dir = s->workingDirectoryIsRemote() ? QString() : s->workingDirectory();
        const bool inside = member || (!dir.isEmpty() && h.projectForDirectory(dir, disk) == projectId);
        (inside ? here : elsewhere) << QVariantMap{{QStringLiteral("uid"), s->uid()}, {QStringLiteral("inProject"), inside}};
    }
    return here + elsewhere;
}

QVariantMap RoleOverview::structure() const
{
    QVariantMap out;
    const HierarchyStore *st = store();
    const QList<Session *> lives = liveSessions();
    QSet<QString> running;
    for (Session *s : lives) running.insert(s->uid());
    if (!st) {
        QVariantList un;
        for (Session *s : lives) un << sessionEntry(s->uid(), nullptr);
        out.insert(QStringLiteral("unassigned"), un);
        return out;
    }
    const Hierarchy &h = st->hierarchy();
    const auto cachedDisk = [this](const QString &path) {
        const auto it = m_canonical.constFind(path);
        if (it != m_canonical.constEnd()) return *it;
        ++m_diskLookups;
        const QString c = hierarchy::diskNormalizer(path);
        m_canonical.insert(path, c);
        return c;
    };
    const QList<Finding> findings = h.check(cachedDisk,
                                            [&running](const QString &u) { return running.contains(u); });

    // Reihenfolge innerhalb einer Gruppe: laufende nach Nummer, dann nicht laufende nach Kennung.
    auto sorted = [&](QStringList uids) {
        std::sort(uids.begin(), uids.end(), [&](const QString &a, const QString &b) {
            const Session *sa = live(a), *sb = live(b);
            if (sa && sb) return sa->id() < sb->id();
            if (sa != sb) return sa != nullptr;
            return a < b;
        });
        return uids;
    };
    auto entries = [&](const QStringList &uids) {
        QVariantList l;
        for (const QString &u : sorted(uids)) {
            const auto m = h.membershipOf(u);
            l << sessionEntry(u, m ? &*m : nullptr);
        }
        return l;
    };
    auto nr = [&](const QString &u) {
        const Session *s = live(u);
        return s ? QStringLiteral("#%1").arg(s->id()) : tr("läuft nicht");
    };

    auto projectEntry = [&](const Project &p) {
        const NodeRef node{NodeKind::Project, p.id};
        const QStringList members = h.sessionsOf(node);
        QStringList coord, doers, checkers, others;
        QVariantMap counts;
        for (const QString &u : members) {
            const auto m = h.membershipOf(u);
            const Role r = m ? m->role : Role::None;
            const QString key = hierarchy::roleKey(r);
            counts.insert(key, counts.value(key).toInt() + 1);
            if (r == Role::Coordinator || r == Role::MetaCoordinator) coord << u;
            else if (r == Role::Worker) doers << u;
            else if (r == Role::Reviewer || r == Role::Tester) checkers << u;
            else others << u;
        }
        // Prüfkette: je Tor, wer darüber urteilen darf (erst im Projekt, sonst an der Familie).
        QVariantList gates;
        QString noOwn;
        const NodeRef famNode{NodeKind::Family, p.familyId};
        bool anyOwn = false;
        for (const hierarchy::Gate &g : p.gates) {
            const bool test = g.kind == hierarchy::GateKind::Test;
            const QString label = g.name;
            auto accepting = [&](const NodeRef &at) {
                QStringList l;
                for (const QString &u : h.sessionsOf(at)) {
                    const auto m = h.membershipOf(u);
                    if (m && hierarchy::gateAccepts(g, m->role, m->reviewProfile)) l << u;
                }
                return sorted(l);
            };
            QStringList who = accepting(node);
            bool fromFamily = false;
            if (who.isEmpty() && !p.familyId.isEmpty()) {
                who = accepting(famNode);
                fromFamily = !who.isEmpty();
            } else if (!who.isEmpty()) {
                anyOwn = true;
            }
            QStringList nrs;
            for (const QString &u : who) nrs << nr(u);
            if (fromFamily && noOwn.isEmpty() && checkers.isEmpty())
                noOwn = tr("Kein eigener Prüfer. %1 kommt von der Familie (%2).").arg(label, nrs.join(QStringLiteral(", ")));
            gates << QVariantMap{{QStringLiteral("key"), hierarchy::gateKey(g)},
                                 {QStringLiteral("label"), label},
                                 {QStringLiteral("role"), test ? QStringLiteral("tester") : QStringLiteral("reviewer")},
                                 {QStringLiteral("sessions"), nrs},
                                 {QStringLiteral("fromFamily"), fromFamily}};
        }
        Q_UNUSED(anyOwn);
        // Auslieferung.
        QString release;
        if (p.release == hierarchy::ReleaseRule::HumanOnly) {
            release = tr("Auslieferung: nur durch Sie");
        } else {
            QStringList approvers;
            for (const QString &c : coord)
                for (const QString &u : roleaccess::reportTargets(h, c))
                    if (!approvers.contains(labelOf(u))) approvers << labelOf(u);
            release = approvers.isEmpty() ? tr("Auslieferung: Freigabe durch Sie")
                                          : tr("Auslieferung: Freigabe durch %1").arg(approvers.join(QStringLiteral(", ")));
        }
        QVariantList pf;
        for (const Finding &f : findings) {
            const bool mine = (f.node == node) || f.projectIds.contains(p.id);
            if (!mine) continue;
            QString text;
            switch (f.kind) {
            case Finding::Kind::SeveralCoordinators: {
                QStringList l;
                for (const QString &u : f.sessionUids) l << nr(u);
                text = tr("Mehrere Coordinators: %1").arg(l.join(QStringLiteral(", ")));
                break;
            }
            case Finding::Kind::TooManySessions:
                text = tr("Mehr Sitzungen als erlaubt: %1 von höchstens %2")
                           .arg(f.sessionUids.size()).arg(p.maxSessions);
                break;
            case Finding::Kind::SharedDirectory:
                text = tr("Verzeichnis auch in einem anderen Projekt: %1").arg(f.detail);
                break;
            case Finding::Kind::MisplacedRole:
                text = tr("Rolle am falschen Platz: %1").arg(f.sessionUids.isEmpty() ? QString() : nr(f.sessionUids.first()));
                break;
            case Finding::Kind::UnknownReviewProfile:
                text = tr("Unbekanntes Prüfprofil: %1").arg(f.detail);
                break;
            case Finding::Kind::UnknownFamily:
                text = tr("Die Familie des Projekts gibt es nicht.");
                break;
            case Finding::Kind::DuplicateGate:
                text = tr("Zwei Prüfschritte heißen gleich: %1").arg(f.detail);
                break;
            case Finding::Kind::UnknownGateProfile:
                text = tr("Prüfschritt mit unbekanntem Prüfprofil: %1").arg(f.detail);
                break;
            default:
                text = tr("Befund am Aufbau");
                break;
            }
            pf << QVariantMap{{QStringLiteral("kind"), int(f.kind)}, {QStringLiteral("text"), text}};
        }
        QVariantList dirs;
        for (const hierarchy::ProjectDir &d : p.dirs)
            dirs << QVariantMap{{QStringLiteral("path"), d.path},
                                {QStringLiteral("worktree"), d.kind == hierarchy::DirKind::Worktree}};
        const hierarchy::Family *fam = p.familyId.isEmpty() ? nullptr : h.family(p.familyId);
        return QVariantMap{
            {QStringLiteral("id"), p.id},
            {QStringLiteral("name"), p.name},
            {QStringLiteral("shortName"), p.shortName},
            {QStringLiteral("familyId"), p.familyId},
            {QStringLiteral("familyName"), fam ? fam->name : QString()},
            {QStringLiteral("dirs"), dirs},
            {QStringLiteral("sessionCount"), int(members.size())},
            {QStringLiteral("maxSessions"), p.maxSessions},
            {QStringLiteral("roleCounts"), counts},
            {QStringLiteral("coordinators"), entries(coord)},
            {QStringLiteral("doers"), entries(doers)},
            {QStringLiteral("checkers"), entries(checkers)},
            {QStringLiteral("others"), entries(others)},
            {QStringLiteral("gates"), gates},
            {QStringLiteral("release"), release},
            {QStringLiteral("noOwnChecker"), noOwn},
            {QStringLiteral("findings"), pf},
        };
    };

    QVariantList families, loose;
    for (const hierarchy::Family &f : h.families()) {
        const NodeRef node{NodeKind::Family, f.id};
        QVariantList projects;
        int count = int(h.sessionsOf(node).size());
        for (const Project &p : h.projects())
            if (p.familyId == f.id) {
                projects << projectEntry(p);
                count += int(h.sessionsOf({NodeKind::Project, p.id}).size());
            }
        // Nachbesserung P10: Befunde am Familienknoten selbst (die der Projekte stehen an deren
        // Karten).
        QVariantList ff;
        for (const Finding &fi : findings) {
            if (!(fi.node == node)) continue;
            QString text;
            switch (fi.kind) {
            case Finding::Kind::SeveralMetaCoordinators: {
                QStringList l;
                for (const QString &u : fi.sessionUids) l << nr(u);
                text = tr("Mehrere Meta-Coordinatoren: %1").arg(l.join(QStringLiteral(", ")));
                break;
            }
            case Finding::Kind::MisplacedRole:
                text = tr("Rolle am falschen Platz: %1").arg(fi.sessionUids.isEmpty() ? QString() : nr(fi.sessionUids.first()));
                break;
            case Finding::Kind::UnknownReviewProfile:
                text = tr("Unbekanntes Prüfprofil: %1").arg(fi.detail);
                break;
            default:
                text = tr("Befund am Aufbau");
                break;
            }
            ff << QVariantMap{{QStringLiteral("kind"), int(fi.kind)}, {QStringLiteral("text"), text}};
        }
        families << QVariantMap{{QStringLiteral("id"), f.id},
                                {QStringLiteral("name"), f.name},
                                {QStringLiteral("findings"), ff},
                                {QStringLiteral("sessions"), entries(h.sessionsOf(node))},
                                {QStringLiteral("projects"), projects},
                                {QStringLiteral("sessionCount"), count},
                                {QStringLiteral("projectCount"), int(projects.size())}};
    }
    for (const Project &p : h.projects())
        if (p.familyId.isEmpty() || !h.family(p.familyId)) loose << projectEntry(p);

    QStringList unassigned, orphans;
    for (Session *s : lives)
        if (!h.membershipOf(s->uid())) unassigned << s->uid();
    for (const Membership &m : h.memberships())
        if (!h.hasNode(m.node)) orphans << m.sessionUid;
    out.insert(QStringLiteral("families"), families);
    out.insert(QStringLiteral("projects"), loose);
    out.insert(QStringLiteral("unassigned"), entries(unassigned));
    out.insert(QStringLiteral("orphans"), entries(orphans));
    return out;
}

QString RoleOverview::applyChange(const std::function<bool(HierarchyStore *, QString *)> &op)
{
    HierarchyStore *st = store();
    if (!st) return tr("Der Aufbau ist nicht geladen.");
    if (!st->writable())
        return tr("Der Aufbau lässt sich in dieser Sitzung nicht speichern (%1).").arg(st->status().value(QStringLiteral("message")).toString());
    QString why;
    if (!op(st, &why)) return why.isEmpty() ? tr("Die Änderung wurde nicht angenommen.") : why;
    return {};
}

QString RoleOverview::assign(const QString &uid, const QString &nodeKind, const QString &nodeId,
                             const QString &role, const QString &reviewProfile)
{
    if (uid.isEmpty()) return tr("Keine Sitzung gewählt.");
    const std::optional<Role> r = roleFrom(role);
    if (!r) return tr("Unbekannte Rolle.");
    const std::optional<NodeRef> node = nodeFrom(nodeKind, nodeId);
    const HierarchyStore *st = store();
    if (!st) return tr("Der Aufbau ist nicht geladen.");
    // Nachbesserung P5: Eine Sitzung, die nicht läuft, bekommt nur dann eine Zugehörigkeit,
    // wenn der Aufbau sie schon kennt (F18: wartet auf den Neustart). Sonst legte ein Dialog,
    // der über das Ende der Sitzung hinaus offen war, eine verwaiste Zugehörigkeit neu an.
    if (!live(uid) && !st->hierarchy().membershipOf(uid))
        return tr("Diese Sitzung läuft nicht mehr. Es wurde nichts geändert.");
    const QString profile = *r == Role::Reviewer ? reviewProfile : QString();
    if (const QString why = probe(st->hierarchy(), uid, node, *r, profile, false); !why.isEmpty())
        return why;
    return applyChange([&](HierarchyStore *s, QString *why) {
        if (!node) {
            s->clearMembership(uid);   // ohne Zugehörigkeit: nichts zu tun ist auch gelungen
            return true;
        }
        return s->setMembership({uid, *node, *r, profile}, why);
    });
}

QString RoleOverview::consequences(const QString &uid, const QString &nodeKind, const QString &nodeId,
                                   const QString &role, const QString &reviewProfile) const
{
    const HierarchyStore *st = store();
    const TaskBookStore *ts = book();
    const std::optional<Role> r = roleFrom(role);
    if (!st || !ts || !r || uid.isEmpty()) return {};
    Hierarchy after = st->hierarchy();
    if (const std::optional<NodeRef> node = nodeFrom(nodeKind, nodeId)) {
        if (!after.setMembership({uid, *node, *r, *r == Role::Reviewer ? reviewProfile : QString()})) return {};
    } else {
        after.clearMembership(uid);
    }
    const familyrules::Impact i = familyrules::impactBetween(st->hierarchy(), after, ts->book());
    QStringList lines;
    if (i.detached)
        lines << tr("Offene Aufträge, die zurückbleiben und als verwaist gelten: %1.").arg(i.detached);
    if (i.releaseChanged)
        lines << tr("Offene Aufträge, über deren Auslieferung danach jemand anderes entscheidet: %1.").arg(i.releaseChanged);
    if (i.gatesUnstaffed)
        lines << tr("Offene Aufträge mit einem Prüfschritt, für den es danach keinen Prüfer gibt: %1.").arg(i.gatesUnstaffed);
    return lines.join(QLatin1Char('\n'));
}

QString RoleOverview::stepsLeftWithoutChecker(const QString &uid, const QString &nodeKind, const QString &nodeId,
                                             const QString &role, const QString &reviewProfile) const
{
    const HierarchyStore *st = store();
    const std::optional<Role> r = roleFrom(role);
    if (!st || !r || uid.isEmpty()) return {};
    Hierarchy after = st->hierarchy();
    if (const std::optional<NodeRef> node = nodeFrom(nodeKind, nodeId)) {
        if (!after.setMembership({uid, *node, *r, *r == Role::Reviewer ? reviewProfile : QString()})) return {};
    } else {
        after.clearMembership(uid);
    }
    return familyrules::lostStepsText(after, familyrules::stepsLosingCheckers(st->hierarchy(), after));
}

QString RoleOverview::renameProject(const QString &projectId, const QString &name)
{
    const QString n = name.trimmed();
    const HierarchyStore *st = store();
    const Project *p = st ? st->hierarchy().project(projectId) : nullptr;
    if (!p) return tr("Dieses Projekt gibt es nicht.");
    if (const QString why = familyrules::projectNameProblem(n, p->shortName); !why.isEmpty()) return why;
    Project copy = *p;
    copy.name = n;
    return applyChange([&](HierarchyStore *s, QString *why) { return s->upsertProject(copy, why); });
}

QString RoleOverview::setProjectShortName(const QString &projectId, const QString &shortName)
{
    const QString k = shortName.trimmed();
    // ANNAHME (Owner-Frage im Bericht): ein bis vier Zeichen; die schmale Leiste zeigt zwei.
    if (k.isEmpty() || k.size() > 4) return tr("Das Kürzel hat ein bis vier Zeichen.");
    const HierarchyStore *st = store();
    const Project *p = st ? st->hierarchy().project(projectId) : nullptr;
    if (!p) return tr("Dieses Projekt gibt es nicht.");
    if (const QString why = familyrules::projectNameProblem(p->name, k); !why.isEmpty()) return why;
    Project copy = *p;
    copy.shortName = k;
    return applyChange([&](HierarchyStore *s, QString *why) { return s->upsertProject(copy, why); });
}

}  // namespace qtmux
