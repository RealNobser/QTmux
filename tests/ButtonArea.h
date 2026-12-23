#pragma once

#include <QQuickItem>
#include <QString>

/// 🔑 Ein Knopf ohne Fläche fällt einer Prüfung „ragt nicht hinaus“ nicht auf, und wer `clicked` selbst auslöst, merkt es
/// auch nicht: So fehlten beide Knöpfe im Kasten „Neues Prüfprofil“ (QTMUX-187). Nennt den ersten sichtbaren
/// Knopf unter `i`, der kleiner als 14 × 14 ist; leer = keiner. Auch gesperrte zählen: Gleich sind sie frei.
inline QString buttonWithoutArea(const QQuickItem *i)
{
    if (!i) return QStringLiteral("kein Inhalt");
    if (!i->isVisible()) return {};
    if (i->inherits("QQuickAbstractButton") && (i->width() < 14 || i->height() < 14))
        return QStringLiteral("Knopf „%1“ (%2) ist %3 × %4").arg(i->property("text").toString(), i->objectName()).arg(i->width()).arg(i->height());
    for (const QQuickItem *c : i->childItems())
        if (const QString bad = buttonWithoutArea(c); !bad.isEmpty()) return bad;
    return {};
}
