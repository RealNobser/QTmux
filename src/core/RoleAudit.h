#pragma once

#include "McpToolRoles.h"
#include "RoleAccess.h"

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

/// Rechte-Regel im Protokollmodus (QTMUX-167, Stufe 2): Jeder MCP-Aufruf wird VOR der
/// Ausführung über die Zuordnungstabelle (`McpToolRoles.h`) und `roleaccess::decide`
/// beurteilt; eine Ablehnung wird nur festgehalten („wäre abgelehnt worden“). Gui-frei: Was
/// QTmux zur Laufzeit an Sitzungen, Windows und Panes hat, liefert die Anbindung über `World`.
///
/// 🔑 Der Protokollmodus lehnt nichts ab und kürzt nichts. Eine Wirkung hat er seit QTMUX-213: Was
/// ein Coordinator anlegt, wird auch hier Worker in seinem Projekt (`McpServer::adoptCreatedSession`).
/// `evaluate` liest nur; die Anbindung ruft es in einem eigenen Schritt vor dem Werkzeug und schaut
/// das Urteil nie an, um zu entscheiden, ob das Werkzeug läuft. Wächter: `tests/tst_mcproleaudit.cpp` (`sameAnswersWithAndWithoutDenials`).
///
/// 🔑 Nie Inhalte: Ein Eintrag nennt Werkzeug, Prüfung, Handlungsart, Zielart, Kennungen
/// (Sitzung als dauerhafte Kennung, Window und Pane als Nummer) und das Urteil. Kein
/// gesendeter Text, kein Bildschirm, kein Nachrichtentext, kein Titel, kein Gruppenname.
namespace qtmux::roleaudit {

using hierarchy::Hierarchy;

// --- Schalter ---------------------------------------------------------------

/// Modus der Rechte-Regel. `Enforce` lehnt seit Stufe 4, Teil 5 wirklich ab
/// (`roleenforce::judge`); protokolliert wird in `Log` und `Enforce` gleich.
enum class Mode { Off, Log, Enforce };

/// Einstellung, in der der Modus steht (Werte `off`, `log`, `enforce`).
inline constexpr const char *kSettingKey = "roles/checkMode";

QString modeKey(Mode m);
/// Unbekannt oder leer → `Log`. Leer heißt „nie gewählt“; der erste Aufbau speichert dann `Enforce`
/// (`HierarchyStore::commitSetup`).
Mode modeFromKey(const QString &key);

// --- Laufzeitzustand, den die Anbindung liefert ------------------------------

/// Sicht auf den Laufzeitzustand. Sitzungen heißen hier nach ihrer Laufzeitnummer (wie in
/// MCP), `uidOf` übersetzt in die dauerhafte Kennung des Bestands.
class World {
public:
    virtual ~World() = default;
    /// Dauerhafte Kennung der Sitzung; leer = die Sitzung gibt es nicht.
    virtual QString uidOf(int sessionId) const = 0;
    /// Alle Sitzungen in Reihenfolge der Seitenleiste.
    virtual QList<int> allSessions() const = 0;
    /// Windows in Reihenfolge der Seitenleiste (Kennungen).
    virtual QList<int> windowOrder() const = 0;
    /// Sitzungen des Windows; `std::nullopt` = das Window gibt es nicht.
    virtual std::optional<QList<int>> sessionsOfWindow(int windowId) const = 0;
    /// Gruppe des Windows (leer = keine).
    virtual QString groupOfWindow(int windowId) const = 0;
    /// Window, in dem die Sitzung liegt; -1 = keines.
    virtual int windowOfSession(int sessionId) const = 0;
    /// Window, in dem das Pane liegt; -1 = keines.
    virtual int windowOfPane(int paneId) const = 0;
    /// Sitzung des Panes; -1 = keine.
    virtual int sessionOfPane(int paneId) const = 0;
    /// Das Window bzw. Pane, das der Mensch vor sich hat; -1 = keines.
    virtual int activeWindow() const = 0;
    virtual int activePane() const = 0;
    /// Einträge einer Auflistung (`AllSessions`): je Eintrag die darin genannten Sitzungen.
    virtual QList<QList<int>> listingEntries(const QString &tool) const = 0;
    /// Absender der Einträge in der Warteschlange der Sitzung (Laufzeitnummer; 0 = der
    /// Mensch oder unbekannt).
    virtual QList<int> queueSenders(int sessionId) const = 0;
};

// --- Urteil über einen Aufruf -------------------------------------------------

/// Eine abgelehnte Prüfung.
struct Denial {
    int check = 0;                         ///< Index der Prüfung in der Zeile der Tabelle
    roleaccess::Action action = roleaccess::Action::View;
    mcptoolroles::TargetKind targetKind = mcptoolroles::TargetKind::None;
    QString targetUid;                     ///< die abgelehnte Sitzung, sofern es eine gibt
    int withheld = 0;                      ///< Auflistung: wie viele Sitzungen der Eintrag verbürge
    /// Bei `session-limit-reached`: wie viele der gezählten Sitzungen gerade nicht laufen (N7);
    /// sonst -1.
    int notRunning = -1;
    roleaccess::Decision decision;
};

/// Eine Prüfung, die sich nicht beurteilen ließ (Ziel nicht auflösbar, Ausnahme). Der Aufruf
/// läuft trotzdem unverändert.
struct EvalError {
    int check = -1;                        ///< -1 = betrifft den ganzen Aufruf
    QString key;                           ///< `target-unresolved`, `exception`, …
    QString detail;                        ///< nur Kennungen und Argumentnamen, nie Inhalte
};

struct Evaluation {
    QList<Denial> denials;
    QList<EvalError> errors;
    /// Optionale Prüfungen, deren Argument genannt war, aber zu nichts aufgelöst wurde (etwa ein
    /// Gruppenname, den es nicht gibt). Nur für `roleenforce::judge`: Ist der Aufruf ohnehin
    /// abgelehnt, darf die Antwort nicht verraten, ob es das genannte Ziel gibt.
    QList<int> namedButEmpty;
};

/// Der Aufrufer im Sinn der Rechte-Regel aus dem Ergebnis von `mcpaccess::resolveCaller`
/// (die Laufzeitnummer, `conflict`): Bei einem Widerspruch gilt die ERKANNTE Sitzung, nicht
/// das Argument. 0 oder kleiner = nicht erkannt.
roleaccess::Caller callerFor(const World &w, int resolvedId, bool conflict, int detectedId);

/// Beurteilt einen Aufruf. Liest nur. Unbekannte Werkzeuge ergeben kein Urteil (der Server
/// meldet sie ohnehin als Fehler).
Evaluation evaluate(const Hierarchy &h, const roleaccess::Caller &caller, const QString &tool,
                    const QJsonObject &args, const World &w);

// --- Protokoll ------------------------------------------------------------------

/// Ein Protokolleintrag. Gleiche Einträge in kurzer Folge werden zusammengefasst (`count`).
struct Entry {
    enum class Kind { Denied, Error };
    Kind kind = Kind::Denied;
    QString tool;
    int check = -1;
    QString action;        ///< `roleaccess::actionKey`, leer bei Fehlern des ganzen Aufrufs
    QString targetKind;    ///< `mcptoolroles::targetKindKey`
    QString callerUid;
    QString callerRole;    ///< `hierarchy::roleKey`
    bool callerClaimed = false;   ///< Identität nur behauptet (Argument), nicht erkannt (N5)
    QString targetUid;
    int withheld = 0;
    int notRunning = -1;   ///< bei `session-limit-reached`: nicht laufende unter den gezählten
    QString error;         ///< bei `Error`: Schlüssel
    QString detail;        ///< bei `Error`: Kennungen, nie Inhalte
    QJsonObject decision;  ///< bei `Denied`: `Decision::toJson()`
    bool enforced = false; ///< der Modus war `enforce`: wirklich abgelehnt, nicht „wäre“
    qint64 firstMs = 0;
    qint64 lastMs = 0;
    int count = 1;

    /// Alles, was einen Eintrag ausmacht, ohne Zeit und Zähler (Schlüssel der Zusammenfassung).
    QString identity() const;
    /// Grundschlüssel für den Zähler: der Grund der Ablehnung bzw. `error:<schlüssel>`.
    QString counterKey() const;
    /// Eine Zeile der Protokolldatei (Zeilen-JSON).
    QJsonObject toJson() const;
};

/// Protokoll: ein Ring im Speicher und eine Datei mit fester Obergrenze. Einträge werden erst
/// geschrieben, wenn ihr Zeitfenster der Zusammenfassung vorbei ist (oder bei `flush(…, true)`).
/// Erreicht die Datei die Grenze, wird sie zu `<datei>.1` (eine ältere Generation wird
/// ersetzt) und eine neue beginnt. Alles ist ohne Datei nutzbar (leerer Pfad).
struct AuditLimits {
    int ringSize = 512;                      ///< Einträge im Speicher
    qint64 maxFileBytes = 1024 * 1024;       ///< je Generation
    qint64 mergeWindowMs = 10 * 1000;        ///< gleiche Einträge darin zusammenfassen
};

/// Name eines Werkzeugs, wie er in Einträge, Schlüssel und Zähler geht (N3): ein bekanntes
/// Werkzeug unter seinem Namen, alles andere unter `kUnknownTool`. Der Name kommt vom Aufrufer
/// und ist beliebig lang; ungeprüft als Schlüssel gehalten, wüchse der Speicher mit jedem neuen
/// Namen. So ist er durch die Zahl der Werkzeuge begrenzt.
inline constexpr const char kUnknownTool[] = "(unknown)";
QString toolKey(const QString &tool);

/// Was in einem Zeitraum abgelehnt wurde oder abgelehnt worden wäre, je Rolle und Werkzeug. Nennt
/// keine Sitzung.
struct RefusalSummary {
    struct Row {
        QString role;          ///< `hierarchy::roleKey`
        QString tool;
        qint64 wouldRefuse = 0;   ///< Aufrufe im Protokollmodus
        qint64 refused = 0;       ///< Aufrufe unter `enforce`
        qint64 lastMs = 0;
        bool operator==(const Row &) const = default;
    };
    QList<Row> rows;           ///< die häufigsten zuerst
    qint64 oldestMs = 0;       ///< ältester Eintrag im Protokoll überhaupt, 0 = es ist leer
    QString error;             ///< eine Datei ließ sich nicht lesen; die Zahlen sind dann unvollständig
};

class AuditLog {
public:
    using Limits = AuditLimits;

    explicit AuditLog(const QString &filePath = {}, Limits limits = {});
    ~AuditLog();

    AuditLog(const AuditLog &) = delete;
    AuditLog &operator=(const AuditLog &) = delete;

    /// Nimmt einen Eintrag auf und schreibt, was sein Fenster hinter sich hat.
    void record(Entry e, qint64 nowMs);
    /// Schreibt die Einträge, deren Fenster vorbei ist; `all` = alle offenen.
    void flush(qint64 nowMs, bool all = false);
    /// Gibt es Einträge, die noch nicht in der Datei stehen?
    bool hasPending() const { return !m_open.isEmpty(); }

    /// Der Ring, ältester zuerst.
    QList<Entry> recent() const { return m_ring; }
    /// Zähler je Grundschlüssel und Rolle: {"<grundschlüssel>": {"<rolle>": n}}.
    QJsonObject counters() const;
    /// Wie viele Aufrufe vollständig beurteilt wurden (nicht der schnelle Weg ohne Rolle).
    quint64 evaluatedCalls() const { return m_evaluated; }
    void noteEvaluated() { ++m_evaluated; }
    /// Aufrufe nicht erkannter Aufrufer (aus dem Netz, Prozess außerhalb jeder Sitzung) je
    /// Werkzeug, sobald der Bestand nicht leer ist. Nur ein Zähler, kein Eintrag je Aufruf:
    /// Grundlage für die Entscheidung F1 vor dem Durchsetzen.
    void noteUnrecognized(const QString &tool) { ++m_unrecognized[toolKey(tool)]; }
    /// {"<werkzeug>": n}
    QJsonObject unrecognizedCalls() const;

    /// Zusammenfassung ab `sinceMs` aus beiden Generationen der Datei und dem, was noch nicht
    /// geschrieben ist. Gezählt werden Aufrufe, nicht Prüfungen: Nennt einer mehrere verbotene
    /// Ziele, zählt er einmal. Gekürzte Auflistungen zählen nicht, sie werden nicht abgelehnt. Wie
    /// weit das Protokoll zurückreicht, begrenzt allein seine Größe (`AuditLimits::maxFileBytes`).
    RefusalSummary refusals(qint64 sinceMs) const;

    QString filePath() const { return m_path; }
    /// Letzter Schreibfehler (leer = keiner).
    QString lastError() const { return m_lastError; }
    const Limits &limits() const { return m_limits; }

private:
    void write(const Entry &e);

    QString m_path;
    Limits m_limits;
    QList<Entry> m_ring;
    QHash<QString, int> m_open;              // identity → Index in m_ring (noch nicht geschrieben)
    QHash<QString, QHash<QString, qint64>> m_counters;
    quint64 m_evaluated = 0;
    QHash<QString, qint64> m_unrecognized;
    QString m_lastError;
};

/// Baut aus einem Urteil die Protokolleinträge (ohne Zeit).
QList<Entry> entriesFor(const Hierarchy &h, const roleaccess::Caller &caller, const QString &tool,
                        const Evaluation &ev);

}  // namespace qtmux::roleaudit
