#pragma once

#include "ImageWork.h"

#include <QImage>
#include <QObject>
#include <QSize>
#include <QString>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>

namespace qtmux {

/// Lädt ein lokales Bild klein für die Vorschau (QTMUX-171), neben dem Oberflächen-Thread. Es gilt immer
/// nur der letzte Auftrag; ein überholter meldet nichts mehr.
///
/// 🔑 Der Pfad stammt aus fremder Ausgabe: gelesen wird nur von einem Dateisystem dieses Rechners, nur über
/// `safefile::read` (gewöhnliche Datei, begrenzt), und dekodiert nur, was `imageprobe` nach Format, Maßen und
/// Speicherbedarf zulässt. All das geschieht im Hintergrund, auch das Nachsehen, ob es die Datei gibt.
class ImagePreview : public QObject {
    Q_OBJECT
public:
    /// Kante, in die das Bild eingepasst wird, in Bildpunkten des Bildschirms.
    static constexpr QSize kBox{960, 720};
    /// Danach gilt „keine Vorschau“, und das Pane nimmt wieder Aufträge an.
    static constexpr int kTimeoutMs = 10000;

    struct Result {
        QImage image;      ///< leer, wenn es keine Vorschau gibt
        QSize fullSize;    ///< Maße der Datei, so gedreht wie angezeigt
        qint64 bytes = 0;
        QString error;     ///< Satz für den Menschen; leer bei Erfolg
        bool aborted = false;   ///< unterwegs abbestellt, sagt also nichts über das Bild
    };
    using Loader = std::function<Result(const QString &path, const std::atomic_bool &stop)>;

    explicit ImagePreview(QObject *parent = nullptr);
    ~ImagePreview() override { cancel(); }

    void request(const QString &path);
    /// Dasselbe für Bytes, die schon da sind (vom anderen Ende geholt); `name` kommt mit `ready` zurück.
    void requestData(const QString &name, const QByteArray &data);
    void cancel();
    /// Der Kern davon, ohne Thread. `isLocal` bekommt den aufgelösten Pfad.
    static Result load(const QString &path, const std::atomic_bool &stop = false, bool (*isLocal)(const QString &) = nullptr);

    static Result decode(const QByteArray &data, const std::atomic_bool &stop = false);

    void setLoaderForTest(Loader loader, int timeoutMs) { m_loader = std::move(loader); m_limitMs = timeoutMs; }

signals:
    void ready(const QString &path, const qtmux::ImagePreview::Result &result);

private:
    void start();
    void arrived(const Result &r);

    ImageWork m_work{ImageWork::Lane::Preview};
    std::shared_ptr<std::atomic_bool> m_stop;
    Loader m_loader;
    int m_limitMs = kTimeoutMs;
    std::optional<QByteArray> m_data;   // gesetzt: diese Bytes gehören zu m_wanted, nie die lokale Datei gleichen Namens
    QString m_wanted;      // dieser Auftrag soll gemeldet werden; leer = keiner
    QString m_running;     // dieser läuft gerade; je Pane höchstens einer
};

}  // namespace qtmux
