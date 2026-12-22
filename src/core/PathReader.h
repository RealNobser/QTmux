#pragma once

namespace qtmux::pathreader {

// Nimmt das, was gerade liest, einen eingefügten Pfad an (QTMUX-171)? Reine Regel; die Messwerte
// liefert `Session::pathTarget`.
//
// 🔑 Ob die Zeile leer ist, fragt niemand: Es wird nur eingefügt, was in jeder Lage harmlos ist
// (`core/ShellQuote`). Hier geht es allein darum, ob überhaupt etwas liest, das mit einer Einfügung
// rechnet. Dafür gibt es zwei Belege: Das Programm hat die Einfügeklammer angefordert, oder die Shell
// hat ihren Prompt gemeldet. Ohne beides käme der Text in `sleep` oder `cat` an.

struct Probe {
    bool local = false;            ///< lokale Sitzung im PTY; sonst SSH, seriell, Plugin
    bool pasteFrame = false;       ///< das Programm hat die Einfügeklammer angefordert (Modus 2004)
    bool promptSeen = false;       ///< die Shell dieser Sitzung hat je einen Prompt gemeldet (OSC 133)
    bool commandRunning = false;   ///< laut diesen Marken läuft gerade ein Befehl
    bool measured = false;         ///< Vordergrund messbar? Nie unter Windows und am anderen Ende
    bool hidesInput = false;       ///< das Terminal verbirgt gerade, was getippt wird (Passwortabfrage)
    bool ownShell = false;         ///< der Prozess der Sitzung selbst hält das Terminal
    bool others = false;           ///< in seiner Gruppe läuft noch ein Nachfahre (ohne Auftragssteuerung liest der)
    bool shell = false;            ///< im Vordergrund steht eine Shell, auch eine verschachtelte
    bool knownAgent = false;       ///< im Vordergrund steht der erkannte Agent dieser Sitzung
    int lineLimit = 0;             ///< liest zeilenweise über den Kern: dessen Grenze; 0 = nein oder nicht messbar
};

/// Warum nichts angenommen wird; die Sätze dazu stehen in `DropText`.
enum class Why {
    Accepted,
    NoShellMarks,   ///< die Shell der Sitzung hält das Terminal, meldet aber keinen Prompt
    NotAsked,       ///< ein Programm, das keine Einfügung erwartet
    InputHidden,    ///< verdeckte Eingabe: auch mit Klammer und Marke nichts
    ReaderHidden    ///< nicht messbar, wer liest, und keiner der Belege liegt vor
};

/// Wo nicht messbar ist, wer am anderen Ende liest, gilt die kleinste bekannte Zeilengrenze (macOS).
inline constexpr int kUnmeasuredLimit = 1000;

struct Target {
    bool accepts = false;
    Why why = Why::NotAsked;
    bool elsewhere = false;        ///< der Leser läuft sicher nicht auf diesem Rechner
    bool maybeElsewhere = false;   ///< ein Programm, das weiterreichen kann (tmux, sudo, ssh, …)
    int maxBytes = 0;              ///< für den Text; 0 = keine eigene Grenze
};

Target decide(const Probe &p);

}  // namespace qtmux::pathreader
