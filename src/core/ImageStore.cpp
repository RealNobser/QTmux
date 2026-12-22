#include "ImageStore.h"

#include <QCoreApplication>
#include <QThread>

#include <utility>

namespace qtmux {

namespace {
QList<ImageStore *> &stores()
{
    Q_ASSERT(!QCoreApplication::instance() || QThread::currentThread() == QCoreApplication::instance()->thread());
    static QList<ImageStore *> all;
    return all;
}
/// Eine Uhr, die nur vorwärts zählt, für „am längsten nicht gezeigt“.
quint64 tick()
{
    static quint64 t = 0;
    return ++t;
}
}  // namespace

ImageStore::ImageStore() { stores() << this; }

ImageStore::~ImageStore()
{
    onGone = nullptr;
    stores().removeOne(this);
}

qint64 ImageStore::bytesInApp()
{
    qint64 n = 0;
    for (const ImageStore *s : std::as_const(stores())) n += s->m_bytes;
    return n;
}

quint32 ImageStore::insert(quint32 id, quint32 number, Picture picture)
{
    const qint64 w = picture.size.width(), h = picture.size.height();
    if (w <= 0 || h <= 0 || w > kMaxBytes || h > kMaxBytes || w * h > kMaxBytes / 4 || picture.rgba.size() != w * h * 4) return 0;
    const qint64 cost = picture.rgba.size();
    // Auch wenn hier alles ginge: Reicht es in der App?
    if (bytesInApp() - m_bytes + cost > kMaxBytesInApp) return 0;
    QList<quint32> gone;
    if (id == 0) {
        while (m_nextId == 0 || m_images.contains(m_nextId)) ++m_nextId;   // endet: höchstens kMaxImages sind belegt
        id = m_nextId++;
    } else if (drop(id)) {
        gone << id;
    }
    while (m_bytes + cost > kMaxBytes || count() >= kMaxImages || bytesInApp() + cost > kMaxBytesInApp) {
        const quint32 old = oldest();
        drop(old);
        gone << old;
    }
    m_bytes += cost;
    const quint64 now = tick();
    m_images.insert(id, Entry{std::move(picture), number, now, now});
    tell(gone);
    return id;
}

ImageStore::Picture ImageStore::show(quint32 id)
{
    const auto it = m_images.find(id);
    if (it == m_images.end()) return {};
    it->shown = tick();
    return it->picture;
}

quint32 ImageStore::idForNumber(quint32 number) const
{
    quint32 id = 0;
    quint64 newest = 0;
    if (number == 0) return 0;
    for (auto it = m_images.cbegin(); it != m_images.cend(); ++it)
        if (it->number == number && it->added > newest) {
            newest = it->added;
            id = it.key();
        }
    return id;
}

quint32 ImageStore::oldest() const
{
    quint32 id = 0;
    quint64 least = 0;
    for (auto it = m_images.cbegin(); it != m_images.cend(); ++it)
        if (!id || it->shown < least) {
            id = it.key();
            least = it->shown;
        }
    return id;
}

bool ImageStore::drop(quint32 id)
{
    const auto it = m_images.find(id);
    if (it == m_images.end()) return false;
    m_bytes -= it->picture.rgba.size();
    m_images.erase(it);
    return true;
}

void ImageStore::tell(const QList<quint32> &gone)
{
    const auto to = onGone;   // eine Kopie: Der Empfänger darf ihn austauschen
    if (to) for (const quint32 id : gone) to(id);
}

void ImageStore::remove(quint32 id)
{
    if (drop(id)) tell({id});
}

void ImageStore::clear()
{
    const QList<quint32> ids = m_images.keys();
    m_images.clear();
    m_bytes = 0;
    tell(ids);
}

}  // namespace qtmux
