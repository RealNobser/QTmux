#pragma once

#include <QList>
#include <QMargins>
#include <QRect>
#include <QSize>

/// Größe und Lage des Hauptfensters gegen die nutzbare Fläche der Bildschirme, als reine Rechnung.
/// Alle Fensterrechtecke meinen den Inhalt ohne Rahmen, wie `Window.x/y/width/height`.
namespace qtmux::windowfit {

/// Wohin der Inhalt darf: die Fläche ohne Menüleiste, Dock oder Taskleiste, abzüglich Titelleiste und Rand.
inline QRect usable(const QRect &available, const QMargins &frame) { return available.marginsRemoved(frame); }

/// Nie größer als die Fläche: Ein Minimum darüber schöbe Titelleiste und Knöpfe aus dem Bild.
inline QSize minimum(const QSize &wanted, const QRect &area)
{
    return wanted.boundedTo(area.size()).expandedTo(QSize(1, 1));
}

/// Das Rechteck, an dem das Fenster zu bedienen ist; unverändert, wenn es das schon ist. „Sichtbar“ heißt:
/// ein nennenswertes Stück liegt auf einem Bildschirm; ein paar Pixel Überlappung reichen nicht. Liegt nur die
/// Titelleiste darüber hinaus, rückt es herunter, sonst in die Mitte von `home`.
inline QRect placed(const QRect &win, const QSize &least, const QList<QRect> &areas, const QRect &home)
{
    constexpr int visible = 120, slack = 8;
    for (const QRect &a : areas) {
        const QRect both = win.intersected(a);
        if (both.width() < qMin(visible, win.width()) || both.height() < qMin(visible, win.height())) continue;
        // Bei übereinander stehenden Bildschirmen liegt die Titelleiste womöglich auf dem oberen.
        for (const QRect &t : areas)
            if (win.top() >= t.top() - slack && win.top() <= t.bottom()
                && win.left() <= t.right() && win.right() >= t.left())
                return win;
        return QRect(QPoint(win.x(), a.top()), win.size());
    }
    const QSize size = win.size().boundedTo(home.size() - QSize(80, 80)).expandedTo(least).boundedTo(home.size());
    return QRect(home.topLeft() + QPoint((home.width() - size.width()) / 2, (home.height() - size.height()) / 2), size);
}

} // namespace qtmux::windowfit
