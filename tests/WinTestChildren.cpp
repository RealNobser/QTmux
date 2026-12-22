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

#include <cstdio>
#include <cstdlib>
#include <initializer_list>

namespace {
struct ChildrenEndWithTheTest {
    ChildrenEndWithTheTest()
    {
        // Das Job-Objekt schließt mit dem Prozess, auch bei Absturz oder wenn ctest ihn beendet, und
        // nimmt Shells, Pseudo-Konsolen und Hilfsprogramme mit. Der Griff bleibt absichtlich offen.
        HANDLE job = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info {};
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &info, sizeof info)
            || !AssignProcessToJobObject(job, GetCurrentProcess()))
            std::fprintf(stderr, "Kein Job-Objekt (Fehler %lu): Kindprozesse könnten den Test überleben.\n", GetLastError());

        // Ausgabe und Fehlerausgabe gehen nicht an Kinder. Ohne Eintrag kopiert Windows sie auch nicht
        // in ein Konsolenprogramm, das ohne Vererbung startet (so die Shells im ConPTY). Das Testprogramm
        // selbst schreibt über die C-Laufzeit weiter, die ihre Griffe schon hat.
        for (const DWORD which : {STD_OUTPUT_HANDLE, STD_ERROR_HANDLE}) {
            const HANDLE h = GetStdHandle(which);
            if (h && h != INVALID_HANDLE_VALUE) SetHandleInformation(h, HANDLE_FLAG_INHERIT, 0);
            SetStdHandle(which, nullptr);
        }

        // Jede Testfunktion hat eine Frist unter der von ctest (120 s): QTest nennt dann ihren Namen.
        if (!std::getenv("QTEST_FUNCTION_TIMEOUT")) _putenv_s("QTEST_FUNCTION_TIMEOUT", "90000");
    }
};
const ChildrenEndWithTheTest s_guard;
}  // namespace
