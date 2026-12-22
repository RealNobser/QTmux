#pragma once

namespace qtmux {

/// Verbindet `RemoteFiles` mit Profilen und Vault (QTMUX-171): Das Passwort kommt aus dem Profil, mit dem die Sitzung geöffnet
/// wurde, und nur bei entsperrtem Vault. Wird ein Eintrag gespeichert, darf es für die Ziele, die ihn benutzen, und nur für
/// diese, wieder versucht werden. Einmal beim Start rufen; mehrfach schadet nicht.
void connectRemotePasswords();

}  // namespace qtmux
