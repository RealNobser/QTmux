#pragma once

// appupdate::TlsStatus — which TLS backend this process uses, and whether it
// is the one the app ships for.
//
// CANONICAL: QTmux vendors src/update/ byte-identically. Qt6::Network only.
//
// Why an app has to say it: Qt chooses its TLS backend at run time from the
// plugins and libraries it can load. On macOS, without OpenSSL 3 next to the
// app, that is Secure Transport, which ends at TLS 1.2 — and an update
// server that accepts TLS 1.3 only answers with a failed handshake that reads
// like "server down". The apps therefore carry OpenSSL 3
// (openssl-bundle.cmake) and report what they really got: once in the log at
// start, and in the About box, with a warning when it is not their own.
//
// "Expected" means: the active backend is "openssl", it offers TLS 1.3, AND
// the libssl in the process is the app's own copy. Without the last part a
// missing copy would go unnoticed wherever the machine has an OpenSSL 3 of
// its own (a Linux distribution, Git for Windows on PATH, Homebrew in
// /usr/local/lib on an Intel Mac): TLS 1.3 works, but with a library — and
// its configuration and modules — that nobody shipped or checked. Anything
// else is reported, never hidden.

#include <QString>
#include <QStringList>

namespace appupdate {

struct TlsStatus {
    QString backend;         // QSslSocket::activeBackend(): "openssl",
                             // "securetransport", "schannel", "cert-only", or
                             // empty when Qt has none at all
    QString available;       // all backends Qt found, comma separated
    QString libraryVersion;  // QSslSocket::sslLibraryVersionString(), may be empty
    QString libraryFile;     // the OpenSSL 3 libssl loaded into the process
                             // (canonical path), empty when there is none
    bool sslSupported = false;   // QSslSocket::supportsSsl()
    bool tls13 = false;          // the active backend offers TLS 1.3
    bool libraryFromApp = false; // libraryFile lies in one of the app's own
                                 // library folders (appOpenSslDirs)

    [[nodiscard]] bool isOpenSsl() const { return backend == QLatin1String("openssl"); }
    [[nodiscard]] bool expected() const
    {
        return isOpenSsl() && sslSupported && tls13 && libraryFromApp;
    }
};

// Asks Qt now. The first call loads the TLS plugins (and with "openssl" the
// libraries); call it after QCoreApplication exists.
[[nodiscard]] TlsStatus currentTlsStatus();

// The folders the app's own OpenSSL lives in, for an executable in
// appDirPath (QCoreApplication::applicationDirPath()):
//   macOS    <app>.app/Contents/Frameworks
//   Windows  the executable's folder
//   Linux    ../lib (AppImage: usr/bin → usr/lib) and ./openssl (build tree)
[[nodiscard]] QStringList appOpenSslDirs(const QString& appDirPath);

// True when libraryFile (a path) lies directly in one of appOpenSslDirs()
// — compared canonically, so a symbolic link cannot pass for the folder.
[[nodiscard]] bool isAppOpenSsl(const QString& libraryFile, const QString& appDirPath);

// One line for logs and support, always English, never translated:
//   "TLS backend openssl (OpenSSL 3.5.10 …), TLS 1.3 yes, library <path> (the app's own); available: …"
[[nodiscard]] QString tlsStatusLine(const TlsStatus& status);

// The short form for the About box, filled into the catalogue sentence
// "x.tls.line" as {tls}: "openssl · OpenSSL 3.5.10 … · TLS 1.3", with the
// folder appended when the library is not the app's own; or "none".
[[nodiscard]] QString tlsStatusShort(const TlsStatus& status);

// Writes tlsStatusLine() to the log: qInfo when expected(), otherwise
// qWarning with the same line and the reason. Returns the status it logged.
TlsStatus logTlsStatus();

} // namespace appupdate
