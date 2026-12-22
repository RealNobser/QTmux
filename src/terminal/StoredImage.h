#pragma once

#include "ImageWork.h"
#include "PastedImages.h"

#include <QImage>

namespace qtmux {

/// Ein eingefügtes Bild als PNG packen und ablegen, neben dem Oberflächen-Thread (QTMUX-171). Verschwindet das Pane
/// vorher, wird es trotzdem abgelegt und mit den anderen aufgeräumt.
class StoredImage : public QObject {
    Q_OBJECT
public:
    static constexpr int kTimeoutMs = 20000;

    explicit StoredImage(QObject *parent = nullptr);
    bool isBusy() const { return m_work.isBusy(); }
    /// Endet mit `done`, auch nach der Frist und wenn ein früheres Ablegen noch hängt.
    void start(const QImage &image, const QString &dir);
    /// Nur packen: für das andere Ende einer SSH-Sitzung. Endet mit `packed` oder, mit Grund, mit `done`.
    void pack(const QImage &image, qint64 limit);
    /// Leer, wenn es nicht geht. `*tooBig`: Mehr als `limit` Bytes, abgebrochen, sobald es feststand.
    static QByteArray toPng(const QImage &image, qint64 limit, bool *tooBig);

    using Storer = std::function<pastedimages::Result(const QString &dir, const QByteArray &png)>;
    void setStorerForTest(Storer s, int limitMs) { m_storer = std::move(s); m_limitMs = limitMs; }

signals:
    void done(const qtmux::pastedimages::Result &result);
    void packed(const QByteArray &png);

private:
    void failLater(const QString &error);
    ImageWork m_work{ImageWork::Lane::Store};
    Storer m_storer;
    int m_limitMs = kTimeoutMs;
};

}  // namespace qtmux
