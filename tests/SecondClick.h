#pragma once
#include <QCoreApplication>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>

#include "SceneStill.h"

/// Der zweite Klick eines Doppelklicks: Der erste hat bei `at` einen Dialog geöffnet. Der Dialog wird so
/// verschoben, dass `button` genau dort liegt (im Feld entscheidet die Fenstergröße darüber), und
/// dieselbe Stelle noch einmal geklickt. Die Sperrzeit ist dafür lang gestellt, sonst entschiede ein
/// langsamer Rechner. Ergebnis: was nicht stimmte, leer = der Klick traf den Knopf.
inline QString secondClick(QQuickWindow *win, QObject *dlg, QQuickItem *button, QPoint at)
{
    QObject *lock = dlg->property("settleLock").value<QObject *>();
    if (!lock) return QStringLiteral("der Dialog hat keine Sperrzeit");
    if (lock->property("interval").toInt() < 500) return QStringLiteral("die Sperrzeit ist kürzer als ein Doppelklick");
    if (lock->property("running").toBool()) lock->setProperty("interval", 60000);
    const auto done = qScopeGuard([&] { lock->setProperty("interval", 500); });
    if (!button || !QTest::qWaitFor([&] { return button->isVisible() && button->width() > 0; })) return QStringLiteral("der Knopf fehlt");
    if (!sceneStill(win)) return QStringLiteral("der Dialog kommt nicht zur Ruhe");   // die Knopfreihe ordnet sich erst
    if (!QQmlProperty(dlg, QStringLiteral("anchors.centerIn")).write(QVariant::fromValue<QQuickItem *>(nullptr)))
        return QStringLiteral("der Dialog lässt sich nicht verschieben");
    const auto there = [&] { return button->mapToScene(QPointF(button->width() / 2, button->height() / 2)); };
    const bool moved = QTest::qWaitFor([&] {
        const QPointF off = QPointF(at) - there();
        if (off.manhattanLength() < 2) return true;
        dlg->setProperty("x", dlg->property("x").toReal() + off.x());
        dlg->setProperty("y", dlg->property("y").toReal() + off.y());
        return false;
    });
    if (!moved) return QStringLiteral("der Knopf liegt bei %1, %2 und nicht unter dem Klick bei %3, %4 (Dialog bei %5, %6)")
        .arg(there().x()).arg(there().y()).arg(at.x()).arg(at.y()).arg(dlg->property("x").toReal()).arg(dlg->property("y").toReal());
    QTest::mouseClick(win, Qt::LeftButton, {}, at);
    QCoreApplication::processEvents();
    return {};
}
