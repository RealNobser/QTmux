#pragma once

// Ein Testprogramm, das unter Windows nie stumm scheitert (QTMUX-168).
//
// Anlass: Im CI-Lauf zu QTMUX-168 endete test_roleui unter Windows nach 39 s mit „Failed“, und
// das Log enthielt KEINE Zeile, obwohl das Programm ein Konsolenprogramm ist. Drei Wege machen
// einen Fehlschlag stumm, dieser Baustein schließt alle drei, bevor `main` läuft:
//
// 1. stdout in eine Pipe ist voll gepuffert. Endet der Prozess über `abort()`, `std::terminate`
//    oder `__fastfail` (MSVC), ist der Puffer verloren, und mit ihm jede Zeile von QTest.
//    → stdout und stderr ungepuffert (wie in tst_updatepictures).
// 2. Qt schreibt Warnungen und `qFatal` unter Windows ohne Konsolenfenster mit
//    `OutputDebugString`, nicht auf stderr. → `QT_FORCE_STDERR_LOGGING=1`.
// 3. `abort()` und ein unbehandelter Fehler sagen nichts. → ein Satz mit der laufenden
//    Testfunktion, danach Ende mit eigenem Code (Windows: ohne Fehlerdialog und ohne
//    `__fastfail`).
//
// Gemessen unter macOS mit Qt 6.10.3 (Probe ohne und mit Baustein, Ausgabe in eine Pipe): QTest
// leert jede eigene Zeile selbst, ohne Baustein fehlt nach `abort()` nur der Satz (rc 134), mit
// Baustein steht er da (rc 70). Dass unter Windows nicht einmal der Kopf von QTest ankam, erklärt
// Punkt 1 darum nicht allein. Deshalb schreibt der Baustein beim Start eine eigene Zeile auf
// stderr: Fehlt auch sie, erreicht die Ausgabe ctest gar nicht; steht sie da und der Kopf von
// QTest fehlt, endet der Prozess vor `QTest::qExec`.
//
// Der Baustein ändert nur, was ein Test SAGT, nicht, was er tut: Den Schriftordner unter Windows
// (`QT_QPA_FONTDIR`) setzte eine erste Fassung mit; er ist wieder heraus, weil er die geprüfte
// Darstellung verändert hätte (im CI-Lauf danach hing der Testschritt, Ursache offen).
//
// 4. Unter Windows ein Absturz OHNE C++-Ausnahme (Zugriffsverletzung, Division durch null):
//    eigener Filter für unbehandelte Ausnahmen des Systems mit Code und Testfunktion. QTest
//    setzt in `qExec` einen eigenen Filter („A crash occurred in …“), der dann ebenfalls auf das
//    jetzt ungepufferte stderr schreibt; unserer greift davor und danach (ohne QTest-Handler,
//    etwa mit `-nocrashhandler`). Dazu ein Handler für ungültige Parameter der C-Laufzeit, der
//    sonst sofort und stumm beendet.
// 5. Ein Hänger: `QTEST_FUNCTION_TIMEOUT=60000`, wenn nicht anders gesetzt. Der Wächter von
//    QTest beendet eine Testfunktion nach 60 s mit ihrem Namen (`qFatal` → `abort()` → Satz),
//    statt dass ctest den Prozess nach seiner Frist ohne Grund abbricht. Unter Windows endet
//    `qFatal` in Qt 6.10 mit `__fastfail` statt mit `abort()` (Lauf 52061000886: Name ja, Satz und
//    Stapel nein). Dort beendet ein eigener Wächter die Testfunktion 5 s früher, mit den Stapeln.
//    ⚠️ Nicht jeder Zeitablauf ist ein Hänger: Ein `QTRY_…`, das scheitert, wartet dreimal seine
//    Frist, bevor es das sagt. Ab 20 s ist der Wächter schneller; im Stapel steht dann `qWait`.
//
// Im Abbruch- und Absturzzustand schreiben die Handler roh (`WriteFile` bzw. `write`), ohne
// printf, Qt oder Heap, und enden sofort (`TerminateProcess` bzw. `_Exit`), ohne statische
// Zerstörer. Keine Dialoge: `_set_abort_behavior` ohne Meldung und Fehlerbericht,
// `SetErrorMode` ohne Systemdialoge, in Debug-Bauten die Prüfungen der C-Laufzeit auf stderr.
// Exit-Codes: 70 Abbruch, 71 Absturz.
//
// 🔴 NICHT gefangen (unter Windows ohne Fremdbibliothek nicht möglich): `__fastfail` (Prüfung
// `/GS` bei überschriebenem Stapel, „stack buffer overrun“, 0xC0000409); ein Stapelüberlauf,
// bei dem kein Platz für den Filter bleibt; `TerminateProcess` von außen, auch der Zeitablauf
// von ctest; ein Hänger, der die Ereignisschleife UND den Wächter-Thread blockiert. In diesen
// Fällen bleibt aber alles stehen, was bis dahin geschrieben wurde (Punkt 1): Die letzte Zeile
// nennt die zuletzt begonnene Testfunktion.
//
// 6. Alle Testfunktionen zusammen: `QTMUX_TEST_TOTAL_SECONDS=<n>` beendet das Programm nach n Sekunden mit der laufenden
//    Testfunktion, kurz bevor ctest es ohne Namen beendet (gesetzt in tests/CMakeLists.txt, wo das vorkam; QTMUX-200).
// Bei 5 und 6 und bei jedem anderen Abbruch folgen unter Windows die Stapel aller Fäden (WinStacks.h).
//
// `QTMUX_TEST_STDERR=<Datei>` (nur Windows, setzt run_detached.ps1): stderr in diese Datei. Ein losgelöst gestartetes
// Programm hat sonst keins.
//
// Einbinden: `#include "TestSpeaks.h"` in die Testdatei, sonst nichts. Unter Windows bekommt ihn jedes Testprogramm über
// WinTestChildren.cpp.

#include <QByteArray>
#include <QtGlobal>
#include <QtTest/QTest>

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <chrono>
#include <exception>
#include <thread>

#if defined(_MSC_VER)
#include <crtdbg.h>
#include <stdlib.h>
#endif
#if !defined(Q_OS_WIN)
#include <unistd.h>
#endif
#if defined(Q_OS_WIN)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <io.h>
#include "WinStacks.h"
#endif

namespace qtmux_test {

// Im Abbruch- oder Absturzzustand nichts, was sperren kann: kein printf (Sperre des Streams,
// Heap), kein Qt, kein exit() (statische Zerstörer). Nur rohes Schreiben und sofortiges Ende.
inline void rawWrite(const char *s)
{
    if (!s) return;
    const size_t n = std::strlen(s);
#if defined(Q_OS_WIN)
    DWORD done = 0;
    // Der Griff der C-Laufzeit: Den Eintrag des Prozesses nimmt WinTestChildren.cpp heraus.
    WriteFile(reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(stderr))), s, static_cast<DWORD>(n), &done, nullptr);
#else
    (void)!::write(2, s, n);
#endif
}

[[noreturn]] inline void quitNow(int code)
{
#if defined(Q_OS_WIN)
    TerminateProcess(GetCurrentProcess(), static_cast<UINT>(code));
#endif
    std::_Exit(code);
}

inline void sayFunction()
{
    const char *fn = QTest::currentTestFunction();   // liest nur einen Zeiger
    rawWrite(" (in der Testfunktion „");
    rawWrite(fn ? fn : "keine, vor oder nach den Tests");
    if (const char *row = fn ? QTest::currentDataTag() : nullptr) { rawWrite(", Zeile "); rawWrite(row); }
    rawWrite("“)\n");
}

#if defined(Q_OS_WIN)
inline const DWORD s_mainThread = GetCurrentThreadId();   // statisch angelegt, also im Hauptfaden
#endif

[[noreturn]] inline void sayAndQuit(const char *why)
{
    rawWrite("\nTESTPROGRAMM BRICHT AB: ");
    rawWrite(why);
    sayFunction();
#if defined(Q_OS_WIN)
    sayStacks(rawWrite, s_mainThread);
#endif
    quitNow(70);
}

/// Endet, wenn eine Testfunktion (je Datenzeile) länger als `limit` läuft oder das Programm so lange nach der letzten noch da ist.
/// Vor der ersten zählt nichts: Manche Testprogramme starten sich selbst als Shell. `row` sagt, welche Zeile läuft.
inline void watchFunctions(std::chrono::milliseconds limit, const void *(*row)())
{
    const char *function = nullptr;
    const void *line = nullptr;
    bool seen = false;
    auto since = std::chrono::steady_clock::now();
    for (;;) {
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
        const char *nowIn = QTest::currentTestFunction();
        const void *nowAt = nowIn ? row() : nullptr;
        if (nowIn != function || nowAt != line) {
            function = nowIn;
            line = nowAt;
            since = std::chrono::steady_clock::now();
        }
        seen = seen || nowIn;
        if (seen && std::chrono::steady_clock::now() - since >= limit)
            sayAndQuit("Frist je Testfunktion abgelaufen (ein QTRY, das scheitert, wartet dreimal seine Zeit)");
    }
}

#if defined(Q_OS_WIN)
/// Verglichen wird nur die Adresse. QTest kann die Zeile gerade abbauen; dann gilt sie als keine.
inline const void *currentRow()
{
    __try {
        return QTest::currentDataTag();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
#endif

struct Speaks {
    Speaks()
    {
#if defined(Q_OS_WIN)
        // „N“: Kindprozesse erben die Datei nicht.
        if (const char *file = std::getenv("QTMUX_TEST_STDERR")) {
#if defined(_MSC_VER)
#pragma warning(suppress : 4996)   // freopen_s sperrt die Datei für den, der sie danach liest
#endif
            (void)std::freopen(file, "aN", stderr);
        }
#endif
        std::setvbuf(stdout, nullptr, _IONBF, 0);
        std::setvbuf(stderr, nullptr, _IONBF, 0);
        rawWrite("TestSpeaks: Testprogramm gestartet\n");
        if (!qEnvironmentVariableIsSet("QT_FORCE_STDERR_LOGGING"))
            qputenv("QT_FORCE_STDERR_LOGGING", "1");
        // Hängt eine Testfunktion, beendet der Wächter von QTest sie nach 60 s mit Namen
        // („Test function timed out“, qFatal), lange bevor ctest den Prozess stumm abbricht.
        if (!qEnvironmentVariableIsSet("QTEST_FUNCTION_TIMEOUT"))
            qputenv("QTEST_FUNCTION_TIMEOUT", "60000");
#if defined(Q_OS_WIN)
        if (const int most = qEnvironmentVariableIntValue("QTEST_FUNCTION_TIMEOUT"); most > 10000 && !IsDebuggerPresent())
            std::thread(watchFunctions, std::chrono::milliseconds(most - 5000), currentRow).detach();
#endif
#if defined(_MSC_VER)
        // Kein Dialog „abort() has been called“, keine Fehlerberichterstattung, die wartet.
        _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#if defined(_DEBUG)
        // Prüfungen der Debug-Laufzeit schreiben auf stderr statt ein Fenster zu öffnen.
        for (int t : {_CRT_WARN, _CRT_ERROR, _CRT_ASSERT}) {
            _CrtSetReportMode(t, _CRTDBG_MODE_FILE);
            _CrtSetReportFile(t, _CRTDBG_FILE_STDERR);
        }
#endif
#endif
#if defined(Q_OS_WIN)
        // Keine Systemdialoge (Datenträger fehlt, Absturz), die auf einen Menschen warten.
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
        SetUnhandledExceptionFilter([](EXCEPTION_POINTERS *e) -> LONG {
            char hex[11] = "0x00000000";
            unsigned long code = e && e->ExceptionRecord
                ? static_cast<unsigned long>(e->ExceptionRecord->ExceptionCode) : 0ul;
            for (int i = 9; i >= 2; --i, code >>= 4) hex[i] = "0123456789ABCDEF"[code & 0xF];
            rawWrite("\nTESTPROGRAMM STÜRZT AB: Ausnahme des Systems ");
            rawWrite(hex);
            sayFunction();
            quitNow(71);
        });
#endif
#if defined(_MSC_VER)
        _set_invalid_parameter_handler([](const wchar_t *, const wchar_t *, const wchar_t *, unsigned, uintptr_t) {
            sayAndQuit("ungültiger Parameter an die C-Laufzeit");
        });
#endif
        std::signal(SIGABRT, [](int) { sayAndQuit("abort() wurde gerufen (Q_ASSERT, qFatal, Zeitablauf von QTest oder Laufzeit)"); });
        if (const int most = qEnvironmentVariableIntValue("QTMUX_TEST_TOTAL_SECONDS"); most > 0)
            std::thread([most] {
                std::this_thread::sleep_for(std::chrono::seconds(most));
                sayAndQuit("Gesamtfrist QTMUX_TEST_TOTAL_SECONDS abgelaufen");
            }).detach();
        std::set_terminate([] { sayAndQuit("unbehandelte Ausnahme (std::terminate)"); });
    }
};

inline const Speaks s_speaks;

}  // namespace qtmux_test
