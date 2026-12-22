#include "ImageStore.h"

#include <utility>

namespace qtmux {

namespace {
QList<ImageStore *> &stores()
{
    static QList<ImageStore *> all;
    return all;
}
/// Eine Uhr, die nur vorwärts zählt, gemeinsam für alle: So lässt sich „am längsten nicht gezeigt“ auch über Sitzungen vergleichen.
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
    if (id == 0) {
        while (m_nextId == 0 || m_images.contains(m_nextId)) ++m_nextId;   // endet: höchstens kMaxImages sind belegt
        id = m_nextId++;
    } else {
        drop(id);
    }
    // Erst in dieser Sitzung Platz schaffen, dann in der App; das neue Bild ist dabei noch nicht drin.
    while (m_bytes + cost > kMaxBytes || count() >= kMaxImages) drop(oldest(0));
    while (bytesInApp() + cost > kMaxBytesInApp) {
        ImageStore *from = nullptr;
        quint64 least = 0;
        for (ImageStore *s : std::as_const(stores())) {
            quint64 shown = 0;
            if (s->oldest(0, &shown) && (!from || shown < least)) {
                from = s;
                least = shown;
            }
        }
        if (!from) return 0;
        from->drop(from->oldest(0));
    }
    m_bytes += cost;
    const quint64 now = tick();
    m_images.insert(id, Entry{std::move(picture), number, now, now});
    return id;
}

const ImageStore::Picture *ImageStore::show(quint32 id)
{
    const auto it = m_images.find(id);
    if (it == m_images.end()) return nullptr;
    it->shown = tick();
    return &it->picture;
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

quint32 ImageStore::oldest(quint32 except, quint64 *shown) const
{
    quint32 id = 0;
    quint64 least = 0;
    for (auto it = m_images.cbegin(); it != m_images.cend(); ++it)
        if (it.key() != except && (!id || it->shown < least)) {
            id = it.key();
            least = it->shown;
        }
    if (shown) *shown = least;
    return id;
}

void ImageStore::drop(quint32 id)
{
    const auto it = m_images.find(id);
    if (it == m_images.end()) return;
    m_bytes -= it->picture.rgba.size();
    m_images.erase(it);
    if (onGone) onGone(id);
}

void ImageStore::remove(quint32 id) { drop(id); }

void ImageStore::clear()
{
    const QList<quint32> ids = m_images.keys();
    for (const quint32 id : ids) drop(id);
}

}  // namespace qtmux
