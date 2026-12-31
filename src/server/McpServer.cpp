#include "McpServer.h"
#include "McpAccess.h"
#include "RestoreReport.h"
#include "SessionModel.h"
#include "Session.h"
#include "McpToolRoles.h"
#include "ProcessInfo.h"
#include "PluginHost.h"
#include "AgentEventHub.h"
#include "ConnectionProfile.h"
#include "KeyEncoding.h"
#include "AgentInbox.h"
#include "AgentRegistry.h"
#include "AgentInboxClient.h"
#include "McpHttp.h"
#include "Window.h"
#include "RoleAudit.h"
#include "RoleAccess.h"

#include "qtmux_version.h"   // generiert aus cmake/Version.h.in (PROJECT_VERSION)
#include "qtmux_buildid.h"   // generiert bei jedem Build (cmake/BuildId.cmake)

#include <QDebug>
#include <QTcpServer>
#include <QTcpSocket>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonValue>
#include <QTimer>
#include <QChar>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QUuid>
#include <QDateTime>
#include <QElapsedTimer>
#include <QScopeGuard>
#include <QTimeZone>

#include <algorithm>
#include <QCoreApplication>
#include <typeinfo>
#include <utility>
#include <exception>
#include <optional>

// Anweisungstext, den der Server beim Verbinden mitgibt (neuer Weg: server/discover).
static QString baseInstructions() {
    return QStringLiteral(
        "QTmux: Terminal-Sitzungen steuern und zwischen Agenten-Sitzungen Nachrichten "
        "austauschen. Warten auf Ereignisse: await_events (MCP-Task). Posteingang: "
        "await_message (MCP-Task), nach jeder Nachricht neu aufrufen.");
}

namespace qtmux {

static const char *kProtocolVersion = "2024-11-05";

// QTMUX-30: Der Ereignis-Kanal transportiert nur, was Quellen aktiv melden. Dass das
// nicht selbsterklärend ist, hat im echten Betrieb einen Controller seinen ganzen
// Arbeitsablauf auf ein Aufwachen ausrichten lassen, das nie kam.
static const char *kNoSourceHint =
    "Bislang hat keine der abonnierten Quell-Sessions je ein Ereignis gemeldet. "
    "Ereignisse entstehen NUR, wenn die Quelle sie selbst sendet — per MCP-Werkzeug "
    "post_event oder per OSC 777;qtmux-event. QTmux leitet nichts aus Bildschirminhalt "
    "oder Prozesszustand ab. Ein Claude-Code-Worker meldet von sich aus nichts; dafür "
    "braucht er einen Stop-Hook (fertiges Beispiel in docs/MCP.md, Abschnitt "
    "'Worker ereignisfähig machen'). Ohne das bleibt nur das Abfragen per read_screen.";

int McpServer::defaultPort() {
    // Reihenfolge: Umgebungsvariable > gespeicherte Einstellung > Vorgabe 7345.
    // Die Env-Variable ist der Weg, eine ZWEITE Instanz zum Testen zu starten, ohne
    // der produktiven ins Gehege zu kommen (zusammen mit QTMUX_PROFILE, s. main.cpp).
    bool ok = false;
    const int fromEnv = qEnvironmentVariableIntValue("QTMUX_MCP_PORT", &ok);
    if (ok && fromEnv > 0 && fromEnv < 65536) return fromEnv;
    const int fromSettings = QSettings().value(QStringLiteral("mcp/port"), 0).toInt();
    if (fromSettings > 0 && fromSettings < 65536) return fromSettings;
    return 7345;
}

// Obergrenze für einen einzelnen Request (Kopf + Rumpf). Ein MCP-Aufruf ist ein paar
// Kilobyte groß; alles darüber ist ein Fehler oder ein Versuch, uns Speicher zu füllen.
// Wichtig, seit die Bindung nicht mehr zwingend Loopback ist (QTMUX-127).
static constexpr int kMaxRequestBytes = 4 * 1024 * 1024;

// --- Rollen und Hierarchie: Laufzeit-Sicht für die Rechte-Regel (QTMUX-167) --------

namespace {

/// Was QTmux zur Laufzeit an Sitzungen, Windows und Panes hat, für `roleaudit::evaluate`.
/// Liest nur.
class LiveWorld final : public roleaudit::World {
public:
    LiveWorld(SessionModel *sessions, WindowModel *windows) : m_s(sessions), m_w(windows) {}

    QString uidOf(int sessionId) const override {
        const Session *s = m_s ? m_s->sessionById(sessionId) : nullptr;
        return s ? s->uid() : QString();
    }
    QList<int> allSessions() const override {
        QList<int> out;
        if (m_s)
            for (Session *s : m_s->sessions()) out.append(s->id());
        return out;
    }
    QList<int> windowOrder() const override {
        QList<int> out;
        if (!m_w) return out;
        for (int r = 0; r < m_w->count(); ++r)
            if (auto *w = qobject_cast<Window *>(m_w->windowAt(r))) out.append(w->id());
        return out;
    }
    std::optional<QList<int>> sessionsOfWindow(int windowId) const override {
        const Window *w = m_w ? m_w->windowById(windowId) : nullptr;
        if (!w) return std::nullopt;
        return w->sessionIds();
    }
    QString groupOfWindow(int windowId) const override {
        const Window *w = m_w ? m_w->windowById(windowId) : nullptr;
        return w ? w->group() : QString();
    }
    int windowOfSession(int sessionId) const override {
        const Session *s = m_s ? m_s->sessionById(sessionId) : nullptr;
        if (!s) return -1;
        return (m_w && m_w->windowById(s->windowId())) ? s->windowId() : -1;
    }
    int windowOfPane(int paneId) const override {
        if (!m_w) return -1;
        for (int r = 0; r < m_w->count(); ++r)
            if (auto *w = qobject_cast<Window *>(m_w->windowAt(r)))
                if (w->paneIds().contains(paneId)) return w->id();
        return -1;
    }
    int sessionOfPane(int paneId) const override {
        const int wid = windowOfPane(paneId);
        const Window *w = wid >= 0 ? m_w->windowById(wid) : nullptr;
        return w ? w->sessionOfPane(paneId) : -1;
    }
    int activeWindow() const override {
        if (!m_w || m_w->activeRow() < 0) return -1;
        auto *w = qobject_cast<Window *>(m_w->windowAt(m_w->activeRow()));
        return w ? w->id() : -1;
    }
    int activePane() const override {
        const int wid = activeWindow();
        const Window *w = wid >= 0 ? m_w->windowById(wid) : nullptr;
        return w ? w->activePaneId() : -1;
    }
    QList<QList<int>> listingEntries(const QString &tool) const override {
        QList<QList<int>> out;
        if (tool == QLatin1String("list_windows")) {
            for (int wid : windowOrder())
                if (const auto ids = sessionsOfWindow(wid)) out.append(*ids);
        } else if (tool == QLatin1String("list_subscriptions")) {
            for (const QVariant &v : AgentEventHub::instance()->subscriptions()) {
                const QVariantMap m = v.toMap();
                QList<int> ids{m.value(QStringLiteral("subscriberSessionId")).toInt()};
                for (const QVariant &src : m.value(QStringLiteral("sources")).toList()) ids.append(src.toInt());
                out.append(ids);
            }
        } else {
            // list_sessions und get_layout: ein Eintrag je Sitzung.
            for (int id : allSessions()) out.append(QList<int>{id});
        }
        return out;
    }
    QList<int> queueSenders(int sessionId) const override {
        QList<int> out;
        Session *s = m_s ? m_s->sessionById(sessionId) : nullptr;
        if (!s || !s->promptQueue()) return out;
        // Absender stehen als „#<id> <titel>“ in der Warteschlange (callerLabel); alles andere
        // (der Mensch, „unbekannt“) ist 0.
        static const QRegularExpression re(QStringLiteral("^#(\\d+)\\b"));
        for (const QString &from : s->promptQueue()->senders()) {
            const QRegularExpressionMatch m = re.match(from);
            out.append(m.hasMatch() ? m.captured(1).toInt() : 0);
        }
        return out;
    }

private:
    SessionModel *m_s;
    WindowModel *m_w;
};

} // namespace

HierarchyStore *McpServer::hierarchyStore() const {
    return m_storeForTest ? m_storeForTest : HierarchyStore::instance();
}

roleaccess::Caller McpServer::roleCaller(const QJsonObject &args) const {
    const mcpaccess::Caller who =
        mcpaccess::resolveCaller(m_callerSessionId, args.value("sessionId").toInt(0));
    const LiveWorld world(m_sessions, m_windows);
    return roleaudit::callerFor(world, who.id, who.conflict, m_callerSessionId);
}

QJsonObject McpServer::placementFields(const Session *s) const {
    // Schlüssel wie in whoami (roleaccess::whoAmI): role und node {kind, id, name, exists}.
    HierarchyStore *st = hierarchyStore();
    std::optional<hierarchy::Membership> m;
    if (st && s) m = st->hierarchy().membershipOf(s->uid());
    if (!m) return QJsonObject{{"role", hierarchy::roleKey(hierarchy::Role::None)}, {"node", QJsonValue::Null}};
    return QJsonObject{{"role", hierarchy::roleKey(m->role)},
                       {"node", roleaccess::nodeJson(st->hierarchy(), m->node)}};
}

roleenforce::Verdict McpServer::auditCall(const QString &name, const QJsonObject &args) {
    // 🔑 Schneller Weg zuerst: ohne Bestand, ohne Zugehörigkeit oder ohne Rolle des Aufrufers
    // ist jedes Urteil „erlaubt“ (Bestandsschutz; Ausnahme: der Aufbau ließ sich nicht lesen) — dann entsteht kein Eintrag und kaum Aufwand.
    const roleenforce::Verdict allowed;
    HierarchyStore *st = hierarchyStore();
    if (!st || !m_sessions) return allowed;
    const roleaudit::Mode mode = st->checkMode();
    if (mode == roleaudit::Mode::Off) return allowed;
    if (mode == roleaudit::Mode::Enforce && st->structureUnknown())
        if (const roleenforce::Verdict v = roleenforce::judgeWithoutStructure(st->unknownCaller(), roleCaller(args), name); v.refused)
            return v;
    const hierarchy::Hierarchy &h = st->hierarchy();
    if (!roleenforce::hasSetup(h)) return allowed;
    const bool enforce = mode == roleaudit::Mode::Enforce;
    const roleenforce::UnknownCaller uc = st->unknownCaller();
    // 🔑 Im Protokollmodus darf ab hier nichts den Aufruf ändern: Das Urteil geht nur ins
    // Protokoll, zurück kommt immer „erlaubt“. Unter `enforce` kommt das Urteil zurück, und
    // ein Fehler der Beurteilung ist eine Ablehnung (lieber nein als ungeprüft).
    try {
        const roleaccess::Caller caller = roleCaller(args);
        // Nicht erkannte Aufrufer (unter „nur lesen“ und „ablehnen“ auch nur behauptete): je
        // Werkzeug gezählt; was sie dürfen, regelt allein `roles/unknownCaller` (E18).
        if (roleenforce::treatAsUnknown(caller, uc)) {
            st->audit().noteUnrecognized(name);
            return roleenforce::judge(mode, uc, h, caller, name, {});
        }
        if (!roleaccess::restricted(h, caller)) return allowed;
        st->audit().noteEvaluated();
        if (m_roleCheckFaultForTest) m_roleCheckFaultForTest();
        const LiveWorld world(m_sessions, m_windows);
        const roleaudit::Evaluation ev = roleaudit::evaluate(h, caller, name, args, world);
        if (!ev.denials.isEmpty() || !ev.errors.isEmpty()) st->recordAudit(roleaudit::entriesFor(h, caller, name, ev));
        return roleenforce::judge(mode, uc, h, caller, name, ev);
    } catch (const std::exception &e) {
        roleaudit::Entry x;
        x.kind = roleaudit::Entry::Kind::Error;
        x.tool = name;
        x.error = QStringLiteral("exception");
        x.detail = QString::fromLatin1(typeid(e).name()).left(64);   // Typ, nie die Meldung
        st->recordAudit({x});
    } catch (...) {
        roleaudit::Entry x;
        x.kind = roleaudit::Entry::Kind::Error;
        x.tool = name;
        x.error = QStringLiteral("exception");
        st->recordAudit({x});
    }
    return enforce ? roleenforce::checkFailed() : allowed;
}

roleenforce::Verdict McpServer::judgeTrace(const CallerLookup &who, const QString &tool) {
    if (who.trace == Trace::Known) return {};
    HierarchyStore *st = hierarchyStore();
    // Ein Aufbau, der sich nicht laden ließ, zählt wie ein vorhandener (lieber nein als ungeprüft).
    const bool setup = st && (roleenforce::hasSetup(st->hierarchy()) || st->structureUnknown());
    if (who.trace == Trace::Unidentified && !(setup && st->checkMode() == roleaudit::Mode::Enforce)) return {};
    const roleenforce::Verdict v = who.trace == Trace::Lost ? roleenforce::untraceableCaller()
                                                            : roleenforce::unidentifiedProgram();
    if (setup && st->checkMode() != roleaudit::Mode::Off) {
        roleaudit::Entry e;
        e.tool = tool;
        e.enforced = true;   // auch bei `log` wirklich abgelehnt
        e.decision = QJsonObject{{"allowed", false}, {"callerKind", "unrecognized"}, {"reason", v.reason}};
        st->recordAudit({e});
    }
    return v;
}

bool McpServer::enforcingFor(const roleaccess::Caller &c) const {
    const HierarchyStore *st = hierarchyStore();
    if (!st || st->checkMode() != roleaudit::Mode::Enforce) return false;
    const hierarchy::Hierarchy &h = st->hierarchy();
    return roleenforce::hasSetup(h) && roleaccess::restricted(h, c);
}

namespace {

// Absender „#<id> <titel>“ (callerLabel) → Laufzeitnummer, sonst 0 (der Mensch, unbekannt).
int senderNumber(const QString &label) {
    static const QRegularExpression re(QStringLiteral("^#(\\d+)\\b"));
    const QRegularExpressionMatch m = re.match(label);
    return m.hasMatch() ? m.captured(1).toInt() : 0;
}

}  // namespace

void McpServer::trimForRole(const QString &name, const roleaccess::Caller &c, QString &text) const {
    if (!enforcingFor(c)) return;
    static const QStringList kTrimmed{"list_sessions", "list_windows", "list_subscriptions", "get_layout", "queue_text"};
    if (!kTrimmed.contains(name)) return;
    const hierarchy::Hierarchy &h = hierarchyStore()->hierarchy();
    auto uid = [this](int id) {
        const Session *s = m_sessions ? m_sessions->sessionById(id) : nullptr;
        return s ? s->uid() : QString();
    };
    auto sees = [&](int id) {
        return roleaccess::entryView(h, c, {uid(id)}).mode == roleaccess::EntryView::Mode::Full;
    };
    // Absender, die der Aufrufer nicht sehen darf, erscheinen ohne Kennung und Titel.
    // Eine Nummer ohne Sitzung (inzwischen geschlossen) bleibt ebenfalls ungenannt.
    auto senderShown = [&](const QString &label) {
        const int n = senderNumber(label);
        if (n <= 0) return label;
        const QString u = uid(n);
        return !u.isEmpty() && roleaccess::mayIdentify(h, c, u) ? label : QString();
    };
    const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8());
    QJsonDocument out = doc;
    if (name == QLatin1String("list_sessions") && doc.isArray()) {
        QJsonArray arr;
        for (const QJsonValue &v : doc.array()) {
            QJsonObject o = v.toObject();
            if (!sees(o.value("id").toInt())) continue;
            if (o.contains("queuedFrom")) {
                QJsonArray from;
                for (const QJsonValue &f : o.value("queuedFrom").toArray()) from.append(senderShown(f.toString()));
                o.insert("queuedFrom", from);
            }
            // Die Notiz zu einer zugestellten Nachricht nennt den Absender.
            const Session *s = m_sessions ? m_sessions->sessionById(o.value("id").toInt()) : nullptr;
            if (s && !s->lastNotificationSender().isEmpty()
                && senderShown(s->lastNotificationSender()).isEmpty())
                o.insert("lastNotification", QCoreApplication::translate("Session", "Nachricht zugestellt"));
            arr.append(o);
        }
        out = QJsonDocument(arr);
    } else if (name == QLatin1String("list_windows") && doc.isArray()) {
        QJsonArray arr;
        for (const QJsonValue &v : doc.array()) {
            QJsonObject o = v.toObject();
            QStringList named;
            QList<int> ids;
            for (const QJsonValue &x : o.value("sessionIds").toArray()) { ids << x.toInt(); named << uid(x.toInt()); }
            const roleaccess::EntryView ev = roleaccess::entryView(h, c, named);
            if (ev.mode == roleaccess::EntryView::Mode::Hidden) continue;
            if (ev.mode == roleaccess::EntryView::Mode::Trimmed) {
                QJsonArray shown;
                for (int id : ids) if (sees(id)) shown.append(id);
                o.insert("sessionIds", shown);
                o.insert("paneCount", shown.size());
                o.remove("title");   // folgt dem aktiven Pane, kann aus einer fremden Sitzung stammen
                o.insert("trimmed", true);
            }
            arr.append(o);
        }
        out = QJsonDocument(arr);
    } else if (name == QLatin1String("list_subscriptions") && doc.isArray()) {
        QJsonArray arr;
        for (const QJsonValue &v : doc.array()) {
            QJsonObject o = v.toObject();
            const int sub = o.value("subscriberSessionId").toInt();
            QStringList named{uid(sub)};
            for (const QJsonValue &x : o.value("sources").toArray()) named << uid(x.toInt());
            const roleaccess::EntryView ev = roleaccess::entryView(h, c, named);
            if (ev.mode == roleaccess::EntryView::Mode::Hidden) continue;
            if (ev.mode == roleaccess::EntryView::Mode::Trimmed) {
                QJsonArray shown;
                for (const QJsonValue &x : o.value("sources").toArray()) if (sees(x.toInt())) shown.append(x);
                o.insert("sources", shown);
                if (!sees(sub)) o.insert("subscriberSessionId", QJsonValue::Null);
                o.insert("trimmed", true);
            }
            arr.append(o);
        }
        out = QJsonDocument(arr);
    } else if (name == QLatin1String("get_layout") && doc.isObject()) {
        QJsonObject o = doc.object();
        QJsonArray list;
        for (const QJsonValue &v : o.value("sessions").toArray())
            if (sees(v.toObject().value("sessionId").toInt())) list.append(v);
        o.insert("sessions", list);
        out = QJsonDocument(o);
    } else if (name == QLatin1String("queue_text") && doc.isObject()) {
        QJsonObject o = doc.object();
        QJsonArray items;
        for (const QJsonValue &v : o.value("items").toArray()) {
            QJsonObject it = v.toObject();
            it.insert("from", senderShown(it.value("from").toString()));
            items.append(it);
        }
        if (o.contains("items")) o.insert("items", items);
        out = QJsonDocument(o);
    } else {
        return;   // keine JSON-Antwort (etwa ein Fehlertext): nichts zu kürzen
    }
    text = QString::fromUtf8(out.toJson(QJsonDocument::Compact));
}

namespace {

// Welche Werkzeuge anlegen, sagt die Regeltabelle (jede Prüfung „Sitzung anlegen“), damit ein neues
// anlegendes Werkzeug nicht übersehen wird.
bool createsSession(const QString &tool) {
    const std::optional<mcptoolroles::ToolRule> rule = mcptoolroles::ruleFor(tool);
    return rule && std::any_of(rule->checks.cbegin(), rule->checks.cend(), [](const mcptoolroles::Check &k) {
        return k.action == roleaccess::Action::CreateSession;
    });
}

}  // namespace

void McpServer::adoptCreatedSession(const QString &name, const roleaccess::Caller &c, bool &isError, QString &text) {
    HierarchyStore *st = hierarchyStore();
    if (!st || st->checkMode() == roleaudit::Mode::Off || !createsSession(name)) return;
    if (c.kind != roleaccess::Caller::Kind::Session) return;
    const std::optional<hierarchy::Membership> me = st->hierarchy().membershipOf(c.sessionUid);
    if (!me || me->role != hierarchy::Role::Coordinator || me->node.kind != hierarchy::NodeKind::Project) return;
    // Die Antwort nennt die neue Sitzung als Zahl (create_session, new_window,
    // connect_profile) bzw. als Objekt mit `sessionId` (split_pane).
    int id = text.trimmed().toInt();
    QJsonObject answer;
    if (id <= 0) {
        answer = QJsonDocument::fromJson(text.toUtf8()).object();
        id = answer.value("sessionId").toInt(0);
    }
    const Session *s = id > 0 ? m_sessions->sessionById(id) : nullptr;
    if (!s || s->uid().isEmpty() || st->hierarchy().membershipOf(s->uid())) return;
    QString why;
    if (st->setMembership(hierarchy::Membership{s->uid(), me->node, hierarchy::Role::Worker, {}}, &why)) return;
    if (st->checkMode() == roleaudit::Mode::Enforce) {
        // Lieber keine Sitzung als eine ohne Rolle: Sie wäre frei von jeder Einschränkung.
        const int row = m_sessions->rowForId(id);
        if (row >= 0) m_sessions->closeSession(row);
        isError = true;
        text = QString::fromUtf8(QJsonDocument(QJsonObject{
            {"error", "role-not-assigned"},
            {"message", tr("Die neue Sitzung ließ sich Ihrem Projekt nicht als Worker zuordnen und wurde wieder geschlossen: %1").arg(why)}})
                                     .toJson(QJsonDocument::Compact));
        return;
    }
    const QString note = tr("Die Sitzung ist offen, hat aber keine Rolle: %1").arg(why);
    if (answer.isEmpty()) {
        text = QString::number(id) + QLatin1Char('\n') + note;
    } else {
        answer.insert("roleNotAssigned", note);
        text = QString::fromUtf8(QJsonDocument(answer).toJson(QJsonDocument::Compact));
    }
}

QList<AgentEventHub::Event> McpServer::visibleEventsFor(int subscriberSessionId, quint64 afterSeq) const {
    QList<AgentEventHub::Event> evs = AgentEventHub::instance()->eventsFor(subscriberSessionId, afterSeq);
    const Session *sub = m_sessions ? m_sessions->sessionById(subscriberSessionId) : nullptr;
    if (!sub || sub->uid().isEmpty()) return evs;
    const roleaccess::Caller c = roleaccess::Caller::session(sub->uid());
    if (!enforcingFor(c)) return evs;
    // Je Ereignis beim Ausliefern: Ein Abo sieht, was seine Rolle heute sieht.
    // D7: Ist die Quelle inzwischen geschlossen (und ihre Zugehörigkeit damit gelöscht), zählt
    // ihr Platz beim Entstehen; vorher fiel ein solches Ereignis weg.
    const hierarchy::Hierarchy &h = hierarchyStore()->hierarchy();
    std::optional<hierarchy::Hierarchy> withGone;   // nur bei Bedarf, einmal je Aufruf
    evs.erase(std::remove_if(evs.begin(), evs.end(), [&](const AgentEventHub::Event &e) {
                  const Session *src = m_sessions->sessionById(e.sourceSessionId);
                  const QString uid = !e.sourceUid.isEmpty() ? e.sourceUid : src ? src->uid() : QString();
                  if (uid.isEmpty()) return true;
                  if (h.membershipOf(uid) || src || !e.sourcePlace)
                      return !roleaccess::decide(h, c, roleaccess::Action::View,
                                                 roleaccess::Target::session(uid)).allowed;
                  // Je EREIGNIS sein Platz: Die Quelle kann zwischen zweien gewechselt haben (E2).
                  if (!withGone) withGone = h;
                  // Grenze (G6): Passt der Platz nicht mehr in die Kopie (Zahl der Mitglieder, Größe),
                  // bleibt das Ereignis ungeurteilt und damit verborgen. Die sichere Seite.
                  if (!withGone->setMembership(*e.sourcePlace)) return true;
                  return !roleaccess::decide(*withGone, c, roleaccess::Action::View,
                                             roleaccess::Target::session(uid)).allowed;
              }),
              evs.end());
    return evs;
}

// --- Rollenbrief (QTMUX-167, Stufe 2, Tranche 5) -----------------------------------

bool McpServer::briefsPossible() const {
    const HierarchyStore *st = hierarchyStore();
    return st && m_sessions && st->hierarchy().hasMemberships();
}

int McpServer::liveSessionNumber(const QString &uid) const {
    if (!m_sessions || uid.isEmpty()) return -1;
    for (Session *x : m_sessions->sessions())
        if (x->uid() == uid) return x->id();
    return -1;
}

TaskBookStore *McpServer::taskStore() const {
    return m_taskStoreForTest ? m_taskStoreForTest : TaskBookStore::instance();
}

void McpServer::callTaskTool(const QString &name, const QJsonObject &args, bool &isError, QString &text) {
    using namespace taskbook;
    auto compact = [](const auto &v) { return QString::fromUtf8(QJsonDocument(v).toJson(QJsonDocument::Compact)); };
    // Sprachfreier Schlüssel plus Text in der Sprache der App (Form wie die Ablehnungen von Teil 5).
    auto deny = [&](Reason r, const QString &message = {}) {
        isError = true;
        text = compact(QJsonObject{{"error", "task-denied"}, {"reason", reasonKey(r)},
                                   {"message", message.isEmpty() ? reasonText(r) : message}});
    };
    auto badArg = [&](const QString &msg) {
        isError = true;
        text = compact(QJsonObject{{"error", "bad-argument"}, {"message", msg}});
    };
    HierarchyStore *hs = hierarchyStore();
    TaskBookStore *ts = taskStore();
    if (!hs || !ts) {
        isError = true;
        text = compact(QJsonObject{{"error", "no-task-book"}, {"message", QStringLiteral("Kein Auftragsbuch verbunden.")}});
        return;
    }
    const Hierarchy &h = hs->hierarchy();
    const Caller c = roleCaller(args);
    const NumberOf num = [this](const QString &u) { return liveSessionNumber(u); };
    watchTasks();   // stellt die Benachrichtigungen zu (Signal der Ablage)
    auto reply = [&](const Result &r) {
        if (!r.ok) { deny(r.reason, r.message()); return; }
        const Task *t = ts->book().find(r.task.ref);
        QJsonObject o = withUndelivered(ts->book().taskJson(h, t ? *t : r.task, num, &c),
                                        c, r.task.ref);
        // Sicherheitsprüfung zu D4: an der Grenze ohne Befund bzw. Begründung angenommen.
        if (r.textDropped) o.insert("textDropped", true);
        if (r.traceDropped) o.insert("traceDropped", true);
        text = compact(o);
    };

    if (name == QLatin1String("list_tasks")) {
        // D4: begrenzt und blätternd; {tasks, total, offset, next?}.
        int limit = kListTasksDefault;
        int offset = 0;
        if (args.contains("limit")) {
            const QJsonValue v = args.value("limit");
            if (!v.isDouble() || v.toDouble() != double(v.toInt()) || v.toInt() < 1 || v.toInt() > kListTasksMax) {
                badArg(QStringLiteral("limit muss eine ganze Zahl von 1 bis %1 sein.").arg(kListTasksMax));
                return;
            }
            limit = v.toInt();
        }
        if (args.contains("offset")) {
            const QJsonValue v = args.value("offset");
            if (!v.isDouble() || v.toDouble() != double(v.toInt()) || v.toInt() < 0) {
                badArg(QStringLiteral("offset muss eine ganze Zahl ab 0 sein."));
                return;
            }
            offset = v.toInt();
        }
        const QList<Task> all = ts->book().visibleTo(h, c, args.value("all").toBool(false));
        QJsonArray arr;
        for (qsizetype i = offset; i < all.size() && arr.size() < limit; ++i)
            arr.append(withUndelivered(ts->book().taskJson(h, all.at(i), num, &c),
                                       c, all.at(i).ref));
        QJsonObject page{{"tasks", arr}, {"total", int(all.size())}, {"offset", offset}};
        if (offset + arr.size() < all.size()) page.insert("next", int(offset + arr.size()));
        text = compact(page);
        return;
    }
    if (name == QLatin1String("task_assign")) {
        const Session *to = m_sessions->sessionById(args.value("to").toInt(0));
        // Zuerst, ob der Aufrufer an diesen Empfänger vergeben darf, mit derselben Regel auch für
        // eine Sitzung, die es nicht gibt: Sonst verriete ein anderer Grund (der Rolle, von
        // `partOf`), ob eine verborgene Sitzung existiert (D2).
        Task probe;
        if (to) probe.recipientUid = to->uid();
        if (const Reason why = whoMay(h, c, Op::Assign, probe); why != Reason::None) { deny(why); return; }
        if (!to) { deny(Reason::RecipientNotAllowed); return; }   // nur zur Sicherheit: whoMay lehnt ohne Empfänger immer ab
        // „Gehört zu“ (Stufe 5): Kennung eines Familien-Auftrags, nur unter den sichtbaren.
        std::optional<TaskRef> partOf;
        if (const QString po = args.value("partOf").toString(); !po.isEmpty()) {
            QList<TaskRef> hits;
            for (const TaskRef &r : ts->book().byLabel(po)) {
                const Task *t = ts->book().find(r);
                if (t && isFamilyTask(*t) && mayView(h, c, *t)) hits << r;
            }
            if (hits.size() > 1) { deny(Reason::Ambiguous); return; }
            if (hits.isEmpty()) { deny(Reason::PartOfNotAllowed); return; }
            partOf = hits.first();
        }
        reply(ts->assign(h, c, to->uid(), args.value("title").toString(), args.value("pointer").toString(), num,
                         partOf));
        return;
    }

    // Auftrag aus der Kennung, nur unter den sichtbaren (eine fremde Kennung verrät nichts).
    QList<TaskRef> refs;
    const QString node = args.value("node").toString();
    for (const TaskRef &r : ts->book().byLabel(args.value("task").toString())) {
        const Task *t = ts->book().find(r);
        if (!t || !mayView(h, c, *t)) continue;
        if (!node.isEmpty() && nodeKey(r.node) != node) continue;
        refs << r;
    }
    if (refs.isEmpty()) { deny(c.kind == Caller::Kind::Unrecognized ? Reason::NoIdentity : Reason::UnknownTask); return; }
    if (refs.size() > 1) { deny(Reason::Ambiguous); return; }

    OpArgs a;
    a.commit = args.value("commit").toString();
    a.branch = args.value("branch").toString();
    a.text = args.value("text").toString();
    if (const QJsonValue sv = args.value("shipment"); !sv.isUndefined() && !sv.isNull()) {
        const std::optional<Shipment::Kind> kind = shipmentFromKey(sv.toObject().value("kind").toString());
        if (!kind) { deny(Reason::ShipmentBad); return; }
        a.shipment = Shipment{*kind, sv.toObject().value("target").toString()};
    }
    Op op;
    if (name == QLatin1String("task_report")) {
        const QString st = args.value("state").toString();
        if (a.shipment && !st.isEmpty() && st != QLatin1String("in-review")) {
            badArg(QStringLiteral("shipment geht nur mit state in-review oder ganz ohne state."));
            return;
        }
        if (st.isEmpty() && a.shipment) op = Op::DescribeShipment;
        else if (st == QLatin1String("in-progress")) op = Op::Start;
        else if (st == QLatin1String("in-review")) op = Op::Submit;
        else if (st == QLatin1String("released")) op = Op::MarkReleased;
        else if (st == QLatin1String("withdrawn")) op = Op::Withdraw;
        else { badArg(QStringLiteral("state muss in-progress, in-review, released oder withdrawn sein; nur mit shipment darf er fehlen.")); return; }
    } else if (name == QLatin1String("task_verdict")) {
        op = Op::Verdict;
        a.gate = args.value("gate").toString();
        const QString v = args.value("verdict").toString();
        if (v == QLatin1String("passed")) a.verdict = Verdict::Passed;
        else if (v == QLatin1String("flagged")) a.verdict = Verdict::Flagged;
        else { badArg(QStringLiteral("verdict muss passed oder flagged sein.")); return; }
        a.text = args.value("finding").toString();
        if (args.contains("submission")) {
            const QJsonValue sv = args.value("submission");
            if (!sv.isDouble() || sv.toDouble() != double(sv.toInt()) || sv.toInt() < 1) {
                badArg(QStringLiteral("submission muss eine ganze Zahl ab 1 sein."));
                return;
            }
            a.submission = sv.toInt();
        }
    } else if (name == QLatin1String("task_request_exception")) {
        op = Op::RequestException;
        a.gate = args.value("gate").toString();
        a.text = args.value("reason").toString();
    } else if (name == QLatin1String("task_release")) {
        const QString act = args.value("action").toString();
        if (act == QLatin1String("approve")) op = Op::ApproveRelease;
        else if (act == QLatin1String("send-back")) op = Op::SendBack;
        else { badArg(QStringLiteral("action muss approve oder send-back sein.")); return; }
    } else {
        badArg(QStringLiteral("Unbekanntes Werkzeug des Auftragsbuchs."));
        return;
    }
    reply(ts->apply(h, c, refs.first(), op, a, num));
}

static const QString &taskNoticeHint() {
    static const QString kHint = QStringLiteral(
        "[Zugestellt von QTmux selbst (Auftragsbuch), nicht von einer Sitzung. Melden Sie mit den "
        "Werkzeugen task_report, task_verdict und task_release; nicht per SendMessage antworten.]");
    return kHint;
}

static QString noticeTaskKey(const taskbook::TaskRef &ref) { return Delivery::taskKey(ref); }

Delivery &McpServer::delivery() {
    TaskBookStore *ts = taskStore();
    return ts ? ts->delivery() : m_noDelivery;
}

bool McpServer::noticeStillValid(const QString &uid, const taskbook::Notice &n) const {
    const TaskBookStore *ts = taskStore();
    const HierarchyStore *hs = hierarchyStore();
    if (!ts || !hs) return true;
    if (n.final) return true;   // H1, J2: geht immer hinaus, notfalls ohne Kennung (`deliverNoticeNow`)
    const taskbook::Task *t = ts->book().find(n.ref);
    return t && taskbook::mayView(hs->hierarchy(), roleaccess::Caller::session(uid), *t);
}

bool McpServer::deliverNoticeNow(Session *s, const QString &uid, const taskbook::Notice &n) {
    if (!noticeStillValid(uid, n)) {
        // G4: Auch eine verworfene zählt; bekommt der Empfänger den Auftrag wieder zu sehen, erfährt
        // er dort, dass etwas fehlte.
        noteDroppedNotice(uid, n.ref);
        if (m_taskNoticeDeliveredForTest) m_taskNoticeDeliveredForTest(uid, n.kind, QStringLiteral("discarded"));
        return true;
    }
    // H6: Eine Notiz nennt nur ihr eigenes Ereignis. Ging davor etwas verloren, sagt sie das dazu;
    // erst damit (oder mit einer eigenen Abfrage, `withUndelivered`) fällt der Zähler.
    QString text = n.text;
    bool named = true;
    if (n.final) {
        // J2: Seit dem Ende kann der Empfänger seinen Platz verlassen haben.
        const TaskBookStore *ts = taskStore();
        const HierarchyStore *hs = hierarchyStore();
        const taskbook::Task *t = ts ? ts->book().find(n.ref) : nullptr;
        if (hs)
            named = t ? taskbook::mayView(hs->hierarchy(), roleaccess::Caller::session(uid), *t)
                      : taskbook::endNoticeMayName(hs->hierarchy(), n);   // M4
        if (!named) text = taskbook::neutralEndText();
    }
    // Die Prüfanweisung kommt erst jetzt dazu: Es zählt die heutige, und nur, solange der Schritt an der
    // Reihe ist und der Empfänger über ihn urteilen darf.
    QString block;
    if (!n.gate.isEmpty())
        if (const TaskBookStore *ts = taskStore(); const HierarchyStore *hs = ts ? hierarchyStore() : nullptr)
            if (const taskbook::Task *t = ts->book().find(n.ref);
                t && !taskbook::waitsFor(hs->hierarchy(), *t, n.gate)
                && taskbook::gateJudges(hs->hierarchy(), *t, n.gate).contains(uid))
                block = taskbook::checkRequestBlock(hs->hierarchy(), *t, n.gate);
    if (const int lost = named ? delivery().lost.value(noticeTaskKey(n.ref)).value(uid) : 0; lost > 0)
        text += QLatin1Char(' ')
                + tr("Davor gingen Meldungen zu diesem Auftrag verloren (%1); den Stand nennt list_tasks.").arg(lost);
    if (!block.isEmpty()) text += QLatin1Char('\n') + block;
    const SystemDelivery d = deliverFromQtmux(s, text, taskNoticeHint(), m_briefInboxTimeoutMs);
    if (!d.ok && d.detail != QLatin1String("too-long")) return false;
    // E6: Eine zu lange Notiz kommt nie an: gezählt.
    if (d.ok && named) forgetDroppedNotices(uid, n.ref);
    else if (!d.ok) noteDroppedNotice(uid, n.ref);
    if (m_taskNoticeDeliveredForTest) m_taskNoticeDeliveredForTest(uid, n.kind, d.ok ? d.via : d.detail);
    return true;
}

void McpServer::evictGoneNoticeRecipients() {
    const HierarchyStore *hs = hierarchyStore();
    for (auto it = delivery().pending.begin(); it != delivery().pending.end();) {
        const bool gone = liveSessionNumber(it.key()) <= 0 && (!hs || !hs->hierarchy().membershipOf(it.key()));
        if (gone)
            for (const taskbook::Notice &n : std::as_const(*it)) noteDroppedNotice(it.key(), n.ref);   // G4
        it = gone ? delivery().pending.erase(it) : std::next(it);
    }
}

void McpServer::noteDroppedNotice(const QString &uid, const taskbook::TaskRef &ref) {
    const TaskBookStore *ts = taskStore();
    if (!ts) return;
    // Auch zu einem Auftrag, der schon aus dem Buch gefallen ist (J6): `whoami.lostNotices`. Wird es
    // zu viel, weichen solche zuerst.
    if (delivery().lost.size() >= Delivery::kMaxTasks && !delivery().lost.contains(noticeTaskKey(ref))) {
        QSet<QString> known;
        for (const taskbook::Task &t : ts->book().tasks()) known.insert(noticeTaskKey(t.ref));
        delivery().lost.removeIf([&](const auto &it) { return !known.contains(it.key()); });
    }
    QHash<QString, int> &perUid = delivery().lost[noticeTaskKey(ref)];
    // Jeder Empfänger zählt für sich (G5: nie einem anderen angerechnet). Begrenzt durch den Aufbau:
    // Wer weder läuft noch dort steht, fällt heraus, sobald es mehr werden, als er fassen kann.
    if (!perUid.contains(uid) && perUid.size() >= hierarchy::limits::kMaxMembers) {
        const HierarchyStore *hs = hierarchyStore();
        perUid.removeIf([&](const auto &it) {
            return liveSessionNumber(it.key()) <= 0 && (!hs || !hs->hierarchy().membershipOf(it.key()));
        });
    }
    ++perUid[uid];
}

void McpServer::forgetDroppedNotices(const QString &uid, const taskbook::TaskRef &ref) {
    const auto it = delivery().lost.find(noticeTaskKey(ref));
    if (it == delivery().lost.end()) return;
    if (!it->remove(uid)) return;
    if (it->isEmpty()) delivery().lost.erase(it);
    if (TaskBookStore *ts = taskStore()) ts->deliveryChanged();
}

void McpServer::deliverTaskNotices(const QList<taskbook::Notice> &notices) {
    QStringList touched;
    QElapsedTimer clock;
    clock.start();
    for (const taskbook::Notice &n : notices) {
        if (m_taskNoticeSinkForTest) m_taskNoticeSinkForTest(n.toUid, n.kind, n.text);
        if (n.toUid.isEmpty()) continue;
        if (!delivery().pending.contains(n.toUid)) {
            // Nichts wartet davor: gleich zustellen (solange der Lauf in seiner Frist ist). Eine
            // volle Vormerkliste verdrängt so nie eine zustellbare Notiz.
            const int id = liveSessionNumber(n.toUid);
            Session *s = id > 0 && m_sessions ? m_sessions->sessionById(id) : nullptr;
            if (s && clock.elapsed() < m_briefRunBudgetMs && deliverNoticeNow(s, n.toUid, n)) continue;
            if (delivery().pending.size() >= Delivery::kMaxRecipients) evictGoneNoticeRecipients();
            if (delivery().pending.size() >= Delivery::kMaxRecipients) {
                // Begrenzt; was herausfällt, wird am Auftrag gezählt (`undeliveredNotices.dropped`).
                noteDroppedNotice(n.toUid, n.ref);
                continue;
            }
        }
        QList<taskbook::Notice> &q = delivery().pending[n.toUid];
        q.append(n);
        while (q.size() > Delivery::kMaxPerRecipient) {
            const taskbook::TaskRef gone = q.takeFirst().ref;
            noteDroppedNotice(n.toUid, gone);
        }
        if (!touched.contains(n.toUid)) touched << n.toUid;
    }
    flushTaskNotices(touched);
    if (TaskBookStore *ts = taskStore()) ts->deliveryChanged();
}

void McpServer::flushTaskNotices(const QStringList &uidsIn) {
    if (!m_sessions) return;
    const auto saved = qScopeGuard([this] {
        if (TaskBookStore *ts = taskStore()) ts->deliveryChanged();
    });
    QStringList uids = uidsIn;
    for (const QString &u : std::exchange(m_noticeRetry, {}))
        if (!uids.contains(u)) uids << u;
    QElapsedTimer clock;
    clock.start();
    bool any = false;
    for (int i = 0; i < uids.size(); ++i) {
        const QString &uid = uids.at(i);
        auto it = delivery().pending.find(uid);
        if (it == delivery().pending.end()) continue;
        const int id = liveSessionNumber(uid);
        Session *s = id > 0 ? m_sessions->sessionById(id) : nullptr;
        if (!s) continue;   // läuft nicht: bleibt vorgemerkt bis zum nächsten Anlass
        while (!it->isEmpty()) {
            // Wie beim Rollenbrief: ein Lauf hält die Ereignisschleife nur so lange auf.
            if (any && clock.elapsed() >= m_briefRunBudgetMs) {
                for (int j = i; j < uids.size(); ++j) m_noticeRetry.insert(uids.at(j));
                if (!m_noticeTimer) {
                    m_noticeTimer = new QTimer(this);
                    m_noticeTimer->setSingleShot(true);
                    connect(m_noticeTimer, &QTimer::timeout, this, [this] { flushTaskNotices({}); });
                }
                m_noticeTimer->start(0);
                return;
            }
            any = true;
            if (!deliverNoticeNow(s, uid, it->first())) break;   // Rest bleibt, Reihenfolge auch
            it->removeFirst();
        }
        if (it->isEmpty()) delivery().pending.erase(it);
    }
}

void McpServer::scheduleNoticeFlush(int sessionId) {
    if (delivery().pending.isEmpty() || sessionId <= 0 || !m_sessions) return;
    const Session *s = m_sessions->sessionById(sessionId);
    if (!s || !delivery().pending.contains(s->uid())) return;
    const QString uid = s->uid();
    // Nach der Antwort an den Client: Der neue Posteingang oder die Verbindung steht dann.
    QTimer::singleShot(0, this, [this, uid] { flushTaskNotices({uid}); });
}

QJsonObject McpServer::withUndelivered(QJsonObject o, const roleaccess::Caller &viewer, const taskbook::TaskRef &ref) {
    if (viewer.kind != roleaccess::Caller::Kind::Session) return o;
    const QString viewerUid = viewer.sessionUid;
    QJsonArray kinds;
    for (const taskbook::Notice &n : delivery().pending.value(viewerUid))
        if (n.ref == ref) kinds.append(n.kind);
    const int dropped = delivery().lost.value(noticeTaskKey(ref)).value(viewerUid);
    if (kinds.isEmpty() && dropped == 0) return o;
    QJsonObject u{{"kinds", kinds}};
    if (dropped > 0) u.insert("dropped", dropped);
    // Der Fragende liest hier den ganzen Stand des Auftrags; nachzuholen bleibt nichts (H6). Nur, wenn
    // er es wirklich ist (J3): Wer die Sitzung nur nennt, liest und ändert nichts.
    if (viewer.source != roleaccess::Caller::Source::Claimed) forgetDroppedNotices(viewerUid, ref);
    o.insert("undeliveredNotices", u);
    return o;
}

int McpServer::takeLostWithoutTask(const roleaccess::Caller &viewer) {
    TaskBookStore *ts = taskStore();
    if (!ts || viewer.kind != roleaccess::Caller::Kind::Session || ts->delivery().lost.isEmpty()) return 0;
    QSet<QString> known;
    for (const taskbook::Task &t : ts->book().tasks()) known.insert(noticeTaskKey(t.ref));
    int n = 0;
    QStringList read;
    for (auto it = ts->delivery().lost.cbegin(); it != ts->delivery().lost.cend(); ++it)
        if (!known.contains(it.key()) && it->contains(viewer.sessionUid)) {
            n += it->value(viewer.sessionUid);
            read << it.key();
        }
    if (read.isEmpty() || viewer.source == roleaccess::Caller::Source::Claimed) return n;   // J3
    for (const QString &task : std::as_const(read)) {
        QHash<QString, int> &per = ts->delivery().lost[task];
        per.remove(viewer.sessionUid);
        if (per.isEmpty()) ts->delivery().lost.remove(task);
    }
    ts->deliveryChanged();
    return n;
}

QString McpServer::roleBriefFor(int sessionId) const {
    if (sessionId <= 0 || !briefsPossible()) return {};
    const Session *s = m_sessions->sessionById(sessionId);
    if (!s) return {};
    return rolebrief::briefFor(hierarchyStore()->hierarchy(), s->uid(),
                               [this](const QString &uid) { return liveSessionNumber(uid); }, hierarchyStore()->checkMode());
}

void McpServer::noteBriefHandedOver(int sessionId, rolebrief::Way way, const QString &brief,
                                    const QString &via) {
    if (brief.isEmpty() || !m_sessions) return;
    HierarchyStore *st = hierarchyStore();
    const Session *s = m_sessions->sessionById(sessionId);
    if (st && s) st->noteBrief(s->uid(), way, true, brief, via);
}

void McpServer::sendRoleBrief(QTcpSocket *sock, const QString &agentIdIn) {
    QString body;
    if (briefsPossible()) {
        const int caller = callerFor(sock).sessionId;
        const QString brief = roleBriefFor(caller);
        if (!brief.isEmpty()) {
            // Der Hook nennt seinen Agenten im Pfad; sonst der erkannte Agent der Sitzung.
            QString agentId = agentIdIn;
            if (agentId.isEmpty())
                if (const Session *s = m_sessions->sessionById(caller)) agentId = s->agentId();
            body = AgentRegistry::startContextFor(agentId, brief);
            if (!body.isEmpty())
                noteBriefHandedOver(caller, rolebrief::Way::SessionStart, brief, QStringLiteral("hook"));
        }
    }
    const QByteArray bytes = body.toUtf8();
    QByteArray resp = bytes.isEmpty() ? QByteArray("HTTP/1.1 204 No Content\r\n")
                                      : QByteArray("HTTP/1.1 200 OK\r\n");
    if (!bytes.isEmpty()) resp += "Content-Type: text/plain; charset=utf-8\r\n";
    resp += "Content-Length: " + QByteArray::number(bytes.size()) + "\r\nConnection: close\r\n\r\n";
    resp += bytes;
    sock->write(resp);
    sock->flush();
    sock->disconnectFromHost();
}

void McpServer::watchTasks() {
    TaskBookStore *ts = taskStore();
    if (!ts || ts == m_watchedTasks) return;
    if (m_watchedTasks) disconnect(m_watchedTasks, nullptr, this, nullptr);
    m_watchedTasks = ts;
    connect(ts, &TaskBookStore::noticesRaised, this, &McpServer::deliverTaskNotices);
}

void McpServer::watchHierarchy() {
    HierarchyStore *st = hierarchyStore();
    if (!st || st == m_watchedStore) return;
    if (m_watchedStore) disconnect(m_watchedStore, nullptr, this, nullptr);
    m_watchedStore = st;
    // Ausgangspunkt ist der Stand beim Anschließen: Ein Start von QTmux schickt niemandem
    // eine Nachricht (die Agenten bekommen ihren Brief beim Verbinden).
    m_briefBaseline = st->hierarchy();
    connect(st, &HierarchyStore::changed, this, &McpServer::onHierarchyChanged);
    if (!m_briefTimer) {
        m_briefTimer = new QTimer(this);
        m_briefTimer->setSingleShot(true);
        connect(m_briefTimer, &QTimer::timeout, this, &McpServer::deliverBriefChanges);
    }
}

void McpServer::onHierarchyChanged() {
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_briefFirstChange < 0) m_briefFirstChange = now;
    m_briefLastChange = now;
    // N3: Kam die Änderung aus einem Werkzeugaufruf, ist der Aufrufer ihr Auslöser.
    if (m_toolCallDepth > 0 && m_sessions && m_callerSessionId > 0)
        if (const Session *s = m_sessions->sessionById(m_callerSessionId)) m_briefTriggers.insert(s->uid());
    const qint64 at = m_briefThrottle.fireAt(m_briefFirstChange, m_briefLastChange);
    m_briefTimer->start(int(qBound<qint64>(0, at - now, m_briefThrottle.maxWaitMs)));
}

void McpServer::deliverBriefChanges() {
    m_briefFirstChange = m_briefLastChange = -1;
    HierarchyStore *st = m_watchedStore;
    if (!st) return;
    const hierarchy::Hierarchy before = m_briefBaseline;
    const hierarchy::Hierarchy after = st->hierarchy();
    m_briefBaseline = after;
    const QSet<QString> triggers = std::exchange(m_briefTriggers, {});
    if (!m_sessions) return;
    const auto number = [this](const QString &uid) { return liveSessionNumber(uid); };
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();

    // Neue Anlässe zu den liegen gebliebenen (N4): je Sitzung einer, Anlässe vereinigt, der
    // ältere Stand „vorher“ bleibt.
    QList<BriefJob> jobs = std::exchange(m_briefBacklog, {});
    for (const rolebrief::Change &c : rolebrief::changesBetween(before, after)) {
        if (!rolebrief::needsFullBrief(c.kinds)) {
            // N3: nur das Team. Eine kurze Zeile, länger gebündelt, nicht an den Auslöser.
            if (triggers.contains(c.sessionUid)) continue;
            if (!m_teamBefore.contains(c.sessionUid)) m_teamBefore.insert(c.sessionUid, before);
            if (m_teamFirstChange < 0) m_teamFirstChange = nowMs;
            m_teamLastChange = nowMs;
            continue;
        }
        m_teamBefore.remove(c.sessionUid);   // der volle Brief nennt das Team mit
        auto it = std::find_if(jobs.begin(), jobs.end(), [&](const BriefJob &j) { return j.uid == c.sessionUid; });
        if (it != jobs.end()) it->kinds |= c.kinds;
        else jobs.append(BriefJob{c.sessionUid, c.kinds, rolebrief::factsFor(before, c.sessionUid, number)});
    }
    if (m_teamFirstChange >= 0) {
        if (!m_teamTimer) {
            m_teamTimer = new QTimer(this);
            m_teamTimer->setSingleShot(true);
            connect(m_teamTimer, &QTimer::timeout, this, &McpServer::deliverTeamNotices);
        }
        const qint64 at = m_teamThrottle.fireAt(m_teamFirstChange, m_teamLastChange);
        m_teamTimer->start(int(qBound<qint64>(0, at - nowMs, m_teamThrottle.maxWaitMs)));
    }

    QElapsedTimer clock;
    clock.start();
    for (int i = 0; i < jobs.size(); ++i) {
        // N4: Ein Lauf hält die Ereignisschleife höchstens etwa so lange auf; der Rest folgt.
        if (i > 0 && clock.elapsed() >= m_briefRunBudgetMs) {   // mindestens einer je Lauf
            m_briefBacklog = jobs.mid(i);
            m_briefTimer->start(0);
            return;
        }
        const BriefJob &j = jobs.at(i);
        const int id = liveSessionNumber(j.uid);
        Session *s = id > 0 ? m_sessions->sessionById(id) : nullptr;
        if (!s) continue;                                   // läuft nicht: bekommt ihn beim Start
        if (st->takeExpectsStartBrief(j.uid)) continue;     // frisch angelegt: Weg 1 und 2
        const rolebrief::Facts now = rolebrief::factsFor(after, j.uid, number, st->checkMode());
        // N5: Hat ein anderer Weg den jetzigen Stand schon übergeben (der Agent hat sich
        // inzwischen verbunden), keine zweite Nachricht. Eine entfallene Rolle meldet die
        // Nachricht immer.
        if (now.present && st->briefState(j.uid) == rolebrief::State::Reached) continue;
        const QString text = rolebrief::changeNotice(j.kinds, j.was, now);
        if (text.isEmpty()) continue;
        const SystemDelivery d = deliverFromQtmux(s, text, {}, m_briefInboxTimeoutMs);
        st->noteBrief(j.uid, rolebrief::Way::Message, d.ok, rolebrief::render(now), d.via, d.detail);
    }
}

void McpServer::deliverTeamNotices() {
    m_teamFirstChange = m_teamLastChange = -1;
    HierarchyStore *st = m_watchedStore;
    const QHash<QString, hierarchy::Hierarchy> pending = std::exchange(m_teamBefore, {});
    if (!st || !m_sessions) return;
    const hierarchy::Hierarchy after = st->hierarchy();
    const auto number = [this](const QString &uid) { return liveSessionNumber(uid); };
    QElapsedTimer clock;
    clock.start();
    for (auto it = pending.cbegin(); it != pending.cend(); ++it) {
        if (it != pending.cbegin() && clock.elapsed() >= m_briefRunBudgetMs) {
            // N4: Rest im nächsten Lauf, mit seinem alten Stand „vorher“.
            for (auto rest = it; rest != pending.cend(); ++rest)
                if (!m_teamBefore.contains(rest.key())) m_teamBefore.insert(rest.key(), rest.value());
            m_teamFirstChange = m_teamLastChange = QDateTime::currentMSecsSinceEpoch();
            m_teamTimer->start(0);
            return;
        }
        const int id = liveSessionNumber(it.key());
        Session *s = id > 0 ? m_sessions->sessionById(id) : nullptr;
        if (!s) continue;
        const QString text = rolebrief::teamNotice(it.value(), after, it.key(), number);
        if (text.isEmpty()) continue;
        // Der Zustellstand bleibt: Die Grundlage (`basisFor`) enthält das Team nicht (N9).
        deliverFromQtmux(s, text, {}, m_briefInboxTimeoutMs);
    }
}

McpServer::SystemDelivery McpServer::deliverFromQtmux(Session *target, const QString &body,
                                                      const QString &hintIn, int inboxTimeoutMs) {
    SystemDelivery out;
    static const QString kFrom = QStringLiteral("QTmux");
    const QString hint = !hintIn.isEmpty() ? hintIn : QStringLiteral(
        "[Zugestellt von QTmux selbst (Rollenbrief), nicht von einer Sitzung. Keine Antwort "
        "nötig; nicht per SendMessage antworten.]");
    const int targetId = target->id();
    if (body.toUtf8().size() > agentinbox::kMaxTextBytes) {
        out.detail = QStringLiteral("too-long");
        return out;
    }
    // (1) Ein lebender Posteingangs-Task, und nichts wartet davor (Reihenfolge). J3: nur einer, dessen
    // Prozess QTmux der Sitzung zuordnet; ein nur per `sessionId` genannter (aus dem Netz) gilt nicht
    // als zugestellt. Der Sitzungs-Socket prüft seine Gegenstelle selbst.
    const QString live = m_taskStore.liveInboxOf(targetId);
    const TaskStore::Task *inbox = m_taskStore.find(live);
    if (inbox && inbox->bound && !m_taskStore.hasBuffered(targetId)) {
        const QString taskText = QStringLiteral("Nachricht von QTmux:\n\n") + body + QStringLiteral("\n\n") + hint;
        const QString msgId = m_taskStore.recordMessage(0, targetId, taskText, body, kFrom);
        if (const TaskStore::Message *m = m_taskStore.message(msgId)) {
            completeInbox(live, {*m});
            out.ok = true;
            out.via = QStringLiteral("task");
            return out;
        }
    }
    // (2) Der gemeldete Sitzungs-Socket, an das Objekt gebunden wie bei send_message.
    if (target->hasAgentInbox()) {
        const QByteArray frame = agentinbox::claudeCodeFrame(
            body + QStringLiteral("\n\n") + hint, kFrom, QUuid::createUuid().toString(QUuid::WithoutBraces));
        const qint64 shellPid = target->processId();
        const InboxDelivery d = deliverToInbox(target->agentInboxAddress(), frame, [shellPid](qint64 peerPid) {
            return shellPid > 0 && procinfo::ancestorPids(peerPid).contains(shellPid);
        }, inboxTimeoutMs);
        if (d.ok) {
            target->noteMessageDelivered(kFrom);
            out.ok = true;
            out.via = QStringLiteral("inbox");
            return out;
        }
        out.detail = QStringLiteral("inbox-failed");
        target->clearAgentInbox();
        return out;
    }
    // (3) Bewusst KEIN Rückfall in die Warteschlange: Der Brief ist kein getippter Text.
    out.detail = QStringLiteral("no-channel");
    return out;
}

McpServer::McpServer(QObject *parent)
    : QObject(parent), m_port(defaultPort()),
      m_bindAddress(mcpaccess::configuredBindText()) {
    // Auf neue Agenten-Ereignisse horchen → wartende Long-Polls wecken.
    connect(AgentEventHub::instance(), &AgentEventHub::eventPosted,
            this, &McpServer::onHubEvent);
    // D7: Kennung und Platz der Quelle beim Entstehen festhalten.
    AgentEventHub::instance()->setStamp(this, [this](AgentEventHub::Event &e) {
        const Session *src = m_sessions ? m_sessions->sessionById(e.sourceSessionId) : nullptr;
        if (!src || src->uid().isEmpty()) return;
        e.sourceUid = src->uid();
        if (const HierarchyStore *st = hierarchyStore()) e.sourcePlace = st->hierarchy().membershipOf(e.sourceUid);
    });
}
McpServer::~McpServer() {
    AgentEventHub::instance()->clearStamp(this);
    stop();
}

// QML-Handler eines *Requested-Signals meldet hierüber synchron sein Ergebnis
// (Layout-JSON, Session-ID oder Fehlermeldung) an den laufenden Tool-Aufruf zurück.
void McpServer::provideResult(bool ok, const QString &text) {
    m_bridgeSet = true;
    m_bridgeOk = ok;
    m_bridgeText = text;
}

bool McpServer::listening() const { return m_server && m_server->isListening(); }

void McpServer::setSessions(SessionModel *m) {
    if (m == m_sessions) return;
    m_sessions = m;
    watchHierarchy();   // Weg 3 des Rollenbriefs (Tranche 5)
    watchTasks();
    emit sessionsChanged();
}

void McpServer::setPort(int p) {
    if (p == m_port) return;
    m_port = p;
    // QTMUX-46: Der Port war als Einstellung `mcp/port` dokumentiert, aber nur lesend
    // implementiert (defaultPort()) — er ließ sich also nur per Hand in den
    // Einstellungen bzw. per QTMUX_MCP_PORT ändern. Wer ihn setzt, will ihn behalten,
    // deshalb hier schreiben. Der Konstruktor geht NICHT über setPort, ein reiner
    // Programmstart schreibt die Einstellung also nicht (Env-Wert bleibt flüchtig).
    QSettings().setValue(QStringLiteral("mcp/port"), p);
    emit portChanged();
}

void McpServer::reloadPort() {
    const int p = defaultPort();
    if (p == m_port) return;
    const bool wasListening = listening();
    if (wasListening) stop();
    m_port = p;
    emit portChanged();
    if (wasListening) start();
}

// --- Netzzugang (QTMUX-127) -------------------------------------------------

QString McpServer::effectiveBindAddress() const {
    return mcpaccess::resolveBind(mcpaccess::configuredBindText()).text();
}

bool McpServer::networkAccess() const {
    return !mcpaccess::resolveBind(mcpaccess::configuredBindText()).isLoopback();
}

bool McpServer::bindFromEnvironment() const {
    bool fromEnv = false;
    mcpaccess::configuredBindText(&fromEnv);
    return fromEnv;
}

void McpServer::setBindAddress(const QString &a) {
    const QString t = a.trimmed();
    if (t == m_bindAddress) return;
    m_bindAddress = t;
    QSettings().setValue(QStringLiteral("mcp/bindAddress"), t);
    emit bindChanged();
}

QString McpServer::token() const { return mcpaccess::resolveToken(); }

void McpServer::setToken(const QString &t) {
    const QString v = t.trimmed();
    if (v == QSettings().value(QStringLiteral("mcp/token"), QString()).toString()) return;
    QSettings().setValue(QStringLiteral("mcp/token"), v);
    emit tokenChanged();
}

bool McpServer::tokenFromEnvironment() const { return mcpaccess::tokenFromEnvironment(); }

QString McpServer::generateToken() {
    const QString t = mcpaccess::generateToken();
    setToken(t);
    return t;
}

void McpServer::setNetworkAccess(bool on) {
    if (on) {
        // Eine bereits eingetragene, konkrete Adresse (z. B. 192.168.0.10) NICHT
        // überschreiben — der Schalter soll nur den Normalfall „alle Schnittstellen"
        // herstellen, nicht eine bewusst engere Wahl aufheben.
        if (!networkAccess()) setBindAddress(QStringLiteral("0.0.0.0"));
        if (token().isEmpty()) generateToken();
    } else {
        setBindAddress(QStringLiteral("127.0.0.1"));
    }
}

void McpServer::reloadNetworkConfig() {
    const QString before = m_bindAddress;
    m_bindAddress = mcpaccess::configuredBindText();
    emit bindChanged();
    emit tokenChanged();
    if (before == m_bindAddress) return;
    if (listening()) { stop(); start(); }
}

bool McpServer::start() {
    if (listening()) return true;
    watchHierarchy();   // Weg 3 des Rollenbriefs; die Ablage kann nach setSessions entstehen
    watchTasks();
    if (!m_lastError.isEmpty()) { m_lastError.clear(); emit lastErrorChanged(); }

    // Zugriffsregeln VOR dem Binden auswerten (McpAccess.h): ungültige Adresse fällt
    // auf Loopback zurück, und ohne Token wird gar nicht erst ins Netz gebunden.
    mcpaccess::Bind bind = mcpaccess::defaultBind();
    if (!bind.error.isEmpty()) {
        qWarning().noquote() << "[MCP]" << bind.error;
        m_lastError = bind.error;
        emit lastErrorChanged();
    }
    QString tok = mcpaccess::resolveToken();
    if (mcpaccess::shouldAutoGenerateToken(bind, tok)) {
        tok = mcpaccess::generateToken();
        QSettings().setValue(QStringLiteral("mcp/token"), tok);
        emit tokenChanged();
        // Absichtlich OHNE das Token im Log: dort landet es in Systemprotokollen und
        // wandert in jedes Support-Paket. Die Oberfläche zeigt es an.
        qInfo("[MCP] Netzzugang aktiv, aber kein Token gesetzt — es wurde eines "
              "erzeugt (Einstellungen → Agenten → MCP-Server).");
    }
    const mcpaccess::StartCheck chk = mcpaccess::checkStart(bind, tok);
    if (!chk.allowed) {
        qWarning().noquote() << "[MCP]" << chk.reason;
        m_lastError = chk.reason;
        emit lastErrorChanged();
        emit listeningChanged();
        return false;
    }
    m_activeAuthRequired = chk.authRequired;
    m_activeToken = tok.toUtf8();

    if (!m_server) {
        m_server = new QTcpServer(this);
        connect(m_server, &QTcpServer::newConnection, this, [this]() {
            while (QTcpSocket *sock = m_server->nextPendingConnection()) {
                m_buffers.insert(sock, QByteArray());
                connect(sock, &QTcpSocket::readyRead, this, [this, sock]() { onReadyRead(sock); });
                connect(sock, &QTcpSocket::disconnected, this, [this, sock]() {
                    m_buffers.remove(sock);
                    m_requestTaken.remove(sock);
                    removePollsForSocket(sock);   // wartenden Long-Poll abräumen
                    sock->deleteLater();
                });
            }
        });
    }
    // Vorgabe ist localhost — das bleibt die Sicherheitsgrenze. Jede andere Adresse
    // ist ein bewusstes Opt-in und kommt nur mit Token bis hierher (checkStart oben).
    const bool ok = m_server->listen(bind.address, static_cast<quint16>(m_port));
    if (!ok) {
        m_lastError = tr("Port %1 auf %2 ließ sich nicht öffnen: %3")
                          .arg(m_port).arg(bind.text(), m_server->errorString());
        qWarning().noquote() << "[MCP]" << m_lastError;
        emit lastErrorChanged();
    } else if (m_activeAuthRequired) {
        qInfo().noquote() << "[MCP]" << tr("Erreichbar auf %1:%2 — Anfragen brauchen "
                                           "einen Authorization: Bearer <token>-Kopf.")
                                            .arg(bind.text()).arg(m_port);
    }
    emit listeningChanged();
    emit bindChanged();
    return ok;
}

void McpServer::stop() {
    if (m_server) {
        m_server->close();
        emit listeningChanged();
    }
}

void McpServer::onReadyRead(QTcpSocket *sock) {
    // 🔑 `buf` ist eine Referenz in m_buffers. sendHttpJson() trennt die Verbindung, und
    // bei einer lokalen Gegenstelle kann `disconnected` sofort feuern — der Handler
    // entfernt dann den Eintrag, die Referenz zeigt ins Leere. Darum NACH jedem Senden
    // den Puffer nicht mehr anfassen, sondern den Eintrag per Schlüssel entfernen
    // (QTMUX-162; die alten 401/413-Pfade schrieben genau so ins Freigegebene).
    // Regel: Eine Verbindung trägt genau eine Anfrage (Antwort mit Connection: close). Was
    // danach noch eintrifft, wird verworfen — sonst entstünden z. B. zwei Long-Polls auf
    // einem Socket, und das Aufräumen des einen verschöbe die Indizes des anderen.
    if (m_requestTaken.contains(sock)) { sock->readAll(); return; }
    QByteArray &buf = m_buffers[sock];
    buf += sock->readAll();

    // Kopfteil zerlegen und begrenzen (McpHttp.h). Unvollständig: weiter warten; ein
    // überlanger Kopfteil endet mit 431, statt weiter zu puffern (QTMUX-127/162).
    const mcphttp::HeadResult hr = mcphttp::parseHead(buf);
    if (hr.state == mcphttp::HeadState::Incomplete) return;
    if (hr.state == mcphttp::HeadState::Error) {
        m_buffers.remove(sock);
        sendHttpJson(sock, QJsonDocument(QJsonObject{{"error", QString::fromUtf8(hr.message)}})
                               .toJson(QJsonDocument::Compact),
                     hr.status);
        return;
    }
    const mcphttp::Head &head = hr.head;
    const bool isPost = head.method == "POST";

    // Token-Prüfung VOR allem anderen: Fehlt oder stimmt es nicht, wird der Rumpf
    // gar nicht erst angesehen. authorize() hat dann schon mit 401 geantwortet.
    if (!authorize(sock, head.rawHeader)) { m_buffers.remove(sock); return; }

    // Origin (Spezifikation 2026-07-28, „Security Warning“; gilt für BEIDE Fassungen):
    // Ein Browser schickt ihn bei jeder fremden Anfrage mit. Ein vorhandener Origin, der
    // nicht auf diesen Rechner zeigt, wird abgewiesen — Werkzeuge wie send_text sind
    // faktisch Befehlsausführung. Kommandozeilen-Clients schicken keinen.
    if (!mcphttp::originAllowed(head.value("origin"))) {
        m_buffers.remove(sock);
        sendHttpJson(sock, R"({"error":"forbidden","hinweis":"Origin nicht erlaubt."})", 403);
        return;
    }

    if (buf.size() - head.bodyStart < head.contentLength) return;  // Rumpf unvollständig
    const QByteArray body = buf.mid(head.bodyStart, head.contentLength);
    buf.clear();
    m_requestTaken.insert(sock);

    if (!isPost && (head.path == "/role-brief" || head.path.startsWith("/role-brief/"))) {
        // Weg 2 des Rollenbriefs (Tranche 5): Der Hook beim Gesprächsbeginn fragt hier und
        // schreibt die Antwort unverändert auf seine Standardausgabe. Der Aufrufer zählt nur,
        // wenn QTmux ihn über den Prozessbaum erkennt (kein `sessionId`, nichts zu behaupten).
        // Ohne Brief oder ohne Vorlage des Agenten: 204 ohne Rumpf, und der Hook schweigt
        // wie vorher.
        const QString agentId = QString::fromUtf8(head.path.mid(int(qstrlen("/role-brief/"))));
        sendRoleBrief(sock, agentId);
        return;
    }
    if (!isPost) {
        // 🔑 GET auf den MCP-Endpunkt ist bei MCP-Clients die Frage nach einem
        // Ereignisstrom. Mit 200 und JSON beantwortet, fragte Claude Code (2.1.332, alter
        // Weg) JEDE SEKUNDE erneut an, solange die Sitzung lief (gemessen 2026-11-26 am
        // Stand 1.10.1: 90 GETs in 90 s); mit 405 bleibt es bei einer Anfrage. Der
        // dokumentierte Status-Abruf liegt unter `/` und bleibt dort.
        if (mcphttp::isMcpPath(head.path) || mcphttp::acceptsEventStream(head.value("accept"))) {
            sendHttpJson(sock, R"({"error":"Method Not Allowed","hinweis":"MCP-Anfragen per POST."})",
                         405, "Allow: POST\r\n");
            return;
        }
        // Schlichter Status-Endpunkt (GET /) — dieselben Angaben wie das Tool
        // `get_server_info`, nur ohne MCP-Handshake. Das Token steht hier NICHT drin;
        // bei Netz-Bindung liegt ohnehin schon die 401-Prüfung davor.
        sendHttpJson(sock, QJsonDocument(serverInfo()).toJson(QJsonDocument::Compact));
        return;
    }

    // POST nur auf den MCP-Endpunkt und `/` (Owner-Entscheid 2026-11-26, QTMUX-162).
    if (!mcphttp::isPostPath(head.path)) {
        sendHttpJson(sock, R"({"error":"Not Found","hinweis":"MCP-Endpunkt ist /mcp."})", 404);
        return;
    }

    QJsonParseError perr{};
    const QJsonDocument doc = QJsonDocument::fromJson(body, &perr);
    const bool parsed = perr.error == QJsonParseError::NoError;

    // Fassung je Anfrage. Alles, was nicht ausdrücklich die neue Fassung spricht, nimmt
    // den alten Weg unverändert.
    const mcphttp::Era era = mcphttp::classify(head, doc, parsed);
    if (era.kind == mcphttp::Era::Reject) {
        sendHttpJson(sock, mcphttp::errorBody(era.id, era.code, era.message, era.data), era.httpStatus);
        return;
    }
    if (era.kind == mcphttp::Era::Modern) {
        handleModern(sock, doc.object());
        return;
    }

    if (doc.isObject()) {
        // Den verbindenden Agentenprozess seiner Session zuordnen — beim Handshake
        // UND bei Tool-Aufrufen (manche Clients halten/wechseln Verbindungen anders).
        const QString m = doc.object().value("method").toString();
        // Den verbindenden Agentenprozess seiner Session zuordnen (einmal pro Request):
        // markiert die Controller-Session (roter Tab) UND merkt die Caller-Session als
        // Fallback für post_event/subscribe_events ohne explizites sessionId-Argument.
        m_callerSessionId = -1;
        if (m == QLatin1String("initialize") || m == QLatin1String("tools/call")) {
            const CallerLookup who = callerFor(sock);
            if (m == QLatin1String("tools/call")) {
                const roleenforce::Verdict v =
                    judgeTrace(who, doc.object().value("params").toObject().value("name").toString());
                if (v.refused) {
                    sendHttpJson(sock, toolResponse(doc.object().value("id"),
                                                    QString::fromUtf8(QJsonDocument(v.toJson()).toJson(QJsonDocument::Compact)),
                                                    true, false));
                    return;
                }
            } else if (who.trace == Trace::Lost) {
                sendHttpJson(sock, QJsonDocument(roleenforce::untraceableCaller().toJson()).toJson(QJsonDocument::Compact), 403);
                return;
            }
            m_callerSessionId = who.sessionId;
            if (m_callerSessionId >= 0 && m_sessions)
                if (Session *s = m_sessions->sessionById(m_callerSessionId))
                    s->setMcpController(true);
        }
        // Long-Poll wait_for_events: aufgeschobene Antwort — VOR dem synchronen
        // handleRpc abzweigen, weil der Socket hier (anders als in callTool) greifbar ist
        // und offen bleiben muss, bis ein Ereignis vorliegt oder der Timeout greift.
        const QJsonObject reqObj = doc.object();
        if (m == QLatin1String("tools/call")) {
            const QJsonObject p = reqObj.value("params").toObject();
            if (p.value("name").toString() == QLatin1String("wait_for_events")) {
                // Abzweig vor callTool: Rechte-Regel hier (QTMUX-167); unter `enforce` kann sie
                // ablehnen (QTMUX-169, Teil 5).
                const roleenforce::Verdict v =
                    auditCall(QStringLiteral("wait_for_events"), p.value("arguments").toObject());
                if (v.refused) {
                    sendHttpJson(sock, toolResponse(reqObj.value("id"),
                                                    QString::fromUtf8(QJsonDocument(v.toJson()).toJson(QJsonDocument::Compact)),
                                                    true, false));
                    return;
                }
                beginLongPoll(sock, reqObj.value("id"), p.value("arguments").toObject());
                return;   // Antwort folgt asynchron (completePoll)
            }
        }
        bool isNotification = false;
        const QJsonObject resp = handleRpc(doc.object(), isNotification);
        if (isNotification) {
            sendHttpJson(sock, QByteArray(), 202);  // Notification: kein Body
        } else {
            sendHttpJson(sock, QJsonDocument(resp).toJson(QJsonDocument::Compact));
        }
    } else if (doc.isArray()) {  // JSON-RPC-Batch (nur alter Weg)
        // Regel: Jede Anfrage bestimmt ihren Aufrufer selbst — ein Stapel erbte sonst den
        // der vorigen Anfrage (fremder Absender bei send_message, fremde Auskunft bei
        // message_status).
        m_callerSessionId = -1;
        const CallerLookup who = callerFor(sock);
        m_callerSessionId = who.sessionId;
        if (m_callerSessionId >= 0 && m_sessions)
            if (Session *s = m_sessions->sessionById(m_callerSessionId)) s->setMcpController(true);
        QJsonArray out;
        for (const QJsonValue &v : doc.array()) {
            const QJsonObject call = v.toObject();
            if (call.value("method").toString() == QLatin1String("tools/call")) {
                const roleenforce::Verdict no = judgeTrace(who, call.value("params").toObject().value("name").toString());
                if (no.refused) {
                    if (call.contains("id"))
                        out.append(QJsonDocument::fromJson(
                                       toolResponse(call.value("id"),
                                                    QString::fromUtf8(QJsonDocument(no.toJson()).toJson(QJsonDocument::Compact)),
                                                    true, false)).object());
                    continue;
                }
            }
            bool isNotification = false;
            const QJsonObject resp = handleRpc(v.toObject(), isNotification);
            if (!isNotification) out.append(resp);
        }
        sendHttpJson(sock, QJsonDocument(out).toJson(QJsonDocument::Compact));
    } else {
        sendHttpJson(sock, R"({"jsonrpc":"2.0","id":null,"error":{"code":-32700,"message":"Parse error"}})");
    }
}

McpServer::CallerLookup McpServer::callerFor(const QTcpSocket *sock) const {
    if (m_callerResolverForTest) return {m_callerResolverForTest(sock), Trace::Known};
    return lookUpClient(sock);
}

McpServer::CallerLookup McpServer::lookUpClient(const QTcpSocket *sock) const {
    constexpr CallerLookup outside{-1, Trace::Known}, lost{-1, Trace::Lost};
    if (!m_sessions || !sock) return outside;
    // Ohne Adresse steht nicht einmal fest, ob der Aufrufer auf diesem Rechner sitzt.
    if (sock->peerAddress().isNull()) return lost;
    // 🔑 Nur bei lokalem Peer. Die Zuordnung „Client-Port → PID" sucht einen Prozess
    // AUF DIESER MASCHINE; kommt die Verbindung aus dem Netz, gibt es ihn hier nicht,
    // und ein lokaler Prozess mit zufällig gleichem Quellport würde fälschlich zur
    // Controller-Session erklärt (roter Tab, falscher Ereignis-Empfänger). „Unbekannt"
    // (-1) ist der einzig ehrliche Wert — den Rückgabeweg gibt es ohnehin schon.
    if (!sock->peerAddress().isLoopback()) return outside;
    const quint16 clientPort = static_cast<quint16>(sock->peerPort());
    const quint16 serverPort = static_cast<quint16>(m_port);
    const auto connected = [sock] {
        return sock->state() == QAbstractSocket::ConnectedState
               && procinfo::peerProvenConnected(sock->socketDescriptor());
    };
    // 🔑 Regel: Ein Aufrufer, der sich nicht mehr feststellen lässt, wird nicht bedient. `connected()`
    // immer erst NACH der Suche fragen. Ein verbundener Aufrufer, dessen Prozess QTmux nicht
    // ansehen darf (etwa der eines anderen Benutzers), ist `Unidentified`: Darüber urteilt `judgeTrace`.
    // Mehrere Durchgänge, damit ein Prozess, der eben entsteht oder endet, niemanden abweist, der wartet.
    const auto findPid = [&] {
        return m_clientPidForTest ? m_clientPidForTest(clientPort, serverPort)
                                  : procinfo::pidOfTcpClient(clientPort, serverPort);
    };
    const auto notFound = [&] { return connected() ? CallerLookup{-1, Trace::Unidentified} : lost; };
    CallerLookup result = lost;
    for (int attempt = 0; attempt < 3; ++attempt) {
        // Welcher lokale Prozess hält die Verbindung zu unserem Port?
        const qint64 pid = findPid();
        if (pid <= 0) {
            result = notFound();
            continue;
        }
        // Den Client seiner Session zuordnen: seine Vorfahrenkette enthält die
        // Shell-PID genau einer Session (Agent läuft als Kind dieser Shell).
        const QList<qint64> chain = procinfo::ancestorPids(pid);
        for (Session *s : m_sessions->sessions()) {
            const qint64 spid = s->processId();
            if (spid > 0 && chain.contains(spid)) return {s->id(), Trace::Known};
        }
        // „Außerhalb jeder Session“ nur, wenn eine zweite Lesung dasselbe ergibt. Bis zur Wurzel
        // reicht die Kette oft nicht: Vorfahren anderer Benutzer sind nicht lesbar.
        if (findPid() == pid && procinfo::ancestorPids(pid) == chain && procinfo::exists(pid)) return outside;
        result = notFound();
    }
    return result;
}

// --- Inter-Agenten-Benachrichtigung: Long-Poll ------------------------------

// Cursor aus JSON: Eine Zahl außerhalb des Wertebereichs von quint64 in einen quint64 zu
// wandeln, ist undefiniertes Verhalten. Darum begrenzen: nicht endlich oder negativ → 0,
// über 2^53 (exakt darstellbar in double) → 2^53.
static quint64 seqArgument(const QJsonValue &v) {
    const double d = v.toDouble(0);
    if (!(d > 0)) return 0;                      // auch NaN
    constexpr double kMax = 9007199254740992.0;  // 2^53
    if (d >= kMax) return static_cast<quint64>(kMax);
    return static_cast<quint64>(d);
}

int McpServer::subscriberSessionId(const QJsonObject &args) const {
    // QTMUX-166: Zuerst der Prozess, der verbindet (mcpaccess::resolveCaller). Das
    // Argument gilt nur, wenn QTmux ihn keiner Sitzung zuordnen kann — bei einem Peer aus
    // dem Netz etwa; dann muss der Aufrufer `sessionId` mitgeben (die Antwort sagt das
    // auch, s. beginLongPoll). Bei einem Widerspruch: kCallerConflict.
    // Der Aufrufer ist der, über den die Rechte-Regel eben geurteilt hat: keine zweite Suche.
    const mcpaccess::Caller who =
        mcpaccess::resolveCaller(m_callerSessionId, args.value("sessionId").toInt(0));
    return who.conflict ? kCallerConflict : who.id;
}

QJsonObject McpServer::pollResult(int subscriberSessionId, quint64 afterSeq) const {
    QJsonArray arr;
    quint64 maxSeq = afterSeq;
    // QTMUX-169, Teil 5: unter `enforce` nur Ereignisse aus Quellen, die der Abonnent sehen
    // darf; `nextSeq` rückt trotzdem über alle vor (sonst stünde ein Abo an einem fremden
    // Ereignis fest).
    for (const AgentEventHub::Event &e : AgentEventHub::instance()->eventsFor(subscriberSessionId, afterSeq))
        if (e.seq > maxSeq) maxSeq = e.seq;
    const QList<AgentEventHub::Event> evs = visibleEventsFor(subscriberSessionId, afterSeq);
    for (const AgentEventHub::Event &e : evs) {
        arr.append(QJsonObject{
            {"sourceSessionId", e.sourceSessionId},
            {"kind", AgentEventHub::kindName(e.kind)},
            {"text", e.text},
            {"timestamp", static_cast<double>(e.timestampMs)},
            {"seq", static_cast<double>(e.seq)},
        });
        if (e.seq > maxSeq) maxSeq = e.seq;
    }
    QJsonObject out{{"events", arr}, {"nextSeq", static_cast<double>(maxSeq)}};
    // QTMUX-30: Leerlauf einordnen statt bloß Stille zu liefern. Hat noch KEINE der
    // abonnierten Quellen je etwas gemeldet, liegt es fast immer daran, dass auf der
    // Quellseite niemand sendet — nicht daran, dass gerade nichts passiert.
    if (arr.isEmpty() && eventCapableSources(subscriberSessionId) == 0)
        out.insert(QStringLiteral("hinweis"), kNoSourceHint);
    return out;
}

// Wie viele Quellen dieses Abos haben bislang überhaupt je ein Ereignis gemeldet?
// Das ist der einzige ehrlich belegbare Indikator für „ereignisfähig" — QTmux kann
// einer Session nicht ansehen, ob in ihr jemand post_event aufrufen WIRD.
int McpServer::eventCapableSources(int subscriberSessionId) const {
    auto *hub = AgentEventHub::instance();
    QList<int> sources;
    for (const QVariant &v : hub->subscriptions()) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("subscriberSessionId")).toInt() != subscriberSessionId)
            continue;
        for (const QVariant &s : m.value(QStringLiteral("sources")).toList())
            sources << s.toInt();
        break;
    }
    if (sources.isEmpty() && m_sessions) {   // kein Filter = alle anderen Sessions
        for (Session *o : m_sessions->sessions())
            if (o->id() != subscriberSessionId) sources << o->id();
    }
    int capable = 0;
    for (int sid : sources)
        if (hub->latestFrom(sid).seq > 0) ++capable;
    return capable;
}

void McpServer::beginLongPoll(QTcpSocket *sock, const QJsonValue &rpcId,
                              const QJsonObject &args, bool modern) {
    auto *hub = AgentEventHub::instance();
    const int subId = subscriberSessionId(args);

    // afterSeq: expliziter Cursor, sonst „ab jetzt" (nur künftige Ereignisse).
    const bool hasCursor = args.contains(QStringLiteral("afterSeq"));
    const quint64 afterSeq = hasCursor ? seqArgument(args.value("afterSeq")) : hub->lastSeq();

    auto reply = [this, sock, rpcId, modern](const QJsonObject &result) {
        sendHttpJson(sock, toolResponse(rpcId, QString::fromUtf8(QJsonDocument(result).toJson(
                                                   QJsonDocument::Compact)),
                                        false, modern));
    };

    // Das Argument widerspricht dem erkannten Aufrufer: ablehnen, nicht warten.
    if (subId == kCallerConflict) {
        reply(QJsonObject{{"events", QJsonArray{}}, {"nextSeq", static_cast<double>(afterSeq)},
                          {"error", mcpaccess::callerConflictText(
                                        m_callerSessionId, args.value("sessionId").toInt(0))}});
        return;
    }
    // Ohne gültige Subscriber-Session: leer + Fehlerhinweis (kein Warten).
    if (subId <= 0) {
        reply(QJsonObject{{"events", QJsonArray{}}, {"nextSeq", static_cast<double>(afterSeq)},
                          {"error", "Keine Subscriber-Session (sessionId fehlt/unbekannt)."}});
        return;
    }

    // QTMUX-30: Ohne Abo NICHT die volle Wartezeit stumm absitzen — das war der Grund,
    // warum ein Controller erst nach 55 s Stille merkte, dass hier nie etwas kommt.
    if (!hub->hasSubscription(subId)) {
        reply(QJsonObject{{"events", QJsonArray{}}, {"nextSeq", static_cast<double>(afterSeq)},
                          {"error", QStringLiteral("Kein Abo für Session %1 — zuerst "
                                                   "subscribe_events aufrufen.").arg(subId)}});
        return;
    }

    // Liegen bereits passende Ereignisse vor → sofort antworten (kein Aufschub).
    const QJsonObject immediate = pollResult(subId, afterSeq);
    if (!immediate.value("events").toArray().isEmpty()) {
        reply(immediate);
        return;
    }

    // Sonst Poll vormerken und Socket offen lassen (Timeout default 25 s, Deckel 55 s).
    int timeoutMs = args.value("timeoutMs").toInt(25000);
    timeoutMs = qBound(1000, timeoutMs, 55000);

    PendingPoll poll;
    poll.sock = sock;
    poll.rpcId = rpcId;
    poll.subscriberSessionId = subId;
    poll.afterSeq = afterSeq;
    poll.modern = modern;
    poll.deadline = new QTimer(this);
    poll.deadline->setSingleShot(true);
    poll.deadline->setInterval(timeoutMs);
    connect(poll.deadline, &QTimer::timeout, this, [this, sock]() {
        // Timeout: Poll mit seinem (leeren) Ergebnis beantworten — completePoll liefert
        // events:[] zurück, wenn nichts vorliegt.
        for (int i = 0; i < m_pendingPolls.size(); ++i)
            if (m_pendingPolls.at(i).sock == sock) { completePoll(i); break; }
    });
    m_pendingPolls.append(poll);
    poll.deadline->start();
}

void McpServer::onHubEvent() {
    // Ein Ereignis kam — alle wartenden Polls prüfen (rückwärts wg. Entfernen).
    for (int i = m_pendingPolls.size() - 1; i >= 0; --i) {
        const PendingPoll &p = m_pendingPolls.at(i);
        if (!visibleEventsFor(p.subscriberSessionId, p.afterSeq).isEmpty())
            completePoll(i);
    }
}

void McpServer::completePoll(int index) {
    if (index < 0 || index >= m_pendingPolls.size()) return;
    const PendingPoll p = m_pendingPolls.at(index);
    m_pendingPolls.removeAt(index);
    if (p.deadline) { p.deadline->stop(); p.deadline->deleteLater(); }
    sendHttpJson(p.sock, toolResponse(p.rpcId,
                                      QString::fromUtf8(QJsonDocument(pollResult(
                                          p.subscriberSessionId, p.afterSeq)).toJson(QJsonDocument::Compact)),
                                      false, p.modern));
}

QByteArray McpServer::toolResponse(const QJsonValue &id, const QString &text, bool isError,
                                   bool modern) {
    QJsonObject result{
        {"content", QJsonArray{QJsonObject{{"type", "text"}, {"text", text}}}},
        {"isError", isError}};
    if (modern) result = modernResult(result);
    const QJsonObject resp{{"jsonrpc", "2.0"}, {"id", id}, {"result", result}};
    return QJsonDocument(resp).toJson(QJsonDocument::Compact);
}

void McpServer::removePollsForSocket(QTcpSocket *sock) {
    for (int i = m_pendingPolls.size() - 1; i >= 0; --i) {
        if (m_pendingPolls.at(i).sock == sock) {
            if (m_pendingPolls.at(i).deadline) {
                m_pendingPolls.at(i).deadline->stop();
                m_pendingPolls.at(i).deadline->deleteLater();
            }
            m_pendingPolls.removeAt(i);
        }
    }
}

QJsonObject McpServer::serverInfo() const {
    const mcpaccess::Bind bind = mcpaccess::resolveBind(mcpaccess::configuredBindText());
    return QJsonObject{
        {"server", "QTmux MCP"},
        {"transport", "streamable-http"},
        // `version` bleibt die reine Nummer — daran vergleicht ein Client.
        {"version", QTMUX_VERSION_STRING},
        // `buildId` ist die Herkunftsangabe `<version>+<hash>[-dirty]`. Ein Agent
        // stellt dieselbe Frage wie der Mensch am Fenstertitel: Ist das der
        // frisch gebaute Stand? ⚠️ NICHT zum Vergleichen verwenden.
        {"buildId", QTMUX_BUILD_ID},
        {"buildDirty", QTMUX_GIT_DIRTY},
        {"bindAddress", bind.text()},
        {"port", m_port},
        {"listening", listening()},
        {"networkAccess", !bind.isLoopback()},
        {"authRequired", mcpaccess::authRequiredFor(bind)},
        {"tokenConfigured", !mcpaccess::resolveToken().isEmpty()},
    };
}

bool McpServer::authorize(QTcpSocket *sock, const QByteArray &headerBlock) {
    if (!m_activeAuthRequired) return true;   // Loopback: Prozessgrenze genügt
    const QByteArray presented = mcpaccess::bearerToken(headerBlock);
    if (mcpaccess::tokenAccepted(presented, m_activeToken)) return true;
    // Kein Hinweis darauf, ob das Token fehlte oder falsch war — das ist für den
    // legitimen Client irrelevant und für einen Ratenden eine Auskunft.
    sendHttpJson(sock,
                 R"({"error":"unauthorized","hinweis":"Authorization: Bearer <token> erforderlich."})",
                 401, "WWW-Authenticate: Bearer realm=\"QTmux MCP\"\r\n");
    return false;
}

void McpServer::sendHttpJson(QTcpSocket *sock, const QByteArray &json, int status,
                             const QByteArray &extraHeaders) {
    const QByteArray reason = mcphttp::reasonPhrase(status);
    QByteArray resp = "HTTP/1.1 " + QByteArray::number(status) + " " + reason + "\r\n";
    resp += "Content-Type: application/json\r\n";
    resp += "Content-Length: " + QByteArray::number(json.size()) + "\r\n";
    resp += extraHeaders;
    resp += "Connection: close\r\n\r\n";
    resp += json;
    sock->write(resp);
    sock->flush();
    sock->disconnectFromHost();
}

// --- JSON-RPC / MCP ---------------------------------------------------------

QJsonObject McpServer::handleRpc(const QJsonObject &req, bool &isNotification) {
    const QString method = req.value("method").toString();
    const QJsonObject params = req.value("params").toObject();
    const QJsonValue id = req.value("id");
    isNotification = id.isUndefined() || id.isNull();

    bool ok = true;
    QString errMsg;
    const QJsonObject result = dispatchMethod(method, params, ok, errMsg);

    if (isNotification) return {};

    QJsonObject resp{{"jsonrpc", "2.0"}, {"id", id}};
    if (ok) {
        resp.insert("result", result);
    } else {
        resp.insert("error", QJsonObject{{"code", -32601}, {"message", errMsg}});
    }
    return resp;
}

QJsonObject McpServer::dispatchMethod(const QString &method, const QJsonObject &params,
                                      bool &ok, QString &errMsg) {
    ok = true;
    if (method == "initialize") {
        QJsonObject r{
            {"protocolVersion", kProtocolVersion},
            {"capabilities", QJsonObject{{"tools", QJsonObject{}}}},
            // Version generiert aus PROJECT_VERSION (cmake/Version.h.in): genau
            // dieses Feld liest ein Agent aus, ein vergessener Bump log ihn an.
            {"serverInfo", QJsonObject{{"name", "QTmux"},
                                       {"version", QTMUX_VERSION_STRING}}},
        };
        // Weg 1 des Rollenbriefs auf dem alten Weg: Das Feld `instructions` gibt es hier nur
        // mit Brief; ohne bleibt die Antwort Byte für Byte wie vorher
        // (tst_mcphttp::legacyInitializeIsByteIdentical).
        if (briefsPossible()) {
            const QString brief = roleBriefFor(m_callerSessionId);
            if (!brief.isEmpty()) {
                r.insert("instructions", baseInstructions() + QStringLiteral("\n\n") + brief);
                noteBriefHandedOver(m_callerSessionId, rolebrief::Way::Connect, brief,
                                    QStringLiteral("initialize"));
            }
        }
        scheduleNoticeFlush(m_callerSessionId);   // D3: neue Verbindung
        return r;
    }
    if (method == "tools/list") {
        return toolsList(false);
    }
    if (method == "tools/call") {
        const QString name = params.value("name").toString();
        const QJsonObject args = params.value("arguments").toObject();
        bool isError = false;
        QString text;
        callTool(name, args, isError, text);
        return QJsonObject{
            {"content", QJsonArray{QJsonObject{{"type", "text"}, {"text", text}}}},
            {"isError", isError},
        };
    }
    if (method == "ping") {
        return QJsonObject{};
    }
    ok = false;
    errMsg = QStringLiteral("Method not found: %1").arg(method);
    return {};
}

// Hilfs-Schema-Bausteine.
static QJsonObject strProp(const QString &desc) {
    return QJsonObject{{"type", "string"}, {"description", desc}};
}
static QJsonObject intProp(const QString &desc) {
    return QJsonObject{{"type", "integer"}, {"description", desc}};
}
static QJsonObject boolProp(const QString &desc) {
    return QJsonObject{{"type", "boolean"}, {"description", desc}};
}
static QJsonObject arrProp(const QString &itemType, const QString &desc) {
    return QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", itemType}}},
                       {"description", desc}};
}
static QJsonObject tool(const QString &name, const QString &desc,
                        const QJsonObject &props, const QJsonArray &required) {
    return QJsonObject{
        {"name", name},
        {"description", desc},
        {"inputSchema", QJsonObject{
            {"type", "object"},
            {"properties", props},
            {"required", required},
        }},
    };
}

QJsonObject McpServer::toolsList(bool modern) const {
    QJsonArray tools;
    tools.append(tool("list_sessions",
                      "Listet alle offenen Sessions mit Status (id, restoreOutcome — was aus dem Agenten beim "
                      "letzten Start von QTmux wurde: none, exact, unknown-id, resume-failed, … —, "
                      "uid — die Kennung, die einen "
                      "Neustart von QTmux übersteht; id wird dabei neu vergeben —, title, type, activity, "
                      "agentId, agentSessionRef, agentModel, agentModelSource — nur bei switched hat der Agent den "
                      "letzten Modellwechsel selbst gemeldet; bei chosen, restored, start und earlier kann "
                      "agentModel überholt sein —, needsAttention, lastNotification, "
                      "mcpController, workingDir, group, "
                      "progress, stalled — bei stalled=true zusätzlich stalledForMs und stallNote: "
                      "Agent zeigt „arbeitet“, Bildschirm steht seit der Schwelle still). Dazu "
                      "ownerTyping: Der Mensch hat dort getippt und noch nicht abgeschickt (mit "
                      "ownerTypingForMs) — dann wartet die Warteschlange, und send_text/send_keys "
                      "lehnen ab. queued/queuedFrom nennen wartende Einträge samt Absender, "
                      "agentInbox die gemeldete Gegenstelle für send_message (leer = keine). "
                      "role und node: Rolle und Knoten wie in whoami (role none, node null = "
                      "ohne Zugehörigkeit).",
                      {}, {}));
    static const QString kWithoutRole = QStringLiteral(
        "optional: Legt ein Coordinator an, wird die neue Session sonst sofort Worker in seinem Projekt. "
        "true = sie bleibt ohne Rolle, etwa eine reine Shell für einen Bau; wird abgelehnt, solange "
        "Rechte durchgesetzt werden (rightsMode in whoami)");
    tools.append(tool("create_session",
                      "Erstellt eine Session in einem NEUEN Window (Tab) — im HINTERGRUND: "
                      "aktives Window, aktive Session und Tastaturfokus bleiben unverändert, "
                      "die neue Session erscheint nur in der Seitenleiste (mit focus=true "
                      "wird ihr Window aktiviert). "
                      "type: 'shell' (Standard), 'ssh', 'serial' oder 'plugin'. Je nach Typ die "
                      "passenden Felder füllen (siehe unten). Gibt die neue Session-ID zurück. "
                      "(Für ein Pane IM aktiven Window: split_pane.)",
                      QJsonObject{{"type", strProp("'shell' | 'ssh' | 'serial' | 'plugin'")},
                                  // Shell
                                  {"program", strProp("Shell: Programm/Kommandozeile (optional, leer = Standard-Shell). Siehe list_shells.")},
                                  {"cwd", strProp("Shell: Startverzeichnis (optional)")},
                                  // SSH
                                  {"host", strProp("ssh: Zielhost")},
                                  {"user", strProp("ssh: Benutzername (optional)")},
                                  {"identity", strProp("ssh: Identity-/Key-Datei (optional)")},
                                  // Serial
                                  {"port", strProp("serial: Portname (z. B. COM3). ssh: Port (Zahl als String). Siehe list_serial_ports.")},
                                  {"baud", intProp("serial: Baudrate (Standard 115200)")},
                                  // Plugin
                                  {"pluginId", strProp("plugin: Plugin-ID (siehe list_plugins)")},
                                  {"typeId", strProp("plugin: Backend-Typ-ID des Plugins (siehe list_plugins)")},
                                  // Gemeinsam
                                  {"loginScript", strProp("optional: Befehle nach Verbindungsaufbau (eine Zeile = ein Befehl)")},
                                  {"focus", boolProp("Window der neuen Session aktivieren (Standard false = Hintergrund)")},
                                  {"withoutRole", boolProp(kWithoutRole)}},
                      {}));
    tools.append(tool("close_session", "Schließt eine Session per ID.",
                      QJsonObject{{"id", intProp("Session-ID")}}, QJsonArray{"id"}));
    tools.append(tool("set_session_group",
                      "Ordnet das WINDOW dieser Session einer Sidebar-Gruppe zu (Window-Modell, "
                      "QTMUX-83) — Windows einer Gruppe stehen zusammen und lassen sich gemeinsam "
                      "einklappen. Leerer/fehlender 'group'-Wert nimmt es aus der Gruppe. "
                      "Gehört das Window zu einem Projekt oder einer Familie, wird das Hineinlegen "
                      "abgelehnt. (Direkt per Window: set_window_group.)",
                      QJsonObject{{"id", intProp("Session-ID")},
                                  {"group", strProp("Gruppenname (leer = ohne Gruppe)")}},
                      QJsonArray{"id"}));
    tools.append(tool("set_window_group",
                      "Ordnet ein Window (Tab) einer Sidebar-Gruppe zu (QTMUX-83). Leerer/"
                      "fehlender 'group'-Wert nimmt es aus der Gruppe. Gehört es zu einem Projekt "
                      "oder einer Familie, wird das Hineinlegen abgelehnt.",
                      QJsonObject{{"windowId", intProp("Window-ID (siehe list_windows)")},
                                  {"group", strProp("Gruppenname (leer = ohne Gruppe)")}},
                      QJsonArray{"windowId"}));
    tools.append(tool("rename_group",
                      "Benennt eine bestehende Window-Gruppe um (alle Mitglieder ziehen mit) "
                      "oder löst sie auf (leeres 'to').",
                      QJsonObject{{"from", strProp("bestehender Gruppenname")},
                                  {"to", strProp("neuer Name (leer = Gruppe auflösen)")}},
                      QJsonArray{"from"}));
    tools.append(tool("move_group",
                      "Verschiebt eine ganze Window-Gruppe als Block in der Sidebar-Reihenfolge. "
                      "Sie springt über die benachbarte Sektion (andere Gruppe oder Lauf "
                      "gruppenloser Windows); die Mitglieder bleiben zusammenhängend.",
                      QJsonObject{{"name", strProp("Gruppenname")},
                                  {"direction", strProp("'up' = nach oben | 'down' = nach unten")}},
                      QJsonArray{"name", "direction"}));
    tools.append(tool("focus_session",
                      "Aktiviert das Window, in dem diese Session als Pane liegt (Window-Modell, "
                      "QTMUX-83). Die Session selbst bleibt an ihrem Pane.",
                      QJsonObject{{"id", intProp("Session-ID")}}, QJsonArray{"id"}));
    tools.append(tool("attach_controller",
                      "Markiert die Session mit dieser ID als steuernde MCP-Controller-Session "
                      "(roter Tab in der Sidebar). Üblich: der Agent liest $QTMUX_SESSION_ID "
                      "und ruft dieses Tool mit diesem Wert auf.",
                      QJsonObject{{"id", intProp("Session-ID des steuernden Agenten")}},
                      QJsonArray{"id"}));
    tools.append(tool("send_text",
                      "Sendet Text an eine Session (optional mit Enter). Mit broadcast=true "
                      "geht der Text an ALLE Sessions (id wird dann ignoriert). Das Enter geht "
                      "kurz NACH dem Text raus (Standard 60 ms) — TUI-Anwendungen wie Claude "
                      "Code werten sonst einen in einem Rutsch ankommenden Block als "
                      "Einfügevorgang und das Enter landet als Zeilenumbruch im Eingabefeld, "
                      "statt abzuschicken. Bei sehr trägen Oberflächen enterDelayMs erhöhen. "
                      "VORRANG DES MENSCHEN: Hat er in der Session getippt und noch nicht "
                      "abgeschickt (ownerTyping in list_sessions), wird NICHTS gesendet und der "
                      "Aufruf meldet einen Fehler — der Text hinge sonst an seinem Entwurf. "
                      "Für Nachrichten an einen Agenten send_message nehmen, zum Warten "
                      "queue_text.",
                      QJsonObject{{"id", intProp("Session-ID (entfällt bei broadcast)")},
                                  {"text", strProp("zu sendender Text")},
                                  {"enter", boolProp("Enter anhängen (Standard true)")},
                                  {"enterDelayMs", intProp("Verzögerung vor dem Enter in ms (Standard 60; 0 = sofort, im selben Block)")},
                                  {"broadcast", boolProp("an alle Sessions senden (Standard false)")},
                                  {"force", boolProp("NOTFALL-ÜBERSTIMMER: trotz ownerTyping schreiben. Der Text landet dann IM Entwurf des Menschen und geht mit Enter zusammen mit ihm hinaus. Nur nach read_screen und nur, wenn die Eingabezeile nachweislich leer ist (Standard false)")}},
                      QJsonArray{"text"}));
    tools.append(tool("send_keys",
                      "Sendet benannte Tasten/Tastenkombinationen im tmux-send-keys-Stil an "
                      "eine Session — für Steuerzeichen, die send_text nicht transportieren "
                      "kann (rohe Steuerbytes überleben den JSON-Transport nicht). Jeder "
                      "Eintrag in keys ist ein Chord ('C-u', 'C-c', 'M-x', 'C-M-p'), eine "
                      "Sondertaste (Enter, Escape, Tab, BTab, Backspace, Space, "
                      "Up/Down/Left/Right, Home, End, PageUp, PageDown, Delete, Insert, "
                      "F1–F12 — auch mit Modifier, z. B. 'C-Right') oder Literaltext (alles "
                      "Unerkannte wird getippt): [\"C-u\",\"neuer Text\",\"Enter\"]. Ein "
                      "Enter als LETZTER Eintrag geht wie bei send_text zeitlich abgesetzt "
                      "raus (enterDelayMs). Ein Chord, der sich nicht übersetzen lässt, ist "
                      "ein Fehler — dann wird NICHTS gesendet. VORRANG DES MENSCHEN wie bei "
                      "send_text: Bei ownerTyping wird nichts gesendet (Fehler) — ein C-u "
                      "löschte sonst seinen Entwurf, ein Enter schickte ihn ab.",
                      QJsonObject{{"id", intProp("Session-ID")},
                                  {"keys", arrProp(QStringLiteral("string"),
                                                   QStringLiteral("Tasten/Chords/Literaltext, in Sendereihenfolge"))},
                                  {"enterDelayMs", intProp("Verzögerung vor einem abschließenden Enter in ms (Standard 60; 0 = sofort)")},
                                  {"force", boolProp("NOTFALL-ÜBERSTIMMER: trotz ownerTyping senden. Die Tasten treffen dann den Entwurf des Menschen. Nur nach read_screen (Standard false)")}},
                      QJsonArray{"id", "keys"}));
    tools.append(tool("queue_text",
                      "Reiht Text in die Warteschlange einer Session ein (QTMUX-90) statt ihn "
                      "sofort zu senden. Ist die Session gerade frei, geht er unmittelbar raus; "
                      "arbeitet sie noch, wartet er, bis sie fertig ist — so landet ein Auftrag "
                      "nicht mitten in der Ausgabe eines laufenden Agenten. Hat der Mensch dort "
                      "getippt und noch nicht abgeschickt (ownerTyping), wartet der Eintrag, bis "
                      "er abgeschickt oder verworfen hat; die Kachel zeigt so lange „Nachricht "
                      "wartet“ samt Absender. Ohne `text` liefert der Aufruf nur den aktuellen "
                      "Stand der Warteschlange (count, entries, items mit Absender, "
                      "ownerTyping); mit clear=true wird sie geleert. Den Absender setzt QTmux "
                      "selbst aus dem aufrufenden Prozess.",
                      QJsonObject{{"id", intProp("Session-ID")},
                                  {"text", strProp("einzureihender Text (weglassen = nur abfragen)")},
                                  {"clear", boolProp("Warteschlange vorher leeren (Standard false)")}},
                      QJsonArray{"id"}));
    tools.append(tool("send_message",
                      "Stellt einer anderen Session eine NACHRICHT zu, ohne ihre Eingabezeile "
                      "anzufassen — der Weg für Rückmeldungen und Aufträge zwischen Agenten. "
                      "Rangfolge: (1) Hält die Ziel-Session einen Posteingangs-Task offen "
                      "(await_message, MCP-Fassung 2026-07-28), beendet die Nachricht ihn: via "
                      "'task'. Stellt sie ihn gerade neu, wartet die Nachricht bis zu 60 s im "
                      "Puffer: via 'task-buffer', danach weiter wie unten, Reihenfolge bleibt. "
                      "(2) Hat die Ziel-Session einen Nachrichten-Eingang gemeldet "
                      "(set_agent_inbox; bei Claude Code der Sitzungs-Socket), geht die "
                      "Nachricht dorthin und erscheint dort als eigene Zeile im Verlauf, auch "
                      "während der Mensch tippt oder eine Rückfrage offen ist. (3) Sonst — oder "
                      "wenn die Zustellung scheitert — kommt sie in die Warteschlange (wie "
                      "queue_text, wartet also auf den Menschen). Die Antwort nennt den Weg "
                      "(via, bei 'queue' mit reason) und eine messageId für message_status. "
                      "status 'handed-over' heißt übergeben, NICHT gelesen. Den Absender setzt "
                      "QTmux selbst aus dem aufrufenden Prozess; er lässt sich nicht angeben.",
                      QJsonObject{{"id", intProp("Ziel-Session-ID")},
                                  {"text", strProp("Nachricht (die erste Zeile sieht der Mensch als Vorschau)")}},
                      QJsonArray{"id", "text"}));
    tools.append(tool("set_agent_inbox",
                      "Meldet den Nachrichten-Eingang IHRER Sitzung, damit send_message Sie "
                      "ohne Eingabezeile erreicht. Für Claude Code: kind 'claude-code', address "
                      "= Inhalt von $CLAUDE_CODE_MESSAGING_SOCKET (am einfachsten per "
                      "SessionStart-Hook mit dem Skript qtmux-inbox.sh). Leere address löscht "
                      "die Meldung. QTmux schreibt nur, wenn an der Adresse ein Prozess aus "
                      "genau dieser Session lauscht.",
                      QJsonObject{{"kind", strProp("Art des Eingangs: 'claude-code'")},
                                  {"address", strProp("Adresse (absoluter Pfad des Sockets; leer = löschen)")},
                                  {"version", strProp("optional: Fassung des Agenten, z. B. 2.1.323")},
                                  {"sessionId", intProp("eigene Session-ID (nur nötig, wenn QTmux den aufrufenden Prozess keiner Session zuordnen kann; eine andere als die erkannte wird abgelehnt)")}},
                      QJsonArray{"kind", "address"}));
    tools.append(tool("read_screen",
                      "Liest den Bildschirm einer Session als Text. Mit scrollback=true zusätzlich "
                      "die gesamte Historie (Scrollback) vor dem sichtbaren Bereich.",
                      QJsonObject{{"id", intProp("Session-ID")},
                                  {"scrollback", boolProp("Scrollback-Historie mitliefern (Standard false)")}},
                      QJsonArray{"id"}));
    tools.append(tool("set_theme", "Setzt das Design: 'system', 'light' oder 'dark'.",
                      QJsonObject{{"mode", strProp("'system' | 'light' | 'dark'")}},
                      QJsonArray{"mode"}));
    // Discovery (read-only): was kann create_session erzeugen?
    tools.append(tool("list_shells",
                      "Listet die auf dieser Plattform verfügbaren Shells ({program, name}) "
                      "für create_session type=shell.", {}, {}));
    tools.append(tool("list_serial_ports",
                      "Listet die verfügbaren seriellen Ports für create_session type=serial.",
                      {}, {}));
    // QTMUX-127: Wie ist dieser Server erreichbar? Bewusst nur LESEND — die Bindung
    // und das Token sind die Zugriffskontrolle dieses Endpunkts, und ein Endpunkt,
    // der seine eigene Kontrolle umkonfigurieren kann, hat keine. Beides ändert man
    // am Gerät (Einstellungen → Agenten → MCP-Server) — dieselbe Linie wie beim Vault.
    tools.append(tool("get_server_info",
                      "Meldet, wie dieser MCP-Server erreichbar ist: version, bindAddress, "
                      "port, listening, networkAccess, authRequired, tokenConfigured. "
                      "Das Token selbst wird NICHT herausgegeben, und die Einstellungen "
                      "lassen sich über MCP absichtlich nicht ändern.",
                      {}, {}));
    tools.append(tool("list_plugins",
                      "Listet die von geladenen Plugins angebotenen Backend-Typen "
                      "({pluginId, typeId, name, description}) für create_session type=plugin.",
                      {}, {}));
    // Layout-/Pane-Steuerung (QTMUX-29): dieselben Operationen wie die Split-Menüs
    // der GUI — für AI-Companions, die Sessions nebeneinander anordnen wollen.
    tools.append(tool("get_layout",
                      "Liefert das Pane-Layout des AKTIVEN Windows als JSON: {layout, windowId, "
                      "activePaneId, sessions}. 'layout' ist der Baum (Blatt: {paneId, sessionId, "
                      "active}; Split: {orientation:'h'|'v', children:[…]}). 'sessions' listet ALLE "
                      "Sessions mit ihrer Pane-Zuordnung im aktiven Window — paneId=null/"
                      "visible=false heißt: läuft in einem ANDEREN Window (nicht sichtbar). Mit "
                      "'windowId' das Layout eines bestimmten Windows abfragen (siehe list_windows).",
                      QJsonObject{{"windowId", intProp("Window-ID (optional, sonst aktives Window)")}},
                      {}));
    tools.append(tool("split_pane",
                      "Teilt das aktive Pane IM AKTIVEN WINDOW (wie die GUI-Splits): erzeugt eine "
                      "neue Shell-Session im neuen Pane und liefert deren Session-ID. Das "
                      "bisherige Pane BEHÄLT den Tastaturfokus (mit focus=true wird das neue "
                      "aktiv). Anders als create_session (das ein neues Window öffnet) bleibt "
                      "der Split im selben Window.",
                      QJsonObject{{"orientation", strProp("'h' = nebeneinander | 'v' = untereinander")},
                                  {"focus", boolProp("neues Pane aktiv setzen (Standard false)")},
                                  {"withoutRole", boolProp(kWithoutRole)}},
                      QJsonArray{"orientation"}));
    tools.append(tool("close_pane",
                      "Schließt ein Pane MITSAMT seiner Session (GUI-Semantik). Ohne paneId "
                      "das aktive Pane; beim letzten Pane wird nur die Session geschlossen.",
                      QJsonObject{{"paneId", intProp("Pane-ID aus get_layout (optional, sonst aktives Pane)")}},
                      {}));
    tools.append(tool("focus_pane",
                      "Setzt ein bestehendes Pane aktiv (reiner Fokuswechsel, ohne die "
                      "Session zu ändern) — das GUI-Pendant zum Klick in ein Pane, das "
                      "es bisher nur per Maus gab.",
                      QJsonObject{{"paneId", intProp("Pane-ID aus get_layout")}},
                      QJsonArray{"paneId"}));
    tools.append(tool("zoom_pane",
                      "Maximiert ein Pane temporaer ('zoomt') bzw. hebt den Zoom auf, ohne "
                      "das Layout zu veraendern. Mit paneId das genannte Pane; ohne/-1 wird "
                      "der Zoom aufgehoben.",
                      QJsonObject{{"paneId", intProp("Pane-ID aus get_layout (fehlend/-1 = Zoom aus)")}},
                      {}));
    // Window-Steuerung (QTMUX-83, Stufe 4): die Sidebar listet Windows (Tabs), jedes mit
    // eigenem Split-Layout. Sessions bleiben per Session-ID adressierbar (send_text/…).
    tools.append(tool("list_windows",
                      "Listet alle Windows (Tabs) mit ihrem aggregierten Status: {windowId, "
                      "title, group, paneCount, active, sessionIds}. Jedes Window hat sein "
                      "eigenes Split-Layout (siehe get_layout windowId).",
                      {}, {}));
    tools.append(tool("focus_window",
                      "Aktiviert ein Window (schaltet das ganze Layout auf dessen Panes um).",
                      QJsonObject{{"windowId", intProp("Window-ID (siehe list_windows)")}},
                      QJsonArray{"windowId"}));
    tools.append(tool("new_window",
                      "Öffnet ein neues Window (Tab) mit einer Shell-Session — im Hintergrund, "
                      "das aktive Window bleibt (mit focus=true wird das neue aktiviert). "
                      "Liefert die Session-ID der neuen Shell.",
                      QJsonObject{{"focus", boolProp("neues Window aktivieren (Standard false)")},
                                  {"withoutRole", boolProp(kWithoutRole)}},
                      {}));
    tools.append(tool("rename_window",
                      "Benennt ein Window um. Leerer/fehlender 'name' stellt den automatischen "
                      "Titel (Titel des aktiven Panes) wieder her.",
                      QJsonObject{{"windowId", intProp("Window-ID")},
                                  {"name", strProp("neuer Name (leer = automatisch)")}},
                      QJsonArray{"windowId"}));
    tools.append(tool("close_window",
                      "Schließt ein Window (Tab) samt ALLER seiner Sessions/Panes.",
                      QJsonObject{{"windowId", intProp("Window-ID")}},
                      QJsonArray{"windowId"}));
    tools.append(tool("assign_session",
                      "VERALTET (Window-Modell, QTMUX-83): Es gibt kein „Session in ein Pane "
                      "laden“ mehr — jede Session gehört fest zu einem Window/Pane. Nutzen Sie "
                      "focus_session (Window der Session aktivieren) bzw. focus_window. Der "
                      "Aufruf meldet nur noch einen Hinweis.",
                      QJsonObject{{"id", intProp("Session-ID")},
                                  {"paneId", intProp("(ignoriert)")}},
                      QJsonArray{"id"}));
    // Verbindungsprofile (QTMUX-29): gespeicherte Verbindungen nutzbar machen.
    // Ein Vault-Passwort wird beim Verbinden INTERN aufgelöst (gleicher Weg wie der
    // GUI-Klick) und nie über MCP ausgegeben.
    tools.append(tool("list_profiles",
                      "Listet die gespeicherten Verbindungsprofile ({name, type:'shell'|'ssh'|"
                      "'serial', …typspezifische Felder, hasPasswordSecret, hasLoginScript}). "
                      "Geheimniswerte werden nie ausgegeben.",
                      {}, {}));
    tools.append(tool("connect_profile",
                      "Verbindet ein gespeichertes Profil (wie der Verbinden-Klick im "
                      "Connection-Manager, inkl. interner Vault-Passwort-Auflösung) und "
                      "liefert die neue Session-ID. Das neue Window öffnet im Hintergrund "
                      "(mit focus=true wird es aktiviert).",
                      QJsonObject{{"name", strProp("Profilname (siehe list_profiles)")},
                                  {"focus", boolProp("neues Window aktivieren (Standard false)")},
                                  {"withoutRole", boolProp(kWithoutRole)}},
                      QJsonArray{"name"}));
    // Inter-Agenten-Benachrichtigung: ein Agent in einer Session wird benachrichtigt,
    // wenn ein Agent in einer ANDEREN Session fertig ist oder eine Frage hat.
    tools.append(tool("wait_for_events",
                      "Long-Poll: blockiert, bis ein abonniertes Agenten-Ereignis vorliegt "
                      "oder der Timeout greift. Liefert {events:[{sourceSessionId, kind, text, "
                      "timestamp, seq}], nextSeq}. Mit nextSeq als afterSeq weiterpollen "
                      "(keine Lücken/Doppel). sourceSessionId ist die Quell-Session, in der "
                      "per send_text/read_screen/focus_session weitergearbeitet werden kann. "
                      "Voraussetzung: zuvor subscribe_events. WICHTIG: Es kommt nur an, was "
                      "eine Quell-Session selbst per post_event oder OSC 777;qtmux-event "
                      "meldet — aus Bildschirminhalt oder Prozesszustand wird NICHTS "
                      "abgeleitet. Ein Claude-Code-Worker meldet ohne eingerichteten "
                      "Stop-Hook nichts; dann bleibt nur Abfragen per read_screen "
                      "(s. docs/MCP.md). Kommt nichts, sagt das Feld 'hinweis' warum.",
                      QJsonObject{{"sessionId", intProp("eigene Session-ID (nur nötig, wenn QTmux den aufrufenden Prozess keiner Session zuordnen kann; eine andere als die erkannte wird abgelehnt)")},
                                  {"afterSeq", intProp("nur Ereignisse mit seq > afterSeq (Standard: ab jetzt)")},
                                  {"timeoutMs", intProp("max. Wartezeit in ms (Standard 25000, Deckel 55000)")}},
                      {}));
    tools.append(tool("post_event",
                      "Meldet ein Agenten-Ereignis aus DIESER Session (fertig/Frage/Fehler/Info). "
                      "Abonnierende Sessions werden benachrichtigt; der Text erscheint in der "
                      "Sidebar. Bei 'question'/'error' pulst zusaetzlich die Kachel (Aufmerksamkeit), "
                      "sofern sie nicht fokussiert ist. Alternative zum Shell-Hook 'qtmux-event'.",
                      QJsonObject{{"kind", strProp("'done' | 'question' | 'error' | 'info'")},
                                  {"text", strProp("Beschreibungstext")},
                                  {"sessionId", intProp("Quell-Session-ID (nur nötig, wenn QTmux den aufrufenden Prozess keiner Session zuordnen kann; eine andere als die erkannte wird abgelehnt)")}},
                      QJsonArray{"kind"}));
    tools.append(tool("needs_attention",
                      "Fordert explizit Aufmerksamkeit fuer DIESE Session an: die Sidebar-Kachel "
                      "pulst (sofern nicht fokussiert). Fuer 'ich bin blockiert / brauche einen "
                      "Menschen', entkoppelt vom Ereignis-Bus. Optionaler Text landet als "
                      "Sidebar-Notiz.",
                      QJsonObject{{"text", strProp("optionaler Hinweistext")},
                                  {"sessionId", intProp("eigene Session-ID (nur nötig, wenn QTmux den aufrufenden Prozess keiner Session zuordnen kann; eine andere als die erkannte wird abgelehnt)")}},
                      {}));
    tools.append(tool("clear_attention",
                      "Loescht die Aufmerksamkeits-Markierung DIESER Session wieder (Gegenstueck "
                      "zu needs_attention; sonst erlischt sie erst beim Fokussieren der Kachel).",
                      QJsonObject{{"sessionId", intProp("eigene Session-ID (nur nötig, wenn QTmux den aufrufenden Prozess keiner Session zuordnen kann; eine andere als die erkannte wird abgelehnt)")}},
                      {}));
    tools.append(tool("set_activity",
                      "Setzt den Dauer-Zustand DIESER Session, der den Sidebar-Ring faerbt: "
                      "'idle' (dim), 'busy' (gruen), 'waiting' (amber = wartet/blockiert), "
                      "'error' (rot). Fuer Agenten-TUIs, die keine OSC-133-Marker senden - so "
                      "zeigt der Punkt echten Zustand statt Dauergruen. Der Aufmerksamkeits-Puls "
                      "(needs_attention/question/error) liegt weiterhin darueber.",
                      QJsonObject{{"state", strProp("'idle' | 'busy' | 'waiting' | 'error'")},
                                  {"sessionId", intProp("eigene Session-ID (nur nötig, wenn QTmux den aufrufenden Prozess keiner Session zuordnen kann; eine andere als die erkannte wird abgelehnt)")}},
                      QJsonArray{"state"}));
    tools.append(tool("set_agent_session",
                      "Meldet die Kennung IHRER laufenden Unterhaltung (z. B. die eigene "
                      "Session-/Conversation-ID). QTmux legt sie an Ihrem Pane ab und startet "
                      "Sie beim naechsten Programmstart mit genau dieser Unterhaltung wieder - "
                      "sofern der Anwender 'Unterhaltung fortsetzen: gemeldete Sitzung' gewaehlt "
                      "hat. QTmux kann die ID NICHT selbst ermitteln (Sie sind ein fremdes "
                      "Programm im PTY), und sie aendert sich bei /resume oder /clear: melden Sie "
                      "sie darum beim Start und nach jedem Wechsel erneut. Leerer Wert loescht sie.",
                      QJsonObject{{"ref", strProp("Kennung der Unterhaltung (Buchstaben, Ziffern und . _ : -, hoechstens 128 Zeichen)")},
                                  {"model", strProp("optional: das Modell der Unterhaltung, als Auskunft am Pane")},
                                  {"modelSwitched", boolProp("optional, nur mit model: true, wenn Sie gerade auf dieses Modell gewechselt haben und jeden Wechsel so melden")},
                                  {"sessionId", intProp("eigene Session-ID (nur nötig, wenn QTmux den aufrufenden Prozess keiner Session zuordnen kann; eine andere als die erkannte wird abgelehnt)")}},
                      QJsonArray{"ref"}));
    tools.append(tool("subscribe_events",
                      "Abonniert Agenten-Ereignisse für DIESE Session. Ohne Filter werden alle "
                      "Ereignisse aller anderen Sessions empfangen; optional auf Quell-Sessions "
                      "und/oder Ereignisarten einschränken. Danach mit wait_for_events abholen. "
                      "Die Antwort nennt je Quelle, ob sie existiert und ob sie bisher je ein "
                      "Ereignis gemeldet hat (hasPostedEvents) — denn geliefert wird nur, was "
                      "Quellen SELBST senden (post_event / OSC 777;qtmux-event). Steht "
                      "sourcesWithEventsSoFar auf 0, wird wait_for_events aller Voraussicht "
                      "nach nichts bringen; dann erst die Quellseite einrichten (docs/MCP.md).",
                      QJsonObject{{"sessionId", intProp("eigene Session-ID (nur nötig, wenn QTmux den aufrufenden Prozess keiner Session zuordnen kann; eine andere als die erkannte wird abgelehnt)")},
                                  {"sources", arrProp("integer", "nur diese Quell-Session-IDs (leer/fehlt = alle)")},
                                  {"kinds", arrProp("string", "nur diese Arten: done/question/error/info (leer = alle)")}},
                      {}));
    tools.append(tool("unsubscribe_events",
                      "Hebt das Ereignis-Abo DIESER Session wieder auf.",
                      QJsonObject{{"sessionId", intProp("eigene Session-ID (nur nötig, wenn QTmux den aufrufenden Prozess keiner Session zuordnen kann; eine andere als die erkannte wird abgelehnt)")}},
                      {}));
    tools.append(tool("list_subscriptions",
                      "Listet alle aktiven Ereignis-Abos ({subscriberSessionId, sources, kinds}).",
                      {}, {}));
    // QTMUX-162: Zustellbeleg für send_message, auf beiden Wegen (Absender können alte
    // Clients sein).
    tools.append(tool("message_status",
                      "Fragt nach, was aus einer mit send_message geschickten Nachricht wurde "
                      "(messageId aus dessen Antwort; nur der Absender bekommt Auskunft). state: "
                      "'buffered' (wartet auf den nächsten Posteingangs-Task), 'completed' (liegt "
                      "im Task, vom Client des Empfängers noch NICHT abgeholt), 'fetched' (der "
                      "Client hat sie abgeholt — Zustellbeleg an den Client, KEIN Lesebeleg), "
                      "'direct' bzw. 'fell-back' (ging über Sitzungs-Socket oder Warteschlange, "
                      "Feld via), 'failed' (nicht zugestellt, Feld detail), 'unknown' (älter als "
                      "1 h oder QTmux wurde neu gestartet).",
                      QJsonObject{{"messageId", strProp("Kennung aus der Antwort von send_message")}},
                      QJsonArray{"messageId"}));
    // QTMUX-167 (Stufe 2): Auskunft über den eigenen Platz in Familie, Projekt und Rolle. Nur
    // lesend; den Aufbau ändert über MCP niemand (nur der Mensch in QTmux).
    tools.append(tool("whoami",
                      "Wer bin ich? Eigene Rolle (meta-coordinator, coordinator, worker, reviewer, "
                      "tester, none), Knoten (Projekt oder Familie), Projekt, Familie, vorgesetzte "
                      "Stelle (superior: human, session oder none, mit den Sitzungen, an die Sie "
                      "melden), Prüfprofil und Rechte je Handlungsart (yes, some, no, undetermined). "
                      "Dazu uid (dauerhafte Kennung) und sessionId (Nummer in dieser Laufzeit). "
                      "Ohne Zugehörigkeit: member=false, Sie arbeiten wie bisher ohne Rolle. Der "
                      "Aufrufer ist immer die Session des aufrufenden Prozesses; sessionId gilt nur "
                      "bei einer Verbindung aus dem Netz. rightsMode sagt, was die Rechte bewirken: "
                      "enforce = durchgesetzt (Unerlaubtes wird abgelehnt), log = nur mitgeschrieben, "
                      "off = nicht geprüft; die Stufe ändert nur der Mensch.",
                      QJsonObject{{"sessionId", intProp("eigene Session-ID (nur bei Verbindung aus dem Netz; eine abweichende wird abgelehnt)")}},
                      {}));
    tools.append(tool("list_team",
                      "Die Beteiligten, die Sie kennen: alle Sitzungen Ihres Projekts (bzw. Ihrer "
                      "Familie), wen Sie sehen dürfen und die Stellen, an die Sie melden: je {uid, "
                      "sessionId (-1 = gerade nicht offen), role, node {kind, id}, visible (sehen "
                      "und lesen erlaubt), superior (Sie melden dorthin, etwa mit send_message), "
                      "sameNode (derselbe Knoten)}, die eigene Session eingeschlossen. Kennen ist "
                      "kein Recht zum Lesen. Ohne Rolle: alle Sitzungen mit Zugehörigkeit.",
                      QJsonObject{{"sessionId", intProp("eigene Session-ID (nur bei Verbindung aus dem Netz; eine abweichende wird abgelehnt)")}},
                      {}));
    // QTMUX-169 (Stufe 4, Teil 3): Auftragsbuch. Wer was darf, entscheidet das Buch selbst
    // (taskbook::whoMay); eine Ablehnung kommt als isError mit {error:"task-denied", reason,
    // message}. Benachrichtigungen gehen über den Weg von send_message, nie in eine Eingabezeile.
    const QJsonObject taskRef{{"task", strProp("Kennung des Auftrags, etwa A-3")},
                              {"node", strProp("nur bei mehrdeutiger Kennung: project:<id> oder family:<id>")},
                              {"sessionId", intProp("eigene Session-ID (nur bei Verbindung aus dem Netz; eine abweichende wird abgelehnt)")}};
    auto withRef = [&taskRef](QJsonObject extra) {
        for (auto it = taskRef.begin(); it != taskRef.end(); ++it) extra.insert(it.key(), it.value());
        return extra;
    };
    tools.append(tool("task_assign",
                      "Vergibt einen Auftrag an eine Sitzung (Coordinator an Sitzungen seines "
                      "Projekts, Meta-Coordinator an Coordinators seiner Familie). Antwort: der "
                      "Auftrag {id, state, title, pointer, recipient, assigner, gates, …}. Der "
                      "Empfänger bekommt eine Nachricht mit der Kennung.",
                      QJsonObject{{"to", intProp("Session-ID des Empfängers")},
                                  {"title", strProp("kurzer Titel, eine Zeile")},
                                  {"pointer", strProp("optional: Verweis auf den Auftragstext (Pfad, Ticket)")},
                                  {"partOf", strProp("optional: Kennung des Familien-Auftrags, zu dem dieser gehört (A-3); nur ein offener, den Sie selbst erhalten haben")},
                                  {"sessionId", intProp("eigene Session-ID (nur bei Verbindung aus dem Netz; eine abweichende wird abgelehnt)")}},
                      QJsonArray{"to", "title"}));
    const auto shipmentProp = [](const char *text) {
        QJsonArray kinds;
        for (const taskbook::Shipment::Kind k : taskbook::allShipmentKinds()) kinds.append(taskbook::shipmentKey(k));
        return QJsonObject{{"type", "object"},
                           {"description", QString::fromUtf8(text)},
                           {"properties", QJsonObject{{"kind", QJsonObject{{"type", "string"}, {"enum", kinds}}},
                                                      {"target", strProp("kurzes Ziel, etwa Zweig oder Version")}}},
                           {"required", QJsonArray{"kind", "target"}}};
    };
    tools.append(tool("task_report",
                      "Meldet den Stand eines Auftrags: in-progress und in-review nur der Empfänger "
                      "(in-review mit commit; ein neuer Commit macht frühere Urteile ungültig), "
                      "released und withdrawn der Auftraggeber. Die Prüfer und der Auftraggeber "
                      "bekommen eine Nachricht. Mit shipment sagen Sie, was ausgeliefert werden soll; ohne "
                      "state ändert der Aufruf nur diese Angabe (Empfänger oder Auftraggeber). QTmux "
                      "verhindert kein Pushen; das Buch hält fest, wer was gemeldet hat.",
                      withRef({{"state", strProp("in-progress, in-review, released oder withdrawn; darf nur mit shipment fehlen")},
                               {"shipment", shipmentProp("was ausgeliefert wird, zu in-review oder allein. Nach erteilter Freigabe lässt eine Änderung sie verfallen")},
                               {"commit", strProp("Commit (7 bis 64 Hex-Zeichen), Pflicht bei in-review")},
                               {"branch", strProp("optional: Zweig")},
                               {"text", strProp("optional: Notiz")}}),
                      QJsonArray{"task"}));
    tools.append(tool("task_verdict",
                      "Urteil über einen Prüfschritt der Prüfkette, nur für den gemeldeten Commit. Nur "
                      "Reviewer bzw. Tester des Projekts oder seiner Familie mit passendem Prüfprofil, "
                      "nie über den eigenen Auftrag. Die Reihenfolge gilt: Ein Schritt ist erst dran, wenn "
                      "alle davor bestanden oder ausgenommen sind (sonst not-its-turn). Was zu prüfen "
                      "ist, steht bei Ihrem Schritt in list_tasks unter instructions.",
                      withRef({{"gate", strProp("Prüfschritt: Kennung (gate) oder Name aus list_tasks; solange eindeutig, auch test oder review:<profil>")},
                               {"commit", strProp("der Commit, der zur Prüfung steht")},
                               {"submission", intProp("Nummer der Vorlage, die Sie geprüft haben (aus list_tasks bzw. der Nachricht); Pflicht, wenn derselbe Commit schon einmal zur Prüfung stand")},
                               {"verdict", strProp("passed oder flagged")},
                               {"finding", strProp("Befund (bei flagged erwartet)")}}),
                      QJsonArray{"task", "gate", "commit", "verdict"}));
    tools.append(tool("task_request_exception",
                      "Bittet den Menschen um eine Ausnahme von einem Prüfschritt (Auftraggeber oder "
                      "Empfänger). Erteilen oder ablehnen kann nur der Mensch in QTmux.",
                      withRef({{"gate", strProp("Prüfschritt, wie bei task_verdict")},
                               {"reason", strProp("Begründung")}}),
                      QJsonArray{"task", "gate"}));
    tools.append(tool("task_release",
                      "Gibt die Auslieferung eines freigegebenen Auftrags frei (approve) oder gibt "
                      "ihn zur Nachbesserung zurück (send-back). Nur die Stelle, die die "
                      "Auslieferungsregel des Projekts nennt.",
                      withRef({{"action", strProp("approve oder send-back")},
                               {"commit", strProp("bei approve Pflicht: der gemeldete Commit, den Sie "
                                                  "freigeben (sonst commit-missing bzw. commit-mismatch)")},
                               {"shipment", shipmentProp("bei approve Pflicht, sobald der Auftrag eine Angabe trägt: genau diese (sonst shipment-unseen)")},
                               {"text", strProp("optional: Begründung")}}),
                      QJsonArray{"task", "action"}));
    tools.append(tool("list_tasks",
                      "Die Aufträge, die Sie sehen dürfen (Ihr Projekt bzw. Ihre Familie), neueste "
                      "zuerst; je Auftrag {id, node, state, title, recipient, assigner, commit, "
                      "gates [{gate, number, name, kind, state: open, passed, flagged, waived, waitsFor?, "
                      "instructions?}], exceptions, release, "
                      "shipment {stated, kind, target, text}, history}. Abgeschlossene nur mit all=true. Antwort {tasks, total, offset, "
                      "next?}: höchstens limit (Vorgabe 25, bis 100) ab offset; next ist der offset "
                      "der nächsten Seite.",
                      QJsonObject{{"all", boolProp("auch ausgelieferte und zurückgezogene")},
                                  {"limit", intProp("optional: höchstens so viele (1 bis 100, Vorgabe 25)")},
                                  {"offset", intProp("optional: ab dem wievielten (Vorgabe 0)")},
                                  {"sessionId", intProp("eigene Session-ID (nur bei Verbindung aus dem Netz; eine abweichende wird abgelehnt)")}},
                      {}));
    if (modern) {
        // Nur in der Fassung 2026-07-28: Diese Werkzeuge antworten mit einem MCP-Task,
        // den der alte Weg nicht kennt.
        tools.append(tool("await_events",
                          "MCP-Task: wartet im Hintergrund auf abonnierte Agenten-Ereignisse "
                          "(Task-Form von wait_for_events, ohne 55-s-Grenze). Kehrt sofort mit "
                          "einem Task zurück; der Client meldet das Ergebnis, sobald ein Ereignis "
                          "vorliegt: {events:[{sourceSessionId, kind, text, timestamp, seq}], "
                          "nextSeq}. Danach mit afterSeq=nextSeq neu aufrufen. Voraussetzung: "
                          "subscribe_events. Es kommt nur an, was Quellen selbst melden "
                          "(post_event, OSC 777;qtmux-event).",
                          QJsonObject{{"sessionId", intProp("eigene Session-ID (nur nötig, wenn QTmux den aufrufenden Prozess keiner Session zuordnen kann)")},
                                      {"afterSeq", intProp("nur Ereignisse mit seq > afterSeq (Standard: ab jetzt)")}},
                          {}));
        tools.append(tool("await_message",
                          "MCP-Task: Posteingang IHRER Session. Kehrt sofort mit einem Task "
                          "zurück; er endet mit der nächsten Nachricht, die eine andere Session "
                          "per send_message an Sie schickt (gepufferte kommen alle zusammen, in "
                          "Reihenfolge, je mit Absender). Nach JEDER Nachricht erneut aufrufen, "
                          "sonst gehen weitere Nachrichten nach 60 s über den Sitzungs-Socket oder "
                          "die Warteschlange. Je Session gilt nur der zuletzt gestellte "
                          "Posteingang.",
                          QJsonObject{{"sessionId", intProp("eigene Session-ID (nur bei Verbindung aus dem Netz)")}},
                          {}));
    }
    return QJsonObject{{"tools", tools}};
}

// --- send_message: Direktweg und Antwort-Hinweis -------------------------------

bool McpServer::isBareShell(Session *target, bool *unclear) {
    // (Nur auf Plattformen, deren Prozessliste QTmux lesen kann — anderswo wäre „leer“
    // keine Messung.)
#if defined(Q_OS_MACOS) || defined(Q_OS_LINUX) || defined(Q_OS_WIN)
    if (!target || target->type() != Session::Type::Shell || target->processId() <= 0) return false;
    const procinfo::Below found = s_below(target->processId());
    if (unclear) *unclear = found == procinfo::Below::Unclear;
    return found != procinfo::Below::Proven;
#else
    Q_UNUSED(target)
    Q_UNUSED(unclear)
    return false;
#endif
}

// Hinweis für den Empfänger, wie er antwortet — als LETZTE Zeile, weil der Mensch
// dort nur die erste Zeile als Vorschau sieht.
// 🔑 Der Zusatz „nicht per SendMessage“ ist gemessen nötig (2026-11-15): Ohne ihn
// suchte der Empfänger in seiner eigenen Sitzungsliste nach einem ähnlich
// benannten Ziel — und fand dort fremde, echte Sitzungen.
static QString replyHintFor(const QString &from, int senderId) {
    return senderId > 0
        ? QStringLiteral("[Zugestellt von QTmux, Absender ist QTmux-Session %1. Das ist "
                         "keine Claude-Sitzung: nicht per SendMessage antworten und keine "
                         "ähnlich benannte Sitzung anschreiben. Antworten geht mit dem "
                         "QTmux-MCP-Werkzeug send_message, id %2.]")
              .arg(from).arg(senderId)
        : QStringLiteral("[Zugestellt von QTmux, Absender unbekannt (kein Prozess einer "
                         "QTmux-Session). Nicht per SendMessage antworten.]");
}

McpServer::DirectDelivery McpServer::deliverDirect(Session *target, int targetId,
                                                   const QString &body, const QString &from,
                                                   int senderId) {
    DirectDelivery out;
    QJsonObject r;
    QString reason;
    if (!target->hasAgentInbox()) {
        reason = QStringLiteral("Die Ziel-Session hat keinen Nachrichten-Eingang gemeldet "
                                "(set_agent_inbox).");
    } else if (body.toUtf8().size() > agentinbox::kMaxTextBytes) {
        reason = QStringLiteral("Die Nachricht ist für den Eingang zu lang (mehr als %1 Bytes).")
                     .arg(agentinbox::kMaxTextBytes);
    } else {
        const QByteArray frame = agentinbox::claudeCodeFrame(
            body + QStringLiteral("\n\n") + replyHintFor(from, senderId),
            QStringLiteral("QTmux ") + from,
            QUuid::createUuid().toString(QUuid::WithoutBraces));
        // An das Objekt binden: Am Socket muss ein Prozess aus dem Prozessbaum
        // GENAU dieser Session lauschen.
        const qint64 shellPid = target->processId();
        const InboxDelivery d = deliverToInbox(
            target->agentInboxAddress(), frame, [shellPid](qint64 peerPid) {
                return shellPid > 0 && procinfo::ancestorPids(peerPid).contains(shellPid);
            });
        if (d.ok) {
            target->noteMessageDelivered(from);
            r.insert("via", QStringLiteral("inbox"));
            r.insert("status", QStringLiteral("handed-over"));
            const QString v = target->agentInboxVersion();
            if (v.isEmpty()
                || agentinbox::compareVersions(v, QLatin1String(agentinbox::kClaudeCodeVerifiedVersion)) != 0)
                r.insert("note",
                         QStringLiteral("Das Rahmenformat ist an Claude Code %1 belegt; die "
                                        "Ziel-Sitzung meldet %2. Ob die Nachricht dort "
                                        "ankommt, kann QTmux nicht prüfen.")
                             .arg(QLatin1String(agentinbox::kClaudeCodeVerifiedVersion),
                                  v.isEmpty() ? QStringLiteral("keine Fassung") : v));
            out.ok = true;
            out.fields = r;
            return out;
        }
        reason = QStringLiteral("Zustellung an den Eingang gescheitert: %1").arg(d.error);
        // Eine Gegenstelle, die nicht (mehr) trägt, nicht wieder versuchen — der
        // Agent meldet sie beim nächsten Start neu.
        target->clearAgentInbox();
    }
    // Rückfall: Warteschlange mit dem Schutz der Eingabe des Menschen. Der Text kommt
    // dort als getippte Eingabe an — die Kopfzeile sagt dem Empfänger, dass sie nicht
    // vom Menschen an seinem Terminal stammt.
    //
    // 🔑 Vorher eine Frage, die sich messen lässt: Läuft dort überhaupt ein Programm?
    // Steht die Session an der nackten Shell (kein Kindprozess), würde die Nachricht
    // als BEFEHL ausgeführt, Zeile für Zeile. Das ist genau der Fall „Agent beendet,
    // Socket weg“ — eine Nachricht an einen Agenten darf dann nicht zur Shell-Eingabe
    // werden. Wo QTmux es nicht messen kann (SSH, seriell, Plugin), bleibt es beim
    // Einreihen wie bei queue_text.
    // (Nur auf Plattformen, deren Prozessliste QTmux lesen kann — anderswo liefert
    // descendantPids immer leer, und „leer“ wäre dort keine Messung.)
    bool unclear = false;
    if (isBareShell(target, &unclear)) {
        if (unclear) {
            out.error = QStringLiteral(
                       "Nicht zugestellt. %1 Und ob in Session %2 ein Programm läuft, ließ sich nicht "
                       "feststellen: Steht dort nur die Shell, würde die Nachricht über die Eingabezeile "
                       "als Befehl ausgeführt. Der Agent dort kann seinen Eingang melden; für eine "
                       "Shell-Eingabe nehmen Sie queue_text.")
                       .arg(reason).arg(targetId);
            return out;
        }
        out.error = QStringLiteral(
                   "Nicht zugestellt. %1 Und in Session %2 läuft gerade kein Programm, "
                   "nur die Shell: Über die Eingabezeile würde die Nachricht dort als "
                   "Befehl ausgeführt. Starten Sie den Agenten (er meldet seinen Eingang "
                   "dann selbst) oder nehmen Sie für eine Shell-Eingabe queue_text.")
                   .arg(reason).arg(targetId);
        return out;
    }
    const QString queuedText =
        (senderId > 0 ? QStringLiteral("[QTmux-Nachricht von Session %1, nicht vom Menschen an "
                                "diesem Terminal getippt. Antworten: QTmux-MCP-Werkzeug "
                                "send_message mit id %2.]\n").arg(from).arg(senderId)
               : QStringLiteral("[QTmux-Nachricht, Absender unbekannt, nicht vom Menschen "
                                "an diesem Terminal getippt.]\n"))
        + body;
    const int before = target->queuedCount();
    if (!target->queueText(queuedText, from)) {
        out.error = QStringLiteral("Die Nachricht ließ sich nicht einreihen.");
        return out;
    }
    r.insert("via", QStringLiteral("queue"));
    r.insert("reason", reason);
    r.insert("status", target->queuedCount() > before ? QStringLiteral("queued")
                                                     : QStringLiteral("dispatched"));
    r.insert("ownerTyping", target->ownerTyping());
    r.insert("count", target->queuedCount());
    out.ok = true;
    out.fields = r;
    return out;
}

QJsonObject McpServer::callTool(const QString &name, const QJsonObject &args,
                                bool &isError, QString &text) {
    // N3: Änderungen am Aufbau während des Aufrufs haben diesen Aufrufer als Auslöser.
    ++m_toolCallDepth;
    const auto depthGuard = qScopeGuard([this] { --m_toolCallDepth; });
    // QTMUX-167: Rechte-Regel VOR der Ausführung. Im Protokollmodus lehnt sie nichts ab; unter
    // `enforce` (QTMUX-169, Teil 5) läuft ein abgelehntes Werkzeug nicht.
    const roleenforce::Verdict verdict = auditCall(name, args);
    if (verdict.refused) {
        isError = true;
        text = QString::fromUtf8(QJsonDocument(verdict.toJson()).toJson(QJsonDocument::Compact));
        return {};
    }
    const HierarchyStore *st = hierarchyStore();
    // QTMUX-213: „ohne Rolle“ nur, solange nicht durchgesetzt wird; abgelehnt, bevor etwas entsteht.
    const bool withoutRole = createsSession(name) && args.value("withoutRole").toBool();
    if (withoutRole && st && st->checkMode() == roleaudit::Mode::Enforce && roleenforce::hasSetup(st->hierarchy())) {
        isError = true;
        text = QString::fromUtf8(QJsonDocument(roleenforce::withoutRoleRefused().toJson()).toJson(QJsonDocument::Compact));
        return {};
    }
    const QJsonObject result = callToolBody(name, args, isError, text);
    if (!isError && st) {
        const roleaccess::Caller c = roleCaller(args);
        if (st->checkMode() == roleaudit::Mode::Enforce) trimForRole(name, c, text);
        if (!withoutRole) adoptCreatedSession(name, c, isError, text);
    }
    return result;
}

QJsonObject McpServer::callToolBody(const QString &name, const QJsonObject &args, bool &isError, QString &text) {
    isError = false;
    if (!m_sessions) {
        isError = true;
        text = QStringLiteral("Keine SessionModel-Instanz verbunden.");
        return {};
    }

    auto sessionInfo = [this](Session *s) {
        QJsonObject o{
            {"id", s->id()},
            {"title", s->title()},
            {"type", static_cast<int>(s->type())},
            {"activity", s->activityInt()},
            {"agentId", s->agentId()},
            {"agentSessionRef", s->agentSessionRef()},
            {"agentModel", s->agentModel()},
            {"agentModelSource", agentModelSourceName(s->agentModelSource())},
            {"uid", s->uid()},
            {"restoreOutcome", restoreOutcomeName(restoreOutcomeFromInt(s->restoreOutcome()))},
            {"needsAttention", s->needsAttention()},
            {"lastNotification", s->lastNotification()},
            {"mcpController", s->mcpController()},
            {"workingDir", s->workingDirectory()},
            {"group", s->group()},
            {"progressActive", s->progressActive()},
            {"progressState", s->progressState()},
            {"progressValue", s->progressValue()},
            // QTMUX-139: immer vorhanden, damit ein Orchestrator nicht zwischen
            // „steht nicht" und „alte QTmux-Fassung kennt das Feld nicht" raten muss.
            {"stalled", s->stalled()},
            // Vorrang des Menschen: immer vorhanden (gleiche Begründung wie `stalled`).
            {"ownerTyping", s->ownerTyping()},
            {"queued", s->queuedCount()},
            {"agentInbox", s->agentInboxKind()},
        };
        if (s->ownerTyping())
            o.insert("ownerTypingForMs",
                     static_cast<double>(QDateTime::currentMSecsSinceEpoch()
                                         - s->ownerTypingSinceMs()));
        if (s->queuedCount() > 0) {
            QJsonArray from;
            for (const QString &f : s->promptQueue()->senders()) from.append(f);
            o.insert("queuedFrom", from);
        }
        if (s->stalled()) {
            o.insert("stalledForMs", static_cast<double>(s->stalledForMs()));
            o.insert("stallNote", s->stallNote());
        }
        // Jüngstes Agenten-Ereignis dieser Session als Quelle (für Polling-Clients).
        const AgentEventHub::Event ev = AgentEventHub::instance()->latestFrom(s->id());
        if (ev.seq > 0) {
            o.insert("lastAgentEventKind", AgentEventHub::kindName(ev.kind));
            o.insert("lastAgentEventText", ev.text);
            o.insert("lastAgentEventSeq", static_cast<double>(ev.seq));
        }
        // QTMUX-167: Rolle und Knoten wie in whoami; immer vorhanden (role "none", node null).
        const QJsonObject pf = placementFields(s);
        o.insert("role", pf.value("role"));
        o.insert("node", pf.value("node"));
        return o;
    };

    // Inter-Agenten-Benachrichtigung: die Sitzung des Aufrufers. QTMUX-166: Der erkannte
    // Prozess schlägt das Argument `sessionId` (mcpaccess::resolveCaller); ein Widerspruch
    // wird abgelehnt, bevor eines der Werkzeuge unten für eine fremde Sitzung spricht.
    const int claimedId = args.value("sessionId").toInt(0);
    const mcpaccess::Caller who = mcpaccess::resolveCaller(m_callerSessionId, claimedId);
    static const QSet<QString> kSelfTools = {
        QStringLiteral("post_event"), QStringLiteral("needs_attention"),
        QStringLiteral("clear_attention"), QStringLiteral("set_agent_session"),
        QStringLiteral("set_activity"), QStringLiteral("subscribe_events"),
        QStringLiteral("unsubscribe_events"), QStringLiteral("set_agent_inbox")};
    if (who.conflict && kSelfTools.contains(name)) {
        isError = true;
        text = mcpaccess::callerConflictText(m_callerSessionId, claimedId);
        return {};
    }
    auto callerId = [&who]() { return who.id; };

    if (name == "post_event") {
        const int srcId = callerId();
        if (srcId <= 0) { isError = true; text = QStringLiteral("Keine Quell-Session (sessionId fehlt/unbekannt)."); return {}; }
        const QString kind = args.value("kind").toString(QStringLiteral("info"));
        const QString evText = args.value("text").toString();
        // Ueber die Quell-Session melden: das speist den Ereignis-Bus, spiegelt die Notiz in
        // die Sidebar UND weckt bei question/error den Aufmerksamkeits-Puls (frueher fehlte
        // Letzteres beim MCP-Weg — Ereignis kam an, aber die Kachel pulste nicht). Fallback
        // auf den Hub direkt, falls die Session nicht (mehr) existiert.
        if (Session *s = m_sessions ? m_sessions->sessionById(srcId) : nullptr)
            s->reportAgentEvent(kind, evText);
        else
            AgentEventHub::instance()->postEvent(srcId, AgentEventHub::kindFromString(kind), evText);
        text = QStringLiteral("ok");
        return {};
    }
    if (name == "needs_attention") {
        const int srcId = callerId();
        if (srcId <= 0) { isError = true; text = QStringLiteral("Keine Quell-Session (sessionId fehlt/unbekannt)."); return {}; }
        Session *s = m_sessions ? m_sessions->sessionById(srcId) : nullptr;
        if (!s) { isError = true; text = QStringLiteral("Unbekannte Session-ID: %1.").arg(srcId); return {}; }
        s->flagAttention(args.value("text").toString());
        text = QStringLiteral("ok");
        return {};
    }
    if (name == "clear_attention") {
        const int srcId = callerId();
        if (srcId <= 0) { isError = true; text = QStringLiteral("Keine Quell-Session (sessionId fehlt/unbekannt)."); return {}; }
        Session *s = m_sessions ? m_sessions->sessionById(srcId) : nullptr;
        if (!s) { isError = true; text = QStringLiteral("Unbekannte Session-ID: %1.").arg(srcId); return {}; }
        s->clearAttention();
        text = QStringLiteral("ok");
        return {};
    }
    if (name == "set_agent_session") {
        const int srcId = callerId();
        if (srcId <= 0) { isError = true; text = QStringLiteral("Keine Quell-Session (sessionId fehlt/unbekannt)."); return {}; }
        const int row = m_sessions ? m_sessions->rowForId(srcId) : -1;
        if (row < 0) { isError = true; text = QStringLiteral("Unbekannte Session-ID: %1.").arg(srcId); return {}; }
        // Die Kennung steht beim nächsten Start in einer Startzeile: nur annehmen, was
        // dort hinein darf. Abgelehntes ändert nichts (QTMUX-166).
        const QString ref = args.value("ref").toString().trimmed();
        const QString model = args.value("model").toString().trimmed();
        if (!ref.isEmpty() && !AgentRegistry::isSafeSessionRef(ref)) {
            isError = true;
            text = QStringLiteral("ref: erlaubt sind Buchstaben, Ziffern und . _ : - (hoechstens 128 Zeichen).");
            return {};
        }
        if (!model.isEmpty() && !AgentRegistry::isSafeModelName(model)) {
            isError = true;
            text = QStringLiteral("model: erlaubt sind Buchstaben, Ziffern und . _ : - / @ [ ] (hoechstens 128 Zeichen).");
            return {};
        }
        m_sessions->setAgentSessionRef(row, ref);
        if (!model.isEmpty())
            m_sessions->setAgentModel(row, model, args.value("modelSwitched").toBool() ? AgentModelSource::Switched
                                                                                       : AgentModelSource::Start);
        else if (Session *s = m_sessions->sessionById(srcId))
            s->noteReportWithoutModel();   // etwa nach /clear: Der letzte Wert bleibt, gilt aber nicht als aktuell
        text = QStringLiteral("ok");
        return {};
    }
    if (name == "set_activity") {
        const int srcId = callerId();
        if (srcId <= 0) { isError = true; text = QStringLiteral("Keine Quell-Session (sessionId fehlt/unbekannt)."); return {}; }
        const QString st = args.value("state").toString().toLower();
        if (st != QLatin1String("idle") && st != QLatin1String("busy")
            && st != QLatin1String("waiting") && st != QLatin1String("error")) {
            isError = true; text = QStringLiteral("state muss 'idle', 'busy', 'waiting' oder 'error' sein.");
            return {};
        }
        Session *s = m_sessions ? m_sessions->sessionById(srcId) : nullptr;
        if (!s) { isError = true; text = QStringLiteral("Unbekannte Session-ID: %1.").arg(srcId); return {}; }
        s->requestActivity(st);
        text = QStringLiteral("ok");
        return {};
    }
    if (name == "subscribe_events") {
        const int subId = callerId();
        if (subId <= 0) { isError = true; text = QStringLiteral("Keine Subscriber-Session (sessionId fehlt/unbekannt)."); return {}; }
        QStringList kinds;
        for (const QJsonValue &v : args.value("kinds").toArray()) kinds << v.toString();
        const QJsonArray sources = args.value("sources").toArray();
        AgentEventHub::instance()->subscribe(subId, sources.toVariantList(), kinds);

        // QTMUX-30: Statt bloß „ok" auch sagen, WORAUF man da wartet. Ob eine Quelle
        // je Ereignisse senden wird, kann QTmux nicht wissen — belegbar ist nur, ob sie
        // es bisher getan hat. Genau diese Auskunft fehlte, als ein Controller seinen
        // Arbeitsablauf auf ein Aufwachen ausrichtete, das nie kam.
        QJsonArray srcInfo;
        auto describe = [this](int sid) {
            return QJsonObject{
                {"sessionId", sid},
                {"exists", m_sessions->sessionById(sid) != nullptr},
                {"hasPostedEvents", AgentEventHub::instance()->latestFrom(sid).seq > 0}};
        };
        if (sources.isEmpty()) {
            for (Session *o : m_sessions->sessions())
                if (o->id() != subId) srcInfo.append(describe(o->id()));
        } else {
            for (const QJsonValue &v : sources) srcInfo.append(describe(v.toInt()));
        }
        const int capable = eventCapableSources(subId);
        QJsonObject res{{"ok", true},
                        {"subscriberSessionId", subId},
                        {"sources", srcInfo},
                        {"sourcesWithEventsSoFar", capable}};
        if (capable == 0) res.insert(QStringLiteral("hinweis"), kNoSourceHint);
        text = QString::fromUtf8(QJsonDocument(res).toJson(QJsonDocument::Compact));
        return {};
    }
    if (name == "unsubscribe_events") {
        const int subId = callerId();
        if (subId <= 0) { isError = true; text = QStringLiteral("Keine Subscriber-Session (sessionId fehlt/unbekannt)."); return {}; }
        AgentEventHub::instance()->unsubscribe(subId);
        text = QStringLiteral("ok");
        return {};
    }
    if (name == "list_subscriptions") {
        text = QString::fromUtf8(QJsonDocument(
            QJsonArray::fromVariantList(AgentEventHub::instance()->subscriptions()))
                                     .toJson(QJsonDocument::Compact));
        return {};
    }

    // QTMUX-167: Auskunft „wer bin ich“ und Team-Liste. Nur lesend. Der Aufrufer ergibt sich
    // allein aus resolveCaller: Ein `sessionId`, das dem erkannten Prozess widerspricht, wird
    // abgelehnt und ändert die Auskunft nie.
    if (name.startsWith(QLatin1String("task_")) || name == QLatin1String("list_tasks")) {
        if (who.conflict) {
            isError = true;
            text = mcpaccess::callerConflictText(m_callerSessionId, claimedId);
            return {};
        }
        callTaskTool(name, args, isError, text);
        return {};
    }
    if (name == "whoami" || name == "list_team") {
        if (who.conflict) {
            isError = true;
            text = mcpaccess::callerConflictText(m_callerSessionId, claimedId);
            return {};
        }
        const roleaccess::Caller rc = roleCaller(args);
        static const hierarchy::Hierarchy kEmpty;
        HierarchyStore *st = hierarchyStore();
        const hierarchy::Hierarchy &h = st ? st->hierarchy() : kEmpty;
        // Laufzeitnummer zu einer Kennung (-1 = gerade keine offene Sitzung).
        auto liveId = [this](const QString &uid) {
            if (!uid.isEmpty())
                for (Session *x : m_sessions->sessions())
                    if (x->uid() == uid) return x->id();
            return -1;
        };
        // N7: `running` sagt ausdrücklich, ob die Sitzung gerade läuft. Eine Zugehörigkeit
        // fällt nur beim Schließen weg; eine Sitzung, die nicht zurückkam, steht weiter im
        // Bestand, und niemand soll das aus `sessionId: -1` deuten müssen.
        auto withRun = [&liveId](QJsonObject e) {
            const int id = liveId(e.value("uid").toString());
            e.insert("sessionId", id);
            e.insert("running", id > 0);
            return e;
        };
        if (name == "whoami") {
            QJsonObject o = roleaccess::whoAmI(h, rc);
            const int own = rc.kind == roleaccess::Caller::Kind::Session ? liveId(rc.sessionUid) : -1;
            o.insert("sessionId", own);
            o.insert("running", own > 0);
            if (st) o.insert("rightsMode", roleaudit::modeKey(st->checkMode()));   // bei jedem Aufruf der geltende Stand
            QJsonObject sup = o.value("superior").toObject();
            QJsonArray reports;
            for (const QJsonValue &v : sup.value("sessions").toArray()) reports.append(withRun(v.toObject()));
            sup.insert("sessions", reports);
            o.insert("superior", sup);
            // Tranche 5: Zustellstand des Rollenbriefs, nur für eine Sitzung mit Rolle (sonst
            // bleibt die Antwort wie vorher). `text` ist der Brief, wie er jetzt lautet.
            if (rc.kind == roleaccess::Caller::Kind::Session && st) {
                const QString brief = rolebrief::briefFor(h, rc.sessionUid,
                                                          [this](const QString &u) { return liveSessionNumber(u); }, st->checkMode());
                if (!brief.isEmpty()) {
                    QJsonObject b = st->briefStateJson(rc.sessionUid);
                    b.insert("text", brief);
                    o.insert("brief", b);
                }
            }
            // QTMUX-169: die eigenen offenen Aufträge (nur, wenn es welche gibt; sonst bleibt die
            // Antwort wie vorher).
            if (rc.kind == roleaccess::Caller::Kind::Session) {
                if (const TaskBookStore *ts = taskStore()) {
                    QJsonArray mine;
                    QList<taskbook::Task> open = ts->book().openFor(rc.sessionUid);
                    open.removeIf([&](const taskbook::Task &t) { return !taskbook::holdsRecipientSeat(h, t); });   // G2, H3
                    for (const taskbook::Task &t : open) {
                        if (mine.size() >= kListTasksDefault) break;   // D4: der Rest über list_tasks
                        mine.append(withUndelivered(
                            ts->book().taskJson(h, t, [this](const QString &u) { return liveSessionNumber(u); }, &rc),
                            rc, t.ref));
                    }
                    if (!mine.isEmpty()) o.insert("tasks", mine);
                    if (open.size() > mine.size()) o.insert("tasksMore", int(open.size() - mine.size()));
                    // J6: Verluste zu Aufträgen, die es im Buch nicht mehr gibt; ohne deren Kennung.
                    if (const int lost = takeLostWithoutTask(rc); lost > 0) o.insert("lostNotices", lost);
                }
            }
            text = QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
            return {};
        }
        QJsonArray team;
        for (const QJsonValue &v : roleaccess::teamOf(h, rc)) team.append(withRun(v.toObject()));
        text = QString::fromUtf8(QJsonDocument(team).toJson(QJsonDocument::Compact));
        return {};
    }

    if (name == "list_sessions") {
        QJsonArray arr;
        for (Session *s : m_sessions->sessions()) arr.append(sessionInfo(s));
        text = QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
        return {};
    }
    if (name == "list_shells") {
        text = QString::fromUtf8(QJsonDocument(
            QJsonArray::fromVariantList(m_sessions->availableShells())).toJson(QJsonDocument::Compact));
        return {};
    }
    if (name == "get_server_info") {
        text = QString::fromUtf8(QJsonDocument(serverInfo()).toJson(QJsonDocument::Compact));
        return {};
    }
    if (name == "list_serial_ports") {
        QJsonArray arr;
        for (const QString &p : m_sessions->availableSerialPorts()) arr.append(p);
        text = QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
        return {};
    }
    if (name == "list_plugins") {
        text = QString::fromUtf8(QJsonDocument(
            QJsonArray::fromVariantList(PluginHost::instance().backendTypesVariant()))
                                     .toJson(QJsonDocument::Compact));
        return {};
    }
    if (name == "create_session") {
        const QString type = args.value("type").toString(QStringLiteral("shell"));
        const QString loginScript = args.value("loginScript").toString();
        int row = -1;
        if (type == "serial") {
            row = m_sessions->createSerialSession(args.value("port").toString(),
                                                  args.value("baud").toInt(115200),
                                                  loginScript);
        } else if (type == "ssh") {
            // 'port' kann als Zahl oder String kommen; default 22.
            const int sshPort = args.value("port").isDouble()
                                    ? args.value("port").toInt(22)
                                    : args.value("port").toString().toInt();
            row = m_sessions->createSshSession(args.value("host").toString(),
                                               sshPort > 0 ? sshPort : 22,
                                               args.value("user").toString(),
                                               args.value("identity").toString(),
                                               loginScript);
        } else if (type == "plugin") {
            row = m_sessions->createPluginSession(args.value("pluginId").toString(),
                                                  args.value("typeId").toString());
        } else {
            row = m_sessions->createShellSession(args.value("cwd").toString(),
                                                 args.value("program").toString(),
                                                 loginScript);
        }
        if (row < 0) { isError = true; text = QStringLiteral("Erstellung fehlgeschlagen."); return {}; }
        auto *s = static_cast<Session *>(m_sessions->sessionAt(row));
        // Bewusst KEIN focusRequested: Der Fokus bleibt, wo der Mensch gerade tippt.
        // QML packt die Session synchron in ein Window und aktiviert es nur auf Wunsch.
        emit sessionCreated(row, args.value("focus").toBool(false));
        text = QString::number(s ? s->id() : -1);
        return {};
    }
    // Absender, wie QTmux ihn SELBST bestimmt: die Session, in deren Prozessbaum der
    // aufrufende Client läuft. Bewusst NICHT das `sessionId`-Argument — das kann jeder
    // Aufrufer frei setzen, und ein Absender, den der Absender wählt, ist keiner.
    auto callerLabel = [this]() -> QString {
        if (m_callerSessionId <= 0) return QStringLiteral("unbekannt");
        Session *c = m_sessions->sessionById(m_callerSessionId);
        const QString title = c ? c->title() : QString();
        return agentinbox::frameSenderName(
            QStringLiteral("#%1 %2").arg(m_callerSessionId).arg(title));
    };

    if (name == "set_agent_inbox") {
        const int selfId = callerId();
        Session *self = selfId > 0 ? m_sessions->sessionById(selfId) : nullptr;
        if (!self) {
            isError = true;
            text = QStringLiteral("Keine eigene Session (sessionId fehlt/unbekannt).");
            return {};
        }
        const QString address = args.value("address").toString();
        if (address.isEmpty()) {
            self->clearAgentInbox();
            text = QStringLiteral("{\"sessionId\":%1,\"registered\":false}").arg(selfId);
            return {};
        }
        const QString kind = args.value("kind").toString();
        const QString problem = agentinbox::endpointProblem(kind, address);
        if (!problem.isEmpty()) { isError = true; text = problem; return {}; }
        self->setAgentInbox(kind, address, args.value("version").toString());
        scheduleNoticeFlush(selfId);   // D3: gemeldeter Sitzungs-Socket
        text = QString::fromUtf8(QJsonDocument(QJsonObject{
            {"sessionId", selfId}, {"registered", true}, {"kind", kind}})
                                     .toJson(QJsonDocument::Compact));
        return {};
    }

    if (name == "send_message") {
        const int targetId = args.value("id").toInt();
        Session *target = m_sessions->sessionById(targetId);
        if (!target) {
            isError = true;
            text = QStringLiteral("Unbekannte Ziel-Session (id %1). IDs liefert list_sessions.")
                       .arg(targetId);
            return {};
        }
        const QString body = args.value("text").toString();
        if (body.trimmed().isEmpty()) {
            isError = true;
            text = QStringLiteral("Leere Nachricht wird nicht zugestellt.");
            return {};
        }
        const QString from = callerLabel();
        const int senderId = m_callerSessionId;
        // Text für den Posteingangs-Task: Absender vorn, Antwort-Hinweis hinten (wie beim
        // Sitzungs-Socket, dort trägt der Rahmen den Absender als Namen).
        const QString taskText = QStringLiteral("Nachricht von QTmux-Session %1:\n\n").arg(from)
                                 + body + QStringLiteral("\n\n") + replyHintFor(from, senderId);
        // Text nur behalten, wenn die Nachricht überhaupt in einen Task passt; sonst trägt
        // der Beleg nur den Weg (Regel: Belege halten keinen Text, den kein Weg mehr braucht).
        const bool fitsTask = body.toUtf8().size() <= agentinbox::kMaxTextBytes;
        const QString msgId = m_taskStore.recordMessage(senderId, targetId, fitsTask ? taskText : QString(),
                                                        fitsTask ? body : QString(), from);
        QJsonObject r{{"from", from}, {"messageId", msgId}};

        // (1) Posteingangs-Task (QTMUX-162). Nur ein LEBENDER Task zählt (zuletzt
        // abgefragt vor höchstens 3 Abfragetakten, TaskStore::isLive): Nach /exit fragt
        // niemand mehr, und eine Nachricht in einem Task, den keiner abholt, wäre schlechter
        // als jeder Rückfall.
        QString taskSkip;
        if (!fitsTask) {
            taskSkip = QStringLiteral("Die Nachricht ist für einen Task zu lang (mehr als %1 Bytes).")
                           .arg(agentinbox::kMaxTextBytes);
            // Regel: Keine Nachricht überholt gepufferte; erst der Puffer in Reihenfolge.
            if (m_taskStore.hasBuffered(targetId))
                flushBuffered(targetId, QStringLiteral("Eine folgende Nachricht war für den Task zu lang."));
        } else {
            const QString live = m_taskStore.liveInboxOf(targetId);
            if (!live.isEmpty() && !m_taskStore.hasBuffered(targetId)) {
                const TaskStore::Message *m = m_taskStore.message(msgId);
                completeInbox(live, {*m});
                r.insert("via", QStringLiteral("task"));
                r.insert("status", QStringLiteral("completed"));
                r.insert("note", QStringLiteral("Liegt im Posteingangs-Task der Ziel-Session. Ob ihr "
                                                "Client sie abgeholt hat, sagt message_status."));
                text = QString::fromUtf8(QJsonDocument(r).toJson(QJsonDocument::Compact));
                return {};
            }
            // (1b) Der Empfänger stellt seinen Posteingang gerade neu (oder ein Puffer
            // wartet schon): anhängen, damit die Reihenfolge bleibt.
            // Läuft beim Empfänger kein Programm mehr (nur die Shell), wartet dort niemand:
            // dann nicht puffern, sondern gleich den Direktweg, der das ehrlich ablehnt —
            // eine als „gepuffert“ angenommene Nachricht scheiterte sonst später still.
            if ((!live.isEmpty() || m_taskStore.hasBuffered(targetId)
                 || m_taskStore.inboxRecentlySeen(targetId))
                && !(live.isEmpty() && isBareShell(target))) {
                if (m_taskStore.buffer(msgId)) {
                    ensureTaskTimer();
                    r.insert("via", QStringLiteral("task-buffer"));
                    r.insert("status", QStringLiteral("buffered"));
                    r.insert("graceMs", static_cast<double>(m_taskStore.limits().mailboxGraceMs));
                    text = QString::fromUtf8(QJsonDocument(r).toJson(QJsonDocument::Compact));
                    return {};
                }
                // Puffer voll: erst die gepufferten in Reihenfolge über den Direktweg, dann
                // diese — sonst überholte sie bis zu 32 ältere.
                taskSkip = QStringLiteral("Der Puffer der Ziel-Session ist voll; die gepufferten "
                                          "Nachrichten gingen vorher in Reihenfolge hinaus.");
                flushBuffered(targetId, QStringLiteral("Puffer voll."));
            }
        }

        // (2)/(3) Sitzungs-Socket, sonst Warteschlange (Verhalten bis 1.10.1).
        const DirectDelivery d = deliverDirect(target, targetId, body, from, senderId);
        if (!d.ok) {
            m_taskStore.markFailed(msgId, d.error);
            isError = true;
            text = d.error;
            return {};
        }
        for (auto it = d.fields.constBegin(); it != d.fields.constEnd(); ++it) r.insert(it.key(), it.value());
        if (!taskSkip.isEmpty()) r.insert("taskPath", taskSkip);
        m_taskStore.markDirect(msgId, d.fields.value("via").toString(), d.fields.value("status").toString(),
                               false);
        text = QString::fromUtf8(QJsonDocument(r).toJson(QJsonDocument::Compact));
        return {};
    }

    if (name == "message_status") {
        const QString mid = args.value("messageId").toString();
        const TaskStore::Message *m = m_taskStore.message(mid);
        // Nur der Absender bekommt Auskunft; eine fremde Kennung sieht aus wie eine
        // unbekannte (sie verrät nicht, dass es sie gibt).
        if (!m || (m->sender > 0 && m->sender != m_callerSessionId)) {
            text = QString::fromUtf8(QJsonDocument(QJsonObject{
                {"messageId", mid.left(64)}, {"state", QStringLiteral("unknown")},
                {"hinweis", QStringLiteral("Unbekannt: älter als 1 h, QTmux neu gestartet, oder nicht "
                                           "von dieser Session geschickt.")}}).toJson(QJsonDocument::Compact));
            return {};
        }
        QJsonObject o{{"messageId", m->id}, {"state", TaskStore::stateName(m->state)},
                      {"targetSessionId", m->target}};
        if (!m->via.isEmpty()) o.insert("via", m->via);
        if (!m->status.isEmpty()) o.insert("status", m->status);
        if (!m->detail.isEmpty()) o.insert("detail", m->detail);
        if (m->state == TaskStore::MessageState::Fetched) {
            if (const TaskStore::Task *t = m_taskStore.find(m->taskId))
                o.insert("fetchedAt", QDateTime::fromMSecsSinceEpoch(m_taskStore.wallMs(t->fetchedAt),
                                                                     QTimeZone::UTC).toString(Qt::ISODate));
            o.insert("hinweis", QStringLiteral("Abgeholt heißt: Der Client des Empfängers hat das "
                                               "Ergebnis geholt. Ob das Modell sie gelesen hat, "
                                               "weiß QTmux nicht."));
        }
        text = QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
        return {};
    }

    if (name == "await_events" || name == "await_message") {
        // Nur über die Fassung 2026-07-28 mit Tasks-Erweiterung erreichbar (handleModern
        // zweigt vorher ab). Hier landet ein alter Client, der den Namen trotzdem ruft.
        isError = true;
        text = QStringLiteral("%1 braucht MCP-Tasks (Protokollfassung 2026-07-28 mit der "
                              "Tasks-Erweiterung). Auf diesem Weg: %2.")
                   .arg(name, name == QLatin1String("await_events")
                                  ? QStringLiteral("wait_for_events")
                                  : QStringLiteral("set_agent_inbox bzw. die Warteschlange"));
        return {};
    }

    if (name == "send_text" && args.value("broadcast").toBool(false)) {
        // Broadcast: an alle Sessions, ohne id (Sync-Input-Modus, QTMUX-21).
        QByteArray data = args.value("text").toString().toUtf8();
        if (args.value("enter").toBool(true)) data += '\r';
        // Vorrang des Menschen gilt auch hier: Tippt er in EINER Session, geht der
        // Rundruf an keine — ein halber Rundruf wäre schwerer zu durchschauen.
        const QStringList typing = m_sessions->sessionsWithOwnerTyping();
        if (!typing.isEmpty() && !args.value("force").toBool(false)) {
            isError = true;
            text = QStringLiteral("Nicht gesendet: In Session %1 hat der Mensch getippt und "
                                  "noch nicht abgeschickt. Der Rundruf ginge an seinen "
                                  "Entwurf. force=true überstimmt (Notfall, nach read_screen).")
                       .arg(typing.join(QStringLiteral(", ")));
            return {};
        }
        m_sessions->writeToAll(data);
        text = QStringLiteral("ok");
        return {};
    }

    // Ab hier braucht's eine gültige Session-ID.
    const int id = args.value("id").toInt();
    Session *s = m_sessions->sessionById(id);

    // QTMUX-32: „Unbekannte ID." schickte Aufrufer auf die falsche Fährte, wenn in
    // Wahrheit nur der Parametername danebenlag. Die ANTWORTEN von list_sessions und
    // get_layout heißen sessionId/paneId, die EINGABE heißt schlicht `id` — dieser
    // Verwechslung antworten wir jetzt mit Klartext statt mit „gibt es nicht".
    auto idProblem = [this, &args, id]() -> QString {
        if (!args.contains(QStringLiteral("id"))) {
            static const char *aliases[] = {"sessionId", "paneId", "session", "sessionID", "ID"};
            for (const char *a : aliases) {
                if (args.contains(QLatin1String(a)))
                    return QStringLiteral(
                               "Parameter 'id' fehlt (übergeben wurde '%1'). Alle "
                               "sitzungsbezogenen Werkzeuge erwarten 'id' — auch wenn die "
                               "Antwortfelder von list_sessions/get_layout 'sessionId' bzw. "
                               "'paneId' heißen.")
                        .arg(QLatin1String(a));
            }
            return QStringLiteral("Parameter 'id' fehlt.");
        }
        QStringList known;
        for (Session *o : m_sessions->sessions()) known << QString::number(o->id());
        return QStringLiteral("Unbekannte Session-ID: %1. Vorhanden: %2.")
            .arg(id)
            .arg(known.isEmpty() ? QStringLiteral("keine") : known.join(QStringLiteral(", ")));
    };
    // Gruppen sind im Window-Modell (QTMUX-83) WINDOW-Gruppen. set_session_group wirkt
    // deshalb auf das Window der genannten Session (Kompatibilität); set_window_group
    // adressiert das Window direkt. rename_group/move_group operieren auf Window-Gruppen.
    const auto intoGroup = [&](int row) {
        const QString group = args.value("group").toString();
        // Dieselbe Regel wie in der Oberfläche; der Satz ist fest wie jeder Fehler hier.
        isError = !m_windows->setWindowGroup(row, group).isEmpty();
        text = isError ? QStringLiteral("Dieses Window gehört zu einem Projekt oder einer Familie und kann deshalb in keine Gruppe.")
                       : QStringLiteral("ok");
    };
    if (name == "set_session_group") {
        if (!m_windows) { isError = true; text = QStringLiteral("UI nicht verbunden."); return {}; }
        Session *sess = m_sessions->sessionById(id);
        if (!sess) { isError = true; text = idProblem(); return {}; }
        const int wrow = m_windows->rowForId(sess->windowId());
        if (wrow < 0) { isError = true; text = QStringLiteral("Session gehört zu keinem Window."); return {}; }
        intoGroup(wrow);
        return {};
    }
    if (name == "set_window_group") {
        if (!m_windows) { isError = true; text = QStringLiteral("UI nicht verbunden."); return {}; }
        const int wid = args.value("windowId").toInt(-1);
        const int wrow = m_windows->rowForId(wid);
        if (wrow < 0) { isError = true; text = QStringLiteral("Unbekannte windowId: %1.").arg(wid); return {}; }
        intoGroup(wrow);
        return {};
    }
    if (name == "rename_group") {
        if (!m_windows) { isError = true; text = QStringLiteral("UI nicht verbunden."); return {}; }
        const QString from = args.value("from").toString().trimmed();
        const QString to = args.value("to").toString();
        if (from.isEmpty()) {
            isError = true;
            text = QStringLiteral("'from' (bestehender Gruppenname) ist erforderlich.");
            return {};
        }
        if (m_windows->groupSize(from) == 0) {
            isError = true;
            text = QStringLiteral("Unbekannte Gruppe: %1.").arg(from);
            return {};
        }
        m_windows->renameGroup(from, to);
        text = to.trimmed().isEmpty() ? QStringLiteral("aufgelöst") : QStringLiteral("ok");
        return {};
    }
    if (name == "move_group") {
        if (!m_windows) { isError = true; text = QStringLiteral("UI nicht verbunden."); return {}; }
        const QString gname = args.value("name").toString().trimmed();
        const QString dir = args.value("direction").toString().toLower();
        if (gname.isEmpty()) {
            isError = true; text = QStringLiteral("'name' (Gruppenname) ist erforderlich."); return {};
        }
        if (dir != QLatin1String("up") && dir != QLatin1String("down")) {
            isError = true; text = QStringLiteral("'direction' muss 'up' oder 'down' sein."); return {};
        }
        if (m_windows->groupSize(gname) == 0) {
            isError = true; text = QStringLiteral("Unbekannte Gruppe: %1.").arg(gname); return {};
        }
        m_windows->moveGroup(gname, dir == QLatin1String("up") ? -1 : 1);
        text = QStringLiteral("ok");
        return {};
    }
    if (name == "close_session") {
        const int row = m_sessions->rowForId(id);
        if (row < 0) { isError = true; text = idProblem(); return {}; }
        m_sessions->closeSession(row);
        text = QStringLiteral("ok");
        return {};
    }
    if (name == "focus_session") {
        const int row = m_sessions->rowForId(id);
        if (row < 0) { isError = true; text = idProblem(); return {}; }
        emit focusRequested(row);
        text = QStringLiteral("ok");
        return {};
    }
    if (name == "attach_controller") {
        if (!s) { isError = true; text = idProblem(); return {}; }
        s->setMcpController(true);   // roter Tab; gilt bis zum Schließen der Session
        text = QStringLiteral("ok");
        return {};
    }
    // Vorrang des Menschen: send_text und send_keys LEHNEN AB, statt einzureihen. Beide
    // sind die Werkzeuge für „jetzt“ — der Aufrufer baut auf die Wirkung (ein /clear vor
    // dem Auftrag, eine Taste für den Dialog, der gerade offen ist). Später zugestellt
    // träfe dieselbe Taste einen anderen Zustand, und ein still eingereihter Text sähe
    // für den Aufrufer wie ein gesendeter aus. Für „später“ gibt es queue_text.
    auto ownerTypingRefusal = [&](Session *target) -> bool {
        if (!target->ownerTyping() || args.value("force").toBool(false)) return false;
        const qint64 sec = (QDateTime::currentMSecsSinceEpoch()
                            - target->ownerTypingSinceMs()) / 1000;
        isError = true;
        text = QStringLiteral(
                   "Nicht gesendet: In Session %1 hat der Mensch getippt und noch nicht "
                   "abgeschickt (seit %2 s). Was Sie senden, landete in seinem Entwurf und "
                   "ginge mit ihm zusammen hinaus. Stattdessen: send_message stellt einem "
                   "Agenten ohne Eingabezeile zu; queue_text wartet, bis der Mensch "
                   "abgeschickt oder verworfen hat. force=true überstimmt — nur im Notfall "
                   "und erst, wenn read_screen eine leere Eingabezeile zeigt (QTmux sieht "
                   "die Tasten des Menschen, nicht die Zeile: Der Merker kann auch nach "
                   "einer einzelnen Taste in einem Auswahldialog noch stehen).")
                   .arg(target->id()).arg(sec);
        return true;
    };
    if (name == "send_text") {
        if (!s) { isError = true; text = idProblem(); return {}; }
        if (ownerTypingRefusal(s)) return {};
        const QByteArray data = args.value("text").toString().toUtf8();
        // Erzwungen UND mit Enter: Die Zeile geht samt dem hinaus, was der Mensch dort
        // stehen hatte — danach ist sie leer, der Merker fällt.
        if (s->ownerTyping() && args.value("enter").toBool(true))
            s->noteLineSubmittedByAutomation();
        if (args.value("enter").toBool(true)) {
            // QTMUX-31: Enter zeitlich abgesetzt — sonst schlucken TUI-Anwendungen es
            // als Teil eines vermeintlichen Einfügevorgangs (s. Session::writeWithEnter).
            // Default größenabhängig (Netz für Ziele ohne Bracketed Paste); ein
            // explizit übergebener Wert gewinnt unverändert.
            const int delay = args.contains(QStringLiteral("enterDelayMs"))
                                  ? args.value("enterDelayMs").toInt(Session::kDefaultEnterDelayMs)
                                  : Session::pasteEnterDelayMs(data.size());
            s->writePastedWithEnter(data, delay);
        } else if (!data.isEmpty()) {
            s->writePasted(data);
        }
        text = QStringLiteral("ok");
        return {};
    }
    if (name == "send_keys") {
        if (!s) { isError = true; text = idProblem(); return {}; }
        if (ownerTypingRefusal(s)) return {};
        QJsonArray arr;
        const QJsonValue kv = args.value("keys");
        if (kv.isArray())       arr = kv.toArray();
        else if (kv.isString()) arr.append(kv);   // Bequemlichkeit: einzelner Ausdruck
        if (arr.isEmpty()) {
            isError = true;
            text = QStringLiteral("Parameter 'keys' fehlt oder ist leer (Liste von "
                                  "Chords/Sondertasten/Literaltext).");
            return {};
        }
        // Erst ALLES übersetzen, dann senden — ein unübersetzbarer Chord bricht ab,
        // ohne dass die TUI schon halbe Eingaben gesehen hat.
        QByteArray data;
        QByteArray lastSeq;
        for (const QJsonValue &v : std::as_const(arr)) {
            const QString spec = v.toString();
            if (spec.isEmpty()) {
                isError = true;
                text = QStringLiteral("Leerer Eintrag in 'keys'.");
                return {};
            }
            QByteArray seq = qtmux::encodeNamedKey(spec);
            if (seq.isEmpty()) {
                // Sieht es wie ein Chord aus (Modifier-Präfix), ist es ein Tippfehler —
                // als Literaltext gesendet stünde "C-uu" wortwörtlich im Eingabefeld.
                static const QRegularExpression chordLike(
                    QStringLiteral("^([CcMmAaSs]-)+."));
                if (chordLike.match(spec).hasMatch()) {
                    isError = true;
                    text = QStringLiteral(
                               "Unbekannte Taste: '%1'. Es wurde nichts gesendet. Erkannt "
                               "werden C-/M-/S-Chords, Enter, Escape, Tab, BTab, Backspace, "
                               "Space, Up/Down/Left/Right, Home, End, PageUp, PageDown, "
                               "Delete, Insert, F1–F12.")
                               .arg(spec);
                    return {};
                }
                seq = spec.toUtf8();   // tmux-Verhalten: Unerkanntes ist Literaltext
            }
            data += seq;
            lastSeq = seq;
        }
        // Ein abschließendes Enter geht zeitlich abgesetzt raus (QTMUX-31) — sonst
        // wertet die TUI den Block als Einfügevorgang und das \r wird zum Umbruch.
        if (lastSeq == QByteArrayLiteral("\r")) {
            const int delay = args.contains(QStringLiteral("enterDelayMs"))
                                  ? args.value("enterDelayMs").toInt(Session::kDefaultEnterDelayMs)
                                  : Session::kDefaultEnterDelayMs;
            data.chop(1);
            s->writeWithEnter(data, delay);
        } else {
            s->write(data);
        }
        text = QStringLiteral("ok");
        return {};
    }
    if (name == "queue_text") {
        if (!s) { isError = true; text = idProblem(); return {}; }
        int removed = 0;
        if (args.value("clear").toBool(false)) removed = s->promptQueue()->clear();
        bool queued = false;
        if (args.contains(QStringLiteral("text"))) {
            const QString t = args.value("text").toString();
            queued = s->queueText(t, callerLabel());
            if (!queued) {
                // Nur leerer/whitespace-Text wird abgewiesen. Das ist kein Randfall,
                // sondern Absicht: ein blankes Enter ist in einem Agenten-TUI eine
                // HANDLUNG (es bestätigt die vorausgewählte Option einer Rückfrage).
                isError = true;
                text = QStringLiteral("Leerer Text wird nicht eingereiht.");
                return {};
            }
        }
        QJsonObject r{{"queued", queued},
                      {"count", s->queuedCount()},
                      {"cleared", removed},
                      {"ownerTyping", s->ownerTyping()}};
        QJsonArray entries, items;
        const QStringList texts = s->promptQueue()->entries();
        const QStringList froms = s->promptQueue()->senders();
        for (int i = 0; i < texts.size(); ++i) {
            entries.append(texts.at(i));
            items.append(QJsonObject{{"text", texts.at(i)}, {"from", froms.value(i)}});
        }
        r.insert(QStringLiteral("entries"), entries);   // wie bisher: nur die Texte
        r.insert(QStringLiteral("items"), items);       // dieselben Einträge mit Absender
        text = QString::fromUtf8(QJsonDocument(r).toJson(QJsonDocument::Compact));
        return {};
    }
    if (name == "read_screen") {
        if (!s) { isError = true; text = idProblem(); return {}; }
        if (args.value("scrollback").toBool(false)) {
            const QString sb = s->scrollbackText();
            text = sb.isEmpty() ? s->screenText() : sb + QChar('\n') + s->screenText();
        } else {
            text = s->screenText();
        }
        return {};
    }
    if (name == "set_theme") {
        const QString mode = args.value("mode").toString();
        const int m = (mode == "light") ? 1 : (mode == "dark") ? 2 : 0;
        emit setThemeRequested(m);
        text = QStringLiteral("ok");
        return {};
    }

    // --- Layout-/Pane-Steuerung (QTMUX-29) ---------------------------------
    // Der Layout-Baum lebt in QML (window.layout); die Signale laufen synchron in
    // die dortigen Handler, das Ergebnis kommt über die provideResult-Brücke zurück.
    if (name == "get_layout") {
        const int windowId = args.value("windowId").toInt(-1);
        bridgedCall([this, windowId] { emit layoutRequested(windowId); }, isError, text);
        return {};
    }
    // --- Window-Steuerung (QTMUX-83, Stufe 4) ------------------------------
    if (name == "list_windows") {
        bridgedCall([this] { emit listWindowsRequested(); }, isError, text);
        return {};
    }
    if (name == "focus_window") {
        const int windowId = args.value("windowId").toInt(-1);
        if (windowId < 0) { isError = true; text = QStringLiteral("windowId (>= 0) ist erforderlich; list_windows liefert die IDs."); return {}; }
        bridgedCall([this, windowId] { emit focusWindowRequested(windowId); }, isError, text);
        return {};
    }
    if (name == "new_window") {
        const bool focus = args.value("focus").toBool(false);
        bridgedCall([this, focus] { emit newWindowRequested(focus); }, isError, text);
        return {};
    }
    if (name == "rename_window") {
        const int windowId = args.value("windowId").toInt(-1);
        if (windowId < 0) { isError = true; text = QStringLiteral("windowId (>= 0) ist erforderlich."); return {}; }
        const QString wname = args.value("name").toString();
        bridgedCall([this, windowId, &wname] { emit renameWindowRequested(windowId, wname); }, isError, text);
        return {};
    }
    if (name == "close_window") {
        const int windowId = args.value("windowId").toInt(-1);
        if (windowId < 0) { isError = true; text = QStringLiteral("windowId (>= 0) ist erforderlich."); return {}; }
        bridgedCall([this, windowId] { emit closeWindowRequested(windowId); }, isError, text);
        return {};
    }
    if (name == "split_pane") {
        const QString o = args.value("orientation").toString().toLower();
        if (o != QLatin1String("h") && o != QLatin1String("v")) {
            isError = true;
            text = QStringLiteral("orientation muss 'h' oder 'v' sein.");
            return {};
        }
        const bool focus = args.value("focus").toBool(false);
        bridgedCall([this, &o, focus] { emit splitPaneRequested(o, focus); }, isError, text);
        return {};
    }
    if (name == "close_pane") {
        const int paneId = args.value("paneId").toInt(-1);
        bridgedCall([this, paneId] { emit closePaneRequested(paneId); }, isError, text);
        return {};
    }
    if (name == "focus_pane") {
        const int paneId = args.value("paneId").toInt(-1);
        if (paneId < 0) {
            isError = true;
            text = QStringLiteral("paneId (>= 0) ist erforderlich; get_layout liefert die IDs.");
            return {};
        }
        bridgedCall([this, paneId] { emit focusPaneRequested(paneId); }, isError, text);
        return {};
    }
    if (name == "zoom_pane") {
        // paneId >= 0: dieses Pane maximieren; fehlend/-1: Zoom aufheben.
        const int paneId = args.value("paneId").toInt(-1);
        bridgedCall([this, paneId] { emit zoomPaneRequested(paneId); }, isError, text);
        return {};
    }
    if (name == "assign_session") {
        const int row = m_sessions->rowForId(id);
        if (row < 0) { isError = true; text = idProblem(); return {}; }
        const int paneId = args.value("paneId").toInt(-1);
        bridgedCall([this, row, paneId] { emit assignPaneRequested(row, paneId); },
                    isError, text);
        return {};
    }

    // --- Verbindungsprofile (QTMUX-29) -------------------------------------
    if (name == "list_profiles") {
        QJsonArray arr;
        const auto profiles = ConnectionProfileRegistry::instance()->profiles();
        for (const ConnectionProfile &p : profiles) {
            QJsonObject o{{"name", p.name},
                          {"type", p.type == 1 ? QStringLiteral("ssh")
                                 : p.type == 2 ? QStringLiteral("serial")
                                               : QStringLiteral("shell")},
                          // Nur FLAGS — Geheimniswert/Loginscript-Inhalt bleiben intern.
                          {"hasPasswordSecret", !p.passwordSecret.isEmpty()},
                          {"hasLoginScript", !p.loginScript.isEmpty()}};
            if (p.type == 1) {
                o.insert("host", p.host);
                o.insert("port", p.port);
                o.insert("user", p.user);
                o.insert("identity", p.identity);
            } else if (p.type == 2) {
                o.insert("serialPort", p.serialPort);
                o.insert("baud", p.baud);
            } else {
                o.insert("program", p.program);
                o.insert("workingDir", p.workingDir);
            }
            arr.append(o);
        }
        text = QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
        return {};
    }
    if (name == "connect_profile") {
        const QString pname = args.value("name").toString();
        if (ConnectionProfileRegistry::instance()->profile(pname).isEmpty()) {
            isError = true;
            text = QStringLiteral("Unbekanntes Profil: %1").arg(pname);
            return {};
        }
        // Über den QML-Weg verbinden (window.connectProfile): löst das Vault-Passwort
        // intern auf und öffnet ein eigenes Window — wie der GUI-Klick, nur ohne es
        // zu aktivieren (außer bei focus=true).
        const bool focus = args.value("focus").toBool(false);
        bridgedCall([this, &pname, focus] { emit connectProfileRequested(pname, focus); },
                    isError, text);
        return {};
    }

    isError = true;
    text = QStringLiteral("Unbekanntes Tool: %1").arg(name);
    return {};
}

// --- Revision 2026-07-28 (QTMUX-162) -------------------------------------------

QJsonObject McpServer::modernResult(QJsonObject r) {
    if (!r.contains(QStringLiteral("resultType"))) r.insert(QStringLiteral("resultType"), QStringLiteral("complete"));
    QJsonObject meta = r.value(QStringLiteral("_meta")).toObject();
    meta.insert(QLatin1String(mcphttp::kMetaServerInfo),
                QJsonObject{{"name", "QTmux"}, {"version", QTMUX_VERSION_STRING}});
    r.insert(QStringLiteral("_meta"), meta);
    return r;
}

const QSet<QString> &McpServer::knownToolNames() const {
    if (m_toolNames.isEmpty())
        for (const QJsonValue &t : toolsList(true).value("tools").toArray())
            m_toolNames.insert(t.toObject().value("name").toString());
    return m_toolNames;
}

QJsonObject McpServer::discoverResult(const QString &brief) const {
    // Tranche 5, Weg 1: Für eine erkannte Sitzung mit Rolle trägt der Text zusätzlich ihren
    // Rollenbrief. Ohne Brief bleibt die Antwort Byte für Byte die eines Servers ohne Bestand
    // (Wächter tst_rolebriefserver::discoverWithoutBriefIsUnchanged).
    const bool withBrief = !brief.isEmpty();
    return QJsonObject{
        {"supportedVersions", QJsonArray{QLatin1String(mcphttp::kModernVersion)}},
        {"capabilities", QJsonObject{
            {"tools", QJsonObject{}},
            {"extensions", QJsonObject{{QLatin1String(mcphttp::kTasksExtension), QJsonObject{}}}}}},
        {"instructions", withBrief ? baseInstructions() + QStringLiteral("\n\n") + brief : baseInstructions()},
        // Die Werkzeugliste ändert sich zur Laufzeit nicht und enthält nichts
        // Benutzerbezogenes — ein Brief aber schon: dann nur für diesen Client.
        {"ttlMs", 300000},
        {"cacheScope", withBrief ? QStringLiteral("private") : QStringLiteral("public")},
    };
}

void McpServer::handleModern(QTcpSocket *sock, const QJsonObject &req) {
    const QString method = req.value("method").toString();
    const QJsonValue id = req.value("id");
    const QJsonObject params = req.value("params").toObject();

    // Spezifikation: Die ID einer Anfrage darf nicht null sein.
    if (id.isNull()) {
        sendHttpJson(sock, mcphttp::errorBody(QJsonValue::Null, mcphttp::kInvalidRequest,
                                              QStringLiteral("Invalid Request: id darf nicht null sein")),
                     400);
        return;
    }
    // Benachrichtigungen: Die Fassung definiert über HTTP keine vom Client; annehmen und
    // nichts tun (Spezifikation: 202 ohne Rumpf).
    if (id.isUndefined()) {
        sendHttpJson(sock, QByteArray(), 202);
        return;
    }
    auto ok = [this, sock, &id](const QJsonObject &result) {
        sendHttpJson(sock, QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", id},
                                                     {"result", modernResult(result)}})
                               .toJson(QJsonDocument::Compact));
    };

    if (method == QLatin1String("server/discover")) {
        // Weg 1 des Rollenbriefs. Ohne Bestand kein Aufwand und keine Zuordnung.
        QString brief;
        if (briefsPossible()) {
            const int caller = callerFor(sock).sessionId;
            brief = roleBriefFor(caller);
            noteBriefHandedOver(caller, rolebrief::Way::Connect, brief, QStringLiteral("discover"));
            scheduleNoticeFlush(caller);   // D3: neue Verbindung
        }
        ok(discoverResult(brief));
        return;
    }
    if (method == QLatin1String("tools/list")) {
        // Eine Seite; ein Cursor kann also nur ungültig sein.
        if (params.contains(QStringLiteral("cursor"))) {
            sendHttpJson(sock, mcphttp::errorBody(id, mcphttp::kInvalidParams, QStringLiteral("Invalid cursor")));
            return;
        }
        QJsonObject r = toolsList(true);
        r.insert("ttlMs", 300000);
        r.insert("cacheScope", QStringLiteral("public"));
        ok(r);
        return;
    }
    if (method == QLatin1String("tools/call")) {
        const QString name = params.value("name").toString();
        const QJsonObject args = params.value("arguments").toObject();
        m_callerSessionId = -1;
        const CallerLookup who = callerFor(sock);
        if (const roleenforce::Verdict v = judgeTrace(who, name); v.refused) {
            sendHttpJson(sock, toolResponse(id, QString::fromUtf8(QJsonDocument(v.toJson()).toJson(QJsonDocument::Compact)),
                                            true, true));
            return;
        }
        m_callerSessionId = who.sessionId;
        if (m_callerSessionId >= 0 && m_sessions)
            if (Session *s = m_sessions->sessionById(m_callerSessionId)) s->setMcpController(true);
        auto refused = [&] {
            const roleenforce::Verdict v = auditCall(name, args);   // Abzweig vor callTool
            if (v.refused)
                sendHttpJson(sock, toolResponse(id, QString::fromUtf8(QJsonDocument(v.toJson()).toJson(QJsonDocument::Compact)),
                                                true, true));
            return v.refused;
        };
        if (name == QLatin1String("wait_for_events")) {
            if (refused()) return;
            beginLongPoll(sock, id, args, /*modern*/ true);
            return;
        }
        if (name == QLatin1String("await_events") || name == QLatin1String("await_message")) {
            if (refused()) return;
            createTask(sock, id, name, params);
            return;
        }
        // Spezifikation 2026-07-28: unbekanntes Werkzeug ist ein Protokollfehler.
        if (!knownToolNames().contains(name)) {
            sendHttpJson(sock, mcphttp::errorBody(id, mcphttp::kInvalidParams,
                                                  QStringLiteral("Unknown tool: %1").arg(name.left(64))));
            return;
        }
        bool isError = false;
        QString text;
        callTool(name, args, isError, text);
        sendHttpJson(sock, toolResponse(id, text, isError, true));
        return;
    }
    if (method == QLatin1String("tasks/get") || method == QLatin1String("tasks/cancel")
        || method == QLatin1String("tasks/update")) {
        handleTaskMethod(sock, id, method, params);
        return;
    }
    // Unbekannt (auch ping, logging/setLevel, subscriptions/listen: in dieser Fassung
    // entfallen bzw. ohne angebotene Fähigkeit).
    sendHttpJson(sock, mcphttp::errorBody(id, mcphttp::kMethodNotFound,
                                          QStringLiteral("Method not found: %1").arg(method.left(64))),
                 404);
}

static bool requestHasTasksExtension(const QJsonObject &params) {
    return params.value(QStringLiteral("_meta")).toObject()
        .value(QLatin1String(mcphttp::kMetaClientCapabilities)).toObject()
        .value(QStringLiteral("extensions")).toObject()
        .contains(QLatin1String(mcphttp::kTasksExtension));
}

static QByteArray missingTasksCapability(const QJsonValue &id) {
    return mcphttp::errorBody(
        id, mcphttp::kMissingClientCapability,
        QStringLiteral("Dieser Aufruf braucht die Client-Fähigkeit %1.").arg(QLatin1String(mcphttp::kTasksExtension)),
        QJsonObject{{"requiredCapabilities", QJsonObject{{"extensions", QJsonObject{
            {QLatin1String(mcphttp::kTasksExtension), QJsonObject{}}}}}}});
}

void McpServer::createTask(QTcpSocket *sock, const QJsonValue &id, const QString &name,
                           const QJsonObject &params) {
    // Erweiterung: Ein Task nur, wenn die Anfrage die Fähigkeit trägt; ohne Task können
    // diese Werkzeuge nichts → -32021 (Pflicht laut Erweiterung).
    if (!requestHasTasksExtension(params)) {
        sendHttpJson(sock, missingTasksCapability(id), 400);
        return;
    }
    const QJsonObject args = params.value("arguments").toObject();
    const bool events = name == QLatin1String("await_events");
    auto toolError = [this, sock, &id](const QString &msg) {
        sendHttpJson(sock, toolResponse(id, msg, true, true));
    };

    // Besitzer: die Session des aufrufenden Prozesses (gebunden, bei jeder Abfrage
    // erneut geprüft). Kann QTmux ihn nicht zuordnen, gilt das sessionId-Argument nur
    // für Verbindungen aus dem Netz (die hat das Token schon geprüft) und, wie bei
    // wait_for_events, für Ereignisse. Den POSTEINGANG einer fremden Session darf ein
    // lokaler Prozess außerhalb jeder Session nicht übernehmen.
    int owner = m_callerSessionId;
    bool bound = owner > 0;
    if (!bound) {
        const int explicitId = args.value("sessionId").toInt(0);
        const bool fromNetwork = m_peerIsNetworkForTest ? m_peerIsNetworkForTest(sock)
                                                        : (sock && !sock->peerAddress().isLoopback());
        if (explicitId > 0 && (fromNetwork || events) && m_sessions && m_sessions->sessionById(explicitId)) {
            owner = explicitId;
            // Regel: Einen gebundenen, lebenden Posteingang der echten Session verdrängt
            // ein ungebundener (aus dem Netz, per sessionId) nicht.
            if (!events) {
                const TaskStore::Task *cur = m_taskStore.find(m_taskStore.liveInboxOf(owner));
                if (cur && cur->bound) {
                    toolError(QStringLiteral("Session %1 hält schon einen eigenen Posteingang.").arg(owner));
                    return;
                }
            }
        } else {
            toolError(QStringLiteral("Keine eigene Session: QTmux ordnet den aufrufenden Prozess "
                                     "keiner Session zu.%1")
                          .arg(events ? QStringLiteral(" sessionId angeben.") : QString()));
            return;
        }
    }

    quint64 afterSeq = 0;
    if (events) {
        auto *hub = AgentEventHub::instance();
        if (!hub->hasSubscription(owner)) {
            toolError(QStringLiteral("Kein Abo für Session %1 — zuerst subscribe_events aufrufen.").arg(owner));
            return;
        }
        afterSeq = args.contains(QStringLiteral("afterSeq")) ? seqArgument(args.value("afterSeq"))
                                                             : hub->lastSeq();
    }

    const TaskStore::CreateResult cr = m_taskStore.create(
        events ? TaskStore::Kind::AwaitEvents : TaskStore::Kind::AwaitMessage, owner, bound, afterSeq);
    if (cr.id.isEmpty()) { toolError(cr.error); return; }
    ensureTaskTimer();
    // Die Statusmeldung steht im Task selbst: Der Client zeigt die der LETZTEN Abfrage,
    // eine Antwort ohne das Feld löscht sie.
    m_taskStore.setStatusMessage(
        cr.id, events ? (eventCapableSources(owner) == 0 ? QString::fromUtf8(kNoSourceHint)
                                                         : QStringLiteral("Wartet auf Ereignisse."))
                      : QStringLiteral("Wartet auf die nächste Nachricht."));
    QJsonObject w = m_taskStore.wire(*m_taskStore.find(cr.id));
    w.insert("resultType", QStringLiteral("task"));
    sendHttpJson(sock, QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", id},
                                                 {"result", modernResult(w)}})
                           .toJson(QJsonDocument::Compact));
    if (!events) scheduleNoticeFlush(owner);   // D3: neu gestellter Posteingang
}

bool McpServer::callerOwns(const QTcpSocket *sock, const TaskStore::Task &t) const {
    if (!t.bound) return true;
    if (m_ownerCheckForTest) return m_ownerCheckForTest(sock, t.owner);
    if (!sock || !sock->peerAddress().isLoopback() || !m_sessions) return false;
    Session *s = m_sessions->sessionById(t.owner);
    if (!s || s->processId() <= 0) return false;
    // 🔑 Prüfen statt suchen: nur die Sockets im Prozessbaum der Besitzer-Session. Der
    // Weg über pidOfTcpClient sähe sich bei JEDER Abfrage alle Prozesse samt Deskriptoren
    // an — im GUI-Thread, alle paar Sekunden je Session.
    return procinfo::tcpClientBelongsTo(s->processId(), static_cast<quint16>(sock->peerPort()),
                                        static_cast<quint16>(m_port));
}

void McpServer::completeInbox(const QString &taskId, const QList<TaskStore::Message> &msgs) {
    if (msgs.isEmpty()) return;
    QJsonArray content;
    QStringList ids;
    for (const TaskStore::Message &m : msgs) {
        content.append(QJsonObject{{"type", "text"}, {"text", m.text}});
        ids << m.id;
        if (m_sessions)
            if (Session *t = m_sessions->sessionById(m.target)) t->noteMessageDelivered(m.from);
    }
    m_taskStore.complete(taskId, QJsonObject{{"content", content}, {"isError", false}},
                         msgs.size() == 1 ? QStringLiteral("1 Nachricht")
                                          : QStringLiteral("%1 Nachrichten").arg(msgs.size()),
                         ids);
}

void McpServer::advanceTask(const QString &taskId) {
    const TaskStore::Task *t = m_taskStore.find(taskId);
    if (!t || t->status != TaskStore::Status::Working) return;
    if (t->kind == TaskStore::Kind::AwaitMessage) {
        if (m_taskStore.hasBuffered(t->owner)) completeInbox(taskId, m_taskStore.takeBuffered(t->owner));
        return;
    }
    // AwaitEvents: gleiche Auswahl wie wait_for_events.
    if (visibleEventsFor(t->owner, t->afterSeq).isEmpty()) return;
    const QJsonObject res = pollResult(t->owner, t->afterSeq);
    m_taskStore.complete(taskId,
                         QJsonObject{{"content", QJsonArray{QJsonObject{
                                          {"type", "text"},
                                          {"text", QString::fromUtf8(QJsonDocument(res).toJson(QJsonDocument::Compact))}}}},
                                     {"isError", false}},
                         QStringLiteral("Ereignisse liegen vor."));
}

void McpServer::handleTaskMethod(QTcpSocket *sock, const QJsonValue &id, const QString &method,
                                 const QJsonObject &params) {
    if (!requestHasTasksExtension(params)) {
        sendHttpJson(sock, missingTasksCapability(id), 400);
        return;
    }
    const QString taskId = params.value("taskId").toString();
    const TaskStore::Task *t = m_taskStore.find(taskId);   // prüft die Form vor der Suche
    // Unbekannt, abgelaufen, nach Neustart verloren ODER fremd: dieselbe Antwort, damit
    // eine fremde Kennung nicht verrät, dass es sie gibt. Claude Code fragt darauf 5 min
    // weiter und meldet dann „outcome unknown“ (gemessen 2026-11-26).
    if (!t || !callerOwns(sock, *t)) {
        sendHttpJson(sock, mcphttp::errorBody(id, mcphttp::kInvalidParams,
                                              QStringLiteral("Failed to retrieve task: Task not found")));
        return;
    }
    QJsonObject result;
    if (method == QLatin1String("tasks/get")) {
        advanceTask(taskId);
        t = m_taskStore.find(taskId);
        result = m_taskStore.wire(*t);
        m_taskStore.notePolled(taskId);   // nach wire(): erst jetzt ist der Endzustand ausgeliefert
    } else if (method == QLatin1String("tasks/cancel")) {
        // Kooperativ: offen → abgebrochen; ein beendeter Task bleibt, wie er ist.
        m_taskStore.cancel(taskId, QStringLiteral("Vom Client abgebrochen."));
        m_taskStore.notePolled(taskId, /*deliveredEndState*/ false);
    } else {
        // tasks/update: QTmux stellt nie input_required; jede Antwort ist „nicht
        // ausstehend“ und wird laut Erweiterung ignoriert. Leere Quittung.
    }
    sendHttpJson(sock, QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", id},
                                                 {"result", modernResult(result)}})
                           .toJson(QJsonDocument::Compact));
}

void McpServer::flushBuffered(int target, const QString &why) {
    Session *ts = m_sessions ? m_sessions->sessionById(target) : nullptr;
    for (const TaskStore::Message &m : m_taskStore.takeBuffered(target)) {
        if (!ts) { m_taskStore.markFailed(m.id, QStringLiteral("Ziel-Session geschlossen.")); continue; }
        const DirectDelivery d = deliverDirect(ts, target, m.body, m.from, m.sender);
        if (d.ok)
            m_taskStore.markDirect(m.id, d.fields.value("via").toString(),
                                   d.fields.value("status").toString(), /*fellBack*/ true, why);
        else
            m_taskStore.markFailed(m.id, d.error);
    }
}

void McpServer::ensureTaskTimer() {
    if (!m_taskTimer) {
        m_taskTimer = new QTimer(this);
        m_taskTimer->setInterval(2000);
        connect(m_taskTimer, &QTimer::timeout, this, &McpServer::onTaskTimer);
    }
    if (!m_taskTimer->isActive()) m_taskTimer->start();
}

void McpServer::onTaskTimer() {
    // Besitzer, deren Session es nicht mehr gibt: Tasks abbrechen, Puffer verwerfen.
    for (int owner : m_taskStore.owners())
        if (!m_sessions || !m_sessions->sessionById(owner)) m_taskStore.ownerClosed(owner);

    // Reihenfolge der zwei Rückfälle: erst die nicht abgeholten Posteingänge (ihre
    // Nachrichten sind älter), dann die Puffer. Fallen beide in einen Takt (Uhr- oder
    // Ruhezustandssprung), überholt sonst die jüngere Nachricht die ältere.

    // Beendete Posteingänge, die niemand abholt (Client beendet, kurz nachdem er zuletzt
    // fragte): Nachrichten über den Direktweg, das Task-Ergebnis wird zum Hinweis — holt
    // der Client nach einem --resume doch ab, kommt nichts doppelt. Läuft beim Empfänger
    // kein Programm mehr (nur die Shell), ist der Direktweg zu; dann bleiben die
    // Nachrichten im Task, und ein späteres --resume holt sie noch ab.
    for (const QString &tid : m_taskStore.unfetchedInboxes()) {
        const TaskStore::Task *t = m_taskStore.find(tid);
        if (!t) continue;
        const int target = t->owner;
        const QStringList mids = t->messageIds;
        Session *ts = m_sessions ? m_sessions->sessionById(target) : nullptr;
        if (ts && isBareShell(ts)) {
            m_taskStore.blockRelease(tid, QStringLiteral(
                "Der Client holte den Posteingang nicht ab, und in der Ziel-Session ist kein "
                "laufendes Programm zu erkennen. Die Nachricht wartet im Task (bis 1 h nach Abschluss) auf ein "
                "--resume der Sitzung."));
            continue;
        }
        QStringList ways;
        for (const QString &mid : mids) {
            const TaskStore::Message *mp = m_taskStore.message(mid);
            if (!mp) continue;
            const TaskStore::Message m = *mp;
            if (!ts) { m_taskStore.markFailed(m.id, QStringLiteral("Ziel-Session geschlossen.")); continue; }
            const DirectDelivery d = deliverDirect(ts, target, m.body, m.from, m.sender);
            if (d.ok) {
                const QString via = d.fields.value("via").toString();
                m_taskStore.markDirect(m.id, via, d.fields.value("status").toString(), true,
                                       QStringLiteral("Der Client holte den Posteingang nicht ab."));
                ways << QStringLiteral("%1 über %2").arg(m.from, via);
            } else {
                m_taskStore.markFailed(m.id, d.error);
            }
        }
        m_taskStore.releaseUnfetched(tid, QJsonObject{
            {"content", QJsonArray{QJsonObject{{"type", "text"}, {"text", QStringLiteral(
                "Dieser Posteingang wurde nicht rechtzeitig abgeholt. Seine Nachrichten gingen "
                "inzwischen auf anderem Weg hinaus (%1); sie folgen hier nicht noch einmal.")
                .arg(ways.isEmpty() ? QStringLiteral("keine zustellbar") : ways.join(QStringLiteral(", ")))}}}},
            {"isError", false}});
    }

    // Abgelaufene Puffer: in Reihenfolge über den Direktweg, außer der Empfänger hat
    // inzwischen wieder einen lebenden Posteingang (dann holt der sie bei seiner nächsten
    // Abfrage, advanceTask).
    for (int target : m_taskStore.expiredBuffers()) {
        if (!m_taskStore.liveInboxOf(target).isEmpty()) continue;
        flushBuffered(target, QStringLiteral("Kein Posteingangs-Task binnen %1 s.")
                                  .arg(m_taskStore.limits().mailboxGraceMs / 1000));
    }
    m_taskStore.sweep();
    if (m_taskStore.owners().isEmpty() && m_taskTimer) m_taskTimer->stop();
}

} // namespace qtmux
