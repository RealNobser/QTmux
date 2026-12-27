#include "SavedView.h"

#include "AgentRegistry.h"
#include "PlainText.h"
#include "Session.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSet>
#include <QUuid>

#include <algorithm>
#include <cmath>

// Übersetzung: Jeder Text nennt seinen Kontext ausdrücklich, Grund in Hierarchy.cpp.
namespace qtmux::savedview {
namespace {

using E = Result::Error;

constexpr const char *kFormatMarker = "qtmux-view";
constexpr qint64 kMaxCreatedMs = 253402300799999;   // Ende des Jahres 9999
constexpr int kMaxPixels = 1000000;
constexpr int kMaxBaud = 100000000;

const QList<QPair<QString, SessionKind>> &kindKeys()
{
    static const QList<QPair<QString, SessionKind>> k{{QStringLiteral("shell"), SessionKind::Shell},
                                                      {QStringLiteral("ssh"), SessionKind::Ssh},
                                                      {QStringLiteral("serial"), SessionKind::Serial},
                                                      {QStringLiteral("plugin"), SessionKind::Plugin}};
    return k;
}

// --- Textfelder einer Sitzung: EINE Tabelle für Schreiben, Lesen, Prüfen und `sessionConfig` ---------------

struct TextField {
    const char *key;                ///< Feldname in der Datei und in `sessionConfig`
    QString SessionEntry::*member;
    int maxLen;
};
const TextField kTextFields[] = {
    {"workingDir", &SessionEntry::workingDir, limits::kMaxPath},
    {"program", &SessionEntry::program, limits::kMaxCommand},
    {"host", &SessionEntry::host, limits::kMaxText},
    {"user", &SessionEntry::user, limits::kMaxText},
    {"identity", &SessionEntry::identity, limits::kMaxPath},
    {"serialPort", &SessionEntry::serialPort, limits::kMaxText},
    {"pluginId", &SessionEntry::pluginId, limits::kMaxText},
    {"pluginType", &SessionEntry::pluginType, limits::kMaxText},
    {"agentId", &SessionEntry::agentId, limits::kMaxText},
    {"agentCommand", &SessionEntry::agentCommand, limits::kMaxCommand},
    {"agentSessionRef", &SessionEntry::agentSessionRef, limits::kMaxText},
    {"agentModel", &SessionEntry::agentModel, limits::kMaxText},
};

// --- Fehler ------------------------------------------------------------------------------------------------

struct Failure {
    Result result;

    bool fail(E e, const QString &message)
    {
        if (result.ok()) {
            result.error = e;
            result.message = message;
        }
        return false;
    }
    bool wrongType(const char *key)
    {
        return fail(E::Invalid, QCoreApplication::translate("qtmux::savedview", "Das Feld „%1“ hat einen unzulässigen Wert.")
                                    .arg(QLatin1String(key)));
    }
    bool tooMany(const char *key, qsizetype n, qsizetype max)
    {
        return fail(E::TooMany, QCoreApplication::translate("qtmux::savedview", "Zu viele Einträge in „%1“ (%2, erlaubt sind %3).")
                                    .arg(QLatin1String(key)).arg(n).arg(max));
    }
    bool tooDeep()
    {
        return fail(E::TooDeep, QCoreApplication::translate("qtmux::savedview", "Die Sicht ist zu tief verschachtelt."));
    }
};

// --- Bereinigen: gleich beim Schreiben und beim Lesen ------------------------------------------------------

struct Tidier {
    int cleaned = 0;

    void shown(QString *text, int maxLen)
    {
        if (text->size() <= maxLen && !plaintext::hasForbidden(*text, false)) return;
        *text = plaintext::oneLine(*text, maxLen);
        ++cleaned;
    }
    void session(SessionEntry *s)
    {
        // Eine Kennung, die nicht in eine Startzeile darf, gilt überall als „keine Kennung“.
        if (!s->agentSessionRef.isEmpty() && !AgentRegistry::isSafeSessionRef(s->agentSessionRef)) {
            s->agentSessionRef.clear();
            ++cleaned;
        }
        if (!s->agentModel.isEmpty() && !AgentRegistry::isSafeModelName(s->agentModel)) {
            s->agentModel.clear();
            ++cleaned;
        }
        shown(&s->reviewProfile, limits::kMaxText);
        // Dieselbe Ersetzung wie im Aufbau, sonst zeigte der Verweis nach dem Lesen ins Leere.
        if (s->node && s->node->id.size() <= limits::kMaxText) {
            if (const QString safe = hierarchy::safeId(s->node->id); safe != s->node->id) {
                s->node->id = safe;
                ++cleaned;
            }
        }
    }
    void layout(Layout *l, int depth = 0)
    {
        if (depth > limits::kMaxSplitDepth) return;   // lehnt `checkLayout` ab
        if (!sizesFit(l->sizes, l->children.size())) l->sizes.clear();
        for (Layout &c : l->children) layout(&c, depth + 1);
    }
    void view(SavedView *v)
    {
        for (SavedWindow &w : v->windows) {
            shown(&w.name, limits::kMaxName);
            shown(&w.group, limits::kMaxName);
            for (SessionEntry &s : w.sessions) session(&s);
            layout(&w.layout);
        }
        for (QString &g : v->appearance.collapsedGroups) shown(&g, limits::kMaxName);
        if (v->appearance.geometry.isEmpty()) v->appearance.geometry = QRect();
        if (v->structure && v->structure->hasMemberships()) {
            const QList<hierarchy::Membership> members = v->structure->memberships();
            for (const hierarchy::Membership &m : members) v->structure->clearMembership(m.sessionUid);
        }
    }
};

// --- Prüfen: gleich beim Schreiben und beim Lesen ----------------------------------------------------------

/// Ein Text, der wirkt: Länge und Zeichen. Der Grund; leer = in Ordnung.
QString actingProblem(const QString &v, const char *key, int maxLen)
{
    if (v.size() > maxLen)
        return QCoreApplication::translate("qtmux::savedview", "Das Feld „%1“ ist zu lang (%2 Zeichen, erlaubt sind %3).")
            .arg(QLatin1String(key)).arg(v.size()).arg(maxLen);
    if (plaintext::hasForbidden(v, false))
        return QCoreApplication::translate("qtmux::savedview", "Das Feld „%1“ enthält einen Zeilenumbruch oder ein anderes "
                                                               "Steuer-, Format- oder Richtungszeichen.")
            .arg(QLatin1String(key));
    return {};
}

QString valueProblem(const char *key)
{
    return QCoreApplication::translate("qtmux::savedview", "Das Feld „%1“ hat einen unzulässigen Wert.").arg(QLatin1String(key));
}

bool inRange(int v, int lo, int hi, const char *key, Failure *f) { return (v >= lo && v <= hi) || f->wrongType(key); }

QString sessionProblem(const SessionEntry &s)
{
    if (!isId(s.uid)) return valueProblem("uid");
    for (const TextField &t : kTextFields)
        if (const QString why = actingProblem(s.*t.member, t.key, t.maxLen); !why.isEmpty()) return why;
    if (s.sshPort < 0 || s.sshPort > 65535) return valueProblem("sshPort");
    if (s.baud < 0 || s.baud > kMaxBaud) return valueProblem("baud");
    if (s.node && (s.node->id.isEmpty() || !actingProblem(s.node->id, "nodeId", limits::kMaxText).isEmpty()))
        return valueProblem("nodeId");
    return {};
}

QString historyTooLarge()
{
    return QCoreApplication::translate("qtmux::savedview", "Der Verlauf dieses Bereichs ist zu groß (erlaubt sind %1 MB).")
        .arg(limits::kMaxHistoryBytes / (1024 * 1024));
}

/// Nimmt heraus, was sich nicht darstellen lässt, und nennt es. Setzt eine geprüfte Sicht voraus (`checkView`):
/// Ein Baum, der nicht zu seinen Sitzungen passt, ist ein Fehler und wird nicht zurechtgeschnitten.
void omitUnfit(SavedView *v, QList<Omission> *omitted)
{
    using What = Omission::What;
    QList<SavedWindow> windows;
    int active = 0;
    for (int i = 0; i < v->windows.size(); ++i) {
        SavedWindow w = v->windows.at(i);
        QList<int> newIndex;
        QList<SessionEntry> sessions;
        for (SessionEntry &s : w.sessions) {
            if (const QString why = sessionProblem(s); !why.isEmpty()) {
                // Die Kennung geht in eine Meldung; aus einer fremden Datei kann sie alles sein.
                omitted->append({What::Session, plaintext::oneLine(s.uid, limits::kMaxName), w.name, why});
                newIndex.append(-1);
                continue;
            }
            if (s.history.size() > limits::kMaxHistoryBytes) {
                omitted->append({What::History, s.uid, w.name, historyTooLarge()});
                s.history.clear();
            }
            newIndex.append(int(sessions.size()));
            sessions.append(s);
        }
        const auto layout = reducedLayout(w.layout, newIndex);
        if (!layout) continue;
        w.activeSession = qMax(0, newIndex.at(w.activeSession));
        w.layout = *layout;
        w.sessions = sessions;
        if (i == v->activeWindow) active = int(windows.size());
        windows.append(w);
    }
    v->windows = windows;
    v->activeWindow = active;

    QJsonObject settings;
    for (auto it = v->settings.constBegin(); it != v->settings.constEnd(); ++it) {
        QString why;
        const QJsonValue value = it.value();
        if (!isSettingKey(it.key())) {
            why = QCoreApplication::translate("qtmux::savedview", "Diese Einstellung gehört nicht zu einer Sicht.");
        } else if (value.isDouble()) {
            // JSON kennt weder NaN noch Unendlich; geschrieben stünde dort `null`.
            if (!std::isfinite(value.toDouble())) why = valueProblem("settings");
        } else if (value.isString()) {
            const QString t = value.toString();
            if (t.size() > limits::kMaxSettingText || plaintext::hasForbidden(t, true)) why = valueProblem("settings");
        } else if (value.isArray()) {
            const QJsonArray a = value.toArray();
            if (a.size() > limits::kMaxSettingItems) why = valueProblem("settings");
            for (const QJsonValue &e : a)
                if (!actingProblem(e.toString(), "settings", limits::kMaxText).isEmpty()) why = valueProblem("settings");
        }
        if (why.isEmpty()) settings.insert(it.key(), value);
        else omitted->append({What::Setting, plaintext::oneLine(it.key(), limits::kMaxName), {}, why});
    }
    v->settings = settings;

    // Ein Verzeichnis stünde in der Vorschau anders da, als es übernommen würde. Das Projekt fällt ganz weg: Übernommen
    // ohne eines seiner Verzeichnisse wäre es ein anderes. Den Aufbau hier lädt `Hierarchy` weiterhin damit.
    if (!v->structure) return;
    const QList<hierarchy::Project> projects = v->structure->projects();
    for (const hierarchy::Project &p : projects)
        for (const hierarchy::ProjectDir &d : p.dirs)
            if (const QString why = actingProblem(d.path, "path", hierarchy::limits::kMaxPathLength); !why.isEmpty()) {
                omitted->append({What::Project, plaintext::oneLine(p.name.isEmpty() ? p.id : p.name, limits::kMaxName), {}, why});
                v->structure->removeProject(p.id);
                break;
            }
}

bool checkLayout(const Layout &l, qsizetype sessions, QSet<int> *seen, int depth, Failure *f)
{
    if (l.isLeaf()) {
        if (l.leaf >= sessions || seen->contains(l.leaf) || !l.children.isEmpty()) return f->wrongType("layout");
        seen->insert(l.leaf);
        return true;
    }
    if (depth >= limits::kMaxSplitDepth) return f->tooDeep();
    if (l.children.size() < 2 || l.children.size() > sessions) return f->wrongType("layout");
    for (const Layout &c : l.children)
        if (!checkLayout(c, sessions, seen, depth + 1, f)) return false;
    return true;
}

/// Wahrheitswert, Zahl, Text oder Liste von Texten.
bool checkSetting(const QJsonValue &v, Failure *f)
{
    if (v.isBool() || v.isDouble() || v.isString()) return true;
    if (!v.isArray()) return f->wrongType("settings");
    const QJsonArray a = v.toArray();
    for (const QJsonValue &e : a)
        if (!e.isString()) return f->wrongType("settings");
    return true;
}

bool checkView(const SavedView &v, Failure *f)
{
    if (!isId(v.id)) return f->wrongType("id");
    if (!isId(v.installation)) return f->wrongType("installation");
    if (const QString why = nameProblem(v.name); !why.isEmpty()) return f->fail(E::Invalid, why);
    if (v.createdMs < 0 || v.createdMs > kMaxCreatedMs) return f->wrongType("created");

    if (v.windows.size() > limits::kMaxWindows) return f->tooMany("windows", v.windows.size(), limits::kMaxWindows);
    if (v.activeWindow < 0 || (v.activeWindow > 0 && v.activeWindow >= v.windows.size())) return f->wrongType("activeWindow");
    QSet<QString> uids;
    qsizetype sessions = 0;
    for (const SavedWindow &w : v.windows) {
        if (w.sessions.isEmpty()) return f->wrongType("sessions");
        if (w.sessions.size() > limits::kMaxSessionsPerWindow)
            return f->tooMany("sessions", w.sessions.size(), limits::kMaxSessionsPerWindow);
        if (w.activeSession < 0 || w.activeSession >= w.sessions.size()) return f->wrongType("activeSession");
        sessions += w.sessions.size();
        for (const SessionEntry &s : w.sessions) {
            if (!isId(s.uid)) continue;   // fällt einzeln weg (`omitUnfit`)
            if (uids.contains(s.uid))
                return f->fail(E::Invalid, QCoreApplication::translate("qtmux::savedview", "Die Sitzung „%1“ steht doppelt in der Sicht.").arg(s.uid));
            uids.insert(s.uid);
        }
        if (sessions > limits::kMaxSessions) return f->tooMany("sessions", sessions, limits::kMaxSessions);
        QSet<int> seen;
        if (!checkLayout(w.layout, w.sessions.size(), &seen, 0, f)) return false;
        if (seen.size() != w.sessions.size()) return f->wrongType("layout");
    }

    const Appearance &a = v.appearance;
    if (!inRange(a.sidebarWidth, 0, kMaxPixels, "sidebarWidth", f)) return false;
    if (a.collapsedGroups.size() > limits::kMaxCollapsedGroups)
        return f->tooMany("collapsedGroups", a.collapsedGroups.size(), limits::kMaxCollapsedGroups);
    if (!a.geometry.isNull()
        && (!inRange(a.geometry.x(), -kMaxPixels, kMaxPixels, "geometry", f) || !inRange(a.geometry.y(), -kMaxPixels, kMaxPixels, "geometry", f)
            || !inRange(a.geometry.width(), 1, kMaxPixels, "geometry", f) || !inRange(a.geometry.height(), 1, kMaxPixels, "geometry", f)))
        return false;

    if (v.settings.size() > limits::kMaxSettings) return f->tooMany("settings", v.settings.size(), limits::kMaxSettings);
    // Was nicht auf der Erlaubnisliste steht, fällt ohnehin weg, gleich in welcher Form.
    for (auto it = v.settings.constBegin(); it != v.settings.constEnd(); ++it)
        if (isSettingKey(it.key()) && !checkSetting(it.value(), f)) return false;
    return true;
}

// --- Schreiben ---------------------------------------------------------------------------------------------

QJsonObject sessionObject(const SessionEntry &s)
{
    QJsonObject o{{"uid", s.uid}, {"sshPort", s.sshPort}, {"baud", s.baud}};
    for (const auto &[key, kind] : kindKeys())
        if (kind == s.kind) o.insert(QLatin1String("kind"), key);
    for (const TextField &t : kTextFields)
        if (!(s.*t.member).isEmpty()) o.insert(QLatin1String(t.key), s.*t.member);
    if (s.node) {
        o.insert(QLatin1String("node"), s.node->kind == hierarchy::NodeKind::Project ? QStringLiteral("project") : QStringLiteral("family"));
        o.insert(QLatin1String("nodeId"), s.node->id);
    }
    if (s.role != hierarchy::Role::None) o.insert(QLatin1String("role"), hierarchy::roleKey(s.role));
    if (!s.reviewProfile.isEmpty()) o.insert(QLatin1String("reviewProfile"), s.reviewProfile);
    if (!s.history.isEmpty()) o.insert(QLatin1String("history"), QString::fromLatin1(s.history.toBase64()));
    return o;
}

QJsonObject layoutObject(const Layout &l)
{
    if (l.isLeaf()) return {{"session", l.leaf}};
    QJsonArray children, sizes;
    for (const Layout &c : l.children) children.append(layoutObject(c));
    for (const double d : l.sizes) sizes.append(d);
    QJsonObject o{{"orientation", l.orientation == Qt::Horizontal ? QStringLiteral("horizontal") : QStringLiteral("vertical")},
                  {"children", children}};
    if (!sizes.isEmpty()) o.insert(QLatin1String("sizes"), sizes);
    return o;
}

// --- Lesen -------------------------------------------------------------------------------------------------

/// Klammertiefe ohne Rekursion; Klammern in Texten zählen nicht.
bool tooDeep(const QByteArray &json)
{
    int depth = 0;
    bool inText = false;
    for (qsizetype i = 0; i < json.size(); ++i) {
        const char c = json.at(i);
        if (inText) {
            if (c == '\\') ++i;
            else if (c == '"') inText = false;
        } else if (c == '"') {
            inText = true;
        } else if (c == '{' || c == '[') {
            if (++depth > limits::kMaxJsonDepth) return true;
        } else if (c == '}' || c == ']') {
            --depth;
        }
    }
    return false;
}

/// Ein fehlendes Feld behält seinen Vorgabewert; ein Feld mit falschem Typ ist ein Fehler.
struct Reader : Failure {
    bool text(const QJsonObject &o, const char *key, QString *out)
    {
        const QJsonValue v = o.value(QLatin1String(key));
        if (v.isUndefined()) return true;
        if (!v.isString()) return wrongType(key);
        *out = v.toString();
        return true;
    }
    bool flag(const QJsonObject &o, const char *key, bool *out)
    {
        const QJsonValue v = o.value(QLatin1String(key));
        if (v.isUndefined()) return true;
        if (!v.isBool()) return wrongType(key);
        *out = v.toBool();
        return true;
    }
    template <typename Int>
    bool integer(const QJsonObject &o, const char *key, Int *out)
    {
        const QJsonValue v = o.value(QLatin1String(key));
        if (v.isUndefined()) return true;
        const double d = v.toDouble(0.5);
        // Erst der Bereich, dann die Umwandlung: Außerhalb wäre sie undefiniert.
        const double bound = sizeof(Int) > 4 ? double(kMaxCreatedMs) : 2147483647.0;
        if (d != std::floor(d) || d < -bound || d > bound) return wrongType(key);
        *out = static_cast<Int>(d);
        return true;
    }
    bool array(const QJsonObject &o, const char *key, qsizetype max, QJsonArray *out)
    {
        const QJsonValue v = o.value(QLatin1String(key));
        *out = {};
        if (v.isUndefined()) return true;
        if (!v.isArray()) return wrongType(key);
        *out = v.toArray();
        return out->size() <= max || tooMany(key, out->size(), max);
    }
    bool object(const QJsonValue &v, const char *key, QJsonObject *out)
    {
        if (!v.isObject()) return wrongType(key);
        *out = v.toObject();
        return true;
    }

    bool session(const QJsonValue &v, SessionEntry *s)
    {
        QJsonObject o;
        QString kind, node, nodeId, role, history;
        if (!object(v, "sessions", &o) || !text(o, "uid", &s->uid) || !text(o, "kind", &kind)
            || !integer(o, "sshPort", &s->sshPort) || !integer(o, "baud", &s->baud) || !text(o, "node", &node)
            || !text(o, "nodeId", &nodeId) || !text(o, "role", &role) || !text(o, "reviewProfile", &s->reviewProfile)
            || !text(o, "history", &history))
            return false;
        for (const TextField &t : kTextFields)
            if (!text(o, t.key, &(s->*t.member))) return false;

        // Die Art wird nie geraten: Eine unbekannte käme sonst als lokale Shell.
        bool known = false;
        for (const auto &[key, k] : kindKeys())
            if (key == kind) { s->kind = k; known = true; }
        if (!known) return wrongType("kind");

        if (o.contains(QLatin1String("node"))) {
            if (node == QLatin1String("project")) s->node = {hierarchy::NodeKind::Project, nodeId};
            else if (node == QLatin1String("family")) s->node = {hierarchy::NodeKind::Family, nodeId};
            else return wrongType("node");
        }
        if (o.contains(QLatin1String("role"))) {
            const auto r = hierarchy::roleFromKey(role);
            if (!r) return wrongType("role");
            s->role = *r;
        }
        if (!history.isEmpty()) {
            // Vor dem Umwandeln begrenzt: vier Zeichen je angefangene drei Bytes.
            if (history.size() > (limits::kMaxHistoryBytes + 2) / 3 * 4) {
                result.omitted.append({Omission::What::History, plaintext::oneLine(s->uid, limits::kMaxName), {}, historyTooLarge()});
                return true;
            }
            const auto raw = QByteArray::fromBase64Encoding(history.toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
            if (!raw) return wrongType("history");
            s->history = *raw;
        }
        return true;
    }

    bool layout(const QJsonValue &v, int depth, int *leaves, Layout *out)
    {
        QJsonObject o;
        if (!object(v, "layout", &o)) return false;
        if (o.contains(QLatin1String("session"))) {
            if (++*leaves > limits::kMaxSessionsPerWindow) return tooMany("layout", *leaves, limits::kMaxSessionsPerWindow);
            int leaf = -1;
            if (!integer(o, "session", &leaf)) return false;
            if (leaf < 0) return wrongType("session");
            *out = Layout::pane(leaf);
            return true;
        }
        if (depth >= limits::kMaxSplitDepth) return tooDeep();
        QString orientation;
        QJsonArray children, sizes;
        if (!text(o, "orientation", &orientation) || !array(o, "children", limits::kMaxSessionsPerWindow, &children)
            || !array(o, "sizes", limits::kMaxSessionsPerWindow, &sizes))
            return false;
        if (orientation == QLatin1String("horizontal")) out->orientation = Qt::Horizontal;
        else if (orientation == QLatin1String("vertical")) out->orientation = Qt::Vertical;
        else return wrongType("orientation");
        for (const QJsonValue &s : std::as_const(sizes)) {
            if (!s.isDouble()) return wrongType("sizes");
            out->sizes.append(s.toDouble());
        }
        for (const QJsonValue &c : std::as_const(children)) {
            Layout child;
            if (!layout(c, depth + 1, leaves, &child)) return false;
            out->children.append(child);
        }
        return true;
    }

    bool window(const QJsonValue &v, SavedWindow *w)
    {
        QJsonObject o;
        QJsonArray sessions;
        if (!object(v, "windows", &o) || !text(o, "name", &w->name) || !text(o, "group", &w->group)
            || !integer(o, "activeSession", &w->activeSession)
            || !array(o, "sessions", limits::kMaxSessionsPerWindow, &sessions))
            return false;
        for (const QJsonValue &s : std::as_const(sessions)) {
            SessionEntry e;
            const qsizetype before = result.omitted.size();
            if (!session(s, &e)) return false;
            if (result.omitted.size() > before) result.omitted.last().window = plaintext::oneLine(w->name, limits::kMaxName);
            w->sessions.append(e);
        }
        int leaves = 0;
        w->layout = {};
        return layout(o.value(QLatin1String("layout")), 0, &leaves, &w->layout);
    }

    bool appearance(const QJsonObject &root, Appearance *a)
    {
        if (!root.contains(QLatin1String("appearance"))) return true;
        QJsonObject o, g;
        QJsonArray groups;
        if (!object(root.value(QLatin1String("appearance")), "appearance", &o) || !integer(o, "sidebarWidth", &a->sidebarWidth)
            || !flag(o, "sidebarCollapsed", &a->sidebarCollapsed) || !flag(o, "statusBarVisible", &a->statusBarVisible)
            || !array(o, "collapsedGroups", limits::kMaxCollapsedGroups, &groups))
            return false;
        for (const QJsonValue &v : std::as_const(groups)) {
            if (!v.isString()) return wrongType("collapsedGroups");
            a->collapsedGroups.append(v.toString());
        }
        if (!o.contains(QLatin1String("geometry"))) return true;
        int x = 0, y = 0, width = 0, height = 0;
        if (!object(o.value(QLatin1String("geometry")), "geometry", &g) || !integer(g, "x", &x) || !integer(g, "y", &y)
            || !integer(g, "width", &width) || !integer(g, "height", &height))
            return false;
        // Hier geprüft, bevor QRect rechnet: Seine rechte Kante liefe sonst über.
        if (qAbs(x) > kMaxPixels || qAbs(y) > kMaxPixels || width < 1 || width > kMaxPixels || height < 1 || height > kMaxPixels)
            return wrongType("geometry");
        a->geometry = QRect(x, y, width, height);
        return true;
    }

    bool rights(const QJsonObject &root, std::optional<Rights> *out)
    {
        if (!root.contains(QLatin1String("rights"))) return true;
        QJsonObject o;
        QString mode, caller;
        if (!object(root.value(QLatin1String("rights")), "rights", &o) || !text(o, "mode", &mode) || !text(o, "unknownCaller", &caller))
            return false;
        // Die Funktionen des Kerns machen aus Unbekanntem die Vorgabe; hier soll es auffallen.
        const Rights r{roleaudit::modeFromKey(mode), roleenforce::unknownCallerFromKey(caller)};
        if (roleaudit::modeKey(r.mode) != mode || roleenforce::unknownCallerKey(r.unknownCaller) != caller) return wrongType("rights");
        *out = r;
        return true;
    }

    bool structure(const QJsonObject &root, std::optional<hierarchy::Hierarchy> *out)
    {
        if (!root.contains(QLatin1String("structure"))) return true;
        QJsonObject o;
        if (!object(root.value(QLatin1String("structure")), "structure", &o)) return false;
        hierarchy::Hierarchy h;
        const hierarchy::LoadResult r = hierarchy::Hierarchy::fromJson(QJsonDocument(o).toJson(QJsonDocument::Compact), &h);
        if (!r.ok()) return fail(r.error == hierarchy::LoadResult::Error::NewerVersion ? E::NewerVersion : E::Invalid, r.message);
        result.cleaned += r.cleaned;
        *out = h;
        return true;
    }
};

}  // namespace

bool Layout::operator==(const Layout &o) const
{
    return leaf == o.leaf && orientation == o.orientation && children == o.children && sizes == o.sizes;
}

std::optional<Layout> reducedLayout(const Layout &layout, const QList<int> &newIndex)
{
    if (layout.isLeaf()) {
        const int index = newIndex.value(layout.leaf, -1);
        return index < 0 ? std::nullopt : std::optional<Layout>(Layout::pane(index));
    }
    Layout out;
    out.orientation = layout.orientation;
    for (const Layout &c : layout.children)
        if (const auto child = reducedLayout(c, newIndex)) out.children.append(*child);
    if (out.children.isEmpty()) return std::nullopt;
    if (out.children.size() == 1) return out.children.takeFirst();
    if (sizesFit(layout.sizes, out.children.size())) out.sizes = layout.sizes;
    return out;
}

bool sizesFit(const QList<double> &sizes, qsizetype children)
{
    if (sizes.size() != children) return false;
    for (const double d : sizes)
        if (!(d >= 0.0 && d <= 1.0)) return false;   // so fällt auch NaN heraus
    return true;
}

QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
bool isId(const QString &id) { return Session::isValidUid(id); }

QStringList settingPatterns()
{
    return {QStringLiteral("ui/language"), QStringLiteral("ui/themeMode"),
            QStringLiteral("window/terminalFontFamily"), QStringLiteral("window/terminalFontSize"),
            QStringLiteral("window/terminalLigatures"), QStringLiteral("window/terminalGpuRendering"),
            QStringLiteral("window/announceHyperlinks"),
            QStringLiteral("window/copyOnSelect"), QStringLiteral("window/rightClickPaste"),
            QStringLiteral("window/pasteWarnMultiline"), QStringLiteral("window/confirmClose"), QStringLiteral("window/altScrollMode"),
            QStringLiteral("window/appClipboardWrite"),
            QStringLiteral("colorSchemes/"), QStringLiteral("hotkeys/")};
}

bool isSettingKey(const QString &key)
{
    static const QStringList patterns = settingPatterns();
    if (key.size() > limits::kMaxText || plaintext::hasForbidden(key, false)) return false;
    return std::any_of(patterns.cbegin(), patterns.cend(),
                       [&key](const QString &p) { return p.endsWith(QLatin1Char('/')) ? key.startsWith(p) : key == p; });
}

QString nameProblem(const QString &name)
{
    if (name.trimmed().isEmpty()) return QCoreApplication::translate("qtmux::savedview", "Die Sicht braucht einen Namen.");
    if (name.size() > limits::kMaxName)
        return QCoreApplication::translate("qtmux::savedview", "Der Name ist zu lang (%1 Zeichen, erlaubt sind %2).")
            .arg(name.size()).arg(limits::kMaxName);
    if (plaintext::hasForbidden(name, false))
        return QCoreApplication::translate("qtmux::savedview", "Der Name enthält Steuer-, Format- oder Richtungszeichen.");
    return {};
}

std::optional<SessionEntry> sessionFromConfig(const QVariantMap &config)
{
    SessionEntry s;
    switch (config.value(QStringLiteral("type")).toInt()) {
    case int(Session::Type::Shell): s.kind = SessionKind::Shell; break;
    case int(Session::Type::Ssh): s.kind = SessionKind::Ssh; break;
    case int(Session::Type::Serial): s.kind = SessionKind::Serial; break;
    case int(Session::Type::App): s.kind = SessionKind::Plugin; break;
    default: return std::nullopt;
    }
    s.uid = config.value(QStringLiteral("sessionUid")).toString();
    s.sshPort = config.value(QStringLiteral("sshPort"), s.sshPort).toInt();
    s.baud = config.value(QStringLiteral("baud"), s.baud).toInt();
    for (const TextField &t : kTextFields) s.*t.member = config.value(QLatin1String(t.key)).toString();
    return s;
}

QVariantMap sessionToConfig(const SessionEntry &s)
{
    Session::Type type = Session::Type::Shell;
    switch (s.kind) {
    case SessionKind::Shell: break;
    case SessionKind::Ssh: type = Session::Type::Ssh; break;
    case SessionKind::Serial: type = Session::Type::Serial; break;
    case SessionKind::Plugin: type = Session::Type::App; break;
    }
    QVariantMap m{{QStringLiteral("type"), int(type)},
                  {QStringLiteral("sessionUid"), s.uid},
                  {QStringLiteral("sshPort"), s.sshPort},
                  {QStringLiteral("baud"), s.baud}};
    for (const TextField &t : kTextFields) m.insert(QLatin1String(t.key), s.*t.member);
    return m;
}

namespace {

QByteArray serialized(const SavedView &v)
{
    QJsonArray windows;
    for (const SavedWindow &w : v.windows) {
        QJsonArray sessions;
        for (const SessionEntry &s : w.sessions) sessions.append(sessionObject(s));
        windows.append(QJsonObject{{"name", w.name}, {"group", w.group}, {"activeSession", w.activeSession},
                                   {"sessions", sessions}, {"layout", layoutObject(w.layout)}});
    }
    QJsonObject appearance{{"sidebarWidth", v.appearance.sidebarWidth},
                           {"sidebarCollapsed", v.appearance.sidebarCollapsed},
                           {"statusBarVisible", v.appearance.statusBarVisible},
                           {"collapsedGroups", QJsonArray::fromStringList(v.appearance.collapsedGroups)}};
    if (const QRect g = v.appearance.geometry; !g.isNull())
        appearance.insert(QLatin1String("geometry"), QJsonObject{{"x", g.x()}, {"y", g.y()}, {"width", g.width()}, {"height", g.height()}});

    QJsonObject root{{"format", QString::fromLatin1(kFormatMarker)}, {"version", kFormatVersion},
                     {"id", v.id}, {"name", v.name}, {"created", v.createdMs}, {"installation", v.installation},
                     {"windows", windows}, {"activeWindow", v.activeWindow}, {"appearance", appearance},
                     {"settings", v.settings}};
    if (v.structure) root.insert(QLatin1String("structure"), QJsonDocument::fromJson(v.structure->toJson()).object());
    if (v.rights)
        root.insert(QLatin1String("rights"), QJsonObject{{"mode", roleaudit::modeKey(v.rights->mode)},
                                                         {"unknownCaller", roleenforce::unknownCallerKey(v.rights->unknownCaller)}});
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

/// Was ein Verlauf in der Datei belegt, samt seinem Feld.
qsizetype storedSize(const QByteArray &history)
{
    constexpr qsizetype kField = sizeof(R"(,"history":"")") - 1;
    return history.isEmpty() ? 0 : (history.size() + 2) / 3 * 4 + kField;
}

/// Lässt die größten Verläufe weg, bis `excess` Bytes frei sind; bei gleicher Größe die hinteren zuerst. `false`,
/// wenn es keinen mehr gibt. Keiner fällt umsonst weg: Käme einer davon zurück, wäre die Datei wieder zu groß.
bool dropHistories(SavedView *v, qsizetype excess, QList<Omission> *omitted)
{
    while (excess > 0) {
        SessionEntry *largest = nullptr;
        QString window;
        for (SavedWindow &w : v->windows)
            for (SessionEntry &s : w.sessions)
                if (!s.history.isEmpty() && (!largest || s.history.size() >= largest->history.size())) {
                    largest = &s;
                    window = w.name;
                }
        if (!largest) return false;
        excess -= storedSize(largest->history);
        largest->history.clear();
        omitted->append({Omission::What::History, largest->uid, window,
                         QCoreApplication::translate("qtmux::savedview", "Der Verlauf dieses Bereichs passt nicht mehr in die Sicht (erlaubt sind "
                                                                        "zusammen %1 MB).").arg(limits::kMaxFileBytes / (1024 * 1024))});
    }
    return true;
}

}  // namespace

Result toJson(const SavedView &given, QByteArray *out)
{
    SavedView v = given;
    Failure f;
    Tidier tidier;
    tidier.view(&v);
    if (!checkView(v, &f)) return f.result;
    omitUnfit(&v, &f.result.omitted);
    f.result.cleaned = tidier.cleaned;

    // Erst gerechnet, dann gebaut: Sonst entstünde für zu viele Verläufe erst ein riesiger Text.
    qsizetype histories = 0;
    for (const SavedWindow &w : std::as_const(v.windows))
        for (const SessionEntry &s : w.sessions) histories += storedSize(s.history);
    dropHistories(&v, histories - limits::kMaxFileBytes, &f.result.omitted);
    QByteArray json = serialized(v);
    while (json.size() > limits::kMaxFileBytes && dropHistories(&v, json.size() - limits::kMaxFileBytes, &f.result.omitted))
        json = serialized(v);
    if (json.size() > limits::kMaxFileBytes) {
        f.fail(E::TooLarge, QCoreApplication::translate("qtmux::savedview", "Die Sicht ist zu groß (%1 MB, erlaubt sind %2 MB).")
                                .arg(json.size() / (1024 * 1024)).arg(limits::kMaxFileBytes / (1024 * 1024)));
        return f.result;
    }
    f.result.version = kFormatVersion;
    *out = json;
    return f.result;
}

Result fromJson(const QByteArray &json, SavedView *out)
{
    Reader r;
    if (json.size() > limits::kMaxFileBytes) {
        r.fail(E::TooLarge, QCoreApplication::translate("qtmux::savedview", "Die Sicht ist zu groß (%1 MB, erlaubt sind %2 MB).")
                                .arg(json.size() / (1024 * 1024)).arg(limits::kMaxFileBytes / (1024 * 1024)));
        return r.result;
    }
    if (json.trimmed().isEmpty()) {
        r.fail(E::Empty, QCoreApplication::translate("qtmux::savedview", "Die Datei ist leer."));
        return r.result;
    }
    if (tooDeep(json)) {
        r.Failure::tooDeep();
        return r.result;
    }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        r.fail(E::NotJson, QCoreApplication::translate("qtmux::savedview", "Die Datei ist kein lesbares JSON-Objekt."));
        return r.result;
    }
    const QJsonObject root = doc.object();
    if (root.value(QLatin1String("format")).toString() != QLatin1String(kFormatMarker)) {
        r.fail(E::Foreign, QCoreApplication::translate("qtmux::savedview", "Die Datei ist keine gespeicherte Sicht von QTmux."));
        return r.result;
    }
    const double version = root.value(QLatin1String("version")).toDouble(0);
    if (version < 1 || version != std::floor(version)) {
        r.fail(E::BadVersion, QCoreApplication::translate("qtmux::savedview", "Die Fassung der Sicht ist ungültig."));
        return r.result;
    }
    r.result.version = int(qMin(version, 2147483647.0));
    if (version > kFormatVersion) {
        r.fail(E::NewerVersion, QCoreApplication::translate("qtmux::savedview", "Die Sicht stammt aus einer neueren QTmux-Fassung (Format %1, bekannt ist %2).")
                                    .arg(r.result.version).arg(kFormatVersion));
        return r.result;
    }

    SavedView v;
    QJsonArray windows;
    const QJsonValue settings = root.value(QLatin1String("settings"));
    if (!r.text(root, "id", &v.id) || !r.text(root, "name", &v.name) || !r.integer(root, "created", &v.createdMs)
        || !r.text(root, "installation", &v.installation) || !r.integer(root, "activeWindow", &v.activeWindow)
        || !r.array(root, "windows", limits::kMaxWindows, &windows) || !r.appearance(root, &v.appearance)
        || (!settings.isUndefined() && !r.object(settings, "settings", &v.settings)) || !r.rights(root, &v.rights))
        return r.result;
    if (v.settings.size() > limits::kMaxSettings) {
        r.tooMany("settings", v.settings.size(), limits::kMaxSettings);
        return r.result;
    }
    int sessions = 0;
    for (const QJsonValue &w : std::as_const(windows)) {
        SavedWindow window;
        if (!r.window(w, &window)) return r.result;
        sessions += int(window.sessions.size());
        if (sessions > limits::kMaxSessions) {
            r.tooMany("sessions", sessions, limits::kMaxSessions);
            return r.result;
        }
        v.windows.append(window);
    }
    if (!r.structure(root, &v.structure)) return r.result;

    Tidier tidier;
    tidier.shown(&v.name, limits::kMaxName);
    tidier.view(&v);
    if (!checkView(v, &r)) return r.result;
    omitUnfit(&v, &r.result.omitted);
    r.result.cleaned += tidier.cleaned;
    *out = v;
    return r.result;
}

}  // namespace qtmux::savedview
