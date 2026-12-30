#include "Pty.h"

#if defined(Q_OS_WIN)

// ConPTY-Implementierung (Windows 10 1809+ / Build 17763).
//
// Architektur (analog zum forkpty-Pfad in UnixPty.cpp):
//   1. CreatePipe() für die Eingabe- und Ausgabe-Pipe der Pseudo-Konsole.
//   2. CreatePseudoConsole(size, hInputRead, hOutputWrite, 0, &hPC).
//   3. STARTUPINFOEX mit PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE (hängt den
//      Kindprozess an die Pseudo-Konsole; KEIN bInheritHandles/STARTF_USESTDHANDLES).
//   4. CreateProcessW() der Shell.
//   5. Lesen der Ausgabe-Pipe in einem dedizierten Reader-Thread (blockierendes
//      ReadFile). QSocketNotifier funktioniert auf Windows nicht für Pipes; statt
//      Overlapped I/O ist ein eigener Thread + queued Marshaling die robuste Lösung.
//   6. resize -> ResizePseudoConsole(); terminate -> Prozessbaum beenden +
//      ClosePseudoConsole() (löst EOF auf der Ausgabe-Pipe aus -> Reader endet).

#include "ProcessInfo.h"
#include "WindowsPtyTrace.h"

#include <windows.h>
#include <winternl.h>   // PEB, PROCESS_BASIC_INFORMATION, NtQueryInformationProcess

#include <QMap>
#include <QMetaObject>
#include <QProcessEnvironment>

#include <algorithm>
#include <atomic>
#include <thread>
#include <vector>

namespace qtmux {

struct Pty::Private {
    HPCON hPC = nullptr;
    HANDLE hInputWrite = nullptr;   // wir schreiben hierhin -> Pseudo-Konsole
    HANDLE hOutputRead = nullptr;   // wir lesen hier -> Ausgabe der Pseudo-Konsole
    PROCESS_INFORMATION pi {};
    LPPROC_THREAD_ATTRIBUTE_LIST attrList = nullptr;
    std::thread reader;
    std::thread waiter;             // wartet auf das Prozessende der Shell
    std::atomic<bool> stopping{false};
};

// --- Hilfsfunktionen --------------------------------------------------------

// Quoting eines einzelnen Arguments nach den CommandLineToArgvW-Regeln.
static QString quoteWinArg(const QString &arg) {
    if (!arg.isEmpty()
        && !arg.contains(QLatin1Char(' '))
        && !arg.contains(QLatin1Char('\t'))
        && !arg.contains(QLatin1Char('"'))) {
        return arg;
    }
    QString result = QStringLiteral("\"");
    int backslashes = 0;
    for (const QChar c : arg) {
        if (c == QLatin1Char('\\')) {
            ++backslashes;
        } else if (c == QLatin1Char('"')) {
            result.append(QString(backslashes * 2 + 1, QLatin1Char('\\')));
            result.append(c);
            backslashes = 0;
        } else {
            if (backslashes) { result.append(QString(backslashes, QLatin1Char('\\'))); backslashes = 0; }
            result.append(c);
        }
    }
    if (backslashes) result.append(QString(backslashes * 2, QLatin1Char('\\')));
    result.append(QLatin1Char('"'));
    return result;
}

static QString buildCommandLine(const QString &program, const QStringList &args) {
    QString cmd = quoteWinArg(program);
    for (const QString &a : args) cmd += QLatin1Char(' ') + quoteWinArg(a);
    return cmd;
}

// Erstellt einen UTF-16-Umgebungsblock: aktuelle Umgebung + Overrides ("KEY=VALUE"),
// alphabetisch (case-insensitive) sortiert, doppelt null-terminiert.
static std::vector<wchar_t> buildEnvironmentBlock(const QStringList &overrides) {
    QMap<QString, QString> envMap;   // QMap sortiert case-sensitive; wir normalisieren den Key
    QMap<QString, QString> keyCase;  // normalisierter Key -> Original-Schreibweise

    auto put = [&](const QString &key, const QString &value) {
        const QString norm = key.toUpper();
        envMap.insert(norm, value);
        keyCase.insert(norm, key);
    };

    for (const QString &kv : QProcessEnvironment::systemEnvironment().toStringList()) {
        const int eq = kv.indexOf(QLatin1Char('='));
        if (eq > 0) put(kv.left(eq), kv.mid(eq + 1));
    }
    for (const QString &kv : overrides) {
        const int eq = kv.indexOf(QLatin1Char('='));
        if (eq > 0) put(kv.left(eq), kv.mid(eq + 1));
    }

    std::vector<wchar_t> block;
    for (auto it = envMap.constBegin(); it != envMap.constEnd(); ++it) {
        const QString entry = keyCase.value(it.key()) + QLatin1Char('=') + it.value();
        const std::wstring w = entry.toStdWString();
        block.insert(block.end(), w.begin(), w.end());
        block.push_back(L'\0');
    }
    block.push_back(L'\0');   // abschließendes Null des Blocks
    return block;
}

// --- Pty --------------------------------------------------------------------

Pty::Pty(QObject *parent) : QObject(parent), d(new Private) {}

Pty::~Pty() {
    terminate();
    delete d;
}

bool Pty::start(const QString &program, const QStringList &args,
                int cols, int rows, const QStringList &env,
                const QString &workingDir, const QString &argv0) {
    Q_UNUSED(argv0)   // ConPTY kennt kein argv[0]-Login-Konzept (Unix-only).
    if (m_running) {
        m_lastError = QStringLiteral("PTY läuft bereits");
        return false;
    }

    HANDLE inRead = nullptr, inWrite = nullptr;
    HANDLE outRead = nullptr, outWrite = nullptr;

    if (!CreatePipe(&inRead, &inWrite, nullptr, 0)) {
        m_lastError = QStringLiteral("CreatePipe (Eingabe) fehlgeschlagen");
        return false;
    }
    if (!CreatePipe(&outRead, &outWrite, nullptr, 0)) {
        CloseHandle(inRead); CloseHandle(inWrite);
        m_lastError = QStringLiteral("CreatePipe (Ausgabe) fehlgeschlagen");
        return false;
    }

    const COORD size {
        static_cast<SHORT>(cols > 0 ? cols : 80),
        static_cast<SHORT>(rows > 0 ? rows : 24)
    };
    HRESULT hr = CreatePseudoConsole(size, inRead, outWrite, 0, &d->hPC);

    // Unsere Kopien der an die Pseudo-Konsole übergebenen Enden werden nicht mehr
    // gebraucht (CreatePseudoConsole hat sie dupliziert).
    CloseHandle(inRead);
    CloseHandle(outWrite);

    if (FAILED(hr)) {
        CloseHandle(inWrite); CloseHandle(outRead);
        d->hPC = nullptr;
        m_lastError = QStringLiteral("CreatePseudoConsole fehlgeschlagen (HRESULT 0x%1)")
                          .arg(static_cast<quint32>(hr), 0, 16);
        return false;
    }

    d->hInputWrite = inWrite;
    d->hOutputRead = outRead;

    // Attributliste mit dem Pseudo-Konsolen-Handle aufbauen.
    SIZE_T attrSize = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &attrSize);
    d->attrList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(
        HeapAlloc(GetProcessHeap(), 0, attrSize));
    if (!d->attrList
        || !InitializeProcThreadAttributeList(d->attrList, 1, 0, &attrSize)
        || !UpdateProcThreadAttribute(d->attrList, 0,
                                      PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE,
                                      d->hPC, sizeof(d->hPC), nullptr, nullptr)) {
        m_lastError = QStringLiteral("ProcThreadAttributeList-Aufbau fehlgeschlagen");
        if (d->attrList) { HeapFree(GetProcessHeap(), 0, d->attrList); d->attrList = nullptr; }
        ClosePseudoConsole(d->hPC); d->hPC = nullptr;
        CloseHandle(d->hInputWrite); d->hInputWrite = nullptr;
        CloseHandle(d->hOutputRead); d->hOutputRead = nullptr;
        return false;
    }

    STARTUPINFOEXW si {};
    si.StartupInfo.cb = sizeof(STARTUPINFOEXW);
    si.lpAttributeList = d->attrList;

    QString cmdLineStr = buildCommandLine(program, args);
    std::wstring cmdLineW = cmdLineStr.toStdWString();
    std::vector<wchar_t> cmdLine(cmdLineW.begin(), cmdLineW.end());
    cmdLine.push_back(L'\0');

    std::vector<wchar_t> envBlock = buildEnvironmentBlock(env);
    const std::wstring wWorkingDir = workingDir.toStdWString();

    const BOOL ok = CreateProcessW(
        nullptr,                       // Anwendung wird aus der Kommandozeile aufgelöst (PATH)
        cmdLine.data(),
        nullptr, nullptr,
        FALSE,                         // KEINE Handle-Vererbung (Pseudo-Konsole via Attribut)
        EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT,
        envBlock.data(),
        workingDir.isEmpty() ? nullptr : wWorkingDir.c_str(),
        &si.StartupInfo,
        &d->pi);

    if (!ok) {
        m_lastError = QStringLiteral("CreateProcessW fehlgeschlagen (GetLastError %1)")
                          .arg(static_cast<quint32>(GetLastError()));
        DeleteProcThreadAttributeList(d->attrList);
        HeapFree(GetProcessHeap(), 0, d->attrList); d->attrList = nullptr;
        ClosePseudoConsole(d->hPC); d->hPC = nullptr;
        CloseHandle(d->hInputWrite); d->hInputWrite = nullptr;
        CloseHandle(d->hOutputRead); d->hOutputRead = nullptr;
        return false;
    }

    m_pid = static_cast<qint64>(d->pi.dwProcessId);
    m_running = true;
    d->stopping = false;

    // Reader-Thread: blockierendes ReadFile, Daten per queued Connection an den
    // GUI-Thread marshalen.
    d->reader = std::thread([this]() {
        char buf[8192];
        for (;;) {
            DWORD n = 0;
            ptytrace::at(ptytrace::Step::ReaderReads);
            const BOOL r = ReadFile(d->hOutputRead, buf, sizeof(buf), &n, nullptr);
            if (!r || n == 0) break;
            QByteArray chunk(buf, static_cast<int>(n));
            QMetaObject::invokeMethod(this, [this, chunk]() {
                emit readyRead(chunk);
            }, Qt::QueuedConnection);
        }
    });

    // Waiter-Thread: erkennt das Ende der Shell. Anders als beim Unix-PTY (EOF auf
    // dem Master-FD) schließt conhost die Ausgabe-Pipe NICHT, wenn sich das Kind
    // selbst beendet (z. B. `exit`) — der Reader bekäme also kein EOF. Daher warten
    // wir direkt auf das Prozess-Handle und lösen dann das geordnete Ende aus.
    d->waiter = std::thread([this]() {
        WaitForSingleObject(d->pi.hProcess, INFINITE);
        if (d->stopping) return;   // terminate() läuft bereits
        QMetaObject::invokeMethod(this, [this]() {
            if (m_running) terminate();
        }, Qt::QueuedConnection);
    });

    return true;
}

qint64 Pty::write(const QByteArray &data) {
    if (!m_running || !d->hInputWrite) return -1;
    // Die Pipe ist synchron, WriteFile schreibt daher normalerweise vollstaendig.
    // Trotzdem defensiv schleifen, damit ein Teilschreibvorgang nicht still den Rest
    // verliert (analog zum Unix-Fix, QTMUX-28).
    qint64 total = 0;
    while (total < data.size()) {
        DWORD written = 0;
        if (!WriteFile(d->hInputWrite, data.constData() + total,
                       static_cast<DWORD>(data.size() - total), &written, nullptr))
            return total > 0 ? total : -1;
        if (written == 0) break;               // kein Fortschritt -> Abbruch
        total += static_cast<qint64>(written);
    }
    return total;
}

void Pty::flushPendingWrites() {
    // Windows braucht keinen Ausgangspuffer: WriteFile oben schreibt synchron
    // vollstaendig. Existiert nur, weil Pty::write() plattformneutral deklariert ist.
}

void Pty::resize(int cols, int rows) {
    if (!m_running || !d->hPC) return;
    const COORD size {
        static_cast<SHORT>(cols > 0 ? cols : 80),
        static_cast<SHORT>(rows > 0 ? rows : 24)
    };
    ResizePseudoConsole(d->hPC, size);
}

void Pty::terminate() {
    if (!m_running) return;
    m_running = false;
    d->stopping = true;

    // Nachfahren erfassen, solange der Baum intakt ist (analog zum Unix-Pfad),
    // damit auch Enkelprozesse mit beendet werden. 🔑 Als offene Griffe, nicht als Nummern: Bis
    // zum Beenden unten kann eine Nummer längst einem fremden Prozess gehören.
    procinfo::HeldTree tree;
    if (d->pi.hProcess) tree = procinfo::holdDescendants(d->pi.hProcess);

    // WICHTIG: Pseudo-Konsole ZUERST schließen. Das beendet die angehängten
    // Clients geordnet und lässt conhost die Ausgabe-Pipe schließen -> EOF, der
    // Reader-Thread kehrt aus ReadFile zurück. Beendet man den Prozess vorher
    // hart, hängt ClosePseudoConsole/der Reader (conhost gibt kein EOF) — das
    // war die Ursache mehrsekündiger Hänger beim Beenden.
    ptytrace::at(ptytrace::Step::ClosePseudoConsole);
    if (d->hPC) { ClosePseudoConsole(d->hPC); d->hPC = nullptr; }

    // Wurzelprozess hart beenden (falls er nicht ohnehin schon endet).
    if (d->pi.hProcess) TerminateProcess(d->pi.hProcess, 1);

    // Sicherheitsnetz: ein evtl. noch in ReadFile blockierender Reader wird
    // entkoppelt, dann beigetreten.
    if (d->reader.joinable()) {
        ptytrace::at(ptytrace::Step::CancelRead);
        CancelSynchronousIo(d->reader.native_handle());
        ptytrace::at(ptytrace::Step::JoinReader);
        d->reader.join();
    }
    // Waiter beitreten: WaitForSingleObject kehrt nach TerminateProcess (bzw. dem
    // bereits erfolgten Prozessende) zurück. d->stopping verhindert Rückruf-Schleifen.
    ptytrace::at(ptytrace::Step::JoinWaiter);
    if (d->waiter.joinable()) d->waiter.join();
    ptytrace::at(ptytrace::Step::Done);

    // Überlebende Nachfahren hart beenden.
    for (const auto &p : tree.proven) TerminateProcess(p.second.get(), 1);

    DWORD exitCode = 0;
    if (d->pi.hProcess) GetExitCodeProcess(d->pi.hProcess, &exitCode);

    if (d->hInputWrite) { CloseHandle(d->hInputWrite); d->hInputWrite = nullptr; }
    if (d->hOutputRead) { CloseHandle(d->hOutputRead); d->hOutputRead = nullptr; }
    if (d->pi.hThread)  { CloseHandle(d->pi.hThread);  d->pi.hThread = nullptr; }
    if (d->pi.hProcess) { CloseHandle(d->pi.hProcess); d->pi.hProcess = nullptr; }
    if (d->attrList) {
        DeleteProcThreadAttributeList(d->attrList);
        HeapFree(GetProcessHeap(), 0, d->attrList);
        d->attrList = nullptr;
    }

    m_pid = 0;
    emit finished(static_cast<int>(exitCode));
}

// ConPTY kennt keine Vordergrund-Prozessgruppe; die Session weicht dann auf die Marken
// der Shell-Integration aus (AgentPresence.h, Foreground::Unknown).
qint64 Pty::foregroundProcessGroup() const { return -1; }
bool Pty::hidesInput() const { return false; }   // ConPTY gibt den Eingabemodus nicht heraus
Pty::Mode Pty::mode() const { return Mode::Unknown; }
bool Pty::processGroupAlive(qint64) { return false; }
QString Pty::processName(qint64) { return {}; }

QString Pty::currentWorkingDirectory() const {
    // Arbeitsverzeichnis der Shell live aus ihrem PEB lesen (analog zum Unix-Pfad,
    // der proc_pidinfo/`/proc/<pid>/cwd` nutzt). cmd.exe/PowerShell aktualisieren beim
    // `cd` ihr eigenes PEB → wir bekommen das ZULETZT genutzte Verzeichnis, nicht nur
    // das Start-CWD. Kette: NtQueryInformationProcess → PEB → ProcessParameters →
    // CurrentDirectory.DosPath (UNICODE_STRING). NtQueryInformationProcess wird per
    // GetProcAddress aus ntdll geholt (kein zusätzliches Link-Abhängigkeit).
    if (!d->pi.hProcess) return {};

    using NtQIP_t = NTSTATUS(NTAPI *)(HANDLE, PROCESSINFOCLASS, PVOID, ULONG, PULONG);
    static const NtQIP_t NtQIP = reinterpret_cast<NtQIP_t>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess"));
    if (!NtQIP) return {};

    PROCESS_BASIC_INFORMATION pbi {};
    if (NtQIP(d->pi.hProcess, ProcessBasicInformation, &pbi, sizeof(pbi), nullptr) != 0
        || !pbi.PebBaseAddress)
        return {};

    // PEB lesen → Zeiger auf RTL_USER_PROCESS_PARAMETERS.
    PEB peb {};
    if (!ReadProcessMemory(d->pi.hProcess, pbi.PebBaseAddress, &peb, sizeof(peb), nullptr)
        || !peb.ProcessParameters)
        return {};

    // CurrentDirectory.DosPath (UNICODE_STRING) liegt bei Offset 0x38 in
    // RTL_USER_PROCESS_PARAMETERS (x64). winternl.h legt nur ImagePathName/CommandLine
    // offen, daher der feste Offset. Gilt für den x64↔x64-Fall (unser GUI-Prozess und
    // die Shell sind 64-bit); WOW64-Cross-Bitness wird bewusst nicht behandelt.
    constexpr SIZE_T kCurDirOffset = 0x38;
    UNICODE_STRING us {};
    const auto paramsAddr = reinterpret_cast<const char *>(peb.ProcessParameters);
    if (!ReadProcessMemory(d->pi.hProcess, paramsAddr + kCurDirOffset, &us, sizeof(us), nullptr)
        || !us.Buffer || us.Length == 0 || us.Length > 0x8000)
        return {};

    std::wstring buf(us.Length / sizeof(wchar_t), L'\0');
    if (!ReadProcessMemory(d->pi.hProcess, us.Buffer, buf.data(), us.Length, nullptr))
        return {};

    QString path = QString::fromWCharArray(buf.data(), int(us.Length / sizeof(wchar_t)));
    // Das CurrentDirectory endet konventionell mit „\" — bis auf den Laufwerks-Root
    // („C:\") abschneiden, damit es zum Start-workingDir-Format passt.
    while (path.endsWith(QLatin1Char('\\')) && path.size() > 3)
        path.chop(1);
    return path;
}

} // namespace qtmux

#endif // Q_OS_WIN
