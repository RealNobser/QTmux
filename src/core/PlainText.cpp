#include "PlainText.h"

#include <QStringList>

namespace qtmux::plaintext {

namespace {

/// Codepunkt an `i`; `width` = belegte UTF-16-Einheiten.
char32_t codePointAt(const QString &s, qsizetype i, int *width)
{
    const QChar c = s.at(i);
    if (c.isHighSurrogate() && i + 1 < s.size() && s.at(i + 1).isLowSurrogate()) {
        *width = 2;
        return QChar::surrogateToUcs4(c, s.at(i + 1));
    }
    *width = 1;
    return c.unicode();
}

bool forbidden(char32_t cp)
{
    switch (QChar::category(cp)) {
    case QChar::Other_Control:
    case QChar::Other_Format:       // Richtungszeichen, Zeichen ohne Breite, Tag-Zeichen …
    case QChar::Other_Surrogate:
    case QChar::Separator_Line:
    case QChar::Separator_Paragraph:
        return true;
    default:
        return false;
    }
}

QString spaced(const QString &text, bool multiLine)
{
    QString out;
    out.reserve(text.size());
    for (qsizetype i = 0; i < text.size();) {
        int width = 1;
        const char32_t cp = codePointAt(text, i, &width);
        if (forbidden(cp) && !(multiLine && cp == U'\n')) out += QLatin1Char(' ');
        else out += QStringView(text).sliced(i, width);
        i += width;
    }
    return out;
}

}  // namespace

bool hasForbidden(const QString &text, bool multiLine)
{
    for (qsizetype i = 0; i < text.size();) {
        int width = 1;
        const char32_t cp = codePointAt(text, i, &width);
        if (forbidden(cp) && !(multiLine && cp == U'\n')) return true;
        i += width;
    }
    return false;
}

QString tidy(const QString &text)
{
    QString t = text;
    t.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    t.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    t.replace(QLatin1Char('\t'), QLatin1String("  "));
    return t.trimmed();
}

QString oneLine(const QString &text, int maxLen)
{
    QString t = spaced(text, false).simplified();
    if (t.size() <= maxLen) return t;
    t.truncate(maxLen);
    if (!t.isEmpty() && t.back().isHighSurrogate()) t.chop(1);   // kein halbes Zeichen am Schnitt
    return t.trimmed();
}

QString quoted(const QString &text)
{
    QStringList lines = spaced(text, true).split(QLatin1Char('\n'));
    for (QString &l : lines) l.prepend(QLatin1String("> "));
    return lines.join(QLatin1Char('\n'));
}

}  // namespace qtmux::plaintext
