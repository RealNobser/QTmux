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
}

void EmptyLine::interruptKey()
{
    m_proven = false;
    m_ended = true;
    // Zwei Strg+C ohne Prompt dazwischen: Dessen zweiter Prompt käme womöglich erst nach der nächsten Zeile.
    m_nextCounts = !m_interrupted;
    m_interrupted = true;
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
        t.why = measured && !shell ? Why::OtherProgram : p.promptSeen ? Why::LineNotEmpty : Why::NoShellMarks;
    }
    static const QStringList remote{QStringLiteral("ssh"), QStringLiteral("mosh"), QStringLiteral("mosh-client"),
                                    QStringLiteral("telnet"), QStringLiteral("docker"), QStringLiteral("podman"),
                                    QStringLiteral("kubectl")};
    t.elsewhere = !p.local || (measured && remote.contains(p.name));
    if (!measured) t.maxBytes = kUnmeasuredLimit;
    // Auf der leeren Zeile zählt nur der Pfad; sonst kann davor schon etwas stehen.
    else if (p.lineLimit > 0) t.maxBytes = p.emptyLine ? p.lineLimit - 1 : p.lineLimit / 2;
    else if (t.elsewhere) t.maxBytes = kUnmeasuredLimit;
    return t;
}

}  // namespace qtmux::pathreader
