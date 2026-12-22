// QTMUX-171: Wer liest einen gezogenen Pfad, und ist die Zeile davor belegt leer? Reine Regeln, darum
// laufen auch die Fälle ohne messbaren Vordergrund (Windows) auf jeder Plattform.
#include <QtTest>

#include "PathReader.h"
#include "TestSpeaks.h"

using namespace qtmux;
using pathreader::EmptyLine;
using pathreader::Probe;
using pathreader::Target;
using pathreader::Why;
using shellquote::Style;

class TestPathReader : public QObject {
    Q_OBJECT

    static Probe shell(const char *name = "zsh")
    {
        Probe p;
        p.local = true;
        p.foreground = 100;
        p.name = QString::fromLatin1(name);
        p.promptSeen = true;
        return p;
    }
    /// "A" = Prompt-Marke, "^C" = die Taste, sonst Bytes an das Programm.
    static EmptyLine run(const QList<QByteArray> &steps)
    {
        EmptyLine l;
        for (const QByteArray &s : steps) {
            if (s == "A") l.promptShown();
            else if (s == "^C") { l.sent("\x03"); l.interruptKey(); }
            else l.sent(s);
        }
        return l;
    }

private slots:
    void freeOnlyOnAProvenEmptyLineOfAShell()
    {
        Probe p = shell();
        QVERIFY(!pathreader::decide(p).accepts);
        QCOMPARE(pathreader::decide(p).why, Why::LineNotEmpty);
        p.promptSeen = false;
        QCOMPARE(pathreader::decide(p).why, Why::NoShellMarks);
        p.promptSeen = p.emptyLine = true;
        QVERIFY(pathreader::decide(p).accepts);
        QCOMPARE(pathreader::decide(p).style, Style::Posix);
        QCOMPARE(pathreader::decide(p).why, Why::Free);
        p.name = "fish";
        QCOMPARE(pathreader::decide(p).style, Style::Fish);
        for (const char *foreign : {"nu", "xonsh", "elvish", "csh", "tcsh"}) {
            p.name = foreign;
            const Target t = pathreader::decide(p);
            QVERIFY2(t.accepts && t.style == Style::Strict && t.why == Why::ShellUnknown, foreign);
        }
    }

    /// Wer weder den Prompt gemeldet noch die Klammer angefordert hat, bekommt nichts, in jeder Sitzung.
    /// Mit Klammer: die strenge Form. Eine Marke bei fremdem Vordergrund ändert daran nichts.
    void everyoneElseMustAskForAPaste()
    {
        QList<Probe> all;
        for (const char *name : {"sleep", "cat", "vim", "ssh", "node", "claude"}) all << shell(name);
        Probe script = shell("bash");
        script.others = true;
        Probe other;                       // SSH, seriell, Plugin
        Probe windows;
        windows.local = true;
        all << script << other << windows;
        for (Probe p : all) {
            for (const bool marked : {false, true}) {
                p.emptyLine = p.promptSeen = marked;
                p.pasteFrame = false;
                QVERIFY2(!pathreader::decide(p).accepts, qPrintable(p.name));
                p.pasteFrame = true;
                const Target t = pathreader::decide(p);
                QVERIFY2(t.accepts && t.style == Style::Strict && t.why != Why::Free, qPrintable(p.name));
            }
        }
    }

    void limitsAndTheOtherEnd()
    {
        Probe p = shell();
        QCOMPARE(pathreader::decide(p).maxBytes, 0);
        p.lineLimit = 1024;
        p.emptyLine = true;
        QCOMPARE(pathreader::decide(p).maxBytes, 1023);
        p.emptyLine = false;
        QCOMPARE(pathreader::decide(p).maxBytes, 512);
        QVERIFY(!pathreader::decide(p).elsewhere);
        QCOMPARE(pathreader::decide(Probe{}).maxBytes, pathreader::kUnmeasuredLimit);
        QVERIFY(pathreader::decide(Probe{}).elsewhere);
        Probe ssh = shell("ssh");
        QCOMPARE(pathreader::decide(ssh).maxBytes, pathreader::kUnmeasuredLimit);
        QVERIFY(pathreader::decide(ssh).elsewhere);
        Probe windows;
        windows.local = true;
        QCOMPARE(pathreader::decide(windows).maxBytes, pathreader::kUnmeasuredLimit);
        QVERIFY(!pathreader::decide(windows).elsewhere);
    }

    void emptyIsWhatThePromptProves()
    {
        QVERIFY(!run({}).proven() && !run({}).promptSeen());
        QVERIFY(run({"A"}).proven() && run({"A"}).promptSeen());
        QVERIFY(run({"A", "ls\r", "A"}).proven());
        QVERIFY(run({"A", "l", "s", "\r", "A"}).proven());
        QVERIFY(run({"A", "echo \"a b\"\r", "A", "\r", "A"}).proven());
        // Jedes einzelne Byte danach hebt den Beleg auf, gleich welches.
        for (int c = 0; c < 256; ++c) {
            EmptyLine l;
            l.promptShown();
            l.sent(QByteArray(1, char(c)));
            QVERIFY2(!l.proven(), qPrintable(QString::number(c)));
        }
        QVERIFY(run({"A", "A"}).proven());          // neu gezeichnet, nichts getippt
        QVERIFY(!run({"A", "echo \"", "A"}).proven());   // nachgeahmt oder neu gezeichnet: Der Text steht noch da
    }

    /// Steht nach dem Enter noch etwas aus, gilt keine Marke mehr, auch die übernächste nicht.
    void typedAheadIsNeverEmpty()
    {
        const QList<QList<QByteArray>> cases{
            {"sleep 9\r", "echo \""},             // vorausgetippt, noch nicht abgeschickt
            {"sleep 9\r", "echo \"\r"},           // schon abgeschickt
            {"true\recho \"\r"}, {"true\necho \"\n"}, {"true\r\n"},   // in einem Schreibvorgang
            {"vim\r", "i\"\r", ":q\r"},            // Eingaben an ein Programm
        };
        for (const auto &c : cases) {
            QList<QByteArray> steps{"A"};
            steps += c;
            for (int prompts = 0; prompts < 4; ++prompts) {
                steps << "A";
                QVERIFY2(!run(steps).proven(), c.last().constData());
            }
            steps << "x\r" << "A";
            QVERIFY(!run(steps).proven());
            steps << "^C" << "A";
            QVERIFY(run(steps).proven());
        }
        QVERIFY(!run({"echo \"\r", "A", "A"}).proven());   // vor dem ersten Prompt
    }

    void onlyTheKeyInterrupts()
    {
        QVERIFY(!run({"A", "a\rb\r", "\x03", "A"}).proven());            // als Text (Einfügung, MCP)
        QVERIFY(!run({"A", "a\rb\r", "^C", "echo \"\r", "A"}).proven());  // gleich danach weitergetippt
        QVERIFY(!run({"A", "^C", "^C", "A"}).proven());                  // der zweite Prompt steht noch aus
        QVERIFY(run({"A", "^C", "^C", "A", "^C", "A"}).proven());
    }
};

QTEST_GUILESS_MAIN(TestPathReader)
#include "tst_pathreader.moc"
