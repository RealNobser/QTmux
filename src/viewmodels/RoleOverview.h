#pragma once

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <functional>
#include <qqmlintegration.h>

#include "Hierarchy.h"
#include "SessionModel.h"   // vollständiger Typ für Q_PROPERTY(SessionModel*)

namespace qtmux {

class HierarchyStore;
class Session;
class TaskBookStore;

/// Aufbau von Familien, Projekten und Rollen für die Oberfläche (QTMUX-168, Stufe 3): liest
/// ihn für die Übersicht und den Dialog „Rolle und Zugehörigkeit“ und führt die Handgriffe des
/// Menschen aus.
///
/// 🔑 Der EINE Weg, auf dem der Mensch den Aufbau ändert (F10). Kein MCP-Werkzeug ruft ihn.
/// Jede Änderung geht über `HierarchyStore`, wirkt sofort und löst damit den Rollenbrief auf dem
/// vorhandenen Weg aus (der Server hört auf `HierarchyStore::changed`).
///
/// 🔑 Schutz: Ein Handgriff wird an einer Kopie des Aufbaus durchgespielt. Meldet
/// `Hierarchy::check()` danach einen Befund, den es vorher nicht gab, wird er nicht ausgeführt,
/// sondern nennt den Grund. Dieselbe Probe liefert die Gründe für gesperrte Rollen im Dialog und
/// für verbotene Ziele beim Ziehen; es gibt keine zweite, abgeschriebene Regel. Befunde, die es
/// schon gibt (etwa zwei Coordinators), sperren nichts: Der Mensch soll sie beheben können.
///
/// Sitzungen werden über die dauerhafte Kennung (`Session::uid`) angesprochen; die laufende
/// Nummer (`Session::id`) ist nur Anzeige. Eine Zugehörigkeit ohne laufende Sitzung erscheint
/// mit `running: false` (F18).
class RoleOverview : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(qtmux::SessionModel *sessions READ sessions WRITE setSessions NOTIFY sessionsChanged)
    /// Zählt Änderungen an Aufbau, Sitzungen (Menge, Titel) oder Zustellstand; QML bindet daran
    /// neu. Nachbesserung P6: Mehrere Änderungen in einem Lauf der Ereignisschleife ergeben
    /// EINEN Schritt (gebündelt über einen 0-ms-Timer), und nur, was die Übersicht zeigt, zählt:
    /// Zustand, Fortschritt, Tippen usw. einer Sitzung zählen nicht, ihr Titel nur, wenn er sich
    /// wirklich ändert.
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    /// Solange `active` falsch ist (Übersicht und Dialog geschlossen), zählt `revision` nicht;
    /// eine aufgelaufene Änderung kommt beim Einschalten als ein Schritt. Vorgabe: wahr.
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    /// Gibt es mindestens ein Projekt oder eine Familie?
    Q_PROPERTY(bool hasStructure READ hasStructure NOTIFY changed)

public:
    explicit RoleOverview(QObject *parent = nullptr);

    SessionModel *sessions() const { return m_sessions; }
    void setSessions(SessionModel *m);
    int revision() const { return m_revision; }
    /// Für Tests: wie oft ein Verzeichnis auf der Platte aufgelöst wurde (P6).
    int diskLookups() const { return m_diskLookups; }
    bool active() const { return m_active; }
    void setActive(bool on);
    bool hasStructure() const;

    // --- Lesen ------------------------------------------------------------------------
    /// Der ganze Aufbau. Schlüssel:
    /// - `families`: [{id, name, sessions: [S], projects: [P], sessionCount, projectCount}]
    /// - `projects`: [P] (Projekte ohne Familie, Entscheid 12)
    /// - `unassigned`: [S] (laufende Sitzungen ohne Zugehörigkeit)
    /// - `orphans`: [S] (Zugehörigkeit zu einem Knoten, den es nicht gibt)
    /// P = {id, name, shortName, familyId, familyName, dirs: [{path, worktree}], sessionCount,
    ///      maxSessions, roleCounts: {<rolle>: n}, coordinators: [S], doers: [S],
    ///      checkers: [S], others: [S], gates: [{key, label, role, sessions: [nr]}],
    ///      release: Text, noOwnChecker: Text, findings: [{kind, text}]}
    /// S = {uid, id (-1 = läuft nicht), title, label, role, roleName, running, briefState,
    ///      reviewProfile, nodeKind, nodeId}
    Q_INVOKABLE QVariantMap structure() const;
    /// Angaben einer Sitzung wie S oben; leer, wenn es sie weder laufend noch im Aufbau gibt.
    Q_INVOKABLE QVariantMap session(const QString &uid) const;
    /// Kennung der laufenden Sitzung mit dieser Nummer (leer = keine).
    Q_INVOKABLE QString uidForId(int sessionId) const;
    /// Wahl „Gehört zu“: [{kind: none|project|family, id, label}]; zuerst „kein Projekt“.
    Q_INVOKABLE QVariantList nodeChoices() const;
    /// Prüfprofile des Projekts (an einer Familie: die aller Projekte darin).
    Q_INVOKABLE QStringList reviewProfiles(const QString &nodeKind, const QString &nodeId) const;
    /// Laufende Sitzungen, die im Projekt eine Rolle bekommen könnten (QTMUX-187): [{uid, inProject}],
    /// zuerst die in einem Verzeichnis des Projekts, dann die übrigen ohne Zugehörigkeit. Nie eine, die
    /// zu einem anderen Projekt oder einer Familie gehört.
    Q_INVOKABLE QVariantList sessionsWithoutRole(const QString &projectId) const;

    // --- Vorab-Auskunft ---------------------------------------------------------------
    /// Je Rolle (fünf Rollen, dann „none“) {role, name, allowed, reason}: Ist diese Rolle für die
    /// Sitzung an diesem Knoten möglich, und wenn nicht, warum.
    Q_INVOKABLE QVariantList roleOptions(const QString &uid, const QString &nodeKind,
                                         const QString &nodeId) const;
    /// Was die Sitzung mit dieser Rolle an diesem Knoten darf: zuerst der Satz des Entwurfs,
    /// dann je Recht eine Zeile, abgeleitet aus der Rechte-Regel (`roleaccess::whoAmI` an einer
    /// Kopie des Aufbaus), nicht frei getextet.
    Q_INVOKABLE QStringList capabilities(const QString &uid, const QString &nodeKind,
                                         const QString &nodeId, const QString &role) const;
    /// Dasselbe zum Vergleichen: die vorgesetzten Stellen mit ihrer Kennung statt mit dem Namen. Den
    /// Titel einer Sitzung setzt ihr Programm laufend; ein neuer ändert nicht, was eine Rolle darf.
    Q_INVOKABLE QStringList capabilityState(const QString &uid, const QString &nodeKind,
                                            const QString &nodeId, const QString &role) const;
    /// Ziehen: {allowed, text}. `role` leer = Rolle beibehalten (Sitzung auf einen Knoten),
    /// `nodeKind` leer = Knoten beibehalten (Rollenzeichen auf eine Sitzung).
    Q_INVOKABLE QVariantMap dropCheck(const QString &uid, const QString &nodeKind,
                                      const QString &nodeId, const QString &role) const;

    /// Was diese Zuordnung für offene Aufträge bedeutet (R11), je Folge ein Satz; leer = nichts.
    /// Ein Auftrag gehört zu Knoten UND Rolle: Wechselt die Sitzung eines von beiden, bleibt er
    /// zurück. Ändert nichts; dieselbe Regel wie beim Wechsel der Familie (`impactBetween`).
    Q_INVOKABLE QString consequences(const QString &uid, const QString &nodeKind, const QString &nodeId,
                                     const QString &role, const QString &reviewProfile = {}) const;

    /// Prüfschritte, die durch diese Zuordnung ihren letzten Prüfer verlieren, als Satz; leer = keiner. Danach bleibt
    /// jeder Auftrag daran stehen: Der Dialog verlangt dafür ein Häkchen. Ändert nichts.
    Q_INVOKABLE QString stepsLeftWithoutChecker(const QString &uid, const QString &nodeKind, const QString &nodeId,
                                                const QString &role, const QString &reviewProfile = {}) const;

    // --- Ändern (nur der Mensch) ------------------------------------------------------
    /// Zugehörigkeit und Rolle setzen. `nodeKind` „none“ nimmt die Zugehörigkeit weg.
    /// Leerer Rückgabewert = ausgeführt, sonst der Grund (nichts geändert).
    Q_INVOKABLE QString assign(const QString &uid, const QString &nodeKind, const QString &nodeId,
                               const QString &role, const QString &reviewProfile = {});
    Q_INVOKABLE QString renameProject(const QString &projectId, const QString &name);
    Q_INVOKABLE QString setProjectShortName(const QString &projectId, const QString &shortName);
    // Projekt löschen: allein `ProjectSettingsSetup::planRemove`/`removeProject`, mit Rückfrage.
    // Umbenennen einer Familie: `FamilySetup::renameFamily`, mit deren Regeln und sofort gespeichert.
    // Familie entfernen gibt es in der Oberfläche noch nicht; auch das braucht dann eine Rückfrage.

    /// Name einer Rolle in der Sprache der Oberfläche.
    Q_INVOKABLE QString roleName(const QString &role) const;

    /// Test-Naht: eigene Ablage statt der Prozess-Instanz.
    void setStoreForTest(HierarchyStore *s);
    void setBookForTest(TaskBookStore *b) { m_bookForTest = b; }

signals:
    void sessionsChanged();
    void changed();
    void activeChanged();

private:
    HierarchyStore *store() const;
    TaskBookStore *book() const;
    void bump();
    void flush();
    void connectStore();
    /// Hat sich ein angezeigter Name geändert? Merkt sich den neuen. Mit [first, last] nur diese
    /// Zeilen und die übrigen Sitzungen ihrer Fenster (auch deren Name folgt einem neuen Titel);
    /// Titel wechseln oft, alle Sitzungen zu fragen kostete mit vielen davon spürbar.
    bool namesChanged(int first = -1, int last = -1);
    QList<Session *> liveSessions() const;
    Session *live(const QString &uid) const;
    QVariantMap sessionEntry(const QString &uid, const hierarchy::Membership *m) const;
    QString labelOf(const QString &uid) const;
    /// Eine Rechnung für Text und Vergleich: Nur `nameOf` sagt, womit eine vorgesetzte Stelle darin steht.
    QStringList capabilityLines(const QString &uid, const QString &nodeKind, const QString &nodeId, const QString &role,
                                const std::function<QString(const QString &)> &nameOf) const;
    /// Probe: Aufbau mit dieser Zugehörigkeit; leer = kein neuer Befund, sonst der Grund.
    /// `asDrop` wählt die Sätze für das Ziehen statt der kurzen Gründe des Dialogs.
    QString probe(const hierarchy::Hierarchy &h, const QString &uid,
                  const std::optional<hierarchy::NodeRef> &node, hierarchy::Role role,
                  const QString &reviewProfile, bool asDrop) const;
    QString findingText(const hierarchy::Hierarchy &h, const hierarchy::Finding &f,
                        const QString &uid, bool asDrop) const;
    QString nodeName(const hierarchy::Hierarchy &h, const hierarchy::NodeRef &n) const;
    QString applyChange(const std::function<bool(HierarchyStore *, QString *)> &op);

    QPointer<SessionModel> m_sessions;
    HierarchyStore *m_storeForTest = nullptr;
    TaskBookStore *m_bookForTest = nullptr;
    QPointer<HierarchyStore> m_connected;
    int m_revision = 0;
    bool m_active = true;
    bool m_dirty = false;     // Änderung aufgelaufen, noch nicht gezählt
    bool m_pending = false;   // 0-ms-Timer gestellt
    QHash<QString, QString> m_names;   // uid → zuletzt gezeigter Name
    // Nachbesserung P6: aufgelöste Verzeichnisse (Symlinks) für die Befunde des Aufbaus. Gefüllt
    // beim ersten Bedarf, geleert, wenn sich der Aufbau ändert: Eine Neuberechnung wegen eines
    // Titels oder Lauf-Zustands greift so nicht auf die Platte zu.
    mutable QHash<QString, QString> m_canonical;
    mutable int m_diskLookups = 0;
};

}  // namespace qtmux
