#include <QtTest>

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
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

private slots:
    void cleanupTestCase() { m_summary.print("test_remotefiles"); }
    void init()
    {
        m_summary.caseStarted();
        QVERIFY(m_tmp.isValid());
        m_home = QDir(m_tmp.path()).canonicalPath() + QStringLiteral("/home%1").arg(++m_serial);
        QVERIFY(QDir().mkpath(m_home));
    }

    void argumentsNeverAsk()
    {
        SftpRunner::Options o;
        o.host = "build01";
        QStringList a = SftpRunner::arguments(o);
        QVERIFY(a.contains("BatchMode=yes") && a.contains("StrictHostKeyChecking=yes") && a.contains("NumberOfPasswordPrompts=1"));
        QCOMPARE(a.mid(a.size() - 2), (QStringList{"--", "build01"}));
        o.user = "ich";
        o.port = 2222;
        o.identity = "/k/id";
        o.password = "geheim";
        a = SftpRunner::arguments(o);
        QVERIFY(!a.contains("BatchMode=yes"));
        QVERIFY(a.contains("ProxyJump=none") && a.contains("ProxyCommand=none"));   // nie erst an einen Zwischenrechner
        QVERIFY(!a.join(' ').contains("geheim"));
        QCOMPARE(a.last(), QString("ich@build01"));
        QCOMPARE(a.value(a.indexOf("-P") + 1), QString("2222"));
        QCOMPARE(a.value(a.indexOf("-i") + 1), QString("/k/id"));
        o.host = "fe80::1";
        QCOMPARE(SftpRunner::arguments(o).last(), QString("ich@[fe80::1]"));
        o.user.clear();
        o.host = "-oProxyCommand=x";
        a = SftpRunner::arguments(o);
        QCOMPARE(a.at(a.size() - 2), QString("--"));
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
                           " get) for f in $rest; do :; done; printf 'bytes' > \"$f\";;\n"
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
                           " get) set -- $rest; echo $$ > \"$0.pid\"; eval \"f=\\${$#}\"; while :; do dd if=/dev/zero bs=1048576 count=4 2>/dev/null >> \"$f\"; sleep 0.05; done;;\n"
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
            SftpRunner::Options o = fake(script);
            o.password = password;
            SftpRunner runner;
            int answer = -1;
            runner.open(o, [&](const SftpRunner::Reply &r) { answer = r.ok; });
            [&] { QTRY_VERIFY_WITH_TIMEOUT(answer >= 0, 10000); }();
            return answer;
        };
        const QByteArray ask = "stty -echo; printf \"ich@build01's password: \"; read -r p; stty echo; echo; [ \"$p\" = geheim ] && printf 'Connected\\nsftp> ' && read x; ";
        QCOMPARE(open(ask, "geheim"), 1);
        QCOMPARE(open(ask + "printf 'password: '; read p; touch " + (m_home + "/zweites").toUtf8(), "falsch"), 0);
        QVERIFY(!QFile::exists(m_home + "/zweites"));
        QCOMPARE(open(ask, {}), 0);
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
        QVERIFY(failed.first().first().toString().contains("Permission denied"));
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
