#include "SavedViewPlan.h"

#include "AgentRegistry.h"
#include "SavedViewPaths.h"

#include <QHash>
#include <QSet>

namespace qtmux::savedview {
namespace {

/// Ein Gespräch: Kennung und Agent. Ein unbekannter Agent passt auf jeden; im Zweifel startet nichts doppelt.
struct Conversation {
    QString ref;
    QString agentId;
    QString sessionUid;
    /// Auswahl, die `cleanStartLine` in der Zeile stehen lässt, etwa als Unterkommando
    /// (`codex resume <Kennung>`) oder mit dem Schalter in Anführungszeichen: Sie wirkt, und zwar neben `ref`.
    QString lineRef = {};

    bool known() const { return !ref.isEmpty() || !lineRef.isEmpty(); }
    bool matches(const Conversation &o) const
    {
        if (!agentId.isEmpty() && !o.agentId.isEmpty() && agentId != o.agentId) return false;
        for (const QString &a : {ref, lineRef})
            for (const QString &b : {o.ref, o.lineRef})
                if (!a.isEmpty() && a.compare(b, Qt::CaseInsensitive) == 0) return true;
        return false;
    }
};

bool runsAgents(SessionKind k) { return k == SessionKind::Shell || k == SessionKind::Ssh; }

/// Welchen Agenten startete diese Sitzung, und mit welchem Gespräch? Die Zeile selbst zählt vor den Angaben daneben:
/// Eine fremde Datei kann `agentId` und Startzeile verschieden angeben, gestartet würde die Zeile.
Conversation conversationOf(const SessionEntry &s)
{
    Conversation c{s.agentSessionRef, s.agentId, s.uid};
    if (!runsAgents(s.kind)) return {};
    for (const QString &line : {s.agentCommand, s.kind == SessionKind::Shell ? s.program : QString()}) {
        const AgentInfo *a = AgentRegistry::detect(line);
        if (!a) continue;
        c.agentId = a->id;
        if (const QString ref = AgentRegistry::sessionRefInLine(line); !ref.isEmpty() && c.ref.isEmpty()) c.ref = ref;
        c.lineRef = AgentRegistry::conversationInLine(AgentRegistry::cleanStartLine(line)).ref;
        break;
    }
    return c;
}

/// Startet das Programm der Sitzung einen Agenten? Wie beim Neustart nur, wenn `AgentRegistry` ihn erkennt. Eine
/// gemeldete Kennung sagt es nicht: Sie kommt auch aus einer gewählten Shell, in der er über einen Alias lief.
bool programIsAgent(const SessionEntry &s) { return s.kind == SessionKind::Shell && AgentRegistry::detect(s.program); }

/// Öffnet das, was von dieser Sitzung wirklich startet, noch ein früheres Gespräch? Zeile und Programm können beide
/// einen Agenten starten; der ungünstigere Fall zählt.
LineConversation::Kind leftInLines(const SessionEntry &s)
{
    using Kind = LineConversation::Kind;
    Kind out = Kind::None;
    for (const QString &line : {s.agentCommand, programIsAgent(s) ? s.program : QString()}) {
        if (line.isEmpty()) continue;
        const Kind k = AgentRegistry::conversationInLine(line).kind;
        if (k == Kind::Chosen) return k;
        if (k == Kind::Unknown) out = k;
    }
    return out;
}

/// Was beim Anlegen der Sitzung einen Netzpfad anspräche, außer dem Arbeitsverzeichnis.
QString otherNetworkPath(const SessionEntry &s, bool outside)
{
    QString path;
    switch (s.kind) {
    case SessionKind::Shell: path = s.program.trimmed(); break;
    case SessionKind::Ssh: path = s.identity.trimmed(); break;
    case SessionKind::Serial: path = s.serialPort.trimmed(); break;
    case SessionKind::Plugin: break;
    }
    if (s.kind == SessionKind::Serial) {
        // `\\.\COM10` ist ein Gerät dieses Rechners; `\\.\UNC\…` führt dagegen hinaus.
        QString device = path;
        device.replace(QLatin1Char('\\'), QLatin1Char('/'));
        if (device.startsWith(QLatin1String("//./")) && device.indexOf(QLatin1Char('/'), 4) < 0) return {};
    }
    if (path.startsWith(QLatin1Char('"')) || path.startsWith(QLatin1Char('\''))) path.remove(0, 1);
    return reachesOut(path, outside) ? path : QString();
}

void removeAgent(SessionEntry *s)
{
    if (programIsAgent(*s)) s->program.clear();
    s->agentId.clear();
    s->agentCommand.clear();
    s->agentSessionRef.clear();
    s->agentModel.clear();
}

bool samePost(const hierarchy::Membership &a, const hierarchy::Membership &b)
{
    return a.node == b.node && a.role == b.role && (!hierarchy::traits(a.role).usesReviewProfile || a.reviewProfile == b.reviewProfile);
}

class Planner {
public:
    Planner(const SavedView &view, const PlanInput &input) : m_view(view), m_in(input), m_members(input.structure.memberships())
    {
        m_plan.foreign = isForeign(view, input.installation);
        m_plan.nextWindowId = qMax(1, input.nextWindowId);
        m_plan.nextPaneId = qMax(1, input.nextPaneId);
        for (const RunningSession &r : input.running) m_running.insert(r.uid, r);
    }

    Plan run()
    {
        // Was gerade läuft, steht fest, bevor die erste Sitzung geplant wird.
        for (const RunningSession &r : m_in.running) m_live.append({r.agentSessionRef, r.agentId, r.uid});
        for (const SavedWindow &w : m_view.windows)
            for (const SessionEntry &s : w.sessions) {
                // Ein laufender Agent ohne bekannte Kennung hat wahrscheinlich noch das Gespräch aus der Sicht.
                const auto r = m_running.constFind(s.uid);
                if (r != m_running.cend() && !r->agentId.isEmpty() && r->agentSessionRef.isEmpty()) {
                    Conversation c = conversationOf(s);
                    c.agentId = r->agentId;
                    m_live.append(c);
                }
            }

        for (int i = 0; i < m_view.windows.size(); ++i) window(i);

        if (m_view.activeWindow >= 0 && m_view.activeWindow < m_view.windows.size()) {
            const SavedWindow &w = m_view.windows.at(m_view.activeWindow);
            const QString uid = w.sessions.value(w.activeSession).uid;
            if (m_seen.contains(uid)) m_plan.focusSession = uid;
        }
        return m_plan;
    }

private:
    void note(const SessionEntry &s, int window, Reason r, const QString &detail = {}) { m_plan.notes.append({s.uid, window, r, detail}); }

    void window(int index)
    {
        const SavedWindow &w = m_view.windows.at(index);
        PlannedWindow out;
        QList<int> newIndex;
        for (const SessionEntry &s : w.sessions) {
            PlannedPane pane;
            if (session(s, index, &pane)) {
                newIndex.append(int(out.panes.size()));
                out.panes.append(pane);
            } else {
                newIndex.append(-1);
            }
        }
        const auto layout = reducedLayout(w.layout, newIndex);
        if (!layout) return;
        out.windowId = m_plan.nextWindowId++;
        for (PlannedPane &p : out.panes) p.paneId = m_plan.nextPaneId++;
        out.source = index;
        out.partial = out.panes.size() < w.sessions.size();
        out.name = w.name;
        out.group = w.group;
        out.activePane = qMax(0, newIndex.value(w.activeSession, -1));
        out.layout = *layout;
        m_plan.windows.append(out);
    }

    /// Plant eine Sitzung; `false`, wenn sie nicht angelegt wird.
    bool session(const SessionEntry &saved, int window, PlannedPane *pane)
    {
        if (m_seen.contains(saved.uid)) {
            note(saved, window, Reason::DuplicateSession);
            return false;
        }
        if (m_running.contains(saved.uid)) {
            m_seen.insert(saved.uid);
            m_plan.kept.append(saved.uid);
            return false;
        }
        if (saved.kind == SessionKind::Shell && !saved.workingDir.isEmpty()) {
            if (reachesOut(saved.workingDir, m_in.outside)) {
                note(saved, window, Reason::NetworkPath, saved.workingDir);
            } else if (m_in.directoryExists && !m_in.directoryExists(saved.workingDir)) {
                note(saved, window, Reason::DirectoryMissing, saved.workingDir);
                return false;
            }
        }
        m_seen.insert(saved.uid);
        pane->session = saved;
        agent(&pane->session, window, &pane->startAgent);
        role(&pane->session, window);
        if (const QString path = otherNetworkPath(pane->session, m_in.outside); !path.isEmpty()) note(saved, window, Reason::NetworkPath, path);
        effects(pane->session, window);
        return true;
    }

    void effects(const SessionEntry &s, int window)
    {
        const auto add = [&](Effect::Kind kind, const QString &text) {
            if (!text.isEmpty()) m_plan.effects.append({kind, s.uid, window, text});
        };
        if (s.kind == SessionKind::Shell) add(Effect::Kind::Program, s.program);
        add(Effect::Kind::StartLine, s.agentCommand);
        if (s.kind == SessionKind::Shell && reachesOut(s.workingDir, m_in.outside)) add(Effect::Kind::NetworkPath, s.workingDir);
        add(Effect::Kind::NetworkPath, otherNetworkPath(s, m_in.outside));
    }

    void agent(SessionEntry *s, int window, bool *start)
    {
        if (!runsAgents(s->kind)) {
            removeAgent(s);
            return;
        }
        if (s->agentCommand.isEmpty() && !programIsAgent(*s)) {
            // Ohne Startzeile startet hier nichts. Die Kennung belegte sonst ein Gespräch, das eine andere Sitzung
            // fortsetzen kann.
            if (!s->agentSessionRef.isEmpty()) note(*s, window, Reason::StartLineUnknown);
            removeAgent(s);
            return;
        }
        const Conversation c = conversationOf(*s);
        for (const auto &[list, reason] : {std::pair{&m_live, Reason::ConversationRunning}, std::pair{&m_planned, Reason::ConversationTwice}}) {
            for (const Conversation &other : *list) {
                if (!c.matches(other)) continue;
                note(*s, window, reason, other.sessionUid);
                // Ganz ohne Agent: Nur vorgemerkt startete ihn der nächste Neustart ein zweites Mal.
                removeAgent(s);
                return;
            }
        }
        if (c.known()) m_planned.append(c);

        // Die Auswahl des Gesprächs steht nur noch in der Kennung. „Jüngstes hier fortsetzen“ in der Zeile träfe
        // sonst ein Gespräch, das anderswo läuft.
        const QString line = s->agentCommand.isEmpty() ? s->program : s->agentCommand;
        const bool chosen = c.known() || AgentRegistry::cleanStartLine(line).simplified() != line.simplified();
        s->agentSessionRef = c.ref;
        s->agentCommand = AgentRegistry::cleanStartLine(s->agentCommand);
        s->program = AgentRegistry::cleanStartLine(s->program);
        if (m_plan.foreign) {
            // Mit Kennung nimmt `restorePlan` den Rest einer älteren Fassung heraus, hier gibt es danach keine mehr.
            s->agentCommand = AgentRegistry::withoutLeftOverRef(s->agentCommand, c.ref);
            s->program = AgentRegistry::withoutLeftOverRef(s->program, c.ref);
            s->agentSessionRef.clear();
            const LineConversation::Kind left = leftInLines(*s);
            if (!c.lineRef.isEmpty() || left == LineConversation::Kind::Chosen) note(*s, window, Reason::ConversationInLine, c.lineRef);
            else if (left == LineConversation::Kind::Unknown) note(*s, window, Reason::ConversationUnknown, c.ref);
            else if (chosen) note(*s, window, Reason::ConversationElsewhere, c.ref);
        }
        if (!m_in.startAgents && programIsAgent(*s)) {
            // Als Programm startete er mit der Sitzung. Als getippte Zeile bleibt er vorgemerkt.
            if (s->agentCommand.isEmpty()) {
                s->agentCommand = s->program;
                s->agentId = c.agentId;
            }
            s->program.clear();
        }
        *start = m_in.startAgents;
    }

    void role(SessionEntry *s, int window)
    {
        using hierarchy::Membership;
        using hierarchy::Role;
        const auto wanted = s->node ? std::optional(Membership{s->uid, *s->node, s->role, s->reviewProfile}) : std::nullopt;
        const auto drop = [s] {
            s->node.reset();
            s->role = Role::None;
            s->reviewProfile.clear();
        };
        // Steht sie im Aufbau noch, gilt das, sobald sie wieder da ist. Die Sicht dreht es nicht zurück.
        if (const auto here = m_in.structure.membershipOf(s->uid)) {
            if (!wanted || !samePost(*wanted, *here)) note(*s, window, Reason::RoleDiffersHere);
            s->node = here->node;
            s->role = here->role;
            s->reviewProfile = here->reviewProfile;
            return;
        }
        if (!wanted) {
            drop();
            return;
        }
        if (!m_in.structure.hasNode(wanted->node)) {
            note(*s, window, Reason::NodeMissing, wanted->node.id);
            drop();
            return;
        }
        const hierarchy::RoleTraits &t = hierarchy::traits(wanted->role);
        if (!(wanted->node.kind == hierarchy::NodeKind::Project ? t.atProject : t.atFamily)) {
            note(*s, window, Reason::RoleMisplaced);
            drop();
            return;
        }
        if (t.uniquePerNode) {
            for (const Membership &m : std::as_const(m_members)) {
                if (m.node != wanted->node || m.role != wanted->role) continue;
                note(*s, window, Reason::RoleTaken, m.sessionUid);
                drop();
                return;
            }
        }
        m_members.append(*wanted);
    }

    const SavedView &m_view;
    const PlanInput &m_in;
    Plan m_plan;
    QHash<QString, RunningSession> m_running;
    QSet<QString> m_seen;                      ///< laufende und geplante Sitzungen der Sicht
    QList<Conversation> m_live;
    QList<Conversation> m_planned;
    QList<hierarchy::Membership> m_members;    ///< Aufbau hier, dazu die eben vergebenen Rollen
};

}  // namespace

bool preventsSession(Reason r) { return r == Reason::DirectoryMissing || r == Reason::DuplicateSession; }

bool isForeign(const SavedView &view, const QString &installation) { return installation.isEmpty() || view.installation != installation; }

Plan planRestore(const SavedView &view, const PlanInput &input) { return Planner(view, input).run(); }

}  // namespace qtmux::savedview
