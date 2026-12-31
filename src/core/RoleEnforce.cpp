#include "RoleEnforce.h"

#include <QCoreApplication>

#include <algorithm>
#include <optional>

namespace qtmux::roleenforce {

using roleaccess::Action;
using roleaccess::Caller;
using roleaccess::Reason;
using mcptoolroles::TargetKind;

namespace {

QString tr(const char *text) { return QCoreApplication::translate("qtmux::roleenforce", text); }

}  // namespace

bool switchable(bool windows) { return !windows; }

roleaudit::Mode effectiveMode(roleaudit::Mode stored, bool switchableHere)
{
    return stored == roleaudit::Mode::Enforce && !switchableHere ? roleaudit::Mode::Log : stored;
}

QString unknownCallerKey(UnknownCaller u)
{
    switch (u) {
    case UnknownCaller::Allow: return QStringLiteral("allow");
    case UnknownCaller::Read: return QStringLiteral("read");
    case UnknownCaller::Deny: return QStringLiteral("deny");
    }
    return QStringLiteral("allow");
}

UnknownCaller unknownCallerFromKey(const QString &key)
{
    const QString k = key.trimmed().toLower();
    if (k == QLatin1String("read")) return UnknownCaller::Read;
    if (k == QLatin1String("deny")) return UnknownCaller::Deny;
    return UnknownCaller::Allow;
}

bool changesNothing(const QString &tool)
{
    if (tool == QLatin1String("whoami") || tool == QLatin1String("message_status")) return true;
    const std::optional<mcptoolroles::ToolRule> rule = mcptoolroles::ruleFor(tool);
    if (!rule || rule->checks.isEmpty()) return false;
    for (const mcptoolroles::Check &c : rule->checks)
        if (c.action != Action::View && c.action != Action::ReadScreen) return false;
    return true;
}

QString reasonText(Reason r)
{
    switch (r) {
    case Reason::None: return {};
    case Reason::StructureHumanOnly: return tr("Den Aufbau aus Familien, Projekten und Rollen ändert nur der Mensch.");
    case Reason::GlobalSettingHumanOnly: return tr("Globale Einstellungen ändert nur der Mensch.");
    case Reason::BadTarget: return tr("Diese Handlung passt nicht zu diesem Ziel.");
    case Reason::TargetOutsideHierarchy: return tr("Das Ziel gehört zu keinem Projekt und keiner Familie.");
    case Reason::NotVisible: return tr("Diese Sitzung liegt außerhalb Ihres Blicks.");
    case Reason::NotControllable: return tr("Diese Sitzung steuern Sie nicht.");
    case Reason::MessageOutsideChain:
        return tr("Nachrichten gehen nach oben oder an Sitzungen, die Sie führen.");
    case Reason::OnlyForSelf: return tr("Das gilt nur für die eigene Sitzung.");
    case Reason::CreateNotPermitted: return tr("Ihre Rolle legt hier keine Sitzungen an.");
    case Reason::SessionLimitReached: return tr("Das Projekt hat die Höchstzahl an Sitzungen erreicht.");
    case Reason::UnboundedTarget:
        return tr("„Alle, auch künftige“ ist für eine Rolle nicht möglich; nennen Sie die Sitzungen.");
    case Reason::EmptyTarget: return tr("Das Ziel enthält keine Sitzung.");
    case Reason::PeerCoordinator: return tr("Coordinators desselben Projekts steuern einander nicht.");
    case Reason::FocusHumanOnly: return tr("Den Fokus wechselt nur der Mensch.");
    }
    return {};
}

QJsonObject Verdict::toJson() const
{
    return QJsonObject{{"error", "role-denied"}, {"reason", reason}, {"message", message}};
}

bool hasSetup(const Hierarchy &h)
{
    return h.hasMemberships() || !h.projects().isEmpty() || !h.families().isEmpty();
}

bool treatAsUnknown(const Caller &c, UnknownCaller u)
{
    if (c.kind == Caller::Kind::Unrecognized) return true;
    return c.kind == Caller::Kind::Session && c.source == Caller::Source::Claimed && u != UnknownCaller::Allow;
}

namespace {
/// Ablehnungen, die von keinem Sitzungsziel abhängen.
bool targetIndependent(Reason r)
{
    switch (r) {
    case Reason::StructureHumanOnly:
    case Reason::GlobalSettingHumanOnly:
    case Reason::CreateNotPermitted:
    case Reason::SessionLimitReached:
    case Reason::UnboundedTarget:
    case Reason::FocusHumanOnly:
    case Reason::BadTarget:
        return true;
    default:
        return false;
    }
}
}  // namespace

static Verdict unknownCallerRefused()
{
    Verdict v;
    v.refused = true;
    v.reason = QStringLiteral("unknown-caller");
    v.message = tr("QTmux erkennt den Aufrufer nicht; Aufrufe ohne erkannte Sitzung sind abgeschaltet.");
    return v;
}

Verdict judgeWithoutStructure(UnknownCaller uc, const Caller &c, const QString &tool)
{
    if (uc == UnknownCaller::Deny && treatAsUnknown(c, uc)) return unknownCallerRefused();
    Verdict v;
    if (c.kind == Caller::Kind::Human || changesNothing(tool)) return v;
    v.refused = true;
    v.reason = QStringLiteral("structure-not-loaded");
    v.message = tr("QTmux konnte nicht laden, wer hier was darf; bis der Mensch das behoben hat, ist nur Lesen erlaubt.");
    return v;
}

Verdict judge(roleaudit::Mode mode, UnknownCaller uc, const Hierarchy &h, const Caller &c, const QString &tool,
              const roleaudit::Evaluation &ev)
{
    Verdict v;
    if (mode != roleaudit::Mode::Enforce || !hasSetup(h)) return v;
    if (c.kind == Caller::Kind::Human) return v;
    if (treatAsUnknown(c, uc)) {
        if (uc == UnknownCaller::Deny) {
            v = unknownCallerRefused();
        } else if (uc == UnknownCaller::Read && !changesNothing(tool)) {
            v.refused = true;
            v.reason = QStringLiteral("unknown-caller-read-only");
            v.message = tr("QTmux erkennt den Aufrufer nicht; ohne erkannte Sitzung ist nur Lesen erlaubt.");
        }
        return v;
    }
    // D2: Für eine Rolle sehen „gibt es nicht“, „gehört zu keinem Knoten“, „enthält keine
    // Sitzung“ und „liegt außerhalb des Blicks“ gleich aus (ein Grund, ein Satz); sonst verriete
    // die Ablehnung, was es außerhalb gibt. Die Unterscheidung bleibt im Protokoll des Menschen
    // (`roles/checkLog`). Geurteilt wird über den GANZEN Aufruf, bevor ein genauer Grund
    // hinausgeht: Sonst verriete bei mehreren Zielen die Reihenfolge der Prüfungen, ob ein
    // verborgenes Ziel existiert (Befunde der Sicherheitsprüfung zu 224bddc und 6cf89e8).
    const bool limited = roleaccess::restricted(h, c);
    auto unseen = [&v] {
        v.refused = true;
        v.reason = roleaccess::reasonKey(Reason::NotVisible);
        v.message = tr("Dieses Ziel gibt es nicht, oder es liegt außerhalb Ihres Blicks.");
        return v;
    };
    const auto relevant = [](const roleaudit::Denial &d) {
        return d.targetKind != TargetKind::AllSessions && d.targetKind != TargetKind::Senders;
    };
    if (limited) {
        // Zuerst, was von keinem Ziel abhängt (erschaffen, Fokus, Aufbau, Einstellungen): Diese
        // Ablehnung ist dieselbe, gleich wie es um die übrigen Ziele steht.
        for (const roleaudit::Denial &d : ev.denials) {
            if (!relevant(d) || !targetIndependent(d.decision.reason)) continue;
            v.refused = true;
            v.reason = roleaccess::reasonKey(d.decision.reason);
            v.message = reasonText(d.decision.reason);
            return v;
        }
        for (const roleaudit::EvalError &e : ev.errors)
            if (e.key == QLatin1String("target-unresolved")) return unseen();
        QStringList reports;
        bool reportsRead = false;
        for (const roleaudit::Denial &d : ev.denials) {
            if (!relevant(d)) continue;
            const Reason r = d.decision.reason;
            if (r == Reason::NotVisible || r == Reason::TargetOutsideHierarchy || r == Reason::EmptyTarget)
                return unseen();
            // Auch der Grund einer anderen Ablehnung (steuern, Nachricht) verriete ein Ziel, das
            // die Rolle nicht kennt (nicht sichtbar, nicht die Stelle, der sie meldet).
            if (d.targetUid.isEmpty() || d.targetUid == c.sessionUid) continue;
            if (!reportsRead) { reports = roleaccess::reportTargets(h, c.sessionUid); reportsRead = true; }
            if (!reports.contains(d.targetUid)
                && !roleaccess::decide(h, c, roleaccess::Action::View, roleaccess::Target::session(d.targetUid)).allowed)
                return unseen();
        }
        // Abgelehnt wegen eines bekannten Ziels, und ein optional genanntes Ziel gab es nicht:
        // Gäbe es es (verborgen), lautete die Antwort `not-visible`; also auch hier.
        if (!ev.namedButEmpty.isEmpty() && std::any_of(ev.denials.cbegin(), ev.denials.cend(), relevant))
            return unseen();
    }
    for (const roleaudit::Denial &d : ev.denials) {
        if (!relevant(d)) continue;
        v.refused = true;
        v.reason = roleaccess::reasonKey(d.decision.reason);
        v.message = reasonText(d.decision.reason);
        return v;
    }
    // 🔑 Lieber nein als ungeprüft: Ließ sich eine Prüfung nicht beurteilen (Ziel nicht
    // auflösbar, ungültige Kennung), lehnt `enforce` ab. Sonst wäre eine fehlerhafte Angabe
    // der Weg an der Regel vorbei (eine gestrichene Quelle macht aus einer Liste „alle“).
    if (!ev.errors.isEmpty()) {
        v.refused = true;
        v.reason = ev.errors.first().key.isEmpty() ? QStringLiteral("role-check-failed") : ev.errors.first().key;
        v.message = tr("Die Angaben dieses Aufrufs ließen sich nicht prüfen; unter der Rechte-Regel wird er darum abgelehnt.");
    }
    return v;
}

Verdict checkFailed()
{
    Verdict v;
    v.refused = true;
    v.reason = QStringLiteral("role-check-failed");
    v.message = tr("Die Angaben dieses Aufrufs ließen sich nicht prüfen; unter der Rechte-Regel wird er darum abgelehnt.");
    return v;
}

Verdict untraceableCaller()
{
    Verdict v;
    v.refused = true;
    v.reason = QLatin1String(kUntraceableCaller);
    v.message = tr("Ein Aufrufer, der sich nicht mehr feststellen lässt, wird nicht bedient.");
    return v;
}

Verdict unidentifiedProgram()
{
    Verdict v;
    v.refused = true;
    v.reason = QLatin1String(kUnidentifiedProgram);
    v.message = tr("QTmux kann das Programm hinter diesem Aufruf nicht feststellen, etwa weil es unter einem anderen "
                   "Benutzer läuft. Solange Rechte durchgesetzt werden, wird der Aufruf darum abgelehnt.");
    return v;
}

Verdict withoutRoleRefused()
{
    Verdict v;
    v.refused = true;
    v.reason = QStringLiteral("without-role-not-allowed");
    v.message = tr("Solange Rechte durchgesetzt werden, entsteht über MCP keine Sitzung ohne Rolle: Für sie gälte keine "
                   "Einschränkung. Lassen Sie withoutRole weg.");
    return v;
}

}  // namespace qtmux::roleenforce
