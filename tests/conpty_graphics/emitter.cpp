// Läuft HINTER der Pseudo-Konsole (QTMUX-171, Messung): schreibt eine Folge und hält fest, was auf der Eingabe
// zurückkommt. Konsolenprogramm ohne Qt.
//   emitter <Datei mit den Bytes> <Datei für die Antwort> <Wartezeit in ms>
//   emitter --vollbild    wechselt für anderthalb Sekunden in den anderen Bildschirm und zurück
//   emitter --klassisch   schreibt mit Cursor-Positionen der alten Konsolen-Schnittstelle, ohne VT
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

/// Wie ein altes Programm: Position setzen, schreiben, ein Rechteck auf einmal, Cursor zurück unter alles.
static int classic()
{
    const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_SCREEN_BUFFER_INFO info{};
    DWORD n = 0;
    for (int i = 0; i < 5; ++i) WriteConsoleW(out, L"\r\n", 2, &n, nullptr);
    if (!GetConsoleScreenBufferInfo(out, &info)) return 7;
    const SHORT top = SHORT(info.dwCursorPosition.Y - 5);
    const wchar_t *words[] = {L"links oben", L"mitte", L"rechts"};
    const SHORT cols[] = {0, 20, 40};
    for (int i = 0; i < 3; ++i) {
        SetConsoleCursorPosition(out, COORD{cols[i], SHORT(top + i)});
        WriteConsoleW(out, words[i], DWORD(wcslen(words[i])), &n, nullptr);
    }
    CHAR_INFO block[6];
    for (int i = 0; i < 6; ++i) { block[i].Char.UnicodeChar = wchar_t(L'a' + i); block[i].Attributes = info.wAttributes; }
    SMALL_RECT where{10, SHORT(top + 3), 12, SHORT(top + 4)};
    WriteConsoleOutputW(out, block, COORD{3, 2}, COORD{0, 0}, &where);
    SetConsoleCursorPosition(out, COORD{0, SHORT(top + 5)});
    WriteConsoleW(out, L"klassisch fertig\r\n", 18, &n, nullptr);
    return 0;
}

static int fullscreen()
{
    const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0, n = 0;
    GetConsoleMode(out, &mode);
    SetConsoleMode(out, mode | ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    const std::wstring on = L"\x1b[?1049h\x1b[H\x1b[2JVOLLBILD\x1b[5;10Hin der Mitte", off = L"\x1b[?1049l";
    WriteConsoleW(out, on.data(), DWORD(on.size()), &n, nullptr);
    Sleep(1500);
    WriteConsoleW(out, off.data(), DWORD(off.size()), &n, nullptr);
    SetConsoleMode(out, mode);
    return 0;
}

int wmain(int argc, wchar_t **argv)
{
    if (argc == 2 && std::wstring(argv[1]) == L"--klassisch") return classic();
    if (argc == 2 && std::wstring(argv[1]) == L"--vollbild") return fullscreen();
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
