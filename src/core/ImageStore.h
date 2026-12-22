#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QSize>

#include <functional>

namespace qtmux {

/// Dekodierte Bilder einer Sitzung (QTMUX-171), Punkte als RGBA mit eingerechneter Deckkraft, je vier Bytes.
///
/// 🔑 Eine Kennung gilt nur hier: Jede Sitzung hat ihren eigenen Speicher, und wer nach einer fremden oder unbekannten fragt,
/// bekommt nichts. Die Grenze für die ganze App zählt dagegen über alle Sitzungen; reicht sie nicht, geht überall das
/// am längsten nicht gezeigte Bild.
///
/// Nur im Oberflächen-Thread.
class ImageStore {
public:
    static constexpr qint64 kMaxBytes = 64 * 1024 * 1024;
    static constexpr int kMaxImages = 256;
    static constexpr qint64 kMaxBytesInApp = 256 * 1024 * 1024;

    struct Picture { QSize size; QByteArray rgba; };

    ImageStore();
    ~ImageStore();
    ImageStore(const ImageStore &) = delete;
    ImageStore &operator=(const ImageStore &) = delete;

    /// Nimmt ein Bild auf und ersetzt eines mit derselben Kennung. `id == 0`: vergibt eine freie. `number` ist die Nummer, unter der
    /// das Programm es später sucht. Liefert die Kennung, 0, wenn es nicht passt oder die Punkte nicht zu den Maßen passen.
    quint32 insert(quint32 id, quint32 number, Picture picture);
    /// Zum Zeigen; zählt als gezeigt. Null, wenn es das Bild hier nicht gibt.
    const Picture *show(quint32 id);
    bool contains(quint32 id) const { return m_images.contains(id); }
    /// Das jüngste Bild mit dieser Nummer; 0, wenn keines.
    quint32 idForNumber(quint32 number) const;
    void remove(quint32 id);
    void clear();
    qint64 bytes() const { return m_bytes; }
    int count() const { return int(m_images.size()); }
    static qint64 bytesInApp();

    /// Wird gerufen, wenn ein Bild verdrängt wurde oder ging. Darf den Speicher nicht verändern.
    std::function<void(quint32 id)> onGone;

private:
    struct Entry { Picture picture; quint32 number = 0; quint64 added = 0, shown = 0; };
    void drop(quint32 id);
    /// Kennung des am längsten nicht gezeigten Bildes, `except` ausgenommen; 0 = keines.
    quint32 oldest(quint32 except, quint64 *shown = nullptr) const;

    QHash<quint32, Entry> m_images;
    qint64 m_bytes = 0;
    quint32 m_nextId = 0x80000000;   // eigene Kennungen oben: Programme zählen von unten
};

}  // namespace qtmux
