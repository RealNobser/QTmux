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
    Cmd,
    WindowsShell,   ///< PowerShell oder cmd: gleich in beiden (welche gerade liest, ist nicht messbar)
    Unknown      ///< nur, was in allen vier als ein Wort und unverändert ankommt
};

enum class Refusal {
    None,
    Empty,
    ControlCharacter,   ///< Zeilenumbruch, Steuerzeichen, Richtungsumkehr, halbes Zeichen
    NotInThisShell      ///< in dieser Shell nicht sicher zu schreiben
};

struct Result {
    Refusal refusal = Refusal::None;
    QString text;
    bool ok() const { return refusal == Refusal::None; }
};

/// `path` als ein Wort für `style`.
Result quote(const QString &path, Style style);

/// Stil zu einem Programm- oder Prozessnamen („/bin/zsh“, „-bash“, „powershell.exe“). Shells mit
/// anderen Regeln (csh, nu, xonsh, elvish) und alles Fremde: `Unknown`.
Style styleForProgram(const QString &program);

}  // namespace qtmux::shellquote
