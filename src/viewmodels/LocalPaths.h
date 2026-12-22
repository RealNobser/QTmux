#pragma once

#include <QString>
#include <QUrl>

/// Umwandlung zwischen der URL eines Ordnerdialogs und einem lokalen Pfad (QTMUX-167/172).
/// 🔑 Nie von Hand („file://“ + Pfad, decodeURIComponent): `#` und `%` im Namen brechen die URL,
/// und ein UNC-Pfad (`//server/freigabe`) verlöre seinen Rechnernamen.
namespace qtmux::localpaths {

/// Leer, wenn die URL kein lokales Verzeichnis bezeichnet. Trennzeichen ist immer `/`.
inline QString fromUrl(const QUrl &url)
{
    return url.isLocalFile() ? url.toLocalFile() : QString();
}

/// Leere URL für einen leeren Pfad.
inline QUrl toUrl(const QString &path)
{
    return path.isEmpty() ? QUrl() : QUrl::fromLocalFile(path);
}

}  // namespace qtmux::localpaths
