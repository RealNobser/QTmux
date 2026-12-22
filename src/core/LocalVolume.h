#pragma once

#include <QString>

namespace qtmux::localvolume {

// Liegt eine Datei auf einem Dateisystem dieses Rechners (QTMUX-171)? Ein verbundenes Laufwerk oder ein
// eingehängtes Netzlaufwerk trägt einen gewöhnlichen Pfad; erst das Dateisystem verrät es.
//
// ⚠️ Kann hängen, wenn das Netzlaufwerk nicht antwortet: nie im Oberflächen-Thread aufrufen.

/// `path` aufgelöst, also ohne Links. macOS: Kennzeichen des Kerns (`MNT_LOCAL`); Linux: Kennzahl des Dateisystems;
/// Windows: Laufwerkstyp. Unbekannt gilt als fern.
bool holds(const QString &path);

/// Die Regel für Linux: eine Liste der lokalen, alles andere gilt als fern (NFS, SMB, 9P …). Auch alles über FUSE:
/// `sshfs` und ein NTFS-Laufwerk über `ntfs-3g` tragen dieselbe Kennzahl.
/// 🔑 Direkt über `statfs`, nicht über `QStorageInfo`: Das fasst mehr an als nur den Pfad.
bool isLocalLinuxType(quint32 magic);

/// Platzhalter einer Cloud-Ablage: liegt auf einem lokalen Dateisystem, aber erst das Lesen holt den Inhalt. Unter Linux
/// gibt es dafür kein Kennzeichen; dort immer falsch.
bool needsDownload(const QString &path);
/// Die Regeln dazu: `st_flags` unter macOS (`SF_DATALESS`), Dateiattribute unter Windows („Abruf bei Zugriff“).
bool isDatalessFlag(quint32 stFlags);
bool isRecallAttribute(quint32 attributes);
/// Die Regel für Windows über `GetDriveType`.
bool isLocalDriveType(unsigned type);

}  // namespace qtmux::localvolume
