#pragma once

#include <QQuickItem>
#include <QQuickWindow>
#include <QtTest>

/// Wartet, bis in der Szene nichts mehr rückt oder erscheint (Einklappen, Verschieben, neu gebaute
/// Listen): zwei gleiche Aufnahmen aller Lagen und Größen im Abstand von 40 ms. Statt fester
/// Wartezeiten, die auf einem langsamen Rechner zu kurz und sonst zu lang sind. false = kam in
/// `timeoutMs` nicht zur Ruhe. Deckkraft und Farbe zählen nicht mit, ein Puls stört also nicht.
/// Gegen einen Doppelklick braucht es keine Pause: QTest stellt seine Ereignisuhr nach jedem
/// Loslassen über den Doppelklickabstand hinaus.
inline bool sceneStill(QQuickWindow *win, int timeoutMs = 5000)
{
    const auto picture = [win] {
        QList<QRectF> out;
        QList<QQuickItem *> stack{win->contentItem()};
        while (!stack.isEmpty()) {
            QQuickItem *i = stack.takeLast();
            if (!i->isVisible()) continue;
            out << i->mapRectToScene(QRectF(0, 0, i->width(), i->height()));
            stack << i->childItems();
        }
        return out;
    };
    QList<QRectF> last;
    return QTest::qWaitFor([&] {
        const QList<QRectF> now = picture();
        if (now == last) return true;
        last = now;
        QTest::qWait(40);
        return false;
    }, timeoutMs);
}
