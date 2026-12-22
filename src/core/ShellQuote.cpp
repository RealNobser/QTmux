#include "ShellQuote.h"

#include <QChar>

#include <algorithm>

namespace qtmux::shellquote {

namespace {

/// Zeichen, die in keine Eingabezeile gehören: Sie schickten ab, wirkten als Taste oder zeigten
/// etwas anderes an, als dasteht.
bool hasForbidden(const QString &s)
{
    for (qsizetype i = 0; i < s.size(); ++i) {
        const QChar c = s.at(i);
        if (c.isHighSurrogate()) {
            if (i + 1 >= s.size() || !s.at(i + 1).isLowSurrogate()) return true;
            ++i;
            continue;
        }
        if (c.isLowSurrogate()) return true;
        switch (c.category()) {
        case QChar::Other_Control:        // U+0000–001F, U+007F–009F
        case QChar::Separator_Line:       // U+2028
        case QChar::Separator_Paragraph:  // U+2029
            return true;
        default:
            break;
        }
        const char16_t u = c.unicode();
        if ((u >= 0x202A && u <= 0x202E) || (u >= 0x2066 && u <= 0x2069)) return true;
    }
    return false;
}

bool isAsciiWord(QChar c)
{
    const char16_t u = c.unicode();
    return (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9') || u == '_' || u == '.'
           || u == '/' || u == '-';
}

/// Braucht in keiner Shell Anführungszeichen.
bool isPlain(const QString &s, bool backslashAndColon)
{
    if (s.startsWith(QLatin1Char('-'))) return false;
    return std::all_of(s.cbegin(), s.cend(), [&](QChar c) {
        return isAsciiWord(c) || (backslashAndColon && (c == QLatin1Char('\\') || c == QLatin1Char(':')));
    });
}

QString inSingle(const QString &body) { return QLatin1Char('\'') + body + QLatin1Char('\''); }

}  // namespace

Result quote(const QString &path, Style style)
{
    if (path.isEmpty()) return {Refusal::Empty, {}};
    if (hasForbidden(path)) return {Refusal::ControlCharacter, {}};

    switch (style) {
    case Style::Posix: {
        if (isPlain(path, false)) return {Refusal::None, path};
        // In einfachen Anführungszeichen ist alles wörtlich, auch `!`; nur `'` selbst geht nicht.
        QString body = path;
        body.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
        return {Refusal::None, inSingle(body)};
    }
    case Style::Fish: {
        if (isPlain(path, false)) return {Refusal::None, path};
        // Anders als in POSIX wirken `\\` und `\'` auch in einfachen Anführungszeichen.
        QString body = path;
        body.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
        body.replace(QLatin1Char('\''), QStringLiteral("\\'"));
        return {Refusal::None, inSingle(body)};
    }
    case Style::PowerShell: {
        if (isPlain(path, true)) return {Refusal::None, path};
        // PowerShell nimmt auch die typografischen Zeichen als einfaches Anführungszeichen; jedes
        // steht verdoppelt für sich selbst.
        QString body;
        body.reserve(path.size() + 8);
        for (const QChar c : path) {
            body += c;
            const char16_t u = c.unicode();
            if (u == '\'' || (u >= 0x2018 && u <= 0x201B)) body += c;
        }
        return {Refusal::None, inSingle(body)};
    }
    case Style::Cmd: {
        // `"` lässt sich nicht maskieren (und steht in keinem Windows-Namen). `%name%` ersetzt cmd
        // auch in Anführungszeichen; ein einzelnes `%` bleibt stehen.
        if (path.contains(QLatin1Char('"')) || path.count(QLatin1Char('%')) > 1) return {Refusal::NotInThisShell, {}};
        if (isPlain(path, true) && !path.startsWith(QLatin1Char('/'))) return {Refusal::None, path};
        // Ein `\` vor dem schließenden Anführungszeichen machte Programmen daraus ein Zeichen.
        QString body = path;
        qsizetype tail = 0;
        while (tail < body.size() && body.at(body.size() - 1 - tail) == QLatin1Char('\\')) ++tail;
        body += QString(tail, QLatin1Char('\\'));
        return {Refusal::None, QLatin1Char('"') + body + QLatin1Char('"')};
    }
    case Style::WindowsShell: {
        // Doppelte Anführungszeichen, ohne das, was eine der beiden darin deutet.
        for (const QChar c : path) {
            const char16_t u = c.unicode();
            if (u == '$' || u == '`' || (u >= 0x201C && u <= 0x201E)) return {Refusal::NotInThisShell, {}};
        }
        return quote(path, Style::Cmd);
    }
    case Style::Unknown: {
        if (isPlain(path, false)) return {Refusal::None, path};
        // Doppelte Anführungszeichen kennen alle vier. Darin bleibt nur stehen, was keine von ihnen
        // deutet: nicht `$ ` \ " ! %` und nicht die typografischen `„ “ ”` (PowerShell).
        for (const QChar c : path) {
            const char16_t u = c.unicode();
            if (u == '$' || u == '`' || u == '\\' || u == '"' || u == '!' || u == '%' || (u >= 0x201C && u <= 0x201E))
                return {Refusal::NotInThisShell, {}};
        }
        return {Refusal::None, QLatin1Char('"') + path + QLatin1Char('"')};
    }
    }
    return {Refusal::NotInThisShell, {}};
}

Style styleForProgram(const QString &program)
{
    QString n = program.trimmed().toLower();
    n = n.mid(std::max(n.lastIndexOf(QLatin1Char('/')), n.lastIndexOf(QLatin1Char('\\'))) + 1);
    if (n.startsWith(QLatin1Char('-'))) n.remove(0, 1);   // Login-Shell
    if (n.endsWith(QLatin1String(".exe"))) n.chop(4);
    for (const char *p : {"sh", "bash", "zsh", "dash", "ksh", "mksh", "ash"})
        if (n == QLatin1String(p)) return Style::Posix;
    if (n == QLatin1String("fish")) return Style::Fish;
    if (n == QLatin1String("pwsh") || n == QLatin1String("powershell")) return Style::PowerShell;
    if (n == QLatin1String("cmd")) return Style::Cmd;
    return Style::Unknown;
}

}  // namespace qtmux::shellquote
