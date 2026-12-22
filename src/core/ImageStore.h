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
/// bekommt nichts. Keine Sitzung verdrängt Bilder einer anderen: Platz schafft jede nur bei sich, zuerst das am längsten nicht
/// gezeigte. Reicht die Grenze für die ganze App dann nicht, wird abgelehnt. Eine Sitzung füllt davon höchstens ein Viertel.
///
/// Nur im Oberflächen-Thread (wird geprüft).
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

    /// Nimmt ein Bild auf und ersetzt eines mit derselben Kennung; passt das neue nicht, bleibt das alte. `id == 0`: vergibt
    /// eine freie. `number` ist die Nummer, unter der das Programm es später sucht. Liefert die Kennung, 0, wenn es nicht passt oder die Punkte nicht zu den Maßen passen.
    quint32 insert(quint32 id, quint32 number, Picture picture);
    /// Zum Zeigen; zählt als gezeigt. Leer, wenn es das Bild hier nicht gibt. Die Punkte sind geteilt, nicht kopiert, und bleiben
    /// gültig, auch wenn das Bild danach geht. Bis dahin zählen sie dann in keiner Grenze: Wer zeichnet, hält sie nur fürs Zeichnen.
    Picture show(quint32 id);
    bool contains(quint32 id) const { return m_images.contains(id); }
    /// Das jüngste Bild mit dieser Nummer; 0, wenn keines.
    quint32 idForNumber(quint32 number) const;
    void remove(quint32 id);
    void clear();
    qint64 bytes() const { return m_bytes; }
    int count() const { return int(m_images.size()); }
    static qint64 bytesInApp();

    /// Wird gerufen, wenn ein Bild verdrängt, ersetzt oder entfernt ist. In diesem Moment gibt es unter der Kennung keines; ein
    /// neues mit derselben kommt erst danach hinein. Den Speicher dabei zu füllen, kann das neue Bild kosten.
    std::function<void(quint32 id)> onGone;

private:
    struct Entry { Picture picture; quint32 number = 0; quint64 added = 0, shown = 0; };
    bool drop(quint32 id);
    /// Kennung des am längsten nicht gezeigten Bildes; 0 = keines.
    quint32 oldest() const;
    void tell(const QList<quint32> &gone);
    bool hasRoom(qint64 cost) const { return m_bytes + cost <= kMaxBytes && count() < kMaxImages && bytesInApp() + cost <= kMaxBytesInApp; }

    QHash<quint32, Entry> m_images;
    qint64 m_bytes = 0;
    quint32 m_nextId = 0x80000000;   // eigene Kennungen oben: Programme zählen von unten
};

}  // namespace qtmux
