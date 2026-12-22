// Passwort aus Profil und Vault für Bilder über SSH, und wann ein abgelehntes wieder versucht wird (QTMUX-171). Mit der
// Verdrahtung, die auch das Programm benutzt.
#include <QtTest>

#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>

#include "ConnectionProfile.h"
#include "RemoteFiles.h"
#include "RemotePasswords.h"
#include "SecretsVault.h"
#include "TestSpeaks.h"

using namespace qtmux;

class TestRemotePasswords : public QObject {
    Q_OBJECT
    QTemporaryDir m_tmp;

    SftpRunner::Options target(const QString &host, int port = 22)
    {
        SftpRunner::Options o;
        o.host = host;
        o.port = port;
        o.user = "ich";
        o.program = m_tmp.filePath("sftp.sh");
        return o;
    }
    int sent(const QByteArray &password) const { QFile f(m_tmp.filePath("log")); return f.open(QIODevice::ReadOnly) ? int(f.readAll().count("[" + password + "]")) : 0; }
    /// Einfügen, bis es scheitert.
    void paste(const SftpRunner::Options &o)
    {
        RemoteFiles r(o);
        QSignalSpy failed(&r, &RemoteFiles::pasteFailed);
        r.paste("bild");
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 20000);
    }

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName("QTmux");
        QCoreApplication::setApplicationName("QTmuxRemotePasswordsTest");
        QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).removeRecursively();
        QVERIFY(m_tmp.isValid());
        const auto put = [this](const char *name, const QByteArray &data) { QFile f(m_tmp.filePath(name)); QVERIFY(f.open(QIODevice::WriteOnly) && f.write(data) == data.size()); };
        put("ssh.sh", "stty -echo; printf \"ich@x's password: \"; read -r p; stty echo; echo; echo \"[$p]\" >> '" + m_tmp.filePath("log").toUtf8() + "'; echo 'ich@x: Permission denied (password).'; exit 255\n");
        put("sftp.sh", "#!/bin/sh\nsh '" + m_tmp.filePath("ssh.sh").toUtf8() + "'\nexit $?\n");
        QFile::setPermissions(m_tmp.filePath("sftp.sh"), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        connectRemotePasswords();
        connectRemotePasswords();
    }
    void cleanupTestCase()
    {
        ConnectionProfileRegistry::instance()->removeProfile("eins");
        ConnectionProfileRegistry::instance()->removeProfile("zwei");
        QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).removeRecursively();
    }

    void onlyTheSavedEntryIsTriedAgain()
    {
#ifdef Q_OS_WIN
        QSKIP("Der Ablauf ist unter Windows aus (RemoteFiles::supported).");
#endif
        auto *vault = SecretsVault::instance();
        auto *profiles = ConnectionProfileRegistry::instance();
        QVERIFY(vault->create("haupt"));
        QVERIFY(vault->setSecret("a", "pa") && vault->setSecret("b", "pb") && vault->setSecret("fremd", "x"));
        profiles->saveProfile({{"name", "eins"}, {"type", 1}, {"host", "web1"}, {"port", 0}, {"user", "ich"}, {"passwordSecret", "a"}});
        profiles->saveProfile({{"name", "zwei"}, {"type", 1}, {"host", "web2"}, {"port", 2222}, {"user", "ich"}, {"passwordSecret", "b"}});
        const auto both = [this] { paste(target("web1")); paste(target("web2", 2222)); };
        both();
        QVERIFY(sent("pa") == 1 && sent("pb") == 1);
        // Nichts davon gibt eines wieder frei: ein anderer Eintrag, sperren und entsperren, einer weniger.
        QVERIFY(vault->setSecret("fremd", "y"));
        vault->lock();
        QVERIFY(vault->unlock("haupt"));
        QVERIFY(vault->removeSecret("fremd"));
        both();
        QVERIFY(sent("pa") == 1 && sent("pb") == 1);
        // Der eigene Eintrag schon, auch mit demselben Wert, und nur für sein Ziel.
        QVERIFY(vault->setSecret("a", "pa"));
        both();
        QCOMPARE(sent("pa"), 2);
        QCOMPARE(sent("pb"), 1);
        // Gesperrt gibt es keines.
        QVERIFY(vault->setSecret("b", "pb"));
        vault->lock();
        both();
        QCOMPARE(sent("pb"), 1);
    }
};

QTEST_GUILESS_MAIN(TestRemotePasswords)
#include "tst_remotepasswords.moc"
