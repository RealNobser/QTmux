#pragma once

#include "Hierarchy.h"
#include "TaskBook.h"

#include <QString>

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

}  // namespace qtmux::familyrules
