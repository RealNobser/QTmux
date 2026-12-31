#pragma once

#include <QObject>
#include <QHash>
#include <QSet>
#include <QList>
#include <QByteArray>
#include <QJsonValue>
#include <QPointer>
#include <qqmlintegration.h>

#include <functional>

#include "SessionModel.h"   // vollständiger Typ für Q_PROPERTY(SessionModel*)
#include "WindowModel.h"    // vollständiger Typ für Q_PROPERTY(WindowModel*)
#include "ProcessInfo.h"
#include "TaskStore.h"
#include "HierarchyStore.h"
#include "TaskBookStore.h"
#include "AgentEventHub.h"
#include "RoleEnforce.h"

class QTcpServer;
class QTcpSocket;
class QTimer;
class QJsonObject;

namespace qtmux {

/// Eingebetteter MCP-Server (Model Context Protocol) über HTTP/JSON-RPC 2.0 —
/// ein externer Agent kann QTmux fernsteuern, inkl. einzelner Sessions (auflisten,
/// erstellen, schließen, Eingaben senden, Schirm lesen).
///
/// Bindet **standardmäßig an 127.0.0.1**; nur lokale Prozesse kommen dann heran, und
/// die Prozessgrenze IST die Zugriffskontrolle. Wer ihn ins Netz öffnet
/// (Einstellung `mcp/bindAddress` bzw. `QTMUX_MCP_BIND`, QTMUX-127), bekommt
/// zwingend eine Token-Pflicht dazu: `send_text` ist faktisch Befehlsausführung
/// unter der UID dieses Prozesses. Regeln dazu Gui-frei in `McpAccess.h`.
///
/// Transport: MCP "Streamable HTTP" (POST /mcp mit JSON-RPC; Antwort als application/json).
/// Läuft im GUI-Thread → Session-Aufrufe sind thread-sicher.
///
/// Zwei Protokollfassungen nebeneinander (QTMUX-162, Regeln in `McpHttp.h`): Clients,
/// die mit `initialize` verbinden, bekommen das alte Verhalten unverändert; Anfragen der
/// Revision 2026-07-28 werden zustandslos bedient, samt Tasks-Erweiterung
/// (`await_events`, `await_message`, `tasks/get|cancel|update`, Speicher `TaskStore`).
class McpServer : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(qtmux::SessionModel *sessions READ sessions WRITE setSessions NOTIFY sessionsChanged)
    Q_PROPERTY(qtmux::WindowModel *windows READ windows WRITE setWindows NOTIFY windowsChanged)
    Q_PROPERTY(int port READ port WRITE setPort NOTIFY portChanged)
    Q_PROPERTY(bool listening READ listening NOTIFY listeningChanged)
    // --- Netzzugang (QTMUX-127) ---
    /// Konfigurierte Bind-Adresse als Text (leer = 127.0.0.1). Schreiben persistiert.
    Q_PROPERTY(QString bindAddress READ bindAddress WRITE setBindAddress NOTIFY bindChanged)
    /// Effektive Adresse, an die zuletzt gebunden wurde bzw. gebunden würde.
    Q_PROPERTY(QString effectiveBindAddress READ effectiveBindAddress NOTIFY bindChanged)
    /// true, sobald die Bindung NICHT mehr Loopback ist (dann gilt Token-Pflicht).
    Q_PROPERTY(bool networkAccess READ networkAccess NOTIFY bindChanged)
    Q_PROPERTY(bool authRequired READ authRequired NOTIFY bindChanged)
    /// Bindung kommt aus QTMUX_MCP_BIND — die Einstellung ist dann wirkungslos.
    Q_PROPERTY(bool bindFromEnvironment READ bindFromEnvironment NOTIFY bindChanged)
    /// Zugriffs-Token (leer = keins). Schreiben persistiert nach `mcp/token`.
    Q_PROPERTY(QString token READ token WRITE setToken NOTIFY tokenChanged)
    Q_PROPERTY(bool tokenFromEnvironment READ tokenFromEnvironment NOTIFY tokenChanged)
    /// Grund, warum der letzte start() scheiterte (leer = kein Fehler).
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
public:
    explicit McpServer(QObject *parent = nullptr);
    ~McpServer() override;

    SessionModel *sessions() const { return m_sessions; }
    void setSessions(SessionModel *m);
    WindowModel *windows() const { return m_windows; }
    void setWindows(WindowModel *m) { if (m_windows == m) return; m_windows = m; emit windowsChanged(); }
    int port() const { return m_port; }
    void setPort(int p);
    bool listening() const;

    /// Vorgabe-Port: `QTMUX_MCP_PORT` > Einstellung `mcp/port` > 7345. So lässt sich
    /// eine zweite Instanz zum Testen auf einem eigenen Port starten, ohne die
    /// produktive zu stören (s. auch `QTMUX_PROFILE` für getrennte Einstellungen).
    static int defaultPort();

    // --- Netzzugang (QTMUX-127) ---
    QString bindAddress() const { return m_bindAddress; }
    void setBindAddress(const QString &a);
    QString effectiveBindAddress() const;
    bool networkAccess() const;
    bool authRequired() const { return networkAccess(); }
    bool bindFromEnvironment() const;
    QString token() const;
    void setToken(const QString &t);
    bool tokenFromEnvironment() const;
    QString lastError() const { return m_lastError; }

    /// Erzeugt ein neues Zugriffs-Token, speichert es und meldet es zurück (die
    /// Oberfläche zeigt es an — ins Log gehört es nicht).
    Q_INVOKABLE QString generateToken();
    /// Komfortweg für den Schalter „Im Netzwerk erreichbar": true bindet an 0.0.0.0
    /// (und erzeugt dabei ein Token, falls keins existiert), false zurück auf
    /// 127.0.0.1. Eine bereits eingetragene, konkrete LAN-Adresse bleibt erhalten.
    Q_INVOKABLE void setNetworkAccess(bool on);

    Q_INVOKABLE bool start();
    Q_INVOKABLE void stop();

    /// Liest den Port erneut aus Umgebung/Einstellung (nach Reset/Import, Stufe 6) —
    /// wie Theme::reload() ohne erneutes Persistieren. Lief der Server, wird er auf
    /// dem neuen Port neu gebunden; sonst bliebe die Anzeige stehen und der Server
    /// hörte weiter auf dem alten Port.
    Q_INVOKABLE void reloadPort();
    /// Dasselbe für Bind-Adresse und Token (nach Reset/Import).
    Q_INVOKABLE void reloadNetworkConfig();

    /// Ergebnis-Brücke für die Layout-/Profil-Signale (QTMUX-29): Der QML-Handler
    /// eines *Requested-Signals läuft SYNCHRON (gleicher Thread, Direct-Connection)
    /// und meldet sein Ergebnis hierüber zurück — nach dem `emit` liest callTool es
    /// aus. `text` ist je nach Tool eine Session-ID, ein Layout-JSON oder eine
    /// Fehlermeldung. Ruft kein Handler an (Signal unverbunden), bleibt die Brücke
    /// leer und das Tool meldet einen Fehler statt zu hängen.
    Q_INVOKABLE void provideResult(bool ok, const QString &text);

signals:
    void sessionsChanged();
    void windowsChanged();
    void portChanged();
    void listeningChanged();
    void bindChanged();
    void tokenChanged();
    void lastErrorChanged();
    /// Vom MCP angeforderter Fokuswechsel auf eine Sidebar-Zeile (QML setzt currentRow).
    /// Nur noch `focus_session` — das Anlegen fokussiert NICHT (s. sessionCreated).
    void focusRequested(int row);
    /// create_session hat die Session `row` angelegt. QML packt sie in ein eigenes
    /// Window (Tab); aktiviert wird es NUR bei `focus == true`. Vorgabe ist false:
    /// Ein Agent, der im Hintergrund eine Session anlegt, darf dem tippenden Menschen
    /// den Fokus nicht wegziehen — sonst landen dessen Tastendrücke in der neuen
    /// Session (Owner-Vorgabe 2026-09-28).
    void sessionCreated(int row, bool focus);
    /// Vom MCP angeforderter Theme-Wechsel (0=System, 1=Hell, 2=Dunkel).
    void setThemeRequested(int mode);
    // --- Layout-/Profil-Steuerung (QTMUX-29). Handler antworten via provideResult. ---
    /// Layout-Baum als JSON liefern (Blatt: paneId/sessionId/active; Split: orientation/children).
    /// windowId < 0 = aktives Window (QTMUX-83, Stufe 4).
    void layoutRequested(int windowId);
    // --- Window-Steuerung (QTMUX-83, Stufe 4). Handler antworten via provideResult. ---
    /// Alle Windows (Tabs) als JSON-Array liefern.
    void listWindowsRequested();
    /// Ein Window aktivieren (das ganze Layout umschalten).
    void focusWindowRequested(int windowId);
    /// Ein Window umbenennen (leerer Name = automatischer Titel).
    void renameWindowRequested(int windowId, const QString &name);
    /// Ein Window samt seiner Sessions schließen.
    void closeWindowRequested(int windowId);
    /// Ein neues Window (mit einer Shell) anlegen; aktivieren nur bei `focus`.
    void newWindowRequested(bool focus);
    /// Aktives Pane teilen ("h" = nebeneinander, "v" = untereinander). Das neue Pane
    /// wird nur bei `focus` aktiv, sonst behält das bisherige den Tastaturfokus.
    void splitPaneRequested(const QString &orientation, bool focus);
    /// Pane schließen (paneId < 0 = aktives Pane). Schließt wie die GUI auch die Session.
    void closePaneRequested(int paneId);
    /// Ein bestehendes Pane fokussieren/aktiv setzen (nur Fokuswechsel, kein Laden).
    void focusPaneRequested(int paneId);
    /// Pane maximieren/„zoomen" (paneId >= 0) bzw. Zoom aufheben (paneId < 0).
    void zoomPaneRequested(int paneId);
    /// Session (Sidebar-Zeile `row`) in ein Pane laden (paneId < 0 = aktives Pane).
    void assignPaneRequested(int row, int paneId);
    /// Verbindungsprofil per Name verbinden (Vault-Auflösung passiert im QML-Weg).
    /// Das neue Window wird nur bei `focus` aktiviert.
    void connectProfileRequested(const QString &name, bool focus);

private:
    friend class TestMcpFocus;   // tests/tst_mcpfocus.cpp ruft callTool direkt
    friend class TestMcpMessage; // tests/tst_mcpmessage.cpp: callTool + Aufrufer-Session
    friend class TestMcpHttp;    // tests/tst_mcphttp.cpp: über die HTTP-Leitung
    friend class TestMcpRoleAudit; // tests/tst_mcproleaudit.cpp: Rechte-Regel im Protokollmodus
    friend class TestRoleBriefServer; // tests/tst_rolebriefserver.cpp: Rollenbrief, Wege 1 bis 3
    friend class TestMcpTaskBook;  // tests/tst_mcptaskbook.cpp: Auftragsbuch über MCP (QTMUX-169)
    friend class TestMcpEnforce;   // tests/tst_mcpenforce.cpp: Rechte-Regel durchsetzen (QTMUX-169)

    void onReadyRead(QTcpSocket *sock);
    void sendHttpJson(QTcpSocket *sock, const QByteArray &json, int status = 200,
                      const QByteArray &extraHeaders = {});
    /// Ermittelt aus dem verbindenden Client-Prozess (TCP-Port → PID → Vorfahrenkette)
    /// die QTmux-Session, in deren Shell der Client läuft (sonst -1).
    /// 🔑 Nur für **lokale** Peers: Die Heuristik sucht einen Prozess, dessen Socket
    /// `clientPort` belegt — bei einer Verbindung aus dem Netz gibt es den hier gar
    /// nicht, ein zufällig passender lokaler Port ergäbe eine falsche Zuordnung
    /// (QTMUX-127). Deshalb geht der Socket mit, nicht nur die Portnummer.
    /// Wer ruft? `sessionId` ist -1 für einen Aufrufer außerhalb jeder Session.
    enum class Trace {
        Known,          ///< festgestellt (oder aus dem Netz)
        Unidentified,   ///< verbunden, aber kein Prozess dazu zu finden (etwa der eines anderen Benutzers)
        Lost            ///< lässt sich nicht mehr feststellen: wird nicht bedient
    };
    struct CallerLookup {
        int sessionId = -1;
        Trace trace = Trace::Known;
    };
    CallerLookup lookUpClient(const QTcpSocket *sock) const;

    // JSON-RPC / MCP
    QJsonObject handleRpc(const QJsonObject &req, bool &isNotification);
    QJsonObject dispatchMethod(const QString &method, const QJsonObject &params,
                               bool &ok, QString &errMsg);
    QJsonObject callTool(const QString &name, const QJsonObject &args,
                         bool &isError, QString &text);
    /// Werkzeugliste. `modern` = Revision 2026-07-28: zusätzlich die Task-Werkzeuge, die
    /// der alte Weg nicht bedienen kann (dort bleibt die Liste bis auf begründete Zusätze
    /// gleich, Wächter in tst_mcphttp).
    QJsonObject toolsList(bool modern = false) const;

    // --- Revision 2026-07-28 (QTMUX-162) ---
    /// Bedient eine geprüfte Anfrage der neuen Fassung (classify() == Modern).
    void handleModern(QTcpSocket *sock, const QJsonObject &req);
    /// `brief`: Rollenbrief des Aufrufers (Tranche 5, Weg 1); leer = Antwort wie vorher.
    QJsonObject discoverResult(const QString &brief = {}) const;
    /// Ergebnis der neuen Fassung: `resultType` (sofern nicht gesetzt) und serverInfo in `_meta`.
    static QJsonObject modernResult(QJsonObject r);
    /// Werkzeug-Antwort (CallToolResult) als JSON-RPC-Antwort, je nach Fassung.
    static QByteArray toolResponse(const QJsonValue &id, const QString &text, bool isError, bool modern);
    /// tools/call eines Task-Werkzeugs. Antwortet selbst (Task oder Werkzeugfehler).
    void createTask(QTcpSocket *sock, const QJsonValue &id, const QString &name, const QJsonObject &args);
    /// tasks/get, tasks/cancel, tasks/update. Antwortet selbst.
    void handleTaskMethod(QTcpSocket *sock, const QJsonValue &id, const QString &method,
                          const QJsonObject &params);
    /// Darf dieser Anrufer den Task sehen? Gebundene Tasks: Client-Prozess im Prozessbaum
    /// der Besitzer-Session. Ungebundene: Kennung genügt (unerratbar).
    bool callerOwns(const QTcpSocket *sock, const TaskStore::Task &t) const;
    /// Treibt einen offenen Task voran, falls sein Ende schon feststeht (Ereignisse liegen
    /// vor, Nachrichten liegen im Puffer). Wird bei jeder Abfrage aufgerufen.
    void advanceTask(const QString &taskId);
    /// Schließt einen Posteingangs-Task mit diesen Nachrichten ab.
    void completeInbox(const QString &taskId, const QList<TaskStore::Message> &msgs);
    /// Takt für Puffer-Ablauf und Aufräumen (läuft nur, solange es etwas zu tun gibt).
    void ensureTaskTimer();
    void onTaskTimer();
    /// Puffer der Ziel-Session in Reihenfolge über den Direktweg leeren.
    void flushBuffered(int target, const QString &why);
    /// Namen aller Werkzeuge der neuen Fassung (einmal gebaut, die Liste ist fest).
    const QSet<QString> &knownToolNames() const;

    /// Ergebnis eines Direktwegs für send_message (Sitzungs-Socket, sonst Warteschlange).
    struct DirectDelivery {
        bool ok = false;
        QJsonObject fields;   ///< via, status, reason, note, ownerTyping, count
        QString error;        ///< bei !ok: Klartext für den Absender
    };
    /// Der Weg von send_message ohne Posteingangs-Task (Verhalten bis 1.10.1).
    DirectDelivery deliverDirect(Session *target, int targetId, const QString &body,
                                 const QString &from, int senderId);
    /// Ist in der Session kein Programm unter der Shell BELEGT? Dann geht keine Nachricht über die
    /// Eingabezeile: Steht dort nur die Shell, würde sie als Befehl ausgeführt. Das gilt auch, wenn es
    /// sich nicht feststellen lässt (`unclear`); eine abgelehnte Nachricht ist das kleinere Übel.
    static bool isBareShell(Session *target, bool *unclear = nullptr);
    /// Die Messung dazu; ein Test setzt hier das Unklare ein, das nur Windows kennt.
    static inline procinfo::Below (*s_below)(qint64) = &procinfo::below;
    // --- Rollen und Hierarchie (QTMUX-167, Stufe 2) ---
    /// Der Bestand: die Instanz der Anwendung (`HierarchyStore::instance()`), im Test die
    /// eigene (`m_storeForTest`). nullptr = keine Hierarchie bekannt.
    HierarchyStore *hierarchyStore() const;
    /// Rechte-Regel: beurteilt den Aufruf VOR der Ausführung und hält Ablehnungen fest. Im
    /// Protokollmodus ändert sie selbst NICHTS am Aufruf und an seiner Antwort (auch nicht bei einem
    /// Fehler der Beurteilung). Unter `enforce` (QTMUX-169, Teil 5) kommt das Urteil zurück;
    /// ist es eine Ablehnung, läuft das Werkzeug nicht. Aufgerufen am Anfang von callTool und
    /// an den Abzweigen davor (wait_for_events, await_events, await_message).
    roleenforce::Verdict auditCall(const QString &name, const QJsonObject &args);
    /// Gilt `enforce` mit Bestand, und ist der Aufrufer begrenzt (Sitzung mit Rolle)? Dann
    /// kürzt der Server Auflistungen und filtert Ereignisse.
    bool enforcingFor(const roleaccess::Caller &c) const;
    /// Unter `enforce`: Auflistungen auf das kürzen, was der Aufrufer sehen darf (F16), und
    /// Absender ohne Kennung nennen, die er nicht sehen darf. Ändert sonst nichts.
    void trimForRole(const QString &name, const roleaccess::Caller &c, QString &text) const;
    /// Eine Sitzung, die ein Coordinator anlegt, gehört sofort zu seinem Projekt, als Worker (F11);
    /// unter `log` wie unter `enforce` (QTMUX-213), bei `off` nicht. Scheitert das, nennt `text` den
    /// Grund; unter `enforce` ist die Sitzung dann wieder zu und der Aufruf ein Fehler.
    void adoptCreatedSession(const QString &name, const roleaccess::Caller &c, bool &isError, QString &text);
    /// Ereignisse, die der Abonnent sehen darf (unter `enforce` je Quelle gefiltert).
    QList<AgentEventHub::Event> visibleEventsFor(int subscriberSessionId, quint64 afterSeq) const;
    QJsonObject callToolBody(const QString &name, const QJsonObject &args, bool &isError, QString &text);
    /// Aufrufer im Sinn der Rechte-Regel (aus mcpaccess::resolveCaller über m_callerSessionId).
    roleaccess::Caller roleCaller(const QJsonObject &args) const;
    /// Rolle und Knoten einer Sitzung, Schlüssel wie in whoami: {role, node}.
    QJsonObject placementFields(const Session *s) const;

    /// Aufrufer-Session des Sockets (Test-Naht m_callerResolverForTest, sonst Heuristik).
    CallerLookup callerFor(const QTcpSocket *sock) const;
    /// Urteil über den Aufrufer selbst, vor jeder Regel über Rollen; eine Ablehnung steht im Protokoll
    /// (mit Aufbau, außer bei `off`). `Lost`: immer abgelehnt. `Unidentified`: nur unter `enforce` mit Aufbau.
    roleenforce::Verdict judgeTrace(const CallerLookup &who, const QString &tool);

    // --- Rollenbrief (Tranche 5) ---
    /// Gibt es überhaupt einen Bestand mit Zugehörigkeiten? Sonst kein Aufwand auf den Wegen.
    bool briefsPossible() const;
    /// Der Brief der Sitzung mit dieser Laufzeitnummer (leer = keiner: ohne Rolle, unbekannt).
    QString roleBriefFor(int sessionId) const;
    /// Laufende Nummer zu einer dauerhaften Kennung (-1 = läuft nicht).
    int liveSessionNumber(const QString &uid) const;
    /// Vermerkt eine Übergabe im Zustellstand (nichts, wenn der Brief leer ist).
    void noteBriefHandedOver(int sessionId, rolebrief::Way way, const QString &brief, const QString &via);
    /// GET /role-brief/<agent>: Weg 2. Antwortet selbst (200 Text bzw. 204).
    void sendRoleBrief(QTcpSocket *sock, const QString &agentId);
    /// Weg 3: Änderungen des Aufbaus gebündelt an die Betroffenen.
    void watchHierarchy();
    /// QTMUX-169: Benachrichtigungen des Auftragsbuchs zustellen, aus jeder Quelle.
    void watchTasks();
    TaskBookStore *m_watchedTasks = nullptr;
    void onHierarchyChanged();
    void deliverBriefChanges();
    /// Eine Nachricht von QTmux selbst: Posteingangs-Task, sonst Sitzungs-Socket, NIE die
    /// Eingabezeile. `via` = task | inbox; bei !ok der Grund in `detail`.
    struct SystemDelivery {
        bool ok = false;
        QString via;
        QString detail;
    };
    /// `hint`: Schlusszeile für den Empfänger (leer = die des Rollenbriefs).
    /// `inboxTimeoutMs`: Frist des Sitzungs-Sockets; der Weg ist synchron (N4).
    SystemDelivery deliverFromQtmux(Session *target, const QString &body, const QString &hint = {},
                                    int inboxTimeoutMs = 750);
    /// Weg 3, reine Team-Änderungen (N3): eine kurze Zeile, länger gebündelt.
    void deliverTeamNotices();

    // Inter-Agenten-Benachrichtigung: Long-Poll wait_for_events. Der Socket bleibt
    // offen, bis ein passendes Ereignis vorliegt oder der Timeout greift.
    void beginLongPoll(QTcpSocket *sock, const QJsonValue &rpcId, const QJsonObject &args,
                       bool modern = false);
    void onHubEvent();                       // ein Ereignis kam → wartende Polls prüfen
    void completePoll(int index);            // Poll[index] mit seinen Events beantworten
    void removePollsForSocket(QTcpSocket *sock);
    QJsonObject pollResult(int subscriberSessionId, quint64 afterSeq) const;
    /// Zahl der Abo-Quellen, die bislang je ein Ereignis gemeldet haben (QTMUX-30).
    int eventCapableSources(int subscriberSessionId) const;
    int subscriberSessionId(const QJsonObject &args) const;
    /// Rückgabe von subscriberSessionId, wenn `sessionId` dem erkannten Aufrufer widerspricht.
    static constexpr int kCallerConflict = -2;

    /// Status des Servers als JSON (Adresse, Port, ob ein Token verlangt wird) —
    /// Grundlage für den GET-Endpunkt UND das Tool `get_server_info`. Enthält das
    /// Token bewusst NICHT: Wer fragen darf, kennt es bereits.
    QJsonObject serverInfo() const;

    /// Prüft den `Authorization: Bearer`-Kopf, sofern die aktuelle Bindung ihn
    /// verlangt. Bei false wurde bereits mit 401 geantwortet und der Socket geschlossen.
    bool authorize(QTcpSocket *sock, const QByteArray &headerBlock);

    struct PendingPoll {
        QTcpSocket *sock = nullptr;
        QJsonValue  rpcId;
        int         subscriberSessionId = 0;
        quint64     afterSeq = 0;
        QTimer     *deadline = nullptr;
        bool        modern = false;   // Antwort nach Revision 2026-07-28
    };

    /// Setzt die Ergebnis-Brücke zurück, feuert `emitter` (synchroner QML-Handler)
    /// und liefert das via provideResult gemeldete Ergebnis in isError/text.
    template <typename Emit>
    void bridgedCall(Emit emitter, bool &isError, QString &text) {
        m_bridgeSet = false;
        m_bridgeOk = false;
        m_bridgeText.clear();
        emitter();
        if (!m_bridgeSet) {   // kein QML-Handler verbunden (z. B. headless)
            isError = true;
            text = QStringLiteral("UI nicht verbunden.");
            return;
        }
        isError = !m_bridgeOk;
        text = m_bridgeText;
    }

    QTcpServer *m_server = nullptr;
    SessionModel *m_sessions = nullptr;
    WindowModel *m_windows = nullptr;   // Window-Gruppen (QTMUX-83, Stufe 5)
    // Ergebnis-Brücke der *Requested-Signale (s. provideResult).
    bool m_bridgeSet = false;
    bool m_bridgeOk = false;
    QString m_bridgeText;
    int m_port = 7345;
    // Netzzugang (QTMUX-127). `m_activeToken` ist der Stand, gegen den GEPRÜFT wird —
    // beim Binden eingefroren, damit ein Tokenwechsel mitten im Betrieb nicht die
    // gerade laufenden Verbindungen zerreißt; er wirkt beim nächsten start().
    QString m_bindAddress;
    QByteArray m_activeToken;
    bool m_activeAuthRequired = false;
    QString m_lastError;
    // Session-ID des aktuell verarbeiteten Aufrufers (für tools/call synchron gesetzt;
    // Fallback für post_event/subscribe_events ohne explizites sessionId-Argument).
    int m_callerSessionId = -1;
    QHash<QTcpSocket *, QByteArray> m_buffers;
    QList<PendingPoll> m_pendingPolls;

    // --- Tasks (QTMUX-162) ---
    TaskStore m_taskStore;
    QTimer *m_taskTimer = nullptr;
    mutable QSet<QString> m_toolNames;
    QSet<QTcpSocket *> m_requestTaken;   // Verbindungen, deren eine Anfrage schon läuft
    // Test-Nähte: Im Test läuft der Client im selben Prozess, die Heuristik fände keine
    // Session. Ohne Belegung gilt der Betriebsweg.
    std::function<int(const QTcpSocket *)> m_callerResolverForTest;
    std::function<qint64(quint16 clientPort, quint16 serverPort)> m_clientPidForTest;
    std::function<bool(const QTcpSocket *, int ownerSessionId)> m_ownerCheckForTest;
    std::function<bool(const QTcpSocket *)> m_peerIsNetworkForTest;
    // Rollen (QTMUX-167): eigener Bestand und eine Fehler-Naht für die Beurteilung.
    HierarchyStore *m_storeForTest = nullptr;
    /// QTMUX-169: Auftragsbuch; nullptr = `TaskBookStore::instance()`.
    TaskBookStore *m_taskStoreForTest = nullptr;
    /// Test-Naht: sieht jede Benachrichtigung des Auftragsbuchs (Empfänger-uid, Art, Text), auch
    /// für einen Empfänger, der gerade nicht läuft. Die Zustellung läuft trotzdem.
    std::function<void(const QString &, const QString &, const QString &)> m_taskNoticeSinkForTest;
    TaskBookStore *taskStore() const;
    /// Die Werkzeuge `task_*` und `list_tasks` (Stufe 4, Teil 3).
    void callTaskTool(const QString &name, const QJsonObject &args, bool &isError, QString &text);
    /// Benachrichtigungen des Auftragsbuchs über den Weg von `send_message` (nie Eingabezeile).
    /// D3: Was nicht zugestellt werden kann (Empfänger läuft nicht, kein offener Posteingang,
    /// kein Kanal), bleibt je Empfänger begrenzt vorgemerkt und geht beim nächsten Anlass hinaus
    /// (neue Verbindung, neu gestellter Posteingang, gemeldeter Sitzungs-Socket). Bis dahin
    /// zeigt die Auftragsauskunft des Empfängers `undeliveredNotices`. Ein Lauf endet nach
    /// `m_briefRunBudgetMs` wie beim Rollenbrief, der Rest folgt.
    void deliverTaskNotices(const QList<taskbook::Notice> &notices);
    void flushTaskNotices(const QStringList &uids);
    /// Darf die Notiz noch hinaus? Der Auftrag besteht, und der Empfänger darf ihn sehen (sonst
    /// verriete eine alte Vormerkung, was ihm inzwischen entzogen ist).
    bool noticeStillValid(const QString &uid, const taskbook::Notice &n) const;
    /// Eine Notiz zustellen: ok = zugestellt oder verworfen (ungültig, zu lang); false = später.
    bool deliverNoticeNow(Session *s, const QString &uid, const taskbook::Notice &n);
    /// Vormerkungen von Sitzungen entfernen, die es nicht mehr gibt (weder laufend noch im Aufbau).
    void evictGoneNoticeRecipients();
    void scheduleNoticeFlush(int sessionId);
    /// Die Auskunft `o` um die noch nicht zugestellten Notizen an `viewerUid` ergänzt.
    QJsonObject withUndelivered(QJsonObject o, const roleaccess::Caller &viewer, const taskbook::TaskRef &ref);
    /// J6: Verluste des Fragenden zu Aufträgen, die nicht mehr im Buch stehen; gelesen heißt erledigt.
    int takeLostWithoutTask(const roleaccess::Caller &viewer);
    /// D4: `list_tasks` blättert. Vorgabe 25: Ein Auftrag mit Verlauf ist meist 1 bis 4 KB, eine
    /// Seite bleibt so unter etwa 100 KB im Kontext des Agenten; die neuesten kommen zuerst, die
    /// laufende Arbeit steht also auf der ersten Seite. Höchstens 100 je Aufruf. `whoami.tasks`
    /// nennt ebenso höchstens 25 (der Rest über `list_tasks`).
    static constexpr int kListTasksDefault = 25;
    static constexpr int kListTasksMax = 100;
    /// J2: Vorgemerkte Notizen je Empfänger und gezählte Verluste je Auftrag und Empfänger (E6).
    /// Sie liegen beim Auftragsbuch und überstehen einen Neustart.
    Delivery &delivery();
    Delivery m_noDelivery;   ///< ohne Buch, bleibt leer
    void noteDroppedNotice(const QString &uid, const taskbook::TaskRef &ref);
    void forgetDroppedNotices(const QString &uid, const taskbook::TaskRef &ref);
    QSet<QString> m_noticeRetry;
    QTimer *m_noticeTimer = nullptr;
    /// Test-Naht: jede tatsächliche Zustellung (Empfänger-uid, Art, Weg).
    std::function<void(const QString &, const QString &, const QString &)> m_taskNoticeDeliveredForTest;
    std::function<void()> m_roleCheckFaultForTest;
    // Weg 3 (Tranche 5): beobachtete Ablage, Stand der letzten Zustellung, Bündelung.
    QPointer<HierarchyStore> m_watchedStore;
    hierarchy::Hierarchy m_briefBaseline;
    QTimer *m_briefTimer = nullptr;
    qint64 m_briefFirstChange = -1;
    qint64 m_briefLastChange = -1;
    rolebrief::Throttle m_briefThrottle;
    // N4: Was in einem Lauf nicht mehr zugestellt wurde, kommt im nächsten (nach einem Umlauf
    // der Ereignisschleife). Je Sitzung höchstens ein Eintrag, Anlässe vereinigt.
    struct BriefJob {
        QString uid;
        rolebrief::ChangeKinds kinds;
        rolebrief::Facts was;
    };
    QList<BriefJob> m_briefBacklog;
    int m_briefRunBudgetMs = 1000;    // danach endet ein Lauf (Rest im nächsten)
    int m_briefInboxTimeoutMs = 750;  // Frist je Sitzungs-Socket
    // N3: reine Team-Änderungen. Je Sitzung der Bestand vor der ersten noch nicht gemeldeten
    // Änderung (Hierarchy teilt seine Daten beim Kopieren).
    QHash<QString, hierarchy::Hierarchy> m_teamBefore;
    QTimer *m_teamTimer = nullptr;
    qint64 m_teamFirstChange = -1;
    qint64 m_teamLastChange = -1;
    rolebrief::Throttle m_teamThrottle{rolebrief::kTeamQuietMs, rolebrief::kTeamMaxWaitMs};
    // N3: Wer eine Änderung über ein Werkzeug auslöste, bekommt dazu keine Team-Zeile.
    int m_toolCallDepth = 0;
    QSet<QString> m_briefTriggers;
};

} // namespace qtmux
