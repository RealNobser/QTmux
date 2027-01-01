#include "RestoreReport.h"
#include "Session.h"
#include "TerminalGrid.h"
#include "VtScreen.h"
#include "PtyBackend.h"
#include "SshBackend.h"
#include "SerialBackend.h"
#include "AgentRegistry.h"
#include "GitInfo.h"
#include "AgentEventHub.h"
#include "ColorScheme.h"

#include <QUuid>
#include <QCoreApplication>
#include <QHash>
#include <QTimer>
#include <QStringList>
#include <QRegularExpression>

namespace qtmux {

// So lange nach der ersten Ausgabe (SSH: nach der Anmeldung) gehen Startzeilen hinaus, wenn die Shell keinen Prompt meldet.
static constexpr int kLoginDelayMs = 800;

namespace {

// Macht aus einem rohen Fenstertitel/Programmpfad einen lesbaren Namen:
//   - bekannte KI-Agenten (claude, codex, …)        -> Anzeigename aus AgentRegistry
//   - übliche Shells (powershell/cmd/bash/zsh/…)     -> freundlicher Name
//   - alles andere (z. B. "user@host: ~/projekt")    -> unverändert
// Auf Windows liefert conhost als Titel den vollen exe-Pfad — den wandeln wir so
// z. B. in "PowerShell" bzw. "Eingabeaufforderung".
QString prettifyTitle(const QString &raw) {
    if (raw.isEmpty()) return raw;

    // Clink-Shell (QTMUX-25): das Programm ist die Kommandozeile
    // `cmd.exe /k "<clink.bat>" inject --quiet`. Sie als solche benennen, statt aus
    // ihr einen Basisnamen zu schnitzen. (Greift nur auf den anfänglichen, aus dem
    // Programm abgeleiteten Titel; ein späterer OSC-Titel der Shell ersetzt ihn.)
    if (raw.contains(QLatin1String("clink"), Qt::CaseInsensitive)
        && raw.contains(QLatin1String("cmd"), Qt::CaseInsensitive))
        return QCoreApplication::translate("Shells", "Eingabeaufforderung (Clink)");

    // Basisnamen ohne Pfad ermitteln (Unix '/' wie Windows '\').
    const int slash = qMax(raw.lastIndexOf(QLatin1Char('/')),
                           raw.lastIndexOf(QLatin1Char('\\')));
    const QString base = slash >= 0 ? raw.mid(slash + 1) : raw;

    // Bekannte Agenten über die zentrale Registry erkennen (deckt auch
    // "claude.exe", Pfade und Groß-/Kleinschreibung ab).
    if (const AgentInfo *a = AgentRegistry::detect(base)) return a->displayName;

    // Für den Shell-Abgleich die .exe/.cmd/.bat-Endung strippen.
    QString name = base;
    for (const QString &suf : {QStringLiteral(".exe"), QStringLiteral(".cmd"),
                               QStringLiteral(".bat")}) {
        if (name.endsWith(suf, Qt::CaseInsensitive)) { name.chop(suf.size()); break; }
    }
    const QString lower = name.toLower();

    // "Eingabeaufforderung" ist lokalisierbar (Kontext "Shells"); pro Aufruf
    // übersetzt, damit ein Laufzeit-Sprachwechsel beim nächsten Titel greift.
    if (lower == QLatin1String("cmd"))
        return QCoreApplication::translate("Shells", "Eingabeaufforderung");

    // Eigennamen — sprachunabhängig, daher nicht übersetzt.
    static const QHash<QString, QString> kShells = {
        {QStringLiteral("powershell"), QStringLiteral("PowerShell")},
        {QStringLiteral("pwsh"),       QStringLiteral("PowerShell 7")},
        {QStringLiteral("bash"),       QStringLiteral("Bash")},
        {QStringLiteral("zsh"),        QStringLiteral("Zsh")},
        {QStringLiteral("fish"),       QStringLiteral("fish")},
        {QStringLiteral("sh"),         QStringLiteral("sh")},
        {QStringLiteral("wsl"),        QStringLiteral("WSL")},
    };
    const auto it = kShells.constFind(lower);
    if (it != kShells.constEnd()) return it.value();

    return raw;   // unbekannt -> Originaltitel beibehalten
}

} // namespace

QString effectiveWorkingDirectory(const QString &reported, bool reportedIsLocal,
                                  const QString &polled) {
    if (reportedIsLocal && !reported.isEmpty()) return reported;
    return polled;
}

// QTMUX-90: `PromptQueue` spiegelt `Session::Activity` per ZAHL, damit der Kern die
// Session nicht kennen muss. Hier — an der Anbindungsstelle, wo beide Seiten sichtbar
// sind — wird die Spiegelung festgenagelt. Ohne diesen Wächter würde ein umsortiertes
// oder erweitertes `Activity` lautlos durchrutschen: Aus „arbeitet gerade" würde
// stillschweigend „ist frei", und die Warteschlange schriebe mitten in die laufende
// Ausgabe — genau der Fehler, den QTMUX-90 beheben soll. Ein Verstoß bricht den BUILD,
// nicht erst einen Testlauf.
static_assert(int(Session::Activity::Idle)    == ActivityIdle);
static_assert(int(Session::Activity::Running) == ActivityRunning);
static_assert(int(Session::Activity::Waiting) == ActivityWaiting);
static_assert(int(Session::Activity::Error)   == ActivityError);
static_assert(int(Session::Activity::Closed)  == ActivityClosed);

Session::Session(QObject *parent)
    : QObject(parent), m_queue(std::make_unique<PromptQueue>()) {
    m_uid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    // Der Abgabe-Versuch läuft getaktet, aber NUR solange etwas ansteht — sonst tickte
    // je Session dauerhaft ein Timer, auch wenn niemand die Warteschlange benutzt.
    m_dispatchTimer = new QTimer(this);
    m_dispatchTimer->setInterval(150);
    connect(m_dispatchTimer, &QTimer::timeout, this, &Session::tryDispatchQueued);
    connect(m_queue.get(), &PromptQueue::changed, this, [this]() {
        emit queueChanged();
        updateQueueNote();
        if (m_queue->isEmpty()) m_dispatchTimer->stop();
        else if (!m_dispatchTimer->isActive()) m_dispatchTimer->start();
    });
    // Meldet die Session ihren Zustand selbst, ist der Wechsel der schnellste Auslöser —
    // dann muss nicht bis zum nächsten Timer-Tick gewartet werden.
    // 🔑 **QueuedConnection ist hier Pflicht, nicht Geschmack (QTMUX-124).** `activityChanged`
    // kommt unter anderem aus `onPromptMarker`, und das läuft **innerhalb eines
    // libvterm-Callbacks** — also mitten in `VtScreen::inputWrite`, während der Parser seine
    // Zustände in der Hand hat. Direkt verbunden würde von dort aus synchron
    // `writeWithEnter` laufen und in den laufenden Parser zurückgreifen. Verzögert
    // zugestellt läuft die Abgabe erst, wenn der Callback vollständig zurückgekehrt ist.
    // ⚠️ Zum Windows-Assert (`qlist.h`, "size_t(d.size) <= MaxSize"): Der Scrollback ist
    // ein std::deque (VtScreen.h) und scheidet als Quelle aus. Bleibt der Absturz trotz
    // dieser Umstellung, sind die verbleibenden synchronen Pfade aus dem Callback die
    // Verdächtigen: runLoginScript() (schreibt direkt ans Backend), die direkt verbundenen
    // dataChanged-Ketten in SessionModel::wireSession (QML-Bindings laufen synchron mit)
    // und AgentEventHub::postEvent.
    connect(this, &Session::activityChanged, this, &Session::tryDispatchQueued,
            Qt::QueuedConnection);
}
Session::~Session() = default;

int Session::queuedCount() const { return m_queue ? m_queue->count() : 0; }

qint64 Session::msSinceLastOutput() const {
    return m_lastOutput.isValid() ? m_lastOutput.elapsed() : -1;
}

bool Session::queueText(const QString &text, const QString &sender) {
    if (!m_queue || !m_queue->enqueue(text, sender)) return false;
    // Sofort versuchen: Ist die Session ohnehin frei, soll der Text ohne die
    // Timer-Verzögerung rausgehen — sonst fühlte sich normales Tippen träge an.
    tryDispatchQueued();
    return true;
}

void Session::tryDispatchQueued() {
    if (!m_queue || m_queue->isEmpty()) {
        if (m_dispatchTimer) m_dispatchTimer->stop();
        return;
    }
    const DispatchContext ctx{
        .queueNotEmpty     = true,
        .activityReported  = m_activityReported,
        .activity          = activityInt(),
        .msSinceLastOutput = msSinceLastOutput(),
        .ownerTyping       = ownerTyping(),
    };
    if (!mayDispatchNext(ctx)) return;
    const QString next = m_queue->takeNext();
    // QTMUX-31: Das Enter MUSS zeitlich abgesetzt bleiben — ein Warteschlangen-Eintrag
    // landet typischerweise in genau der Agenten-TUI, die einen Block mit \r als
    // Einfügevorgang wertet. Als Paste gerahmt (Modus 2004) und mit größenabhängiger
    // Frist, damit lange Aufträge nicht gestückelt teil-abgeschickt werden.
    if (!next.isEmpty()) {
        const QByteArray bytes = next.toUtf8();
        writePastedWithEnter(bytes, pasteEnterDelayMs(bytes.size()));
    }
}

bool Session::isValidUid(const QString &uid) {
    // Streng: genau die Form, die QTmux selbst schreibt. QUuid::fromString nähme auch
    // Klammern und andere Schreibweisen an.
    if (uid.size() != 36) return false;
    for (int i = 0; i < 36; ++i) {
        const QChar c = uid.at(i);
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (c != QLatin1Char('-')) return false;
        } else if (!((c >= QLatin1Char('0') && c <= QLatin1Char('9'))
                     || (c >= QLatin1Char('a') && c <= QLatin1Char('f')))) {
            return false;
        }
    }
    return uid != QLatin1String("00000000-0000-0000-0000-000000000000");
}

bool Session::setUid(const QString &uid) {
    if (!isValidUid(uid)) return false;
    m_uid = uid;
    return true;
}

int Session::nextId() {
    static int counter = 0;
    return ++counter;
}

QString Session::screenText() const {
    return m_screen ? m_screen->screenText() : QString();
}

QString Session::scrollbackText() const {
    return m_screen ? m_screen->scrollbackText() : QString();
}

void Session::attachBackend(ITerminalBackend *backend, Type type, int cols, int rows) {
    cols = boundedCols(cols);
    rows = boundedRows(rows);
    const bool typeChanged = (type != m_type);
    m_type = type;
    m_cols = cols;
    m_rows = rows;
    // Besitz liegt beim unique_ptr — KEIN setParent(this) (würde Double-Free verursachen).
    m_backend.reset(backend);

    m_screen = std::make_unique<VtScreen>(rows, cols);
    // ConPTY-Host erkennen (Begründung an conPtyHost() im Header). Bewusst über den
    // Typ und NICHT über eine neue virtuelle Methode in ITerminalBackend: die ist Teil
    // des Plugin-SDK, ein zusätzlicher vtable-Eintrag bräche dessen ABI.
#if defined(Q_OS_WIN)
    setConPtyHost(qobject_cast<PtyBackend *>(backend) != nullptr);   // auch SshBackend
#else
    setConPtyHost(false);
#endif

    // QTMUX-130: NICHT direkt in den Screen — onBackendData haelt die Ausgabe zurueck,
    // solange ein wiederhergestellter Verlauf auf die erste echte Groesse wartet.
    connect(m_backend.get(), &ITerminalBackend::dataReceived,
            this, &Session::onBackendData);
    // Beim ersten Output den Fallback-Timer fürs Login-Script bewaffnen (greift, wenn
    // keine OSC-133-Shell-Integration vorhanden ist) und den Output auf eine SSH-
    // Passwort-Eingabeaufforderung hin abtasten (Vault-Auto-Fill).
    connect(m_backend.get(), &ITerminalBackend::dataReceived, this,
            [this](const QByteArray &data) {
                // QTMUX-90: Uhr für `msSinceLastOutput`. Sie ist die EINZIGE Grundlage der
                // Abgabe-Entscheidung bei Sessions, die ihren Zustand nie selbst melden
                // (gewöhnliche Shell ohne Shell-Integration) — dort ist der Aktivitätswert
                // bedeutungslos. Gemessen wird nur, OB Bytes fließen, nie ihr Inhalt
                // (Projektlinie QTMUX-30).
                m_lastOutput.restart();
                ++m_outputSeq;   // QTMUX-139: Bildschirm könnte sich geändert haben
                scanForPasswordPrompt(data);
                armLoginScript();
            });
    connect(m_screen.get(), &VtScreen::outputToPty,
            m_backend.get(), &ITerminalBackend::write);
    connect(m_screen.get(), &VtScreen::titleChanged, this, &Session::setTitle);
    connect(m_screen.get(), &VtScreen::bell, this, &Session::onBell);
    connect(m_screen.get(), &VtScreen::notify, this, &Session::onNotify);
    connect(m_screen.get(), &VtScreen::progress, this, &Session::onProgress);
    connect(m_screen.get(), &VtScreen::promptMarker, this, &Session::onPromptMarker);
    connect(m_screen.get(), &VtScreen::agentEvent, this, &Session::onAgentEvent);
    connect(m_screen.get(), &VtScreen::workingDirectoryReported,
            this, &Session::onWorkingDirectoryReported);

    // Der Typ steht erst hier fest (nicht im Konstruktor) — die Oberfläche wählt daraus
    // ihr Backend-Icon in der eingeklappten Seitenleiste.
    if (typeChanged) emit backendTypeChanged();

    // Aktuelles Farbschema anwenden und bei Wechsel automatisch neu setzen.
    auto *schemes = ColorSchemeRegistry::instance();
    m_screen->applyColorScheme(schemes->currentScheme());
    connect(schemes, &ColorSchemeRegistry::changed, m_screen.get(), [this, schemes]() {
        if (m_screen) m_screen->applyColorScheme(schemes->currentScheme());
    });

    // Zustand aus dem Signal-Argument nehmen (NICHT m_backend dereferenzieren — das
    // Signal kann während der Zerstörung des Backends feuern).
    connect(m_backend.get(), &ITerminalBackend::stateChanged, this,
            [this](BackendState st) {
                emit stateChanged();
                if (st == BackendState::Closed) setActivity(Activity::Closed);
            });
}

void Session::setActive(bool active) {
    m_active = active;
    if (active && m_needsAttention) {
        m_needsAttention = false;
        m_attentionFromStall = false;
        emit attentionChanged();
    }
}

void Session::setMcpController(bool on) {
    if (on == m_mcpController) return;
    m_mcpController = on;
    emit mcpControllerChanged();
}

void Session::setGroup(const QString &g) {
    const QString t = g.trimmed();
    if (t == m_group) return;
    m_group = t;
    emit groupChanged();
}

QString Session::currentWorkingDirectory() const {
    const QString polled = m_backend ? m_backend->currentWorkingDirectory() : QString();
    if (!m_cwdReported) return polled;
    return effectiveWorkingDirectory(m_reportedDir, m_reportedLocal, polled);
}

void Session::onWorkingDirectoryReported(const QString &path, const QString &host, bool local) {
    // Die Shell hat gemeldet (OSC 7) — ab jetzt ist sie die Quelle, das Polling schweigt.
    // Bewusst OHNE Typprüfung: Genau bei SSH und in Containern ist die Meldung das
    // Einzige, was den Ort überhaupt kennt; ein fremder Host wird dabei vermerkt,
    // damit niemand den Pfad für ein lokales Verzeichnis hält.
    if (path.isEmpty()) return;
    m_cwdReported = true;
    m_reportedLocal = local;
    m_reportedDir = path;
    m_reportedHost = host;
    if (path == m_workingDir) return;
    m_workingDir = path;
    emit workingDirectoryChanged();
}

void Session::refreshWorkingDirectory() {
    // Meldet die Shell selbst (OSC 7), ist hier nichts zu tun — der gepollte Wert wäre
    // schlechter (PowerShell) oder schlicht der falsche Rechner (SSH/Container) und
    // würde die Meldung bei jedem Durchlauf überschreiben.
    if (m_cwdReported) return;
    // Nur Shell-Sessions haben ein sinnvolles lokales Arbeitsverzeichnis. Bei SSH
    // wäre es das CWD des lokalen ssh-Clients (irreführend), bei Seriell/Plugin gibt
    // es keins — daher dort nicht abfragen und leer halten.
    if (m_type != Type::Shell) return;
    const QString dir = currentWorkingDirectory();
    if (dir != m_workingDir) {
        m_workingDir = dir;
        emit workingDirectoryChanged();
    }
}

void Session::refreshGitBranch() {
    // Nur lokale Shell-Verzeichnisse. Bei SSH/Seriell/Plugin gibt es keines, und ein
    // per OSC 7 gemeldetes Verzeichnis auf einem FREMDEN Rechner darf hier nicht
    // ausgewertet werden: Existiert derselbe Pfad zufällig auch lokal, läse man den
    // Branch eines völlig anderen Repositories und hängte ihn an diese Kachel.
    QString branch;
    bool detached = false;
    if (m_type == Type::Shell && !workingDirectoryIsRemote() && !m_workingDir.isEmpty()) {
        const GitInfo gi = GitInfo::forDirectory(m_workingDir);
        if (gi.valid) {
            detached = gi.detached;
            branch = gi.detached ? gi.shortSha : gi.branch;
        }
    }
    if (branch == m_gitBranch && detached == m_gitDetached) return;
    m_gitBranch = branch;
    m_gitDetached = detached;
    emit gitBranchChanged();
}

void Session::shutdown() {
    if (m_backend) m_backend->terminate();
}

void Session::raiseAttention() {
    if (m_active) return;
    // Ein anderer Grund kommt hinzu — ab jetzt darf die Auflösung eines Stillstands
    // die Markierung nicht mehr wegnehmen (QTMUX-139).
    m_attentionFromStall = false;
    if (!m_needsAttention) {
        m_needsAttention = true;
        emit attentionChanged();
    }
}

void Session::sampleStall(qint64 nowMs) {
    m_stallLastNowMs = nowMs;
    // Agentenwechsel (oder Agent erst jetzt erkannt): alte Beobachtung verwerfen.
    if (m_agentId != m_stallAgent) {
        m_stallAgent = m_agentId;
        m_stallSampledSeq = ~quint64(0);
        if (m_stall.stalled()) { m_stall.reset(); updateStallNote(); }
        else m_stall.reset();
    }
    const QStringList markers = AgentRegistry::workingMarkersFor(m_agentId);
    if (markers.isEmpty() || !m_screen) {
        // Kein Agent bzw. kein belegtes Merkmal: nie stillstehend.
        if (m_stall.sample(nowMs, 0, false)) updateStallNote();
        return;
    }
    if (m_stallSampledSeq != m_outputSeq) {
        const QString text = m_screen->screenText();
        m_stallFingerprint = screenFingerprint(text);
        m_stallWorking = screenShowsWorking(text, markers);
        m_stallSampledSeq = m_outputSeq;
    }
    const bool changed = m_stall.sample(nowMs, m_stallFingerprint, m_stallWorking);
    if (changed) {
        updateStallNote();
        if (m_stall.stalled()) {
            // 🔑 Bewusst AUCH bei der fokussierten Session (anders als Bell/Ereignis): Der
            // Fokus innerhalb von QTmux sagt nichts darüber, ob ein Mensch hinsieht — am
            // 2026-10-07 stand eine Session 4 h 48 min still, während der Owner per Remote
            // Desktop arbeitete. Ein stehendes Bild sieht man einem Bildschirm nicht an.
            if (!m_needsAttention) {
                m_needsAttention = true;
                m_attentionFromStall = true;
                emit attentionChanged();
            }
        } else if (m_attentionFromStall && m_needsAttention) {
            // Der Bildschirm bewegt sich wieder: selbst auflösen — aber nur, wenn die
            // Markierung allein vom Stillstand stammt.
            m_needsAttention = false;
            m_attentionFromStall = false;
            emit attentionChanged();
        }
    } else if (m_stall.stalled()) {
        updateStallNote();   // Minuten mitzählen (meldet nur bei geändertem Text)
    }
}

void Session::updateStallNote() {
    QString note;
    if (m_stall.stalled()) {
        const qint64 minutes = stalledForMs() / 60000;
        note = QCoreApplication::translate(
                   "Session", "Agent steht seit %1 min still — evtl. verdeckter Systemdialog?")
                   .arg(minutes);
    }
    if (note == m_stallNote) return;
    m_stallNote = note;
    emit stallChanged();
}

void Session::setActivity(Activity a) {
    if (a == m_activity) return;
    m_activity = a;
    m_activitySinceMs = QDateTime::currentMSecsSinceEpoch();
    emit activityChanged();
}

void Session::onBell() {
    emit bell();
    raiseAttention();   // Bell einer nicht-fokussierten Session = Aufmerksamkeit
}

void Session::onNotify(const QString &text) {
    // OSC 9/777: Notification-Text merken (Sidebar) und Aufmerksamkeit anfordern.
    m_lastNotificationSender.clear();
    m_lastNotification = text;
    emit notificationChanged();
    raiseAttention();
}

void Session::onAgentEvent(const QString &kind, const QString &text) {
    // OSC 777;qtmux-event läuft jetzt durch DENSELBEN Pfad wie das MCP-Werkzeug post_event.
    reportAgentEvent(kind, text);
}

void Session::reportAgentEvent(const QString &kind, const QString &text) {
    // Strukturiertes Agenten-Ereignis (fertig/Frage/Fehler/Info) in den Ereignis-Bus
    // einspeisen — abonnierende Sessions werden per MCP-Long-Poll benachrichtigt. Quelle
    // ist die eigene Session-ID (mit der ein Agent „hier" weiterarbeitet).
    const AgentEventHub::Kind k = AgentEventHub::kindFromString(kind);
    AgentEventHub::instance()->postEvent(m_id, k, text);
    // Lokal als Sidebar-Notiz spiegeln.
    m_lastNotificationSender.clear();
    m_lastNotification = text.isEmpty() ? kind : QStringLiteral("%1: %2").arg(kind, text);
    emit notificationChanged();
    // Nur die „Mensch nötig"-Arten wecken die Kachel (Puls); done/info sind FYI und
    // sollen die Sidebar nicht blinken lassen. raiseAttention greift nur, wenn inaktiv.
    if (k == AgentEventHub::Kind::Question || k == AgentEventHub::Kind::Error)
        raiseAttention();
}

void Session::flagAttention(const QString &note) {
    // Explizite Aufmerksamkeits-Anforderung (MCP needs_attention).
    if (!note.isEmpty()) { m_lastNotificationSender.clear(); m_lastNotification = note; emit notificationChanged(); }
    raiseAttention();
}

void Session::clearAttention() {
    if (!m_needsAttention) return;
    m_needsAttention = false;
    m_attentionFromStall = false;
    emit attentionChanged();
}

void Session::markActivityReported() {
    if (m_activityReported) return;
    m_activityReported = true;
    emit activityChanged();   // Wert evtl. unverändert, seine Aussagekraft aber nicht
}

void Session::requestActivity(const QString &state) {
    const QString s = state.trimmed().toLower();
    // Ab hier meldet die Session ihren Zustand selbst (QTMUX-89).
    if (s == QLatin1String("idle") || s == QLatin1String("busy") || s == QLatin1String("running")
        || s == QLatin1String("waiting") || s == QLatin1String("error"))
        markActivityReported();
    if (s == QLatin1String("idle"))         setActivity(Activity::Idle);
    else if (s == QLatin1String("busy")
          || s == QLatin1String("running")) setActivity(Activity::Running);
    else if (s == QLatin1String("waiting")) setActivity(Activity::Waiting);
    else if (s == QLatin1String("error"))   setActivity(Activity::Error);
    // Unbekannt: bewusst ignorieren (Zustand bleibt unverändert).
}

void Session::onProgress(int state, int value) {
    // OSC 9;4: state 0 = aus, sonst aktiv mit Wert 0..100.
    const bool active = state != 0;
    if (active == m_progressActive && state == m_progressState && value == m_progressValue)
        return;
    m_progressActive = active;
    m_progressState = active ? state : 0;
    m_progressValue = qBound(0, value, 100);
    emit progressChanged();
}

void Session::onPromptMarker(char kind, int exitCode) {
    // OSC 133 (FinalTerm/Shell-Integration): Befehls-Lebenszyklus verfolgen.
    // Ein OSC-133-Marker heißt: Diese Shell hat Integration und meldet ihren Zustand.
    markActivityReported();
    m_promptMarkersSeen = true;
    // QTMUX-166: Wo sich der Vordergrund nicht messen lässt (ConPTY), sagen die Marken,
    // ob der vermerkte Agent läuft: sein Kommando beginnt (C) und endet (D).
    const bool agentByMarkers = !m_agentId.isEmpty() && !m_programIsAgent
                                && m_agentStart.isValid()
                                && foreground() == Foreground::Unknown;
    switch (kind) {
    case 'C':                       // Befehl beginnt Ausgabe
        if (agentByMarkers) m_agentSeenRunning = true;
        m_commandRunning = true;
        setActivity(Activity::Running);   // beschäftigt (grün)
        break;
    case 'D':                       // Befehl beendet (exitCode)
        // Fehler-Exit -> rot (bleibt am Prompt sichtbar); sonst untätig (dim).
        setActivity(exitCode > 0 ? Activity::Error : Activity::Idle);
        if (m_commandRunning) {     // echtes Kommando lief -> bei Inaktivität melden
            m_commandRunning = false;
            raiseAttention();
        }
        if (agentByMarkers && m_agentSeenRunning) agentGone();
        break;
    case 'A':                       // neue Prompt
    case 'B':                       // Prompt bereit für Eingabe
        // Prompt = bereit/untätig (dim). Einen Fehler des letzten Kommandos NICHT löschen —
        // er bleibt am Prompt sichtbar, erst das nächste Kommando (C) setzt ihn zurück.
        if (m_activity != Activity::Error) setActivity(Activity::Idle);
        // Shell-Integration meldet die erste Eingabebereitschaft → exakter Zeitpunkt
        // fürs Login-Script (sicherer als der Fallback-Timer, z. B. nach Passwortabfrage). Fragt ssh noch, ist es
        // nicht der Prompt des Servers: dann wartet `watchLogin` weiter.
        if (!runsSsh() || terminalMode() != Pty::Mode::Line) runLoginScript();
        // Ein Prompt heißt angemeldet. Wo sich der Betrieb nicht lesen lässt (Windows), endet hier auch die Zeit des Passworts.
        if (m_sshPasswordPending && terminalMode() != Pty::Mode::Line) dropSshPassword();
        if (terminalMode() == Pty::Mode::Unknown) setPasswordByHand(ByHand::No);
        break;
    default:
        break;
    }
}

void Session::setTitle(const QString &t) {
    const QString pretty = prettifyTitle(t);
    if (pretty.isEmpty() || pretty == m_title) return;
    m_title = pretty;
    emit titleChanged(m_title);
}

void Session::start(int cols, int rows) {
    cols = boundedCols(cols);
    rows = boundedRows(rows);
    if (!m_backend) return;
    const bool changed = (cols != m_cols || rows != m_rows);
    m_cols = cols;
    m_rows = rows;
    m_screen->setSize(rows, cols);
    m_backendStart.restart();
    m_backend->start(cols, rows);
    if (changed) emit sizeChanged();   // QTMUX-120: Statusleiste zeigt das echte Raster
}

void Session::write(const QByteArray &data) {
    if (!data.isEmpty()) m_inputSinceAgentLaunch = true;
    observeInput(data);
    // Tippt jemand in eine verdeckte Frage, beantwortet er sie selbst. Wo sich der Betrieb nicht lesen lässt, ist das Passwort schon fort.
    if (m_passwordByHand != ByHand::No && !data.isEmpty() && terminalMode() == Pty::Mode::Unknown) setPasswordByHand(ByHand::No);
    if (m_sshPasswordPending && !data.isEmpty()) {
        const auto *pty = qobject_cast<const PtyBackend *>(m_backend.get());
        if (pty && pty->hidesInput()) dropSshPassword();
    }
    if (m_backend) m_backend->write(data);
}

void Session::writeFromUser(const QByteArray &data) {
    humanInput(data, HumanInputKind::Key);
    write(data);
}

void Session::pasteFromUser(const QByteArray &data) {
    humanInput(data, HumanInputKind::Paste);
    writePasted(data);
}

void Session::humanInput(const QByteArray &data, HumanInputKind kind) {
    if (data.isEmpty()) return;
    // Der Mensch schickt ab oder verwirft: Die Ruhe-Uhr neu stellen, sonst fiele ein
    // wartender Eintrag bei einer Session ohne eigene Zustandsmeldung im selben
    // Augenblick hinterher (ihre letzte Ausgabe liegt lange zurück) — noch bevor das
    // Programm auf das Enter des Menschen reagieren konnte.
    if (endsOwnerDraft(data, kind)) m_lastOutput.restart();
    setOwnerDraft(nextOwnerDraft(m_ownerDraft, data, kind));
}

void Session::setOwnerDraft(OwnerDraftState next) {
    const bool was = m_ownerDraft.pending();
    m_ownerDraft = next;
    if (was == next.pending()) return;
    if (next.pending()) m_ownerTypingSinceMs = QDateTime::currentMSecsSinceEpoch();
    emit ownerTypingChanged();
    updateQueueNote();
    // Frei geworden: Wartendes prüfen. Verzögert, weil der Aufrufer das Enter des
    // Menschen erst NACH dieser Stelle schreibt — die Abgabe darf nicht davor landen.
    if (!next.pending() && m_queue && !m_queue->isEmpty())
        QMetaObject::invokeMethod(this, &Session::tryDispatchQueued, Qt::QueuedConnection);
}

void Session::releaseOwnerDraft() { setOwnerDraft({}); }

void Session::noteLineSubmittedByAutomation() { setOwnerDraft({}); }

void Session::updateQueueNote() {
    QString note;
    const int n = queuedCount();
    if (n > 0 && ownerTyping()) {
        const QString from = m_queue->senderAt(0);
        const QString who = from.isEmpty()
            ? QCoreApplication::translate("Session", "unbekanntem Absender") : from;
        // Absender ZUERST: Die Kachel ist schmal und kürzt hinten — am Bild gesehen
        // blieb von „Nachricht wartet — von #2 Zsh“ genau der Absender auf der Strecke.
        note = n == 1
            ? QCoreApplication::translate("Session", "Von %1 — Nachricht wartet").arg(who)
            : QCoreApplication::translate("Session", "Von %2 zuerst — %1 Nachrichten warten")
                  .arg(QString::number(n), who);
    }
    if (note == m_queueNote) return;
    m_queueNote = note;
    emit queueNoteChanged();
}

void Session::setAgentInbox(const QString &kind, const QString &address,
                            const QString &version) {
    m_inboxKind = kind;
    m_inboxAddress = address;
    m_inboxVersion = version.trimmed();
}

void Session::clearAgentInbox() {
    m_inboxKind.clear();
    m_inboxAddress.clear();
    m_inboxVersion.clear();
}

void Session::noteMessageDelivered(const QString &sender) {
    m_lastNotificationSender = sender;
    m_lastNotification = sender.isEmpty()
        ? QCoreApplication::translate("Session", "Nachricht zugestellt")
        : QCoreApplication::translate("Session", "Nachricht zugestellt — von %1").arg(sender);
    emit notificationChanged();
}

void Session::writeWithEnter(const QByteArray &data, int enterDelayMs) {
    writeWithEnterImpl(data, enterDelayMs, /*asPaste=*/false);
}

void Session::writePastedWithEnter(const QByteArray &data, int enterDelayMs) {
    writeWithEnterImpl(data, enterDelayMs, /*asPaste=*/true);
}

void Session::writeWithEnterImpl(const QByteArray &data, int enterDelayMs, bool asPaste) {
    // QTMUX-31: Das abschließende Enter darf NICHT im selben Schreibvorgang wie der
    // Text stehen. TUI-Anwendungen (belegt mit Claude Code) werten einen Byteblock,
    // der in einem Rutsch ankommt, als Einfügevorgang und behandeln ein enthaltenes
    // \r dann als Zeilenumbruch IM Eingabefeld statt als Absenden — der Text blieb
    // stehen, obwohl der Aufruf Erfolg meldete. Zeitlich abgesetzt kommt das Enter
    // als eigener Tastendruck an. Genau das tat auch die bekannte Umgehung
    // (zweiter Aufruf mit leerem Text).
    flushPendingEnter();   // Reihenfolge wahren, falls noch ein Enter aussteht
    if (!data.isEmpty()) {
        if (asPaste) writePasted(data);
        else write(data);
    }
    if (data.isEmpty() || enterDelayMs <= 0) {
        write(QByteArrayLiteral("\r"));   // nichts zu entzerren
        return;
    }
    m_enterPending = true;
    // An `this` gebunden: stirbt die Session vorher, entfällt das Enter.
    QTimer::singleShot(enterDelayMs, this, [this] { flushPendingEnter(); });
}

void Session::writePasted(const QByteArray &data) {
    if (data.isEmpty()) return;
    // Rahmen-Ausbruch verhindern: Ein ESC[201~ IN der Nutzlast würde den Paste-
    // Rahmen von innen schließen — der Rest liefe wieder als Tastendrücke, also
    // exakt der Zustand, den die Rahmung beseitigt, nur unsichtbar und nur bei
    // bestimmten Eingaben. Entfernt wird immer (auch ohne aktiven Modus 2004:
    // getippt ergäbe die Sequenz dort ohnehin nur eine bedeutungslose CSI).
    // 🔑 Geprüft wird das ERGEBNIS, Byte für Byte: Einmaliges Ersetzen ließe aus „ESC[20 ESC[201~ 1~“ genau den Marker
    // übrig, den es entfernen soll.
    static const QByteArray endMark = QByteArrayLiteral("\x1b[201~");
    QByteArray clean;
    clean.reserve(data.size());
    for (const char c : data) {
        clean += c;
        if (c == '~' && clean.endsWith(endMark)) clean.chop(endMark.size());
    }
    // startPaste()/endPaste() senden die Marker über denselben FIFO wie die
    // Nutzlast (outputToPty → backend->write) — und NUR, wenn die Anwendung
    // DECSET 2004 aktiviert hat. Ohne den Modus ist das hier ein normales write().
    if (m_screen) m_screen->startPaste();
    write(clean);
    if (m_screen) m_screen->endPaste();
}

void Session::flushPendingEnter() {
    if (!m_enterPending) return;
    m_enterPending = false;
    write(QByteArrayLiteral("\r"));
}

void Session::observeInput(const QByteArray &data) {
    // Solange das Terminal Eingaben verbirgt (Passwortabfrage), wird nichts mitgeführt, auch nicht,
    // was davor schon in der Zeile stand. Gefragt vor dem Schreiben: Es gilt, was der Mensch sah.
    if (const auto *pty = qobject_cast<const PtyBackend *>(m_backend.get()); pty && pty->hidesInput()) {
        m_inputLine.discard();
        return;
    }
    // Rekonstruiert die getippte Zeile zeichenweise und erkennt beim Enter
    // ein bekanntes Agenten-Kommando (z. B. "agy" -> AntiGravity).
    for (char ch : data) {
        if (m_inputLine.input(ch) != TypedLine::Step::Submitted) continue;
        // Nur am Prompt der Shell zählt die Zeile als Start (QTMUX-166). Im laufenden
        // Agenten ist dieselbe Zeile ein Prompttext an ihn — und überschrieb vorher
        // die aufbewahrte Startzeile (gemessen 2026-12-19).
        const QString &line = m_inputLine.text();   // keine Kopie, die `discard` nicht mehr erreichte
        if (const AgentInfo *agent = AgentRegistry::detect(line)) {
            if (inputMayStartAgent(inputGate()))
                noteAgentStart(*agent, line, /*keepRef=*/false);
        }
        m_inputLine.discard();
    }
}

void Session::setAgentSessionRef(const QString &ref) {
    const QString next = ref.trimmed();
    if (next == m_agentSessionRef) return;
    m_agentSessionRef = next;
    emit agentSessionRefChanged();   // die Vorhersage „exakt wiederherstellbar“ hängt daran
}

void Session::setAgentModel(const QString &model, AgentModelSource source) {
    m_agentModel = model.trimmed();
    m_agentModelSource = source;
}

void Session::noteAgentStart(const AgentInfo &agent, const QString &line, bool keepRef) {
    m_agentStateKnown = true;
    if (!m_titleFromAgent) m_titleBeforeAgent = m_title;
    if (m_agentId != agent.id) {
        m_agentId = agent.id;
        emit agentChanged();
    }
    // Aufbewahrt wird, WIE der Agent gestartet wird (Modell, Optionen) — nicht, welche
    // Unterhaltung die Zeile auswählt. Das entscheidet beim Wiederherstellen der Modus
    // zusammen mit der Kennung (QTMUX-85/166).
    m_agentCommand = AgentRegistry::cleanStartLine(line.trimmed());
    m_agentCommand.squeeze();   // teilte sonst den großen Puffer der mitgeführten Zeile
    // Trägt die Zeile die Kennung selbst (`--session-id`, `--resume <id>`), ist sie
    // damit bekannt. Sonst gilt bei einem neuen Start die alte nicht weiter: Es ist eine
    // andere Unterhaltung, bis der Agent seine meldet.
    const QString ref = AgentRegistry::sessionRefInLine(line);
    if (!ref.isEmpty() || !keepRef) m_agentSessionRef = ref;
    if (!keepRef) m_agentModel.clear();   // das Modell meldet der neue Start selbst
    // Ein neuer Start ist keine Wiederherstellung: Der frische Versuch gehört nicht dazu.
    m_resumeFallback.clear();
    m_resumeFallbackRef.clear();
    clearRestoreOutcome();
    m_titleFromAgent = true;
    setTitle(agent.displayName);
    markAgentLaunched();
}

void Session::markAgentLaunched() {
    m_agentSeenRunning = false;
    m_agentGroup = -1;
    // VOR dem Stellen der Uhr messen: foreground() liest die Uhr als „Agent vermerkt“.
    const auto *pty = qobject_cast<const PtyBackend *>(m_backend.get());
    m_promptGroup = (pty && m_type == Type::Shell) ? pty->foregroundProcessGroup() : -1;
    m_promptForeign = pty && m_promptGroup > 0 && m_promptGroup != pty->processId()
                      && !isShellProcessName(Pty::processName(m_promptGroup));
    m_agentStart.restart();
    m_inputSinceAgentLaunch = false;
}

void Session::setResumeFallback(const QString &line, const QString &ref) {
    m_resumeFallback = line.trimmed();
    m_resumeFallbackRef = m_resumeFallback.isEmpty() ? QString() : ref.trimmed();
    // Ist der Agent das Programm der Sitzung, endet mit ihm das Backend: Dort muss der
    // Versuch ansetzen, bevor die Sitzung als geschlossen gilt.
    if (auto *pty = qobject_cast<PtyBackend *>(m_backend.get()); pty && m_programIsAgent)
        pty->setRespawn([this] { return takeProgramRetry(); });
}

QString Session::takeProgramRetry() {
    if (!m_programIsAgent) return {};
    const qint64 age = m_agentStartAgeForTest >= 0 ? m_agentStartAgeForTest
                       : (m_backendStart.isValid() ? m_backendStart.elapsed() : -1);
    if (!mayRetryFresh(!m_resumeFallback.isEmpty(), age, m_inputSinceAgentLaunch)) return {};
    const QString line = m_resumeFallback;
    m_agentSessionRef = m_resumeFallbackRef;
    m_resumeFallback.clear();          // verbraucht: kein zweiter Versuch
    m_resumeFallbackRef.clear();
    m_agentRestoreNote = 3;
    m_agentStartAgeForTest = -1;
    m_backendStart.restart();
    noteResumeFailed();
    emit agentResumeFailed();
    return line;
}

void Session::agentGone() {
    const qint64 age = m_agentStartAgeForTest >= 0 ? m_agentStartAgeForTest
                       : (m_agentStart.isValid() ? m_agentStart.elapsed() : -1);
    if (!m_programIsAgent && m_backend
        && mayRetryFresh(!m_resumeFallback.isEmpty(), age, m_inputSinceAgentLaunch)) {
        // Das Fortsetzen ist gescheitert (kein Gespräch zu dieser Kennung): EINMAL frisch
        // starten, damit die Sitzung als Agent zurückkommt und nicht als nackte Shell.
        // Die aufbewahrte Startzeile bleibt; es wechselt nur die Art des Starts.
        const QString line = m_resumeFallback;
        m_agentSessionRef = m_resumeFallbackRef;
        m_resumeFallback.clear();          // verbraucht: kein zweiter Versuch
        m_resumeFallbackRef.clear();
        m_agentRestoreNote = 3;
        m_agentStartAgeForTest = -1;
        m_backend->write(line.toUtf8() + '\r');
        markAgentLaunched();
        noteResumeFailed();
        emit agentResumeFailed();
        return;
    }
    endAgent();
}

void Session::setRestoreOutcome(int outcome, int predicted) {
    const RestoreOutcome o = restoreOutcomeFromInt(outcome);
    m_restorePredicted = predicted < 0 ? -1 : static_cast<int>(restoreOutcomeFromInt(predicted));
    if (m_restoreOutcome == static_cast<int>(o)) return;
    m_restoreOutcome = static_cast<int>(o);
    emit restoreOutcomeChanged();
}

void Session::noteResumeFailed() {
    // Nur ein wiederhergestellter Agent hat ein Ergebnis, das sich ändern kann.
    if (m_restoreOutcome == 0) return;
    m_restoreOutcome = static_cast<int>(RestoreOutcome::ResumeFailed);
    emit restoreOutcomeChanged();
}

void Session::clearRestoreOutcome() {
    if (m_restoreOutcome == 0) return;
    m_restoreOutcome = 0;
    m_restorePredicted = -1;
    emit restoreOutcomeChanged();
}

void Session::endAgent() {
    // Auch ein Agent, den die Registry nicht kennt, hat ein Ergebnis; mit seinem Ende
    // ist die Sitzung nicht mehr betroffen.
    clearRestoreOutcome();
    if (m_agentId.isEmpty() && m_agentCommand.isEmpty()) return;
    m_agentStateKnown = true;
    m_agentId.clear();
    m_agentCommand.clear();
    m_agentSessionRef.clear();
    m_agentModel.clear();
    m_agentRestoreNote = 0;
    m_resumeFallback.clear();
    m_resumeFallbackRef.clear();
    m_agentSeenRunning = false;
    m_agentGroup = -1;
    m_promptGroup = -1;
    m_promptForeign = false;
    m_agentStart.invalidate();
    // Der Eingang gehörte dem Prozess des Agenten und ist mit ihm fort.
    clearAgentInbox();
    if (m_titleFromAgent) {
        m_titleFromAgent = false;
        if (!m_titleBeforeAgent.isEmpty()) setTitle(m_titleBeforeAgent);
    }
    emit agentChanged();
    emit agentEnded();
}

void Session::setProgramAgent(const QString &program) {
    const AgentInfo *agent = AgentRegistry::detect(program);
    if (!agent) return;
    m_programIsAgent = true;
    m_agentStateKnown = true;
    if (m_agentId != agent->id) {
        m_agentId = agent->id;
        emit agentChanged();
    }
    const QString ref = AgentRegistry::sessionRefInLine(program);
    if (!ref.isEmpty()) m_agentSessionRef = ref;
    m_titleFromAgent = true;
    setTitle(agent->displayName);
}

Foreground Session::foreground() const {
    if (m_presenceForTest) return m_fgForTest;
    // Nur die lokale Shell: Bei SSH ist der Vordergrund immer `ssh` selbst, was drüben
    // läuft, sieht man hier nicht.
    if (m_type != Type::Shell) return Foreground::Unknown;
    const auto *pty = qobject_cast<const PtyBackend *>(m_backend.get());
    if (!pty) return Foreground::Unknown;
    const qint64 pid = pty->processId();
    const qint64 fg = pty->foregroundProcessGroup();
    if (pid <= 0 || fg <= 0) return Foreground::Unknown;
    if (fg == pid) return Foreground::Shell;
    // Nicht der Prozess der Sitzung. Ist ein Agent vermerkt, entscheidet die Gruppe,
    // die das Terminal hielt, als seine Startzeile kam: Hält sie es wieder, steht dort
    // wieder der Prompt (verschachtelte Shell); jede andere Gruppe ist der Agent oder
    // etwas, das er gestartet hat. Der Name wäre hier das falsche Messgerät — ein Agent
    // hinter einem Shell-Skript heißt selbst `sh`.
    if (m_agentStart.isValid() && m_promptGroup > 0) {
        // Kam die Startzeile hinter einem fremden Programm an (`ssh`, `tmux`), läuft
        // der Agent dort, wo man von hier nicht hinsieht: nicht messbar, es bleibt
        // beim früheren Verhalten.
        if (m_promptForeign) return Foreground::Unknown;
        return fg == m_promptGroup ? Foreground::Shell : Foreground::Other;
    }
    // Kein Agent vermerkt: Eine verschachtelte Shell am Prompt erkennt man am Namen.
    // Jedes andere Programm kann selbst einen Prompt tragen — nicht messbar.
    return isShellProcessName(Pty::processName(fg)) ? Foreground::Shell : Foreground::Unknown;
}

closerule::Facts Session::closeFacts(QString *program) const {
    closerule::Facts f;
    const auto *pty = qobject_cast<const PtyBackend *>(m_backend.get());
    const auto *serial = qobject_cast<const SerialBackend *>(m_backend.get());
    // Ein Start, der scheiterte, hat nichts, was enden könnte. Bei einem Plugin sagt „Fehler“ das nicht.
    f.ended = state() == BackendState::Closed
              || (state() == BackendState::Error && (pty || (serial && !serial->isOpen())));
    f.connection = m_type != Type::Shell;
    f.agent = !m_agentId.isEmpty();
    if (m_presenceForTest) { f.foreground = m_fgForTest; return f; }
    if (f.connection || !pty) return f;
    const qint64 pid = pty->processId(), fg = pty->foregroundProcessGroup();
    if (pid <= 0 || fg <= 0) return f;
    const QString name = Pty::processName(fg);
    // `exec` tauscht das Programm unter derselben Nummer aus, darum zählt auch der Name von jetzt.
    const bool atPrompt = fg == pid && pty->startedPlainShell() && !m_commandRunning
                          && (name.isEmpty() || isShellProcessName(name));
    f.foreground = atPrompt ? Foreground::Shell : Foreground::Other;
    if (program && !atPrompt) *program = name;
    return f;
}

InputGate Session::inputGate() const {
    return InputGate{
        .programIsAgent    = m_programIsAgent,
        .foreground        = foreground(),
        .promptMarkersSeen = m_promptMarkersSeen,
        .commandRunning    = m_commandRunning,
        .altScreen         = m_screen && m_screen->altScreen(),
    };
}

void Session::setPresenceProbeForTest(Foreground fg, bool agentGroupAlive) {
    m_presenceForTest = true;
    m_fgForTest = fg;
    m_groupAliveForTest = agentGroupAlive;
}

void Session::refreshAgentPresence() {
    // Nur ein in der Shell gestarteter Agent kann „zurück zur Shell“ enden. Ohne
    // laufende Uhr ist er bloß vorgemerkt (Wiederherstellung abgeschaltet).
    if (m_programIsAgent || m_agentCommand.isEmpty() || !m_agentStart.isValid()) return;
    const Foreground fg = foreground();
    if (fg == Foreground::Other && !m_agentSeenRunning) {
        m_agentSeenRunning = true;
        if (const auto *pty = qobject_cast<const PtyBackend *>(m_backend.get()))
            m_agentGroup = pty->foregroundProcessGroup();
    }
    const PresenceProbe probe{
        .foreground      = fg,
        .seenRunning     = m_agentSeenRunning,
        .agentGroupAlive = m_presenceForTest ? m_groupAliveForTest
                                             : Pty::processGroupAlive(m_agentGroup),
        .msSinceStart    = m_agentStartAgeForTest >= 0 ? m_agentStartAgeForTest
                                                       : m_agentStart.elapsed(),
    };
    if (agentPresence(probe) == Presence::Ended) agentGone();
}

void Session::setRestoredAgent(const QString &agentId, const QString &commandLine,
                               bool resuming) {
    if (commandLine.trimmed().isEmpty()) return;
    m_agentStateKnown = true;
    if (!m_titleFromAgent) m_titleBeforeAgent = m_title;
    // Ein Stand aus einer älteren Fassung kann die getippte Auswahl noch tragen.
    m_agentCommand = AgentRegistry::cleanStartLine(commandLine.trimmed());
    m_agentRestoreNote = resuming ? 2 : 1;   // für die Marker-Zusatzzeile (Stufe 2b)

    // Kennung und Titel sofort setzen: das Login-Script schreibt später direkt ans
    // Backend und läuft damit an observeInput vorbei — ohne diese Zeilen bliebe die
    // Sidebar bei "zsh" stehen, obwohl ein Agent läuft.
    QString id = agentId;
    const AgentInfo *info = AgentRegistry::detect(m_agentCommand);
    if (id.isEmpty() && info) id = info->id;
    if (!id.isEmpty() && m_agentId != id) {
        m_agentId = id;
        emit agentChanged();
    }
    if (info) {
        m_titleFromAgent = true;
        setTitle(info->displayName);
    }
}

void Session::setLoginScript(const QString &s) {
    m_loginScript = s;
    m_loginScriptPending = !s.trimmed().isEmpty();
}

void Session::setSshPassword(const QString &pw) {
    m_sshPassword = pw;
    m_sshPasswordPending = !pw.isEmpty();
}

void Session::scanForPasswordPrompt(const QByteArray &data) {
    if (!m_sshPasswordPending) return;
    const Pty::Mode mode = terminalMode();
    if (mode == Pty::Mode::Raw) { dropSshPassword(); return; }   // angemeldet: Was jetzt fragt, ist nicht mehr ssh
    if (mode == Pty::Mode::Unknown && !m_sshPassword.isEmpty()) {
        // Ob die Anmeldung noch läuft, ist nicht zu erkennen (Windows): Gesendet wird nie, also auch nichts behalten.
        m_sshPassword.fill(QChar(0));
        m_sshPassword.clear();
    }
    // Gleitenden Puffer der letzten Ausgabe halten (die Frage kann über mehrere Reads zerteilt ankommen).
    m_promptScan.append(data);
    const auto keys = sshquestion::hostKeys(m_promptScan);
    m_keyAsked |= keys.asked;
    m_keyNew |= keys.unknown && !m_keyAsked;
    m_keyUnknown |= keys.unknown;
    if (m_promptScan.size() > 512) m_promptScan = m_promptScan.right(512);
    const auto question = sshquestion::openQuestion(m_promptScan);
    if (!question) return;
    const auto *pty = qobject_cast<const PtyBackend *>(m_backend.get());
    // ssh verbirgt die Eingabe, wenn es nach einem Passwort fragt; ein Banner tut das nicht.
    if (mode == Pty::Mode::Line && !(pty && pty->hidesInput())) return;
    if (mode == Pty::Mode::Unknown) {
        if (question->host.isEmpty()) return;   // so fragt auch ein Programm auf dem Server
        dropSshPassword();
        setPasswordByHand(ByHand::Windows);
        return;
    }
    if (qobject_cast<const SshBackend *>(m_backend.get())) {
        // Wer das Ziel ist und ob ein Sprungrechner davorsteht, weiß nur die Konfiguration von ssh.
        if (m_targetState == TargetState::NotAsked) askSshForTarget();
        if (m_targetState == TargetState::Asking) return;
        const bool known = m_targetState == TargetState::Known, silent = known && m_target.silentKeys;
        // Bestätigt hat der Mensch nur, wenn ssh laut Konfiguration fragt. Der Text einer Frage allein belegt das nicht.
        const bool newKey = m_keyNew || (known && !m_target.asks && m_keyUnknown);
        if (newKey || silent || !known || !sshquestion::meansTarget(*question, m_target)) {
            dropSshPassword();
            setPasswordByHand(known && m_target.proxied ? ByHand::ViaAnother : newKey ? ByHand::NewKey : silent ? ByHand::SilentKeys : ByHand::Unsure);
            return;
        }
    }

    // Genau einmal senden (kein erneutes Senden bei Fehlversuch → kein Lockout).
    QByteArray pw = m_sshPassword.toUtf8() + '\r';
    dropSshPassword();
    if (m_backend) m_backend->write(pw);
    pw.fill(0);
}

void Session::dropSshPassword() {
    m_sshPasswordPending = false;
    m_sshPassword.fill(QChar(0));
    m_sshPassword.clear();
    m_promptScan.clear();
}

void Session::askSshForTarget() {
    m_targetState = TargetState::Asking;
    sshquestion::resolve(this, qobject_cast<const SshBackend *>(m_backend.get())->targetArguments(), [this](std::optional<sshquestion::Target> t) {
        m_targetState = t ? TargetState::Known : TargetState::Unknown;
        if (t) m_target = *t;
        scanForPasswordPrompt({});   // steht die Frage noch da?
    });
}

void Session::setPasswordByHand(ByHand why) {
    if (why == m_passwordByHand) return;
    m_passwordByHand = why;
    emit passwordByHandChanged();
}

bool Session::runsSsh() const {
    const auto *pty = qobject_cast<const PtyBackend *>(m_backend.get());
    return m_type == Type::Ssh || (pty && pty->startedSsh());
}

void Session::armLoginScript() {
    // Einmalig nach dem ersten Output einen Fallback-Timer starten: feuert das
    // Login-Script auch ohne Shell-Integration. Kommt vorher ein OSC-133-Prompt,
    // läuft das Script schon dort (runLoginScript leert m_loginScriptPending).
    if ((!m_loginScriptPending && !m_sshPasswordPending && m_passwordByHand == ByHand::No) || m_loginArmed) return;
    m_loginArmed = true;
    if (!runsSsh()) {
        QTimer::singleShot(kLoginDelayMs, this, [this]() { runLoginScript(); });
        return;
    }
    // 🔴 Bei SSH kann die erste Ausgabe eine Frage sein (Hostschlüssel, Passwort, Code). Startzeilen gehen erst nach der Anmeldung
    // hinaus (QTMUX-254).
    m_loginWatch = new QTimer(this);
    connect(m_loginWatch, &QTimer::timeout, this, &Session::watchLogin);
    m_loginWatch->start(50);
    watchLogin();
}

Pty::Mode Session::terminalMode() const {
    if (m_modeForTest) return *m_modeForTest;
    const auto *pty = qobject_cast<const PtyBackend *>(m_backend.get());
    return pty ? pty->terminalMode() : Pty::Mode::Unknown;
}

void Session::watchLogin() {
    const bool over = state() == BackendState::Closed || state() == BackendState::Error;
    if (over) dropSshPassword();
    if (over || (!m_loginScriptPending && !m_sshPasswordPending && m_passwordByHand == ByHand::No)) {
        m_loginWatch->stop();
        setLoginHeld(false);
        setPasswordByHand(ByHand::No);
        return;
    }
    const Pty::Mode mode = terminalMode();
    // Nicht lesbar: Dann ändert sich hier von selbst nur noch das Ende der Sitzung.
    if (const int pause = mode == Pty::Mode::Unknown ? 500 : 50; m_loginWatch->interval() != pause) m_loginWatch->setInterval(pause);
    // ssh als Programm einer lokalen Sitzung kann ohne Terminal laufen (`ssh -T`), dann kommt der Rohbetrieb nie.
    setLoginHeld(m_loginScriptPending && (mode == Pty::Mode::Unknown || (mode == Pty::Mode::Line && m_type != Type::Ssh)));
    // Nur ein Rohbetrieb, der ununterbrochen und für dieses Programm besteht: Nach einem Abbruch fragt ssh von vorn.
    const qint64 pid = m_backend->processId();
    if (mode != Pty::Mode::Raw) { m_rawSince.invalidate(); return; }
    dropSshPassword();
    setPasswordByHand(ByHand::No);
    if (!m_rawSince.isValid() || pid != m_rawPid) { m_rawSince.start(); m_rawPid = pid; }
    // „Anmeldung vorbei“ heißt nicht „Shell bereit“: dieselbe Frist wie bei einer lokalen Shell.
    if (m_rawSince.elapsed() >= kLoginDelayMs) runLoginScript();
}

void Session::setLoginHeld(bool held) {
    if (held == m_loginHeld) return;
    m_loginHeld = held;
    emit loginScriptHeldChanged();
}

void Session::runLoginScript() {
    if (!m_loginScriptPending) return;
    m_loginScriptPending = false;   // genau einmal senden
    setLoginHeld(false);
    if (terminalMode() == Pty::Mode::Unknown) dropSshPassword();   // was jetzt fragt, kann ein Befehl daraus sein
    // Jede nicht-leere Zeile als Befehl + Enter (CR) senden. Direkt ans Backend,
    // nicht über write() — automatisierte Eingabe braucht keine Tipp-Beobachtung.
    QByteArray out;
    const QStringList lines =
        m_loginScript.split(QRegularExpression(QStringLiteral("\r\n|\r|\n")));
    for (const QString &ln : lines) {
        if (ln.trimmed().isEmpty()) continue;
        out += ln.toUtf8();
        out += '\r';
        // QTMUX-166: Startet das Skript einen Agenten, wird er hier vermerkt — es läuft
        // an observeInput vorbei. Gemessen 2026-12-19: Eine über `loginScript`
        // gestartete Sitzung (so startet ein steuernder Agent seine Worker) kam nach dem
        // Neustart als nackte Shell zurück. Zugleich beginnt hier die Uhr eines
        // wiederhergestellten Agenten: erst jetzt ist seine Startzeile abgesetzt.
        if (!m_programIsAgent) {
            if (const AgentInfo *agent = AgentRegistry::detect(ln)) {
                // Ein wiederhergestellter Agent ist schon vermerkt (setRestoredAgent) —
                // mit der AUFBEWAHRTEN Zeile. Die hier abgesetzte trägt zusätzlich die
                // Argumente der Fortsetzung und darf sie nicht ersetzen: Nicht bei jedem
                // Agenten lassen die sich wieder herauslösen (`codex resume <id>`), und
                // der nächste Start hängte sie ein zweites Mal an.
                if (m_agentRestoreNote != 0 && m_agentId == agent->id) markAgentLaunched();
                else noteAgentStart(*agent, ln, /*keepRef=*/true);
            }
        }
    }
    if (!out.isEmpty() && m_backend) m_backend->write(out);
}

void Session::onBackendData(const QByteArray &data) {
    if (!m_screen) return;
    if (m_historyPending) {
        // Solange der wiederhergestellte Verlauf aussteht, darf nichts vor ihm im Screen
        // landen — sonst stuende das frische Prompt UEBER der Historie statt darunter.
        m_pendingOutput += data;
        if (m_pendingOutput.size() > kMaxPendingOutput) flushPendingHistory();
        return;
    }
    m_screen->inputWrite(data);
}

void Session::setPendingHistory(const QByteArray &dump, int lastKnownCols) {
    if (dump.isEmpty() || !m_screen) return;
    m_pendingHistory = dump;
    m_pendingCols = lastKnownCols;
    m_historyPending = true;
    // Sicherheitsnetz: Kommt nie ein resize() (headless, oder ein Fenster, das seit dem
    // Neustart nie sichtbar war — dessen Panes entstehen erst beim Umschalten), wird der
    // Verlauf nach kurzer Frist mit der zuletzt bekannten Breite eingespielt.
    if (!m_historyTimer) {
        m_historyTimer = new QTimer(this);
        m_historyTimer->setSingleShot(true);
        connect(m_historyTimer, &QTimer::timeout, this, &Session::flushPendingHistory);
    }
    m_historyTimer->start(kHistoryHoldMs);
}

// Entfernt frühere Ehrlichkeits-Marker aus einem Verlaufs-Dump. Ohne das
// akkumulieren sie: Der eingespielte Marker wird beim nächsten Beenden Teil des
// Schnappschusses, und nach zehn Neustarts stünden zehn Marker da — Tapete statt
// Warnung (beim E2E am zweiten Neustart gemessen). Die Signatur „── QTmux: " ist
// in beiden Sprachen identisch und überlebt auch einen Sprachwechsel dazwischen.
static void stripRestoreMarkers(QByteArray &dump) {
    static const QByteArray sig = QByteArrayLiteral("\xe2\x94\x80\xe2\x94\x80 QTmux: ");
    qsizetype idx = dump.indexOf(sig);
    while (idx >= 0) {
        qsizetype start = dump.lastIndexOf('\n', idx);
        start = (start < 0) ? 0 : start + 1;
        qsizetype end = dump.indexOf('\n', idx);
        end = (end < 0) ? dump.size() : end + 1;
        dump.remove(start, end - start);
        idx = dump.indexOf(sig, start);
    }
}

void Session::markRestored(const QDateTime &snapshotTime) {
    if (!m_screen) return;
    // Übersetzt (i18n-Regel: jede sichtbare Zeichenkette), aber bewusst KEINE
    // Programmausgabe-Optik: gedimmt + kursiv, Linienzeichen und das Präfix
    // „QTmux:" markieren die Zeile als Meldung des Terminals, nicht der Shell.
    const QString text = snapshotTime.isValid()
        ? QCoreApplication::translate(
              "Session",
              "── QTmux: Sitzung wiederhergestellt — Schnappschuss vom %1, der frühere "
              "Prozess ist beendet, darunter beginnt eine neue Shell ──")
              .arg(snapshotTime.toString(QStringLiteral("yyyy-MM-dd HH:mm")))
        : QCoreApplication::translate(
              "Session",
              "── QTmux: Sitzung wiederhergestellt — der frühere Prozess ist beendet, "
              "es beginnt eine neue Shell ──");
    // Stufe 2b: Bei einem wiederhergestellten Agenten sagt eine ZWEITE Zeile, ob die
    // Unterhaltung fortgesetzt wird — die Kette riss 2026-08-07 still (leere Kennung →
    // kommentarlos frischer Start), und genau diese Stille darf nicht zurückkommen.
    // „Angefordert", nicht „fortgesetzt": ob der Agent wirklich fündig wird, zeigt
    // seine eigene Ausgabe direkt darunter. Präfix „── QTmux: " bewusst identisch,
    // damit stripRestoreMarkers auch diese Zeile vor dem nächsten Marker entfernt.
    QString agentNote;
    if (m_agentRestoreNote == 2)
        agentNote = QCoreApplication::translate(
            "Session", "── QTmux: Agent — Fortsetzung der letzten Unterhaltung angefordert ──");
    else if (m_agentRestoreNote == 1)
        agentNote = QCoreApplication::translate(
            "Session", "── QTmux: Agent — startet ohne bisherige Unterhaltung ──");
    QByteArray marker =
        QByteArrayLiteral("\r\n\x1b[0;2;3m") + text.toUtf8() + QByteArrayLiteral("\x1b[0m\r\n");
    if (!agentNote.isEmpty())
        marker += QByteArrayLiteral("\x1b[0;2;3m") + agentNote.toUtf8()
                  + QByteArrayLiteral("\x1b[0m\r\n");
    if (m_historyPending) {
        // Verlauf steht noch aus (RestoreMode::Full): Marker ans Ende des Dumps —
        // er erscheint damit NACH dem Schnappschuss und VOR dem frischen Prompt
        // (die pendingOutput-Mechanik hält Backend-Ausgabe ohnehin zurück).
        // Vorher frühere Marker entfernen, sonst wächst pro Neustart einer dazu.
        stripRestoreMarkers(m_pendingHistory);
        m_pendingHistory += marker;
        return;
    }
    // Ohne Verlauf (RestoreMode::WithoutHistory bzw. Dump fehlt): denselben
    // Rückhalte-Mechanismus nutzen, damit der Marker VOR dem ersten Prompt steht.
    setPendingHistory(marker, 0);
}

void Session::setConPtyHost(bool on) {
    m_conPtyHost = on;
    if (m_screen) m_screen->setReflow(on);
}

void Session::flushPendingHistory() {
    if (!m_historyPending) return;
    m_historyPending = false;                  // vor dem Schreiben loeschen: inputWrite
                                               // laeuft in Callbacks, die zurueckrufen koennen
    if (m_historyTimer) m_historyTimer->stop();
    // Netz-Fall: Ohne je gemessene Groesse steht hier noch der geratene Startwert 80 —
    // also gerade die Breite, die den Verlauf zerhackt. Die zuletzt bekannte Breite ist
    // die beste verfuegbare Naeherung; ueber resize() gesetzt, damit Screen, Backend und
    // die gemeldete Rastergroesse zusammenpassen (ein spaeteres echtes resize korrigiert
    // sie ohnehin). Rekursion ist ausgeschlossen: m_historyPending steht bereits auf false.
    const int cols = m_pendingCols;
    m_pendingCols = 0;
    if (cols > 0 && cols != m_cols) resize(cols, m_rows);
    if (m_screen) {
        if (!m_pendingHistory.isEmpty()) {
            m_screen->inputRestored(m_pendingHistory);
            // ConPTY beginnt mit ESC[2J ESC[H und malt seinen eigenen (leeren) Puffer —
            // was vom Verlauf noch auf dem sichtbaren Bildschirm steht, wäre danach weg
            // (am Windows-11-Mitschnitt: die letzten 27 von 40 Zeilen samt Marker). Also
            // den Verlauf vorher vollständig in den Scrollback schieben; eine angefangene
            // letzte Zeile zuerst abschließen, sonst bliebe sie oben stehen und fiele dem
            // ESC[2J zum Opfer. forkpty-Shells löschen nicht — dort bleibt der Verlauf
            // sichtbar über dem frischen Prompt wie bisher.
            if (m_conPtyHost) {
                if (m_screen->cursor().x() != 0) m_screen->inputWrite(QByteArrayLiteral("\r\n"));
                m_screen->clearViewportKeepScrollback();
            }
        }
        if (!m_pendingOutput.isEmpty()) m_screen->inputWrite(m_pendingOutput);
    }
    m_pendingHistory = QByteArray();           // Speicher wirklich freigeben (clear()
    m_pendingOutput = QByteArray();            // behielte die Kapazitaet des Dumps)
}

void Session::resize(int cols, int rows) {
    cols = boundedCols(cols);   // dieselbe Größe für Bildschirm, Programm und Anzeige
    rows = boundedRows(rows);
    m_pendingCols = 0;   // gemessen: Die Breite aus der Verlaufsdatei gilt nur, solange niemand gemessen hat
    if (cols == m_cols && rows == m_rows) {
        // QTMUX-130: Auch eine unveraenderte Groesse ist die ERSTE gemessene. Traefe ein
        // Pane zufaellig genau die Startwerte 80x24, bliebe der Verlauf sonst bis zum
        // Sicherheitsnetz-Timer haengen — und wuerde am Ende doch bei 80 umbrochen.
        flushPendingHistory();
        return;
    }
    m_cols = cols;
    m_rows = rows;
    if (m_screen) m_screen->setSize(rows, cols);
    if (m_backend) m_backend->resize(cols, rows);
    // Erst JETZT steht die Breite fest, auf die der Verlauf umbrechen soll (nach
    // setSize, sonst wraeppte libvterm ihn wieder auf die alte Breite).
    flushPendingHistory();
    // QTMUX-120: Erst hier — und nur hier — steht die Größe fest, die auch im PTY
    // ankommt. Der Aufruf kommt aus TerminalItem::applyPendingResize, also NACH der
    // 60-ms-Entprellung aus QTMUX-86; die transienten Zwischengrößen des Layouts
    // erreichen diese Stelle nie und können die Anzeige darum nicht flackern lassen.
    emit sizeChanged();
}

} // namespace qtmux
