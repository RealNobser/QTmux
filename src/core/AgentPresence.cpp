#include "AgentPresence.h"

#include <QStringList>

namespace qtmux {

bool isShellProcessName(const QString &processName) {
    QString n = processName.trimmed().toLower();
    if (n.startsWith(QLatin1Char('-'))) n.remove(0, 1);
    static const QStringList shells = {
        QStringLiteral("sh"),   QStringLiteral("bash"), QStringLiteral("zsh"),
        QStringLiteral("fish"), QStringLiteral("dash"), QStringLiteral("ksh"),
        QStringLiteral("mksh"), QStringLiteral("tcsh"), QStringLiteral("csh"),
        QStringLiteral("nu"),   QStringLiteral("pwsh"), QStringLiteral("xonsh"),
        QStringLiteral("elvish"), QStringLiteral("ash"),
    };
    return shells.contains(n);
}

bool inputMayStartAgent(const InputGate &gate) {
    if (gate.programIsAgent) return false;
    switch (gate.foreground) {
    case Foreground::Shell: return true;
    case Foreground::Other: return false;
    case Foreground::Unknown: break;
    }
    // Zweitbeste Zeichen. Die Marken der Shell sind genau; das Vollbild ist nur ein
    // Hinweis (nicht jeder Agent nutzt es), schließt aber den Prompt sicher aus.
    if (gate.promptMarkersSeen && gate.commandRunning) return false;
    if (gate.altScreen) return false;
    return true;
}

Presence agentPresence(const PresenceProbe &probe) {
    switch (probe.foreground) {
    case Foreground::Unknown:
    case Foreground::Other:
        return Presence::Running;
    case Foreground::Shell:
        break;
    }
    if (probe.seenRunning)
        return probe.agentGroupAlive ? Presence::Running : Presence::Ended;
    return probe.msSinceStart < kAgentStartGraceMs ? Presence::Starting : Presence::Ended;
}

} // namespace qtmux
