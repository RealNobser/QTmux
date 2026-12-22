#include <QtTest>

#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QProcess>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTemporaryDir>
#include "TestSpeaks.h"
#ifndef Q_OS_WIN
#include <sys/stat.h>
#endif

#include "PastedImages.h"
#include "RemoteFiles.h"
#include "SftpServer.h"
#include "SkipSummary.h"

using namespace qtmux;

/// Einfügen und Vorschau über `sftp` (QTMUX-171). Der Ablauf läuft gegen das echte `sftp` und den echten
/// `sftp-server`, nur ohne Netz und Anmeldung (`sftp -D`). „Drüben“ ist ein Ordner im Temp.
class TestRemoteFiles : public QObject {
    Q_OBJECT

    QTemporaryDir m_tmp;
    QString m_home;
    int m_serial = 0;
    SkipSummary m_summary;

    void put(const QString &path, const QByteArray &data)
    {
        QDir().mkpath(QFileInfo(path).path());
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write(data) == data.size());
    }
    QString folder() const { return m_home + "/.cache/qtmux/paste"; }
    SftpRunner::Options options() const { return sftpInto(m_home); }
    /// Ein Skript, das sich wie `sftp` meldet, für Antworten, die der echte Server nicht gibt.
    SftpRunner::Options fake(const QByteArray &script)
    {
        const QString path = m_home + "/fake.sh";
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly) || f.write("#!/bin/sh\n" + script) < 0) return {};
        f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        SftpRunner::Options o;
        o.host = "build01";
        o.program = path;
        return o;
    }

    /// Ebenso, aber wie bei `sftp`: Die Anmeldung führt ein eigener Prozess darunter. Nur dem antwortet QTmux.
    SftpRunner::Options fakeLogin(const QByteArray &script)
    {
        put(m_home + "/anmeldung.sh", script);
        return fake("sh -c \"$(cat '" + (m_home + "/anmeldung.sh").toUtf8() + "')\" \"$0\"; exit $?\n");
    }

private slots:
    void cleanupTestCase() { m_summary.print("test_remotefiles"); }
    void init()
    {
        m_summary.caseStarted();
        RemoteFiles::forgetRefusalsForTest();
        QVERIFY(m_tmp.isValid());
        m_home = QDir(m_tmp.path()).canonicalPath() + QStringLiteral("/home%1").arg(++m_serial);
        QVERIFY(QDir().mkpath(m_home));
    }

    /// Die ganze Liste, Wort für Wort: Jede fehlende Zeile ließe etwas aus der Konfiguration des Benutzers durch.
    void argumentsNeverAsk()
    {
        const auto options = [](const QStringList &a) { QStringList o; for (int i = 0; i + 1 < a.size(); ++i) if (a.at(i) == "-o") o << a.at(i + 1); return o; };
        const QStringList common{"StrictHostKeyChecking=yes", "UpdateHostKeys=no", "CheckHostIP=no", "VerifyHostKeyDNS=no", "NoHostAuthenticationForLocalhost=no", "ControlMaster=no", "ControlPath=none", "ControlPersist=no", "ProxyJump=none",
                                 "ProxyCommand=none", "AddKeysToAgent=no", "PubkeyAcceptedAlgorithms=-sk-*,webauthn-sk-*", "PKCS11Provider=none",
                                 "ForwardAgent=no", "GSSAPIDelegateCredentials=no", "LogLevel=ERROR",
                                 "NumberOfPasswordPrompts=1", "BatchMode=yes", "RemoteCommand=none", "RequestTTY=no", "ConnectTimeout=15", "ServerAliveInterval=15",
                                 "ServerAliveCountMax=3"};
        SftpRunner::Options o;
        o.host = "build01";
        QCOMPARE(options(SftpRunner::arguments(o)), common);
        QCOMPARE(SftpRunner::arguments(o).mid(SftpRunner::arguments(o).size() - 2), (QStringList{"--", "build01"}));
        o.user = "ich@firma";
        o.port = 2222;
        o.identity = "/k/id";
        o.password = "geheim";
        const QStringList a = SftpRunner::arguments(o);
        QStringList withPassword = common;
        withPassword.removeOne("BatchMode=yes");
        withPassword << "User=ich@firma";
        QCOMPARE(options(a), withPassword);
        QVERIFY(!a.join(' ').contains("geheim"));
        QCOMPARE(a.last(), QString("build01"));
        QCOMPARE(a.value(a.indexOf("-P") + 1), QString("2222"));
        QCOMPARE(a.value(a.indexOf("-i") + 1), QString("/k/id"));
        o.host = "fe80::1";
        QCOMPARE(SftpRunner::arguments(o).last(), QString("[fe80::1]"));
        QVERIFY(SftpRunner::environment().contains("SSH_ASKPASS_REQUIRE=never") && SftpRunner::environment().contains("TERM=dumb"));
    }

    void onlyPlainTargets()
    {
        const auto plain = [](const QString &host, const QString &user = {}) { SftpRunner::Options o; o.host = host; o.user = user; return SftpRunner::isPlainTarget(o); };
        for (const char *h : {"build01", "a-b.example.com", "10.0.0.5", "fe80::1", "[fe80::1]", "fe80::1%en0", "büro", "my_host"}) QVERIFY2(plain(QString::fromUtf8(h)), h);
        for (const char *h : {"", "-oX=y", "a b", "a:b", "x@y", "sftp://a", "a/b", "a\nb", "a\"b", "[x]"}) QVERIFY2(!plain(QString::fromUtf8(h)), h);
        for (const char *u : {"ich", "ich@firma.example", "FIRMA-ich", "jürgen"}) QVERIFY2(plain("h", QString::fromUtf8(u)), u);
        for (const char *u : {"-x", "a b", "a\"b", "a'b", "a\\b", "a#b", "a\nb"}) QVERIFY2(!plain("h", QString::fromUtf8(u)), u);
        SftpRunner runner;   // startet dann gar nicht erst
        SftpRunner::Options o;
        o.host = "x@y";
        int answer = -1;
        runner.open(o, [&](const SftpRunner::Reply &r) { answer = r.ok; });
        QCOMPARE(answer, 0);
    }

    void rows()
    {
        const QList<RemoteFiles::Row> r = RemoteFiles::parseRows(
            "drwx------    ? ich   staff         320 Dec 22 15:47 .\r\n"
            "-rw-r--r-- 1 user domain users 1234 Jan  2  2023 alt 5.png\r\n"
            "lrwxrwxrwx+ 1 u g 11 Jan  2 10:00 link -> /etc/hosts\r\n"
            "Can't ls: \"/x\" not found\r\r\n");
        QCOMPARE(r.size(), 3);
        QCOMPARE(r.at(0).mode, QString("drwx------"));
        QCOMPARE(r.at(0).name, QString("."));
        QCOMPARE(r.at(1).size, 1234);
        QCOMPARE(r.at(1).name, QString("alt 5.png"));
        QVERIFY(r.at(2).mode.startsWith('l'));
    }

    void folderMustBePrivateAndUnambiguous()
    {
        const auto priv = [](const QByteArray &listing) { return RemoteFiles::isPrivateFolder(RemoteFiles::parseRows(QString::fromUtf8(listing)), "/h/p"); };
        const QByteArray own = "drwx------ 2 u g 64 Jan  2 10:00 /h/p/.\r\n", up = "drwxr-xr-x 2 u g 64 Jan  2 10:00 /h/p/..\r\n";
        QVERIFY(priv(own + up));
        QVERIFY(priv("drwx------ 2 u g 64 Jan  2 10:00 .\r\n"));
        QVERIFY(!priv(up));
        QVERIFY(!priv("drwxrwx--- 2 u g 64 Jan  2 10:00 /h/p/.\r\n"));
        // Namen, die so aussehen: mit Leerzeichen, aus einem anderen Ordner, oder als zweite Zeile daneben.
        QVERIFY(!priv("drwx------ 2 u g 64 Jan  2 10:00 /h/p/. \r\n"));
        QVERIFY(!priv("drwx------ 2 u g 64 Jan  2 10:00 /h/p/x/.\r\n"));
        QVERIFY(!priv("drwxrwx--- 2 u g 64 Jan  2 10:00 /h/p/.\r\n" + own));
    }

    void expiredTakesOnlyOwnRegularFiles()
    {
        const QDateTime now(QDate(2026, 12, 22), QTime(12, 0), QTimeZone::UTC);
        const QString old = pastedimages::fileName(now.addDays(-8), 1), young = pastedimages::fileName(now.addDays(-6), 2);
        const auto file = [](const QString &name, const char *mode = "-rw-------") { return RemoteFiles::Row{mode, 10, "/h/p/" + name, {}}; };
        QCOMPARE(RemoteFiles::expired({file(old), file(young), file(old, "lrwxrwxrwx"), file(old, "drwx------"), file("foto.png"), file(old + ".txt")}, now, {}),
                 QStringList{old});
        QCOMPARE(RemoteFiles::expired({file(old)}, now, old), QStringList());
        // Reste abgerissener Übertragungen: nach einem Tag.
        QCOMPARE(RemoteFiles::expired({file(young + ".part"), file(pastedimages::fileName(now.addSecs(-60), 3) + ".part"), file("x.part")}, now, {}),
                 QStringList{young + ".part"});
        // Die Uhr eines anderen Rechners, der gerade überträgt, darf Stunden anders gehen, in beide Richtungen.
        for (const int hours : {-20, 20})
            QCOMPARE(RemoteFiles::expired({file(pastedimages::fileName(now.addSecs(hours * 3600), 4) + ".part")}, now, {}), QStringList());
        QList<RemoteFiles::Row> many;
        for (int i = 0; i < pastedimages::kMaxFiles + 2; ++i) many << file(pastedimages::fileName(now.addSecs(-i), quint32(i)));
        QCOMPARE(RemoteFiles::expired(many, now, {}).size(), 2);
    }

    void imageAt_data()
    {
        QTest::addColumn<QString>("line");
        QTest::addColumn<QString>("dir");
        QTest::addColumn<QString>("path");
        const auto row = [](const char *name, const char *line, const char *dir, const char *path) {
            QTest::newRow(name) << QString::fromUtf8(line) << QString::fromUtf8(dir) << QString::fromUtf8(path);
        };
        row("absolut", "siehe /srv/bilder/a.png.", "", "/srv/bilder/a.png");
        row("eigener Ordner", "~/shots/ä-1.JPG", "", "~/shots/ä-1.JPG");
        row("relativ ohne Ordner", "shots/a.png", "", "");
        row("relativ", "./shots/a.png", "/home/ich", "/home/ich/shots/a.png");
        row("nackter Name", "a.png", "/home/ich/", "/home/ich/a.png");
        row("in Klammern", "(/srv/a.png)", "", "/srv/a.png");
        row("in Anführung", "\"/srv/a.png\"", "", "/srv/a.png");
        row("kein Bild", "/srv/a.txt", "", "");
        row("SVG", "/srv/a.svg", "", "");
        row("Webadresse", "https://example.invalid/a.png", "/home/ich", "");
        row("Muster", "/srv/*.png", "", "");
        row("Frage", "/srv/?a.png", "", "");
        row("Rückstrich", "/srv/a\\b.png", "", "");
        row("nach oben", "../a.png", "/home/ich", "");
        row("Befehl", "/srv/$(id).png", "", "");
        row("Zeile als Option", "-rf.png", "", "");
    }
    void imageAt()
    {
        QFETCH(QString, line);
        QFETCH(QString, dir);
        QFETCH(QString, path);
        QCOMPARE(RemoteFiles::imageAt(line, line.indexOf("a.") >= 0 ? line.indexOf("a.") : line.size() - 3, dir), path);
    }
    void imageAtOutsideOfWords()
    {
        QCOMPARE(RemoteFiles::imageAt("ab /srv/a.png", 1, {}), QString());
        QCOMPARE(RemoteFiles::imageAt("ab /srv/a.png", 2, {}), QString());
        QCOMPARE(RemoteFiles::imageAt("ab /srv/a.png", 3, {}), QString("/srv/a.png"));
        QCOMPARE(RemoteFiles::imageAt("/srv/a.png", 99, {}), QString());
    }

    void pasteArrivesAndTidies()
    {
        NEEDS_SERVER();
        const QDateTime now = QDateTime::currentDateTimeUtc();
        const QString old = pastedimages::fileName(now.addDays(-9), 1), linked = pastedimages::fileName(now.addDays(-9), 2);
        put(folder() + "/" + old, "alt");
        put(folder() + "/fremd.png", "fremd");
        put(m_home + "/ziel.png", "ziel");
        QVERIFY(QFile::link(m_home + "/ziel.png", folder() + "/" + linked));
        QVERIFY(QDir(folder()).mkdir(pastedimages::fileName(now.addDays(-9), 3)));

        RemoteFiles r(options());
        QSignalSpy pasted(&r, &RemoteFiles::pasted), failed(&r, &RemoteFiles::pasteFailed);
        const QByteArray png(3 * 1024 * 1024, 'p');
        r.paste(png);
        QTRY_VERIFY_WITH_TIMEOUT(pasted.count() + failed.count(), 20000);
        QVERIFY2(failed.isEmpty(), failed.isEmpty() ? "" : qPrintable(failed.first().first().toString()));
        const QString path = pasted.first().first().toString();
        QCOMPARE(QFileInfo(path).path(), folder());
        QVERIFY(pastedimages::timeOf(QFileInfo(path).fileName()).isValid());
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), png);
        constexpr QFile::Permissions kOwner = QFile::ReadUser | QFile::WriteUser | QFile::ReadOwner | QFile::WriteOwner;
        QCOMPARE(QFile::permissions(path), kOwner);
        QCOMPARE(QFile::permissions(folder()), kOwner | QFile::ExeUser | QFile::ExeOwner);

        QTRY_VERIFY(!QFile::exists(folder() + "/" + old));
        QTRY_VERIFY(!r.runnerForTest()->isBusy());
        QVERIFY(QFile::exists(folder() + "/fremd.png"));
        QVERIFY(QFileInfo(folder() + "/" + linked).isSymLink());   // ein Link bleibt, sein Ziel erst recht
        QVERIFY(QFile::exists(m_home + "/ziel.png"));
        QCOMPARE(QDir(folder()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).size(), 4);

        // Zweites Bild über dieselbe Verbindung.
        r.paste("zwei");
        QTRY_COMPARE(pasted.count(), 2);
        QVERIFY(failed.isEmpty());
    }

    void linkedFolderIsRefused_data()
    {
        QTest::addColumn<QString>("link");
        QTest::newRow("qtmux") << "/.cache/qtmux";
        QTest::newRow("paste") << "/.cache/qtmux/paste";
    }
    void linkedFolderIsRefused()
    {
        NEEDS_SERVER();
        QFETCH(QString, link);
        QVERIFY(QDir().mkpath(m_home + "/anderswo/paste"));
        QVERIFY(QDir().mkpath(QFileInfo(m_home + link).path()));
        QVERIFY(QFile::link(m_home + "/anderswo", m_home + link));
        RemoteFiles r(options());
        QSignalSpy pasted(&r, &RemoteFiles::pasted), failed(&r, &RemoteFiles::pasteFailed);
        r.paste("bild");
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 20000);
        QVERIFY(failed.first().first().toString().contains(QString::fromUtf8("gewöhnlicher Ordner")));
        QVERIFY(pasted.isEmpty());
        QCOMPARE(QDir(m_home + "/anderswo").entryList(QDir::AllEntries | QDir::NoDotAndDotDot), QStringList{"paste"});
        QVERIFY(QDir(m_home + "/anderswo/paste").isEmpty());
    }

    /// `chmod` wirkte nicht (fremder Ordner, Dateisystem ohne Rechte): nichts hinlegen.
    void pasteIntoAnOpenFolderFails()
    {
        NEEDS_SERVER();
        RemoteFiles r(fake("d=/home/ich; printf 'x\\nsftp> '\n"
                           "while read -r c rest; do echo \"$c\"; rest=$(echo \"$rest\" | tr -d '\"'); case \"$c\" in\n"
                           " cd) d=$rest;; pwd) echo \"Remote working directory: $d\";;\n"
                           " ls) echo \"drwxrwxrwx 1 u g 5 Jan  2 10:00 $d/.\";; put) touch \"$0.put\";;\n"
                           "esac; printf 'sftp> '; done\n"));
        QSignalSpy failed(&r, &RemoteFiles::pasteFailed);
        r.paste("bild");
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 20000);
        QVERIFY2(failed.first().first().toString().contains(QString::fromUtf8("gewöhnlicher Ordner")), qPrintable(failed.first().first().toString()));
        QVERIFY(!QFile::exists(m_home + "/fake.sh.put"));
    }

    void pasteIntoAFileFails()
    {
        NEEDS_SERVER();
        put(m_home + "/.cache/qtmux", "eine Datei");
        RemoteFiles r(options());
        QSignalSpy failed(&r, &RemoteFiles::pasteFailed);
        r.paste("bild");
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 20000);
        r.paste(QByteArray(RemoteFiles::kMaxBytes + 1, 'x'));
        QCOMPARE(failed.count(), 2);
    }

    void fetchKeepsTheLimits()
    {
        NEEDS_SERVER();
        put(m_home + "/bilder/a b.png", "inhalt");
        put(m_home + "/leer/x.txt", "");
        {
            QFile big(m_home + "/riese.png");
            QVERIFY(big.open(QIODevice::WriteOnly) && big.resize(RemoteFiles::kMaxBytes + 1));
        }
#ifndef Q_OS_WIN
        QCOMPARE(mkfifo(QFile::encodeName(m_home + "/rohr.png").constData(), 0600), 0);
#endif
        QVERIFY(QDir(m_home).mkdir("ordner.png"));
        RemoteFiles r(options());
        QSignalSpy fetched(&r, &RemoteFiles::fetched), failed(&r, &RemoteFiles::fetchFailed);
        r.fetch("~/bilder/a b.png");
        QTRY_COMPARE_WITH_TIMEOUT(fetched.count(), 1, 20000);
        QCOMPARE(fetched.first().at(0).toString(), QString("~/bilder/a b.png"));
        QCOMPARE(fetched.first().at(1).toByteArray(), QByteArray("inhalt"));
        r.fetch(m_home + "/bilder/a b.png");
        QTRY_COMPARE(fetched.count(), 2);
        // Geändert: nicht der gemerkte Stand.
        put(m_home + "/bilder/a b.png", "anderer inhalt");
        r.fetch("~/bilder/a b.png");
        QTRY_COMPARE(fetched.count(), 3);
        QCOMPARE(fetched.last().at(1).toByteArray(), QByteArray("anderer inhalt"));
        int n = 0;
        for (const char *path : {"/riese.png", "/rohr.png", "/ordner.png", "/fehlt.png"}) {
            r.fetch(m_home + QString::fromLatin1(path));
            ++n;
            QTRY_COMPARE(failed.count(), n);
        }
        QVERIFY(failed.first().first().toString().contains(QString::fromUtf8("zu groß")));
        r.fetch("/tmp/a*.png");
        QCOMPARE(failed.count(), ++n);
        r.fetch("relativ.png");
        QCOMPARE(failed.count(), ++n);
        QCOMPARE(fetched.count(), 3);
    }

    /// Ein Prompt zu viel, wie nach Strg+C im falschen Augenblick: Er gilt nicht als Antwort auf den nächsten Befehl.
    void extraPromptIsNoAnswer()
    {
        NEEDS_SERVER();
        RemoteFiles r(fake("stty -echo; printf 'x\\nsftp> '\n"
                           "while read -r c rest; do printf '\\nsftp> '; sleep 0.1; echo \"$c $rest\"; case \"$c\" in\n"
                           " pwd) echo 'Remote working directory: /home/ich';;\n"
                           " ls) echo '-rw-r--r-- 1 u g 5 Jan  2 10:00 a.png';;\n"
                           " get) for f in $(echo \"$rest\" | tr -d '\"'); do :; done; printf 'bytes' > \"$f\";;\n"
                           "esac; printf 'sftp> '; done\n"));
        QSignalSpy fetched(&r, &RemoteFiles::fetched), failed(&r, &RemoteFiles::fetchFailed);
        r.fetch("~/a.png");
        QTRY_VERIFY_WITH_TIMEOUT(fetched.count() + failed.count(), 20000);
        QVERIFY2(failed.isEmpty(), qPrintable(failed.value(0).value(0).toString()));
        QCOMPARE(fetched.first().at(1).toByteArray(), QByteArray("bytes"));
    }

    /// Ein Server, der eine kleine Größe nennt und dann nicht aufhört.
    void lyingServerIsCutOff()
    {
        NEEDS_SERVER();
        RemoteFiles r(fake("printf 'x\\nsftp> '\n"
                           "while read -r c rest; do case \"$c\" in\n"
                           " pwd) printf 'pwd\\nRemote working directory: /home/ich\\nsftp> ';;\n"
                           " ls) printf 'ls\\n-rw-r--r-- 1 u g 5 Jan  2 10:00 a.png\\nsftp> ';;\n"
                           " get) set -- $(echo \"$rest\" | tr -d '\"'); echo $$ > \"$0.pid\"; eval \"f=\\${$#}\"; while :; do dd if=/dev/zero bs=1048576 count=4 2>/dev/null >> \"$f\"; sleep 0.05; done;;\n"
                           "esac; done\n"));
        QSignalSpy fetched(&r, &RemoteFiles::fetched), failed(&r, &RemoteFiles::fetchFailed);
        r.fetch("/srv/a.png");
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 20000);
        QVERIFY(fetched.isEmpty());
        QVERIFY(QFile::exists(m_home + "/fake.sh.pid"));   // es war wirklich im Holen
        QVERIFY(!r.runnerForTest()->isOpen());
    }

    void passwordOnceAndNothingElse()
    {
        NEEDS_SERVER();
        const auto open = [this](const QByteArray &script, const QString &password) {
            SftpRunner::Options o = fakeLogin(script);
            o.password = password;
            SftpRunner runner;
            int answer = -1;
            runner.open(o, [&](const SftpRunner::Reply &r) { answer = r.ok; });
            [&] { QTRY_VERIFY_WITH_TIMEOUT(answer >= 0, 10000); }();
            return answer;
        };
        const QByteArray ask = "stty -echo; printf \"ich@build01's password: \"; read -r p; stty echo; echo; [ \"$p\" = geheim ] && printf 'Connected\\nsftp> ' && read x; ";
        QCOMPARE(open(ask, "geheim"), 1);
        QCOMPARE(open(ask + "stty -echo; printf 'password: '; read p; touch " + (m_home + "/zweites").toUtf8(), "falsch"), 0);
        QVERIFY(!QFile::exists(m_home + "/zweites"));
        QCOMPARE(open(ask, {}), 0);
        QByteArray capital = ask;
        capital.replace("ich@build01's password", "Password");
        QVERIFY(capital != ask);
        QCOMPARE(open(capital, "geheim"), 1);
        // Sieht aus wie eine Abfrage, aber das Terminal zeigt, was getippt wird: keine Antwort.
        const QByteArray visible = "printf 'password: '; read -t 2 p; printf %s \"$p\" > " + (m_home + "/verraten").toUtf8() + "; exit 1";
        QCOMPARE(open(visible, "geheim"), 0);
        QFile leak(m_home + "/verraten");
        QVERIFY(leak.open(QIODevice::ReadOnly));
        QCOMPARE(leak.readAll(), QByteArray());
        QElapsedTimer t;
        t.start();
        QCOMPARE(open("printf \"Enter passphrase for key '/k': \"; read x", "geheim"), 0);
        QCOMPARE(open("printf 'Are you sure you want to continue connecting (yes/no/[fingerprint])? '; read x", "geheim"), 0);
        QVERIFY(t.elapsed() < 8000);
    }

    /// Nach einer gescheiterten Anmeldung meldet sich die Vorschau nicht gleich wieder an, das Einfügen schon.
    void refusedLoginIsNotRepeatedByPreviews()
    {
        NEEDS_SERVER();
        RemoteFiles r(fake("echo x >> \"$0.count\"; echo 'ich@build01: Permission denied (publickey).'; exit 255\n"));
        const auto logins = [this] { QFile f(m_home + "/fake.sh.count"); return f.open(QIODevice::ReadOnly) ? int(f.readAll().count('x')) : 0; };
        QSignalSpy failed(&r, &RemoteFiles::fetchFailed), pasteFailed(&r, &RemoteFiles::pasteFailed);
        r.fetch("/srv/a.png");
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 20000);
        // Was der Rechner vor der Anmeldung schreibt, steht in keiner Meldung.
        QVERIFY(!failed.first().first().toString().contains("Permission") && failed.first().first().toString().contains("build01"));
        r.fetch("/srv/a.png");
        QCOMPARE(failed.count(), 2);
        QCOMPARE(logins(), 1);
        r.paste("bild");
        QTRY_COMPARE_WITH_TIMEOUT(pasteFailed.count(), 1, 20000);
        QCOMPARE(logins(), 2);
    }

    /// Abbestellt, während die Verbindung noch entsteht: Der nächste Auftrag weiß trotzdem, wo „~“ ist.
    void orderReplacedWhileConnecting()
    {
        NEEDS_SERVER();
        put(m_home + "/a.png", "x");
        RemoteFiles r(options());
        QSignalSpy pasted(&r, &RemoteFiles::pasted);
        r.fetch("~/a.png");
        QTest::qWait(20);
        r.paste("bild");
        QTRY_COMPARE_WITH_TIMEOUT(pasted.count(), 1, 20000);
        QCOMPARE(QFileInfo(pasted.first().first().toString()).path(), folder());
    }

    /// Ein abgelehntes Passwort geht nicht noch einmal hinaus, bis ein anderes im Vault steht. Die Vorschau meldet sich nie
    /// mit Passwort an.
    void rejectedPasswordIsNotSentAgain()
    {
        NEEDS_SERVER();
        QString password = "falsch";
        RemoteFiles::setPasswordSource([&](const QString &host, int, const QString &) { return host == "build01" ? password : QString(); });
        const auto reset = qScopeGuard([] { RemoteFiles::setPasswordSource(nullptr); });
        const auto count = [this] { QFile f(m_home + "/fake.sh.pw"); return f.open(QIODevice::ReadOnly) ? int(f.readAll().count('x')) : 0; };
        const SftpRunner::Options o = fakeLogin("case \"$*\" in *BatchMode=yes*) exit 255;; esac\n"
                                           "stty -echo; printf \"build01's password: \"; read -r p; stty echo; echo; echo x >> \"$0.pw\"; echo 'ich@build01: Permission denied (publickey,password).'; exit 255\n");
        RemoteFiles r(o);
        QSignalSpy failed(&r, &RemoteFiles::pasteFailed), noPreview(&r, &RemoteFiles::fetchFailed);
        r.fetch("/srv/a.png");
        QTRY_COMPARE_WITH_TIMEOUT(noPreview.count(), 1, 20000);
        QCOMPARE(count(), 0);
        r.paste("bild");
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 20000);
        QCOMPARE(count(), 1);
        QVERIFY(failed.last().first().toString().contains("abgelehnt"));
        r.paste("bild");
        RemoteFiles other(o);   // auch aus einer zweiten Sitzung zum selben Rechner nicht
        QSignalSpy otherFailed(&other, &RemoteFiles::pasteFailed);
        other.paste("bild");
        QTRY_VERIFY_WITH_TIMEOUT(failed.count() == 2 && otherFailed.count() == 1, 20000);
        QCOMPARE(count(), 1);
        SftpRunner::Options elsewhere = o;   // derselbe Name an einem anderen Port ist ein anderes Ziel
        elsewhere.port = 2222;
        RemoteFiles third(elsewhere);
        QSignalSpy thirdFailed(&third, &RemoteFiles::pasteFailed);
        third.paste("bild");
        QTRY_COMPARE_WITH_TIMEOUT(thirdFailed.count(), 1, 20000);
        QCOMPARE(count(), 2);
        password = "auch falsch";
        r.paste("bild");
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 3, 20000);
        QCOMPARE(count(), 3);
        // Im Vault neu gespeichert, auch dasselbe: Es darf wieder hinaus.
        RemoteFiles::forgetRefusalsForTest();
        r.paste("bild");
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 4, 20000);
        QCOMPARE(count(), 4);
        QVERIFY(!r.runnerForTest()->holdsPasswordForTest());
    }

    /// „Abgelehnt“ heißt es nur, wenn der Rechner abgelehnt hat; nur dann ist das Passwort gesperrt.
    void onlyARefusalLocksThePassword_data()
    {
        QTest::addColumn<QByteArray>("after");
        QTest::addColumn<QString>("says");
        QTest::addColumn<bool>("locked");
        QTest::newRow("abgelehnt") << QByteArray("echo 'x: Permission denied (password).'") << "abgelehnt" << true;
        QTest::newRow("noch einmal") << QByteArray("stty -echo; printf \"ich@build01's password: \"; read -r q; echo x >> \"$0.zwei\"") << "abgelehnt" << true;
        QTest::newRow("erst gefragt, dann das Passwort") << QByteArray("stty -echo; printf \"du@build01's password: \"; read -r q; echo x >> \"$0.zwei\"") << "abgelehnt" << true;
        QTest::newRow("Netz weg") << QByteArray("echo 'Connection reset by peer'") << "brach ab" << false;
        QTest::newRow("kein sftp") << QByteArray("echo 'subsystem request failed on channel 0'; echo 'Connection closed'") << "kein SFTP" << false;
        QTest::newRow("Frage des Servers, die nur so endet") << QByteArray("stty -echo; printf \"(ich@build01) Token's password: \"; read -r q; echo x >> \"$0.zwei\"") << "noch etwas" << false;
        QTest::newRow("zweiter Faktor") << QByteArray("stty -echo; printf '(ich@build01) Verification code: '; read -r q; echo x >> \"$0.zwei\"") << "noch etwas" << false;
    }
    void onlyARefusalLocksThePassword()
    {
        NEEDS_SERVER();
        QFETCH(QByteArray, after);
        QFETCH(QString, says);
        QFETCH(bool, locked);
        RemoteFiles::setPasswordSource([](const QString &, int, const QString &) { return QStringLiteral("geheim"); });
        const auto reset = qScopeGuard([] { RemoteFiles::setPasswordSource(nullptr); });
        RemoteFiles r(fakeLogin("stty -echo; printf \"ich@build01's password: \"; read -r p; stty echo; echo; echo \"$p\" >> \"$0.pw\"; " + after + "; exit 255\n"));
        const auto sent = [this] { QFile f(m_home + "/fake.sh.pw"); return f.open(QIODevice::ReadOnly) ? int(f.readAll().count("geheim")) : 0; };
        QSignalSpy failed(&r, &RemoteFiles::pasteFailed);
        r.paste("bild");
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 20000);
        QVERIFY2(failed.last().first().toString().contains(says), qPrintable(failed.last().first().toString()));
        r.paste("bild");
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 2, 20000);
        QCOMPARE(sent(), locked ? 1 : 2);
        QVERIFY(!QFileInfo::exists(m_home + "/fake.sh.zwei"));
    }

    /// Ein Hilfsprogramm aus der Konfiguration fragt am selben Terminal, verborgen und mit denselben Worten: kein Passwort.
    void onlySshGetsThePassword()
    {
        NEEDS_SERVER();
        SftpRunner::Options o = fake("sh -c 'sh -c \"stty -echo; printf \\\"password: \\\"; read -r p; echo \\\"[\\$p]\\\" > \\\"$0.leck\\\"\"; true' \"$0\"; true\n");
        o.password = "geheim";
        SftpRunner runner;
        SftpRunner::Reply got;
        bool back = false;
        runner.open(o, [&](const SftpRunner::Reply &r) { got = r; back = true; });
        QTRY_VERIFY_WITH_TIMEOUT(back, 20000);
        QVERIFY(!got.ok && !got.passwordSent);
        QCOMPARE(got.why, SftpRunner::Why::NeedsMore);
        QVERIFY(!runner.holdsPasswordForTest());
        QFile leak(m_home + "/fake.sh.leck");
        QVERIFY(!leak.open(QIODevice::ReadOnly) || !leak.readAll().contains("geheim"));
        // Und im Zweifel, wenn unter `sftp` niemand zu sehen ist, auch nicht.
        SftpRunner::Options alone = fake("stty -echo; printf 'password: '; read -r p; echo \"[$p]\" > \"$0.leck2\"\n");
        alone.password = "geheim";
        SftpRunner second;
        back = false;
        second.open(alone, [&](const SftpRunner::Reply &r) { got = r; back = true; });
        QTRY_VERIFY_WITH_TIMEOUT(back, 20000);
        QVERIFY(!got.ok && !got.passwordSent && !QFileInfo::exists(m_home + "/fake.sh.leck2"));
    }

    /// Ein eingestellter Zwischenrechner: eigener Satz, kein Versuch. Sagt `ssh -G` nichts, geht es weiter wie ohne.
    void configuredDetourIsNamed_data()
    {
        QTest::addColumn<QByteArray>("says");
        QTest::addColumn<bool>("tries");
        QTest::newRow("Sprung") << QByteArray("echo 'proxyusefdpass no'; echo 'proxyjump bastion'") << false;
        QTest::newRow("Programm") << QByteArray("echo 'proxycommand nc %h %p'") << false;
        QTest::newRow("ausdrücklich keiner") << QByteArray("echo 'proxycommand none'; echo 'proxyusefdpass no'") << true;
        QTest::newRow("nichts") << QByteArray("exit 255") << true;
        QTest::newRow("hängt") << QByteArray("exec sleep 30") << true;
    }
    void configuredDetourIsNamed()
    {
        NEEDS_SERVER();
        QFETCH(QByteArray, says);
        QFETCH(bool, tries);
        SftpRunner::Options o = fake("echo x >> \"$0.count\"; exit 255\n");
        o.ssh = m_home + "/ssh.sh";
        o.port = 2222;
        o.user = "ich";
        put(o.ssh, "#!/bin/sh\necho \"$*\" > \"$0.args\"\n" + says + "\n");
        QFile::setPermissions(o.ssh, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        RemoteFiles r(o);
        QSignalSpy failed(&r, &RemoteFiles::pasteFailed);
        QElapsedTimer t;
        t.start();
        r.paste("bild");
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 20000);
        QVERIFY(t.elapsed() < 9000);   // fünf Sekunden Geduld
        QCOMPARE(connections(), tries ? 1 : 0);
        QCOMPARE(failed.first().first().toString().contains("Zwischenrechner"), !tries);
        QFile args(o.ssh + ".args");
        QVERIFY(args.open(QIODevice::ReadOnly));
        QCOMPARE(args.readAll().trimmed(), QByteArray("-G -o BatchMode=yes -p 2222 -o User=ich -- build01"));
    }

    /// Hängt das Aufräumen, endet es an seiner eigenen Obergrenze; der Auftrag danach hat seine volle, und auch die gilt.
    void tidyingHasItsOwnLimit()
    {
        NEEDS_SERVER();
        RemoteFiles r(fake("echo x >> \"$0.count\"; d=/home/ich; printf 'x\\nsftp> '\n"
                           "while read -r c rest; do set -- $(echo \"$rest\" | tr -d '\"'); case \"$c\" in\n"
                           " cd) d=$1;;\n pwd) echo \"Remote working directory: $d\";;\n rename) moved=1;;\n"
                           " ls) [ \"$1$moved\" = -la1 ] && while :; do sleep 0.1; done\n"
                           "  [ \"$1\" = -la ] && echo 'drwx------ 2 u g 5 Jan  2 10:00 .' || echo '-rw------- 1 u g 4 Jan  2 10:00 a.png';;\n"
                           " get) case \"$1\" in *ewig*) i=0; while :; do i=$((i+1)); printf '\\ra.png  1%%  %sKB 1.0KB/s 99:00 ETA' $i; sleep 0.1; done;; esac; printf bild > \"$2\";;\n"
                           "esac; printf '\\nsftp> '; done\n"));
        r.setLimitsForTest({60000, 60000, 1500, 700, 200});
        QSignalSpy pasted(&r, &RemoteFiles::pasted), pasteFailed(&r, &RemoteFiles::pasteFailed), fetched(&r, &RemoteFiles::fetched), failed(&r, &RemoteFiles::fetchFailed);
        r.paste("bild");
        QTRY_VERIFY_WITH_TIMEOUT(pasted.count() + pasteFailed.count(), 20000);
        QVERIFY2(pasted.count() == 1, pasteFailed.isEmpty() ? "" : qPrintable(pasteFailed.first().first().toString()));
        QVERIFY(r.runnerForTest()->isBusy());
        QElapsedTimer t;
        t.start();
        r.fetch("/srv/a.png");
        QTRY_VERIFY_WITH_TIMEOUT(fetched.count() + failed.count(), 20000);
        QCOMPARE(fetched.count(), 1);
        QVERIFY(t.elapsed() < 10000);   // seine Grenze, nicht die 20 s eines stummen Befehls
        QCOMPARE(connections(), 2);
        QCOMPARE(r.keptImages(), 1);
        QTRY_COMPARE_WITH_TIMEOUT(r.keptImages(), 0, 2000);
        t.start();
        r.fetch("/srv/ewig.png");
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 20000);
        QVERIFY(t.elapsed() >= 1400 && t.elapsed() < 6000);
    }

    /// Wer immer wieder bestellt und abbestellt, während ein Rest hängt, verlängert dessen Frist nicht.
    void lingeringRestIsNotExtended()
    {
        NEEDS_SERVER();
        RemoteFiles r(fake(slowServer("i=0; while :; do i=$((i+1)); printf '\\ra.png  1%%  %sKB 1.0KB/s 99:00 ETA' $i; sleep 0.1; done")));
        r.setLimitsForTest({60000, 60000, 60000, 2000, 200});
        r.fetch("/srv/a.png");
        QTRY_VERIFY(r.runnerForTest()->isBusy() && r.hasLocalFolder());
        QElapsedTimer t;
        t.start();
        while (connections() < 2 && t.elapsed() < 8000) {
            r.cancel();
            r.fetch("/srv/a.png");
            QTest::qWait(300);
        }
        QVERIFY2(t.elapsed() < 4500, qPrintable(QString::number(t.elapsed())));
        r.cancel();
    }

    /// Ein neuer Auftrag wartet beim Aufräumen nur auf den Befehl, der gerade läuft.
    void newOrderStopsTheTidying()
    {
        NEEDS_SERVER();
        QByteArray listing = "echo 'drwx------ 2 u g 5 Jan  2 10:00 .'";
        for (int i = 0; i < 20; ++i) listing += "; echo '-rw------- 1 u g 4 Jan  2 10:00 " + pastedimages::fileName(QDateTime::currentDateTime().addDays(-30), quint32(i)).toUtf8() + "'";
        RemoteFiles r(fake("d=/home/ich; printf 'x\\nsftp> '\nwhile read -r c rest; do set -- $(echo \"$rest\" | tr -d '\"'); case \"$c\" in\n"
                           " cd) d=$1;;\n pwd) echo \"Remote working directory: $d\";;\n rm) echo x >> \"$0.rm\"; sleep 0.3;;\n"
                           " ls) if [ \"$1\" = -la ]; then " + listing + "; else echo '-rw------- 1 u g 4 Jan  2 10:00 a.png'; fi;;\n"
                           " get) printf bild > \"$2\";;\nesac; printf '\\nsftp> '; done\n"));
        QSignalSpy pasted(&r, &RemoteFiles::pasted), fetched(&r, &RemoteFiles::fetched);
        const auto removed = [this] { QFile f(m_home + "/fake.sh.rm"); return f.open(QIODevice::ReadOnly) ? int(f.readAll().count('x')) : 0; };
        r.paste("bild");
        QTRY_COMPARE_WITH_TIMEOUT(pasted.count(), 1, 20000);
        QTRY_VERIFY_WITH_TIMEOUT(removed() > 0, 5000);
        r.fetch("/srv/a.png");
        QTRY_COMPARE_WITH_TIMEOUT(fetched.count(), 1, 3000);
        QVERIFY2(removed() <= 3, qPrintable(QString::number(removed())));
    }

    /// Verschwindet die Sitzung mitten in der Übertragung, bleibt hier nichts liegen.
    void localFolderGoesWithTheSession()
    {
        NEEDS_SERVER();
        QString folder;
        {
            RemoteFiles r(fake(slowServer("echo \"$2\" > \"$0.wohin\"; printf teil > \"$2\"; while :; do sleep 0.1; done")));
            r.fetch("/srv/a.png");
            QTRY_VERIFY_WITH_TIMEOUT(QFileInfo(m_home + "/fake.sh.wohin").size() > 0, 20000);
            QFile f(m_home + "/fake.sh.wohin");
            QVERIFY(f.open(QIODevice::ReadOnly));
            folder = QFileInfo(QString::fromUtf8(f.readAll().trimmed())).path();
            QVERIFY(QFileInfo(folder).isDir());
        }
        QVERIFY(!QFileInfo::exists(folder));
    }

    /// Eine echte SSH-Verbindung mit Schlüssel, zu einem eigenen `sshd` auf 127.0.0.1. Die Konfiguration verlangt alles, was der
    /// Hintergrund nicht tun darf: gemeinsame Verbindung, Schlüssel nachtragen, fremder Befehl.
    void realSshLeavesNothingBehind()
    {
        NEEDS_SERVER();
        const QString sshd = QFileInfo("/usr/sbin/sshd").isExecutable() ? "/usr/sbin/sshd" : QString(), keygen = QStandardPaths::findExecutable("ssh-keygen");
        if (sshd.isEmpty() || keygen.isEmpty()) SKIP_WITH_REASON(QStringLiteral("Auf diesem System fehlt sshd oder ssh-keygen; eine echte SSH-Verbindung ist hier NICHT belegt."));
        QTemporaryDir k(QStringLiteral("/tmp/qtssh-XXXXXX"));   // kurz: Der Pfad eines Sockets ist begrenzt
        QVERIFY(k.isValid());
        for (const char *key : {"rechner", "zweiter", "ich"})
            QCOMPARE(QProcess::execute(keygen, {"-q", "-t", QByteArray(key) == "zweiter" ? "ecdsa" : "ed25519", "-N", "", "-f", k.filePath(QString::fromLatin1(key))}), 0);
        QVERIFY(QFile::copy(k.filePath("ich.pub"), k.filePath("erlaubt")));
        QTcpServer probe;
        QVERIFY(probe.listen(QHostAddress::LocalHost));
        const QByteArray port = QByteArray::number(probe.serverPort()), dir = QFile::encodeName(k.path());
        probe.close();
        put(k.filePath("sshd"), "Port " + port + "\nListenAddress 127.0.0.1\nHostKey " + dir + "/rechner\nHostKey " + dir + "/zweiter\nPidFile none\nAuthorizedKeysFile " + dir
                + "/erlaubt\nUsePAM no\nStrictModes no\nPasswordAuthentication yes\nBanner " + dir + "/gruss\nKbdInteractiveAuthentication no\nSubsystem sftp " + sftpServerPath().toUtf8() + " -d " + m_home.toUtf8() + "\n");
        put(k.filePath("gruss"), "Willkommen\nich@build01's password: ");   // sieht aus wie die Frage
        QProcess server;
        server.setStandardErrorFile(k.filePath("log"));
        server.start(sshd, {"-D", "-e", "-f", k.filePath("sshd")});
        const auto stop = qScopeGuard([&] { server.kill(); server.waitForFinished(); });
        const auto log = [&] { QFile f(k.filePath("log")); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
        if (!QTest::qWaitFor([&] { return log().contains("listening") || server.state() == QProcess::NotRunning; }, 5000) || server.state() == QProcess::NotRunning)
            SKIP_WITH_REASON(QStringLiteral("sshd startet hier nicht ohne besondere Rechte: %1").arg(QString::fromUtf8(log().left(200))));
        QFile pub(k.filePath("rechner.pub"));
        QVERIFY(pub.open(QIODevice::ReadOnly));
        const QByteArray known = "[127.0.0.1]:" + port + " " + pub.readAll();
        put(k.filePath("bekannt"), known);
        put(k.filePath("config"), "Host build01\n HostName 127.0.0.1\n Port " + port + "\n ControlMaster auto\n ControlPath " + dir + "/master\n ControlPersist 60\n UpdateHostKeys yes\n"
                " RemoteCommand echo falsch\nHost *\n IdentityFile " + dir + "/ich\n IdentitiesOnly yes\n UserKnownHostsFile " + dir + "/bekannt\n GlobalKnownHostsFile /dev/null\n");
        put(k.filePath("sftp"), "#!/bin/sh\nexec sftp -F " + dir + "/config \"$@\"\n");
        QVERIFY(QFile::setPermissions(k.filePath("sftp"), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        SftpRunner::Options o;
        o.host = "build01";
        o.program = k.filePath("sftp");
        {
            RemoteFiles r(o);
            QSignalSpy pasted(&r, &RemoteFiles::pasted), failed(&r, &RemoteFiles::pasteFailed), fetched(&r, &RemoteFiles::fetched);
            r.paste("bild");
            QTRY_VERIFY_WITH_TIMEOUT(pasted.count() + failed.count(), 20000);
            QVERIFY2(failed.isEmpty(), log().constData());
            QCOMPARE(QFileInfo(pasted.first().first().toString()).path(), folder());
            QTRY_VERIFY(!r.runnerForTest()->isBusy());
            r.fetch(pasted.first().first().toString());
            QTRY_COMPARE_WITH_TIMEOUT(fetched.count(), 1, 20000);
            QCOMPARE(fetched.first().at(1).toByteArray(), QByteArray("bild"));
        }
        QTest::qWait(300);
        QVERIFY(!QFileInfo::exists(k.filePath("master")));
        QFile after(k.filePath("bekannt"));
        QVERIFY(after.open(QIODevice::ReadOnly));
        QCOMPARE(after.readAll(), known);
        // Ein unbekannter Rechnerschlüssel ist ein Fehlschlag, keine Frage und kein Eintrag.
        put(k.filePath("bekannt"), "");
        RemoteFiles r(o);
        QSignalSpy failed(&r, &RemoteFiles::fetchFailed);
        r.fetch("~/x.png");
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 20000);
        QCOMPARE(QFileInfo(k.filePath("bekannt")).size(), 0);
        // Auch nicht, wenn die Konfiguration es für diesen Rechner erlaubt.
        QFile config(k.filePath("config"));
        QVERIFY(config.open(QIODevice::ReadOnly));
        const QByteArray before = config.readAll();
        put(k.filePath("config"), "NoHostAuthenticationForLocalhost yes\nVerifyHostKeyDNS yes\nCheckHostIP yes\n" + before);
        RemoteFiles::forgetRefusalsForTest();
        r.fetch("~/x.png");
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 2, 20000);
        // Eine echte Abfrage, ein echtes Nein. (Annehmen kann dieser sshd ohne besondere Rechte keines.)
        put(k.filePath("bekannt"), known);
        put(k.filePath("config"), "PubkeyAuthentication no\nLogLevel QUIET\n" + before);
        RemoteFiles::setPasswordSource([](const QString &, int, const QString &) { return QStringLiteral("falsch"); });
        const auto reset = qScopeGuard([] { RemoteFiles::setPasswordSource(nullptr); });
        QSignalSpy refused(&r, &RemoteFiles::pasteFailed);
        r.paste("bild");
        QTRY_COMPARE_WITH_TIMEOUT(refused.count(), 1, 20000);
        QVERIFY2(refused.first().first().toString().contains("abgelehnt"), qPrintable(refused.first().first().toString()));
        QVERIFY2(log().contains("Failed password"), log().constData());
    }

private:
    /// Langsam, aber mit Befehlen, die gelingen; zählt die Verbindungen.
    QByteArray slowServer(const QByteArray &get) const
    {
        return "echo x >> \"$0.count\"; trap '' INT; printf 'x\\nsftp> '\n"
               "while read -r c rest; do sleep 0.15; set -- $(echo \"$rest\" | tr -d '\"'); case \"$c\" in\n"
               " pwd) echo 'Remote working directory: /home/ich';;\n"
               " ls) echo '-rw-r--r-- 1 u g 5 Jan  2 10:00 a.png';;\n"
               " get) " + get + ";;\n"
               "esac; printf '\\nsftp> '; done\n";
    }
    int connections() const { QFile f(m_home + "/fake.sh.count"); return f.open(QIODevice::ReadOnly) ? int(f.readAll().count('x')) : 0; }

private slots:
    void connectionClosesOnlyWhenIdle()
    {
        NEEDS_SERVER();
        RemoteFiles r(fake(slowServer("printf bytes > \"$2\"")));
        r.setLimitsForTest({250, 60000, 60000});
        QSignalSpy fetched(&r, &RemoteFiles::fetched), failed(&r, &RemoteFiles::fetchFailed);
        r.fetch("/srv/a.png");
        QTRY_COMPARE_WITH_TIMEOUT(fetched.count(), 1, 20000);
        QTest::qWait(150);           // kurz vor dem Schließen; der nächste Auftrag dauert länger als der Rest
        r.fetch("/srv/b.png");
        QTRY_VERIFY_WITH_TIMEOUT(fetched.count() + failed.count() == 2, 20000);
        QVERIFY(failed.isEmpty());
        QCOMPARE(connections(), 1);
        QVERIFY(r.runnerForTest()->isOpen());
        QTRY_VERIFY(!r.runnerForTest()->isOpen());
    }

    void stalledTransferEnds_data()
    {
        QTest::addColumn<QByteArray>("get");
        QTest::addColumn<int>("stall");
        QTest::addColumn<int>("job");
        // `sftp` schreibt seine Zeile auch im Stillstand jede Sekunde neu (gemessen).
        QTest::newRow("steht") << QByteArray("while :; do printf '\\ra.png  46%%  187KB 1.0KB/s - stalled -'; sleep 0.1; done") << 700 << 60000;
        QTest::newRow("kommt nie an") << QByteArray("i=0; while :; do i=$((i+1)); printf '\\ra.png  1%%  %sKB 1.0KB/s 99:00 ETA' $i; sleep 0.1; done") << 700 << 2500;
    }
    void stalledTransferEnds()
    {
        NEEDS_SERVER();
        QFETCH(QByteArray, get);
        QFETCH(int, stall);
        QFETCH(int, job);
        RemoteFiles r(fake(slowServer(get)));
        r.setLimitsForTest({60000, stall, job});
        QSignalSpy failed(&r, &RemoteFiles::fetchFailed);
        QElapsedTimer t;
        t.start();
        r.fetch("/srv/a.png");
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 8000);
        QVERIFY2(job > 10000 || t.elapsed() > 2000, "der Fortschritt zählte nicht");
        QVERIFY(!r.runnerForTest()->isOpen());
        // Ein Einfügen danach, auch mitten in einem neuen Stillstand, kommt an die Reihe.
        r.fetch("/srv/a.png");
        QTest::qWait(900);
        r.paste("bild");
        QTRY_COMPARE_WITH_TIMEOUT(connections(), 3, 15000);
        r.cancel();
    }

    void linksAreFollowedAndTheirTargetCounts()
    {
        NEEDS_SERVER();
        put(m_home + "/ziel.png", "ziel");
        QVERIFY(QDir(m_home).mkdir("ordner"));
        QVERIFY(QFile::link(m_home + "/ziel.png", m_home + "/link.png") && QFile::link(m_home + "/ordner", m_home + "/ordnerlink.png")
                && QFile::link(m_home + "/nichts", m_home + "/tot.png"));
#ifndef Q_OS_WIN
        QCOMPARE(mkfifo(QFile::encodeName(m_home + "/rohr").constData(), 0600), 0);
#endif
        QVERIFY(QFile::link(m_home + "/rohr", m_home + "/rohrlink.png"));
        RemoteFiles r(options());
        QSignalSpy fetched(&r, &RemoteFiles::fetched), failed(&r, &RemoteFiles::fetchFailed);
        r.fetch("~/link.png");
        QTRY_COMPARE_WITH_TIMEOUT(fetched.count(), 1, 20000);
        QCOMPARE(fetched.first().at(1).toByteArray(), QByteArray("ziel"));
        int n = 0;
        for (const char *name : {"~/ordnerlink.png", "~/tot.png", "~/rohrlink.png"}) {
            r.fetch(QString::fromLatin1(name));
            ++n;
            QTRY_COMPARE_WITH_TIMEOUT(failed.count(), n, 20000);
        }
        QCOMPARE(fetched.count(), 1);
    }

    /// Fehlt der Zwischenordner, scheitert der Auftrag; geschrieben wird nie woandershin. Er entsteht erst zum Holen.
    void withoutALocalFolderNothingIsWritten()
    {
        NEEDS_SERVER();
        put(m_home + "/a.png", "inhalt");
        const QString work = m_home + "/arbeit", before = QDir::currentPath();
        QVERIFY(QDir().mkpath(work) && QDir::setCurrent(work));
        const QByteArray tmp = qgetenv("TMPDIR");
        const auto restore = qScopeGuard([&] { QDir::setCurrent(before); if (tmp.isNull()) qunsetenv("TMPDIR"); else qputenv("TMPDIR", tmp); });
        RemoteFiles r(options());
        QSignalSpy fetched(&r, &RemoteFiles::fetched), failed(&r, &RemoteFiles::fetchFailed), notPasted(&r, &RemoteFiles::pasteFailed);
        r.fetch("~/fehlt.png");
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 20000);
        QVERIFY(!r.hasLocalFolder());
        qputenv("TMPDIR", "/gibt/es/nicht");
        r.fetch("~/a.png");
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 2, 20000);
        r.paste("bild");
        QTRY_COMPARE_WITH_TIMEOUT(notPasted.count(), 1, 20000);
        QVERIFY(QDir(work).isEmpty());
        if (tmp.isNull()) qunsetenv("TMPDIR"); else qputenv("TMPDIR", tmp);
        r.fetch("~/a.png");
        QTRY_COMPARE_WITH_TIMEOUT(fetched.count(), 1, 20000);
        QVERIFY(!r.hasLocalFolder() && QDir(work).isEmpty());   // mit der Übertragung wieder fort
    }

    void cancelledTransferStaysSilent()
    {
        NEEDS_SERVER();
        put(m_home + "/a.png", "erstes");
        put(m_home + "/b.png", "zweites");
        RemoteFiles r(options());
        QSignalSpy fetched(&r, &RemoteFiles::fetched), failed(&r, &RemoteFiles::fetchFailed), pasteFailed(&r, &RemoteFiles::pasteFailed), pasted(&r, &RemoteFiles::pasted);
        r.fetch(m_home + "/a.png");
        r.cancel();
        r.fetch(m_home + "/a.png");
        r.fetch(m_home + "/b.png");   // ersetzt den vorigen
        QTRY_COMPARE_WITH_TIMEOUT(fetched.count(), 1, 20000);
        QCOMPARE(fetched.first().at(1).toByteArray(), QByteArray("zweites"));
        // Mitten in der Übertragung: danach ist dieselbe Verbindung wieder brauchbar.
        r.paste(QByteArray(RemoteFiles::kMaxBytes, 'p'));
        QSignalSpy progress(&r, &RemoteFiles::progress);
        QTRY_VERIFY_WITH_TIMEOUT(!progress.isEmpty() || !pasted.isEmpty(), 20000);
        if (r.isPasting()) QVERIFY(!r.fetch(m_home + "/a.png"));   // die Vorschau unterbricht kein Einfügen
        r.cancel();
        r.fetch(m_home + "/a.png");
        QTRY_COMPARE_WITH_TIMEOUT(fetched.count(), 2, 20000);
        QCOMPARE(fetched.last().at(1).toByteArray(), QByteArray("erstes"));
        QVERIFY(failed.isEmpty() && pasteFailed.isEmpty());
        { RemoteFiles gone(options()); gone.paste("x"); }
        QTest::qWait(100);
    }
};

QTEST_GUILESS_MAIN(TestRemoteFiles)
#include "tst_remotefiles.moc"
