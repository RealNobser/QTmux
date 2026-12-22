// QTMUX-171: Wer liest einen gezogenen Pfad, und ist die Zeile davor sicher ohne offene Anführung?
// Reine Regeln, darum läuft auch der Windows-Zweig auf jeder Plattform.
#include <QtTest>

#include "PathReader.h"

using namespace qtmux;
using pathreader::LineTrack;
using pathreader::Probe;
using pathreader::Target;
using shellquote::Style;

class TestPathReader : public QObject {
    Q_OBJECT

    static Probe shell(const char *name = "zsh")
    {
        Probe p;
        p.localShell = true;
        p.own = 100;
        p.foreground = 100;
        p.name = QString::fromLatin1(name);
        p.lineClean = true;
        return p;
    }

private slots:
    void theShellCountsOnlyWithItsOwnWord()
    {
        Probe p = shell();
        QCOMPARE(pathreader::decide(p).style, Style::Unknown);   // steht vielleicht in `read`
        QVERIFY(pathreader::decide(p).accepts);
        p.atPrompt = true;
        QCOMPARE(pathreader::decide(p).style, Style::Posix);
        p.name = "fish";
        QCOMPARE(pathreader::decide(p).style, Style::Fish);
        p.name = "nu";
        QCOMPARE(pathreader::decide(p).style, Style::Unknown);
        p.name = "bash";
        p.others = true;   // ein Skript: darin liest etwas anderes
        QVERIFY(!pathreader::decide(p).accepts);
        p.pasteFrame = true;
        QVERIFY(pathreader::decide(p).accepts);
        QCOMPARE(pathreader::decide(p).style, Style::Unknown);
    }

    void otherProgramsMustWantAPaste()
    {
        for (const char *name : {"sleep", "cat", "vim", "ssh"}) {
            Probe p = shell(name);
            p.foreground = 200;
            p.atPrompt = true;   // auch eine Marke ändert nichts
            QVERIFY2(!pathreader::decide(p).accepts, name);
            p.pasteFrame = true;
            const Target t = pathreader::decide(p);
            QVERIFY(t.accepts);
            QCOMPARE(t.style, Style::Unknown);
            QCOMPARE(t.elsewhere, qstrcmp(name, "ssh") == 0);
        }
    }

    void anAgentCountsWhileItHoldsTheTerminal()
    {
        Probe p = shell("node");
        p.foreground = 300;
        p.agentGroup = 300;
        QVERIFY(!pathreader::decide(p).accepts);   // ohne Einfügeklammer nichts
        p.pasteFrame = true;
        p.lineClean = false;                       // sein Eingabefeld ist keine Shell-Zeile
        QCOMPARE(pathreader::decide(p).style, Style::Posix);
        QVERIFY(pathreader::decide(p).lineClean);
        p.foreground = 301;                        // er ist fort, etwas anderes läuft
        QCOMPARE(pathreader::decide(p).style, Style::Unknown);
        QVERIFY(!pathreader::decide(p).lineClean);
        // Der Agent ist das Programm der Sitzung.
        Probe own = shell("node");
        own.programIsAgent = true;
        own.pasteFrame = true;
        QCOMPARE(pathreader::decide(own).style, Style::Posix);
        own.foreground = 101;
        QCOMPARE(pathreader::decide(own).style, Style::Unknown);
    }

    /// Windows: Der Vordergrund ist nicht messbar, also gilt immer die strenge Schreibweise, gleich
    /// welche Shell gestartet wurde und was sie meldet.
    void windowsIsAlwaysStrict()
    {
        Probe p;
        p.localShell = true;
        p.own = 100;
        p.atPrompt = true;
        p.lineClean = true;
        QCOMPARE(pathreader::decide(p).style, Style::Unknown);
        QVERIFY(pathreader::decide(p).accepts);
        p.programIsAgent = true;
        QVERIFY(!pathreader::decide(p).accepts);
        p.pasteFrame = true;
        QVERIFY(pathreader::decide(p).accepts);
        QCOMPARE(pathreader::decide(p).style, Style::Unknown);
    }

    void theOtherEndIsNamed()
    {
        Probe p;
        p.atPrompt = p.lineClean = true;
        const Target t = pathreader::decide(p);   // SSH, seriell, Plugin
        QVERIFY(t.elsewhere && t.accepts && t.lineClean);
        QCOMPARE(t.style, Style::Unknown);
    }

    void lineStaysCleanWithoutQuotes()
    {
        LineTrack l;
        QVERIFY(l.clean() && !l.atPrompt());
        l.feed("ls -l ~/Bilder/Jörg *.png; cat ");
        l.feed("\x7f\x7f\x15\x1b[D\x1b[H\x01\x1b[200~plan.md\x1b[201~");
        QVERIFY(l.clean());
        for (const char *bad : {"'", "\"", "`", "\\", "$(", "<<E", "!!", "\t", "\x1b[C", "\x1bOC", "\x1b[F", "\x1bOF", "\x05", "\x06", "\x1b[A", "\x1b", "\x19", "\x12", "“", "‘", "^"}) {
            LineTrack t;
            t.feed("echo ");
            t.feed(bad);
            QVERIFY2(!t.clean(), bad);
            t.feed("\r");
            QVERIFY2(!t.clean(), bad);   // die Fortsetzungszeile steht noch in der Anführung
            t.feed("\x03");
            QVERIFY2(t.clean(), bad);
        }
    }

    void promptClearsUnlessSomethingWasTypedAhead()
    {
        LineTrack l;
        l.promptShown();
        QVERIFY(l.atPrompt());
        l.feed("echo \"a b\"\r");
        QVERIFY(!l.atPrompt() && !l.clean());
        l.commandStarted();
        l.promptShown();
        QVERIFY(l.atPrompt() && l.clean());
        // Während des Kommandos vorausgetippt: steht schon in der neuen Zeile.
        l.feed("sleep 9\r");
        l.commandStarted();
        l.feed("echo \"");
        l.promptShown();
        QVERIFY(!l.clean());
        // Schon abgeschickt: Die Shell liest sie gleich, der Prompt gehört noch zum Kommando davor.
        l.feed("\x03");
        l.promptShown();
        l.feed("sleep 9\r");
        l.commandStarted();
        l.feed("echo \"\r");
        l.promptShown();
        QVERIFY(!l.atPrompt() && !l.clean());
        // Beide Zeilen in einem Schreibvorgang, bevor die Shell den Beginn meldet.
        for (const QByteArray &lines : {QByteArray("true\recho \"\r"), QByteArray("sleep 1\rtrue\recho \"\r")}) {
            LineTrack t;
            t.promptShown();
            t.feed(lines);
            for (int done = 1; done < lines.count('\r'); ++done) {
                t.commandStarted();
                t.promptShown();
                QVERIFY2(!t.atPrompt() && !t.clean(), lines.constData());
            }
            t.feed("\x03");   // erst damit ist es wieder klar
            t.promptShown();
            QVERIFY(t.atPrompt() && t.clean());
        }
        // Zwei harmlose Zeilen: Nach beiden Prompts ist es klar.
        LineTrack two;
        two.feed("true\rtrue\r");
        two.promptShown();
        QVERIFY(!two.atPrompt());
        two.promptShown();
        QVERIFY(two.atPrompt());
        // In einem eingebauten Befehl: kein Prompt.
        LineTrack r;
        r.promptShown();
        r.feed("read x\r");
        r.commandStarted();
        QVERIFY(!r.atPrompt());
        QCOMPARE(r.length(), 0);
        r.feed("abc");
        QCOMPARE(r.length(), 3);
    }
};

QTEST_GUILESS_MAIN(TestPathReader)
#include "tst_pathreader.moc"
