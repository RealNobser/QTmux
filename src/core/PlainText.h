#pragma once

#include <QString>

/// Reiner Text, den ein Mensch eingibt und der an Agenten geht (QTMUX-187): Name und Prüfanweisung
/// eines Prüfschritts, Beschreibung eines Prüfprofils. Gui-frei.
namespace qtmux::plaintext {

/// Steht etwas darin, das eine Zeile vortäuscht, die Anzeige dreht oder unsichtbar ist: Steuer-,
/// Format- und Richtungszeichen, Zeilen- und Absatztrenner, halbe Ersatzzeichen-Folge? Geprüft wird
/// je Codepunkt. `\n` ist nur mit `multiLine` erlaubt.
bool hasForbidden(const QString &text, bool multiLine);

/// Bringt Eingefügtes in Form, bevor geprüft wird: `\r\n` und `\r` werden `\n`, ein Tabulator
/// wird zu zwei Leerzeichen, Leerraum am Rand fällt weg.
QString tidy(const QString &text);

/// Eine Zeile ohne verbotene Zeichen (sie werden zu Leerzeichen), höchstens `maxLen` Zeichen. Für
/// Text, der aus einer von Hand bearbeiteten Datei stammen kann.
QString oneLine(const QString &text, int maxLen);

/// Setzt fremden Text als Zitat ab: jede Zeile mit `> ` davor, verbotene Zeichen als Leerzeichen.
/// So kann keine Zeile daraus wie eine eigene Meldung von QTmux aussehen.
QString quoted(const QString &text);

}  // namespace qtmux::plaintext
