#pragma once

#include <QString>

namespace qtmux::shellquote {

// Einen Dateipfad so schreiben, dass in einer Eingabezeile nichts daraus ausgeführt wird (QTMUX-171),
// auch wenn QTmux nicht weiß, wer liest und was schon dasteht.
//
// 🔑 Eine Regel für alle Shells und Agenten: Der Pfad besteht nur aus Zeichen, die sh, bash, zsh, dash,
// fish und PowerShell nicht deuten. Enthält er dazu Leerzeichen, steht er in einfachen
// Anführungszeichen; mit nur diesen Zeichen darin lesen diese Shells sie gleich (`tst_shellquote`).
//
// Steht davor schon eine offene Anführung, zerfällt der Name in Wörter. Ausgeführt wird daraus
// nichts. Das erste Wort mit Inhalt (PowerShell 7 setzt ein leeres davor) ist dann ein Stück des
// eigenen Pfads (der Teil bis zum ersten Leerzeichen), also ein Pfad, den niemand meinte; kein WEITERES beginnt mit `/`, `.` oder `-`. Ausnahme ist ein
// einzelnes `-` („Foto - Kopie“), das manche Programme als „Standardeingabe“ lesen.
//
// ⚠️ Offene Grenze: cmd unter Windows. Der Pfad steht mit `/` da, und eingebaute cmd-Befehle lesen
// `/x` auch mitten im Wort als Schalter; einfache Anführungszeichen kennt cmd nicht. Für cmd gilt die
// Zusage also nicht. Entschieden ist die Schreibweise unter Windows noch nicht.
//
// Es wird nie bereinigt: Ein still veränderter Name zeigte auf eine andere Datei. Was nicht passt,
// wird abgelehnt, auch „Datei (1).pdf“ (Owner-Entscheid): Klammern wirken in Shells.

enum class Refusal {
    None,
    Empty,
    ControlCharacter,   ///< Zeilenumbruch, Steuerzeichen, unsichtbares, ersetztes oder halbes Zeichen
    Character,          ///< ein Zeichen, das nicht auf der Liste steht (`Result::what`)
    NotPlainPath,       ///< beginnt mit `-`, oder ein Teil heißt `.` oder `..`: kein Pfad, wie ihn ein System nennt
    Spacing             ///< Leerzeichen an einer Stelle, an der ein zerfallener Name etwas anderes hieße
};

struct Result {
    Refusal refusal = Refusal::None;
    QString text;
    QString what;   ///< bei `Character` das erste solche Zeichen
    bool ok() const { return refusal == Refusal::None; }
};

/// Zeichen, die in keine Eingabezeile gehören: Sie schickten ab, wirkten als Taste, zeigten etwas
/// anderes an, als dasteht, oder stehen für einen Namen, der nicht lesbar war (U+FFFD).
bool hasForbidden(const QString &s);

/// Darf das Zeichen ohne Anführungszeichen stehen?
/// - Buchstaben und Ziffern jeder Schrift samt ihren Akzenten: bedeuten in keiner Shell etwas.
/// - `/` trennt Ordner; `.` `_` `-` stehen in fast jedem Namen und wirken im Wort nicht.
/// `:` steht nicht darin: `quote` lässt es nur als zweites Zeichen nach einem Laufwerksbuchstaben zu.
/// Anderswo hieße es Datenstrom oder entfernter Rechner (`b:c`).
/// Ebenso fehlen die freistehenden Modifikatorzeichen (U+02B0 bis U+02FF): Windows kann einige davon
/// beim Umsetzen in eine alte Zeichentabelle zu Anführungszeichen oder `^` machen (nicht gemessen).
/// Alles andere fehlt absichtlich, auch wenn es oft harmlos ist (`+ , = @ % #`): Jedes davon hat in
/// mindestens einer Shell oder an einer Stelle der Zeile eine Bedeutung.
bool isPlain(char32_t c);
/// Leerzeichen, das geschützte und das schmale aus englischen Screenshot-Namen („1.45.12 PM“).
bool isSpace(char32_t c);

/// `path` (mit `/` als Trenner) als ein Wort.
Result quote(const QString &path);

}  // namespace qtmux::shellquote
