#pragma once

#include <QByteArray>
#include <QSize>
#include <QString>

namespace qtmux::imageprobe {

// Was für ein Bild ist das, und wie groß? Aus den ersten Bytes, ohne es zu dekodieren (QTMUX-171):
// Eine kleine Datei kann ein riesiges Bild behaupten, und das soll niemand erst auspacken.
//
// 🔑 Nur Formate mit eigener Prüfung hier: PNG, JPEG, GIF, BMP. SVG fehlt absichtlich, es kann auf
// andere Dateien verweisen.

enum class Format { None, Png, Jpeg, Gif, Bmp };

struct Info {
    Format format = Format::None;
    QSize size;   ///< wie im Kopf; leer, wenn er kaputt oder abgeschnitten ist
    bool ok() const { return format != Format::None && !size.isEmpty(); }
};
Info probe(const QByteArray &data);
/// Name des Formats für `QImageReader`.
QByteArray readerName(Format f);

/// Sieht der Name nach einem dieser Bilder aus? Billig, ohne die Datei anzufassen.
bool looksLikeImage(const QString &path);

inline constexpr qint64 kMaxFileBytes = 32 * 1024 * 1024;
inline constexpr int kMaxSide = 16384;
inline constexpr qint64 kMaxPixels = 64 * 1000 * 1000;
/// Darf es dekodiert werden?
bool withinLimits(const QSize &size);

}  // namespace qtmux::imageprobe
