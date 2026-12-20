#include <QtTest>

#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>

#include <stdexcept>

#include "HierarchyStore.h"
#include "ITerminalBackend.h"
#include "McpHttp.h"
#include "McpServer.h"
#include "Session.h"
#include "SessionModel.h"
#include "Window.h"
#include "WindowModel.h"

/// Rechte-Regel im Protokollmodus am echten Server (QTMUX-167, Stufe 2): Der Modus ändert kein
/// Ergebnis, auch die Abzweige vor callTool werden beurteilt, whoami lässt sich nicht per
/// Argument täuschen, das Protokoll trägt keine Inhalte, ein Fehler der Beurteilung lässt den
/// Aufruf laufen, list_sessions nennt Rolle und Knoten.
namespace qtmux {

using namespace hierarchy;

namespace {

class AuditCaptureBackend final : public ITerminalBackend {
public:
    bool start(int, int) override { setState(BackendState::Running); return true; }
    void write(const QByteArray &d) override { captured += d; }
    void resize(int, int) override {}
    void terminate() override { setState(BackendState::Closed); }
    qint64 processId() const override { return -1; }
    QByteArray captured;
};

/// P1: Coordinator c…01, Worker a1…02 und a2…03. P2: Worker b…04 (feste Kennungen in der Form,
/// die QTmux selbst vergibt).
Hierarchy bestand()
{
    Hierarchy h;
    Project p1;
    p1.id = QStringLiteral("P1");
    p1.name = QStringLiteral("Eins");
    Project p2;
    p2.id = QStringLiteral("P2");
    p2.name = QStringLiteral("Zwei");
    if (!h.upsertProject(p1) || !h.upsertProject(p2)) qFatal("upsertProject");
    auto put = [&h](const char *uid, const char *node, Role r) {
        if (!h.setMembership({QString::fromLatin1(uid), {NodeKind::Project, QString::fromLatin1(node)}, r, {}}))
            qFatal("setMembership");
    };
    put("c0000000-0000-4000-8000-000000000001", "P1", Role::Coordinator);
    put("a1000000-0000-4000-8000-000000000002", "P1", Role::Worker);
    put("a2000000-0000-4000-8000-000000000003", "P1", Role::Worker);
    put("b0000000-0000-4000-8000-000000000004", "P2", Role::Worker);
    return h;
}

}  // namespace

class TestMcpRoleAudit : public QObject {
    Q_OBJECT

public:
    /// Ein vollständiger Aufbau: Sitzungen c, w1, w2, x (Kennungen fest), drei Windows mit
    /// Panes, ein eigener Bestand. Die Sitzungsnummern sind die des Prozesses.
    struct Rig {
        QTemporaryDir dir;
        SessionModel sessions;
        WindowModel windows;
        McpServer mcp;
        HierarchyStore store;
        QMap<QString, int> ids;   // uid → Sitzungsnummer
        Rig(bool loaded)
            : store(dir.filePath(QStringLiteral("hierarchy.json")), dir.filePath(QStringLiteral("role-audit.jsonl")),
                    roleaudit::AuditLimits{512, 1 << 20, 10'000})
        {
            store.setSaveDelayMs(0);
            store.load();
            if (loaded) store.replace(bestand());
            mcp.setSessions(&sessions);
            mcp.setWindows(&windows);
            mcp.m_storeForTest = &store;
            for (const char *uid : {"c0000000-0000-4000-8000-000000000001", "a1000000-0000-4000-8000-000000000002", "a2000000-0000-4000-8000-000000000003", "b0000000-0000-4000-8000-000000000004"}) add(QString::fromLatin1(uid));
            window(10, {{100, ids.value("c0000000-0000-4000-8000-000000000001")}});
            window(11, {{110, ids.value("a1000000-0000-4000-8000-000000000002")}, {111, ids.value("a2000000-0000-4000-8000-000000000003")}});
            window(12, {{120, ids.value("b0000000-0000-4000-8000-000000000004")}});
            windows.setActiveRow(1);
        }
        int add(const QString &uid)
        {
            sessions.setNextSessionUid(uid);
            const int row = sessions.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
            auto *s = static_cast<Session *>(sessions.sessionAt(row));
            s->attachBackend(new AuditCaptureBackend, Session::Type::Shell, 80, 24);
            s->start(80, 24);
            s->requestActivity(QStringLiteral("idle"));
            ids.insert(uid, s->id());
            return s->id();
        }
        void window(int id, const QList<QPair<int, int>> &panes)
        {
            windows.createWindowWithId(id);
            QJsonArray children;
            for (const auto &p : panes) {
                children.append(QJsonObject{{"paneId", p.first}, {"sessionId", p.second}});
                if (Session *s = sessions.sessionById(p.second)) s->setWindowId(id);
            }
            const QJsonObject layout = children.size() == 1
                                           ? children.first().toObject()
                                           : QJsonObject{{"orientation", "h"}, {"children", children}};
            Window *w = windows.windowById(id);
            w->setLayoutJson(QString::fromUtf8(QJsonDocument(layout).toJson(QJsonDocument::Compact)));
            w->setActivePaneId(panes.first().first);
        }
        void setCaller(int id) { mcp.m_callerSessionId = id; }
        QString call(const QString &name, const QJsonObject &args, bool *isError = nullptr)
        {
            bool err = false;
            QString text;
            mcp.callTool(name, args, err, text);
            if (isError) *isError = err;
            return text;
        }
        QJsonObject callJson(const QString &name, const QJsonObject &args)
        {
            return QJsonDocument::fromJson(call(name, args).toUtf8()).object();
        }
        QByteArray auditText()
        {
            store.audit().flush(0, true);
            QByteArray all;
            for (const roleaudit::Entry &e : store.audit().recent())
                all += QJsonDocument(e.toJson()).toJson(QJsonDocument::Compact) + '\n';
            QFile f(store.audit().filePath());
            if (f.open(QIODevice::ReadOnly)) all += f.readAll();
            return all;
        }
    };

    /// Dieselbe Folge von Aufrufen (aus Sitzung w1, Worker), Antworten als Zeilen-JSON.
    /// Läuft in einem frischen Kindprozess, damit die Sitzungsnummern in beiden Läufen gleich
    /// sind und der Vergleich byteweise gelingt.
    static int runSequence(bool loaded)
    {
        Rig rig(loaded);
        const int c = rig.ids.value("c0000000-0000-4000-8000-000000000001"), w1 = rig.ids.value("a1000000-0000-4000-8000-000000000002"), w2 = rig.ids.value("a2000000-0000-4000-8000-000000000003"),
                  x = rig.ids.value("b0000000-0000-4000-8000-000000000004");
        rig.setCaller(w1);
        const QList<QPair<QString, QJsonObject>> seq{
            {"list_sessions", {}},
            {"read_screen", {{"id", w2}}},
            {"read_screen", {{"id", w1}}},
            {"send_text", {{"id", w2}, {"text", "GEHEIM-SEQ-1"}, {"enterDelayMs", 0}}},
            {"send_text", {{"id", w1}, {"text", "eigen"}, {"enterDelayMs", 0}}},
            {"queue_text", {{"id", w2}, {"text", "GEHEIM-SEQ-2"}}},
            {"queue_text", {{"id", w2}}},
            {"send_message", {{"id", c}, {"text", "GEHEIM-SEQ-3"}}},
            {"send_message", {{"id", x}, {"text", "GEHEIM-SEQ-4"}}},
            {"subscribe_events", {}},
            {"list_subscriptions", {}},
            {"unsubscribe_events", {}},
            {"post_event", {{"kind", "info"}, {"text", "GEHEIM-SEQ-5"}}},
            {"set_theme", {{"mode", 2}}},
            {"get_layout", {{"windowId", 12}}},
            {"list_windows", {}},
            {"set_window_group", {{"windowId", 12}, {"group", "G"}}},
            {"move_group", {{"name", "G"}, {"direction", "up"}}},
            {"rename_window", {{"windowId", 10}, {"name", "GEHEIM-TITEL"}}},
            {"focus_session", {{"id", x}}},
            {"focus_window", {{"windowId", 11}}},
            {"close_pane", {{"paneId", 999}}},
            {"read_screen", {{"id", 99}}},
            {"close_session", {{"id", x}}},
            {"list_sessions", {}},
        };
        QTextStream out(stdout);
        for (const auto &step : seq) {
            bool err = false;
            QString text = rig.call(step.first, step.second, &err);
            QJsonDocument d = QJsonDocument::fromJson(text.toUtf8());
            // Felder, die ohnehin wechseln, und die neuen Felder aus Teil 2 (role, node).
            auto scrub = [](QJsonObject o) {
                for (const char *k : {"messageId", "timestamp", "ownerTypingForMs", "stalledForMs", "role", "node"})
                    o.remove(QLatin1String(k));
                return o;
            };
            if (d.isObject()) {
                text = QString::fromUtf8(QJsonDocument(scrub(d.object())).toJson(QJsonDocument::Compact));
            } else if (d.isArray()) {
                QJsonArray a;
                for (const QJsonValue &v : d.array()) a.append(v.isObject() ? QJsonValue(scrub(v.toObject())) : v);
                text = QString::fromUtf8(QJsonDocument(a).toJson(QJsonDocument::Compact));
            }
            out << QJsonDocument(QJsonObject{{"tool", step.first}, {"isError", err}, {"text", text}})
                       .toJson(QJsonDocument::Compact)
                << '\n';
        }
        const QByteArray audit = rig.auditText();
        int denied = 0;
        for (const roleaudit::Entry &e : rig.store.audit().recent())
            if (e.kind == roleaudit::Entry::Kind::Denied) denied += e.count;
        out << "#STATS " << denied << ' ' << rig.store.audit().evaluatedCalls() << ' '
            << (audit.contains("GEHEIM") ? 1 : 0) << '\n';
        out.flush();
        return 0;
    }

private:
    struct SeqResult {
        QByteArray answers;
        int denied = -1;
        quint64 evaluated = 0;
        bool leak = true;
    };
    SeqResult childRun(const char *mode)
    {
        QProcess p;
        p.setProcessChannelMode(QProcess::SeparateChannels);
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        p.setProcessEnvironment(env);
        p.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--role-sequence"), QString::fromLatin1(mode)});
        SeqResult r;
        if (!p.waitForFinished(60'000) || p.exitCode() != 0) {
            qWarning() << "Kindprozess:" << p.readAllStandardError();
            return r;
        }
        for (const QByteArray &line : p.readAllStandardOutput().split('\n')) {
            if (line.startsWith("#STATS ")) {
                const QList<QByteArray> f = line.mid(7).split(' ');
                r.denied = f.value(0).toInt();
                r.evaluated = f.value(1).toULongLong();
                r.leak = f.value(2).toInt() != 0;
            } else if (!line.isEmpty()) {
                r.answers += line + '\n';
            }
        }
        return r;
    }

    // --- Helfer für die HTTP-Leitung (Abzweige vor callTool) ---
    quint16 m_port = 0;
    int m_caller = -1;

    QByteArray rawPost(const QByteArray &body, const QList<QPair<QByteArray, QByteArray>> &headers = {})
    {
        QByteArray req = "POST /mcp HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\n"
                         "Accept: application/json, text/event-stream\r\n";
        for (const auto &h : headers) req += h.first + ": " + h.second + "\r\n";
        req += "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body;
        QTcpSocket sock;
        sock.connectToHost(QHostAddress::LocalHost, m_port);
        if (!sock.waitForConnected(2000)) return {};
        QByteArray all;
        QEventLoop loop;
        QTimer guard;
        guard.setSingleShot(true);
        connect(&guard, &QTimer::timeout, &loop, &QEventLoop::quit);
        connect(&sock, &QTcpSocket::readyRead, &loop, [&] { all += sock.readAll(); });
        connect(&sock, &QTcpSocket::disconnected, &loop, &QEventLoop::quit);
        sock.write(req);
        guard.start(3000);
        loop.exec();
        return all + sock.readAll();
    }
    QByteArray modernToolCall(const QString &tool, const QJsonObject &args)
    {
        const QJsonObject meta{
            {QLatin1String(mcphttp::kMetaProtocolVersion), QLatin1String(mcphttp::kModernVersion)},
            {"io.modelcontextprotocol/clientInfo", QJsonObject{{"name", "test"}, {"version", "1"}}},
            {QLatin1String(mcphttp::kMetaClientCapabilities),
             QJsonObject{{"extensions", QJsonObject{{QLatin1String(mcphttp::kTasksExtension), QJsonObject{}}}}}}};
        const QJsonObject o{{"jsonrpc", "2.0"}, {"id", 7}, {"method", "tools/call"},
                            {"params", QJsonObject{{"name", tool}, {"arguments", args}, {"_meta", meta}}}};
        return rawPost(QJsonDocument(o).toJson(QJsonDocument::Compact),
                       {{"MCP-Protocol-Version", mcphttp::kModernVersion}, {"Mcp-Method", "tools/call"},
                        {"Mcp-Name", tool.toUtf8()}});
    }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("QTmux"));
        QCoreApplication::setApplicationName(QStringLiteral("QTmuxMcpRoleAuditTest"));
        qunsetenv("QTMUX_MCP_BIND");
        qunsetenv("QTMUX_MCP_TOKEN");
        QSettings().clear();
    }

    /// 🔑 Der Kern dieser Tranche: dieselbe Folge, einmal ohne Bestand und einmal mit einem
    /// Bestand, der Ablehnungen erzeugt, ergibt byteweise gleiche Antworten.
    void sameAnswersWithAndWithoutDenials()
    {
        const SeqResult empty = childRun("empty");
        const SeqResult loaded = childRun("loaded");
        QVERIFY2(!empty.answers.isEmpty() && empty.denied >= 0, "Kindprozess ohne Bestand lief nicht");
        QVERIFY2(!loaded.answers.isEmpty() && loaded.denied >= 0, "Kindprozess mit Bestand lief nicht");
        QCOMPARE(empty.denied, 0);
        QCOMPARE(empty.evaluated, quint64(0));                 // ohne Bestand: kein Aufwand
        QVERIFY2(loaded.denied >= 10, qPrintable(QString::number(loaded.denied)));
        QVERIFY(loaded.evaluated >= 20);
        QVERIFY2(!loaded.leak, "Inhalt im Protokoll");
        if (empty.answers != loaded.answers) {
            const QList<QByteArray> a = empty.answers.split('\n'), b = loaded.answers.split('\n');
            for (int i = 0; i < qMax(a.size(), b.size()); ++i)
                if (a.value(i) != b.value(i))
                    qWarning().noquote() << "Schritt" << i << "\n ohne:" << a.value(i) << "\n mit: " << b.value(i);
        }
        QCOMPARE(loaded.answers, empty.answers);
        QVERIFY(loaded.answers.contains("\"tool\":\"send_text\""));
    }

    /// Gegenprobe zum Vergleich oben: Er erkennt eine Abweichung (sonst wäre „gleich“ wertlos).
    void comparisonSeesADifference()
    {
        Rig a(false), b(false);
        a.setCaller(a.ids.value("a1000000-0000-4000-8000-000000000002"));
        b.setCaller(b.ids.value("a1000000-0000-4000-8000-000000000002"));
        a.call(QStringLiteral("set_window_group"), {{"windowId", 12}, {"group", "G"}});
        const QString ga = a.call(QStringLiteral("list_sessions"), {});
        const QString gb = b.call(QStringLiteral("list_sessions"), {});
        QVERIFY(ga != gb);
    }

    void evaluationIsCheapEnough()
    {
        Rig rig(true);
        for (int i = 0; i < 40; ++i) rig.add(QStringLiteral("e0000000-0000-4000-8000-%1").arg(i, 12, 10, QLatin1Char('0')));
        rig.setCaller(rig.ids.value("a1000000-0000-4000-8000-000000000002"));
        constexpr int kRuns = 300;
        auto time = [&rig](bool withStore) {
            rig.mcp.m_storeForTest = &rig.store;
            rig.store.setCheckMode(withStore ? roleaudit::Mode::Log : roleaudit::Mode::Off);
            QElapsedTimer t;
            t.start();
            for (int i = 0; i < kRuns; ++i) rig.call(QStringLiteral("list_sessions"), {});
            return double(t.nsecsElapsed()) / kRuns / 1e6;
        };
        const double off = time(false);
        const double on = time(true);
        qInfo("list_sessions mit 44 Sitzungen: %.3f ms ohne, %.3f ms mit Beurteilung", off, on);
        QVERIFY2(on - off < 2.0, qPrintable(QStringLiteral("%1 ms mehr je Aufruf").arg(on - off)));
    }

    void contentNeverInTheLog()
    {
        Rig rig(true);
        rig.setCaller(rig.ids.value("a1000000-0000-4000-8000-000000000002"));
        const int c = rig.ids.value("c0000000-0000-4000-8000-000000000001");
        rig.call(QStringLiteral("send_text"), {{"id", c}, {"text", "ZIEMLICH-GEHEIM-42"}, {"enterDelayMs", 0}});
        rig.call(QStringLiteral("queue_text"), {{"id", c}, {"text", "ZIEMLICH-GEHEIM-43"}});
        rig.call(QStringLiteral("send_message"), {{"id", rig.ids.value("b0000000-0000-4000-8000-000000000004")}, {"text", "ZIEMLICH-GEHEIM-44"}});
        rig.call(QStringLiteral("rename_window"), {{"windowId", 10}, {"name", "ZIEMLICH-GEHEIM-45"}});
        rig.call(QStringLiteral("set_window_group"), {{"windowId", 10}, {"group", "ZIEMLICH-GEHEIM-46"}});
        const QByteArray audit = rig.auditText();
        QVERIFY2(audit.contains("\"tool\":\"send_text\""), audit.constData());     // Positivprobe
        QVERIFY2(audit.contains("\"tool\":\"rename_window\""), audit.constData());
        QVERIFY2(!audit.contains("ZIEMLICH-GEHEIM"), audit.constData());
        QVERIFY(QFileInfo(rig.store.audit().filePath()).size() > 0);
    }

    void branchesBeforeCallToolAreEvaluated()
    {
        Rig rig(true);
        for (int attempt = 0; attempt < 5 && !rig.mcp.listening(); ++attempt) {
            QTcpServer probe;
            QVERIFY(probe.listen(QHostAddress::LocalHost, 0));
            m_port = probe.serverPort();
            probe.close();
            qputenv("QTMUX_MCP_PORT", QByteArray::number(m_port));
            rig.mcp.reloadPort();
            rig.mcp.m_callerResolverForTest = [this](const QTcpSocket *) { return m_caller; };
            rig.mcp.m_ownerCheckForTest = [this](const QTcpSocket *, int owner) { return owner == m_caller; };
            rig.mcp.start();
        }
        QVERIFY(rig.mcp.listening());
        m_port = quint16(rig.mcp.port());
        m_caller = rig.ids.value("a1000000-0000-4000-8000-000000000002");
        auto evaluated = [&rig] { return rig.store.audit().evaluatedCalls(); };

        // Alter Weg, wait_for_events (ohne Abo: sofortige Antwort).
        quint64 before = evaluated();
        QByteArray r = rawPost(R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"wait_for_events","arguments":{"timeoutMs":1000}}})");
        QVERIFY2(r.contains("subscribe_events"), r.constData());
        QCOMPARE(evaluated(), before + 1);
        // Neue Fassung: wait_for_events, await_events, await_message.
        for (const char *tool : {"wait_for_events", "await_events", "await_message"}) {
            before = evaluated();
            r = modernToolCall(QString::fromLatin1(tool), {{"timeoutMs", 1000}});
            QVERIFY2(r.startsWith("HTTP/1.1 200") || r.startsWith("HTTP/1.1 400"), r.constData());
            QVERIFY2(evaluated() == before + 1, tool);
        }
        // Gewöhnliches Werkzeug über beide Wege: je genau einmal.
        before = evaluated();
        rawPost(R"({"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"list_shells","arguments":{}}})");
        modernToolCall(QStringLiteral("list_shells"), {});
        QCOMPARE(evaluated(), before + 2);
        rig.mcp.stop();
    }

    /// N5: Eine nur behauptete Identität (keine erkannte Sitzung, Argument `sessionId`) ist im
    /// Protokoll, in den Zählern und in `whoami` von einer erkannten zu unterscheiden. Die
    /// Regel selbst ändert sich nicht: beide werden gleich beurteilt.
    void claimedCallersAreMarked()
    {
        Rig rig(true);
        const int w1 = rig.ids.value("a1000000-0000-4000-8000-000000000002");
        const int w2 = rig.ids.value("a2000000-0000-4000-8000-000000000003");
        // Erkannt.
        rig.setCaller(w1);
        rig.call(QStringLiteral("read_screen"), {{"id", w2}});
        QCOMPARE(rig.callJson(QStringLiteral("whoami"), {}).value("callerSource").toString(),
                 QStringLiteral("detected"));
        // Behauptet: dieselbe Sitzung, nur über das Argument.
        rig.setCaller(-1);
        rig.call(QStringLiteral("read_screen"), {{"id", w2}, {"sessionId", w1}});
        const QJsonObject me = rig.callJson(QStringLiteral("whoami"), {{"sessionId", w1}});
        QCOMPARE(me.value("callerSource").toString(), QStringLiteral("claimed"));
        QCOMPARE(me.value("role").toString(), QStringLiteral("worker"));   // Regel unverändert

        const QList<roleaudit::Entry> got = rig.store.audit().recent();
        QCOMPARE(got.size(), 2);                         // zwei Einträge, nicht zusammengefasst
        QVERIFY(!got.at(0).callerClaimed);
        QVERIFY(got.at(1).callerClaimed);
        QCOMPARE(got.at(0).toJson().value("caller").toObject().value("source").toString(),
                 QStringLiteral("detected"));
        QCOMPARE(got.at(1).toJson().value("caller").toObject().value("source").toString(),
                 QStringLiteral("claimed"));
        QCOMPARE(got.at(0).decision, got.at(1).decision);   // gleiches Urteil
        const QJsonObject byRole = rig.store.audit().counters().value("not-visible").toObject();
        QCOMPARE(byRole.value("worker").toInt(), 1);
        QCOMPARE(byRole.value("worker:claimed").toInt(), 1);
    }

    void whoamiCannotBeSpoofedByArgument()
    {
        Rig rig(true);
        const int w1 = rig.ids.value("a1000000-0000-4000-8000-000000000002"), c = rig.ids.value("c0000000-0000-4000-8000-000000000001");
        rig.setCaller(w1);
        QJsonObject me = rig.callJson(QStringLiteral("whoami"), {});
        QCOMPARE(me.value("sessionUid").toString(), QStringLiteral("a1000000-0000-4000-8000-000000000002"));
        QCOMPARE(me.value("role").toString(), QStringLiteral("worker"));
        QCOMPARE(me.value("sessionId").toInt(), w1);
        bool err = false;
        const QString spoof = rig.call(QStringLiteral("whoami"), {{"sessionId", c}}, &err);
        QVERIFY(err);
        QVERIFY2(!spoof.contains(QStringLiteral("coordinator")) && !spoof.contains(QStringLiteral("c0000000-0000-4000-8000-000000000001")),
                 qPrintable(spoof));
        // Dasselbe Argument mit der eigenen Nummer ist kein Widerspruch.
        me = rig.callJson(QStringLiteral("whoami"), {{"sessionId", w1}});
        QCOMPARE(me.value("sessionUid").toString(), QStringLiteral("a1000000-0000-4000-8000-000000000002"));
        // list_team ebenso.
        rig.call(QStringLiteral("list_team"), {{"sessionId", c}}, &err);
        QVERIFY(err);
        // Ohne erkannten Prozess gilt das Argument wie bei den übrigen Werkzeugen (Grenze von
        // resolveCaller, Verbindung aus dem Netz).
        rig.setCaller(-1);
        me = rig.callJson(QStringLiteral("whoami"), {});
        QCOMPARE(me.value("caller").toString(), QStringLiteral("unrecognized"));
    }

    /// Auch die Beurteilung selbst folgt nicht dem Argument: Ein Worker, der sich per
    /// `sessionId` als sein Coordinator ausgibt, wird als Worker beurteilt (und abgelehnt).
    void auditCallerIgnoresClaimedSession()
    {
        Rig rig(true);
        const int w1 = rig.ids.value("a1000000-0000-4000-8000-000000000002");
        const int c = rig.ids.value("c0000000-0000-4000-8000-000000000001");
        const int w2 = rig.ids.value("a2000000-0000-4000-8000-000000000003");
        rig.setCaller(w1);
        rig.call(QStringLiteral("read_screen"), {{"id", w2}, {"sessionId", c}});
        const QList<roleaudit::Entry> got = rig.store.audit().recent();
        QCOMPARE(got.size(), 1);
        QCOMPARE(got.first().callerUid, QStringLiteral("a1000000-0000-4000-8000-000000000002"));
        QCOMPARE(got.first().callerRole, QStringLiteral("worker"));
        // Gegenprobe: Der Coordinator selbst darf es, ohne Eintrag.
        rig.setCaller(c);
        rig.call(QStringLiteral("read_screen"), {{"id", w2}});
        QCOMPARE(rig.store.audit().recent().size(), 1);
    }

    void listTeamNamesLiveSessionIds()
    {
        Rig rig(true);
        rig.setCaller(rig.ids.value("c0000000-0000-4000-8000-000000000001"));
        const QJsonArray team = QJsonDocument::fromJson(rig.call(QStringLiteral("list_team"), {}).toUtf8()).array();
        QVERIFY(!team.isEmpty());
        bool sawW2 = false;
        for (const QJsonValue &v : team) {
            const QJsonObject e = v.toObject();
            QCOMPARE(e.value("sessionId").toInt(), rig.ids.value(e.value("uid").toString(), -1));
            if (e.value("uid").toString() == QLatin1String("a2000000-0000-4000-8000-000000000003")) sawW2 = true;
        }
        QVERIFY(sawW2);
        // Ein Worker kennt die übrigen Sitzungen seines Projekts samt Nummer, um ihnen nicht zu
        // schreiben, sondern seine Meldung an die richtige Stelle zu richten.
        rig.setCaller(rig.ids.value("a1000000-0000-4000-8000-000000000002"));
        const QJsonArray mine = QJsonDocument::fromJson(rig.call(QStringLiteral("list_team"), {}).toUtf8()).array();
        QStringList known;
        int superiorId = -1;
        for (const QJsonValue &v : mine) {
            known.append(v.toObject().value("uid").toString());
            if (v.toObject().value("superior").toBool()) superiorId = v.toObject().value("sessionId").toInt();
        }
        QCOMPARE(known.size(), 3);
        QVERIFY(known.contains(QStringLiteral("a2000000-0000-4000-8000-000000000003")));
        QVERIFY(!known.contains(QStringLiteral("b0000000-0000-4000-8000-000000000004")));
        QCOMPARE(superiorId, rig.ids.value("c0000000-0000-4000-8000-000000000001"));
    }

    void listSessionsCarriesRoleAndNode()
    {
        Rig rig(true);
        rig.add(QStringLiteral("f0000000-0000-4000-8000-000000000005"));
        const QJsonArray all = QJsonDocument::fromJson(rig.call(QStringLiteral("list_sessions"), {}).toUtf8()).array();
        QCOMPARE(all.size(), 5);
        for (const QJsonValue &v : all) {
            const QJsonObject o = v.toObject();
            QVERIFY(o.contains("role") && o.contains("node"));
            QVERIFY(o.contains("uid") && o.contains("title") && o.contains("restoreOutcome"));   // alte Felder
            if (o.value("uid").toString() == QLatin1String("c0000000-0000-4000-8000-000000000001")) {
                QCOMPARE(o.value("role").toString(), QStringLiteral("coordinator"));
                QCOMPARE(o.value("node").toObject().value("id").toString(), QStringLiteral("P1"));
                QCOMPARE(o.value("node").toObject().value("name").toString(), QStringLiteral("Eins"));
                QCOMPARE(o.value("node").toObject().value("kind").toString(), QStringLiteral("project"));
            }
            if (o.value("uid").toString() == QLatin1String("f0000000-0000-4000-8000-000000000005")) {
                QCOMPARE(o.value("role").toString(), QStringLiteral("none"));
                QVERIFY(o.value("node").isNull());
            }
        }
    }

    void faultInEvaluationLeavesTheCallAlone()
    {
        Rig rig(true);
        rig.setCaller(rig.ids.value("a1000000-0000-4000-8000-000000000002"));
        const QString clean = rig.call(QStringLiteral("read_screen"), {{"id", rig.ids.value("a2000000-0000-4000-8000-000000000003")}});
        rig.mcp.m_roleCheckFaultForTest = [] { throw std::runtime_error("Absicht GEHEIM-AUSNAHME"); };
        bool err = true;
        const QString faulty = rig.call(QStringLiteral("read_screen"), {{"id", rig.ids.value("a2000000-0000-4000-8000-000000000003")}}, &err);
        QVERIFY(!err);
        QCOMPARE(faulty, clean);
        const QByteArray audit = rig.auditText();
        QVERIFY2(audit.contains("\"error\":\"exception\""), audit.constData());
        QVERIFY(!audit.contains("GEHEIM-AUSNAHME"));
    }

    void unresolvableTargetIsItsOwnEntry()
    {
        Rig rig(true);
        rig.setCaller(rig.ids.value("a1000000-0000-4000-8000-000000000002"));
        bool err = false;
        rig.call(QStringLiteral("close_window"), {{"windowId", 4242}}, &err);
        const QByteArray audit = rig.auditText();
        QVERIFY2(audit.contains("\"error\":\"target-unresolved\"") && audit.contains("window 4242"), audit.constData());
        QVERIFY(rig.store.audit().counters().contains(QStringLiteral("error:target-unresolved")));
    }

    void modeOffAndNotRestrictedRecordNothing()
    {
        Rig rig(true);
        rig.store.setCheckMode(roleaudit::Mode::Off);
        rig.setCaller(rig.ids.value("a1000000-0000-4000-8000-000000000002"));
        rig.call(QStringLiteral("read_screen"), {{"id", rig.ids.value("a2000000-0000-4000-8000-000000000003")}});
        QVERIFY(rig.store.audit().recent().isEmpty());
        QCOMPARE(rig.store.audit().evaluatedCalls(), quint64(0));
        // „durchsetzen“ wirkt in dieser Stufe wie „protokollieren“.
        rig.store.setCheckMode(roleaudit::Mode::Enforce);
        bool err = true;
        rig.call(QStringLiteral("read_screen"), {{"id", rig.ids.value("a2000000-0000-4000-8000-000000000003")}}, &err);
        QVERIFY(!err);
        QCOMPARE(rig.store.audit().recent().size(), 1);
        // Sitzung ohne Zugehörigkeit: frei, kein Eintrag.
        rig.store.setCheckMode(roleaudit::Mode::Log);
        const int frei = rig.add(QStringLiteral("f0000000-0000-4000-8000-000000000005"));
        rig.setCaller(frei);
        rig.call(QStringLiteral("read_screen"), {{"id", rig.ids.value("a2000000-0000-4000-8000-000000000003")}});
        QCOMPARE(rig.store.audit().recent().size(), 1);
    }

    void unrecognizedCallersAreCountedPerTool()
    {
        Rig rig(true);
        rig.setCaller(-1);
        rig.call(QStringLiteral("read_screen"), {{"id", rig.ids.value("a2000000-0000-4000-8000-000000000003")}});
        rig.call(QStringLiteral("read_screen"), {{"id", rig.ids.value("c0000000-0000-4000-8000-000000000001")}});
        rig.call(QStringLiteral("list_sessions"), {});
        const QJsonObject n = rig.store.audit().unrecognizedCalls();
        QCOMPARE(n.value("read_screen").toInt(), 2);
        QCOMPARE(n.value("list_sessions").toInt(), 1);
        QVERIFY(rig.store.audit().recent().isEmpty());          // kein Eintrag je Aufruf
        // N3: Ein beliebiger Werkzeugname wird kein eigener Schlüssel. 1000 verschiedene, je
        // 1 KiB lang, landen in EINEM Eimer; der Speicher wächst nicht mit den Namen.
        for (int i = 0; i < 1000; ++i)
            rig.call(QStringLiteral("x%1").arg(i) + QString(1024, QLatin1Char('y')), {});
        const QJsonObject m = rig.store.audit().unrecognizedCalls();
        QCOMPARE(m.size(), 3);
        QCOMPARE(m.value(QLatin1String(roleaudit::kUnknownTool)).toInt(), 1000);
        QCOMPARE(m.value("read_screen").toInt(), 2);
        // Leerer Bestand: nicht gezählt.
        Rig none(false);
        none.setCaller(-1);
        none.call(QStringLiteral("read_screen"), {{"id", none.ids.value("a2000000-0000-4000-8000-000000000003")}});
        QVERIFY(none.store.audit().unrecognizedCalls().isEmpty());
    }

    /// Endgültiges Schließen nimmt die Zugehörigkeit; Beenden von QTmux nicht.
    void closingASessionClearsItsMembership()
    {
        Rig rig(true);
        HierarchyStore::setInstance(&rig.store);
        rig.sessions.closeSession(rig.sessions.rowForId(rig.ids.value("b0000000-0000-4000-8000-000000000004")));
        QVERIFY(!rig.store.hierarchy().membershipOf(QStringLiteral("b0000000-0000-4000-8000-000000000004")));
        rig.sessions.shutdownAll();
        rig.sessions.closeSession(rig.sessions.rowForId(rig.ids.value("a2000000-0000-4000-8000-000000000003")));
        QVERIFY(rig.store.hierarchy().membershipOf(QStringLiteral("a2000000-0000-4000-8000-000000000003")));
        HierarchyStore::setInstance(nullptr);
    }
};

}  // namespace qtmux

int main(int argc, char **argv)
{
    // Kindprozess für sameAnswersWithAndWithoutDenials: nur die Folge, dann Ende.
    for (int i = 1; i + 1 < argc; ++i) {
        if (qstrcmp(argv[i], "--role-sequence") == 0) {
            QCoreApplication app(argc, argv);
            QStandardPaths::setTestModeEnabled(true);
            QCoreApplication::setOrganizationName(QStringLiteral("QTmux"));
            QCoreApplication::setApplicationName(QStringLiteral("QTmuxMcpRoleAuditSeq"));
            QSettings().clear();
            return qtmux::TestMcpRoleAudit::runSequence(qstrcmp(argv[i + 1], "loaded") == 0);
        }
    }
    QCoreApplication app(argc, argv);
    qtmux::TestMcpRoleAudit t;
    return QTest::qExec(&t, argc, argv);
}

#include "tst_mcproleaudit.moc"
