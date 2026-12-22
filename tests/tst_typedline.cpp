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

    /// Eine zu lange Zeile startet keinen vermerkten Agenten, eine lange noch erlaubte schon.
    void sessionNotesNoCutOffStart()
    {
        Session s;
        s.setPresenceProbeForTest(Foreground::Shell, false);
        s.write("claude \"" + QByteArray(TypedLine::kMaxLength, 'x') + "\"\r");
        QCOMPARE(s.agentId(), QString());
        s.write("claude --model " + QByteArray(4000, 'x') + "\r");
        QCOMPARE(s.agentId(), QStringLiteral("claude"));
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
        s.writeFromUser(ask + "\r");
        // Zweimal: einmal steht es in der getippten Zeile, einmal in der Ausgabe.
        const auto dump = qScopeGuard([&s] {
            if (QTest::currentTestFailed()) qInfo("Schirm:\n%s", qPrintable(s.screen()->screenText()));
        });
        QTRY_VERIFY_WITH_TIMEOUT(s.screen()->screenText().count(QLatin1String("BEREIT")) >= 2, 10000);
        QTRY_VERIFY_WITH_TIMEOUT(pty->hidesInput(), 5000);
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
