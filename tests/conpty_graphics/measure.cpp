// MESSUNG, kein Test des Produkts (QTMUX-171): Welche Grafik-Folgen lässt ConPTY durch, und kommen Antworten beim
// Programm an? Je Folge zweimal: so, wie QTmux die Pseudo-Konsole anlegt (flags 0), und mit dem Durchreich-Modus
// (PSEUDOCONSOLE_PASSTHROUGH_MODE, 0x8; nicht dokumentiert, je nach Windows abgelehnt oder ohne Wirkung).
//   measure <emitter.exe> <Berichtsdatei> [<conpty.dll>]
// Mit dem dritten Wort misst es dieselben Fälle mit der Konsole aus dieser DLL (und OpenConsole.exe daneben) statt mit der des Systems.
// Endet nur dann mit einem Fehler, wenn die KONTROLLE fehlt: Kommt nicht einmal einfacher Text an, ist die Messung blind.
#include <windows.h>

#include <cstdio>
#include <string>
#include <vector>

namespace {

struct Case {
    const char *name;
    std::string sent;
    const char *needle;       // steht es so im Strom, kam die Folge an
    std::string reply;        // das schreibt ein Terminal als Antwort zurück
    const char *replyNeedle;  // steht es so in der Eingabe des Programms, kam die Antwort an
};

const wchar_t *g_reportPath = nullptr;

// Die Konsole, gegen die gemessen wird: die des Systems oder eine geladene.
HRESULT (WINAPI *g_create)(COORD, HANDLE, HANDLE, DWORD, HPCON *) = CreatePseudoConsole;
HRESULT (WINAPI *g_resize)(HPCON, COORD) = ResizePseudoConsole;
void (WINAPI *g_close)(HPCON) = ClosePseudoConsole;

void say(const std::string &line)
{
    // Jede Zeile gleich auf die Platte: Endet die Messung vorzeitig, steht da, wie weit sie kam.
    if (FILE *f = _wfopen(g_reportPath, L"ab")) {
        fwrite((line + "\n").data(), 1, line.size() + 1, f);
        fclose(f);
    }
}

std::string shown(const std::string &s, size_t limit = 700)
{
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (out.size() > limit) { out += " ... (" + std::to_string(s.size()) + " Bytes)"; break; }
        const unsigned char c = s[i];
        char b[8];
        if (c == 0x1b) out += "<ESC>";
        else if (c == '\\') out += "\\\\";
        else if (c >= 0x20 && c < 0x7f) out += char(c);
        else { snprintf(b, sizeof b, "\\x%02x", c); out += b; }
    }
    return out;
}

std::wstring tempFile(const wchar_t *name)
{
    wchar_t dir[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    return std::wstring(dir) + L"qtmux-conpty-" + std::to_wstring(GetCurrentProcessId()) + L"-" + name;
}

void spit(const std::wstring &path, const std::string &data)
{
    if (FILE *f = _wfopen(path.c_str(), L"wb")) {
        fwrite(data.data(), 1, data.size(), f);
        fclose(f);
    }
}

std::string slurp(const std::wstring &path)
{
    std::string out;
    if (FILE *f = _wfopen(path.c_str(), L"rb")) {
        char buf[65536];
        while (const size_t n = fread(buf, 1, sizeof buf, f)) out.append(buf, n);
        fclose(f);
    }
    return out;
}

struct Reader {
    HANDLE pipe;
    std::string got;
};

DWORD WINAPI readAll(void *arg)
{
    auto *r = static_cast<Reader *>(arg);
    char buf[65536];
    DWORD n = 0;
    while (ReadFile(r->pipe, buf, sizeof buf, &n, nullptr) && n) r->got.append(buf, n);
    return 0;
}

/// Was die Pseudo-Konsole aus `sent` macht; `input` bekommt, was beim Programm ankam. Leer mit Grund in `error`.
std::string pass(const std::wstring &emitter, const std::string &sent, const std::string &reply, DWORD flags, std::string *input, std::string *error, bool resize = false)
{
    const std::wstring src = tempFile(L"aus.bin"), back = tempFile(L"ein.bin");
    spit(src, sent);
    DeleteFileW(back.c_str());

    HANDLE inRead = nullptr, inWrite = nullptr, outRead = nullptr, outWrite = nullptr;
    CreatePipe(&inRead, &inWrite, nullptr, 0);
    CreatePipe(&outRead, &outWrite, nullptr, 0);
    HPCON pc = nullptr;
    const HRESULT hr = g_create(COORD{100, 30}, inRead, outWrite, flags, &pc);
    CloseHandle(inRead);
    CloseHandle(outWrite);
    if (FAILED(hr)) {
        char b[80];
        snprintf(b, sizeof b, "CreatePseudoConsole abgelehnt, HRESULT 0x%08lx", static_cast<unsigned long>(hr));
        *error = b;
        CloseHandle(inWrite);
        CloseHandle(outRead);
        return {};
    }
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<char> room(size);
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof si;
    si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(room.data());
    InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &size);
    UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, pc, sizeof pc, nullptr, nullptr);

    std::wstring cmd = L"\"" + emitter + L"\" \"" + src + L"\" \"" + back + L"\" 1500";
    PROCESS_INFORMATION pi{};
    Reader reader{outRead, {}};
    const HANDLE thread = CreateThread(nullptr, 0, readAll, &reader, 0, nullptr);
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr, &si.StartupInfo, &pi)) {
        *error = "CreateProcess gescheitert: " + std::to_string(GetLastError());
    } else {
        // Die Antwort kommt, wenn die Folge sicher durch ist und das Programm noch liest.
        if (WaitForSingleObject(pi.hProcess, 700) == WAIT_TIMEOUT && !reply.empty()) {
            DWORD n = 0;
            WriteFile(inWrite, reply.data(), DWORD(reply.size()), &n, nullptr);
        }
        // Eine Größenänderung lässt die Konsole neu malen: Was bleibt von einem Bild?
        if (resize) {
            reader.got += "[[GROESSE]]";   // nur eine Marke; der Lesefaden schreibt hier gerade nicht
            g_resize(pc, COORD{90, 25});
        }
        if (WaitForSingleObject(pi.hProcess, 60000) == WAIT_TIMEOUT) {
            *error = "Programm endete nicht";
            TerminateProcess(pi.hProcess, 99);
        }
        DWORD code = 0;
        GetExitCodeProcess(pi.hProcess, &code);
        if (code && error->empty()) *error = "Programm endete mit " + std::to_string(code);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        Sleep(200);   // der letzte Bildaufbau der Konsole
    }
    DeleteProcThreadAttributeList(si.lpAttributeList);
    g_close(pc);   // danach endet der Lesefaden
    if (WaitForSingleObject(thread, 10000) == WAIT_TIMEOUT) *error += " (Lesefaden haengt)";
    CloseHandle(thread);
    CloseHandle(inWrite);
    CloseHandle(outRead);
    *input = slurp(back);
    DeleteFileW(src.c_str());
    DeleteFileW(back.c_str());
    return reader.got;
}

std::string registry(const wchar_t *name)
{
    wchar_t w[128] = {};
    DWORD size = sizeof w;
    const wchar_t *key = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    DWORD number = 0, numberSize = sizeof number;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, key, name, RRF_RT_REG_DWORD, nullptr, &number, &numberSize) == ERROR_SUCCESS) return std::to_string(number);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, key, name, RRF_RT_REG_SZ, nullptr, w, &size) != ERROR_SUCCESS) return "?";
    std::string out;
    for (const wchar_t *p = w; *p; ++p) out += *p < 128 ? char(*p) : '?';
    return out;
}

std::string repeat(const std::string &s, size_t n)
{
    std::string out;
    while (n--) out += s;
    return out;
}

}  // namespace

static int run(int argc, wchar_t **argv)
{
    if (argc < 3) return 2;
    g_reportPath = argv[2];
    DeleteFileW(g_reportPath);
    if (argc > 3) {
        const HMODULE dll = LoadLibraryExW(argv[3], nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        g_create = dll ? reinterpret_cast<decltype(g_create)>(GetProcAddress(dll, "ConptyCreatePseudoConsole")) : nullptr;
        g_resize = dll ? reinterpret_cast<decltype(g_resize)>(GetProcAddress(dll, "ConptyResizePseudoConsole")) : nullptr;
        g_close = dll ? reinterpret_cast<decltype(g_close)>(GetProcAddress(dll, "ConptyClosePseudoConsole")) : nullptr;
        if (!g_create || !g_resize || !g_close) {
            spit(argv[2], "Die geladene Konsole laesst sich nicht benutzen, Fehler " + std::to_string(GetLastError()) + "\n");
            return 3;
        }
        say("GELADENE KONSOLE, nicht die des Systems");
    }
    const std::string E = "\x1b", ST = "\x1b\\";
    // 200 KB in Stücken zu 4096 Zeichen, wie Kitty sie verlangt. Jedes Stück trägt seine Nummer: So zeigt sich, ob eines fehlt.
    std::string chunks;
    constexpr int kChunks = 50;
    for (int i = 0; i < kChunks; ++i) {
        char mark[16];
        snprintf(mark, sizeof mark, "TEIL%04d", i);
        chunks += E + "_G" + (i ? "" : "a=T,f=24,s=200,v=256,") + "m=" + (i + 1 < kChunks ? "1" : "0") + ";" + mark + repeat("A", 4088) + ST;
    }
    const std::string sixelHead = E + "Pq\"1;1;10;12#0;2;100;0;0#0";
    const std::vector<Case> cases = {
        {"Kontrolle: Text und Farbe", E + "[38;2;1;2;3mKONTROLLE" + E + "[m", "KONTROLLE", "ANTWORT", "ANTWORT"},
        {"Kitty: Bild zeigen (APC)", "vor" + E + "_Ga=T,f=24,s=1,v=1,c=4,r=2;AAAA" + ST + "nach", "_Ga=T", "", nullptr},
        {"Kitty: Frage, ob es geht", "vor" + E + "_Gi=31,s=1,v=1,a=q,t=d,f=24;AAAA" + ST + "nach", "_Gi=31", E + "_Gi=31;OK" + ST, "_Gi=31;OK"},
        {"Kitty: Platzhalter U+10EEEE", E + "[38;5;42m\xF4\x8E\xBB\xAE\xCC\x85\xCC\x85" + E + "[m", "\xF4\x8E\xBB\xAE\xCC\x85\xCC\x85", "", nullptr},
        {"Kitty: 200 KB in 50 Stuecken", "vor" + chunks + "nach", "TEIL0049", "", nullptr},
        {"Sixel: klein (DCS)", "vor" + sixelHead + "~~~~~~~~~~$-~~~~~~~~~~$-" + ST + "nach", "Pq", "", nullptr},
        {"Sixel: 200 KB", "vor" + sixelHead + repeat("~~~~~~~~~~$", 18000) + "ENDE" + ST + "nach", "ENDE", "", nullptr},
        {"iTerm2: Bild (OSC 1337)", "vor" + E + "]1337;File=inline=1;size=3:AAAA\x07nach", "]1337;File", "", nullptr},
        {"DA1: Frage nach Sixel", "vor" + E + "[cnach", "[c", E + "[?62;4;22c", "?62;4;22c"},
        {"XTSMGRAPHICS: Farbregister", "vor" + E + "[?1;1;0Snach", "?1;1;0S", E + "[?1;0;256S", "?1;0;256S"},
        {"CSI 16 t: Zellgroesse", "vor" + E + "[16tnach", "[16t", E + "[6;18;9t", "6;18;9t"},
        {"tmux-Huelle (DCS tmux;)", "vor" + E + "Ptmux;" + E + E + "_Ga=T,f=24,s=1,v=1;AAAA" + E + E + "\\" + ST + "nach", "tmux;", "", nullptr},
    };

    say("Windows " + registry(L"DisplayVersion") + ", Build " + registry(L"CurrentBuildNumber") + "." + registry(L"UBR") + ", " + registry(L"ProductName"));
    bool blind = false;
    for (const DWORD flags : {DWORD(0)}) {   // 8 (Durchreichen) brachte im ersten Lauf Zeile für Zeile dasselbe
        say("");
        say("== flags " + std::to_string(flags) + (flags ? " (Durchreichen)" : " (wie QTmux heute)"));
        for (const Case &c : cases) {
            std::string input, error;
            const DWORD start = GetTickCount();
            const std::string got = pass(argv[1], c.sent, c.reply, flags, &input, &error);
            const DWORD took = GetTickCount() - start;   // der Sender wartet selbst 1500 ms
            const bool through = got.find(c.needle) != std::string::npos;
            std::string line = std::string(through ? "KOMMT AN  " : "FEHLT     ") + c.name + " | gesendet " + std::to_string(c.sent.size()) + " B, im Strom " + std::to_string(got.size()) + " B, " + std::to_string(took) + " ms";
            if (c.replyNeedle) line += input.find(c.replyNeedle) != std::string::npos ? " | Antwort KOMMT AN" : " | Antwort FEHLT";
            // Steht die Folge an ihrem Platz, zwischen „vor“ und „nach“? Sonst ließe sich ein Bild nicht platzieren.
            const size_t before = got.find("vor"), at = got.find(c.needle), after = got.find("nach");
            if (through && c.sent.rfind("vor", 0) == 0) line += before < at && at < after && after != std::string::npos ? " | Reihenfolge stimmt" : " | Reihenfolge FALSCH";
            if (c.sent.find("TEIL0000") != std::string::npos) {
                int have = 0;
                for (int i = 0; i < kChunks; ++i) {
                    char mark[16];
                    snprintf(mark, sizeof mark, "TEIL%04d", i);
                    have += got.find(mark) != std::string::npos;
                }
                line += " | Stuecke " + std::to_string(have) + "/" + std::to_string(kChunks) + (got.find(chunks) != std::string::npos ? ", byte-genau" : ", veraendert");
            }
            if (!error.empty()) line += " | FEHLER: " + error;
            say(line);
            say("    Strom:   " + shown(got));
            if (!input.empty()) say("    Eingabe: " + shown(input, 200));
            if (flags == 0 && &c == &cases.front()) blind = !through;
            if (flags && got.empty() && !error.empty()) break;   // abgelehnt: für alle Folgen gleich
        }
    }
    // Zweite Reihe: OSC 1337 ist der einzige Weg, der durchkommt. Wie groß darf es sein, und was geschieht darum herum?
    say("");
    say("== OSC 1337 und Verwandte, flags 0");
    const auto exact = [&](const std::string &name, const std::string &osc) {
        std::string input, error;
        const DWORD start = GetTickCount();
        const std::string got = pass(argv[1], "vor" + osc + "nach", "", 0, &input, &error);
        const DWORD took = GetTickCount() - start;
        // Am Ende steht BEL oder ST; ConPTY darf das eine durch das andere ersetzen.
        const std::string body = osc.substr(0, osc.find_last_not_of("\x07\x1b\\") + 1);
        const size_t at = got.find(body.substr(0, 12)), whole = got.find(body), after = got.find("nach");
        size_t same = 0;
        if (at != std::string::npos) while (same < body.size() && at + same < got.size() && got[at + same] == body[same]) ++same;
        say(std::string(whole != std::string::npos ? "GANZ      " : at != std::string::npos ? "GEKUERZT  " : "FEHLT     ") + name + " | gesendet " + std::to_string(osc.size()) + " B, gleich bis " + std::to_string(same)
            + " B, im Strom " + std::to_string(got.size()) + " B, " + std::to_string(took) + " ms" + (after == std::string::npos ? " | \"nach\" FEHLT" : after > at ? "" : " | Reihenfolge FALSCH") + (error.empty() ? "" : " | FEHLER: " + error));
        if (at != std::string::npos) say("    dahinter: " + shown(got.substr(at + same), 120));
    };
    for (const size_t kb : {4, 64, 200, 1024, 4096, 16384})
        exact("OSC 1337 in einem Stueck, " + std::to_string(kb) + " KB", E + "]1337;File=inline=1;size=" + std::to_string(kb * 768) + ":" + repeat("ABCD", kb * 256) + "\x07");
    exact("OSC 1337 mit ST statt BEL, 200 KB", E + "]1337;File=inline=1;size=3:" + repeat("ABCD", 51200) + ST);
    exact("unbekannte Nummer 7777, 200 KB", E + "]7777;" + repeat("ABCD", 51200) + "\x07");
    exact("OSC 9;4 (Fortschritt, bekannt)", E + "]9;4;1;50\x07");
    {   // mehrteilig, wie iTerm2 es für große Bilder vorsieht
        std::string all = E + "]1337;MultipartFile=inline=1;size=153600\x07";
        constexpr int kParts = 200;
        for (int i = 0; i < kParts; ++i) {
            char mark[16];
            snprintf(mark, sizeof mark, "TEIL%04d", i);
            all += E + "]1337;FilePart=" + mark + repeat("ABCD", 254) + "\x07";
        }
        all += E + "]1337;FileEnd\x07";
        std::string input, error;
        const std::string got = pass(argv[1], "vor" + all + "nach", "", 0, &input, &error);
        int have = 0, ordered = 0;
        size_t last = 0;
        for (int i = 0; i < kParts; ++i) {
            char mark[16];
            snprintf(mark, sizeof mark, "TEIL%04d", i);
            const size_t at = got.find(mark);
            if (at == std::string::npos) continue;
            ++have;
            if (at >= last) ++ordered;
            last = at;
        }
        say("mehrteilig, 200 Teile zu 1 KB | angekommen " + std::to_string(have) + ", in Reihenfolge " + std::to_string(ordered) + (got.find(all) != std::string::npos ? ", byte-genau am Stueck" : ", etwas dazwischen")
            + (got.find("FileEnd") != std::string::npos ? "" : " | FileEnd FEHLT") + (error.empty() ? "" : " | FEHLER: " + error));
    }
    // Der Platz: ConPTY weiß nichts vom Bild. Wo steht der Text danach, und übermalt es die Fläche?
    const std::string image = E + "]1337;File=inline=1;height=4;size=3:BILD\x07";
    const auto place = [&](const char *name, const std::string &sent, bool resize) {
        std::string input, error;
        say(std::string("PLATZ     ") + name);
        say("    Strom:   " + shown(pass(argv[1], sent, "", 0, &input, &error, resize), 3000) + (error.empty() ? "" : " | FEHLER: " + error));
    };
    place("Bild, dann vier Zeilen Platz vom Programm, dann Text", "oben\r\n" + image + "\r\n\r\n\r\n\r\nunten", false);
    place("erst Platz schaffen, vier hoch, Bild, wieder hinunter", "oben\r\n\n\n\n\n" + E + "[4A" + image + E + "[4Bunten", false);
    place("Bild, dann 40 Zeilen (rollt)", "oben\r\n" + image + "\r\n\r\n\r\n\r\n" + repeat("zeile\r\n", 40), false);
    place("Bild am unteren Rand", repeat("zeile\r\n", 29) + image + "\r\n\r\n\r\n\r\nunten", false);
    place("Bild, dann neue Fenstergroesse", "oben\r\n" + image + "\r\n\r\n\r\n\r\nunten", true);
    place("Bild im Alternativpuffer, dann zurueck", E + "[?1049h" + E + "[H" + image + "\r\n\r\nunten" + E + "[?1049l", false);
    // Was test_conptyreplay voraussetzt: Beginn mit Löschen, Fortsetzungen am Rand, und was eine neue Größe malt. 100 Spalten.
    const std::string full = repeat("A", 100);
    place("Umbruch: volle Zeile mit Zeilenende, volle ohne, 150 am Stueck", full + "\r\nnach1\r\n" + full + "nach2\r\n" + repeat("B", 150) + "\r\nnach3", false);
    place("Umbruch: volle Zeile, dann Cursor hinunter, dann Position", full + "\r" + E + "[Bnach1\r\n" + full + E + "[6;1Hnach2", false);
    place("Umbruch: 99 Zeichen und ein breites", repeat("A", 99) + "\xE4\xB8\x80" "nach", false);
    std::string numbered;
    for (int i = 1; i <= 40; ++i) numbered += "Zeile " + std::to_string(i) + "\r\n";
    place("40 Zeilen, dann neue Groesse", numbered, true);
    place("lange Zeile, dann schmaler", repeat("C", 150) + "\r\nende", true);
    say(blind ? "KONTROLLE FEHLT: Die Messung ist blind, ihre Ergebnisse zaehlen nicht." : "Kontrolle kam an.");
    say("ENDE DER MESSUNG");
    return blind ? 1 : 0;
}

/// GUI-Programm, damit es keine Konsole erbt (siehe run_detached.ps1); die Argumente kommen darum so.
int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int) { return run(__argc, __wargv); }
