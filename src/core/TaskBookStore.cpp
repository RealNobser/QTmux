#include "TaskBookStore.h"

#include "SafeFileRead.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QTimer>
#include <QtDebug>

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
    const QFileInfo fi(m_path);
    if (!fi.exists() && !fi.isSymLink()) {
        m_book = fresh;
        m_state = LoadState::Missing;
        return;
    }
    if (!fi.isFile()) {
        m_book = fresh;
        m_state = LoadState::Refused;
        m_message = tr("„%1“ ist keine reguläre Datei. QTmux arbeitet ohne gespeicherte Aufträge "
                       "und schreibt diese Datei nicht.").arg(m_path);
        qWarning("QTmux: %s", qPrintable(m_message));
        return;
    }
    const safefile::Result rd = safefile::read(m_path, taskbook::limits::kMaxJsonBytes);
    if (!rd.ok) {
        m_book = fresh;
        m_state = LoadState::Refused;
        m_message = tr("Die gespeicherten Aufträge wurden nicht gelesen: %1 QTmux schreibt die "
                       "Datei in dieser Laufzeit nicht.").arg(rd.error);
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
        m_message = tr("Die gespeicherten Aufträge sind nicht lesbar (%1). QTmux arbeitet ohne "
                       "sie und legt vor dem ersten Schreiben eine Sicherung an.").arg(lr.message);
        qWarning("QTmux: %s", qPrintable(m_message));
        return;
    case hierarchy::LoadResult::Overwrite::Never:
        m_book = fresh;
        m_state = LoadState::Refused;
        m_message = tr("Die gespeicherten Aufträge werden nicht verwendet (%1). QTmux schreibt "
                       "die Datei in dieser Laufzeit nicht.").arg(lr.message);
        qWarning("QTmux: %s", qPrintable(m_message));
        return;
    }
}

QJsonObject TaskBookStore::status() const
{
    return QJsonObject{{"state", loadStateKey(m_state)},
                       {"message", m_message},
                       {"path", m_path},
                       {"writable", writable()},
                       {"backup", m_backupPath},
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
    taskbook::Result r = m_book.assign(h, c, recipientUid, title, pointer, now(), number, partOf);
    if (r.ok) {
        touch();
        emit taskChanged(taskbook::nodeKey(r.task.ref.node), r.task.ref.number);
        if (!r.notices.isEmpty()) emit noticesRaised(r.notices);
    }
    return r;
}

taskbook::Result TaskBookStore::apply(const hierarchy::Hierarchy &h, const roleaccess::Caller &c,
                                      const taskbook::TaskRef &ref, taskbook::Op op,
                                      const taskbook::OpArgs &args, const taskbook::NumberOf &number)
{
    taskbook::Result r = m_book.apply(h, c, ref, op, args, now(), number);
    if (r.ok) {
        touch();
        emit taskChanged(taskbook::nodeKey(ref.node), ref.number);
        if (!r.notices.isEmpty()) emit noticesRaised(r.notices);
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

bool TaskBookStore::makeBackup()
{
    if (!m_backupPath.isEmpty()) return true;
    if (!QFileInfo::exists(m_path)) return true;
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    QString target = m_path + QStringLiteral(".bak-") + stamp;
    for (int n = 2; QFileInfo::exists(target) && n < 1000; ++n)
        target = m_path + QStringLiteral(".bak-") + stamp + QStringLiteral("-%1").arg(n);
    if (QFileInfo::exists(target) || !QFile::copy(m_path, target)) {
        m_lastWriteError = tr("Die Sicherung „%1“ ließ sich nicht anlegen; die Aufträge werden "
                              "nicht gespeichert.").arg(target);
        return false;
    }
    m_backupPath = target;
    qWarning("QTmux: Sicherung des unlesbaren Auftragsbuchs angelegt: %s", qPrintable(target));
    return true;
}

bool TaskBookStore::saveNow()
{
    m_saveTimer->stop();
    if (!m_dirty) return true;
    if (!writable()) return false;
    if (m_state == LoadState::Unreadable && !makeBackup()) {
        qWarning("QTmux: %s", qPrintable(m_lastWriteError));
        emit saveFailed(m_lastWriteError);
        return false;
    }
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
        return false;
    }
    m_lastWriteError.clear();
    m_dirty = false;
    return true;
}

}  // namespace qtmux
