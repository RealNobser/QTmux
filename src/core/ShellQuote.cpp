#include "ShellQuote.h"

#include <QChar>
#include <QList>

#include <algorithm>

namespace qtmux::shellquote {

bool hasForbidden(const QString &s)
{
    for (const char32_t c : s.toUcs4()) {
        switch (QChar::category(c)) {
        case QChar::Other_Control:        // U+0000–001F, U+007F–009F
        case QChar::Other_Format:         // Richtungszeichen, Nullbreite, Tags
        case QChar::Other_Surrogate:      // halbes Zeichen
        case QChar::Separator_Line:       // U+2028
        case QChar::Separator_Paragraph:  // U+2029
            return true;
        default:
            break;
        }
        // U+FFFD: `QUrl` setzt es still für Bytes ein, die kein UTF-8 sind; der Name zeigte auf eine andere
        // Datei. Dazu Buchstaben, die man nicht sieht (Hangul-Füller).
        if (c == 0xFFFD || c == 0x115F || c == 0x1160 || c == 0x3164 || c == 0xFFA0 || c == 0x034F) return true;
    }
    return false;
}

bool isStrict(char32_t c)
{
    if (c < 0x80)
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '/' || c == '.' || c == '_'
               || c == '-' || c == ':';
    const bool selector = (c >= 0xFE00 && c <= 0xFE0F) || (c >= 0xE0100 && c <= 0xE01EF) || (c >= 0x180B && c <= 0x180F);
    return (QChar::isLetterOrNumber(c) || QChar::isMark(c)) && !selector;
}

namespace {

bool isAsciiWord(QChar c)
{
    const char16_t u = c.unicode();
    return (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9') || u == '_' || u == '.'
           || u == '/' || u == '-';
}

/// Braucht in keiner Shell Anführungszeichen.
bool isPlain(const QString &s)
{
    return !s.startsWith(QLatin1Char('-')) && std::all_of(s.cbegin(), s.cend(), isAsciiWord);
}

QString inSingle(const QString &body) { return QLatin1Char('\'') + body + QLatin1Char('\''); }

}  // namespace

Result quote(const QString &path, Style style)
{
    if (path.isEmpty()) return {Refusal::Empty, {}};
    if (hasForbidden(path)) return {Refusal::ControlCharacter, {}};

    switch (style) {
    case Style::Posix: {
        if (isPlain(path)) return {Refusal::None, path};
        // In einfachen Anführungszeichen ist alles wörtlich, auch `!`; nur `'` selbst geht nicht.
        QString body = path;
        body.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
        return {Refusal::None, inSingle(body)};
    }
    case Style::Fish: {
        if (isPlain(path)) return {Refusal::None, path};
        // Anders als in POSIX wirken `\\` und `\'` auch in einfachen Anführungszeichen.
        QString body = path;
        body.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
        body.replace(QLatin1Char('\''), QStringLiteral("\\'"));
        return {Refusal::None, inSingle(body)};
    }
    case Style::PowerShell: {
        if (isPlain(path)) return {Refusal::None, path};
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
    case Style::Strict: {
        const auto points = path.toUcs4();
        const bool option = path.startsWith(QLatin1Char('-'));
        return !option && std::all_of(points.cbegin(), points.cend(), isStrict) ? Result{Refusal::None, path}
                                                                               : Result{Refusal::NeedsQuoting, {}};
    }
    }
    return {Refusal::NeedsQuoting, {}};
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
    return Style::Strict;
}

}  // namespace qtmux::shellquote
