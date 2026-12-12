// tls-probe — which TLS backend does THIS Qt pick, which TLS library did it
// load, and does a TLS 1.3 handshake succeed?
//
// Built against the same Qt as an application and run INSIDE a finished
// package (next to the application's executable), it answers the question a
// green build cannot: does the package as shipped speak TLS 1.3, with the
// TLS library it carries itself and not one the machine happens to have?
//
//   tls-probe --url <https-url> [--backend <name>] [--expect-backend <name>]
//             [--expect-tls13] [--expect-lib-dir <dir>] [--cafile <pem>]
//             [--no-proxy] [--timeout-ms <n>]
//
// Output: one "key=value" line per fact, then a verdict line
//   "TLS-PROBE OK: …"     exit 0  request succeeded, every expectation met
//   "TLS-PROBE FAIL: …"   exit 1  request succeeded, an expectation is not met
//   "TLS-PROBE USAGE: …"  exit 2  bad command line
//   "TLS-PROBE NETFAIL: …" exit 3 the request failed (handshake, DNS, HTTP)
//   "TLS-PROBE TIMEOUT: …" exit 4 no answer within the time limit
// Each outcome has its own exit code: a failed handshake and an unmet
// expectation must never look alike.
//
// The loaded TLS libraries are read from the process itself (dyld image list,
// dl_iterate_phdr, EnumProcessModules), not from what Qt reports: Qt reports
// version strings, and a version string does not say where a file came from.

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLibraryInfo>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSslCertificate>
#include <QSslCipher>
#include <QSslConfiguration>
#include <QSslSocket>
#include <QStringList>
#include <QTextStream>
#include <QTimer>
#include <QUrl>

#include <cstdio>

#if defined(Q_OS_DARWIN)
#include <mach-o/dyld.h>
#elif defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#else
#include <link.h>
#endif

namespace {

enum Exit { Ok = 0, Fail = 1, Usage = 2, NetFail = 3, Timeout = 4 };

QTextStream &out()
{
    static QTextStream s(stdout);
    return s;
}

// Every image file the process has loaded right now.
QStringList loadedImages()
{
    QStringList images;
#if defined(Q_OS_DARWIN)
    const uint32_t n = _dyld_image_count();
    for (uint32_t i = 0; i < n; ++i) {
        if (const char *name = _dyld_get_image_name(i))
            images << QString::fromUtf8(name);
    }
#elif defined(Q_OS_WIN)
    HANDLE self = GetCurrentProcess();
    DWORD needed = 0;
    EnumProcessModules(self, nullptr, 0, &needed);
    QList<HMODULE> mods(int(needed / sizeof(HMODULE)) + 16);
    if (EnumProcessModules(self, mods.data(), DWORD(mods.size() * sizeof(HMODULE)), &needed)) {
        const int count = qMin(int(needed / sizeof(HMODULE)), int(mods.size()));
        for (int i = 0; i < count; ++i) {
            wchar_t buf[32768];
            const DWORD len = GetModuleFileNameW(mods[i], buf, DWORD(sizeof(buf) / sizeof(buf[0])));
            if (len > 0)
                images << QString::fromWCharArray(buf, int(len));
        }
    }
#else
    dl_iterate_phdr(
        [](struct dl_phdr_info *info, size_t, void *data) -> int {
            if (info->dlpi_name && *info->dlpi_name)
                static_cast<QStringList *>(data)->append(QString::fromUtf8(info->dlpi_name));
            return 0;
        },
        &images);
#endif
    return images;
}

// Loaded images whose file name matches the pattern, canonical where the file
// still exists.
QStringList loadedMatching(const QRegularExpression &re)
{
    QStringList hits;
    for (const QString &path : loadedImages()) {
        const QFileInfo fi(path);
        if (re.match(fi.fileName()).hasMatch()) {
            const QString canon = fi.canonicalFilePath();
            hits << (canon.isEmpty() ? QDir::fromNativeSeparators(path) : canon);
        }
    }
    hits.removeDuplicates();
    return hits;
}

// Any libssl/libcrypto in the process. On macOS this always lists the
// system's own LibreSSL (/usr/lib/libssl.48.dylib, pulled in by system
// frameworks at startup, also with Qt's Secure Transport backend) — reported,
// never judged.
QStringList loadedAny(const QString &which)
{
    return loadedMatching(QRegularExpression(QStringLiteral("^lib%1([.-].*)?$").arg(which),
                                             QRegularExpression::CaseInsensitiveOption));
}

// The OpenSSL 3 files Qt's OpenSSL backend loads: libssl.3.dylib,
// libssl.so.3, libssl-3-x64.dll (and the same for libcrypto).
QStringList loadedOpenSsl3(const QString &which)
{
    return loadedMatching(QRegularExpression(
        QStringLiteral("^lib%1(\\.3\\.dylib|\\.so\\.3|-3(-x64|-arm64)?\\.dll)$").arg(which),
        QRegularExpression::CaseInsensitiveOption));
}

QString protocolName(QSsl::SslProtocol p)
{
    switch (p) {
    case QSsl::TlsV1_2: return QStringLiteral("TLSv1.2");
    case QSsl::TlsV1_3: return QStringLiteral("TLSv1.3");
    case QSsl::UnknownProtocol: return QStringLiteral("none");
    default: return QStringLiteral("other(%1)").arg(int(p));
    }
}

void line(const QString &key, const QString &value)
{
    out() << key << '=' << value << '\n';
    out().flush();
}

int verdict(Exit code, const QString &text)
{
    static const char *const tags[] = {"OK", "FAIL", "USAGE", "NETFAIL", "TIMEOUT"};
    out() << "TLS-PROBE " << tags[code] << ": " << text << '\n';
    out().flush();
    return code;
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments().mid(1);

    QString url, backend, expectBackend, expectLibDir, caFile;
    bool expectTls13 = false, noProxy = false;
    int timeoutMs = 30000;
    for (int i = 0; i < args.size(); ++i) {
        const QString &a = args.at(i);
        auto value = [&](QString &dst) {
            if (i + 1 >= args.size())
                return false;
            dst = args.at(++i);
            return true;
        };
        QString n;
        if (a == QLatin1String("--url")) {
            if (!value(url)) return verdict(Usage, QStringLiteral("--url needs a value"));
        } else if (a == QLatin1String("--backend")) {
            if (!value(backend)) return verdict(Usage, QStringLiteral("--backend needs a value"));
        } else if (a == QLatin1String("--expect-backend")) {
            if (!value(expectBackend)) return verdict(Usage, QStringLiteral("--expect-backend needs a value"));
        } else if (a == QLatin1String("--expect-lib-dir")) {
            if (!value(expectLibDir)) return verdict(Usage, QStringLiteral("--expect-lib-dir needs a value"));
        } else if (a == QLatin1String("--cafile")) {
            if (!value(caFile)) return verdict(Usage, QStringLiteral("--cafile needs a value"));
        } else if (a == QLatin1String("--timeout-ms")) {
            bool ok = false;
            if (!value(n) || (timeoutMs = n.toInt(&ok), !ok) || timeoutMs <= 0)
                return verdict(Usage, QStringLiteral("--timeout-ms needs a positive number"));
        } else if (a == QLatin1String("--expect-tls13")) {
            expectTls13 = true;
        } else if (a == QLatin1String("--no-proxy")) {
            noProxy = true;
        } else {
            return verdict(Usage, QStringLiteral("unknown argument: %1").arg(a));
        }
    }
    if (url.isEmpty())
        return verdict(Usage, QStringLiteral("--url <https-url> is required"));
    const QUrl target(url);
    if (!target.isValid() || target.scheme() != QLatin1String("https"))
        return verdict(Usage, QStringLiteral("not an https URL: %1").arg(url));

    line(QStringLiteral("qt"), QString::fromLatin1(qVersion()));
    line(QStringLiteral("app_dir"), QCoreApplication::applicationDirPath());
    line(QStringLiteral("plugins"), QLibraryInfo::path(QLibraryInfo::PluginsPath));
    if (!backend.isEmpty()) {
        const bool ok = QSslSocket::setActiveBackend(backend);
        line(QStringLiteral("set_backend"), backend + (ok ? QStringLiteral(" ok") : QStringLiteral(" refused")));
    }
    line(QStringLiteral("available"), QSslSocket::availableBackends().join(QLatin1Char(',')));
    const QString active = QSslSocket::activeBackend();
    line(QStringLiteral("active"), active);
    // supportsSsl() makes the OpenSSL backend load its libraries — after this
    // call the image list shows them, before it it would not.
    line(QStringLiteral("supports_ssl"), QSslSocket::supportsSsl() ? QStringLiteral("true") : QStringLiteral("false"));
    line(QStringLiteral("lib_build"), QSslSocket::sslLibraryBuildVersionString());
    line(QStringLiteral("lib_run"), QSslSocket::sslLibraryVersionString());
    line(QStringLiteral("tls13_supported"),
         QSslSocket::isProtocolSupported(QSsl::TlsV1_3) ? QStringLiteral("true") : QStringLiteral("false"));

    QNetworkAccessManager nam;
    if (noProxy)
        nam.setProxy(QNetworkProxy::NoProxy);
    QNetworkRequest req(target);
    if (!caFile.isEmpty()) {
        const QList<QSslCertificate> cas = QSslCertificate::fromPath(caFile, QSsl::Pem);
        if (cas.isEmpty())
            return verdict(Usage, QStringLiteral("no PEM certificate in --cafile %1").arg(caFile));
        QSslConfiguration conf = QSslConfiguration::defaultConfiguration();
        conf.addCaCertificates(cas);
        req.setSslConfiguration(conf);
    }
    QNetworkReply *reply = nam.get(req);

    // Protocol and cipher at the moment the handshake completes: after the
    // reply has finished, a connection the server closed reports none (a
    // test server answering "Connection: close", measured).
    QSsl::SslProtocol handshakeProto = QSsl::UnknownProtocol;
    QString handshakeCipher;
    QObject::connect(reply, &QNetworkReply::encrypted, &app, [&] {
        const QSslConfiguration c = reply->sslConfiguration();
        handshakeProto = c.sessionProtocol();
        handshakeCipher = c.sessionCipher().name();
    });

    int result = Timeout;
    QTimer::singleShot(timeoutMs, &app, [&] {
        result = verdict(Timeout, QStringLiteral("no answer from %1 within %2 ms").arg(url).arg(timeoutMs));
        app.exit(result);
    });
    QObject::connect(reply, &QNetworkReply::finished, &app, [&] {
        const QSslConfiguration c = reply->sslConfiguration();
        QSsl::SslProtocol proto = c.sessionProtocol();
        QString cipher = c.sessionCipher().name();
        if (proto == QSsl::UnknownProtocol) {
            proto = handshakeProto;
            cipher = handshakeCipher;
        }
        const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        line(QStringLiteral("error"), QStringLiteral("%1 %2").arg(int(reply->error())).arg(reply->errorString()));
        line(QStringLiteral("http"), QString::number(http));
        line(QStringLiteral("protocol"), protocolName(proto));
        line(QStringLiteral("cipher"), cipher);
        line(QStringLiteral("bytes"), QString::number(body.size()));

        // Read after the handshake: by now every TLS library is loaded.
        const QStringList anySsl = loadedAny(QStringLiteral("ssl"));
        const QStringList anyCrypto = loadedAny(QStringLiteral("crypto"));
        const QStringList ssl = loadedOpenSsl3(QStringLiteral("ssl"));
        const QStringList crypto = loadedOpenSsl3(QStringLiteral("crypto"));
        auto joined = [](const QStringList &l) {
            return l.isEmpty() ? QStringLiteral("none") : l.join(QLatin1Char(';'));
        };
        line(QStringLiteral("loaded_openssl3_libssl"), joined(ssl));
        line(QStringLiteral("loaded_openssl3_libcrypto"), joined(crypto));
        line(QStringLiteral("loaded_any_libssl"), joined(anySsl));
        line(QStringLiteral("loaded_any_libcrypto"), joined(anyCrypto));
        // Which Qt and which TLS plugin the process really runs: a probe
        // dropped into a package must use the package's Qt, not the one it
        // was built against — the package check compares these with the
        // package folder.
        line(QStringLiteral("loaded_qtcore"),
             joined(loadedMatching(QRegularExpression(
                 QStringLiteral("^(QtCore|Qt6Core\\.dll|libQt6Core\\.so\\.6)$"),
                 QRegularExpression::CaseInsensitiveOption))));
        line(QStringLiteral("loaded_tls_plugins"),
             joined(loadedMatching(QRegularExpression(
                 QStringLiteral("^(lib)?q[a-z]*(backend|certonly)[a-z]*\\.(dll|dylib|so)$"),
                 QRegularExpression::CaseInsensitiveOption))));

        if (reply->error() != QNetworkReply::NoError) {
            result = verdict(NetFail, QStringLiteral("%1: %2").arg(url, reply->errorString()));
            app.exit(result);
            return;
        }
        QStringList failures;
        if (!expectBackend.isEmpty() && active != expectBackend)
            failures << QStringLiteral("backend %1, expected %2").arg(active, expectBackend);
        if (expectTls13 && proto != QSsl::TlsV1_3)
            failures << QStringLiteral("protocol %1, expected TLSv1.3").arg(protocolName(proto));
        if (!expectLibDir.isEmpty()) {
            const QString dir = QFileInfo(expectLibDir).canonicalFilePath();
            if (dir.isEmpty()) {
                failures << QStringLiteral("--expect-lib-dir %1 does not exist").arg(expectLibDir);
            } else {
                const QString prefix = dir + QLatin1Char('/');
                if (ssl.isEmpty())
                    failures << QStringLiteral("no OpenSSL 3 libssl loaded");
                if (crypto.isEmpty())
                    failures << QStringLiteral("no OpenSSL 3 libcrypto loaded");
                // Two copies would mean one of them came from the machine.
                if (ssl.size() > 1 || crypto.size() > 1)
                    failures << QStringLiteral("more than one OpenSSL 3 copy loaded");
                for (const QString &p : ssl + crypto) {
                    if (!p.startsWith(prefix, Qt::CaseInsensitive))
                        failures << QStringLiteral("%1 is not under %2").arg(p, dir);
                }
            }
        }
        if (!failures.isEmpty())
            result = verdict(Fail, failures.join(QStringLiteral("; ")));
        else
            result = verdict(Ok, QStringLiteral("backend %1, %2, http %3").arg(active, protocolName(proto)).arg(http));
        app.exit(result);
    });
    app.exec();
    return result;
}
