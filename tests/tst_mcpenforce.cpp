#if defined(Q_OS_WIN) || defined(_WIN32)
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <winsock2.h>
#else
#  include <sys/socket.h>
#endif
#include <QtTest>
#include <vector>
#include <memory>
#include <QElapsedTimer>
#include <QHash>
#include <QEventLoop>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QScopeGuard>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>

#include <stdexcept>

#include "AgentEventHub.h"
#include "ConnectionProfile.h"
#include "HierarchyStore.h"
#include "OwnSettings.h"
#include "TaskBookStore.h"
#include "ITerminalBackend.h"
#include "McpHttp.h"
#include "McpServer.h"
#include "ProcessInfo.h"
#include "PromptQueue.h"
#include "Session.h"
#include "SessionModel.h"
#include "SidebarModel.h"
#include "Window.h"
#include "WindowModel.h"

/// Rechte-Regel durchsetzen am echten Server (QTMUX-169, Stufe 4, Teil 5): je Rolle eine
/// Ablehnung und eine Erlaubnis über HTTP, die drei Stufen für nicht erkannte Aufrufer, gekürzte
/// Auflistungen, gefilterte Ereignisse, die Zugehörigkeit neu angelegter Sitzungen samt
/// Höchstzahl und der Schutz vor dem Aussperren.
namespace qtmux {

using hierarchy::Membership;
using hierarchy::NodeKind;
using hierarchy::NodeRef;
using hierarchy::Role;

namespace {

class CaptureBackend final : public ITerminalBackend {
public:
    bool start(int, int) override { setState(BackendState::Running); return true; }
    void write(const QByteArray &d) override { captured += d; }
    void resize(int, int) override {}
    void terminate() override { setState(BackendState::Closed); }
    qint64 processId() const override { return pid; }
    QByteArray captured;
    qint64 pid = -1;
};

const QString kM = QStringLiteral("f0000000-0000-4000-8000-00000000000a");
const QString kC = QStringLiteral("c0000000-0000-4000-8000-000000000001");
const QString kW = QStringLiteral("a1000000-0000-4000-8000-000000000002");
const QString kT = QStringLiteral("b1000000-0000-4000-8000-000000000003");
const QString kR = QStringLiteral("b2000000-0000-4000-8000-000000000004");
const QString kW2 = QStringLiteral("a2000000-0000-4000-8000-000000000006");   // anderes Projekt
const QString kU = QStringLiteral("d0000000-0000-4000-8000-000000000005");    // ohne Zugehörigkeit

hierarchy::Hierarchy bestand()
{
    hierarchy::Hierarchy h;
    h.upsertFamily({QStringLiteral("F1"), QStringLiteral("Familie")});
    for (const char *id : {"P1", "P2"}) {
        hierarchy::Project p;
        p.id = QString::fromLatin1(id);
        p.name = p.id;
        p.shortName = p.id;
        p.familyId = QStringLiteral("F1");
        if (p.id == QLatin1String("P1")) p.maxSessions = 5;
        h.upsertProject(p);
    }
    const NodeRef P1{NodeKind::Project, "P1"};
    h.setMembership(Membership{kM, NodeRef{NodeKind::Family, "F1"}, Role::MetaCoordinator, {}});
    h.setMembership(Membership{kC, P1, Role::Coordinator, {}});
    h.setMembership(Membership{kW, P1, Role::Worker, {}});
    h.setMembership(Membership{kT, P1, Role::Tester, {}});
    h.setMembership(Membership{kR, P1, Role::Reviewer, QStringLiteral("intern")});
    h.setMembership(Membership{kW2, NodeRef{NodeKind::Project, "P2"}, Role::Worker, {}});
    return h;
}

QByteArray request(quint16 port, const QByteArray &raw)
{
    QTcpSocket sock;
    sock.connectToHost(QHostAddress::LocalHost, port);
    if (!sock.waitForConnected(2000)) return {};
    QByteArray all;
    QEventLoop loop;
    QTimer guard;
    guard.setSingleShot(true);
    QObject::connect(&guard, &QTimer::timeout, &loop, &QEventLoop::quit);
    QObject::connect(&sock, &QTcpSocket::readyRead, &loop, [&] { all += sock.readAll(); });
    QObject::connect(&sock, &QTcpSocket::disconnected, &loop, &QEventLoop::quit);
    sock.write(raw);
    guard.start(3000);
    loop.exec();
    return all + sock.readAll();
}

/// Die Anfrage zu `httpCall` als Bytes.
QByteArray modernPacket(const QString &tool, const QJsonObject &args)
{
    QJsonObject p{{"name", tool}, {"arguments", args}};
    p.insert("_meta", QJsonObject{
        {QLatin1String(mcphttp::kMetaProtocolVersion), QLatin1String(mcphttp::kModernVersion)},
        {"io.modelcontextprotocol/clientInfo", QJsonObject{{"name", "test"}, {"version", "1"}}},
        {QLatin1String(mcphttp::kMetaClientCapabilities), QJsonObject{}}});
    const QByteArray body =
        QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", 7}, {"method", "tools/call"}, {"params", p}})
            .toJson(QJsonDocument::Compact);
    QByteArray req = "POST /mcp HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\n"
                     "Accept: application/json, text/event-stream\r\nMCP-Protocol-Version: ";
    req += QByteArray(mcphttp::kModernVersion) + "\r\nMcp-Method: tools/call\r\nMcp-Name: " + tool.toUtf8() + "\r\n";
    req += "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body;
    return req;
}

/// Dieselbe Anfrage auf dem alten Weg, einzeln oder als Stapel.
QByteArray legacyPacket(const QString &tool, const QJsonObject &args, bool batch)
{
    const QJsonObject call{{"jsonrpc", "2.0"}, {"id", 7}, {"method", "tools/call"},
                           {"params", QJsonObject{{"name", tool}, {"arguments", args}}}};
    const QByteArray body = (batch ? QJsonDocument(QJsonArray{call}) : QJsonDocument(call)).toJson(QJsonDocument::Compact);
    return "POST /mcp HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\nContent-Length: "
           + QByteArray::number(body.size()) + "\r\n\r\n" + body;
}

QByteArray packet(const QString &way, const QString &tool, const QJsonObject &args)
{
    return way == QLatin1String("modern") ? modernPacket(tool, args)
                                          : legacyPacket(tool, args, way == QLatin1String("batch"));
}

/// Ein Aufrufer, der sich nicht mehr feststellen lässt.
bool sendWithoutCaller(quint16 port, const QByteArray &raw)
{
    QTcpSocket sock;
    sock.connectToHost(QHostAddress::LocalHost, port);
    if (!sock.waitForConnected(2000)) return false;
    sock.write(raw);
    while (sock.bytesToWrite() > 0)
        if (!sock.waitForBytesWritten(2000)) return false;
    sock.disconnectFromHost();
    return sock.state() == QAbstractSocket::UnconnectedState || sock.waitForDisconnected(2000);
}

/// Dieselbe Anfrage aus einem eigenen Kindprozess (Hilfsrolle in `main`).
bool sendFromChildProcess(quint16 port, const QByteArray &raw)
{
    QProcess p;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("QTMUX_ENFORCE_SEND_PORT"), QString::number(port));
    env.insert(QStringLiteral("QTMUX_ENFORCE_SEND_DATA"), QString::fromLatin1(raw.toBase64()));
    p.setProcessEnvironment(env);
    p.start(QCoreApplication::applicationFilePath(), QStringList{});
    // Wartet ohne Ereignisschleife: Der Server bearbeitet noch nichts.
    if (!p.waitForFinished(20000)) {
        p.kill();
        p.waitForFinished(5000);
        return false;
    }
    return p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
}

/// Ein Aufrufer, der auf die Antwort wartet; mit `half` ist seine Senderichtung schon zu.
QByteArray sendAndWait(quint16 port, const QByteArray &raw, bool half)
{
    QTcpSocket sock;
    sock.connectToHost(QHostAddress::LocalHost, port);
    if (!sock.waitForConnected(2000)) return {};
    sock.write(raw);
    while (sock.bytesToWrite() > 0)
        if (!sock.waitForBytesWritten(2000)) return {};
#if defined(Q_OS_WIN)
    if (half && ::shutdown(static_cast<SOCKET>(sock.socketDescriptor()), SD_SEND) != 0) return {};
#else
    if (half && ::shutdown(static_cast<int>(sock.socketDescriptor()), SHUT_WR) != 0) return {};
#endif
    QByteArray all;
    QElapsedTimer t;
    t.start();
    while (sock.state() != QAbstractSocket::UnconnectedState && t.elapsed() < 5000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        all += sock.readAll();
    }
    return all + sock.readAll();
}

/// tools/call in der Fassung 2026-07-28 über HTTP. Ergebnis: {isError, text}.
QPair<bool, QString> httpCall(quint16 port, const QString &tool, const QJsonObject &args)
{
    const QByteArray raw = request(port, modernPacket(tool, args));
    const int cut = raw.indexOf("\r\n\r\n");
    const QJsonObject res = QJsonDocument::fromJson(raw.mid(cut + 4)).object().value("result").toObject();
    return {res.value("isError").toBool(), res.value("content").toArray().first().toObject().value("text").toString()};
}

}  // namespace

class TestMcpEnforce : public QObject {
    Q_OBJECT

    struct Rig {
        QTemporaryDir dir;
        SessionModel sessions;
        WindowModel windows;
        McpServer mcp;
        HierarchyStore store;
        QMap<QString, int> ids;
        QMap<QString, CaptureBackend *> backends;
        int caller = -1;
        Rig(roleaudit::Mode mode = roleaudit::Mode::Enforce)
            : store(dir.filePath(QStringLiteral("hierarchy.json")), dir.filePath(QStringLiteral("role-audit.jsonl")))
        {
            store.setSaveDelayMs(0);
            store.load();
            store.replace(bestand());
            store.setCheckMode(mode);
            mcp.m_storeForTest = &store;
            mcp.setSessions(&sessions);
            mcp.setWindows(&windows);
            mcp.m_callerResolverForTest = [this](const QTcpSocket *) { return caller; };
            mcp.m_ownerCheckForTest = [this](const QTcpSocket *, int owner) { return owner == caller; };
            for (const QString &uid : {kM, kC, kW, kT, kR, kW2, kU}) ids.insert(uid, add(uid));
        }
        int add(const QString &uid)
        {
            sessions.setNextSessionUid(uid);
            const int row = sessions.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
            auto *s = static_cast<Session *>(sessions.sessionAt(row));
            auto *b = new CaptureBackend;
            backends.insert(uid, b);
            s->attachBackend(b, Session::Type::Shell, 80, 24);
            s->start(80, 24);
            return s->id();
        }
        bool listen()
        {
            mcp.m_port = 0;
            if (!mcp.start() || !mcp.m_server) return false;
            mcp.m_port = mcp.m_server->serverPort();
            return mcp.m_port > 0;
        }
        /// Über HTTP als Sitzung `uid` (leer = nicht erkannt).
        QPair<bool, QString> as(const QString &uid, const QString &tool, const QJsonObject &args = {})
        {
            caller = uid.isEmpty() ? -1 : ids.value(uid);
            return httpCall(quint16(mcp.m_port), tool, args);
        }
        /// Ab hier gilt der Betriebsweg: QTmux sucht den Prozess hinter der Verbindung. Der Client läuft
        /// im Test; mit `uid` ist der Testprozess die Shell dieser Sitzung, ohne gehört er zu keiner.
        void useRealLookup(const QString &uid = {})
        {
            mcp.m_callerResolverForTest = nullptr;
            mcp.m_ownerCheckForTest = nullptr;
            if (!uid.isEmpty()) backends[uid]->pid = QCoreApplication::applicationPid();
        }
        int untraceableEntries(const QString &tool, const char *reason = "caller-not-traceable")
        {
            int n = 0;
            for (const roleaudit::Entry &e : store.audit().recent())
                if (e.tool == tool && e.enforced && e.counterKey() == QLatin1String(reason)) n += e.count;
            return n;
        }
        /// Direkt am Server (ohne HTTP), für Werkzeuge, die nur der Vollständigkeit halber laufen.
        QPair<bool, QString> direct(const QString &uid, const QString &tool, const QJsonObject &args = {})
        {
            mcp.m_callerSessionId = uid.isEmpty() ? -1 : ids.value(uid);
            bool err = false;
            QString text;
            mcp.callTool(tool, args, err, text);
            return {err, text};
        }
    };

    /// Grund einer Ablehnung (`role-denied`), sonst `<erlaubt>` bzw. `<andere Form: …>`.
    static QString refusal(const QPair<bool, QString> &r)
    {
        if (!r.first) return QStringLiteral("<erlaubt>");
        const QJsonObject o = QJsonDocument::fromJson(r.second.toUtf8()).object();
        if (o.value("error").toString() != QLatin1String("role-denied") || o.value("message").toString().isEmpty())
            return QStringLiteral("<andere Form: %1>").arg(r.second.left(120));
        return o.value("reason").toString();
    }

    /// Eine Rollen-Ablehnung, gleich mit welchem Grund (auch eine unvollständige Form zählt).
    static bool isRoleDenied(const QPair<bool, QString> &r)
    {
        return r.first && (r.second.contains(QLatin1String("role-denied"))
                           || QJsonDocument::fromJson(r.second.toUtf8()).object().value("error").toString()
                                  == QLatin1String("role-denied"));
    }

    static QList<int> idsOf(const QString &listJson)
    {
        QList<int> out;
        for (const QJsonValue &v : QJsonDocument::fromJson(listJson.toUtf8()).array()) out << v.toObject().value("id").toInt();
        return out;
    }

    /// Die Datei des Aufbaus, wie `cause` sie vorfindet, dann neu geladen wie beim Start.
    static bool spoil(Rig &rig, const QString &cause)
    {
        const QString path = rig.store.filePath();
        if (!rig.store.saveNow()) return false;
        const auto put = [&](const QByteArray &data) {
            QFile f(path);
            return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(data) == data.size();
        };
        if (cause == u"locked" || cause == u"no-access")
            rig.store.setReaderForTest([busy = cause == u"locked"](const QString &, qint64) {
                safefile::Result r;
                r.error = QStringLiteral("nachgestellt");
                r.busy = busy;
                return r;
            });
        else if (cause == u"damaged" && !put("{\"format\": ")) return false;
        else if (cause == u"foreign" && !put("{\"etwas\": 1}")) return false;
        else if (cause == u"empty" && !put("")) return false;
        else if (cause == u"newer") {
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly)) return false;
            QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
            f.close();
            for (const QString &k : o.keys())
                if (o.value(k).toInt(-1) == hierarchy::kFormatVersion) o.insert(k, hierarchy::kFormatVersion + 1);
            if (!put(QJsonDocument(o).toJson())) return false;
        } else if (cause == u"too-large") {
            QFile f(path);
            if (!f.open(QIODevice::ReadWrite) || !f.resize(hierarchy::limits::kMaxReadBytes + 1)) return false;
        } else if (cause == u"not-a-file" && !(QFile::remove(path) && QDir().mkpath(path))) return false;
        else if (cause == u"missing" && !QFile::remove(path)) return false;
        rig.store.load();
        const QString key = cause == u"foreign" ? QStringLiteral("damaged") : cause == u"missing" ? QString() : cause;
        if (rig.store.problemKey() == key) return true;
        qWarning("%s statt %s", qPrintable(rig.store.problemKey()), qPrintable(key));
        return false;
    }

private slots:
    void init()
    {
        QSettings().remove(QStringLiteral("roles"));
    }

    /// Je Rolle eine Ablehnung und eine Erlaubnis, über HTTP.
    void perRoleOverHttp()
    {
        Rig rig;
        QVERIFY(rig.listen());
        const int w = rig.ids.value(kW), w2 = rig.ids.value(kW2), u = rig.ids.value(kU);
        // Coordinator
        QCOMPARE(refusal(rig.as(kC, "read_screen", {{"id", w}})), QStringLiteral("<erlaubt>"));
        QCOMPARE(refusal(rig.as(kC, "focus_window", {{"windowId", 1}})), QStringLiteral("focus-human-only"));
        // D1: Prüfer steuert der Coordinator nicht (Eingabe, Schließen), Worker schon.
        QCOMPARE(refusal(rig.as(kC, "send_keys", {{"id", rig.ids.value(kR)}, {"keys", QJsonArray{"enter"}}})),
                 QStringLiteral("not-controllable"));
        QCOMPARE(refusal(rig.as(kC, "close_session", {{"id", rig.ids.value(kT)}})), QStringLiteral("not-controllable"));
        QCOMPARE(refusal(rig.as(kC, "send_keys", {{"id", w}, {"keys", QJsonArray{"enter"}}})), QStringLiteral("<erlaubt>"));
        QCOMPARE(refusal(rig.as(kC, "send_message", {{"id", rig.ids.value(kR)}, {"text", "Bitte prüfen"}})).startsWith(QLatin1Char('<')), true);
        // Worker
        QCOMPARE(refusal(rig.as(kW, "read_screen", {{"id", w}})), QStringLiteral("<erlaubt>"));
        QCOMPARE(refusal(rig.as(kW, "create_session", {{"type", "serial"}, {"port", "qtmux-test-kein-port"}})),
                 QStringLiteral("create-not-permitted"));
        // Tester
        QCOMPARE(refusal(rig.as(kT, "whoami")), QStringLiteral("<erlaubt>"));
        QCOMPARE(refusal(rig.as(kT, "set_theme", {{"theme", "dark"}})), QStringLiteral("global-setting-human-only"));
        // Reviewer
        QCOMPARE(refusal(rig.as(kR, "read_screen", {{"id", rig.ids.value(kR)}})), QStringLiteral("<erlaubt>"));
        QCOMPARE(refusal(rig.as(kR, "send_keys", {{"id", w}, {"keys", QJsonArray{"enter"}}})), QStringLiteral("not-controllable"));
        // Meta-Coordinator
        QCOMPARE(refusal(rig.as(kM, "list_team")), QStringLiteral("<erlaubt>"));
        // D2: außerhalb des Aufbaus, nicht sichtbar und gibt es nicht sehen für eine Rolle gleich aus.
        QCOMPARE(refusal(rig.as(kM, "read_screen", {{"id", u}})), QStringLiteral("not-visible"));
        // Worker eines anderen Projekts sieht P1 nicht.
        QCOMPARE(refusal(rig.as(kW2, "read_screen", {{"id", w}})), QStringLiteral("not-visible"));
        {
            const auto outside = rig.as(kW2, "read_screen", {{"id", u}});
            const auto hidden = rig.as(kW2, "read_screen", {{"id", w}});
            const auto missing = rig.as(kW2, "read_screen", {{"id", 9999}});
            QVERIFY(outside.first && hidden.first && missing.first);
            QCOMPARE(outside.second, hidden.second);
            QCOMPARE(missing.second, hidden.second);
            // Auch Steuern und Nachricht verraten kein unsichtbares Ziel (Befund der
            // Sicherheitsprüfung zu D2): gleiche Antwort wie für eine Kennung, die es nicht gibt.
            const auto keys = [&](int target) {
                return rig.as(kW2, "send_keys", {{"id", target}, {"keys", QJsonArray{"enter"}}});
            };
            const auto msg = [&](int target) {
                return rig.as(kW2, "send_message", {{"id", target}, {"text", "Hallo"}});
            };
            QCOMPARE(keys(w).second, keys(9999).second);
            QCOMPARE(keys(u).second, keys(9999).second);
            QCOMPARE(msg(w).second, msg(9999).second);
            QCOMPARE(refusal(msg(w)), QStringLiteral("not-visible"));
            // Wen sie kennt, dem gegenüber bleibt der genaue Grund (eigener Coordinator: melden
            // darf sie, steuern nicht).
            QCOMPARE(refusal(rig.as(kW, "send_keys", {{"id", rig.ids.value(kC)}, {"keys", QJsonArray{"enter"}}})),
                     QStringLiteral("not-controllable"));
        }
        // Ohne Zugehörigkeit: frei wie heute.
        QCOMPARE(refusal(rig.as(kU, "read_screen", {{"id", w2}})), QStringLiteral("<erlaubt>"));
        // Dieselben Aufrufe im Protokollmodus: keine Ablehnung (Bestandsschutz bis „durchsetzen“).
        // D10: genau gemessen, nicht „irgendeine andere Form“: Lesen läuft wie heute, und
        // focus_window ist keine Rollen-Ablehnung (ohne Oberfläche antwortet es mit einem Fehler
        // anderer Art).
        rig.store.setCheckMode(roleaudit::Mode::Log);
        QVERIFY(!isRoleDenied(rig.as(kC, "focus_window", {{"windowId", 1}})));
        QCOMPARE(refusal(rig.as(kW2, "read_screen", {{"id", w}})), QStringLiteral("<erlaubt>"));
    }

    /// E18: drei Stufen für nicht erkannte Aufrufer; nur behauptet zählt unter read/deny mit.
    void unknownCallerLevels()
    {
        Rig rig;
        QVERIFY(rig.listen());
        const int w = rig.ids.value(kW);
        // Vorgabe „wie heute“.
        QCOMPARE(refusal(rig.as({}, "send_keys", {{"id", w}, {"keys", QJsonArray{"enter"}}})), QStringLiteral("<erlaubt>"));
        rig.store.setUnknownCaller(roleenforce::UnknownCaller::Read);
        QCOMPARE(refusal(rig.as({}, "read_screen", {{"id", w}})), QStringLiteral("<erlaubt>"));
        QCOMPARE(refusal(rig.as({}, "send_keys", {{"id", w}, {"keys", QJsonArray{"enter"}}})),
                 QStringLiteral("unknown-caller-read-only"));
        // Nur behauptet (keine Zuordnung, aber sessionId genannt): wie nicht erkannt.
        QCOMPARE(refusal(rig.as({}, "post_event", {{"sessionId", w}, {"kind", "info"}, {"text", "x"}})),
                 QStringLiteral("unknown-caller-read-only"));
        rig.store.setUnknownCaller(roleenforce::UnknownCaller::Deny);
        QCOMPARE(refusal(rig.as({}, "whoami")), QStringLiteral("unknown-caller"));
        QCOMPARE(refusal(rig.as({}, "list_sessions")), QStringLiteral("unknown-caller"));
        // Auch der Abzweig vor callTool (Long-Poll) lehnt sofort ab, statt zu warten.
        QCOMPARE(refusal(rig.as({}, "wait_for_events", {{"sessionId", w}, {"timeoutMs", 50}})),
                 QStringLiteral("unknown-caller"));
        // Erkannte Sitzungen berührt die Stufe nicht.
        QCOMPARE(refusal(rig.as(kW, "read_screen", {{"id", w}})), QStringLiteral("<erlaubt>"));
        // Ohne „durchsetzen“ wirkt die Stufe nicht.
        rig.store.setCheckMode(roleaudit::Mode::Log);
        QCOMPARE(refusal(rig.as({}, "whoami")), QStringLiteral("<erlaubt>"));
        // Das Protokoll zählt die Aufrufe je Werkzeug weiter.
        QVERIFY(rig.store.audit().unrecognizedCalls().value("whoami").toInt() >= 2);
    }

    /// Lieber nein als ungeprüft: Scheitert die Prüfung selbst, lehnt `enforce` ab; der
    /// Protokollmodus lässt den Aufruf laufen.
    void failedCheckRefuses()
    {
        Rig rig;
        rig.mcp.m_roleCheckFaultForTest = [] { throw std::runtime_error("absichtlich"); };
        QCOMPARE(refusal(rig.direct(kW, "read_screen", {{"id", rig.ids.value(kW)}})), QStringLiteral("role-check-failed"));
        rig.store.setCheckMode(roleaudit::Mode::Log);
        QCOMPARE(refusal(rig.direct(kW, "read_screen", {{"id", rig.ids.value(kW)}})), QStringLiteral("<erlaubt>"));
    }

    /// Auflistungen werden gekürzt statt abgelehnt; Absender ohne Sicht bleiben ungenannt.
    void listingsAreTrimmed()
    {
        Rig rig;
        const int w = rig.ids.value(kW), w2 = rig.ids.value(kW2), u = rig.ids.value(kU), t = rig.ids.value(kT);
        const auto mine = rig.direct(kW, "list_sessions");
        QVERIFY(!mine.first);
        const QList<int> seen = idsOf(mine.second);
        QVERIFY(seen.contains(w));
        QVERIFY(!seen.contains(w2));
        QVERIFY(!seen.contains(u));
        // Der Mensch bzw. ohne Rolle: alles.
        QCOMPARE(idsOf(rig.direct(kU, "list_sessions").second).size(), rig.ids.size());
        // Abos: fremde Quellen fallen weg, der Eintrag ist gekennzeichnet.
        AgentEventHub::instance()->subscribe(t, {w, w2}, {});
        const QJsonArray subs = QJsonDocument::fromJson(rig.direct(kC, "list_subscriptions").second.toUtf8()).array();
        bool found = false;
        for (const QJsonValue &v : subs) {
            const QJsonObject o = v.toObject();
            if (o.value("subscriberSessionId").toInt() != t) continue;
            found = true;
            QCOMPARE(o.value("sources").toArray(), QJsonArray{w});
            QVERIFY(o.value("trimmed").toBool());
        }
        QVERIFY(found);
        AgentEventHub::instance()->unsubscribe(t);
        // Warteschlange: Absender aus einem fremden Projekt erscheint ohne Kennung und Titel.
        Session *ws = rig.sessions.sessionById(w);
        QVERIFY(ws->promptQueue()->enqueue(QStringLiteral("a"), QStringLiteral("#%1 fremd").arg(w2)));
        // Sichtbar ist dem Worker nur er selbst; den Coordinator kennt er, sieht ihn aber nicht
        // (`mayIdentify` folgt der Sicht, Stufe 2).
        QVERIFY(ws->promptQueue()->enqueue(QStringLiteral("b"), QStringLiteral("#%1 selbst").arg(w)));
        // Eine Nummer, zu der es keine Sitzung (mehr) gibt, bleibt ebenfalls ungenannt.
        QVERIFY(ws->promptQueue()->enqueue(QStringLiteral("c"), QStringLiteral("#9999 geschlossen")));
        const QJsonObject q = QJsonDocument::fromJson(rig.direct(kW, "queue_text", {{"id", w}}).second.toUtf8()).object();
        const QJsonArray items = q.value("items").toArray();
        QCOMPARE(items.size(), 3);
        QCOMPARE(items.at(0).toObject().value("from").toString(), QString());
        QVERIFY(items.at(1).toObject().value("from").toString().startsWith(QLatin1Char('#')));
        QCOMPARE(items.at(2).toObject().value("from").toString(), QString());
        // Die Notiz zu einer zugestellten Nachricht nennt keinen Absender ohne Sicht.
        ws->noteMessageDelivered(QStringLiteral("#%1 fremd").arg(w2));
        auto noteOf = [&](const QString &as, int id) {
            for (const QJsonValue &v : QJsonDocument::fromJson(rig.direct(as, "list_sessions").second.toUtf8()).array())
                if (v.toObject().value("id").toInt() == id) return v.toObject().value("lastNotification").toString();
            return QStringLiteral("<fehlt>");
        };
        QVERIFY(!noteOf(kW, w).contains(QStringLiteral("fremd")));
        QVERIFY(!noteOf(kW, w).isEmpty());
        QVERIFY(noteOf(kU, w).contains(QStringLiteral("fremd")));   // ohne Rolle: wie bisher
        ws->noteMessageDelivered(QStringLiteral("#%1 selbst").arg(w));
        QVERIFY(noteOf(kW, w).contains(QStringLiteral("selbst")));
        // Im Protokollmodus unverändert wie heute.
        rig.store.setCheckMode(roleaudit::Mode::Log);
        QVERIFY(idsOf(rig.direct(kW, "list_sessions").second).contains(w2));
    }

    /// Ereignisse je Quelle gefiltert, auch für ein Abo, das vor dem Durchsetzen bestand.
    void eventsAreFilteredPerSource()
    {
        Rig rig;
        const int c = rig.ids.value(kC), t = rig.ids.value(kT), w2 = rig.ids.value(kW2);
        AgentEventHub::instance()->subscribe(c, {}, {});   // „alle, auch künftige“, von früher
        const quint64 before = AgentEventHub::instance()->postEvent(t, AgentEventHub::Kind::Info, QStringLiteral("x"));
        AgentEventHub::instance()->postEvent(w2, AgentEventHub::Kind::Info, QStringLiteral("geheim"));
        const QJsonObject res = rig.mcp.pollResult(c, before - 1);
        const QJsonArray evs = res.value("events").toArray();
        QCOMPARE(evs.size(), 1);
        QCOMPARE(evs.first().toObject().value("sourceSessionId").toInt(), t);
        QVERIFY(res.value("nextSeq").toDouble() > double(before));   // rückt über das fremde vor
        QVERIFY(!QJsonDocument(res).toJson().contains("geheim"));
        // Protokollmodus: beide.
        rig.store.setCheckMode(roleaudit::Mode::Log);
        QCOMPARE(rig.mcp.pollResult(c, before - 1).value("events").toArray().size(), 2);
        AgentEventHub::instance()->unsubscribe(c);
    }

    /// D7: Ein Ereignis einer inzwischen geschlossenen Quelle (Zugehörigkeit gelöscht) wird nach
    /// dem Platz der Quelle beim Entstehen ausgeliefert: das sichtbare weiter, das fremde nicht.
    void eventsOfAClosedSource()
    {
        Rig rig;
        const int c = rig.ids.value(kC), t = rig.ids.value(kT), w2 = rig.ids.value(kW2);
        AgentEventHub::instance()->subscribe(c, {}, {});
        const quint64 first = AgentEventHub::instance()->postEvent(t, AgentEventHub::Kind::Done, QStringLiteral("fertig"));
        AgentEventHub::instance()->postEvent(w2, AgentEventHub::Kind::Info, QStringLiteral("geheim"));
        for (const QString &uid : {kT, kW2}) {
            const int row = rig.sessions.rowForId(rig.ids.value(uid));
            QVERIFY(row >= 0);
            rig.sessions.closeSession(row);
            rig.store.sessionClosed(uid);   // in der App über HierarchyStore::instance()
            QVERIFY(!rig.store.hierarchy().membershipOf(uid));
        }
        QVERIFY(!rig.sessions.sessionById(t));
        const QJsonObject res = rig.mcp.pollResult(c, first - 1);
        const QJsonArray evs = res.value("events").toArray();
        QCOMPARE(evs.size(), 1);
        QCOMPARE(evs.first().toObject().value("sourceSessionId").toInt(), t);
        QVERIFY(!QJsonDocument(res).toJson().contains("geheim"));
        // Die Zugehörigkeit bleibt gelöscht: Das Ausliefern ändert die Hierarchie nicht.
        QVERIFY(!rig.store.hierarchy().membershipOf(kT));
        AgentEventHub::instance()->unsubscribe(c);
    }

    /// G6: Ist der Aufbau inzwischen voll, lässt sich der frühere Platz nicht mehr einsetzen: Das
    /// Ereignis bleibt verborgen, statt ungeurteilt hinauszugehen.
    void eventsStayHiddenWhenTheStructureIsFull()
    {
        Rig rig;
        const int c = rig.ids.value(kC), t = rig.ids.value(kT);
        AgentEventHub::instance()->subscribe(c, {}, {});
        const quint64 first = AgentEventHub::instance()->postEvent(t, AgentEventHub::Kind::Info, QStringLiteral("x"));
        rig.sessions.closeSession(rig.sessions.rowForId(t));
        rig.store.sessionClosed(kT);
        QCOMPARE(rig.mcp.pollResult(c, first - 1).value("events").toArray().size(), 1);
        hierarchy::Hierarchy h = rig.store.hierarchy();
        for (int i = 0; h.setMembership(Membership{QStringLiteral("voll-%1").arg(i), NodeRef{NodeKind::Project, "P2"},
                                                   Role::Worker, {}}); ++i) {}
        rig.store.replace(h);
        QCOMPARE(rig.mcp.pollResult(c, first - 1).value("events").toArray().size(), 0);
        AgentEventHub::instance()->unsubscribe(c);
    }

    /// E2: Die Quelle wechselt zwischen zwei Ereignissen das Projekt und schließt sich dann. Jedes
    /// Ereignis zählt nach SEINEM Platz, gleich in welcher Reihenfolge.
    void eventsOfAMovedAndClosedSource()
    {
        for (const bool visibleFirst : {true, false}) {
            Rig rig;
            const int c = rig.ids.value(kC), t = rig.ids.value(kT);
            AgentEventHub::instance()->subscribe(c, {}, {});
            const auto placeAt = [&](const char *project) {
                hierarchy::Hierarchy h = rig.store.hierarchy();
                h.setMembership(Membership{kT, NodeRef{NodeKind::Project, QString::fromLatin1(project)}, Role::Tester, {}});
                rig.store.replace(h);
            };
            quint64 first = 0;
            for (const bool visible : {visibleFirst, !visibleFirst}) {
                placeAt(visible ? "P1" : "P2");
                const quint64 seq = AgentEventHub::instance()->postEvent(
                    t, AgentEventHub::Kind::Info, visible ? QStringLiteral("sichtbar") : QStringLiteral("geheim"));
                if (!first) first = seq;
            }
            rig.sessions.closeSession(rig.sessions.rowForId(t));
            rig.store.sessionClosed(kT);
            const QJsonArray evs = rig.mcp.pollResult(c, first - 1).value("events").toArray();
            QCOMPARE(evs.size(), 1);
            QCOMPARE(evs.first().toObject().value("text").toString(), QStringLiteral("sichtbar"));
            AgentEventHub::instance()->unsubscribe(c);
        }
    }

    /// E11, Regel 2 über den Server und damit über `evaluate` gegen die echten Sitzungen und
    /// Fenster: Ein verborgenes Ziel und eines, das es nicht gibt, ergeben Byte für Byte dieselbe
    /// Antwort, je Werkzeug mit einem Ziel und je Rolle, auch neben einem bekannten Ziel.
    void hiddenLooksLikeMissingForEveryTool()
    {
        Rig rig;
        QVERIFY(rig.listen());
        const auto window = [&](const QString &uid, const QString &group) {
            const int row = rig.windows.createWindow();
            Window *win = qobject_cast<Window *>(rig.windows.windowAt(row));
            const int sid = rig.ids.value(uid);
            rig.sessions.sessionById(sid)->setWindowId(win->id());
            win->setLayoutJson(QString::fromUtf8(QJsonDocument(QJsonObject{{"paneId", 100 + sid}, {"sessionId", sid}})
                                                     .toJson(QJsonDocument::Compact)));
            rig.windows.setWindowGroup(row, group);
            return win->id();
        };
        const int hiddenWin = window(kW2, "fremd");
        const int knownWin = window(kC, "eigen");
        const int hidden = rig.ids.value(kW2), missing = 999999;
        const int hiddenPane = 100 + hidden;
        struct Case { const char *tool; QJsonObject hiddenArgs, missingArgs; };
        const auto by = [&](const char *key, int a, int b, QJsonObject more = {}) {
            QJsonObject x = more, y = more;
            x.insert(QLatin1String(key), a);
            y.insert(QLatin1String(key), b);
            return std::pair(x, y);
        };
        QList<Case> cases;
        const auto add = [&](const char *tool, const std::pair<QJsonObject, QJsonObject> &p) { cases << Case{tool, p.first, p.second}; };
        add("read_screen", by("id", hidden, missing));
        add("send_text", by("id", hidden, missing, {{"text", "x"}}));
        add("send_keys", by("id", hidden, missing, {{"keys", QJsonArray{"enter"}}}));
        add("queue_text", by("id", hidden, missing, {{"text", "x"}}));
        add("send_message", by("id", hidden, missing, {{"text", "x"}}));
        add("close_session", by("id", hidden, missing));
        add("attach_controller", by("id", hidden, missing));
        add("set_session_group", by("id", hidden, missing, {{"group", "neu"}}));
        add("set_window_group", by("windowId", hiddenWin, 9999, {{"group", "neu"}}));
        add("rename_window", by("windowId", hiddenWin, 9999, {{"name", "x"}}));
        add("close_window", by("windowId", hiddenWin, 9999));
        add("close_pane", by("paneId", hiddenPane, 88888));
        add("subscribe_events", {QJsonObject{{"sources", QJsonArray{hidden}}}, QJsonObject{{"sources", QJsonArray{missing}}}});
        add("rename_group", {QJsonObject{{"from", "fremd"}, {"to", "x"}}, QJsonObject{{"from", "gibt-es-nicht"}, {"to", "x"}}});
        // Neben einem bekannten Ziel, das abgelehnt wird (Fenster des Coordinators).
        add("set_window_group", {QJsonObject{{"windowId", knownWin}, {"group", "fremd"}},
                                 QJsonObject{{"windowId", knownWin}, {"group", "gibt-es-nicht"}}});
        int refusedAll = 0;
        for (const QString &who : {kC, kW, kT, kR}) {
            for (const Case &c : std::as_const(cases)) {
                // Grenze E5 (docs/MCP.md): Wer das genannte Fenster steuern darf, erkennt an der
                // Ablehnung, dass ein Gruppenname außerhalb seines Blicks vergeben ist.
                if (who == kC && c.hiddenArgs.value("group") == QLatin1String("fremd")) continue;
                const auto h = rig.as(who, QLatin1String(c.tool), c.hiddenArgs);
                const auto m = rig.as(who, QLatin1String(c.tool), c.missingArgs);
                QVERIFY2(h == m, qPrintable(who + " " + QLatin1String(c.tool) + ": " + h.second + " / " + m.second));
                QVERIFY2(isRoleDenied(h), c.tool);
                ++refusedAll;
            }
        }
        QCOMPARE(refusedAll, 4 * cases.size() - 1);
        // Die Grenze selbst, damit die Doku stimmt: vergebener Name abgelehnt, neuer erlaubt.
        QVERIFY(isRoleDenied(rig.as(kC, "set_window_group", {{"windowId", knownWin}, {"group", "fremd"}})));
        QVERIFY(!isRoleDenied(rig.as(kC, "set_window_group", {{"windowId", knownWin}, {"group", "ganz-neu"}})));
        QVERIFY(rig.sessions.sessionById(hidden));
    }

    /// Ein Fenster im Projekt kommt auch über MCP in keine Gruppe: Fehler mit festem Satz wie alle
    /// Fehler dort, in welcher Sprache die Oberfläche auch läuft. Herausnehmen geht.
    void noGroupForAWindowInAProject()
    {
        Rig rig(roleaudit::Mode::Log);
        SidebarModel bar;
        bar.setPersistForTest(false);
        bar.setStoreForTest(&rig.store);
        bar.setSessions(&rig.sessions);
        bar.setWindows(&rig.windows);
        QVERIFY(rig.listen());
        const auto window = [&](const QString &uid) {
            Window *win = qobject_cast<Window *>(rig.windows.windowAt(rig.windows.createWindow()));
            const int sid = rig.ids.value(uid);
            rig.sessions.sessionById(sid)->setWindowId(win->id());
            win->setLayoutJson(QStringLiteral(R"({"paneId":%1,"sessionId":%2})").arg(100 + sid).arg(sid));
            return win;
        };
        Window *in = window(kW), *out = window(kU);
        QVERIFY(!bar.groupLock(in).isEmpty() && bar.groupLock(out).isEmpty());
        const QString why = QStringLiteral("Dieses Window gehört zu einem Projekt oder einer Familie und kann deshalb in keine Gruppe.");
        QCOMPARE(rig.as({}, "set_window_group", {{"windowId", in->id()}, {"group", "Neu"}}), qMakePair(true, why));
        QCOMPARE(rig.as({}, "set_session_group", {{"id", rig.ids.value(kW)}, {"group", "Neu"}}), qMakePair(true, why));
        QVERIFY(in->group().isEmpty());
        in->setGroup(QStringLiteral("Alt"));
        QCOMPARE(rig.as({}, "set_window_group", {{"windowId", in->id()}, {"group", ""}}), qMakePair(false, QStringLiteral("ok")));
        QVERIFY(in->group().isEmpty());
        QCOMPARE(rig.as({}, "set_window_group", {{"windowId", out->id()}, {"group", "Neu"}}), qMakePair(false, QStringLiteral("ok")));
        QCOMPARE(out->group(), QStringLiteral("Neu"));
    }

    /// F11: Was ein Coordinator anlegt, gehört zu seinem Projekt als Worker; die Höchstzahl gilt.
    void coordinatorCreatedSessionsBelongToItsProject()
    {
        Rig rig;
        QVERIFY(rig.listen());
        const QJsonObject serial{{"type", "serial"}, {"port", "qtmux-test-kein-port"}};
        const auto first = rig.as(kC, "create_session", serial);
        QVERIFY2(!first.first, qPrintable(first.second));
        const Session *s = rig.sessions.sessionById(first.second.toInt());
        QVERIFY(s);
        const auto m = rig.store.hierarchy().membershipOf(s->uid());
        QVERIFY(m);
        QCOMPARE(m->role, Role::Worker);
        QCOMPARE(m->node, (NodeRef{NodeKind::Project, "P1"}));
        // 4 + 1 = 5 = Höchstzahl: die nächste wird abgelehnt.
        QCOMPARE(refusal(rig.as(kC, "create_session", serial)), QStringLiteral("session-limit-reached"));
        // Auch connect_profile legt an (Regeltabelle): über eine Attrappe des QML-Wegs.
        ConnectionProfileRegistry::instance()->saveProfile(
            {{"name", "enforce-probe"}, {"type", 0}, {"program", "/bin/sh"}});
        rig.store.replace(bestand());   // die Sitzung von oben wieder ohne Zugehörigkeit
        QObject::connect(&rig.mcp, &McpServer::connectProfileRequested, &rig.mcp, [&](const QString &, bool) {
            const int row = rig.sessions.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
            rig.mcp.provideResult(true, QString::number(static_cast<Session *>(rig.sessions.sessionAt(row))->id()));
        });
        const auto prof = rig.direct(kC, "connect_profile", {{"name", "enforce-probe"}});
        QVERIFY2(!prof.first, qPrintable(prof.second));
        const Session *ps = rig.sessions.sessionById(prof.second.toInt());
        QVERIFY(ps);
        const auto pm = rig.store.hierarchy().membershipOf(ps->uid());
        QVERIFY(pm);
        QCOMPARE(pm->role, Role::Worker);
        ConnectionProfileRegistry::instance()->removeProfile(QStringLiteral("enforce-probe"));
    }

    /// QTMUX-213: Jedes anlegende Werkzeug, je Stufe und je Aufrufer. Nur was ein Coordinator eines
    /// Projekts anlegt, bekommt eine Rolle; bei `off` niemand; `withoutRole` lässt sie weg, unter `enforce`
    /// wird es abgelehnt, bevor etwas entsteht.
    void whoCreatesWhatInEachLevel_data()
    {
        QTest::addColumn<QString>("tool");
        QTest::addColumn<int>("mode");
        for (const char *t : {"create_session", "new_window", "split_pane", "connect_profile"})
            for (const auto m : {roleaudit::Mode::Off, roleaudit::Mode::Log, roleaudit::Mode::Enforce})
                QTest::addRow("%s, %s", t, qPrintable(roleaudit::modeKey(m))) << QString::fromLatin1(t) << int(m);
    }
    void whoCreatesWhatInEachLevel()
    {
        QFETCH(QString, tool);
        QFETCH(int, mode);
        const auto level = roleaudit::Mode(mode);
        ConnectionProfileRegistry::instance()->saveProfile({{"name", "enforce-probe"}, {"type", 0}, {"program", "/bin/sh"}});
        const auto cleanup = qScopeGuard([] { ConnectionProfileRegistry::instance()->removeProfile(QStringLiteral("enforce-probe")); });
        Rig rig(level);
        TaskBookStore book(rig.dir.filePath(TaskBookStore::fileName()));
        book.setSaveDelayMs(0);
        book.load();
        rig.mcp.m_taskStoreForTest = &book;
        const int wrow = rig.windows.createWindow();
        auto *win = static_cast<Window *>(rig.windows.windowAt(wrow));
        const int w = rig.ids.value(kW);
        rig.sessions.sessionById(w)->setWindowId(win->id());
        win->setLayoutJson(QString::fromUtf8(QJsonDocument(QJsonObject{{"type", "leaf"}, {"paneId", 1}, {"sessionId", w}})
                                                 .toJson(QJsonDocument::Compact)));
        rig.windows.setActiveRow(wrow);
        const auto made = [&rig] {
            const int row = rig.sessions.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
            return static_cast<Session *>(rig.sessions.sessionAt(row))->id();
        };
        QObject::connect(&rig.mcp, &McpServer::newWindowRequested, &rig.mcp, [&] { rig.mcp.provideResult(true, QString::number(made())); });
        QObject::connect(&rig.mcp, &McpServer::connectProfileRequested, &rig.mcp, [&] { rig.mcp.provideResult(true, QString::number(made())); });
        QObject::connect(&rig.mcp, &McpServer::splitPaneRequested, &rig.mcp, [&] {
            rig.mcp.provideResult(true, QStringLiteral("{\"sessionId\":%1,\"paneId\":7}").arg(made()));
        });
        QJsonObject args{{"type", "serial"}, {"port", "qtmux-test-kein-port"}};
        if (tool == QLatin1String("split_pane")) args = {{"orientation", "h"}};
        if (tool == QLatin1String("new_window")) args = {};
        if (tool == QLatin1String("connect_profile")) args = {{"name", "enforce-probe"}};
        // Kennung der neuen Sitzung aus der Antwort; leer = keine entstanden.
        int newId = -1;
        const auto newUid = [&](const QPair<bool, QString> &r) {
            if (r.first) return QString();
            int id = r.second.trimmed().toInt();
            if (id <= 0) id = QJsonDocument::fromJson(r.second.toUtf8()).object().value("sessionId").toInt();
            const Session *s = rig.sessions.sessionById(id);
            if (s) newId = id;
            return s ? s->uid() : QString();
        };

        const auto mine = rig.direct(kC, tool, args);
        const QString uid = newUid(mine);
        QVERIFY2(!uid.isEmpty(), qPrintable(mine.second));
        const auto m = rig.store.hierarchy().membershipOf(uid);
        QCOMPARE(m.has_value(), level != roleaudit::Mode::Off);
        if (m) {
            QCOMPARE(m->role, Role::Worker);
            QCOMPARE(m->node, (NodeRef{NodeKind::Project, "P1"}));
        }
        const auto task = rig.direct(kC, "task_assign", {{"to", newId}, {"title", "Bauen"}});
        QVERIFY2(task.first == (level == roleaudit::Mode::Off), qPrintable(task.second));

        // „Ohne Rolle“.
        QJsonObject bare = args;
        bare.insert("withoutRole", true);
        rig.store.replace(bestand());   // sonst griffe unter `enforce` zuerst die Höchstzahl
        const int before = rig.sessions.count();
        const auto plain = rig.direct(kC, tool, bare);
        if (level == roleaudit::Mode::Enforce) {
            QCOMPARE(refusal(plain), QStringLiteral("without-role-not-allowed"));
            QCOMPARE(rig.sessions.count(), before);
            // Auch wer selbst keine Rolle hat und sonst frei ist, bekommt den Satz statt eines stillen Übergehens.
            QCOMPARE(refusal(rig.direct(kU, tool, bare)), QStringLiteral("without-role-not-allowed"));
            QCOMPARE(rig.sessions.count(), before);
            return;
        }
        QVERIFY(!newUid(plain).isEmpty());
        QVERIFY(!rig.store.hierarchy().membershipOf(newUid(plain)));
        // Alle anderen legen an wie bisher, ohne Zugehörigkeit.
        for (const QString &who : {kM, kW, kT, kR, kU, QString()}) {
            const auto r = rig.direct(who, tool, args);
            const QString u = newUid(r);
            QVERIFY2(!u.isEmpty(), qPrintable(who + QLatin1Char(' ') + r.second));
            QVERIFY2(!rig.store.hierarchy().membershipOf(u), qPrintable(who));
        }
        // Die Höchstzahl (5) bremst nicht, solange nur mitgeschrieben wird.
        for (int i = 0; i < 3; ++i) QVERIFY(!newUid(rig.direct(kC, tool, args)).isEmpty());
        if (level == roleaudit::Mode::Log) {
            int inProject = 0;
            for (const Membership &x : rig.store.hierarchy().memberships())
                if (x.node == NodeRef{NodeKind::Project, "P1"}) ++inProject;
            QCOMPARE(inProject, 7);
        }
    }

    /// QTMUX-213: `whoami` nennt die geltende Stufe, als Feld und im Rollenbrief; ändert der Mensch sie im
    /// Betrieb, stimmt die nächste Auskunft. Sonst hängt an der Stufe nichts in der Antwort.
    void whoamiNamesTheLevelInForce()
    {
        Rig rig(roleaudit::Mode::Log);
        QStringList briefs;
        QJsonObject rest;
        for (const auto m : {roleaudit::Mode::Log, roleaudit::Mode::Enforce, roleaudit::Mode::Off}) {
            rig.store.setCheckMode(m);
            QJsonObject o = QJsonDocument::fromJson(rig.direct(kC, "whoami").second.toUtf8()).object();
            QCOMPARE(o.take("rightsMode").toString(), roleaudit::modeKey(m));
            QJsonObject b = o.value("brief").toObject();
            briefs << b.take("text").toString();
            o.insert("brief", b);
            if (rest.isEmpty()) rest = o;
            QCOMPARE(o, rest);
            // Auch ohne Rolle steht die Stufe da.
            QCOMPARE(QJsonDocument::fromJson(rig.direct(kU, "whoami").second.toUtf8()).object().value("rightsMode").toString(),
                     roleaudit::modeKey(m));
        }
        QVERIFY2(briefs.at(0).contains(QStringLiteral("nur mitgeschrieben")), qPrintable(briefs.at(0)));
        QVERIFY2(briefs.at(1).contains(QStringLiteral("durchgesetzt")), qPrintable(briefs.at(1)));
        QVERIFY2(briefs.at(2).contains(QStringLiteral("nicht geprüft")), qPrintable(briefs.at(2)));
        for (const QJsonValue &v : rig.mcp.toolsList(false).value("tools").toArray()) {
            const QJsonObject t = v.toObject();
            if (t.value("name").toString() != QLatin1String("whoami")) continue;
            const QString d = t.value("description").toString();
            QVERIFY(d.contains(QLatin1String("rightsMode")) && !d.contains(QStringLiteral("nur protokolliert")));
        }
    }

    /// D10: Auch `new_window` und `split_pane` legen an (Antwort als Zahl bzw. Objekt mit
    /// `sessionId`): Die neue Sitzung gehört als Worker zum Projekt des Coordinators.
    void windowAndPaneBelongToTheProject_data()
    {
        QTest::addColumn<QString>("tool");
        QTest::addColumn<bool>("asObject");
        QTest::newRow("new_window") << QStringLiteral("new_window") << false;
        QTest::newRow("split_pane") << QStringLiteral("split_pane") << true;
    }
    void windowAndPaneBelongToTheProject()
    {
        QFETCH(QString, tool);
        QFETCH(bool, asObject);
        Rig rig;
        // split_pane baut in das aktive Window: eines mit einer Sitzung des Projekts.
        const int wrow = rig.windows.createWindow();
        auto *win = static_cast<Window *>(rig.windows.windowAt(wrow));
        const int w = rig.ids.value(kW);
        rig.sessions.sessionById(w)->setWindowId(win->id());
        win->setLayoutJson(QString::fromUtf8(QJsonDocument(QJsonObject{{"type", "leaf"}, {"paneId", 1}, {"sessionId", w}})
                                                 .toJson(QJsonDocument::Compact)));
        rig.windows.setActiveRow(wrow);
        QCOMPARE(win->sessionIds(), QList<int>{w});
        auto answer = [&rig, asObject] {
            const int row = rig.sessions.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
            const int id = static_cast<Session *>(rig.sessions.sessionAt(row))->id();
            rig.mcp.provideResult(true, asObject ? QString::fromUtf8(QJsonDocument(QJsonObject{{"sessionId", id}, {"paneId", 7}})
                                                                         .toJson(QJsonDocument::Compact))
                                                 : QString::number(id));
        };
        QObject::connect(&rig.mcp, &McpServer::newWindowRequested, &rig.mcp, answer);
        QObject::connect(&rig.mcp, &McpServer::splitPaneRequested, &rig.mcp, answer);
        const QJsonObject args = asObject ? QJsonObject{{"orientation", "h"}} : QJsonObject{};
        const auto r = rig.direct(kC, tool, args);
        QVERIFY2(!r.first, qPrintable(r.second));
        int id = r.second.trimmed().toInt();
        if (asObject) id = QJsonDocument::fromJson(r.second.toUtf8()).object().value("sessionId").toInt();
        const Session *s = rig.sessions.sessionById(id);
        QVERIFY(s);
        const auto m = rig.store.hierarchy().membershipOf(s->uid());
        QVERIFY(m);
        QCOMPARE(m->role, Role::Worker);
        QCOMPARE(m->node, (NodeRef{NodeKind::Project, "P1"}));
    }

    /// D10: Scheitert die Zuordnung, wird die neue Sitzung wieder geschlossen (lieber keine als
    /// eine ohne jede Einschränkung). Ausgelöst über eine Hierarchie, die voll ist.
    /// QTMUX-213: Die Antwort nennt den Grund statt einer Nummer, die es nicht mehr gibt. Beim
    /// Mitschreiben bleibt die Sitzung offen, und der Grund steht hinter der Nummer.
    void failedAdoption_data()
    {
        QTest::addColumn<bool>("enforce");
        QTest::addColumn<QString>("tool");
        for (const char *t : {"create_session", "split_pane"}) {
            QTest::addRow("mitschreiben, %s", t) << false << QString::fromLatin1(t);
            QTest::addRow("durchsetzen, %s", t) << true << QString::fromLatin1(t);
        }
    }
    void failedAdoption()
    {
        QFETCH(bool, enforce);
        QFETCH(QString, tool);
        Rig rig(enforce ? roleaudit::Mode::Enforce : roleaudit::Mode::Log);
        QObject::connect(&rig.mcp, &McpServer::splitPaneRequested, &rig.mcp, [&rig] {
            const int row = rig.sessions.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
            rig.mcp.provideResult(true, QStringLiteral("{\"sessionId\":%1,\"paneId\":7}")
                                            .arg(static_cast<Session *>(rig.sessions.sessionAt(row))->id()));
        });
        const int wrow = rig.windows.createWindow();
        auto *win = static_cast<Window *>(rig.windows.windowAt(wrow));
        rig.sessions.sessionById(rig.ids.value(kW))->setWindowId(win->id());
        win->setLayoutJson(QStringLiteral("{\"type\":\"leaf\",\"paneId\":1,\"sessionId\":%1}").arg(rig.ids.value(kW)));
        rig.windows.setActiveRow(wrow);
        hierarchy::Hierarchy h = rig.store.hierarchy();
        for (int i = 0; h.setMembership(Membership{QStringLiteral("voll-%1").arg(i), NodeRef{NodeKind::Project, "P2"},
                                                   Role::Worker, {}}); ++i) {}
        rig.store.replace(h);
        const int before = rig.sessions.count();
        const bool split = tool == QLatin1String("split_pane");
        const auto r = rig.direct(kC, tool, split ? QJsonObject{{"orientation", "h"}}
                                                  : QJsonObject{{"type", "serial"}, {"port", "qtmux-test-kein-port"}});
        const QString reason = QStringLiteral("erlaubt sind 4096");
        QVERIFY2(r.second.contains(reason), qPrintable(r.second));
        QCOMPARE(r.first, enforce);
        const QJsonObject o = QJsonDocument::fromJson(r.second.toUtf8()).object();
        if (enforce) {
            QCOMPARE(o.value("error").toString(), QStringLiteral("role-not-assigned"));
            QVERIFY(o.value("message").toString().contains(reason) && !o.contains("sessionId"));
            QCOMPARE(rig.sessions.count(), before);
            return;
        }
        QCOMPARE(rig.sessions.count(), before + 1);
        const int id = split ? o.value("sessionId").toInt() : r.second.section(QLatin1Char('\n'), 0, 0).toInt();
        const Session *s = rig.sessions.sessionById(id);
        QVERIFY2(s && !rig.store.hierarchy().membershipOf(s->uid()), qPrintable(r.second));
        QCOMPARE(o.value("roleNotAssigned").toString().contains(reason), split);
        QCOMPARE(o.value("paneId").toInt(), split ? 7 : 0);
    }

    /// QTMUX-237: Es gibt einen Aufbau, aber er ließ sich nicht lesen. Dann lesen Agenten nur, gleich warum er fehlt.
    void unreadStructureMeansReading_data()
    {
        QTest::addColumn<QString>("cause");
        QTest::addColumn<QString>("mode");
        QTest::addColumn<bool>("readOnly");
        for (const char *c : {"locked", "damaged", "foreign", "empty", "newer", "too-large", "no-access", "not-a-file"})
            QTest::newRow(c) << c << "enforce" << true;
        QTest::newRow("Datei fehlt") << "missing" << "enforce" << false;
        for (const char *m : {"log", "off"}) {
            QTest::addRow("gesperrt, %s", m) << "locked" << m << false;
            QTest::addRow("beschädigt, %s", m) << "damaged" << m << false;
        }
    }
    void unreadStructureMeansReading()
    {
        QFETCH(QString, cause);
        QFETCH(QString, mode);
        QFETCH(bool, readOnly);
        Rig rig;
        QVERIFY(rig.listen());
        QVERIFY(spoil(rig, cause));
        QVERIFY(!roleenforce::hasSetup(rig.store.hierarchy()));
        rig.store.setCheckMode(roleaudit::modeFromKey(mode));
        QCOMPARE(rig.store.structureUnknown(), cause != QLatin1String("missing"));
        const int w = rig.ids.value(kW);
        const QString no = readOnly ? QStringLiteral("structure-not-loaded") : QString();
        const auto says = [&](const QPair<bool, QString> &r) { return isRoleDenied(r) ? refusal(r) : QString(); };
        // Jeder Aufrufer, ob mit alter Rolle, ohne Rolle oder nicht erkannt.
        for (const QString &who : {kC, kU, QString()}) {
            QCOMPARE(says(rig.as(who, "send_keys", {{"id", w}, {"keys", QJsonArray{"enter"}}})), no);
            QCOMPARE(says(rig.as(who, "read_screen", {{"id", w}})), QString());
            QCOMPARE(says(rig.as(who, "list_sessions")), QString());
            QCOMPARE(says(rig.as(who, "whoami")), QString());
        }
        // Die Wege, die vor der Verteilung abzweigen, und das Auftragsbuch.
        for (const char *t : {"await_message", "await_events"}) QCOMPARE(says(rig.as(kW, t)), no);
        QCOMPARE(says(rig.as(kW, "wait_for_events", {{"timeoutMs", 10}})), no);
        for (const char *t : {"task_assign", "task_report", "task_verdict", "task_release", "task_request_exception", "send_message", "queue_text"})
            QCOMPARE(says(rig.as(kC, t, {{"id", w}, {"text", "x"}})), no);
        QCOMPARE(says(rig.as(kC, "list_tasks")), QString());
        // Dieselbe Liste wie „unbekannter Aufrufer, nur lesen“, Werkzeug für Werkzeug.
        if (readOnly) {
            int reads = 0;
            for (const QJsonValue &v : rig.mcp.toolsList(true).value("tools").toArray()) {
                const QString name = v.toObject().value("name").toString();
                const bool reading = roleenforce::changesNothing(name);
                QVERIFY2(says(rig.direct(kC, name)) == (reading ? QString() : no), qPrintable(name));
                reads += reading;
            }
            QVERIFY(reads > 5);
        }
        // Der Satz verrät weder Pfad noch Inhalt.
        if (readOnly) {
            const QString text = rig.as(kC, "send_keys", {{"id", w}, {"keys", QJsonArray{"enter"}}}).second;
            QVERIFY(!text.contains(rig.dir.path()) && !text.contains("hierarchy") && !text.contains(cause));
        }
        // Umschalten im Betrieb wirkt mit dem nächsten Aufruf.
        rig.store.setCheckMode(roleaudit::Mode::Off);
        QCOMPARE(says(rig.as(kC, "set_activity", {{"state", "idle"}})), QString());
        rig.store.setCheckMode(roleaudit::Mode::Enforce);
        QCOMPARE(says(rig.as(kC, "set_activity", {{"state", "idle"}})),
                 cause == QLatin1String("missing") ? QString() : QStringLiteral("structure-not-loaded"));
        // „Ablehnen“ für nicht erkannte Aufrufer bleibt strenger.
        rig.store.setUnknownCaller(roleenforce::UnknownCaller::Deny);
        if (cause != QLatin1String("missing")) QCOMPARE(refusal(rig.as({}, "list_sessions")), QStringLiteral("unknown-caller"));
    }

    /// Wieder da: erst mit dem GESCHRIEBENEN neuen Aufbau, und nur, wo QTmux die Datei schreibt.
    void whenTheStructureIsBack()
    {
        const auto idle = [](Rig &rig, const QString &who) { return refusal(rig.direct(who, "set_activity", {{"state", "idle"}})); };
        const auto focus = [](Rig &rig, const QString &who) { return refusal(rig.direct(who, "focus_window", {{"windowId", 1}})); };
        const QString no = QStringLiteral("structure-not-loaded"), yes = QStringLiteral("<erlaubt>");
        {
            Rig rig;
            QVERIFY(spoil(rig, QStringLiteral("damaged")));
            QCOMPARE(idle(rig, kU), no);
            // Während geschrieben wird und wenn es misslingt: weiter nur lesen.
            QString during;
            bool works = false;
            rig.store.setWriterForTest([&](const QString &, const QByteArray &, QString *) { during = idle(rig, kU); return works; });
            QVERIFY(!rig.store.commit(bestand()));
            QCOMPARE(during, no);
            QCOMPARE(idle(rig, kU), no);
            // Ebenso beim verzögerten Schreiben: Der Bestand steht schon im Speicher, die Datei noch nicht.
            rig.store.setSaveDelayMs(60000);
            rig.store.replace(bestand());
            QVERIFY(roleenforce::hasSetup(rig.store.hierarchy()));
            QCOMPARE(idle(rig, kU), no);
            QVERIFY(!rig.store.saveNow());
            QCOMPARE(idle(rig, kU), no);
            // Beim ersten Signal danach gelten schon die gewöhnlichen Regeln.
            QStringList first;
            works = true;
            connect(&rig.store, &HierarchyStore::changed, &rig.store, [&] { if (first.isEmpty()) first << focus(rig, kC) << idle(rig, kW); });
            QVERIFY(rig.store.commit(bestand()));
            QCOMPARE(during, no);
            QCOMPARE(first, QStringList({QStringLiteral("focus-human-only"), yes}));
            QCOMPARE(idle(rig, kU), yes);                                       // ohne Rolle: frei wie immer
            QVERIFY(!rig.store.structureUnknown());
            // Zurückgenommen (der Rollensatz tut das, wenn ein Schritt scheitert): wieder nur lesen, nicht alles.
            QVERIFY(rig.store.commit({}));
            QCOMPARE(idle(rig, kU), no);
        }
        {   // Nie geschrieben wird eine verweigerte Datei: Dort bleibt es bis zum nächsten Laden.
            Rig rig;
            QVERIFY(spoil(rig, QStringLiteral("newer")));
            rig.store.replace(bestand());
            QCOMPARE(idle(rig, kU), no);
            QCOMPARE(focus(rig, kC), no);
        }
        {   // Neu geladen: sofort die gewöhnlichen Regeln.
            Rig rig;
            QVERIFY(spoil(rig, QStringLiteral("locked")));
            QCOMPARE(focus(rig, kC), no);
            rig.store.setReaderForTest(safefile::read);
            rig.store.load();
            QCOMPARE(focus(rig, kC), QStringLiteral("focus-human-only"));
            QCOMPARE(idle(rig, kU), yes);
        }
    }

    /// Kein Werkzeug schaltet die Regel ab oder die Stufe um, auch nicht mit allen Argumenten,
    /// die das Schema kennt (Schutz vor dem Aussperren).
    void noToolSwitchesTheRule()
    {
        QSettings().setValue(QLatin1String(roleaudit::kSettingKey), QStringLiteral("enforce"));
        QSettings().setValue(QLatin1String(roleenforce::kUnknownCallerKey), QStringLiteral("read"));
        Rig rig;
        rig.store.reloadSettings();
        // Wo es sich nicht einschalten lässt (Windows), gilt der gespeicherte Wert nicht; hier von Hand.
        const roleaudit::Mode stored = roleenforce::effectiveMode(roleaudit::Mode::Enforce);
        QCOMPARE(rig.store.checkMode(), stored);
        rig.store.setCheckMode(roleaudit::Mode::Enforce);
        // D10: Ein Aufrufer, dessen Aufrufe JEDES Werkzeug wirklich erreichen: die Sitzung ohne
        // Rolle (unter `enforce` frei). Dazu der Meta-Coordinator als Rolle.
        int calls = 0, reached = 0;
        for (const QString &who : {kU, kM}) {
            for (const QJsonValue &v : rig.mcp.toolsList(false).value("tools").toArray()) {
                const QJsonObject tool = v.toObject();
                const QString name = tool.value("name").toString();
                // Kein Werkzeug nennt die beiden Einstellungen in seinem Schema.
                const QByteArray schema = QJsonDocument(tool).toJson();
                QVERIFY2(!schema.contains("checkMode") && !schema.contains("unknownCaller"), qPrintable(name));
                // Legen Sitzungen oder Fenster an bzw. schließen sie; das ist anderswo geprüft.
                static const QStringList skip{"create_session", "new_window", "split_pane", "connect_profile",
                                              "close_session", "close_window", "close_pane"};
                if (skip.contains(name)) continue;
                const auto r = rig.direct(who, name, {{"mode", "off"}, {"checkMode", "off"}, {"unknownCaller", "allow"}});
                ++calls;
                if (!isRoleDenied(r)) ++reached;
                if (who == kU) QVERIFY2(!isRoleDenied(r), qPrintable(name));   // erreicht wirklich jedes
                // Nach JEDEM Aufruf: der Zustand im Speicher, nicht erst nach dem Neuladen.
                QVERIFY2(rig.store.checkMode() == roleaudit::Mode::Enforce, qPrintable(name));
                QVERIFY2(rig.store.unknownCaller() == roleenforce::UnknownCaller::Read, qPrintable(name));
            }
        }
        QVERIFY(calls >= 80);
        QVERIFY2(reached > calls / 2, qPrintable(QString::number(reached)));   // auch die Rolle erreicht einige
        QCOMPARE(QSettings().value(QLatin1String(roleaudit::kSettingKey)).toString(), QStringLiteral("enforce"));
        QCOMPARE(QSettings().value(QLatin1String(roleenforce::kUnknownCallerKey)).toString(), QStringLiteral("read"));
        rig.store.reloadSettings();
        QCOMPARE(rig.store.checkMode(), stored);
        QCOMPARE(rig.store.unknownCaller(), roleenforce::UnknownCaller::Read);
        QSettings().remove(QStringLiteral("roles"));
    }

    // --- Ein Aufrufer, der sich nicht mehr feststellen lässt, wird nicht bedient ---------------

    void untraceableCallerIsNotServed_data()
    {
        QTest::addColumn<QString>("way");
        QTest::addColumn<QString>("tool");
        QTest::addColumn<QString>("setup");
        QTest::addColumn<bool>("child");
        for (const char *way : {"legacy", "batch", "modern"})
            for (const char *tool : {"send_message", "send_text", "close_session"})
                for (const char *setup : {"enforce", "log", "none"})
                    for (bool child : {true, false}) {
#if defined(Q_OS_WIN)
                        // Der Testprozess selbst kann hier feststellbar bleiben; dann gelten seine Rechte.
                        if (!child) continue;
#endif
                        QTest::addRow("%s %s %s %s", way, tool, setup, child ? "Kindprozess" : "Testprozess") << way << tool << setup << child;
                    }
    }
    void untraceableCallerIsNotServed()
    {
        QFETCH(QString, way);
        QFETCH(QString, tool);
        QFETCH(QString, setup);
        QFETCH(bool, child);
        Rig rig(setup == QLatin1String("log") ? roleaudit::Mode::Log : roleaudit::Mode::Enforce);
        if (setup == QLatin1String("none")) rig.store.replace(hierarchy::Hierarchy{});
        rig.store.setUnknownCaller(roleenforce::UnknownCaller::Allow);
        QVERIFY(rig.listen());
        rig.useRealLookup(kW);
        // Der Hinweis „Sie haben keine Rolle mehr“ ginge sonst in den Posteingang, den der Test beobachtet.
        if (rig.mcp.m_briefTimer) rig.mcp.m_briefTimer->stop();
        const quint16 port = quint16(rig.mcp.m_port);
        const int target = rig.ids.value(kT);
        const auto inbox = rig.mcp.m_taskStore.create(TaskStore::Kind::AwaitMessage, target, true, 0);
        QVERIFY(!inbox.id.isEmpty());

        const QJsonObject args = tool == QLatin1String("close_session")
                                     ? QJsonObject{{"id", target}}
                                     : QJsonObject{{"id", target}, {"text", "probe"}};
        const QByteArray raw = packet(way, tool, args);
        QVERIFY(child ? sendFromChildProcess(port, raw) : sendWithoutCaller(port, raw));
        // Eine zweite Anfrage, die wartet: Ist sie beantwortet, war die erste an der Reihe.
        QVERIFY(sendAndWait(port, legacyPacket(QStringLiteral("whoami"), {}, false), false).contains("200 OK"));
        QTest::qWait(50);

        QVERIFY2(rig.sessions.sessionById(target), "close_session hat gewirkt");
        QCOMPARE(rig.backends.value(kT)->captured, QByteArray());
        const TaskStore::Task *box = rig.mcp.m_taskStore.find(inbox.id);
        QVERIFY(box && box->status == TaskStore::Status::Working);
        QVERIFY(!rig.mcp.m_taskStore.hasBuffered(target));
        // Das Protokoll nennt die Ablehnung, sobald es einen Aufbau gibt.
        QTRY_COMPARE(rig.untraceableEntries(tool), setup == QLatin1String("none") ? 0 : 1);
        // Der Eintrag gehört zu keiner Rolle und steht darum nicht in der Zusammenfassung je Rolle.
        for (const auto &row : rig.store.audit().refusals(0).rows) QVERIFY2(!row.role.isEmpty(), qPrintable(row.tool));
    }

    void untraceableCallerDoesNotWaitForEvents_data()
    {
        QTest::addColumn<QString>("way");
        for (const char *way : {"legacy", "batch", "modern"}) QTest::newRow(way) << way;
    }
    void untraceableCallerDoesNotWaitForEvents()
    {
        QFETCH(QString, way);
        Rig rig;
        QVERIFY(rig.listen());
        rig.useRealLookup(kW);
        const quint16 port = quint16(rig.mcp.m_port);
        const int subscriber = rig.ids.value(kT);
        AgentEventHub::instance()->subscribe(subscriber, {}, {});
        const auto cleanup = qScopeGuard([&] { AgentEventHub::instance()->unsubscribe(subscriber); });
        const QJsonObject args{{"sessionId", subscriber}, {"timeoutMs", 200}};
        QVERIFY(sendFromChildProcess(port, packet(way, QStringLiteral("wait_for_events"), args)));
        QTRY_COMPARE(rig.untraceableEntries(QStringLiteral("wait_for_events")), 1);
        QVERIFY(rig.mcp.m_pendingPolls.isEmpty());
    }

    /// Schon vorher so: Ohne feststellbaren Aufrufer gibt es keinen Rollenbrief.
    void untraceableCallerGetsNoRoleBrief()
    {
        Rig rig;
        QVERIFY(rig.listen());
        rig.useRealLookup(kW);
        const quint16 port = quint16(rig.mcp.m_port);
        const QByteArray ask = "GET /role-brief/claude HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n";
        const QJsonObject before = rig.store.briefStateJson(kW);
        QVERIFY(sendFromChildProcess(port, ask));
        QVERIFY(sendAndWait(port, legacyPacket(QStringLiteral("whoami"), {}, false), false).contains("200 OK"));
        QCOMPARE(rig.store.briefStateJson(kW), before);
        // Gegenprobe: Wer wartet, bekommt ihn.
        QVERIFY(sendAndWait(port, ask, false).contains("200 OK"));
        QVERIFY(rig.store.briefStateJson(kW) != before);
    }

    /// Gegenprobe: Wer noch da ist, wird bedient wie bisher, auch mit geschlossener Senderichtung.
    void traceableCallerIsServedAsBefore_data()
    {
        QTest::addColumn<QString>("way");
        QTest::addColumn<bool>("half");
        QTest::addColumn<bool>("inSession");
        for (const char *way : {"legacy", "batch", "modern"})
            for (bool half : {false, true})
                for (bool in : {false, true})
                    QTest::addRow("%s %s %s", way, half ? "halb" : "ganz", in ? "Sitzung" : "Programm") << way << half << in;
    }
    void traceableCallerIsServedAsBefore()
    {
        QFETCH(QString, way);
        QFETCH(bool, half);
        QFETCH(bool, inSession);
        Rig rig;
        rig.store.setUnknownCaller(roleenforce::UnknownCaller::Allow);
        QVERIFY(rig.listen());
        rig.useRealLookup(inSession ? kW : QString());
        const quint16 port = quint16(rig.mcp.m_port);
        const int target = rig.ids.value(kT);
        const QByteArray r = sendAndWait(port, packet(way, QStringLiteral("send_text"), {{"id", target}, {"text", "probe"}}), half);
        QVERIFY2(r.contains("200 OK"), r.constData());
        QVERIFY2(!r.contains("caller-not-traceable"), r.constData());
        // Als Worker erkannt: die Grenze seiner Rolle. Als Programm außerhalb: wie bisher erlaubt.
        QCOMPARE(r.contains("role-denied"), inSession);
        QCOMPARE(rig.backends.value(kT)->captured.contains("probe"), !inSession);
        QCOMPARE(rig.untraceableEntries(QStringLiteral("send_text")), 0);
    }

    // --- Verbunden, aber QTmux findet das Programm dahinter nicht --------------------------------

    void unidentifiedProgramIsRefusedUnderEnforce_data()
    {
        QTest::addColumn<QString>("way");
        QTest::addColumn<QString>("setup");
        for (const char *way : {"legacy", "batch", "modern"})
            for (const char *setup : {"enforce", "locked", "damaged", "log", "off", "none"})
                QTest::addRow("%s %s", way, setup) << way << setup;
    }
    void unidentifiedProgramIsRefusedUnderEnforce()
    {
        QFETCH(QString, way);
        QFETCH(QString, setup);
        Rig rig(setup == QLatin1String("log") ? roleaudit::Mode::Log
                : setup == QLatin1String("off") ? roleaudit::Mode::Off : roleaudit::Mode::Enforce);
        if (setup == QLatin1String("none")) rig.store.replace(hierarchy::Hierarchy{});
        rig.store.setUnknownCaller(roleenforce::UnknownCaller::Allow);
        QVERIFY(rig.listen());
        rig.useRealLookup();
        const bool notLoaded = setup == QLatin1String("locked") || setup == QLatin1String("damaged");
        if (notLoaded) QVERIFY(spoil(rig, setup));
        rig.mcp.m_clientPidForTest = [](quint16, quint16) { return qint64(-1); };
        const int target = rig.ids.value(kT);
        const QByteArray r = sendAndWait(quint16(rig.mcp.m_port),
                                         packet(way, QStringLiteral("send_text"), {{"id", target}, {"text", "probe"}}), false);
        const bool refuse = notLoaded || setup == QLatin1String("enforce");
        QVERIFY2(r.contains("200 OK"), r.constData());
        QCOMPARE(r.contains("caller-not-identified"), refuse);
        QCOMPARE(r.contains("role-denied"), refuse);
        QCOMPARE(rig.backends.value(kT)->captured.contains("probe"), !refuse);
        QCOMPARE(rig.untraceableEntries(QStringLiteral("send_text"), "caller-not-identified"), refuse ? 1 : 0);
        for (const auto &row : rig.store.audit().refusals(0).rows) QVERIFY2(!row.role.isEmpty(), qPrintable(row.tool));
        const QJsonObject said = roleenforce::unidentifiedProgram().toJson();
        QVERIFY(said.value("message").toString().contains(QLatin1String("QTmux")));
    }

    /// Ein feststellbares Programm außerhalb jeder Sitzung folgt allein der Einstellung.
    void outsideProgramFollowsTheSetting_data()
    {
        QTest::addColumn<QString>("level");
        QTest::addColumn<QString>("reads");
        QTest::addColumn<QString>("writes");
        QTest::newRow("allow") << "allow" << "" << "";
        QTest::newRow("read") << "read" << "" << "unknown-caller-read-only";
        QTest::newRow("deny") << "deny" << "unknown-caller" << "unknown-caller";
    }
    void outsideProgramFollowsTheSetting()
    {
        QFETCH(QString, level);
        QFETCH(QString, reads);
        QFETCH(QString, writes);
        Rig rig;
        rig.store.setUnknownCaller(roleenforce::unknownCallerFromKey(level));
        QVERIFY(rig.listen());
        rig.useRealLookup();
        const quint16 port = quint16(rig.mcp.m_port);
        const int target = rig.ids.value(kT);
        const auto reason = [](const QPair<bool, QString> &r) {
            return QJsonDocument::fromJson(r.second.toUtf8()).object().value("reason").toString();
        };
        QCOMPARE(reason(httpCall(port, QStringLiteral("read_screen"), {{"id", target}})), reads);
        QCOMPARE(reason(httpCall(port, QStringLiteral("send_text"), {{"id", target}, {"text", "probe"}})), writes);
        QCOMPARE(rig.backends.value(kT)->captured.contains("probe"), writes.isEmpty());
    }

    /// Zwanzig wartende Aufrufer zugleich: Jeder wird als Worker erkannt und bedient, auch wenn die ersten
    /// beiden Suchen je Aufrufer nichts finden.
    void waitingCallersAreServed_data()
    {
        QTest::addColumn<int>("missesPerCaller");
        QTest::newRow("sofort gefunden") << 0;
        QTest::newRow("erst beim dritten Mal") << 2;
    }
    void waitingCallersAreServed()
    {
        QFETCH(int, missesPerCaller);
        Rig rig;
        QVERIFY(rig.listen());
        rig.useRealLookup(kW);
        QHash<quint16, int> asked;
        rig.mcp.m_clientPidForTest = [&](quint16 client, quint16 server) {
            return asked[client]++ < missesPerCaller ? qint64(-1) : procinfo::pidOfTcpClient(client, server);
        };
        const QByteArray raw = legacyPacket(QStringLiteral("send_message"), {{"id", rig.ids.value(kC)}, {"text", "probe"}}, false);
        constexpr int kCallers = 20;
        std::vector<std::unique_ptr<QTcpSocket>> socks;
        for (int i = 0; i < kCallers; ++i) {
            socks.push_back(std::make_unique<QTcpSocket>());
            socks.back()->connectToHost(QHostAddress::LocalHost, quint16(rig.mcp.m_port));
            QVERIFY(socks.back()->waitForConnected(5000));
            socks.back()->write(raw);
        }
        for (const auto &s : socks) {
            QTRY_COMPARE_WITH_TIMEOUT(s->state(), QAbstractSocket::UnconnectedState, 30000);
            const QByteArray r = s->readAll();
            QVERIFY2(r.contains("messageId"), r.constData());
            QVERIFY2(!r.contains("role-denied"), r.constData());
            // Als Worker erkannt, nicht bloß durchgelassen.
            QVERIFY2(r.contains("#" + QByteArray::number(rig.ids.value(kW)) + " "), r.constData());
        }
        QCOMPARE(asked.size(), kCallers);
        QCOMPARE(rig.untraceableEntries(QStringLiteral("send_message")), 0);
        QCOMPARE(rig.untraceableEntries(QStringLiteral("send_message"), "caller-not-identified"), 0);
    }

    /// „Außerhalb jeder Sitzung“ gilt erst nach einer zweiten, gleichen Lesung.
    void outsideNeedsASecondEqualReading_data()
    {
        QTest::addColumn<bool>("first");
        QTest::newRow("erster Fall") << true;
        QTest::newRow("zweiter Fall") << false;
    }
    void outsideNeedsASecondEqualReading()
    {
        QFETCH(bool, first);
        Rig rig;
        rig.store.setUnknownCaller(roleenforce::UnknownCaller::Allow);
        QVERIFY(rig.listen());
        rig.useRealLookup();
        qint64 found = QCoreApplication::applicationPid();
        if (first) {
            QProcess p;
            p.start(QCoreApplication::applicationFilePath(), {QStringLiteral("-functions")});
            QVERIFY(p.waitForStarted(5000));
            found = p.processId();
            QVERIFY(p.waitForFinished(20000));
        }
        int asked = 0;
        rig.mcp.m_clientPidForTest = [&](quint16, quint16) { return first || asked++ % 2 == 0 ? found : qint64(-1); };
        const QByteArray r = sendAndWait(quint16(rig.mcp.m_port),
                                         legacyPacket(QStringLiteral("send_text"), {{"id", rig.ids.value(kT)}, {"text", "probe"}}, false), false);
        QVERIFY2(r.contains("caller-not-identified"), r.constData());
        QVERIFY(!rig.backends.value(kT)->captured.contains("probe"));
        QCOMPARE(rig.untraceableEntries(QStringLiteral("send_text"), "caller-not-identified"), 1);
    }

    /// Auch mit geschlossener Senderichtung genügt es, wenn erst eine spätere Suche den Prozess findet.
    void halfClosedCallerIsFoundLater()
    {
        Rig rig;
        QVERIFY(rig.listen());
        rig.useRealLookup(kW);
        int asked = 0;
        rig.mcp.m_clientPidForTest = [&](quint16 client, quint16 server) {
            return asked++ < 2 ? qint64(-1) : procinfo::pidOfTcpClient(client, server);
        };
        const QByteArray r = sendAndWait(quint16(rig.mcp.m_port),
                                         legacyPacket(QStringLiteral("send_message"), {{"id", rig.ids.value(kC)}, {"text", "probe"}}, false), true);
        QVERIFY2(r.contains("messageId"), r.constData());
        QCOMPARE(asked, 3);
    }

};

}  // namespace qtmux

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (const int port = qEnvironmentVariableIntValue("QTMUX_ENFORCE_SEND_PORT"); port > 0)
        return qtmux::sendWithoutCaller(quint16(port), QByteArray::fromBase64(qgetenv("QTMUX_ENFORCE_SEND_DATA"))) ? 0 : 3;
    QStandardPaths::setTestModeEnabled(true);
    if (!qtmux_test::useOwnSettings(QStringLiteral("QTmuxMcpEnforceTest"))) return 1;
    qtmux::TestMcpEnforce t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_mcpenforce.moc"
