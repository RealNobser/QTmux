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
// Zusätzlich unter Windows, offscreen: Ohne `QT_QPA_FONTDIR` findet das offscreen-Plugin keine
// Schriften (Befund aus tst_updatepictures: „Ohne Schriften (Windows-Runner, offscreen)“); Text
// hat dann keine Breite, und Klickziele und Wartebedingungen, die an Textmaßen hängen, verfehlen.
// Gesetzt wird der Schriftordner des Systems, wenn nichts anderes verlangt ist. Ob das die
// Schriften dort wirklich liefert, ist nicht am Runner gemessen; schaden kann es nicht.
//
// 4. Unter Windows ein Absturz OHNE C++-Ausnahme (Zugriffsverletzung, Division durch null):
//    eigener Filter für unbehandelte Ausnahmen des Systems mit Code und Testfunktion. QTest
//    setzt in `qExec` einen eigenen Filter („A crash occurred in …“), der dann ebenfalls auf das
//    jetzt ungepufferte stderr schreibt; unserer greift davor und danach (ohne QTest-Handler,
//    etwa mit `-nocrashhandler`). Dazu ein Handler für ungültige Parameter der C-Laufzeit, der
//    sonst sofort und stumm beendet.
//
// 🔴 NICHT gefangen (unter Windows ohne Fremdbibliothek nicht möglich): `__fastfail` (Prüfung
// `/GS` bei überschriebenem Stapel, „stack buffer overrun“, 0xC0000409); ein Stapelüberlauf,
// bei dem kein Platz für den Filter bleibt; `TerminateProcess` von außen, auch der Zeitablauf
// von ctest; ein Hänger. In diesen Fällen bleibt aber alles stehen, was bis dahin geschrieben
// wurde (Punkt 1): Die letzte Zeile nennt die zuletzt begonnene Testfunktion.
//
// Einbinden: `#include "TestSpeaks.h"` in die Testdatei, sonst nichts.

#include <QByteArray>
#include <QtGlobal>
#include <QtTest/QTest>

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <exception>

#if defined(_MSC_VER)
#include <stdlib.h>
#endif
#if defined(Q_OS_WIN)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace qtmux_test {

inline void sayAndQuit(const char *why)
{
    const char *fn = QTest::currentTestFunction();
    std::fprintf(stderr, "\nTESTPROGRAMM BRICHT AB: %s (in der Testfunktion „%s“)\n", why,
                 fn ? fn : "keine, vor oder nach den Tests");
    std::fflush(stderr);
    std::_Exit(70);
}

struct Speaks {
    Speaks()
    {
        std::setvbuf(stdout, nullptr, _IONBF, 0);
        std::setvbuf(stderr, nullptr, _IONBF, 0);
        std::fprintf(stderr, "TestSpeaks: Testprogramm gestartet (QT_QPA_PLATFORM=%s)\n",
                     qEnvironmentVariableIsSet("QT_QPA_PLATFORM") ? qgetenv("QT_QPA_PLATFORM").constData() : "nicht gesetzt");
        if (!qEnvironmentVariableIsSet("QT_FORCE_STDERR_LOGGING"))
            qputenv("QT_FORCE_STDERR_LOGGING", "1");
#if defined(Q_OS_WIN)
        if (!qEnvironmentVariableIsSet("QT_QPA_FONTDIR")) {
            const QByteArray win = qgetenv("WINDIR");
            if (!win.isEmpty()) qputenv("QT_QPA_FONTDIR", win + "\\Fonts");
        }
#endif
#if defined(_MSC_VER)
        // Kein Dialog „abort() has been called“, kein __fastfail: abort() ruft den Handler unten.
        _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
#if defined(Q_OS_WIN)
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
        SetUnhandledExceptionFilter([](EXCEPTION_POINTERS *e) -> LONG {
            const char *fn = QTest::currentTestFunction();
            std::fprintf(stderr, "\nTESTPROGRAMM STÜRZT AB: Ausnahme des Systems 0x%08lX an %p (in der Testfunktion „%s“)\n",
                         e && e->ExceptionRecord ? static_cast<unsigned long>(e->ExceptionRecord->ExceptionCode) : 0ul,
                         e && e->ExceptionRecord ? e->ExceptionRecord->ExceptionAddress : nullptr,
                         fn ? fn : "keine, vor oder nach den Tests");
            std::fflush(stderr);
            return EXCEPTION_EXECUTE_HANDLER;
        });
#endif
#if defined(_MSC_VER)
        _set_invalid_parameter_handler([](const wchar_t *, const wchar_t *, const wchar_t *, unsigned, uintptr_t) {
            sayAndQuit("ungültiger Parameter an die C-Laufzeit");
        });
#endif
        std::signal(SIGABRT, [](int) { sayAndQuit("abort() wurde gerufen (Q_ASSERT, qFatal oder Laufzeit)"); });
        std::set_terminate([] { sayAndQuit("unbehandelte Ausnahme (std::terminate)"); });
    }
};

inline const Speaks s_speaks;

}  // namespace qtmux_test
