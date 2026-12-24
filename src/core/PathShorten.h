#pragma once

#include <QString>

namespace qtmux {

/// Unter so vielen Zeichen Platz entfällt ein Verzeichnis, das nicht ganz passt.
inline constexpr int kMinShortPath = 10;

/// Kürzt ein Verzeichnis VON VORN auf höchstens `maxChars` sichtbare Zeichen (QTMUX-204):
/// „…/kalibrierung“. Das Ende sagt, wo man ist; der Anfang ist bei allen gleich.
/// Geschnitten wird vor einem Trenner (`/` oder `\\`), wenn mindestens das letzte Verzeichnis ganz
/// passt, sonst mitten im Namen. Passt der ganze Pfad, bleibt er; sonst ist das Ergebnis unter
/// `kMinShortPath` Zeichen Platz leer.
QString shortenPathFront(const QString &path, int maxChars);

} // namespace qtmux
