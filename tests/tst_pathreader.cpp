// QTMUX-171: Nimmt das, was gerade liest, einen eingefügten Pfad an? Reine Regeln, auch die für
// Windows, auf jeder Plattform.
#include <QtTest>

#include "PathReader.h"
#include "TestSpeaks.h"

using namespace qtmux::pathreader;

Q_DECLARE_METATYPE(qtmux::pathreader::Probe)

class TestPathReader : public QObject {
    Q_OBJECT

private slots:
    /// Zwei Belege, dass jemand mit einer Einfügung rechnet: die Klammer oder die Marke der Shell.
    void whoAccepts_data()
    {
        QTest::addColumn<Probe>("p");
        QTest::addColumn<bool>("accepts");
        QTest::addColumn<int>("why");
        const auto row = [](const char *tag, Probe p, Why why) {
            QTest::newRow(tag) << p << (why == Why::Accepted) << int(why);
        };
        const Probe shell{.local = true, .measured = true, .ownShell = true, .shell = true};
        const Probe program{.local = true, .promptSeen = true, .measured = true};
        const Probe windows{.local = true};
        const Probe remote{};
        const auto with = [](Probe p, bool frame, bool marks, bool running = false) {
            p.pasteFrame = frame;
            p.promptSeen = marks;
            p.commandRunning = running;
            return p;
        };
        row("Shell mit Marke, ohne Klammer (bash 3.2, dash)", with(shell, false, true), Why::Accepted);
        row("Shell mit Klammer, ohne Marke", with(shell, true, false), Why::Accepted);
        row("Shell ohne beides", with(shell, false, false), Why::NoShellMarks);
        // In bash meldet auch der Prompt selbst einen Befehlsbeginn: messbar zählt, wer das Terminal hält.
        row("Shell mit Marke, laut Marken beschäftigt", with(shell, false, true, true), Why::Accepted);
        row("Programm ohne Klammer, die Shell hat Marken", program, Why::NotAsked);
        row("Programm mit Klammer (Agent, vim)", with(program, true, true), Why::Accepted);
        // Dieselbe Gruppe, aber es liest nicht die Shell: `exec vim`, oder ein Programm ohne Auftragssteuerung.
        Probe replaced = with(shell, false, true);
        replaced.shell = false;
        row("Shell durch ein Programm ersetzt", replaced, Why::NotAsked);
        Probe inside = with(shell, false, true);
        inside.others = true;
        row("Programm in der Gruppe der Shell", inside, Why::NotAsked);
        // Verdeckte Abfrage: nie, auch wenn die Klammer von einem abgeschossenen Programm stehen blieb.
        for (const bool frame : {false, true}) {
            Probe secret = with(frame ? program : shell, frame, true);
            secret.hidesInput = true;
            row(frame ? "verdeckte Abfrage mit Klammer" : "verdeckte Abfrage der Shell", secret, Why::InputHidden);
        }
        Probe nested = program;
        nested.shell = true;
        row("verschachtelte Shell ohne Klammer", nested, Why::NotAsked);
        row("Windows ohne beides (cmd)", windows, Why::ReaderHidden);
        row("Windows mit Klammer", with(windows, true, false), Why::Accepted);
        row("Windows mit Marke (PowerShell)", with(windows, false, true), Why::Accepted);
        row("Windows, laut Marken läuft ein Befehl", with(windows, false, true, true), Why::ReaderHidden);
        row("SSH ohne beides", remote, Why::ReaderHidden);
        row("SSH mit Klammer", with(remote, true, false), Why::Accepted);
        row("SSH mit Marke", with(remote, false, true), Why::Accepted);
        row("SSH, laut Marken läuft ein Befehl", with(remote, false, true, true), Why::ReaderHidden);
    }
    void whoAccepts()
    {
        QFETCH(Probe, p);
        QFETCH(bool, accepts);
        QFETCH(int, why);
        const Target t = decide(p);
        QCOMPARE(t.accepts, accepts);
        QCOMPARE(int(t.why), why);
    }

    /// Ob der Pfad am Ziel gilt: sicher nur bei einer Shell und beim erkannten Agenten.
    void whereTheReaderIs()
    {
        Probe p{.local = true, .pasteFrame = true, .measured = true, .shell = true};
        QVERIFY(!decide(p).elsewhere && !decide(p).maybeElsewhere);
        p.shell = false;
        QVERIFY(decide(p).maybeElsewhere);        // vim, tmux, ssh: nicht zu unterscheiden
        p.knownAgent = true;
        QVERIFY(!decide(p).maybeElsewhere);
        QVERIFY(decide(Probe{.pasteFrame = true}).elsewhere);
        const Target windows = decide(Probe{.local = true, .pasteFrame = true});
        QVERIFY(!windows.elsewhere && !windows.maybeElsewhere);   // dort ließe sich nur raten
    }

    /// Wo ein Kern zeilenweise liest, verwirft er still, was zu lang ist. Die Hälfte bleibt für das, was
    /// schon dasteht, denn das weiß QTmux nicht.
    void lengthLimits()
    {
        Probe p{.local = true, .pasteFrame = true, .measured = true, .shell = true};
        QCOMPARE(decide(p).maxBytes, 0);
        p.lineLimit = 1024;
        QCOMPARE(decide(p).maxBytes, 512);
        p.shell = false;
        QCOMPARE(decide(p).maxBytes, kUnmeasuredLimit / 2);
        p.lineLimit = 0;
        QCOMPARE(decide(p).maxBytes, kUnmeasuredLimit / 2);
        p.knownAgent = true;
        QCOMPARE(decide(p).maxBytes, 0);
        QCOMPARE(decide(Probe{.pasteFrame = true}).maxBytes, kUnmeasuredLimit / 2);
    }
};

QTEST_GUILESS_MAIN(TestPathReader)
#include "tst_pathreader.moc"
