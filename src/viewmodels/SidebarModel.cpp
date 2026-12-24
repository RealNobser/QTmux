#include "SidebarModel.h"
#include "Revision.h"

#include "ActivityMark.h"
#include "HierarchyStore.h"
#include "MembershipInfo.h"
#include "Session.h"
#include "Window.h"

#include <QSettings>

#include <algorithm>

namespace qtmux {

using hierarchy::Hierarchy;
using hierarchy::NodeKind;

namespace {

const QChar kSep(0x1F);   // Trennzeichen im Abschnittsschlüssel; kommt in keinem Gruppennamen vor
const char *kCollapsedKey = "sidebar/collapsedNodes";
const char *kNodeOrderKey = "sidebar/nodeOrder";

QString hierSection(const QString &familyId, const QString &projectId)
{
    return QString(kSep) + familyId + kSep + projectId;
}

// Kürzel wie im Entwurf: die ersten zwei Buchstaben.
QString shortOf(const QString &name)
{
    QString out;
    for (const QChar c : name) {
        if (!c.isLetterOrNumber()) continue;
        out += c;
        if (out.size() == 2) break;
    }
    return out.toUpper();
}

// Längste aufsteigende Teilfolge (Indizes in `a`); n ist klein (Fenster), O(n²) genügt.
QList<int> longestIncreasing(const QList<int> &a)
{
    const int n = int(a.size());
    if (n == 0) return {};
    QList<int> len(n, 1), prev(n, -1);
    int best = 0;
    for (int i = 0; i < n; ++i) {
        for (int j = 0; j < i; ++j)
            if (a[j] < a[i] && len[j] + 1 > len[i]) { len[i] = len[j] + 1; prev[i] = j; }
        if (len[i] > len[best]) best = i;
    }
    QList<int> out;
    for (int i = best; i >= 0; i = prev[i]) out.prepend(i);
    return out;
}

} // namespace

bool SidebarModel::Row::sameDisplay(const Row &o) const
{
    return section == o.section && group == o.group && inHierarchy == o.inHierarchy
           && nested == o.nested && top == o.top && role == o.role && nodeKind == o.nodeKind
           && nodeId == o.nodeId && familyId == o.familyId && projectId == o.projectId
           && memberUid == o.memberUid && memberSid == o.memberSid
           && collapsed == o.collapsed;
}

SidebarModel::SidebarModel(QObject *parent) : QAbstractListModel(parent)
{
    loadCollapsed();
    connectStore();
}

HierarchyStore *SidebarModel::store() const
{
    return m_storeForTest ? m_storeForTest : HierarchyStore::instance();
}

void SidebarModel::setStoreForTest(HierarchyStore *s)
{
    m_storeForTest = s;
    connectStore();
    sync();
}

void SidebarModel::connectStore()
{
    HierarchyStore *st = store();
    if (st == m_connectedStore) return;
    if (m_connectedStore) disconnect(m_connectedStore, nullptr, this, nullptr);
    m_connectedStore = st;
    if (st) connect(st, &HierarchyStore::changed, this, &SidebarModel::sync);
}

void SidebarModel::setWindows(WindowModel *m)
{
    if (m_windows == m) return;
    if (m_windows) { disconnect(m_windows, nullptr, this, nullptr); m_windows->setGroupLock({}); }
    m_windows = m;
    connectSource();
    rebuildAll();
    emit windowsChanged();
}

void SidebarModel::setSessions(SessionModel *m)
{
    if (m_sessions == m) return;
    if (m_sessions) { disconnect(m_sessions, nullptr, this, nullptr); m_sessions->setNameRule({}); }
    m_sessions = m;
    if (m_sessions) {
        // Eine neue oder geschlossene Sitzung ändert die Zugehörigkeit eines Fensters erst über
        // dessen Baum (layoutChanged → dataChanged); die Signale hier fangen den Rest.
        connect(m_sessions, &QAbstractItemModel::rowsInserted, this, &SidebarModel::sync);
        connect(m_sessions, &QAbstractItemModel::rowsRemoved, this, &SidebarModel::sync);
        connect(m_sessions, &QAbstractItemModel::modelReset, this, &SidebarModel::sync);
        m_sessions->setNameRule([self = QPointer(this)](const Session *s) { return self ? self->nameOf(s) : s->title(); });
    }
    connectStore();
    sync();
    emit sessionsChanged();
}

QString SidebarModel::groupLock(QObject *window) const
{
    auto *w = qobject_cast<Window *>(window);
    const HierarchyStore *st = store();
    const Row r = describe(w);
    if (!r.inHierarchy || !st) return {};
    if (r.nodeKind == QLatin1String("project"))
        return tr("Dieses Fenster gehört zum Projekt „%1“ und kann deshalb in keine Gruppe.")
            .arg(st->hierarchy().project(r.nodeId)->name);
    return tr("Dieses Fenster gehört zur Familie „%1“ und kann deshalb in keine Gruppe.")
        .arg(st->hierarchy().family(r.nodeId)->name);
}

QString SidebarModel::nameOf(const Session *s) const
{
    Window *w = m_windows ? m_windows->windowById(s->windowId()) : nullptr;
    const QList<int> panes = w ? w->sessionIds() : QList<int>();
    if (!panes.contains(s->id())) return s->title();
    // Wie `windowTitle` in Main.qml: Es spricht die Sitzung, die den Platz bestimmt, sonst das
    // aktive Pane; ein eigener Name des Fensters geht ihrem Titel vor.
    const Row r = describe(w);
    const Session *speaker = m_sessions->sessionById(r.inHierarchy ? r.memberSid : w->sessionOfPane(w->activePaneId()));
    if (!speaker) speaker = m_sessions->sessionById(panes.first());
    const QString name = activitymark::withName(w->name(), speaker ? speaker->title() : QString());
    if (panes.size() < 2 || s->title().isEmpty() || s->title() == name) return name;
    return name + QStringLiteral(" · ") + s->title();
}

void SidebarModel::connectSource()
{
    WindowModel *src = m_windows;
    if (!src) return;
    // Zwei Regeln, die nur kennt, wer Fenster, Sitzungen und Aufbau zugleich sieht. Wer sie braucht
    // (MCP, Übersicht, Dialoge, Auftragsbuch), fragt weiter das Modell, das er schon hat.
    src->setGroupLock([self = QPointer(this)](const Window *w) {
        return self ? self->groupLock(const_cast<Window *>(w)) : QString();
    });
    connect(src, &QAbstractItemModel::rowsAboutToBeRemoved, this,
            [this](const QModelIndex &, int first, int last) {
                // Vor dem Entfernen in der Quelle: Die Daten der übrigen Zeilen bleiben gültig.
                QList<Window *> gone;
                for (int i = first; i <= last; ++i) gone << m_windows->windows().at(i);
                for (Window *w : std::as_const(gone)) {
                    const int p = indexOfWindow(w);
                    if (p < 0) continue;
                    beginRemoveRows({}, p, p);
                    m_rows.removeAt(p);
                    endRemoveRows();
                }
            });
    connect(src, &QAbstractItemModel::rowsRemoved, this, [this] { sync(); });
    connect(src, &QAbstractItemModel::rowsInserted, this,
            [this](const QModelIndex &, int first, int last) {
                for (int i = first; i <= last; ++i) {
                    Window *w = m_windows->windows().at(i);
                    // Ohne Aufbau landet das neue Fenster so an derselben Stelle wie in der
                    // Quelle; mit Aufbau rückt sync() es danach an seinen Platz.
                    int pos = 0;
                    if (i > 0) pos = indexOfWindow(m_windows->windows().at(i - 1)) + 1;
                    pos = std::clamp(pos, 0, int(m_rows.size()));
                    beginInsertRows({}, pos, pos);
                    m_rows.insert(pos, describe(w));
                    endInsertRows();
                }
                sync();
            });
    connect(src, &QAbstractItemModel::rowsMoved, this, [this] { sync(); });
    connect(src, &QAbstractItemModel::dataChanged, this,
            [this](const QModelIndex &tl, const QModelIndex &br, const QList<int> &roles) {
                for (int i = tl.row(); i <= br.row(); ++i) {
                    const int p = indexOfWindow(m_windows->windows().value(i));
                    if (p >= 0) emit dataChanged(index(p), index(p), roles);
                }
                sync();
                if (m_sessions) emit m_sessions->displayNamesChanged();
            });
    connect(src, &QAbstractItemModel::modelReset, this, [this] { rebuildAll(); });
    connect(src, &QAbstractItemModel::layoutChanged, this, [this] { rebuildAll(); });
}

void SidebarModel::rebuildAll()
{
    beginResetModel();
    m_rows = desired();
    endResetModel();
    refreshHeads();
    bump();
}

int SidebarModel::indexOfWindow(const Window *w) const
{
    if (!w) return -1;
    for (int i = 0; i < m_rows.size(); ++i)
        if (m_rows.at(i).window == w) return i;
    return -1;
}

SidebarModel::Row SidebarModel::describe(Window *w) const
{
    Row r;
    r.window = w;
    r.group = w ? w->group() : QString();
    r.section = r.group;
    const HierarchyStore *st = store();
    if (!w || !st || !m_sessions) return r;
    const Hierarchy &h = st->hierarchy();
    for (const int sid : w->sessionIds()) {
        const Session *s = m_sessions->sessionById(sid);
        if (!s || s->uid().isEmpty()) continue;
        const QVariantMap m = membershipinfo::entry(h, s->uid());
        if (m.isEmpty()) continue;
        const QString kind = m.value(QStringLiteral("nodeKind")).toString();
        const QString id = m.value(QStringLiteral("nodeId")).toString();
        // Ein Knoten, den es nicht gibt, ist für die Leiste kein Platz.
        const bool exists = kind == QLatin1String("project") ? h.project(id) != nullptr
                                                              : h.family(id) != nullptr;
        if (!exists) continue;
        r.inHierarchy = true;
        r.nodeKind = kind;
        r.nodeId = id;
        r.role = m.value(QStringLiteral("role")).toString();
        r.memberUid = s->uid();
        r.memberSid = sid;
        r.familyId = m.value(QStringLiteral("familyId")).toString();
        if (!r.familyId.isEmpty() && !h.family(r.familyId)) r.familyId.clear();   // Familie fehlt
        r.projectId = m.value(QStringLiteral("projectId")).toString();
        break;   // die erste entscheidet; die übrigen nennt details()
    }
    if (!r.inHierarchy) return r;
    r.group.clear();
    r.section = hierSection(r.familyId, r.projectId);
    const bool inProject = r.nodeKind == QLatin1String("project");
    r.top = inProject && r.role == QLatin1String("coordinator");
    r.nested = inProject && !r.top;
    r.collapsed = (!r.familyId.isEmpty() && m_collapsed.contains(nodeKey(QStringLiteral("family"), r.familyId)))
                  || (inProject && m_collapsed.contains(nodeKey(QStringLiteral("project"), r.projectId)));
    return r;
}

QList<SidebarModel::Row> SidebarModel::desired() const
{
    QList<Row> all;
    if (!m_windows) return all;
    for (Window *w : m_windows->windows()) all << describe(w);

    QList<Row> out;
    for (const Row &r : std::as_const(all))
        if (!r.inHierarchy) out << r;
    const HierarchyStore *st = store();
    if (!st) return out;
    const Hierarchy &h = st->hierarchy();

    auto appendNode = [&](const QString &kind, const QString &id) {
        QList<Row> rows;
        for (const Row &r : std::as_const(all))
            if (r.nodeKind == kind && r.nodeId == id) rows << r;
        if (rows.isEmpty()) return;
        orderSection(rows, rows.first().section);
        out << rows;
    };
    QSet<QString> knownFamilies;
    for (const hierarchy::Family &f : h.families()) {
        knownFamilies.insert(f.id);
        appendNode(QStringLiteral("family"), f.id);
        for (const hierarchy::Project &p : h.projects())
            if (p.familyId == f.id) appendNode(QStringLiteral("project"), p.id);
    }
    // Projekte ohne Familie (Entscheid 12), auch die, deren Familie es nicht gibt.
    for (const hierarchy::Project &p : h.projects())
        if (p.familyId.isEmpty() || !knownFamilies.contains(p.familyId))
            appendNode(QStringLiteral("project"), p.id);
    return out;
}

void SidebarModel::sync()
{
    if (m_syncing || !m_windows) return;
    m_syncing = true;
    QList<Row> want = desired();
    bool any = false;

    // Gleiche Menge? Sonst (sollte nicht vorkommen) neu aufbauen statt falsch zu zeigen.
    bool sameSet = want.size() == m_rows.size();
    for (int i = 0; sameSet && i < want.size(); ++i) sameSet = indexOfWindow(want.at(i).window) >= 0;
    if (!sameSet) {
        m_syncing = false;
        rebuildAll();
        return;
    }

    // Kleinste Zahl Verschiebungen: Was in der längsten aufsteigenden Teilfolge der
    // Wunschplätze liegt, bleibt; jedes andere Fenster rückt hinter seinen Vorgänger im Wunsch.
    QList<int> target;
    for (const Row &r : std::as_const(m_rows)) {
        int t = -1;
        for (int k = 0; k < want.size(); ++k)
            if (want.at(k).window == r.window) { t = k; break; }
        target << t;
    }
    QSet<Window *> placed;
    for (const int i : longestIncreasing(target)) placed.insert(m_rows.at(i).window);
    for (int t = 0; t < want.size(); ++t) {
        Window *w = want.at(t).window;
        if (placed.contains(w)) continue;
        const int cur = indexOfWindow(w);
        const int dest = t == 0 ? 0 : indexOfWindow(want.at(t - 1).window) + 1;
        if (cur != dest && cur + 1 != dest) {
            beginMoveRows({}, cur, cur, {}, dest);
            m_rows.move(cur, cur < dest ? dest - 1 : dest);
            endMoveRows();
            any = true;
        }
        placed.insert(w);
    }

    // Rückt das aktive Fenster an einen eingeklappten Knoten (Ziehen, Dialog, assign_session),
    // klappt dessen Weg auf: Es verschwände sonst unter der Hand. Klappt der Mensch den Kopf
    // selbst zu, bleibt der Platz gleich, und er bleibt zu.
    const Window *active = m_windows->windows().value(m_windows->activeRow());
    bool revealActive = false;

    // Anzeigewerte je Zeile nachführen.
    for (int i = 0; i < m_rows.size(); ++i) {
        const Row &w = want.at(i);
        if (m_rows.at(i).window != w.window) continue;   // nicht erwartet; sameSet hat geprüft
        if (!m_rows.at(i).sameDisplay(w)) {
            revealActive |= w.window == active && w.collapsed && w.section != m_rows.at(i).section;
            m_rows[i] = w;
            emit dataChanged(index(i), index(i));
            any = true;
        }
    }
    m_syncing = false;
    any |= refreshHeads();
    if (any) bump();
    if (revealActive) reveal(m_windows->activeRow());
}

void SidebarModel::bump()
{
    m_revision = nextRevision(m_revision);
    const bool now = std::any_of(m_rows.cbegin(), m_rows.cend(), [](const Row &r) { return r.inHierarchy; });
    if (now != m_structured) {
        m_structured = now;
        emit structureChanged();
    }
    emit changed();
}

int SidebarModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QHash<int, QByteArray> SidebarModel::roleNames() const
{
    QHash<int, QByteArray> names = m_windows ? m_windows->roleNames() : QHash<int, QByteArray>{};
    names.insert(SectionRole, "section");
    names.insert(SourceRowRole, "sourceRow");
    names.insert(InHierarchyRole, "inHierarchy");
    names.insert(NestedRole, "nested");
    names.insert(MemberRoleRole, "memberRole");
    names.insert(NodeKindRole, "nodeKind");
    names.insert(NodeIdRole, "nodeId");
    names.insert(FamilyIdRole, "familyId");
    names.insert(ProjectIdRole, "projectId");
    names.insert(MemberUidRole, "memberUid");
    names.insert(MemberSidRole, "memberSid");
    names.insert(NodeCollapsedRole, "nodeCollapsed");
    return names;
}

QVariant SidebarModel::data(const QModelIndex &idx, int role) const
{
    if (!idx.isValid() || idx.row() < 0 || idx.row() >= m_rows.size() || !m_windows) return {};
    const Row &r = m_rows.at(idx.row());
    switch (role) {
    case SectionRole: return r.section;
    case SourceRowRole: return int(m_windows->windows().indexOf(r.window));
    case InHierarchyRole: return r.inHierarchy;
    case NestedRole: return r.nested;
    case MemberRoleRole: return r.role;
    case NodeKindRole: return r.nodeKind;
    case NodeIdRole: return r.nodeId;
    case FamilyIdRole: return r.familyId;
    case ProjectIdRole: return r.projectId;
    case MemberUidRole: return r.memberUid;
    case MemberSidRole: return r.memberSid;
    case NodeCollapsedRole: return r.collapsed;
    case WindowModel::GroupRole: return r.group;
    default: break;
    }
    const int src = int(m_windows->windows().indexOf(r.window));
    if (src < 0) return {};
    return m_windows->data(m_windows->index(src), role);
}

int SidebarModel::sourceRow(int row) const
{
    if (!m_windows || row < 0 || row >= m_rows.size()) return -1;
    return int(m_windows->windows().indexOf(m_rows.at(row).window));
}

int SidebarModel::rowForSource(int sourceRow) const
{
    if (!m_windows || sourceRow < 0 || sourceRow >= m_windows->windows().size()) return -1;
    return indexOfWindow(m_windows->windows().at(sourceRow));
}

int SidebarModel::nextSessionWith(int alert, int fromSid) const
{
    if (!m_sessions) return -1;
    QList<SessionAlertEntry> ordered;
    for (const Row &r : m_rows) {
        if (!r.window) continue;
        for (int sid : r.window->sessionIds())
            ordered.append({sid, SessionModel::alertsOf(m_sessions->sessionById(sid))});
    }
    return nextWithAlert(ordered, SessionAlert(alert), fromSid);
}

QVariantMap SidebarModel::place(int row) const
{
    if (row < 0 || row >= m_rows.size()) return {};
    const Row &r = m_rows.at(row);
    return {{QStringLiteral("inHierarchy"), r.inHierarchy}, {QStringLiteral("nested"), r.nested},
            {QStringLiteral("collapsed"), r.collapsed},     {QStringLiteral("role"), r.role},
            {QStringLiteral("nodeKind"), r.nodeKind},       {QStringLiteral("nodeId"), r.nodeId},
            {QStringLiteral("uid"), r.memberUid},           {QStringLiteral("sid"), r.memberSid}};
}

void SidebarModel::setBoard(TaskBoard *b)
{
    if (m_board == b) return;
    m_board = b;
    m_waits.clear();
    m_waitsRevision = -1;
    emit boardChanged();
}

int SidebarModel::speakerSid(QObject *window) const
{
    const int i = indexOfWindow(qobject_cast<Window *>(window));
    return i >= 0 && m_rows.at(i).inHierarchy ? m_rows.at(i).memberSid : -1;
}

QVariantMap SidebarModel::details(QObject *window) const
{
    const int i = indexOfWindow(qobject_cast<Window *>(window));
    const HierarchyStore *st = store();
    if (i < 0 || !m_rows.at(i).inHierarchy || !st || !m_sessions) return {};
    const Row &r = m_rows.at(i);
    auto taskOf = [this](int sid) {
        const QVariantMap t = m_board ? m_board->tileFor(sid) : QVariantMap{};
        return t.value(QStringLiteral("hasTask")).toBool() ? t : QVariantMap{};
    };
    QVariantMap out{{QStringLiteral("sid"), r.memberSid}};
    if (const QVariantMap t = taskOf(r.memberSid); !t.isEmpty()) out.insert(QStringLiteral("task"), t);
    // Über ALLE Panes: Was eine zweite Sitzung im Fenster erbittet, stünde sonst nirgends.
    const QList<int> panes = r.window->sessionIds();
    QVariantMap wait;
    QStringList lines;
    for (const Wait &w : waits()) {
        if (!panes.contains(w.sid)) continue;
        // Genannt wird zuerst, was die Sitzung der Kachel betrifft.
        if (lines.isEmpty() || (w.sid == r.memberSid && wait.value(QStringLiteral("sid")).toInt() != w.sid)) {
            wait.insert(QStringLiteral("sid"), w.sid);
            wait.insert(QStringLiteral("taskId"), w.taskId);
        }
        lines << QStringLiteral("#%1 ").arg(w.sid) + w.text;
    }
    if (!lines.isEmpty()) {
        wait.insert(QStringLiteral("count"), int(lines.size()));
        wait.insert(QStringLiteral("text"), lines.join(QLatin1Char('\n')));
        out.insert(QStringLiteral("wait"), wait);
    }
    const Hierarchy &h = st->hierarchy();
    QVariantList others;
    for (const int sid : r.window->sessionIds()) {
        const Session *s = sid == r.memberSid ? nullptr : m_sessions->sessionById(sid);
        if (!s) continue;
        QVariantMap m = membershipinfo::entry(h, s->uid());
        const bool project = m.value(QStringLiteral("nodeKind")).toString() == QLatin1String("project");
        const QString place = m.value(project ? QStringLiteral("projectName") : QStringLiteral("familyName")).toString();
        if (place.isEmpty()) m.clear();   // Knoten, den es nicht gibt
        const bool sameSeat = m.isEmpty()
                              || (m.value(QStringLiteral("nodeKind")).toString() == r.nodeKind
                                  && m.value(QStringLiteral("nodeId")).toString() == r.nodeId
                                  && m.value(QStringLiteral("role")).toString() == r.role);
        const QVariantMap t = taskOf(sid);
        if (sameSeat && t.isEmpty()) continue;
        QVariantMap o{{QStringLiteral("sid"), sid}, {QStringLiteral("title"), s->title()},
                      {QStringLiteral("role"), m.value(QStringLiteral("role"))},
                      {QStringLiteral("roleName"), m.value(QStringLiteral("roleName")).toString()},
                      {QStringLiteral("place"), place}};
        if (!t.isEmpty()) o.insert(QStringLiteral("task"), t);
        others << o;
    }
    out.insert(QStringLiteral("others"), others);
    return out;
}

QString SidebarModel::moveNote(QObject *window, int sid) const
{
    const auto *w = qobject_cast<Window *>(window);
    if (!w || !m_sessions) return {};
    auto name = [this](int id) {
        const Session *s = m_sessions->sessionById(id);
        return s ? tr("„%1“ (#%2)").arg(m_sessions->displayName(s), QString::number(id)) : QString();
    };
    QStringList stay;
    for (const int id : w->sessionIds())
        if (id != sid)
            if (const QString n = name(id); !n.isEmpty()) stay << n;
    const QString moved = name(sid);
    if (stay.isEmpty() || moved.isEmpty()) return {};
    // Mehrstufiges arg() setzte Platzhalter aus Titeln ein; alle Teile in einem Zug.
    return tr("Umgehängt wird nur %1. Unverändert bleiben im selben Fenster: %2.")
        .arg(moved, stay.join(QStringLiteral(", ")));
}

QVariantMap SidebarModel::header(const QString &section) const
{
    if (!section.startsWith(kSep)) return {{QStringLiteral("hierarchy"), false}};
    const QStringList parts = section.mid(1).split(kSep);
    const QString familyId = parts.value(0);
    // Erster Abschnitt der Familie?
    bool first = false;
    for (const Row &r : m_rows)
        if (r.inHierarchy && !familyId.isEmpty() && r.familyId == familyId) { first = r.section == section; break; }
    return nodeHead(familyId, parts.value(1), first);
}

QVariantList SidebarModel::heads(const QString &section) const { return m_heads.value(section); }

bool SidebarModel::refreshHeads()
{
    QHash<QString, QVariantList> heads;
    QVariantList pending;
    const HierarchyStore *st = store();
    const Hierarchy *h = st ? &st->hierarchy() : nullptr;
    if (h) {
        QSet<QString> filled;
        for (const Row &r : std::as_const(m_rows))
            if (r.inHierarchy) filled.insert(r.section);
        auto place = [&](const QString &familyId, const QString &projectId, bool first) {
            pending << nodeHead(familyId, projectId, first);
            const QString section = hierSection(familyId, projectId);
            if (filled.contains(section)) heads.insert(section, std::exchange(pending, {}));
        };
        QSet<QString> known;
        for (const hierarchy::Family &f : h->families()) {
            known.insert(f.id);
            place(f.id, {}, true);
            for (const hierarchy::Project &p : h->projects())
                if (p.familyId == f.id) place(f.id, p.id, false);
        }
        for (const hierarchy::Project &p : h->projects())
            if (p.familyId.isEmpty() || !known.contains(p.familyId)) place({}, p.id, false);
    }
    const bool nodes = h && (!h->families().isEmpty() || !h->projects().isEmpty());
    if (heads == m_heads && pending == m_trailingHeads && nodes == m_hasNodes) return false;
    m_heads = heads;
    m_trailingHeads = pending;
    m_hasNodes = nodes;
    return true;
}

QVariantList SidebarModel::stops() const
{
    QVariantList out;
    auto add = [&](const QVariantList &heads, int row) {
        for (const QVariant &v : heads) {
            const QVariantMap h = v.toMap();
            const bool familyClosed = h.value(QStringLiteral("familyCollapsed")).toBool();
            const QVariant family = h.value(QStringLiteral("familyId"));
            if (h.value(QStringLiteral("firstOfFamily")).toBool())
                out << QVariantMap{{"kind", "family"}, {"id", family}, {"row", row}, {"collapsed", familyClosed}, {"familyId", ""}};
            if (!familyClosed && !h.value(QStringLiteral("projectId")).toString().isEmpty())
                out << QVariantMap{{"kind", "project"}, {"id", h.value(QStringLiteral("projectId"))}, {"row", row},
                                   {"collapsed", h.value(QStringLiteral("projectCollapsed"))}, {"familyId", family}};
        }
    };
    QString last;
    for (int i = 0; i < m_rows.size(); ++i) {
        const Row &r = m_rows.at(i);
        if (r.section != last || i == 0) {
            if (r.inHierarchy) add(m_heads.value(r.section), i);
            else if (!r.group.isEmpty())
                out << QVariantMap{{"kind", "group"}, {"id", r.group}, {"row", i}, {"collapsed", false}, {"familyId", ""}};
        }
        last = r.section;
        if (!r.collapsed && r.window)
            out << QVariantMap{{"kind", "window"}, {"id", QString::number(r.window->id())}, {"row", i},
                               {"collapsed", false}, {"familyId", r.familyId}, {"group", r.group}};
    }
    add(m_trailingHeads, -1);
    return out;
}

QVariantMap SidebarModel::nodeHead(const QString &familyId, const QString &projectId, bool first) const
{
    QVariantMap out{{QStringLiteral("hierarchy"), true},
                    {QStringLiteral("familyId"), familyId},
                    {QStringLiteral("projectId"), projectId}};
    const HierarchyStore *st = store();
    const Hierarchy *h = st ? &st->hierarchy() : nullptr;
    int famCount = 0, projCount = 0;
    for (const Row &r : m_rows) {
        if (!r.inHierarchy) continue;
        if (!familyId.isEmpty() && r.familyId == familyId) ++famCount;
        if (!projectId.isEmpty() && r.projectId == projectId && r.nodeKind == QLatin1String("project"))
            ++projCount;
    }
    if (!familyId.isEmpty()) {
        const hierarchy::Family *f = h ? h->family(familyId) : nullptr;
        const QString name = f ? f->name : familyId;
        out.insert(QStringLiteral("familyName"), name);
        out.insert(QStringLiteral("familyShort"), shortOf(name));
        out.insert(QStringLiteral("familyCount"), famCount);
        out.insert(QStringLiteral("familyCollapsed"), isCollapsed(QStringLiteral("family"), familyId));
    }
    out.insert(QStringLiteral("firstOfFamily"), !familyId.isEmpty() && first);
    if (!projectId.isEmpty()) {
        const hierarchy::Project *p = h ? h->project(projectId) : nullptr;
        const QString name = p ? p->name : projectId;
        out.insert(QStringLiteral("projectName"), name);
        out.insert(QStringLiteral("projectShort"),
                   p && !p->shortName.trimmed().isEmpty() ? p->shortName.trimmed() : shortOf(name));
        out.insert(QStringLiteral("projectCount"), projCount);
        out.insert(QStringLiteral("projectCollapsed"), isCollapsed(QStringLiteral("project"), projectId));
    }
    return out;
}

QString SidebarModel::projectDir(const QString &projectId) const
{
    const HierarchyStore *st = store();
    const hierarchy::Project *p = st ? st->hierarchy().project(projectId) : nullptr;
    return p && !p->dirs.isEmpty() ? p->dirs.first().path : QString();
}

int SidebarModel::groupSize(const QString &name) const
{
    int n = 0;
    for (const Row &r : m_rows)
        if (!r.inHierarchy && r.group == name) ++n;
    return n;
}

const QList<SidebarModel::Wait> &SidebarModel::waits() const
{
    if (!m_board || m_waitsRevision == m_board->revision()) return m_waits;
    m_waitsRevision = m_board->revision();
    m_waits.clear();
    const HierarchyStore *st = store();
    for (const QVariant &v : m_board->waitingAll()) {
        const QVariantMap e = v.toMap();
        const QString kind = e.value(QStringLiteral("kind")).toString();
        Wait w;
        w.sid = e.value(QStringLiteral("sid"), -1).toInt();
        w.node = e.value(QStringLiteral("node")).toString();
        if (w.node.isEmpty()) continue;   // das Buch selbst: steht nur im Seitenfeld
        if (w.node.startsWith(QLatin1String("family:"))) w.familyId = w.node.mid(7);
        else if (const hierarchy::Project *p = st ? st->hierarchy().project(w.node.mid(8)) : nullptr)
            w.familyId = p->familyId;
        w.taskId = e.value(QStringLiteral("taskId")).toString();
        // Alle Teile in einem Zug: Ein Platzhalter in einem Profilnamen bleibt Text.
        if (kind == QLatin1String("exception"))
            w.text = tr("%1: Ausnahme vom Prüfschritt „%2“").arg(w.taskId, e.value(QStringLiteral("gateName")).toString());
        else if (kind == QLatin1String("release"))
            w.text = tr("%1: Auslieferung freigeben").arg(w.taskId);
        else
            w.text = e.value(QStringLiteral("role")).toString() == QLatin1String("meta-coordinator")
                         ? tr("Meta-Coordinator fehlt") : tr("Coordinator fehlt");
        m_waits << w;
    }
    return m_waits;
}

int SidebarModel::rowOfSession(int sid) const
{
    if (sid < 0) return -1;
    for (int i = 0; i < m_rows.size(); ++i)
        if (m_rows.at(i).inHierarchy && m_rows.at(i).window && m_rows.at(i).window->sessionIds().contains(sid))
            return i;
    return -1;
}

QVariantMap SidebarModel::waiting(const QString &kind, const QString &id) const
{
    const bool family = kind == QLatin1String("family");
    auto under = [&](const Row &r) {
        return family ? r.familyId == id : r.nodeKind == kind && r.nodeId == id;
    };
    int count = 0, loose = 0, attention = 0;
    QStringList lines;
    if (m_hasNodes && !id.isEmpty()) {
        const QString node = kind + QLatin1Char(':') + id;
        for (const Wait &w : waits()) {
            const int row = rowOfSession(w.sid);
            // Jeder Eintrag hat genau einen Ort: die Kachel, die seine Sitzung zeigt, auch wenn deren
            // Fenster in einem anderen Projekt steht; ohne Kachel den Kopf seines Knotens.
            if (row >= 0 ? !under(m_rows.at(row)) : !(w.node == node || (family && w.familyId == id))) continue;
            ++count;
            if (row < 0 && w.node == node) ++loose;
            lines << (row >= 0 ? QStringLiteral("#%1 ").arg(w.sid) + w.text : w.text);
        }
        for (const Row &r : m_rows) {
            if (!r.inHierarchy || !under(r) || !m_sessions) continue;
            for (const int sid : r.window->sessionIds())
                if (const Session *s = m_sessions->sessionById(sid); s && s->needsAttention()) ++attention;
        }
    }
    return {{QStringLiteral("count"), count}, {QStringLiteral("loose"), loose},
            {QStringLiteral("attention"), attention}, {QStringLiteral("text"), lines.join(QLatin1Char('\n'))}};
}

QString SidebarModel::nodeKey(const QString &kind, const QString &id)
{
    return (kind == QLatin1String("family") ? QStringLiteral("f:") : QStringLiteral("p:")) + id;
}

bool SidebarModel::isCollapsed(const QString &kind, const QString &id) const
{
    return !id.isEmpty() && m_collapsed.contains(nodeKey(kind, id));
}

void SidebarModel::setCollapsed(const QString &kind, const QString &id, bool collapsed)
{
    if (id.isEmpty() || isCollapsed(kind, id) == collapsed) return;
    if (collapsed) m_collapsed.insert(nodeKey(kind, id));
    else m_collapsed.remove(nodeKey(kind, id));
    saveCollapsed();
    sync();
    bump();   // Köpfe binden an `revision`, auch wenn keine Kachel betroffen ist
}

void SidebarModel::toggleCollapsed(const QString &kind, const QString &id)
{
    setCollapsed(kind, id, !isCollapsed(kind, id));
}

bool SidebarModel::reveal(int sourceRow)
{
    const int p = rowForSource(sourceRow);
    if (p < 0) return false;
    const Row r = m_rows.at(p);
    if (!r.collapsed) return false;
    if (r.nodeKind == QLatin1String("project")) setCollapsed(QStringLiteral("project"), r.projectId, false);
    if (!r.familyId.isEmpty()) setCollapsed(QStringLiteral("family"), r.familyId, false);
    return true;
}

void SidebarModel::loadCollapsed()
{
    if (!m_persist) return;
    QSettings s;
    const QStringList l = s.value(QLatin1String(kCollapsedKey)).toStringList();
    m_collapsed = QSet<QString>(l.begin(), l.end());
    const QVariantMap order = s.value(QLatin1String(kNodeOrderKey)).toMap();
    for (auto it = order.cbegin(); it != order.cend(); ++it) {
        QList<int> ids;
        for (const QVariant &v : it.value().toList()) ids << v.toInt();
        m_nodeOrder.insert(it.key(), ids);
    }
}

void SidebarModel::saveNodeOrder() const
{
    if (!m_persist) return;
    QVariantMap order;
    for (auto it = m_nodeOrder.cbegin(); it != m_nodeOrder.cend(); ++it) {
        QVariantList ids;
        for (const int id : it.value()) ids << id;
        order.insert(it.key(), ids);
    }
    QSettings s;
    s.setValue(QLatin1String(kNodeOrderKey), order);
}

void SidebarModel::orderSection(QList<Row> &rows, const QString &section) const
{
    // Schlüssel der Ablage: ohne Steuerzeichen (die Einstellungsdatei soll lesbar bleiben).
    const QList<int> remembered = m_nodeOrder.value(QString(section).replace(kSep, QLatin1Char('/')));
    auto rank = [&](const Row &r) {
        const int id = r.window ? r.window->id() : -1;
        const int k = int(remembered.indexOf(id));
        return k < 0 ? int(remembered.size()) : k;   // nicht gemerkt: dahinter, Quellreihenfolge
    };
    std::stable_sort(rows.begin(), rows.end(), [&](const Row &a, const Row &b) {
        if (a.top != b.top) return a.top;
        return rank(a) < rank(b);
    });
}

bool SidebarModel::moveInNode(int from, int to)
{
    if (from < 0 || to < 0 || from >= m_rows.size() || to >= m_rows.size() || from == to) return false;
    const Row &a = m_rows.at(from);
    const Row &b = m_rows.at(to);
    if (!a.inHierarchy || a.section != b.section) return false;
    QList<int> ids;
    int fi = -1, ti = -1;
    for (int i = 0; i < m_rows.size(); ++i) {
        if (m_rows.at(i).section != a.section) continue;
        if (i == from) fi = int(ids.size());
        if (i == to) ti = int(ids.size());
        ids << (m_rows.at(i).window ? m_rows.at(i).window->id() : -1);
    }
    ids.move(fi, ti);
    m_nodeOrder.insert(QString(a.section).replace(kSep, QLatin1Char('/')), ids);
    saveNodeOrder();
    sync();
    return true;
}

void SidebarModel::saveCollapsed() const
{
    if (!m_persist) return;
    QStringList l(m_collapsed.begin(), m_collapsed.end());
    l.sort();
    QSettings s;
    s.setValue(QLatin1String(kCollapsedKey), l);
}

} // namespace qtmux
