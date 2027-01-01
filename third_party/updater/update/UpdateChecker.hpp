#pragma once

// appupdate::UpdateChecker — thin QNetworkAccessManager wrapper (modelled on
// a consumer app's AI client): one in-flight request at a time, abort()
// cancels it, all callbacks run on the owner's thread via QNetworkReply
// signals.
//
// Check flow: GET <base>/<product>/manifest.json.sig (64 raw bytes), then
// GET <base>/<product>/manifest.json, verify the Ed25519 signature over the
// EXACT manifest bytes BEFORE parsing, then parse, then — contract V1,
// docs/SHARED.md „Update-Härtung“ — bind it to this client: `product` and
// `channel` must be the expected ones (ErrorKind::WrongProduct), and its
// `serial` must not be older than the highest one accepted before
// (ErrorKind::Replay, lastSerial from the app's SerialStore). Only a
// manifest that passed all of it reaches the callback, and only then is a
// higher serial handed to the store. http(s) fetches are
// cache-busted (?ts=<epoch> + AlwaysNetwork) because manifest.json is the
// one mutable file on the webspace; file:// URLs are left untouched, which
// is what makes fixture-based dry-runs free.
//
// Download flow: streams the artifact to a temp file <filename>.XXXXXX.part
// in <destDir>, emits progress, aborts the moment more than the manifest's
// `size` has arrived and refuses fewer at the end (ErrorKind::Size — a
// server cannot fill the disk or hand over a truncated file), verifies the
// SHA-256 from the manifest on
// what landed on disk, and only then REPLACES the name <destDir>/<filename>
// (rename, never an overwrite of the old file — docs/SHARED.md „Downloader:
// ersetzen, nie überschreiben“). A mismatch, an abort or a failed replace
// deletes the temp file, leaves an older file of that name untouched and
// reports an error; it never hands the caller a corrupt installer. A
// symlink at the name is replaced, its target is never written.
//
// ⚠️ SIGNATURE ASYMMETRY — this class is NOT the pattern the ESP32 fleet
// follows, and reading it as one leads to a wrong conclusion about them.
// Schema-1 manifests have two consumers with different trust anchors:
//
//   here (desktop)   manifest.json.sig is fetched and the Ed25519 signature
//                    over the exact manifest bytes is verified BEFORE any
//                    field is parsed. The signature is the anchor.
//   the ESP32 firmware (its own product channels)
//                    does not fetch manifest.json.sig at all. It trusts TLS
//                    for the manifest, and authenticity comes one layer
//                    down, from the Ed25519 signature in the 96-byte trailer
//                    of the firmware image that the bootloader checks before
//                    committing. See the manifest reader in the firmware.
//
// The practical consequence sits in tools/updates/publish.py: it publishes
// the .sig for every product because the desktop channels need it, and it
// enforces the device's hard field limits (url ≤ 223, MAJOR.MINOR.PATCH with
// each component ≤ 255) only on the ESP32 channels — those limits are parse
// failures on the device and mean nothing here.

#include "update/ProxyConfig.hpp"
#include "update/SerialStore.hpp"
#include "update/UpdateManifest.hpp"

#include <QAuthenticator>
#include <QByteArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QUrl>

#include <functional>
#include <memory>
#include <optional>

class QFile;
class QNetworkReply;

namespace appupdate {

// A download that receives NO data for this long ends with ErrorKind::Network
// (stall deadline, 2026-11-19). Measured reason: a server that accepts and
// goes quiet — before the headers or in the middle of the body — kept a
// download open for good; Qt sets no transfer timeout of its own here. The
// clock restarts with every chunk that arrives, so a slow but steady download
// is never cut, and it rests while the proxy asks for credentials.
inline constexpr int kDownloadStallTimeoutMs = 60'000;

// The same for each request of a check (signature, then manifest). Shorter:
// these are a few hundred bytes, and an app that checks several products one
// after the other waits once per product. It also stays below the flow's limit
// for a whole check (kCheckDeadlineMs), so a silent server always ends here,
// and that limit is left for an answer that trickles.
inline constexpr int kCheckStallTimeoutMs = 30'000;

class UpdateChecker : public QObject {
    Q_OBJECT

public:
    // `publicKey32`: raw 32-byte Ed25519 public key. Empty selects the
    // built-in production key (UpdateKeys.hpp); tests inject their fixture
    // key here.
    explicit UpdateChecker(const QUrl& baseUrl, const QString& product,
                           const QByteArray& publicKey32 = QByteArray(),
                           QObject* parent = nullptr);
    ~UpdateChecker() override;

    using CheckCallback =
        std::function<void(std::optional<UpdateManifest>, QString error)>;
    void checkForUpdate(CheckCallback callback);

    // ---- Contract V1: product binding and replay protection -------------
    // The channel the manifest must name. Default "stable"
    // (policy::kDefaultChannel). The product is the constructor's slug.
    void setExpectedChannel(const QString& channel);
    [[nodiscard]] QString expectedChannel() const { return m_channel; }

    // Where the app keeps lastSerial — see SerialStore.hpp for the contract.
    //
    // Without a store lastSerial is 0 on every check: every signed manifest
    // of the right product is accepted, i.e. NO replay protection. That is
    // the transition behaviour, not a mode to stay in — checkForUpdate warns
    // once per checker (qWarning) when it runs without one.
    using SerialStore = appupdate::SerialStore;
    void setSerialStore(SerialStore store);
    [[nodiscard]] bool hasSerialStore() const { return m_serialStore.isSet(); }

    using DownloadCallback =
        std::function<void(QString localPath, QString error)>;
    void downloadArtifact(const UpdateArtifact& artifact,
                          const QString& destDir, DownloadCallback callback);

    // The stall deadline above; for tests (default kDownloadStallTimeoutMs).
    // Applies to downloads started afterwards. 0 or less switches it off.
    void setDownloadStallTimeoutForTests(int ms) { m_downloadStallTimeoutMs = ms; }
    [[nodiscard]] int downloadStallTimeout() const { return m_downloadStallTimeoutMs; }
    // The same for the requests of a check (default kCheckStallTimeoutMs).
    void setCheckStallTimeoutForTests(int ms) { m_checkStallTimeoutMs = ms; }
    [[nodiscard]] int checkStallTimeout() const { return m_checkStallTimeoutMs; }
    // Bytes of the last download that reached the file, counted here (not
    // taken from the throttled progress signal) - also when it failed. For
    // "the connection dropped at X of Y".
    [[nodiscard]] qint64 lastDownloadReceived() const { return m_lastDownloadReceived; }

    // ---- Proxy support (MAC-36) -------------------------------------------
    // Applies to BOTH network paths — manifest fetch and artifact download.
    // Set per instance, never through QNetworkProxyFactory's process-wide
    // switch: this library lives inside three applications, and a global
    // side effect from a vendored lib would hit a host app's own HTTP client and
    // QTmux's own network paths too.
    void setProxyConfig(const ProxyConfig& cfg);
    [[nodiscard]] ProxyConfig proxyConfig() const { return m_proxy; }
    // True when the last request went (or the running one goes) through a
    // proxy — Manual, or System resolved to one. For the flow's "this can take
    // longer through a proxy" line (design state 1); no effect on requests.
    [[nodiscard]] bool proxyInUse() const;

    // Asked when the proxy demands authentication. Return true after
    // filling user/password, false to give up (which ends the request with
    // ErrorKind::ProxyAuthenticationRequired instead of retrying forever).
    // `previousAttemptFailed` is true from the second challenge onwards, so
    // an app can say "wrong password" rather than asking again blankly.
    //
    // The library never stores what it receives here beyond the request,
    // and never writes it anywhere. Whether the app keeps it in session
    // memory or a keychain is the app's decision.
    using ProxyCredentialProvider = std::function<bool(
        const QString& proxyHost, quint16 proxyPort,
        bool previousAttemptFailed,
        QString* user, QString* password)>;
    void setProxyCredentialProvider(ProxyCredentialProvider provider);

    // Why the last operation failed. Additive: the existing QString error
    // in both callbacks is unchanged, so existing consumers keep compiling
    // and can adopt this at their own pace.
    enum class ErrorKind : std::uint8_t {
        None = 0,
        // Nothing is published for this product — a clean negative answer,
        // NOT a failure. The server is right and the operator has nothing
        // to fix. Kept apart from Network because the two demand opposite
        // reactions: wait for a release vs. check the connection.
        NotPublished,
        Network,      // transport failed for a non-proxy reason
        Http,         // server answered, but not with 200
        Signature,    // Ed25519 over the manifest bytes did not verify
        Parse,        // manifest unreadable
        Hash,         // artifact SHA-256 mismatch
        File,         // could not write the download
        // Contract V1 (2026-11-16). Each its own kind, because each demands
        // a different reaction — and none of them may read as "no update":
        // a replayed manifest is an attack or a broken server, not news.
        WrongProduct,  // signed, but product/channel are not ours (or absent)
        Replay,        // serial older than accepted before, or missing
        Size,          // the server sent more (or fewer) bytes than `size`
        // Proxy-specific, so a misconfigured proxy never reads as
        // "server unreachable" — the operator would search in the wrong
        // place, which is exactly what these exist to prevent.
        ProxyAuthenticationRequired,  // challenged, no credentials supplied
        ProxyAuthenticationFailed,    // credentials supplied and rejected
        ProxyUnreachable,             // proxy itself did not answer
        ProxyResolutionFailed,        // system proxy could not be resolved
        // Manual proxy without host or port: no connection is tried at all
        // (going direct instead would bypass the proxy the user asked for).
        ProxyIncomplete,
    };
    [[nodiscard]] ErrorKind lastErrorKind() const { return m_lastErrorKind; }

    [[nodiscard]] bool busy() const { return !m_activeReply.isNull(); }
    void abort();

signals:
    void downloadProgress(qint64 receivedBytes, qint64 totalBytes);

private:
    QNetworkReply* get(const QUrl& url);
    // get() with the stall deadline of a check. The flag says whether it was
    // the deadline that ended the reply.
    QNetworkReply* getForCheck(const QUrl& url, std::shared_ptr<bool>* stalled);
    // Error text and kind for a check's request that failed.
    QString checkFailure(QNetworkReply* reply, const QString& what, bool stalled);
    // Clears the in-flight marker and schedules the reply for deletion. Call
    // this BEFORE invoking a user callback — see the definition for why.
    void finishActive(QNetworkReply* reply);
    [[nodiscard]] QUrl productUrl(const QString& fileName) const;

    // Applies m_proxy to m_nam. For Mode::System this runs the blocking
    // resolution on a worker thread with a timeout (see ProxyConfig.hpp)
    // and caches the outcome for the lifetime of this checker, so the
    // 64-second worst case can be paid at most once.
    bool manualProxyIncomplete(const QUrl& target) const;
    void ensureProxyApplied(const QUrl& target);
    void onProxyAuthRequired(const QNetworkProxy& proxy, QAuthenticator* auth);

    QNetworkAccessManager m_nam;
    QPointer<QNetworkReply> m_activeReply;
    QUrl m_baseUrl;
    QString m_product;
    QByteArray m_publicKey;
    QString m_channel;
    SerialStore m_serialStore;
    bool m_warnedNoSerialStore = false;
    int m_downloadStallTimeoutMs = kDownloadStallTimeoutMs;
    int m_checkStallTimeoutMs = kCheckStallTimeoutMs;
    qint64 m_lastDownloadReceived = 0;

    ProxyConfig m_proxy;
    ProxyCredentialProvider m_credentialProvider;
    ErrorKind m_lastErrorKind = ErrorKind::None;
    bool m_proxyResolved = false;      // System mode resolved this session
    int  m_authAttempts  = 0;          // guards the 407 loop
    static constexpr int kMaxAuthAttempts = 3;
};

}  // namespace appupdate
