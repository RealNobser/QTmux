// Läuft HINTER der Pseudo-Konsole (QTMUX-171, Messung): schreibt eine Folge und hält fest, was auf der Eingabe
// zurückkommt. Konsolenprogramm ohne Qt.
//   emitter <Datei mit den Bytes> <Datei für die Antwort> <Wartezeit in ms>
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <string>

static std::string slurp(const wchar_t *path)
{
    std::string out;
    if (FILE *f = _wfopen(path, L"rb")) {
        char buf[65536];
        while (const size_t n = fread(buf, 1, sizeof buf, f)) out.append(buf, n);
        fclose(f);
    }
    return out;
}

static HANDLE g_in;
static std::string g_got;

static DWORD WINAPI readInput(void *)
{
    char buf[4096];
    DWORD n = 0;
    while (ReadFile(g_in, buf, sizeof buf, &n, nullptr) && n) g_got.append(buf, n);
    return 0;
}

int wmain(int argc, wchar_t **argv)
{
    if (argc < 4) return 2;
    // Ausdrücklich die Pseudo-Konsole, nicht geerbte Standardgriffe.
    const HANDLE out = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    g_in = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (out == INVALID_HANDLE_VALUE || g_in == INVALID_HANDLE_VALUE) return 3;
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    DWORD mode = 0;
    GetConsoleMode(out, &mode);
    if (!SetConsoleMode(out, mode | ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING)) return 4;
    if (!SetConsoleMode(g_in, ENABLE_VIRTUAL_TERMINAL_INPUT)) return 5;   // roh: keine Zeilen, kein Echo
    CreateThread(nullptr, 0, readInput, nullptr, 0, nullptr);

    const std::string bytes = slurp(argv[1]);
    for (size_t at = 0; at < bytes.size();) {
        DWORD n = 0;
        const DWORD part = DWORD(bytes.size() - at > 4096 ? 4096 : bytes.size() - at);
        if (!WriteFile(out, bytes.data() + at, part, &n, nullptr) || !n) return 6;
        at += n;
    }
    Sleep(DWORD(_wtoi(argv[3])));
    if (FILE *f = _wfopen(argv[2], L"wb")) {
        fwrite(g_got.data(), 1, g_got.size(), f);
        fclose(f);
    }
    ExitProcess(0);   // der Lesefaden wartet noch
}
