#include <QtTest>
#include <QEventLoop>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>

#include "HierarchyStore.h"
#include "ITerminalBackend.h"
#include "McpHttp.h"
#include "McpServer.h"
#include "OwnSettings.h"
#include "RoleBrief.h"
#include "Session.h"
#include "SessionModel.h"
#include "WindowModel.h"

/// Rollenbrief am echten MCP-Server (QTMUX-167, Stufe 2, Tranche 5), über HTTP auf Port 0 im
/// eigenen Prozess:
///  - Weg 1: `initialize` (alter Weg) und `server/discover` (neuer Weg) tragen den Brief nur
///    für eine erkannte Sitzung mit Rolle; sonst bleibt die Antwort wie vorher.
///  - Weg 2: `GET /role-brief/<agent>` antwortet `text/plain` oder 204.
///  - Weg 3: eine Änderung des Aufbaus geht gebündelt als Nachricht von QTmux an die
///    Betroffenen; nie in eine Eingabezeile.
/// Die Byte-Gleichheit aller Werkzeuge bei leerem Bestand prüfen `tst_mcproleaudit` und
/// `tst_mcphttp::legacyInitializeIsByteIdentical`; hier die Felder, die diese Tranche berührt.

namespace qtmux {

using hierarchy::Hierarchy;
using hierarchy::Membership;
using hierarchy::NodeKind;
using hierarchy::NodeRef;
using hierarchy::Role;

namespace {

/// Zählt mit, was in die „Eingabezeile“ einer Sitzung geschrieben wird.
class CaptureBackend final : public ITerminalBackend {
public:
    bool start(int, int) override { setState(BackendState::Running); return true; }
    void write(const QByteArray &d) override { captured += d; }
    void resize(int, int) override {}
    void terminate() override { setState(BackendState::Closed); }
    qint64 processId() const override { return -1; }
    QByteArray captured;
};

const QString kC = QStringLiteral("c0000000-0000-4000-8000-000000000001");
const QString kW1 = QStringLiteral("a1000000-0000-4000-8000-000000000002");
const QString kW2 = QStringLiteral("a2000000-0000-4000-8000-000000000003");
const QString kU = QStringLiteral("d0000000-0000-4000-8000-000000000005");
const QString kNew = QStringLiteral("e0000000-0000-4000-8000-000000000006");

Hierarchy bestand()
{
    Hierarchy h;
    hierarchy::Project p;
    p.id = QStringLiteral("P1");
    p.name = QStringLiteral("Eins");
    p.shortName = QStringLiteral("E1");
    h.upsertProject(p);
    h.setMembership(Membership{kC, NodeRef{NodeKind::Project, "P1"}, Role::Coordinator, {}});
    h.setMembership(Membership{kW1, NodeRef{NodeKind::Project, "P1"}, Role::Worker, {}});
    h.setMembership(Membership{kW2, NodeRef{NodeKind::Project, "P1"}, Role::Worker, {}});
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

QByteArray post(quint16 port, const QJsonObject &o, const QList<QPair<QByteArray, QByteArray>> &headers = {})
{
    const QByteArray body = QJsonDocument(o).toJson(QJsonDocument::Compact);
    QByteArray req = "POST /mcp HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\n"
                     "Accept: application/json, text/event-stream\r\n";
    for (const auto &h : headers) req += h.first + ": " + h.second + "\r\n";
    req += "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body;
    return request(port, req);
}

QByteArray postModern(quint16 port, const QString &method, const QJsonObject &params, const QString &name = {})
{
    QJsonObject p = params;
    p.insert("_meta", QJsonObject{
        {QLatin1String(mcphttp::kMetaProtocolVersion), QLatin1String(mcphttp::kModernVersion)},
        {"io.modelcontextprotocol/clientInfo", QJsonObject{{"name", "test"}, {"version", "1"}}},
        {QLatin1String(mcphttp::kMetaClientCapabilities),
         QJsonObject{{"extensions", QJsonObject{{QLatin1String(mcphttp::kTasksExtension), QJsonObject{}}}}}}});
    QList<QPair<QByteArray, QByteArray>> h{{"MCP-Protocol-Version", mcphttp::kModernVersion},
                                           {"Mcp-Method", method.toUtf8()}};
    if (!name.isEmpty()) h.append({"Mcp-Name", name.toUtf8()});
    return post(port, QJsonObject{{"jsonrpc", "2.0"}, {"id", 7}, {"method", method}, {"params", p}}, h);
}

QByteArray body(const QByteArray &raw) { const int c = raw.indexOf("\r\n\r\n"); return c < 0 ? QByteArray() : raw.mid(c + 4); }
QJsonObject json(const QByteArray &raw) { return QJsonDocument::fromJson(body(raw)).object(); }
int status(const QByteArray &raw) { return raw.mid(9, 3).toInt(); }

}  // namespace

class TestRoleBriefServer : public QObject {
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
        explicit Rig(bool loaded)
            : store(dir.filePath(QStringLiteral("hierarchy.json")), dir.filePath(QStringLiteral("role-audit.jsonl")))
        {
            store.setSaveDelayMs(0);
            store.load();
            if (loaded) store.replace(bestand());
            mcp.m_storeForTest = &store;
            mcp.setSessions(&sessions);
            mcp.setWindows(&windows);
            mcp.m_callerResolverForTest = [this](const QTcpSocket *) { return caller; };
            mcp.m_ownerCheckForTest = [this](const QTcpSocket *, int owner) { return owner == caller; };
            mcp.m_briefThrottle = rolebrief::Throttle{50, 400};
            mcp.m_teamThrottle = rolebrief::Throttle{50, 400};
            for (const QString &uid : {kC, kW1, kW2, kU}) add(uid);
        }
        int add(const QString &uid)
        {
            sessions.setNextSessionUid(uid);
            const int row = sessions.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
            auto *s = static_cast<Session *>(sessions.sessionAt(row));
            auto *b = new CaptureBackend;
            s->attachBackend(b, Session::Type::Shell, 80, 24);
            s->start(80, 24);
            ids.insert(uid, s->id());
            backends.insert(uid, b);
            return s->id();
        }
        bool listen()
        {
            mcp.m_port = 0;
            if (!mcp.start() || !mcp.m_server) return false;
            mcp.m_port = mcp.m_server->serverPort();
            return mcp.m_port > 0;
        }
        quint16 port() const { return quint16(mcp.m_port); }
        QByteArray legacyInit()
        {
            return post(port(), QJsonObject{{"jsonrpc", "2.0"}, {"id", 1}, {"method", "initialize"},
                                            {"params", QJsonObject{{"protocolVersion", "2025-06-18"}}}});
        }
        QByteArray discover() { return postModern(port(), QStringLiteral("server/discover"), {}); }
        QByteArray hook(const QByteArray &agent = "claude")
        {
            return request(port(), "GET /role-brief/" + agent + " HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
        }
        QString brief(const QString &uid) const
        {
            return rolebrief::briefFor(store.hierarchy(), uid, [this](const QString &u) { return ids.value(u, -1); },
                                       store.checkMode());
        }
        QByteArray typed() const
        {
            QByteArray all;
            for (const CaptureBackend *b : backends) all += b->captured;
            return all;
        }
    };

private slots:
    void initTestCase() { QVERIFY(qtmux_test::useOwnSettings(QStringLiteral("rolebriefserver"))); }

    void emptyBestandChangesNothing()
    {
        Rig rig(false);
        QVERIFY(rig.listen());
        rig.caller = rig.ids.value(kW1);
        const QJsonObject init = json(rig.legacyInit()).value("result").toObject();
        QVERIFY(!init.contains("instructions"));
        QCOMPARE(init.keys(), (QStringList{"capabilities", "protocolVersion", "serverInfo"}));
        const QJsonObject disc = json(rig.discover()).value("result").toObject();
        QCOMPARE(disc.value("cacheScope").toString(), QStringLiteral("public"));
        QVERIFY(!disc.value("instructions").toString().contains(QStringLiteral("Rollenbrief")));
        const QByteArray h = rig.hook();
        QCOMPARE(status(h), 204);
        QVERIFY(body(h).isEmpty());
        QVERIFY(rig.store.briefLedger().isEmpty());
    }

    /// Ohne Brief ist `server/discover` Byte für Byte die Antwort eines Servers ohne jeden
    /// Bestand: leerer Bestand, Sitzung ohne Rolle, nicht erkannter Aufrufer (N11; der
    /// Kommentar an `discoverResult` beruft sich auf diesen Test).
    void discoverWithoutBriefIsUnchanged()
    {
        Rig ref(false);
        ref.mcp.m_storeForTest = nullptr;   // kein Bestand: der Weg vor Tranche 5
        QVERIFY(ref.listen());
        ref.caller = ref.ids.value(kW1);
        const QByteArray expected = body(ref.discover());
        QVERIFY(expected.contains("\"instructions\""));

        Rig empty(false);
        QVERIFY(empty.listen());
        empty.caller = empty.ids.value(kW1);
        QCOMPARE(body(empty.discover()), expected);

        Rig loaded(true);
        QVERIFY(loaded.listen());
        for (int who : {loaded.ids.value(kU), -1}) {
            loaded.caller = who;
            QCOMPARE(body(loaded.discover()), expected);
        }
        loaded.caller = loaded.ids.value(kW1);
        QVERIFY(body(loaded.discover()) != expected);   // Positivprobe: mit Rolle anders
    }

    void connectCarriesBriefOnlyForARole()
    {
        Rig rig(true);
        QVERIFY(rig.listen());
        const QString expected = rig.brief(kW1);
        QVERIFY(!expected.isEmpty());

        rig.caller = rig.ids.value(kW1);
        const QString legacy = json(rig.legacyInit()).value("result").toObject().value("instructions").toString();
        QVERIFY2(legacy.endsWith(QStringLiteral("\n\n") + expected), qPrintable(legacy));
        QVERIFY(rig.store.briefLedger().last(kW1, rolebrief::Way::Connect).has_value());
        const QJsonObject disc = json(rig.discover()).value("result").toObject();
        QVERIFY(disc.value("instructions").toString().endsWith(expected));
        QCOMPARE(disc.value("cacheScope").toString(), QStringLiteral("private"));

        // Ohne Rolle oder ohne erkannte Sitzung: wie vorher.
        for (int who : {rig.ids.value(kU), -1}) {
            rig.caller = who;
            QVERIFY(!json(rig.legacyInit()).value("result").toObject().contains("instructions"));
            QCOMPARE(json(rig.discover()).value("result").toObject().value("cacheScope").toString(),
                     QStringLiteral("public"));
        }
    }

    void hookRouteAnswersTextOrNothing()
    {
        Rig rig(true);
        QVERIFY(rig.listen());
        rig.caller = rig.ids.value(kW2);
        const QByteArray ok = rig.hook();
        QCOMPARE(status(ok), 200);
        QVERIFY(ok.contains("Content-Type: text/plain; charset=utf-8"));
        QCOMPARE(QString::fromUtf8(body(ok)), rig.brief(kW2));
        QCOMPARE(rig.store.briefState(kW2), rolebrief::State::Reached);

        QCOMPARE(status(rig.hook("unbekannt")), 204);   // Vorlage des Agenten leer
        rig.caller = rig.ids.value(kU);
        QCOMPARE(status(rig.hook()), 204);              // ohne Rolle
        rig.caller = -1;
        QCOMPARE(status(rig.hook()), 204);              // nicht erkannt
    }

    void whoamiReportsDeliveryOnlyWithRole()
    {
        Rig rig(true);
        rig.mcp.m_callerSessionId = rig.ids.value(kW1);
        bool err = false;
        QString text;
        rig.mcp.callTool(QStringLiteral("whoami"), QJsonObject{}, err, text);
        const QJsonObject b = QJsonDocument::fromJson(text.toUtf8()).object().value("brief").toObject();
        QCOMPARE(b.value("state").toString(), QStringLiteral("pending"));
        QCOMPARE(b.value("text").toString(), rig.brief(kW1));
        rig.mcp.m_callerSessionId = rig.ids.value(kU);
        rig.mcp.callTool(QStringLiteral("whoami"), QJsonObject{}, err, text);
        QVERIFY(!QJsonDocument::fromJson(text.toUtf8()).object().contains("brief"));
    }

    void changeGoesAsOneMessageNeverToTheInputLine()
    {
        Rig rig(true);
        QVERIFY(rig.listen());
        // w1 hat einen Posteingang (MCP-Task), w2 keinen Kanal.
        rig.caller = rig.ids.value(kW1);
        const QByteArray armed = postModern(rig.port(), QStringLiteral("tools/call"),
                                            QJsonObject{{"name", "await_message"}, {"arguments", QJsonObject{}}},
                                            QStringLiteral("await_message"));
        if (qEnvironmentVariableIsSet("QTMUX_TEST_DEBUG")) qDebug().noquote() << armed;
        const QString task = json(armed).value("result").toObject().value("taskId").toString();
        QVERIFY(!task.isEmpty());

        // Zwei Änderungen kurz hintereinander: eine neue Sitzung und ein neuer Name. Die neue
        // Sitzung ist frisch angelegt (Rollensatz) und bekommt keine Nachricht.
        const int newId = rig.add(kNew);
        rig.store.expectStartBrief(kNew);
        rig.store.setMembership(Membership{kNew, NodeRef{NodeKind::Project, "P1"}, Role::Tester, {}});
        Hierarchy h = rig.store.hierarchy();
        hierarchy::Project p = *h.project("P1");
        p.name = QStringLiteral("Eins neu");
        h.upsertProject(p);
        rig.store.replace(h);

        QJsonObject got;
        for (int n = 0; n < 60; ++n) {
            QTest::qWait(25);
            const QByteArray raw = postModern(rig.port(), QStringLiteral("tasks/get"), QJsonObject{{"taskId", task}}, task);
            if (qEnvironmentVariableIsSet("QTMUX_TEST_DEBUG")) qDebug().noquote() << raw;
            got = json(raw).value("result").toObject();
            if (got.value("status").toString() != QLatin1String("working")) break;
        }
        const QByteArray all = QJsonDocument(got).toJson(QJsonDocument::Compact);
        QVERIFY2(all.contains("Nachricht von QTmux"), all.constData());
        QVERIFY2(all.contains("Eins neu"), all.constData());
        QVERIFY2(QString::fromUtf8(all).count(QStringLiteral("QTmux-Rollenbrief")) == 1, all.constData());

        const auto msg = rig.store.briefLedger().last(kW1, rolebrief::Way::Message);
        QVERIFY(msg && msg->ok && msg->via == QLatin1String("task"));
        const auto w2 = rig.store.briefLedger().last(kW2, rolebrief::Way::Message);
        QVERIFY(w2 && !w2->ok && w2->detail == QLatin1String("no-channel"));
        QCOMPARE(rig.store.briefState(kW2), rolebrief::State::Unreached);
        QVERIFY(!rig.store.briefLedger().last(kNew, rolebrief::Way::Message).has_value());
        QVERIFY(!rig.store.briefLedger().last(kU, rolebrief::Way::Message).has_value());   // ohne Rolle
        // Nie in eine Eingabezeile.
        QVERIFY2(rig.typed().isEmpty(), rig.typed().constData());
        Q_UNUSED(newId);
    }

    /// Wartet, bis der Posteingangs-Task fertig ist, und liefert sein Ergebnis als Text.
    static QString awaitInbox(Rig &rig, int who, int waitMs = 1500)
    {
        rig.caller = who;
        const QByteArray armed = postModern(rig.port(), QStringLiteral("tools/call"),
                                            QJsonObject{{"name", "await_message"}, {"arguments", QJsonObject{}}},
                                            QStringLiteral("await_message"));
        const QString task = json(armed).value("result").toObject().value("taskId").toString();
        if (task.isEmpty()) return QStringLiteral("<kein Task>");
        QJsonObject got;
        for (int n = 0; n * 25 < waitMs; ++n) {
            QTest::qWait(25);
            got = json(postModern(rig.port(), QStringLiteral("tasks/get"), QJsonObject{{"taskId", task}}, task))
                      .value("result").toObject();
            if (got.value("status").toString() != QLatin1String("working")) break;
        }
        if (got.value("status").toString() == QLatin1String("working")) return {};
        return QString::fromUtf8(QJsonDocument(got).toJson(QJsonDocument::Compact));
    }

    /// N3: Kommt nur jemand ins Team, bekommt w1 eine kurze Zeile statt des vollen Briefs, und
    /// sein Zustellstand bleibt „erreicht“ (N9).
    void teamChangeIsOneShortLine()
    {
        Rig rig(true);
        QVERIFY(rig.listen());
        rig.caller = rig.ids.value(kW1);
        rig.discover();   // Weg 1: w1 hat den Brief
        QCOMPARE(rig.store.briefState(kW1), rolebrief::State::Reached);
        rig.add(kNew);
        rig.store.setMembership(Membership{kNew, NodeRef{NodeKind::Project, "P1"}, Role::Tester, {}});
        const QString got = awaitInbox(rig, rig.ids.value(kW1));
        QVERIFY2(got.contains(QStringLiteral("Ihr Team hat sich geändert")), qPrintable(got));
        QVERIFY2(got.contains(QStringLiteral("neu: Tester #")), qPrintable(got));
        QVERIFY2(!got.contains(QStringLiteral("QTmux-Rollenbrief")), qPrintable(got));
        QVERIFY(!rig.store.briefLedger().last(kW1, rolebrief::Way::Message).has_value());
        QCOMPARE(rig.store.briefState(kW1), rolebrief::State::Reached);
        QVERIFY2(rig.typed().isEmpty(), rig.typed().constData());
    }

    /// N3: Wer die Änderung über ein Werkzeug auslöst, bekommt keine Team-Zeile dazu.
    void triggerGetsNoTeamLine()
    {
        Rig rig(true);
        QVERIFY(rig.listen());
        rig.mcp.m_teamThrottle = rolebrief::Throttle{5000, 10000};   // nichts geht vorher hinaus
        rig.mcp.m_callerSessionId = rig.ids.value(kC);
        ++rig.mcp.m_toolCallDepth;   // wie in callTool
        rig.store.setMembership(Membership{kU, NodeRef{NodeKind::Project, "P1"}, Role::Worker, {}});
        --rig.mcp.m_toolCallDepth;
        QTRY_VERIFY(rig.mcp.m_teamBefore.contains(kW1));
        QVERIFY(!rig.mcp.m_teamBefore.contains(kC));
        // Ohne Werkzeugaufruf (Oberfläche) ist niemand Auslöser.
        rig.mcp.m_teamBefore.clear();
        rig.store.clearMembership(kU);
        QTRY_VERIFY(rig.mcp.m_teamBefore.contains(kC));
    }

    /// N5: Hat sich der Agent nach der Änderung verbunden (Weg 1 trug den neuen Stand), kommt
    /// keine zweite Nachricht.
    void noSecondMessageAfterConnect()
    {
        Rig rig(true);
        QVERIFY(rig.listen());
        rig.mcp.m_briefThrottle = rolebrief::Throttle{150, 400};
        Hierarchy h = rig.store.hierarchy();
        hierarchy::Project p = *h.project("P1");
        p.name = QStringLiteral("Eins neu");
        h.upsertProject(p);
        rig.store.replace(h);
        rig.caller = rig.ids.value(kW1);
        QVERIFY(json(rig.discover()).value("result").toObject().value("instructions").toString().contains("Eins neu"));
        QTRY_VERIFY(rig.store.briefLedger().last(kW2, rolebrief::Way::Message).has_value());
        QTest::qWait(50);
        QVERIFY(!rig.store.briefLedger().last(kW1, rolebrief::Way::Message).has_value());
        QCOMPARE(rig.store.briefState(kW1), rolebrief::State::Reached);
    }

    /// N4: Ein Lauf endet nach seinem Zeitbudget; der Rest kommt in den folgenden Läufen,
    /// mit einem Umlauf der Ereignisschleife dazwischen. Budget 0: einer je Lauf.
    void deliveryIsSpreadOverRuns()
    {
        Rig rig(true);
        rig.mcp.m_briefRunBudgetMs = 0;
        int runs = 0;
        QTimer probe;   // läuft nur, wenn die Ereignisschleife zwischen den Läufen dran ist
        connect(&probe, &QTimer::timeout, [&] { ++runs; });
        probe.start(0);
        Hierarchy h = rig.store.hierarchy();
        hierarchy::Project p = *h.project("P1");
        p.name = QStringLiteral("Eins neu");
        h.upsertProject(p);
        rig.store.replace(h);
        QTRY_VERIFY(rig.store.briefLedger().last(kC, rolebrief::Way::Message).has_value()
                    && rig.store.briefLedger().last(kW1, rolebrief::Way::Message).has_value()
                    && rig.store.briefLedger().last(kW2, rolebrief::Way::Message).has_value());
        QVERIFY(rig.mcp.m_briefBacklog.isEmpty());
        QVERIFY(runs > 0);
    }

    /// N9: Ein Neustart einer Nachbarsitzung (andere Nummer) macht den Brief nicht „veraltet“.
    void neighbourRestartKeepsStateReached()
    {
        Rig rig(true);
        QVERIFY(rig.listen());
        rig.caller = rig.ids.value(kW1);
        rig.discover();
        QCOMPARE(rig.store.briefState(kW1), rolebrief::State::Reached);
        const QString before = rig.brief(kW1);
        rig.sessions.closeSession(rig.sessions.rowForId(rig.ids.value(kW2)));
        // Ohne gesetzte Instanz behält w2 hier seine Zugehörigkeit; die Nummer ist neu.
        rig.add(kW2);
        QVERIFY(rig.brief(kW1) != before);   // der Text nennt die neue Nummer
        QCOMPARE(rig.store.briefState(kW1), rolebrief::State::Reached);
    }
};

}  // namespace qtmux

QTEST_GUILESS_MAIN(qtmux::TestRoleBriefServer)
#include "tst_rolebriefserver.moc"
