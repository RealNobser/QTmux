#pragma once

#include "SafeFileRead.h"

#include <QString>

#include <functional>

/// Herkunft einer gespeicherten Sicht (QTMUX-210): eine zufällige Kennung je Installation und Profil. Sie sagt nur, ob
/// eine Sicht von hier stammt, und enthält weder Rechner- noch Benutzernamen.
///
/// 🔑 Eigene Datei statt einer Einstellung: So geht sie in keinen Einstellungs-Export, und ein Zurücksetzen macht die
/// eigenen Sichten nicht zu fremden.
namespace qtmux::savedview {

struct InstallationId {
    QString id;                     ///< Schreibweise von `newId`; leer, wenn es keine verlässliche gibt
    QString message;                ///< Satz für den Menschen; leer bei Erfolg
    bool ok() const { return !id.isEmpty(); }
};

/// Datei des laufenden Profils.
QString installationIdFile();
/// Gibt der fertigen Datei `from` den Namen `to`: in einem Zug, und nur, wenn es `to` noch nicht gibt. `from` kann
/// danach noch da sein. ⚠️ Nicht `QFile::rename`: Das fragt vorher nach dem Ziel und ersetzt es danach.
bool publishNew(const QString &from, const QString &to, QString *why);
using Publish = std::function<bool(const QString &, const QString &, QString *)>;
using Read = std::function<safefile::Result(const QString &)>;
safefile::Result readIdFile(const QString &path);

/// Liest die Kennung und legt sie beim ersten Bedarf an. Was in der Datei steht, überschreibt sie nie: Ist es keine
/// Kennung, oder lässt sich die Datei nicht anlegen, steht der Grund in `message`. Geliefert wird nur, was in der Datei
/// steht: Legen mehrere Prozesse sie zugleich an, bekommen alle dieselbe. `publish` und `read` nur für Tests.
///
/// Gewartet wird nur, wenn ein anderer Prozess die Datei gerade gesperrt hält (Windows, gleich nach dem Anlegen), und
/// höchstens etwa eine halbe Sekunde.
InstallationId installationId(const QString &filePath, const Publish &publish = publishNew, const Read &read = readIdFile);

}  // namespace qtmux::savedview
