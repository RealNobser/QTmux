#include "TaskBookStore.h"

#include "HierarchyStore.h"

#include "SafeFileRead.h"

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

void TaskBookStore::load()
{
    taskbook::Book fresh;
    m_dirty = false;
    m_message.clear();
    m_lastWriteError.clear();
    m_held.clear();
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
    const safefile::Result rd = safefile::read(m_path, taskbook::limits::kMaxJsonBytes);
    if (!rd.ok) {
        m_book = fresh;
        m_state = LoadState::Refused;
        m_message = tr("Die gespeicherten Aufträge wurden nicht gelesen: %1 Das Auftragsbuch nimmt "
                       "keine Änderungen an und schreibt die Datei nicht.").arg(rd.error);
        qWarning("QTmux: %s", qPrintable(m_message));
        return;
    }
    taskbook::Book b;
    const taskbook::LoadResult lr = taskbook::Book::fromJson(rd.data, &b);
    switch (lr.overwrite()) {
    case hierarchy::LoadResult::Overwrite::Allowed:
        m_book = b;
        m_state = lr.ok() ? LoadState::Loaded : LoadState::Missing;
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
    const QList<taskbook::Notice> notices = m_book.reevaluate(h, now(), &changedRefs);
    if (changedRefs.isEmpty()) return 0;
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
}

bool TaskBookStore::saveNow()
{
    m_saveTimer->stop();
    if (!m_dirty) {
        releaseHeld();
        return true;
    }
    if (!writable()) return false;
    const QByteArray data = m_book.toJson();
    QString err;
    bool ok = false;
    if (data.size() > taskbook::limits::kMaxJsonBytes) {
        // Nie eine Datei schreiben, die der nächste Start nicht mehr liest (das Buch hält die
        // Grenze selbst ein; das hier ist nur die zweite Sicherung).
        err = tr("Das Auftragsbuch ist größer als die Lesegrenze.");
    } else if (m_writerForTest) {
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
    if (recovered) emit changed();
    releaseHeld();
    if (m_reevaluatePending && m_follow) reevaluate(m_follow->hierarchy());
    return true;
}

}  // namespace qtmux
