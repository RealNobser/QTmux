#pragma once

#include "ProjectDraft.h"

#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantMap>
#include <qqmlintegration.h>

namespace qtmux {

class HierarchyStore;
class TaskBookStore;

/// Projekteinstellungen mit Prüfschritten für den Dialog (QTMUX-187). Die Regeln liegen im Kern
/// (`core/ProjectDraft`); hier wird übersetzt zwischen ihnen und QML.
///
/// Ablauf: `load` liefert den Stand und `base`. Der Dialog hält den Entwurf und ruft nach jeder Eingabe
/// `plan`; `save` verlangt dessen `confirm`. Kein MCP-Werkzeug führt hierher (F10): Name, Prüfanweisung
/// und Beschreibung setzt nur der Mensch.
///
/// 🔑 Antworten nennen Arten und Werte, keine Sätze; die stehen in QML. Ausnahme ist `problem`: Warum
/// sich etwas nicht speichern lässt, weiß nur die Ablage.
///
/// Jede Antwort trägt `ok` und `error`: leer, `project-gone` (dann bleibt nur Schließen), `unavailable`,
/// `book-unavailable` und `write-failed` (beide mit `problem`), `malformed`, `too-large`, `changed`,
/// `input-error`, `not-acknowledged`.
///
/// Der Entwurf ist immer vollständig: {base, steps: [{id, isNew, name, kind: "test" | "review", profile,
/// instructions}], profiles: [{id, isNew, name, description}], maxSessions, release: "next-higher" |
/// "human-only"}. Für Neues vergibt der Dialog die Kennung und setzt `isNew`; sie kommt in Fehlern und
/// Folgen wieder. Entfernt heißt: steht nicht mehr darin. `profile` ist die KENNUNG eines Prüfprofils,
/// leer = jeder Reviewer, `missing:<Name>` = eines, das es im Projekt nicht gibt.
class ProjectSettingsDraft : public QObject {
    Q_OBJECT
    QML_ELEMENT
    /// Zählt Änderungen an Aufbau und Auftragsbuch: Prüfer und Folgen neu rechnen.
    Q_PROPERTY(int revision READ revision NOTIFY changed)
public:
    explicit ProjectSettingsDraft(QObject *parent = nullptr);

    int revision() const { return m_revision; }

    /// {project (Name), base, steps: [{id, number, name, kind, profile, instructions, checkers: [C]}],
    /// profiles: [{id, name, description, requiredBy: [Schritt], reviewers: [C]}],
    /// strayProfiles: [{name, reviewers: [C], steps: [Schritt]}] (genannt, aber nicht geführt),
    /// maxSessions, sessions, release, limits: {name, instructions, description, steps, profiles,
    /// maxSessions}}. C = {uid, role: "tester" | "reviewer", family (hängt an der Familie)}. Titel und
    /// Nummer einer Sitzung nennt `RoleOverview::session`.
    Q_INVOKABLE QVariantMap load(const QString &projectId) const;

    /// Wer mit diesem Entwurf prüfen könnte: {steps: {Kennung: [C]}, profiles: {Kennung: [C]},
    /// strayProfiles: [{name, reviewers}]}, dasselbe, was `load` nach dem Speichern nennt (`checkers`, `reviewers`). Der Entwurf darf noch Fehler haben (`projectdraft::staff`).
    Q_INVOKABLE QVariantMap staff(const QString &projectId, const QVariantMap &draft) const;

    /// Prüft den Entwurf und nennt seine Folgen; ändert nichts. {errors: [{kind, place, id, field, other}],
    /// weight: "none" | "info" | "confirm" | "severe", line: {kind, count}, consequences: [{kind, weight,
    /// tasks: [{node, number, label, title}], id, name, count, sessions, steps (Namen)}], changedElsewhere, dropped:
    /// [{what, id, name}], draft, confirm}. Arten der Fehler, Folgen und des Herausgefallenen:
    /// `core/ProjectDraft.h`.
    /// `line.kind`: `unchanged`, `input-error`, `none`, `tasks` (jeder Auftrag einmal) oder die Art der ersten
    /// schweren Folge. Hat sich der Stand seit `base` geändert, ist `draft` der Entwurf auf neuem Stand,
    /// und alles Übrige gilt für ihn.
    Q_INVOKABLE QVariantMap plan(const QString &projectId, const QVariantMap &draft) const;

    /// Speichert, wenn `confirm` aus `plan` noch stimmt, sonst `changed` mit dem neuen `plan`. Bei
    /// schweren Folgen muss `acknowledged` sagen, dass der Mensch sie bestätigt hat.
    Q_INVOKABLE QVariantMap save(const QString &projectId, const QVariantMap &draft, const QString &confirm,
                                 bool acknowledged = false);

    /// Die Folgen in der Form von `plan` (`consequences`); auch für die gespeicherte Sicht.
    static QVariantList consequenceRows(const projectdraft::Consequences &c);

signals:
    void changed();

private:
    friend class TestProjectSettingsDraft;
    HierarchyStore *store() const;
    TaskBookStore *book() const;
    void watch();
    QVariantMap planned(const QString &projectId, const QVariantMap &draft, class PlannedDraft *out) const;
    HierarchyStore *m_storeForTest = nullptr;
    TaskBookStore *m_bookForTest = nullptr;
    QPointer<HierarchyStore> m_watchedH;
    QPointer<TaskBookStore> m_watchedT;
    int m_revision = 0;
};

}  // namespace qtmux
