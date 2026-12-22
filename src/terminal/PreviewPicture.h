#pragma once

#include <QImage>
#include <QPainter>
#include <QQuickPaintedItem>

namespace qtmux {

/// Zeichnet ein fertiges Bild eingepasst in seine Fläche (Bildvorschau, QTMUX-171).
class PreviewPicture : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QImage image READ image WRITE setImage NOTIFY imageChanged)
public:
    explicit PreviewPicture(QQuickItem *parent = nullptr) : QQuickPaintedItem(parent) {}
    QImage image() const { return m_image; }
    void setImage(const QImage &i)
    {
        if (i.cacheKey() == m_image.cacheKey()) return;
        m_image = i;
        setImplicitSize(i.width(), i.height());   // in QML hat ein QImage keine Maße
        emit imageChanged();
        update();
    }
    void paint(QPainter *p) override
    {
        if (m_image.isNull()) return;
        p->setRenderHint(QPainter::SmoothPixmapTransform);
        QSizeF s = QSizeF(m_image.size()).scaled(size(), Qt::KeepAspectRatio);
        p->drawImage(QRectF(QPointF((width() - s.width()) / 2, (height() - s.height()) / 2), s), m_image);
    }

signals:
    void imageChanged();

private:
    QImage m_image;
};

}  // namespace qtmux
