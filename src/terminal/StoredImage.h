#pragma once

#include "PastedImages.h"

#include <QImage>
#include <QObject>

namespace qtmux {

/// Ein eingefügtes Bild als PNG packen und ablegen, neben dem Oberflächen-Thread (QTMUX-171). Verschwindet der
/// Empfänger vorher, wird es trotzdem abgelegt und mit den anderen aufgeräumt.
class StoredImage : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    static void start(StoredImage *receiver, const QImage &image, const QString &dir);
    static QByteArray toPng(const QImage &image);

signals:
    void done(const qtmux::pastedimages::Result &result);
};

}  // namespace qtmux
