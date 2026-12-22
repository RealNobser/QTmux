#include "PathReader.h"

#include <algorithm>

namespace qtmux::pathreader {

Target decide(const Probe &p)
{
    Target t;
    // Die Marke spricht für die Shell der Sitzung. Messbar gilt sie nur, solange genau die das Terminal
    // hält und selbst liest: nicht nach `exec vim`, nicht, wenn ein Programm in ihrer Gruppe läuft.
    // Sonst bleibt nur, was die Marken selbst sagen; PowerShell und viele Rechner am anderen Ende melden
    // den Beginn eines Befehls nicht, dort kann der Text also in einem laufenden Programm landen.
    const bool atPrompt = p.promptSeen && (p.measured ? p.ownShell && p.shell && !p.others : !p.commandRunning);
    t.accepts = !p.hidesInput && (p.pasteFrame || atPrompt);
    t.why = t.accepts      ? Why::Accepted
            : p.hidesInput ? Why::InputHidden
            : !p.measured ? Why::ReaderHidden
            : p.ownShell && p.shell && !p.others ? Why::NoShellMarks : Why::NotAsked;
    // Sicher hier liest nur, was QTmux kennt: eine Shell oder der erkannte Agent. Jedes andere Programm kann
    // weiterreichen (ssh, tmux, screen, sudo, script, picocom …); eine Liste davon wäre nie vollständig.
    const bool here = p.measured && (p.shell || p.knownAgent);
    t.elsewhere = !p.local;
    t.maybeElsewhere = p.measured && !here;
    // Die Hälfte bleibt für das, was schon in der Zeile steht: Darüber verwirft der Kern still.
    const int limit = std::min(here ? 1 << 30 : kUnmeasuredLimit, p.lineLimit > 0 ? p.lineLimit : 1 << 30);
    if (limit < 1 << 30) t.maxBytes = limit / 2;
    return t;
}

}  // namespace qtmux::pathreader
