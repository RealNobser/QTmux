#include "RoleAccess.h"

#include <algorithm>

namespace qtmux::roleaccess {

using hierarchy::Membership;
using hierarchy::Project;
using hierarchy::Superior;
using hierarchy::traits;

namespace {

QString nodeKindKey(NodeKind k)
{
    return k == NodeKind::Project ? QStringLiteral("project") : QStringLiteral("family");
}

/// Hängt die Rolle an einem Knoten, den es gibt und an den sie gehört? Nur dann trägt sie
/// Rechte über die eigene Sitzung hinaus (ein Coordinator an einer Familie, ein Worker an
/// einem gelöschten Projekt verfügt nur über sich selbst; `check()` meldet beides).
bool placed(const Hierarchy &h, const Membership &m)
{
    if (!h.hasNode(m.node))
        return false;
    const auto &t = traits(m.role);
    return m.node.kind == NodeKind::Project ? t.atProject : t.atFamily;
}

/// Liegt der Knoten `node` in der Familie `familyId` (die Familie selbst oder ein Projekt
/// darin)?
bool nodeInFamily(const Hierarchy &h, const NodeRef &node, const QString &familyId)
{
    if (node.kind == NodeKind::Family)
        return node.id == familyId;
    const Project *p = h.project(node.id);
    return p && !p->familyId.isEmpty() && p->familyId == familyId;
}

/// Sehen und lesen (nur für Sitzungen MIT Rolle und fremde Ziele MIT Zugehörigkeit).
bool visible(const Hierarchy &h, const Membership &c, const Membership &t)
{
    if (!placed(h, c))
        return false;
    switch (c.role) {
    case Role::Worker:
        return false;                       // sieht nur sich selbst
    case Role::Reviewer:
    case Role::Tester:
    case Role::Coordinator:
        // VORGABE (Owner-Frage F7): Reviewer und Tester an einer FAMILIE sehen wörtlich „die
        // Sitzungen des eigenen Knotens“, also die an der Familie, nicht die ihrer Projekte.
        return t.node == c.node;
    case Role::MetaCoordinator:
        return nodeInFamily(h, t.node, c.node.id);
    case Role::None:
        break;
    }
    return false;
}

/// Steuern: Eingabe senden, schließen, umordnen, beschreiben.
bool controllable(const Hierarchy &h, const Membership &c, const Membership &t)
{
    if (!placed(h, c))
        return false;
    switch (c.role) {
    case Role::Coordinator:
        // Jede Sitzung seines Projekts, auch eine „ohne Rolle“ dort und (Befund in `check()`)
        // ein zweiter Coordinator.
        return t.node == c.node;
    case Role::MetaCoordinator:
        // Strikt mit Einblick: nur die Coordinators der Projekte seiner Familie.
        return t.role == Role::Coordinator && t.node.kind == NodeKind::Project
               && nodeInFamily(h, t.node, c.node.id);
    default:
        return false;                       // Worker, Reviewer, Tester steuern keine anderen
    }
}

/// Die Inhaber der Stelle, der `c` untersteht (auch bei mehrfacher Besetzung).
QStringList superiorCandidates(const Hierarchy &h, const Membership &c)
{
    NodeRef post;
    Role role = Role::None;
    switch (c.role) {
    case Role::Worker:
    case Role::Reviewer:
    case Role::Tester:
        post = c.node;
        role = c.node.kind == NodeKind::Project ? Role::Coordinator : Role::MetaCoordinator;
        break;
    case Role::Coordinator: {
        const Project *p = h.project(c.node.id);
        if (!p || p->familyId.isEmpty())
            return {};
        post = {NodeKind::Family, p->familyId};
        role = Role::MetaCoordinator;
        break;
    }
    default:
        return {};
    }
    QStringList out;
    for (const QString &uid : h.sessionsOf(post)) {
        const auto m = h.membershipOf(uid);
        if (m && m->role == role)
            out.append(uid);
    }
    return out;
}

bool messageAllowed(const Hierarchy &h, const Membership &c, const Membership &t)
{
    // Nach oben: an den Vorgesetzten laut `superiorOf`.
    const Superior s = h.superiorOf(c.sessionUid);
    if (s.kind == Superior::Kind::Session && s.sessionUid == t.sessionUid)
        return true;
    // VORGABE (Owner-Frage F8): Ist die Stelle darüber mehrfach besetzt (`Ambiguous`), darf
    // an jeden ihrer Inhaber gemeldet werden; eine Meldung nach oben richtet keinen Schaden an,
    // und der Befund steht in `check()`. Bei `Vacant` gibt es keine Sitzung, an die man meldet.
    if (s.irregularity == Superior::Irregularity::Ambiguous
        && superiorCandidates(h, c).contains(t.sessionUid))
        return true;

    // Nach unten.
    if (!placed(h, c))
        return false;
    switch (c.role) {
    case Role::Coordinator:
        return t.node == c.node;            // „schickt ihnen Nachrichten“
    case Role::MetaCoordinator:
        // Die Coordinators seiner Projekte. VORGABE (Owner-Frage F6): dazu die Sitzungen an
        // der Familie selbst (gemeinsame Reviewer, Tester): Sie unterstehen ihm laut
        // `superiorOf`, und ohne diesen Weg erreichte sie niemand außer dem Menschen. Steuern
        // darf er sie nicht.
        return controllable(h, c, t) || t.node == c.node;
    default:
        // VORGABE (Owner-Frage F5): keine Nachrichten zwischen Gleichgestellten (Worker an
        // Worker, Reviewer an den geprüften Worker). Befunde gehen nach oben.
        return false;
    }
}

Placement placementOf(const std::optional<Membership> &m)
{
    Placement p;
    if (m) {
        p.member = true;
        p.role = m->role;
        p.node = m->node;
        p.hasNode = true;
    }
    return p;
}

}  // namespace

// --- Schlüssel ------------------------------------------------------------

QString actionKey(Action a)
{
    switch (a) {
    case Action::View: return QStringLiteral("view");
    case Action::ReadScreen: return QStringLiteral("read-screen");
    case Action::SendInput: return QStringLiteral("send-input");
    case Action::SendMessage: return QStringLiteral("send-message");
    case Action::CreateSession: return QStringLiteral("create-session");
    case Action::CloseSession: return QStringLiteral("close-session");
    case Action::Arrange: return QStringLiteral("arrange");
    case Action::ChangeStructure: return QStringLiteral("change-structure");
    case Action::ChangeGlobalSetting: return QStringLiteral("change-global-setting");
    case Action::ReportSelf: return QStringLiteral("report-self");
    }
    return {};
}

QList<Action> allActions()
{
    return {Action::View,         Action::ReadScreen,      Action::SendInput,
            Action::SendMessage,  Action::CreateSession,   Action::CloseSession,
            Action::Arrange,      Action::ChangeStructure, Action::ChangeGlobalSetting,
            Action::ReportSelf};
}

QString reasonKey(Reason r)
{
    switch (r) {
    case Reason::None: return QStringLiteral("none");
    case Reason::StructureHumanOnly: return QStringLiteral("structure-human-only");
    case Reason::GlobalSettingHumanOnly: return QStringLiteral("global-setting-human-only");
    case Reason::BadTarget: return QStringLiteral("bad-target");
    case Reason::TargetOutsideHierarchy: return QStringLiteral("target-outside-hierarchy");
    case Reason::NotVisible: return QStringLiteral("not-visible");
    case Reason::NotControllable: return QStringLiteral("not-controllable");
    case Reason::MessageOutsideChain: return QStringLiteral("message-outside-chain");
    case Reason::OnlyForSelf: return QStringLiteral("only-for-self");
    case Reason::CreateNotPermitted: return QStringLiteral("create-not-permitted");
    case Reason::SessionLimitReached: return QStringLiteral("session-limit-reached");
    }
    return {};
}

QString irregularityKey(Superior::Irregularity i)
{
    using I = Superior::Irregularity;
    switch (i) {
    case I::None: return QStringLiteral("none");
    case I::Vacant: return QStringLiteral("vacant");
    case I::Ambiguous: return QStringLiteral("ambiguous");
    case I::Misplaced: return QStringLiteral("misplaced");
    case I::UnknownNode: return QStringLiteral("unknown-node");
    case I::UnknownFamily: return QStringLiteral("unknown-family");
    }
    return {};
}

static QString callerKindKey(Caller::Kind k)
{
    switch (k) {
    case Caller::Kind::Human: return QStringLiteral("human");
    case Caller::Kind::Session: return QStringLiteral("session");
    case Caller::Kind::Unrecognized: return QStringLiteral("unrecognized");
    }
    return {};
}

QJsonObject Placement::toJson() const
{
    QJsonObject o{{"member", member}, {"role", hierarchy::roleKey(role)}};
    if (hasNode)
        o.insert("node", QJsonObject{{"kind", nodeKindKey(node.kind)}, {"id", node.id}});
    return o;
}

QJsonObject Decision::toJson() const
{
    return QJsonObject{{"allowed", allowed},
                       {"reason", reasonKey(reason)},
                       {"callerKind", callerKindKey(callerKind)},
                       {"caller", caller.toJson()},
                       {"target", target.toJson()}};
}

// --- Das Urteil -------------------------------------------------------------

Decision decide(const Hierarchy &h, const Caller &caller, Action action, const Target &target)
{
    Decision d;
    d.callerKind = caller.kind;
    std::optional<Membership> cm;
    if (caller.kind == Caller::Kind::Session)
        cm = h.membershipOf(caller.sessionUid);
    d.caller = placementOf(cm);
    if (target.kind == Target::Kind::Session) {
        d.target = placementOf(h.membershipOf(target.sessionUid));
    } else if (target.kind == Target::Kind::Node) {
        d.target.hasNode = true;
        d.target.node = target.node;
    }

    const auto reject = [&d](Reason r) {
        d.allowed = false;
        d.reason = r;
        return d;
    };

    // 1. Passt die Zielart zur Handlung? Ein Fehler der Anbindung, für jeden Aufrufer gleich.
    switch (action) {
    case Action::CreateSession:
        if (target.kind == Target::Kind::Session)
            return reject(Reason::BadTarget);
        break;
    case Action::ChangeStructure:
    case Action::ChangeGlobalSetting:
        break;                                  // das Ziel spielt keine Rolle
    case Action::View:
    case Action::ReportSelf:
        if (target.kind == Target::Kind::Node)
            return reject(Reason::BadTarget);
        break;
    default:
        if (target.kind != Target::Kind::Session)
            return reject(Reason::BadTarget);
        break;
    }

    // 2. Den Aufbau ändert nur der Mensch, ausnahmslos.
    if (action == Action::ChangeStructure)
        return caller.kind == Caller::Kind::Human ? d : reject(Reason::StructureHumanOnly);

    // 3. Bestandsschutz.
    if (caller.kind == Caller::Kind::Human)
        return d;
    // VORGABE (Owner-Frage F1): Ein nicht erkannter Aufrufer (aus dem Netz, ein Prozess
    // außerhalb jeder Sitzung) verhält sich wie heute. Er könnte eine Sitzung mit Rolle sein,
    // die sich von ihrem Prozessbaum gelöst hat (Grenze von `mcpaccess::resolveCaller`).
    if (caller.kind == Caller::Kind::Unrecognized)
        return d;
    // VORGABE (Owner-Frage F9): „ohne Rolle“ an einem Knoten gilt wie ohne Zugehörigkeit.
    if (!cm || cm->role == Role::None)
        return d;

    // 4. Sitzungen mit Rolle.
    const Membership &c = *cm;
    const bool targetIsSelf =
        target.kind == Target::Kind::Session && target.sessionUid == c.sessionUid;

    switch (action) {
    case Action::ChangeGlobalSetting:
        // VORGABE (Owner-Frage F2): globale Einstellungen (Design) nicht aus einer Rolle
        // heraus; sie wirken auf den Menschen und alle anderen Sitzungen.
        return reject(Reason::GlobalSettingHumanOnly);
    case Action::CreateSession: {
        if (c.role != Role::Coordinator || !placed(h, c) || target.kind != Target::Kind::Node
            || !(target.node == c.node))
            return reject(Reason::CreateNotPermitted);
        // Nur die Höchstzahl begrenzt den Coordinator (0 = keine).
        const Project *p = h.project(c.node.id);
        if (p && p->maxSessions > 0 && h.sessionsOf(c.node).size() >= p->maxSessions)
            return reject(Reason::SessionLimitReached);
        return d;
    }
    case Action::ReportSelf:
        return (target.kind == Target::Kind::None || targetIsSelf) ? d
                                                                     : reject(Reason::OnlyForSelf);
    case Action::View:
        if (target.kind == Target::Kind::None)
            return d;                           // allgemeine Auskunft ohne Sitzungsbezug
        break;
    default:
        break;
    }

    // Ab hier: ein Sitzungsziel.
    // VORGABE (Owner-Frage F3): Über sich selbst verfügt jede Sitzung (sehen, lesen, Eingabe,
    // schließen, umbenennen), auch Reviewer und Tester, die „nichts steuern“: Das meint andere.
    if (targetIsSelf)
        return d;
    const auto tm = h.membershipOf(target.sessionUid);
    // VORGABE (Owner-Frage F4): Ein Ziel ohne Zugehörigkeit ist für jede Rolle fremd.
    if (!tm)
        return reject(Reason::TargetOutsideHierarchy);

    switch (action) {
    case Action::View:
    case Action::ReadScreen:
        return visible(h, c, *tm) ? d : reject(Reason::NotVisible);
    case Action::SendInput:
    case Action::CloseSession:
    case Action::Arrange:
        return controllable(h, c, *tm) ? d : reject(Reason::NotControllable);
    case Action::SendMessage:
        return messageAllowed(h, c, *tm) ? d : reject(Reason::MessageOutsideChain);
    default:
        break;
    }
    return reject(Reason::BadTarget);           // nicht erreichbar
}

// --- Auskunft ---------------------------------------------------------------

namespace {

const QString kProbe = QStringLiteral("\x01probe");

/// Ein Probeziel: eine gedachte Sitzung `uid` in einer Kopie des Bestands, in der die nötigen
/// Knoten angelegt sind. Ohne Eintrag in der Kopie ist sie eine Sitzung ohne Zugehörigkeit.
struct Probe {
    Hierarchy h;
    QString uid;
};

/// Bereiche, wie `whoAmI` sie zählt.
struct Tally {
    int allowed = 0;
    int total = 0;
    void add(bool ok) { ++total; if (ok) ++allowed; }
    QString value() const
    {
        if (allowed == 0) return QStringLiteral("no");
        return allowed == total ? QStringLiteral("yes") : QStringLiteral("some");
    }
};

/// Knotenarten, gegen die außerhalb des eigenen Knotens geprobt wird. Die Regel hängt nur an
/// „gleicher Knoten“, „in derselben Familie“ und der Rolle; je Art genügt darum ein Knoten.
QList<NodeRef> otherNodeClasses(const Hierarchy &h, const std::optional<Membership> &cm,
                                Hierarchy *copy)
{
    QList<NodeRef> out;
    QString familyId;
    if (cm) {
        if (cm->node.kind == NodeKind::Family)
            familyId = cm->node.id;
        else if (const Project *p = h.project(cm->node.id))
            familyId = p->familyId;
    }
    const auto addProject = [copy, &out](const QString &id, const QString &fam) {
        Project p;
        p.id = id;
        p.name = id;
        p.familyId = fam;
        if (copy->upsertProject(p))
            out.append({NodeKind::Project, id});
    };
    if (!familyId.isEmpty() && h.family(familyId)) {
        const NodeRef fam{NodeKind::Family, familyId};
        if (!cm || !(cm->node == fam))
            out.append(fam);                                // die Familie darüber
        addProject(kProbe + QStringLiteral("-sibling"), familyId);   // Projekt in derselben Familie
    }
    if (copy->upsertFamily({kProbe + QStringLiteral("-family"), QStringLiteral("probe")})) {
        out.append({NodeKind::Family, kProbe + QStringLiteral("-family")});
        addProject(kProbe + QStringLiteral("-foreign"), kProbe + QStringLiteral("-family"));
    }
    addProject(kProbe + QStringLiteral("-loose"), QString());   // Projekt ohne Familie
    return out;
}

const QList<Action> &sessionActions()
{
    static const QList<Action> a{Action::View,        Action::ReadScreen, Action::SendInput,
                                 Action::SendMessage, Action::CloseSession, Action::Arrange,
                                 Action::ReportSelf};
    return a;
}

}  // namespace

QJsonObject whoAmI(const Hierarchy &h, const Caller &caller)
{
    QJsonObject o{{"caller", callerKindKey(caller.kind)}};
    std::optional<Membership> cm;
    if (caller.kind == Caller::Kind::Session) {
        cm = h.membershipOf(caller.sessionUid);
        o.insert("sessionUid", caller.sessionUid);
    }
    o.insert("member", bool(cm));
    o.insert("role", hierarchy::roleKey(cm ? cm->role : Role::None));
    o.insert("reviewProfile", cm ? cm->reviewProfile : QString());

    QJsonValue node = QJsonValue::Null, project = QJsonValue::Null, family = QJsonValue::Null;
    if (cm) {
        QJsonObject n{{"kind", nodeKindKey(cm->node.kind)}, {"id", cm->node.id},
                      {"exists", h.hasNode(cm->node)}};
        QString familyId;
        if (cm->node.kind == NodeKind::Project) {
            if (const Project *p = h.project(cm->node.id)) {
                n.insert("name", p->name);
                project = QJsonObject{{"id", p->id}, {"name", p->name}, {"shortName", p->shortName}};
                familyId = p->familyId;
            }
        } else {
            familyId = cm->node.id;
            if (const auto *f = h.family(familyId))
                n.insert("name", f->name);
        }
        if (const auto *f = h.family(familyId))
            family = QJsonObject{{"id", f->id}, {"name", f->name}};
        node = n;
    }
    o.insert("node", node);
    o.insert("project", project);
    o.insert("family", family);

    const Superior s = caller.kind == Caller::Kind::Session ? h.superiorOf(caller.sessionUid)
                                                            : Superior{};
    QString sk = QStringLiteral("none");
    if (s.kind == Superior::Kind::Human) sk = QStringLiteral("human");
    if (s.kind == Superior::Kind::Session) sk = QStringLiteral("session");
    o.insert("superior", QJsonObject{{"kind", sk},
                                     {"sessionUid", s.sessionUid},
                                     {"irregularity", irregularityKey(s.irregularity)}});

    // --- Rechte, abgeleitet aus decide() ---
    // Proben: je Rolle eine gedachte Sitzung am eigenen Knoten und an jeder Knotenart
    // außerhalb, je in einer EIGENEN Kopie (eine zweite gedachte Sitzung derselben Rolle
    // veränderte sonst die Befehlskette der ersten), dazu eine ohne Zugehörigkeit.
    QList<Probe> nodeProbes, otherProbes;
    QList<NodeRef> otherNodes;
    {
        Hierarchy base = h;
        otherNodes = otherNodeClasses(h, cm, &base);
        int n = 0;
        const auto probeAt = [&](const NodeRef &at, Role role) -> std::optional<Probe> {
            Probe p{base, kProbe + QString::number(++n)};
            if (!p.h.setMembership({p.uid, at, role, QString()}))
                return std::nullopt;            // Bestand an seiner Grenze: Probe entfällt
            return p;
        };
        for (const Role role : hierarchy::allRoles()) {
            if (cm)
                if (auto p = probeAt(cm->node, role)) nodeProbes.append(*p);
            for (const NodeRef &at : otherNodes)
                if (auto p = probeAt(at, role)) otherProbes.append(*p);
        }
        otherProbes.append(Probe{base, kProbe + QStringLiteral("-outside")});   // ohne Zugehörigkeit
    }

    QJsonObject rights;
    for (const Action a : allActions()) {
        QJsonObject r;
        if (sessionActions().contains(a)) {
            if (caller.kind == Caller::Kind::Session)
                r.insert("self", decide(h, caller, a, Target::session(caller.sessionUid)).allowed
                                     ? QStringLiteral("yes") : QStringLiteral("no"));
            Tally inNode, other;
            for (const Membership &m : h.memberships()) {
                if (caller.kind == Caller::Kind::Session && m.sessionUid == caller.sessionUid)
                    continue;
                const bool ok = decide(h, caller, a, Target::session(m.sessionUid)).allowed;
                (cm && m.node == cm->node ? inNode : other).add(ok);
            }
            for (const Probe &p : nodeProbes)
                inNode.add(decide(p.h, caller, a, Target::session(p.uid)).allowed);
            for (const Probe &p : otherProbes)
                other.add(decide(p.h, caller, a, Target::session(p.uid)).allowed);
            if (cm)
                r.insert("node", inNode.value());
            r.insert("other", other.value());
            if (a == Action::View || a == Action::ReportSelf)
                r.insert("general", decide(h, caller, a, Target::none()).allowed
                                        ? QStringLiteral("yes") : QStringLiteral("no"));
        } else if (a == Action::CreateSession) {
            if (cm)
                r.insert("node", decide(h, caller, a, Target::atNode(cm->node)).allowed
                                     ? QStringLiteral("yes") : QStringLiteral("no"));
            Tally other;
            Hierarchy base = h;
            for (const NodeRef &at : otherNodeClasses(h, cm, &base))
                other.add(decide(base, caller, a, Target::atNode(at)).allowed);
            for (const Project &p : h.projects())
                if (!cm || !(cm->node == NodeRef{NodeKind::Project, p.id}))
                    other.add(decide(h, caller, a, Target::atNode({NodeKind::Project, p.id})).allowed);
            other.add(decide(h, caller, a, Target::none()).allowed);
            r.insert("other", other.value());
        } else {
            r.insert("general", decide(h, caller, a, Target::none()).allowed
                                    ? QStringLiteral("yes") : QStringLiteral("no"));
        }
        rights.insert(actionKey(a), r);
    }
    o.insert("rights", rights);
    return o;
}

QJsonArray teamOf(const Hierarchy &h, const Caller &caller)
{
    QJsonArray out;
    for (const Membership &m : h.memberships()) {   // nach Kennung sortiert
        if (!decide(h, caller, Action::View, Target::session(m.sessionUid)).allowed)
            continue;
        out.append(QJsonObject{
            {"uid", m.sessionUid},
            {"role", hierarchy::roleKey(m.role)},
            {"node", QJsonObject{{"kind", nodeKindKey(m.node.kind)}, {"id", m.node.id}}}});
    }
    return out;
}

}  // namespace qtmux::roleaccess
