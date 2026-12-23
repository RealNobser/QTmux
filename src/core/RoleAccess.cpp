#include "RoleAccess.h"

#include <algorithm>
#include <optional>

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
        // ENTSCHIEDEN (Owner 2026-12-20, F7): Gemeinsame Reviewer und Tester an einer FAMILIE
        // sehen und lesen die Sitzungen an der Familie UND die der Projekte darin (steuern
        // weiterhin nichts). An einem Projekt: das Projekt.
        if (c.node.kind == NodeKind::Family)
            return nodeInFamily(h, t.node, c.node.id);
        return t.node == c.node;
    case Role::Coordinator:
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
        // Die Sitzungen seines Projekts, auch eine „ohne Rolle“ dort. Einen zweiten
        // Coordinator desselben Projekts nicht: Das fängt `decide()` vorher mit eigenem
        // Grundschlüssel ab (ENTSCHIEDEN, Owner 2026-12-20, F14).
        // ANNAHME D1 (Koordinator 2026-12-22, Owner-Frage): Prüfer steuert er nicht, weder
        // Reviewer noch Tester, sonst könnte er die Tore umgehen. Mit ihnen spricht er über das
        // Auftragsbuch und Nachrichten. Prüfer an der Familie stehen ohnehin nicht an seinem Knoten.
        if (t.role == Role::Reviewer || t.role == Role::Tester)
            return false;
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
    // Nach oben: an den Vorgesetzten (bei mehrfacher Besetzung an jeden Inhaber, F8).
    if (reportTargets(h, c.sessionUid).contains(t.sessionUid))
        return true;

    // Nach unten.
    if (!placed(h, c))
        return false;
    switch (c.role) {
    case Role::Coordinator:
        return t.node == c.node;            // „schickt ihnen Nachrichten“
    case Role::MetaCoordinator:
        // Die Coordinators seiner Projekte. ENTSCHIEDEN (Owner 2026-12-20, F6): dazu die Sitzungen an
        // der Familie selbst (gemeinsame Reviewer, Tester): Sie unterstehen ihm laut
        // `superiorOf`, und ohne diesen Weg erreichte sie niemand außer dem Menschen. Steuern
        // darf er sie nicht.
        return controllable(h, c, t) || t.node == c.node;
    default:
        // ENTSCHIEDEN (Owner 2026-12-20, F5): keine Nachrichten zwischen Gleichgestellten (Worker an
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
    case Action::Focus: return QStringLiteral("focus");
    }
    return {};
}

QList<Action> allActions()
{
    return {Action::View,         Action::ReadScreen,      Action::SendInput,
            Action::SendMessage,  Action::CreateSession,   Action::CloseSession,
            Action::Arrange,      Action::ChangeStructure, Action::ChangeGlobalSetting,
            Action::ReportSelf,   Action::Focus};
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
    case Reason::UnboundedTarget: return QStringLiteral("unbounded-target");
    case Reason::EmptyTarget: return QStringLiteral("empty-target");
    case Reason::PeerCoordinator: return QStringLiteral("peer-coordinator");
    case Reason::FocusHumanOnly: return QStringLiteral("focus-human-only");
    }
    return {};
}

QJsonObject nodeJson(const Hierarchy &h, const NodeRef &node)
{
    QJsonObject n{{"kind", nodeKindKey(node.kind)}, {"id", node.id}, {"exists", h.hasNode(node)}};
    if (node.kind == NodeKind::Project) {
        if (const Project *p = h.project(node.id)) n.insert("name", p->name);
    } else if (const auto *f = h.family(node.id)) {
        n.insert("name", f->name);
    }
    return n;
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

QString callerSourceKey(Caller::Source s)
{
    return s == Caller::Source::Claimed ? QStringLiteral("claimed") : QStringLiteral("detected");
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
        if (target.kind == Target::Kind::Node)
            return reject(Reason::BadTarget);
        break;
    case Action::ReportSelf:
        if (target.kind == Target::Kind::Node || target.kind == Target::Kind::Unbounded)
            return reject(Reason::BadTarget);
        break;
    case Action::Focus:
        if (target.kind != Target::Kind::None)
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
    // ENTSCHIEDEN (Owner 2026-12-20, F9): „ohne Rolle“ an einem Knoten gilt wie ohne Zugehörigkeit.
    if (!cm || cm->role == Role::None)
        return d;

    // 4. Sitzungen mit Rolle.
    const Membership &c = *cm;
    const bool targetIsSelf =
        target.kind == Target::Kind::Session && target.sessionUid == c.sessionUid;

    switch (action) {
    case Action::ChangeGlobalSetting:
        // ENTSCHIEDEN (Owner 2026-12-20, F2): globale Einstellungen (Design) nicht aus einer Rolle
        // heraus; sie wirken auf den Menschen und alle anderen Sitzungen.
        return reject(Reason::GlobalSettingHumanOnly);
    case Action::CreateSession: {
        // ENTSCHIEDEN (Owner 2026-12-20, F11): Nur der Coordinator erschafft, an seinem Projekt. Meta-
        // Coordinator, Reviewer, Tester und Worker erschaffen nie.
        if (c.role != Role::Coordinator || !placed(h, c) || target.kind != Target::Kind::Node
            || !(target.node == c.node))
            return reject(Reason::CreateNotPermitted);
        // Nur die Höchstzahl begrenzt den Coordinator (0 = keine).
        const Project *p = h.project(c.node.id);
        if (p && p->maxSessions > 0 && h.sessionsOf(c.node).size() >= p->maxSessions)
            return reject(Reason::SessionLimitReached);
        return d;
    }
    case Action::Focus:
        // ENTSCHIEDEN (Owner 2026-12-20, F12): Der Fokus gehört dem Menschen. Keine Rolle
        // wechselt das aktive Window oder Pane oder zoomt, auch nicht zur eigenen Sitzung.
        // Sitzungen ohne Rolle bleiben frei (oben, Bestandsschutz).
        return reject(Reason::FocusHumanOnly);
    case Action::ReportSelf:
        return (target.kind == Target::Kind::None || targetIsSelf) ? d
                                                                     : reject(Reason::OnlyForSelf);
    case Action::View:
        if (target.kind == Target::Kind::None)
            return d;                           // allgemeine Auskunft ohne Sitzungsbezug
        // „Alle, auch künftige“ lässt sich gegen keinen begrenzten Blick prüfen: Jede Rolle
        // sieht nur einen Teil, und eine künftige Sitzung kennt heute niemand.
        if (target.kind == Target::Kind::Unbounded)
            return reject(Reason::UnboundedTarget);
        break;
    default:
        break;
    }

    // Ab hier: ein Sitzungsziel.
    // ENTSCHIEDEN (Owner 2026-12-20, F3): Über sich selbst verfügt jede Sitzung (sehen, lesen,
    // Eingabe, schließen, umbenennen), auch Reviewer und Tester, die „nichts steuern“: Das meint
    // andere. Ausgenommen ist der Fokus (oben, F12).
    if (targetIsSelf)
        return d;
    const auto tm = h.membershipOf(target.sessionUid);
    // ENTSCHIEDEN (Owner 2026-12-20, F4): Ein Ziel ohne Zugehörigkeit ist für jede Rolle fremd.
    if (!tm)
        return reject(Reason::TargetOutsideHierarchy);

    switch (action) {
    case Action::View:
    case Action::ReadScreen:
        return visible(h, c, *tm) ? d : reject(Reason::NotVisible);
    case Action::SendInput:
    case Action::CloseSession:
    case Action::Arrange:
        // ENTSCHIEDEN (Owner 2026-12-20, F14): Zwei Coordinators desselben Projekts (ein Befund
        // in `check()`) steuern einander nicht, solange der Befund besteht: keine Eingabe,
        // kein Schließen, kein Umordnen. Sehen, lesen und Nachrichten bleiben, über die
        // übrigen Sitzungen des Projekts verfügen beide weiter.
        if (c.role == Role::Coordinator && tm->role == Role::Coordinator && tm->node == c.node)
            return reject(Reason::PeerCoordinator);
        return controllable(h, c, *tm) ? d : reject(Reason::NotControllable);
    case Action::SendMessage:
        return messageAllowed(h, c, *tm) ? d : reject(Reason::MessageOutsideChain);
    default:
        break;
    }
    return reject(Reason::BadTarget);           // nicht erreichbar
}

bool restricted(const Hierarchy &h, const Caller &caller)
{
    if (caller.kind != Caller::Kind::Session)
        return false;
    const auto m = h.membershipOf(caller.sessionUid);
    return m && m->role != Role::None;
}

Decision decideEach(const Hierarchy &h, const Caller &caller, Action action,
                    const QStringList &sessionUids)
{
    if (sessionUids.isEmpty()) {
        // Gestalt wie bei einem einzelnen Ziel prüfen, damit `BadTarget` nicht verdeckt wird.
        Decision d = decide(h, caller, action, Target::session(QString()));
        if (d.reason == Reason::BadTarget || d.reason == Reason::StructureHumanOnly)
            return d;
        d = Decision{};
        d.callerKind = caller.kind;
        d.caller = placementOf(caller.kind == Caller::Kind::Session
                                   ? h.membershipOf(caller.sessionUid)
                                   : std::nullopt);
        if (restricted(h, caller)) {
            d.allowed = false;
            d.reason = Reason::EmptyTarget;
        }
        return d;
    }
    Decision last;
    for (const QString &uid : sessionUids) {
        last = decide(h, caller, action, Target::session(uid));
        if (!last.allowed)
            return last;
    }
    return last;
}

QStringList reportTargets(const Hierarchy &h, const QString &sessionUid)
{
    const auto m = h.membershipOf(sessionUid);
    if (!m)
        return {};
    const Superior s = h.superiorOf(sessionUid);
    if (s.kind == Superior::Kind::Session)
        return {s.sessionUid};
    // ENTSCHIEDEN (Owner 2026-12-20, F8): Ist die Stelle darüber mehrfach besetzt (`Ambiguous`), darf an
    // jeden ihrer Inhaber gemeldet werden; eine Meldung nach oben richtet keinen Schaden an, und
    // der Befund steht in `check()`. Bei `Vacant` gibt es keine Sitzung, an die man meldet.
    if (s.irregularity == Superior::Irregularity::Ambiguous) {
        QStringList c = superiorCandidates(h, *m);
        c.sort();
        return c;
    }
    return {};
}

EntryView entryView(const Hierarchy &h, const Caller &caller, const QStringList &namedSessions)
{
    EntryView v;
    for (const QString &uid : namedSessions) {
        if (decide(h, caller, Action::View, Target::session(uid)).allowed)
            v.shown.append(uid);
        else
            ++v.withheld;
    }
    if (v.withheld == 0)
        v.mode = EntryView::Mode::Full;
    else
        v.mode = v.shown.isEmpty() ? EntryView::Mode::Hidden : EntryView::Mode::Trimmed;
    return v;
}

bool mayIdentify(const Hierarchy &h, const Caller &caller, const QString &senderUid)
{
    if (senderUid.isEmpty())
        return true;
    return decide(h, caller, Action::View, Target::session(senderUid)).allowed;
}

// --- Auskunft ---------------------------------------------------------------

namespace {

/// Vorsatz der gedachten Knoten und Sitzungen: einer, mit dem in DIESEM Bestand keine Kennung beginnt. Eine
/// echte heißt nie so (`Hierarchy::newId` ergibt eine UUID), eine von Hand gebaute Datei aber vielleicht; dann
/// überschriebe der gedachte Knoten den echten, und die Auskunft gälte für einen anderen Bestand. Ein
/// Steuerzeichen als Trennung ginge nicht: Der Aufbau lehnt es ab.
QString freeProbePrefix(const Hierarchy &h)
{
    QString prefix = QStringLiteral("probe:");
    const auto taken = [&prefix](const QString &id) { return id.startsWith(prefix); };
    const auto inUse = [&] {
        for (const auto &f : h.families())
            if (taken(f.id)) return true;
        for (const Project &p : h.projects())
            if (taken(p.id) || taken(p.familyId)) return true;
        for (const Membership &m : h.memberships())
            if (taken(m.sessionUid) || taken(m.node.id)) return true;
        return false;
    };
    for (int n = 2; inUse(); ++n) prefix = QStringLiteral("probe%1:").arg(n);
    return prefix;
}

/// Ein Probeziel: eine gedachte Sitzung `uid` mit Zugehörigkeit in einer eigenen Kopie des
/// Bestands, in der die nötigen Knoten angelegt sind.
struct Probe {
    Hierarchy h;
    QString uid;
};

/// Zählt je Bereich, wie viele geprüfte Ziele erlaubt sind.
struct Tally {
    int allowed = 0;
    int total = 0;
    bool incomplete = false;   ///< eine Probe oder Knotenart fehlt (Grenze des Bestands)
    void add(bool ok) { ++total; if (ok) ++allowed; }
    QString value() const
    {
        // Nie ein falsches Nein: Fehlt etwas oder gab es kein Ziel, ist es nicht bestimmbar.
        if (incomplete || total == 0) return QStringLiteral("undetermined");
        if (allowed == 0) return QStringLiteral("no");
        return allowed == total ? QStringLiteral("yes") : QStringLiteral("some");
    }
};

QString yesNo(bool b) { return b ? QStringLiteral("yes") : QStringLiteral("no"); }

/// Knotenarten, gegen die außerhalb des eigenen Knotens geprobt wird. Die Regel hängt nur an
/// „gleicher Knoten“, „in derselben Familie“ und der Rolle; je Art genügt darum ein Knoten:
/// die Familie darüber, ein Projekt in derselben Familie, eine fremde Familie, ein Projekt
/// darin, ein Projekt ohne Familie. Die Knoten werden in `copy` angelegt; `complete` wird
/// false, wenn eine Art an einer Grenze des Bestands nicht anzulegen war.
/// 🔑 „Ohne Zugehörigkeit“ braucht keine eigene Probe, solange es für jede Rolle wie eine
/// fremde Familie gilt (entschieden F4); das hält der Test `outsideBehavesLikeForeignForRoles`.
QList<NodeRef> otherNodeClasses(const Hierarchy &h, const std::optional<Membership> &cm,
                                const QString &probe, Hierarchy *copy, bool *complete)
{
    QList<NodeRef> out;
    QString familyId;
    if (cm) {
        if (cm->node.kind == NodeKind::Family)
            familyId = cm->node.id;
        else if (const Project *p = h.project(cm->node.id))
            familyId = p->familyId;
    }
    const auto addProject = [copy, &out, complete](const QString &id, const QString &fam) {
        Project p;
        p.id = id;
        p.name = id;
        p.familyId = fam;
        if (copy->upsertProject(p))
            out.append({NodeKind::Project, id});
        else
            *complete = false;
    };
    if (!familyId.isEmpty() && h.family(familyId)) {
        const NodeRef fam{NodeKind::Family, familyId};
        if (!cm || !(cm->node == fam))
            out.append(fam);                                         // die Familie darüber
        addProject(probe + QStringLiteral("-sibling"), familyId);   // Projekt in derselben Familie
    }
    if (copy->upsertFamily({probe + QStringLiteral("-family"), QStringLiteral("probe")})) {
        out.append({NodeKind::Family, probe + QStringLiteral("-family")});
        addProject(probe + QStringLiteral("-foreign"), probe + QStringLiteral("-family"));
    } else {
        *complete = false;
    }
    addProject(probe + QStringLiteral("-loose"), QString());   // Projekt ohne Familie
    return out;
}

const QList<Action> &sessionActions()
{
    static const QList<Action> a{Action::View,        Action::ReadScreen, Action::SendInput,
                                 Action::SendMessage, Action::CloseSession, Action::Arrange,
                                 Action::ReportSelf};
    return a;
}

QString nodeKindKeyOf(const NodeRef &n) { return nodeKindKey(n.kind); }

}  // namespace

QJsonObject whoAmI(const Hierarchy &h, const Caller &caller)
{
    QJsonObject o{{"caller", callerKindKey(caller.kind)}};
    std::optional<Membership> cm;
    if (caller.kind == Caller::Kind::Session) {
        cm = h.membershipOf(caller.sessionUid);
        o.insert("sessionUid", caller.sessionUid);
        o.insert("callerSource", callerSourceKey(caller.source));
    }
    o.insert("member", bool(cm));
    o.insert("role", hierarchy::roleKey(cm ? cm->role : Role::None));
    o.insert("reviewProfile", cm ? cm->reviewProfile : QString());

    QJsonValue node = QJsonValue::Null, project = QJsonValue::Null, family = QJsonValue::Null;
    if (cm) {
        QString familyId;
        if (cm->node.kind == NodeKind::Project) {
            if (const Project *p = h.project(cm->node.id)) {
                project = QJsonObject{{"id", p->id}, {"name", p->name}, {"shortName", p->shortName}};
                familyId = p->familyId;
            }
        } else {
            familyId = cm->node.id;
        }
        if (const auto *f = h.family(familyId)) {
            QJsonObject fo{{"id", f->id}, {"name", f->name}};
            // Stufe 5: Wer an der Familie eine Rolle hat, erfährt auch, welche Projekte dazugehören
            // (auch solche ohne Sitzung, die `list_team` nicht zeigt). Jede Rolle, die an eine
            // Familie gehört, sieht deren Projekte (`visible`, F7).
            if (cm->node.kind == NodeKind::Family && cm->role != Role::None && placed(h, *cm)) {
                QJsonArray projects;
                for (const Project &p : h.projects())
                    if (p.familyId == f->id)
                        projects.append(QJsonObject{{"id", p.id}, {"name", p.name}, {"shortName", p.shortName}});
                fo.insert("projects", projects);
            }
            family = fo;
        }
        node = nodeJson(h, cm->node);
    }
    o.insert("node", node);
    o.insert("project", project);
    o.insert("family", family);

    // Vorgesetzter, dazu die Stellen, an die gemeldet werden darf (F15), mit Rolle.
    const Superior s = caller.kind == Caller::Kind::Session ? h.superiorOf(caller.sessionUid)
                                                            : Superior{};
    QString sk = QStringLiteral("none");
    if (s.kind == Superior::Kind::Human) sk = QStringLiteral("human");
    if (s.kind == Superior::Kind::Session) sk = QStringLiteral("session");
    const QStringList reports = caller.kind == Caller::Kind::Session
                                    ? reportTargets(h, caller.sessionUid) : QStringList{};
    QJsonArray reportArray;
    for (const QString &uid : reports) {
        const auto m = h.membershipOf(uid);
        reportArray.append(QJsonObject{{"uid", uid},
                                       {"role", hierarchy::roleKey(m ? m->role : Role::None)}});
    }
    o.insert("superior", QJsonObject{{"kind", sk},
                                     {"sessionUid", s.sessionUid},
                                     {"irregularity", irregularityKey(s.irregularity)},
                                     {"sessions", reportArray}});

    // --- Rechte, abgeleitet aus decide() ---
    // Proben: je Rolle eine gedachte Sitzung am eigenen Knoten und an jeder Knotenart
    // außerhalb, je in einer EIGENEN Kopie. Eine Probe, die die eigene Befehlskette verändern
    // würde (sie machte sich selbst zur ersten oder zweiten Vorgesetzten), zählt nicht: Die
    // Angabe folgt dem tatsächlichen Bestand.
    QList<Probe> nodeProbes, otherProbes;
    bool nodeComplete = true, otherComplete = true;
    Hierarchy base = h;
    const QString probe = freeProbePrefix(h);
    const QList<NodeRef> otherNodes = otherNodeClasses(h, cm, probe, &base, &otherComplete);
    {
        int n = 0;
        const auto probeAt = [&](const NodeRef &at, Role role, bool *complete,
                                 QList<Probe> *into) {
            // Eine Probe, die einen Befund erzeugen würde (ein zweiter Coordinator am selben
            // Projekt), zählt nicht: Die Angabe beschreibt einen regulären Bestand. Sonst
            // stünde beim einzigen Coordinator „some“, nur weil ein gedachter zweiter ihm
            // nicht untersteht (F14).
            if (role == Role::Coordinator && at.kind == NodeKind::Project) {
                bool occupied = false;
                for (const QString &uid : base.sessionsOf(at)) {
                    const auto m = base.membershipOf(uid);
                    occupied = occupied || (m && m->role == Role::Coordinator);
                }
                if (occupied)
                    return;
            }
            Probe p{base, probe + QString::number(++n)};
            if (!p.h.setMembership({p.uid, at, role, QString()})) {
                *complete = false;              // Bestand an seiner Grenze
                return;
            }
            if (caller.kind == Caller::Kind::Session
                && reportTargets(p.h, caller.sessionUid) != reports)
                return;                         // veränderte die eigene Befehlskette
            into->append(p);
        };
        for (const Role role : hierarchy::allRoles()) {
            if (cm)
                probeAt(cm->node, role, &nodeComplete, &nodeProbes);
            for (const NodeRef &at : otherNodes)
                probeAt(at, role, &otherComplete, &otherProbes);
        }
    }

    QJsonObject rights;
    for (const Action a : allActions()) {
        QJsonObject r;
        if (sessionActions().contains(a)) {
            if (caller.kind == Caller::Kind::Session)
                r.insert("self",
                         yesNo(decide(h, caller, a, Target::session(caller.sessionUid)).allowed));
            Tally inNode, other;
            inNode.incomplete = !nodeComplete;
            other.incomplete = !otherComplete;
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
                r.insert("general", yesNo(decide(h, caller, a, Target::none()).allowed));
            if (a == Action::View)
                r.insert("unbounded", yesNo(decide(h, caller, a, Target::unbounded()).allowed));
        } else if (a == Action::CreateSession) {
            if (cm)
                r.insert("node", yesNo(decide(h, caller, a, Target::atNode(cm->node)).allowed));
            Tally other;
            other.incomplete = !otherComplete;
            for (const NodeRef &at : otherNodes)
                other.add(decide(base, caller, a, Target::atNode(at)).allowed);
            for (const Project &p : h.projects())
                if (!cm || !(cm->node == NodeRef{NodeKind::Project, p.id}))
                    other.add(decide(h, caller, a, Target::atNode({NodeKind::Project, p.id})).allowed);
            other.add(decide(h, caller, a, Target::none()).allowed);
            r.insert("other", other.value());
        } else {
            r.insert("general", yesNo(decide(h, caller, a, Target::none()).allowed));
        }
        rights.insert(actionKey(a), r);
    }
    o.insert("rights", rights);
    return o;
}

QJsonArray teamOf(const Hierarchy &h, const Caller &caller)
{
    const QStringList reports = caller.kind == Caller::Kind::Session
                                    ? reportTargets(h, caller.sessionUid) : QStringList{};
    // ENTSCHIEDEN (Owner 2026-12-20): Jede Sitzung mit Rolle kennt Kennung und Rolle aller
    // Sitzungen ihres Knotens, „er muss ja wissen, an wen er die Fertigstellung und Fragen
    // formulieren muss“. Das ist kein Recht zum Sehen oder Lesen (`visible` bleibt, wie es
    // ist) und ändert die Regel für Nachrichten nicht.
    std::optional<Membership> own;
    if (caller.kind == Caller::Kind::Session)
        own = h.membershipOf(caller.sessionUid);
    const bool knowsNode = own && own->role != Role::None && placed(h, *own);
    QJsonArray out;
    for (const Membership &m : h.memberships()) {   // nach Kennung sortiert
        const bool visible =
            decide(h, caller, Action::View, Target::session(m.sessionUid)).allowed;
        const bool superior = reports.contains(m.sessionUid);
        const bool sameNode = knowsNode && m.node == own->node;
        if (!visible && !superior && !sameNode)
            continue;
        out.append(QJsonObject{
            {"uid", m.sessionUid},
            {"role", hierarchy::roleKey(m.role)},
            {"node", QJsonObject{{"kind", nodeKindKeyOf(m.node)}, {"id", m.node.id}}},
            {"visible", visible},
            {"superior", superior},
            {"sameNode", sameNode}});
    }
    return out;
}

}  // namespace qtmux::roleaccess
