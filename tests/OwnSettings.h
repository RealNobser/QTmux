#pragma once

#include <QCoreApplication>
#include <QSettings>
#include <QTemporaryDir>

namespace qtmux_test {

/// Eigene, leere Einstellungen für dieses Programm, auf jeder Plattform als Datei. Ohne das schriebe `QSettings()` in
/// die des Benutzers, und ohne Organisation meldet es im Dateiformat (Linux) schon beim Anlegen `AccessError`.
/// Vor dem ersten `QSettings()` rufen.
inline bool useOwnSettings(const QString &application)
{
    static const QTemporaryDir dir;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    QCoreApplication::setOrganizationName(QStringLiteral("qtmux-test"));
    QCoreApplication::setApplicationName(application);
    return dir.isValid() && QSettings().status() == QSettings::NoError && QSettings().fileName().startsWith(dir.path());
}

}  // namespace qtmux_test
