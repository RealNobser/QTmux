// QTMUX-254: Lässt sich der Betrieb des Terminals nicht lesen (Windows), sendet QTmux kein gespeichertes Passwort und keine
// Startzeile von selbst. Die übrigen Anmelde-Tests stellen ssh und sftp als Shell-Skripte nach und laufen nur unter Unix; hier
// startet kein Programm, die Bytes kommen vom Test. So laufen diese Fälle auf jedem System.
#include "Session.h"
#include "SftpClient.h"
#include "WireBackend.h"

#include <QtTest>

using namespace qtmux;

class TestLoginUnreadable : public QObject {
    Q_OBJECT
    static constexpr const char *kPassword = "tresor";
    static constexpr const char *kMark = "\x1b]133;A\x07";
    /// Eine laufende SSH-Sitzung ohne Programm dahinter.
    static WireBackend *begin(Session &s)
    {
        auto *b = new WireBackend;
        s.attachBackend(b, Session::Type::Ssh, 80, 24);
        s.start(80, 24);
        return b;
    }

private slots:
    // Die Annahme, auf der alles hier ruht. Unter Unix stimmt sie nur, weil kein Terminal offen ist.
    void theModeOfTheTerminal() { QCOMPARE(Pty().mode(), Pty::Mode::Unknown); }

    void ssh_data()
    {
        QTest::addColumn<QByteArrayList>("output");
        QTest::newRow("die Frage") << QByteArrayList{"me@10.0.0.1's password: "};
        QTest::newRow("in Stücken") << QByteArrayList{"me@10.0", ".0.1's pass", "word: "};
        QTest::newRow("vom Server gestellt") << QByteArrayList{"(me@10.0.0.1) Password: "};
        QTest::newRow("nach einem Banner") << QByteArrayList{"Willkommen\r\n", "me@10.0.0.1's password: "};
    }
    void ssh()
    {
        QFETCH(QByteArrayList, output);
        Session s;
        s.setSshPassword(QString::fromLatin1(kPassword));
        auto *b = begin(s);
        QVERIFY(s.holdsSshPassword());
        QCOMPARE(s.passwordByHand(), Session::ByHand::No);
        for (const QByteArray &o : output) emit b->dataReceived(o);
        QCOMPARE(s.passwordByHand(), Session::ByHand::Windows);
        QVERIFY(!s.holdsSshPassword() && !s.sshPasswordPending());
        QTest::qWait(1200);   // länger als jede Frist in Session
        QCOMPARE(b->written, QByteArray());
        QCOMPARE(s.passwordByHand(), Session::ByHand::Windows);
        s.writeFromUser("selbst\r");   // was der Mensch tippt, kommt an, und der Hinweis geht
        QCOMPARE(b->written, QByteArray("selbst\r"));
        QCOMPARE(s.passwordByHand(), Session::ByHand::No);
        emit b->dataReceived("\r\nme@10.0.0.1's password: ");   // vertippt: Die zweite Frage bekommt auch nichts
        QCOMPARE(b->written, QByteArray("selbst\r"));
    }

    void sftp_data() { ssh_data(); }
    void sftp()
    {
        QFETCH(QByteArrayList, output);
        SftpClient c;
        QByteArray written;
        c.setWireForTest([&](const QByteArray &d) { written += d; });
        QStringList errors;
        connect(&c, &SftpClient::error, this, [&](const QString &m) { errors << m; });
        c.connectTo(QStringLiteral("10.0.0.1"), 22, QStringLiteral("me"), QString(), QString::fromLatin1(kPassword));
        QVERIFY(c.holdsPassword() && c.isBusy());
        for (const QByteArray &o : output) c.receiveForTest(o);
        QCOMPARE(errors.size(), 1);
        QVERIFY2(errors.first().contains(QStringLiteral("Unter Windows trägt QTmux es nicht ein")) && errors.first().contains(QStringLiteral("Schlüssel")), qPrintable(errors.first()));
        QVERIFY(!c.holdsPassword() && !c.passwordPending() && !c.isBusy() && !c.isConnected());
        QTest::qWait(1200);
        QCOMPARE(written, QByteArray());
        QCOMPARE(errors.size(), 1);
    }
    // Gegenstück: Ohne Frage (Anmeldung mit einem Schlüssel) verbindet er sich, und das Passwort ist trotzdem fort.
    void sftpWithAKey()
    {
        SftpClient c;
        QByteArray written;
        c.setWireForTest([&](const QByteArray &d) { written += d; });
        c.connectTo(QStringLiteral("10.0.0.1"), 22, QStringLiteral("me"), QString(), QString::fromLatin1(kPassword));
        c.receiveForTest("Connected to 10.0.0.1.\r\n");
        QVERIFY(!c.holdsPassword());
        c.receiveForTest("sftp> ");
        QVERIFY(c.isConnected());
        QCOMPARE(written, QByteArray("pwd\n"));
    }

    // Was ein Rechner nennt, steht in jedem Satz ohne Steuerzeichen und begrenzt da.
    void foreignTextInTheSentences()
    {
        const QString name = QStringLiteral("bö\u202Ese\x1b[2J"), clean = QStringLiteral("„bö se [2J“");
        const auto connecting = [](SftpClient &c, const QString &host, QStringList &errors) {
            c.setWireForTest([](const QByteArray &) {});
            connect(&c, &SftpClient::error, &c, [&errors](const QString &m) { errors << m; });
            c.connectTo(host, 22, QStringLiteral("me"), QString(), QString());
        };
        const auto asks = [](const QString &host) {
            return QStringLiteral("The authenticity of host '%1' can't be established.\r\nAre you sure you want to continue connecting (yes/no/[fingerprint])? ").arg(host).toUtf8();
        };
        {
            SftpClient c; QStringList errors;
            connecting(c, QStringLiteral("10.0.0.1"), errors);
            c.receiveForTest(asks(name));
            QCOMPARE(errors.size(), 1);
            QVERIFY2(errors.first().contains(clean), qPrintable(errors.first()));
        }
        {
            SftpClient c; QStringList errors;
            connecting(c, QStringLiteral("10.0.0.1"), errors);
            c.receiveForTest(asks(QString(150, u'x')));
            QCOMPARE(errors.size(), 1);
            QVERIFY2(errors.first().contains(u'„' + QString(99, u'x') + QStringLiteral("…“")), qPrintable(errors.first()));
        }
        {   // Nennt ssh keinen Namen, steht der aus dem Profil da.
            SftpClient c; QStringList errors;
            connecting(c, name, errors);
            c.receiveForTest("WARNING: REMOTE HOST IDENTIFICATION HAS CHANGED!\r\nme@10.0.0.1's password: ");
            QCOMPARE(errors.size(), 1);
            QVERIFY2(errors.first().startsWith(QStringLiteral("Warnung: ") + clean), qPrintable(errors.first()));
        }
        {   // Der Name eines Ordners kommt vom Rechner.
            SftpClient c; QStringList errors;
            connecting(c, QStringLiteral("10.0.0.1"), errors);
            c.receiveForTest("sftp> ");
            c.receiveForTest("Remote working directory: /srv\r\nsftp> ");
            c.receiveForTest("sftp> ");
            QVERIFY(c.isConnected() && !c.isBusy());
            c.cd(name);
            c.receiveForTest("Couldn't stat remote file: No such file or directory\r\nsftp> ");
            QCOMPARE(errors.size(), 1);
            QVERIFY2(errors.first().endsWith(QStringLiteral(": /srv/bö se [2J")), qPrintable(errors.first()));
            c.cd(QString(300, u'x'));
            c.receiveForTest("Couldn't stat remote file: No such file or directory\r\nsftp> ");
            QCOMPARE(errors.size(), 2);
            QVERIFY2(errors.last().endsWith(QStringLiteral(": /srv/") + QString(194, u'x') + u'…'), qPrintable(errors.last()));
        }
    }

    // Ohne Shell-Integration schickt sie der Mensch, und nur einmal.
    void theLinesWaitForTheHuman()
    {
        Session s;
        s.setLoginScript(QStringLiteral("cd /srv\nmake"));
        QSignalSpy held(&s, &Session::loginScriptHeldChanged);
        auto *b = begin(s);
        emit b->dataReceived("me@10.0.0.1's password: ");
        QTRY_VERIFY(s.loginScriptHeld());
        emit b->dataReceived("\r\nWillkommen\r\n$ ");
        QTest::qWait(1800);   // zwei Fristen einer lokalen Shell
        QCOMPARE(b->written, QByteArray());
        QVERIFY(s.loginScriptHeld());
        s.sendLoginScriptNow();
        QCOMPARE(b->written, QByteArray("cd /srv\rmake\r"));
        QVERIFY(!s.loginScriptHeld());
        QCOMPARE(held.size(), 2);
        s.sendLoginScriptNow();
        emit b->dataReceived(kMark);   // auch ein später gemeldeter Prompt schickt sie nicht noch einmal
        QTest::qWait(1000);
        QCOMPARE(b->written, QByteArray("cd /srv\rmake\r"));
    }
    // Meldet die Shell ihren Prompt, gehen sie von selbst hinaus, und nur einmal.
    void theLinesFollowThePrompt()
    {
        Session s;
        s.setLoginScript(QStringLiteral("make"));
        auto *b = begin(s);
        emit b->dataReceived("Willkommen\r\n");
        QTRY_VERIFY(s.loginScriptHeld());
        QCOMPARE(b->written, QByteArray());
        emit b->dataReceived(QByteArray(kMark) + "$ ");
        QTRY_COMPARE(b->written, QByteArray("make\r"));
        QVERIFY(!s.loginScriptHeld());
        emit b->dataReceived(QByteArray(kMark) + "$ ");
        s.sendLoginScriptNow();
        QTest::qWait(1000);
        QCOMPARE(b->written, QByteArray("make\r"));
    }
};

QTEST_GUILESS_MAIN(TestLoginUnreadable)
#include "tst_loginunreadable.moc"
