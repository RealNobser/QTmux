#pragma once

#include <QString>

namespace qtmux::localvolume {

// Liegt eine Datei auf einem Dateisystem dieses Rechners (QTMUX-171)? Ein verbundenes Laufwerk oder ein
// eingehängtes Netzlaufwerk trägt einen gewöhnlichen Pfad; erst das Dateisystem verrät es.
//
// ⚠️ Kann hängen, wenn das Netzlaufwerk nicht antwortet: nie im Oberflächen-Thread aufrufen.

/// `path` aufgelöst, also ohne Links. macOS: Kennzeichen des Kerns (`MNT_LOCAL`); Linux: Name des Dateisystems;
/// Windows: Laufwerkstyp. Unbekannt gilt als fern.
bool holds(const QString &path);

/// Die Regel für Linux: eine Liste der lokalen, alles andere gilt als fern (`nfs4`, `cifs`, `fuse.sshfs`, `9p` …).
bool isLocalLinuxType(const QString &fileSystem);
/// Die Regel für Windows über `GetDriveType`.
bool isLocalDriveType(unsigned type);

}  // namespace qtmux::localvolume
