#include "McpToolRoles.h"

#include <algorithm>

namespace qtmux::mcptoolroles {

QString targetKindKey(TargetKind k)
{
    switch (k) {
    case TargetKind::None: return QStringLiteral("none");
    case TargetKind::Self: return QStringLiteral("self");
    case TargetKind::Session: return QStringLiteral("session");
    case TargetKind::SessionOrAll: return QStringLiteral("session-or-all");
    case TargetKind::SessionList: return QStringLiteral("session-list");
    case TargetKind::AllSessions: return QStringLiteral("all-sessions");
    case TargetKind::Window: return QStringLiteral("window");
    case TargetKind::Pane: return QStringLiteral("pane");
    case TargetKind::Group: return QStringLiteral("group");
    case TargetKind::CallerNode: return QStringLiteral("caller-node");
    }
    return {};
}

namespace {

using A = Action;
using T = TargetKind;

QList<ToolRule> buildTable()
{
    // Eine Zeile je Werkzeug, alphabetisch. 🔑 Wer im Server ein Werkzeug hinzufügt, MUSS hier
    // eine Zeile ergänzen; der Wächter in tests/tst_mcptoolroles.cpp wird sonst rot.
    QList<ToolRule> t{
        {"assign_session", {{A::Arrange, T::Session, "id"}}, "veraltet, meldet nur einen Hinweis"},
        {"attach_controller", {{A::ReportSelf, T::Session, "id"}},
         "markiert die eigene Sitzung als steuernd; eine fremde id ist keine eigene Angabe"},
        {"await_events", {{A::ReportSelf, T::Self}},
         "eigener Wartepunkt; was ankommt, regelt das Abo (subscribe_events)"},
        {"await_message", {{A::ReportSelf, T::Self}}},
        {"clear_attention", {{A::ReportSelf, T::Self}}},
        {"close_pane", {{A::CloseSession, T::Pane, "paneId"}}},
        {"close_session", {{A::CloseSession, T::Session, "id"}}},
        {"close_window", {{A::CloseSession, T::Window, "windowId"}}},
        {"connect_profile", {{A::CreateSession, T::CallerNode}}},
        {"create_session", {{A::CreateSession, T::CallerNode}}},
        {"focus_pane", {{A::Arrange, T::Pane, "paneId"}}},
        {"focus_session", {{A::Arrange, T::Session, "id"}}},
        {"focus_window", {{A::Arrange, T::Window, "windowId"}}},
        {"get_layout", {{A::View, T::Window, "windowId"}}},
        {"get_server_info", {{A::View, T::None}}, "allgemeine Auskunft, ohne Sitzungsbezug"},
        {"list_plugins", {{A::View, T::None}}},
        {"list_profiles", {{A::View, T::None}}, "gibt keine Geheimnisse heraus"},
        {"list_serial_ports", {{A::View, T::None}}},
        {"list_sessions", {{A::View, T::AllSessions}}},
        {"list_shells", {{A::View, T::None}}},
        {"list_subscriptions", {{A::View, T::AllSessions}}},
        {"list_windows", {{A::View, T::AllSessions}}},
        {"message_status", {{A::ReportSelf, T::Self}},
         "Auskunft bekommt ohnehin nur der Absender"},
        {"move_group", {{A::Arrange, T::Group, "name"}}},
        {"needs_attention", {{A::ReportSelf, T::Self}}},
        {"new_window", {{A::CreateSession, T::CallerNode}}},
        {"post_event", {{A::ReportSelf, T::Self}}},
        {"queue_text", {{A::SendInput, T::Session, "id"}},
         "auch die reine Abfrage: sie gehört zum Eingabeweg"},
        {"read_screen", {{A::ReadScreen, T::Session, "id"}}},
        {"rename_group", {{A::Arrange, T::Group, "from"}}},
        {"rename_window", {{A::Arrange, T::Window, "windowId"}}},
        {"send_keys", {{A::SendInput, T::Session, "id"}}},
        {"send_message", {{A::SendMessage, T::Session, "id"}}},
        {"send_text", {{A::SendInput, T::SessionOrAll, "id", "broadcast"}}},
        {"set_activity", {{A::ReportSelf, T::Self}}},
        {"set_agent_inbox", {{A::ReportSelf, T::Self}}},
        {"set_agent_session", {{A::ReportSelf, T::Self}}},
        {"set_session_group", {{A::Arrange, T::Session, "id"}}},
        {"set_theme", {{A::ChangeGlobalSetting, T::None}}},
        {"set_window_group", {{A::Arrange, T::Window, "windowId"}}},
        {"split_pane", {{A::CreateSession, T::CallerNode}}, "neues Pane im aktiven Window"},
        {"subscribe_events", {{A::ReportSelf, T::Self}, {A::View, T::SessionList, "sources"}},
         "ein Abo ist Einblick in die Quellen"},
        {"unsubscribe_events", {{A::ReportSelf, T::Self}}},
        {"wait_for_events", {{A::ReportSelf, T::Self}}},
        {"zoom_pane", {{A::Arrange, T::Pane, "paneId"}}},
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
