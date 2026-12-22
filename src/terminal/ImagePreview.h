#pragma once

#include <QImage>
#include <QObject>
#include <QSize>
#include <QString>

#include <atomic>
#include <memory>

namespace qtmux {

/// Lädt ein lokales Bild klein für die Vorschau (QTMUX-171), neben dem Oberflächen-Thread. Es gilt immer
/// nur der letzte Auftrag; ein überholter meldet nichts mehr.
///
/// 🔑 Der Pfad stammt aus fremder Ausgabe: gelesen wird nur über `safefile::read` (gewöhnliche Datei,
/// begrenzt), dekodiert nur, was `imageprobe` als Bild in erlaubten Maßen erkennt, und mit einer Grenze
/// für den Speicher. Nie ein Netzpfad, nie eine Webadresse; das prüft der Aufrufer.
class ImagePreview : public QObject {
    Q_OBJECT
public:
    /// Kante, in die das Bild eingepasst wird, in Bildpunkten des Bildschirms.
    static constexpr QSize kBox{960, 720};

    struct Result {
        QImage image;      ///< leer, wenn es keine Vorschau gibt
        QSize fullSize;    ///< Maße der Datei, so gedreht wie angezeigt
        qint64 bytes = 0;
        QString error;     ///< Satz für den Menschen; leer bei Erfolg
    };

    explicit ImagePreview(QObject *parent = nullptr) : QObject(parent) {}
    ~ImagePreview() override { cancel(); }

    void request(const QString &path);
    void cancel();
    /// Der Kern davon, ohne Thread.
    static Result load(const QString &path, const std::atomic_bool *stop = nullptr);

signals:
    void ready(const QString &path, const qtmux::ImagePreview::Result &result);

private:
    void startNext();
    bool m_running = false;
    QString m_next;
    std::shared_ptr<std::atomic_bool> m_stop;
};

}  // namespace qtmux
