#include "ImageWork.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QList>
#include <QMutex>
#include <QScopeGuard>
#include <QThreadPool>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <utility>

namespace qtmux {

namespace {

/// Seit wann ein Auftrag läuft und wie lange er darf. Unabhängig vom Auftraggeber: Auch ein Auftrag, dessen Pane
/// verschwand, hält seinen Faden.
struct Running { QElapsedTimer since; int limitMs = 0; };

struct Pool {
    QThreadPool threads;
    QMutex mutex;
    QList<std::shared_ptr<Running>> running;
    std::atomic_int kept = 0;   // eingereiht oder in Arbeit, und beim Beenden zu Ende zu bringen
    int overdue()
    {
        const QMutexLocker lock(&mutex);
        return int(std::count_if(running.cbegin(), running.cend(), [](const auto &r) { return r->since.elapsed() >= r->limitMs; }));
    }
};

/// Nie abgebaut: Der Abbau eines Vorrats wartet auf seine Fäden, ohne Grenze.
Pool &pool(ImageWork::Lane lane)
{
    static Pool *pools[std::size(ImageWork::kLanes)] = {};
    static const bool once = [] {
        for (const auto l : ImageWork::kLanes) {
            pools[int(l)] = new Pool;
            pools[int(l)]->threads.setMaxThreadCount(ImageWork::threads(l));
        }
        qAddPostRoutine([] {
            for (const auto l : {ImageWork::Lane::Preview, ImageWork::Lane::Output}) pools[int(l)]->threads.clear();
            for (const auto l : {ImageWork::Lane::Store, ImageWork::Lane::Preview, ImageWork::Lane::Output}) {
                // Auf einen, der seine Frist schon hinter sich hat, wartet niemand mehr.
                QElapsedTimer t;
                t.start();
                while (!pools[int(l)]->threads.waitForDone(50) && t.elapsed() < ImageWork::quitWaitMs(l) && !ImageWork::allStuck(l) && pools[int(l)]->kept > 0) { }
            }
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
    bool began = false, dropped = false;
    Job job;   // bis er beginnt; entfällt er vorher, gehen auch die Daten, die er hielt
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
            t->dropped = !t->began;
            if (t->dropped) t->job = nullptr;
        }
        emit timedOut();
    });
}

ImageWork::~ImageWork()
{
    if (!m_current) return;
    const QMutexLocker lock(&m_current->mutex);
    m_current->owner = nullptr;
    if (!m_current->began && m_lane != Lane::Store) m_current->job = nullptr;
}

bool ImageWork::allStuck(Lane lane) { return pool(lane).overdue() >= threads(lane); }

void ImageWork::leaveIfRunning(int exitCode)
{
    for (const auto l : kLanes) {
        if (pool(l).threads.activeThreadCount() == 0) continue;
        std::fflush(nullptr);
        std::_Exit(exitCode);
    }
}

bool ImageWork::start(Job job, int limitMs, bool keep)
{
    if (!job || isBusy() || allStuck(m_lane)) return false;
    auto t = m_current = std::make_shared<Ticket>();
    t->owner = this;
    t->job = std::move(job);
    m_timer.start(limitMs);
    if (keep) ++pool(m_lane).kept;
    pool(m_lane).threads.start([t, lane = m_lane, limitMs, keep] {
        Job job;
        const auto over = qScopeGuard([lane, keep] { if (keep) --pool(lane).kept; });
        {
            const QMutexLocker lock(&t->mutex);
            // Die Frist lief ab, bevor er an der Reihe war: Dem Menschen ist schon gesagt, dass nichts daraus wurde. Verschwand
            // nur das Pane, entfällt eine Vorschau; ein eingefügtes Bild wird trotzdem abgelegt.
            if (t->dropped || (!t->owner && lane != Lane::Store)) return;
            t->began = true;
            job = std::exchange(t->job, nullptr);
            if (t->owner)
                QMetaObject::invokeMethod(t->owner, [self = t->owner, t, limitMs] { if (self->m_current == t) self->m_timer.start(limitMs); }, Qt::QueuedConnection);
        }
        const auto run = std::make_shared<Running>();
        run->limitMs = limitMs;
        run->since.start();
        {
            const QMutexLocker lock(&pool(lane).mutex);
            pool(lane).running << run;
        }
        const Report report = job();
        {
            const QMutexLocker lock(&pool(lane).mutex);
            pool(lane).running.removeOne(run);
        }
        job = nullptr;   // gibt frei, was der Auftrag hielt, bevor der Bericht wartet
        const QMutexLocker lock(&t->mutex);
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
