#pragma once

#include <QString>

namespace qtmux::shellquote {

// Einen Dateipfad so schreiben, dass er in jeder Eingabezeile harmlos ist (QTMUX-171), auch wenn QTmux
// nicht weiß, wer liest und was schon dasteht.
//
// 🔑 Eine Regel für alle Shells und Agenten: Der Pfad besteht nur aus Zeichen, die nirgends etwas
// bedeuten. Enthält er dazu Leerzeichen, steht er in einfachen Anführungszeichen; mit nur diesen
// Zeichen darin lesen sie sh, bash, zsh, dash, fish und PowerShell gleich (Rücklesen in
// `tst_shellquote`). Nur cmd kennt sie nicht, dort zerfällt der Name in Wörter. Steht davor schon eine offene
// Anführung, zerfällt er schlimmstenfalls in Wörter. Ausgeführt wird daraus nichts, und keines der
// Wörter ist eine Option oder ein anderer absoluter Pfad.
//
// Es wird nie bereinigt: Ein still veränderter Name zeigte auf eine andere Datei. Was nicht passt,
// wird abgelehnt, auch „Datei (1).pdf“ (Owner-Entscheid): Klammern wirken in Shells.

enum class Refusal {
    None,
    Empty,
    ControlCharacter,   ///< Zeilenumbruch, Steuerzeichen, unsichtbares, ersetztes oder halbes Zeichen
    Character,          ///< ein Zeichen, das nicht auf der Liste steht (`Result::what`)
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
/// - `:` nur wegen `C:/…`.
/// Alles andere fehlt absichtlich, auch wenn es oft harmlos ist (`+ , = @ % #`): Jedes davon hat in
/// mindestens einer Shell oder an einer Stelle der Zeile eine Bedeutung.
bool isPlain(char32_t c);
/// Leerzeichen, das geschützte und das schmale aus englischen Screenshot-Namen („1.45.12 PM“).
bool isSpace(char32_t c);

/// `path` (mit `/` als Trenner) als ein Wort.
Result quote(const QString &path);

}  // namespace qtmux::shellquote
