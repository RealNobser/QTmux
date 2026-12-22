#include "StoredImage.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QImageWriter>

namespace qtmux {

namespace {

/// Nimmt höchstens `limit` Bytes und meldet dann einen Fehler: Der Packer hört auf, statt weiterzurechnen.
class LimitedBuffer final : public QBuffer {
public:
    explicit LimitedBuffer(qint64 limit) : m_limit(limit) {}
    bool full = false;

protected:
    qint64 writeData(const char *data, qint64 n) override
    {
        if (full || pos() + n > m_limit) {
            full = true;
            return -1;
        }
        return QBuffer::writeData(data, n);
    }

private:
    qint64 m_limit;
};

QString tr(const char *text) { return QCoreApplication::translate("StoredImage", text); }

}  // namespace

StoredImage::StoredImage(QObject *parent)
    : QObject(parent), m_storer([](const QString &dir, const QByteArray &png) { return pastedimages::store(dir, png); })
{
    connect(&m_work, &ImageWork::timedOut, this, [this] {
        emit done({{}, tr("Das Bild ließ sich nicht rechtzeitig ablegen; es wurde nichts eingefügt.")});
    });
}

QByteArray StoredImage::toPng(const QImage &image, qint64 limit, bool *tooBig)
{
    LimitedBuffer buffer(limit);
    buffer.open(QIODevice::WriteOnly);
    QImageWriter writer(&buffer, "png");
    writer.setQuality(85);   // schwach gepackt: Der Mensch wartet, die Datei lebt eine Woche
    const bool ok = writer.write(image) && !buffer.full;
    *tooBig = buffer.full;
    return ok ? buffer.data() : QByteArray();
}

void StoredImage::start(const QImage &image, const QString &dir)
{
    const bool taken = m_work.start([this, image = QImage(image), dir, store = m_storer]() mutable -> ImageWork::Report {
        bool tooBig = false;
        const QByteArray png = toPng(image, pastedimages::kMaxImageBytes, &tooBig);
        image = {};   // ab hier zählt nur noch das PNG
        const pastedimages::Result r = tooBig ? pastedimages::Result{{}, tr("Das Bild ist zu groß (erlaubt sind %1 MB als PNG).").arg(pastedimages::kMaxImageBytes / 1048576)}
                                              : store(dir, png);
        return [this, r] { emit done(r); };
    }, m_limitMs);
    if (!taken) failLater(tr("Ein früheres Bild wird noch abgelegt und hängt; es wurde nichts eingefügt."));
}

void StoredImage::pack(const QImage &image, qint64 limit)
{
    const bool taken = m_work.start([this, image, limit]() -> ImageWork::Report {
        bool tooBig = false;
        const QByteArray png = toPng(image, limit, &tooBig);
        if (!png.isEmpty()) return [this, png] { emit packed(png); };
        const QString why = tooBig ? tr("Das Bild ist zu groß (erlaubt sind %1 MB als PNG).").arg(limit / 1048576) : tr("Das Bild ließ sich nicht packen.");
        return [this, why] { emit done({{}, why}); };
    }, m_limitMs, false);   // für eine Verbindung, die mit QTmux endet
    if (!taken) failLater(tr("Ein früheres Bild wird noch abgelegt und hängt; es wurde nichts eingefügt."));
}

void StoredImage::failLater(const QString &error)
{
    QMetaObject::invokeMethod(this, [this, error] { emit done({{}, error}); }, Qt::QueuedConnection);
}

}  // namespace qtmux
