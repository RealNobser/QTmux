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
/// 🔑 Grundsatz: Ein Werkzeug ist nach dem eingeordnet, was es BEWIRKT und was es AUSLIEFERT,
/// nicht nach dem Namen seines Parameters. Wirkt es auf mehr Sitzungen als die genannte oder
/// liefert es Angaben zu mehr Sitzungen, hat es dafür eine eigene Prüfung (bis zu drei je
/// Zeile). Erlaubt ist ein Aufruf nur, wenn ALLE seine Prüfungen erlaubt sind.
///
/// ## Hinweise für die Anbindung (später, im Server)
///
/// - Je Prüfung: die Zielart in Sitzungen auflösen und `roleaccess::decideEach` fragen (eine
///   Sitzung: `decide`). Eine leere Auflösung ist für Aufrufer mit Rolle eine Ablehnung
///   (`empty-target`), außer die Prüfung ist `optional` („leer heißt: nichts zu prüfen“).
/// - Auflistungen (`AllSessions`): Einträge nach `roleaccess::entryView` kürzen oder
///   weglassen; Absender (`Senders`) nach `roleaccess::mayIdentify` ohne Kennung und Titel.
/// - `wait_for_events`, `await_events` und `await_message` zweigen im Server VOR der
///   allgemeinen Verteilung (`callTool`) ab; eine Prüfung nur in `callTool` erreichte sie nie.
/// - Ereignisse sind je Ereignis gegen `View` der Quelle zu filtern, beim Ausliefern, nicht
///   nur beim Abo: Ein Abo sieht nur die Sitzungen von heute.
/// - `subscribe_events`: Der Ereignis-Verteiler streicht ungültige Quellen still (Kennung
///   ≤ 0, keine Zahl). Eine nicht leere Liste kann so zum leeren Filter werden, und der heißt
///   „alle, auch künftige“. Die Anbindung muss ungültige Kennungen darum ABLEHNEN, statt sie zu
///   streichen.
/// - Die Höchstzahl (`session-limit-reached`) zählt Zugehörigkeiten im Bestand. Eine neue
///   Sitzung zählt erst, wenn die Anbindung sie beim Erschaffen sofort dem Knoten zuordnet;
///   sonst erschafft ein Coordinator beliebig viele, bevor die erste zählt.
/// - „Aktiv“ heißt: das Window bzw. Pane, das der Mensch gerade vor sich hat. Wer es trifft,
///   ordnet die Ansicht des Menschen um. Den Fokus selbst zu wechseln ist für Rollen ganz
///   gesperrt (`Action::Focus`, ENTSCHIEDEN Owner 2026-12-20, F12).
namespace qtmux::mcptoolroles {

using roleaccess::Action;

/// Wie das Ziel einer Prüfung aus den Argumenten des Aufrufs hervorgeht.
enum class TargetKind {
    None,                 ///< kein Ziel (allgemeine Auskunft, globale Einstellung)
    Self,                 ///< die aufrufende Sitzung selbst (`sessionId` ist höchstens die eigene)
    Session,              ///< Sitzung aus `param`
    SessionWindow,        ///< alle Sitzungen des Windows, in dem die Sitzung aus `param` liegt
    SessionOrAll,         ///< Sitzung aus `param`; ist `extraParam` wahr, alle Sitzungen (broadcast)
    SessionListOrFuture,  ///< jede Sitzung der Liste aus `param`; leer oder fehlend = alle, AUCH
                          ///< künftige (`roleaccess::Target::unbounded`)
    AllSessions,          ///< Auflistung: jeder Eintrag nach `entryView` (je Eintrag die genannten Sitzungen)
    Senders,              ///< Absender von Einträgen am Ziel: je Absender nach `mayIdentify`
    Window,               ///< alle Sitzungen des Windows aus `param` (Pflichtargument)
    WindowOrActive,       ///< wie `Window`; fehlt `param`: das aktive Window
    ActiveWindow,         ///< alle Sitzungen des aktiven Windows
    PaneOrActive,         ///< die Sitzung des Panes aus `param`; fehlt es: des aktiven Panes
    PaneWindow,           ///< alle Sitzungen des Windows, in dem das Pane aus `param` liegt
    PaneWindowOrActive,   ///< wie `PaneWindow`; fehlt `param`: das aktive Window
    Group,                ///< alle Sitzungen der Gruppe mit dem Namen aus `param`
    NeighbourSection,     ///< alle Sitzungen der Sektion, über die die Gruppe aus `param` in
                          ///< Richtung `extraParam` springt (Nachbargruppe oder Lauf
                          ///< gruppenloser Windows)
    CallerNode            ///< Knoten, an dem die neue Sitzung hängen wird: der des Aufrufers
};

QString targetKindKey(TargetKind k);
/// Braucht die Zielart ein Argument `param` bzw. `extraParam`?
bool needsParam(TargetKind k);
bool needsExtraParam(TargetKind k);

/// Eine Prüfung.
struct Check {
    Action action;
    TargetKind target;
    const char *param = nullptr;       ///< Argument, das das Ziel nennt
    const char *extraParam = nullptr;  ///< `SessionOrAll`: „an alle“; `NeighbourSection`: Richtung
    const char *whenParam = nullptr;   ///< Prüfung nur, wenn dieses boolesche Argument wahr ist
    /// Leere Auflösung heißt „nichts zu prüfen“ statt Ablehnung (eine Zielgruppe, die es noch
    /// nicht gibt; „ohne Gruppe“; eine leere Warteschlange).
    bool optional = false;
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
