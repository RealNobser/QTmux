#include "RoleAudit.h"

#include "RoleEnforce.h"
#include "SafeFileRead.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QTimeZone>

#include <algorithm>

#if defined(Q_OS_UNIX)
#  include <cerrno>
#  include <fcntl.h>
#  include <sys/stat.h>
#  include <unistd.h>
#endif

namespace qtmux::roleaudit {

using mcptoolroles::Check;
using mcptoolroles::TargetKind;
using roleaccess::Action;
using roleaccess::Caller;
using roleaccess::Decision;
using roleaccess::Target;

// --- Schalter ---------------------------------------------------------------

QString modeKey(Mode m)
{
    switch (m) {
    case Mode::Off: return QStringLiteral("off");
    case Mode::Log: return QStringLiteral("log");
    case Mode::Enforce: return QStringLiteral("enforce");
    }
    return QStringLiteral("log");
}

Mode modeFromKey(const QString &key)
{
    const QString k = key.trimmed().toLower();
    if (k == QLatin1String("off")) return Mode::Off;
    if (k == QLatin1String("enforce")) return Mode::Enforce;
    return Mode::Log;
}

// --- Aufrufer ---------------------------------------------------------------

Caller callerFor(const World &w, int resolvedId, bool conflict, int detectedId)
{
    // Bei einem Widerspruch zwischen Argument und erkanntem Prozess gilt der Prozess: Das
    // Argument kann den Aufrufer nicht zu einer anderen Sitzung machen (QTMUX-166).
    const int id = conflict ? detectedId : resolvedId;
    if (id <= 0) return Caller::unrecognized();
    const QString uid = w.uidOf(id);
    if (uid.isEmpty()) return Caller::unrecognized();
    // Ohne erkannten Prozess stammt die Sitzung aus dem Argument: behauptet (N5).
    return detectedId > 0 ? Caller::session(uid) : Caller::claimedSession(uid);
}

// --- Auflösung der Ziele ----------------------------------------------------

namespace {

/// Was eine Prüfung prüfen soll, nachdem die Zielart aufgelöst ist.
struct Resolved {
    enum class Kind {
        Single,     ///< ein Ziel (`target`)
        Each,       ///< jede Sitzung der Liste (`uids`), leer = leere Auflösung
        Listing,    ///< Einträge einer Auflistung (`entries`)
        Senders,    ///< Absender (`uids`), je Absender `mayIdentify`
        Skip,       ///< nichts zu prüfen (optional und leer)
        Error       ///< nicht auflösbar (`error`, `detail`)
    };
    Kind kind = Kind::Skip;
    Target target;
    QStringList uids;
    QList<QStringList> entries;
    QString error;
    QString detail;
};

Resolved fail(const QString &key, const QString &detail)
{
    Resolved r;
    r.kind = Resolved::Kind::Error;
    r.error = key;
    r.detail = detail;
    return r;
}

/// Ganze, positive Zahl aus einem Argument; sonst `std::nullopt`.
std::optional<int> intArg(const QJsonObject &args, const char *name)
{
    const QJsonValue v = args.value(QLatin1String(name));
    if (!v.isDouble()) return std::nullopt;
    const double d = v.toDouble();
    if (!(d >= 1) || d > 2147483647.0 || d != static_cast<double>(static_cast<int>(d)))
        return std::nullopt;
    return static_cast<int>(d);
}

/// Sitzungen (Laufzeitnummern) → Kennungen; unbekannte ergeben einen Fehler.
std::optional<QStringList> uidsOf(const World &w, const QList<int> &ids, QString *missing)
{
    QStringList out;
    for (int id : ids) {
        const QString uid = w.uidOf(id);
        if (uid.isEmpty()) {
            if (missing) *missing = QStringLiteral("session %1").arg(id);
            return std::nullopt;
        }
        out.append(uid);
    }
    return out;
}

Resolved each(const World &w, const QList<int> &ids, bool optional)
{
    QString missing;
    const auto uids = uidsOf(w, ids, &missing);
    if (!uids) return fail(QStringLiteral("target-unresolved"), missing);
    Resolved r;
    if (uids->isEmpty() && optional) return r;   // Skip
    r.kind = Resolved::Kind::Each;
    r.uids = *uids;
    return r;
}

Resolved windowTarget(const World &w, int windowId, bool optional)
{
    const auto ids = w.sessionsOfWindow(windowId);
    if (!ids) return fail(QStringLiteral("target-unresolved"), QStringLiteral("window %1").arg(windowId));
    return each(w, *ids, optional);
}

/// Sitzungen aller Windows, deren Gruppe `name` ist.
QList<int> groupSessions(const World &w, const QString &name)
{
    QList<int> out;
    for (int wid : w.windowOrder()) {
        if (w.groupOfWindow(wid) != name) continue;
        if (const auto ids = w.sessionsOfWindow(wid)) out += *ids;
    }
    return out;
}

/// Die Sektion, über die `WindowModel::moveGroup` die Gruppe springen lässt (Nachbargruppe
/// oder Lauf gruppenloser Windows), als Sitzungen. Leer, wenn die Gruppe am Rand steht.
QList<int> neighbourSessions(const World &w, const QString &name, int dir)
{
    const QList<int> order = w.windowOrder();
    int gStart = -1, gEnd = -1;
    for (int i = 0; i < order.size(); ++i)
        if (w.groupOfWindow(order.at(i)) == name) {
            if (gStart < 0) gStart = i;
            gEnd = i;
        }
    if (gStart < 0) return {};
    int t = -1;
    if (dir < 0 && gStart > 0) t = gStart - 1;
    else if (dir > 0 && gEnd < order.size() - 1) t = gEnd + 1;
    if (t < 0) return {};
    const QString tv = w.groupOfWindow(order.at(t));
    int tStart = t, tEnd = t;
    while (tStart > 0 && w.groupOfWindow(order.at(tStart - 1)) == tv) --tStart;
    while (tEnd < order.size() - 1 && w.groupOfWindow(order.at(tEnd + 1)) == tv) ++tEnd;
    QList<int> out;
    for (int i = tStart; i <= tEnd; ++i)
        if (const auto ids = w.sessionsOfWindow(order.at(i))) out += *ids;
    return out;
}

Resolved resolve(const Hierarchy &h, const Caller &caller, const QString &tool, const Check &c,
                 const QJsonObject &args, const World &w)
{
    Resolved r;
    switch (c.target) {
    case TargetKind::None:
    case TargetKind::Self:
        r.kind = Resolved::Kind::Single;
        r.target = Target::none();
        return r;

    case TargetKind::Session: {
        const auto id = intArg(args, c.param);
        if (!id) return fail(QStringLiteral("target-unresolved"), QLatin1String(c.param));
        const QString uid = w.uidOf(*id);
        if (uid.isEmpty()) return fail(QStringLiteral("target-unresolved"), QStringLiteral("session %1").arg(*id));
        r.kind = Resolved::Kind::Single;
        r.target = Target::session(uid);
        return r;
    }

    case TargetKind::SessionWindow: {
        const auto id = intArg(args, c.param);
        if (!id) return fail(QStringLiteral("target-unresolved"), QLatin1String(c.param));
        const int wid = w.windowOfSession(*id);
        if (wid < 0) return fail(QStringLiteral("target-unresolved"), QStringLiteral("session %1").arg(*id));
        return windowTarget(w, wid, c.optional);
    }

    case TargetKind::SessionOrAll: {
        if (c.extraParam && args.value(QLatin1String(c.extraParam)).toBool(false))
            return each(w, w.allSessions(), c.optional);
        Check single = c;
        single.target = TargetKind::Session;
        return resolve(h, caller, tool, single, args, w);
    }

    case TargetKind::SessionListOrFuture: {
        const QJsonValue v = args.value(QLatin1String(c.param));
        if (v.isUndefined() || v.isNull() || (v.isArray() && v.toArray().isEmpty())) {
            r.kind = Resolved::Kind::Single;
            r.target = Target::unbounded();
            return r;
        }
        if (!v.isArray()) return fail(QStringLiteral("target-unresolved"), QLatin1String(c.param));
        QList<int> ids;
        for (const QJsonValue &e : v.toArray()) {
            // Ungültige Kennungen (keine Zahl, ≤ 0) streicht der Verteiler still; hier sind
            // sie ein Fehler der Beurteilung (Hinweis in McpToolRoles.h).
            const QJsonObject one{{QStringLiteral("x"), e}};
            const auto id = intArg(one, "x");
            if (!id) return fail(QStringLiteral("target-unresolved"), QLatin1String(c.param));
            ids.append(*id);
        }
        return each(w, ids, c.optional);
    }

    case TargetKind::AllSessions: {
        r.kind = Resolved::Kind::Listing;
        for (const QList<int> &entry : w.listingEntries(tool)) {
            QStringList uids;
            for (int id : entry) {
                const QString uid = w.uidOf(id);
                if (!uid.isEmpty()) uids.append(uid);
            }
            r.entries.append(uids);
        }
        return r;
    }

    case TargetKind::Senders: {
        // Absender der Warteschlange am Ziel der ersten Prüfung (`id`).
        const auto id = intArg(args, "id");
        if (!id) return fail(QStringLiteral("target-unresolved"), QStringLiteral("id"));
        if (w.uidOf(*id).isEmpty())
            return fail(QStringLiteral("target-unresolved"), QStringLiteral("session %1").arg(*id));
        QStringList uids;
        for (int s : w.queueSenders(*id)) {
            if (s <= 0) continue;   // der Mensch oder unbekannt: darf genannt werden
            const QString uid = w.uidOf(s);
            if (!uid.isEmpty()) uids.append(uid);
        }
        if (uids.isEmpty() && c.optional) return r;   // Skip
        r.kind = Resolved::Kind::Senders;
        r.uids = uids;
        return r;
    }

    case TargetKind::Window: {
        const auto id = intArg(args, c.param);
        if (!id) return fail(QStringLiteral("target-unresolved"), QLatin1String(c.param));
        return windowTarget(w, *id, c.optional);
    }

    case TargetKind::WindowOrActive: {
        if (args.contains(QLatin1String(c.param))) {
            Check win = c;
            win.target = TargetKind::Window;
            return resolve(h, caller, tool, win, args, w);
        }
        Check act = c;
        act.target = TargetKind::ActiveWindow;
        return resolve(h, caller, tool, act, args, w);
    }

    case TargetKind::ActiveWindow: {
        const int wid = w.activeWindow();
        if (wid < 0) return each(w, {}, c.optional);   // kein aktives Window: leer
        return windowTarget(w, wid, c.optional);
    }

    case TargetKind::PaneOrActive: {
        int pane = -1;
        if (args.contains(QLatin1String(c.param))) {
            const auto id = intArg(args, c.param);
            if (!id) return fail(QStringLiteral("target-unresolved"), QLatin1String(c.param));
            pane = *id;
        } else {
            pane = w.activePane();
        }
        const int sid = pane > 0 ? w.sessionOfPane(pane) : -1;
        if (sid <= 0) return fail(QStringLiteral("target-unresolved"), QStringLiteral("pane %1").arg(pane));
        return each(w, {sid}, c.optional);
    }

    case TargetKind::PaneWindow:
    case TargetKind::PaneWindowOrActive: {
        if (c.target == TargetKind::PaneWindowOrActive && !args.contains(QLatin1String(c.param))) {
            Check act = c;
            act.target = TargetKind::ActiveWindow;
            return resolve(h, caller, tool, act, args, w);
        }
        const auto id = intArg(args, c.param);
        if (!id) return fail(QStringLiteral("target-unresolved"), QLatin1String(c.param));
        const int wid = w.windowOfPane(*id);
        if (wid < 0) return fail(QStringLiteral("target-unresolved"), QStringLiteral("pane %1").arg(*id));
        return windowTarget(w, wid, c.optional);
    }

    case TargetKind::Group: {
        // Gruppenname nur zum Auflösen, nie ins Protokoll (er ist wie ein Titel).
        const QString name = args.value(QLatin1String(c.param)).toString().trimmed();
        if (name.isEmpty() && c.optional) return r;   // „ohne Gruppe“: nichts zu prüfen
        return each(w, groupSessions(w, name), c.optional);
    }

    case TargetKind::NeighbourSection: {
        const QString name = args.value(QLatin1String(c.param)).toString().trimmed();
        const QString dir = args.value(QLatin1String(c.extraParam)).toString().toLower();
        const int d = dir == QLatin1String("up") ? -1 : (dir == QLatin1String("down") ? 1 : 0);
        if (d == 0) return fail(QStringLiteral("target-unresolved"), QLatin1String(c.extraParam));
        return each(w, neighbourSessions(w, name, d), c.optional);
    }

    case TargetKind::CallerNode: {
        r.kind = Resolved::Kind::Single;
        std::optional<hierarchy::Membership> m;
        if (caller.kind == Caller::Kind::Session) m = h.membershipOf(caller.sessionUid);
        r.target = m ? Target::atNode(m->node) : Target::none();
        return r;
    }
    }
    return fail(QStringLiteral("target-unresolved"), QStringLiteral("kind"));
}

Denial denial(int index, const Check &c, const Decision &d, const QString &uid, int withheld = 0)
{
    Denial x;
    x.check = index;
    x.action = c.action;
    x.targetKind = c.target;
    x.targetUid = uid;
    x.withheld = withheld;
    x.decision = d;
    return x;
}

}  // namespace

Evaluation evaluate(const Hierarchy &h, const Caller &caller, const QString &tool,
                    const QJsonObject &args, const World &w)
{
    Evaluation ev;
    const auto rule = mcptoolroles::ruleFor(tool);
    if (!rule) return ev;
    for (int i = 0; i < rule->checks.size(); ++i) {
        const Check &c = rule->checks.at(i);
        if (c.whenParam && !args.value(QLatin1String(c.whenParam)).toBool(false)) continue;
        const Resolved r = resolve(h, caller, tool, c, args, w);
        switch (r.kind) {
        case Resolved::Kind::Skip:
            if (c.optional && c.param) {
                const QJsonValue v = args.value(QLatin1String(c.param));
                if ((v.isString() && !v.toString().trimmed().isEmpty()) || v.isDouble()
                    || (v.isArray() && !v.toArray().isEmpty()))
                    ev.namedButEmpty.append(i);
            }
            break;
        case Resolved::Kind::Error:
            ev.errors.append({i, r.error, r.detail});
            break;
        case Resolved::Kind::Single: {
            const Decision d = roleaccess::decide(h, caller, c.action, r.target);
            if (!d.allowed) {
                Denial x = denial(i, c, d, r.target.sessionUid);
                // N7: Die Höchstzahl zählt auch Sitzungen, die gerade nicht laufen (eine
                // Zugehörigkeit fällt nur beim Schließen weg). Der Eintrag nennt, wie viele.
                if (d.reason == roleaccess::Reason::SessionLimitReached
                    && r.target.kind == Target::Kind::Node) {
                    QSet<QString> running;
                    for (int id : w.allSessions()) running.insert(w.uidOf(id));
                    x.notRunning = 0;
                    for (const QString &uid : h.sessionsOf(r.target.node))
                        if (!running.contains(uid)) ++x.notRunning;
                }
                ev.denials.append(x);
            }
            break;
        }
        case Resolved::Kind::Each: {
            // Gleiche Bedeutung wie roleaccess::decideEach (erste Ablehnung, leer = Ablehnung
            // für Rollen); hier zusätzlich mit der Kennung der abgelehnten Sitzung.
            if (r.uids.isEmpty()) {
                const Decision d = roleaccess::decideEach(h, caller, c.action, {});
                if (!d.allowed) ev.denials.append(denial(i, c, d, {}));
                break;
            }
            for (const QString &uid : r.uids) {
                const Decision d = roleaccess::decide(h, caller, c.action, Target::session(uid));
                if (!d.allowed) {
                    ev.denials.append(denial(i, c, d, uid));
                    break;
                }
            }
            break;
        }
        case Resolved::Kind::Listing:
            // Je Eintrag, der nicht ganz erschiene, eine Ablehnung (die erste fremde Sitzung).
            for (const QStringList &entry : r.entries) {
                const roleaccess::EntryView v = roleaccess::entryView(h, caller, entry);
                if (v.mode == roleaccess::EntryView::Mode::Full) continue;
                for (const QString &uid : entry) {
                    if (v.shown.contains(uid)) continue;
                    ev.denials.append(denial(i, c, roleaccess::decide(h, caller, c.action, Target::session(uid)),
                                             uid, v.withheld));
                    break;
                }
            }
            break;
        case Resolved::Kind::Senders:
            for (const QString &uid : r.uids) {
                if (roleaccess::mayIdentify(h, caller, uid)) continue;
                ev.denials.append(denial(i, c, roleaccess::decide(h, caller, c.action, Target::session(uid)), uid));
            }
            break;
        }
    }
    return ev;
}

// --- Einträge ---------------------------------------------------------------

QString Entry::identity() const
{
    // Zeit und Zähler gehören nicht dazu; die Entscheidung als kompaktes JSON.
    return QStringList{kind == Kind::Denied ? QStringLiteral("d") : QStringLiteral("e"), tool,
                       QString::number(check), action, targetKind, callerUid, callerRole,
                       callerClaimed ? QStringLiteral("c") : QStringLiteral("r"), targetUid, QString::number(withheld),
                       QString::number(notRunning), error, detail, enforced ? QStringLiteral("x") : QString(),
                       QString::fromUtf8(QJsonDocument(decision).toJson(QJsonDocument::Compact))}
        .join(QChar(0x1f));
}

QString Entry::counterKey() const
{
    if (kind == Kind::Error) return QStringLiteral("error:") + error;
    return decision.value(QStringLiteral("reason")).toString();
}

QJsonObject Entry::toJson() const
{
    auto iso = [](qint64 ms) {
        return QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::UTC).toString(Qt::ISODateWithMs);
    };
    QJsonObject o{{"kind", kind == Kind::Denied ? QStringLiteral("denied") : QStringLiteral("error")},
                  {"tool", tool},
                  {"check", check},
                  {"caller", QJsonObject{{"uid", callerUid},
                                          {"role", callerRole},
                                          {"source", decision.value(QLatin1String("callerKind")).toString()
                                                             == QLatin1String("unrecognized")
                                                         ? QStringLiteral("unrecognized")
                                                     : callerClaimed ? QStringLiteral("claimed")
                                                                   : QStringLiteral("detected")}}},
                  {"first", iso(firstMs)},
                  {"last", iso(lastMs)},
                  {"count", count}};
    if (!action.isEmpty()) o.insert("action", action);
    if (!targetKind.isEmpty()) o.insert("targetKind", targetKind);
    if (!targetUid.isEmpty()) o.insert("targetUid", targetUid);
    if (withheld > 0) o.insert("withheld", withheld);
    if (notRunning >= 0) o.insert("notRunning", notRunning);
    if (enforced) o.insert("enforced", true);
    if (kind == Kind::Denied) {
        o.insert("decision", decision);
    } else {
        o.insert("error", error);
        if (!detail.isEmpty()) o.insert("detail", detail);
    }
    return o;
}

QList<Entry> entriesFor(const Hierarchy &h, const Caller &caller, const QString &tool,
                        const Evaluation &ev)
{
    QList<Entry> out;
    const auto rule = mcptoolroles::ruleFor(tool);
    QString role = hierarchy::roleKey(hierarchy::Role::None);
    if (caller.kind == Caller::Kind::Session)
        if (const auto m = h.membershipOf(caller.sessionUid)) role = hierarchy::roleKey(m->role);
    for (const Denial &d : ev.denials) {
        Entry e;
        e.kind = Entry::Kind::Denied;
        e.tool = tool;
        e.check = d.check;
        e.action = roleaccess::actionKey(d.action);
        e.targetKind = mcptoolroles::targetKindKey(d.targetKind);
        e.callerUid = caller.sessionUid;
        e.callerRole = role;
        e.callerClaimed = caller.source == Caller::Source::Claimed;
        e.targetUid = d.targetUid;
        e.withheld = d.withheld;
        e.notRunning = d.notRunning;
        e.decision = d.decision.toJson();
        out.append(e);
    }
    for (const EvalError &x : ev.errors) {
        Entry e;
        e.kind = Entry::Kind::Error;
        e.tool = tool;
        e.check = x.check;
        if (rule && x.check >= 0 && x.check < rule->checks.size()) {
            e.action = roleaccess::actionKey(rule->checks.at(x.check).action);
            e.targetKind = mcptoolroles::targetKindKey(rule->checks.at(x.check).target);
        }
        e.callerUid = caller.sessionUid;
        e.callerRole = role;
        e.callerClaimed = caller.source == Caller::Source::Claimed;
        e.error = x.key;
        e.detail = x.detail;
        out.append(e);
    }
    return out;
}

// --- Protokoll ---------------------------------------------------------------

AuditLog::AuditLog(const QString &filePath, Limits limits) : m_path(filePath), m_limits(limits)
{
    if (m_limits.ringSize < 1) m_limits.ringSize = 1;
}

AuditLog::~AuditLog()
{
    flush(QDateTime::currentMSecsSinceEpoch(), true);
}

namespace {

/// Nur eine reguläre Datei oder noch gar keine ist ein Ziel des Protokolls (N4, Bauartregel
/// „ein Pfad von außen ist eine Eingabe“, schreibend): Ein FIFO ließe das Öffnen im GUI-Thread
/// für immer blockieren, über einen Verweis landete das Protokoll in dessen Ziel, ein Gerät
/// oder Verzeichnis ist ohnehin keins. `QFileInfo::isFile` folgt Verweisen, darum zuerst
/// `isSymLink`.
bool regularOrAbsent(const QString &path, QString *why)
{
    const QFileInfo fi(path);
    if (fi.isSymLink()) {
        *why = QStringLiteral("%1 is a link; not written").arg(path);
        return false;
    }
    if (fi.exists() && !fi.isFile()) {
        *why = QStringLiteral("%1 is not a regular file; not written").arg(path);
        return false;
    }
    return true;
}

}  // namespace

QString toolKey(const QString &tool)
{
    return mcptoolroles::ruleFor(tool) ? tool : QString::fromLatin1(kUnknownTool);
}

void AuditLog::record(Entry e, qint64 nowMs)
{
    e.tool = toolKey(e.tool);   // nie ein fremder Name in voller Länge (N3)
    // Zähler je Grund und Rolle; eine nur behauptete Identität zählt getrennt (`<rolle>:claimed`).
    m_counters[e.counterKey()][e.callerClaimed ? e.callerRole + QStringLiteral(":claimed")
                                               : e.callerRole] += 1;
    const QString id = e.identity();
    const auto it = m_open.constFind(id);
    if (it != m_open.constEnd()) {
        Entry &open = m_ring[it.value()];
        // 🔑 Gemessen ab dem ERSTEN Auftreten, nicht ab dem letzten (N2): Sonst hielte eine
        // Schleife, die schneller als das Fenster wiederholt, den Eintrag für immer offen, und
        // die Datei sähe ihn nie (bei einem Absturz wäre er verloren). So steht jeder Eintrag
        // spätestens ein Fenster nach seinem Beginn in der Datei; der nächste beginnt neu.
        if (nowMs - open.firstMs <= m_limits.mergeWindowMs) {
            ++open.count;
            open.lastMs = nowMs;
            flush(nowMs);
            return;
        }
    }
    flush(nowMs);   // schreibt u. a. den alten offenen Eintrag gleicher Art
    e.firstMs = e.lastMs = nowMs;
    e.count = 1;
    if (m_ring.size() >= m_limits.ringSize) {
        // Der älteste fällt aus dem Ring; steht er noch nicht in der Datei, jetzt schreiben.
        const Entry oldest = m_ring.takeFirst();
        const QString oid = oldest.identity();
        if (m_open.value(oid, -1) == 0) {
            m_open.remove(oid);
            write(oldest);
        }
        for (auto o = m_open.begin(); o != m_open.end(); ++o) --o.value();
    }
    m_ring.append(e);
    m_open.insert(id, static_cast<int>(m_ring.size() - 1));
}

void AuditLog::flush(qint64 nowMs, bool all)
{
    if (m_open.isEmpty()) return;
    // In der Reihenfolge des Rings schreiben, damit die Datei zeitlich geordnet bleibt.
    QList<int> done;
    for (auto o = m_open.cbegin(); o != m_open.cend(); ++o) {
        const Entry &e = m_ring.at(o.value());
        if (all || nowMs - e.firstMs > m_limits.mergeWindowMs) done.append(o.value());
    }
    std::sort(done.begin(), done.end());
    for (int idx : done) {
        const Entry &e = m_ring.at(idx);
        m_open.remove(e.identity());
        write(e);
    }
}

RefusalSummary AuditLog::refusals(qint64 sinceMs) const
{
    RefusalSummary out;
    // Einträge desselben Aufrufs tragen dieselbe erste Zeit; für den Aufrufer, das Werkzeug und
    // diese Zeit zählt der größte. Die Kennung des Aufrufers verlässt diese Funktion nicht.
    struct Call { qint64 count = 0, lastMs = 0; bool enforced = false; QString role, tool; };
    QHash<QString, Call> calls;
    const auto take = [&](const QJsonObject &o) {
        const auto ms = [&o](const char *key) {
            return QDateTime::fromString(o.value(QLatin1String(key)).toString(), Qt::ISODateWithMs).toMSecsSinceEpoch();
        };
        const qint64 first = ms("first"), last = ms("last");
        const QString tool = o.value(QLatin1String("tool")).toString();
        if (first <= 0 || last < first || tool.isEmpty()) return;
        if (out.oldestMs == 0 || first < out.oldestMs) out.oldestMs = first;
        const QString target = o.value(QLatin1String("targetKind")).toString();
        if (last < sinceMs || target == mcptoolroles::targetKindKey(mcptoolroles::TargetKind::AllSessions)
            || target == mcptoolroles::targetKindKey(mcptoolroles::TargetKind::Senders))
            return;
        const QJsonObject caller = o.value(QLatin1String("caller")).toObject();
        // Ohne feststellbaren Aufrufer gehört der Eintrag zu keiner Rolle.
        const QString reason = o.value(QLatin1String("decision")).toObject().value(QLatin1String("reason")).toString();
        if (reason == QLatin1String(roleenforce::kUntraceableCaller)
            || reason == QLatin1String(roleenforce::kUnidentifiedProgram))
            return;
        const bool enforced = o.value(QLatin1String("enforced")).toBool();
        Call &c = calls[QStringList{caller.value(QLatin1String("uid")).toString(), tool, QString::number(first),
                                    enforced ? QStringLiteral("x") : QString()}.join(QChar(0x1f))];
        c.count = std::max<qint64>(c.count, std::max(1, o.value(QLatin1String("count")).toInt()));
        c.lastMs = std::max(c.lastMs, last);
        c.enforced = enforced;
        c.role = caller.value(QLatin1String("role")).toString();
        c.tool = toolKey(tool);   // die Datei kann von Hand geändert sein: nie ein fremder Name
    };
    if (!m_path.isEmpty())
        for (const QString &path : {m_path + QStringLiteral(".1"), m_path}) {
            if (!QFileInfo::exists(path)) continue;
            const safefile::Result r = safefile::read(path, m_limits.maxFileBytes);
            if (!r.ok) {
                out.error = r.error;
                continue;
            }
            for (const QByteArray &line : r.data.split('\n'))
                if (!line.isEmpty()) take(QJsonDocument::fromJson(line).object());
        }
    // Ohne Datei steht alles im Ring, sonst nur, was noch offen ist.
    if (m_path.isEmpty())
        for (const Entry &e : m_ring) take(e.toJson());
    else
        for (const int i : m_open) take(m_ring.at(i).toJson());

    QHash<QString, qsizetype> index;
    for (const Call &c : std::as_const(calls)) {
        const QString key = c.role + QChar(0x1f) + c.tool;
        if (!index.contains(key)) {
            index.insert(key, out.rows.size());
            out.rows << RefusalSummary::Row{c.role, c.tool, 0, 0, 0};
        }
        RefusalSummary::Row &row = out.rows[index.value(key)];
        (c.enforced ? row.refused : row.wouldRefuse) += c.count;
        row.lastMs = std::max(row.lastMs, c.lastMs);
    }
    std::sort(out.rows.begin(), out.rows.end(), [](const RefusalSummary::Row &a, const RefusalSummary::Row &b) {
        const qint64 x = a.wouldRefuse + a.refused, y = b.wouldRefuse + b.refused;
        if (x != y) return x > y;
        return a.role != b.role ? a.role < b.role : a.tool < b.tool;
    });
    return out;
}

void AuditLog::write(const Entry &e)
{
    if (m_path.isEmpty()) return;
    QByteArray line = QJsonDocument(e.toJson()).toJson(QJsonDocument::Compact);
    line.append('\n');
    if (line.size() > m_limits.maxFileBytes) {
        m_lastError = QStringLiteral("entry larger than the file limit");
        return;
    }
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    QString why;
    if (!regularOrAbsent(m_path, &why)) {
        m_lastError = why;   // der Eintrag bleibt im Ring
        return;
    }
    const QFileInfo fi(m_path);
    if (fi.exists() && fi.size() + line.size() > m_limits.maxFileBytes) {
        // Eine Generation weiterschieben: die alte `.1` fällt weg. Ist sie keine reguläre
        // Datei, wird nichts entfernt und nicht weitergeschoben.
        const QString older = m_path + QStringLiteral(".1");
        if (!regularOrAbsent(older, &why)) {
            m_lastError = why;
            return;
        }
        QFile::remove(older);
        if (!QFile::rename(m_path, older)) {
            // Lässt sich die Datei nicht weiterschieben, wird sie nicht über die Grenze
            // hinaus verlängert: Der Eintrag steht dann nur im Ring.
            m_lastError = QStringLiteral("could not rotate %1").arg(m_path);
            return;
        }
    }
#if defined(Q_OS_UNIX)
    // Zwischen Prüfung und Öffnen kann etwas anderes an die Stelle treten: Das Öffnen selbst
    // folgt darum keinem Verweis (O_NOFOLLOW), blockiert an keinem FIFO (O_NONBLOCK; ohne Leser
    // scheitert es dann mit ENXIO) und prüft das Geöffnete noch einmal.
    const int fd = ::open(QFile::encodeName(m_path).constData(),
                          O_WRONLY | O_APPEND | O_CREAT | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC, 0666);
    if (fd < 0) {
        m_lastError = QStringLiteral("%1: %2").arg(m_path, qt_error_string(errno));
        return;
    }
    struct stat st {};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        ::close(fd);
        m_lastError = QStringLiteral("%1 is not a regular file; not written").arg(m_path);
        return;
    }
    QFile f;
    if (!f.open(fd, QIODevice::WriteOnly | QIODevice::Append, QFileDevice::AutoCloseHandle)) {
        ::close(fd);
        m_lastError = f.errorString();
        return;
    }
#else
    QFile f(m_path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Append)) {
        m_lastError = f.errorString();
        return;
    }
#endif
    if (f.write(line) != line.size()) m_lastError = f.errorString();
}

QJsonObject AuditLog::counters() const
{
    QJsonObject out;
    for (auto it = m_counters.cbegin(); it != m_counters.cend(); ++it) {
        QJsonObject roles;
        for (auto r = it.value().cbegin(); r != it.value().cend(); ++r)
            roles.insert(r.key(), static_cast<double>(r.value()));
        out.insert(it.key(), roles);
    }
    return out;
}

QJsonObject AuditLog::unrecognizedCalls() const
{
    QJsonObject out;
    for (auto it = m_unrecognized.cbegin(); it != m_unrecognized.cend(); ++it)
        out.insert(it.key(), static_cast<double>(it.value()));
    return out;
}

}  // namespace qtmux::roleaudit
