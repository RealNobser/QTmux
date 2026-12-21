#include "TaskBoard.h"

#include "HierarchyStore.h"
#include "Session.h"
#include "TaskBookStore.h"

namespace qtmux {

using hierarchy::NodeKind;
using hierarchy::Role;
using taskbook::Exception;
using taskbook::State;
using taskbook::Task;

namespace {

QString exceptionKey(const Task &t, const QString &gate)
{
    return QStringLiteral("exception|%1|%2|%3").arg(taskbook::nodeKey(t.ref.node)).arg(t.ref.number).arg(gate);
}
// 🔑 Mit Commit: Der Mensch gibt frei, was er gesehen hat. Reicht der Empfänger dazwischen einen
// neuen Commit ein, ist der alte Schlüssel ungültig, und ein „Später“ für den alten Stand blendet
// den neuen nicht aus.
QString releaseKey(const Task &t)
{
    return QStringLiteral("release|%1|%2|%3").arg(taskbook::nodeKey(t.ref.node)).arg(t.ref.number).arg(t.commit);
}

}  // namespace

TaskBoard::TaskBoard(QObject *parent) : QObject(parent) { watch(); }

void TaskBoard::setSessions(SessionModel *m)
{
    if (m_sessions == m) return;
    m_sessions = m;
    watch();
    emit sessionsChanged();
    emit waitingChanged();
    emit tilesChanged();
}

void TaskBoard::setStoresForTest(HierarchyStore *h, TaskBookStore *t)
{
    m_hForTest = h;
    m_tForTest = t;
    watch();
}

HierarchyStore *TaskBoard::hierarchy() const { return m_hForTest ? m_hForTest : HierarchyStore::instance(); }
TaskBookStore *TaskBoard::book() const { return m_tForTest ? m_tForTest : TaskBookStore::instance(); }

void TaskBoard::watch()
{
    if (HierarchyStore *h = hierarchy(); h && h != m_watchedH) {
        if (m_watchedH) disconnect(m_watchedH, nullptr, this, nullptr);
        m_watchedH = h;
        connect(h, &HierarchyStore::changed, this, [this] { emit waitingChanged(); emit tilesChanged(); });
    }
    if (TaskBookStore *t = book(); t && t != m_watchedT) {
        if (m_watchedT) disconnect(m_watchedT, nullptr, this, nullptr);
        m_watchedT = t;
        connect(t, &TaskBookStore::changed, this, [this] { emit waitingChanged(); emit tilesChanged(); });
    }
}

QVariantList TaskBoard::waitingItems(bool withLater) const
{
    auto hidden = [&](const QString &key) { return !withLater && m_later.contains(key); };
    QVariantList out;
    const HierarchyStore *hs = hierarchy();
    const TaskBookStore *ts = book();
    if (!hs) return out;
    const hierarchy::Hierarchy &h = hs->hierarchy();
    auto sessionOf = [this](const QString &uid) -> const Session * {
        if (!m_sessions || uid.isEmpty()) return nullptr;
        for (Session *s : m_sessions->sessions())
            if (s->uid() == uid) return s;
        return nullptr;
    };
    auto projectName = [&h](const QString &id) {
        const hierarchy::Project *p = h.project(id);
        return p ? p->name : QString();
    };
    auto base = [&](const Task &t, const QString &kind, const QString &key) {
        QVariantMap m{{"key", key}, {"kind", kind}, {"taskId", t.label()},
                      {"node", taskbook::nodeKey(t.ref.node)}, {"projectId", t.projectId},
                      {"projectName", projectName(t.projectId)}, {"title", t.title},
                      {"commit", t.commit}};
        return m;
    };
    if (ts) {
        for (const Task &t : ts->book().tasks()) {
            if (taskbook::isClosed(t.state)) continue;
            for (const Exception &e : t.exceptions) {
                if (e.status != Exception::Status::Pending) continue;
                const QString key = exceptionKey(t, e.gate);
                if (hidden(key)) continue;
                QVariantMap m = base(t, QStringLiteral("exception"), key);
                m.insert("gate", e.gate);
                m.insert("reason", e.reason);
                const Session *by = sessionOf(e.requestedBy);
                m.insert("bySession", by ? by->id() : -1);
                m.insert("byTitle", by ? by->title() : QString());
                out << m;
            }
            if (t.state == State::Approved && taskbook::releaseApprovers(h, t).sessions.isEmpty()) {
                const QString key = releaseKey(t);
                if (hidden(key)) continue;
                out << base(t, QStringLiteral("release"), key);
            }
        }
    }
    // Unbesetzte Stelle: Projekt mit Beteiligten, aber ohne Coordinator.
    for (const hierarchy::Project &p : h.projects()) {
        bool members = false, coordinator = false;
        for (const hierarchy::Membership &m : h.memberships()) {
            if (m.node != hierarchy::NodeRef{NodeKind::Project, p.id} || m.role == Role::None) continue;
            members = true;
            coordinator |= m.role == Role::Coordinator;
        }
        if (!members || coordinator) continue;
        const QString key = QStringLiteral("vacancy|project:%1|coordinator").arg(p.id);
        if (hidden(key)) continue;
        out << QVariantMap{{"key", key}, {"kind", "vacancy"}, {"node", QStringLiteral("project:") + p.id},
                           {"projectId", p.id}, {"projectName", p.name},
                           {"role", hierarchy::roleKey(Role::Coordinator)}};
    }
    return out;
}

QVariantList TaskBoard::waiting() const { return waitingItems(); }

QString TaskBoard::act(const QString &key, bool grantIt, const QString &note)
{
    const QStringList parts = key.split(QLatin1Char('|'));
    HierarchyStore *hs = hierarchy();
    TaskBookStore *ts = book();
    if (parts.size() < 3 || !hs || !ts) return taskbook::reasonText(taskbook::Reason::UnknownTask);
    if (parts.first() == QLatin1String("vacancy"))
        return tr("Eine unbesetzte Stelle besetzen Sie über die Rollen, nicht hier.");
    // Nur, was gerade wartet (auch wenn „Später“ es ausblendet): Ein veralteter Schlüssel, etwa
    // aus einer schon erledigten Bitte, handelt nicht noch einmal.
    bool waitingNow = false;
    for (const QVariant &v : waitingItems(true)) waitingNow |= v.toMap().value("key").toString() == key;
    if (!waitingNow) return tr("Dieser Eintrag wartet nicht mehr auf Sie.");
    const QString node = parts.at(1);
    const int number = parts.at(2).toInt();
    std::optional<taskbook::TaskRef> ref;
    for (const Task &t : ts->book().tasks())
        if (taskbook::nodeKey(t.ref.node) == node && t.ref.number == number) ref = t.ref;
    if (!ref) return taskbook::reasonText(taskbook::Reason::UnknownTask);
    taskbook::OpArgs a;
    a.text = note;
    taskbook::Op op;
    if (parts.first() == QLatin1String("exception") && parts.size() == 4) {
        a.gate = parts.at(3);
        op = grantIt ? taskbook::Op::GrantException : taskbook::Op::DeclineException;
    } else if (parts.first() == QLatin1String("release") && parts.size() == 4) {
        a.commit = parts.at(3);   // das Buch prüft ihn noch einmal (CommitMismatch)
        op = grantIt ? taskbook::Op::ApproveRelease : taskbook::Op::SendBack;
    } else {
        return taskbook::reasonText(taskbook::Reason::UnknownTask);
    }
    const taskbook::Result r = ts->apply(hs->hierarchy(), roleaccess::Caller::human(), *ref, op, a);
    return r.ok ? QString() : taskbook::reasonText(r.reason);
}

QString TaskBoard::grant(const QString &key, const QString &note) { return act(key, true, note); }
QString TaskBoard::decline(const QString &key, const QString &note) { return act(key, false, note); }

void TaskBoard::later(const QString &key)
{
    if (key.isEmpty() || m_later.contains(key)) return;
    m_later.insert(key);
    emit waitingChanged();
}

QVariantMap TaskBoard::tileFor(int sessionId) const
{
    QVariantMap out{{"hasTask", false}};
    const TaskBookStore *ts = book();
    const HierarchyStore *hs = hierarchy();
    const Session *s = m_sessions ? m_sessions->sessionById(sessionId) : nullptr;
    if (!ts || !hs || !s || s->uid().isEmpty()) return out;
    QList<Task> open = ts->book().openFor(s->uid());
    if (open.isEmpty()) return out;
    std::sort(open.begin(), open.end(), [](const Task &a, const Task &b) { return a.updatedMs > b.updatedMs; });
    const Task &t = open.first();
    QVariantList gates;
    int passed = 0, flagged = 0, waived = 0, openGates = 0;
    for (const hierarchy::Gate &g : taskbook::gatesOf(hs->hierarchy(), t)) {
        const QString key = hierarchy::gateKey(g);
        const taskbook::GateState st = taskbook::gateState(t, key);
        switch (st) {
        case taskbook::GateState::Passed: ++passed; break;
        case taskbook::GateState::Flagged: ++flagged; break;
        case taskbook::GateState::Waived: ++waived; break;
        case taskbook::GateState::Open: ++openGates; break;
        }
        gates << QVariantMap{{"gate", key}, {"state", taskbook::gateStateKey(st)}};
    }
    out.insert("hasTask", true);
    out.insert("taskId", t.label());
    out.insert("title", t.title);
    out.insert("state", taskbook::stateKey(t.state));
    out.insert("gates", gates);
    out.insert("gateCount", int(gates.size()));
    out.insert("passed", passed);
    out.insert("flagged", flagged);
    out.insert("waived", waived);
    out.insert("open", openGates);
    out.insert("showCount", gates.size() >= 5);
    out.insert("more", int(open.size()) - 1);
    return out;
}

}  // namespace qtmux
