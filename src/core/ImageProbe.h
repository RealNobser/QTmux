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
    int decodeBytesPerPixel = 0;   ///< so viel Speicher braucht das Dekodieren höchstens je Punkt (gemessen)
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
/// Speicher für eine Vorschau, ohne die Datei selbst. 🔑 Je Format gerechnet, weil der Bedarf auseinanderliegt. Gemessen
/// (Qt 6.10.3, macOS, 64 Mio. Punkte), in Bytes je Punkt: PNG 8,1, mit 16 Bit je Kanal 16,2 · JPEG 0,1, progressiv
/// 6,1, mit vier Farben 8,1 · GIF 4,1 · BMP 4,1, mit Farbtabelle 6,1. Gerechnet wird mit dem nächsten vollen Byte
/// darüber. Die Grenze, die Qt selbst setzt, sieht davon nur das einzelne Bild, nicht die zweite Kopie beim
/// Verkleinern und nicht den Puffer der JPEG-Bibliothek.
inline constexpr qint64 kMaxDecodeBytes = 256 * 1024 * 1024;
/// Passen die Maße?
bool withinLimits(const QSize &size);
/// Darf es dekodiert werden, nach Maßen und Speicherbedarf?
bool affordable(const Info &info);

}  // namespace qtmux::imageprobe
