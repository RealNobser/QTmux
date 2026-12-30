#include <QtTest>

#include "PtyBackend.h"
#include "Session.h"
#include "VtScreen.h"

using namespace qtmux;

// Startzeilen einer SSH-Sitzung (Login-Skript des Profils, Startzeile eines wiederhergestellten Agenten) gehen nie in eine Frage,
// die ssh vor der Anmeldung stellt (QTMUX-254). ssh ist hier nachgestellt: Solange es fragt, steht das Terminal im Zeilenbetrieb,
// nach der Anmeldung schaltet es auf Rohbetrieb (an OpenSSH 10.6p1 gemessen).
class TestLoginScript : public QObject {
    Q_OBJECT
    static PtyBackend *program(const QString &script)
    {
        auto *pty = new PtyBackend;
        pty->setProgram(QStringLiteral("/bin/sh"));
        pty->setArguments({QStringLiteral("-c"), script});
        return pty;
    }
    // Was die Sitzung nach der Anmeldung bekommt, zeigt `cat -v`; ein Wagenrücklauf steht darin als ^M.
    static constexpr const char *kShell = "stty raw -echo; printf 'SHELL\\r\\n'; exec cat -v";

private slots:
    void init()
    {
#ifndef Q_OS_UNIX
        QSKIP("Der Betrieb des Terminals ist nur unter Unix lesbar.");
#endif
    }

    void nothingGoesIntoAQuestion_data()
    {
        QTest::addColumn<QString>("ask");
        QTest::addColumn<QStringList>("answers");
        const QString hidden = QStringLiteral("printf 'Password: '; stty -echo; read a; stty echo; printf '\\nGOT<%s>\\n' \"$a\"; ");
        const QString open = QStringLiteral("printf 'Continue?'; read a; printf 'GOT<%s>\\n' \"$a\"; ");
        const QString code = QString(open).replace(QStringLiteral("Continue?"), QStringLiteral("Code:"));
        QTest::newRow("Passwort") << hidden << QStringList{"geheim"};
        QTest::newRow("Hostschlüssel") << open << QStringList{"yes"};
        QTest::newRow("Hostschlüssel, Passwort, Code") << open + hidden + code << QStringList{"yes", "geheim", "123456"};
    }
    void nothingGoesIntoAQuestion()
    {
        QFETCH(QString, ask);
        QFETCH(QStringList, answers);
        Session s;
        s.setLoginScript(QStringLiteral("cd /srv\nmake"));
        s.attachBackend(program(ask + kShell), Session::Type::Ssh, 80, 24);
        s.start(80, 24);
        for (const QString &a : answers) {
            const QString question = a == u"yes" ? QStringLiteral("Continue?") : a == u"geheim" ? QStringLiteral("Password:") : QStringLiteral("Code:");
            QTRY_VERIFY2(s.screenText().contains(question), qPrintable(s.screenText()));
            QTest::qWait(1200);   // länger als die Frist von 800 ms
            QVERIFY2(!s.screenText().contains(QStringLiteral("srv")), qPrintable(s.screenText()));
            s.writeFromUser(a.toUtf8() + '\r');
            QTRY_VERIFY2(s.screenText().contains(QStringLiteral("GOT<%1>").arg(a)), qPrintable(s.screenText()));
        }
        // Danach laufen sie ohne Shell-Integration weiter von selbst, und nur einmal.
        QTRY_VERIFY2(s.screenText().contains(QStringLiteral("cd /srv^Mmake^M")), qPrintable(s.screenText()));
        QTest::qWait(1000);
        QCOMPARE(s.screenText().count(QStringLiteral("make")), 1);
        s.shutdown();
    }
    // Eine Prompt-Marke, solange ssh noch fragt, ist nicht der Prompt des Servers.
    void aMarkerBeforeTheLoginDoesNotCount()
    {
        Session s;
        s.setLoginScript(QStringLiteral("make"));
        s.attachBackend(program(QStringLiteral("printf '\\033]133;A\\007Password: '; stty -echo; read a; stty echo; printf '\\nGOT<%s>\\n' \"$a\"; ") + kShell),
                        Session::Type::Ssh, 80, 24);
        s.start(80, 24);
        QTRY_VERIFY(s.screenText().contains(QStringLiteral("Password")));
        QTest::qWait(300);
        s.writeFromUser("geheim\r");
        QTRY_VERIFY2(s.screenText().contains(QStringLiteral("GOT<geheim>")), qPrintable(s.screenText()));
        QTRY_VERIFY(s.screenText().contains(QStringLiteral("make^M")));
        s.shutdown();
    }
    // Mit Shell-Integration geht es sofort nach dem Prompt, nicht erst nach der Frist.
    void theFirstPromptIsEnough()
    {
        Session s;
        s.setLoginScript(QStringLiteral("make"));
        s.attachBackend(program(QStringLiteral("stty raw -echo; sleep 0.3; printf '\\033]133;A\\007SHELL\\r\\n'; exec cat -v")), Session::Type::Ssh, 80, 24);
        s.start(80, 24);
        QSignalSpy marker(s.screen(), &VtScreen::promptMarker);
        QTRY_COMPARE(marker.size(), 1);
        QVERIFY(!s.loginScriptPending());
        s.shutdown();
    }
    // Zurück im Zeilenbetrieb (Abbruch, neue Anmeldung): Der frühere Rohbetrieb zählt nicht mehr.
    void onlyANewLoginCounts()
    {
        Session s;
        s.setLoginScript(QStringLiteral("make"));
        s.attachBackend(program(QStringLiteral("stty raw -echo; printf 'A\\r\\n'; sleep 0.4; stty -raw echo; printf 'Password: '; stty -echo; read a; stty echo; printf '\\nGOT<%s>\\n' \"$a\"; ") + kShell),
                        Session::Type::Ssh, 80, 24);
        s.start(80, 24);
        QTRY_VERIFY(s.screenText().contains(QStringLiteral("Password")));
        QTest::qWait(1500);
        s.writeFromUser("geheim\r");
        QTRY_VERIFY2(s.screenText().contains(QStringLiteral("GOT<geheim>")), qPrintable(s.screenText()));
        QTRY_VERIFY(s.screenText().contains(QStringLiteral("make^M")));
        s.shutdown();
    }
    // Lässt sich der Betrieb nicht lesen (Windows), geht nichts von selbst hinaus; der Mensch schickt es, oder der Prompt kommt.
    void unreadableMeansTheHumanDecides()
    {
        Session s;
        s.setTerminalModeForTest(Pty::Mode::Unknown);
        s.setLoginScript(QStringLiteral("make"));
        QSignalSpy held(&s, &Session::loginScriptHeldChanged);
        s.attachBackend(program(QStringLiteral("printf 'Password: '; exec cat -v")), Session::Type::Ssh, 80, 24);
        s.start(80, 24);
        QTRY_VERIFY(s.loginScriptHeld());
        QTest::qWait(1200);
        QVERIFY(!s.screenText().contains(QStringLiteral("make")));
        s.sendLoginScriptNow();
        QVERIFY(!s.loginScriptHeld());
        QCOMPARE(held.size(), 2);
        QTRY_VERIFY(s.screenText().contains(QStringLiteral("make")));
        s.sendLoginScriptNow();
        QTest::qWait(300);
        QCOMPARE(s.screenText().count(QStringLiteral("make")), 2);   // Echo der Zeile und `cat`, kein zweites Mal gesendet
        s.shutdown();
    }
    // Lokale Shells unverändert.
    void aLocalShellStillStartsAfterTheDelay()
    {
        Session s;
        s.setLoginScript(QStringLiteral("make"));
        s.attachBackend(program(QStringLiteral("printf 'bereit\\n'; exec cat -v")), Session::Type::Shell, 80, 24);
        s.start(80, 24);
        QTRY_VERIFY(s.screenText().contains(QStringLiteral("make")));
        s.shutdown();
    }
};

QTEST_GUILESS_MAIN(TestLoginScript)
#include "tst_loginscript.moc"
