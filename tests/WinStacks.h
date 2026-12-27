#pragma once

// Nur Windows (x64): die Stapel aller Fäden des eigenen Prozesses, für ein Testprogramm, das hängt (QTMUX-200).
//
// Solange ein Faden angehalten ist, wird nichts angefordert, was er gesperrt haben könnte: kein Heap, kein printf; nur
// Adressen in feste Felder. Geschrieben wird erst, wenn alle wieder laufen, zuerst roh (Modul und Abstand), dann mit
// Namen: Bleibt das Nachschlagen stehen, sind die Adressen schon da. Namen aus dem Testprogramm selbst brauchen dessen
// PDB (die Schleife mit `/DEBUG` in tests/CMakeLists.txt), die der Systembibliotheken stehen in deren Exporten.

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dbghelp.h>
#include <tlhelp32.h>

#include <cstdio>
#include <cstring>

#pragma comment(lib, "dbghelp.lib")

namespace qtmux_test {

constexpr int kMostThreads = 64;
constexpr int kMostFrames = 40;
struct ThreadStack {
    DWORD id = 0;
    int count = 0;
    DWORD64 at[kMostFrames] = {};
};

#if defined(_M_X64)
/// Ohne C++-Objekte: `__try` verträgt sich nicht mit deren Abbau.
inline int walkStack(CONTEXT *c, DWORD64 *out)
{
    int n = 0;
    __try {
        while (n < kMostFrames && c->Rip) {
            out[n++] = c->Rip;
            DWORD64 base = 0;
            if (PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(c->Rip, &base, nullptr)) {
                void *data = nullptr;
                DWORD64 frame = 0;
                RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c->Rip, fn, c, &data, &frame, nullptr);
            } else {
                c->Rip = *reinterpret_cast<DWORD64 *>(c->Rsp);   // Blattfunktion: oben liegt die Rücksprungadresse
                c->Rsp += 8;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return n;
}
#endif

inline void sayStacks(void (*say)(const char *), DWORD mainThread)
{
#if defined(_M_X64)
    static ThreadStack stacks[kMostThreads];
    int threads = 0;
    const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (all == INVALID_HANDLE_VALUE) { say("Stapel: keine Liste der Fäden\n"); return; }
    THREADENTRY32 entry {};
    entry.dwSize = sizeof entry;
    for (BOOL ok = Thread32First(all, &entry); ok && threads < kMostThreads; ok = Thread32Next(all, &entry))
        if (entry.th32OwnerProcessID == GetCurrentProcessId()) stacks[threads++].id = entry.th32ThreadID;
    CloseHandle(all);

    for (int i = 0; i < threads; ++i) {
        CONTEXT c {};
        if (stacks[i].id == GetCurrentThreadId()) {
            RtlCaptureContext(&c);
            stacks[i].count = walkStack(&c, stacks[i].at);
            continue;
        }
        const HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, stacks[i].id);
        if (!t) continue;
        if (SuspendThread(t) != static_cast<DWORD>(-1)) {
            c.ContextFlags = CONTEXT_FULL;
            if (GetThreadContext(t, &c)) stacks[i].count = walkStack(&c, stacks[i].at);
            ResumeThread(t);
        }
        CloseHandle(t);
    }

    char line[1024];
    const HANDLE self = GetCurrentProcess();
    bool names = false;
    for (int pass = 0; pass < 2; ++pass) {
        if (pass == 1) {
            SymSetOptions(SYMOPT_DEFERRED_LOADS | SYMOPT_UNDNAME);
            names = SymInitialize(self, nullptr, TRUE);
            if (!names) { say("Stapel: keine Namen (SymInitialize)\n"); return; }
        }
        for (int i = 0; i < threads; ++i) {
            std::snprintf(line, sizeof line, "%s Faden %lu%s, %d Stellen\n", names ? "Stapel" : "Adressen", stacks[i].id,
                          stacks[i].id == mainThread ? " (Hauptfaden)" : stacks[i].id == GetCurrentThreadId() ? " (dieser Bericht)" : "",
                          stacks[i].count);
            say(line);
            for (int k = 0; k < stacks[i].count; ++k) {
                const DWORD64 address = stacks[i].at[k];
                HMODULE module = nullptr;
                char path[MAX_PATH] = "?";
                if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                       reinterpret_cast<LPCSTR>(address), &module))
                    GetModuleFileNameA(module, path, MAX_PATH);
                const char *slash = std::strrchr(path, '\\');
                const char *file = slash ? slash + 1 : path;
                const unsigned long long offset = address - reinterpret_cast<DWORD64>(module);
                if (!names) {
                    std::snprintf(line, sizeof line, "  %s+0x%llx\n", file, offset);
                } else {
                    alignas(SYMBOL_INFO) char room[sizeof(SYMBOL_INFO) + 256] = {};
                    auto *symbol = reinterpret_cast<SYMBOL_INFO *>(room);
                    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
                    symbol->MaxNameLen = 255;
                    DWORD64 into = 0;
                    const bool known = SymFromAddr(self, address, &into, symbol);
                    std::snprintf(line, sizeof line, "  %s+0x%llx %s+0x%llx\n", file, offset, known ? symbol->Name : "?",
                                  static_cast<unsigned long long>(into));
                }
                say(line);
            }
        }
    }
#else
    (void)mainThread;
    say("Stapel: nur unter x64\n");
#endif
}

}  // namespace qtmux_test
#endif
