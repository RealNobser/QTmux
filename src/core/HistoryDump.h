#pragma once

// qtmux::historydump — Kopfzeile der gespeicherten Scrollback-Dumps (QTMUX-130).
//
// Der Dump selbst ist ein ANSI-Strom aus `VtScreen::serializeAnsi`. Weiche Umbrüche
// stehen darin bewusst OHNE CRLF, damit das Terminal beim Einspielen selbst auf die
// aktuelle Breite umbricht — der Dump trägt also KEINE Breite in sich, sondern erwartet
// eine. Genau daraus entstand der Fehler: Eingespielt wurde er in eine Session, die noch
// auf dem geratenen Startwert 80 stand, und `vterm_set_size` reflowt den Scrollback
// nicht mehr. Der falsche Umbruch war eingefroren.
//
// Im Normalfall löst das die Session, indem sie den Verlauf bis zur ersten echten
// Messung zurückhält (`Session::setPendingHistory`). Diese Kopfzeile deckt den Rest ab:
// ein Fenster, das seit dem Neustart nie sichtbar war, wird nie vermessen — dann ist die
// zuletzt bekannte Breite die beste verfügbare Näherung.
//
// 🔑 Die Kopfzeile ist OPTIONAL, und das ist der Kern des Entwurfs: Jede Datei aus einer
// älteren Fassung bleibt gültig und liefert einfach `0` (= unbekannt). Ein Pflicht-Header
// hätte jeden vorhandenen Verlauf auf einen Schlag entwertet — für eine Angabe, die nur
// in einem Randfall gebraucht wird.

#include "TerminalGrid.h"

#include <QByteArray>

#include <algorithm>

namespace qtmux::historydump {

inline constexpr char kHeaderPrefix[] = "QTMUX-HISTORY 1 cols=";

/// Kopfzeile für einen Dump, der bei `cols` Spalten entstand. Leer bei `cols <= 0` —
/// eine unbekannte Breite wird nicht als Zahl behauptet.
inline QByteArray header(int cols) {
    if (cols <= 0 || cols > kMaxCols) return {};
    return QByteArray(kHeaderPrefix) + QByteArray::number(cols) + '\n';
}

/// Trennt eine etwaige Kopfzeile ab: schneidet sie aus `data` heraus und liefert die
/// Breite. 0 = keine Kopfzeile (dann bleibt `data` unangetastet) oder eine ohne brauchbare Breite (dann ist sie entfernt).
///
/// ⚠️ Ohne Zeilenumbruch (abgeschnittene Datei) wird NICHT geschnitten — sonst
/// verschwände bei einem halb geschriebenen Dump der komplette Inhalt.
inline int takeHeader(QByteArray &data) {
    if (!data.startsWith(kHeaderPrefix)) return 0;
    const int nl = data.indexOf('\n');
    if (nl < 0) return 0;
    constexpr int prefixLen = int(sizeof(kHeaderPrefix)) - 1;
    bool ok = false;
    const int cols = data.mid(prefixLen, nl - prefixLen).toInt(&ok);
    data.remove(0, nl + 1);
    // Eine Breite, die kein Fenster hat, ist keine Angabe: wie eine Datei ohne Kopfzeile.
    return ok && cols > 0 && cols <= kMaxCols ? cols : 0;
}

/// Steht in diesem Stück mehr als Umbrüche, Farben, Links und Leerzeichen?
inline bool hasText(const QByteArray &dump) {
    for (qsizetype i = 0; i < dump.size(); ++i) {
        const char c = dump.at(i);
        if (c == '\x1b') {
            const bool link = dump.mid(i, 2) == "\x1b]";
            const qsizetype to = dump.indexOf(link ? "\x1b\\" : "m", i + 1);
            if (to < 0) return false;
            i = link ? to + 1 : to;
        } else if (c != ' ' && c != '\r' && c != '\n') {
            return true;
        }
    }
    return false;
}

/// Höchstens `most` Bytes: Vorn fallen ganze Zeilen weg, die ältesten zuerst (QTMUX-239). Was gilt, wo der Rest beginnt
/// (Farben, ein offener Link), steht danach davor, denn der Strom nennt es nur bei einer Änderung. Bliebe am nächsten
/// Zeilenanfang weniger als die Hälfte des Erlaubten, weil eine Zeile überlang ist, wird sie selbst gekürzt: an einer
/// Zeichengrenze, nie mitten in einer Farb- oder Linkangabe.
inline QByteArray newestOf(const QByteArray &dump, qsizetype most) {
    if (dump.size() <= most) return dump;
    // Raum für den Vorsatz: eine Farbangabe und ein Link, der höchstens so lang ist, wie `VtScreen` ihn annimmt.
    const qsizetype room = std::min<qsizetype>(most / 4, 16 * 1024);
    const qsizetype least = dump.size() - (most - room);
    qsizetype cut = dump.indexOf("\r\n", std::max<qsizetype>(0, least - 2));
    if (cut >= 0 && dump.size() - cut - 2 >= (most - room) / 2) {
        cut += 2;
    } else {
        cut = least;
        // Mitten in einer Farb- oder Linkangabe: erst dahinter.
        if (const qsizetype esc = dump.lastIndexOf('\x1b', least - 1); esc >= 0) {
            const bool link = dump.mid(esc, 2) != "\x1b[";
            const qsizetype from = dump.at(esc + 1) == '\\' ? esc : esc + 1;
            const qsizetype to = link ? dump.indexOf("\x1b\\", from) : dump.indexOf('m', from);
            if (to >= 0) cut = std::max(cut, to + (link ? 2 : 1));
        }
        while (cut < dump.size() && (uchar(dump.at(cut)) & 0xc0) == 0x80) ++cut;
    }
    const auto last = [&](const char *begin, const char *end) {
        const qsizetype from = dump.lastIndexOf(begin, cut - 1);
        const qsizetype to = from < 0 ? -1 : dump.indexOf(end, from);
        return to < 0 ? QByteArray() : dump.mid(from, to + qsizetype(qstrlen(end)) - from);
    };
    QByteArray before = last("\x1b[0", "m") + last("\x1b]8;", "\x1b\\");
    if (before.size() > room) before.clear();
    return before + dump.mid(cut);
}

}  // namespace qtmux::historydump
