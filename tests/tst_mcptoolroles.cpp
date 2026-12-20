#include <QtTest>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include "McpHttp.h"
#include "McpServer.h"
#include "McpToolRoles.h"

using namespace qtmux;
using namespace qtmux::mcptoolroles;

/// Wächter der Zuordnung MCP-Werkzeug → Handlungsart (QTMUX-167): Die Tabelle im Kern
/// (`src/core/McpToolRoles`) muss genau die Werkzeuge kennen, die der Server anbietet, und
/// jedes Argument, das sie als Ziel nennt, muss es im Schema des Werkzeugs geben.
///
/// 🔑 Die Werkzeugliste kommt über die HTTP-Leitung (`tools/list` auf dem alten Weg und in der
/// Fassung 2026-07-28, die zwei Task-Werkzeuge mehr hat) — genau das, was ein Client sieht.
/// Im Server ist dafür nichts geändert.
class TestMcpToolRoles : public QObject {
    Q_OBJECT

    quint16 m_port = 0;
    McpServer *m_mcp = nullptr;

    QJsonObject post(const QByteArray &body, const QList<QPair<QByteArray, QByteArray>> &headers) {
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
        connect(&sock, &QTcpSocket::readyRead, &loop, [&] {
            all += sock.readAll();
            // Fertig, sobald der Rumpf vollständig ist (Content-Length).
            const int he = all.indexOf("\r\n\r\n");
            if (he < 0) return;
            const QByteArray head = all.left(he).toLower();
            const int cl = head.indexOf("content-length:");
            if (cl < 0) return;
            const int eol = head.indexOf('\n', cl);
            const int len = head.mid(cl + 15, eol < 0 ? -1 : eol - cl - 15).trimmed().toInt();
            if (all.size() - he - 4 >= len) loop.quit();
        });
        connect(&sock, &QTcpSocket::disconnected, &loop, &QEventLoop::quit);
        sock.write(req);
        guard.start(5000);
        loop.exec();
        const int he = all.indexOf("\r\n\r\n");
        return he < 0 ? QJsonObject{} : QJsonDocument::fromJson(all.mid(he + 4)).object();
    }

    QJsonArray legacyTools() {
        const QJsonObject r = post(R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})", {});
        return r.value("result").toObject().value("tools").toArray();
    }

    QJsonArray modernTools() {
        const QJsonObject meta{
            {QLatin1String(mcphttp::kMetaProtocolVersion), QLatin1String(mcphttp::kModernVersion)},
            {"io.modelcontextprotocol/clientInfo", QJsonObject{{"name", "test"}, {"version", "1"}}},
            {QLatin1String(mcphttp::kMetaClientCapabilities),
             QJsonObject{{"extensions",
                          QJsonObject{{QLatin1String(mcphttp::kTasksExtension), QJsonObject{}}}}}}};
        const QJsonObject req{{"jsonrpc", "2.0"}, {"id", 7}, {"method", "tools/list"},
                              {"params", QJsonObject{{"_meta", meta}}}};
        const QJsonObject r = post(QJsonDocument(req).toJson(QJsonDocument::Compact),
                                   {{"MCP-Protocol-Version", mcphttp::kModernVersion},
                                    {"Mcp-Method", "tools/list"}});
        return r.value("result").toObject().value("tools").toArray();
    }

    static QStringList names(const QJsonArray &tools) {
        QStringList out;
        for (const QJsonValue &t : tools) out.append(t.toObject().value("name").toString());
        out.sort();
        return out;
    }

private slots:
    void initTestCase() {
        QCoreApplication::setOrganizationName(QStringLiteral("QTmux"));
        QCoreApplication::setApplicationName(QStringLiteral("QTmuxMcpToolRolesTest"));
        qunsetenv("QTMUX_MCP_BIND");
        qunsetenv("QTMUX_MCP_TOKEN");
        QSettings().clear();
        // Freien Port bestimmen und per Umgebung setzen (setPort schriebe die Einstellung).
        for (int attempt = 0; attempt < 5 && !(m_mcp && m_mcp->listening()); ++attempt) {
            delete m_mcp;
            QTcpServer probe;
            QVERIFY(probe.listen(QHostAddress::LocalHost, 0));
            m_port = probe.serverPort();
            probe.close();
            qputenv("QTMUX_MCP_PORT", QByteArray::number(m_port));
            m_mcp = new McpServer;
            m_mcp->start();
        }
        QVERIFY(m_mcp->listening());
    }

    void cleanupTestCase() {
        delete m_mcp;
        m_mcp = nullptr;
        QSettings().clear();
    }

    /// Kernaussage: Tabelle und Server kennen genau dieselben Werkzeuge.
    void tableMatchesServer() {
        const QStringList legacy = names(legacyTools());
        const QStringList modern = names(modernTools());
        QVERIFY2(legacy.size() > 30, "alter Weg lieferte keine Werkzeugliste");
        QVERIFY2(modern.size() >= legacy.size(), "neue Fassung lieferte keine Werkzeugliste");
        // Der alte Weg ist eine Teilmenge der neuen Fassung.
        for (const QString &n : legacy)
            QVERIFY2(modern.contains(n), qPrintable(n));

        const QStringList table = toolNames();
        QStringList missing, stale;
        for (const QString &n : modern)
            if (!table.contains(n)) missing.append(n);
        for (const QString &n : table)
            if (!modern.contains(n)) stale.append(n);
        QVERIFY2(missing.isEmpty(),
                 qPrintable(QStringLiteral("Werkzeug im Server ohne Zeile in McpToolRoles: ")
                            + missing.join(u", ")));
        QVERIFY2(stale.isEmpty(),
                 qPrintable(QStringLiteral("Zeile in McpToolRoles ohne Werkzeug im Server: ")
                            + stale.join(u", ")));
    }

    /// Jedes Argument, das die Tabelle als Ziel nennt, gibt es im Schema des Werkzeugs; und die
    /// Zielarten, die ein Argument brauchen, haben eins.
    void targetParamsExist() {
        QHash<QString, QJsonObject> props;
        for (const QJsonValue &t : modernTools()) {
            const QJsonObject o = t.toObject();
            props.insert(o.value("name").toString(),
                         o.value("inputSchema").toObject().value("properties").toObject());
        }
        QVERIFY(!props.isEmpty());
        for (const ToolRule &r : toolRules()) {
            QVERIFY2(!r.checks.isEmpty(), r.tool);
            const QJsonObject p = props.value(QString::fromLatin1(r.tool));
            QVERIFY2(r.checks.size() <= 3, r.tool);
            for (const Check &c : r.checks) {
                // Eigene Liste statt needsParam(): Der Test soll die Zielarten nicht dem Code
                // glauben, den er prüft.
                const QList<TargetKind> withoutParam{TargetKind::None,       TargetKind::Self,
                                                     TargetKind::AllSessions, TargetKind::Senders,
                                                     TargetKind::ActiveWindow,
                                                     TargetKind::CallerNode};
                const bool param = !withoutParam.contains(c.target);
                QCOMPARE(c.param != nullptr, param);
                QCOMPARE(needsParam(c.target), param);
                const auto has = [&](const char *a) {
                    QVERIFY2(p.contains(QLatin1String(a)),
                             qPrintable(QString::fromLatin1(r.tool) + u'.' + QLatin1String(a)));
                };
                if (c.param) has(c.param);
                const bool extra = c.target == TargetKind::SessionOrAll
                                   || c.target == TargetKind::NeighbourSection;
                QCOMPARE(c.extraParam != nullptr, extra);
                QCOMPARE(needsExtraParam(c.target), extra);
                if (c.extraParam) has(c.extraParam);
                if (c.whenParam) {
                    has(c.whenParam);
                    QCOMPARE(p.value(QLatin1String(c.whenParam)).toObject().value("type").toString(),
                             QStringLiteral("boolean"));
                }
            }
        }
    }

    /// Werkzeuge, deren Wirkung über die genannte Sitzung hinausgeht, tragen dafür eine eigene
    /// Prüfung (Grundsatz im Kopf von McpToolRoles.h). Die Erwartung steht hier als Tabelle.
    void effectsBeyondTheNamedTarget_data() {
        QTest::addColumn<QString>("tool");
        QTest::addColumn<QString>("checks");   // je Prüfung: Handlung/Zielart[?wenn][~optional]
        const auto row = [](const char *t, const char *c) { QTest::newRow(t) << QString::fromLatin1(t) << QString::fromLatin1(c); };
        row("get_layout", "view/window-or-active view/all-sessions");
        row("subscribe_events", "report-self/self view/session-list-or-future");
        row("set_session_group", "arrange/session-window arrange/group~");
        row("set_window_group", "arrange/window arrange/group~");
        row("rename_group", "arrange/group arrange/group~");
        row("move_group", "arrange/group arrange/neighbour-section");
        row("split_pane", "create-session/caller-node arrange/active-window");
        row("new_window", "create-session/caller-node focus/none?focus");
        row("create_session", "create-session/caller-node focus/none?focus");
        row("connect_profile", "create-session/caller-node focus/none?focus");
        row("focus_session", "focus/none");   // der Fokus gehört dem Menschen (F12)
        row("focus_window", "focus/none");
        row("focus_pane", "focus/none");
        row("queue_text", "send-input/session view/senders~");
        row("close_pane", "close-session/pane-or-active");
        row("zoom_pane", "focus/none");
    }

    void effectsBeyondTheNamedTarget() {
        QFETCH(QString, tool);
        QFETCH(QString, checks);
        const auto r = ruleFor(tool);
        QVERIFY(r);
        QStringList got;
        for (const Check &c : r->checks) {
            QString s = roleaccess::actionKey(c.action) + u'/' + targetKindKey(c.target);
            if (c.whenParam) s += u'?' + QLatin1String(c.whenParam);
            if (c.optional) s += u'~';
            got.append(s);
        }
        QCOMPARE(got.join(u' '), checks);
    }

    /// Stichproben, damit eine verrutschte Zeile auffällt (der Abgleich oben prüft nur Namen).
    void spotChecks() {
        using roleaccess::Action;
        // Erst prüfen, dass es die Zeilen gibt: Ein Zugriff auf eine fehlende brächte das
        // Testprogramm zum Absturz statt zu einem lesbaren Fehler.
        for (const char *t : {"read_screen", "send_text", "send_keys", "send_message",
                              "create_session", "close_window", "set_theme", "list_sessions",
                              "subscribe_events", "set_session_group", "close_pane", "zoom_pane",
                              "get_layout"})
            QVERIFY2(ruleFor(QLatin1String(t)) && !ruleFor(QLatin1String(t))->checks.isEmpty(), t);
        const auto first = [](const char *tool) { return ruleFor(QLatin1String(tool))->checks.first(); };
        QCOMPARE(first("read_screen").action, Action::ReadScreen);
        QCOMPARE(first("send_text").target, TargetKind::SessionOrAll);
        QCOMPARE(first("send_keys").action, Action::SendInput);
        QCOMPARE(first("send_message").action, Action::SendMessage);
        QCOMPARE(first("create_session").target, TargetKind::CallerNode);
        QCOMPARE(first("close_window").action, Action::CloseSession);
        QCOMPARE(first("set_theme").action, Action::ChangeGlobalSetting);
        QCOMPARE(first("list_sessions").target, TargetKind::AllSessions);
        QCOMPARE(ruleFor(QStringLiteral("subscribe_events"))->checks.size(), 2);
        QCOMPARE(ruleFor(QStringLiteral("subscribe_events"))->checks.at(1).target,
                 TargetKind::SessionListOrFuture);
        QCOMPARE(first("set_session_group").target, TargetKind::SessionWindow);
        QCOMPARE(first("close_pane").target, TargetKind::PaneOrActive);
        QCOMPARE(first("zoom_pane").action, Action::Focus);
        QCOMPARE(first("zoom_pane").target, TargetKind::None);
        QCOMPARE(first("split_pane").target, TargetKind::CallerNode);
        QCOMPARE(ruleFor(QStringLiteral("split_pane"))->checks.at(1).action, Action::Arrange);
        QCOMPARE(first("get_layout").target, TargetKind::WindowOrActive);
        QVERIFY(!ruleFor(QStringLiteral("gibt_es_nicht")));
        QStringList sorted = toolNames();
        sorted.sort();
        QCOMPARE(toolNames(), sorted);
    }
};

QTEST_GUILESS_MAIN(TestMcpToolRoles)
#include "tst_mcptoolroles.moc"
