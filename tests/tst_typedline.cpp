#include <QtTest>
#include <QStandardPaths>

#include "PtyBackend.h"
#include "Session.h"
#include "TypedLine.h"
#include "VtScreen.h"

using namespace qtmux;

/// Die für die Agentenerkennung mitgeführte Eingabezeile: begrenzt, und nichts, solange das Terminal
/// Eingaben verbirgt.
class TestTypedLine : public QObject {
    Q_OBJECT

    static TypedLine::Step feed(TypedLine &l, const QByteArray &data)
    {
        TypedLine::Step s = TypedLine::Step::Editing;
        for (const char c : data) s = l.input(c);
        return s;
    }

private slots:
    void lineIsRebuilt()
    {
        TypedLine l;
        QCOMPARE(feed(l, "clude\x7f\x7f\x7f\x7f" "laude -c"), TypedLine::Step::Editing);
        QCOMPARE(l.text(), QStringLiteral("claude -c"));
        QCOMPARE(feed(l, "\r"), TypedLine::Step::Submitted);
        QCOMPARE(l.text(), QStringLiteral("claude -c"));   // bis der Aufrufer sie verwirft
        l.discard();
        feed(l, "\x7f" "abc\x03" "x");
        QCOMPARE(l.text(), QStringLiteral("x"));   // Strg-C verwirft
    }

    void lengthIsLimited()
    {
        TypedLine l;
        const QByteArray full = "claude " + QByteArray(TypedLine::kMaxLength - 7, 'a');
        feed(l, full);
        QCOMPARE(l.text().size(), TypedLine::kMaxLength);   // genau die Grenze geht noch
        feed(l, "b");
        QVERIFY(l.text().isEmpty());
        feed(l, "claude");   // der Rest der zu langen Zeile ist kein neuer Anfang
        QVERIFY(l.text().isEmpty());
        QCOMPARE(feed(l, "\r"), TypedLine::Step::Submitted);
        QVERIFY(l.text().isEmpty());
        l.discard();
        feed(l, "claude");
        QCOMPARE(l.text(), QStringLiteral("claude"));
    }

    /// An der Sitzung: genau die Grenze ist noch ein Agentenstart, ein Zeichen mehr nicht, auch nicht,
    /// wenn der Mensch danach zurücklöscht. Die nächste Zeile zählt wieder.
    void sessionNotesNoCutOffStart()
    {
        const auto line = [](qsizetype n) { return "claude " + QByteArray(n - 7, 'x'); };
        Session over;
        over.setPresenceProbeForTest(Foreground::Shell, false);
        over.write(line(TypedLine::kMaxLength + 1) + "\r");
        QCOMPARE(over.agentId(), QString());
        over.write(line(TypedLine::kMaxLength + 1) + QByteArray(8000, '\x7f') + "\r");
        QCOMPARE(over.agentId(), QString());
        over.write("claude\r");
        QCOMPARE(over.agentId(), QStringLiteral("claude"));
        Session exact;
        exact.setPresenceProbeForTest(Foreground::Shell, false);
        exact.write(line(TypedLine::kMaxLength) + "\r");
        QCOMPARE(exact.agentId(), QStringLiteral("claude"));
        QCOMPARE(exact.agentCommand().size(), TypedLine::kMaxLength);
    }

    void hiddenInputIsNeverKept_data()
    {
        QTest::addColumn<QString>("shell");
        QTest::addColumn<QByteArray>("ask");   // Zeile, die eine verborgene Eingabe erwartet
        QTest::newRow("sh, stty -echo") << "sh" << QByteArray("stty -echo; printf BEREIT; read x; stty echo; echo; echo FERTIG");
        QTest::newRow("bash, read -s") << "bash" << QByteArray("printf BEREIT; read -s x; echo; echo FERTIG");
        QTest::newRow("zsh, read -s") << "zsh" << QByteArray("printf BEREIT; read -s x; echo; echo FERTIG");
    }
    void hiddenInputIsNeverKept()
    {
#if defined(Q_OS_WIN)
        QSKIP("ConPTY gibt den Eingabemodus nicht heraus; unter Windows gilt nur die Laengengrenze.");
#else
        QFETCH(QString, shell);
        QFETCH(QByteArray, ask);
        const QString path = QStandardPaths::findExecutable(shell);
        if (path.isEmpty()) QSKIP("Diese Shell gibt es hier nicht.");
        auto *pty = new PtyBackend;
        pty->setProgram(path);
        if (shell == QLatin1String("zsh")) pty->setArguments({QStringLiteral("-f")});
        if (shell == QLatin1String("bash")) pty->setArguments({QStringLiteral("--norc"), QStringLiteral("--noprofile")});
        pty->setExtraEnv({QStringLiteral("PS1=PROMPT> "), QStringLiteral("ENV=")});
        Session s;
        s.attachBackend(pty, Session::Type::Shell, 80, 24);
        s.start(80, 24);
        const auto sees = [&s](const char *text) { return s.screen()->screenText().contains(QLatin1String(text)); };
        QTRY_VERIFY_WITH_TIMEOUT(sees("PROMPT>"), 10000);
        // Am Prompt wird mitgeführt wie bisher, auch wenn die Shell selbst zeichnet (zsh, bash).
        s.writeFromUser("claud");
        QVERIFY(!pty->hidesInput());
        QCOMPARE(s.typedLineForTest(), QStringLiteral("claud"));
        // Zurück mit der Rücktaste, nicht mit Strg-C: Das verwirft auch, was die Shell noch nicht gelesen hat.
        s.writeFromUser(QByteArray(5, '\x7f'));
        QVERIFY(s.typedLineForTest().isEmpty());
        s.writeFromUser("sleep 1; " + ask + "\r");
        // Vorausgetippt, solange noch alles sichtbar ist: Das wird mitgeführt.
        s.writeFromUser("vorab");
        QCOMPARE(s.typedLineForTest(), QStringLiteral("vorab"));
        // Zweimal: einmal steht es in der getippten Zeile, einmal in der Ausgabe.
        const auto dump = qScopeGuard([&s] {
            if (QTest::currentTestFailed()) qInfo("Schirm:\n%s", qPrintable(s.screen()->screenText()));
        });
        QTRY_VERIFY_WITH_TIMEOUT(s.screen()->screenText().count(QLatin1String("BEREIT")) >= 2, 10000);
        QTRY_VERIFY_WITH_TIMEOUT(pty->hidesInput(), 5000);
        // Auch, was vor dem Umschalten schon mitgeführt war, ist mit der ersten Taste fort.
        s.writeFromUser("x");
        QVERIFY(s.typedLineForTest().isEmpty());
        for (const char *part : {"geh", "eim", "claude"}) {
            s.writeFromUser(part);
            QVERIFY(s.typedLineForTest().isEmpty());
        }
        s.writeFromUser("\r");
        QTRY_VERIFY_WITH_TIMEOUT(s.screen()->screenText().count(QLatin1String("FERTIG")) >= 2, 10000);
        QCOMPARE(s.agentId(), QString());
        QVERIFY(!s.screen()->screenText().contains(QStringLiteral("geheim")));   // es war wirklich verborgen
        // Danach geht es weiter wie vorher.
        QTRY_VERIFY_WITH_TIMEOUT(!pty->hidesInput(), 5000);
        s.writeFromUser("ls");
        QCOMPARE(s.typedLineForTest(), QStringLiteral("ls"));
        s.shutdown();
#endif
    }
};

QTEST_GUILESS_MAIN(TestTypedLine)
#include "tst_typedline.moc"
