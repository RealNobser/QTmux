#include <QtTest>

#include "TestSpeaks.h"

#include "Pty.h"
#include "WindowsPtyTrace.h"

#include <atomic>
#include <memory>
#include <thread>
#include <vector>

using qtmux::Pty;
using qtmux::ptytrace::Step;

// Nur Windows (QTMUX-200): Kehrt `Pty::terminate` immer zurück? Es wartet an drei Stellen ohne Grenze. Dieses Programm
// MISST das nur. Bleibt ein Schließen länger als 15 s stehen, nennt es die Stelle, schreibt die Stapel aller Fäden und
// endet mit 72; ein Faden, der ewig wartet, ließe sich nicht zurückholen.
//
// In ctest zwei Tests, damit ein Hänger im einen Fall den anderen nicht verdeckt.
namespace {

constexpr int kStuckMs = 15000;
std::atomic<int> s_step{int(Step::Done)};
std::atomic<ULONGLONG> s_since{0};
std::atomic<int> s_round{0};
std::atomic<bool> s_hold{false};
/// 0 = der Lesefaden war nicht hier, 1 = er las erst nach CancelSynchronousIo, 2 = so weit kam terminate nicht
std::atomic<int> s_late{0};
HANDLE s_joining = nullptr;

const char *stepName(int s)
{
    switch (Step(s)) {
    case Step::ReaderReads: return "ReadFile";
    case Step::ClosePseudoConsole: return "ClosePseudoConsole";
    case Step::CancelRead: return "CancelSynchronousIo";
    case Step::JoinReader: return "reader.join()";
    case Step::JoinWaiter: return "waiter.join()";
    case Step::Done: return "fertig";
    }
    return "?";
}

void hook(Step s)
{
    if (s == Step::ReaderReads) {   // läuft im Lesefaden
        if (s_hold.exchange(false)) s_late = WaitForSingleObject(s_joining, 10000) == WAIT_OBJECT_0 ? 1 : 2;
        return;
    }
    s_since = GetTickCount64();
    s_step = int(s);
    if (s == Step::JoinReader) SetEvent(s_joining);
}

void watch()
{
    for (;;) {
        Sleep(200);
        const int step = s_step;
        if (step == int(Step::Done) || GetTickCount64() - s_since < ULONGLONG(kStuckMs)) continue;
        char line[200];
        std::snprintf(line, sizeof line, "\nPTY-SCHLIESSEN HÄNGT seit %d s in %s, Runde %d", kStuckMs / 1000, stepName(step), s_round.load());
        qtmux_test::rawWrite(line);
        qtmux_test::sayFunction();
        qtmux_test::sayStacks(qtmux_test::rawWrite, qtmux_test::s_mainThread);
        qtmux_test::quitNow(72);
    }
}

}  // namespace

class TestPtyClose : public QObject {
    Q_OBJECT
private slots:
    void initTestCase()
    {
        s_joining = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        QVERIFY(s_joining);
        qtmux::ptytrace::g_hook = hook;
        std::thread(watch).detach();
    }

    /// Der feste Fall: Der Lesefaden beginnt mit ReadFile erst, wenn CancelSynchronousIo schon vorbei ist.
    void theReaderStartsAfterTheCancel()
    {
        s_hold = true;
        s_late = 0;
        ResetEvent(s_joining);
        Pty pty;
        QVERIFY2(pty.start(QStringLiteral("cmd.exe"), {}, 80, 24), qPrintable(pty.lastError()));
        QElapsedTimer t;
        t.start();
        pty.terminate();
        qInfo("Schließen dauerte %lld ms", static_cast<long long>(t.elapsed()));
        if (s_late == 2)
            QSKIP("ClosePseudoConsole kehrte 10 s lang nicht zurück, solange niemand las: Der Fall kommt auf diesem Windows nicht vor");
        QCOMPARE(s_late.load(), 1);
    }

    /// Viele Runden: je drei Terminals öffnen und gleich wieder schließen, wie es test_sessiongroups tut.
    void openAndCloseAgainAndAgain()
    {
        const QStringList programs{QStringLiteral("powershell.exe"), QStringLiteral("cmd.exe")};
        const int pauses[] = {0, 0, 1, 5, 20, 100};
        QElapsedTimer all;
        all.start();
        qint64 longest = 0;
        for (; all.elapsed() < 40000; ++s_round) {
            const int n = s_round;
            std::vector<std::unique_ptr<Pty>> open;
            for (int i = 0; i < 3; ++i) {
                open.push_back(std::make_unique<Pty>());
                QVERIFY2(open.back()->start(programs.at(n % 2), {}, 80, 24), qPrintable(open.back()->lastError()));
            }
            Sleep(DWORD(pauses[n % 6]));
            for (auto &p : open) {
                QElapsedTimer t;
                t.start();
                p.reset();
                longest = qMax(longest, t.elapsed());
            }
            QCoreApplication::processEvents();
        }
        qInfo("%d Runden zu je drei Terminals, längstes Schließen %lld ms", s_round.load(), static_cast<long long>(longest));
        QVERIFY(s_round > 0);
    }
};

QTEST_GUILESS_MAIN(TestPtyClose)
#include "tst_ptyclose.moc"
