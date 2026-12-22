#include "StoredImage.h"

#include "ImagePreview.h"

#include <QBuffer>
#include <QImageWriter>
#include <QMutex>

#include <memory>

namespace qtmux {

QByteArray StoredImage::toPng(const QImage &image)
{
    QByteArray png;
    QBuffer buffer(&png);
    QImageWriter writer(&buffer, "png");
    writer.setQuality(85);   // schwach gepackt: Der Mensch wartet, die Datei lebt eine Woche
    if (!writer.write(image)) png.clear();
    return png;
}

void StoredImage::start(StoredImage *receiver, const QImage &image, const QString &dir)
{
    struct Line { QMutex mutex; StoredImage *self; };
    auto line = std::make_shared<Line>();
    line->self = receiver;
    connect(receiver, &QObject::destroyed, receiver, [line] {
        const QMutexLocker lock(&line->mutex);
        line->self = nullptr;
    });
    imagework::run([line, image, dir] {
        const pastedimages::Result r = pastedimages::store(dir, toPng(image));
        const QMutexLocker lock(&line->mutex);
        if (line->self) QMetaObject::invokeMethod(line->self, [self = line->self, r] { emit self->done(r); }, Qt::QueuedConnection);
    });
}

}  // namespace qtmux
