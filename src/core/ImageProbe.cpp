#include "ImageProbe.h"

#include <QtEndian>

#include <cstdlib>
#include <limits>

namespace qtmux::imageprobe {

namespace {

const uchar *at(const QByteArray &d, qsizetype pos) { return reinterpret_cast<const uchar *>(d.constData()) + pos; }

/// Größe aus dem Bildkopf (SOF). Davor stehen beliebig viele Abschnitte, jeder mit seiner Länge.
QSize jpegSize(const QByteArray &d)
{
    qsizetype i = 2;
    while (i + 4 <= d.size()) {
        if (*at(d, i) != 0xFF) return {};
        const uchar kind = *at(d, i + 1);
        if (kind == 0xFF) { ++i; continue; }                                    // Füllbyte
        if (kind == 0x01 || (kind >= 0xD0 && kind <= 0xD7)) { i += 2; continue; }   // ohne Länge
        if (kind == 0xD9 || kind == 0xDA) return {};                            // Bilddaten ohne Kopf davor
        const int length = qFromBigEndian<quint16>(at(d, i + 2));
        if (length < 2) return {};
        const bool frame = kind >= 0xC0 && kind <= 0xCF && kind != 0xC4 && kind != 0xC8 && kind != 0xCC;
        if (frame) {
            if (length < 8 || i + 9 > d.size()) return {};
            return {qFromBigEndian<quint16>(at(d, i + 7)), qFromBigEndian<quint16>(at(d, i + 5))};
        }
        i += 2 + length;
    }
    return {};
}

QSize bigEndianSize(const QByteArray &d, qsizetype pos)
{
    const quint32 w = qFromBigEndian<quint32>(at(d, pos)), h = qFromBigEndian<quint32>(at(d, pos + 4));
    return w > 0x7FFFFFFF || h > 0x7FFFFFFF ? QSize() : QSize(int(w), int(h));
}

}  // namespace

Info probe(const QByteArray &d)
{
    if (d.startsWith(QByteArrayView("\x89PNG\r\n\x1a\n", 8)))
        return {Format::Png, d.size() >= 24 && d.mid(12, 4) == "IHDR" ? bigEndianSize(d, 16) : QSize()};
    if (d.startsWith("\xFF\xD8\xFF")) return {Format::Jpeg, jpegSize(d)};
    if (d.startsWith("GIF87a") || d.startsWith("GIF89a"))
        return {Format::Gif, d.size() >= 10 ? QSize(qFromLittleEndian<quint16>(at(d, 6)), qFromLittleEndian<quint16>(at(d, 8))) : QSize()};
    if (d.startsWith("BM") && d.size() >= 26 && qFromLittleEndian<quint32>(at(d, 14)) >= 40) {
        const qint32 w = qFromLittleEndian<qint32>(at(d, 18)), h = qFromLittleEndian<qint32>(at(d, 22));
        // Eine negative Höhe heißt „von oben nach unten“. Der kleinste Wert hat kein Gegenstück.
        return {Format::Bmp, w <= 0 || h == std::numeric_limits<qint32>::min() ? QSize() : QSize(w, std::abs(h))};
    }
    return {};
}

QByteArray readerName(Format f)
{
    switch (f) {
    case Format::Png: return "png";
    case Format::Jpeg: return "jpeg";
    case Format::Gif: return "gif";
    case Format::Bmp: return "bmp";
    case Format::None: break;
    }
    return {};
}

bool looksLikeImage(const QString &path)
{
    for (const char *ext : {".png", ".jpg", ".jpeg", ".gif", ".bmp"})
        if (path.endsWith(QLatin1String(ext), Qt::CaseInsensitive)) return true;
    return false;
}

bool withinLimits(const QSize &s)
{
    return !s.isEmpty() && s.width() <= kMaxSide && s.height() <= kMaxSide && qint64(s.width()) * s.height() <= kMaxPixels;
}

}  // namespace qtmux::imageprobe
