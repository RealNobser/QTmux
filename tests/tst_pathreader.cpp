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
        QVERIFY(pathreader::decide(p).lineEditor);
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

    /// Gemessen gilt nur, was QTmux kennt: eine Shell oder der erkannte Agent. Alles andere kann
    /// weiterreichen: kleinste Grenze und der Hinweis dazu.
    void onlyKnownReadersCountAsHere()
    {
        for (const char *name : {"tmux", "screen", "sudo", "script", "picocom", "minicom", "ssh", "vim", "node", "neues-programm"}) {
            Probe p = shell(name);
            p.pasteFrame = true;
            const Target t = pathreader::decide(p);
            QVERIFY2(t.maybeElsewhere && !t.elsewhere, name);
            QCOMPARE(t.maxBytes, pathreader::kUnmeasuredLimit - 12);
            p.knownAgent = true;
            QVERIFY2(!pathreader::decide(p).maybeElsewhere && pathreader::decide(p).maxBytes == 0, name);
        }
        QVERIFY(!pathreader::decide(shell()).maybeElsewhere);
        QVERIFY(pathreader::decide(Probe{}).elsewhere);
        Probe windows;
        windows.local = true;
        QVERIFY(!pathreader::decide(windows).elsewhere && !pathreader::decide(windows).maybeElsewhere);
        QCOMPARE(pathreader::decide(windows).maxBytes, pathreader::kUnmeasuredLimit);
        QCOMPARE(pathreader::decide(windows).why, Why::ReaderHidden);
    }

    /// Gezählt, nicht geraten: Grenze minus dem, was seit dem letzten Enter hinausging, minus der Klammer.
    void limitIsWhatIsLeft()
    {
        Probe p = shell("dash");
        QCOMPARE(pathreader::decide(p).maxBytes, 0);   // liest selbst
        p.lineLimit = 1024;
        QCOMPARE(pathreader::decide(p).maxBytes, 1023);
        QVERIFY(!pathreader::decide(p).lineEditor);
        p.typed = 100;
        QCOMPARE(pathreader::decide(p).maxBytes, 923);
        p.pasteFrame = true;
        QCOMPARE(pathreader::decide(p).maxBytes, 911);
        p.typed = 5000;
        QCOMPARE(pathreader::decide(p).maxBytes, 1);   // nichts passt mehr, und nicht „keine Grenze“
        QCOMPARE(run({"A", "abc", "de"}).length(), 5);
        QCOMPARE(run({"A", "abc\rde"}).length(), 2);
        QCOMPARE(run({"A", "abc\r"}).length(), 0);
        QCOMPARE(run({"A", "abc", "^C"}).length(), 0);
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
