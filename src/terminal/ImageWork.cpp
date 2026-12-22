#include "ImageWork.h"

#include <QCoreApplication>
#include <QMutex>
#include <QThreadPool>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <utility>

namespace qtmux {

namespace {

struct Pool {
    QThreadPool threads;
    std::atomic_int stuck = 0;
};

/// Nie abgebaut: Der Abbau eines Vorrats wartet auf seine Fäden, ohne Grenze.
Pool &pool(ImageWork::Lane lane)
{
    static Pool *pools[2] = {};
    static const bool once = [] {
        for (const auto l : {ImageWork::Lane::Preview, ImageWork::Lane::Store}) {
            pools[int(l)] = new Pool;
            pools[int(l)]->threads.setMaxThreadCount(ImageWork::threads(l));
        }
        qAddPostRoutine([] {
            pools[int(ImageWork::Lane::Preview)]->threads.clear();
            for (const auto l : {ImageWork::Lane::Store, ImageWork::Lane::Preview})
                pools[int(l)]->threads.waitForDone(ImageWork::quitWaitMs(l));
        });
        return true;
    }();
    Q_UNUSED(once)
    return *pools[int(lane)];
}

}  // namespace

/// Ein Auftrag, von beiden Seiten gehalten. `owner` wird unter dem Schloss gelesen und gelöscht: So verschwindet der
/// Empfänger nie, während der Hintergrund ihm gerade etwas schickt.
struct ImageWork::Ticket {
    QMutex mutex;
    ImageWork *owner = nullptr;
    bool began = false, ended = false, overdue = false;
};

ImageWork::ImageWork(Lane lane, QObject *parent) : QObject(parent), m_lane(lane)
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, [this] {
        const std::shared_ptr<Ticket> t = std::exchange(m_current, nullptr);
        if (!t) return;
        {
            const QMutexLocker lock(&t->mutex);
            t->owner = nullptr;
            t->overdue = t->began && !t->ended;
            if (t->overdue) ++pool(m_lane).stuck;
        }
        emit timedOut();
    });
}

ImageWork::~ImageWork()
{
    if (!m_current) return;
    const QMutexLocker lock(&m_current->mutex);
    m_current->owner = nullptr;
}

bool ImageWork::allStuck(Lane lane) { return pool(lane).stuck >= threads(lane); }

void ImageWork::leaveIfRunning(int exitCode)
{
    for (const auto l : {Lane::Preview, Lane::Store}) {
        if (pool(l).threads.activeThreadCount() == 0) continue;
        std::fflush(nullptr);
        std::_Exit(exitCode);
    }
}

bool ImageWork::start(Job job, int limitMs)
{
    if (isBusy() || allStuck(m_lane)) return false;
    auto t = m_current = std::make_shared<Ticket>();
    t->owner = this;
    m_timer.start(limitMs);
    pool(m_lane).threads.start([t, lane = m_lane, limitMs, job = std::move(job)]() mutable {
        {
            const QMutexLocker lock(&t->mutex);
            // Niemand wartet mehr darauf. Nur eine Vorschau entfällt dann; ein Bild, das der Mensch einfügte, wird abgelegt.
            if (!t->owner && lane == Lane::Preview) return;
            t->began = true;
            if (t->owner)
                QMetaObject::invokeMethod(t->owner, [self = t->owner, t, limitMs] { if (self->m_current == t) self->m_timer.start(limitMs); }, Qt::QueuedConnection);
        }
        const Report report = job();
        job = nullptr;   // gibt frei, was der Auftrag hielt, bevor der Bericht wartet
        const QMutexLocker lock(&t->mutex);
        t->ended = true;
        if (t->overdue) --pool(lane).stuck;
        if (t->owner) QMetaObject::invokeMethod(t->owner, [self = t->owner, t, report] { self->finish(t, report); }, Qt::QueuedConnection);
    });
    return true;
}

void ImageWork::finish(const std::shared_ptr<Ticket> &t, const Report &report)
{
    if (m_current != t) return;   // die Frist war schneller
    m_timer.stop();
    m_current = nullptr;
    if (report) report();
}

}  // namespace qtmux
