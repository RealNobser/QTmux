#pragma once

#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include "SessionModel.h"   // vollständiger Typ für Q_PROPERTY(SessionModel*)

namespace qtmux {

class HierarchyStore;
class TaskBookStore;
namespace taskbook { struct Task; }

/// „Wartet auf Sie“ und Kacheldaten des Auftragsbuchs (QTMUX-169, Stufe 4, Teil 4), ohne
/// Oberfläche. Der Mensch handelt hier als `roleaccess::Caller::human()`; die Regeln prüft das
/// Buch, die Benachrichtigungen stellt der MCP-Server über das Signal der Ablage zu.
///
/// Einträge von „Wartet auf Sie“ (`waiting()`), je {key, kind, taskId, node, projectId,
/// projectName, familyName, title, gate, gateName, reason, bySession, byTitle, commit}.
/// `sid` = Sitzung, an deren Kachel der Eintrag steht (Ausnahme: wer bittet, sonst der Empfänger;
/// -1 = keine läuft). `projectName` ist am Auftrag einer Familie leer, dann steht `familyName`:
/// - `exception`: eine Sitzung bittet um eine Ausnahme von einem Tor → `grant` / `decline`.
/// - `release`: ein freigegebener Auftrag, dessen Auslieferung jetzt nur der Mensch freigeben
///   kann → `grant` (freigeben) / `decline` (zur Nachbesserung zurück). `why`: `human-only`
///   (Regel des Projekts, oder über dem Auftraggeber steht nur der Mensch), `vacant` (Projekt
///   einer Familie ohne Meta-Coordinator) oder `not-running` (eingetragen, aber keine dieser
///   Sitzungen läuft; Stufe 5).
/// - `vacancy`: ein Projekt mit Beteiligten, aber ohne Coordinator, oder eine Familie mit
///   Sitzungen an ihr, aber ohne Meta-Coordinator (dann `familyId`, `familyName`). Weder
///   erteilen noch ablehnen; nur „Später“. Besetzt wird über die Rollen.
/// - `book` (D5, Schlüssel `book`, immer zuerst): Das Auftragsbuch nimmt keine Änderungen an;
///   `reason` ist der Grund in einem Satz, `retry` sagt, ob `grant` das Speichern erneut versucht
///   (nur nach einem gescheiterten Schreiben; ein unlesbares Buch löst nur der Mensch an der
///   Datei). `decline` gibt es nicht.
/// - `orphan` (L1): ein offener Auftrag, dessen Projekt es im Aufbau nicht gibt und den QTmux nicht
///   selbst zurückziehen konnte (`TaskBookStore::tasksWithoutProject`); `number` dazu. Weder erteilen
///   noch ablehnen; beendet wird er über `closeDetails`/`withdraw`. Er steht an keinem Kopf.
/// „Später“ (`later`) blendet einen Eintrag bis zum nächsten Start von QTmux aus.
/// `key` ist für die Oberfläche undurchsichtig: Seine Teile sind maskiert (D6), ein `|` in einer
/// Kennung, einem Tor oder einem Profil zerlegt ihn nicht.
class TaskBoard : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(qtmux::SessionModel *sessions READ sessions WRITE setSessions NOTIFY sessionsChanged)
    Q_PROPERTY(int waitingCount READ waitingCount NOTIFY waitingChanged)
    Q_PROPERTY(int laterCount READ laterCount NOTIFY waitingChanged)
    /// Was sich beim Start nicht laden ließ: `structure` (Grund wie `HierarchyStore::problemKey`, leer = geladen), `path`
    /// (Datei dazu), `renewable` (ein neuer Aufbau darf sie ersetzen), `readOnly` (Agenten dürfen darum nur lesen) und `tasks` (Auftragsbuch war gesperrt).
    Q_PROPERTY(QVariantMap notLoaded READ notLoaded NOTIFY waitingChanged)
public:
    explicit TaskBoard(QObject *parent = nullptr);

    SessionModel *sessions() const { return m_sessions; }
    void setSessions(SessionModel *m);

    QVariantMap notLoaded() const;
    int waitingCount() const { return int(waitingItems().size()); }
    Q_INVOKABLE QVariantList waiting() const;
    /// Dieselben Einträge samt den mit „Später“ ausgeblendeten: „Später“ räumt nur das Seitenfeld
    /// auf, entschieden ist nichts. Köpfe und Kacheln der Seitenleiste zählen hiermit; das Feld
    /// nennt die Zahl der ausgeblendeten (`laterCount`), damit beide Zahlen aufgehen.
    QVariantList waitingAll() const;
    int laterCount() const { return int(waitingItems(true).size() - waitingItems().size()); }
    /// Steigt vor jedem `waitingChanged`; wer die Liste merkt, vergleicht damit.
    int revision() const { return m_revision; }
    /// Erteilen bzw. freigeben. Leerer Rückgabewert = gelungen, sonst der Grund in der Sprache
    /// der App.
    Q_INVOKABLE QString grant(const QString &key, const QString &note = {});
    /// Ablehnen bzw. zur Nachbesserung zurückgeben.
    Q_INVOKABLE QString decline(const QString &key, const QString &note = {});
    Q_INVOKABLE void later(const QString &key);

    /// Was der Mensch vor einer Entscheidung sieht (Dialog „Ausnahme“ bzw. „Auslieferung“), nur für
    /// `exception` und `release` und nur, solange genau dieser Eintrag wartet: der Eintrag aus
    /// `waiting()` (auch ein mit „Später“ ausgeblendeter), dazu `ok`, `number` (mit `node` für `checks`), `recipient` und `recipientId`
    /// (Titel und Nummer, -1 = läuft nicht), `branch`, `requestedMs`, `submittedMs`, `judgedMs`
    /// (jüngstes Urteil über diese Vorlage, 0 = keines), `shipment` (was ausgeliefert wird, als Text;
    /// ohne Angabe „nicht angegeben“), `humanRule` (das Projekt sagt „nur der
    /// Mensch“) und `gates`: je Prüfschritt {gate, number, name, state, waitsFor, by: [{title, id}],
    /// finding}. `by` ist, wer geurteilt hat, bei einem offenen Schritt, wer urteilen darf; `waitsFor` die
    /// Nummer des Schritts, auf den er wartet (0 = keiner). Sonst `{ok: false}`.
    Q_INVOKABLE QVariantMap details(const QString &key) const;

    /// Die Prüfschritte eines Auftrags (QTMUX-187), `node` und `number` wie in `openTasks`: {ok, steps:
    /// [{number, gate, name, kind, state: "open" | "passed" | "flagged" | "waived", waitsFor, by: [uid],
    /// atMs, instructions, asJudged, instructionsChanged, noChecker, finding}]}. `by`: wer geurteilt hat, bei einem offenen
    /// Schritt, wer urteilen darf. `atMs`: Zeit des Urteils bzw. der Ausnahme, 0 = keine. `asJudged`: Die
    /// Prüfanweisung ist die, die beim Urteil galt, sonst die heutige; `instructionsChanged`: Sie weicht von der heutigen ab.
    Q_INVOKABLE QVariantMap checks(const QString &node, int number) const;

    /// Kachel der Sitzung `sessionId`: {hasTask, taskId, state, gates: [{gate, name, state, waitsFor}],
    /// gateCount, passed, flagged, waived, open, showCount, more}. Nur Aufträge, die sie nach den
    /// Regeln des Kerns heute führt (`orphansOf`: Empfänger, Knoten und Projekt passen noch). `state` ist der Schlüssel
    /// (assigned … release-approved); `showCount` ist wahr ab fünf Toren (dann zeigt die
    /// Oberfläche „bestanden/gesamt“ statt einzelner Marken). `more` = weitere offene Aufträge.
    /// `releaseBy` = wer die Auslieferung freigibt. `waitsForYou` / `waitsForOthers`: Die
    /// Auslieferung wartet jetzt auf den Menschen bzw. auf eine laufende Sitzung; dieselbe Regel
    /// wie der Eintrag „Auslieferung freigeben“, aber auch, wenn „Später“ ihn ausblendet. Steht
    /// an der Kachel, weil „A-1“ allein nicht eindeutig ist (jedes Projekt zählt für sich).
    Q_INVOKABLE QVariantMap tileFor(int sessionId) const;

    /// Offene Aufträge eines Knotens (`nodeKind` „project“ oder „family“), nach Nummer: je
    /// Auftrag, was `tileFor` über ihn sagt, dazu `node`, `number` und `sid` (Sitzung, die ihn
    /// heute führt; -1 = niemand: geschlossen, umgehängt, andere Rolle). Anders als die Kacheln
    /// nennt die Liste jeden Auftrag, auch den zweiten einer Sitzung und den verwaisten.
    Q_INVOKABLE QVariantList openTasks(const QString &nodeKind, const QString &nodeId) const;

    /// Einen offenen Auftrag beenden (QTMUX-168): was der Mensch vorher sieht. {ok, key, taskId,
    /// title, place, recipient, recipientId (-1 = niemand führt ihn), state, passed, gateCount,
    /// commit, shipment, shipmentStated, canReport}. `key` steht für genau diesen Stand (Zustand,
    /// Commit, Vorlage, was ausgeliefert wird);
    /// `canReport`: Die Auslieferung ist freigegeben. Sonst `{ok: false}`.
    Q_INVOKABLE QVariantMap closeDetails(const QString &node, int number) const;
    /// Zurückziehen bzw. als ausgeliefert melden. Leer = gelungen, sonst der Grund; ein
    /// veralteter Schlüssel ändert nichts.
    Q_INVOKABLE QString withdraw(const QString &key, const QString &note = {});
    Q_INVOKABLE QString reportReleased(const QString &key);

    /// Hinweise nach dem Lesen beschädigter Dateien (QTMUX-187): [{key: "structure" | "tasks", text}]. Nichts ist
    /// gesperrt; der Mensch nimmt sie zur Kenntnis (`dismissCleaned`). Geändert mit `waitingChanged`.
    Q_INVOKABLE QVariantList cleanedNotices() const;
    Q_INVOKABLE void dismissCleaned(const QString &key);

    /// Test-Nähte.
    void setStoresForTest(HierarchyStore *h, TaskBookStore *t);
    /// Fragen an das Auftragsbuch seit dem Start (`waiting`, `tileFor`).
    int queryCount() const { return m_queries; }

signals:
    void sessionsChanged();
    /// Aufbau, Auftragsbuch, Sitzungen oder „Später“ haben sich geändert. Kommt immer, wenn
    /// `tilesChanged` kommt; wer Liste UND Kacheln zeigt, hört nur auf dieses Signal.
    void waitingChanged();
    /// Ein Auftrag hat sich geändert; Kacheln neu lesen.
    void tilesChanged();

private:
    HierarchyStore *hierarchy() const;
    TaskBookStore *book() const;
    void watch();
    void announce();
    const Session *sessionOf(const QString &uid) const;
    /// `withLater`: auch die mit „Später“ ausgeblendeten.
    QVariantList waitingItems(bool withLater = false) const;
    /// Der Auftrag hinter einem Schlüssel (`exception|…`, `release|…`), nullptr = keiner.
    const taskbook::Task *taskOf(const QString &key) const;
    QString act(const QString &key, bool grant, const QString &note);
    /// Kennung, Titel, Stand, Tore und auf wen die Auslieferung wartet; für Kachel und Liste.
    QVariantMap taskInfo(const taskbook::Task &t) const;
    QString finish(const QString &key, bool withdraw, const QString &note);

    QPointer<SessionModel> m_sessions;
    HierarchyStore *m_hForTest = nullptr;
    TaskBookStore *m_tForTest = nullptr;
    QPointer<HierarchyStore> m_watchedH;
    QPointer<TaskBookStore> m_watchedT;
    QSet<QString> m_later;
    int m_revision = 0;
    mutable int m_queries = 0;
};

}  // namespace qtmux
