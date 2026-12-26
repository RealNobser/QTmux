#include "InstallationId.h"

#include "HierarchyStore.h"
#include "SafeFileRead.h"
#include "SavedView.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>

// Übersetzung: Kontext ausdrücklich, Grund in Hierarchy.cpp.
namespace qtmux::savedview {
namespace {

bool present(const QString &path)
{
    const QFileInfo fi(path);
    return fi.exists() || fi.isSymLink();
}

InstallationId stored(const QString &path)
{
    const safefile::Result file = safefile::read(path, 1024);
    if (!file.ok)
        return {{}, QCoreApplication::translate("qtmux::savedview", "Die Kennung dieser Installation lässt sich nicht lesen: %1").arg(file.error)};
    const QString id = QString::fromUtf8(file.data).trimmed();
    if (!isId(id))
        return {{}, QCoreApplication::translate("qtmux::savedview", "In „%1“ steht keine Kennung. Löschen Sie die Datei, dann legt QTmux eine "
                                                                   "neue an; frühere Sichten gelten danach als fremd.").arg(QDir::toNativeSeparators(path))};
    return {id, {}};
}

}  // namespace

QString installationIdFile() { return HierarchyStore::profileFilePath(QStringLiteral("installation-id")); }

InstallationId installationId(const QString &filePath)
{
    if (present(filePath)) return stored(filePath);

    const auto failed = [&](const QString &why) {
        return InstallationId{{}, QCoreApplication::translate("qtmux::savedview", "Die Kennung dieser Installation ließ sich nicht speichern: %1").arg(why)};
    };
    const QString id = newId();
    if (!QDir().mkpath(QFileInfo(filePath).absolutePath())) return failed(QDir::toNativeSeparators(filePath));
    // Erst ganz schreiben, dann umbenennen: `rename` ersetzt nichts. Legt eine zweite Instanz zugleich eine an, gilt
    // für beide, was dann in der Datei steht.
    QFile f(filePath + QLatin1Char('.') + id);
    if (!f.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return failed(f.errorString());
    const QByteArray data = id.toUtf8() + '\n';
    const bool written = f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner) && f.write(data) == data.size() && f.flush();
    const QString why = f.errorString();
    f.close();
    if (!written || !f.rename(filePath)) {
        const QString reason = written ? f.errorString() : why;
        QFile::remove(filePath + QLatin1Char('.') + id);
        return present(filePath) ? stored(filePath) : failed(reason);
    }
    return stored(filePath);
}

}  // namespace qtmux::savedview
