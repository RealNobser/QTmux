#pragma once

#include <QString>

namespace qtmux {

/// Woher das Modell am Pane stammt (QTMUX-214). QTmux sieht einen Wechsel im laufenden Agenten nicht; nur was der
/// Agent als Wechsel meldet, darf wie das laufende Modell aussehen.
enum class AgentModelSource {
    None,      ///< kein Modell bekannt
    Chosen,    ///< beim Anlegen gewählt, vom Agenten nicht bestätigt
    Restored,  ///< Stand vor dem letzten Neustart von QTmux
    Start,     ///< gemeldet ohne Angabe eines Wechsels, meist beim Beginn des Gesprächs
    Earlier,   ///< gemeldet, aber eine spätere Meldung nannte kein Modell mehr
    Switched   ///< der Agent hat den Wechsel auf dieses Modell gemeldet
};

/// Was nach einer Meldung OHNE Modell gilt: Der Wert bleibt, sieht aber nicht mehr aktuell aus.
inline AgentModelSource afterReportWithoutModel(AgentModelSource s) {
    return s == AgentModelSource::Start || s == AgentModelSource::Switched ? AgentModelSource::Earlier : s;
}

/// Kurzname für MCP (`list_sessions`, Feld `agentModelSource`).
inline QString agentModelSourceName(AgentModelSource s) {
    switch (s) {
    case AgentModelSource::None:     return QStringLiteral("none");
    case AgentModelSource::Chosen:   return QStringLiteral("chosen");
    case AgentModelSource::Restored: return QStringLiteral("restored");
    case AgentModelSource::Start:    return QStringLiteral("start");
    case AgentModelSource::Earlier:  return QStringLiteral("earlier");
    case AgentModelSource::Switched: return QStringLiteral("switched");
    }
    return QStringLiteral("none");
}

} // namespace qtmux
