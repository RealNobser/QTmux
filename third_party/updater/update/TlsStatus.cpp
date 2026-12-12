#include "update/TlsStatus.hpp"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QSsl>
#include <QSslSocket>

#if defined(Q_OS_DARWIN)
#include <mach-o/dyld.h>
#elif defined(Q_OS_WIN)
#include <windows.h>
#else
#include <link.h>
#endif

namespace appupdate {

namespace {

// The file name Qt loads for OpenSSL 3's libssl on this system.
bool isOpenSsl3Ssl(const QString& fileName)
{
#if defined(Q_OS_DARWIN)
    return fileName == QLatin1String("libssl.3.dylib");
#elif defined(Q_OS_WIN)
    return fileName.compare(QLatin1String("libssl-3-x64.dll"), Qt::CaseInsensitive) == 0
        || fileName.compare(QLatin1String("libssl-3.dll"), Qt::CaseInsensitive) == 0;
#else
    return fileName == QLatin1String("libssl.so.3");
#endif
}

QString canonicalOrClean(const QString& path)
{
    const QString canon = QFileInfo(path).canonicalFilePath();
    return canon.isEmpty() ? QDir::cleanPath(QDir::fromNativeSeparators(path)) : canon;
}

// The OpenSSL 3 libssl in this process, or empty. Asks the loader, not Qt:
// Qt reports a version string, never the file it came from.
QString loadedOpenSsl3Ssl()
{
#if defined(Q_OS_DARWIN)
    const uint32_t n = _dyld_image_count();
    for (uint32_t i = 0; i < n; ++i) {
        const char* name = _dyld_get_image_name(i);
        if (!name) continue;
        const QString path = QString::fromUtf8(name);
        if (isOpenSsl3Ssl(QFileInfo(path).fileName())) return canonicalOrClean(path);
    }
    return {};
#elif defined(Q_OS_WIN)
    for (const wchar_t* name : {L"libssl-3-x64.dll", L"libssl-3.dll"}) {
        HMODULE mod = GetModuleHandleW(name);
        if (!mod) continue;
        wchar_t buf[32768];
        const DWORD len = GetModuleFileNameW(mod, buf, DWORD(sizeof(buf) / sizeof(buf[0])));
        if (len > 0) return canonicalOrClean(QString::fromWCharArray(buf, int(len)));
    }
    return {};
#else
    QString found;
    dl_iterate_phdr(
        [](struct dl_phdr_info* info, size_t, void* data) -> int {
            if (!info->dlpi_name || !*info->dlpi_name) return 0;
            const QString path = QString::fromUtf8(info->dlpi_name);
            if (!isOpenSsl3Ssl(QFileInfo(path).fileName())) return 0;
            *static_cast<QString*>(data) = canonicalOrClean(path);
            return 1;
        },
        &found);
    return found;
#endif
}

} // namespace

QStringList appOpenSslDirs(const QString& appDirPath)
{
    const QDir app(appDirPath);
#if defined(Q_OS_DARWIN)
    return {QDir::cleanPath(app.filePath(QStringLiteral("../Frameworks")))};
#elif defined(Q_OS_WIN)
    return {QDir::cleanPath(app.absolutePath())};
#else
    return {QDir::cleanPath(app.filePath(QStringLiteral("../lib"))),
            QDir::cleanPath(app.filePath(QStringLiteral("openssl")))};
#endif
}

bool isAppOpenSsl(const QString& libraryFile, const QString& appDirPath)
{
    if (libraryFile.isEmpty()) return false;
    const QString libDir = QFileInfo(canonicalOrClean(libraryFile)).absolutePath();
    for (const QString& dir : appOpenSslDirs(appDirPath)) {
        const QString canonDir = QFileInfo(dir).canonicalFilePath();
        if (canonDir.isEmpty()) continue;
#if defined(Q_OS_WIN)
        if (libDir.compare(canonDir, Qt::CaseInsensitive) == 0) return true;
#else
        if (libDir == canonDir) return true;
#endif
    }
    return false;
}

TlsStatus currentTlsStatus()
{
    TlsStatus s;
    s.backend = QSslSocket::activeBackend();
    s.available = QSslSocket::availableBackends().join(QStringLiteral(", "));
    s.sslSupported = QSslSocket::supportsSsl();   // loads the libraries
    s.libraryVersion = QSslSocket::sslLibraryVersionString();
    if (!s.backend.isEmpty()) {
        s.tls13 = QSslSocket::isProtocolSupported(QSsl::TlsV1_3, s.backend);
    }
    if (s.isOpenSsl()) {
        s.libraryFile = loadedOpenSsl3Ssl();
        s.libraryFromApp = isAppOpenSsl(s.libraryFile, QCoreApplication::applicationDirPath());
    }
    return s;
}

QString tlsStatusLine(const TlsStatus& status)
{
    const QString backend =
        status.backend.isEmpty() ? QStringLiteral("none") : status.backend;
    const QString lib = status.libraryVersion.isEmpty()
                            ? QString()
                            : QStringLiteral(" (%1)").arg(status.libraryVersion);
    QString file;
    if (status.isOpenSsl()) {
        file = status.libraryFile.isEmpty()
                   ? QStringLiteral(", library unknown")
                   : QStringLiteral(", library %1 (%2)")
                         .arg(QDir::toNativeSeparators(status.libraryFile),
                              status.libraryFromApp ? QStringLiteral("the app's own")
                                                    : QStringLiteral("NOT the app's own"));
    }
    return QStringLiteral("TLS backend %1%2, TLS 1.3 %3%4; available: %5")
        .arg(backend, lib,
             status.tls13 ? QStringLiteral("yes") : QStringLiteral("no"), file,
             status.available.isEmpty() ? QStringLiteral("none") : status.available);
}

QString tlsStatusShort(const TlsStatus& status)
{
    if (status.backend.isEmpty()) return QStringLiteral("none");
    QStringList parts{status.backend};
    if (!status.libraryVersion.isEmpty()) parts << status.libraryVersion;
    if (status.tls13) parts << QStringLiteral("TLS 1.3");
    if (status.isOpenSsl() && !status.libraryFromApp && !status.libraryFile.isEmpty()) {
        parts << QDir::toNativeSeparators(QFileInfo(status.libraryFile).absolutePath());
    }
    return parts.join(QStringLiteral(" · "));
}

TlsStatus logTlsStatus()
{
    const TlsStatus s = currentTlsStatus();
    if (s.expected()) {
        qInfo().noquote() << tlsStatusLine(s);
    } else {
        qWarning().noquote() << tlsStatusLine(s)
                             << QStringLiteral(
                                    "-- the app's own OpenSSL 3 is not in use; servers that "
                                    "accept TLS 1.3 only may be unreachable");
    }
    return s;
}

} // namespace appupdate
