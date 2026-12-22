#include "TypedLine.h"

namespace qtmux {

void TypedLine::discard()
{
    m_text.fill(QChar(u'\0'));
    m_text.clear();
    m_tooLong = false;
}

TypedLine::Step TypedLine::input(char c)
{
    const auto u = static_cast<unsigned char>(c);
    if (c == '\r' || c == '\n') return Step::Submitted;
    if (c == '\x7f' || c == '\b') {   // Backspace
        m_text.chop(1);
    } else if (u < 0x20) {
        discard();   // Strg-C, Pfeiltasten …: Was in der Zeile steht, ist nicht mehr bekannt
    } else if (m_tooLong) {
        return Step::Editing;
    } else if (m_text.size() >= kMaxLength) {
        discard();
        m_tooLong = true;
    } else {
        // Einmal reservieren: Beim Wachsen blieben sonst Kopien der Zeile im freigegebenen Speicher.
        if (m_text.capacity() < kMaxLength) m_text.reserve(kMaxLength);
        m_text.append(QChar::fromLatin1(c));
    }
    return Step::Editing;
}

}  // namespace qtmux
