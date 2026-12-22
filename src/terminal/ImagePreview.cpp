#include "ImagePreview.h"

#include "ImageProbe.h"
#include "LocalVolume.h"
#include "SafeFileRead.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QFileInfo>
#include <QImageReader>
#include <QMutex>
#include <QThreadPool>

#include <utility>

namespace qtmux {

void imagework::run(std::function<void()> job)
{
    // Nie abgebaut: Der Abbau eines Vorrats wartet auf seine Fäden, ohne Grenze.
    static QThreadPool *pool = [] {
        auto *p = new QThreadPool;
        p->setMaxThreadCount(2);
        return p;
    }();
    static const bool registered = [] {
        qAddPostRoutine([] { pool->clear(); pool->waitForDone(kQuitWaitMs); });
        return true;
    }();
    Q_UNUSED(registered)
    pool->start(std::move(job));
}

struct ImagePreview::Line {
    QMutex mutex;
    ImagePreview *self = nullptr;
};

ImagePreview::ImagePreview(QObject *parent)
    : QObject(parent), m_line(std::make_shared<Line>()),
      m_loader([](const QString &path, const std::atomic_bool &stop) { return load(path, stop); })
{
    m_line->self = this;
    m_timeout.setSingleShot(true);
    m_timeout.setInterval(kTimeoutMs);
    connect(&m_timeout, &QTimer::timeout, this, [this] {
        m_stop->store(true);
        Result r;
        r.error = QCoreApplication::translate("ImagePreview", "Keine Vorschau: Das Laden dauert zu lange.");
        arrived(m_job, r);
    });
}

ImagePreview::~ImagePreview()
{
    cancel();
    const QMutexLocker lock(&m_line->mutex);
    m_line->self = nullptr;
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
    safefile::Result file = safefile::read(real, imageprobe::kMaxFileBytes);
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
    if (!imageprobe::affordable(info)) {
        r.error = tr("Keine Vorschau: Das Bild ist zu groß.");
        return r;
    }
    QBuffer buffer(&file.data);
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

void ImagePreview::request(const QString &path)
{
    m_wanted = path;
    if (m_running.isEmpty()) start();
    else m_stop->store(m_running != path);   // läuft genau das schon, wird es nicht ein zweites Mal geladen
}

void ImagePreview::cancel()
{
    m_wanted.clear();
    if (m_stop) m_stop->store(true);
}

void ImagePreview::start()
{
    // Dekodieren lässt sich nicht abbrechen. Darum läuft je Pane höchstens eines, und dahinter wartet nur der
    // letzte Wunsch: Sonst hielten viele überfahrene Bilder zugleich ihren Speicher.
    m_running = m_wanted;
    m_stop = std::make_shared<std::atomic_bool>(false);
    m_timeout.start();
    imagework::run([line = m_line, stop = m_stop, path = m_running, job = ++m_job, load = m_loader] {
        const Result r = load(path, *stop);
        const QMutexLocker lock(&line->mutex);
        if (line->self)
            QMetaObject::invokeMethod(line->self, [self = line->self, job, r] { self->arrived(job, r); }, Qt::QueuedConnection);
    });
}

void ImagePreview::arrived(quint64 job, const Result &r)
{
    if (job != m_job || m_running.isEmpty()) return;   // zu spät, die Zeitgrenze war schneller
    m_timeout.stop();
    const QString path = std::exchange(m_running, {});
    if (m_wanted == path && !r.aborted) {
        m_wanted.clear();
        emit ready(path, r);
    } else if (!m_wanted.isEmpty()) {
        start();
    }
}

}  // namespace qtmux
