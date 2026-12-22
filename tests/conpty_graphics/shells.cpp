// MESSUNG, kein Test des Produkts (QTMUX-171): dieselben Handgriffe in einer echten Shell, einmal mit dem ConPTY des Systems, einmal
// mit einem geladenen. Je Handgriff drei Bilder: was unser Terminal aus dem Strom macht (`VtScreen`, umbrechend wie unter
// Windows), was die Konsole selbst für den Bildschirm hält (aus ihrem Puffer gelesen), und wie es mit der anderen Konsole aussieht.
//   shells <cmd|powershell|pwsh> <Berichtsdatei> <conpty.dll>
#include <windows.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QMap>
#include <QMutex>
#include <QRegularExpression>
#include <QStringList>

#include <atomic>
#include <cstdio>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "VtScreen.h"

using qtmux::VtScreen;

namespace {

std::wstring g_reportPath;
HANDLE g_job = nullptr;   // endet dieses Programm, enden die Shells mit

void say(const QString &line)
{
    // Jede Zeile gleich auf die Platte: Endet die Messung vorzeitig, steht da, wie weit sie kam.
    if (FILE *f = _wfopen(g_reportPath.c_str(), L"ab")) {
        const QByteArray b = line.toUtf8() + '\n';
        fwrite(b.constData(), 1, size_t(b.size()), f);
        fclose(f);
    }
}

struct Api {
    HRESULT (WINAPI *create)(COORD, HANDLE, HANDLE, DWORD, HPCON *) = CreatePseudoConsole;
    HRESULT (WINAPI *resize)(HPCON, COORD) = ResizePseudoConsole;
    void (WINAPI *close)(HPCON) = ClosePseudoConsole;
};

QString shown(const QByteArray &s, int limit)
{
    QString out;
    for (qsizetype i = 0; i < s.size(); ++i) {
        if (out.size() > limit) return out + QStringLiteral(" ... (%1 Bytes)").arg(s.size());
        const uchar c = uchar(s[i]);
        if (c == 0x1b) out += "<ESC>";
        else if (c >= 0x20 && c < 0x7f) out += QLatin1Char(char(c));
        else out += QStringLiteral("\\x%1").arg(c, 2, 16, QLatin1Char('0'));
    }
    return out;
}

/// Ein Bildschirm als Text, ohne Leerraum rechts, dazu der Cursor.
struct Picture {
    QStringList rows;
    int cursorRow = -1, cursorCol = -1;
    bool valid = false;
    bool operator==(const Picture &o) const { return rows == o.rows && cursorRow == o.cursorRow && cursorCol == o.cursorCol; }
};

struct Snapshot {
    QString name;
    Picture terminal, console;
    QByteArray stream;
    QString counted;                // fehlende und doppelte nummerierte Zeilen in Verlauf und Bildschirm
    qint64 firstMs = -1;            // bis zum ersten Byte nach dem Handgriff
};

QString trimmedRight(QString s)
{
    while (s.endsWith(QLatin1Char(' ')) || s.endsWith(QChar(0))) s.chop(1);
    return s;
}

class ShellRun {
public:
    ShellRun(const Api &api, const QString &command, int cols, int rows, bool reflow) : m_api(api), m_screen(rows, cols)
    {
        m_screen.setReflow(reflow);   // an wie jede Sitzung unter Windows; aus nur für die Gegenprobe
        QObject::connect(&m_screen, &VtScreen::outputToPty, &m_screen, [this](const QByteArray &answer) { write(answer); });
        HANDLE inRead = nullptr, outWrite = nullptr;
        CreatePipe(&inRead, &m_in, nullptr, 0);
        CreatePipe(&m_out, &outWrite, nullptr, 0);
        const HRESULT hr = api.create(COORD{short(cols), short(rows)}, inRead, outWrite, 0, &m_console);
        CloseHandle(inRead);
        CloseHandle(outWrite);
        if (FAILED(hr)) { error = QStringLiteral("Konsole abgelehnt, HRESULT 0x%1").arg(quint32(hr), 0, 16); return; }
        m_reader = CreateThread(nullptr, 0, readAll, this, 0, nullptr);
        SIZE_T size = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
        m_room.resize(size);
        STARTUPINFOEXW si{};
        si.StartupInfo.cb = sizeof si;
        si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(m_room.data());
        InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &size);
        UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, m_console, sizeof m_console, nullptr, nullptr);
        std::wstring line = command.toStdWString();
        m_since.start();
        if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, EXTENDED_STARTUPINFO_PRESENT, nullptr, L"C:\\", &si.StartupInfo, &m_process)) {
            error = QStringLiteral("Start gescheitert: %1").arg(GetLastError());
            return;
        }
        AssignProcessToJobObject(g_job, m_process.hProcess);
        DeleteProcThreadAttributeList(si.lpAttributeList);
    }
    ~ShellRun()
    {
        if (m_process.hProcess) {
            TerminateProcess(m_process.hProcess, 0);
            WaitForSingleObject(m_process.hProcess, 5000);
            CloseHandle(m_process.hThread);
            CloseHandle(m_process.hProcess);
        }
        if (m_console) m_api.close(m_console);   // danach endet der Lesefaden
        if (m_reader) {
            if (WaitForSingleObject(m_reader, 10000) == WAIT_TIMEOUT) say("  (Lesefaden haengt)");
            CloseHandle(m_reader);
        }
        CloseHandle(m_in);
        CloseHandle(m_out);
    }

    /// Bis `quietMs` lang nichts mehr kommt, und mindestens bis `until` auf dem Schirm steht (leer = egal). Falsch nach 20 s.
    bool settle(int quietMs = 700, const QString &until = {})
    {
        QElapsedTimer total, quiet;
        total.start();
        quiet.start();
        m_untilMs = -1;
        while (total.elapsed() < 20000) {
            if (pump()) {
                if (m_untilMs < 0 && !until.isEmpty() && m_screen.screenText().contains(until)) m_untilMs = m_since.elapsed();
                quiet.restart();
                continue;
            }
            if (quiet.elapsed() > quietMs && (until.isEmpty() || m_screen.screenText().contains(until))) return true;
            Sleep(5);
        }
        return false;
    }
    /// Was da ist, ins Terminal; dessen Antworten gehen dabei gleich zurück.
    bool pump()
    {
        QByteArray got;
        {
            const QMutexLocker lock(&m_mutex);
            got.swap(m_queue);
        }
        if (got.isEmpty()) return false;
        if (m_firstMs < 0) m_firstMs = m_since.elapsed();
        m_stream += got;
        m_screen.inputWrite(got);
        return true;
    }
    void write(const QByteArray &data)
    {
        DWORD n = 0;
        WriteFile(m_in, data.constData(), DWORD(data.size()), &n, nullptr);
    }
    void type(const QByteArray &data)
    {
        begin();
        write(data);
    }
    void begin()
    {
        m_stream.clear();
        m_firstMs = -1;
        m_since.restart();
    }
    /// Reihenfolge wie in `Session::resize`: erst der eigene Bildschirm, dann die Konsole.
    void resize(int cols, int rows)
    {
        begin();
        m_screen.setSize(rows, cols);
        m_api.resize(m_console, COORD{short(cols), short(rows)});
    }
    Snapshot snapshot(const QString &name)
    {
        Snapshot s;
        s.name = name;
        // Schon das Lesen bringt die neuere Konsole nach einer Größenänderung dazu, das Terminal nach dem Cursor zu fragen. Darum
        // läuft es daneben, während wir antworten, wie im Produkt, und zählt erst beim zweiten Mal.
        readWhilePumping();
        settle(200);
        s.console = readWhilePumping();
        settle(100);
        s.stream = m_stream;
        s.firstMs = m_firstMs;
        for (int r = 0; r < m_screen.rows(); ++r) {
            QString line;
            for (int c = 0; c < m_screen.cols(); ++c) {
                const qtmux::Cell cell = m_screen.cell(r, c);
                line += cell.text.isEmpty() ? QStringLiteral(" ") : cell.text;
                if (cell.width == 2) ++c;
            }
            s.terminal.rows << trimmedRight(line);
        }
        s.terminal.cursorRow = m_screen.cursor().y();
        s.terminal.cursorCol = m_screen.cursor().x();
        s.terminal.valid = true;
        const QString all = m_screen.scrollbackText() + QLatin1Char('\n') + m_screen.screenText();
        for (const auto &[word, last] : m_expected) {
            // Am Zeilenanfang; was dahinter steht, darf umbrochen sein.
            const QRegularExpression row(QStringLiteral("^%1 (\\d+)\\b").arg(word), QRegularExpression::MultilineOption);
            QMap<int, int> seen;
            for (auto it = row.globalMatch(all); it.hasNext();) ++seen[it.next().captured(1).toInt()];
            int missing = 0, doubled = 0;
            for (int i = 1; i <= last; ++i) { missing += seen.value(i) == 0; doubled += seen.value(i) > 1; }
            if (missing || doubled) s.counted += QStringLiteral(" | %1: %2 fehlen, %3 doppelt").arg(word).arg(missing).arg(doubled);
        }
        return s;
    }
    /// Ab jetzt müssen „<Wort> 1“ bis „<Wort> n“ je genau einmal in Verlauf und Bildschirm stehen.
    void expect(const QString &word, int last) { m_expected << std::pair(word, last); }
    void forget() { m_expected.clear(); }
    qint64 untilMs() const { return m_untilMs; }
    const VtScreen &screen() const { return m_screen; }
    QString error;

private:
    static DWORD WINAPI readAll(void *arg)
    {
        auto *self = static_cast<ShellRun *>(arg);
        char buf[8192];
        DWORD n = 0;
        while (ReadFile(self->m_out, buf, sizeof buf, &n, nullptr) && n) {
            const QMutexLocker lock(&self->m_mutex);
            self->m_queue.append(buf, qsizetype(n));
        }
        return 0;
    }
    Picture readWhilePumping()
    {
        Picture p;
        std::atomic_bool done = false;
        std::thread reader([&] { p = readConsole(); done = true; });
        while (!done) if (!pump()) Sleep(2);
        reader.join();
        return p;
    }
    /// Der Schirm, wie ihn die Konsole führt: kurz an sie anhängen und ihren Puffer lesen. Schreibt nichts.
    Picture readConsole()
    {
        Picture p;
        if (!AttachConsole(m_process.dwProcessId)) { p.rows << QStringLiteral("(nicht lesbar, Fehler %1)").arg(GetLastError()); return p; }
        SetConsoleCtrlHandler(nullptr, TRUE);
        const HANDLE out = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        CONSOLE_SCREEN_BUFFER_INFO info{};
        if (out != INVALID_HANDLE_VALUE && GetConsoleScreenBufferInfo(out, &info)) {
            const int width = info.dwSize.X;
            for (int r = info.srWindow.Top; r <= info.srWindow.Bottom; ++r) {
                // Mit Attributen: Die zweite Hälfte eines breiten Zeichens zählt so nicht als eigenes.
                std::vector<CHAR_INFO> cells(size_t(width) + 1);
                SMALL_RECT where{0, short(r), short(width - 1), short(r)};
                ReadConsoleOutputW(out, cells.data(), COORD{short(width), 1}, COORD{0, 0}, &where);
                QString line;
                for (int c = 0; c < width; ++c)
                    if (!(cells[size_t(c)].Attributes & COMMON_LVB_TRAILING_BYTE)) line += QChar(ushort(cells[size_t(c)].Char.UnicodeChar));
                p.rows << trimmedRight(line);
            }
            p.cursorRow = info.dwCursorPosition.Y - info.srWindow.Top;
            p.cursorCol = info.dwCursorPosition.X;
            p.valid = true;
        }
        if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
        FreeConsole();
        return p;
    }

    Api m_api;
    VtScreen m_screen;
    HPCON m_console = nullptr;
    HANDLE m_in = nullptr, m_out = nullptr, m_reader = nullptr;
    PROCESS_INFORMATION m_process{};
    std::vector<char> m_room;
    QMutex m_mutex;
    QByteArray m_queue, m_stream;
    QElapsedTimer m_since;
    qint64 m_firstMs = -1, m_untilMs = -1;
    QList<std::pair<QString, int>> m_expected;
};

constexpr int kSteps = 24;

/// Alle Handgriffe mit einer Konsole.
QList<Snapshot> drive(const Api &api, const QString &shell, bool reflow = true)
{
    const bool isCmd = shell == "cmd";
    const QString command = isCmd ? "cmd.exe /d" : shell + ".exe -NoLogo -NoProfile";
    QList<Snapshot> out;
    ShellRun run(api, command, 80, 25, reflow);
    if (!run.error.isEmpty()) { say("  FEHLER: " + run.error); return out; }
    const auto take = [&](const QString &name, bool settled) {
        out << run.snapshot(name);
        if (!settled) say("  NICHT ZUR RUHE GEKOMMEN: " + name);
    };
    // PowerShell braucht auf einem kalten Rechner lange; der Prompt endet mit „>“.
    const bool ready = run.settle(1500, "C:\\>");
    say(QStringLiteral("  Prompt nach %1 ms%2").arg(run.untilMs()).arg(ready ? "" : ", KEINER in 20 s"));
    take("1 Prompt nach dem Start", ready);
    const auto loop = [&](const QString &word, int n) {
        return (isCmd ? QString("for /l %i in (1,1,#) do @echo WORT %i") : QString("1..# | % { \"WORT $_\" }")).replace("#", QString::number(n)).replace("WORT", word).toUtf8() + "\r";
    };
    run.type(loop("Reihe", 12));
    take("2 Befehl mit zwoelf Zeilen", run.settle(900, "Reihe 12"));
    QByteArray longText;
    for (int i = 0; longText.size() < 120; ++i) longText += "wort" + QByteArray::number(i) + ' ';
    run.type("echo " + longText);
    take("3 lange Eingabe ueber den Rand", run.settle(900));
    run.type(QByteArray(70, '\x7f'));
    take("4 siebzig Zeichen zurueckgeloescht", run.settle(900));
    run.type("\r");
    take("5 abgeschickt", run.settle(900));
    run.type("cls\r");
    take("6 cls", run.settle(900));
    run.type(loop("Zeile", 40));
    run.expect("Zeile", 40);
    take("7 vierzig Zeilen, rollt", run.settle(900, "Zeile 40"));
    // Zeilen, an denen sich ein Umbruch entscheidet: genau voll, eins mehr, sehr lang, aufgefüllt, breite Zeichen, per Cursor verlassen.
    run.type("conpty_graphics_emitter --gemischt\r");
    run.expect("Misch", 16);
    take("8 gemischte Zeilen", run.settle(1200, "Misch 16"));
    run.type("echo halb getippt, laenger als das schmale Fenster gleich breit ist");
    take("9 halb getippt", run.settle(900));
    run.resize(50, 25);
    take("10 schmaler (50)", run.settle(1200));
    run.type("X");
    take("11 ein Zeichen dazu", run.settle(900));
    run.resize(110, 25);
    take("12 breiter (110)", run.settle(1200));
    run.type("Y");
    take("13 ein Zeichen dazu", run.settle(900));
    run.resize(80, 15);
    take("14 niedriger (80 x 15)", run.settle(1200));
    run.resize(80, 25);
    take("15 wieder hoeher (80 x 25)", run.settle(1200));
    // Ein gezogener Fensterrand: viele Größen, ohne dass jemand wartet.
    for (int cols = 78; cols >= 44; cols -= 2) { run.resize(cols, 25); run.pump(); Sleep(15); }
    for (int cols = 46; cols <= 80; cols += 2) { run.resize(cols, 25); run.pump(); Sleep(15); }
    take("16 am Rand gezogen, zurueck auf 80", run.settle(1500));
    run.type("\r");
    take("17 abgeschickt", run.settle(900));
    run.type("echo danach\r");
    take("18 naechster Befehl", run.settle(900));
    // Größe ändern, während etwas ausgibt.
    run.forget();
    run.type("cls\r");
    run.settle(700);
    run.type(loop("Lauf", 400));
    run.expect("Lauf", 400);
    for (int i = 0; i < 30; ++i) { Sleep(10); run.pump(); if (i % 5 == 4) run.resize(i % 10 == 4 ? 60 : 80, 25); }
    run.resize(80, 25);
    take("19 Groesse geaendert, waehrend 400 Zeilen kommen", run.settle(1500, "Lauf 400"));
    run.type("echo danach\r");
    take("20 naechster Befehl", run.settle(900));
    run.type("conpty_graphics_emitter --klassisch\r");
    take("21 Programm mit der klassischen Schnittstelle", run.settle(1200, "klassisch fertig"));
    run.forget();   // der andere Bildschirm zeigt sie nicht
    run.type("conpty_graphics_emitter --vollbild\r");
    take("22 Vollbildprogramm laeuft", run.settle(500, "VOLLBILD"));
    run.expect("Lauf", 400);
    take("23 und zurueck", run.settle(3500));
    run.type("echo ende\r");
    take("24 letzter Befehl", run.settle(900));
    return out;
}

void sayPicture(const char *title, const Picture &p)
{
    say(QStringLiteral("      %1, Cursor %2,%3").arg(QLatin1String(title)).arg(p.cursorRow).arg(p.cursorCol));
    qsizetype last = p.rows.size();
    while (last > 0 && p.rows.at(last - 1).isEmpty()) --last;
    for (qsizetype i = 0; i < last; ++i) say(QStringLiteral("      %1|%2").arg(i, 2).arg(p.rows.at(i)));
}

/// Je Handgriff ein Urteil und, wo etwas abweicht, die Bilder.
void judge(const Snapshot &s, bool withStream)
{
    const bool same = s.console.valid && s.terminal == s.console;
    int rows = 0;
    for (qsizetype i = 0; i < qMax(s.terminal.rows.size(), s.console.rows.size()); ++i) rows += s.terminal.rows.value(i) != s.console.rows.value(i);
    const bool cursor = s.terminal.cursorRow == s.console.cursorRow && s.terminal.cursorCol == s.console.cursorCol;
    say(QStringLiteral("    %1: %2 | erstes Byte %3 ms, %4 Bytes%5")
            .arg(s.name, !s.console.valid ? QStringLiteral("KONSOLE NICHT LESBAR") : same ? QStringLiteral("GLEICH wie die Konsole") : QStringLiteral("ANDERS als die Konsole: %1 Zeilen, Cursor %2").arg(rows).arg(cursor ? "gleich" : "ANDERS"))
            .arg(s.firstMs).arg(s.stream.size())
            .arg(s.counted));
    if (!same) {
        sayPicture("Terminal", s.terminal);
        sayPicture("Konsole", s.console);
    }
    if (withStream) say("      Strom: " + shown(s.stream, 1500));
}

DWORD WINAPI watchdog(void *)
{
    Sleep(290000);
    say("ZEITABLAUF, hier abgebrochen");
    ExitProcess(9);
}

int run(const QStringList &args)
{
    if (args.size() < 4) return 2;
    const QString shell = args.at(1);
    g_reportPath = args.at(2).toStdWString();
    const std::wstring dllPath = args.at(3).toStdWString();
    DeleteFileW(g_reportPath.c_str());
    CreateThread(nullptr, 0, watchdog, nullptr, 0, nullptr);
    g_job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(g_job, JobObjectExtendedLimitInformation, &limits, sizeof limits);

    Api loaded;
    const HMODULE dll = LoadLibraryExW(dllPath.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    loaded.create = dll ? reinterpret_cast<decltype(loaded.create)>(GetProcAddress(dll, "ConptyCreatePseudoConsole")) : nullptr;
    loaded.resize = dll ? reinterpret_cast<decltype(loaded.resize)>(GetProcAddress(dll, "ConptyResizePseudoConsole")) : nullptr;
    loaded.close = dll ? reinterpret_cast<decltype(loaded.close)>(GetProcAddress(dll, "ConptyClosePseudoConsole")) : nullptr;
    if (!loaded.create || !loaded.resize || !loaded.close) { say(QStringLiteral("Die geladene Konsole laesst sich nicht benutzen, Fehler %1").arg(GetLastError())); return 3; }

    say("#### " + shell);
    say("== System");
    const QList<Snapshot> a = drive(Api(), shell);
    for (const Snapshot &s : a) judge(s, false);
    say("== geladen");
    const QList<Snapshot> b = drive(loaded, shell);
    for (const Snapshot &s : b) judge(s, false);
    say("== System gegen geladen, jeweils im Terminal");
    int different = 0;
    for (qsizetype i = 0; i < qMin(a.size(), b.size()); ++i) {
        const bool same = a.at(i).terminal == b.at(i).terminal;
        different += !same;
        say(QStringLiteral("    %1: %2").arg(a.at(i).name, same ? "gleich" : "VERSCHIEDEN"));
        if (same) continue;
        sayPicture("System", a.at(i).terminal);
        sayPicture("geladen", b.at(i).terminal);
    }
    // Gegenprobe: ein Terminal, das nicht umbricht. Bleibt das Urteil auch dann „gleich“, sieht der Vergleich nichts.
    say("== Gegenprobe: geladen, das Terminal bricht nicht um");
    const QList<Snapshot> bad = drive(loaded, shell, false);
    for (const Snapshot &s : bad) say(QStringLiteral("    %1: %2%3").arg(s.name, s.terminal == s.console ? "gleich" : "ANDERS", s.counted));
    const auto agree = [](const QList<Snapshot> &l) { int n = 0; for (const Snapshot &s : l) n += s.console.valid && s.terminal == s.console; return n; };
    const auto counts = [](const QList<Snapshot> &l) { int n = 0; for (const Snapshot &s : l) n += !s.counted.isEmpty(); return n; };
    say(QStringLiteral("URTEIL %1: Terminal gleich Konsole: System %2/%3, geladen %4/%5, Gegenprobe %6/%7; Bilder mit fehlenden oder doppelten Zeilen: System %8, geladen %9")
            .arg(shell).arg(agree(a)).arg(a.size()).arg(agree(b)).arg(b.size()).arg(agree(bad)).arg(bad.size()).arg(counts(a)).arg(counts(b))
        + QStringLiteral("; beide Terminals verschieden in %1 Bildern").arg(different));
    say("== Stroeme");
    for (const auto *l : {&a, &b}) {
        say(l == &a ? "-- System" : "-- geladen");
        for (const Snapshot &s : *l) say("    " + s.name + ": " + shown(s.stream, 1200));
    }
    say("ENDE DER MESSUNG");
    // Blind, wenn kein Prompt kam oder die Konsole nie lesbar war.
    const auto works = [](const QList<Snapshot> &l) { return l.size() == kSteps && l.first().terminal.rows.join('\n').contains("C:\\>") && l.first().console.valid; };
    if (!works(a) || !works(b)) { say("KONTROLLE FEHLT: kein Prompt oder Konsole nicht lesbar, die Messung zaehlt nicht."); return 1; }
    if (agree(bad) == bad.size()) { say("GEGENPROBE STUMM: Auch ein Terminal, das nicht umbricht, gilt als gleich. Der Vergleich beweist nichts."); return 1; }
    say("Kontrolle in Ordnung.");
    return 0;
}

}  // namespace

/// Als GUI-Programm gebaut, damit es keine Konsole erbt (siehe run_detached.ps1).
int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    return run(app.arguments());
}
