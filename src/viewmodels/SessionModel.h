#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QSet>
#include <QVariantList>
#include <QVariantMap>
#include <QElapsedTimer>
#include <qqmlintegration.h>

#include <functional>

#include "AgentModelSource.h"
#include "SafeFileRead.h"
#include "SessionAlert.h"
#include "SleepInhibitor.h"   // Mitglied, daher vollständige Definition nötig

QT_BEGIN_NAMESPACE
class QTimer;
QT_END_NAMESPACE

namespace qtmux {

class Session;

/// Liste aller Sessions — speist die vertikale Sidebar und liefert Session-Objekte
/// zum Binden an TerminalItem.session.
class SessionModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(bool preventSleep READ preventSleep WRITE setPreventSleep NOTIFY preventSleepChanged)
    // Programmen in neuen Sitzungen melden, dass QTmux Hyperlinks (OSC 8) versteht. Vorgabe AUS;
    // Einstellung `window/announceHyperlinks` (QML-Settings, wie `preventSleep`).
    Q_PROPERTY(bool announceHyperlinks READ announceHyperlinks WRITE setAnnounceHyperlinks
               NOTIFY announceHyperlinksChanged)
    Q_PROPERTY(bool sleepInhibited READ sleepInhibited NOTIFY sleepInhibitedChanged)
    // Aggregat für die Statusleiste (Design 1a, Teil B): wie viele Sessions warten auf
    // Eingabe bzw. melden einen Fehler. Bewusst HIER und nicht in WindowModel — die
    // Sessions liegen in diesem Model, und so bleiben die Zähler ohne Umweg testbar.
    // Gezählt wird die selbst gemeldete Activity (OSC 133 / MCP `set_activity`), also
    // dieselbe Quelle wie der Zustandstext des Flyouts; ein Fehler ist seit QTMUX-204 auch
    // eine fehlgeschlagene Verbindung (`BackendState::Error`). Regel: `alertsOf`.
    Q_PROPERTY(int waitingCount READ waitingCount NOTIFY countersChanged)
    Q_PROPERTY(int errorCount READ errorCount NOTIFY countersChanged)
    // Stillstand-Erkennung (QTMUX-139): Schwelle in Minuten, 0 = aus. Persistiert als
    // `window/stallMinutes` (QML-Settings, wie `preventSleep`); `stalledCount` zählt die
    // gerade stillstehenden Agent-Sessions für die Statusleiste.
    Q_PROPERTY(int stallMinutes READ stallMinutes WRITE setStallMinutes NOTIFY stallMinutesChanged)
    Q_PROPERTY(int stalledCount READ stalledCount NOTIFY countersChanged)
public:
    enum Roles {
        TitleRole = Qt::UserRole + 1,
        IdRole,
        StateRole,
        TypeRole,
        AgentRole,
        AttentionRole,
        NotificationRole,
        McpControllerRole,
        ProgressActiveRole,
        ProgressStateRole,
        ProgressValueRole,
        WorkingDirRole,
        GitBranchRole,      // QTMUX-58: Branch bzw. kurzer SHA
        GitDetachedRole,
        QueuedCountRole,    // QTMUX-90: Anzahl eingereihter Prompts
        OwnerTypingRole,    // Mensch hat getippt und noch nicht abgeschickt
        QueueNoteRole,      // „Von … — Nachricht wartet“ (leer, wenn nichts deshalb wartet)
        GroupRole,
        SessionRole,
    };
    Q_ENUM(Roles)

    explicit SessionModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return static_cast<int>(m_sessions.size()); }

    int waitingCount() const;
    int errorCount() const;

    // --- Meldezustand je Sitzung und Fenster (QTMUX-204), Regel in core/SessionAlert.h ---
    /// Für QML: dieselben Werte wie `qtmux::SessionAlert`.
    enum Alert { NoAlert = 0, StalledAlert = 1, WaitingAlert = 2, ErrorAlert = 3 };
    Q_ENUM(Alert)
    /// Was auf diese Sitzung zutrifft. Die drei Zähler der Statusleiste zählen genau das.
    static SessionAlerts alertsOf(const Session *s);
    /// Zustand eines Fensters über alle seine Teilfenster: {alert (der dringlichste, `Alert`),
    /// sid (die erste Sitzung, die ihn trägt, -1 = keine), errors, waiting, stalled (Zahl der
    /// Sitzungen), pulses (Regel `alertPulses`)}. `frontSid` ist die Sitzung, die der Mensch gerade vor
    /// sich hat, -1 = keine. Unbekannte Nummern zählen nicht. Jede Änderung meldet das Modell als
    /// `dataChanged` bzw. `countChanged`; daran hängt die Bindung der Kachel (`sessionsRevision`).
    Q_INVOKABLE QVariantMap alertFor(const QList<int> &sessionIds, int frontSid = -1) const;

    /// Erzeugt eine lokale Shell-Session und gibt die Zeile zurück.
    /// `workingDir` leer = Home; `program` leer = plattformübliche Standard-Shell.
    /// `loginScript` (optional): Auto-Befehle nach dem Start (QTMUX-23).
    Q_INVOKABLE int createShellSession(const QString &workingDir = {},
                                       const QString &program = {},
                                       const QString &loginScript = {});
    /// Auf dieser Plattform auswählbare Shells als Liste von {program, name}-Maps
    /// (für die Shell-Auswahl in der UI). Siehe qtmux::ShellRegistry.
    Q_INVOKABLE QVariantList availableShells() const;
    /// Erzeugt eine serielle Session (Port + Baudrate) und gibt deren Zeilenindex zurück.
    Q_INVOKABLE int createSerialSession(const QString &portName, int baud,
                                        const QString &loginScript = {});
    /// Erzeugt eine SSH-Session (System-ssh) und gibt deren Zeilenindex zurück.
    Q_INVOKABLE int createSshSession(const QString &host, int port,
                                     const QString &user, const QString &identityFile = {},
                                     const QString &loginScript = {},
                                     const QString &password = {});
    /// Verfügbare serielle Ports (z. B. "/dev/cu.usbserial-XYZ").
    Q_INVOKABLE QStringList availableSerialPorts() const;
    /// Erzeugt eine Plugin-Session (QTMUX-8): das Backend liefert das Plugin
    /// (PluginHost::createBackend). Gibt die Zeile zurück, oder -1 wenn
    /// Plugin/Typ nicht verfügbar (z. B. Plugin nach Restore nicht installiert).
    Q_INVOKABLE int createPluginSession(const QString &pluginId, const QString &typeId);
    /// Session-Objekt einer Zeile (für Binding an TerminalItem.session).
    Q_INVOKABLE QObject *sessionAt(int row) const;
    /// Zeilenindex einer Session-ID, oder -1.
    int rowForId(int id) const;
    /// Session-Objekt zu einer stabilen ID (für externe Steuerung / MCP).
    Session *sessionById(int id) const;
    const QList<Session *> &sessions() const { return m_sessions; }
    Q_INVOKABLE void closeSession(int row);
    /// Schreibt `data` an ALLE Sessions (Broadcast-/Sync-Input). Genutzt vom
    /// Broadcast-Modus: einmal getippt → alle Sessions erhalten dieselbe Eingabe.
    /// Reiht Text in die Warteschlange der Session ein (QTMUX-90). Ist sie gerade frei,
    /// geht er sofort raus; sonst wartet er, bis der Agent fertig ist.
    Q_INVOKABLE bool queueText(int row, const QString &text);
    /// Anzahl wartender Eintraege bzw. deren Inhalte — fuer Zaehler und Bearbeiten-Popup.
    Q_INVOKABLE int queuedCount(int row) const;
    Q_INVOKABLE QStringList queuedEntries(int row) const;
    /// Absender der wartenden Einträge, deckungsgleich zu `queuedEntries`.
    Q_INVOKABLE QStringList queuedSenders(int row) const;
    /// Gibt die Eingabe einer Session frei (Mensch: „meine Zeile ist leer“) — danach
    /// gehen wartende Einträge nach der normalen Regel hinaus.
    Q_INVOKABLE void releaseOwnerDraft(int row);
    Q_INVOKABLE bool removeQueuedAt(int row, int index);
    Q_INVOKABLE int clearQueue(int row);

    Q_INVOKABLE void writeToAll(const QByteArray &data);
    /// Dasselbe für Tasten des MENSCHEN (Broadcast-Eingabe aus einem Terminal): Jede
    /// Session führt dabei ihren Merker „getippt, nicht abgeschickt“ nach. `writeToAll`
    /// bleibt der maschinelle Weg (MCP `send_text` mit broadcast).
    Q_INVOKABLE void writeToAllFromUser(const QByteArray &data);
    /// Kennungen aller Sessions, in der Reihenfolge der Seitenleiste.
    Q_INVOKABLE QList<int> sessionIds() const;
    /// Einfügung des MENSCHEN in genau diese Sessions, in jeder wie eine Einfügung in sie allein (Rahmen, Endzeichen,
    /// Merker). Wer inzwischen fehlt, wird übergangen; hinzu kommt niemand.
    Q_INVOKABLE void pasteFromUser(const QList<int> &ids, const QByteArray &data);
    /// IDs der Sessions, in denen der Mensch getippt und noch nicht abgeschickt hat.
    QStringList sessionsWithOwnerTyping() const;
    /// Schickt `text` an EINE Session (QTMUX-96: der von der Palette ausgewählte
    /// Projekt-Befehl). Mit `submit` folgt ein Enter — und zwar **zeitlich abgesetzt**
    /// über `Session::writeWithEnter`, weil TUI-Agenten einen in einem Rutsch
    /// ankommenden Block samt `\r` als Einfügevorgang werten und das Enter dann zum
    /// Zeilenumbruch im Eingabefeld wird statt abzuschicken (QTMUX-31 — genau der
    /// Fall, den ein Palette-Befehl an Claude Code trifft).
    /// Ungültige Zeile oder leerer Text: passiert nichts.
    /// `enterDelayMs < 0` bedeutet „Standardverzögerung" — der Wert selbst steht in
    /// `Session::kDefaultEnterDelayMs` und kann hier nicht stehen, weil `Session` in
    /// diesem Header bewusst nur vorwärtsdeklariert ist.
    Q_INVOKABLE void sendText(int row, const QString &text, bool submit = true,
                              int enterDelayMs = -1);
    /// Verschiebt die Session von `from` an die Zielposition `to` (Drag-Reorder
    /// in der Sidebar). Persistiert die neue Reihenfolge. Die Session übernimmt
    /// dabei die Gruppe ihrer neuen Nachbarschaft (QTMUX-42) — Ziehen in einen
    /// Gruppenblock ist damit zugleich das Aufnehmen in die Gruppe.
    Q_INVOKABLE void moveSession(int from, int to);

    /// Ordnet die Session einer Gruppe zu (leerer Name = ohne Gruppe, QTMUX-42)
    /// und rückt sie ans Ende ihres Gruppenblocks. Die Sidebar zeigt Gruppen über
    /// ListView-Sections, die zusammenhängende Blöcke voraussetzen — deshalb hält
    /// das Model die Blöcke, nicht die View.
    Q_INVOKABLE void setSessionGroup(int row, const QString &name);
    /// Alle vergebenen Gruppennamen in Sidebar-Reihenfolge (ohne Leereintrag).
    Q_INVOKABLE QStringList groups() const;
    /// Anzahl der Sessions in einer Gruppe (für die Kopfzeile der Sidebar).
    Q_INVOKABLE int groupSize(const QString &name) const;
    /// Benennt eine Gruppe um (alle Mitglieder). Leerer Zielname löst sie auf.
    Q_INVOKABLE void renameGroup(const QString &from, const QString &to);
    /// Verschiebt eine ganze Gruppe als Block in der Sidebar-Reihenfolge: dir < 0 = hoch,
    /// dir > 0 = runter. Die Gruppe springt jeweils über die benachbarte „Sektion"
    /// (eine andere Gruppe ODER einen zusammenhängenden Lauf gruppenloser Sessions); die
    /// Mitglieder bleiben zusammenhängend. No-op am Rand oder bei unbekannter Gruppe.
    Q_INVOKABLE void moveGroup(const QString &name, int dir);
    /// Verschiebt die Gruppe `name` als Block vor/nach die Sektion, in der `targetRow`
    /// liegt (für Header-Drag-to-Reorder). Landet der Ziel-Zeilenwert in der Gruppe
    /// selbst, passiert nichts. `moveGroup` ist ein Spezialfall hiervon.
    Q_INVOKABLE void moveGroupToRow(const QString &name, int targetRow);
    /// Entfernt die MCP-Controller-Markierung (roter Tab) einer Zeile. Nötig, weil ein
    /// steuernder Agent, der ohne Abmeldung verschwindet, den Tab sonst hängen lässt und
    /// es keinen anderen Menschen-Weg gibt, ihn zu löschen (attach_controller ist MCP-only).
    Q_INVOKABLE void clearMcpController(int row);
    /// Beendet alle laufenden Prozesse/Verbindungen (beim App-Quit aufzurufen,
    /// nach saveState()). Verhindert verwaiste Shells/Agenten.
    Q_INVOKABLE void shutdownAll();
    /// Markiert die Zeile als aktiv/fokussiert (alle anderen inaktiv) — löscht deren Attention.
    Q_INVOKABLE void setActiveRow(int row);

    /// Stellt die Sessions aus den persistierten Einstellungen wieder her.
    /// Gibt die wiederherzustellende aktive Zeile zurück (oder -1, wenn nichts gespeichert).
    Q_INVOKABLE int restoreState();
    /// Schreibt den aktuellen Zustand (Session-Liste + aktive Zeile) in die Einstellungen.
    Q_INVOKABLE void saveState() const;

    // --- Per-Window-Persistenz (QTMUX-83, Stufe 3) --------------------------
    /// Persistierbare Beschreibung der Session als Map (für das Blatt-`cfg` des
    /// Window-Baums). Das Arbeitsverzeichnis wird bei Shells LIVE abgefragt.
    Q_INVOKABLE QVariantMap sessionConfig(int row) const;
    /// Schreibt den farbgetreuen Scrollback der Session in <historyDir>/<key>.ans.
    /// `key` = paneId (stabil über Neustarts) statt des flüchtigen Save-Index. Tut nichts, wenn
    /// `loadHistoryFor` diese Datei nicht lesen konnte oder `skipHistoryFor` sie liegen ließ. Schlägt das
    /// Schreiben fehl, bleibt die alte Datei (QTMUX-239).
    Q_INVOKABLE void saveHistoryFor(int row, int key) const;
    /// Liest <historyDir>/<key>.ans und speist ihn in den Screen ein (vor erster
    /// Backend-Ausgabe aufrufen, damit er als Scrollback nach oben rollt). Auf gesperrte Dateien
    /// wartet es, für alle zusammen höchstens `safefile::kBusyWaitMs`. Lässt sich eine vorhandene
    /// Datei nicht lesen, gleich warum, fasst dieser Lauf sie nicht mehr an (QTMUX-238).
    Q_INVOKABLE void loadHistoryFor(int row, int key);
    /// Start „ohne Verlauf“ (RestoreMode::WithoutHistory): nur der Ehrlichkeits-Marker (Session::markRestored). Liegt für `key` schon ein
    /// Verlauf, überschreibt ihn dieser Lauf nicht (QTMUX-239), auch nicht nach dem Umstellen auf „Alles“.
    Q_INVOKABLE void skipHistoryFor(int row, int key);
    /// Der Verlauf dieser Sitzung mit seiner Kopfzeile, höchstens `most` Bytes (dann fehlen die ältesten Zeilen); für
    /// eine gespeicherte Sicht (QTMUX-210). Steht der wiederhergestellte noch aus, ist er es.
    QByteArray historyOf(int row, qint64 most) const;
    /// Gibt einer eben angelegten Sitzung diesen Verlauf und den Vermerk „wiederhergestellt“; leer = nur den Vermerk.
    void giveHistory(int row, const QByteArray &history, const QDateTime &savedAt) const;

    /// „Bildschirm leeren" unter Erhalt des Scrollbacks (QTMUX-61). Wirkt direkt auf den
    /// Screen der Session — es wird **nichts** an die Shell geschickt: ein getipptes `clear`
    /// verwirft je nach Agent/TUI den Verlauf und würde außerdem in der Eingabezeile eines
    /// laufenden Agenten landen. Liefert false, wenn es nichts zu tun gab.
    Q_INVOKABLE bool clearViewport(int row) const;

    /// Hängende Eingabe-Modi der Session lösen (Maus-Tracking, Bracketed Paste) — der
    /// manuelle Notausgang, wenn ein TUI unsauber endete (QTMUX-104). Leert den Bildschirm
    /// NICHT. Liefert false ohne gültige Session/Screen.
    Q_INVOKABLE bool resetInputModes(int row) const;
    /// Entfernt alle <historyDir>/<n>.ans, deren n NICHT in `keys` (den aktuellen
    /// paneIds) liegt — räumt Dumps geschlossener Panes weg. Nicht gelesene bleiben liegen.
    Q_INVOKABLE void pruneHistoryExcept(const QList<int> &keys) const;

    // --- Agenten-Wiederherstellung (QTMUX-85) -------------------------------
    /// Die tatsächlich abzusetzende Startzeile eines Agenten: um die Argumente des
    /// gewählten Fortsetzungs-Modus ergänzt (qtmux::ResumeMode als int), sonst
    /// unverändert. `sessionRef` wird nur im Modus „gemeldete Sitzung" gebraucht.
    /// Gedacht als `loginScript`-Argument von createShellSession/createSshSession —
    /// nur dort steht das Kommando VOR dem Start fest, und nur dann greift die
    /// erprobte Auslösung am ersten Prompt zuverlässig.
    Q_INVOKABLE QString agentLaunchCommand(const QString &commandLine, int mode,
                                           const QString &sessionRef = {}) const;

    // --- Exakte Wiederherstellung (QTMUX-166); die Vorlagen kennt nur die Registry ---
    /// Ist die Zeile der Start eines bekannten Agenten?
    Q_INVOKABLE bool isAgentCommand(const QString &commandLine) const;
    /// Die Startzeile ohne die Argumente, die nur eine Unterhaltung auswählen.
    Q_INVOKABLE QString agentCleanCommand(const QString &commandLine) const;
    /// Kann der Agent der Zeile mit einer von QTmux vorgegebenen Kennung frisch starten?
    Q_INVOKABLE bool agentSupportsStartId(const QString &commandLine) const;
    /// Frischer Start mit vorgegebener Kennung (sonst die bereinigte Zeile).
    Q_INVOKABLE QString agentStartCommandWithId(const QString &commandLine,
                                                const QString &sessionRef) const;
    /// Das Modell des Agenten an `row` festhalten (Session und SessionConfig), mit seiner Herkunft.
    void setAgentModel(int row, const QString &model, AgentModelSource source);
    /// Dasselbe beim Wiederherstellen: Das Modell ist der Stand vor dem Neustart.
    Q_INVOKABLE void setRestoredAgentModel(int row, const QString &model);
    /// Die Programmzeile, die für `row` AUFBEWAHRT wird — ohne die Argumente der
    /// Fortsetzung, mit denen die Sitzung dieses Mal gestartet wurde. Nötig für Agenten,
    /// aus deren Zeile sich diese Argumente nicht wieder herauslösen lassen.
    Q_INVOKABLE void setStoredProgram(int row, const QString &program);
    /// Eine neue Kennung für eine Unterhaltung (UUID ohne Klammern).
    Q_INVOKABLE QString newAgentSessionRef() const;
    /// Wie der aufbewahrte Agent zurückkommt (`AgentRegistry::restorePlan`): Felder
    /// `kind` (RestoreKind als Zahl), `command`, `ref`, `fallback`, `fallbackRef`,
    /// `resuming`. Die Regel steht allein in der Registry.
    Q_INVOKABLE QVariantMap agentRestorePlan(const QString &storedLine, int mode,
                                             const QString &ref, bool transition,
                                             bool aloneInDir) const;
    /// Kennung des Agenten, den die Zeile startet, oder leer.
    Q_INVOKABLE QString agentIdOfCommand(const QString &commandLine) const;
    /// Den einen frischen Versuch nach einem gescheiterten Fortsetzen an `row` hinterlegen.
    Q_INVOKABLE void setResumeFallback(int row, const QString &line, const QString &ref);

    // --- Wiederherstellungsbericht (QTMUX-166), Regeln in core/RestoreReport.h ----------
    /// Das Ergebnis der Wiederherstellung an `row` festhalten (`outcome` aus
    /// agentRestorePlan; `predicted` = die im Pane-Eintrag gespeicherte Vorhersage, -1 =
    /// dort stand keine).
    Q_INVOKABLE void setRestoreOutcome(int row, int outcome, int predicted);
    /// Vorhersage für die laufende Sitzung `row`: Käme ihr Agent beim nächsten Start im
    /// Modus `mode` mit genau seinem Gespräch zurück? `RestoreOutcome` als Zahl (1 = ja,
    /// 0 = kein Agent, sonst der Grund). `restoreAgents` false = Agenten kommen gar nicht
    /// zurück: 7 (wie „nicht fortsetzen“), dort erscheint nichts.
    Q_INVOKABLE int restorePrediction(int row, int mode, bool restoreAgents) const;
    /// Aktivitätszeichen am Anfang eines Terminaltitels (Regel: core/ActivityMark.h).
    Q_INVOKABLE QString activityMark(const QString &title) const;
    /// Titel einer Kachel mit eigenem Namen: der Name, davor das Aktivitätszeichen.
    Q_INVOKABLE QString titleWithName(const QString &name, const QString &sessionTitle) const;
    /// Der Bericht: `agents`, `exact`, `notExact`, `surprises`, `showsNotice` und `items` —
    /// je nicht exakt zurückgekommenem Agenten {sessionId, title, outcome, surprise}.
    /// `affected` zählt davon die, die auch JETZT nicht exakt wiederherstellbar wären
    /// (für die Statusleiste; `mode`/`restoreAgents` wie bei restorePrediction).
    /// `historyUnread` zählt die offenen Sitzungen, deren früherer Verlauf sich nicht lesen ließ;
    /// auch sie stehen in `items` (`historyUnread` true, ohne Agent `outcome` 0).
    Q_INVOKABLE QVariantMap restoreReport(int mode, bool restoreAgents) const;
    /// Zugehörigkeit der Sitzung `sessionId` im Aufbau (QTMUX-167, Tranche 6; nur lesen, für
    /// Flyout und Toast): {projectId, projectName, familyName, role, roleName}; leer, wenn die
    /// Sitzung zu nichts gehört. Ändert sich der Aufbau, kommt `membershipsChanged`.
    Q_INVOKABLE QVariantMap membershipFor(int sessionId) const;
    /// Der EINE Name einer Sitzung (QTMUX-168): der ihres Fensters, wie ihn die Seitenleiste zeigt.
    /// Hat das Fenster mehrere Sitzungen, folgt ihr eigener Titel. Ohne Fenster oder Regel der Titel.
    /// `displayNamesChanged` meldet, dass sich Fenster oder deren Namen geändert haben; einen neuen
    /// Titel meldet wie immer `dataChanged`.
    QString displayName(const Session *s) const;
    Q_INVOKABLE QString displayNameOf(int sessionId) const { return displayName(sessionById(sessionId)); }
    /// Die Regel dazu kennt die Fenster und kommt von `SidebarModel`.
    void setNameRule(std::function<QString(const Session *)> rule) { m_nameRule = std::move(rule); emit displayNamesChanged(); }
signals:
    void displayNamesChanged();
    void membershipsChanged();
    /// Ein Ergebnis hat sich geändert (Fortsetzen gescheitert, Agent beendet).
    void restoreReportChanged();
    /// Der Mensch hat in einer Sitzung zu tippen begonnen (für „15 s nach der ersten
    /// Eingabe“ der Hinweiszeile).
    void ownerTyped();
public:
    /// Einmalige Umstellung der Einstellung (`AgentRegistry::migratedResumeMode`):
    /// Felder `mode` und `transition`.
    Q_INVOKABLE QVariantMap migratedResumeMode(int storedMode, bool alreadyMigrated) const;

    /// Vermerkt den wiederhergestellten Agenten an `row`: setzt Kennung und Titel der
    /// Session (das Login-Script läuft an der Tipp-Beobachtung vorbei) und hält
    /// Kennung, Befehl und Unterhaltungs-Referenz im SessionConfig fest, damit sie
    /// erneut persistiert werden.
    Q_INVOKABLE void markRestoredAgent(int row, const QString &agentId,
                                       const QString &commandLine,
                                       const QString &sessionRef = {},
                                       bool resuming = false);

    /// Merkt den gespeicherten Agenten NUR im SessionConfig vor — ohne ihn zu starten.
    /// Nötig, wenn die Wiederherstellung abgeschaltet ist: sonst schriebe das Beenden
    /// den leeren Laufzeitwert zurück und löschte den gespeicherten Befehl.
    Q_INVOKABLE void seedAgentConfig(int row, const QString &agentId,
                                     const QString &commandLine,
                                     const QString &sessionRef = {});

    /// Übernimmt die vom Agenten gemeldete Unterhaltungs-ID (MCP `set_agent_session`,
    /// QTMUX-98) in Session UND SessionConfig. Der Agent meldet sie bei jedem Wechsel
    /// erneut — insbesondere nach `/resume` und `/clear`, die sie zur Laufzeit ändern.
    Q_INVOKABLE void setAgentSessionRef(int row, const QString &sessionRef);

    /// Schaltet den Restore-Modus (QTMUX-85): unterdrückt die CWD-Vererbung von der
    /// aktiven Session und das redundante Zurückschreiben des Alt-Schemas, während
    /// QML die Windows wiederherstellt. Der Guard existierte bisher nur im
    /// (seit dem Window-Modell toten) restoreState()-Pfad.
    Q_INVOKABLE void setRestoring(bool on) { m_restoring = on; }
    /// Die dauerhafte Kennung (`Session::uid`) für die NÄCHSTE Sitzung, die eine der
    /// create*-Methoden anlegt — beim Wiederherstellen die gespeicherte. Sie muss vor dem
    /// Anlegen feststehen, weil sie in die Umgebung der Shell geht. Wird beim Anlegen
    /// verbraucht; leer = die Sitzung behält ihre neue. Nach dem Anlegen wieder leeren,
    /// falls es scheiterte (sonst erbte eine spätere, fremde Sitzung die Kennung).
    Q_INVOKABLE void setNextSessionUid(const QString &uid);

    // --- Hyperlinks ankündigen ----------------------------------------------------
    /// Anwender-Schalter, **Vorgabe AUS**. Ist er an, bekommt jede NEUE lokale Sitzung
    /// `FORCE_HYPERLINK=1` in die Umgebung. Daran erkennen Programme wie Claude Code, dass
    /// sie das Ziel ihrer Links selbst nennen dürfen (OSC 8); eine Abfrage des Terminals
    /// gibt es dafür nicht, und QTmux steht in keiner ihrer Namenslisten.
    /// 🔑 Aus als Vorgabe, weil die Variable mehr sagt als gemeint: Wer sie auswertet,
    /// prüft danach nicht mehr, ob die Ausgabe ein Terminal ist, und schreibt die
    /// Auszeichnung auch in Dateien und Pipes.
    bool announceHyperlinks() const { return m_announceHyperlinks; }
    void setAnnounceHyperlinks(bool on);
    /// Zusätzliche Umgebung einer lokalen Sitzung. Gui-frei und ohne Prozess prüfbar.
    static QStringList shellEnvironment(int sessionId, bool announceHyperlinks,
                                        const QString &uid = {});
    /// Nur Selbsttest und Bildziel (main.cpp, `--selftest-update <ordner>`): Der
    /// Verlauf liegt dann unter `<dir>/history` statt im Datenordner des Benutzers,
    /// damit ein Probelauf unter ~/Library (bzw. AppData) nichts hinterlässt. Vor dem
    /// Laden des QML setzen; leer = Datenordner des Profils.
    static void setDataDirOverride(const QString &dir);
    /// Test-Naht: liest die Verlaufsdateien (leer = `safefile::read`). Vor dem Laden des QML setzen.
    static void setHistoryReaderForTest(const safefile::Reader &reader);
    /// Test-Naht: Grenze eines Verlaufs für Schreiben und Lesen (0 = `safefile::limits::kHistoryDump`).
    static void setHistoryLimitForTest(qint64 bytes);

    // --- Ruhezustand verhindern (QTMUX-89) ---------------------------------------
    /// Anwender-Schalter, **Vorgabe AUS**. Ist er an, hält QTmux das System wach,
    /// solange mindestens eine Session `busy` meldet — die Regel steht Gui-frei in
    /// [SleepInhibitor.h](../core/SleepInhibitor.h) (`shouldPreventSleep`).
    bool preventSleep() const { return m_preventSleep; }
    void setPreventSleep(bool on);
    /// Hält die Sperre gerade? Für die Anzeige — so ist nachvollziehbar, warum der
    /// Rechner wach bleibt, statt dass es wie ein Fehler wirkt.
    bool sleepInhibited() const;
    /// Kann diese Plattform das überhaupt? (Linux: derzeit nein.)
    Q_INVOKABLE bool sleepInhibitSupported() const;

    // --- Stillstand-Erkennung (QTMUX-139) -----------------------------------------
    /// Takt der Abtastung. 5 s: Die Schwelle liegt im Minutenbereich, eine Abtastung je
    /// Sekunde brächte nichts; die Uhr des Agenten tickt aber jede Sekunde, also sieht
    /// JEDE Abtastung eines lebenden Agenten einen neuen Bildschirm.
    static constexpr int kStallTickMs = 5000;
    /// Vorgabe der Schwelle in Minuten (Begründung in der Feature-Referenz).
    static constexpr int kDefaultStallMinutes = 5;
    int stallMinutes() const { return m_stallMinutes; }
    void setStallMinutes(int minutes);
    int stalledCount() const;
    /// Eine Abtastung aller Sessions sofort (sonst im Takt von kStallTickMs).
    void sampleStalls();

signals:
    void stallMinutesChanged();
    void preventSleepChanged();
    void announceHyperlinksChanged();
    /// Die Sperre wurde gesetzt oder freigegeben.
    void sleepInhibitedChanged();
    void countChanged();
    /// Die Statusleisten-Zähler (waitingCount/errorCount) können sich geändert haben.
    void countersChanged();
    /// Eine Gruppenzuordnung hat sich geändert (QTMUX-42). groups()/groupSize()
    /// sind Funktionen, keine Properties — QML-Bindungen darauf brauchen diesen
    /// Anker, sonst zeigen Kopfzeilen und Menüs veraltete Stände.
    void groupsChanged();
    /// Eine (nicht-fokussierte) Session fordert Aufmerksamkeit — für Fenster-Alert.
    void attentionRaised(int row);

private:
    void wireSession(Session *s, int row);

    /// Verzeichnis für die farbgetreuen Scrollback-Dumps (per Profil getrennt über den
    /// App-Namen). Session-Restore Stufe 2 (QTMUX-81).
    QString historyDir() const;
    QString historyPath(int key) const;
    /// Verlaufsdateien, die dieser Lauf vorfand und nicht lesen konnte: Bereich → Sitzung.
    QHash<int, int> m_historyUnread;
    QSet<int> m_historySkipped;                    ///< Bereiche, deren Verlauf dieser Start liegen ließ
    int m_historyWaitMs = safefile::kBusyWaitMs;   ///< was vom Warten auf gesperrte noch übrig ist

    /// Persistierbare Beschreibung einer Session (Inhalt ist nicht wiederherstellbar).
    struct SessionConfig {
        int type = 0;        // qtmux::Session::Type
        QString serialPort;  // nur bei Seriell
        int baud = 115200;   // nur bei Seriell
        QString workingDir;  // letztes Arbeitsverzeichnis (Shell), live in saveState() erfasst
        QString program;     // gewählte Shell (Shell), leer = Standard-Shell
        QString host;        // SSH
        int sshPort = 22;    // SSH
        QString user;        // SSH
        QString identity;    // SSH (Identity-Datei, optional)
        QString pluginId;    // Plugin-Session (QTMUX-8): Plugin- und
        QString pluginType;  // Backend-Typ-ID für die Wiederherstellung
        QString group;       // Sidebar-Gruppe (QTMUX-42), leer = ohne Gruppe
        // Agent aus dem gespeicherten Zustand (QTMUX-85). Dient als RÜCKFALL für
        // sessionConfig(): Wurde die Session ohne Agenten wiederhergestellt (Schalter
        // aus), hat sie zur Laufzeit keinen — ohne diesen Halt würde das Beenden den
        // gespeicherten Befehl mit Leer überschreiben und ein späteres Einschalten
        // des Schalters liefe ins Nichts.
        QString agentId;
        QString agentCommand;
        QString agentSessionRef;  // vom Agenten gemeldete Unterhaltungs-ID (QTMUX-98)
        QString agentModel;       // vom Agenten gemeldetes Modell (QTMUX-166)
    };

    /// Verschiebt die Zeile ans Ende des Blocks ihrer eigenen Gruppe (bzw. für
    /// gruppenlose Sessions ans Listenende) und meldet die neue Zeile zurück.
    int regroupRow(int row);
    /// Reines Verschieben ohne Gruppen-Adoption (die macht nur moveSession).
    bool moveRowInternal(int from, int to);
    /// Verschiebt den zusammenhängenden Zeilenblock [first..last] vor die Zielzeile `dest`
    /// (in aktueller Nummerierung) — als EIN beginMoveRows. Für moveGroup.
    bool moveBlock(int first, int last, int dest);

    QList<Session *> m_sessions;
    std::function<QString(const Session *)> m_nameRule;   // s. setNameRule
    QList<SessionConfig> m_configs;   // parallel zu m_sessions
    QTimer *m_cwdPoll = nullptr;      // pollt das Arbeitsverzeichnis aller Sessions
    QTimer *m_stallPoll = nullptr;    // QTMUX-139: läuft nur bei eingeschalteter Erkennung
    QElapsedTimer m_stallClock;       // monotone Uhr für die Abtastungen
    int m_stallMinutes = kDefaultStallMinutes;

    /// Sperre nachführen: bei jedem Aktivitätswechsel, beim Anlegen/Schließen einer
    /// Session und beim Umlegen des Schalters. Idempotent — setActive prüft selbst.
    void updateSleepInhibit();
    bool m_preventSleep = false;      // Vorgabe AUS (Anwender-Entscheidung)
    bool m_announceHyperlinks = false; // Vorgabe AUS, s. announceHyperlinks()
    SleepInhibitor m_sleepInhibitor;
    int m_activeRow = -1;
    Session *newSession();
    QString m_nextUid;                // s. setNextSessionUid
    bool m_restoring = false;         // unterdrückt Persistierung während restoreState()
    bool m_shuttingDown = false;      // App-Quit: kein Auto-Remove/Save mehr (Zustand ist gesichert)
};

} // namespace qtmux
