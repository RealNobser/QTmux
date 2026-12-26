#pragma once

#include <QString>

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
/// Liest die Kennung und legt sie beim ersten Bedarf an. Was in der Datei steht, überschreibt sie nie: Ist es keine
/// Kennung, oder lässt sich die Datei nicht anlegen, steht der Grund in `message`.
InstallationId installationId(const QString &filePath);

}  // namespace qtmux::savedview
