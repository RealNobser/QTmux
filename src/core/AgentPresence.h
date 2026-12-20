#pragma once

#include <QString>
#include <QtGlobal>

namespace qtmux {

/// Läuft in einer Sitzung gerade ein Agent — und darf eine eingegebene Zeile als sein
/// Start gelten? (QTMUX-166) Reine Regeln ohne Zustand; die Messwerte liefert die Session.
///
/// Anlass (gemessen 2026-12-19): Die Erkennung lief auf JEDER Zeile, die in die Sitzung
/// geschrieben wurde. Eine Promptzeile an den laufenden Agenten, die mit einem
/// Agentennamen beginnt („claude soll die Tests bauen“), überschrieb die aufbewahrte
/// Startzeile; nach dem Neustart führte QTmux den Prompttext als Kommando aus. Und ein
/// beendeter Agent blieb vermerkt und wurde beim nächsten Start wieder gestartet.

/// Wer hält das Terminal gerade? Abgelesen an der Vordergrund-Prozessgruppe des PTY.
enum class Foreground {
    Unknown,  // nicht ermittelbar (Windows/ConPTY, SSH, seriell, Plugin) — oder ein
              // fremdes Programm hält das Terminal, hinter dem selbst wieder ein Prompt
              // stehen kann (`ssh`, `tmux`): Was dort läuft, sieht man von hier nicht
    Shell,    // die Shell selbst wartet am Prompt (auch eine verschachtelte)
    Other,    // der vermerkte Agent oder etwas, das er gestartet hat
};

struct InputGate {
    /// Der Prozess der Sitzung IST der Agent (als `program` gestartet, ohne Shell davor):
    /// Dann ist jede Eingabe eine Eingabe an ihn.
    bool programIsAgent = false;
    Foreground foreground = Foreground::Unknown;
    /// Nur bei Foreground::Unknown von Belang — die zweitbesten Zeichen:
    bool promptMarkersSeen = false;   // die Shell meldet ihren Zustand (OSC 133)
    bool commandRunning = false;      // zwischen OSC 133;C und ;D
    bool altScreen = false;           // eine Vollbild-Oberfläche hält den Schirm
};

/// Ist `processName` eine interaktive Shell? Für die verschachtelte Shell (`sudo -s`,
/// `nix-shell`, eine von Hand gestartete zweite Shell): Dort hält nicht der Prozess der
/// Sitzung das Terminal, und trotzdem steht ein Prompt. Ein führendes `-` (Login-Shell)
/// zählt nicht zum Namen.
bool isShellProcessName(const QString &processName);

/// Darf eine mit Enter abgeschlossene Zeile als Start eines Agenten gelten?
/// Ohne jedes Zeichen (Unknown, keine Marken, kein Vollbild) bleibt es beim alten
/// Verhalten: ja. Lieber einmal zu viel erkennen als auf einer Plattform gar nicht.
bool inputMayStartAgent(const InputGate &gate);

/// Schonfrist nach dem Absetzen der Startzeile, in der „Shell im Vordergrund“ noch
/// nicht „beendet“ heißt: Die Shell braucht einen Augenblick, bis der Agent läuft.
constexpr qint64 kAgentStartGraceMs = 8000;

/// So lange nach dem Absetzen einer Fortsetzung gilt ein Ende des Agenten als
/// „Fortsetzen gescheitert“ (QTMUX-166). Gemessen endet der Agent dann sofort; erkannt
/// wird es spätestens nach der Anlauf-Frist oben plus einem Prüftakt. Danach ist ein
/// Ende eine Entscheidung des Menschen oder des Agenten und kein Fehlstart.
constexpr qint64 kResumeFailWindowMs = 20000;

/// Darf nach dem Ende des Agenten der EINE frische Versuch abgesetzt werden? Nur, wenn
/// einer hinterlegt ist, das Ende ins Fenster oben fällt und seit dem Absetzen der
/// Fortsetzung niemand etwas eingegeben hat — wer den Agenten selbst beendet (`/exit`,
/// Strg+C), will ihn nicht sofort wiederhaben.
inline bool mayRetryFresh(bool hasFallback, qint64 msSinceStart, bool inputSinceStart) {
    return hasFallback && !inputSinceStart && msSinceStart >= 0
           && msSinceStart < kResumeFailWindowMs;
}

struct PresenceProbe {
    Foreground foreground = Foreground::Unknown;
    /// Seit dem Start wurde mindestens einmal ein anderes Programm im Vordergrund gesehen.
    bool seenRunning = false;
    /// Die damals gesehene Prozessgruppe lebt noch (angehalten mit Strg-Z zählt als lebend).
    bool agentGroupAlive = false;
    qint64 msSinceStart = 0;
};

enum class Presence {
    Running,   // läuft, oder nicht feststellbar: dann bleibt alles, wie es ist
    Starting,  // Startzeile abgesetzt, der Agent ist noch nicht gesehen
    Ended,     // die Shell ist zurück und der Agent ist fort
};

Presence agentPresence(const PresenceProbe &probe);

} // namespace qtmux
