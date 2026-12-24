#pragma once

#include <QList>

namespace qtmux {

/// Meldezustand einer Sitzung für Statusleiste und Kachel (QTMUX-204), nach Dringlichkeit
/// geordnet: Fehler vor wartet vor steht still.
enum class SessionAlert { None = 0, Stalled = 1, Waiting = 2, Error = 3 };

/// Was gerade zutrifft; mehreres zugleich ist möglich (ein stillstehender Agent, der zuvor einen
/// Fehler meldete). 🔑 Zähler, Kachel und „zur nächsten wechseln“ fragen alle hier, sonst zählte
/// die Leiste eine Sitzung, die der Klick nicht findet.
struct SessionAlerts {
    bool stalled = false;
    bool waiting = false;
    bool error = false;      ///< selbst gemeldet ODER die Verbindung ist fehlgeschlagen

    bool has(SessionAlert a) const
    {
        switch (a) {
        case SessionAlert::Stalled: return stalled;
        case SessionAlert::Waiting: return waiting;
        case SessionAlert::Error:   return error;
        case SessionAlert::None:    break;
        }
        return false;
    }
    SessionAlert worst() const
    {
        return error ? SessionAlert::Error : waiting ? SessionAlert::Waiting
             : stalled ? SessionAlert::Stalled : SessionAlert::None;
    }
};

/// Pulst das Zeichen an der Kachel? „wartet“ und „steht still“ immer, außer es betrifft nur die Sitzung, die der
/// Mensch gerade vor sich hat (`elsewhere` = eine andere trägt den gezeigten Zustand); „Fehler“ nur, solange jemand
/// Aufmerksamkeit fordert: Er bleibt an einer Shell bis zum nächsten Befehl stehen, sie pulste sonst dauernd.
inline bool alertPulses(SessionAlert shown, bool attention, bool elsewhere)
{
    return attention || (elsewhere && (shown == SessionAlert::Waiting || shown == SessionAlert::Stalled));
}

struct SessionAlertEntry {
    int sid = -1;
    SessionAlerts alerts;
};

/// Die nächste Sitzung mit diesem Zustand hinter `from`, in der Reihenfolge von `ordered` und mit
/// Umlauf. Ist `from` die einzige, kommt sie selbst zurück; unbekanntes `from` = von vorn;
/// -1 = es gibt keine.
inline int nextWithAlert(const QList<SessionAlertEntry> &ordered, SessionAlert a, int from)
{
    const qsizetype n = ordered.size();
    qsizetype at = -1;
    for (qsizetype i = 0; i < n && at < 0; ++i)
        if (ordered.at(i).sid == from) at = i;
    for (qsizetype step = 1; step <= n; ++step) {
        const SessionAlertEntry &e = ordered.at((at + step) % n);
        if (e.alerts.has(a)) return e.sid;
    }
    return -1;
}

} // namespace qtmux
