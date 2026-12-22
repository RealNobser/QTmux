#include "ImagePreview.h"

#include "ImageProbe.h"
#include "SafeFileRead.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QImageReader>
#include <QPointer>
#include <QThreadPool>

#include <utility>

namespace qtmux {

ImagePreview::Result ImagePreview::load(const QString &path, const std::atomic_bool *stop)
{
    const auto tr = [](const char *text) { return QCoreApplication::translate("ImagePreview", text); };
    const auto stopped = [stop] { return stop && stop->load(); };
    Result r;
    if (stopped()) return r;
    safefile::Result file = safefile::read(path, imageprobe::kMaxFileBytes);
    if (stopped()) return r;
    if (!file.ok) {
        r.error = tr("Keine Vorschau: Die Datei ist nicht lesbar oder zu groß.");
        return r;
    }
    r.bytes = file.data.size();
    const imageprobe::Info info = imageprobe::probe(file.data);
    r.fullSize = info.size;
    if (!info.ok()) {
        r.error = tr("Keine Vorschau: Das ist kein PNG, JPEG, GIF oder BMP.");
        return r;
    }
    if (!imageprobe::withinLimits(info.size)) {
        r.error = tr("Keine Vorschau: Das Bild ist zu groß.");
        return r;
    }
    QBuffer buffer(&file.data);
    buffer.open(QIODevice::ReadOnly);
    // Das Format steht fest: Sonst probierte Qt nach dem Inhalt auch Formate, die hier niemand geprüft hat.
    QImageReader reader(&buffer, imageprobe::readerName(info.format));
    reader.setAutoDetectImageFormat(false);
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

void ImagePreview::request(const QString &path)
{
    cancel();
    m_next = path;
    startNext();
}

void ImagePreview::startNext()
{
    // Dekodieren lässt sich nicht abbrechen. Darum läuft je Fenster höchstens eines, und dahinter wartet nur
    // der letzte Wunsch: Sonst hielten viele überfahrene Bilder zugleich ihren Speicher.
    if (m_running || m_next.isEmpty()) return;
    m_running = true;
    m_stop = std::make_shared<std::atomic_bool>(false);
    QThreadPool::globalInstance()->start([self = QPointer<ImagePreview>(this), app = QCoreApplication::instance(), stop = m_stop,
                                          path = std::exchange(m_next, {})] {
        const Result r = load(path, stop.get());
        // Zurück über das Anwendungsobjekt: `self` darf nur dort angesehen werden, wo es auch verschwindet.
        QMetaObject::invokeMethod(app, [self, stop, path, r] {
            if (!self) return;
            self->m_running = false;
            self->startNext();
            if (!stop->load()) emit self->ready(path, r);
        }, Qt::QueuedConnection);
    });
}

void ImagePreview::cancel()
{
    m_next.clear();
    if (m_stop) m_stop->store(true);
}

}  // namespace qtmux
