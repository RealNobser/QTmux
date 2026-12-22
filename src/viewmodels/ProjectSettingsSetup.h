#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>
#include <qqmlintegration.h>

namespace qtmux {

class HierarchyStore;
class TaskBookStore;

/// Einstellungen eines Projekts für den Menschen (QTMUX-170): Prüfkette, Prüfprofile, Höchstzahl
/// der Sitzungen, Auslieferungsregel. Die Regeln liegen im Kern (`core/FamilyRules`).
///
/// Ablauf wie bei `FamilySetup`: `planChange` sagt vorher, was die Änderung für offene Aufträge
/// bedeutet; `applyChange` verlangt dessen `confirm` und lehnt ab, wenn sich seither etwas geändert
/// hat. Alles in EINEM Aufruf, weil ein neues Prüfprofil und sein Tor nur zusammen gelten.
/// Kein MCP-Werkzeug (F10): den Aufbau ändert nur der Mensch.
///
/// Eine Änderung (`change`) nennt nur, was anders wird; ein unbekanntes Feld lehnt sie ab:
/// - `gates`: [{kind: "test" | "review", profile: Text}], die ganze Kette in ihrer Reihenfolge. Bei
///   „test“ ist `profile` nur eine freie Beschriftung, bei „review“ ein Prüfprofil aus der Liste.
/// - `profiles`: [Name], alle Prüfprofile
/// - `maxSessions`: Zahl, 0 = keine Höchstzahl
/// - `release`: "next-higher" | "human-only"
class ProjectSettingsSetup : public QObject {
    Q_OBJECT
    QML_ELEMENT
public:
    explicit ProjectSettingsSetup(QObject *parent = nullptr);

    /// {ok, error, project (Name), gates: [{key, kind, profile, label, judges}],
    /// profiles: [{name, reviewers, usedByGate}], maxSessions, sessions, release,
    /// findings: [Text], suggestion}. `judges` und `reviewers` zählen auch Prüfer der Familie.
    /// `suggestion` ist der Vorschlag „Test und Review“ für ein Projekt ohne Prüfkette, sonst
    /// leer: {label, change (für `planChange`), testers, reviewers, staffed, hint (Satz oder leer)}.
    Q_INVOKABLE QVariantMap settings(const QString &projectId) const;

    /// Was die Änderung bedeutet; ändert nichts. {ok, error, project, backToReview, backToRework,
    /// approvedNow, flagsDropped, verdictsUnused, requestsDropped, gatesUnstaffed, releaseChanged
    /// (Zahlen offener Aufträge), needsConfirm (vorher fragen?), severe (etwas gilt danach ungeprüft als frei, oder
    /// Agenten geben frei), text (fertige Rückfrage, nennt die Aufträge), confirm}.
    Q_INVOKABLE QVariantMap planChange(const QString &projectId, const QVariantMap &change) const;

    /// Führt die Änderung aus, wenn `confirm` aus `planChange` noch stimmt. {ok, error}. Ist sie
    /// `severe`, muss der Aufrufer mit `acknowledged` ausdrücklich sagen, dass der Mensch die Folgen
    /// bestätigt hat; sonst lehnt sie ab, auch mit gültigem `confirm`.
    Q_INVOKABLE QVariantMap applyChange(const QString &projectId, const QVariantMap &change, const QString &confirm,
                                        bool acknowledged = false);

    /// Projekt löschen: was das bedeutet; ändert nichts. {ok, error, project, openTasks (offene Aufträge
    /// des Projekts, auch Teile eines Familien-Auftrags), familyTasks (offene Familien-Aufträge an
    /// seinen Coordinator), sessions, text (fertige Rückfrage, nennt die Aufträge), confirm}. Gefragt
    /// wird immer.
    Q_INVOKABLE QVariantMap planRemove(const QString &projectId) const;
    /// Löscht das Projekt, wenn `confirm` noch stimmt, und zieht dabei alle diese Aufträge zurück; die
    /// Beteiligten bekommen Bescheid. Sitzungen laufen ohne Rolle weiter, Dateien bleiben. {ok, error}
    Q_INVOKABLE QVariantMap removeProject(const QString &projectId, const QString &confirm);

private:
    friend class TestProjectSettingsSetup;
    HierarchyStore *store() const;
    TaskBookStore *book() const;
    HierarchyStore *m_storeForTest = nullptr;
    TaskBookStore *m_bookForTest = nullptr;
};

}  // namespace qtmux
