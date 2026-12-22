#include "ShellQuote.h"

#include <QChar>
#include <QList>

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
        // Datei. Dazu Buchstaben und Zeichen, die man nicht sieht (Hangul-Füller, Khmer).
        if (c == 0xFFFD || c == 0x115F || c == 0x1160 || c == 0x3164 || c == 0xFFA0 || c == 0x034F
            || c == 0x17B4 || c == 0x17B5 || c == 0x16FE4) return true;
    }
    return false;
}

bool isPlain(char32_t c)
{
    if (c < 0x80)
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '/' || c == '.' || c == '_'
               || c == '-';
    // Variantenwähler sind Zeichen der Art „Mark“, aber unsichtbar.
    const bool selector = (c >= 0xFE00 && c <= 0xFE0F) || (c >= 0xE0100 && c <= 0xE01EF) || (c >= 0x180B && c <= 0x180F);
    const bool modifier = c >= 0x02B0 && c <= 0x02FF;
    return (QChar::isLetterOrNumber(c) || QChar::isMark(c)) && !selector && !modifier;
}

bool isSpace(char32_t c) { return c == 0x20 || c == 0xA0 || c == 0x202F; }

Result quote(const QString &path)
{
    if (path.isEmpty()) return {Refusal::Empty, {}, {}};
    if (hasForbidden(path)) return {Refusal::ControlCharacter, {}, {}};
    const auto points = path.toUcs4();
    // Eine Option bliebe es auch in Anführungszeichen; `..` und `//./…` zeigen woandershin, als dasteht.
    if (points.first() == '-') return {Refusal::NotPlainPath, {}, {}};
    for (const QString &part : path.split(QLatin1Char('/')))
        if (part == QLatin1String(".") || part == QLatin1String("..")) return {Refusal::NotPlainPath, {}, {}};
    const bool drive = points.size() > 1 && points.at(1) == ':' && points.at(0) < 0x80 && QChar::isLetter(points.at(0));
    bool spaces = false;
    for (qsizetype i = 0; i < points.size(); ++i) {
        const char32_t c = points.at(i);
        const bool first = i == 0 || points.at(i - 1) == '/';
        if (!isSpace(c)) {
            // Ein Akzent ohne Buchstaben davor säße auf dem `/`.
            if (!(isPlain(c) || (drive && i == 1)) || (first && QChar::isMark(c))) return {Refusal::Character, {}, QString::fromUcs4(&c, 1)};
            continue;
        }
        spaces = true;
        // Zerfällt der Name, beginnt hier ein eigenes Wort. „-rf“ wäre eine Option, „/etc“ ein anderer
        // Pfad, „.x“ ebenso; nur Buchstaben, Ziffern, `_` und ein einzelner Bindestrich („Foto - Kopie“)
        // gehen. Ein weiteres Leerzeichen und ein verbotenes Zeichen prüft die nächste Runde.
        const char32_t next = i + 1 < points.size() ? points.at(i + 1) : U'/';
        const bool dash = next == '-' && i + 2 < points.size() && isSpace(points.at(i + 2));
        if (isPlain(next) && next != '_' && !dash && !QChar::isLetterOrNumber(next)) return {Refusal::Spacing, {}, {}};
    }
    return {Refusal::None, spaces ? QLatin1Char('\'') + path + QLatin1Char('\'') : path, {}};
}

}  // namespace qtmux::shellquote
