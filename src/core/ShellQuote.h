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
    /// Nicht bekannt, wer liest, oder ob davor eine Anführung offen ist: ohne jede Maskierung, nur Zeichen,
    /// die in jeder Shell und in jeder Lage für sich selbst stehen.
    Strict
};

enum class Refusal {
    None,
    Empty,
    ControlCharacter,   ///< Zeilenumbruch, Steuerzeichen, unsichtbares, ersetztes oder halbes Zeichen
    NeedsQuoting        ///< bräuchte eine Maskierung, und die ist hier nicht sicher
};

struct Result {
    Refusal refusal = Refusal::None;
    QString text;
    bool ok() const { return refusal == Refusal::None; }
};

/// Zeichen, die in keine Eingabezeile gehören: Sie schickten ab, wirkten als Taste, zeigten etwas
/// anderes an, als dasteht, oder stehen für einen Namen, der nicht lesbar war (U+FFFD).
bool hasForbidden(const QString &s);

/// Darf das Zeichen in der strengen Form stehen? Buchstaben und Ziffern jeder Schrift, dazu `/ . _ - :`.
bool isStrict(char32_t c);

/// `path` als ein Wort für `style`.
Result quote(const QString &path, Style style);

/// Stil zu einem Programm- oder Prozessnamen („/bin/zsh“, „-bash“, „powershell.exe“). Shells mit
/// anderen Regeln (cmd, csh, nu, xonsh, elvish) und alles Fremde: `Strict`.
Style styleForProgram(const QString &program);

}  // namespace qtmux::shellquote
