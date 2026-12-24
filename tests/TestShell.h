#pragma once

#include <QByteArray>
#include <QDir>
#include <QString>

#include <cstdio>
#ifdef Q_OS_WIN
// Die Windows-Köpfe belegen gewöhnliche Namen als Makro (`small` ist dort `char`): sparsam einbinden, den Rest zurücknehmen.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <qt_windows.h>
#undef small
#undef interface
#undef near
#undef far
// Spätere Windows-Köpfe schreiben NEAR und FAR, und die verwiesen auf die eben zurückgenommenen.
#undef NEAR
#undef FAR
#define NEAR
#define FAR
#endif

// Die „Shell“ der Sitzungen: dieses Programm selbst mit `--test-shell`. Sie schreibt sofort
// eine feste Zeile, kennt nur `cd <Ordner>` und `exit` und hängt damit an keiner Shell des Rechners.
inline int testShell()
{
#ifdef Q_OS_WIN
    // Sind Ein- und Ausgabe des Elternprozesses umgeleitet (ctest liest eine Pipe), bekommt das
    // Kind unter Windows deren Handles statt der Pseudo-Konsole, an der es hängt: Es schrieb in
    // das Log des Tests und las sofort Dateiende (Lauf 50968264612). CONIN$ und CONOUT$ meinen
    // immer die eigene Konsole. Auch stderr: Bliebe es die Pipe von ctest, hielte eine übrig
    // gebliebene Shell den ganzen CI-Schritt offen, über dessen Zeitgrenze hinaus (Lauf 50978396090).
    if (!std::freopen("CONOUT$", "w", stderr) || !std::freopen("CONIN$", "r", stdin)
        || !std::freopen("CONOUT$", "w", stdout)) return 3;
#endif
    char line[4096];
    // Obergrenze statt Endlosschleife: Liefert eine Konsole ohne Ende leere Zeilen, hungerte die
    // Schleife den Rechner aus (Lauf 50978396090 verlor den Windows-Runner; Ursache unbewiesen).
    for (int reads = 0; reads < 2000; ++reads) {
        std::fputs("bereit> ", stdout);
        std::fflush(stdout);
        if (!std::fgets(line, sizeof line, stdin)) return 0;
        const QByteArray cmd = QByteArray(line).trimmed();
        if (cmd == "exit") return 0;
        if (cmd.startsWith("cd ")) QDir::setCurrent(QString::fromLocal8Bit(cmd.mid(3)));
    }
    std::fputs("\r\nTest-Shell: Ende nach 2000 Lesevorgaengen, die Konsole liefert ohne Ende Zeilen\r\n", stderr);
    return 4;
}

#ifdef Q_OS_WIN
// Alles, was dieser Test startet (Shells und ihre Pseudo-Konsolen), endet mit ihm, auch wenn er
// abstürzt oder ctest ihn nach Ablauf der Frist beendet: Das Job-Objekt schließt mit dem Prozess.
inline void endChildrenWithThisProcess()
{
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info {};
    info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &info, sizeof info)
        || !AssignProcessToJobObject(job, GetCurrentProcess()))
        std::fprintf(stderr, "Kein Job-Objekt (Fehler %lu): Shells des Tests könnten ihn überleben.\n", GetLastError());
    // `job` bleibt absichtlich offen; das Prozessende schließt es.
}
#endif
