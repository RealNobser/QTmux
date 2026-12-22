#pragma once

#include "ShellQuote.h"

#include <QByteArray>
#include <QString>

namespace qtmux::pathreader {

// Wer liest den Text, den ein gezogener Pfad ergibt, und ist die Zeile davor leer (QTMUX-171)? Reine
// Regeln; die Messwerte liefert `Session::pathTarget`.
//
// 🔑 Zwei Zustände, mehr nicht. FREI: Eine Shell steht belegt am Prompt, und die Zeile ist leer; dann
// gilt ihre Schreibweise. Sonst STRENG: nur Namen, die ohne jede Maskierung überall dasselbe bedeuten,
// und nur in ein Programm, das eine Einfügung angefordert hat. Ein früheres Verfolgen der getippten
// Zeichen hatte in jeder Prüfung eine neue Lücke; nicht wieder einführen.

/// Der Beleg für die leere Zeile. Alles, was zum Programm geht, läuft über `sent`, gleich woher.
///
/// Leer ist die Zeile, wenn seit der letzten Marke 133;A kein Byte hinausging und die Marke gilt. Das
/// Zweite ist nötig, weil Vorausgetipptes VOR der Marke hinausgeht und danach trotzdem in der Zeile
/// steht (`sleep 9⏎echo "`). Eine Marke gilt darum nur, wenn seit der letzten gültigen höchstens EINE
/// Zeile abging und nach ihrem Enter nichts mehr. Sonst gilt keine mehr, bis der Mensch Strg+C drückt:
/// Das verwirft die Zeile und alles, was die Shell noch nicht gelesen hat.
class EmptyLine {
public:
    void sent(const QByteArray &data);
    /// Der Mensch drückt Strg+C (die Taste; dasselbe Byte in einer Einfügung oder über MCP zählt nicht).
    void interruptKey();
    void promptShown();
    bool proven() const { return m_proven; }
    /// Bytes, die seit dem letzten Enter hinausgingen.
    int length() const { return m_length; }
    /// Kam je eine Marke? Sonst fehlt die Shell-Integration.
    bool promptSeen() const { return m_seen; }

private:
    bool m_proven = false;
    bool m_seen = false;
    bool m_nextCounts = true;   ///< gilt die nächste Marke?
    bool m_ended = true;        ///< davor darf nichts mehr hinausgehen (Enter, Strg+C, Beginn)
    int m_length = 0;
    bool m_interrupted = false; ///< Strg+C, auf das noch kein Prompt kam
};

struct Probe {
    bool local = false;       ///< lokale Sitzung im PTY; sonst SSH, seriell, Plugin
    qint64 foreground = -1;   ///< Vordergrund-Prozessgruppe, -1 = nicht messbar (Windows)
    QString name;             ///< Prozessname dazu
    bool others = false;      ///< in dieser Gruppe laufen Nachfahren (Skript)
    bool emptyLine = false;   ///< `EmptyLine::proven`
    bool promptSeen = false;  ///< `EmptyLine::promptSeen`
    bool pasteFrame = false;  ///< das Programm hat die Einfügeklammer angefordert (Modus 2004)
    bool knownAgent = false;  ///< die Vordergrundgruppe ist der erkannte Agent dieser Sitzung
    int typed = 0;            ///< `EmptyLine::length`
    int lineLimit = 0;        ///< liest zeilenweise über den Kern: dessen Grenze; 0 = nein oder nicht messbar
};

/// Warum die strenge Form gilt bzw. nichts angenommen wird; die Sätze dazu stehen in `DropText`.
enum class Why {
    Free,             ///< die freie Form gilt
    OtherProgram,     ///< ein Programm hält das Terminal
    ReaderHidden,     ///< SSH, seriell, Plugin, Windows: Es ist nicht messbar, wer liest, also nie frei
    LineNotEmpty,     ///< die Shell meldet Prompts, aber die Zeile ist nicht belegt leer
    NoShellMarks,     ///< es kam nie eine Marke
    ShellUnknown      ///< leer und belegt, aber diese Shell schreibt anders (nu, xonsh, elvish, csh)
};

/// Wo nicht messbar ist, wer am anderen Ende liest, gilt die kleinste bekannte Zeilengrenze (macOS).
inline constexpr int kUnmeasuredLimit = 1000;

struct Target {
    bool accepts = false;
    shellquote::Style style = shellquote::Style::Strict;
    Why why = Why::NoShellMarks;
    bool lineEditor = true;   ///< false: Die Zeile lässt sich nur am Ende ändern (dash)
    bool elsewhere = false;   ///< der Leser läuft sicher nicht auf diesem Rechner
    bool maybeElsewhere = false;   ///< ein Programm, das weiterreichen kann (tmux, sudo, ssh, …)
    int maxBytes = 0;         ///< für den Text samt Einfügeklammer; 0 = keine eigene Grenze
};

Target decide(const Probe &p);

}  // namespace qtmux::pathreader
