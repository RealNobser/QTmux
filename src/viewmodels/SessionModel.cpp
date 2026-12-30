#include "RestoreReport.h"
#include "ActivityMark.h"
#include "SessionModel.h"
#include "SafeFileRead.h"
#include "HistoryDump.h"
#include "HierarchyStore.h"
#include "MembershipInfo.h"
#include "RoleBrief.h"
#include "AgentRegistry.h"
#include "Session.h"
#include "VtScreen.h"
#include "PluginHost.h"
#include "PtyBackend.h"
#include "SerialBackend.h"
#include "SshBackend.h"
#include "ShellRegistry.h"

#include <QPointer>
#include <QSerialPortInfo>
#include <QSettings>
#include <QTimer>
#include <QUuid>
#include <QVariantMap>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <algorithm>   // std::rotate (moveBlock)

namespace qtmux {

SessionModel::SessionModel(QObject *parent) : QAbstractListModel(parent) {
    // QTMUX-167, Tranche 6: Flyout und Toast lesen die Zugehörigkeit über membershipFor.
    if (HierarchyStore *st = HierarchyStore::instance())
        connect(st, &HierarchyStore::changed, this, &SessionModel::membershipsChanged);
    // Arbeitsverzeichnis der Shell-Sessions periodisch nachführen. CWD ändert sich
    // nur gelegentlich (nach cd), daher genügt ein träges Intervall; jede Session
    // meldet via workingDirectoryChanged nur echte Änderungen (kein Repaint-Spam).
    m_cwdPoll = new QTimer(this);
    m_cwdPoll->setInterval(1500);
    connect(m_cwdPoll, &QTimer::timeout, this, [this]() {
        for (Session *s : m_sessions) {
            s->refreshWorkingDirectory();
            // QTMUX-58: Branch im selben Takt. Eigener Aufruf, weil refreshWorkingDirectory()
            // bei OSC-7-Sessions sofort aussteigt — und weil `git checkout` den Branch
            // wechselt, ohne dass sich das Verzeichnis ändert.
            s->refreshGitBranch();
            // QTMUX-166: Läuft der vermerkte Agent noch? Derselbe träge Takt genügt —
            // gespeichert wird frühestens beim nächsten Sichern, nicht je Tastendruck.
            s->refreshAgentPresence();
        }
    });
    m_cwdPoll->start();

    // QTMUX-139: Stillstand-Erkennung. Eigener, trägerer Takt als das CWD-Polling.
    m_stallClock.start();
    m_stallPoll = new QTimer(this);
    m_stallPoll->setInterval(kStallTickMs);
    connect(m_stallPoll, &QTimer::timeout, this, &SessionModel::sampleStalls);
    if (m_stallMinutes > 0) m_stallPoll->start();
}

void SessionModel::setStallMinutes(int minutes) {
    minutes = qMax(0, minutes);
    if (minutes == m_stallMinutes) return;
    m_stallMinutes = minutes;
    emit stallMinutesChanged();
    // Bestehende Sessions sofort umstellen; beim Abschalten EINE Abtastung, damit ein
    // laufender Stillstand sich auflöst, bevor der Takt stehen bleibt.
    sampleStalls();
    if (m_stallMinutes > 0) { if (!m_stallPoll->isActive()) m_stallPoll->start(); }
    else m_stallPoll->stop();
}

void SessionModel::sampleStalls() {
    const qint64 now = m_stallClock.elapsed();
    for (Session *s : m_sessions) {
        s->setStallThresholdMs(qint64(m_stallMinutes) * 60000);
        // Lücke über drei Takte = Rechner schlief bzw. Event-Loop stand → neu ansetzen.
        s->setStallMaxGapMs(3 * kStallTickMs);
        s->sampleStall(now);
    }
}

static_assert(int(SessionAlert::None) == SessionModel::NoAlert
              && int(SessionAlert::Stalled) == SessionModel::StalledAlert
              && int(SessionAlert::Waiting) == SessionModel::WaitingAlert
              && int(SessionAlert::Error) == SessionModel::ErrorAlert);

SessionAlerts SessionModel::alertsOf(const Session *s) {
    SessionAlerts a;
    if (!s) return a;
    a.stalled = s->stalled();
    a.waiting = s->activity() == Session::Activity::Waiting;
    a.error = s->activity() == Session::Activity::Error || s->state() == BackendState::Error;
    return a;
}

namespace {
int countAlert(const QList<Session *> &sessions, SessionAlert a) {
    return int(std::count_if(sessions.cbegin(), sessions.cend(),
                             [a](const Session *s) { return SessionModel::alertsOf(s).has(a); }));
}
} // namespace

int SessionModel::waitingCount() const { return countAlert(m_sessions, SessionAlert::Waiting); }
int SessionModel::errorCount() const { return countAlert(m_sessions, SessionAlert::Error); }
int SessionModel::stalledCount() const { return countAlert(m_sessions, SessionAlert::Stalled); }

QVariantMap SessionModel::alertFor(const QList<int> &sessionIds, int frontSid) const {
    SessionAlert worst = SessionAlert::None;
    int sid = -1, errors = 0, waiting = 0, stalled = 0;
    for (int id : sessionIds) {
        const SessionAlerts a = alertsOf(sessionById(id));
        errors += a.error;
        waiting += a.waiting;
        stalled += a.stalled;
        if (a.worst() > worst) { worst = a.worst(); sid = id; }
    }
    const bool pulses = std::any_of(sessionIds.cbegin(), sessionIds.cend(), [&](int id) {
        const Session *s = sessionById(id);
        return s && alertPulses(alertsOf(s), s->needsAttention(), id == frontSid);
    });
    return {{QStringLiteral("alert"), int(worst)}, {QStringLiteral("sid"), sid},
            {QStringLiteral("errors"), errors}, {QStringLiteral("waiting"), waiting},
            {QStringLiteral("stalled"), stalled},
            {QStringLiteral("pulses"), pulses}};
}

int SessionModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : count();
}

QVariant SessionModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= count()) return {};
    Session *s = m_sessions.at(index.row());
    switch (role) {
    case TitleRole:   return s->title();
    case IdRole:      return s->id();            // stabile ID (MCP-Referenz)
    case StateRole:   return s->activityInt();   // Sidebar-Ring folgt der Aktivität
    case TypeRole:    return static_cast<int>(s->type());
    case AgentRole:   return s->agentId();
    case AttentionRole: return s->needsAttention();
    case NotificationRole: return s->lastNotification();
    case McpControllerRole: return s->mcpController();
    case ProgressActiveRole: return s->progressActive();
    case ProgressStateRole: return s->progressState();
    case ProgressValueRole: return s->progressValue();
    case WorkingDirRole: return s->workingDirectory();
    case GitBranchRole: return s->gitBranch();
    case GitDetachedRole: return s->gitDetached();
    case QueuedCountRole: return s->queuedCount();
    case OwnerTypingRole: return s->ownerTyping();
    case QueueNoteRole:   return s->queueNote();
    case GroupRole:   return s->group();
    case SessionRole: return QVariant::fromValue(static_cast<QObject *>(s));
    default:          return {};
    }
}

QHash<int, QByteArray> SessionModel::roleNames() const {
    return {
        {TitleRole,   "title"},
        {IdRole,      "sessionId"},
        {StateRole,   "runState"},
        {TypeRole,    "sessionType"},
        {AgentRole,   "agentId"},
        {AttentionRole, "needsAttention"},
        {NotificationRole, "lastNotification"},
        {McpControllerRole, "mcpController"},
        {ProgressActiveRole, "progressActive"},
        {ProgressStateRole, "progressState"},
        {ProgressValueRole, "progressValue"},
        {WorkingDirRole, "workingDir"},
        {GitBranchRole, "gitBranch"},
        {GitDetachedRole, "gitDetached"},
        {QueuedCountRole, "queuedCount"},
        {OwnerTypingRole, "ownerTyping"},
        {QueueNoteRole, "queueNote"},
        {GroupRole, "group"},
        {SessionRole, "session"},
    };
}

void SessionModel::wireSession(Session *s, int row) {
    // Bei Titel-/Zustandswechsel die betroffene Sidebar-Zeile aktualisieren.
    auto refresh = [this, s]() {
        const int r = static_cast<int>(m_sessions.indexOf(s));
        if (r >= 0) {
            const QModelIndex idx = index(r);
            emit dataChanged(idx, idx,
                {TitleRole, StateRole, AgentRole, AttentionRole, NotificationRole,
                 McpControllerRole, ProgressActiveRole, ProgressStateRole, ProgressValueRole,
                 WorkingDirRole, GitBranchRole, GitDetachedRole, QueuedCountRole,
                 OwnerTypingRole, QueueNoteRole});
        }
    };
    connect(s, &Session::titleChanged, this, refresh);
    connect(s, &Session::stateChanged, this, refresh);
    connect(s, &Session::agentChanged, this, refresh);
    connect(s, &Session::restoreOutcomeChanged, this, &SessionModel::restoreReportChanged);
    connect(s, &Session::agentSessionRefChanged, this, &SessionModel::restoreReportChanged);
    connect(s, &Session::agentChanged, this, &SessionModel::restoreReportChanged);
    connect(s, &Session::ownerTypingChanged, this, [this, s] {
        if (s->ownerTyping()) emit ownerTyped();
    });
    connect(s, &Session::activityChanged, this, refresh);
    connect(s, &Session::notificationChanged, this, refresh);
    connect(s, &Session::attentionChanged, this, refresh);
    connect(s, &Session::mcpControllerChanged, this, refresh);
    connect(s, &Session::progressChanged, this, refresh);
    connect(s, &Session::workingDirectoryChanged, this, refresh);
    connect(s, &Session::gitBranchChanged, this, refresh);   // QTMUX-58
    connect(s, &Session::queueChanged, this, refresh);      // QTMUX-90
    connect(s, &Session::ownerTypingChanged, this, refresh);
    connect(s, &Session::queueNoteChanged, this, refresh);
    connect(s, &Session::stallChanged, this, refresh);      // QTMUX-139

    // Ruhezustands-Sperre an den Aktivitätszustand koppeln (QTMUX-89). Bewusst eine
    // eigene Verbindung statt eines Anhängsels an `refresh`: Die Sidebar-Aktualisierung
    // ist rein kosmetisch, das hier greift ins System und muss auch dann laufen, wenn
    // an der Anzeige einmal etwas geändert wird.
    connect(s, &Session::activityChanged, this, &SessionModel::updateSleepInhibit);
    connect(s, &Session::stateChanged,    this, &SessionModel::updateSleepInhibit);

    // Statusleisten-Zähler (Design 1a, Teil B): eigene Verbindung, aus demselben Grund
    // wie oben — die Zähler sollen auch dann stimmen, wenn an `refresh` etwas geändert
    // wird. `countersChanged` ist der Bindungsanker für die Statusleiste.
    connect(s, &Session::activityChanged, this, &SessionModel::countersChanged);
    connect(s, &Session::stallChanged, this, &SessionModel::countersChanged);   // QTMUX-139
    connect(s, &Session::stateChanged, this, &SessionModel::countersChanged);   // Verbindung fehlgeschlagen

    // Steigt die Aufmerksamkeit, das Fenster informieren (Dock-/Taskbar-Alert).
    connect(s, &Session::attentionChanged, this, [this, s]() {
        if (s->needsAttention()) {
            const int r = static_cast<int>(m_sessions.indexOf(s));
            if (r >= 0) emit attentionRaised(r);
        }
    });

    // Endet die zugrundeliegende Shell/Verbindung, die Session automatisch entfernen.
    // Verzögert (QueuedConnection), um nicht während der Signalauslösung zu löschen.
    // NICHT beim App-Quit: dort hat saveState() den Zustand bereits gesichert; ein
    // Auto-Remove würde die gerade gespeicherte Session-Liste wieder leeren.
    // 🔑 QPointer statt Zeiger: Eine schon entfernte Sitzung meldet noch aus ihrem Destruktor
    // „Closed“. Bekam die nächste Sitzung danach dieselbe Speicheradresse, fand indexOf(s) die
    // NEUE, und das eben geöffnete Fenster verschwand.
    connect(s, &Session::stateChanged, this, [this, s]() {
        if (m_shuttingDown || !m_sessions.contains(s)) return;
        if (s->state() == BackendState::Closed) {
            QMetaObject::invokeMethod(this, [this, p = QPointer<Session>(s)]() {
                if (m_shuttingDown || !p) return;
                const int r = static_cast<int>(m_sessions.indexOf(p.data()));
                if (r >= 0) closeSession(r);
            }, Qt::QueuedConnection);
        }
    });
    Q_UNUSED(row);
}

void SessionModel::setNextSessionUid(const QString &uid) { m_nextUid = uid.trimmed(); }

Session *SessionModel::newSession() {
    auto *s = new Session(this);
    // Die gespeicherte Kennung gehört genau EINER Sitzung: verbraucht wird sie hier, und
    // eine, die schon eine laufende Sitzung trägt (doppelter Eintrag im gespeicherten
    // Stand), bekommt die neue nicht — sie behält ihre frisch erzeugte.
    const QString uid = m_nextUid;
    m_nextUid.clear();
    if (!uid.isEmpty()) {
        bool taken = false;
        for (const Session *o : m_sessions) taken = taken || o->uid() == uid;
        if (!taken) s->setUid(uid);
    }
    return s;
}

int SessionModel::createShellSession(const QString &workingDir, const QString &program,
                                     const QString &loginScript) {
    auto *s = newSession();
    auto *pty = new PtyBackend();
    // Startverzeichnis: ein explizit gewünschtes hat Vorrang. Sonst (neue Shell aus
    // der UI/MCP ohne Verzeichnis) das LIVE-Verzeichnis der zuletzt aktiven
    // Shell-Session übernehmen — wie „Neuer Tab" in Terminal.app/iTerm. Beim Restore
    // NICHT (jede Session bringt ihr gespeichertes Verzeichnis mit); SSH/Seriell/
    // Plugin haben kein sinnvolles lokales CWD → dann bleibt es beim Home-Fallback.
    QString dir = workingDir;
    if (dir.isEmpty() && !m_restoring && m_activeRow >= 0 && m_activeRow < count()) {
        Session *active = m_sessions.at(m_activeRow);
        if (active && active->type() == Session::Type::Shell)
            dir = active->currentWorkingDirectory();
    }
    if (!dir.isEmpty()) pty->setWorkingDirectory(dir);
    if (!program.isEmpty()) pty->setProgram(program);   // leer = Standard-Shell
    // Lokale Shells als Login-Shell starten (wie Terminal.app/iTerm) → ~/.zprofile,
    // /etc/zprofile (path_helper/Homebrew-PATH), ~/.bash_profile … werden geladen.
    pty->setLoginShell(true);
    s->setLoginScript(loginScript);
    // Eigene Session-ID in die Shell-Umgebung legen: ein steuernder Agent liest
    // $QTMUX_SESSION_ID und meldet sich per MCP-Tool attach_controller(id) an.
    pty->setExtraEnv(shellEnvironment(s->id(), m_announceHyperlinks, s->uid()));
    s->attachBackend(pty, Session::Type::Shell, 80, 24);
    // Initialtitel aus dem gestarteten Programm ableiten (z. B. "PowerShell",
    // "Eingabeaufforderung", "Bash") — Session::setTitle verschönert ihn. So zeigt
    // die Sidebar sofort einen Namen statt eines Pfads, auch bevor ein OSC-Titel kommt.
    s->setTitle(program.isEmpty() ? PtyBackend::defaultShell() : program);
    // QTMUX-166: Ist das Programm selbst ein Agent (so startet ein steuernder Agent
    // seine Worker über MCP), kennt die Sitzung ihn ab jetzt — vorher blieb sie eine
    // namenlose Shell und kam nach dem Neustart ohne Fortsetzung zurück.
    s->setProgramAgent(program);

    const int row = count();
    beginInsertRows({}, row, row);
    m_sessions.append(s);
    SessionConfig cfg;
    cfg.type = static_cast<int>(Session::Type::Shell);
    cfg.workingDir = workingDir;
    // Aufbewahrt wird das Programm OHNE die Auswahl der Unterhaltung; die Kennung steht
    // getrennt daneben. Sonst trüge der gespeicherte Stand `--resume <alt>` weiter.
    cfg.program = s->programIsAgent() ? AgentRegistry::cleanStartLine(program) : program;
    cfg.agentSessionRef = s->agentSessionRef();
    m_configs.append(cfg);
    endInsertRows();

    wireSession(s, row);
    s->start(80, 24);
    emit countChanged();
    emit countersChanged();   // Statusleisten-Zaehler haengen an der Session-Menge
    saveState();
    return row;
}

QVariantList SessionModel::availableShells() const {
    QVariantList out;
    for (const ShellInfo &sh : ShellRegistry::available()) {
        QVariantMap m;
        m[QStringLiteral("program")] = sh.program;
        m[QStringLiteral("name")] = sh.name;
        out.append(m);
    }
    return out;
}

int SessionModel::createSerialSession(const QString &portName, int baud,
                                      const QString &loginScript) {
    auto *s = newSession();
    auto *serial = new SerialBackend();
    serial->setPortName(portName);
    serial->setBaudRate(baud);
    s->setLoginScript(loginScript);
    s->attachBackend(serial, Session::Type::Serial, 80, 24);
    s->setTitle(portName);

    const int row = count();
    beginInsertRows({}, row, row);
    m_sessions.append(s);
    m_configs.append({static_cast<int>(Session::Type::Serial), portName, baud});
    endInsertRows();

    wireSession(s, row);
    s->start(80, 24);
    emit countChanged();
    emit countersChanged();   // Statusleisten-Zaehler haengen an der Session-Menge
    saveState();
    return row;
}

int SessionModel::createSshSession(const QString &host, int port,
                                   const QString &user, const QString &identityFile,
                                   const QString &loginScript, const QString &password) {
    auto *s = newSession();
    auto *ssh = new SshBackend();
    ssh->setHost(host);
    ssh->setPort(port > 0 ? port : 22);
    ssh->setUser(user);
    ssh->setIdentityFile(identityFile);
    s->setLoginScript(loginScript);
    s->setSshPassword(password);   // Vault-Auto-Fill (leer = keins; nicht persistiert)
    s->attachBackend(ssh, Session::Type::Ssh, 80, 24);
    s->setTitle(ssh->target());

    const int row = count();
    beginInsertRows({}, row, row);
    m_sessions.append(s);
    SessionConfig cfg;
    cfg.type = static_cast<int>(Session::Type::Ssh);
    cfg.host = host;
    cfg.sshPort = port > 0 ? port : 22;
    cfg.user = user;
    cfg.identity = identityFile;
    m_configs.append(cfg);
    endInsertRows();

    wireSession(s, row);
    s->start(80, 24);
    emit countChanged();
    emit countersChanged();   // Statusleisten-Zaehler haengen an der Session-Menge
    saveState();
    return row;
}

int SessionModel::createPluginSession(const QString &pluginId, const QString &typeId) {
    // Backend kommt vom Plugin (QTMUX-8); ohne Plugin/Typ keine Session — beim
    // Restore mit deinstalliertem Plugin wird der Eintrag so still übersprungen.
    ITerminalBackend *backend = PluginHost::instance().createBackend(pluginId, typeId);
    if (!backend) return -1;

    auto *s = newSession();
    s->attachBackend(backend, Session::Type::App, 80, 24);
    const QString name = PluginHost::instance().backendTypeName(pluginId, typeId);
    s->setTitle(name.isEmpty() ? pluginId : name);

    const int row = count();
    beginInsertRows({}, row, row);
    m_sessions.append(s);
    SessionConfig cfg;
    cfg.type = static_cast<int>(Session::Type::App);
    cfg.pluginId = pluginId;
    cfg.pluginType = typeId;
    m_configs.append(cfg);
    endInsertRows();

    wireSession(s, row);
    s->start(80, 24);
    emit countChanged();
    emit countersChanged();   // Statusleisten-Zaehler haengen an der Session-Menge
    saveState();
    return row;
}

QStringList SessionModel::availableSerialPorts() const {
    QStringList ports;
    const auto infos = QSerialPortInfo::availablePorts();
    for (const QSerialPortInfo &info : infos) ports << info.portName();
    return ports;
}

QObject *SessionModel::sessionAt(int row) const {
    if (row < 0 || row >= count()) return nullptr;
    return m_sessions.at(row);
}

int SessionModel::rowForId(int id) const {
    for (int i = 0; i < count(); ++i)
        if (m_sessions.at(i)->id() == id) return i;
    return -1;
}

Session *SessionModel::sessionById(int id) const {
    const int r = rowForId(id);
    return r >= 0 ? m_sessions.at(r) : nullptr;
}

void SessionModel::setActiveRow(int row) {
    for (int i = 0; i < count(); ++i) {
        m_sessions.at(i)->setActive(i == row);
    }
    if (row != m_activeRow) {
        m_activeRow = row;
        saveState();
    }
}

void SessionModel::closeSession(int row) {
    if (row < 0 || row >= count()) return;
    beginRemoveRows({}, row, row);
    Session *s = m_sessions.takeAt(row);
    m_configs.removeAt(row);
    endRemoveRows();
    // QTMUX-167: Eine endgültig geschlossene Sitzung verliert ihre Zugehörigkeit. Beim
    // Beenden von QTmux läuft dieser Weg nicht (shutdownAll entfernt keine Zeilen), die
    // Kennung übersteht den Neustart samt Zugehörigkeit.
    if (!m_shuttingDown)
        if (HierarchyStore *st = HierarchyStore::instance()) st->sessionClosed(s->uid());
    s->deleteLater();
    emit countChanged();
    emit countersChanged();   // Statusleisten-Zaehler haengen an der Session-Menge
    emit groupsChanged();
    // Die geschlossene Session kann die letzte gewesen sein, die „busy" meldete. Ihre
    // Signalverbindung stirbt mit ihr, also hier ausdrücklich nachführen — sonst bliebe
    // die Sperre stehen und der Rechner schliefe nie wieder ein (QTMUX-89).
    updateSleepInhibit();
    saveState();
}

bool SessionModel::moveRowInternal(int from, int to) {
    if (from < 0 || from >= count() || to < 0 || to >= count() || from == to) return false;
    // beginMoveRows erwartet bei Abwärtsbewegung den Zielindex +1.
    const int dest = to > from ? to + 1 : to;
    if (!beginMoveRows({}, from, from, {}, dest)) return false;
    m_sessions.move(from, to);
    m_configs.move(from, to);
    endMoveRows();

    // Aktive Zeile mitführen.
    if (m_activeRow == from) m_activeRow = to;
    else if (from < to && m_activeRow > from && m_activeRow <= to) --m_activeRow;
    else if (to < from && m_activeRow >= to && m_activeRow < from) ++m_activeRow;
    return true;
}

bool SessionModel::moveBlock(int first, int last, int dest) {
    // `dest` = Zielzeile (aktuelle Nummerierung), VOR die der Block eingefügt wird.
    // Gültig nur außerhalb [first, last+1] — sonst würde der Block in sich selbst wandern.
    if (first < 0 || last >= count() || first > last) return false;
    if (dest >= first && dest <= last + 1) return false;
    if (!beginMoveRows({}, first, last, {}, dest)) return false;
    // Aktive Session merken (m_activeRow ist ein reiner Index, kein persistenter QModelIndex).
    Session *active = (m_activeRow >= 0 && m_activeRow < count()) ? m_sessions.at(m_activeRow) : nullptr;
    auto reorder = [first, last, dest](auto &vec) {
        if (dest < first)                                   // aufwärts
            std::rotate(vec.begin() + dest, vec.begin() + first, vec.begin() + last + 1);
        else                                                // abwärts (dest > last+1)
            std::rotate(vec.begin() + first, vec.begin() + last + 1, vec.begin() + dest);
    };
    reorder(m_sessions);
    reorder(m_configs);
    endMoveRows();
    if (active) m_activeRow = m_sessions.indexOf(active);
    return true;
}

void SessionModel::moveGroup(const QString &name, int dir) {
    const QString g = name.trimmed();
    if (g.isEmpty() || dir == 0) return;
    int gStart = -1, gEnd = -1;
    for (int i = 0; i < count(); ++i)
        if (m_sessions.at(i)->group() == g) { if (gStart < 0) gStart = i; gEnd = i; }
    if (gStart < 0) return;   // unbekannte Gruppe
    // Ein-Schritt-Verschiebung = Ziel ist die direkt angrenzende Zeile ober-/unterhalb;
    // moveGroupToRow bestimmt daraus die ganze Nachbarsektion.
    if (dir < 0 && gStart > 0)              moveGroupToRow(g, gStart - 1);
    else if (dir > 0 && gEnd < count() - 1) moveGroupToRow(g, gEnd + 1);
}

void SessionModel::moveGroupToRow(const QString &name, int targetRow) {
    const QString g = name.trimmed();
    if (g.isEmpty() || count() == 0) return;
    int gStart = -1, gEnd = -1;
    for (int i = 0; i < count(); ++i)
        if (m_sessions.at(i)->group() == g) { if (gStart < 0) gStart = i; gEnd = i; }
    if (gStart < 0) return;                                 // unbekannte Gruppe
    targetRow = std::clamp(targetRow, 0, count() - 1);
    if (targetRow >= gStart && targetRow <= gEnd) return;   // auf die eigene Gruppe fallen gelassen

    // Ziel-Sektion = zusammenhängender Lauf gleichen Gruppenwerts um targetRow.
    const QString tv = m_sessions.at(targetRow)->group();
    int tStart = targetRow, tEnd = targetRow;
    while (tStart > 0 && m_sessions.at(tStart - 1)->group() == tv) --tStart;
    while (tEnd < count() - 1 && m_sessions.at(tEnd + 1)->group() == tv) ++tEnd;

    bool moved = false;
    if (tEnd < gStart)       moved = moveBlock(gStart, gEnd, tStart);       // Ziel oberhalb → davor
    else if (tStart > gEnd)  moved = moveBlock(gStart, gEnd, tEnd + 1);     // Ziel unterhalb → danach
    if (moved) { saveState(); emit groupsChanged(); }
}

void SessionModel::moveSession(int from, int to) {
    if (!moveRowInternal(from, to)) return;

    // Gruppe der neuen Nachbarschaft übernehmen (QTMUX-42): Wer eine Kachel in
    // einen Gruppenblock zieht, will sie dort haben — und die Blöcke müssen
    // zusammenhängend bleiben, sonst zerfällt die Section-Anzeige der Sidebar.
    // Maßgeblich ist der obere Nachbar, an Position 0 der untere. Genau deshalb
    // benutzt das Umgruppieren NICHT diesen Weg (moveRowInternal), sonst
    // überschriebe der Nachbar die gerade gesetzte Gruppe wieder.
    const QString neighbour = to > 0 ? m_sessions.at(to - 1)->group()
                            : (count() > 1 ? m_sessions.at(1)->group() : QString());
    if (m_sessions.at(to)->group() != neighbour) {
        m_sessions.at(to)->setGroup(neighbour);
        m_configs[to].group = m_sessions.at(to)->group();
        const QModelIndex idx = index(to);
        emit dataChanged(idx, idx, {GroupRole});
        emit groupsChanged();
    }

    saveState();
}

int SessionModel::regroupRow(int row) {
    // Jede Gruppe muss ein zusammenhängender Block bleiben (die Sidebar zeigt sie
    // über ListView-Sections). Ziel ist daher das letzte Mitglied derselben Gruppe.
    const QString g = m_sessions.at(row)->group();
    int last = -1;
    for (int i = 0; i < count(); ++i)
        if (i != row && m_sessions.at(i)->group() == g) last = i;

    int to = row;
    if (last >= 0) {
        // Hinter das letzte Mitglied. Bei last > row rutschen die dazwischen
        // liegenden Zeilen nach dem Entfernen hoch — dann ist `last` selbst das Ziel.
        to = (last > row) ? last : last + 1;
    } else if (row > 0 && row < count() - 1
               && !m_sessions.at(row - 1)->group().isEmpty()
               && m_sessions.at(row - 1)->group() == m_sessions.at(row + 1)->group()
               && m_sessions.at(row - 1)->group() != g) {
        // Erstes Mitglied einer neuen Gruppe: bleibt stehen, wo es ist — außer es
        // würde mitten in einem fremden Block liegen und diesen zerreißen. Dann ans
        // Listenende, sonst erschiene die fremde Gruppe in der Sidebar zweimal.
        // Die gruppenlosen Sessions sind dabei ausdrücklich KEIN solcher Block:
        // ihre Section ist unsichtbar, sie darf ruhig in Teile zerfallen — und die
        // Kachel bleibt so dort, wo der Nutzer sie gerade angeklickt hat.
        to = count() - 1;
    }
    if (to == row) return row;
    return moveRowInternal(row, to) ? to : row;
}

void SessionModel::setSessionGroup(int row, const QString &name) {
    if (row < 0 || row >= count()) return;
    Session *s = m_sessions.at(row);
    if (s->group() == name.trimmed()) return;
    s->setGroup(name);
    m_configs[row].group = s->group();
    // Erst umsortieren (jede Gruppe muss ein zusammenhängender Section-Block bleiben),
    // DANN am endgültigen Index benachrichtigen. Andersherum (dataChanged VOR dem Move)
    // aktualisiert der Delegate zwar kurz, aber der unmittelbar folgende beginMoveRows/
    // endMoveRows verschiebt ihn und lässt ihn den alten Gruppenwert wieder eincachen →
    // Farbmarke und Einrückung blieben sporadisch stehen, obwohl das Model (und damit der
    // Menü-Haken) schon stimmte. Mit dataChanged als LETZTEM Ereignis am Zielindex sieht
    // die View zuletzt den korrekten Wert an der korrekten Stelle.
    const int newRow = regroupRow(row);
    const QModelIndex idx = index(newRow);
    emit dataChanged(idx, idx, {GroupRole});
    saveState();
    emit groupsChanged();
}

QStringList SessionModel::groups() const {
    QStringList out;
    for (const Session *s : m_sessions)
        if (!s->group().isEmpty() && !out.contains(s->group())) out << s->group();
    return out;
}

int SessionModel::groupSize(const QString &name) const {
    int n = 0;
    for (const Session *s : m_sessions)
        if (s->group() == name) ++n;
    return n;
}

void SessionModel::renameGroup(const QString &from, const QString &to) {
    const QString src = from.trimmed();
    if (src.isEmpty()) return;
    const QString dst = to.trimmed();
    bool touched = false;
    for (int i = 0; i < count(); ++i) {
        if (m_sessions.at(i)->group() != src) continue;
        m_sessions.at(i)->setGroup(dst);
        m_configs[i].group = dst;
        const QModelIndex idx = index(i);
        emit dataChanged(idx, idx, {GroupRole});
        touched = true;
    }
    if (!touched) return;
    // Beim Umbenennen auf einen bereits vergebenen Namen verschmelzen die Blöcke:
    // jede betroffene Zeile einmal an ihren (neuen) Block anschließen.
    for (int i = 0; i < count(); ++i)
        if (m_sessions.at(i)->group() == dst) regroupRow(i);
    saveState();
    emit groupsChanged();
}

void SessionModel::clearMcpController(int row) {
    if (row < 0 || row >= count()) return;
    m_sessions.at(row)->setMcpController(false);
    // Der Rollen-Refresh läuft über das mcpControllerChanged-Signal (im Ctor verdrahtet).
}

void SessionModel::writeToAll(const QByteArray &data) {
    for (Session *s : m_sessions)
        if (s) s->write(data);
}

void SessionModel::writeToAllFromUser(const QByteArray &data) {
    for (Session *s : m_sessions)
        if (s) s->writeFromUser(data);
}

QList<int> SessionModel::sessionIds() const {
    QList<int> ids;
    for (Session *s : m_sessions)
        if (s) ids << s->id();
    return ids;
}

void SessionModel::pasteFromUser(const QList<int> &ids, const QByteArray &data) {
    for (int id : ids)
        if (Session *s = sessionById(id)) s->pasteFromUser(data);
}

QStringList SessionModel::sessionsWithOwnerTyping() const {
    QStringList ids;
    for (Session *s : m_sessions)
        if (s && s->ownerTyping()) ids << QString::number(s->id());
    return ids;
}

void SessionModel::sendText(int row, const QString &text, bool submit, int enterDelayMs) {
    if (row < 0 || row >= count() || text.isEmpty()) return;
    Session *s = m_sessions.at(row);
    if (!s) return;
    const QByteArray data = text.toUtf8();
    const int delay = enterDelayMs < 0 ? Session::pasteEnterDelayMs(data.size())
                                       : enterDelayMs;
    if (submit)
        s->writePastedWithEnter(data, delay);    // QTMUX-31 + Paste-Rahmung (Modus 2004)
    else
        s->writePasted(data);
}

// --- Prompt-Warteschlange (QTMUX-90) ---------------------------------------------
// Reine Durchreiche an die Session; die Abgabe-Regel und der FIFO liegen Gui-frei in
// PromptQueue/mayDispatchNext. Der Zaehler auf der Kachel kommt ueber QueuedCountRole.

bool SessionModel::queueText(int row, const QString &text) {
    if (row < 0 || row >= count()) return false;
    Session *s = m_sessions.at(row);
    // Dieser Weg ist der Dialog des Menschen in der Oberfläche; über MCP reiht
    // McpServer mit dem dortigen Absender ein.
    return s ? s->queueText(text, tr("Ihnen (Oberfläche)")) : false;
}

QStringList SessionModel::queuedSenders(int row) const {
    if (row < 0 || row >= count()) return {};
    Session *s = m_sessions.at(row);
    return (s && s->promptQueue()) ? s->promptQueue()->senders() : QStringList{};
}

void SessionModel::releaseOwnerDraft(int row) {
    if (row < 0 || row >= count()) return;
    if (Session *s = m_sessions.at(row)) s->releaseOwnerDraft();
}

int SessionModel::queuedCount(int row) const {
    if (row < 0 || row >= count()) return 0;
    Session *s = m_sessions.at(row);
    return s ? s->queuedCount() : 0;
}

QStringList SessionModel::queuedEntries(int row) const {
    if (row < 0 || row >= count()) return {};
    Session *s = m_sessions.at(row);
    return (s && s->promptQueue()) ? s->promptQueue()->entries() : QStringList{};
}

bool SessionModel::removeQueuedAt(int row, int index) {
    if (row < 0 || row >= count()) return false;
    Session *s = m_sessions.at(row);
    return (s && s->promptQueue()) ? s->promptQueue()->removeAt(index) : false;
}

int SessionModel::clearQueue(int row) {
    if (row < 0 || row >= count()) return 0;
    Session *s = m_sessions.at(row);
    return (s && s->promptQueue()) ? s->promptQueue()->clear() : 0;
}

namespace {
QString &dataDirOverride()
{
    static QString dir;
    return dir;
}
/// So viel liest QTmux von einem Verlauf, und mehr schreibt es nie.
qint64 &historyLimit()
{
    static qint64 limit = safefile::limits::kHistoryDump;
    return limit;
}
safefile::Reader &historyReader()
{
    static safefile::Reader reader = safefile::read;
    return reader;
}
} // namespace

void SessionModel::setDataDirOverride(const QString &dir) { dataDirOverride() = dir; }
void SessionModel::setHistoryLimitForTest(qint64 bytes) { historyLimit() = bytes > 0 ? bytes : safefile::limits::kHistoryDump; }
void SessionModel::setHistoryReaderForTest(const safefile::Reader &reader) { historyReader() = reader ? reader : safefile::Reader(safefile::read); }

QString SessionModel::historyDir() const {
    if (!dataDirOverride().isEmpty())
        return dataDirOverride() + QStringLiteral("/history");
    // AppDataLocation trägt den Profil-Suffix des App-Namens → per Profil getrennt.
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
           + QStringLiteral("/history");
}

// QTMUX-130: Die Kopfzeile der Dump-Datei (Breite, bei der der Verlauf entstand) liegt
// Gui-frei in core/HistoryDump.h — dort ist sie ohne QSettings und ohne echte Sessions
// testbar (test_restorehistory).

QString SessionModel::historyPath(int key) const { return historyDir() + QStringLiteral("/%1.ans").arg(key); }

void SessionModel::shutdownAll() {
    // Scrollback wird im Window-Modell (QTMUX-83, Stufe 3) von QML VOR shutdownAll über
    // saveHistoryFor(row, paneId) gesichert (nach paneId statt Zeilenindex) — daher hier
    // kein Speichern nach Zeilenindex (das überschriebe die paneId-Dumps).
    // Nur Prozesse beenden (keine Modelländerung) — wird beim App-Quit aufgerufen.
    // m_shuttingDown verhindert, dass die dabei ausgelösten Closed-Signale die
    // (zuvor von saveState gesicherte) Session-Liste per Auto-Remove leeren.
    m_shuttingDown = true;
    // Beim Beenden die Sperre in jedem Fall freigeben (QTMUX-89).
    m_preventSleep = false;
    updateSleepInhibit();
    // Quit-Modus: terminate() killt den Prozessbaum synchron + nicht-blockierend,
    // damit auch HUP-ignorierende Nachfahren VOR dem Prozess-Exit sterben (ein
    // asynchroner Reaper-Thread liefe sonst evtl. nicht mehr rechtzeitig).
    Pty::setQuitting(true);
    for (Session *s : m_sessions) s->shutdown();
}

// --- Persistenz -------------------------------------------------------------

void SessionModel::saveState() const {
    if (m_restoring || m_shuttingDown) return;   // weder beim Restore noch beim Quit überschreiben
    QSettings s;
    s.beginWriteArray(QStringLiteral("sessions"), m_configs.size());
    for (int i = 0; i < m_configs.size(); ++i) {
        const SessionConfig &cfg = m_configs.at(i);
        s.setArrayIndex(i);
        s.setValue(QStringLiteral("type"), cfg.type);
        s.setValue(QStringLiteral("serialPort"), cfg.serialPort);
        s.setValue(QStringLiteral("baud"), cfg.baud);
        s.setValue(QStringLiteral("host"), cfg.host);
        s.setValue(QStringLiteral("sshPort"), cfg.sshPort);
        s.setValue(QStringLiteral("user"), cfg.user);
        s.setValue(QStringLiteral("identity"), cfg.identity);
        // Aktuelles Arbeitsverzeichnis live abfragen (Shell), sonst gespeichertes verwenden.
        QString dir = cfg.workingDir;
        if (cfg.type == static_cast<int>(Session::Type::Shell) && i < m_sessions.size()) {
            const QString live = m_sessions.at(i)->currentWorkingDirectory();
            if (!live.isEmpty()) dir = live;
        }
        s.setValue(QStringLiteral("workingDir"), dir);
        s.setValue(QStringLiteral("program"), cfg.program);
        s.setValue(QStringLiteral("pluginId"), cfg.pluginId);
        s.setValue(QStringLiteral("pluginType"), cfg.pluginType);
        s.setValue(QStringLiteral("group"), cfg.group);
    }
    s.endArray();
    s.setValue(QStringLiteral("sessions/activeRow"), m_activeRow);
}

int SessionModel::restoreState() {
    QSettings s;
    const int n = s.beginReadArray(QStringLiteral("sessions"));
    m_restoring = true;
    for (int i = 0; i < n; ++i) {
        s.setArrayIndex(i);
        const int type = s.value(QStringLiteral("type")).toInt();
        const QString group = s.value(QStringLiteral("group")).toString();
        const int before = count();
        if (type == static_cast<int>(Session::Type::Serial)) {
            createSerialSession(s.value(QStringLiteral("serialPort")).toString(),
                                s.value(QStringLiteral("baud"), 115200).toInt());
        } else if (type == static_cast<int>(Session::Type::Ssh)) {
            createSshSession(s.value(QStringLiteral("host")).toString(),
                             s.value(QStringLiteral("sshPort"), 22).toInt(),
                             s.value(QStringLiteral("user")).toString(),
                             s.value(QStringLiteral("identity")).toString());
        } else if (type == static_cast<int>(Session::Type::App)) {
            // Plugin-Session: nur wiederherstellen, wenn das Plugin (noch) geladen
            // ist — createPluginSession gibt sonst -1 zurück und überspringt still.
            createPluginSession(s.value(QStringLiteral("pluginId")).toString(),
                                s.value(QStringLiteral("pluginType")).toString());
        } else {
            createShellSession(s.value(QStringLiteral("workingDir")).toString(),
                               s.value(QStringLiteral("program")).toString());
        }
        // Gruppenzuordnung (QTMUX-42) an die eben erzeugte Session hängen. Nicht
        // über setSessionGroup: das würde umsortieren — die gespeicherte
        // Reihenfolge ist bereits blockweise korrekt, und eine Plugin-Session
        // kann übersprungen worden sein (dann wurde nichts angelegt).
        if (!group.isEmpty() && count() > before) {
            m_sessions.last()->setGroup(group);
            m_configs.last().group = m_sessions.last()->group();
        }
        // Farbgetreuen Verlauf (QTMUX-81 Stufe 2) VOR der ersten Backend-Ausgabe
        // einspeisen — seit QTMUX-130 aber nicht mehr sofort, sondern erst bei der
        // ersten echten Terminalgröße (Begründung an Session::setPendingHistory). Datei
        // nach dem SPEICHER-Index i benannt (nicht der aktuellen Zeile — Plugin-Skips
        // möglich).
        if (count() > before) {
            // Gedeckelt lesen (s. SafeFileRead.h): Der Pfad ist zwar intern
            // gebildet, aber der Inhalt geht direkt in den Terminal-Puffer — ein
            // übergroßer Dump (oder eine untergeschobene Gerätedatei) fräße hier
            // Speicher, bevor überhaupt ein Fenster steht.
            const auto rd = safefile::read(historyDir() + QStringLiteral("/%1.ans").arg(i),
                                           safefile::limits::kHistoryDump);
            if (rd.ok) {
                QByteArray dump = rd.data;
                const int cols = historydump::takeHeader(dump);
                m_sessions.last()->setPendingHistory(dump, cols);
            }
        }
    }
    m_restoring = false;
    s.endArray();
    emit groupsChanged();

    m_activeRow = s.value(QStringLiteral("sessions/activeRow"), n > 0 ? 0 : -1).toInt();
    if (m_activeRow >= count()) m_activeRow = count() - 1;
    return m_activeRow;
}

// --- Per-Window-Persistenz (QTMUX-83, Stufe 3) ------------------------------

QVariantMap SessionModel::sessionConfig(int row) const {
    QVariantMap m;
    if (row < 0 || row >= m_configs.size()) return m;
    const SessionConfig &cfg = m_configs.at(row);
    m[QStringLiteral("type")]       = cfg.type;
    // Dauerhafte Kennung (QTMUX-166): steht an der Sitzung, nicht im Vormerk-Eintrag.
    if (row < m_sessions.size()) m[QStringLiteral("sessionUid")] = m_sessions.at(row)->uid();
    m[QStringLiteral("serialPort")] = cfg.serialPort;
    m[QStringLiteral("baud")]       = cfg.baud;
    m[QStringLiteral("host")]       = cfg.host;
    m[QStringLiteral("sshPort")]    = cfg.sshPort;
    m[QStringLiteral("user")]       = cfg.user;
    m[QStringLiteral("identity")]   = cfg.identity;
    // Arbeitsverzeichnis bei Shells live abfragen (wie saveState).
    QString dir = cfg.workingDir;
    if (cfg.type == static_cast<int>(Session::Type::Shell) && row < m_sessions.size()) {
        const QString live = m_sessions.at(row)->currentWorkingDirectory();
        if (!live.isEmpty()) dir = live;
    }
    m[QStringLiteral("workingDir")] = dir;
    m[QStringLiteral("program")]    = cfg.program;
    m[QStringLiteral("pluginId")]   = cfg.pluginId;
    m[QStringLiteral("pluginType")] = cfg.pluginType;
    // Agent (QTMUX-85): der LIVE erkannte Agent hat Vorrang; hat die Session keinen
    // (typisch, wenn die Wiederherstellung abgeschaltet ist), tritt der beim Restore
    // vorgemerkte Wert ein. Ohne diesen Rückfall löschte ein einziger Start mit
    // abgeschaltetem Schalter den gespeicherten Befehl unwiederbringlich.
    //
    // QTMUX-166: Weiß die Session in diesem Lauf selbst Bescheid (Agent erkannt,
    // wiederhergestellt oder BEENDET), gilt ihr Stand ganz — auch der leere. Vorher
    // blieb ein beendeter Agent über den vorgemerkten Wert stehen und wurde beim
    // nächsten Start wieder gestartet (gemessen 2026-12-19).
    QString agentId = cfg.agentId, agentCommand = cfg.agentCommand;
    QString ref = cfg.agentSessionRef;
    QString model = cfg.agentModel;
    if (row < m_sessions.size()) {
        const Session *s = m_sessions.at(row);
        if (s->agentStateKnown()) {
            agentId      = s->agentId();
            agentCommand = s->agentCommand();
            ref          = s->agentSessionRef();
            model        = s->agentModel();
        } else {
            // gemeldet, ohne dass ein Start gesehen wurde
            if (!s->agentSessionRef().isEmpty()) ref = s->agentSessionRef();
            if (!s->agentModel().isEmpty()) model = s->agentModel();
        }
    }
    m[QStringLiteral("agentModel")] = model;
    m[QStringLiteral("agentId")]      = agentId;
    m[QStringLiteral("agentCommand")] = agentCommand;
    m[QStringLiteral("agentSessionRef")] = ref;
    return m;
}

QString SessionModel::agentLaunchCommand(const QString &commandLine, int mode,
                                         const QString &sessionRef) const {
    // Die Vorlagen kennt nur die Registry — QML muss von Flags nichts wissen.
    return AgentRegistry::resumeCommand(commandLine, static_cast<ResumeMode>(mode), sessionRef);
}

bool SessionModel::isAgentCommand(const QString &commandLine) const {
    return AgentRegistry::detect(commandLine) != nullptr;
}

QString SessionModel::agentCleanCommand(const QString &commandLine) const {
    return AgentRegistry::cleanStartLine(commandLine.trimmed());
}

bool SessionModel::agentSupportsStartId(const QString &commandLine) const {
    return AgentRegistry::supportsStartId(commandLine);
}

QString SessionModel::agentStartCommandWithId(const QString &commandLine,
                                              const QString &sessionRef) const {
    return AgentRegistry::startCommandWithId(commandLine, sessionRef);
}

void SessionModel::setAgentModel(int row, const QString &model, AgentModelSource source) {
    if (row < 0 || row >= m_sessions.size()) return;
    m_sessions.at(row)->setAgentModel(model, source);
    if (row < m_configs.size()) m_configs[row].agentModel = model.trimmed();
}

void SessionModel::setRestoredAgentModel(int row, const QString &model) {
    setAgentModel(row, model, AgentModelSource::Restored);
}

void SessionModel::setStoredProgram(int row, const QString &program) {
    if (row < 0 || row >= m_configs.size()) return;
    m_configs[row].program = AgentRegistry::cleanStartLine(program.trimmed());
}

QString SessionModel::newAgentSessionRef() const {
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QVariantMap SessionModel::agentRestorePlan(const QString &storedLine, int mode,
                                           const QString &ref, bool transition,
                                           bool aloneInDir) const {
    const RestorePlan p = AgentRegistry::restorePlan(
        storedLine, static_cast<ResumeMode>(mode), ref, newAgentSessionRef(), transition,
        aloneInDir);
    return {{QStringLiteral("kind"), static_cast<int>(p.kind)},
            {QStringLiteral("command"), p.command},
            {QStringLiteral("ref"), p.ref},
            {QStringLiteral("fallback"), p.fallback},
            {QStringLiteral("fallbackRef"), p.fallbackRef},
            {QStringLiteral("resuming"), p.resuming()},
            {QStringLiteral("outcome"),
             static_cast<int>(restoreOutcome(p, storedLine, static_cast<ResumeMode>(mode), ref,
                                             transition, aloneInDir))}};
}

QString SessionModel::agentIdOfCommand(const QString &commandLine) const {
    const AgentInfo *a = AgentRegistry::detect(commandLine);
    return a ? a->id : QString();
}

void SessionModel::setRestoreOutcome(int row, int outcome, int predicted) {
    if (row < 0 || row >= m_sessions.size()) return;
    m_sessions.at(row)->setRestoreOutcome(outcome, predicted);
}

QString SessionModel::activityMark(const QString &title) const {
    return activitymark::leading(title);
}

QString SessionModel::displayName(const Session *s) const {
    if (!s) return {};
    return m_nameRule ? m_nameRule(s) : s->title();
}

QString SessionModel::titleWithName(const QString &name, const QString &sessionTitle) const {
    return activitymark::withName(name, sessionTitle);
}

int SessionModel::restorePrediction(int row, int mode, bool restoreAgents) const {
    if (row < 0 || row >= m_sessions.size()) return 0;
    // Dieselben Werte, die das Speichern festhielte (sessionConfig) — sonst sagte die
    // Vorhersage etwas anderes voraus, als der nächste Start dann vorfindet.
    const QVariantMap cfg = sessionConfig(row);
    QString line = cfg.value(QStringLiteral("agentCommand")).toString();
    const int type = cfg.value(QStringLiteral("type")).toInt();
    if (line.isEmpty() && type == 0) {
        const QString program = cfg.value(QStringLiteral("program")).toString();
        if (AgentRegistry::detect(program)) line = program;
    }
    if (line.trimmed().isEmpty()) return static_cast<int>(RestoreOutcome::NoAgent);
    if (!restoreAgents) return static_cast<int>(RestoreOutcome::FreshBySetting);
    return static_cast<int>(predictRestore(line, static_cast<ResumeMode>(mode),
                                           cfg.value(QStringLiteral("agentSessionRef")).toString()));
}

QVariantMap SessionModel::restoreReport(int mode, bool restoreAgents) const {
    RestoreTally tally;
    QVariantList items;
    int affected = 0, unread = 0;
    const QList<int> unreadIds = m_historyUnread.values();
    for (int row = 0; row < m_sessions.size(); ++row) {
        const Session *s = m_sessions.at(row);
        const RestoreOutcome o = restoreOutcomeFromInt(s->restoreOutcome());
        const bool hasPrediction = s->restorePredicted() >= 0;
        const RestoreOutcome predicted = restoreOutcomeFromInt(s->restorePredicted());
        tally.add(o, hasPrediction, predicted);
        const bool noHistory = unreadIds.contains(s->id());
        if (noHistory) ++unread;
        const bool agentNotExact = countsInReport(o) && !isExact(o);
        if (!agentNotExact && !noHistory) continue;
        const bool stillOpen = agentNotExact
            && !isExact(restoreOutcomeFromInt(restorePrediction(row, mode, restoreAgents)));
        if (stillOpen) ++affected;
        items.append(QVariantMap{{QStringLiteral("sessionId"), s->id()},
                                 {QStringLiteral("title"), s->title()},
                                 {QStringLiteral("outcome"), static_cast<int>(agentNotExact ? o : RestoreOutcome::NoAgent)},
                                 {QStringLiteral("historyUnread"), noHistory},
                                 {QStringLiteral("surprise"), isSurprise(o, hasPrediction, predicted)},
                                 {QStringLiteral("stillOpen"), stillOpen}});
    }
    return {{QStringLiteral("agents"), tally.agents},
            {QStringLiteral("exact"), tally.exact},
            {QStringLiteral("notExact"), tally.notExact},
            {QStringLiteral("surprises"), tally.surprises},
            {QStringLiteral("showsNotice"), tally.showsNotice()},
            {QStringLiteral("affected"), affected},
            {QStringLiteral("historyUnread"), unread},
            {QStringLiteral("items"), items}};
}

void SessionModel::setResumeFallback(int row, const QString &line, const QString &ref) {
    if (row < 0 || row >= m_sessions.size()) return;
    m_sessions.at(row)->setResumeFallback(line, ref);
}

QVariantMap SessionModel::migratedResumeMode(int storedMode, bool alreadyMigrated) const {
    bool transition = false;
    const int mode = AgentRegistry::migratedResumeMode(storedMode, alreadyMigrated, &transition);
    return {{QStringLiteral("mode"), mode}, {QStringLiteral("transition"), transition}};
}

void SessionModel::seedAgentConfig(int row, const QString &agentId,
                                   const QString &commandLine, const QString &sessionRef) {
    if (row < 0 || row >= m_configs.size()) return;
    m_configs[row].agentId         = agentId;
    m_configs[row].agentCommand    = commandLine.trimmed();
    m_configs[row].agentSessionRef = sessionRef.trimmed();
}

void SessionModel::markRestoredAgent(int row, const QString &agentId,
                                     const QString &commandLine, const QString &sessionRef,
                                     bool resuming) {
    if (row < 0 || row >= m_sessions.size()) return;
    if (commandLine.trimmed().isEmpty()) return;
    seedAgentConfig(row, agentId, commandLine, sessionRef);
    m_sessions.at(row)->setRestoredAgent(agentId, commandLine, resuming);
    // Die alte Referenz gilt weiter, bis der Agent eine neue meldet — sonst wäre sie
    // nach dem ersten Neustart weg und der nächste könnte nicht mehr fortsetzen.
    if (!sessionRef.trimmed().isEmpty())
        m_sessions.at(row)->setAgentSessionRef(sessionRef);
}

void SessionModel::setAgentSessionRef(int row, const QString &sessionRef) {
    if (row < 0 || row >= m_sessions.size()) return;
    m_sessions.at(row)->setAgentSessionRef(sessionRef);
    if (row < m_configs.size()) m_configs[row].agentSessionRef = sessionRef.trimmed();
}

void SessionModel::saveHistoryFor(int row, int key) const {
    if (row < 0 || row >= m_sessions.size() || m_historyUnread.contains(key) || m_historySkipped.contains(key)) return;
    QDir().mkpath(historyDir());
    Session *s = m_sessions.at(row);
    // ⚠️ QTMUX-130: Steht der wiederhergestellte Verlauf noch aus (Pane nie vermessen,
    // App sofort wieder beendet), ist der Bildschirm leer — Speichern hiesse hier, die
    // Datei auf der Platte durch nichts zu ersetzen bzw. sie zu LOESCHEN. Ausstehend
    // heisst: der Stand auf der Platte gilt unveraendert weiter.
    if (!s || s->hasPendingHistory()) return;
    const QByteArray head = historydump::header(s->cols());   // QTMUX-130: Breite festhalten
    const QByteArray whole = s->screen() ? s->screen()->serializeAnsi() : QByteArray();
    const QByteArray dump = historydump::newestOf(whole, historyLimit() - head.size());
    if (dump.size() < whole.size() && !historydump::hasText(dump)) return;   // Leeres ersetzt keinen Verlauf
    const QString path = historyPath(key);
    if (dump.isEmpty()) { QFile::remove(path); return; }
    // Ganz oder gar nicht (QTMUX-239): Schlägt ein Schritt fehl, bleibt die alte Datei. Einen nur teilweise geschriebenen
    // Block meldet Qt allein über den Rückgabewert, `commit` nähme ihn hin.
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return;
    if (f.write(head) == head.size() && f.write(dump) == dump.size()) f.commit();
}

QByteArray SessionModel::historyOf(int row, qint64 most) const {
    const Session *s = row >= 0 && row < m_sessions.size() ? m_sessions.at(row) : nullptr;
    if (!s || !s->screen()) return {};
    const bool waits = s->hasPendingHistory();
    const QByteArray dump = waits ? s->pendingHistory() : s->screen()->serializeAnsi();
    const QByteArray head = historydump::header(waits ? s->pendingHistoryCols() : s->cols());
    return dump.isEmpty() ? QByteArray() : head + historydump::newestOf(dump, most - head.size());
}

void SessionModel::giveHistory(int row, const QByteArray &history, const QDateTime &savedAt) const {
    if (row < 0 || row >= m_sessions.size()) return;
    QByteArray dump = history;
    const int cols = historydump::takeHeader(dump);
    if (!dump.isEmpty()) m_sessions.at(row)->setPendingHistory(dump, cols);
    m_sessions.at(row)->markRestored(dump.isEmpty() ? QDateTime() : savedAt);
}

void SessionModel::loadHistoryFor(int row, int key) {
    if (row < 0 || row >= m_sessions.size()) return;
    const QString path = historyPath(key);
    // Gedeckelt lesen — Begründung wie oben in der Wiederherstellung.
    const auto rd = safefile::readWaiting(path, historyLimit(), historyReader(), &m_historyWaitMs);
    if (!rd.ok) {
        // Da, aber nicht zu lesen: Den Stand auf der Platte ersetzt hier nichts Besseres.
        const QFileInfo there(path);
        if (there.exists() || there.isSymLink()) m_historyUnread.insert(key, m_sessions.at(row)->id());
        // Kein Dump (nie gespeichert, gelöscht, unlesbar): Die Shell ist trotzdem
        // frisch — der Ehrlichkeits-Marker gehört auch hierhin, nur ohne Zeit.
        m_sessions.at(row)->markRestored();
        return;
    }
    // QTMUX-130: nur übergeben, nicht einspielen — die Session hält den Verlauf zurück,
    // bis das Pane vermessen ist. Hier steht die Session noch auf 80×24, der Verlauf
    // würde also auf 80 Spalten umbrochen und bliebe es (kein Scrollback-Reflow).
    QByteArray dump = rd.data;
    const int cols = historydump::takeHeader(dump);
    m_sessions.at(row)->setPendingHistory(dump, cols);
    // Ehrlichkeits-Marker hinter den Schnappschuss (Begründung: Session::markRestored);
    // die mtime des Dumps ist der ehrlichste verfügbare Zeitstempel des Standes.
    m_sessions.at(row)->markRestored(QFileInfo(path).lastModified());
}

void SessionModel::skipHistoryFor(int row, int key) {
    if (row < 0 || row >= m_sessions.size()) return;
    const QFileInfo there(historyPath(key));
    if (there.exists() || there.isSymLink()) m_historySkipped.insert(key);
    m_sessions.at(row)->markRestored();
}

// --- Hyperlinks ankündigen ----------------------------------------------------
void SessionModel::setAnnounceHyperlinks(bool on) {
    if (on == m_announceHyperlinks) return;
    m_announceHyperlinks = on;           // wirkt auf Sitzungen, die danach entstehen
    emit announceHyperlinksChanged();
}

QStringList SessionModel::shellEnvironment(int sessionId, bool announceHyperlinks,
                                           const QString &uid) {
    QStringList env{QStringLiteral("QTMUX_SESSION_ID=%1").arg(sessionId)};
    // Die dauerhafte Kennung daneben (QTMUX-166): die Nummer oben gilt nur bis zum
    // nächsten Neustart von QTmux.
    if (!uid.isEmpty()) env << QStringLiteral("QTMUX_SESSION_UID=%1").arg(uid);
    if (announceHyperlinks) env << QStringLiteral("FORCE_HYPERLINK=1");
    return env;
}

// --- Ruhezustand verhindern (QTMUX-89) ---------------------------------------
void SessionModel::setPreventSleep(bool on) {
    if (on == m_preventSleep) return;
    m_preventSleep = on;
    emit preventSleepChanged();
    updateSleepInhibit();          // Ausschalten gibt eine bestehende Sperre sofort frei
}

bool SessionModel::sleepInhibited() const { return m_sleepInhibitor.isActive(); }

bool SessionModel::sleepInhibitSupported() const { return SleepInhibitor::isSupported(); }

void SessionModel::updateSleepInhibit() {
    // ⚠️ NUR Sessions, die ihren Zustand selbst gemeldet haben (OSC 133 oder MCP
    // set_activity). Der Startwert von Session::m_activity ist `Running`, damit der
    // Sidebar-Ring sofort grün ist — eine Shell ohne Integration bliebe also für immer
    // „beschäftigt" und hielte den Rechner dauerhaft wach. Ungemeldet heißt unbekannt,
    // und aus Unbekanntem leitet QTmux nichts ab (dieselbe Linie wie QTMUX-30/37).
    QList<int> activities;
    activities.reserve(m_sessions.size());
    for (Session *s : m_sessions)
        if (s->activityReported()) activities.append(s->activityInt());
    const bool want = shouldPreventSleep(m_preventSleep, activities);
    if (want == m_sleepInhibitor.isActive()) return;
    m_sleepInhibitor.setActive(want);
    emit sleepInhibitedChanged();
}

bool SessionModel::clearViewport(int row) const {
    if (row < 0 || row >= m_sessions.size()) return false;
    VtScreen *screen = m_sessions.at(row)->screen();
    return screen && screen->clearViewportKeepScrollback();
}

bool SessionModel::resetInputModes(int row) const {
    if (row < 0 || row >= m_sessions.size()) return false;
    VtScreen *screen = m_sessions.at(row)->screen();
    if (!screen) return false;
    screen->resetInputModes();
    return true;
}

void SessionModel::pruneHistoryExcept(const QList<int> &keys) const {
    QDir d(historyDir());
    if (!d.exists()) return;
    const QStringList files = d.entryList(QStringList() << QStringLiteral("*.ans"), QDir::Files);
    for (const QString &f : files) {
        bool ok = false;
        const int n = f.left(f.size() - 4).toInt(&ok);   // "<n>.ans" -> n
        if (ok && !keys.contains(n) && !m_historyUnread.contains(n)) QFile::remove(d.filePath(f));
    }
    // Endete QTmux mitten im Schreiben, kann die Zwischendatei von `QSaveFile` liegen bleiben: „<n>.ans.XXXXXX“. Unter Linux
    // hat sie meist bis zum Abschluss keinen Namen und verschwindet dann von selbst.
    static const QRegularExpression rest(QStringLiteral("\\A[0-9]+\\.ans\\.[A-Za-z]{6}\\z"));
    for (const QString &f : d.entryList({QStringLiteral("*.ans.*")}, QDir::Files))
        if (rest.match(f).hasMatch()) QFile::remove(d.filePath(f));
}

QVariantMap SessionModel::membershipFor(int sessionId) const
{
    const HierarchyStore *st = HierarchyStore::instance();
    const Session *s = sessionById(sessionId);
    if (!st || !s) return {};
    return membershipinfo::entry(st->hierarchy(), s->uid());
}

} // namespace qtmux
