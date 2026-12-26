#include "InstallationId.h"

#include "HierarchyStore.h"
#include "SafeFileRead.h"
#include "SavedView.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QScopeGuard>
#include <QThread>

#if defined(Q_OS_WIN)
#include <qt_windows.h>
#else
#include <cerrno>
#include <unistd.h>
#endif

// Übersetzung: Kontext ausdrücklich, Grund in Hierarchy.cpp.
namespace qtmux::savedview {
namespace {

bool present(const QString &path)
{
    const QFileInfo fi(path);
    return fi.exists() || fi.isSymLink();
}

InstallationId stored(const QString &path, const Read &read)
{
    safefile::Result file = read(path);
    for (int i = 0; file.busy && i < 50; ++i) {
        QThread::msleep(10);
        file = read(path);
    }
    if (!file.ok)
        return {{}, QCoreApplication::translate("qtmux::savedview", "Die Kennung dieser Installation lässt sich nicht lesen: %1").arg(file.error)};
    const QString id = QString::fromUtf8(file.data).trimmed();
    if (!isId(id))
        return {{}, QCoreApplication::translate("qtmux::savedview", "In „%1“ steht keine Kennung. Löschen Sie die Datei, dann legt QTmux eine "
                                                                   "neue an; frühere Sichten gelten danach als fremd.").arg(QDir::toNativeSeparators(path))};
    return {id, {}};
}

}  // namespace

safefile::Result readIdFile(const QString &path) { return safefile::read(path, 1024); }

QString installationIdFile() { return HierarchyStore::profileFilePath(QStringLiteral("installation-id")); }

bool publishNew(const QString &from, const QString &to, QString *why)
{
#if defined(Q_OS_WIN)
    // Ohne MOVEFILE_REPLACE_EXISTING scheitert der Aufruf, wenn es das Ziel gibt.
    const QString source = QDir::toNativeSeparators(from), target = QDir::toNativeSeparators(to);
    if (MoveFileExW(reinterpret_cast<const wchar_t *>(source.utf16()), reinterpret_cast<const wchar_t *>(target.utf16()), 0)) return true;
    *why = qt_error_string(int(GetLastError()));
#else
    // Ein zweiter Name für dieselbe Datei; anders als rename(2) ersetzt link(2) nie. Ein Dateisystem ohne solche Namen
    // (etwa FAT) lehnt ihn ab.
    if (::link(QFile::encodeName(from).constData(), QFile::encodeName(to).constData()) == 0) return true;
    *why = qt_error_string(errno);
#endif
    return false;
}

InstallationId installationId(const QString &filePath, const Publish &publish, const Read &read)
{
    if (present(filePath)) return stored(filePath, read);

    const auto failed = [&](const QString &why) {
        return InstallationId{{}, QCoreApplication::translate("qtmux::savedview", "Die Kennung dieser Installation ließ sich nicht speichern: %1").arg(why)};
    };
    const QString id = newId();
    if (!QDir().mkpath(QFileInfo(filePath).absolutePath())) return failed(QDir::toNativeSeparators(filePath));
    // Erst ganz schreiben, dann den Namen geben: So sieht niemand eine halbe Datei, und der Rest eines Prozesses, der
    // hier endet, trägt einen eigenen Namen und stört keinen anderen.
    const QString draft = filePath + QLatin1Char('.') + id;
    const auto tidy = qScopeGuard([&] { QFile::remove(draft); });
    QFile f(draft);
    if (!f.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return failed(f.errorString());
    const QByteArray data = id.toUtf8() + '\n';
    if (!f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner) || f.write(data) != data.size() || !f.flush()) return failed(f.errorString());
    f.close();
    QString why;
    if (!publish(draft, filePath, &why) && !present(filePath)) return failed(why);
    // Auch nach dem eigenen Anlegen gilt nur, was in der Datei steht.
    return stored(filePath, read);
}

}  // namespace qtmux::savedview
