#pragma once

#include "ShellQuote.h"

#include <QByteArray>
#include <QString>

namespace qtmux::pathreader {

// Wer liest den Text, den ein gezogener Pfad ergibt, und in welchem Zustand ist die Zeile davor
// (QTMUX-171)? Reine Regeln; die Messwerte liefert `Session::pathTarget`.
//
// 🔑 Im Zweifel die strengste Schreibweise oder gar nichts, mit einem Satz.

/// Verfolgt, was seit dem letzten Prompt in die Sitzung geschrieben wurde. `clean` heißt: In der
/// Zeile kann keine Anführung offen sein, denn es kam nichts, was eine öffnet oder eine Zeile von
/// anderswo holt (Verlauf, Ergänzung). Nur dann bedeutet ein maskierter Pfad überall dasselbe.
class LineTrack {
public:
    void feed(const QByteArray &data);
    /// OSC 133;C bzw. 133;A/B der Shell-Integration.
    void commandStarted();
    void promptShown();
    bool clean() const { return !m_line && !m_carry; }
    /// Die Shell hat gemeldet, dass sie am Prompt steht, und seither wurde nichts abgeschickt.
    bool atPrompt() const { return m_fresh && !m_running; }
    /// Bytes seit dem letzten Abschicken.
    int length() const { return m_length; }

private:
    bool m_line = false;      ///< in dieser Zeile kam etwas, das eine Anführung öffnen könnte
    bool m_carry = false;     ///< in einer früheren seit dem letzten Prompt
    bool m_running = false;
    bool m_ahead = false;     ///< während eines Kommandos wurde schon eine Zeile abgeschickt
    bool m_fresh = false;
    int m_length = 0;
};

struct Probe {
    bool localShell = false;       ///< lokale Sitzung im PTY; sonst SSH, seriell, Plugin
    bool programIsAgent = false;   ///< das Programm der Sitzung ist selbst der Agent
    qint64 own = -1;               ///< Prozess der Sitzung
    qint64 foreground = -1;        ///< Vordergrund-Prozessgruppe, -1 = nicht messbar (Windows)
    qint64 agentGroup = -1;        ///< Gruppe des vermerkten Agenten, wie nach dem Start gesehen
    QString name;                  ///< Prozessname zu `foreground`
    bool others = false;           ///< in dieser Gruppe laufen Nachfahren (Skript)
    bool atPrompt = false;         ///< `LineTrack::atPrompt`
    bool lineClean = false;        ///< `LineTrack::clean`
    bool pasteFrame = false;       ///< das Programm hat die Einfügeklammer angefordert (Modus 2004)
    int lineLimit = 0;             ///< zeilenweiser Modus: so viele Bytes passen noch; 0 = keine Grenze
};

struct Target {
    bool accepts = true;           ///< false: Ein Programm liest, das keine Einfügung erwartet
    shellquote::Style style = shellquote::Style::Unknown;
    bool lineClean = false;        ///< false: Eine Anführung kann offen sein
    bool elsewhere = false;        ///< Der Leser läuft (soweit erkennbar) nicht auf diesem Rechner
    int maxBytes = 0;              ///< 0 = keine eigene Grenze
};

Target decide(const Probe &p);

}  // namespace qtmux::pathreader
