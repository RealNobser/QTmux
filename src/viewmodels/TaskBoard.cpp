#include "TaskBoard.h"
#include "Revision.h"

#include "HierarchyStore.h"
#include "RoleBrief.h"
#include "Session.h"
#include "TaskBookStore.h"

#include <QDir>
#include <QUrl>

#include <algorithm>

namespace qtmux {

using hierarchy::NodeKind;
using hierarchy::Role;
using taskbook::Exception;
using taskbook::State;
using taskbook::Task;

namespace {

// D6: Teile eines Schlüssels werden maskiert, damit ein `|` in einer Kennung, einem Tor oder
// einem Profil keinen Eintrag zerlegt (und `act` keinen fremden trifft).
QString part(const QString &s) { return QString::fromLatin1(QUrl::toPercentEncoding(s, ":")); }
QString unpart(const QString &s) { return QUrl::fromPercentEncoding(s.toLatin1()); }

// Mit Zeitpunkt der Bitte (R8): Lehnt der Mensch ab und die Sitzung bittet am selben Tor noch
// einmal, ist das ein neuer Eintrag. Eine offene Rückfrage oder ein „Später“ gilt nicht für ihn.
// Mit Commit und Vorlage: Die Bitte überlebt eine neue Vorlage, die Entscheidung nicht. Erteilt wird die
// Ausnahme für den gezeigten Stand.
QString exceptionKey(const Task &t, const Exception &e)
{
    return QStringLiteral("exception|%1|%2|%3|%4|%5|%6").arg(part(taskbook::nodeKey(t.ref.node))).arg(t.ref.number)
        .arg(part(e.gate)).arg(e.requestedMs).arg(part(t.commit)).arg(t.submission);
}
// 🔑 Mit Commit: Der Mensch gibt frei, was er gesehen hat. Reicht der Empfänger dazwischen einen
// neuen Commit ein, ist der alte Schlüssel ungültig, und ein „Später“ für den alten Stand blendet
// den neuen nicht aus. Die Nummer der Meldung gehört dazu: Ein zurückgeholter Commit
// (A, dann B, dann wieder A) ist eine neue Entscheidung. Ebenso, was ausgeliefert wird (R3-8).
// Verkettet statt `.arg()`: Das Ziel ist Text eines Agenten.
QString shipmentPart(const Task &t)
{
    return t.shipment ? part(taskbook::shipmentKey(t.shipment->kind) + QLatin1Char(':') + t.shipment->target) : QString();
}
QString releaseKey(const Task &t)
{
    return QStringLiteral("release|%1|%2|%3|%4|").arg(part(taskbook::nodeKey(t.ref.node))).arg(t.ref.number)
        .arg(part(t.commit)).arg(t.submission) + shipmentPart(t);
}
// Die Angabe aus einem Schlüssel zurück; leer = nicht angegeben.
std::optional<taskbook::Shipment> shipmentOf(const QString &keyPart)
{
    const QString s = unpart(keyPart);
    const qsizetype at = s.indexOf(QLatin1Char(':'));
    const auto kind = at < 0 ? std::nullopt : taskbook::shipmentFromKey(s.left(at));
    if (!kind) return std::nullopt;
    return taskbook::Shipment{*kind, s.mid(at + 1)};
}

// Der Stand, an dem der Mensch einen Auftrag beendet. Knoten und Nummer an derselben Stelle wie bei
// den anderen Schlüsseln (`taskOf`).
QString finishKey(const Task &t)
{
    return QStringLiteral("finish|%1|%2|%3|%4|%5|").arg(part(taskbook::nodeKey(t.ref.node))).arg(t.ref.number)
        .arg(taskbook::stateKey(t.state)).arg(part(t.commit)).arg(t.submission) + shipmentPart(t);
}

// Ablehnung des Buchs in Worten; leer = gelungen. EINE Stelle für alle Handgriffe.
QString said(const taskbook::Result &r) { return r.ok ? QString() : r.message(); }

// Nummer des Schritts, auf den dieser wartet; 0 = keiner. Der Stand bleibt „offen“: Wer das Feld nicht
// kennt, zeigt nichts Falsches.
int waitNumber(const hierarchy::Hierarchy &h, const Task &t, const QString &key, taskbook::GateState st)
{
    const std::optional<taskbook::GateAt> at =
        st == taskbook::GateState::Open ? taskbook::waitsFor(h, t, key) : std::nullopt;
    return at ? at->number : 0;
}

// Das Urteil, aus dem `gateState` den Stand nimmt: das letzte über diese Vorlage.
const taskbook::Judgement *currentVerdict(const Task &t, const QString &key)
{
    for (auto j = t.judgements.crbegin(); j != t.judgements.crend(); ++j)
        if (j->gate == key && j->submission == t.submission && j->commit == t.commit) return &*j;
    return nullptr;
}

// Führt der Empfänger den Auftrag heute noch? Nach Umhängen, Rollenwechsel oder Löschen des
// Projekts bleibt der Auftrag im Buch (gekennzeichnet, nie gelöscht), gehört aber nicht mehr zu ihm.
// Ob der Auftraggeber noch da ist, spielt dafür keine Rolle.
bool ledByRecipient(const hierarchy::Hierarchy &h, const Task &t)
{
    const taskbook::Orphans o = taskbook::orphansOf(h, t);
    return !o.recipient && !o.node && !o.project && !o.family;
}

// Kann der Mensch diese Bitte jetzt erteilen? Nicht, wenn ihr Tor nicht (mehr) in der Prüfkette steht,
// schon bestanden ist oder der Auftrag gerade keine Ausnahme zulässt: Das Buch lehnte es ab, und der
// Eintrag stünde da, ohne dass etwas zu entscheiden wäre. Die Bitte bleibt im Buch.
bool answerable(const hierarchy::Hierarchy &h, const Task &t, const QString &gate)
{
    if (!taskbook::stateAllows(taskbook::Op::GrantException, t.state)) return false;
    if (taskbook::gateState(t, gate) == taskbook::GateState::Passed) return false;
    const QList<hierarchy::Gate> chain = taskbook::gatesOf(h, t);
    return std::any_of(chain.cbegin(), chain.cend(),
                       [&](const hierarchy::Gate &g) { return hierarchy::gateKey(g) == gate; });
}

// Auf wen wartet die Auslieferung? EINE Regel für den Eintrag „Auslieferung freigeben“ und für
// die Kachel. `approvers` = freigebende Stelle aus dem Kern (`taskbook::releaseApprovers`).
enum class ReleaseWait { None, You, Others };
template <typename Running>
ReleaseWait releaseWait(const Task &t, const QStringList &approvers, Running running)
{
    if (t.state != State::Approved) return ReleaseWait::None;
    return std::any_of(approvers.cbegin(), approvers.cend(), running) ? ReleaseWait::Others : ReleaseWait::You;
}

}  // namespace

TaskBoard::TaskBoard(QObject *parent) : QObject(parent) { watch(); }

void TaskBoard::setSessions(SessionModel *m)
{
    if (m_sessions == m) return;
    if (m_sessions) disconnect(m_sessions, nullptr, this, nullptr);
    m_sessions = m;
    // Öffnet oder schließt sich eine Sitzung, kann eine Freigabe auf den Menschen übergehen
    // (freigebende Stelle läuft nicht, Stufe 5).
    if (m_sessions) {
        auto again = [this] { announce(); };
        connect(m_sessions, &QAbstractItemModel::rowsInserted, this, again);
        connect(m_sessions, &QAbstractItemModel::rowsRemoved, this, again);
        connect(m_sessions, &QAbstractItemModel::modelReset, this, again);
    }
    watch();
    emit sessionsChanged();
    announce();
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

void TaskBoard::announce()
{
    m_revision = nextRevision(m_revision);   // vor dem Signal: Wer zuerst hört, liest schon den neuen Stand
    emit waitingChanged();
}

void TaskBoard::watch()
{
    if (HierarchyStore *h = hierarchy(); h && h != m_watchedH) {
        if (m_watchedH) disconnect(m_watchedH, nullptr, this, nullptr);
        m_watchedH = h;
        connect(h, &HierarchyStore::changed, this, [this] { announce(); emit tilesChanged(); });
        connect(h, &HierarchyStore::rightsChanged, this, &TaskBoard::announce);   // `notLoaded.readOnly`
    }
    if (TaskBookStore *t = book(); t && t != m_watchedT) {
        if (m_watchedT) disconnect(m_watchedT, nullptr, this, nullptr);
        m_watchedT = t;
        connect(t, &TaskBookStore::changed, this, [this] { announce(); emit tilesChanged(); });
    }
}

const Session *TaskBoard::sessionOf(const QString &uid) const
{
    if (!m_sessions || uid.isEmpty()) return nullptr;
    for (Session *s : m_sessions->sessions())
        if (s->uid() == uid) return s;
    return nullptr;
}

QVariantList TaskBoard::waitingItems(bool withLater) const
{
    ++m_queries;
    auto hidden = [&](const QString &key) { return !withLater && m_later.contains(key); };
    QVariantList out;
    const HierarchyStore *hs = hierarchy();
    const TaskBookStore *ts = book();
    if (!hs) return out;
    const hierarchy::Hierarchy &h = hs->hierarchy();
    auto running = [this](const QString &u) { return sessionOf(u) != nullptr; };
    auto projectName = [&h](const QString &id) {
        const hierarchy::Project *p = h.project(id);
        return p ? p->name : QString();
    };
    // Der Auftrag eines Projekts nennt das Projekt und dessen Familie, der einer Familie nur sie.
    auto familyName = [&h](const Task &t) {
        const hierarchy::Project *p = h.project(t.projectId);
        const hierarchy::Family *f = h.family(taskbook::isFamilyTask(t) ? t.ref.node.id : p ? p->familyId : QString());
        return f ? f->name : QString();
    };
    auto base = [&](const Task &t, const QString &kind, const QString &key) {
        QVariantMap m{{"key", key}, {"kind", kind}, {"taskId", t.label()},
                      {"node", taskbook::nodeKey(t.ref.node)}, {"projectId", t.projectId},
                      {"projectName", projectName(t.projectId)}, {"familyName", familyName(t)},
                      {"title", t.title},
                      {"commit", t.commit}};
        return m;
    };
    // An wessen Kachel der Eintrag steht: bei der Sitzung, die bittet, sonst beim Empfänger; -1,
    // wenn keine davon läuft oder der Auftrag verwaist ist (dann steht er am Kopf des Knotens).
    auto ownerSid = [this, &h](const Task &t, const Session *by) {
        if (!ledByRecipient(h, t)) return -1;
        const Session *s = by ? by : sessionOf(t.recipientUid);
        return s ? s->id() : -1;
    };
    if (ts && !ts->acceptsChanges() && !hidden(QStringLiteral("book"))) {
        // D5: Der Mensch sieht, dass das Buch nichts annimmt, und warum.
        out << QVariantMap{{"key", QStringLiteral("book")}, {"kind", QStringLiteral("book")},
                           {"reason", ts->problem()},
                           {"retry", ts->writable() && !ts->lastWriteError().isEmpty()}};
    }
    if (ts && !ts->deliveryProblem().isEmpty() && !hidden(QStringLiteral("delivery")))   // M4: zur Kenntnis
        out << QVariantMap{{"key", QStringLiteral("delivery")}, {"kind", QStringLiteral("book")},
                           {"reason", ts->deliveryProblem()}, {"retry", false}};
    if (ts) {
        const QList<taskbook::TaskRef> orphans = ts->tasksWithoutProject();
        for (const Task &t : ts->book().tasks()) {
            if (taskbook::isClosed(t.state)) continue;
            if (orphans.contains(t.ref)) {   // ohne Projekt gibt es nichts zu prüfen oder freizugeben
                const QString key = QStringLiteral("orphan|%1|%2").arg(part(taskbook::nodeKey(t.ref.node))).arg(t.ref.number);
                if (hidden(key)) continue;
                QVariantMap m = base(t, QStringLiteral("orphan"), key);
                m.insert("number", t.ref.number);
                m.insert("sid", -1);
                out << m;
                continue;
            }
            for (const Exception &e : t.exceptions) {
                if (e.status != Exception::Status::Pending || !answerable(h, t, e.gate)) continue;
                const QString key = exceptionKey(t, e);
                if (hidden(key)) continue;
                QVariantMap m = base(t, QStringLiteral("exception"), key);
                m.insert("gate", e.gate);
                m.insert("gateName", taskbook::gateName(h, t, e.gate, e.gateName));
                m.insert("reason", e.reason);
                const Session *by = sessionOf(e.requestedBy);
                m.insert("bySession", by ? by->id() : -1);
                m.insert("byTitle", by ? m_sessions->displayName(by) : QString());
                m.insert("sid", ownerSid(t, by));
                out << m;
            }
            if (t.state == State::Approved) {
                // Auf den Menschen wartet die Freigabe, wenn nur er freigibt, die Stelle unbesetzt
                // ist oder keine freigebende Sitzung läuft (Stufe 5: Meta-Coordinator läuft nicht).
                const QStringList approvers = taskbook::releaseApprovers(h, t).sessions;
                if (releaseWait(t, approvers, running) != ReleaseWait::You) continue;
                const QString key = releaseKey(t);
                if (hidden(key)) continue;
                QVariantMap m = base(t, QStringLiteral("release"), key);
                const hierarchy::Project *p = h.project(t.projectId);
                // why: not-running (eingetragen, läuft nicht), vacant (Projekt in einer Familie,
                // ein Coordinator hat vergeben, aber die Familie hat keinen Meta-Coordinator),
                // sonst human-only (Regel des Projekts, oder es gibt keine Stelle darüber).
                const bool vacant = p && p->release == hierarchy::ReleaseRule::NextHigher
                                    && !p->familyId.isEmpty() && !t.assignerUid.isEmpty()
                                    && !taskbook::isFamilyTask(t);
                m.insert("why", !approvers.isEmpty() ? QStringLiteral("not-running")
                                : vacant             ? QStringLiteral("vacant")
                                                     : QStringLiteral("human-only"));
                m.insert("sid", ownerSid(t, nullptr));
                out << m;
            }
        }
    }
    // Unbesetzte Stelle an der Familie: Sitzungen mit Rolle an der Familie, aber kein
    // Meta-Coordinator (an ihn melden sie, Stufe 5).
    for (const hierarchy::Family &f : h.families()) {
        bool members = false, meta = false;
        for (const hierarchy::Membership &m : h.memberships()) {
            if (m.node != hierarchy::NodeRef{NodeKind::Family, f.id} || m.role == Role::None) continue;
            members = true;
            meta |= m.role == Role::MetaCoordinator;
        }
        if (!members || meta) continue;
        const QString key = QStringLiteral("vacancy|%1|meta-coordinator").arg(part(QStringLiteral("family:") + f.id));
        if (hidden(key)) continue;
        out << QVariantMap{{"key", key}, {"kind", "vacancy"}, {"node", QStringLiteral("family:") + f.id},
                           {"familyId", f.id}, {"familyName", f.name},
                           {"role", hierarchy::roleKey(Role::MetaCoordinator)}};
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
        const QString key = QStringLiteral("vacancy|%1|coordinator").arg(part(QStringLiteral("project:") + p.id));
        if (hidden(key)) continue;
        out << QVariantMap{{"key", key}, {"kind", "vacancy"}, {"node", QStringLiteral("project:") + p.id},
                           {"projectId", p.id}, {"projectName", p.name},
                           {"role", hierarchy::roleKey(Role::Coordinator)}};
    }
    return out;
}

QVariantList TaskBoard::waiting() const { return waitingItems(); }
QVariantList TaskBoard::waitingAll() const { return waitingItems(true); }

const Task *TaskBoard::taskOf(const QString &key) const
{
    const QStringList parts = key.split(QLatin1Char('|'));
    const TaskBookStore *ts = book();
    if (!ts || parts.size() < 3) return nullptr;
    const QString node = unpart(parts.at(1));
    bool ok = false;
    const int number = parts.at(2).toInt(&ok);
    if (!ok) return nullptr;
    for (const Task &t : ts->book().tasks())
        if (t.ref.number == number && taskbook::nodeKey(t.ref.node) == node) return &t;
    return nullptr;
}

QVariantMap TaskBoard::details(const QString &key) const
{
    QVariantMap out;
    for (const QVariant &v : waitingItems(true))
        if (const QVariantMap m = v.toMap(); m.value("key").toString() == key) out = m;
    const QString kind = out.value("kind").toString();
    const HierarchyStore *hs = hierarchy();
    const Task *t = kind == QLatin1String("exception") || kind == QLatin1String("release") ? taskOf(key) : nullptr;
    if (!t || !hs) return {{"ok", false}};
    auto person = [this](const QString &uid) {
        const Session *s = sessionOf(uid);
        return QVariantMap{{"title", s ? m_sessions->displayName(s) : QString()}, {"id", s ? s->id() : -1}};
    };
    const QVariantMap recipient = person(t->recipientUid);
    out.insert("ok", true);
    out.insert("number", t->ref.number);
    out.insert("recipient", recipient.value("title"));
    out.insert("recipientId", recipient.value("id"));
    out.insert("branch", t->branch);
    out.insert("shipment", taskbook::shipmentText(t->shipment));
    // Zeiten als double: `new Date()` in QML nimmt nur eine Zahl.
    out.insert("submittedMs", double(t->submittedMs));
    const QStringList parts = key.split(QLatin1Char('|'));
    if (kind == QLatin1String("exception")) out.insert("requestedMs", parts.value(4).toDouble());
    const hierarchy::Project *p = hs->hierarchy().project(t->projectId);
    out.insert("humanRule", p && p->release == hierarchy::ReleaseRule::HumanOnly);
    qint64 judged = 0;
    int number = 0;
    QVariantList gates;
    for (const hierarchy::Gate &g : taskbook::gatesOf(hs->hierarchy(), *t)) {
        const QString gate = hierarchy::gateKey(g);
        const taskbook::GateState st = taskbook::gateState(*t, gate);
        QVariantList by;
        QString finding;
        if (st == taskbook::GateState::Open) {
            for (const QString &u : taskbook::gateJudges(hs->hierarchy(), *t, gate)) by << person(u);
        } else if (st != taskbook::GateState::Waived) {
            if (const taskbook::Judgement *j = currentVerdict(*t, gate)) {
                by << person(j->byUid);
                finding = j->finding;
                judged = std::max(judged, j->atMs);
            }
        }
        gates << QVariantMap{{"gate", gate}, {"number", ++number}, {"name", g.name},
                             {"state", taskbook::gateStateKey(st)},
                             {"waitsFor", waitNumber(hs->hierarchy(), *t, gate, st)}, {"by", by}, {"finding", finding}};
    }
    out.insert("gates", gates);
    out.insert("judgedMs", double(judged));
    return out;
}

QString TaskBoard::act(const QString &key, bool grantIt, const QString &note)
{
    const QStringList parts = key.split(QLatin1Char('|'));
    HierarchyStore *hs = hierarchy();
    TaskBookStore *ts = book();
    if (key == QLatin1String("book") && ts) {
        if (ts->acceptsChanges()) return tr("Dieser Eintrag wartet nicht mehr auf Sie.");
        if (!grantIt || !ts->writable()) return ts->problem();
        return ts->saveNow() ? QString() : ts->problem();   // erneut speichern
    }
    if (key == QLatin1String("delivery") && ts) {
        ts->dismissDeliveryProblem();
        return {};
    }
    if (parts.size() < 3 || !hs || !ts) return taskbook::reasonText(taskbook::Reason::UnknownTask);
    if (parts.first() == QLatin1String("vacancy"))
        return tr("Eine unbesetzte Stelle besetzen Sie über die Rollen, nicht hier.");
    // Nur, was gerade wartet (auch wenn „Später“ es ausblendet): Ein veralteter Schlüssel, etwa
    // aus einer schon erledigten Bitte, handelt nicht noch einmal.
    bool waitingNow = false;
    // Unterscheidet sich bei einer Freigabe nur die Angabe der Auslieferung, lehnt das Buch ab und nennt
    // den Grund. Ohne Unterschied an dieser Stelle bleibt es beim Nein von hier.
    bool otherShipment = false;
    const auto entry = [](const QString &k) { return k.section(QLatin1Char('|'), 0, 4); };
    for (const QVariant &v : waitingItems(true)) {
        const QString k = v.toMap().value("key").toString();
        waitingNow |= k == key;
        otherShipment |= grantIt && parts.first() == QLatin1String("release") && k != key && entry(k) == entry(key);
    }
    if (!waitingNow && !otherShipment) return tr("Dieser Eintrag wartet nicht mehr auf Sie.");
    const Task *task = taskOf(key);
    if (!task) return taskbook::reasonText(taskbook::Reason::UnknownTask);
    const taskbook::TaskRef ref = task->ref;   // Kopie: `apply` ändert die Liste
    taskbook::OpArgs a;
    a.text = note;
    taskbook::Op op;
    if (parts.first() == QLatin1String("exception") && parts.size() == 7) {
        a.gate = unpart(parts.at(3));
        op = grantIt ? taskbook::Op::GrantException : taskbook::Op::DeclineException;
    } else if (parts.first() == QLatin1String("release") && parts.size() == 6) {
        a.commit = unpart(parts.at(3));   // das Buch prüft ihn noch einmal (CommitMismatch)
        a.shipment = shipmentOf(parts.at(5));   // die gezeigte, nicht die jetzige (ShipmentUnseen)
        if (!waitingNow && a.shipment == task->shipment) return tr("Dieser Eintrag wartet nicht mehr auf Sie.");
        op = grantIt ? taskbook::Op::ApproveRelease : taskbook::Op::SendBack;
    } else {
        return taskbook::reasonText(taskbook::Reason::UnknownTask);
    }
    const taskbook::Result r = ts->apply(hs->hierarchy(), roleaccess::Caller::human(), ref, op, a);
    return said(r);
}

QString TaskBoard::grant(const QString &key, const QString &note) { return act(key, true, note); }
QString TaskBoard::decline(const QString &key, const QString &note) { return act(key, false, note); }

void TaskBoard::later(const QString &key)
{
    if (key.isEmpty() || m_later.contains(key)) return;
    m_later.insert(key);
    announce();
}

QVariantMap TaskBoard::tileFor(int sessionId) const
{
    ++m_queries;
    QVariantMap out{{"hasTask", false}};
    const TaskBookStore *ts = book();
    const HierarchyStore *hs = hierarchy();
    const Session *s = m_sessions ? m_sessions->sessionById(sessionId) : nullptr;
    if (!ts || !hs || !s || s->uid().isEmpty()) return out;
    QList<Task> open = ts->book().openFor(s->uid());
    open.removeIf([hs](const Task &t) { return !ledByRecipient(hs->hierarchy(), t); });
    if (open.isEmpty()) return out;
    std::sort(open.begin(), open.end(), [](const Task &a, const Task &b) { return a.updatedMs > b.updatedMs; });
    const Task &t = open.first();
    out = taskInfo(t);
    out.insert("hasTask", true);
    out.insert("more", int(open.size()) - 1);
    return out;
}

QVariantList TaskBoard::openTasks(const QString &nodeKind, const QString &nodeId) const
{
    ++m_queries;
    QVariantList out;
    const TaskBookStore *ts = book();
    const HierarchyStore *hs = hierarchy();
    if (!ts || !hs) return out;
    const hierarchy::NodeRef node{nodeKind == QLatin1String("family") ? NodeKind::Family : NodeKind::Project, nodeId};
    QList<const Task *> found;
    for (const Task &t : ts->book().tasks())
        if (t.ref.node == node && !taskbook::isClosed(t.state)) found << &t;
    std::sort(found.begin(), found.end(), [](const Task *a, const Task *b) { return a->ref.number < b->ref.number; });
    for (const Task *t : std::as_const(found)) {
        QVariantMap m = taskInfo(*t);
        const Session *s = ledByRecipient(hs->hierarchy(), *t) ? sessionOf(t->recipientUid) : nullptr;
        m.insert("node", taskbook::nodeKey(t->ref.node));
        m.insert("number", t->ref.number);
        m.insert("sid", s ? s->id() : -1);
        out << m;
    }
    return out;
}

QVariantMap TaskBoard::closeDetails(const QString &node, int number) const
{
    const Task *t = taskOf(QStringLiteral("finish|%1|%2").arg(part(node)).arg(number));
    const HierarchyStore *hs = hierarchy();
    if (!t || !hs || taskbook::isClosed(t->state)) return {{"ok", false}};
    QVariantMap out = taskInfo(*t);
    const hierarchy::Hierarchy &h = hs->hierarchy();
    const hierarchy::Project *p = h.project(t->projectId);
    const hierarchy::Family *f = taskbook::isFamilyTask(*t) ? h.family(t->ref.node.id) : nullptr;
    const Session *s = ledByRecipient(h, *t) ? sessionOf(t->recipientUid) : nullptr;
    out.insert("ok", true);
    out.insert("key", finishKey(*t));
    out.insert("place", f ? f->name : p ? p->name : QString());
    out.insert("recipient", s ? m_sessions->displayName(s) : QString());
    out.insert("recipientId", s ? s->id() : -1);
    out.insert("commit", t->commit);
    out.insert("shipment", taskbook::shipmentText(t->shipment));
    out.insert("shipmentStated", t->shipment.has_value());
    out.insert("canReport", t->state == State::ReleaseApproved);
    return out;
}

QString TaskBoard::finish(const QString &key, bool withdraw, const QString &note)
{
    const HierarchyStore *hs = hierarchy();
    TaskBookStore *ts = book();
    const Task *t = taskOf(key);
    if (!hs || !ts || !t) return taskbook::reasonText(taskbook::Reason::UnknownTask);
    if (finishKey(*t) != key) return tr("Der Auftrag hat sich geändert. Bitte prüfen Sie ihn noch einmal.");
    const taskbook::TaskRef ref = t->ref;   // Kopie: `apply` ändert die Liste
    taskbook::OpArgs a;
    if (withdraw) a.text = note;
    else a.commit = t->commit;   // das Buch prüft ihn gegen den freigegebenen
    return said(ts->apply(hs->hierarchy(), roleaccess::Caller::human(), ref,
                          withdraw ? taskbook::Op::Withdraw : taskbook::Op::MarkReleased, a));
}

QString TaskBoard::withdraw(const QString &key, const QString &note) { return finish(key, true, note); }
QString TaskBoard::reportReleased(const QString &key) { return finish(key, false, {}); }

QVariantMap TaskBoard::notLoaded() const
{
    const HierarchyStore *hs = hierarchy();
    const TaskBookStore *ts = book();
    const QString problem = hs ? hs->problemKey() : QString();
    return {{"structure", problem},
            {"path", problem.isEmpty() ? QString() : QDir::toNativeSeparators(hs->filePath())},
            {"renewable", !problem.isEmpty() && hs->writable()},
            {"readOnly", !problem.isEmpty() && hs->checkMode() == roleaudit::Mode::Enforce},
            {"tasks", ts && ts->lockedAtLoad()}};
}

QVariantList TaskBoard::cleanedNotices() const
{
    QVariantList out;
    if (const HierarchyStore *hs = hierarchy(); hs && !hs->cleanedNotice().isEmpty())
        out << QVariantMap{{"key", "structure"}, {"text", hs->cleanedNotice()}};
    if (const TaskBookStore *ts = book(); ts && !ts->cleanedNotice().isEmpty())
        out << QVariantMap{{"key", "tasks"}, {"text", ts->cleanedNotice()}};
    return out;
}

void TaskBoard::dismissCleaned(const QString &key)
{
    if (HierarchyStore *hs = hierarchy(); hs && key == QLatin1String("structure")) hs->dismissCleanedNotice();
    if (TaskBookStore *ts = book(); ts && key == QLatin1String("tasks")) ts->dismissCleanedNotice();
}

QVariantMap TaskBoard::checks(const QString &node, int number) const
{
    ++m_queries;
    const HierarchyStore *hs = hierarchy();
    const TaskBookStore *ts = book();
    if (!hs || !ts) return {{"ok", false}};
    const hierarchy::Hierarchy &h = hs->hierarchy();
    for (const Task &t : ts->book().tasks()) {
        if (t.ref.number != number || taskbook::nodeKey(t.ref.node) != node) continue;
        QVariantList steps;
        for (const hierarchy::Gate &g : taskbook::gatesOf(h, t)) {
            const QString key = hierarchy::gateKey(g);
            const taskbook::GateState st = taskbook::gateState(t, key);
            QStringList by;
            QString instructions = g.instructions, finding;
            qint64 at = 0;
            bool asJudged = false;
            if (st == taskbook::GateState::Open) {
                by = taskbook::gateJudges(h, t, key);
            } else if (st == taskbook::GateState::Waived) {
                for (const Exception &e : t.exceptions)
                    if (e.gate == key && e.status == Exception::Status::Granted) at = e.decidedMs;
            } else if (const taskbook::Judgement *j = currentVerdict(t, key)) {
                by << j->byUid;
                at = j->atMs;
                finding = j->finding;
                instructions = j->instructions;   // die, nach der geurteilt wurde; leer auch, wenn das Buch sie aus Platzgründen fallen ließ
                asJudged = true;
            }
            steps << QVariantMap{{"number", int(steps.size()) + 1}, {"gate", key}, {"name", g.name},
                                 {"kind", g.kind == hierarchy::GateKind::Test ? "test" : "review"},
                                 {"state", taskbook::gateStateKey(st)}, {"waitsFor", waitNumber(h, t, key, st)}, {"by", by},
                                 {"atMs", double(at)}, {"instructions", instructions}, {"asJudged", asJudged},
                                 {"instructionsChanged", asJudged && !instructions.isEmpty() && instructions != g.instructions},
                                 {"noChecker", st == taskbook::GateState::Open && by.isEmpty()}, {"finding", finding}};
        }
        return {{"ok", true}, {"steps", steps}};
    }
    return {{"ok", false}};
}

QVariantMap TaskBoard::taskInfo(const Task &t) const
{
    QVariantMap out;
    const HierarchyStore *hs = hierarchy();
    if (!hs) return out;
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
        gates << QVariantMap{{"gate", key}, {"name", g.name}, {"state", taskbook::gateStateKey(st)},
                             {"waitsFor", waitNumber(hs->hierarchy(), t, key, st)}};
    }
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
    // Nachbesserung P8: Wer die Auslieferung freigibt, sagt der Kern (`releaseApprovers`), nie
    // eine zweite Regel in der Oberfläche. `releaseBy` = Nummern der Sitzungen („#3“, „läuft
    // nicht“); leer = nur der Mensch.
    QStringList by;
    const QStringList approvers = taskbook::releaseApprovers(hs->hierarchy(), t).sessions;
    for (const QString &u : approvers) {
        const Session *a = sessionOf(u);
        by << (a ? QStringLiteral("#%1").arg(a->id()) : tr("läuft nicht"));
    }
    out.insert("releaseBy", by);
    const ReleaseWait w = releaseWait(t, approvers, [this](const QString &u) { return sessionOf(u) != nullptr; });
    out.insert("waitsForYou", w == ReleaseWait::You);
    out.insert("waitsForOthers", w == ReleaseWait::Others);
    return out;
}

}  // namespace qtmux
