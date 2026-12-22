#include "ImageProbe.h"

#include <QtEndian>

#include <cstdlib>
#include <limits>

namespace qtmux::imageprobe {

namespace {

const uchar *at(const QByteArray &d, qsizetype pos) { return reinterpret_cast<const uchar *>(d.constData()) + pos; }

/// Größe aus dem Bildkopf (SOF). Davor stehen beliebig viele Abschnitte, jeder mit seiner Länge. Danach bis zum
/// ersten Durchgang (SOS): Enthält er nicht gleich alle Farben, puffert die Bibliothek das ganze Bild.
Info jpegInfo(const QByteArray &d)
{
    Info info{Format::Jpeg, {}, 0};
    int components = 0;
    bool sequential = false;
    qsizetype i = 2;
    while (i + 4 <= d.size()) {
        if (*at(d, i) != 0xFF) return info;
        const uchar kind = *at(d, i + 1);
        if (kind == 0xFF) { ++i; continue; }                                    // Füllbyte
        if (kind == 0x01 || (kind >= 0xD0 && kind <= 0xD7)) { i += 2; continue; }   // ohne Länge
        if (kind == 0xD9) return info;
        const int length = qFromBigEndian<quint16>(at(d, i + 2));
        if (length < 2) return info;
        if (kind == 0xDA) {
            if (sequential && i + 5 <= d.size() && *at(d, i + 4) == components) info.decodeBytesPerPixel = 1;
            return info;
        }
        const bool frame = kind >= 0xC0 && kind <= 0xCF && kind != 0xC4 && kind != 0xC8 && kind != 0xCC;
        if (frame) {
            if (length < 8 || i + 10 > d.size()) return info;
            info.size = {qFromBigEndian<quint16>(at(d, i + 7)), qFromBigEndian<quint16>(at(d, i + 5))};
            components = *at(d, i + 9);
            info.decodeBytesPerPixel = components > 3 ? 9 : 7;   // der günstige Fall muss sich unten erst zeigen
            sequential = kind == 0xC0 || kind == 0xC1;
        }
        i += 2 + length;
    }
    return info;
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
        return {Format::Png, d.size() >= 25 && d.mid(12, 4) == "IHDR" ? bigEndianSize(d, 16) : QSize(),
                d.size() >= 25 && *at(d, 24) > 8 ? 17 : 9};
    if (d.startsWith("\xFF\xD8\xFF")) return jpegInfo(d);
    if (d.startsWith("GIF87a") || d.startsWith("GIF89a"))
        return {Format::Gif, d.size() >= 10 ? QSize(qFromLittleEndian<quint16>(at(d, 6)), qFromLittleEndian<quint16>(at(d, 8))) : QSize(), 5};
    if (d.startsWith("BM") && d.size() >= 30 && qFromLittleEndian<quint32>(at(d, 14)) >= 40) {
        const qint32 w = qFromLittleEndian<qint32>(at(d, 18)), h = qFromLittleEndian<qint32>(at(d, 22));
        // Eine negative Höhe heißt „von oben nach unten“. Der kleinste Wert hat kein Gegenstück.
        return {Format::Bmp, w <= 0 || h == std::numeric_limits<qint32>::min() ? QSize() : QSize(w, std::abs(h)), qFromLittleEndian<quint16>(at(d, 28)) <= 8 ? 7 : 5};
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

bool affordable(const Info &i)
{
    return i.ok() && withinLimits(i.size) && i.decodeBytesPerPixel > 0
        && qint64(i.size.width()) * i.size.height() * i.decodeBytesPerPixel <= kMaxDecodeBytes;
}

}  // namespace qtmux::imageprobe
