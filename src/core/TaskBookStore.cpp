#include "TaskBookStore.h"

#include "FileBackup.h"
#include "PlainText.h"

#include "HierarchyStore.h"

#include "SafeFileRead.h"

#include <algorithm>
#include <QJsonObject>
#include <QSet>
#include <QJsonDocument>
#include <QJsonArray>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QTimer>
#include <QtDebug>

#include <utility>

namespace qtmux {

// Übersetzung: `TaskBookStore::tr` (Q_OBJECT), Kontext `qtmux::TaskBookStore`.

namespace {

TaskBookStore *&instanceSlot()
{
    static TaskBookStore *s = nullptr;
    return s;
}

QString loadStateKey(TaskBookStore::LoadState s)
{
    switch (s) {
    case TaskBookStore::LoadState::NotLoaded: return QStringLiteral("not-loaded");
    case TaskBookStore::LoadState::Missing: return QStringLiteral("missing");
    case TaskBookStore::LoadState::Loaded: return QStringLiteral("loaded");
    case TaskBookStore::LoadState::Unreadable: return QStringLiteral("unreadable");
    case TaskBookStore::LoadState::Refused: return QStringLiteral("refused");
    }
    return {};
}

}  // namespace

TaskBookStore::TaskBookStore(const QString &filePath, QObject *parent)
    : QObject(parent), m_path(filePath)
{
    m_saveTimer = new QTimer(this);
    m_saveTimer->setSingleShot(true);
    connect(m_saveTimer, &QTimer::timeout, this, [this] { saveNow(); });
    m_retryTimer = new QTimer(this);
    m_retryTimer->setSingleShot(true);
    connect(m_retryTimer, &QTimer::timeout, this, [this] { saveNow(); });
}

TaskBookStore::~TaskBookStore()
{
    if (instanceSlot() == this) instanceSlot() = nullptr;
}

TaskBookStore *TaskBookStore::instance() { return instanceSlot(); }
void TaskBookStore::setInstance(TaskBookStore *store) { instanceSlot() = store; }

qint64 TaskBookStore::now() const
{
    return m_clockForTest ? m_clockForTest() : QDateTime::currentMSecsSinceEpoch();
}

namespace {
/// Hängt den Teil der Zustellung an das fertige Buch an (ein Objekt, endet mit `}`).
QByteArray withDelivery(QByteArray book, const QByteArray &delivery)
{
    if (delivery.isEmpty() || !book.endsWith('}')) return book;
    book.chop(1);
    return book + ",\"delivery\":" + delivery + '}';
}
}  // namespace

void TaskBookStore::load()
{
    taskbook::Book fresh;
    m_dirty = false;
    m_backupFirst = false;
    m_cleanedNotice.clear();
    m_message.clear();
    m_locked = false;
    m_lastWriteError.clear();
    m_held.clear();
    m_delivery = {};
    m_savedDelivery.clear();
    m_deliveryProblem.clear();
    m_retryTimer->stop();
    const QFileInfo fi(m_path);
    if (!fi.exists() && !fi.isSymLink()) {
        m_book = fresh;
        m_state = LoadState::Missing;
        return;
    }
    if (!fi.isFile()) {
        m_book = fresh;
        m_state = LoadState::Refused;
        m_message = tr("„%1“ ist keine reguläre Datei. Das Auftragsbuch nimmt keine Änderungen an "
                       "und schreibt diese Datei nicht.").arg(m_path);
        qWarning("QTmux: %s", qPrintable(m_message));
        return;
    }
    const safefile::Result rd = safefile::readWaiting(m_path, 2 * taskbook::limits::kMaxReadBytes, m_reader);
    if (!rd.ok) {
        m_locked = rd.busy;
        m_book = fresh;
        m_state = LoadState::Refused;
        m_message = tr("Die gespeicherten Aufträge wurden nicht gelesen: %1 Das Auftragsbuch nimmt "
                       "keine Änderungen an und schreibt die Datei nicht.").arg(rd.error);
        qWarning("QTmux: %s", qPrintable(m_message));
        return;
    }
    taskbook::Book b;
    // Der Teil der Zustellung gehört nicht zum Buch und zählt nicht in dessen Grenze. M4: Ist er kaputt
    // oder zu groß, fällt nur er weg. QTmux schreibt ihn ans Ende; ist die Datei als Ganzes nicht
    // lesbar, wird dort abgetrennt (in einer Zeichenkette kann der Trenner nicht stehen, ihre
    // Anführungszeichen wären maskiert).
    QByteArray bookData = rd.data;
    static const QByteArray kMark = QByteArrayLiteral(",\"delivery\":");
    bool delivered = true;
    if (rd.data.contains("\"delivery\"")) {
        const QJsonDocument whole = QJsonDocument::fromJson(rd.data);
        if (whole.isObject()) {
            QJsonObject root = whole.object();
            if (root.contains(QStringLiteral("delivery"))) {
                const QJsonObject part = root.take(QStringLiteral("delivery")).toObject();
                delivered = QJsonDocument(part).toJson(QJsonDocument::Compact).size() <= Delivery::kMaxBytes && decodeDelivery(part);
                bookData = QJsonDocument(root).toJson(QJsonDocument::Compact);
            }
        } else if (const qsizetype at = rd.data.indexOf(kMark); at >= 0) {
            delivered = false;
            bookData = rd.data.left(at) + '}';
        }
    }
    if (!delivered) {
        m_delivery = {};
        m_deliveryProblem = tr("Meldungen zu Aufträgen, die noch zuzustellen waren, sind nicht lesbar und entfallen. "
                               "Die Aufträge selbst sind vollständig.");
        qWarning("QTmux: %s", qPrintable(m_deliveryProblem));
    }
    taskbook::LoadResult lr;
    if (bookData.size() > taskbook::limits::kMaxReadBytes) {
        lr.error = taskbook::LoadResult::Error::TooLarge;
        lr.message = QStringLiteral("too large");
    } else {
        lr = taskbook::Book::fromJson(bookData, &b);
    }
    if (!lr.ok()) {
        m_delivery = {};
        m_deliveryProblem.clear();   // dann ist das Buch selbst das Problem
    }
    switch (lr.overwrite()) {
    case hierarchy::LoadResult::Overwrite::Allowed:
        m_book = b;
        m_state = lr.ok() ? LoadState::Loaded : LoadState::Missing;
        // Wie beim Aufbau: umgestellt mit dem nächsten Schreiben, vorher eine Sicherung.
        m_backupFirst = lr.ok() && ((lr.version < taskbook::kFormatVersion && !b.tasks().isEmpty()) || lr.cleaned > 0);
        if (lr.ok() && lr.cleaned > 0) {
            m_cleanedNotice = tr("In den gespeicherten Aufträgen standen unzulässige Zeichen; QTmux hat sie beim Lesen entfernt "
                                 "(betroffene Angaben: %1). Vor dem nächsten Speichern entsteht eine Sicherung der Datei.").arg(lr.cleaned);
            qWarning("QTmux: %s", qPrintable(m_cleanedNotice));
        }
        return;
    case hierarchy::LoadResult::Overwrite::AfterBackup:
        m_book = fresh;
        m_state = LoadState::Unreadable;
        m_message = tr("Die gespeicherten Aufträge sind nicht lesbar (%1). Das Auftragsbuch nimmt "
                       "keine Änderungen an, damit kein neues Buch das alte ersetzt.").arg(lr.message);
        qWarning("QTmux: %s", qPrintable(m_message));
        return;
    case hierarchy::LoadResult::Overwrite::Never:
        m_book = fresh;
        m_state = LoadState::Refused;
        m_message = tr("Die gespeicherten Aufträge werden nicht verwendet (%1). Das Auftragsbuch "
                       "nimmt keine Änderungen an und schreibt die Datei nicht.").arg(lr.message);
        qWarning("QTmux: %s", qPrintable(m_message));
        return;
    }
}

QList<taskbook::TaskRef> TaskBookStore::tasksWithoutProject(const hierarchy::Hierarchy &h) const
{
    QList<taskbook::TaskRef> out;
    for (const taskbook::Task &t : m_book.tasks())
        if (!taskbook::isClosed(t.state) && !t.projectId.isEmpty() && !h.project(t.projectId)) out << t.ref;
    return out;
}

QList<taskbook::TaskRef> TaskBookStore::tasksWithoutProject() const
{
    return m_follow ? tasksWithoutProject(m_follow->hierarchy()) : QList<taskbook::TaskRef>{};
}

void TaskBookStore::withdrawWithoutProject(const hierarchy::Hierarchy &h, QList<taskbook::TaskRef> *changed)
{
    // Der Aufbau, in dem es das Projekt zuletzt gab: Nur er weiß, wer beteiligt war. Er bleibt, bis
    // kein offener Auftrag des Projekts mehr übrig ist.
    if (m_judgedBy)
        for (const hierarchy::Project &p : m_judgedBy->projects())
            if (!h.project(p.id)) m_lastWith.insert(p.id, *m_judgedBy);
    m_lastWith.removeIf([&h](const auto &it) { return h.project(it.key()) != nullptr; });
    // Fehlt es schon beim Laden, gilt es nur als gelöscht, wenn der Aufbau wirklich gelesen ist. Eine
    // fehlende, kaputte oder fremde Datei sieht genauso leer aus und darf nichts zurückziehen.
    const bool readable = m_follow && m_follow->loadState() == HierarchyStore::LoadState::Loaded;
    taskbook::OpArgs why;
    why.text = tr("Projekt gelöscht");
    for (const taskbook::TaskRef &ref : tasksWithoutProject(h)) {
        const taskbook::Task t = *m_book.find(ref);
        const auto known = m_lastWith.constFind(t.projectId);
        if (known == m_lastWith.cend() && !readable) continue;
        const taskbook::Result r = m_book.apply(known == m_lastWith.cend() ? h : *known, roleaccess::Caller::human(),
                                                ref, taskbook::Op::Withdraw, why, now());
        if (!r.ok) continue;   // bleibt in `tasksWithoutProject`; der nächste Lauf versucht es wieder
        m_held += r.notices;
        // Ohne den alten Aufbau findet das Buch den Auftraggeber nicht mehr. Auch er soll es erfahren.
        if (!t.assignerUid.isEmpty()
            && std::none_of(r.notices.cbegin(), r.notices.cend(), [&t](const taskbook::Notice &n) { return n.toUid == t.assignerUid; })) {
            taskbook::Notice n;
            n.toUid = t.assignerUid;
            n.kind = QStringLiteral("closed");
            n.text = taskbook::neutralEndText();
            n.ref = ref;
            n.final = true;
            m_held << n;
        }
        *changed << ref;
    }
    const QList<taskbook::Task> &all = m_book.tasks();
    m_lastWith.removeIf([&all](const auto &it) {
        return std::none_of(all.cbegin(), all.cend(), [&it](const taskbook::Task &t) {
            return !taskbook::isClosed(t.state) && t.projectId == it.key();
        });
    });
}

int TaskBookStore::reevaluate(const hierarchy::Hierarchy &h)
{
    // Sicherheitsprüfung zu D6: Nimmt das Buch gerade nichts an, geht die Neubeurteilung nicht
    // verloren, sondern läuft, sobald das Speichern wieder gelingt (`saveNow`).
    if (!acceptsChanges()) {
        m_reevaluatePending = true;
        return 0;
    }
    m_reevaluatePending = false;
    QList<taskbook::TaskRef> changedRefs;
    withdrawWithoutProject(h, &changedRefs);
    const QList<taskbook::Notice> notices =
        m_book.reevaluate(h, now(), &changedRefs, m_judgedBy ? &*m_judgedBy : nullptr);
    m_judgedBy = h;
    // Eine Notiz ohne geänderten Auftrag gibt es bei einer anderen Auslieferungsregel.
    if (changedRefs.isEmpty() && notices.isEmpty()) return 0;
    m_held += notices;
    for (const taskbook::TaskRef &ref : std::as_const(changedRefs))
        emit taskChanged(taskbook::nodeKey(ref.node), ref.number);
    touch();
    return int(changedRefs.size());
}

void TaskBookStore::followHierarchy(HierarchyStore *hs)
{
    if (!hs) return;
    m_follow = hs;
    connect(hs, &HierarchyStore::changed, this, [this, hs] { reevaluate(hs->hierarchy()); });
    reevaluate(hs->hierarchy());
}

QString TaskBookStore::problem() const
{
    if (m_state == LoadState::NotLoaded) return tr("Das Auftragsbuch ist noch nicht gelesen.");
    if (!writable()) return m_message;
    if (!m_lastWriteError.isEmpty())
        return m_lastWriteError + QLatin1Char(' ')
               + tr("Bis das Speichern wieder gelingt, nimmt das Auftragsbuch keine Änderungen an.");
    return {};
}

taskbook::Result TaskBookStore::unavailable() const
{
    taskbook::Result r;
    r.reason = taskbook::Reason::BookUnavailable;
    return r;
}

QJsonObject TaskBookStore::status() const
{
    return QJsonObject{{"state", loadStateKey(m_state)},
                       {"message", m_message},
                       {"path", m_path},
                       {"writable", writable()},
                       {"acceptsChanges", acceptsChanges()},
                       {"problem", problem()},
                       {"deliveryProblem", m_deliveryProblem},
                       {"cleanedNotice", m_cleanedNotice},
                       {"lastWriteError", m_lastWriteError},
                       {"dirty", m_dirty},
                       {"open", m_book.openCount()},
                       {"total", int(m_book.tasks().size())}};
}

taskbook::Result TaskBookStore::assign(const hierarchy::Hierarchy &h, const roleaccess::Caller &c,
                                       const QString &recipientUid, const QString &title,
                                       const QString &pointer, const taskbook::NumberOf &number,
                                       const std::optional<taskbook::TaskRef> &partOf)
{
    if (!acceptsChanges()) return unavailable();
    taskbook::Result r = m_book.assign(h, c, recipientUid, title, pointer, now(), number, partOf);
    if (r.ok) {
        m_held += r.notices;
        emit taskChanged(taskbook::nodeKey(r.task.ref.node), r.task.ref.number);
        touch();
    }
    return r;
}

taskbook::Result TaskBookStore::apply(const hierarchy::Hierarchy &h, const roleaccess::Caller &c,
                                      const taskbook::TaskRef &ref, taskbook::Op op,
                                      const taskbook::OpArgs &args, const taskbook::NumberOf &number)
{
    if (!acceptsChanges()) return unavailable();
    taskbook::Result r = m_book.apply(h, c, ref, op, args, now(), number);
    if (r.ok) {
        m_held += r.notices;
        emit taskChanged(taskbook::nodeKey(ref.node), ref.number);
        touch();
    }
    return r;
}

void TaskBookStore::touch()
{
    m_dirty = true;
    emit changed();
    scheduleSave();
}

void TaskBookStore::scheduleSave()
{
    if (!writable()) return;
    if (m_saveDelayMs <= 0) {
        saveNow();
        return;
    }
    m_saveTimer->start(m_saveDelayMs);
}

void TaskBookStore::releaseHeld()
{
    if (m_held.isEmpty()) return;
    const QList<taskbook::Notice> out = std::exchange(m_held, {});
    emit noticesRaised(out);
    // Geschrieben sind sie noch als vorgemerkt; was inzwischen ankam, fällt mit dem nächsten Schreiben.
    deliveryChanged();
}

void TaskBookStore::dismissDeliveryProblem()
{
    if (m_deliveryProblem.isEmpty()) return;
    m_deliveryProblem.clear();
    touch();   // schreibt die Datei ohne den kaputten Teil; sonst käme der Satz beim nächsten Start wieder
}

void TaskBookStore::dismissCleanedNotice()
{
    if (m_cleanedNotice.isEmpty()) return;
    m_cleanedNotice.clear();
    touch();   // wie oben
}

void TaskBookStore::deliveryChanged()
{
    scheduleSave();   // ob wirklich etwas anders ist, entscheidet `saveNow`
}

QString Delivery::taskKey(const taskbook::TaskRef &ref)
{
    return taskbook::nodeKey(ref.node) + QLatin1Char('#') + QString::number(ref.number);
}

QByteArray TaskBookStore::encodeDelivery() const
{
    Delivery d = m_delivery;
    for (const taskbook::Notice &n : m_held)
        if (!n.toUid.isEmpty()) d.pending[n.toUid] << n;
    if (d.pending.isEmpty() && d.lost.isEmpty()) return {};
    const auto build = [&d] {
        QJsonArray pending, lost;
        QStringList uids = d.pending.keys();
        uids.sort();
        for (const QString &uid : std::as_const(uids))
            for (const taskbook::Notice &n : d.pending.value(uid)) {
                QJsonObject o{{"to", uid}, {"kind", n.kind}, {"text", n.text}, {"number", n.ref.number},
                              {"node", QJsonObject{{"kind", n.ref.node.kind == hierarchy::NodeKind::Family ? "family" : "project"},
                                                   {"id", n.ref.node.id}}}};
                if (n.final) o.insert("final", true);
                if (!n.seat.isEmpty()) o.insert("seat", n.seat);
                if (!n.gate.isEmpty()) o.insert("gate", n.gate);
                pending.append(o);
            }
        QStringList tasks = d.lost.keys();
        tasks.sort();
        for (const QString &task : std::as_const(tasks)) {
            const QHash<QString, int> per = d.lost.value(task);
            QStringList who = per.keys();
            who.sort();
            for (const QString &uid : std::as_const(who))
                lost.append(QJsonObject{{"task", task}, {"to", uid}, {"count", per.value(uid)}});
        }
        return QJsonDocument(QJsonObject{{"version", Delivery::kVersion}, {"pending", pending}, {"lost", lost}})
            .toJson(QJsonDocument::Compact);
    };
    QByteArray out = build();
    while (out.size() > Delivery::kMaxBytes && !d.pending.isEmpty()) {
        // Zu groß: Jede Liste behält höchstens halb so viele wie bisher die längste, die neuesten;
        // der Rest zählt als verloren. Nach wenigen Runden passt es.
        qsizetype keep = 0;
        for (const auto &q : std::as_const(d.pending)) keep = std::max(keep, q.size());
        keep /= 2;
        for (auto it = d.pending.begin(); it != d.pending.end();) {
            while (it->size() > keep) ++d.lost[Delivery::taskKey(it->takeFirst().ref)][it.key()];
            it = it->isEmpty() ? d.pending.erase(it) : std::next(it);
        }
        out = build();
    }
    while (out.size() > Delivery::kMaxBytes && !d.lost.isEmpty()) {
        // Zuerst weichen Zähler zu Aufträgen, die es nicht mehr gibt, dann die Hälfte der übrigen.
        QSet<QString> known;
        for (const taskbook::Task &t : m_book.tasks()) known.insert(Delivery::taskKey(t.ref));
        if (d.lost.removeIf([&](const auto &it) { return !known.contains(it.key()); }) == 0)
            for (qsizetype n = (d.lost.size() + 1) / 2; n > 0; --n) d.lost.erase(d.lost.begin());
        out = build();
    }
    return out;
}

bool TaskBookStore::decodeDelivery(const QJsonValue &v)
{
    m_delivery = {};
    const QJsonObject o = v.toObject();
    if (o.value(QStringLiteral("version")).toInt() != Delivery::kVersion) {
        return false;
    }
    const auto uidOk = [](const QString &u) { return !u.isEmpty() && u.size() <= 256; };
    for (const QJsonValue &x : o.value(QStringLiteral("pending")).toArray()) {
        const QJsonObject e = x.toObject();
        const QJsonObject node = e.value(QStringLiteral("node")).toObject();
        const QString kind = node.value(QStringLiteral("kind")).toString();
        taskbook::Notice n;
        n.toUid = hierarchy::safeId(e.value(QStringLiteral("to")).toString());
        n.kind = e.value(QStringLiteral("kind")).toString().left(64);
        n.text = e.value(QStringLiteral("text")).toString();
        // Unsichtbares fällt weg; ein Steuerzeichen lehnt die Prüfung unten ab.
        if (plaintext::hasForbidden(n.text, false)
            && std::none_of(n.text.cbegin(), n.text.cend(), [](QChar c) { return c.category() == QChar::Other_Control; }))
            n.text = plaintext::clean(n.text, false);
        n.ref.number = e.value(QStringLiteral("number")).toInt();
        n.ref.node = {kind == QLatin1String("family") ? hierarchy::NodeKind::Family : hierarchy::NodeKind::Project,
                      hierarchy::safeId(node.value(QStringLiteral("id")).toString())};   // wie im Buch
        n.final = e.value(QStringLiteral("final")).toBool();
        n.seat = taskbook::safeNodeKey(e.value(QStringLiteral("seat")).toString().left(512), QLatin1Char('|'));
        n.gate = hierarchy::safeId(e.value(QStringLiteral("gate")).toString().left(300));
        // Eine Notiz ist EINE Zeile ohne Steuerzeichen; eine andere stammt nicht von QTmux.
        const bool clean = std::none_of(n.text.cbegin(), n.text.cend(), [](QChar c) { return c.category() == QChar::Other_Control || c == QChar(0x2028) || c == QChar(0x2029); });
        if (!uidOk(n.toUid) || n.text.isEmpty() || !clean || n.ref.number <= 0 || !uidOk(n.ref.node.id)
            || (kind != QLatin1String("family") && kind != QLatin1String("project")))
            continue;
        if (!m_delivery.pending.contains(n.toUid) && m_delivery.pending.size() >= Delivery::kMaxRecipients) continue;
        if (QList<taskbook::Notice> &q = m_delivery.pending[n.toUid]; q.size() < Delivery::kMaxPerRecipient) q << n;
    }
    for (const QJsonValue &x : o.value(QStringLiteral("lost")).toArray()) {
        const QJsonObject e = x.toObject();
        const QString task = taskbook::safeNodeKey(e.value(QStringLiteral("task")).toString(), QLatin1Char('#'));
        const QString uid = hierarchy::safeId(e.value(QStringLiteral("to")).toString());
        const int count = e.value(QStringLiteral("count")).toInt();
        if (task.isEmpty() || task.size() > 512 || !uidOk(uid) || count <= 0) continue;
        if (!m_delivery.lost.contains(task) && m_delivery.lost.size() >= Delivery::kMaxTasks) continue;
        m_delivery.lost[task][uid] = count;
    }
    return true;
}

bool TaskBookStore::saveNow()
{
    m_saveTimer->stop();
    const QByteArray delivery = encodeDelivery();
    if (!m_dirty && delivery == m_savedDelivery && m_lastWriteError.isEmpty()) {
        releaseHeld();
        return true;
    }
    if (!writable()) return false;
    QByteArray data = m_book.toJson();
    QString err, backup;
    bool ok = false;
    if (data.size() > taskbook::limits::kMaxReadBytes) {
        // Nie eine Datei schreiben, die der nächste Start nicht mehr liest (das Buch hält die
        // Grenze selbst ein; das hier ist nur die zweite Sicherung).
        err = tr("Das Auftragsbuch ist größer als die Lesegrenze.");
    } else if (m_backupFirst && filebackup::makeCopy(m_path, &backup).isEmpty() && !backup.isEmpty()) {
        err = tr("Die Sicherung „%1“ ließ sich nicht anlegen.").arg(backup);
    } else if (m_backupFirst = false, data = withDelivery(data, delivery); m_writerForTest) {
        ok = m_writerForTest(m_path, data, &err);
    } else {
        QDir().mkpath(QFileInfo(m_path).absolutePath());
        QSaveFile f(m_path);
        if (!f.open(QIODevice::WriteOnly)) {
            err = f.errorString();
        } else if (f.write(data) != data.size()) {
            err = f.errorString();
            f.cancelWriting();
        } else if (!f.commit()) {
            err = f.errorString();
        } else {
            ok = true;
        }
    }
    if (!ok) {
        m_lastWriteError = tr("Die Aufträge ließen sich nicht speichern: %1").arg(err);
        qWarning("QTmux: %s", qPrintable(m_lastWriteError));
        emit saveFailed(m_lastWriteError);
        emit changed();
        if (m_retryDelayMs > 0) m_retryTimer->start(m_retryDelayMs);
        return false;
    }
    const bool recovered = !m_lastWriteError.isEmpty();
    m_lastWriteError.clear();
    m_retryTimer->stop();
    m_dirty = false;
    m_savedDelivery = delivery;
    if (recovered) emit changed();
    releaseHeld();
    if (m_follow && (m_reevaluatePending || !tasksWithoutProject().isEmpty())) reevaluate(m_follow->hierarchy());
    return true;
}

}  // namespace qtmux
