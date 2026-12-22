#include "ImagePreview.h"

#include "ImageProbe.h"
#include "LocalVolume.h"
#include "SafeFileRead.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QFileInfo>
#include <QImageReader>
#include <QTimer>

#include <utility>

namespace qtmux {

ImagePreview::ImagePreview(QObject *parent)
    : QObject(parent), m_loader([](const QString &path, const std::atomic_bool &stop) { return load(path, stop); })
{
    connect(&m_work, &ImageWork::timedOut, this, [this] {
        m_stop->store(true);   // kommt er doch noch voran, hört er an der nächsten Stelle auf
        Result r;
        r.error = QCoreApplication::translate("ImagePreview", "Keine Vorschau: Das Laden dauert zu lange.");
        arrived(r);
    });
}

ImagePreview::Result ImagePreview::load(const QString &path, const std::atomic_bool &stop, bool (*isLocal)(const QString &))
{
    const auto tr = [](const char *text) { return QCoreApplication::translate("ImagePreview", text); };
    Result r;
    const auto stopped = [&] { return r.aborted = stop.load(); };
    if (stopped()) return r;
    // Der aufgelöste Pfad: Ein Link hier kann auf ein Netzlaufwerk zeigen.
    const QString real = QFileInfo(path).canonicalFilePath();
    if (!real.isEmpty() && !(isLocal ? isLocal : localvolume::holds)(real)) {
        r.error = tr("Keine Vorschau: Die Datei liegt nicht auf diesem Rechner.");
        return r;
    }
    if (stopped()) return r;
    if (localvolume::needsDownload(real)) {
        r.error = tr("Keine Vorschau: Die Datei liegt nur in der Cloud und würde erst geladen.");
        return r;
    }
    safefile::Result file = safefile::read(real, imageprobe::kMaxFileBytes);
    if (stopped()) return r;
    if (!file.ok) {
        r.error = tr("Keine Vorschau: Die Datei ist nicht lesbar oder zu groß.");
        return r;
    }
    return decode(file.data, stop);
}

ImagePreview::Result ImagePreview::decode(const QByteArray &data, const std::atomic_bool &stop)
{
    const auto tr = [](const char *text) { return QCoreApplication::translate("ImagePreview", text); };
    Result r;
    if ((r.aborted = stop.load())) return r;
    r.bytes = data.size();
    const imageprobe::Info info = imageprobe::probe(data);
    r.fullSize = info.size;
    if (!info.ok()) {
        r.error = tr("Keine Vorschau: Das ist kein PNG, JPEG, GIF oder BMP.");
        return r;
    }
    if (!imageprobe::affordable(info)) {
        r.error = tr("Keine Vorschau: Das Bild ist zu groß.");
        return r;
    }
    QBuffer buffer;
    buffer.setData(data);
    buffer.open(QIODevice::ReadOnly);
    // Das Format steht fest: Sonst probierte Qt nach dem Inhalt auch Formate, die hier niemand geprüft hat.
    QImageReader reader(&buffer, imageprobe::readerName(info.format));
    reader.setAutoDetectImageFormat(false);
    // Eine Speichergrenze je Leser kennt Qt nicht: `setAllocationLimit` gilt für den ganzen Prozess, und die
    // Umgebung (`QT_IMAGEIO_MAXALLOC`) geht ihr vor. Darum die eigene Rechnung oben, vor dem ersten Byte.
    reader.setAutoTransform(true);
    if (info.size.width() > kBox.width() || info.size.height() > kBox.height())
        reader.setScaledSize(info.size.scaled(kBox, Qt::KeepAspectRatio).expandedTo({1, 1}));
    r.image = reader.read();
    if (r.image.isNull()) {
        r.error = tr("Keine Vorschau: Das Bild lässt sich nicht lesen.");
        return r;
    }
    // Hochkant aufgenommene Fotos dreht erst das Lesen; die Maße sollen zum Gezeigten passen.
    if (reader.transformation() & QImageIOHandler::TransformationRotate90) r.fullSize.transpose();
    return r;
}

void ImagePreview::requestData(const QString &name, const QByteArray &data)
{
    cancel();
    m_data = data;
    m_wanted = name;
    if (m_running.isEmpty()) start();
}

void ImagePreview::request(const QString &path)
{
    m_wanted = path;
    m_data.reset();
    if (m_running.isEmpty()) start();
    else m_stop->store(m_running != path);   // läuft genau das schon, wird es nicht ein zweites Mal geladen
}

void ImagePreview::cancel()
{
    m_wanted.clear();
    m_data.reset();
    if (m_stop) m_stop->store(true);
}

void ImagePreview::start()
{
    // Dekodieren lässt sich nicht abbrechen. Darum läuft je Pane höchstens eines, und dahinter wartet nur der
    // letzte Wunsch: Sonst hielten viele überfahrene Bilder zugleich ihren Speicher.
    m_running = m_wanted;
    m_stop = std::make_shared<std::atomic_bool>(false);
    Loader load = m_loader;
    // Auch leere Bytes sind Bytes: Eine leere Datei drüben darf nie die gleichnamige hier zeigen.
    if (const auto data = std::exchange(m_data, std::nullopt))
        load = [data = *data](const QString &, const std::atomic_bool &stop) { return decode(data, stop); };
    const bool taken = m_work.start([this, stop = m_stop, path = m_running, load]() -> ImageWork::Report {
        // `this` erst wieder im Bericht: Den gibt es nur, solange es dieses Objekt gibt.
        return [this, r = load(path, *stop)] { arrived(r); };
    }, m_limitMs);
    if (taken) return;
    Result r;
    r.error = QCoreApplication::translate("ImagePreview", "Keine Vorschau: Frühere Bilder hängen noch, vielleicht an einem Laufwerk, das nicht antwortet.");
    QTimer::singleShot(0, this, [this, r] { arrived(r); });
}

void ImagePreview::arrived(const Result &r)
{
    if (m_running.isEmpty()) return;
    const QString path = std::exchange(m_running, {});
    if (m_wanted == path && !r.aborted) {
        m_wanted.clear();
        emit ready(path, r);
    } else if (!m_wanted.isEmpty()) {
        start();
    }
}

}  // namespace qtmux
