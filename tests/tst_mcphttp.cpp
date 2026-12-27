#include <QtTest>
#include <QEventLoop>
#include <QFile>
#include <QDir>
#include <QTemporaryDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>

#if defined(Q_OS_WIN)
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>   // GetProcessTimes: Startzeit der Agenten-Attrappen (Umstiegs-Skript)
#endif

#include "AgentEventHub.h"
#include "ITerminalBackend.h"
#include "McpHttp.h"
#include "McpServer.h"
#include "OwnSettings.h"
#include "Session.h"
#include "SessionModel.h"
#include "TaskStore.h"
#include "qtmux_version.h"

// Der MCP-Server über die HTTP-Leitung (QTMUX-162): Kopfzeilen, Statuscodes und Rumpf je
// Fall, alter Weg und Revision 2026-07-28 nebeneinander, Tasks samt Posteingang.
//
// Der Client läuft im selben Prozess; wer anruft, setzt der Test über die Naht
// m_callerResolverForTest (im Betrieb ordnet QTmux den Client-Prozess seiner Session zu).
// Sessions: seriell auf einem nicht vorhandenen Port mit Mitschnitt-Backend, wie in
// tst_mcpmessage — kein Prozess, alle Plattformen.
namespace qtmux {

class HttpCaptureBackend final : public ITerminalBackend {
public:
    bool start(int, int) override { setState(BackendState::Running); return true; }
    void write(const QByteArray &d) override { captured += d; }
    void resize(int, int) override {}
    void terminate() override { setState(BackendState::Closed); }
    qint64 processId() const override { return pid; }
    QByteArray captured;
    qint64 pid = -1;
};

struct HttpReply {
    int status = 0;
    QByteArray head;
    QByteArray body;
    QJsonObject json() const { return QJsonDocument::fromJson(body).object(); }
    QJsonArray jsonArray() const { return QJsonDocument::fromJson(body).array(); }
    QByteArray header(const QByteArray &lowerName) const {
        for (const QByteArray &l : head.split('\n')) {
            const int c = l.indexOf(':');
            if (c > 0 && l.left(c).trimmed().toLower() == lowerName) return l.mid(c + 1).trimmed();
        }
        return {};
    }
};

class TestMcpHttp : public QObject {
    Q_OBJECT

    quint16 m_port = 0;
    qint64 m_now = 1'800'000'000'000LL;
    int m_caller = -1;
    bool m_fromNetwork = false;
    SessionModel *m_sessions = nullptr;
    McpServer *m_mcp = nullptr;
    QHash<int, HttpCaptureBackend *> m_backends;
    QList<QProcess *> m_idle;

    // Session, die wie eine Shell ohne laufendes Programm aussieht: ihr Prozess existiert
    // (ein `sleep`) und hat keine Kinder. So greift die Regel „nackte Shell“ wie im Betrieb.
    int addBareShellSession() {
        const int id = addSession();
        auto *p = new QProcess;
        p->start(QStringLiteral("/bin/sleep"), {QStringLiteral("60")});
        if (!p->waitForStarted(5000)) return -1;
        m_idle.append(p);
        m_backends.value(id)->pid = p->processId();
        return id;
    }

    int addSession() {
        const int row = m_sessions->createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
        auto *s = static_cast<Session *>(m_sessions->sessionAt(row));
        auto *b = new HttpCaptureBackend;
        s->attachBackend(b, Session::Type::Shell, 80, 24);
        s->start(80, 24);
        s->requestActivity(QStringLiteral("idle"));
        m_backends.insert(s->id(), b);
        return s->id();
    }

    HttpReply raw(const QByteArray &request, int timeoutMs = 5000) {
        QTcpSocket sock;
        sock.connectToHost(QHostAddress::LocalHost, m_port);
        if (!sock.waitForConnected(2000)) return {};
        HttpReply r;
        QByteArray all;
        QEventLoop loop;
        QTimer guard;
        guard.setSingleShot(true);
        connect(&guard, &QTimer::timeout, &loop, &QEventLoop::quit);
        connect(&sock, &QTcpSocket::readyRead, &loop, [&] { all += sock.readAll(); });
        connect(&sock, &QTcpSocket::disconnected, &loop, &QEventLoop::quit);
        sock.write(request);
        guard.start(timeoutMs);
        loop.exec();
        all += sock.readAll();
        const int he = all.indexOf("\r\n\r\n");
        if (he < 0) return r;
        r.head = all.left(he);
        r.body = all.mid(he + 4);
        const QList<QByteArray> first = r.head.split('\n').first().split(' ');
        if (first.size() >= 2) r.status = first.at(1).toInt();
        return r;
    }

    static QByteArray httpPost(const QByteArray &path, const QByteArray &body,
                               const QList<QPair<QByteArray, QByteArray>> &headers = {}) {
        QByteArray req = "POST " + path + " HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\n"
                         "Accept: application/json, text/event-stream\r\n";
        for (const auto &h : headers) req += h.first + ": " + h.second + "\r\n";
        req += "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body;
        return req;
    }

    HttpReply legacy(const QString &method, const QJsonObject &params = {}, const QJsonValue &id = 1) {
        QJsonObject o{{"jsonrpc", "2.0"}, {"method", method}, {"params", params}};
        if (!id.isUndefined()) o.insert("id", id);
        return raw(httpPost("/mcp", QJsonDocument(o).toJson(QJsonDocument::Compact)));
    }

    static QJsonObject meta(bool tasks = true, const QString &version = QLatin1String(mcphttp::kModernVersion)) {
        QJsonObject ext;
        if (tasks) ext.insert(QLatin1String(mcphttp::kTasksExtension), QJsonObject{});
        return QJsonObject{
            {QLatin1String(mcphttp::kMetaProtocolVersion), version},
            {"io.modelcontextprotocol/clientInfo", QJsonObject{{"name", "test"}, {"version", "1"}}},
            {QLatin1String(mcphttp::kMetaClientCapabilities), QJsonObject{{"extensions", ext}}}};
    }

    // Anfrage der neuen Fassung, Kopfzeilen wie Claude Code sie setzt. `over` ersetzt
    // bzw. entfernt (leerer Wert) einzelne Kopfzeilen.
    HttpReply modern(const QString &method, QJsonObject params = {}, bool tasks = true,
                     const QHash<QByteArray, QByteArray> &over = {}, const QJsonValue &id = 7) {
        params.insert("_meta", meta(tasks));
        QHash<QByteArray, QByteArray> h{{"MCP-Protocol-Version", mcphttp::kModernVersion},
                                        {"Mcp-Method", method.toUtf8()}};
        if (method == QLatin1String("tools/call")) h.insert("Mcp-Name", params.value("name").toString().toUtf8());
        if (method.startsWith(QLatin1String("tasks/")))
            h.insert("Mcp-Name", params.value("taskId").toString().toUtf8());
        for (auto it = over.constBegin(); it != over.constEnd(); ++it) h.insert(it.key(), it.value());
        QList<QPair<QByteArray, QByteArray>> list;
        for (auto it = h.constBegin(); it != h.constEnd(); ++it)
            if (!it.value().isEmpty()) list.append({it.key(), it.value()});
        QJsonObject o{{"jsonrpc", "2.0"}, {"method", method}, {"params", params}};
        if (!id.isUndefined()) o.insert("id", id);
        return raw(httpPost("/mcp", QJsonDocument(o).toJson(QJsonDocument::Compact), list));
    }

    HttpReply modernCall(const QString &tool, const QJsonObject &args = {}, bool tasks = true) {
        return modern(QStringLiteral("tools/call"), QJsonObject{{"name", tool}, {"arguments", args}}, tasks);
    }
    HttpReply taskGet(const QString &id, const QString &m = QStringLiteral("tasks/get")) {
        return modern(m, QJsonObject{{"taskId", id}});
    }
    static QString toolText(const HttpReply &r) {
        return r.json().value("result").toObject().value("content").toArray().first().toObject()
            .value("text").toString();
    }
    static QJsonObject toolJson(const HttpReply &r) {
        return QJsonDocument::fromJson(toolText(r).toUtf8()).object();
    }
    // Werkzeug über den alten Weg aufrufen (Absender = aktueller m_caller).
    QJsonObject legacyTool(const QString &name, const QJsonObject &args) {
        return toolJson(legacy(QStringLiteral("tools/call"), QJsonObject{{"name", name}, {"arguments", args}}));
    }

    static QByteArray readFile(const QString &name) {
        QFile f(QFINDTESTDATA(QStringLiteral("data/mcp/") + name));
        if (!f.open(QIODevice::ReadOnly)) return {};
        return f.readAll();
    }

private slots:
    void initTestCase() {
        QVERIFY(qtmux_test::useOwnSettings(QStringLiteral("QTmuxMcpHttpTest")));
        qunsetenv("QTMUX_MCP_BIND");
        qunsetenv("QTMUX_MCP_TOKEN");
    }

    void init() {
        QSettings().clear();
        m_now = 1'800'000'000'000LL;
        m_caller = -1;
        m_fromNetwork = false;
        m_sessions = new SessionModel;
        // Freien Port bestimmen und per Umgebung setzen (setPort schriebe die Einstellung).
        // Zwischen Prüfen und Binden kann ihn ein anderer Prozess nehmen: dann neu würfeln.
        for (int attempt = 0; attempt < 5 && !(m_mcp && m_mcp->listening()); ++attempt) {
            delete m_mcp;
            QTcpServer probe;
            QVERIFY(probe.listen(QHostAddress::LocalHost, 0));
            m_port = probe.serverPort();
            probe.close();
            qputenv("QTMUX_MCP_PORT", QByteArray::number(m_port));
            m_mcp = new McpServer;
            m_mcp->setSessions(m_sessions);
            m_mcp->m_callerResolverForTest = [this](const QTcpSocket *) { return m_caller; };
            m_mcp->m_ownerCheckForTest = [this](const QTcpSocket *, int owner) { return owner == m_caller; };
            m_mcp->m_peerIsNetworkForTest = [this](const QTcpSocket *) { return m_fromNetwork; };
            m_mcp->m_taskStore = TaskStore(TaskStore::Limits{}, [this] { return m_now; });
            m_mcp->start();
        }
        QVERIFY(m_mcp->listening());
        QCOMPARE(m_mcp->port(), int(m_port));
    }

    void cleanup() {
        delete m_mcp;
        m_mcp = nullptr;
        delete m_sessions;
        m_sessions = nullptr;
        m_backends.clear();
        for (QProcess *p : m_idle) { p->kill(); p->waitForFinished(2000); delete p; }
        m_idle.clear();
    }

    // --- alter Weg: unverändert -------------------------------------------------

    void legacyInitializeIsByteIdentical() {
        QByteArray expected = readFile(QStringLiteral("legacy-initialize-61ddc5a.json"));
        QVERIFY(!expected.isEmpty());
        expected.replace("\"1.10.1\"", "\"" QTMUX_VERSION_STRING "\"");
        const HttpReply r = raw(httpPost("/mcp", R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{}})"));
        QCOMPARE(r.status, 200);
        QCOMPARE(r.body, expected);
    }

    // Abnahmekriterium 2: Werkzeugliste des alten Wegs gleich dem Stand 1.10.1, bis auf
    // die ausdrücklich begründeten Zusätze.
    void legacyToolsListOnlyJustifiedChanges() {
        const QJsonArray before = QJsonDocument::fromJson(readFile(QStringLiteral("legacy-tools-list-61ddc5a.json")))
                                      .object().value("result").toObject().value("tools").toArray();
        QVERIFY(before.size() > 30);
        const HttpReply r = legacy(QStringLiteral("tools/list"));
        QCOMPARE(r.status, 200);
        const QJsonArray after = r.json().value("result").toObject().value("tools").toArray();
        // Begründet: message_status (Zustellbeleg, auch für alte Absender) am Ende,
        // send_message mit neuer Beschreibung (Rangfolge). Seit QTMUX-166 dazu:
        // list_sessions nennt agentSessionRef und agentModel, set_agent_session nimmt
        // ein optionales `model` und beschreibt den Zeichenvorrat von `ref`. Seit QTMUX-167
        // (Stufe 2): whoami und list_team nach message_status (Auskunft über Rolle und Team,
        // nur lesend), list_sessions nennt role und node. Sonst nichts.
        QCOMPARE(after.size(), before.size() + 9);   // + Auftragsbuch (QTMUX-169)
        for (int i = 0; i < before.size(); ++i) {
            QJsonObject b = before.at(i).toObject();
            QJsonObject a = after.at(i).toObject();
            QCOMPARE(a.value("name").toString(), b.value("name").toString());
            // Seit QTMUX-166 (Aufrufer-Identität): Wo `sessionId` früher „sonst
            // $QTMUX_SESSION_ID; Fallback Prozess-Heuristik“ hieß, sagt die Beschreibung
            // jetzt, dass die erkannte Session gilt. Nur dieser eine Text darf abweichen.
            {
                QJsonObject as = a.value("inputSchema").toObject(), bs = b.value("inputSchema").toObject();
                QJsonObject ap = as.value("properties").toObject(), bp = bs.value("properties").toObject();
                const QString before = bp.value("sessionId").toObject().value("description").toString();
                if (before.contains(QLatin1String("Fallback Prozess-Heuristik"))) {
                    QJsonObject aSid = ap.value("sessionId").toObject(), bSid = bp.value("sessionId").toObject();
                    QVERIFY2(aSid.value("description").toString().contains(QStringLiteral("wird abgelehnt")),
                             qPrintable(b.value("name").toString()));
                    aSid.remove("description");
                    bSid.remove("description");
                    ap.insert("sessionId", aSid);
                    bp.insert("sessionId", bSid);
                    as.insert("properties", ap);
                    bs.insert("properties", bp);
                    a.insert("inputSchema", as);
                    b.insert("inputSchema", bs);
                }
            }
            if (b.value("name").toString() == QLatin1String("send_message")) {
                QVERIFY(a.value("description").toString() != b.value("description").toString());
                a.remove("description");
                b.remove("description");
            }
            // QTMUX-168: Ein Window im Projekt kommt in keine Gruppe.
            if (const QString n = b.value("name").toString(); n == QLatin1String("set_session_group") || n == QLatin1String("set_window_group")) {
                QVERIFY(a.value("description").toString().contains(QStringLiteral("wird das Hineinlegen abgelehnt")));
                a.remove("description");
                b.remove("description");
            }
            if (b.value("name").toString() == QLatin1String("list_sessions")) {
                QVERIFY(a.value("description").toString().contains(QLatin1String("agentSessionRef, agentModel, agentModelSource")));
                QVERIFY(a.value("description").toString().contains(QLatin1String("role und node")));
                a.remove("description");
                b.remove("description");
            }
            if (b.value("name").toString() == QLatin1String("set_agent_session")) {
                QJsonObject as = a.value("inputSchema").toObject(), bs = b.value("inputSchema").toObject();
                QJsonObject ap = as.value("properties").toObject(), bp = bs.value("properties").toObject();
                QVERIFY(ap.contains("model"));
                QVERIFY(ap.value("ref").toObject() != bp.value("ref").toObject());
                QVERIFY(ap.contains("modelSwitched"));   // QTMUX-214
                ap.remove("model");
                ap.remove("modelSwitched");
                ap.remove("ref");
                bp.remove("ref");
                as.insert("properties", ap);
                bs.insert("properties", bp);
                a.insert("inputSchema", as);
                b.insert("inputSchema", bs);
            }
            // QTMUX-213: „ohne Rolle“ an jedem anlegenden Werkzeug.
            if (const QString n = b.value("name").toString(); QStringList{"create_session", "new_window", "split_pane", "connect_profile"}.contains(n)) {
                QJsonObject as = a.value("inputSchema").toObject();
                QJsonObject ap = as.value("properties").toObject();
                QCOMPARE(ap.take("withoutRole").toObject().value("type").toString(), QStringLiteral("boolean"));
                as.insert("properties", ap);
                a.insert("inputSchema", as);
            }
            QVERIFY2(a == b, qPrintable(b.value("name").toString()));
        }
        QCOMPARE(after.at(before.size()).toObject().value("name").toString(), QStringLiteral("message_status"));
        QCOMPARE(after.at(before.size() + 1).toObject().value("name").toString(), QStringLiteral("whoami"));
        QCOMPARE(after.at(before.size() + 2).toObject().value("name").toString(), QStringLiteral("list_team"));
        // QTMUX-169: die Werkzeuge des Auftragsbuchs, in beiden Fassungen.
        const QStringList taskTools{"task_assign", "task_report", "task_verdict",
                                    "task_request_exception", "task_release", "list_tasks"};
        for (int i = 0; i < taskTools.size(); ++i)
            QCOMPARE(after.at(before.size() + 3 + i).toObject().value("name").toString(), taskTools.at(i));
        for (const QJsonValue &t : after)
            QVERIFY(!t.toObject().value("name").toString().startsWith(QLatin1String("await_")));
    }

    void legacyBatchNotificationUnknownMethod() {
        HttpReply r = raw(httpPost("/mcp", R"([{"jsonrpc":"2.0","method":"notifications/initialized"},{"jsonrpc":"2.0","id":5,"method":"ping"}])"));
        QCOMPARE(r.status, 200);
        QCOMPARE(r.jsonArray().size(), 1);
        QCOMPARE(r.jsonArray().first().toObject().value("id").toInt(), 5);
        r = raw(httpPost("/mcp", R"({"jsonrpc":"2.0","method":"notifications/initialized"})"));
        QCOMPARE(r.status, 202);
        QVERIFY(r.body.isEmpty());
        // Unbekannte Methode auf dem alten Weg: weiterhin HTTP 200 (daran erkennt Claude
        // Code einen alten Server und fällt auf initialize zurück).
        r = raw(httpPost("/mcp", R"({"jsonrpc":"2.0","id":2,"method":"server/discover"})"));
        QCOMPARE(r.status, 200);
        QCOMPARE(r.json().value("error").toObject().value("code").toInt(), -32601);
    }

    void legacyLongPollOverTheWire() {
        const int a = addSession();
        const int b = addSession();
        m_caller = a;
        QVERIFY(legacyTool(QStringLiteral("subscribe_events"), {}).value("ok").toBool());
        // Ein Ereignis während des Wartens beendet den Long-Poll.
        QTimer::singleShot(200, this, [b] {
            AgentEventHub::instance()->postEvent(b, AgentEventHub::Kind::Done, QStringLiteral("fertig"));
        });
        QElapsedTimer t;
        t.start();
        const HttpReply r = legacy(QStringLiteral("tools/call"),
                                   QJsonObject{{"name", "wait_for_events"},
                                               {"arguments", QJsonObject{{"timeoutMs", 5000}}}});
        QVERIFY(t.elapsed() < 4000);
        QCOMPARE(r.status, 200);
        const QJsonArray evs = toolJson(r).value("events").toArray();
        QCOMPARE(evs.size(), 1);
        QCOMPARE(evs.first().toObject().value("sourceSessionId").toInt(), b);
        QVERIFY(!r.json().value("result").toObject().contains("resultType"));
    }

    // --- HTTP-Ebene ---------------------------------------------------------------

    void getOnMcpPathIs405StatusStaysOnRoot() {
        HttpReply r = raw("GET /mcp HTTP/1.1\r\nHost: x\r\nAccept: text/event-stream\r\n\r\n");
        QCOMPARE(r.status, 405);
        QCOMPARE(r.header("allow"), QByteArray("POST"));
        r = raw("GET /mcp HTTP/1.1\r\nHost: x\r\nAccept: */*\r\n\r\n");
        QCOMPARE(r.status, 405);
        r = raw("GET / HTTP/1.1\r\nHost: x\r\nAccept: text/event-stream\r\n\r\n");
        QCOMPARE(r.status, 405);
        r = raw("GET / HTTP/1.1\r\nHost: x\r\n\r\n");
        QCOMPARE(r.status, 200);
        QCOMPARE(r.json().value("server").toString(), QStringLiteral("QTmux MCP"));
        r = raw("DELETE /mcp HTTP/1.1\r\nHost: x\r\n\r\n");
        QCOMPARE(r.status, 405);
    }

    void postOnlyOnMcpPathAndRoot() {
        const QByteArray init = R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{}})";
        QCOMPARE(raw(httpPost("/mcp", init)).status, 200);
        QCOMPARE(raw(httpPost("/mcp/", init)).status, 200);
        QCOMPARE(raw(httpPost("/", init)).status, 200);
        QCOMPARE(raw(httpPost("/mcp?x=1", init)).status, 200);
        QCOMPARE(raw(httpPost("/other", init)).status, 404);
        QCOMPARE(raw(httpPost("/mcpx", init)).status, 404);
    }

    void originIsChecked() {
        const QByteArray init = R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{}})";
        QCOMPARE(raw(httpPost("/mcp", init, {{"Origin", "http://evil.example"}})).status, 403);
        QCOMPARE(raw(httpPost("/mcp", init, {{"Origin", "null"}})).status, 403);
        QCOMPARE(raw(httpPost("/mcp", init, {{"Origin", "http://localhost.evil.example"}})).status, 403);
        QCOMPARE(raw(httpPost("/mcp", init, {{"Origin", "http://localhost:6274"}})).status, 200);
        QCOMPARE(raw(httpPost("/mcp", init, {{"Origin", "http://127.0.0.1"}})).status, 200);
        QCOMPARE(raw("GET / HTTP/1.1\r\nHost: x\r\nOrigin: https://evil.example\r\n\r\n").status, 403);
    }

    void originRuleUnit() {
        QVERIFY(mcphttp::originAllowed({}));
        QVERIFY(mcphttp::originAllowed("http://[::1]:8080"));
        QVERIFY(mcphttp::originAllowed("https://localhost"));
        QVERIFY(!mcphttp::originAllowed("file://"));
        QVERIFY(!mcphttp::originAllowed("http://localhost/pfad"));
        QVERIFY(!mcphttp::originAllowed("http://user@localhost"));
        QVERIFY(!mcphttp::originAllowed("http://127.0.0.1.nip.io"));
        QVERIFY(!mcphttp::originAllowed("http://loc\x01" "alhost"));
    }

    void headerLimits() {
        QByteArray big = "POST /mcp HTTP/1.1\r\nX-Big: " + QByteArray(17 * 1024, 'a') + "\r\n\r\n";
        QCOMPARE(raw(big).status, 431);
        // Kopfteil ohne Ende, der weiter wächst: ebenfalls 431 statt endlos zu puffern.
        QCOMPARE(raw("POST /mcp HTTP/1.1\r\nX: " + QByteArray(20 * 1024, 'b')).status, 431);
        QByteArray many = "POST /mcp HTTP/1.1\r\n";
        for (int i = 0; i < 70; ++i) many += "X-" + QByteArray::number(i) + ": 1\r\n";
        QCOMPARE(raw(many + "\r\n").status, 431);
        QCOMPARE(raw("POST /mcp HTTP/1.1\r\nX: a\x01" "b\r\nContent-Length: 0\r\n\r\n").status, 400);
        QCOMPARE(raw("POST /mcp HTTP/1.1\r\nContent-Length: 2\r\nContent-Length: 2\r\n\r\n{}").status, 400);
        QCOMPARE(raw("POST /mcp HTTP/1.1\r\nContent-Length: -1\r\n\r\n").status, 400);
        QCOMPARE(raw("POST /mcp HTTP/1.1\r\nContent-Length: 99999999\r\n\r\n").status, 413);
        QCOMPARE(raw("POST /mcp HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n").status, 501);
        QCOMPARE(raw("POST mcp HTTP/1.1\r\n\r\n").status, 400);
        QCOMPARE(raw("PO ST /mcp HTTP/1.1\r\n\r\n").status, 400);
    }

    // --- Revision 2026-07-28 --------------------------------------------------------

    void modernDiscover() {
        const HttpReply r = modern(QStringLiteral("server/discover"));
        QCOMPARE(r.status, 200);
        const QJsonObject res = r.json().value("result").toObject();
        QCOMPARE(res.value("supportedVersions").toArray(), QJsonArray{QStringLiteral("2026-07-28")});
        QVERIFY(res.value("capabilities").toObject().value("extensions").toObject()
                    .contains(QLatin1String(mcphttp::kTasksExtension)));
        QVERIFY(res.value("capabilities").toObject().contains("tools"));
        QCOMPARE(res.value("resultType").toString(), QStringLiteral("complete"));
        QVERIFY(res.value("ttlMs").toDouble() >= 0);
        QCOMPARE(res.value("cacheScope").toString(), QStringLiteral("public"));
        QCOMPARE(res.value("_meta").toObject().value(QLatin1String(mcphttp::kMetaServerInfo)).toObject()
                     .value("name").toString(), QStringLiteral("QTmux"));
    }

    void modernToolsListHasTaskTools() {
        const HttpReply r = modern(QStringLiteral("tools/list"));
        QCOMPARE(r.status, 200);
        const QJsonObject res = r.json().value("result").toObject();
        QStringList names;
        for (const QJsonValue &t : res.value("tools").toArray()) names << t.toObject().value("name").toString();
        QVERIFY(names.contains("await_events"));
        QVERIFY(names.contains("await_message"));
        QVERIFY(names.contains("message_status"));
        QCOMPARE(res.value("resultType").toString(), QStringLiteral("complete"));
        QCOMPARE(res.value("cacheScope").toString(), QStringLiteral("public"));
        QVERIFY(res.contains("ttlMs"));
        QCOMPARE(modern(QStringLiteral("tools/list"), QJsonObject{{"cursor", "x"}}).json()
                     .value("error").toObject().value("code").toInt(), -32602);
    }

    void modernPlainToolCall() {
        const HttpReply r = modernCall(QStringLiteral("get_server_info"));
        QCOMPARE(r.status, 200);
        const QJsonObject res = r.json().value("result").toObject();
        QCOMPARE(res.value("resultType").toString(), QStringLiteral("complete"));
        QVERIFY(!res.value("isError").toBool());
        QVERIFY(res.value("_meta").toObject().contains(QLatin1String(mcphttp::kMetaServerInfo)));
        QCOMPARE(toolJson(r).value("server").toString(), QStringLiteral("QTmux MCP"));
    }

    void modernErrors_data() {
        QTest::addColumn<QByteArray>("hdrName");
        QTest::addColumn<QByteArray>("hdrValue");
        QTest::addColumn<int>("status");
        QTest::addColumn<int>("code");
        QTest::newRow("version header missing") << QByteArray("MCP-Protocol-Version") << QByteArray() << 400 << -32020;
        QTest::newRow("version header differs") << QByteArray("MCP-Protocol-Version") << QByteArray("2026-08-01") << 400 << -32020;
        QTest::newRow("method header missing") << QByteArray("Mcp-Method") << QByteArray() << 400 << -32020;
        QTest::newRow("method header differs") << QByteArray("Mcp-Method") << QByteArray("tools/list") << 400 << -32020;
        QTest::newRow("name header missing") << QByteArray("Mcp-Name") << QByteArray() << 400 << -32020;
        QTest::newRow("name header differs") << QByteArray("Mcp-Name") << QByteArray("send_text") << 400 << -32020;
        QTest::newRow("name header bad base64") << QByteArray("Mcp-Name") << QByteArray("=?base64?***?=") << 400 << -32020;
        QTest::newRow("name header base64 ok") << QByteArray("Mcp-Name") << QByteArray("=?base64?Z2V0X3NlcnZlcl9pbmZv?=") << 200 << 0;
    }
    void modernErrors() {
        QFETCH(QByteArray, hdrName);
        QFETCH(QByteArray, hdrValue);
        QFETCH(int, status);
        QFETCH(int, code);
        const HttpReply r = modern(QStringLiteral("tools/call"),
                                   QJsonObject{{"name", "get_server_info"}, {"arguments", QJsonObject{}}}, true,
                                   {{hdrName, hdrValue}});
        QCOMPARE(r.status, status);
        QCOMPARE(r.json().value("error").toObject().value("code").toInt(), code);
        if (code) QCOMPARE(r.json().value("id").toInt(), 7);
    }

    void modernUnsupportedVersion() {
        QJsonObject params{{"_meta", meta(true, QStringLiteral("2027-01-01"))}};
        const QJsonObject o{{"jsonrpc", "2.0"}, {"id", 3}, {"method", "server/discover"}, {"params", params}};
        const HttpReply r = raw(httpPost("/mcp", QJsonDocument(o).toJson(QJsonDocument::Compact),
                                         {{"MCP-Protocol-Version", "2027-01-01"}, {"Mcp-Method", "server/discover"}}));
        QCOMPARE(r.status, 400);
        const QJsonObject err = r.json().value("error").toObject();
        QCOMPARE(err.value("code").toInt(), -32022);
        QCOMPARE(err.value("data").toObject().value("supported").toArray(), QJsonArray{QStringLiteral("2026-07-28")});
        QCOMPARE(err.value("data").toObject().value("requested").toString(), QStringLiteral("2027-01-01"));
    }

    void modernBatchUnknownMethodNotification() {
        const QByteArray batch = "[" + QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", 1}, {"method", "tools/list"},
                                                                 {"params", QJsonObject{{"_meta", meta()}}}})
                                           .toJson(QJsonDocument::Compact) + "]";
        HttpReply r = raw(httpPost("/mcp", batch, {{"MCP-Protocol-Version", "2026-07-28"}, {"Mcp-Method", "tools/list"}}));
        QCOMPARE(r.status, 400);
        QCOMPARE(r.json().value("error").toObject().value("code").toInt(), -32600);
        // Die eigene Meldung, nicht nur der Code: Fehlte die Stapel-Prüfung, finge die
        // allgemeine „kein Objekt“-Prüfung den Fall mit demselben Code ab (Mutationsprobe).
        QVERIFY(r.json().value("error").toObject().value("message").toString().contains(QStringLiteral("Stapel")));
        r = modern(QStringLiteral("ping"));
        QCOMPARE(r.status, 404);
        QCOMPARE(r.json().value("error").toObject().value("code").toInt(), -32601);
        r = modern(QStringLiteral("subscriptions/listen"));
        QCOMPARE(r.status, 404);
        r = modern(QStringLiteral("notifications/whatever"), {}, true, {}, QJsonValue::Undefined);
        QCOMPARE(r.status, 202);
    }

    // --- Tasks -------------------------------------------------------------------

    void taskToolsNeedTheExtension() {
        const int a = addSession();
        m_caller = a;
        HttpReply r = modernCall(QStringLiteral("await_message"), {}, /*tasks*/ false);
        QCOMPARE(r.status, 400);
        QJsonObject err = r.json().value("error").toObject();
        QCOMPARE(err.value("code").toInt(), -32021);
        QVERIFY(err.value("data").toObject().value("requiredCapabilities").toObject().value("extensions")
                    .toObject().contains(QLatin1String(mcphttp::kTasksExtension)));
        r = modern(QStringLiteral("tasks/get"), QJsonObject{{"taskId", "qt-00"}}, false);
        QCOMPARE(r.status, 400);
        QCOMPARE(r.json().value("error").toObject().value("code").toInt(), -32021);
        // Der alte Weg kennt sie nicht und sagt das als Werkzeugfehler.
        r = legacy(QStringLiteral("tools/call"), QJsonObject{{"name", "await_message"}, {"arguments", QJsonObject{}}});
        QVERIFY(r.json().value("result").toObject().value("isError").toBool());
    }

    void inboxTaskDeliversMessageWithSender() {
        const int a = addSession();
        const int b = addSession();
        m_caller = a;
        HttpReply r = modernCall(QStringLiteral("await_message"));
        QCOMPARE(r.status, 200);
        QJsonObject task = r.json().value("result").toObject();
        QCOMPARE(task.value("resultType").toString(), QStringLiteral("task"));
        QCOMPARE(task.value("status").toString(), QStringLiteral("working"));
        QVERIFY(task.value("ttlMs").isNull());
        QCOMPARE(task.value("pollIntervalMs").toInt(), 2000);
        QVERIFY(!task.value("statusMessage").toString().isEmpty());
        const QString tid = task.value("taskId").toString();
        QVERIFY(TaskStore::isWellFormedId(tid));

        r = taskGet(tid);
        QCOMPARE(r.json().value("result").toObject().value("status").toString(), QStringLiteral("working"));
        QCOMPARE(r.json().value("result").toObject().value("resultType").toString(), QStringLiteral("complete"));

        m_caller = b;
        const QJsonObject sent = legacyTool(QStringLiteral("send_message"), {{"id", a}, {"text", "Hallo A"}});
        QCOMPARE(sent.value("via").toString(), QStringLiteral("task"));
        QCOMPARE(sent.value("status").toString(), QStringLiteral("completed"));
        const QString mid = sent.value("messageId").toString();
        QVERIFY(!mid.isEmpty());
        QVERIFY(m_backends.value(a)->captured.isEmpty());   // nicht über die Eingabezeile
        QCOMPARE(legacyTool(QStringLiteral("message_status"), {{"messageId", mid}}).value("state").toString(),
                 QStringLiteral("completed"));

        m_caller = a;
        r = taskGet(tid);
        const QJsonObject done = r.json().value("result").toObject();
        QCOMPARE(done.value("status").toString(), QStringLiteral("completed"));
        const QString text = done.value("result").toObject().value("content").toArray().first().toObject()
                                 .value("text").toString();
        QVERIFY(text.contains(QStringLiteral("Hallo A")));
        QVERIFY(text.contains(QStringLiteral("QTmux-Session #%1").arg(b)));
        QVERIFY(text.contains(QStringLiteral("send_message, id %1").arg(b)));
        QVERIFY(!done.value("ttlMs").isNull());

        m_caller = b;
        QCOMPARE(legacyTool(QStringLiteral("message_status"), {{"messageId", mid}}).value("state").toString(),
                 QStringLiteral("fetched"));
        // Nur der Absender bekommt Auskunft.
        m_caller = a;
        QCOMPARE(legacyTool(QStringLiteral("message_status"), {{"messageId", mid}}).value("state").toString(),
                 QStringLiteral("unknown"));
    }

    void foreignOrUnknownTaskIsNotFound() {
        const int a = addSession();
        const int b = addSession();
        m_caller = a;
        const QString tid = modernCall(QStringLiteral("await_message")).json().value("result").toObject()
                                .value("taskId").toString();
        m_caller = b;
        for (const QString &m : {QStringLiteral("tasks/get"), QStringLiteral("tasks/cancel"), QStringLiteral("tasks/update")}) {
            const HttpReply r = taskGet(tid, m);
            QCOMPARE(r.json().value("error").toObject().value("code").toInt(), -32602);
        }
        m_caller = a;
        QCOMPARE(taskGet(tid).json().value("result").toObject().value("status").toString(), QStringLiteral("working"));
        for (const QString &bad : {QStringLiteral("qt-0000"), QStringLiteral("../x"),
                                   QString(5000, QLatin1Char('a'))})
            QCOMPARE(taskGet(bad).json().value("error").toObject().value("code").toInt(), -32602);
        // Leere Kennung: Die Pflicht-Kopfzeile Mcp-Name fehlt dann schon (-32020).
        QCOMPARE(taskGet(QString()).json().value("error").toObject().value("code").toInt(), -32020);
    }

    void restartForgetsTasks() {
        const int a = addSession();
        m_caller = a;
        const QString tid = modernCall(QStringLiteral("await_message")).json().value("result").toObject()
                                .value("taskId").toString();
        QVERIFY(!tid.isEmpty());
        // „Neustart“: ein frischer Server ohne Speicher.
        m_mcp->stop();
        delete m_mcp;
        m_mcp = new McpServer;
        m_mcp->setSessions(m_sessions);
        m_mcp->m_callerResolverForTest = [this](const QTcpSocket *) { return m_caller; };
        m_mcp->m_ownerCheckForTest = [this](const QTcpSocket *, int owner) { return owner == m_caller; };
        QVERIFY(m_mcp->start());
        const HttpReply r = taskGet(tid);
        QCOMPARE(r.status, 200);
        QCOMPARE(r.json().value("error").toObject().value("code").toInt(), -32602);
    }

    void cancelAndUpdate() {
        const int a = addSession();
        m_caller = a;
        const QString tid = modernCall(QStringLiteral("await_message")).json().value("result").toObject()
                                .value("taskId").toString();
        HttpReply r = modern(QStringLiteral("tasks/update"), QJsonObject{{"taskId", tid}, {"inputResponses", QJsonObject{{"k", 1}}}});
        QCOMPARE(r.json().value("result").toObject().value("resultType").toString(), QStringLiteral("complete"));
        QCOMPARE(taskGet(tid).json().value("result").toObject().value("status").toString(), QStringLiteral("working"));
        r = taskGet(tid, QStringLiteral("tasks/cancel"));
        QCOMPARE(r.status, 200);
        QCOMPARE(r.json().value("result").toObject().value("resultType").toString(), QStringLiteral("complete"));
        QCOMPARE(taskGet(tid).json().value("result").toObject().value("status").toString(), QStringLiteral("cancelled"));
        // Abbrechen eines beendeten Tasks: Quittung, Zustand bleibt.
        QCOMPARE(taskGet(tid, QStringLiteral("tasks/cancel")).status, 200);
    }

    void bufferKeepsOrderWhileInboxIsRearmed() {
        const int a = addSession();
        const int b = addSession();
        m_caller = a;
        const QString t1 = modernCall(QStringLiteral("await_message")).json().value("result").toObject()
                               .value("taskId").toString();
        m_caller = b;
        QCOMPARE(legacyTool(QStringLiteral("send_message"), {{"id", a}, {"text", "eins"}}).value("via").toString(),
                 QStringLiteral("task"));
        m_caller = a;
        taskGet(t1);   // abgeholt; das Modell stellt den Posteingang erst gleich neu
        m_now += 5000;
        m_caller = b;
        QJsonObject s2 = legacyTool(QStringLiteral("send_message"), {{"id", a}, {"text", "zwei"}});
        QJsonObject s3 = legacyTool(QStringLiteral("send_message"), {{"id", a}, {"text", "drei"}});
        QCOMPARE(s2.value("via").toString(), QStringLiteral("task-buffer"));
        QCOMPARE(s3.value("via").toString(), QStringLiteral("task-buffer"));
        QCOMPARE(legacyTool(QStringLiteral("message_status"), {{"messageId", s2.value("messageId")}}).value("state").toString(),
                 QStringLiteral("buffered"));
        m_caller = a;
        const QString t2 = modernCall(QStringLiteral("await_message")).json().value("result").toObject()
                               .value("taskId").toString();
        const QJsonArray content = taskGet(t2).json().value("result").toObject().value("result").toObject()
                                       .value("content").toArray();
        QCOMPARE(content.size(), 2);
        QVERIFY(content.at(0).toObject().value("text").toString().contains("zwei"));
        QVERIFY(content.at(1).toObject().value("text").toString().contains("drei"));
        QVERIFY(m_backends.value(a)->captured.isEmpty());
    }

    void bufferFallsBackInOrderAfterGrace() {
        const int a = addSession();
        const int b = addSession();
        m_caller = a;
        const QString t1 = modernCall(QStringLiteral("await_message")).json().value("result").toObject()
                               .value("taskId").toString();
        m_caller = b;
        legacyTool(QStringLiteral("send_message"), {{"id", a}, {"text", "eins"}});
        m_caller = a;
        taskGet(t1);
        m_caller = b;
        const QString m2 = legacyTool(QStringLiteral("send_message"), {{"id", a}, {"text", "zwei"}}).value("messageId").toString();
        legacyTool(QStringLiteral("send_message"), {{"id", a}, {"text", "drei"}});
        m_now += 61 * 1000;
        m_mcp->onTaskTimer();
        const QByteArray got = m_backends.value(a)->captured;
        QVERIFY2(got.contains("zwei") && got.contains("drei"), got.constData());
        QVERIFY(got.indexOf("zwei") < got.indexOf("drei"));
        const QJsonObject st = legacyTool(QStringLiteral("message_status"), {{"messageId", m2}});
        QCOMPARE(st.value("state").toString(), QStringLiteral("fell-back"));
        QCOMPARE(st.value("via").toString(), QStringLiteral("queue"));
    }

    void withoutInboxTheOldPathIsTaken() {
        const int a = addSession();
        const int b = addSession();
        m_caller = b;
        const QJsonObject s = legacyTool(QStringLiteral("send_message"), {{"id", a}, {"text", "alt"}});
        QCOMPARE(s.value("via").toString(), QStringLiteral("queue"));
        QVERIFY(!s.value("messageId").toString().isEmpty());
        QVERIFY(m_backends.value(a)->captured.contains("alt"));
        QCOMPARE(legacyTool(QStringLiteral("message_status"), {{"messageId", s.value("messageId")}}).value("state").toString(),
                 QStringLiteral("direct"));
    }

    void staleInboxIsNotUsed() {
        const int a = addSession();
        const int b = addSession();
        m_caller = a;
        modernCall(QStringLiteral("await_message"));
        // Client fragt nicht mehr (z. B. nach /exit): nach 30 s kein lebender Task mehr,
        // nach 60 s auch kein Puffer mehr — dann der alte Weg.
        m_now += 61 * 1000;
        m_caller = b;
        const QJsonObject s = legacyTool(QStringLiteral("send_message"), {{"id", a}, {"text", "spät"}});
        QCOMPARE(s.value("via").toString(), QStringLiteral("queue"));
    }

    void inboxNeedsAnOwnSession() {
        const int a = addSession();
        m_caller = -1;   // lokaler Prozess außerhalb jeder Session
        HttpReply r = modernCall(QStringLiteral("await_message"), {{"sessionId", a}});
        QCOMPARE(r.status, 200);
        QVERIFY(r.json().value("result").toObject().value("isError").toBool());
        QVERIFY(r.json().value("result").toObject().value("resultType").toString() != QLatin1String("task"));
    }

    void awaitEventsLifecycle() {
        const int a = addSession();
        const int b = addSession();
        m_caller = a;
        HttpReply r = modernCall(QStringLiteral("await_events"));
        QVERIFY(r.json().value("result").toObject().value("isError").toBool());   // ohne Abo
        QVERIFY(toolText(r).contains(QStringLiteral("subscribe_events")));
        QVERIFY(legacyTool(QStringLiteral("subscribe_events"), {}).value("ok").toBool());
        r = modernCall(QStringLiteral("await_events"));
        const QJsonObject task = r.json().value("result").toObject();
        QCOMPARE(task.value("resultType").toString(), QStringLiteral("task"));
        const QString tid = task.value("taskId").toString();
        QCOMPARE(taskGet(tid).json().value("result").toObject().value("status").toString(), QStringLiteral("working"));
        AgentEventHub::instance()->postEvent(b, AgentEventHub::Kind::Question, QStringLiteral("Frage"));
        const QJsonObject done = taskGet(tid).json().value("result").toObject();
        QCOMPARE(done.value("status").toString(), QStringLiteral("completed"));
        const QJsonObject res = QJsonDocument::fromJson(done.value("result").toObject().value("content").toArray()
                                                            .first().toObject().value("text").toString().toUtf8()).object();
        QCOMPARE(res.value("events").toArray().size(), 1);
        QCOMPARE(res.value("events").toArray().first().toObject().value("kind").toString(), QStringLiteral("question"));
        QVERIFY(res.value("nextSeq").toDouble() > 0);
        AgentEventHub::instance()->unsubscribe(a);
    }

    // --- Zustellung: Ränder ----------------------------------------------------------

    // Ein Posteingang, den nach dem Abschluss niemand abholt (Client weg), gibt
    // seine Nachricht nach 3 Takten an den Rückfall; holt der Client später doch ab, steht
    // dort nur der Hinweis, kein zweites Exemplar.
    void unfetchedInboxFallsBack() {
        const int a = addSession();
        const int b = addSession();
        m_caller = a;
        const QString tid = modernCall(QStringLiteral("await_message")).json().value("result").toObject()
                                .value("taskId").toString();
        m_caller = b;
        const QString mid = legacyTool(QStringLiteral("send_message"), {{"id", a}, {"text", "verwaist"}})
                                .value("messageId").toString();
        m_now += 6001;
        m_mcp->onTaskTimer();
        QVERIFY(m_backends.value(a)->captured.contains("verwaist"));
        const QJsonObject st = legacyTool(QStringLiteral("message_status"), {{"messageId", mid}});
        QCOMPARE(st.value("state").toString(), QStringLiteral("fell-back"));
        m_caller = a;
        const QString text = taskGet(tid).json().value("result").toObject().value("result").toObject()
                                 .value("content").toArray().first().toObject().value("text").toString();
        QVERIFY(!text.contains(QStringLiteral("verwaist")));
        QVERIFY(text.contains(QStringLiteral("queue")));
    }

    // tasks/cancel ist kein Zustellbeleg.
    void cancelIsNoReceiptOverTheWire() {
        const int a = addSession();
        const int b = addSession();
        m_caller = a;
        const QString tid = modernCall(QStringLiteral("await_message")).json().value("result").toObject()
                                .value("taskId").toString();
        m_caller = b;
        const QString mid = legacyTool(QStringLiteral("send_message"), {{"id", a}, {"text", "x"}})
                                .value("messageId").toString();
        m_caller = a;
        taskGet(tid, QStringLiteral("tasks/cancel"));
        m_caller = b;
        QCOMPARE(legacyTool(QStringLiteral("message_status"), {{"messageId", mid}}).value("state").toString(),
                 QStringLiteral("completed"));
    }

    // Eine Verbindung trägt genau eine Anfrage (der Server antwortet mit
    // Connection: close). Weitere Bytes auf derselben Verbindung werden nicht bearbeitet.
    void oneRequestPerConnection() {
        const int a = addSession();
        m_caller = a;
        legacyTool(QStringLiteral("subscribe_events"), {});
        // Lange Wartezeit: Nur das Ereignis darf den Poll beenden, nicht sein Zeitablauf.
        const QByteArray one = httpPost("/mcp", R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"wait_for_events","arguments":{"timeoutMs":30000}}})");
        const QByteArray two = httpPost("/mcp", R"({"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"wait_for_events","arguments":{"timeoutMs":30000}}})");
        QTcpSocket sock;
        sock.connectToHost(QHostAddress::LocalHost, m_port);
        QVERIFY(sock.waitForConnected(2000));
        sock.write(one);
        sock.flush();
        // Die zweite Anfrage erst, wenn die erste nachweislich wartet: getrennte Lesevorgänge.
        QTRY_COMPARE_WITH_TIMEOUT(m_mcp->m_pendingPolls.size(), 1, 3000);
        sock.write(two);
        sock.flush();
        QTest::qWait(300);
        QCOMPARE(m_mcp->m_pendingPolls.size(), 1);
        QElapsedTimer t;
        t.start();
        AgentEventHub::instance()->postEvent(addSession(), AgentEventHub::Kind::Done, QStringLiteral("x"));
        QTRY_VERIFY_WITH_TIMEOUT(sock.state() != QAbstractSocket::ConnectedState, 3000);
        QVERIFY(t.elapsed() < 3000);
        QCOMPARE(m_mcp->m_pendingPolls.size(), 0);
        QByteArray got = sock.readAll();
        QCOMPARE(got.count("HTTP/1.1 "), 1);   // genau eine Antwort auf dieser Verbindung
        AgentEventHub::instance()->unsubscribe(a);
    }

    // Ist der Puffer voll, überholt die neue Nachricht die gepufferten nicht.
    void fullBufferKeepsOrder() {
        const int a = addSession();
        const int b = addSession();
        m_caller = a;
        const QString tid = modernCall(QStringLiteral("await_message")).json().value("result").toObject()
                                .value("taskId").toString();
        m_caller = b;
        legacyTool(QStringLiteral("send_message"), {{"id", a}, {"text", "m00"}});
        m_caller = a;
        taskGet(tid);
        m_caller = b;
        for (int i = 1; i <= 32; ++i)
            QCOMPARE(legacyTool(QStringLiteral("send_message"), {{"id", a}, {"text", QStringLiteral("m%1").arg(i, 2, 10, QLatin1Char('0'))}})
                         .value("via").toString(), QStringLiteral("task-buffer"));
        const QJsonObject over = legacyTool(QStringLiteral("send_message"), {{"id", a}, {"text", "m33"}});
        QCOMPARE(over.value("via").toString(), QStringLiteral("queue"));
        const QByteArray got = m_backends.value(a)->captured;
        QVERIFY(got.contains("m01") && got.contains("m32") && got.contains("m33"));
        QVERIFY(got.indexOf("m01") < got.indexOf("m32"));
        QVERIFY(got.indexOf("m32") < got.indexOf("m33"));
    }

    // Ein Client aus dem Netz darf mit sessionId keinen gebundenen, lebenden
    // Posteingang der echten Session verdrängen.
    void networkCannotReplaceABoundInbox() {
        const int a = addSession();
        m_caller = a;
        const QString tid = modernCall(QStringLiteral("await_message")).json().value("result").toObject()
                                .value("taskId").toString();
        m_caller = -1;
        m_fromNetwork = true;
        HttpReply r = modernCall(QStringLiteral("await_message"), {{"sessionId", a}});
        QVERIFY(r.json().value("result").toObject().value("isError").toBool());
        m_caller = a;
        m_fromNetwork = false;
        QCOMPARE(taskGet(tid).json().value("result").toObject().value("status").toString(), QStringLiteral("working"));
        // Ohne eigenen Posteingang der Session ist es erlaubt (Netz-Client mit Token).
        const int c = addSession();
        m_caller = -1;
        m_fromNetwork = true;
        r = modernCall(QStringLiteral("await_message"), {{"sessionId", c}});
        QCOMPARE(r.json().value("result").toObject().value("resultType").toString(), QStringLiteral("task"));
    }

    // Spezifikation: unbekanntes Werkzeug ist in 2026-07-28 ein Protokollfehler.
    void modernUnknownToolIsInvalidParams() {
        const HttpReply r = modernCall(QStringLiteral("gibtsnicht"));
        QCOMPARE(r.json().value("error").toObject().value("code").toInt(), -32602);
        // Alter Weg unverändert: Werkzeugfehler im Ergebnis.
        QVERIFY(legacy(QStringLiteral("tools/call"), QJsonObject{{"name", "gibtsnicht"}, {"arguments", QJsonObject{}}})
                    .json().value("result").toObject().value("isError").toBool());
    }

    // Spezifikation: Für Benachrichtigungen sind keine Pflicht-Kopfzeilen definiert.
    void modernNotificationWithoutHeaders() {
        QJsonObject params{{"_meta", meta()}};
        const QJsonObject o{{"jsonrpc", "2.0"}, {"method", "notifications/cancelled"}, {"params", params}};
        const HttpReply r = raw(httpPost("/mcp", QJsonDocument(o).toJson(QJsonDocument::Compact)));
        QCOMPARE(r.status, 202);
    }

    // Alter Weg: Ziel in absoluter Form (RFC 9112) und Entwurfsfassungen in der Kopfzeile.
    void legacyAbsoluteFormAndDraftVersion() {
        const QByteArray init = R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{}})";
        QByteArray req = httpPost("/mcp", init);
        req.replace("POST /mcp ", "POST http://127.0.0.1/mcp ");
        QCOMPARE(raw(req).status, 200);
        const HttpReply r = raw(httpPost("/mcp", R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})",
                                         {{"MCP-Protocol-Version", "2025-12-01"}}));
        QCOMPARE(r.status, 200);
        QVERIFY(r.json().value("result").toObject().contains("tools"));
    }

    // --- Zustellung und Protokoll: weitere Ränder ------------------------------------

    // Läuft beim Empfänger kein Programm mehr (nur die Shell), sagt send_message das
    // sofort, statt die Nachricht als „gepuffert“ anzunehmen und später still scheitern zu
    // lassen (Verhalten wie 1.10.1).
    void bareShellIsNotBuffered() {
#if !defined(Q_OS_MACOS) && !defined(Q_OS_LINUX)
        QSKIP("braucht /bin/sleep und eine lesbare Prozessliste");
#endif
        const int a = addBareShellSession();
        const int b = addSession();
        QVERIFY(a > 0);
        m_caller = a;
        const QString t1 = modernCall(QStringLiteral("await_message")).json().value("result").toObject()
                               .value("taskId").toString();
        m_caller = b;
        legacyTool(QStringLiteral("send_message"), {{"id", a}, {"text", "eins"}});
        m_caller = a;
        taskGet(t1);   // abgeholt; danach beendet sich der Agent
        m_caller = b;
        const HttpReply r = legacy(QStringLiteral("tools/call"),
                                   QJsonObject{{"name", "send_message"}, {"arguments", QJsonObject{{"id", a}, {"text", "zwei"}}}});
        QVERIFY2(r.json().value("result").toObject().value("isError").toBool(), toolText(r).toUtf8().constData());
        QVERIFY(toolText(r).contains(QStringLiteral("nur die Shell")));
    }

    // Eingereiht wird nur, wenn unter der Shell ein Programm belegt ist. Lässt es sich nicht feststellen,
    // lehnt send_message ab, ohne zu behaupten, dort laufe nur die Shell.
    void unclearProgramIsNotTypedInto() {
        using qtmux::procinfo::Below;
        const auto normal = qScopeGuard([] { McpServer::s_below = &qtmux::procinfo::below; });
        const int a = addSession(), b = addSession();
        m_backends.value(a)->pid = QCoreApplication::applicationPid();
        m_caller = b;
        const auto send = [&] {
            return legacy(QStringLiteral("tools/call"),
                          QJsonObject{{"name", "send_message"}, {"arguments", QJsonObject{{"id", a}, {"text", "rm -r alles"}}}});
        };
        const auto refused = [](const HttpReply &r) { return r.json().value("result").toObject().value("isError").toBool(); };
        McpServer::s_below = [](qint64) { return Below::Unclear; };
        HttpReply r = send();
        QVERIFY2(refused(r), toolText(r).toUtf8().constData());
        QVERIFY(toolText(r).contains(QStringLiteral("ließ sich nicht feststellen")));
        QVERIFY(!toolText(r).contains(QStringLiteral("läuft gerade kein Programm")));
        QCOMPARE(m_sessions->sessionById(a)->queuedCount(), 0);
        QVERIFY(!m_backends.value(a)->captured.contains("alles"));
        McpServer::s_below = [](qint64) { return Below::Nothing; };
        r = send();
        QVERIFY(refused(r) && toolText(r).contains(QStringLiteral("läuft gerade kein Programm")));
        McpServer::s_below = [](qint64) { return Below::Proven; };
        r = send();
        QVERIFY2(!refused(r), toolText(r).toUtf8().constData());
    }

    // Ein beendeter, nicht abgeholter Posteingang, dessen Rückfall an der nackten Shell
    // scheitert, behält seine Nachricht: Ein späteres --resume holt sie noch ab.
    void unfetchedInboxKeepsMessageWhenFallbackIsImpossible() {
#if !defined(Q_OS_MACOS) && !defined(Q_OS_LINUX)
        QSKIP("braucht /bin/sleep und eine lesbare Prozessliste");
#endif
        const int a = addBareShellSession();
        const int b = addSession();
        m_caller = a;
        const QString tid = modernCall(QStringLiteral("await_message")).json().value("result").toObject()
                                .value("taskId").toString();
        m_caller = b;
        const QString mid = legacyTool(QStringLiteral("send_message"), {{"id", a}, {"text", "bleibt"}})
                                .value("messageId").toString();
        m_now += 6001;
        m_mcp->onTaskTimer();
        m_mcp->onTaskTimer();
        const QJsonObject st = legacyTool(QStringLiteral("message_status"), {{"messageId", mid}});
        QCOMPARE(st.value("state").toString(), QStringLiteral("completed"));
        QVERIFY(!st.value("detail").toString().isEmpty());
        m_caller = a;
        const QString text = taskGet(tid).json().value("result").toObject().value("result").toObject()
                                 .value("content").toArray().first().toObject().value("text").toString();
        QVERIFY(text.contains(QStringLiteral("bleibt")));
        m_caller = b;
        QCOMPARE(legacyTool(QStringLiteral("message_status"), {{"messageId", mid}}).value("state").toString(),
                 QStringLiteral("fetched"));
    }

    // Ein vom Client abgebrochener Posteingang hält keine Nachrichten zurück.
    void cancelledInboxDoesNotBuffer() {
        const int a = addSession();
        const int b = addSession();
        m_caller = a;
        const QString tid = modernCall(QStringLiteral("await_message")).json().value("result").toObject()
                                .value("taskId").toString();
        taskGet(tid, QStringLiteral("tasks/cancel"));
        m_caller = b;
        QCOMPARE(legacyTool(QStringLiteral("send_message"), {{"id", a}, {"text", "direkt"}}).value("via").toString(),
                 QStringLiteral("queue"));
    }

    // Auch eine für den Task zu große Nachricht überholt die gepufferten nicht.
    void oversizedMessageKeepsOrder() {
        const int a = addSession();
        const int b = addSession();
        m_caller = a;
        const QString t1 = modernCall(QStringLiteral("await_message")).json().value("result").toObject()
                               .value("taskId").toString();
        m_caller = b;
        legacyTool(QStringLiteral("send_message"), {{"id", a}, {"text", "m0"}});
        m_caller = a;
        taskGet(t1);
        m_caller = b;
        legacyTool(QStringLiteral("send_message"), {{"id", a}, {"text", "m1"}});
        legacyTool(QStringLiteral("send_message"), {{"id", a}, {"text", "m2"}});
        const QString big = QStringLiteral("GROSS") + QString(210000, QLatin1Char('x'));
        const QJsonObject r = legacyTool(QStringLiteral("send_message"), {{"id", a}, {"text", big}});
        QCOMPARE(r.value("via").toString(), QStringLiteral("queue"));
        const QByteArray got = m_backends.value(a)->captured;
        QVERIFY(got.contains("m1") && got.contains("m2") && got.contains("GROSS"));
        QVERIFY(got.indexOf("m1") < got.indexOf("m2"));
        QVERIFY(got.indexOf("m2") < got.indexOf("GROSS"));
    }

    // Ein Stapel (alter Weg) bestimmt seinen Aufrufer selbst, statt den der vorigen Anfrage
    // zu erben — sonst trüge send_message einen fremden Absender, und message_status gäbe
    // fremden Sitzungen Auskunft.
    void batchResolvesItsOwnCaller() {
        const int a = addSession();
        const int b = addSession();
        m_caller = b;
        const QString mid = legacyTool(QStringLiteral("send_message"), {{"id", a}, {"text", "von b"}})
                                .value("messageId").toString();
        m_caller = -1;
        const QJsonArray batch{
            QJsonObject{{"jsonrpc", "2.0"}, {"id", 1}, {"method", "tools/call"},
                        {"params", QJsonObject{{"name", "message_status"}, {"arguments", QJsonObject{{"messageId", mid}}}}}},
            QJsonObject{{"jsonrpc", "2.0"}, {"id", 2}, {"method", "tools/call"},
                        {"params", QJsonObject{{"name", "send_message"}, {"arguments", QJsonObject{{"id", a}, {"text", "aus dem Stapel"}}}}}}};
        const HttpReply r = raw(httpPost("/mcp", QJsonDocument(batch).toJson(QJsonDocument::Compact)));
        const QJsonArray out = r.jsonArray();
        QCOMPARE(out.size(), 2);
        auto text = [](const QJsonValue &v) {
            return QJsonDocument::fromJson(v.toObject().value("result").toObject().value("content").toArray()
                                               .first().toObject().value("text").toString().toUtf8()).object();
        };
        QCOMPARE(text(out.at(0)).value("state").toString(), QStringLiteral("unknown"));
        QCOMPARE(text(out.at(1)).value("from").toString(), QStringLiteral("unbekannt"));
    }

    // Eine Kopfzeile MCP-Protocol-Version, die kein Datum ist, bleibt auf dem alten Weg.
    void nonDateVersionHeaderStaysLegacy() {
        for (const QByteArray &v : {QByteArray("draft"), QByteArray("next"), QByteArray("2026-7-28"), QByteArray("9999")}) {
            const HttpReply r = raw(httpPost("/mcp", R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})",
                                             {{"MCP-Protocol-Version", v}}));
            QCOMPARE(r.status, 200);
            QVERIFY2(r.json().value("result").toObject().contains("tools"), v.constData());
        }
    }

    // Springt die Uhr vor (Ruhezustand), gehen ältere Nachrichten zuerst hinaus: der nicht
    // abgeholte Posteingang vor dem Puffer.
    void olderUnfetchedGoesBeforeBuffer() {
        const int a = addSession();
        const int b = addSession();
        m_caller = a;
        modernCall(QStringLiteral("await_message"));
        m_caller = b;
        legacyTool(QStringLiteral("send_message"), {{"id", a}, {"text", "aelter"}});
        QCOMPARE(legacyTool(QStringLiteral("send_message"), {{"id", a}, {"text", "juenger"}}).value("via").toString(),
                 QStringLiteral("task-buffer"));
        m_now += 61 * 1000;
        m_mcp->onTaskTimer();
        const QByteArray got = m_backends.value(a)->captured;
        QVERIFY(got.contains("aelter") && got.contains("juenger"));
        QVERIFY(got.indexOf("aelter") < got.indexOf("juenger"));
    }

    // afterSeq außerhalb des Wertebereichs: kein undefiniertes Verhalten, sondern Grenze.
    void afterSeqOutOfRangeIsClamped() {
        const int a = addSession();
        m_caller = a;
        legacyTool(QStringLiteral("subscribe_events"), {});
        for (double v : {1e300, -5.0, 1e19}) {
            const HttpReply r = legacy(QStringLiteral("tools/call"),
                                       QJsonObject{{"name", "wait_for_events"},
                                                   {"arguments", QJsonObject{{"afterSeq", v}, {"timeoutMs", 1000}}}});
            QCOMPARE(r.status, 200);
            const double next = toolJson(r).value("nextSeq").toDouble(-1);
            QVERIFY2(next >= 0 && next <= 9007199254740992.0, QByteArray::number(next).constData());
        }
        AgentEventHub::instance()->unsubscribe(a);
    }

    // Spezifikation: Die ID einer Anfrage darf nicht null sein.
    void modernNullIdIsInvalidRequest() {
        const HttpReply r = modern(QStringLiteral("tools/list"), {}, true, {}, QJsonValue::Null);
        QCOMPARE(r.status, 400);
        QCOMPARE(r.json().value("error").toObject().value("code").toInt(), -32600);
    }

    void modernLongPollCarriesResultType() {
        const int a = addSession();
        m_caller = a;
        legacyTool(QStringLiteral("subscribe_events"), {});
        const HttpReply r = modernCall(QStringLiteral("wait_for_events"), {{"timeoutMs", 1000}});
        QCOMPARE(r.status, 200);
        QCOMPARE(r.json().value("result").toObject().value("resultType").toString(), QStringLiteral("complete"));
        AgentEventHub::instance()->unsubscribe(a);
    }

    // --- QTMUX-166: der Agent meldet die Kennung seiner Unterhaltung ----------------

    HttpReply reportSession(const QJsonObject &args) {
        return legacy(QStringLiteral("tools/call"),
                      QJsonObject{{"name", "set_agent_session"}, {"arguments", args}});
    }
    static bool isToolError(const HttpReply &r) {
        return r.json().value("result").toObject().value("isError").toBool();
    }

    // QTMUX-166: Ein erkannter Aufrufer kann sich nicht per `sessionId` als andere
    // Sitzung ausgeben. Vorher gewann das Argument, bei JEDEM dieser Werkzeuge.
    void claimedSessionCannotOverrideTheDetectedCaller() {
        const int a = addSession();
        const int b = addSession();
        Session *sb = m_sessions->sessionById(b);
        m_caller = a;

        // Jedes Werkzeug des alten Wegs, dessen Schema `sessionId` als „ich“ nimmt, muss
        // den Widerspruch ablehnen. Die Liste kommt aus tools/list: Ein neues Werkzeug
        // mit `sessionId`, das die Prüfung nicht hat, macht diesen Test rot.
        const QJsonArray tools = legacy(QStringLiteral("tools/list")).json()
                                     .value("result").toObject().value("tools").toArray();
        int checked = 0;
        for (const QJsonValue &v : tools) {
            const QJsonObject t = v.toObject();
            const QString name = t.value("name").toString();
            if (!t.value("inputSchema").toObject().value("properties").toObject().contains("sessionId"))
                continue;
            // wait_for_events antwortet mit einem Fehlerfeld im Ergebnis (eigener Fall unten).
            if (name == QLatin1String("wait_for_events")) continue;
            const HttpReply r = legacy(QStringLiteral("tools/call"),
                QJsonObject{{"name", name},
                            {"arguments", QJsonObject{{"sessionId", b}, {"ref", "fremd-1"},
                                                      {"kind", "question"}, {"text", "x"},
                                                      {"state", "busy"}, {"socket", "/tmp/x"}}}});
            QVERIFY2(isToolError(r), qPrintable(name));
            QVERIFY2(toolText(r).contains(QStringLiteral("passt nicht zum Aufrufer")), qPrintable(name + ": " + toolText(r)));
            ++checked;
        }
        QVERIFY2(checked >= 8, qPrintable(QString::number(checked)));
        // Nichts davon hat die fremde Sitzung erreicht.
        QCOMPARE(sb->agentSessionRef(), QString());
        QVERIFY(!sb->needsAttention());
        QVERIFY(!AgentEventHub::instance()->hasSubscription(b));
        QCOMPARE(AgentEventHub::instance()->latestFrom(b).seq, quint64(0));

        // wait_for_events: sofortige Antwort mit dem Widerspruch, kein Warten.
        QVERIFY(legacyTool(QStringLiteral("subscribe_events"), {}).value("ok").toBool());
        const QJsonObject w = legacyTool(QStringLiteral("wait_for_events"), {{"sessionId", b}, {"timeoutMs", 30000}});
        QVERIFY2(w.value("error").toString().contains(QStringLiteral("passt nicht zum Aufrufer")),
                 QJsonDocument(w).toJson().constData());

        // Dieselbe Nummer wie erkannt ist kein Widerspruch.
        QCOMPARE(toolText(legacy(QStringLiteral("tools/call"),
            QJsonObject{{"name", "set_agent_session"},
                        {"arguments", QJsonObject{{"sessionId", a}, {"ref", "eigen-1"}}}})), QStringLiteral("ok"));
        QCOMPARE(m_sessions->sessionById(a)->agentSessionRef(), QStringLiteral("eigen-1"));

        // Ein Aufrufer, den QTmux keiner Sitzung zuordnen kann, nennt seine Sitzung wie bisher.
        m_caller = -1;
        QCOMPARE(toolText(legacy(QStringLiteral("tools/call"),
            QJsonObject{{"name", "set_agent_session"},
                        {"arguments", QJsonObject{{"sessionId", b}, {"ref", "von-aussen-1"}}}})), QStringLiteral("ok"));
        QCOMPARE(sb->agentSessionRef(), QStringLiteral("von-aussen-1"));
    }

    void agentSessionReportStoresRefAndModel() {
        const int a = addSession();
        m_caller = a;
        Session *s = m_sessions->sessionById(a);
        const int row = m_sessions->rowForId(a);

        QCOMPARE(toolText(reportSession({{"ref", "8d63-u1"}, {"model", "opus-5[1m]"}})), QStringLiteral("ok"));
        QCOMPARE(s->agentSessionRef(), QStringLiteral("8d63-u1"));
        QCOMPARE(s->agentModel(), QStringLiteral("opus-5[1m]"));
        // … steht im gespeicherten Stand des Panes und in der Auskunft für Koordinatoren.
        const QVariantMap cfg = m_sessions->sessionConfig(row);
        QCOMPARE(cfg.value(QStringLiteral("agentSessionRef")).toString(), QStringLiteral("8d63-u1"));
        QCOMPARE(cfg.value(QStringLiteral("agentModel")).toString(), QStringLiteral("opus-5[1m]"));
        const QJsonArray list = QJsonDocument::fromJson(
            toolText(legacy(QStringLiteral("tools/call"), QJsonObject{{"name", "list_sessions"}})).toUtf8()).array();
        QCOMPARE(list.size(), 1);
        QCOMPARE(list.first().toObject().value("agentSessionRef").toString(), QStringLiteral("8d63-u1"));
        QCOMPARE(list.first().toObject().value("agentModel").toString(), QStringLiteral("opus-5[1m]"));

        // Nach /clear: neue Kennung, das Modell wird dabei nicht mitgemeldet und bleibt.
        QCOMPARE(toolText(reportSession({{"ref", "9e74-u2"}})), QStringLiteral("ok"));
        QCOMPARE(s->agentSessionRef(), QStringLiteral("9e74-u2"));
        QCOMPARE(s->agentModel(), QStringLiteral("opus-5[1m]"));

        // Die Kennung steht später in einer Startzeile: was dort nicht hinein darf, wird
        // abgelehnt und ändert nichts.
        for (const char *bad : {"a b", "x;y", "$(z)", "a`b", "a\"b", "a|b", "a&b", "a>b", "a\nb"}) {
            const HttpReply r = reportSession({{"ref", QString::fromLatin1(bad)}});
            QVERIFY2(isToolError(r), bad);
            QCOMPARE(s->agentSessionRef(), QStringLiteral("9e74-u2"));
        }
        QVERIFY(isToolError(reportSession({{"ref", QString(129, QLatin1Char('a'))}})));
        QVERIFY(isToolError(reportSession({{"ref", "9e74-u2"}, {"model", "x; y"}})));
        QCOMPARE(s->agentModel(), QStringLiteral("opus-5[1m]"));

        // Leerer Wert löscht die Kennung (wie bisher).
        QCOMPARE(toolText(reportSession({{"ref", ""}})), QStringLiteral("ok"));
        QCOMPARE(s->agentSessionRef(), QString());
    }

    // QTMUX-214: Ein Wert, der einen Modellwechsel verpasst haben kann, sieht nicht wie der aktuelle aus.
    void agentModelSaysWhereItComesFrom() {
        const int a = addSession();
        m_caller = a;
        const int row = m_sessions->rowForId(a);
        auto listed = [&] {
            const QJsonObject o = QJsonDocument::fromJson(toolText(legacy(QStringLiteral("tools/call"),
                QJsonObject{{"name", "list_sessions"}})).toUtf8()).array().first().toObject();
            return o.value("agentModel").toString() + QLatin1Char('|') + o.value("agentModelSource").toString();
        };
        QCOMPARE(listed(), QStringLiteral("|none"));
        reportSession({{"ref", "u1"}});
        QCOMPARE(listed(), QStringLiteral("|none"));
        reportSession({{"ref", "u1"}, {"model", "A"}});
        QCOMPARE(listed(), QStringLiteral("A|start"));
        reportSession({{"ref", "u1"}, {"model", "B"}, {"modelSwitched", true}});
        QCOMPARE(listed(), QStringLiteral("B|switched"));
        // Ohne Modell: B bleibt stehen, gilt aber nicht mehr als aktuell.
        reportSession({{"ref", "u2"}});
        QCOMPARE(listed(), QStringLiteral("B|earlier"));
        reportSession({{"ref", "u2"}, {"model", "C"}, {"modelSwitched", true}});
        QCOMPARE(listed(), QStringLiteral("C|switched"));
        // Eine abgelehnte Meldung ändert nichts.
        QVERIFY(isToolError(reportSession({{"ref", "u2"}, {"model", "x; y"}, {"modelSwitched", true}})));
        QCOMPARE(listed(), QStringLiteral("C|switched"));
        // Eine Meldung ohne Modell macht aus Vorwissen keine Meldung.
        m_sessions->setRestoredAgentModel(row, QStringLiteral("D"));
        QCOMPARE(listed(), QStringLiteral("D|restored"));
        reportSession({{"ref", "u3"}});
        QCOMPARE(listed(), QStringLiteral("D|restored"));
        m_sessions->setAgentModel(row, QStringLiteral("E"), AgentModelSource::Chosen);
        QCOMPARE(listed(), QStringLiteral("E|chosen"));
        // Der gespeicherte Stand kennt nur das Modell, wie bisher.
        const QVariantMap cfg = m_sessions->sessionConfig(row);
        QCOMPARE(cfg.value(QStringLiteral("agentModel")).toString(), QStringLiteral("E"));
        QVERIFY(!cfg.contains(QStringLiteral("agentModelSource")));
        // Ohne Modell gibt es keine Herkunft.
        m_sessions->setAgentModel(row, QString(), AgentModelSource::Switched);
        QCOMPARE(listed(), QStringLiteral("|none"));
    }

    // Das Hook-Skript gegen den echten Server: Eingabe so, wie Claude Code sie dem
    // SessionStart-Hook gibt (gemessen an 2.1.353), Umgebung so, wie QTmux sie setzt.
    void agentSessionHookReportsOverHttp() {
#if defined(Q_OS_WIN)
        QSKIP("Das Hook-Skript ist POSIX-sh");
#else
        const QString script = QFINDTESTDATA(QStringLiteral("../shell-integration/qtmux-agent-session.sh"));
        QVERIFY2(!script.isEmpty(), "Hook-Skript nicht gefunden");
        const int a = addSession();
        m_caller = -1;   // der Hook ist ein fremder, kurzlebiger Prozess: seine sessionId zählt
        Session *s = m_sessions->sessionById(a);

        // Läuft das Skript, muss der Server im selben Thread antworten: nicht blockierend
        // warten. Liefert Exit-Code und Standardausgabe.
        auto run = [&](const QByteArray &input, bool inSession, QByteArray *out) {
            QProcess p;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("QTMUX_MCP_PORT"), QString::number(m_port));
            if (inSession) env.insert(QStringLiteral("QTMUX_SESSION_ID"), QString::number(a));
            else env.remove(QStringLiteral("QTMUX_SESSION_ID"));
            p.setProcessEnvironment(env);
            p.start(QStringLiteral("/bin/sh"), {script});
            if (!p.waitForStarted(5000)) return -99;
            p.write(input);
            p.closeWriteChannel();
            for (int i = 0; i < 150 && p.state() != QProcess::NotRunning; ++i) QTest::qWait(100);
            if (p.state() != QProcess::NotRunning) { p.kill(); p.waitForFinished(2000); return -98; }
            if (out) *out = p.readAllStandardOutput();
            return p.exitCode();
        };
        QByteArray out;

        // Start: Kennung und Modell.
        QCOMPARE(run(R"({"session_id":"11111111-2222-4333-8444-555555555555","transcript_path":"/x/p/11111111.jsonl","cwd":"/x/p","hook_event_name":"SessionStart","source":"startup","model":"claude-opus-5-5"})",
                     true, &out), 0);
        QCOMPARE(out, QByteArray());   // nichts für den Zusatzkontext des Agenten
        QCOMPARE(s->agentSessionRef(), QStringLiteral("11111111-2222-4333-8444-555555555555"));
        QCOMPARE(s->agentModel(), QStringLiteral("claude-opus-5-5"));

        // /clear: neue Kennung, kein Modell in der Eingabe; mehrzeilig und mit Leerraum.
        QCOMPARE(run("{\n  \"session_id\" : \"aaaaaaaa-2222-4333-8444-555555555555\",\n"
                     "  \"source\": \"clear\"\n}\n", true, &out), 0);
        QCOMPARE(s->agentSessionRef(), QStringLiteral("aaaaaaaa-2222-4333-8444-555555555555"));
        QCOMPARE(s->agentModel(), QStringLiteral("claude-opus-5-5"));

        // Modellwechsel (QTMUX-214): Eingabe mit den Feldern, die Claude Code 2.1.358 dem
        // PostModelSwitch-Hook gab. Keine Ausgabe, sie ginge an den Agenten.
        QCOMPARE(s->agentModelSource(), AgentModelSource::Earlier);
        QCOMPARE(run(R"({"session_id":"aaaaaaaa-2222-4333-8444-555555555555","transcript_path":"/x/p/a.jsonl","cwd":"/x/p","prompt_id":"p","hook_event_name":"PostModelSwitch","from_model":"claude-haiku-5-5","to_model":"claude-sonnet-5-6","requested_model":"sonnet","source":"command","context_tokens":10,"prompt_cache_warm":true,"cache_ttl":"5m","estimated_cache_write_usd":0.1,"pricing":"catalog"})",
                     true, &out), 0);
        QCOMPARE(out, QByteArray());
        QCOMPARE(s->agentModel(), QStringLiteral("claude-sonnet-5-6"));
        QCOMPARE(s->agentModelSource(), AgentModelSource::Switched);

        // Was keine Kennung ist, wird nicht gemeldet — das Skript endet trotzdem mit 0.
        QCOMPARE(run(R"({"session_id":"x; touch y","source":"startup"})", true, &out), 0);
        QCOMPARE(run(R"({"source":"startup"})", true, &out), 0);
        QCOMPARE(run("kein json", true, &out), 0);
        QCOMPARE(s->agentSessionRef(), QStringLiteral("aaaaaaaa-2222-4333-8444-555555555555"));

        // Außerhalb einer QTmux-Sitzung tut es nichts.
        QCOMPARE(run(R"({"session_id":"bbbbbbbb-2222-4333-8444-555555555555","source":"startup"})", false, &out), 0);
        QCOMPARE(s->agentSessionRef(), QStringLiteral("aaaaaaaa-2222-4333-8444-555555555555"));

        // Positivprobe am Ende: derselbe Aufruf MIT Sitzung kommt an (der Weg lebt noch).
        QCOMPARE(run(R"({"session_id":"bbbbbbbb-2222-4333-8444-555555555555","source":"resume"})", true, &out), 0);
        QCOMPARE(s->agentSessionRef(), QStringLiteral("bbbbbbbb-2222-4333-8444-555555555555"));
#endif
    }

    // Das Umstiegs-Skript gegen den echten Server: Agenten-Attrappen sind Prozesse mit der
    // Umgebung, die QTmux setzt, und einer Sitzungsdatei, wie Claude Code sie je Prozess
    // führt (belegt an 2.1.353). `--force`, weil dieser Server die Kennungen selbst erfährt.
    // Unter Windows prüft derselbe Fall qtmux-migrate-sessions.ps1: gleiche Ausgabe, gleiche
    // Exit-Codes; die Startzeit steht dort als FILETIME in der Datei.
    void migrateScriptReportsRunningAgents() {
#if defined(Q_OS_WIN)
        const QString script = QFINDTESTDATA(QStringLiteral("../shell-integration/qtmux-migrate-sessions.ps1"));
#else
        const QString script = QFINDTESTDATA(QStringLiteral("../shell-integration/qtmux-migrate-sessions.sh"));
#endif
        QVERIFY2(!script.isEmpty(), "Umstiegs-Skript nicht gefunden");
        const int a = addSession(), b = addSession(), c = addSession(), d = addSession();
        m_caller = -1;   // das Skript ist ein fremder Prozess: seine sessionId zählt
        for (int id : {a, b, c})
            m_sessions->sessionById(id)->setRestoredAgent(QStringLiteral("claude"), QStringLiteral("claude"));
        auto refOf = [&](int id) { return m_sessions->sessionById(id)->agentSessionRef(); };

        QTemporaryDir cfg;
        QVERIFY(cfg.isValid());
        QVERIFY(QDir(cfg.path()).mkpath(QStringLiteral("sessions")));
        QList<QProcess *> procs;
        auto spawn = [&](int sid) -> qint64 {
            auto *p = new QProcess(this);
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            if (sid > 0) env.insert(QStringLiteral("QTMUX_SESSION_ID"), QString::number(sid));
            else env.remove(QStringLiteral("QTMUX_SESSION_ID"));
            p->setProcessEnvironment(env);
            p->start(QStringLiteral(QTMUX_IDLE_AGENT_HELPER), {QStringLiteral("300")});
            if (!p->waitForStarted(5000)) return -1;
            procs.append(p);
            return p->processId();
        };
        auto startOf = [](qint64 pid) {
#if defined(Q_OS_WIN)
            // Wie Claude Code unter Windows: Erzeugungszeit des Prozesses als FILETIME (100 ns
            // seit 1601, UTC), dezimal. Unabhängig vom Skript gemessen, nicht über PowerShell.
            HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, DWORD(pid));
            if (!h) return QString();
            FILETIME created{}, exited{}, kernel{}, user{};
            const bool ok = GetProcessTimes(h, &created, &exited, &kernel, &user);
            CloseHandle(h);
            if (!ok) return QString();
            return QString::number((quint64(created.dwHighDateTime) << 32) | created.dwLowDateTime);
#else
            QProcess ps;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
            env.insert(QStringLiteral("TZ"), QStringLiteral("UTC"));
            ps.setProcessEnvironment(env);
            ps.start(QStringLiteral("ps"), {QStringLiteral("-o"), QStringLiteral("lstart="),
                                            QStringLiteral("-p"), QString::number(pid)});
            ps.waitForFinished(5000);
            return QString::fromLocal8Bit(ps.readAllStandardOutput()).simplified();
#endif
        };
        auto note = [&](qint64 pid, const QString &ref, const QString &started,
                        const QString &kind = QStringLiteral("interactive")) {
            QFile f(cfg.filePath(QStringLiteral("sessions/%1.json").arg(pid)));
            if (!f.open(QIODevice::WriteOnly)) return false;
            f.write(QStringLiteral("{\"pid\":%1,\"sessionId\":\"%2\",\"cwd\":\"/x/p\",\"startedAt\":1,"
                                   "\"procStart\":\"%3\",\"kind\":\"%4\"}")
                        .arg(pid).arg(ref, started, kind).toUtf8());
            return true;
        };
        const QString refA = QStringLiteral("aaaaaaaa-2222-4333-8444-555555555555");
        const QString refB1 = QStringLiteral("bbbbbbb1-2222-4333-8444-555555555555");
        const QString refB2 = QStringLiteral("bbbbbbb2-2222-4333-8444-555555555555");
        const QString refBg = QStringLiteral("abababab-2222-4333-8444-555555555555");
        const qint64 pa = spawn(a), pb1 = spawn(b), pb2 = spawn(b), pc = spawn(c), pd = spawn(d), po = spawn(0);
        const qint64 pbg = spawn(a);
        QVERIFY(pa > 0 && pb1 > 0 && pb2 > 0 && pc > 0 && pd > 0 && po > 0 && pbg > 0);
        QVERIFY(!startOf(pa).isEmpty());
        QVERIFY(note(pa, refA, startOf(pa)));
        // Hintergrund-Agent in derselben Sitzung (Kindprozess, erbt die Umgebung): zählt nicht,
        // sonst wäre a MEHRDEUTIG. Gemessen an Claude Code 2.1.353 ("kind":"bg").
        QVERIFY(note(pbg, refBg, startOf(pbg), QStringLiteral("bg")));
        QVERIFY(note(pb1, refB1, startOf(pb1)));            // zwei Unterhaltungen in EINER Sitzung
        QVERIFY(note(pb2, refB2, startOf(pb2)));
        // Liegengebliebene Datei: Die Prozessnummer trägt inzwischen ein anderes Programm.
        QVERIFY(note(pc, QStringLiteral("cccccccc-2222-4333-8444-555555555555"),
                     QStringLiteral("Thu Jan 1 00:00:00 1970")));
        QVERIFY(note(pd, QStringLiteral("dddddddd-2222-4333-8444-555555555555"), startOf(pd)));   // kein Agent bekannt
        QVERIFY(note(po, QStringLiteral("eeeeeeee-2222-4333-8444-555555555555"), startOf(po)));   // außerhalb von QTmux

        auto run = [&](const QStringList &args, int port, QByteArray *out) {
            QProcess p;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("QTMUX_MCP_PORT"), QString::number(port));
            env.insert(QStringLiteral("CLAUDE_CONFIG_DIR"), cfg.path());
            env.insert(QStringLiteral("HOME"), cfg.path());   // das Protokoll landet nie im echten Home
            env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
            env.remove(QStringLiteral("QTMUX_SESSION_ID"));
            p.setProcessEnvironment(env);
#if defined(Q_OS_WIN)
            p.start(QStringLiteral("powershell.exe"),
                    QStringList{QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
                                QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
                                QStringLiteral("-File"), QDir::toNativeSeparators(script)} + args);
#else
            p.start(QStringLiteral("/bin/sh"), QStringList{script} + args);
#endif
            if (!p.waitForStarted(5000)) return -99;
            p.closeWriteChannel();
            for (int i = 0; i < 300 && p.state() != QProcess::NotRunning; ++i) QTest::qWait(100);
            if (p.state() != QProcess::NotRunning) { p.kill(); p.waitForFinished(2000); return -98; }
            if (out) *out = p.readAllStandardOutput();
            return p.exitCode();
        };
        QByteArray out;
        const QStringList force{QStringLiteral("--force")};

        // Probelauf: zeigt, schreibt nichts. Exit 1, weil zwei Agenten offen bleiben.
        QCOMPARE(run(force, m_port, &out), 1);
        QVERIFY2(out.contains("would report  " + refA.toUtf8()), out.constData());
        QVERIFY2(out.contains("AMBIGUOUS"), out.constData());
        QVERIFY2(out.contains("NOT MATCHED"), out.constData());
        QVERIFY2(out.contains("1 of 3 agents matched, 2 open."), out.constData());
        QVERIFY2(!out.contains(refBg.toUtf8()), out.constData());   // Hintergrund-Agent: weder gemeldet noch verwaist
        QCOMPARE(refOf(a), QString());
        QVERIFY(QDir(cfg.path()).entryList({QStringLiteral("qtmux-migration-*")}).isEmpty());

        // Melden: nur die eindeutige Sitzung bekommt ihre Kennung; das Protokoll nennt alle.
        const QString protocol = cfg.filePath(QStringLiteral("protokoll.txt"));
        QCOMPARE(run(force + QStringList{QStringLiteral("--apply"), QStringLiteral("--out"), protocol}, m_port, &out), 1);
        QVERIFY2(out.contains("reported  " + refA.toUtf8()), out.constData());
        QCOMPARE(refOf(a), refA);
        QCOMPARE(refOf(b), QString());   // mehrdeutig
        QCOMPARE(refOf(c), QString());   // Startzeit passt nicht
        QCOMPARE(refOf(d), QString());   // QTmux kennt dort keinen Agenten
        QFile pf(protocol);
        QVERIFY(pf.open(QIODevice::ReadOnly));
        const QByteArray prot = pf.readAll();
        QVERIFY2(prot.contains(QByteArray::number(a) + "\treported\t" + refA.toUtf8()), prot.constData());
        QVERIFY2(prot.contains("\tambiguous\t" + refB1.toUtf8()), prot.constData());
        QVERIFY2(prot.contains("\tambiguous\t" + refB2.toUtf8()), prot.constData());
        QVERIFY2(prot.contains("\torphan\tdddddddd"), prot.constData());
        QVERIFY2(!prot.contains("eeeeeeee"), prot.constData());
        QVERIFY2(!prot.contains(refBg.toUtf8()), prot.constData());

        // Endet der zweite Prozess, ist die Sitzung eindeutig — seine Datei liegt noch da.
        for (QProcess *p : procs) if (p->processId() == pb2) { p->kill(); p->waitForFinished(5000); }
        QCOMPARE(run(force + QStringList{QStringLiteral("--apply"), QStringLiteral("--out"), protocol}, m_port, &out), 1);
        QCOMPARE(refOf(b), refB1);
        QVERIFY2(out.contains("2 of 3 agents matched, 1 open."), out.constData());

        // Ohne --force gegen eine Fassung, die selbst meldet: nichts tun, Exit 0.
        m_sessions->sessionById(a)->setAgentSessionRef(QString());
        QCOMPARE(run({QStringLiteral("--apply")}, m_port, &out), 0);
        QVERIFY2(out.contains("Nothing to do"), out.constData());
        QCOMPARE(refOf(a), QString());

        // Kein Server: Werkzeugfehler, nicht „nichts gefunden“.
        QTcpServer closed;
        QVERIFY(closed.listen(QHostAddress::LocalHost, 0));
        const int deadPort = closed.serverPort();
        closed.close();
        QCOMPARE(run(force, deadPort, &out), 3);
        QCOMPARE(run({QStringLiteral("--unbekannt")}, m_port, &out), 2);

        // Lehnt QTmux die Meldung ab, sagt das Skript das — nie „gemeldet“. Ein Ersatz-Server
        // nennt eine Sitzung und lehnt jede Meldung ab.
        {
            const qint64 pf = spawn(7001);
            QVERIFY(pf > 0);
            QVERIFY(note(pf, QStringLiteral("ffffffff-2222-4333-8444-555555555555"), startOf(pf)));
            QTcpServer refusing;
            QVERIFY(refusing.listen(QHostAddress::LocalHost, 0));
            connect(&refusing, &QTcpServer::newConnection, this, [&] {
                QTcpSocket *sock = refusing.nextPendingConnection();
                auto *buf = new QByteArray;
                connect(sock, &QTcpSocket::readyRead, this, [sock, buf] {
                    *buf += sock->readAll();
                    const int he = buf->indexOf("\r\n\r\n");
                    if (he < 0) return;
                    const int cl = buf->left(he).toLower().indexOf("content-length:");
                    const int len = cl < 0 ? 0 : buf->mid(cl + 15, buf->indexOf('\r', cl) - cl - 15).trimmed().toInt();
                    if (buf->size() < he + 4 + len) return;
                    const bool list = buf->contains("list_sessions");
                    const QString text = list
                        ? QStringLiteral("[{\"agentId\":\"claude\",\"id\":7001,\"title\":\"T\",\"workingDir\":\"/x/p\"}]")
                        : QStringLiteral("Unbekannte Session-ID: 7001.");
                    const QByteArray body = QJsonDocument(QJsonObject{
                        {"id", 1}, {"jsonrpc", "2.0"},
                        {"result", QJsonObject{
                            {"content", QJsonArray{QJsonObject{{"type", "text"}, {"text", text}}}},
                            {"isError", !list}}}}).toJson(QJsonDocument::Compact);
                    sock->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: "
                                + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                    sock->disconnectFromHost();
                    delete buf;
                });
            });
            QCOMPARE(run({QStringLiteral("--apply"), QStringLiteral("--out"), protocol}, refusing.serverPort(), &out), 1);
            QVERIFY2(out.contains("#7001  FAILED"), out.constData());
            QVERIFY2(!out.contains("#7001  reported"), out.constData());
            QVERIFY2(out.contains("0 of 1 agents matched, 1 open."), out.constData());
        }

        // Positivprobe am Ende: derselbe Weg kommt noch an.
        QCOMPARE(run(force + QStringList{QStringLiteral("--apply"), QStringLiteral("--out"), protocol}, m_port, &out), 1);
        QCOMPARE(refOf(a), refA);

        for (QProcess *p : procs) { p->kill(); p->waitForFinished(5000); }
    }

    // Die Ablehnung im Skript SELBST, getrennt von der des Servers: ein Mitschnitt-Server
    // nimmt alles an und zählt. Was keine Kennung ist, darf gar nicht erst gesendet werden.
    void agentSessionHookSendsOnlyWhatIsAnId() {
#if defined(Q_OS_WIN)
        QSKIP("Das Hook-Skript ist POSIX-sh");
#else
        const QString script = QFINDTESTDATA(QStringLiteral("../shell-integration/qtmux-agent-session.sh"));
        QVERIFY2(!script.isEmpty(), "Hook-Skript nicht gefunden");
        QTcpServer capture;
        QVERIFY(capture.listen(QHostAddress::LocalHost, 0));
        QList<QByteArray> bodies;
        QList<QByteArray> gets;   // Pfade der GET-Anfragen (Rollenbrief, Tranche 5)
        // Antwort auf GET: Vorgabe wie ein QTmux, das den Pfad nicht kennt (Status als JSON).
        // (Die Länge wird gerechnet: Eine falsche Content-Length prüfte vorher curls Umgang mit
        // einer kaputten Antwort, nicht den Fall „älteres QTmux“.)
        const QByteArray statusJson = "{\"name\":\"QTmux\"}";
        QByteArray getReply = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: "
                              + QByteArray::number(statusJson.size()) + "\r\n\r\n" + statusJson;
        connect(&capture, &QTcpServer::newConnection, this, [&] {
            QTcpSocket *c = capture.nextPendingConnection();
            auto *buf = new QByteArray;
            connect(c, &QTcpSocket::readyRead, this, [&bodies, &gets, &getReply, c, buf] {
                *buf += c->readAll();
                const int he = buf->indexOf("\r\n\r\n");
                if (he < 0) return;
                if (buf->startsWith("GET ")) {
                    gets.append(buf->mid(4, buf->indexOf(' ', 4) - 4));
                    buf->clear();
                    if (getReply.isEmpty()) return;   // hängender Server: nimmt an, antwortet nie
                    c->write(getReply);
                    c->disconnectFromHost();
                    return;
                }
                const int cl = buf->left(he).toLower().indexOf("content-length:");
                const int len = cl < 0 ? 0 : buf->mid(cl + 15, buf->indexOf('\r', cl) - cl - 15).trimmed().toInt();
                if (buf->size() < he + 4 + len) return;
                bodies.append(buf->mid(he + 4, len));
                c->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: 2\r\n\r\n{}");
                c->disconnectFromHost();
            });
            connect(c, &QTcpSocket::disconnected, c, [c, buf] { delete buf; c->deleteLater(); });
        });
        QByteArray hookOut;
        auto run = [&](const QByteArray &input, const QString &sessionId) {
            QProcess p;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("QTMUX_MCP_PORT"), QString::number(capture.serverPort()));
            if (sessionId.isNull()) env.remove(QStringLiteral("QTMUX_SESSION_ID"));
            else env.insert(QStringLiteral("QTMUX_SESSION_ID"), sessionId);
            p.setProcessEnvironment(env);
            p.start(QStringLiteral("/bin/sh"), {script});
            if (!p.waitForStarted(5000)) return -99;
            p.write(input);
            p.closeWriteChannel();
            for (int i = 0; i < 150 && p.state() != QProcess::NotRunning; ++i) QTest::qWait(100);
            if (p.state() != QProcess::NotRunning) { p.kill(); p.waitForFinished(2000); return -98; }
            hookOut = p.readAllStandardOutput();
            return p.exitCode();
        };
        const QByteArray good = R"({"session_id":"cccccccc-2222-4333-8444-555555555555","source":"startup","model":"m-1"})";

        // Nichts davon wird gesendet; das Skript endet je mit 0.
        QCOMPARE(run(R"({"session_id":"x; touch y","source":"startup"})", QStringLiteral("7")), 0);
        QCOMPARE(run(R"j({"session_id":"$(id)"})j", QStringLiteral("7")), 0);
        const QByteArray tooLong = QByteArray("{\"session_id\":\"") + QByteArray(129, 'a') + QByteArray("\"}");
        QCOMPARE(run(tooLong, QStringLiteral("7")), 0);
        QCOMPARE(run(R"({"source":"startup"})", QStringLiteral("7")), 0);
        QCOMPARE(run(good, QString()), 0);                        // keine QTmux-Sitzung
        QCOMPARE(run(good, QStringLiteral("7; x")), 0);           // Session-ID ist keine Zahl
        QCOMPARE(bodies.size(), 0);

        // Gesendet wird genau die Meldung; ein Modell mit fremden Zeichen bleibt leer.
        QCOMPARE(run(good, QStringLiteral("7")), 0);
        QCOMPARE(bodies.size(), 1);
        QJsonObject args = QJsonDocument::fromJson(bodies.at(0)).object().value("params").toObject()
                               .value("arguments").toObject();
        QCOMPARE(QJsonDocument::fromJson(bodies.at(0)).object().value("params").toObject().value("name").toString(),
                 QStringLiteral("set_agent_session"));
        QCOMPARE(args, (QJsonObject{{"ref", "cccccccc-2222-4333-8444-555555555555"}, {"model", "m-1"}, {"sessionId", 7}}));
        QCOMPARE(run(R"({"session_id":"dddd","model":"x y; z"})", QStringLiteral("7")), 0);
        QCOMPARE(bodies.size(), 2);
        args = QJsonDocument::fromJson(bodies.at(1)).object().value("params").toObject().value("arguments").toObject();
        QCOMPARE(args, (QJsonObject{{"ref", "dddd"}, {"model", ""}, {"sessionId", 7}}));

        // Modellwechsel (QTMUX-214): gemeldet mit `modelSwitched`; ein Modell, das fehlt, leer, zu lang
        // oder unzulässig ist, geht leer hinaus und ohne diese Angabe.
        auto sent = [&](const QByteArray &toModel) {
            const int before = int(bodies.size());
            const QByteArray input = "{\"session_id\":\"dddd\",\"hook_event_name\":\"PostModelSwitch\",\"from_model\":\"m-0\"" + toModel + "}";
            const int rc = run(input, QStringLiteral("7"));
            if (rc != 0 || bodies.size() != before + 1) return QJsonObject{{"rc", rc}};
            return QJsonDocument::fromJson(bodies.last()).object().value("params").toObject().value("arguments").toObject();
        };
        const int briefs = int(gets.size());
        QCOMPARE(sent(",\"to_model\":\"m-2[1m]\""),
                 (QJsonObject{{"ref", "dddd"}, {"model", "m-2[1m]"}, {"modelSwitched", true}, {"sessionId", 7}}));
        const QJsonObject unreadable{{"ref", "dddd"}, {"model", ""}, {"sessionId", 7}};
        const QList<QByteArray> bad{"", ",\"to_model\":\"\"", ",\"to_model\":null", ",\"to_model\":\"$(id) x\"", ",\"to_model\":\"a\\\"b\"",
                                    ",\"to_model\":\"" + QByteArray(129, 'm') + "\""};
        for (const QByteArray &b : bad) QCOMPARE(sent(b), unreadable);
        QCOMPARE(gets.size(), briefs);   // den Rollenbrief gibt es nur zum Beginn des Gesprächs

        // Rollenbrief (Tranche 5): Der Hook fragt nach der Meldung GET /role-brief/claude.
        // Ein älteres QTmux antwortet mit seinem Status als JSON: keine Ausgabe (sonst läse
        // der Agent das als Kontext). 204: keine Ausgabe. text/plain: der Rumpf, unverändert.
        QVERIFY2(gets.contains("/role-brief/claude"), gets.join(' ').constData());
        QVERIFY2(hookOut.isEmpty(), hookOut.constData());
        getReply = "HTTP/1.1 204 No Content\r\nContent-Length: 0\r\n\r\n";
        QCOMPARE(run(good, QStringLiteral("7")), 0);
        QVERIFY2(hookOut.isEmpty(), hookOut.constData());
        const QByteArray brief = "QTmux-Rollenbrief: Sie sind Tester.\nZweite Zeile.";
        getReply = "HTTP/1.1 200 OK\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Length: "
                   + QByteArray::number(brief.size()) + "\r\n\r\n" + brief;
        QCOMPARE(run(good, QStringLiteral("7")), 0);
        QCOMPARE(hookOut, brief + "\n");

        // Ein hängender Server: Der Hook gibt nach seiner Frist auf (2 s), still und mit 0.
        getReply.clear();
        QElapsedTimer hang;
        hang.start();
        QCOMPARE(run(good, QStringLiteral("7")), 0);
        QVERIFY2(hang.elapsed() < 8000, QByteArray::number(hang.elapsed()).constData());
        QVERIFY2(hookOut.isEmpty(), hookOut.constData());

        // Über der Grenze (8 KiB) mit angekündigter Länge: nichts. Ohne Längenangabe (bis zum
        // Verbindungsende): höchstens 8 KiB, nie mehr.
        const QByteArray big(9000, 'x');
        getReply = "HTTP/1.1 200 OK\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Length: "
                   + QByteArray::number(big.size()) + "\r\n\r\n" + big;
        QCOMPARE(run(good, QStringLiteral("7")), 0);
        QVERIFY2(hookOut.isEmpty(), QByteArray::number(hookOut.size()).constData());
        getReply = "HTTP/1.1 200 OK\r\nContent-Type: text/plain; charset=utf-8\r\nConnection: close\r\n\r\n" + big;
        QCOMPARE(run(good, QStringLiteral("7")), 0);
        QVERIFY2(hookOut.size() <= 8192, QByteArray::number(hookOut.size()).constData());

        // Grenze, festgehalten (nicht gelöst): Ein fremder Dienst auf dem Port, der mit
        // text/plain antwortet, kommt als Kontext durch. Der Hook kann den Absender nicht
        // prüfen; er hängt am Port aus QTMUX_MCP_PORT wie die Meldung davor.
        const QByteArray foreign = "kein QTmux";
        getReply = "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: "
                   + QByteArray::number(foreign.size()) + "\r\n\r\n" + foreign;
        QCOMPARE(run(good, QStringLiteral("7")), 0);
        QCOMPARE(hookOut, foreign + "\n");

        // Ohne QTmux-Sitzung wird gar nicht erst gefragt.
        const int before = int(gets.size());
        QCOMPARE(run(good, QString()), 0);
        QCOMPARE(int(gets.size()), before);
        QVERIFY(hookOut.isEmpty());
#endif
    }
};

} // namespace qtmux

QTEST_GUILESS_MAIN(qtmux::TestMcpHttp)
#include "tst_mcphttp.moc"
