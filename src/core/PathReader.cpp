#include "PathReader.h"

#include "AgentPresence.h"

#include <QStringList>

namespace qtmux::pathreader {

namespace {

/// Zeichen, die in einer der Shells eine Anführung oder etwas öffnen, das über den Pfad hinausreicht
/// (`$(`, `<<`, Verlauf), oder das nächste Zeichen deuten.
bool opens(char16_t u)
{
    switch (u) {
    case '\'': case '"': case '`': case '\\': case '$': case '<': case '!': case '^':
        return true;
    default:
        return (u >= 0x2018 && u <= 0x201F) || (u >= 0x80 && u <= 0x9F);
    }
}

/// Länge einer Folge ab `i`, die nichts in die Zeile holt (Pfeil links, Pos1, Entfernen, die
/// Einfügeklammer); 0 = eine andere. 🔑 Nicht dabei: Pfeil rechts und Ende, denn fish, zsh-autosuggestions
/// und PSReadLine übernehmen damit einen Vorschlag aus dem Verlauf, samt Anführungszeichen.
qsizetype harmlessSequence(const QString &s, qsizetype i)
{
    for (const char *seq : {"\x1b[D", "\x1b[H", "\x1bOD", "\x1bOH", "\x1b[3~", "\x1b[200~", "\x1b[201~"}) {
        const QLatin1String q(seq);
        if (QStringView(s).mid(i).startsWith(q)) return q.size();
    }
    return 0;
}

}  // namespace

void LineTrack::feed(const QByteArray &data)
{
    const QString s = QString::fromUtf8(data);
    m_length += int(data.size());
    for (qsizetype i = 0; i < s.size(); ++i) {
        const char16_t u = s.at(i).unicode();
        if (u == '\r' || u == '\n') {
            m_carry = m_carry || m_line;
            m_line = false;
            ++m_pending;
            m_fresh = false;
            m_length = 0;
            continue;
        }
        if (u == 0x03) {   // Strg+C: Jede Shell verwirft damit die ganze Eingabe.
            m_line = m_carry = false;
            m_pending = 0;
            m_fresh = false;
            m_length = 0;
            continue;
        }
        if (u == 0x1b) {
            const qsizetype n = harmlessSequence(s, i);
            if (n > 0) i += n - 1;
            else m_line = true;   // Verlauf, vi-Modus, unbekannt
            continue;
        }
        // Löschen, Anfang, neu zeichnen: Aus einer Zeile ohne Anführung wird keine mit.
        if (u == 0x7f || u == 0x08 || u == 0x15 || u == 0x17 || u == 0x0b || u == 0x01 || u == 0x0c) continue;
        if (u < 0x20 || opens(u)) m_line = true;   // auch Tab: Die Ergänzung kann Anführungszeichen setzen
    }
}

void LineTrack::commandStarted() { m_running = true; }

void LineTrack::promptShown()
{
    m_running = false;
    // Ein Prompt gehört zu EINER abgeschickten Zeile. Stehen noch welche aus (vorausgetippt, oder ein
    // mehrzeiliges Kommando, das lässt sich nicht unterscheiden), sagt er nichts über sie: Die Shell
    // liest sie gleich, und eine davon kann eine Anführung öffnen. Klar ist es erst nach Strg+C.
    if (m_pending > 0) --m_pending;
    if (m_pending > 0) return;
    m_carry = false;
    m_fresh = true;
}

Target decide(const Probe &p)
{
    using shellquote::Style;
    Target t;
    t.lineClean = p.lineClean;
    t.maxBytes = p.lineLimit;
    if (!p.localShell && !p.programIsAgent) {   // am anderen Ende; was dort liest, sieht man nicht
        t.elsewhere = true;
        return t;
    }
    if (p.foreground <= 0) {   // nicht messbar (Windows)
        t.accepts = !p.programIsAgent || p.pasteFrame;
        return t;
    }
    // Der Agent selbst, seine Gruppe hält das Terminal. Sein Eingabefeld ist keine Shell-Zeile.
    if (p.programIsAgent ? p.foreground == p.own : p.agentGroup > 0 && p.foreground == p.agentGroup) {
        t.accepts = p.pasteFrame;
        t.style = Style::Posix;
        t.lineClean = true;
        return t;
    }
    if (!isShellProcessName(p.name) || p.others) {
        t.accepts = p.pasteFrame;
        static const QStringList remote{QStringLiteral("ssh"), QStringLiteral("mosh"), QStringLiteral("mosh-client"),
                                        QStringLiteral("telnet"), QStringLiteral("docker"), QStringLiteral("podman"),
                                        QStringLiteral("kubectl")};
        t.elsewhere = remote.contains(p.name);
        return t;
    }
    // Eine Shell hält das Terminal. Das allein heißt nicht, dass sie am Prompt steht: Sie kann in
    // einem eingebauten Befehl (`read`) warten. Erst ihre eigene Meldung belegt es.
    if (p.atPrompt) t.style = shellquote::styleForProgram(p.name);
    return t;
}

}  // namespace qtmux::pathreader
