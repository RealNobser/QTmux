#include <QtTest>
#include <algorithm>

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

#include <csignal>
#include <cstdio>
#include <initializer_list>
#include <stdexcept>


#include "HierarchyStore.h"
#include "ITerminalBackend.h"
#include "McpHttp.h"
#include "McpServer.h"
#include "Session.h"
#include "SessionModel.h"
#include "Window.h"
#include "WindowModel.h"

// N9: Ausgabe und Abbruch des Kindprozesses. <windows.h> zuletzt und ohne min/max-Makros.
#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <crtdbg.h>
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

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

/// Ein POST an den eigenen Server, Antwort samt Kopfzeilen (die Verbindung schließt der Server).
QByteArray postRaw(quint16 port, const QByteArray &body, const QList<QPair<QByteArray, QByteArray>> &headers = {})
{
    QByteArray req = "POST /mcp HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\n"
                     "Accept: application/json, text/event-stream\r\n";
    for (const auto &h : headers) req += h.first + ": " + h.second + "\r\n";
    req += "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body;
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
    sock.write(req);
    guard.start(3000);
    loop.exec();
    return all + sock.readAll();
}

/// Kopf und Körper einer HTTP-Antwort trennen; der Körper als JSON.
QJsonObject httpBody(const QByteArray &raw, int *status = nullptr)
{
    const int cut = raw.indexOf("\r\n\r\n");
    if (status) *status = raw.mid(9, 3).toInt();
    return QJsonDocument::fromJson(cut < 0 ? QByteArray() : raw.mid(cut + 4)).object();
}

QJsonObject modernMeta()
{
    return QJsonObject{
        {QLatin1String(mcphttp::kMetaProtocolVersion), QLatin1String(mcphttp::kModernVersion)},
        {"io.modelcontextprotocol/clientInfo", QJsonObject{{"name", "test"}, {"version", "1"}}},
        {QLatin1String(mcphttp::kMetaClientCapabilities),
         QJsonObject{{"extensions", QJsonObject{{QLatin1String(mcphttp::kTasksExtension), QJsonObject{}}}}}}};
}

QByteArray postModern(quint16 port, const QString &method, const QJsonObject &params, const QString &name = {})
{
    QJsonObject p = params;
    p.insert("_meta", modernMeta());
    const QJsonObject o{{"jsonrpc", "2.0"}, {"id", 7}, {"method", method}, {"params", p}};
    QList<QPair<QByteArray, QByteArray>> h{{"MCP-Protocol-Version", mcphttp::kModernVersion},
                                           {"Mcp-Method", method.toUtf8()}};
    if (!name.isEmpty()) h.append({"Mcp-Name", name.toUtf8()});
    return postRaw(port, QJsonDocument(o).toJson(QJsonDocument::Compact), h);
}

/// Wer gerade ruft (Test-Naht des Servers), für die Folge im Kindprozess.
int g_seqCaller = -1;

/// Ausgabe vor einem Ende immer leeren: Unter Windows kam ein Fehlschlag dieses Tests ganz
/// ohne Ausgabe an (CI, N9). Ein Abbruch mit gefülltem Puffer verlöre sonst alles.
void flushAll()
{
    std::fflush(stdout);
    std::fflush(stderr);
}

/// Letzte `n` Bytes, für Fehlermeldungen.
QByteArray tail(const QByteArray &b, int n)
{
    return b.size() <= n ? b : "…" + b.right(n);
}

}  // namespace

/// Zerlegte Ausgabe des Kindprozesses (`runSequence`).
struct SeqResult {
    QByteArray answers;   ///< die Antwortzeilen, je mit '\n' abgeschlossen, ohne '\r'
    int denied = -1;
    quint64 evaluated = 0;
    bool leak = true;
    int listed = 0;
    QString missing, stale;
    int inboxTasks = -1;
    QString diag;         ///< Exit-Code, Status, Fehler, Dauer, Ende von stderr und stdout
};

/// Zerlegt die Ausgabe des Kindes zeilenweise. 🔑 Ein abschließendes '\r' je Zeile fällt weg:
/// Unter Windows schrieb das Kind im Textmodus `\r\n`; die letzte Angabe einer Zeile endete
/// dann auf '\r' und verglich nie gleich (`#TOOLS … -\r`, N9). Jede Angabe, die als Text
/// verglichen wird (`missing`, `stale`, die Antwortzeilen), geht durch diese Stelle.
SeqResult parseChildOutput(const QByteArray &raw)
{
    SeqResult r;
    for (QByteArray line : raw.split('\n')) {
        if (line.endsWith('\r')) line.chop(1);
        if (line.startsWith("#STATS ")) {
            const QList<QByteArray> f = line.mid(7).split(' ');
            r.denied = f.value(0).toInt();
            r.evaluated = f.value(1).toULongLong();
            r.leak = f.value(2).toInt() != 0;
        } else if (line.startsWith("#TOOLS ")) {
            const QList<QByteArray> f = line.mid(7).split(' ');
            r.listed = f.value(0).toInt();
            r.missing = QString::fromUtf8(f.value(1));
            r.stale = QString::fromUtf8(f.value(2));
        } else if (line.startsWith("#INBOXTASKS ")) {
            r.inboxTasks = line.mid(12).toInt();
        } else if (!line.isEmpty()) {
            r.answers += line + '\n';
        }
    }
    return r;
}

/// Der erste abweichende Schritt zweier Antwortfolgen, je Seite auf `limit` Bytes gekürzt;
/// leer, wenn beide gleich sind.
QString firstDifference(const QByteArray &x, const QByteArray &y, int limit = 2048)
{
    const QList<QByteArray> a = x.split('\n'), b = y.split('\n');
    for (int i = 0; i < qMax(a.size(), b.size()); ++i) {
        if (a.value(i) == b.value(i)) continue;
        return QStringLiteral("erster abweichender Schritt %1 von %2/%3\n A: %4\n B: %5")
            .arg(i).arg(a.size()).arg(b.size())
            .arg(QString::fromUtf8(a.value(i).left(limit)), QString::fromUtf8(b.value(i).left(limit)));
    }
    return {};
}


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

    /// Werkzeuge, die die Folge bewusst NICHT vergleicht, je mit Grund. Leer ist das Ziel; ein
    /// Eintrag, der kein Werkzeug mehr nennt, macht den Test rot (veraltete Ausnahme).
    static QMap<QString, QString> sequenceExceptions() { return {}; }

    /// Felder, die zwischen zwei gleichen Läufen wechseln, je Werkzeug mit Grund. Ausgeblendet
    /// wird nur das benannte Feld, nie die ganze Antwort.
    static QMap<QString, QStringList> volatileFields()
    {
        return {
            // Der Kindprozess wählt seinen Port frei; er steht in der Auskunft.
            {QStringLiteral("get_server_info"), {QStringLiteral("port")}},
            // Kennung je Nachricht: zufällig erzeugt.
            {QStringLiteral("send_message"), {QStringLiteral("messageId")}},
            {QStringLiteral("message_status"), {QStringLiteral("messageId")}},
            // Zeitstempel der Ereignisse: Uhrzeit des Laufs.
            {QStringLiteral("wait_for_events"), {QStringLiteral("timestamp")}},
            // Tasks: Kennung zufällig, Zeiten und Restlaufzeit (ttlMs) aus der Uhr.
            {QStringLiteral("await_events"), {QStringLiteral("timestamp"), QStringLiteral("taskId"),
                                              QStringLiteral("createdAt"), QStringLiteral("lastUpdatedAt"),
                                              QStringLiteral("ttlMs")}},
            {QStringLiteral("await_message"), {QStringLiteral("timestamp"), QStringLiteral("taskId"),
                                               QStringLiteral("createdAt"), QStringLiteral("lastUpdatedAt"),
                                               QStringLiteral("messageId"), QStringLiteral("ttlMs")}},
            // QTMUX-213: `whoami` nennt die geltende Stufe, als Feld und im Rollenbrief. Dass sonst nichts
            // davon abhängt, prüft `tst_mcpenforce::whoamiNamesTheLevelInForce`.
            {QStringLiteral("whoami"), {QStringLiteral("rightsMode"), QStringLiteral("brief")}},
            // Laufzeit-Messungen in list_sessions (Millisekunden seit …).
            {QStringLiteral("list_sessions"), {QStringLiteral("ownerTypingForMs"), QStringLiteral("stalledForMs")}},
        };
    }

    /// Die feste Belegschaft des Prüfstands; jede andere uid hat QTmux im Lauf zufällig erzeugt
    /// (create_session). Nur solche ersetzt der Vergleich, die festen bleiben drin.
    static bool isFixedUid(const QString &uid)
    {
        static const QStringList fixed{
            QStringLiteral("c0000000-0000-4000-8000-000000000001"), QStringLiteral("a1000000-0000-4000-8000-000000000002"),
            QStringLiteral("a2000000-0000-4000-8000-000000000003"), QStringLiteral("b0000000-0000-4000-8000-000000000004"),
            QStringLiteral("f0000000-0000-4000-8000-000000000005")};
        return fixed.contains(uid);
    }

    static QJsonValue scrubValue(const QJsonValue &v, const QStringList &fields)
    {
        if (v.isObject()) {
            QJsonObject o = v.toObject();
            for (const QString &k : fields) o.remove(k);
            if (o.value("uid").isString() && !isFixedUid(o.value("uid").toString()))
                o.insert("uid", QStringLiteral("(im Lauf erzeugt)"));
            for (auto it = o.begin(); it != o.end(); ++it) it.value() = scrubValue(it.value(), fields);
            return o;
        }
        if (v.isArray()) {
            QJsonArray a = v.toArray();
            for (qsizetype n = 0; n < a.size(); ++n) a[n] = scrubValue(a.at(n), fields);
            return a;
        }
        if (v.isString()) {
            // Werkzeugtext, der selbst JSON ist: auch darin ausblenden.
            const QJsonDocument d = QJsonDocument::fromJson(v.toString().toUtf8());
            if (d.isObject() || d.isArray()) {
                const QJsonValue inner = d.isObject() ? QJsonValue(d.object()) : QJsonValue(d.array());
                const QJsonValue s = scrubValue(inner, fields);
                return QString::fromUtf8(s.isObject() ? QJsonDocument(s.toObject()).toJson(QJsonDocument::Compact)
                                                      : QJsonDocument(s.toArray()).toJson(QJsonDocument::Compact));
            }
        }
        return v;
    }

    /// N6: Dieselbe Folge über ALLE Werkzeuge, die `tools/list` nennt, über die echte
    /// HTTP-Leitung (beide Fassungen, also auch die Abzweige vor callTool), aus drei Aufrufern:
    /// Worker w1, Coordinator c, Sitzung f ohne Zugehörigkeit. Läuft in einem frischen
    /// Kindprozess, damit Sitzungsnummern und Reihenfolgen in jedem Lauf gleich sind.
    /// `mode`: `empty` (kein Bestand), `off` (Bestand, Prüfung aus), `log` (Bestand, Prüfung an),
    /// `enforce-empty` (kein Bestand, Durchsetzen an, nicht erkannte Aufrufer abgelehnt).
    static int runSequence(const QByteArray &mode)
    {
        // Selbsttests der Diagnose (childFailuresAreReadable): ein Fehlschlag und ein qFatal.
        if (mode == "selftest-fail") {
            std::fprintf(stderr, "runSequence: absichtlicher Fehlschlag\n");
            flushAll();
            return 3;
        }
        if (mode == "selftest-fatal") qFatal("runSequence: absichtlicher qFatal");
        Rig rig(mode != "empty" && mode != "enforce-empty");
        if (mode == "off") rig.store.setCheckMode(roleaudit::Mode::Off);
        // QTMUX-169, Teil 5: „durchsetzen“ und „nicht erkannte ablehnen“ ohne Bestand ändern nichts.
        if (mode == "enforce-empty") {
            rig.store.setCheckMode(roleaudit::Mode::Enforce);
            rig.store.setUnknownCaller(roleenforce::UnknownCaller::Deny);
        }
        const int f = rig.add(QStringLiteral("f0000000-0000-4000-8000-000000000005"));
        if (Session *s = rig.sessions.sessionById(f)) s->setWindowId(12);
        const int c = rig.ids.value("c0000000-0000-4000-8000-000000000001"), w1 = rig.ids.value("a1000000-0000-4000-8000-000000000002"),
                  w2 = rig.ids.value("a2000000-0000-4000-8000-000000000003"), x = rig.ids.value("b0000000-0000-4000-8000-000000000004");
        rig.mcp.m_callerResolverForTest = [](const QTcpSocket *) { return g_seqCaller; };
        rig.mcp.m_ownerCheckForTest = [](const QTcpSocket *, int owner) { return owner == g_seqCaller; };
        QString why;
        if (!listenOnFreePort(rig.mcp, &why)) {
            // Der Grund muss beim Elternprozess ankommen (childRun nimmt stderr in die Meldung).
            std::fprintf(stderr, "runSequence: Server lauscht nicht: %s\n", qPrintable(why));
            flushAll();
            return 3;
        }
        const quint16 port = quint16(rig.mcp.port());

        struct Step {
            int caller;
            bool modern;
            QString tool;
            QJsonObject args;
        };
        QList<Step> seq;
        auto add = [&seq](int who, const char *tool, const QJsonObject &args = {}, bool modern = false) {
            seq.append(Step{who, modern, QString::fromLatin1(tool), args});
        };
        // Je Aufrufer derselbe Satz, der nichts schließt; Ziele quer über Rollen und Knoten.
        // Die Fenster- und Pane-Werkzeuge gehen über die Brücke zum QML; ohne Oberfläche
        // antworten sie gleichbleibend „UI nicht verbunden“. Hinter der Brücke liegt keine
        // weitere Logik des Servers; am echten Fenster belegt sie der E2E-Lauf.
        for (int who : {w1, c, f}) {
            const int other = who == w1 ? w2 : w1;
            add(who, "get_server_info");
            add(who, "list_sessions");
            add(who, "list_windows");
            add(who, "get_layout", {{"windowId", 11}});
            add(who, "list_shells");
            add(who, "list_serial_ports");
            add(who, "list_plugins");
            add(who, "list_profiles");
            add(who, "whoami");
            add(who, "list_team");
            // QTMUX-169: Auftragsbuch. Der Kindprozess hat kein Buch; die Regeln des Buchs gelten
            // in jedem Modus gleich (Abläufe: tst_mcptaskbook).
            add(who, "task_assign", {{"to", other}, {"title", "GEHEIM-AUFTRAG"}});
            add(who, "task_report", {{"task", "A-1"}, {"state", "in-progress"}});
            add(who, "task_verdict", {{"task", "A-1"}, {"gate", "test"}, {"commit", "abcdef1"}, {"verdict", "passed"}});
            add(who, "task_request_exception", {{"task", "A-1"}, {"gate", "test"}});
            add(who, "task_release", {{"task", "A-1"}, {"action", "approve"}});
            add(who, "list_tasks");
            add(who, "read_screen", {{"id", other}});
            add(who, "read_screen", {{"id", x}, {"scrollback", true}});
            add(who, "send_text", {{"id", other}, {"text", "GEHEIM-SEQ-1"}, {"enterDelayMs", 0}});
            add(who, "send_text", {{"id", who}, {"text", "eigen"}, {"enterDelayMs", 0}});
            add(who, "send_keys", {{"id", other}, {"keys", QJsonArray{"C-c"}}});
            add(who, "queue_text", {{"id", other}, {"text", "GEHEIM-SEQ-2"}});
            add(who, "queue_text", {{"id", other}});
            add(who, "send_message", {{"id", c}, {"text", "GEHEIM-SEQ-3"}});
            add(who, "send_message", {{"id", x}, {"text", "GEHEIM-SEQ-4"}});
            add(who, "message_status", {{"messageId", "msg-unbekannt"}});
            add(who, "set_session_group", {{"id", other}, {"group", "GEHEIM-GRUPPE"}});
            add(who, "set_window_group", {{"windowId", 12}, {"group", "G"}});
            add(who, "rename_group", {{"from", "G"}, {"to", "H"}});
            add(who, "move_group", {{"name", "H"}, {"direction", "up"}});
            add(who, "attach_controller", {{"id", other}});
            add(who, "set_agent_inbox", {{"kind", "claude-code"}, {"address", "/nicht/da"}, {"sessionId", other}});
            add(who, "set_agent_session", {{"ref", "GEHEIM-REF"}, {"sessionId", other}});
            add(who, "needs_attention", {{"sessionId", other}, {"text", "GEHEIM-SEQ-5"}});
            add(who, "clear_attention", {{"sessionId", other}});
            add(who, "set_activity", {{"sessionId", other}, {"state", "busy"}});
            // Dieselben ohne Argument: auf die eigene Sitzung.
            add(who, "set_agent_session", {{"ref", "GEHEIM-REF"}, {"model", "m"}});
            add(who, "needs_attention", {{"text", "GEHEIM-SEQ-8"}});
            add(who, "clear_attention");
            add(who, "set_activity", {{"state", "idle"}});
            add(who, "subscribe_events", {{"sources", QJsonArray{other}}});
            add(who, "list_subscriptions");
            add(who, "post_event", {{"kind", "info"}, {"text", "GEHEIM-SEQ-6"}});
            add(who, "wait_for_events", {{"afterSeq", 0}, {"timeoutMs", 50}});
            add(who, "wait_for_events", {{"afterSeq", 0}, {"timeoutMs", 50}}, true);
            add(who, "await_events", {{"afterSeq", 0}}, true);
            add(who, "unsubscribe_events");
            add(who, "set_theme", {{"mode", 2}});
            add(who, "rename_window", {{"windowId", 10}, {"name", "GEHEIM-TITEL"}});
            add(who, "focus_session", {{"id", x}});
            add(who, "focus_window", {{"windowId", 11}});
            add(who, "focus_pane", {{"paneId", 120}});
            add(who, "zoom_pane", {{"paneId", 110}});
            // QTMUX-213: Was der Coordinator anlegt, bekommt sonst schon beim Mitschreiben eine Rolle, die
            // einzige gewollte Wirkung (geprüft in `tst_mcpenforce`). Ohne sie bleibt alles gleich.
            add(who, "split_pane", {{"orientation", "h"}, {"withoutRole", true}});
            add(who, "new_window", {{"focus", false}, {"withoutRole", true}});
            add(who, "create_session", {{"type", "serial"}, {"port", "qtmux-test-kein-port"}, {"baud", 9600}, {"withoutRole", true}});
            add(who, "connect_profile", {{"name", "gibt-es-nicht"}, {"withoutRole", true}});
            add(who, "assign_session", {{"id", other}, {"paneId", 120}});
        }
        // Posteingang: w1 stellt ihn, c schickt, w1 holt das Ergebnis (unten über tasks/get).
        add(w1, "await_message", {}, true);
        add(c, "send_message", {{"id", w1}, {"text", "GEHEIM-SEQ-7"}});
        // Zuletzt, was schließt: ein Pane, ein Window, eine Sitzung, dann die Liste.
        add(w1, "close_pane", {{"paneId", 999}});
        add(w1, "close_window", {{"windowId", 12}});
        add(w1, "close_session", {{"id", x}});
        add(c, "close_session", {{"id", 99}});
        add(f, "list_sessions");

        QTextStream out(stdout);
        QSet<QString> called;
        QString inboxTask;
        const QMap<QString, QStringList> vol = volatileFields();
        for (const Step &st : seq) {
            g_seqCaller = st.caller;
            called.insert(st.tool);
            int status = 0;
            QJsonObject body;
            if (st.modern) {
                body = httpBody(postModern(port, QStringLiteral("tools/call"),
                                           QJsonObject{{"name", st.tool}, {"arguments", st.args}}, st.tool), &status);
                // Ein Task: sein Ergebnis gehört zur Antwort (kurze Frist, sonst „offen“).
                const QString taskId = body.value("result").toObject().value("taskId").toString();
                if (st.tool == QLatin1String("await_message")) inboxTask = taskId;
                if (!taskId.isEmpty() && st.tool != QLatin1String("await_message")) {
                    QJsonObject got;
                    for (int n = 0; n < 20; ++n) {
                        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
                        got = httpBody(postModern(port, QStringLiteral("tasks/get"), QJsonObject{{"taskId", taskId}}, taskId));
                        got = scrubValue(got, vol.value(st.tool)).toObject();
                        if (got.value("result").toObject().value("status").toString() != QLatin1String("working")) break;
                    }
                    body.insert("taskGet", got);
                }
            } else {
                const QJsonObject o{{"jsonrpc", "2.0"}, {"id", 1}, {"method", "tools/call"},
                                    {"params", QJsonObject{{"name", st.tool}, {"arguments", st.args}}}};
                body = httpBody(postRaw(port, QJsonDocument(o).toJson(QJsonDocument::Compact)), &status);
            }
            const QJsonValue scrubbed = scrubValue(body, vol.value(st.tool));
            out << QJsonDocument(QJsonObject{{"caller", st.caller}, {"tool", st.tool}, {"modern", st.modern},
                                             {"status", status}, {"body", scrubbed}})
                       .toJson(QJsonDocument::Compact)
                << '\n';
        }
        // Ergebnis des Posteingangs: die Nachricht von c an w1 (als verglichene Antwortzeile).
        g_seqCaller = w1;
        QJsonObject inbox;
        for (int n = 0; n < 20 && !inboxTask.isEmpty(); ++n) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            inbox = httpBody(postModern(port, QStringLiteral("tasks/get"), QJsonObject{{"taskId", inboxTask}}, inboxTask));
            if (inbox.value("result").toObject().value("status").toString() != QLatin1String("working")) break;
        }
        out << QJsonDocument(QJsonObject{{"caller", w1}, {"tool", "await_message:tasks/get"},
                                         {"body", scrubValue(inbox, vol.value(QStringLiteral("await_message")))}})
                   .toJson(QJsonDocument::Compact)
            << '\n';
        out << "#INBOXTASKS " << (inboxTask.isEmpty() ? 0 : 1) << '\n';

        // Abgleich gegen tools/list beider Fassungen: jedes Werkzeug kommt vor oder ist begründet ausgenommen.
        QStringList listed;
        for (const QJsonValue &t : httpBody(postRaw(port, R"({"jsonrpc":"2.0","id":1,"method":"tools/list","params":{}})"))
                                       .value("result").toObject().value("tools").toArray())
            listed.append(t.toObject().value("name").toString());
        for (const QJsonValue &t : httpBody(postModern(port, QStringLiteral("tools/list"), {}))
                                       .value("result").toObject().value("tools").toArray())
            if (!listed.contains(t.toObject().value("name").toString())) listed.append(t.toObject().value("name").toString());
        QStringList missing, stale;
        const QMap<QString, QString> exc = sequenceExceptions();
        for (const QString &t : listed)
            if (!called.contains(t) && !exc.contains(t)) missing.append(t);
        for (auto it = exc.cbegin(); it != exc.cend(); ++it)
            if (!listed.contains(it.key())) stale.append(it.key());
        out << "#TOOLS " << listed.size() << ' ' << (missing.isEmpty() ? QStringLiteral("-") : missing.join(','))
            << ' ' << (stale.isEmpty() ? QStringLiteral("-") : stale.join(',')) << '\n';

        rig.mcp.stop();
        const QByteArray audit = rig.auditText();
        int denied = 0;
        for (const roleaudit::Entry &e : rig.store.audit().recent())
            if (e.kind == roleaudit::Entry::Kind::Denied) denied += e.count;
        out << "#STATS " << denied << ' ' << rig.store.audit().evaluatedCalls() << ' '
            << (audit.contains("GEHEIM") ? 1 : 0) << '\n';
        out.flush();
        flushAll();
        return 0;
    }

private:
    /// Lässt den Server selbst einen freien Port wählen (Port 0) und übernimmt den gewählten:
    /// kein Proben mit Freigeben und Neu-Lauschen, also kein Wettlauf um den Port (N9). Über die
    /// Test-Naht gesetzt (friend), damit keine Einstellung `mcp/port` geschrieben wird.
    static bool listenOnFreePort(McpServer &mcp, QString *why)
    {
        mcp.m_port = 0;
        if (!mcp.start() || !mcp.m_server) {
            *why = mcp.m_lastError.isEmpty() ? QStringLiteral("start() gescheitert") : mcp.m_lastError;
            return false;
        }
        mcp.m_port = mcp.m_server->serverPort();
        return mcp.m_port > 0;
    }

    /// Startet die Folge in einem frischen Kindprozess. Jeder Fehlschlag ist lesbar: `diag`
    /// nennt Exit-Code, Exit-Status, `QProcess::error()`, Dauer und das Ende von stderr und
    /// stdout (N9).
    SeqResult childRun(const char *mode)
    {
        QProcess p;
        p.setProcessChannelMode(QProcess::SeparateChannels);
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        // Unter Windows schreibt Qt Warnungen und qFatal ohne Konsole sonst nur in den
        // Debugger-Kanal (OutputDebugString); so landen sie auf stderr und in `diag`.
        env.insert(QStringLiteral("QT_FORCE_STDERR_LOGGING"), QStringLiteral("1"));
        p.setProcessEnvironment(env);
        QElapsedTimer clock;
        clock.start();
        p.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--role-sequence"), QString::fromLatin1(mode)});
        const bool finished = p.waitForFinished(60'000);
        if (!finished) {
            p.kill();
            p.waitForFinished(5'000);
        }
        const QByteArray out = p.readAllStandardOutput(), err = p.readAllStandardError();
        SeqResult r = parseChildOutput(out);
        const bool ok = finished && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
        r.diag = QStringLiteral("Kindprozess „%1“: %2, Exit-Code %3, Exit-Status %4, Fehler %5 (%6), %7 ms\n"
                                "stderr (Ende): %8\nstdout (Ende): %9")
                     .arg(QString::fromLatin1(mode), finished ? QStringLiteral("beendet") : QStringLiteral("ZEITABLAUF nach 60 s"))
                     .arg(p.exitCode())
                     .arg(p.exitStatus() == QProcess::NormalExit ? QStringLiteral("normal") : QStringLiteral("abgestürzt"))
                     .arg(int(p.error()))
                     .arg(p.errorString())
                     .arg(clock.elapsed())
                     .arg(QString::fromUtf8(tail(err, 4096)), QString::fromUtf8(tail(out, 2048)));
        if (!ok) {
            r.denied = -1;   // gilt als nicht gelaufen
            r.answers.clear();
        }
        return r;
    }

    // --- Helfer für die HTTP-Leitung (Abzweige vor callTool) ---
    quint16 m_port = 0;
    int m_caller = -1;

    QByteArray rawPost(const QByteArray &body, const QList<QPair<QByteArray, QByteArray>> &headers = {})
    {
        return postRaw(m_port, body, headers);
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

    /// N9: Die Ausgabe des Kindes zerfällt mit `\r\n` (Windows, Textmodus) genau wie mit `\n`.
    /// Ohne das Entfernen des CR endete jede letzte Angabe einer Zeile auf '\r'.
    void childOutputIgnoresCarriageReturns()
    {
        const QByteArray lf = "{\"a\":1}\n{\"b\":2}\n#INBOXTASKS 1\n#TOOLS 47 - -\n#STATS 59 110 0\n";
        QByteArray crlf = lf;
        crlf.replace("\n", "\r\n");
        const SeqResult a = parseChildOutput(lf), b = parseChildOutput(crlf);
        QCOMPARE(b.stale, QStringLiteral("-"));
        QCOMPARE(b.missing, QStringLiteral("-"));
        QCOMPARE(b.answers, a.answers);
        QCOMPARE(b.answers, QByteArray("{\"a\":1}\n{\"b\":2}\n"));
        QCOMPARE(b.listed, 47);
        QCOMPARE(b.inboxTasks, 1);
        QCOMPARE(b.denied, 59);
        QCOMPARE(b.evaluated, quint64(110));
        QCOMPARE(b.leak, false);
        // Der Vergleich nennt den ersten abweichenden Schritt, gekürzt.
        QVERIFY(firstDifference(a.answers, b.answers).isEmpty());
        const QString d = firstDifference("x\ny\n", "x\n" + QByteArray(5000, 'z') + "\n", 100);
        QVERIFY2(d.contains(QStringLiteral("Schritt 1")), qPrintable(d));
        QVERIFY2(d.size() < 400, qPrintable(QString::number(d.size())));
    }

    /// N9: Scheitert das Kind, steht der Grund in der Meldung: Exit-Code, Status, stderr. Ein
    /// qFatal des Kindes kommt auf stderr an (unter Windows sonst nur im Debugger-Kanal).
    void childFailuresAreReadable()
    {
        const SeqResult f = childRun("selftest-fail");
        QCOMPARE(f.denied, -1);
        QVERIFY2(f.diag.contains(QStringLiteral("Exit-Code 3")), qPrintable(f.diag));
        QVERIFY2(f.diag.contains(QStringLiteral("absichtlicher Fehlschlag")), qPrintable(f.diag));
        QVERIFY2(f.diag.contains(QStringLiteral(" ms")), qPrintable(f.diag));
        const SeqResult q = childRun("selftest-fatal");
        QCOMPARE(q.denied, -1);
        QVERIFY2(q.diag.contains(QStringLiteral("absichtlicher qFatal")), qPrintable(q.diag));
#if !defined(Q_OS_WIN)
        // Unter Windows beendet Qt einen qFatal über TerminateProcess, nicht über abort():
        // dort kommt nur die Meldung selbst an (oben geprüft), kein SIGABRT.
        QVERIFY2(q.diag.contains(QStringLiteral("Abbruch (SIGABRT)")), qPrintable(q.diag));
#endif
    }

    /// 🔑 Der Kern dieser Tranche: dieselbe Folge über alle Werkzeuge, einmal mit Bestand und
    /// abgeschalteter Prüfung, einmal mit Bestand und Protokollmodus, ergibt byteweise gleiche
    /// Antworten. Ein dritter Lauf ohne Bestand belegt „kein Aufwand ohne Bestand“. Vor dem
    /// Vergleich zwei gleiche Läufe: Was dort wechselt, steht in `volatileFields`, sonst ist der
    /// Vergleich nicht deterministisch (N6).
    void sameAnswersWithAndWithoutDenials()
    {
        const SeqResult off = childRun("off");
        const SeqResult log = childRun("log");
        const SeqResult log2 = childRun("log");
        const SeqResult empty = childRun("empty");
        const SeqResult enforceEmpty = childRun("enforce-empty");
        for (const SeqResult *r : {&off, &log, &log2, &empty, &enforceEmpty})
            QVERIFY2(!r->answers.isEmpty() && r->denied >= 0, qPrintable(QStringLiteral("Kindprozess lief nicht. ") + r->diag));
        // Alle Werkzeuge beider Fassungen kommen vor; keine veraltete Ausnahme.
        QVERIFY2(log.listed >= 47, qPrintable(QString::number(log.listed) + QLatin1Char('\n') + log.diag));
        QVERIFY2(log.missing == QLatin1String("-"),
                 qPrintable(QStringLiteral("fehlt in der Folge: [") + log.missing + QStringLiteral("] hex ")
                            + QString::fromLatin1(log.missing.toUtf8().toHex())));
        QVERIFY2(log.stale == QLatin1String("-"),
                 qPrintable(QStringLiteral("veraltete Ausnahme: [") + log.stale + QStringLiteral("] hex ")
                            + QString::fromLatin1(log.stale.toUtf8().toHex())));
        QCOMPARE(log.inboxTasks, off.inboxTasks);
        // Ohne Bestand und bei abgeschalteter Prüfung: nichts beurteilt.
        QCOMPARE(empty.denied, 0);
        QCOMPARE(empty.evaluated, quint64(0));
        QCOMPARE(off.denied, 0);
        QCOMPARE(off.evaluated, quint64(0));
        QVERIFY2(log.denied >= 50, qPrintable(QString::number(log.denied)));
        QVERIFY(log.evaluated >= 100);
        QVERIFY2(!log.leak, "Inhalt im Protokoll");
        // Bei einer Abweichung nur der erste abweichende Schritt, gekürzt (N9).
        const QString nondet = firstDifference(log.answers, log2.answers);
        QVERIFY2(nondet.isEmpty(), qPrintable(QStringLiteral("zwei gleiche Läufe weichen ab: ") + nondet));
        const QString changed = firstDifference(off.answers, log.answers);
        QVERIFY2(changed.isEmpty(), qPrintable(QStringLiteral("der Protokollmodus ändert eine Antwort: ") + changed));
        // Teil 5: ohne Bestand ändert auch „durchsetzen“ samt „ablehnen“ keine Antwort.
        const QString enforced = firstDifference(empty.answers, enforceEmpty.answers);
        QVERIFY2(enforced.isEmpty(), qPrintable(QStringLiteral("durchsetzen ohne Bestand ändert eine Antwort: ") + enforced));
        QCOMPARE(enforceEmpty.evaluated, quint64(0));
        QVERIFY(log.answers.contains("\"tool\":\"send_text\""));
        QVERIFY(log.answers.contains("\"modern\":true"));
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
        // D12: Was der Test beweist: Die Beurteilung im Protokollmodus kostet je Aufruf höchstens
        // das Dreifache des Aufrufs dazu (Verhältnis der Bestwerte unter 4; gemessen 2026-12-22 auf
        // macOS: Debug 2,4, Release 1,6, auch bei einer Last von 24), und sie liegt
        // nicht um Größenordnungen daneben (Obergrenze 25 ms Unterschied, nur gegen grobe Fehler).
        // Keine feste Zeitgrenze: Die Durchgänge wechseln ab (die Reihenfolge je Runde), und je
        // Seite zählt der beste Durchgang. Last kann einen Durchgang nur verlängern, nie
        // verkürzen; der Median war unter Last zweigeteilt (1,15 oder 2,04 ms mit, 0,48 ohne).
        constexpr int kRounds = 25;
        constexpr int kCalls = 10;
        auto time = [&rig](bool withStore) {
            rig.mcp.m_storeForTest = &rig.store;
            rig.store.setCheckMode(withStore ? roleaudit::Mode::Log : roleaudit::Mode::Off);
            QElapsedTimer t;
            t.start();
            for (int i = 0; i < kCalls; ++i) rig.call(QStringLiteral("list_sessions"), {});
            return double(t.nsecsElapsed()) / kCalls / 1e6;
        };
        auto best = [](const QList<double> &v) { return *std::min_element(v.cbegin(), v.cend()); };
        QList<double> offs;
        QList<double> ons;
        time(false);   // aufwärmen
        time(true);
        for (int r = 0; r < kRounds; ++r) {
            if (r % 2) { ons << time(true); offs << time(false); }
            else { offs << time(false); ons << time(true); }
        }
        const double off = best(offs);
        const double on = best(ons);
        qInfo("list_sessions mit 44 Sitzungen (bester aus %d Durchgängen): %.3f ms ohne, %.3f ms mit Beurteilung",
              kRounds, off, on);
        QVERIFY2(on < 4.0 * off, qPrintable(QStringLiteral("%1 ms gegen %2 ms").arg(on).arg(off)));
        QVERIFY2(on - off < 25.0, qPrintable(QStringLiteral("%1 ms mehr je Aufruf").arg(on - off)));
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
        rig.mcp.m_callerResolverForTest = [this](const QTcpSocket *) { return m_caller; };
        rig.mcp.m_ownerCheckForTest = [this](const QTcpSocket *, int owner) { return owner == m_caller; };
        QString why;
        QVERIFY2(listenOnFreePort(rig.mcp, &why), qPrintable(why));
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

    /// N7: `list_team` und `whoami` sagen mit `running` ausdrücklich, ob eine Sitzung gerade
    /// läuft; eine Zugehörigkeit ohne laufende Sitzung bleibt sichtbar, mit `sessionId` -1.
    void teamMarksSessionsThatAreNotRunning()
    {
        Rig rig(true);
        hierarchy::Hierarchy h = rig.store.hierarchy();
        const QString gone = QStringLiteral("d0000000-0000-4000-8000-000000000009");
        QVERIFY(h.setMembership({gone, {hierarchy::NodeKind::Project, "P1"}, hierarchy::Role::Coordinator, {}}));
        rig.store.replace(h);
        rig.setCaller(rig.ids.value("a1000000-0000-4000-8000-000000000002"));
        const QJsonArray team = QJsonDocument::fromJson(rig.call(QStringLiteral("list_team"), {}).toUtf8()).array();
        bool sawGone = false, sawLive = false;
        for (const QJsonValue &v : team) {
            const QJsonObject e = v.toObject();
            QVERIFY2(e.contains("running"), "running fehlt");
            if (e.value("uid").toString() == gone) {
                sawGone = true;
                QCOMPARE(e.value("running").toBool(true), false);
                QCOMPARE(e.value("sessionId").toInt(), -1);
            } else {
                sawLive = true;
                QCOMPARE(e.value("running").toBool(false), true);
                QVERIFY(e.value("sessionId").toInt() > 0);
            }
        }
        QVERIFY(sawGone && sawLive);
        const QJsonObject me = rig.callJson(QStringLiteral("whoami"), {});
        QCOMPARE(me.value("running").toBool(false), true);
        bool goneReport = false;
        for (const QJsonValue &v : me.value("superior").toObject().value("sessions").toArray()) {
            const QJsonObject e = v.toObject();
            QVERIFY2(e.contains("running"), "running fehlt in superior.sessions");
            if (e.value("uid").toString() == gone) {
                goneReport = true;
                QCOMPARE(e.value("running").toBool(true), false);
                QCOMPARE(e.value("sessionId").toInt(), -1);
            }
        }
        QVERIFY2(goneReport, "der nicht laufende zweite Coordinator steht nicht unter superior.sessions");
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
        // „durchsetzen“ protokolliert wie „protokollieren“ und lehnt seit Stufe 4, Teil 5 wirklich ab.
        rig.store.setCheckMode(roleaudit::Mode::Enforce);
        bool err = false;
        rig.call(QStringLiteral("read_screen"), {{"id", rig.ids.value("a2000000-0000-4000-8000-000000000003")}}, &err);
        QVERIFY(err);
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

namespace {

/// Ein Abbruch (abort, qFatal) meldet sich auf stderr, bevor der Prozess endet. Nur
/// async-signal-sichere Aufrufe; danach die Vorgabe-Behandlung.
extern "C" void onAbort(int sig)
{
    static const char msg[] = "\ntst_mcproleaudit: Abbruch (SIGABRT)\n";
#if defined(Q_OS_WIN)
    _write(2, msg, unsigned(sizeof msg - 1));
#else
    (void)!::write(2, msg, sizeof msg - 1);
#endif
    std::signal(sig, SIG_DFL);
    std::raise(sig);
}

}  // namespace

int main(int argc, char **argv)
{
    // N9: Unter Windows kam ein Fehlschlag dieses Tests ohne jede Ausgabe an. Darum: Ausgabe
    // ungepuffert, eine erste Zeile sofort (fehlt selbst sie, ging die Ausgabe außerhalb des
    // Prozesses verloren), Abbruch mit Meldung, kein Fehlerdialog, Leeren vor jedem Ende.
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    std::signal(SIGABRT, onAbort);
#if defined(Q_OS_WIN)
    // Kein Dialog, der den Lauf bis zur Frist anhält: QTest unterdrückt ihn nur in qExec, der
    // Kindprozess läuft ohne. Meldungen der C-Laufzeit gehen nach stderr.
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
#endif
    // Kindprozess für sameAnswersWithAndWithoutDenials: nur die Folge, dann Ende.
    for (int i = 1; i + 1 < argc; ++i) {
        if (qstrcmp(argv[i], "--role-sequence") == 0) {
#if defined(Q_OS_WIN)
            // Binär: im Textmodus würde jede Zeile zu \r\n (Zerlegen im Elternprozess, N9).
            _setmode(_fileno(stdout), _O_BINARY);
#endif
            QCoreApplication app(argc, argv);
            QStandardPaths::setTestModeEnabled(true);
            QCoreApplication::setOrganizationName(QStringLiteral("QTmux"));
            QCoreApplication::setApplicationName(QStringLiteral("QTmuxMcpRoleAuditSeq"));
            QSettings().clear();
            const int rc = qtmux::TestMcpRoleAudit::runSequence(QByteArray(argv[i + 1]));
            qtmux::flushAll();
            return rc;
        }
    }
    std::fprintf(stderr, "tst_mcproleaudit: Start (Elternprozess)\n");
    QCoreApplication app(argc, argv);
    qtmux::TestMcpRoleAudit t;
    const int rc = QTest::qExec(&t, argc, argv);
    std::fprintf(stderr, "tst_mcproleaudit: Ende, Rückgabe %d\n", rc);
    qtmux::flushAll();
    return rc;
}

#include "tst_mcproleaudit.moc"
