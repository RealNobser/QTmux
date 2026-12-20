#pragma once

#include <QChar>
#include <QString>

// Aktivitätszeichen am Anfang eines Terminaltitels (QTMUX-116, erweitert mit QTMUX-166).
//
// Agenten setzen ein Symbol vor ihren Titel und wechseln es mit ihrem Zustand: Claude Code
// zeigte `✳` in Ruhe und einen Braille-Spinner beim Arbeiten, neuere Fassungen drehen
// `◐ ◓ ◑ ◒`. Gibt der Mensch dem Fenster einen eigenen Namen, stellt die Oberfläche dieses
// Zeichen dem Namen voran — er kann es nicht selbst tippen und soll trotzdem sehen, ob
// der Agent arbeitet.
//
// Die Regel nennt bewusst KEINE einzelnen Zeichen: Eine Liste war schon einmal veraltet
// (sie kannte nur `✳` und Braille, und das Zeichen ging beim Umbenennen verloren, sobald
// der Agent `◐` zeigte). Als Aktivitätszeichen gilt ein führendes Symbolzeichen außerhalb
// von ASCII, optional mit dem Emoji-Auswahlzeichen U+FE0F, dem ein Leerzeichen oder das
// Ende des Titels folgt. Buchstaben, Ziffern, Satzzeichen und alles aus ASCII (`~ projekt`,
// `$ make`) gehören zum Titel selbst.
namespace activitymark {

/// Das führende Aktivitätszeichen von `title` (samt U+FE0F, falls vorhanden), sonst leer.
inline QString leading(const QString &title) {
    if (title.isEmpty()) return {};
    qsizetype len = 1;
    char32_t cp = title.at(0).unicode();
    if (title.at(0).isHighSurrogate()) {
        if (title.size() < 2 || !title.at(1).isLowSurrogate()) return {};
        cp = QChar::surrogateToUcs4(title.at(0), title.at(1));
        len = 2;
    }
    if (cp < 0x80) return {};
    const QChar::Category cat = QChar::category(cp);
    if (cat != QChar::Symbol_Other && cat != QChar::Symbol_Math) return {};
    if (title.size() > len && title.at(len).unicode() == 0xFE0F) ++len;
    if (title.size() > len && title.at(len) != QLatin1Char(' ')) return {};
    return title.left(len);
}

/// Der Titel, den eine Kachel zeigt: ohne eigenen Namen der Titel der Sitzung; mit Namen
/// der Name, davor das Aktivitätszeichen der Sitzung. Trägt der Name selbst schon eines
/// (etwa über MCP gesetzt), bleibt er, wie er ist — nicht doppeln.
inline QString withName(const QString &name, const QString &sessionTitle) {
    if (name.isEmpty()) return sessionTitle;
    if (!leading(name).isEmpty()) return name;
    const QString mark = leading(sessionTitle);
    return mark.isEmpty() ? name : mark + QLatin1Char(' ') + name;
}

} // namespace activitymark
