#pragma once

#include <QRegularExpression>
#include <QTest>

/// Warnungen der Regeln für Leisten und Seitenleiste (viewmodels/SmallWindow.cpp) machen den laufenden Fall rot: fehlende
/// oder falsche Eingänge, ein Suchfeld ohne den Platz, den der Plan ihm gab, ein Wurf oder eine Bindung an sich selbst in einer Datei der Leisten (sonst
/// bliebe etwa eine Ansage still aus). Die drei Tests der einzelnen
/// Leisten haben zusätzlich eigene, weitere Muster (jeder ReferenceError, auch aus fremden Dateien). Gilt je Testfunktion, gehört also in `init()`.
inline void failOnBarWarnings()
{
    QTest::failOnWarning(QRegularExpression(QStringLiteral("SmallWindow:|HeaderBar: Suchfeld|(bars|sidebar)/\\w+\\.qml:\\d+.*(Error|Binding loop)")));
}
