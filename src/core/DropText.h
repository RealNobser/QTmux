#pragma once

#include "ShellQuote.h"

#include <QList>
#include <QString>
#include <QUrl>

namespace qtmux::droptext {

// Aus Adressen, die der Mensch auf ein Pane zieht, den Text für die Eingabezeile machen
// (QTMUX-171). Rein: nichts wird geöffnet, gelesen oder nachgesehen, auch nicht, ob es die Datei
// gibt. Bei einem Netzpfad wäre schon das ein Netzzugriff.

/// Darüber wird abgelehnt, nicht gekürzt.
inline constexpr int kMaxFiles = 100;
inline constexpr int kMaxTextBytes = 16 * 1024;
/// cmd nimmt höchstens 8191 Zeichen je Zeile; etwas bleibt für das Kommando davor.
inline constexpr int kMaxTextCmd = 7000;

struct Result {
    QString text;    ///< maskierte Pfade, durch Leerzeichen getrennt, am Ende ein Leerzeichen
    QString error;   ///< Satz für den Menschen; dann ist `text` leer und nichts wird eingefügt
    bool ok() const { return error.isEmpty(); }
};

/// Alles oder nichts: Lässt sich eine Adresse nicht übernehmen, bleibt die Zeile, wie sie ist.
/// Nur Dateiadressen (`file:`). Webadressen lehnt es ab: Ein Bild aus dem Browser zu ziehen, sieht
/// aus wie eine Datei, ist aber eine Adresse, die ein Programm im Pane abrufen würde.
Result fromUrls(const QList<QUrl> &urls, shellquote::Style style);

}  // namespace qtmux::droptext
