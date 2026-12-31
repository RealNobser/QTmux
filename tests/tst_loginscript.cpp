#include <QtTest>

#include "PtyBackend.h"
#include "SshBackend.h"
#include "SshQuestion.h"
#include "Session.h"
#include "VtScreen.h"

using namespace qtmux;

struct FakeBackend : ITerminalBackend {
    bool restless = true;   // bei jedem Hinsehen ein anderes Programm
    mutable qint64 pid = 1;
    QByteArray written;
    bool start(int, int) override { setState(BackendState::Running); return true; }
    void write(const QByteArray &data) override { written += data; }
    void resize(int, int) override {}
    void terminate() override {}
    qint64 processId() const override { return restless ? ++pid : pid; }
};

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
    // Ein `ssh` im Testordner: mit `-G` nennt es `config`, sonst läuft `script`. Es verbindet sich mit nichts.
    QTemporaryDir m_dir;
    QByteArray m_path;
    SshBackend *ssh(const QString &config, const QString &script)
    {
        QFile f(m_dir.filePath(QStringLiteral("ssh")));
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) qFatal("ssh");
        f.write(QStringLiteral("#!/bin/sh\nif [ \"$1\" = -G ]; then printf '%1'; exit; fi\n%2\n").arg(config, script).toUtf8());
        f.close();
        f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("PATH", QFile::encodeName(m_dir.path()) + ':' + m_path);
        auto *b = new SshBackend;
        b->setHost(QStringLiteral("web"));
        return b;
    }
    /// Was `ssh -G` für den Rechner aus dem Profil nennt, in der Schreibweise für `printf`.
    static QString web(const char *strict = "ask", const char *level = "INFO", const char *dns = "false", const char *localhost = "no")
    {
        return QStringLiteral("user me\\nhostname 10.0.0.1\\nstricthostkeychecking %1\\nloglevel %2\\nverifyhostkeydns %3\\nnohostauthenticationforlocalhost %4\\n")
            .arg(QLatin1String(strict), QLatin1String(level), QLatin1String(dns), QLatin1String(localhost));
    }
    static QString askFor(const QString &question) { return QStringLiteral("stty -echo; printf \"%1\"; read a; stty echo; printf '\\nGOT<%s>\\n' \"$a\"; ").arg(question); }
    static constexpr const char *kShell = "stty raw -echo; printf 'SHELL\\r\\n'; exec cat -v";

private slots:
    void init()
    {
#ifndef Q_OS_UNIX
        QSKIP("Der Betrieb des Terminals ist nur unter Unix lesbar.");
#endif
        if (m_path.isEmpty()) m_path = qgetenv("PATH");
        qputenv("PATH", m_path);
    }

    // --- Passwort aus dem Tresor ---
    void theQuestion_data()
    {
        QTest::addColumn<QByteArray>("tail");
        QTest::addColumn<QString>("who");   // „-“: keine Frage
        QTest::newRow("ssh") << QByteArray("\rme@10.0.0.1's password: ") << "me@10.0.0.1";
        QTest::newRow("Server fragt") << QByteArray("\r\n\r(me@web) Password: ") << "me@web";
        QTest::newRow("ohne Namen") << QByteArray("\r\nPassword:") << "@";
        QTest::newRow("Domäne im Benutzer") << QByteArray("a@b@web's password: ") << "a@b@web";
        // Bytes, wie ConPTY sie um eine Zeile legt (Muster aus conpty_captures.h)
        QTest::newRow("ConPTY davor") << QByteArray("\x1b[2J\x1b[m\x1b[H\x1b]0;C:\\ssh.exe\x07\x1b[?25hme@web's password: ") << "me@web";
        QTest::newRow("ConPTY danach") << QByteArray("Banner\x1b[3;1Hme@web's password: \x1b[K\x1b[?25h\x1b[3;19H") << "me@web";
        QTest::newRow("ConPTY, danach eine Zeile") << QByteArray("me@web's password: \x1b[4;1HLast login") << "-";
        QTest::newRow("Banner") << QByteArray("Reset your password: https://example.org\r\n") << "-";
        QTest::newRow("Banner, Zeilenende") << QByteArray("me@web's password:\r\n") << "-";
        QTest::newRow("Text dahinter") << QByteArray("me@web's password: is needed") << "-";
        QTest::newRow("sudo") << QByteArray("[sudo] password for me: ") << "-";
        QTest::newRow("Passphrase") << QByteArray("Enter passphrase for key '/k/password: x': ") << "-";
        QTest::newRow("Ablauf") << QByteArray("Enter me@web's old password: ") << "Enter me@web";
    }
    void theQuestion()
    {
        QFETCH(QByteArray, tail);
        QFETCH(QString, who);
        const auto q = sshquestion::openQuestion(tail);
        QCOMPARE(q ? q->user + u'@' + q->host : QStringLiteral("-"), who == u"Enter me@web" ? QStringLiteral("-") : who);
    }
    void whoIsMeant()
    {
        using namespace sshquestion;
        for (const char *lacking : {"hostname x\n", "user me\n", "user\nhostname x\n", "user me\nhostname\n"}) QVERIFY2(!parseConfig(lacking), lacking);
        const auto direct = parseConfig("host web\r\nuser me\r\nhostname 10.0.0.1\r\nproxyjump none\r\n");
        QVERIFY(direct && !direct->proxied);
        QVERIFY(meansTarget({"me", "10.0.0.1"}, *direct) && meansTarget({}, *direct));
        QVERIFY(!meansTarget({"root", "10.0.0.1"}, *direct) && !meansTarget({"me", "gate"}, *direct));
        const auto alias = parseConfig("user me\nhostname 10.0.0.1\nhostkeyalias WEB\nproxycommand none\n");
        QVERIFY(alias && meansTarget({"me", "web"}, *alias) && !meansTarget({"me", "10.0.0.1"}, *alias));
        // Vor dem Ziel steht ein anderer Rechner: Der Text der Frage belegt nicht, wer fragt.
        for (const char *way : {"proxyjump gate", "proxyjump me@10.0.0.1:2222", "proxycommand nc %h %p", "proxyjump neues", "proxyjump", "proxycommand", "proxycommand NONE"}) {
            const auto via = parseConfig(QByteArray("user me\nhostname 10.0.0.1\n") + way + '\n');
            QVERIFY2(via && !meansTarget({"me", "10.0.0.1"}, *via) && !meansTarget({}, *via), way);
        }
        // Zwischen den Meldungen von ssh kann fremder Text stehen: Auch dann belegt der Text der Frage nichts.
        for (const char *mixed : {"loglevel DEBUG\nlogverbose none", "loglevel DEBUG", "loglevel DEBUG1", "loglevel DEBUG2", "loglevel DEBUG3", "logverbose kex.c:*:*", "logverbose", "loglevel INFO\nlogverbose *:*:*", "logverbose *:*:*\nloglevel INFO"}) {
            const auto t = parseConfig(QByteArray("user me\nhostname 10.0.0.1\n") + mixed + '\n');
            QVERIFY2(t && !meansTarget({"me", "10.0.0.1"}, *t) && !meansTarget({}, *t), mixed);
        }
        for (const char *own : {"loglevel VERBOSE", "loglevel INFO", "loglevel ERROR", "logverbose none"}) {
            const auto t = parseConfig(QByteArray("user me\nhostname 10.0.0.1\n") + own + '\n');
            QVERIFY2(t && meansTarget({"me", "10.0.0.1"}, *t), own);
        }
        for (const auto &[strict, asks] : {std::pair{"ask", true}, {"true", true}, {"yes", true}, {"accept-new", false}, {"no", false}, {"off", false}, {"false", false}, {"neues", false}, {"", false}}) {
            const auto t = parseConfig(QByteArray("user me\nhostname 10.0.0.1\nstricthostkeychecking ") + strict + '\n');
            QVERIFY2(t && t->asks == asks, strict);
        }
        QVERIFY(!direct->asks);   // nicht genannt
    }
    // Nur was ssh bekanntermaßen meldet oder fragt, zählt als gemeldet. Ein unbekannter oder fehlender Wert heißt: kein Passwort. Gemeldet heißt
    // noch nicht sicher: Auf den DEBUG-Stufen geht es trotzdem nicht hinaus (whoIsMeant).
    void whatIsReported_data()
    {
        QTest::addColumn<QByteArray>("lines");   // zusätzlich zu Benutzer und Rechner
        QTest::addColumn<bool>("silent");
        const auto row = [](const char *name, const char *strict, const char *level, const char *dns, const char *localhost, bool silent) {
            QByteArray l;
            for (const auto &[key, value] : {std::pair{"stricthostkeychecking", strict}, {"loglevel", level}, {"verifyhostkeydns", dns}, {"nohostauthenticationforlocalhost", localhost}})
                if (value) l += QByteArray(key) + ' ' + value + '\n';
            QTest::newRow(name) << l << silent;
        };
        // Ausgabe von OpenSSH 9.6 und 10.6 für die Vorgaben
        row("Vorgabe", "ask", "INFO", "false", "no", false);
        for (const char *level : {"INFO", "VERBOSE", "DEBUG", "DEBUG1", "DEBUG2", "DEBUG3"})
            row(qPrintable(QStringLiteral("laut: %1").arg(QLatin1String(level))), "accept-new", level, "false", "no", false);
        for (const char *level : {"QUIET", "SILENT", "FATAL", "ERROR", "NEUES", ""})
            row(qPrintable(QStringLiteral("leise: „%1“").arg(QLatin1String(level))), "accept-new", level, "false", "no", true);
        row("LogLevel fehlt", "accept-new", nullptr, "false", "no", true);
        // Beide Angaben müssen bekannt sein: Auch neben einem sicheren Wert zählt ein neues oder fehlendes Wort nicht.
        row("LogLevel neu, fragt", "ask", "NEUES", "false", "no", true);
        row("LogLevel fehlt, fragt", "ask", nullptr, "false", "no", true);
        row("StrictHostKeyChecking neu, laut", "neues", "INFO", "false", "no", true);
        row("StrictHostKeyChecking fehlt, laut", nullptr, "INFO", "false", "no", true);
        for (const char *strict : {"accept-new", "false", "no", "off"}) row(qPrintable(QStringLiteral("nimmt an und meldet: %1").arg(QLatin1String(strict))), strict, "INFO", "false", "no", false);
        for (const char *level : {"QUIET", "SILENT", "FATAL", "ERROR"}) row(qPrintable(QStringLiteral("fragt, leise: %1").arg(QLatin1String(level))), "ask", level, "false", "no", false);
        // Wer fragt oder ablehnt, nimmt nichts still an, wie leise er auch ist.
        for (const char *strict : {"ask", "true", "yes"}) row(qPrintable(QStringLiteral("fragt: %1").arg(QLatin1String(strict))), strict, "SILENT", "false", "no", false);
        for (const char *strict : {"accept-new", "false", "no", "off", "neues"}) row(qPrintable(QStringLiteral("nimmt an: %1").arg(QLatin1String(strict))), strict, "QUIET", "false", "no", true);
        row("StrictHostKeyChecking fehlt", nullptr, "QUIET", "false", "no", true);
        for (const char *dns : {"false", "no", "ask"}) row(qPrintable(QStringLiteral("DNS: %1").arg(QLatin1String(dns))), "ask", "INFO", dns, "no", false);
        for (const char *dns : {"true", "yes", "neues"}) row(qPrintable(QStringLiteral("DNS nimmt an: %1").arg(QLatin1String(dns))), "ask", "INFO", dns, "no", true);
        row("VerifyHostKeyDNS fehlt", "ask", "INFO", nullptr, "no", true);
        for (const char *on : {"yes", "true", "neues"}) row(qPrintable(QStringLiteral("localhost ungeprüft: %1").arg(QLatin1String(on))), "ask", "INFO", "false", on, true);
        row("localhost geprüft: false", "ask", "INFO", "false", "false", false);
        row("NoHostAuthenticationForLocalhost fehlt", "ask", "INFO", "false", nullptr, true);
    }
    void whatIsReported()
    {
        QFETCH(QByteArray, lines);
        QFETCH(bool, silent);
        const auto t = sshquestion::parseConfig("user me\nhostname 10.0.0.1\n" + lines);
        QVERIFY(t);
        QCOMPARE(t->silentKeys, silent);
        QVERIFY(!t->proxied);
    }
    void thePassword_data()
    {
        QTest::addColumn<QString>("config");
        QTest::addColumn<QString>("script");
        QTest::addColumn<QStringList>("human");
        QTest::addColumn<QStringList>("got");
        QTest::addColumn<int>("byHand");
        const QString me = web(), jump = me + QStringLiteral("proxyjump gate\\n");
        const QString target = askFor(QStringLiteral("me@10.0.0.1's password: ")), gate = askFor(QStringLiteral("me@gate's password: "));
        const QString later = QStringLiteral("stty raw -echo; printf 'SHELL\\r\\n'; sleep 0.3; printf \"me@10.0.0.1's password: \"; exec cat -v");
        QTest::newRow("Passwort") << me << target + kShell << QStringList{} << QStringList{"tresor"} << 0;
        QTest::newRow("Schlüssel, danach fragt ein Programm") << me << later << QStringList{} << QStringList{} << 0;
        QTest::newRow("Banner") << me << QStringLiteral("printf \"me@10.0.0.1's password: \"; sleep 0.5; printf '\\n'; ") + target + kShell << QStringList{} << QStringList{"tresor"} << 0;
        QTest::newRow("falsches Passwort") << me << target + target + kShell << QStringList{"selbst"} << QStringList{"tresor", "selbst"} << 0;
        QTest::newRow("über einen Sprungrechner") << jump << gate + target + kShell << QStringList{"vomtor", "selbst"} << QStringList{"vomtor", "selbst"} << 2;
        QTest::newRow("Frage in zwei Zeilen, Sprungrechner") << jump << askFor(QStringLiteral("(me@gate) x\\nme@10.0.0.1's password: ")) + kShell << QStringList{"vomtor"} << QStringList{"vomtor"} << 2;
        QTest::newRow("Sprungrechner ohne Namen") << jump << askFor(QStringLiteral("Password: ")) + kShell << QStringList{"vomtor"} << QStringList{"vomtor"} << 2;
        QTest::newRow("Konfiguration nicht lesbar") << QString() << target + kShell << QStringList{"selbst"} << QStringList{"selbst"} << 3;
        QTest::newRow("ohne Namen, Konfiguration nicht lesbar") << QString() << askFor(QStringLiteral("Password: ")) + kShell << QStringList{"selbst"} << QStringList{"selbst"} << 3;
        const QString added = QStringLiteral("echo \"Warning: Permanently added 'web' (ED25519) to the list of known hosts.\"; ");
        const QString asks = QStringLiteral("echo \"The authenticity of host 'web (10.0.0.1)' can't be established.\"; ");
        QTest::newRow("neuer Schlüssel, ohne Frage angenommen, nicht speicherbar") << me << "echo 'Failed to add the host to the list of known hosts (/k).'; " + asks + target + kShell << QStringList{"selbst"} << QStringList{"selbst"} << 4;
        QTest::newRow("neuer Schlüssel, ohne Frage angenommen") << me << added + target + kShell << QStringList{"selbst"} << QStringList{"selbst"} << 4;
        QTest::newRow("neuer Schlüssel, Banner klingt wie die Frage") << me << added + asks + target + kShell << QStringList{"selbst"} << QStringList{"selbst"} << 4;
        QTest::newRow("neuer Schlüssel, mit yes bestätigt") << me << asks + QStringLiteral("printf 'Continue (yes/no)? '; sleep 0.2; echo; ") + added + target + kShell << QStringList{} << QStringList{"tresor"} << 0;
        // Text, der wie die Frage aussieht, kann vom anderen Rechner sein. Wo ssh laut Konfiguration nicht fragt, hat niemand etwas bestätigt.
        for (const char *strict : {"accept-new", "no", "off", "false"})
            QTest::newRow(qPrintable(QStringLiteral("neuer Schlüssel, davor Text wie die Frage: %1").arg(QLatin1String(strict)))) << web(strict) << asks + added + target + kShell << QStringList{"selbst"} << QStringList{"selbst"} << 4;
        QTest::newRow("neuer Schlüssel, davor Text wie die Frage, DEBUG") << web("accept-new", "DEBUG1") << asks + added + target + kShell << QStringList{"selbst"} << QStringList{"selbst"} << 4;
        QTest::newRow("neuer Schlüssel, davor Text wie die Frage, danach lange Ausgabe") << web("accept-new") << asks + added + "sleep 0.3; head -c 900 /dev/zero | tr '\\0' x; echo; sleep 0.3; " + target + kShell << QStringList{"selbst"} << QStringList{"selbst"} << 4;
        QTest::newRow("neuer Schlüssel nicht speicherbar, davor Text wie die Frage") << web("accept-new") << asks + "echo 'Failed to add the host to the list of known hosts (/k).'; " + target + kShell << QStringList{"selbst"} << QStringList{"selbst"} << 4;
        // Fremder Text zwischen den Meldungen: auch bei bekanntem Schlüssel und auch, wenn ssh fragt, antwortet der Mensch.
        QTest::newRow("bekannt, DEBUG") << web("accept-new", "DEBUG1") << target + kShell << QStringList{"selbst"} << QStringList{"selbst"} << 3;
        QTest::newRow("fragt, DEBUG") << web("ask", "DEBUG") << asks + added + target + kShell << QStringList{"selbst"} << QStringList{"selbst"} << 3;
        QTest::newRow("LogVerbose") << me + QStringLiteral("logverbose kex.c:*:*\\n") << target + kShell << QStringList{"selbst"} << QStringList{"selbst"} << 3;
        QTest::newRow("neue Schlüssel würden verschwiegen") << web("accept-new", "ERROR") << target + kShell << QStringList{"selbst"} << QStringList{"selbst"} << 5;
        QTest::newRow("verschwiegen, anderes Wort dafür") << web("accept-new", "SILENT") << target + kShell << QStringList{"selbst"} << QStringList{"selbst"} << 5;
        QTest::newRow("localhost ungeprüft") << web("ask", "INFO", "false", "yes") << target + kShell << QStringList{"selbst"} << QStringList{"selbst"} << 5;
        QTest::newRow("Schlüssel aus dem DNS") << web("ask", "INFO", "true") << target + kShell << QStringList{"selbst"} << QStringList{"selbst"} << 5;
        QTest::newRow("bekannt, accept-new") << web("accept-new") << target + kShell << QStringList{} << QStringList{"tresor"} << 0;
        // ssh meint einen anderen Benutzer oder Rechner als das Profil (Alias, eigener Anmeldename)
        QTest::newRow("anderer Benutzer") << me << askFor(QStringLiteral("root@10.0.0.1's password: ")) + kShell << QStringList{"selbst"} << QStringList{"selbst"} << 3;
        QTest::newRow("anderer Rechner") << me << askFor(QStringLiteral("me@10.0.0.2's password: ")) + kShell << QStringList{"selbst"} << QStringList{"selbst"} << 3;
    }
    void thePassword()
    {
        QFETCH(QString, config);
        QFETCH(QString, script);
        QFETCH(QStringList, human);
        QFETCH(QStringList, got);
        QFETCH(int, byHand);
        int hint = 0;
        Session s;
        connect(&s, &Session::passwordByHandChanged, this, [&] { hint = qMax(hint, s.passwordByHandInt()); });
        s.setSshPassword(QStringLiteral("tresor"));
        s.attachBackend(ssh(config, script), Session::Type::Ssh, 80, 24);
        s.start(80, 24);
        for (int i = 0; i < got.size(); ++i) {
            if (human.contains(got.at(i))) {
                QTRY_COMPARE(s.screenText().count(QStringLiteral("assword:")), i + 1);
                QTest::qWait(500);   // von selbst kommt hier nichts
                QCOMPARE(s.screenText().count(QStringLiteral("GOT<")), i);
                s.writeFromUser(got.at(i).toUtf8() + '\r');
            }
            QTRY_VERIFY2(s.screenText().contains(QStringLiteral("GOT<%1>").arg(got.at(i))), qPrintable(s.screenText()));
        }
        QTRY_VERIFY(s.screenText().contains(QStringLiteral("SHELL")));
        QTest::qWait(800);
        QVERIFY2(s.screenText().count(QStringLiteral("tresor")) == got.count(QStringLiteral("tresor")), qPrintable(s.screenText()));
        QVERIFY(!s.sshPasswordPending());
        QCOMPARE(hint, byHand);
        QCOMPARE(s.passwordByHandInt(), 0);   // nach der Anmeldung verschwunden
        s.shutdown();
    }
    // Wer schon tippt, solange `ssh -G` noch läuft, beantwortet die Frage selbst.
    void theHumanIsFaster()
    {
        Session s;
        s.setSshPassword(QStringLiteral("tresor"));
        s.attachBackend(ssh(web() + QStringLiteral("'; sleep 1; printf '"), askFor(QStringLiteral("me@10.0.0.1's password: ")) + kShell), Session::Type::Ssh, 80, 24);
        s.start(80, 24);
        QTRY_VERIFY(s.screenText().contains(QStringLiteral("password:")));
        s.writeFromUser("sel");
        QVERIFY(!s.sshPasswordPending());
        QTest::qWait(1500);
        s.writeFromUser("bst\r");
        QTRY_VERIFY2(s.screenText().contains(QStringLiteral("GOT<selbst>")), qPrintable(s.screenText()));
        s.shutdown();
    }
    // Endet die Sitzung, solange `ssh -G` läuft, passiert nichts mehr.
    void theSessionEndsMeanwhile()
    {
        auto s = std::make_unique<Session>();
        s->setSshPassword(QStringLiteral("tresor"));
        s->attachBackend(ssh(web() + QStringLiteral("'; sleep 1; printf '"), askFor(QStringLiteral("me@10.0.0.1's password: ")) + kShell), Session::Type::Ssh, 80, 24);
        s->start(80, 24);
        QTRY_VERIFY(s->screenText().contains(QStringLiteral("password:")));
        s->shutdown();
        s.reset();
        QTest::qWait(1300);
    }
    // Nicht lesbar (Windows): Es geht nie hinaus; der Hinweis kommt mit der Frage und verschwindet mit der ersten Eingabe.
    void neverWhenUnreadable()
    {
        Session s;
        s.setTerminalModeForTest(Pty::Mode::Unknown);
        s.setSshPassword(QStringLiteral("tresor"));
        s.attachBackend(ssh(web(), QStringLiteral("printf 'DA\\n'; read a; ") + askFor(QStringLiteral("me@10.0.0.1's password: ")) + kShell), Session::Type::Ssh, 80, 24);
        s.start(80, 24);
        QTRY_VERIFY(s.screenText().contains(QStringLiteral("DA")));
        // Schon vor der Frage ist es nicht mehr im Speicher; dass eines da war, weiß die Sitzung noch, für den Hinweis.
        QVERIFY(s.sshPasswordPending() && !s.holdsSshPassword());
        QCOMPARE(s.passwordByHand(), Session::ByHand::No);
        s.writeFromUser("yes\r");   // etwa die Antwort zum Hostschlüssel; der Hinweis kommt trotzdem
        QTRY_COMPARE(s.passwordByHand(), Session::ByHand::Windows);
        QVERIFY(!s.sshPasswordPending());
        QVERIFY(!s.holdsSshPassword());
        QTest::qWait(600);
        QVERIFY(!s.screenText().contains(QStringLiteral("GOT")));
        s.writeFromUser("selbst\r");
        QCOMPARE(s.passwordByHand(), Session::ByHand::No);
        QTRY_VERIFY(s.screenText().contains(QStringLiteral("GOT<selbst>")));
        s.shutdown();
    }
    // Ohne Rechner in der Frage kann sie von einem Programm auf dem Server sein: kein Hinweis.
    void aBareQuestionWhenUnreadable()
    {
        Session s;
        s.setTerminalModeForTest(Pty::Mode::Unknown);
        s.setSshPassword(QStringLiteral("tresor"));
        s.attachBackend(ssh(QString(), QStringLiteral("printf 'Password: '; exec cat -v")), Session::Type::Ssh, 80, 24);
        s.start(80, 24);
        QTRY_VERIFY(s.screenText().contains(QStringLiteral("Password:")));
        QTest::qWait(300);
        QCOMPARE(s.passwordByHand(), Session::ByHand::No);
        QVERIFY(!s.screenText().contains(QStringLiteral("tresor")));
        s.shutdown();
    }
    // Schon die erste Ausgabe im Rohbetrieb gehört zur Sitzung auf dem Server.
    void theFirstOutputAfterTheLogin()
    {
        Session s;
        s.setSshPassword(QStringLiteral("tresor"));
        s.attachBackend(program(QStringLiteral("stty raw -echo; printf \"me@10.0.0.1's password: \"; exec cat -v")), Session::Type::Ssh, 80, 24);
        s.start(80, 24);
        QTRY_VERIFY(s.screenText().contains(QStringLiteral("password:")));
        QTest::qWait(300);
        QVERIFY(!s.sshPasswordPending());
        QVERIFY2(!s.screenText().contains(QStringLiteral("tresor")), qPrintable(s.screenText()));
        s.shutdown();
    }
    // Die Frage kommt in beliebigen Stücken an.
    void theQuestionInPieces()
    {
        const QByteArray whole = "Banner\r\n\x1b[Kme@10.0.0.1's password: ";
        QString pieces;
        for (const char c : whole) pieces += QStringLiteral("printf '\\%1'; sleep 0.01; ").arg(int(uchar(c)), 3, 8, QLatin1Char('0'));
        Session s;
        s.setSshPassword(QStringLiteral("tresor"));
        s.attachBackend(ssh(web(), QStringLiteral("stty -echo; ") + pieces + QStringLiteral("read a; stty echo; printf '\\nGOT<%s>\\n' \"$a\"; ") + kShell), Session::Type::Ssh, 80, 24);
        s.start(80, 24);
        QTRY_VERIFY2(s.screenText().contains(QStringLiteral("GOT<tresor>")), qPrintable(s.screenText()));
        s.shutdown();
    }
    // Eine Sitzung ohne die Art SSH, deren Programm ssh ist (über MCP gestartet), schützt ihre Startzeilen ebenso.
    void sshAsTheProgram()
    {
        delete ssh(QString(), QStringLiteral("printf 'Continue?'; read a; printf 'GOT<%s>\\n' \"$a\"; ") + kShell);
        Session s;
        s.setLoginScript(QStringLiteral("make"));
        auto *pty = new PtyBackend;
        pty->setProgram(m_dir.filePath(QStringLiteral("ssh")) + QStringLiteral(" web"));
        s.attachBackend(pty, Session::Type::Shell, 80, 24);
        s.start(80, 24);
        QTRY_VERIFY(s.screenText().contains(QStringLiteral("Continue?")));
        QTest::qWait(1200);
        QVERIFY2(!s.screenText().contains(QStringLiteral("make")), qPrintable(s.screenText()));
        QVERIFY(s.loginScriptHeld());   // ohne Terminal (`ssh -T`) käme der Rohbetrieb nie
        s.writeFromUser("yes\r");
        QTRY_VERIFY(s.screenText().contains(QStringLiteral("make^M")));
        s.shutdown();
    }

    // --- Startzeilen ---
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
        QTRY_VERIFY(s.screenText().contains(QStringLiteral("SHELL")));
        QTest::qWait(300);
        QVERIFY2(!s.screenText().contains(QStringLiteral("make")), qPrintable(s.screenText()));   // die Frist beginnt neu
        QTRY_VERIFY(s.screenText().contains(QStringLiteral("make^M")));
        s.shutdown();
    }
    // Ein anderes Programm im selben Terminal, ohne dass der Rohbetrieb dazwischen endet: Die Frist beginnt neu.
    void anotherProgramStartsOver()
    {
        auto *b = new FakeBackend;
        Session s;
        s.setTerminalModeForTest(Pty::Mode::Raw);
        s.setLoginScript(QStringLiteral("make"));
        s.attachBackend(b, Session::Type::Ssh, 80, 24);
        s.start(80, 24);
        emit b->dataReceived("x");
        QTest::qWait(1600);   // zwei Fristen lang
        QCOMPARE(b->written, QByteArray());
        b->restless = false;
        QTRY_VERIFY(b->written.contains("make"));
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
