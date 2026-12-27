// Nur Windows, in jedem Testprogramm (tests/CMakeLists.txt, ganz unten): Kein Kindprozess überlebt
// seinen Test oder hält dessen Ausgabe fest (QTMUX-171).
//
// Anlass: Der Testschritt der CI blieb über 42 Minuten offen und hinterließ kein Log (Lauf
// 50990818150). Vermutet, nicht gemessen: ein übrig gebliebener Kindprozess. Vor `main`, damit es
// auch bei QTEST_MAIN gilt und bevor ein Test etwas startet.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

// Damit gilt der Baustein unter Windows für jedes Testprogramm: Es sagt, woran es endet, mit den Stapeln aller Fäden. Er setzt
// auch die Frist je Testfunktion.
#include "TestSpeaks.h"

#include <cstdio>
#include <cstdlib>
#include <initializer_list>

namespace {
struct ChildrenEndWithTheTest {
    ChildrenEndWithTheTest()
    {
        // Das Job-Objekt schließt mit dem Prozess, auch bei Absturz oder wenn ctest ihn beendet, und
        // nimmt Shells, Pseudo-Konsolen und Hilfsprogramme mit. Der Griff bleibt absichtlich offen.
        // Ein Hilfsprogramm, dessen Kind es überleben soll, startet mit QTMUX_TEST_NO_JOB: Es und sein Kind
        // stehen dann nur im Job des Tests, der es gestartet hat, und enden spätestens mit ihm.
        const bool own = GetEnvironmentVariableW(L"QTMUX_TEST_NO_JOB", nullptr, 0) == 0;
        HANDLE job = own ? CreateJobObjectW(nullptr, nullptr) : nullptr;
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info {};
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (own && (!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &info, sizeof info)
                    || !AssignProcessToJobObject(job, GetCurrentProcess())))
            std::fprintf(stderr, "Kein Job-Objekt (Fehler %lu): Kindprozesse könnten den Test überleben.\n", GetLastError());

        // Ausgabe und Fehlerausgabe gehen nicht an Kinder. Ohne Eintrag kopiert Windows sie auch nicht
        // in ein Konsolenprogramm, das ohne Vererbung startet (so die Shells im ConPTY). Das Testprogramm
        // selbst schreibt über die C-Laufzeit weiter, die ihre Griffe schon hat.
        for (const DWORD which : {STD_OUTPUT_HANDLE, STD_ERROR_HANDLE}) {
            const HANDLE h = GetStdHandle(which);
            if (h && h != INVALID_HANDLE_VALUE) SetHandleInformation(h, HANDLE_FLAG_INHERIT, 0);
            SetStdHandle(which, nullptr);
        }
    }
};
const ChildrenEndWithTheTest s_guard;
}  // namespace
