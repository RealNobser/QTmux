#pragma once

#include "RoleAccess.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

/// Zuordnung der MCP-Werkzeuge zu Handlungsart und Ziel (QTMUX-167, Stufe 2). Gui-frei und
/// ohne Abhängigkeit zum Server: Die Tabelle nennt nur Namen. Ob sie vollständig ist, hält
/// der Wächter `tests/tst_mcptoolroles.cpp` gegen die tatsächliche Werkzeugliste des Servers
/// (beide Protokollfassungen) — kommt dort ein Werkzeug hinzu oder fällt eines weg, wird er rot.
///
/// Die Anbindung (später, im Server) fragt je Prüfung `roleaccess::decide`; Ziele, die eine
/// Menge von Sitzungen sind (Window, Pane, Gruppe, alle), löst sie selbst in Sitzungen auf und
/// fragt je Sitzung.
namespace qtmux::mcptoolroles {

using roleaccess::Action;

/// Wie das Ziel einer Prüfung aus den Argumenten des Aufrufs hervorgeht.
enum class TargetKind {
    None,          ///< kein Ziel (allgemeine Auskunft, globale Einstellung)
    Self,          ///< die aufrufende Sitzung selbst (`sessionId` ist höchstens die eigene)
    Session,       ///< Sitzung aus `param`
    SessionOrAll,  ///< Sitzung aus `param`; ist `switchParam` wahr, ALLE Sitzungen (broadcast)
    SessionList,   ///< Liste von Sitzungen aus `param`; leer oder fehlend = alle Sitzungen
    AllSessions,   ///< jede Sitzung einzeln (Auflistungen: Einträge filtern)
    Window,        ///< alle Sitzungen des Windows aus `param`; fehlt es: das aktive Window
    Pane,          ///< die Sitzung des Panes aus `param`; fehlt es: das aktive Pane
    Group,         ///< alle Sitzungen der Gruppe mit dem Namen aus `param`
    CallerNode     ///< Knoten, an dem die neue Sitzung hängen wird: der des Aufrufers
};

QString targetKindKey(TargetKind k);

/// Eine Prüfung. Ein Werkzeug hat eine oder zwei (`subscribe_events`: sich selbst melden
/// UND die Quellen sehen).
struct Check {
    Action action;
    TargetKind target;
    const char *param = nullptr;         ///< Argument, das das Ziel nennt
    const char *switchParam = nullptr;   ///< bei `SessionOrAll`: Argument „an alle“
};

struct ToolRule {
    const char *tool;
    QList<Check> checks;
    /// Kurzer Grund für Zuordnungen, die nicht auf der Hand liegen; sonst leer.
    const char *note = nullptr;
};

/// Die ganze Tabelle, nach Werkzeugname sortiert.
const QList<ToolRule> &toolRules();
/// Eintrag zu einem Werkzeug; unbekannt → `std::nullopt` (die Anbindung behandelt das wie
/// heute: Der Server meldet ein unbekanntes Werkzeug ohnehin als Fehler).
std::optional<ToolRule> ruleFor(const QString &tool);
/// Alle Namen der Tabelle, sortiert.
QStringList toolNames();

}  // namespace qtmux::mcptoolroles
