#pragma once

#include <atomic>

/// Nur für Tests (QTMUX-200): sagt, an welcher Stelle `Pty::terminate` unter Windows gerade steht, und lässt einen
/// Test den Lesefaden vor `ReadFile` aufhalten. Im Programm setzt niemand den Haken; dann ist `at()` das Lesen eines
/// Zeigers und sonst nichts.
namespace qtmux::ptytrace {

enum class Step { ReaderReads, ClosePseudoConsole, CancelRead, JoinReader, JoinWaiter, Done };
using Hook = void (*)(Step);
inline std::atomic<Hook> g_hook{nullptr};

inline void at(Step s)
{
    if (const Hook h = g_hook.load()) h(s);
}

}  // namespace qtmux::ptytrace
