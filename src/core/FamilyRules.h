#pragma once

#include "Hierarchy.h"
#include "TaskBook.h"

#include <QString>
#include <QStringList>


/// Regeln für den Aufbau der Familien-Ebene (QTMUX-170, Stufe 5). Gui-frei und rein: Die
/// Oberfläche ändert damit eine Kopie des Aufbaus und legt sie mit `HierarchyStore::replace` ab.
/// Kein MCP-Werkzeug (F10): Den Aufbau ändert nur der Mensch.
namespace qtmux::familyrules {

using hierarchy::Hierarchy;

/// Familie mit diesem Namen (Groß-/Kleinschreibung und Rand egal); leer = keine.
QString familyByName(const Hierarchy &h, const QString &name);

/// Spricht etwas gegen den Namen? Leer = nein. Leere und schon vergebene Namen lehnt es ab;
/// `exceptId` ist die Familie, die gerade umbenannt wird. Eindeutig, weil Dialoge eine Familie
/// über ihren Namen wählen.
QString nameProblem(const Hierarchy &h, const QString &name, const QString &exceptId = {});

/// Dasselbe für Name und Kürzel eines Projekts (das Kürzel darf leer sein): Zeilenumbrüche,
/// Steuerzeichen und Richtungszeichen lehnt es ab, sie gingen sonst in Rückfragen und Briefe.
QString projectNameProblem(const QString &name, const QString &shortName);

/// Legt eine Familie an bzw. benennt sie um. Bei `false` ist `*h` unverändert.
bool create(Hierarchy *h, const QString &id, const QString &name, QString *why = nullptr);
bool rename(Hierarchy *h, const QString &id, const QString &name, QString *why = nullptr);

/// Ordnet ein Projekt einer Familie zu; `familyId` leer = herausnehmen. Bei `false` ist `*h`
/// unverändert. Die offenen Aufträge bleiben, wie sie sind (B6); was sich für sie ändert,
/// sagt `impactBetween`.
bool moveProject(Hierarchy *h, const QString &projectId, const QString &familyId, QString *why = nullptr);

/// Was ein geänderter Aufbau für die offenen Aufträge bedeutet, für die Rückfrage vor dem
/// Ändern (Projekt wechselt die Familie, Familie wird gelöscht).
struct Impact {
    int detached = 0;          ///< Aufträge, deren Auftraggeber, Empfänger oder Knoten nicht mehr passt
    int releaseChanged = 0;    ///< Aufträge, über deren Auslieferung danach jemand anderes entscheidet
    int gatesUnstaffed = 0;    ///< Aufträge mit einem offenen Tor, für das es danach keinen Prüfer gibt
    QStringList affected;      ///< welche (Knoten und Nummer), sortiert; für die Bestätigung
    bool any() const { return detached || releaseChanged || gatesUnstaffed; }
    bool operator==(const Impact &) const = default;
};
Impact impactBetween(const Hierarchy &before, const Hierarchy &after, const taskbook::Book &book);

/// Was geänderte Einstellungen für die offenen Aufträge des Projekts bedeuten. Gerechnet mit
/// `Book::reevaluate` auf einer Kopie des Buchs, also genau das, was danach geschieht.
struct TaskName {
    taskbook::TaskRef ref;
    QString title;
    /// „A-3 „Titel““
    QString text() const { return QStringLiteral("A-%1 „%2“").arg(QString::number(ref.number), title); }
    bool operator==(const TaskName &) const = default;
};
struct SettingsImpact {
    QList<TaskName> backToReview;     ///< waren freigegeben, stehen wieder zur Prüfung
    QList<TaskName> backToRework;     ///< gehen in Nachbesserung: eine frühere Beanstandung gilt wieder
    QList<TaskName> approvedNow;      ///< sind ohne weiteres Urteil freigegeben
    QList<TaskName> flagsDropped;     ///< ein Tor, das beanstandet hat, fällt weg
    QList<TaskName> verdictsUnused;   ///< ein Tor, das bestanden oder ausgenommen war, fällt weg
    QList<TaskName> requestsDropped;  ///< ein Tor, zu dem eine Ausnahme erbeten ist, fällt weg
    QList<TaskName> gatesUnstaffed;   ///< warten an einem Tor, das neu ist oder neu keinen Prüfer hat
    QList<TaskName> releaseChanged;   ///< über die Auslieferung entscheidet jemand anderes
    /// Namen der Prüfschritte, um die es in der jeweiligen Liste geht (für `backToReview` die danach offenen).
    QStringList reviewSteps, flagSteps, verdictSteps, requestSteps, unstaffedSteps;
    bool chainEmptied = false;    ///< die Prüfkette ist danach leer und war es vorher nicht
    bool agentsRelease = false;   ///< die nächsthöhere Stelle gibt frei, vorher nur der Mensch
    QStringList affected;         ///< Knoten, Nummer, Vorlage und Zustand; für die Bestätigung
    /// Muss der Mensch vorher bestätigen?
    bool any() const { return chainEmptied || agentsRelease || !affected.isEmpty(); }
    /// Etwas gilt danach als geprüft oder freigebbar, was es heute nicht ist.
    bool severe() const { return chainEmptied || agentsRelease || !approvedNow.isEmpty() || !flagsDropped.isEmpty(); }
};
SettingsImpact settingsImpact(const Hierarchy &before, const Hierarchy &after, const QString &projectId,
                              const taskbook::Book &book, qint64 nowMs);

/// Sitzungen, die über dieses Tor eines Auftrags im Projekt urteilen könnten: am Projekt und an
/// dessen Familie. Das Tor muss nicht in der Prüfkette stehen.
QStringList gateStaff(const Hierarchy &h, const QString &projectId, const hierarchy::Gate &gate);

/// Prüfschritte, über die vorher jemand urteilen durfte und nachher niemand mehr. Ob eine Sitzung läuft, zählt nicht.
struct LostStep {
    QString projectId, step;     ///< `step`: Name des Prüfschritts
    bool operator==(const LostStep &) const = default;
};
QList<LostStep> stepsLosingCheckers(const Hierarchy &before, const Hierarchy &after);
/// Der Satz dazu, jeden Schritt mit seinem Projekt; leer = keiner. Wo er steht, braucht es ein Häkchen.
QString lostStepsText(const Hierarchy &h, const QList<LostStep> &lost);

}  // namespace qtmux::familyrules
