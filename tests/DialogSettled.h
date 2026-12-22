#pragma once
#include <QObject>
#include <QTest>

/// Dialoge sperren Knöpfe, die sich nicht zurücknehmen lassen, nach jedem Öffnen und nach jeder Änderung
/// ihres Stands für eine halbe Sekunde (`AppDialog.settling`). Ein Mensch wartet das ab, ohne es zu
/// merken; ein Test klickt sofort und wartet darum hier. `false` = ein offener Dialog bleibt gesperrt.
inline bool dialogsSettled(QObject *root)
{
    const auto locked = [](const QObject *o) { return o->property("settling").toBool() && o->property("visible").toBool(); };
    return QTest::qWaitFor([&] {
        if (locked(root)) return false;
        for (const QObject *o : root->findChildren<QObject *>())
            if (o->inherits("QQuickPopup") && locked(o)) return false;
        return true;
    });
}
