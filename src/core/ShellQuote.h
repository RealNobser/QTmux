#pragma once

#include <QString>

namespace qtmux::shellquote {

// Einen beliebigen Dateipfad so schreiben, dass die Shell ihn als EIN Wort liest und nichts darin
// deutet (QTMUX-171). Anders als `AgentRegistry::shellWord` für fremden Text gedacht: Ein
// Dateiname darf fast alles enthalten, auch `$(…)`.
//
// 🔑 Es wird nie bereinigt. Was sich in einer Shell nicht sicher schreiben lässt, wird abgelehnt:
// Ein still veränderter Name zeigte auf eine andere Datei.

enum class Style {
    Posix,       ///< sh, bash, zsh, dash, ksh
    Fish,
    PowerShell,
    /// Nicht bekannt, wer liest (unter Windows immer): nur, was sh, bash, zsh, fish, PowerShell und cmd
    /// gleich lesen, in doppelten Anführungszeichen. Alles, was in irgendeiner davon wirkt, lehnt es ab.
    Unknown
};

enum class Refusal {
    None,
    Empty,
    ControlCharacter,   ///< Zeilenumbruch, Steuerzeichen, Richtungszeichen, ersetztes oder halbes Zeichen
    ReaderUnknown,      ///< enthält ein Zeichen, das nicht jede Shell gleich liest
    QuoteMayBeOpen      ///< bräuchte Anführungszeichen, und davor kann schon eines offen sein
};

struct Result {
    Refusal refusal = Refusal::None;
    QString text;
    bool ok() const { return refusal == Refusal::None; }
};

/// Zeichen, die in keine Eingabezeile gehören: Sie schickten ab, wirkten als Taste, zeigten etwas
/// anderes an, als dasteht, oder stehen für einen Namen, der nicht lesbar war (U+FFFD).
bool hasForbidden(const QString &s);

/// `path` als ein Wort für `style`. `lineClean` = in der Zeile davor ist sicher keine Anführung offen;
/// sonst geht nur ein Name, der ohne Anführungszeichen auskommt und auch INNERHALB einer nichts bewirkt.
Result quote(const QString &path, Style style, bool lineClean = true);

/// Stil zu einem Programm- oder Prozessnamen („/bin/zsh“, „-bash“, „powershell.exe“). Shells mit
/// anderen Regeln (cmd, csh, nu, xonsh, elvish) und alles Fremde: `Unknown`.
Style styleForProgram(const QString &program);

}  // namespace qtmux::shellquote
