#pragma once
#include <QObject>
#include <QPointer>
#include <QTest>

/// Dialoge sperren Knöpfe, die sich nicht zurücknehmen lassen, nach jedem Öffnen und nach jeder Änderung
/// ihres Stands für eine halbe Sekunde (`AppDialog.settling`). Ein Mensch wartet das ab, ohne es zu
/// merken; ein Test klickt sofort und lässt sie darum hier auslaufen: kurz gestellt statt abgewartet (die
/// Rollen-Tests liefen sonst doppelt so lang), danach gilt wieder, was eingestellt war. Wer die Sperre
/// PRÜFT, stellt sie lang (`interval`) und ruft das hier nicht. `false` = ein offener Dialog bleibt gesperrt.
inline bool dialogsSettled(QObject *root)
{
    const auto locked = [](const QObject *o) { return o->property("settling").toBool() && o->property("visible").toBool(); };
    // Das Warten lässt die Ereignisschleife laufen; dabei kann ein Menü mit seiner Seite verschwinden.
    QList<QPointer<QObject>> dialogs{root};
    for (QObject *o : root->findChildren<QObject *>())
        if (o->inherits("QQuickPopup")) dialogs << o;
    for (const QPointer<QObject> &o : dialogs) {
        if (!o || !locked(o)) continue;
        const QPointer<QObject> lock = o->property("settleLock").value<QObject *>();
        if (!lock) return false;
        const QVariant was = lock->property("interval");
        lock->setProperty("interval", 1);   // ein laufender Zeitgeber beginnt damit neu
        const bool over = QTest::qWaitFor([&] { return !o || !locked(o); });
        if (lock) lock->setProperty("interval", was);
        if (!over) return false;
    }
    return true;
}
