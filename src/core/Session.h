#pragma once

#include <QObject>
#include <QString>
#include <QDateTime>
#include <QElapsedTimer>

#include "AgentModelSource.h"
#include "TypedLine.h"
#include "OwnerDraft.h"
#include "PromptQueue.h"
#include "Pty.h"
#include "SshQuestion.h"
#include "StallDetector.h"
#include "AgentPresence.h"
#include "CloseRule.h"
#include <memory>
#include <optional>

#include "ITerminalBackend.h"

QT_FORWARD_DECLARE_CLASS(QTimer)

namespace qtmux {

struct AgentInfo;

class VtScreen;

/// Vorrangregel fürs Arbeitsverzeichnis (QTMUX-108), Gui-frei und damit prüfbar:
/// Ein von der Shell SELBST gemeldeter **lokaler** Pfad (OSC 7) schlägt den gepollten
/// Wert aus `Pty::currentWorkingDirectory()`. Fehlt die Meldung — oder gehört sie zu
/// einem fremden Rechner —, bleibt es beim bisherigen Weg.
/// 🔑 Warum die Meldung gewinnt: Der gepollte Wert ist bei PowerShell schlicht falsch
/// (`Set-Location` lässt das Win32-Arbeitsverzeichnis stehen), und bei `ssh`/Containern
/// beschreibt er den lokalen Client statt dessen, was der Anwender sieht.
/// 🔑 Warum ein FREMDER Host hier nicht gewinnt: Dieser Wert wird weiterverwendet, um
/// Sessions zu persistieren und das Verzeichnis an neue Shells zu vererben — ein Pfad
/// von einer anderen Maschine existiert hier womöglich gar nicht.
QString effectiveWorkingDirectory(const QString &reported, bool reportedIsLocal,
                                  const QString &polled);

/// Eine Terminal-Session: bündelt ein Backend (PTY/SSH/Serial/App) mit seinem
/// VT-Screen und verdrahtet beide. Backend-agnostisch — die UI spricht nur mit Session.
class Session : public QObject {
    Q_OBJECT
    // Laufzeit-eindeutige Session-ID (Counter, konstant über die Session-Lebensdauer).
    // Für QML lesbar (z. B. Agenten-Benachrichtigungs-Abos im Einstellungen-Dialog).
    Q_PROPERTY(int sessionId READ id CONSTANT)
    /// Seit wann die Nummer zu dieser Sitzung gehört. Jeder Lauf von QTmux zählt neu.
    Q_PROPERTY(qint64 numberSinceMs READ numberSinceMs CONSTANT)
    Q_PROPERTY(QString title READ title NOTIFY titleChanged)
    Q_PROPERTY(int state READ stateInt NOTIFY stateChanged)
    Q_PROPERTY(QString agentId READ agentId NOTIFY agentChanged)
    Q_PROPERTY(bool needsAttention READ needsAttention NOTIFY attentionChanged)
    Q_PROPERTY(int activity READ activityInt NOTIFY activityChanged)
    // Backend-Typ als int (Shell 0, Ssh 1, Serial 2, App/Plugin 3) — die eingeklappte
    // Seitenleiste wählt daraus ihr Icon. NOTIFY statt CONSTANT, weil `attachBackend`
    // den Typ erst nach dem Konstruktor setzt.
    Q_PROPERTY(int backendType READ typeInt NOTIFY backendTypeChanged)
    // Zeitpunkt des letzten Aktivitätswechsels (ms seit Epoche), damit die Oberfläche
    // „wartet seit 40 s" ausrechnen kann. Wechselt genau mit `activityChanged`.
    Q_PROPERTY(qint64 activitySinceMs READ activitySinceMs NOTIFY activityChanged)
    Q_PROPERTY(QString lastNotification READ lastNotification NOTIFY notificationChanged)
    // Fortschritt (OSC 9;4): aktiv? + state (1=normal,2=Fehler,3=unbestimmt,4=pausiert) + 0..100.
    Q_PROPERTY(bool progressActive READ progressActive NOTIFY progressChanged)
    Q_PROPERTY(int progressState READ progressState NOTIFY progressChanged)
    Q_PROPERTY(int progressValue READ progressValue NOTIFY progressChanged)
    // True, wenn in dieser Session ein Agent läuft, der sich per MCP als Controller
    // angemeldet hat (Sidebar zeigt dann einen roten Tab). Reiner Laufzeitzustand.
    Q_PROPERTY(bool mcpController READ mcpController NOTIFY mcpControllerChanged)
    // Gecachtes Arbeitsverzeichnis (nur Shell-Sessions). Wird periodisch über
    // refreshWorkingDirectory() aktualisiert; Sidebar zeigt es klein unter dem Titel.
    Q_PROPERTY(QString workingDirectory READ workingDirectory NOTIFY workingDirectoryChanged)
    // Frei wählbarer Gruppenname (QTMUX-42): fasst in der Sidebar die Sessions
    // zusammen, die gemeinsam an einer Sache arbeiten. Leer = ohne Gruppe.
    Q_PROPERTY(QString group READ group NOTIFY groupChanged)
    // Window-Zugehörigkeit (QTMUX-83, B1): jede Session ist ein Pane genau eines Windows.
    // -1 = (noch) keinem Window zugeordnet. Adressierung bleibt über die stabile id().
    Q_PROPERTY(int windowId READ windowId WRITE setWindowId NOTIFY windowIdChanged)
    // Rastergröße (QTMUX-120), für das Statusleisten-Feld „80×24".
    // 🔑 Bewusst HIER und nicht am TerminalItem: Das Item meldet seine Größe erst nach
    // der 60-ms-Entprellung an die Session (QTMUX-86, applyPendingResize). Wer die
    // Anzeige an das Item bindet, sieht die transienten Zwischenwerte — beim
    // Window-Wechsel und beim Teilen also kurz Unsinn wie 80×2. Was hier steht, ist
    // genau das, was auch im PTY angekommen ist.
    Q_PROPERTY(int cols READ cols NOTIFY sizeChanged)
    Q_PROPERTY(int rows READ rows NOTIFY sizeChanged)
    // Git-Branch des Arbeitsverzeichnisses (QTMUX-58). Leer = kein Repository, kein
    // lokales Verzeichnis oder ein gemeldetes Verzeichnis auf einem FREMDEN Rechner.
    Q_PROPERTY(QString gitBranch READ gitBranch NOTIFY gitBranchChanged)
    Q_PROPERTY(bool gitDetached READ gitDetached NOTIFY gitBranchChanged)
    // Anzahl eingereihter Prompts (QTMUX-90) — treibt das Zaehler-Abzeichen auf der Kachel.
    /// Startzeilen einer SSH-Sitzung warten, und ob die Anmeldung vorbei ist, lässt sich nicht feststellen (Windows). Dann schickt
    /// sie der erste gemeldete Prompt oder der Mensch (`sendLoginScriptNow`).
    /// Das Profil nennt ein Passwort, ssh fragt danach, und QTmux trägt es nicht ein, der Mensch tippt es. Der Wert nennt den Grund.
    Q_PROPERTY(int passwordByHand READ passwordByHandInt NOTIFY passwordByHandChanged)
    Q_PROPERTY(bool loginScriptHeld READ loginScriptHeld NOTIFY loginScriptHeldChanged)
    Q_PROPERTY(int queuedCount READ queuedCount NOTIFY queueChanged)
    // Vorrang der Eingabe des Menschen: Er hat in dieser Session getippt und noch nicht
    // abgeschickt. Solange das steht, wartet die Warteschlange, und MCP `send_text`/
    // `send_keys` schreiben nicht hinein. Regel: OwnerDraft.h.
    Q_PROPERTY(bool ownerTyping READ ownerTyping NOTIFY ownerTypingChanged)
    Q_PROPERTY(qint64 ownerTypingSinceMs READ ownerTypingSinceMs NOTIFY ownerTypingChanged)
    // Anzeigetext „Von … — Nachricht wartet“ für die Kachel: gesetzt, solange Einträge
    // NUR deshalb warten, weil der Mensch tippt. Leer sonst.
    Q_PROPERTY(QString queueNote READ queueNote NOTIFY queueNoteChanged)
    // Stillstand (QTMUX-139): der Agent zeigt „arbeitet", der Bildschirm steht aber seit
    // der eingestellten Schwelle still. `stallNote` ist der Anzeigetext dazu (leer, solange
    // nichts steht) und zählt die Minuten mit.
    Q_PROPERTY(bool stalled READ stalled NOTIFY stallChanged)
    Q_PROPERTY(QString stallNote READ stallNote NOTIFY stallChanged)
public:
    enum class Type { Shell, Ssh, Serial, App };
    Q_ENUM(Type)

    // Werte bewusst kompatibel mit der Sidebar-Ring-Logik (1=grün, 2=gelb, 3=rot, 4=grau).
    enum class Activity { Idle = 0, Running = 1, Waiting = 2, Error = 3, Closed = 4 };
    Q_ENUM(Activity)

    explicit Session(QObject *parent = nullptr);
    ~Session() override;

    /// Übernimmt Besitz des Backends und verbindet es mit einem frischen VtScreen.
    void attachBackend(ITerminalBackend *backend, Type type, int cols, int rows);

    /// Ist der PTY-Host dieser Session **ConPTY** (Windows, lokale Shell oder System-ssh
    /// über `PtyBackend`)? `attachBackend` setzt den Wert selbst; der Setter ist für
    /// Tests da, die das ConPTY-Verhalten mit aufgezeichneten Bytes auf jeder Plattform
    /// prüfen.
    ///
    /// 🔑 ConPTY ist kein durchreichender PTY, sondern führt einen eigenen Bildschirm-
    /// puffer und malt ihn bei Bedarf **neu** — beim Start mit `ESC[2J ESC[H`, bei jeder
    /// Größenänderung nach seinem eigenen Umbruch ab `ESC[H`. Daraus folgen zwei Regeln,
    /// beide am Windows-11-Mitschnitt belegt (Clink-Auftrag 2026-11-03):
    ///   1. Reflow im VtScreen einschalten (`VtScreen::setReflow`), sonst fehlen nach
    ///      einer Größenänderung Zeilen im Verlauf.
    ///   2. Ein wiederhergestellter Verlauf (QTMUX-130) gehört VOR der ersten
    ///      ConPTY-Ausgabe komplett in den Scrollback — das Start-`ESC[2J` löschte sonst
    ///      seinen zuletzt sichtbaren Bildschirm samt Wiederherstellungs-Marker.
    /// Unter macOS/Linux (forkpty) gilt beides nicht: dort bleibt alles wie bisher.
    void setConPtyHost(bool on);
    bool conPtyHost() const { return m_conPtyHost; }

    int id() const { return m_id; }
    qint64 numberSinceMs() const { return m_numberSinceMs; }
    /// Dauerhafte Kennung der Sitzung (QTMUX-166): eine UUID, die im Pane-Eintrag
    /// gespeichert wird und einen Neustart übersteht. `id()` ist ein Zähler der laufenden
    /// Anwendung und nach jedem Neustart neu vergeben; wer eine Sitzung über einen
    /// Neustart hinweg wiederfinden will (Aufträge, Rollen), nimmt diese.
    QString uid() const { return m_uid; }
    /// Die gespeicherte Kennung übernehmen. Nur eine wohlgeformte UUID wird angenommen
    /// (sie landet in einer Umgebungsvariable); sonst bleibt die eigene. Liefert, ob.
    bool setUid(const QString &uid);
    /// Ist `uid` eine wohlgeformte UUID (36 Zeichen, mit Bindestrichen, ohne Klammern)?
    static bool isValidUid(const QString &uid);
    Type type() const { return m_type; }
    QString title() const { return m_title; }
    /// Sichtbarer Bildschirm als Klartext (für externe Steuerung / MCP).
    QString screenText() const;
    /// Gesamte Scrollback-Historie als Klartext (für externe Steuerung / MCP).
    QString scrollbackText() const;
    /// Aktuelles Arbeitsverzeichnis (für Persistenz und die Vererbung an neue Shells):
    /// bevorzugt das von der Shell gemeldete lokale Verzeichnis (OSC 7, QTMUX-108),
    /// sonst die Abfrage am Backend. Regel in effectiveWorkingDirectory().
    QString currentWorkingDirectory() const;
    /// Gecachtes Arbeitsverzeichnis (siehe refreshWorkingDirectory). Leer bei
    /// Nicht-Shell-Sessions (SSH/Seriell/Plugin haben kein sinnvolles lokales CWD).
    QString workingDirectory() const { return m_workingDir; }
    /// Rechnername aus der letzten OSC-7-Meldung, wenn das Verzeichnis auf einem
    /// FREMDEN Rechner liegt (SSH, Container) — sonst leer. Rein informativ; der Pfad
    /// steht dann trotzdem in workingDirectory(), taugt aber nicht als lokales Ziel.
    QString workingDirectoryHost() const { return m_reportedLocal ? QString() : m_reportedHost; }
    /// Liegt das angezeigte Arbeitsverzeichnis auf einem fremden Rechner?
    bool workingDirectoryIsRemote() const { return m_cwdReported && !m_reportedLocal; }
    /// Fragt das Arbeitsverzeichnis live ab (nur Shell) und meldet bei Änderung
    /// workingDirectoryChanged. Vom SessionModel periodisch aufgerufen (CWD ändert
    /// sich nur gelegentlich → günstiges Polling statt teurer Abfrage je Repaint).
    /// Meldet die Shell selbst (OSC 7, QTMUX-108), unterbleibt das Pollen ganz — die
    /// Meldung ist genauer und würde sonst vom gepollten Wert wieder überschrieben.
    void refreshWorkingDirectory();

    /// Git-Branch des Arbeitsverzeichnisses (QTMUX-58); bei detached HEAD der kurze SHA.
    /// Leer, wenn dort kein Repository liegt.
    QString gitBranch() const { return m_gitBranch; }
    bool gitDetached() const { return m_gitDetached; }
    /// Warteschlange der Eingaben (QTMUX-90). Gehoert der Session; die Abgabe-Regel
    /// liegt Gui-frei in mayDispatchNext(), die Uhr fuer msSinceLastOutput fuehrt die
    /// Session (sie sieht als Einzige den Backend-Output).
    PromptQueue *promptQueue() const { return m_queue.get(); }
    int queuedCount() const;
    /// Reiht Text ein (oder schickt ihn sofort, wenn die Session gerade frei ist).
    /// Liefert false, wenn der Text abgewiesen wurde (leer nach dem Trimmen).
    /// `sender` ist ein Anzeigetext für den Absender (leer = unbekannt); er steht an der
    /// Kachel und in der MCP-Antwort, solange der Eintrag wartet.
    Q_INVOKABLE bool queueText(const QString &text, const QString &sender = QString());

    // --- Vorrang der Eingabe des Menschen ------------------------------------
    /// Eingang für ECHTE Tastendrücke aus der Oberfläche: führt den Merker nach
    /// (OwnerDraft.h) und schreibt dann wie `write`. 🔑 `write`, `writePasted` und
    /// `writeWithEnter` bleiben der Weg für alles Maschinelle (MCP, Warteschlange,
    /// Mausrad) und fassen den Merker nicht an: Die Herkunft kennt nur der Aufrufer, an
    /// den Bytes ist sie nicht zu erkennen (Tastatur und MCP `send_keys` erzeugen
    /// dieselben).
    void writeFromUser(const QByteArray &data);
    /// Eingang für eine Einfügung des Menschen (Zwischenablage); rahmt wie `writePasted`.
    void pasteFromUser(const QByteArray &data);
    /// Hat der Mensch hier getippt und noch nicht abgeschickt?
    bool ownerTyping() const { return m_ownerDraft.pending(); }
    /// Zeitpunkt der ersten Taste des laufenden Entwurfs (ms seit Epoche), 0 = keiner.
    qint64 ownerTypingSinceMs() const { return m_ownerDraft.pending() ? m_ownerTypingSinceMs : 0; }
    /// Gibt die Eingabe ausdrücklich frei (Mensch in der Oberfläche: „meine Zeile ist
    /// leer“). Wartende Einträge gehen danach nach der normalen Regel hinaus.
    Q_INVOKABLE void releaseOwnerDraft();
    /// Vermerkt, dass eine MASCHINELLE Eingabe die Zeile abgeschickt hat (erzwungenes
    /// `send_text` mit Enter): Was der Mensch dort stehen hatte, ist mit hinausgegangen,
    /// der Merker fällt also.
    void noteLineSubmittedByAutomation();
    QString queueNote() const { return m_queueNote; }

    // --- Nachrichten-Eingang des Agenten (AgentInbox.h) ----------------------
    /// Vom Agenten SELBST gemeldete Gegenstelle für Nachrichten ohne Eingabezeile
    /// (MCP `set_agent_inbox`). Reiner Laufzeitzustand, nie persistiert: Der Socket
    /// gehört zum laufenden Agentenprozess und ist nach dessen Ende wertlos.
    /// Nicht zu verwechseln mit `agentSessionRef` (Fortsetzungs-Kennung, QTMUX-98).
    void setAgentInbox(const QString &kind, const QString &address, const QString &version);
    void clearAgentInbox();
    bool hasAgentInbox() const { return !m_inboxAddress.isEmpty(); }
    QString agentInboxKind() const { return m_inboxKind; }
    QString agentInboxAddress() const { return m_inboxAddress; }
    QString agentInboxVersion() const { return m_inboxVersion; }
    /// Letzte Notiz zu einer zugestellten Nachricht (Absender), für Kachel und MCP.
    void noteMessageDelivered(const QString &sender);
    /// Millisekunden seit der letzten Backend-Ausgabe; < 0 = noch nie etwas empfangen.
    qint64 msSinceLastOutput() const;

    /// Führt den Branch nach; vom SessionModel im selben Takt wie das CWD gerufen.
    ///
    /// 🔑 Bewusst eine EIGENE Methode und nicht Teil von refreshWorkingDirectory():
    /// Letzteres steigt bei OSC-7-Sessions sofort wieder aus (die Shell meldet ja selbst) —
    /// der Branch würde dann genau dort nie aktualisiert. Und er muss ohnehin unabhängig
    /// vom Verzeichnis geprüft werden: `git checkout` wechselt den Branch, OHNE dass sich
    /// das Arbeitsverzeichnis ändert.
    ///
    /// ⚠️ Bei einem Verzeichnis auf einem FREMDEN Rechner (OSC 7 aus SSH/Container) bleibt
    /// der Branch leer. Der gemeldete Pfad existiert hier womöglich auch — dann wäre es ein
    /// ANDERES Repository, und die Kachel zeigte einen Branch, der mit der Sitzung nichts
    /// zu tun hat. Leer ist die einzig ehrliche Antwort.
    void refreshGitBranch();

    /// PID des zugrundeliegenden Prozesses (Shell), oder -1 — für MCP-Zuordnung.
    qint64 processId() const { return m_backend ? m_backend->processId() : -1; }
    QString agentId() const { return m_agentId; }
    /// Die Kommandozeile, mit der zuletzt ein Agent gestartet wurde (z. B.
    /// "claude --dangerously-skip-permissions"). Wird beim Erkennen in observeInput
    /// gesichert und über den Blatt-`cfg` persistiert (QTMUX-85). Leer = kein Agent.
    QString agentCommand() const { return m_agentCommand; }

    /// Vom Agenten SELBST gemeldete Kennung seiner laufenden Unterhaltung
    /// (QTMUX-98, MCP `set_agent_session`). Undurchsichtige Zeichenkette — QTmux
    /// legt sie nur ab und setzt sie später in die Fortsetzungs-Vorlage ein.
    /// 🔑 QTmux kann sie NICHT selbst ermitteln: Der Agent ist ein fremdes Programm
    /// im PTY, er setzt seine ID erst zur Laufzeit (bei Claude Code sichtbar nur in
    /// der Umgebung seiner Kindprozesse), hält seine Verlaufsdatei nicht offen, und
    /// `/resume` wechselt sie mitten im Betrieb. Melden ist der einzige belastbare
    /// Weg — dieselbe Linie wie bei den Agenten-Ereignissen (QTMUX-30).
    QString agentSessionRef() const { return m_agentSessionRef; }
    void setAgentSessionRef(const QString &ref);
    /// Vom Agenten gemeldetes Modell (QTMUX-166). Nur eine Auskunft: Beim Fortsetzen
    /// bringt der Agent sein Modell selbst zurück.
    QString agentModel() const { return m_agentModel; }
    /// Woher es stammt; ohne Modell immer `None` (QTMUX-214).
    AgentModelSource agentModelSource() const {
        return m_agentModel.isEmpty() ? AgentModelSource::None : m_agentModelSource;
    }
    void setAgentModel(const QString &model, AgentModelSource source);
    /// Der Agent hat sich gemeldet, ohne ein Modell zu nennen.
    void noteReportWithoutModel() { m_agentModelSource = afterReportWithoutModel(m_agentModelSource); }

    // --- Agent läuft / läuft nicht mehr (QTMUX-166, Regeln in AgentPresence.h) ---
    /// Der Prozess dieser Sitzung IST ein Agent (als `program` gestartet, keine Shell
    /// davor). Vor start() aufrufen. Setzt Kennung und Titel sofort; eine Kennung der
    /// Unterhaltung in der Zeile wird übernommen. Kein Agent in `program`: tut nichts.
    void setProgramAgent(const QString &program);
    bool programIsAgent() const { return m_programIsAgent; }
    /// Weiß diese Sitzung in DIESEM Lauf selbst, ob und welcher Agent in ihr läuft
    /// (erkannt, wiederhergestellt, beendet)? Dann gilt ihr Stand, auch ein leerer —
    /// sonst der beim Wiederherstellen nur vorgemerkte (SessionModel::sessionConfig).
    bool agentStateKnown() const { return m_agentStateKnown; }
    /// Wer hält das Terminal gerade? Nur für lokale Shells feststellbar.
    Foreground foreground() const;
    /// Was mit dieser Sitzung endete, wenn man sie jetzt schließt (QTMUX-221); `openTask` weiß nur das
    /// Auftragsbuch. Strenger als `foreground()`: Auch eine zweite Shell im Vordergrund zählt als Programm,
    /// denn ein laufendes Skript heißt ebenso. `program`: Name des Vordergrundprogramms, falls messbar.
    closerule::Facts closeFacts(QString *program = nullptr) const;
    /// Im Takt des Modells aufrufen: stellt fest, ob der vermerkte Agent noch läuft,
    /// und vergisst ihn, wenn die Shell zurück ist und er fort ist.
    void refreshAgentPresence();
    /// Nur für Tests: Vordergrund und „Gruppe lebt“ vorgeben statt am PTY messen.
    void setPresenceProbeForTest(Foreground fg, bool agentGroupAlive);
    void setAgentStartAgeForTest(qint64 ms) { m_agentStartAgeForTest = ms; }
    const QString &typedLineForTest() const { return m_inputLine.text(); }

    /// Der EINE frische Versuch für den Fall, dass das Fortsetzen der Unterhaltung
    /// scheitert (QTMUX-166, `AgentRegistry::restorePlan`): Endet der wiederhergestellte
    /// Agent gleich nach dem Start, ohne dass jemand etwas eingegeben hat, wird `line`
    /// abgesetzt und `ref` gilt als seine Kennung. Danach ist der Versuch verbraucht.
    /// Leere Zeile = kein Versuch.
    void setResumeFallback(const QString &line, const QString &ref);
    /// Für einen Agenten, der das PROGRAMM der Sitzung ist: die Zeile des einen frischen
    /// Versuchs, wenn sein Ende ein gescheitertes Fortsetzen war (sonst leer). Verbraucht
    /// den Versuch. Das Backend fragt danach, bevor es schließt (PtyBackend::setRespawn).
    QString takeProgramRetry();
    bool hasResumeFallback() const { return !m_resumeFallback.isEmpty(); }
    /// 0 = nicht wiederhergestellt · 1 = frisch gestartet · 2 = Fortsetzung angefordert
    /// · 3 = frisch gestartet, NACHDEM das Fortsetzen gescheitert war.
    int agentRestoreNote() const { return m_agentRestoreNote; }
    /// Was aus dem Agenten beim Wiederherstellen wurde (`RestoreOutcome` als Zahl,
    /// QTMUX-166); 0 = kein wiederhergestellter Agent. Wird 9 (ResumeFailed), wenn das
    /// Fortsetzen scheitert, und wieder 0, sobald der Agent endet oder neu gestartet wird.
    int restoreOutcome() const { return m_restoreOutcome; }
    /// Die Vorhersage aus dem gespeicherten Stand; -1 = dort stand keine.
    int restorePredicted() const { return m_restorePredicted; }
    void setRestoreOutcome(int outcome, int predicted);

    /// Vermerkt einen beim Neustart wiederhergestellten Agenten (QTMUX-85): setzt
    /// Kennung, Sidebar-Titel und die gemerkte Kommandozeile.
    /// 🔑 Die Kennung MUSS explizit gesetzt werden: gestartet wird der Agent über das
    /// Login-Script, und runLoginScript() schreibt direkt ans Backend — es läuft damit
    /// an observeInput vorbei, der Agent würde sonst nie erkannt (kein Ring, kein Titel).
    /// `commandLine` ist die Original-Zeile OHNE Fortsetzungs-Argumente, damit sich
    /// `--continue` über mehrere Neustarts nicht aufsummiert; die tatsächlich
    /// abgesetzte Zeile kommt als Login-Script über setLoginScript() herein.
    /// `resuming` sagt, ob die Startzeile Fortsetzungs-Argumente trägt — der
    /// Ehrlichkeits-Marker (markRestored) macht daraus eine sichtbare Zusatzzeile.
    /// 🔑 Stufe-2b-Regel (2026-08-13): Die Kette riss 2026-08-07 STILL (leere
    /// Kennung → kommentarlos frischer Start → „mal geht's, mal nicht"). Ob
    /// fortgesetzt wird oder nicht, muss darum ohne Nachfrage ablesbar sein.
    void setRestoredAgent(const QString &agentId, const QString &commandLine,
                          bool resuming = false);
    bool needsAttention() const { return m_needsAttention; }
    Activity activity() const { return m_activity; }
    int activityInt() const { return static_cast<int>(m_activity); }
    int typeInt() const { return static_cast<int>(m_type); }
    qint64 activitySinceMs() const { return m_activitySinceMs; }
    /// Hat diese Session ihren Zustand jemals SELBST gemeldet — über OSC-133-Marker der
    /// Shell-Integration oder MCP `set_activity`?
    ///
    /// ⚠️ Wichtig für alles, was aus der Aktivität Konsequenzen zieht (QTMUX-89): Der
    /// Startwert von `m_activity` ist `Running`, damit der Sidebar-Ring sofort grün ist.
    /// Ohne Shell-Integration bleibt er das für immer — eine Session am untätigen Prompt
    /// sähe also dauerhaft „beschäftigt" aus. Wer daraus etwas ableitet, muss deshalb
    /// zuerst hier fragen: ungemeldet heißt **unbekannt**, nicht „arbeitet".
    bool activityReported() const { return m_activityReported; }
    QString lastNotification() const { return m_lastNotification; }
    /// Absender, den `lastNotification` nennt („#<id> <titel>“), sonst leer. Damit kann der
    /// MCP-Server ihn unter der Rechte-Regel schwärzen (QTMUX-169).
    QString lastNotificationSender() const { return m_lastNotificationSender; }
    bool mcpController() const { return m_mcpController; }
    bool progressActive() const { return m_progressActive; }
    int progressState() const { return m_progressState; }
    int progressValue() const { return m_progressValue; }

    /// Meldet, dass in dieser Session der steuernde MCP-Agent läuft (roter Tab).
    void setMcpController(bool on);

    /// Gruppenname (QTMUX-42), leer = ohne Gruppe. Gesetzt wird er über
    /// SessionModel::setSessionGroup — nur das Model hält die Sidebar-Reihenfolge
    /// blockweise sortiert und persistiert die Zuordnung.
    QString group() const { return m_group; }
    void setGroup(const QString &g);
    int windowId() const { return m_windowId; }
    void setWindowId(int w) { if (w == m_windowId) return; m_windowId = w; emit windowIdChanged(); }

    /// Rastergröße (QTMUX-120). Bis zum ersten resize() stehen hier die Startwerte
    /// 80×24 — das ist eine Annahme, kein gemessener Wert. Sie wird binnen ~60 ms vom
    /// echten Raster des Panes abgelöst (TerminalItem::applyPendingResize).
    int cols() const { return m_cols; }
    int rows() const { return m_rows; }

    /// Beendet den zugrundeliegenden Prozess/die Verbindung (für sauberes App-Quit).
    void shutdown();

    /// Markiert die Session als aktiv (sichtbar/fokussiert). Aktivieren löscht
    /// einen anstehenden Aufmerksamkeits-Hinweis.
    void setActive(bool active);

    /// Login-Script (Auto-Befehle nach Verbindungsaufbau, QTMUX-23): eine Zeile = ein
    /// Befehl. Wird EINMAL gesendet, sobald die Shell bereit ist — bei Shell-Integration
    /// am ersten OSC-133-Prompt, sonst per Fallback-Timer nach dem ersten Output.
    /// Vor start() setzen. Gedacht für key-/agent-authentifizierte bzw. nicht-interaktive
    /// Verbindungen (bei einer Passwortabfrage könnte der Fallback-Timer zu früh senden).
    void setLoginScript(const QString &s);
    bool sshPasswordPending() const { return m_sshPasswordPending; }
    bool holdsSshPassword() const { return !m_sshPassword.isEmpty(); }   // noch im Speicher?
    bool loginScriptPending() const { return m_loginScriptPending; }
    enum class ByHand { No, Windows, ViaAnother, Unsure, NewKey, SilentKeys };   // … · Zwischenrechner · Rechner nicht zuzuordnen · Hostschlüssel war nicht bekannt · nicht zu erkennen
    Q_ENUM(ByHand)
    ByHand passwordByHand() const { return m_passwordByHand; }
    int passwordByHandInt() const { return int(m_passwordByHand); }
    bool loginScriptHeld() const { return m_loginHeld; }
    Q_INVOKABLE void sendLoginScriptNow() { runLoginScript(); }
    void setTerminalModeForTest(Pty::Mode m) { m_modeForTest = m; }

    /// SSH-Passwort-Auto-Fill (QTMUX-22-Integration): das Geheimnis wird EINMAL an die
    /// erste erkannte Passwort-Eingabeaufforderung (`password:`) im Output gesendet —
    /// genau wie ein getipptes Passwort (ssh liest es von seinem PTY, mit Echo aus).
    /// Vor start() setzen; NICHT persistiert (restaurierte Sessions füllen nicht erneut
    /// aus). Nur einmal senden vermeidet Lockout-Schleifen bei falschem Passwort.
    void setSshPassword(const QString &pw);

    /// Setzt den Anzeigetitel (z. B. Portname für serielle Sessions).
    void setTitle(const QString &t);
    BackendState state() const { return m_backend ? m_backend->state() : BackendState::Closed; }
    int stateInt() const { return static_cast<int>(state()); }

    /// Vom Agenten gemeldetes Ereignis (MCP post_event ODER OSC 777;qtmux-event): in den
    /// Ereignis-Bus einspeisen, als Sidebar-Notiz spiegeln und bei 'question'/'error'
    /// Aufmerksamkeit wecken (nur wenn die Session nicht fokussiert ist). Ein Agent PUSHT
    /// so — QTmux leitet nichts aus dem Bildschirm ab (QTMUX-30).
    void reportAgentEvent(const QString &kind, const QString &text);
    /// Explizite Aufmerksamkeits-Anforderung eines Agenten (MCP needs_attention);
    /// optionaler Hinweistext landet als Sidebar-Notiz.
    void flagAttention(const QString &note = QString());
    /// Aufmerksamkeits-Markierung wieder löschen (MCP clear_attention).
    void clearAttention();
    /// Vom Agenten gepushter Dauerzustand (MCP set_activity) → färbt den Sidebar-Ring:
    /// "idle" (dim), "busy" (grün), "waiting" (amber), "error" (rot). Unbekannt = ignoriert.
    /// Nötig, weil Agenten-TUIs keine OSC-133-Marker senden (QTMUX-30, kein Scraping).
    void requestActivity(const QString &state);

    VtScreen *screen() const { return m_screen.get(); }

    // --- Stillstand-Erkennung (QTMUX-139) -------------------------------------
    /// Schwelle in ms; `<= 0` schaltet die Erkennung ab (ein bestehender Stillstand löst
    /// sich bei der nächsten Abtastung auf). Gesetzt vom SessionModel aus der Einstellung.
    void setStallThresholdMs(qint64 ms) { m_stall.setThresholdMs(ms); }
    void setStallMaxGapMs(qint64 ms) { m_stall.setMaxGapMs(ms); }
    /// Eine Abtastung im Takt des SessionModel; `nowMs` ist eine MONOTONE Uhr (kein
    /// Wanduhr-Wert — eine Zeitumstellung darf keinen Stillstand erzeugen).
    /// Nur Sessions mit erkanntem Agenten UND belegtem Merkmal in der AgentRegistry
    /// werden bewertet; alles andere gilt nie als stillstehend.
    void sampleStall(qint64 nowMs);
    bool stalled() const { return m_stall.stalled(); }
    /// Wie lange der Bildschirm schon unverändert steht (nur bei `stalled()`, sonst 0).
    qint64 stalledForMs() const { return m_stall.stalled() ? m_stallLastNowMs - m_stall.unchangedSinceMs() : 0; }
    QString stallNote() const { return m_stallNote; }

    /// Wiederhergestellten Scrollback übernehmen (QTMUX-130) — er wird NICHT sofort
    /// eingespielt, sondern bis zur ersten echten Terminalgröße zurückgehalten.
    ///
    /// 🔑 Warum die Verzögerung: `serializeAnsi` schreibt weiche Umbrüche bewusst OHNE
    /// CRLF, damit das Terminal beim Einspielen selbst auf die aktuelle Breite umbricht.
    /// Beim Restore steht die Session aber noch auf den Startwerten 80×24 — die echte
    /// Breite kommt erst über `TerminalItem::applyPendingResize` (Layout + 60 ms
    /// Entprellung, QTMUX-86). Sofort eingespielt würde der Verlauf also bei 80 Spalten
    /// hart in Zellen umbrochen, und `vterm_set_size` reflowt den Scrollback nicht mehr:
    /// der falsche Umbruch wäre eingefroren — und würde beim nächsten Beenden erneut
    /// gespeichert, heilte also nie von selbst.
    ///
    /// Solange der Verlauf aussteht, puffert die Session auch die Backend-Ausgabe:
    /// sonst stünde ein frisch eintreffendes Prompt ÜBER der wiederhergestellten
    /// Historie statt darunter.
    ///
    /// `lastKnownCols` ist die Breite, bei der der Dump entstand (0 = unbekannt, etwa
    /// bei einer Datei aus einer älteren Fassung). Sie greift NUR im Sicherheitsnetz —
    /// wenn nie eine Messung kommt, weil das Fenster seit dem Neustart nicht sichtbar
    /// war. Dann ist die letzte bekannte Breite die beste verfügbare Näherung; der
    /// geratene Startwert 80 wäre genau der Fehler, um den es hier geht.
    void setPendingHistory(const QByteArray &dump, int lastKnownCols = 0);
    /// true, solange ein Verlauf auf die erste echte Größe wartet. ⚠️ Wer in diesem
    /// Zustand speichert, würde einen leeren Bildschirm sichern und den Dump auf der
    /// Platte damit vernichten — siehe `SessionModel::saveHistoryFor`.
    bool hasPendingHistory() const { return m_historyPending; }
    /// Der zurückgehaltene Verlauf und die Breite, bei der er entstand (0 = unbekannt); leer, wenn keiner aussteht.
    QByteArray pendingHistory() const { return m_historyPending ? m_pendingHistory : QByteArray(); }
    int pendingHistoryCols() const { return m_pendingCols; }

    /// Ehrlichkeits-Marker für wiederhergestellte Sessions: schreibt eine sichtbare,
    /// gedimmt-kursive Trennzeile in den Terminal-Puffer — nach dem wiederhergestellten
    /// Verlauf (falls einer aussteht), sonst als erste Zeile vor dem frischen Prompt.
    /// Grund (2026-08-13 am Neustart gemessen): `RestoreMode::Full` stellt den Verlauf
    /// vollständig wieder her, der Prozess dahinter ist aber IMMER tot — im Test stand
    /// „PROZESS_LEBT_PID …" im Verlauf, während nichts mehr lief. Ein Zustand, der
    /// Kontinuität anzeigt, ohne sie zu haben; der Marker nimmt ihm die Unsichtbarkeit.
    /// `snapshotTime` (mtime des Dumps) macht das Alter des Schnappschusses sichtbar;
    /// ungültig = ohne Zeitangabe (Modus „ohne Verlauf" bzw. Dump fehlt).
    void markRestored(const QDateTime &snapshotTime = QDateTime());

    void start(int cols, int rows);
    void write(const QByteArray &data);

    /// Schreibt `data` und schickt das abschließende Enter zeitlich abgesetzt
    /// hinterher (QTMUX-31) — sonst schlucken TUI-Anwendungen es als Teil eines
    /// vermeintlichen Einfügevorgangs. Bei leerem `data` oder `enterDelayMs <= 0`
    /// geht das Enter sofort raus. Ein noch ausstehendes Enter wird vorher
    /// nachgeholt, damit die Reihenfolge stimmt.
    void writeWithEnter(const QByteArray &data, int enterDelayMs);

    /// Schreibt `data` als EINFÜGUNG: in Bracketed-Paste-Markern (ESC[200~ … 201~),
    /// sofern die Zielanwendung DECSET 2004 aktiviert hat — libvterm sendet die
    /// Marker nur dann (derselbe Weg wie der GUI-Paste). Innerhalb des Rahmens sind
    /// eingebettete \n für die TUI inertes Paste-Material; ihre zeitbasierte
    /// Einfüge-Heuristik ist damit aus dem Spiel (Bugreport: lange send_text-
    /// Nutzlasten wurden gestückelt und Teile mitten im Strom abgeschickt).
    /// ⚠️ Ein in der Nutzlast enthaltenes ESC[201~ wird ENTFERNT — es würde den
    /// Rahmen von innen schließen, und der Rest liefe wieder als Tastendrücke
    /// (Rahmen-Ausbruch). Test: tst_pastewrite::breakoutSequenceIsStripped.
    void writePasted(const QByteArray &data);
    /// writePasted + zeitlich abgesetztes Enter (QTMUX-31). Für Text-Nutzlasten
    /// (send_text, Warteschlange); send_keys bleibt bewusst auf writeWithEnter —
    /// Tastensequenzen in Paste-Markern wären Inhalt statt Tastendrücke.
    void writePastedWithEnter(const QByteArray &data, int enterDelayMs);

    /// Standardverzögerung für das abgesetzte Enter (ms).
    static constexpr int kDefaultEnterDelayMs = 60;
    /// Größenabhängiger Enter-Default für Text-Nutzlasten: Netz für Ziele OHNE
    /// Bracketed Paste (altes conhost schluckt DECSET 2004 teils, bevor es uns
    /// erreicht) — dort muss die Frist die gestückelte Zustellung überdauern.
    /// 60 ms Basis + 1 ms je 8 Byte, gedeckelt bei 2000 ms. Nur als Default;
    /// ein explizit übergebener Wert gewinnt unverändert.
    static int pasteEnterDelayMs(qint64 bytes) {
        return static_cast<int>(qMin<qint64>(kDefaultEnterDelayMs + bytes / 8, 2000));
    }
    void resize(int cols, int rows);

public slots:
    /// OSC 7: von der Shell gemeldetes Arbeitsverzeichnis übernehmen (QTMUX-108).
    /// Öffentlich, weil es der reale Eingang für ein gemeldetes Verzeichnis ist — der
    /// VtScreen verbindet sich darauf, und Tests speisen darüber echte Meldungen ein,
    /// statt eine Test-only-Setter-Attrappe zu brauchen.
    void onWorkingDirectoryReported(const QString &path, const QString &host, bool local);

signals:
    void titleChanged(const QString &title);
    void stateChanged();
    void agentChanged();
    /// Der vermerkte Agent ist beendet; die Sitzung ist wieder eine Shell.
    void agentEnded();
    /// Das Fortsetzen der Unterhaltung ist gescheitert, der Agent wurde frisch gestartet.
    void agentResumeFailed();
    void restoreOutcomeChanged();
    void agentSessionRefChanged();
    void attentionChanged();
    void activityChanged();
    void backendTypeChanged();
    void notificationChanged();
    void mcpControllerChanged();
    void progressChanged();
    void workingDirectoryChanged();
    void gitBranchChanged();
    void loginScriptHeldChanged();
    void passwordByHandChanged();
    void queueChanged();
    void ownerTypingChanged();
    void queueNoteChanged();
    void stallChanged();
    void groupChanged();
    void windowIdChanged();
    void sizeChanged();
    void bell();

private:
    void setActivity(Activity a);
    void flushPendingEnter();                   // ausstehendes Enter jetzt senden (QTMUX-31)
    void writeWithEnterImpl(const QByteArray &data, int enterDelayMs, bool asPaste);
    void raiseAttention();                      // setzt needsAttention (wenn inaktiv)
    void updateStallNote();                     // QTMUX-139: Text + Minuten nachführen
    void observeInput(const QByteArray &data);  // erkennt getippte Agenten-Kommandos
    /// Vermerkt den Start eines Agenten über die Zeile `line`. `keepRef`: eine schon
    /// bekannte Kennung der Unterhaltung bleibt, wenn die Zeile keine trägt
    /// (Wiederherstellung); sonst gilt ein neuer Start als neue Unterhaltung.
    void noteAgentStart(const AgentInfo &agent, const QString &line, bool keepRef);
    /// Die Startzeile des vermerkten Agenten ist JETZT abgesetzt: Uhr stellen und
    /// festhalten, wer in diesem Augenblick das Terminal hält.
    void markAgentLaunched();
    void endAgent();
    /// Der vermerkte Agent läuft nicht mehr: einmal frisch nachstarten, wenn das ein
    /// gescheitertes Fortsetzen war, sonst `endAgent()`.
    void agentGone();
    void noteResumeFailed();      // Ergebnis der Wiederherstellung: Fortsetzen gescheitert
    void clearRestoreOutcome();   // der wiederhergestellte Agent ist fort oder ersetzt
    InputGate inputGate() const;
    Pty::Mode terminalMode() const;
    bool runsSsh() const;
    void watchLogin();                          // SSH: Ist die Anmeldung vorbei?
    void dropSshPassword();
    void askSshForTarget();                     // `ssh -G`, einmal je Sitzung
    void setLoginHeld(bool held);
    void setPasswordByHand(ByHand why);
    void armLoginScript();                      // Fallback-Timer beim ersten Output starten
    void runLoginScript();                      // Login-Script einmalig senden
    void scanForPasswordPrompt(const QByteArray &data);  // SSH-Passwort-Auto-Fill
    void onBell();                              // Bell -> Aufmerksamkeit, wenn inaktiv
    void onNotify(const QString &text);         // OSC 9/777
    void onProgress(int state, int value);      // OSC 9;4
    void onPromptMarker(char kind, int exitCode); // OSC 133
    void onAgentEvent(const QString &kind, const QString &text); // OSC 777;qtmux-event
    void tryDispatchQueued();                   // QTMUX-90: Abgabe pruefen
    void humanInput(const QByteArray &data, HumanInputKind kind);   // Merker nachführen
    void setOwnerDraft(OwnerDraftState next);
    void updateQueueNote();
    void onBackendData(const QByteArray &data); // QTMUX-130: puffern oder durchreichen
    void flushPendingHistory();                 // QTMUX-130: Verlauf + Puffer einspielen

    std::unique_ptr<ITerminalBackend> m_backend;
    std::unique_ptr<VtScreen> m_screen;
    Type m_type = Type::Shell;
    QString m_title = QStringLiteral("Shell");
    QString m_workingDir;      // gecachtes Arbeitsverzeichnis (Polling oder OSC 7)
    std::unique_ptr<PromptQueue> m_queue;      // QTMUX-90
    OwnerDraftState m_ownerDraft;              // Mensch hat getippt, nicht abgeschickt
    qint64 m_ownerTypingSinceMs = 0;
    QString m_queueNote;
    QString m_inboxKind;      // Nachrichten-Eingang des Agenten (leer = keiner gemeldet)
    QString m_inboxAddress;
    QString m_inboxVersion;   // vom Agenten gemeldete eigene Fassung (optional)
    QElapsedTimer m_lastOutput;               // Uhr fuer msSinceLastOutput
    QTimer *m_dispatchTimer = nullptr;        // laeuft nur, solange etwas ansteht
    // QTMUX-130: wiederhergestellter Verlauf, der auf die erste echte Groesse wartet,
    // und die derweil zurueckgehaltene Backend-Ausgabe (Reihenfolge bleibt erhalten).
    QByteArray m_pendingHistory;
    QByteArray m_pendingOutput;
    int     m_pendingCols = 0;                // Breite, bei der der Dump entstand (0 = unbekannt)
    bool    m_historyPending = false;
    bool    m_conPtyHost = false;      // s. conPtyHost()
    QTimer *m_historyTimer = nullptr;         // Sicherheitsnetz, falls nie ein resize kommt
    // Sicherheitsnetz-Frist. Ein Pane wird binnen ~60 ms vermessen (QTMUX-86); so lange
    // zu warten kostet nichts, deckt aber auch einen zaehen Layout-Aufbau ab.
    static constexpr int kHistoryHoldMs = 1500;
    // Notbremse: Ein Backend, das sofort losplappert, darf den Puffer nicht unbegrenzt
    // wachsen lassen. Wird sie erreicht, gilt die Reihenfolge als verloren — das ist
    // immer noch besser als unbegrenzter Speicher.
    static constexpr int kMaxPendingOutput = 1 << 20;   // 1 MiB
    QString m_gitBranch;       // QTMUX-58: Branch bzw. kurzer SHA (detached)
    bool    m_gitDetached = false;
    // OSC 7 (QTMUX-108): hat die Shell ihr Verzeichnis je selbst gemeldet, und gehört
    // die Meldung zu dieser Maschine? Ungemeldet heißt „unbekannt" — dann bleibt der
    // bisherige Polling-Weg unverändert in Kraft.
    bool m_cwdReported = false;
    bool m_reportedLocal = true;
    QString m_reportedDir;     // zuletzt gemeldeter Pfad (getrennt vom Anzeige-Cache)
    QString m_reportedHost;
    QString m_agentId;
    QString m_agentCommand;    // zuletzt erkannte Agenten-Kommandozeile (QTMUX-85)
    // Restore-Note für den Ehrlichkeits-Marker: 0 = kein wiederhergestellter Agent,
    // 1 = Agent startet frisch, 2 = Fortsetzung angefordert (Stufe 2b).
    int m_agentRestoreNote = 0;
    int m_restoreOutcome = 0;      // RestoreOutcome als Zahl, s. restoreOutcome()
    int m_restorePredicted = -1;
    QString m_resumeFallback;        // Zeile des einen frischen Versuchs (QTMUX-166)
    QString m_resumeFallbackRef;
    bool m_inputSinceAgentLaunch = false;   // seit markAgentLaunched() wurde etwas eingegeben
    QElapsedTimer m_backendStart;           // Start des Programms der Sitzung
    QString m_agentSessionRef; // vom Agenten gemeldete Unterhaltungs-ID (QTMUX-98)
    QString m_agentModel;      // vom Agenten gemeldetes Modell (QTMUX-166)
    AgentModelSource m_agentModelSource = AgentModelSource::None;   // gilt nur, solange m_agentModel nicht leer ist
    QString m_group;           // Sidebar-Gruppe (QTMUX-42), leer = ohne Gruppe
    int m_windowId = -1;       // Window-Zugehörigkeit (QTMUX-83, B1), -1 = keins
    TypedLine m_inputLine;     // aktuell getippte Zeile, nur für die Erkennung eines Agentenstarts
    QString m_loginScript;     // Auto-Befehle nach Verbindungsaufbau (QTMUX-23)
    bool m_loginScriptPending = false;  // Login-Script noch zu senden?
    bool m_loginArmed = false;          // Fallback-Timer bereits gestartet?
    bool m_loginHeld = false;
    ByHand m_passwordByHand = ByHand::No;
    QTimer *m_loginWatch = nullptr;     // läuft nur, solange Startzeilen auf die Anmeldung warten
    QElapsedTimer m_rawSince;           // seit wann das Terminal im Rohbetrieb steht …
    qint64 m_rawPid = 0;                // … und für welches Programm das gilt
    std::optional<Pty::Mode> m_modeForTest;
    QString m_sshPassword;              // SSH-Passwort-Auto-Fill (nur entsperrt, flüchtig)
    bool m_sshPasswordPending = false;  // Passwort noch zu senden?
    enum class TargetState { NotAsked, Asking, Known, Unknown };
    TargetState m_targetState = TargetState::NotAsked;
    sshquestion::Target m_target;
    bool m_keyAsked = false, m_keyNew = false, m_keyUnknown = false;   // Hostschlüssel: nach einer Frage · ohne Frage davor neu angenommen · überhaupt neu
    QByteArray m_promptScan;            // gleitender Output-Puffer für die Prompt-Erkennung
    bool m_titleFromAgent = false;
    QString m_titleBeforeAgent;         // Titel, den die Shell vor dem Agenten trug
    bool m_programIsAgent = false;      // der Prozess der Sitzung ist selbst der Agent
    bool m_agentStateKnown = false;     // s. agentStateKnown()
    bool m_promptMarkersSeen = false;   // die Shell meldet ihren Zustand (OSC 133)
    bool m_agentSeenRunning = false;    // seit dem Start lief ein Programm im Vordergrund
    qint64 m_agentGroup = -1;           // dessen Prozessgruppe
    qint64 m_promptGroup = -1;          // wer das Terminal hielt, als die Startzeile kam
    bool m_promptForeign = false;       // … und das war keine Shell (ssh, tmux)
    QElapsedTimer m_agentStart;         // seit die Startzeile abgesetzt wurde
    bool m_presenceForTest = false;
    Foreground m_fgForTest = Foreground::Unknown;
    bool m_groupAliveForTest = false;
    qint64 m_agentStartAgeForTest = -1;
    bool m_active = false;
    bool m_needsAttention = false;
    // QTMUX-139: Stillstand-Erkennung. `m_attentionFromStall` merkt, dass die aktuelle
    // Markierung ALLEIN vom Stillstand stammt — nur dann darf dessen Auflösung sie
    // wieder löschen (eine inzwischen eingetroffene Rückfrage bliebe sonst unsichtbar).
    StallDetector m_stall;
    bool m_attentionFromStall = false;
    QString m_stallNote;
    qint64 m_stallLastNowMs = 0;
    // Der Bildschirm kann sich nur durch Backend-Ausgabe ändern: Kam seit der letzten
    // Abtastung nichts, gelten Fingerabdruck und Merkmal unverändert — ein stehender
    // Agent kostet damit pro Takt keinen Bildschirm-Durchlauf.
    quint64 m_outputSeq = 0;
    quint64 m_stallSampledSeq = ~quint64(0);
    quint64 m_stallFingerprint = 0;
    bool m_stallWorking = false;
    QString m_stallAgent;   // Agent der letzten Abtastung; Wechsel = neu beginnen
    bool m_mcpController = false;
    bool m_progressActive = false;
    int m_progressState = 0;     // 1=normal,2=Fehler,3=unbestimmt,4=pausiert
    int m_progressValue = 0;     // 0..100
    Activity m_activity = Activity::Running;
    // Seit wann gilt m_activity? Beim Anlegen „jetzt", danach bei jedem Wechsel gesetzt.
    qint64 m_activitySinceMs = QDateTime::currentMSecsSinceEpoch();
    bool m_activityReported = false;   // s. activityReported()
    /// Merkt „ab jetzt meldet diese Session selbst" und stößt dabei EINMAL
    /// activityChanged an. Nötig, weil die erste Meldung oft `busy` ist und damit den
    /// Startwert `Running` gar nicht ändert: setActivity meldete dann nichts, und alles,
    /// was an activityChanged hängt (Ruhezustands-Sperre, QTMUX-89), liefe nie an.
    void markActivityReported();
    QString m_lastNotification;
    QString m_lastNotificationSender;
    bool m_commandRunning = false;   // zwischen OSC 133;C und ;D
    bool m_enterPending = false;     // abgesetztes Enter noch offen (QTMUX-31)
    int m_cols = 80;
    int m_rows = 24;
    int m_id = nextId();
    qint64 m_numberSinceMs = QDateTime::currentMSecsSinceEpoch();
    QString m_uid;   // dauerhafte Kennung, s. uid()
    static int nextId();
};

} // namespace qtmux
