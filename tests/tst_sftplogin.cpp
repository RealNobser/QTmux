#include <QtTest>

#include "SftpClient.h"

using namespace qtmux;

// Das Passwort aus dem Tresor im SFTP-Browser (QTMUX-254): genau einmal, nur an die Frage des Ziels; sonst endet der Versuch mit einem Satz.
// `ssh` (für `-G`) und `sftp` sind Skripte im Testordner, sie verbinden sich mit nichts. Was sie lesen, steht in der Datei `got`.
class TestSftpLogin : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;

    void script(const QString &name, const QString &body)
    {
        QFile f(m_dir.filePath(name));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("#!/bin/sh\n" + body.toUtf8() + '\n');
        f.close();
        QVERIFY(f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    }
    QByteArray got() const
    {
        QFile f(m_dir.filePath(QStringLiteral("got")));
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
    QString ask(const QString &question) const
    {
        return QStringLiteral("stty -echo; printf \"%1\"; read a; stty echo; echo; echo \"<$a>\" >> '%2'\n").arg(question, m_dir.filePath(QStringLiteral("got")));
    }
    // Nach der Anmeldung: Prompt, Befehle beantworten und mitschreiben.
    QString browser(const QString &pwd = QStringLiteral("/home/me")) const
    {
        return QStringLiteral("while printf 'sftp> '; read c; do echo \"[$c]\" >> '%1'; case \"$c\" in pwd) echo 'Remote working directory: %2';; esac; done\n")
            .arg(m_dir.filePath(QStringLiteral("got")), pwd);
    }

private slots:
    void initTestCase()
    {
#ifndef Q_OS_UNIX
        QSKIP("sftp ist hier ein Shell-Skript.");
#endif
        QVERIFY(m_dir.isValid());
        qputenv("PATH", QFile::encodeName(m_dir.path()) + ':' + qgetenv("PATH"));
    }
    void init() { QFile::remove(m_dir.filePath(QStringLiteral("got"))); }

    void theLogin_data()
    {
        QTest::addColumn<QString>("config");
        QTest::addColumn<QString>("login");
        QTest::addColumn<QByteArray>("read");      // was vor dem Prompt gelesen wurde
        QTest::addColumn<QString>("error");        // Teil des Satzes; leer: verbunden
        const QString me = QStringLiteral("user me\\nhostname 10.0.0.1\\nstricthostkeychecking ask\\nloglevel INFO\\nverifyhostkeydns false\\nnohostauthenticationforlocalhost no\\n"), target = ask(QStringLiteral("me@10.0.0.1's password: "));
        const QByteArray once = "<tresor>\n";
        QTest::newRow("Passwort") << me << target << once << QString();
        QTest::newRow("Schlüssel") << me << QString() << QByteArray() << QString();
        QTest::newRow("Banner") << me << QStringLiteral("printf \"me@10.0.0.1's password: \"; sleep 0.4; echo\n") + target << once << QString();
        QTest::newRow("Banner, dann Schlüssel") << me << QStringLiteral("printf \"me@10.0.0.1's password: \"; sleep 0.8; echo\n") << QByteArray() << QString();
        QTest::newRow("falsches Passwort") << me << target + QStringLiteral("echo 'Permission denied, please try again.'\n") + target << once << "abgelehnt";
        QTest::newRow("Zwischenrechner") << me + QStringLiteral("proxyjump gate\\n") << ask(QStringLiteral("me@gate's password: ")) + target << QByteArray() << "Zwischenrechner";
        QTest::newRow("ProxyCommand") << me + QStringLiteral("proxycommand nc x 22\\n") << target << QByteArray() << "Zwischenrechner";
        // Die Konfiguration schickt nur sftp über einen Zwischenrechner (`Match sessiontype subsystem`).
        QTest::newRow("Zwischenrechner nur für sftp") << me + QStringLiteral("'; case \"$* \" in *' -s '*' sftp ') printf 'proxyjump gate\\n';; esac; printf '")
            << ask(QStringLiteral("(me@gate) x\nme@10.0.0.1's password: ")) << QByteArray() << "Zwischenrechner";
        QTest::newRow("unbekannter Schlüssel") << me << QStringLiteral("echo \"The authenticity of host 'gate (10.0.0.9)' can't be established.\"; printf 'Are you sure you want to continue connecting (yes/no/[fingerprint])? '; read a; echo \"<$a>\" >> '%1'\n").arg(m_dir.filePath(QStringLiteral("got")))
            << QByteArray() << "„gate“";
        const QString added = QStringLiteral("echo \"Warning: Permanently added 'web' (ED25519) to the list of known hosts.\"\n");
        QTest::newRow("neu, von der Konfiguration angenommen") << me << added + target << QByteArray() << "„web“";
        QTest::newRow("neu, danach langes Banner") << me << added + QStringLiteral("head -c 1200000 /dev/zero | tr '\\0' 'x'; echo\n") + target << QByteArray() << "per SSH";
        QTest::newRow("neu, nicht speicherbar") << me << QStringLiteral("echo 'Failed to add the host to the list of known hosts (/k).'\n") + target << QByteArray() << "per SSH";
        QTest::newRow("neu, Anmeldung mit Schlüssel") << me << added << QByteArray() << QString();
        QTest::newRow("bekannt, neue Adresse") << me << QStringLiteral("echo \"Warning: Permanently added the ED25519 host key for IP address '10.0.0.1' to the list of known hosts.\"\n") + target << once << QString();
        QTest::newRow("neu, streng") << me << QStringLiteral("echo 'No ED25519 host key is known for web and you have requested strict checking.'; echo 'Host key verification failed.'; exit 255\n") << QByteArray() << "„web“";
        QTest::newRow("geändert") << me << QStringLiteral("echo '@    WARNING: REMOTE HOST IDENTIFICATION HAS CHANGED!     @'; echo 'Host key verification failed.'; exit 255\n") << QByteArray() << "Warnung: „web“";
        QTest::newRow("Schlüssel aus dem DNS") << QString(me).replace(QLatin1String("dns false"), QLatin1String("dns true")) << target << QByteArray() << "ohne es zu melden";
        for (const auto &[name, from, to] : {std::tuple{"DNS: unbekannter Wert", "verifyhostkeydns false", "verifyhostkeydns neues"}, {"DNS: fehlt", "verifyhostkeydns false\\n", ""},
                                            {"localhost ungeprüft", "localhost no", "localhost yes"}, {"localhost: unbekannter Wert", "localhost no", "localhost neues"},
                                            {"LogLevel, StrictHostKeyChecking: unbekannte Werte", "ask\\nloglevel INFO", "neues\\nloglevel NEUES"}})
            QTest::newRow(name) << QString(me).replace(QLatin1String(from), QLatin1String(to)) << target << QByteArray() << "ohne es zu melden";
        QTest::newRow("Code nach dem Passwort") << me << target + ask(QStringLiteral("(me@web) Verification code: ")) << once << "nicht beantworten";
        QTest::newRow("sichtbare Frage") << me << QStringLiteral("printf 'Token? '; read a; echo \"<$a>\" >> '%1'\n").arg(m_dir.filePath(QStringLiteral("got"))) << QByteArray() << "nicht beantworten";
        QTest::newRow("Prompt im Banner") << me << QStringLiteral("echo 'sftp> '; echo 'sftp> x'; sleep 0.3\n") + target << once << QString();
        QTest::newRow("Passphrase") << me << ask(QStringLiteral("Enter passphrase for key '/k/id': ")) << QByteArray() << "ssh-agent";
        QTest::newRow("anderer Rechner") << me << ask(QStringLiteral("me@10.0.0.2's password: ")) << QByteArray() << "nicht gesendet";
        QTest::newRow("fremder Text zwischen den Meldungen") << me + QStringLiteral("logverbose kex.c:*:*\\n") << target << QByteArray() << "nicht gesendet";
        QTest::newRow("Konfiguration nicht lesbar") << QString() << target << QByteArray() << "nicht gesendet";
    }
    void theLogin()
    {
        QFETCH(QString, config);
        QFETCH(QString, login);
        QFETCH(QByteArray, read);
        QFETCH(QString, error);
        script(QStringLiteral("ssh"), QStringLiteral("printf '%1'").arg(config));
        script(QStringLiteral("sftp"), login + browser());
        SftpClient c;
        QStringList errors;
        connect(&c, &SftpClient::error, this, [&](const QString &m) { errors << m; });
        c.connectTo(QStringLiteral("web"), 22, QString(), QString(), QStringLiteral("tresor"));
        if (error.isEmpty()) {
            QTRY_COMPARE(c.currentPath(), QStringLiteral("/home/me"));
            QTRY_VERIFY(!c.isBusy());
            QCOMPARE(errors, QStringList());
        } else {
            // Ein langes Banner kostet Rechenzeit. Spätestens nach 25 Sekunden gibt der SFTP-Browser selbst auf, darum hier etwas länger.
            QTRY_COMPARE_WITH_TIMEOUT(errors.size(), 1, 30000);
            QVERIFY2(errors.first().contains(error), qPrintable(errors.first()));
            QTest::qWait(500);
            QCOMPARE(errors.size(), 1);   // ein Grund, nicht noch einer vom Ende des Programms
            QVERIFY(!c.isConnected() && !c.isBusy());
        }
        QVERIFY(!c.passwordPending());
        QByteArray before = got();
        if (const auto i = before.indexOf('['); i >= 0) before.truncate(i);
        QCOMPARE(before, read);
        QVERIFY(!errors.join(u' ').contains(QStringLiteral("tresor")) && !c.status().contains(QStringLiteral("tresor")));
    }
    // Die Warnung vor einem geänderten Schlüssel ist als solche zu erkennen, bis zum nächsten Versuch.
    void theKeyAlarm()
    {
        const QString changed = QStringLiteral("echo '@    WARNING: REMOTE HOST IDENTIFICATION HAS CHANGED!     @'; ");
        script(QStringLiteral("ssh"), QStringLiteral("printf 'user me\\nhostname 10.0.0.1\\nstricthostkeychecking ask\\nloglevel INFO\\nverifyhostkeydns false\\nnohostauthenticationforlocalhost no\\n'"));
        SftpClient c;
        QStringList errors;
        QList<bool> alarm;
        connect(&c, &SftpClient::error, this, [&](const QString &m) { errors << m; alarm << c.keyAlarm(); });
        const auto attempt = [&](const QString &sftp) {
            script(QStringLiteral("sftp"), sftp);
            const auto n = errors.size();
            c.connectTo(QStringLiteral("web"), 22, QString(), QString(), QStringLiteral("tresor"));
            QTRY_COMPARE(errors.size(), n + 1);
        };
        attempt(changed + QStringLiteral("exit 255"));
        attempt(QStringLiteral("echo 'Connection refused'; exit 255"));
        attempt(changed + ask(QStringLiteral("me@10.0.0.1's password: ")));
        QCOMPARE(alarm, (QList<bool>{true, false, true}));
        QCOMPARE(got(), QByteArray());
    }
    // Sie geht jedem anderen Grund vor: Wer zuerst nur von der Passphrase liest, meldet sich danach ungewarnt an.
    void theKeyAlarmComesFirst_data()
    {
        QTest::addColumn<QString>("question");
        QTest::addColumn<QString>("password");
        QTest::newRow("Passphrase") << ask(QStringLiteral("Enter passphrase for key '/k/id': ")) << "tresor";
        QTest::newRow("kein Passwort im Profil") << ask(QStringLiteral("me@10.0.0.1's password: ")) << "";
        QTest::newRow("andere Frage") << ask(QStringLiteral("(me@web) Verification code: ")) << "tresor";
        QTest::newRow("anderer Schlüssel unbekannt") << QStringLiteral("printf 'Are you sure you want to continue connecting (yes/no/[fingerprint])? '; read a; echo \"<$a>\" >> '%1'\n").arg(m_dir.filePath(QStringLiteral("got"))) << "tresor";
    }
    void theKeyAlarmComesFirst()
    {
        QFETCH(QString, question);
        QFETCH(QString, password);
        script(QStringLiteral("ssh"), QStringLiteral("printf 'user me\\nhostname 10.0.0.1\\nstricthostkeychecking ask\\nloglevel INFO\\nverifyhostkeydns false\\nnohostauthenticationforlocalhost no\\n'"));
        script(QStringLiteral("sftp"), QStringLiteral("echo '@    WARNING: REMOTE HOST IDENTIFICATION HAS CHANGED!     @'\n") + question);
        SftpClient c;
        QStringList errors;
        connect(&c, &SftpClient::error, this, [&](const QString &m) { errors << m; });
        c.connectTo(QStringLiteral("web"), 22, QString(), QString(), password);
        QTRY_COMPARE(errors.size(), 1);
        QVERIFY2(errors.first().startsWith(QStringLiteral("Warnung: „web“")), qPrintable(errors.first()));
        QVERIFY(c.keyAlarm());
        QCOMPARE(got(), QByteArray());
    }
    // Eine offene Zeile gilt nur als Frage, wenn danach nichts mehr kommt, auch wenn der Puffer schon voll ist und seine Länge gleich bleibt.
    void moreOutputAfterAnOpenLine_data()
    {
        QTest::addColumn<int>("before");
        QTest::newRow("kurze Ausgabe") << 100;
        QTest::newRow("sehr lange Ausgabe") << (1 << 20) + 100;
    }
    void moreOutputAfterAnOpenLine()
    {
        QFETCH(int, before);
        SftpClient c;
        c.setWireForTest([](const QByteArray &) {});
        c.setTerminalModeForTest(Pty::Mode::Line);
        QStringList errors;
        connect(&c, &SftpClient::error, this, [&](const QString &m) { errors << m; });
        c.connectTo(QStringLiteral("web"), 22, QString(), QString(), QString());
        c.receiveForTest(QByteArray(before, 'x') + "\nNoch da? ");
        c.receiveForTest("ja\nWillkommen\n");
        QTest::qWait(1500);   // die Frist der offenen Zeile ist eine Sekunde
        QCOMPARE(errors, QStringList());
        c.receiveForTest("Token? ");
        QTRY_COMPARE(errors.size(), 1);
        QVERIFY2(errors.first().contains(QStringLiteral("nicht beantworten")), qPrintable(errors.first()));
    }
    // Was der andere Rechner schreibt, steht in der Meldung als eine kurze Zeile ohne Steuerzeichen.
    void foreignText()
    {
        QCOMPARE(SftpClient::foreign(QStringLiteral("a\x1b[31mb\u202Ec\u2028d"), 100), QStringLiteral("a [31mb c d"));
        QCOMPARE(SftpClient::foreign(QString(300, u'x'), 300), QString(300, u'x'));
        QCOMPARE(SftpClient::foreign(QString(301, u'x'), 300), QString(299, u'x') + QChar(0x2026));
        QCOMPARE(SftpClient::foreign(QStringLiteral("a\U0001F600\U0001F600"), 3), QStringLiteral("a") + QChar(0x2026));
        script(QStringLiteral("sftp"), QStringLiteral("printf '\\033[31m<b>'; head -c 5000 /dev/zero | tr '\\0' 'x'; echo; exit 255"));
        SftpClient c;
        QStringList errors;
        connect(&c, &SftpClient::error, this, [&](const QString &m) { errors << m; });
        c.connectTo(QStringLiteral("web"), 22, QString(), QString(), QString());
        QTRY_COMPARE(errors.size(), 1);
        QCOMPARE(errors.first().size(), 300);
        QVERIFY2(errors.first().contains(QStringLiteral("[31m<b>x")) && !errors.first().contains(QChar(0x1b)), qPrintable(errors.first()));
    }
    // Trennt der Rechner nach einem Fehler, steht nicht weiter der Fehler da.
    void theEndOfTheConnection()
    {
        script(QStringLiteral("sftp"), QStringLiteral("while printf 'sftp> '; read c; do case \"$c\" in pwd) echo 'Remote working directory: /home/me';; cd*) echo 'No such file'; printf 'sftp> '; sleep 0.5; exit 0;; esac; done"));
        SftpClient c;
        QStringList errors;
        connect(&c, &SftpClient::error, this, [&](const QString &m) { errors << m; });
        c.connectTo(QStringLiteral("web"), 22, QString(), QString(), QString());
        QTRY_VERIFY(c.isConnected() && !c.isBusy());
        c.cd(QStringLiteral("weg"));
        QTRY_COMPARE(errors.size(), 2);
        QVERIFY(errors.first().contains(QStringLiteral("weg")));
        QCOMPARE(errors.last(), QStringLiteral("Verbindung geschlossen."));
        QVERIFY(!c.isConnected());
    }
    // Nach der Anmeldung bekommt eine Ausgabe, die wie die Frage aussieht, nichts.
    void nothingAfterTheLogin()
    {
        script(QStringLiteral("ssh"), QStringLiteral("printf 'user me\\nhostname 10.0.0.1\\nstricthostkeychecking ask\\nloglevel INFO\\nverifyhostkeydns false\\nnohostauthenticationforlocalhost no\\n'"));
        script(QStringLiteral("sftp"), QStringLiteral("printf 'sftp> '; read c; ") + ask(QStringLiteral("me@10.0.0.1's password: ")));
        SftpClient c;
        c.connectTo(QStringLiteral("web"), 22, QString(), QString(), QStringLiteral("tresor"));
        QTRY_VERIFY(c.isConnected());
        QVERIFY(!c.passwordPending());
        QTest::qWait(800);
        QCOMPARE(got(), QByteArray());
    }
    // Unbekannte Schlüssel anzunehmen, ist Sache der Konfiguration; gemeldet werden sie immer.
    void theOptions()
    {
        const QString args = m_dir.filePath(QStringLiteral("args"));
        script(QStringLiteral("sftp"), QStringLiteral("echo \"$*\" > '%1'\n").arg(args) + browser());
        SftpClient c;
        c.connectTo(QStringLiteral("web"), 22, QString(), QString(), QString());
        QTRY_VERIFY(c.isConnected());
        QFile f(args);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray line = f.readAll();
        QVERIFY2(line.contains("-o LogLevel=INFO") && !line.contains("StrictHostKeyChecking"), line.constData());
    }
    void withoutAPassword()
    {
        script(QStringLiteral("sftp"), ask(QStringLiteral("me@10.0.0.1's password: ")));
        SftpClient c;
        QSignalSpy errors(&c, &SftpClient::error);
        c.connectTo(QStringLiteral("web"), 22, QString(), QString(), QString());
        QTRY_COMPARE(errors.size(), 1);
        QVERIFY(errors.first().first().toString().contains(QStringLiteral("Im Profil steht keins")));
        QCOMPARE(got(), QByteArray());
    }
    void neverWhenUnreadable()
    {
        const QString go = m_dir.filePath(QStringLiteral("go"));
        QFile::remove(go);
        script(QStringLiteral("ssh"), QStringLiteral("printf 'user me\\nhostname 10.0.0.1\\nstricthostkeychecking ask\\nloglevel INFO\\nverifyhostkeydns false\\nnohostauthenticationforlocalhost no\\n'"));
        script(QStringLiteral("sftp"), QStringLiteral("echo Willkommen; while [ ! -e '%1' ]; do sleep 0.1; done; ").arg(go) + ask(QStringLiteral("me@10.0.0.1's password: ")));
        SftpClient c;
        c.setTerminalModeForTest(Pty::Mode::Unknown);
        QSignalSpy errors(&c, &SftpClient::error);
        c.connectTo(QStringLiteral("web"), 22, QString(), QString(), QStringLiteral("tresor"));
        QVERIFY(c.holdsPassword());
        QTRY_VERIFY(!c.holdsPassword());
        QCOMPARE(errors.size(), 0);   // schon mit der ersten Ausgabe gelöscht, nicht erst mit der Frage
        QFile f(go);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();
        QTRY_COMPARE(errors.size(), 1);
        QVERIFY(errors.first().first().toString().contains(QStringLiteral("Windows")));
        QCOMPARE(got(), QByteArray());
    }
    // Ein Rechnername wird nie als Option gelesen: Er steht als Letztes, hinter `--`.
    void theHostIsNeverAnOption()
    {
        script(QStringLiteral("sftp"), QStringLiteral("for a; do echo \"$a\"; done >> '%1'\n").arg(m_dir.filePath(QStringLiteral("got"))));
        for (const auto &[host, user, target] : {std::tuple{"web", "", "web"}, {"-web", "", "-web"}, {"web", "-me", "-me@web"}}) {
            QFile::remove(m_dir.filePath(QStringLiteral("got")));
            SftpClient c;
            QSignalSpy errors(&c, &SftpClient::error);
            c.connectTo(QString::fromLatin1(host), 2222, QString::fromLatin1(user), QStringLiteral("/k"), QString());
            QTRY_COMPARE(errors.size(), 1);   // das Programm ist zu Ende
            const QByteArrayList args = got().trimmed().split('\n');
            QVERIFY2(args.size() > 2 && args.indexOf("--") == args.size() - 2, got().constData());
            QCOMPARE(args.last(), QByteArray(target));
        }
    }
    // sftp liest „rechner:pfad“ und nimmt Klammern ab, `ssh -G` nicht. Meinen beide nicht sicher dasselbe, geht das Passwort nicht hinaus.
    void aColonInTheName()
    {
        script(QStringLiteral("ssh"), QStringLiteral("printf 'user me\\nhostname 10.0.0.1\\nstricthostkeychecking ask\\nloglevel INFO\\nverifyhostkeydns false\\nnohostauthenticationforlocalhost no\\n'"));
        script(QStringLiteral("sftp"), ask(QStringLiteral("me@10.0.0.1's password: ")) + browser());
        for (const auto &[host, user, sent] : {std::tuple{"web:pfad", "", false}, {"web:pfad", "me", false}, {"[::1]", "", false}, {"[web]", "", false}, {"[web]", "me", false}, {"fe80::1", "", false}, {"::1", "me", false}, {"sftp://web", "", false}, {"::1", "", true}, {"web", "me", true}}) {
            QFile::remove(m_dir.filePath(QStringLiteral("got")));
            SftpClient c;
            QStringList errors;
            connect(&c, &SftpClient::error, this, [&](const QString &m) { errors << m; });
            c.connectTo(QString::fromLatin1(host), 22, QString::fromLatin1(user), QString(), QStringLiteral("tresor"));
            QTRY_VERIFY2(c.isConnected() || !errors.isEmpty(), host);
            QTest::qWait(300);
            QVERIFY2(errors.isEmpty() == sent && got().startsWith("<tresor>") == sent, host);
            QVERIFY2(sent || errors.first().contains(QStringLiteral("nicht gesendet")), host);
        }
    }
    // Ein neuer Versuch, während der alte noch nach dem Ziel fragt: Die Antwort für den alten zählt nicht. Käme sie an, wäre der
    // Rechner hier ein anderer, und seine Frage bliebe unbeantwortet.
    void aNewAttempt()
    {
        script(QStringLiteral("ssh"), QStringLiteral("case \"$*\" in *alt*) sleep 0.8; printf 'user me\\nhostname x\\nproxyjump g\\n';; *) sleep 1.2; printf 'user me\\nhostname 10.0.0.1\\nstricthostkeychecking ask\\nloglevel INFO\\nverifyhostkeydns false\\nnohostauthenticationforlocalhost no\\n';; esac"));
        script(QStringLiteral("sftp"), ask(QStringLiteral("me@10.0.0.1's password: ")) + browser());
        SftpClient c;
        QStringList errors;
        connect(&c, &SftpClient::error, this, [&](const QString &m) { errors << m; });
        c.connectTo(QStringLiteral("alt"), 22, QString(), QString(), QStringLiteral("eins"));
        QTest::qWait(300);
        c.close();
        QTest::qWait(100);
        c.connectTo(QStringLiteral("web"), 22, QString(), QString(), QStringLiteral("zwei"));
        QTRY_VERIFY(c.isConnected() || !errors.isEmpty());
        QCOMPARE(errors, QStringList());
        QTRY_VERIFY(!c.isBusy());
        QVERIFY(got().startsWith("<zwei>\n") && !got().contains("eins"));
    }
};

QTEST_GUILESS_MAIN(TestSftpLogin)
#include "tst_sftplogin.moc"
