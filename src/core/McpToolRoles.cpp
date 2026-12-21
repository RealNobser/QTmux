#include "McpToolRoles.h"

#include <algorithm>

namespace qtmux::mcptoolroles {

QString targetKindKey(TargetKind k)
{
    switch (k) {
    case TargetKind::None: return QStringLiteral("none");
    case TargetKind::Self: return QStringLiteral("self");
    case TargetKind::Session: return QStringLiteral("session");
    case TargetKind::SessionWindow: return QStringLiteral("session-window");
    case TargetKind::SessionOrAll: return QStringLiteral("session-or-all");
    case TargetKind::SessionListOrFuture: return QStringLiteral("session-list-or-future");
    case TargetKind::AllSessions: return QStringLiteral("all-sessions");
    case TargetKind::Senders: return QStringLiteral("senders");
    case TargetKind::Window: return QStringLiteral("window");
    case TargetKind::WindowOrActive: return QStringLiteral("window-or-active");
    case TargetKind::ActiveWindow: return QStringLiteral("active-window");
    case TargetKind::PaneOrActive: return QStringLiteral("pane-or-active");
    case TargetKind::PaneWindow: return QStringLiteral("pane-window");
    case TargetKind::PaneWindowOrActive: return QStringLiteral("pane-window-or-active");
    case TargetKind::Group: return QStringLiteral("group");
    case TargetKind::NeighbourSection: return QStringLiteral("neighbour-section");
    case TargetKind::CallerNode: return QStringLiteral("caller-node");
    }
    return {};
}

bool needsParam(TargetKind k)
{
    switch (k) {
    case TargetKind::None:
    case TargetKind::Self:
    case TargetKind::AllSessions:
    case TargetKind::Senders:
    case TargetKind::ActiveWindow:
    case TargetKind::CallerNode:
        return false;
    default:
        return true;
    }
}

bool needsExtraParam(TargetKind k)
{
    return k == TargetKind::SessionOrAll || k == TargetKind::NeighbourSection;
}

namespace {

using A = Action;
using T = TargetKind;

/// Prüfung mit Bedingung „nur, wenn `when` wahr ist“.
Check when(A a, T t, const char *whenParam)
{
    Check c{a, t};
    c.whenParam = whenParam;
    return c;
}

/// Prüfung, bei der eine leere Auflösung „nichts zu prüfen“ heißt.
Check optionalCheck(A a, T t, const char *param)
{
    Check c{a, t, param};
    c.optional = true;
    return c;
}

QList<ToolRule> buildTable()
{
    // Eine Zeile je Werkzeug, alphabetisch. 🔑 Wer im Server ein Werkzeug hinzufügt, MUSS hier
    // eine Zeile ergänzen; der Wächter in tests/tst_mcptoolroles.cpp wird sonst rot.
    // „Fokus“ (F12, ENTSCHIEDEN Owner 2026-12-20): Wer das aktive Window oder Pane wechselt
    // oder zoomt, nimmt dem Menschen den Fokus; das ist für Rollen ganz gesperrt (`Focus`).
    // Erschaffen ohne Fokus bleibt; `split_pane` baut in das aktive Window und bleibt bei
    // „umordnen, aktives Window“.
    QList<ToolRule> t{
        {"assign_session", {{A::Arrange, T::Session, "id"}}, "veraltet, meldet nur einen Hinweis"},
        {"attach_controller", {{A::ReportSelf, T::Session, "id"}},
         "markiert die eigene Sitzung als steuernd; eine fremde id ist keine eigene Angabe"},
        {"await_events", {{A::ReportSelf, T::Self}},
         "zweigt im Server vor callTool ab; was ankommt, ist je Ereignis zu filtern"},
        {"await_message", {{A::ReportSelf, T::Self}}, "zweigt im Server vor callTool ab"},
        {"clear_attention", {{A::ReportSelf, T::Self}}},
        {"close_pane", {{A::CloseSession, T::PaneOrActive, "paneId"}},
         "ohne paneId das aktive Pane"},
        {"close_session", {{A::CloseSession, T::Session, "id"}}},
        {"close_window", {{A::CloseSession, T::Window, "windowId"}}},
        {"connect_profile",
         {{A::CreateSession, T::CallerNode}, when(A::Focus, T::None, "focus")},
         "mit focus=true wechselt das aktive Window: Fokus (F12)"},
        {"create_session",
         {{A::CreateSession, T::CallerNode}, when(A::Focus, T::None, "focus")},
         "mit focus=true wechselt das aktive Window: Fokus (F12)"},
        {"focus_pane", {{A::Focus, T::None}}, "Fokus (F12)"},
        {"focus_session", {{A::Focus, T::None}}, "aktiviert das ganze Window der Sitzung: Fokus (F12)"},
        {"focus_window", {{A::Focus, T::None}}, "Fokus (F12)"},
        {"get_layout",
         {{A::View, T::WindowOrActive, "windowId"}, {A::View, T::AllSessions}},
         "die Antwort listet zusätzlich alle Sitzungen samt Window"},
        {"get_server_info", {{A::View, T::None}}, "allgemeine Auskunft, ohne Sitzungsbezug"},
        {"list_plugins", {{A::View, T::None}}},
        {"list_profiles", {{A::View, T::None}}, "gibt keine Geheimnisse heraus"},
        {"list_serial_ports", {{A::View, T::None}}},
        {"list_sessions", {{A::View, T::AllSessions}}, "ein Eintrag nennt eine Sitzung"},
        {"list_shells", {{A::View, T::None}}},
        {"list_team", {{A::View, T::None}},
         "teamOf nennt nur, wen der Aufrufer kennt (Projekt, Sicht, Meldeweg), ohne Inhalte"},
        {"list_subscriptions", {{A::View, T::AllSessions}},
         "ein Eintrag nennt Abonnent und Quellen"},
        {"list_windows", {{A::View, T::AllSessions}},
         "ein Eintrag nennt die Sitzungen des Windows; der Titel folgt dem aktiven Pane"},
        {"message_status", {{A::ReportSelf, T::Self}},
         "Auskunft bekommt ohnehin nur der Absender"},
        {"move_group",
         {{A::Arrange, T::Group, "name"}, {A::Arrange, T::NeighbourSection, "name", "direction"}},
         "verschiebt die übersprungene Sektion mit"},
        {"needs_attention", {{A::ReportSelf, T::Self}}},
        {"new_window", {{A::CreateSession, T::CallerNode}, when(A::Focus, T::None, "focus")},
         "mit focus=true wechselt das aktive Window: Fokus (F12)"},
        {"post_event", {{A::ReportSelf, T::Self}}},
        {"queue_text",
         {{A::SendInput, T::Session, "id"}, optionalCheck(A::View, T::Senders, nullptr)},
         "auch die reine Abfrage gehört zum Eingabeweg (F13); die Antwort nennt Absender"},
        {"read_screen", {{A::ReadScreen, T::Session, "id"}}},
        {"rename_group",
         {{A::Arrange, T::Group, "from"}, optionalCheck(A::Arrange, T::Group, "to")},
         "ein vorhandener Zielname verschmilzt beide Gruppen"},
        {"rename_window", {{A::Arrange, T::Window, "windowId"}}},
        {"send_keys", {{A::SendInput, T::Session, "id"}}},
        {"send_message", {{A::SendMessage, T::Session, "id"}}},
        {"send_text", {{A::SendInput, T::SessionOrAll, "id", "broadcast"}}},
        {"set_activity", {{A::ReportSelf, T::Self}}},
        {"set_agent_inbox", {{A::ReportSelf, T::Self}}},
        {"set_agent_session", {{A::ReportSelf, T::Self}}},
        {"set_session_group",
         {{A::Arrange, T::SessionWindow, "id"}, optionalCheck(A::Arrange, T::Group, "group")},
         "setzt die Gruppe des ganzen Windows; eine vorhandene Zielgruppe ändert sich mit"},
        {"set_theme", {{A::ChangeGlobalSetting, T::None}}},
        {"set_window_group",
         {{A::Arrange, T::Window, "windowId"}, optionalCheck(A::Arrange, T::Group, "group")},
         "eine vorhandene Zielgruppe ändert sich mit"},
        {"split_pane", {{A::CreateSession, T::CallerNode}, {A::Arrange, T::ActiveWindow}},
         "baut in das aktive Window"},
        {"subscribe_events",
         {{A::ReportSelf, T::Self}, {A::View, T::SessionListOrFuture, "sources"}},
         "leere Quellen = alle, auch künftige; ungültige Kennungen ablehnen, nicht streichen"},
        {"unsubscribe_events", {{A::ReportSelf, T::Self}}},
        {"wait_for_events", {{A::ReportSelf, T::Self}},
         "zweigt im Server vor callTool ab; was ankommt, ist je Ereignis zu filtern"},
        {"whoami", {{A::ReportSelf, T::Self}}, "Auskunft nur über den Aufrufer selbst"},
        // QTMUX-169 (Stufe 4, Teil 3): Auftragsbuch.
        {"task_assign", {{A::ReportSelf, T::Self}}, "das Auftragsbuch prüft selbst (taskbook::whoMay); wirkt nur auf Aufträge, die der Aufrufer sieht"},
        {"task_report", {{A::ReportSelf, T::Self}}, "das Auftragsbuch prüft selbst (taskbook::whoMay); wirkt nur auf Aufträge, die der Aufrufer sieht"},
        {"task_verdict", {{A::ReportSelf, T::Self}}, "das Auftragsbuch prüft selbst (taskbook::whoMay); wirkt nur auf Aufträge, die der Aufrufer sieht"},
        {"task_request_exception", {{A::ReportSelf, T::Self}}, "das Auftragsbuch prüft selbst (taskbook::whoMay); wirkt nur auf Aufträge, die der Aufrufer sieht"},
        {"task_release", {{A::ReportSelf, T::Self}}, "das Auftragsbuch prüft selbst (taskbook::whoMay); wirkt nur auf Aufträge, die der Aufrufer sieht"},
        {"list_tasks", {{A::View, T::None}}, "nennt nur Aufträge, die der Aufrufer sehen darf (taskbook::mayView)"},
        {"zoom_pane", {{A::Focus, T::None}},
         "Zoom ändert die Ansicht des Menschen: Fokus (F12); ohne paneId wird er aufgehoben"},
    };
    std::sort(t.begin(), t.end(), [](const ToolRule &a, const ToolRule &b) {
        return qstrcmp(a.tool, b.tool) < 0;
    });
    return t;
}

}  // namespace

const QList<ToolRule> &toolRules()
{
    static const QList<ToolRule> table = buildTable();
    return table;
}

std::optional<ToolRule> ruleFor(const QString &tool)
{
    for (const ToolRule &r : toolRules())
        if (tool == QLatin1String(r.tool))
            return r;
    return std::nullopt;
}

QStringList toolNames()
{
    QStringList out;
    for (const ToolRule &r : toolRules())
        out.append(QString::fromLatin1(r.tool));
    return out;
}

}  // namespace qtmux::mcptoolroles
