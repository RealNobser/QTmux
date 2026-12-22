#include "PathReader.h"

#include "AgentPresence.h"

#include <QStringList>

#include <algorithm>

namespace qtmux::pathreader {

void EmptyLine::sent(const QByteArray &data)
{
    if (data.isEmpty()) return;
    m_proven = false;
    const qsizetype enter = std::min({data.indexOf('\r') < 0 ? data.size() : data.indexOf('\r'),
                                      data.indexOf('\n') < 0 ? data.size() : data.indexOf('\n')});
    // Nach dem Enter (oder vor dem ersten Prompt) kam noch etwas: Es kann schon in der nächsten Zeile stehen.
    if (m_ended || enter + 1 < data.size()) m_nextCounts = false;
    m_ended = m_ended || enter < data.size();
    const qsizetype last = std::max(data.lastIndexOf('\r'), data.lastIndexOf('\n'));
    m_length = last < 0 ? m_length + int(data.size()) : int(data.size() - 1 - last);
}

void EmptyLine::interruptKey()
{
    m_proven = false;
    m_ended = true;
    // Zwei Strg+C ohne Prompt dazwischen: Dessen zweiter Prompt käme womöglich erst nach der nächsten Zeile.
    m_nextCounts = !m_interrupted;
    m_interrupted = true;
    m_length = 0;
}

void EmptyLine::promptShown()
{
    m_seen = true;
    m_interrupted = false;
    // Etwas Getipptes ohne Enter steht noch in der Zeile, gleich wer die Marke schrieb.
    if (!m_ended && !m_proven) m_nextCounts = false;
    m_proven = m_nextCounts;
    if (m_nextCounts) m_ended = false;
}

Target decide(const Probe &p)
{
    using shellquote::Style;
    Target t;
    const bool measured = p.local && p.foreground > 0;
    const bool shell = measured && isShellProcessName(p.name) && !p.others;
    if (shell && p.emptyLine) {
        t.accepts = true;
        t.style = shellquote::styleForProgram(p.name);
        t.why = t.style == Style::Strict ? Why::ShellUnknown : Why::Free;
    } else {
        t.accepts = p.pasteFrame;
        t.why = !measured ? Why::ReaderHidden
                : !shell  ? Why::OtherProgram
                : p.promptSeen ? Why::LineNotEmpty : Why::NoShellMarks;
    }
    // Sicher hier liest nur, was QTmux kennt: eine Shell oder der erkannte Agent. Jedes andere Programm kann
    // weiterreichen (ssh, tmux, screen, sudo, script, picocom …); eine Liste davon wäre nie vollständig.
    const bool here = shell || (measured && p.knownAgent);
    t.elsewhere = !p.local;
    t.maybeElsewhere = measured && !here;
    t.lineEditor = p.lineLimit <= 0;
    if (!here || p.lineLimit > 0) {
        constexpr int kFrame = 12;   // ESC[200~ und ESC[201~
        const int limit = !here && p.lineLimit <= 0 ? kUnmeasuredLimit
                          : here ? p.lineLimit - 1 : std::min(kUnmeasuredLimit, p.lineLimit - 1);
        t.maxBytes = std::max(1, limit - p.typed - (p.pasteFrame ? kFrame : 0));   // 1 = es passt nichts mehr
    }
    return t;
}

}  // namespace qtmux::pathreader
