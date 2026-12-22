#pragma once

#include "PathReader.h"

#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace qtmux::droptext {

// Aus Adressen, die der Mensch auf ein Pane zieht, den Text für die Eingabezeile machen
// (QTMUX-171). Rein: nichts wird geöffnet, gelesen oder nachgesehen, auch nicht, ob es die Datei
// gibt. Bei einem Netzpfad wäre schon das ein Netzzugriff.

/// Darüber wird abgelehnt, nicht gekürzt.
inline constexpr int kMaxFiles = 100;
inline constexpr int kMaxTextBytes = 16 * 1024;
/// Unter Windows kann cmd lesen: höchstens 8191 Zeichen je Zeile; etwas bleibt für das Kommando davor.
inline constexpr int kMaxTextWindows = 7000;

enum class Os { Unix, Windows };
constexpr Os hostOs()
{
#ifdef Q_OS_WIN
    return Os::Windows;
#else
    return Os::Unix;
#endif
}

/// Ist `path` für dieses System absolut (`/…`; `C:\…` bzw. `\\server\…`)? Ein relativer Name könnte mit
/// `-` beginnen, und daran ändern Anführungszeichen nichts: Er wäre eine Option.
bool isAbsolute(const QString &path, Os os);

struct Result {
    QString text;    ///< maskierte Pfade, durch Leerzeichen getrennt, am Ende ein Leerzeichen
    QString error;   ///< Satz für den Menschen; dann ist `text` leer und nichts wird eingefügt
    bool ok() const { return error.isEmpty(); }
};

/// Alles oder nichts: Lässt sich eine Adresse nicht übernehmen, bleibt die Zeile, wie sie ist.
/// Nur Dateiadressen (`file:`) dieses Rechners, ohne `#…` und `?…`; unter Windows auch Netzpfade.
/// Webadressen lehnt es ab: Ein Bild aus dem Browser zu ziehen, sieht aus wie eine Datei, ist aber
/// eine Adresse, die ein Programm im Pane abrufen würde.
Result fromUrls(const QList<QUrl> &urls, const pathreader::Target &target);
/// Dasselbe ab den Pfaden, wie das System `os` sie schreibt (auf jeder Plattform prüfbar).
Result fromPaths(const QStringList &paths, const pathreader::Target &target, Os os);

}  // namespace qtmux::droptext
