#pragma once

#include "Hierarchy.h"

#include <QList>
#include <QString>
#include <QStringList>

/// Prüfschritte in Tests kurz benennen (QTMUX-187). Ein Schritt, der ohne Kennung eingetragen wird,
/// bekommt sie aus Projekt und altem Schlüssel; über den nennen ihn die Tests.
namespace gatehelp {

/// Kennung des Schritts, der im Projekt als `test`, `review:intern` … eingetragen wurde.
inline QString id(const QString &projectId, const QString &legacyKey)
{
    return qtmux::hierarchy::derivedGateId(projectId, legacyKey);
}

/// Eine Kette als alte Schlüssel, ohne Kennung und Namen.
inline QStringList shape(const QList<qtmux::hierarchy::Gate> &gates)
{
    QStringList out;
    for (const auto &g : gates) out << qtmux::hierarchy::legacyGateKey(g);
    return out;
}

}  // namespace gatehelp
