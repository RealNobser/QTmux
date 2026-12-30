#include <QtTest>
#include <QSettings>
#include <QStandardPaths>

#include "ConnectionProfile.h"

using namespace qtmux;

/// Tests für die Connection-Profile-Registry (QTMUX-7). Läuft im QSettings-Testmodus
/// (eigene temporäre Settings-Datei), berührt also keine echten Nutzereinstellungen.
class TestProfiles : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("QTmux"));
        QCoreApplication::setApplicationName(QStringLiteral("QTmuxProfilesTest-%1").arg(QCoreApplication::applicationPid()));
        QSettings().clear();
    }
    void cleanupTestCase() { QSettings().clear(); }

    // Vom gelöschten Profil bleibt nichts in der Ablage, denn der Export nimmt alles unter `profiles/` (QTMUX-253). Auf der
    // Ablage des Systems, nicht auf einer INI-Datei.
    void nothingOfADeletedProfileStays_data() {
        QTest::addColumn<int>("gone");
        QTest::newRow("erstes") << 0;
        QTest::newRow("mittleres") << 1;
        QTest::newRow("letztes") << 2;
    }
    void nothingOfADeletedProfileStays() {
        QFETCH(int, gone);
        auto *reg = ConnectionProfileRegistry::instance();
        const auto add = [reg](const QString &n) {
            reg->saveProfile({{"name", n}, {"type", 1}, {"host", n + ".example.org"}, {"user", "benutzer-" + n}, {"loginScript", "befehl-" + n}});
        };
        const QStringList all{"eins", "zwei", "drei"};
        for (const QString &n : all) add(n);
        reg->removeProfile(all.at(gone));
        const auto stored = [] {
            QSettings s;
            s.sync();
            QStringList out;
            for (const QString &k : s.allKeys())
                if (k.startsWith("profiles/")) out << k + '=' + s.value(k).toString();
            return out.join('\n');
        };
        QVERIFY2(!stored().contains(all.at(gone)), qPrintable(stored()));
        QCOMPARE(stored().count("/name="), 2);
        add(QStringLiteral("vier"));
        QCOMPARE(stored().count("/name="), 3);
        reg->reload();
        QCOMPARE(reg->profiles().size(), 3);
        for (const QString &n : {all.at((gone + 1) % 3), all.at((gone + 2) % 3), QStringLiteral("vier")})
            QCOMPARE(reg->profile(n).value("host").toString(), n + ".example.org");
        while (!reg->profiles().isEmpty()) reg->removeProfile(reg->profiles().first().name);
        QCOMPARE(stored().count("/name="), 0);
    }
    // Was eine frühere Fassung liegen ließ, verschwindet beim Laden; was gilt, bleibt.
    void leftoversOfAnOlderVersionGo() {
        auto *reg = ConnectionProfileRegistry::instance();
        {
            QSettings s;
            s.setValue("profiles/size", 1);
            for (int i : {1, 2, 10}) {
                s.setValue(QStringLiteral("profiles/%1/name").arg(i), QStringLiteral("p%1").arg(i));
                s.setValue(QStringLiteral("profiles/%1/host").arg(i), QStringLiteral("h%1").arg(i));
            }
        }
        reg->reload();
        QCOMPARE(reg->profiles().size(), 1);
        QSettings s;
        QVERIFY(s.contains("profiles/1/host") && !s.contains("profiles/2/host") && !s.contains("profiles/10/name"));
        // Fehlt die Zahl oder ist sie unlesbar, gilt, was lückenlos dasteht: Sonst wären die Profile unsichtbar, und das nächste
        // Speichern oder Zurücksetzen löschte sie, ohne sie zu nennen.
        s.setValue("profiles/2/name", "p2");
        for (const QVariant &size : {QVariant(), QVariant(QStringLiteral("kaputt")), QVariant(-1)}) {
            if (size.isValid()) s.setValue("profiles/size", size);
            else s.remove("profiles/size");
            s.sync();
            reg->reload();
            QCOMPARE(reg->profiles().size(), 2);
            QCOMPARE(reg->profile("p1").value("host").toString(), QStringLiteral("h1"));
        }
        QSettings().remove("profiles");
        reg->reload();
    }

    void upsertPersistRemove() {
        auto *reg = ConnectionProfileRegistry::instance();
        // Sauberer Start (Testmodus kann zwischen Läufen Reste behalten).
        while (!reg->profiles().isEmpty())
            reg->removeProfile(reg->profiles().first().name);
        QCOMPARE(reg->profiles().size(), 0);

        // Anlegen (SSH).
        QVariantMap ssh;
        ssh[QStringLiteral("name")] = QStringLiteral("prod");
        ssh[QStringLiteral("type")] = 1;
        ssh[QStringLiteral("host")] = QStringLiteral("example.com");
        ssh[QStringLiteral("port")] = 2222;
        ssh[QStringLiteral("user")] = QStringLiteral("root");
        ssh[QStringLiteral("loginScript")] = QStringLiteral("cd /srv\ntmux attach");
        ssh[QStringLiteral("passwordSecret")] = QStringLiteral("prod-ssh-pw");
        reg->saveProfile(ssh);
        QCOMPARE(reg->profiles().size(), 1);
        QCOMPARE(reg->profile(QStringLiteral("prod")).value(QStringLiteral("port")).toInt(), 2222);
        // Login-Script (QTMUX-23) wird mitgeführt/persistiert.
        QCOMPARE(reg->profile(QStringLiteral("prod")).value(QStringLiteral("loginScript")).toString(),
                 QStringLiteral("cd /srv\ntmux attach"));
        // Vault-Geheimnis-Name (QTMUX-22-Integration) wird mitgeführt/persistiert.
        QCOMPARE(reg->profile(QStringLiteral("prod")).value(QStringLiteral("passwordSecret")).toString(),
                 QStringLiteral("prod-ssh-pw"));

        // Upsert: gleicher Name → ersetzen, nicht duplizieren.
        ssh[QStringLiteral("port")] = 22;
        reg->saveProfile(ssh);
        QCOMPARE(reg->profiles().size(), 1);
        QCOMPARE(reg->profile(QStringLiteral("prod")).value(QStringLiteral("port")).toInt(), 22);

        // Zweites Profil (Shell).
        QVariantMap sh;
        sh[QStringLiteral("name")] = QStringLiteral("lokal");
        sh[QStringLiteral("type")] = 0;
        sh[QStringLiteral("program")] = QStringLiteral("/bin/zsh");
        reg->saveProfile(sh);
        QCOMPARE(reg->profiles().size(), 2);

        // Namenloses Profil wird ignoriert.
        QVariantMap bad;
        bad[QStringLiteral("name")] = QStringLiteral("   ");
        bad[QStringLiteral("type")] = 0;
        reg->saveProfile(bad);
        QCOMPARE(reg->profiles().size(), 2);

        // Persistenz: eine frische QSettings sieht beide Profile.
        {
            QSettings s;
            const int n = s.beginReadArray(QStringLiteral("profiles"));
            QCOMPARE(n, 2);
            s.endArray();
        }

        // Entfernen.
        reg->removeProfile(QStringLiteral("prod"));
        QCOMPARE(reg->profiles().size(), 1);
        QCOMPARE(reg->profiles().first().name, QStringLiteral("lokal"));
    }

    // QTMUX-47: Die Verbindungen-Kategorie (qml/prefs/CatVerbindungen.qml) blendet den
    // SFTP-Knopf nur bei SSH-Profilen ein — Bedingung `modelData.type === 1`. Dieser
    // Guard sichert, dass der Typ-Wert über Persistenz/Auslesen erhalten bleibt (SSH=1,
    // Shell=0), sonst verschwände der SFTP-Knopf still oder erschiene fälschlich.
    void typePreservedForConnectionsUi() {
        auto *reg = ConnectionProfileRegistry::instance();
        while (!reg->profiles().isEmpty())
            reg->removeProfile(reg->profiles().first().name);

        QVariantMap ssh;
        ssh[QStringLiteral("name")] = QStringLiteral("edge");
        ssh[QStringLiteral("type")] = 1;   // SSH
        ssh[QStringLiteral("host")] = QStringLiteral("edge.example");
        reg->saveProfile(ssh);

        QVariantMap sh;
        sh[QStringLiteral("name")] = QStringLiteral("shell");
        sh[QStringLiteral("type")] = 0;    // lokale Shell
        reg->saveProfile(sh);

        QCOMPARE(reg->profile(QStringLiteral("edge")).value(QStringLiteral("type")).toInt(), 1);
        QCOMPARE(reg->profile(QStringLiteral("shell")).value(QStringLiteral("type")).toInt(), 0);
    }
};

QTEST_GUILESS_MAIN(TestProfiles)
#include "tst_profiles.moc"
