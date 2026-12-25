#include <QtTest>
#include "TestSpeaks.h"

#include <QDir>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>

#include "HierarchyStore.h"

#if !defined(Q_OS_WIN)
#include <sys/stat.h>
#include <unistd.h>
#endif

/// Ablage des Bestands (QTMUX-167, Stufe 2): Laden aller Fehlerklassen, Sicherung vor dem
/// Überschreiben, kein Schreiben bei „nie“, Rundreise, gescheitertes Schreiben, verzögertes
/// Schreiben, Trennung der Profile, Wegfall der Zugehörigkeit beim endgültigen Schließen.
namespace qtmux {

using namespace hierarchy;

namespace {

QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

void writeAll(const QString &path, const QByteArray &data)
{
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(f.write(data), data.size());
}

Hierarchy sample()
{
    Hierarchy h;
    Project p;
    p.id = QStringLiteral("p1");
    p.name = QStringLiteral("Eins");
    p.shortName = QStringLiteral("E");
    p.dirs = {{QStringLiteral("/x/eins"), DirKind::GitRoot}};
    if (!h.upsertProject(p)) qFatal("upsertProject");
    if (!h.setMembership({QStringLiteral("u-w"), {NodeKind::Project, QStringLiteral("p1")}, Role::Worker, {}}))
        qFatal("setMembership");
    return h;
}

Membership worker(const QString &uid)
{
    return {uid, {NodeKind::Project, QStringLiteral("p1")}, Role::Worker, {}};
}

QStringList backups(const QString &dir)
{
    return QDir(dir).entryList({QStringLiteral("hierarchy.json.bak-*")}, QDir::Files, QDir::Name);
}

}  // namespace

class TestHierarchyStore : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("QTmux"));
        QCoreApplication::setApplicationName(QStringLiteral("QTmuxHierarchyStoreTest"));
        QSettings().clear();
    }

    /// Stufe 5: Ein Aufbau von vorher (Projekt ohne Familie) bleibt lesbar und wird erst
    /// geschrieben, wenn sich etwas ändert.
    void oldFileWithoutFamiliesStaysUntouched()
    {
        QTemporaryDir d;
        const QString path = d.filePath(QStringLiteral("hierarchy.json"));
        // Bewusst anders gesetzt als QTmux schreibt: Ein stilles Neuschreiben fiele auf.
        QByteArray old = QJsonDocument(QJsonDocument::fromJson(sample().toJson()).object()).toJson(QJsonDocument::Indented);
        QVERIFY(old != sample().toJson());
        {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(old);
        }
        const auto bytes = [&path] {
            QFile f(path);
            return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
        };
        HierarchyStore st(path);
        st.setSaveDelayMs(0);
        st.load();
        QCOMPARE(st.hierarchy(), sample());
        QVERIFY(st.hierarchy().families().isEmpty());
        QVERIFY(st.saveNow());
        QCOMPARE(bytes(), old);
        QVERIFY(st.upsertFamily({QStringLiteral("F1"), QStringLiteral("Neu")}));
        QVERIFY(bytes() != old);
        HierarchyStore again(path);
        again.load();
        QCOMPARE(again.hierarchy(), st.hierarchy());
        QVERIFY(again.hierarchy().project(QStringLiteral("p1"))->familyId.isEmpty());
        QVERIFY(backups(d.path()).isEmpty());
    }

    void missingFileIsAnEmptyStore()
    {
        QTemporaryDir d;
        HierarchyStore st(d.filePath(QStringLiteral("hierarchy.json")));
        st.load();
        QCOMPARE(st.loadState(), HierarchyStore::LoadState::Missing);
        QVERIFY(st.writable());
        QVERIFY(!st.hierarchy().hasMemberships());
        QVERIFY(st.saveNow());                         // nichts geändert: nichts zu schreiben
        QVERIFY(!QFileInfo::exists(st.filePath()));
    }

    void roundTrip()
    {
        QTemporaryDir d;
        const QString path = d.filePath(QStringLiteral("hierarchy.json"));
        {
            HierarchyStore st(path);
            st.setSaveDelayMs(0);
            st.load();
            st.replace(sample());
            QVERIFY(!st.dirty());
            QVERIFY(QFileInfo::exists(path));
        }
        HierarchyStore again(path);
        again.load();
        QCOMPARE(again.loadState(), HierarchyStore::LoadState::Loaded);
        QVERIFY(again.hierarchy() == sample());
        QVERIFY(backups(d.path()).isEmpty());
    }

    /// Jede Fehlerklasse von `LoadResult` mit ihrem Urteil: leer arbeiten, und je nach Urteil
    /// sichern oder nie schreiben.
    void loadErrorClasses_data()
    {
        QTest::addColumn<QByteArray>("content");
        QTest::addColumn<int>("state");
        const int unreadable = int(HierarchyStore::LoadState::Unreadable);
        const int refused = int(HierarchyStore::LoadState::Refused);
        const int missing = int(HierarchyStore::LoadState::Missing);
        QTest::newRow("leer") << QByteArray("   \n") << missing;
        QTest::newRow("kein json") << QByteArray("{kaputt") << unreadable;
        QTest::newRow("fremd") << QByteArray(R"({"format":"anderes","version":1})") << unreadable;
        QTest::newRow("version kaputt") << QByteArray(R"({"format":"qtmux-hierarchy","version":"x"})") << unreadable;
        QTest::newRow("ungültig")
            << QByteArray(R"({"format":"qtmux-hierarchy","version":1,"families":[],"projects":[{"id":""}],"members":[]})")
            << unreadable;
        QTest::newRow("neuere fassung")
            << QByteArray(R"({"format":"qtmux-hierarchy","version":99,"families":[],"projects":[],"members":[]})")
            << refused;
        QTest::newRow("zu groß") << QByteArray(limits::kMaxReadBytes + 1, ' ') << refused;
    }
    void loadErrorClasses()
    {
        QFETCH(QByteArray, content);
        QFETCH(int, state);
        QTemporaryDir d;
        const QString path = d.filePath(QStringLiteral("hierarchy.json"));
        writeAll(path, content);
        HierarchyStore st(path);
        st.load();
        QCOMPARE(int(st.loadState()), state);
        QVERIFY(!st.hierarchy().hasMemberships());
        if (st.loadState() != HierarchyStore::LoadState::Missing)
            QVERIFY2(!st.status().value("message").toString().isEmpty(), "Eintrag für den Menschen fehlt");
        QCOMPARE(st.status().value("writable").toBool(), st.loadState() != HierarchyStore::LoadState::Refused);
    }

    /// Gegenprobe zu den Fällen oben: Dieselben Rümpfe mit gültigem Inhalt werden gelesen.
    /// Sonst prüften „neuere fassung“ und „ungültig“ in Wahrheit nur „fremd“.
    void controlWithTheRealMarkerLoads()
    {
        QTemporaryDir d;
        const QString path = d.filePath(QStringLiteral("hierarchy.json"));
        writeAll(path, R"({"format":"qtmux-hierarchy","version":1,"families":[],"projects":[],"members":[]})");
        HierarchyStore st(path);
        st.load();
        QCOMPARE(st.loadState(), HierarchyStore::LoadState::Loaded);
        QVERIFY(sample().toJson().contains(R"("format":"qtmux-hierarchy")"));
    }

    void unreadableIsBackedUpBeforeTheFirstWrite()
    {
        QTemporaryDir d;
        const QString path = d.filePath(QStringLiteral("hierarchy.json"));
        const QByteArray broken("{kaputt, aber vielleicht wertvoll");
        writeAll(path, broken);
        HierarchyStore st(path);
        st.setSaveDelayMs(0);
        st.load();
        QCOMPARE(st.loadState(), HierarchyStore::LoadState::Unreadable);
        QVERIFY(backups(d.path()).isEmpty());          // Laden allein sichert nicht
        QCOMPARE(readAll(path), broken);
        QVERIFY(st.setMembership(worker(QStringLiteral("u1"))));
        const QStringList b = backups(d.path());
        QCOMPARE(b.size(), 1);
        QCOMPARE(readAll(d.filePath(b.first())), broken);
        QCOMPARE(st.backupPath(), d.filePath(b.first()));
        Hierarchy written;
        QVERIFY(Hierarchy::fromJson(readAll(path), &written).ok());
        // Ein zweites Schreiben legt keine zweite Sicherung an und lässt die erste stehen.
        QVERIFY(st.setMembership(worker(QStringLiteral("u2"))));
        QCOMPARE(backups(d.path()), b);
        QCOMPARE(readAll(d.filePath(b.first())), broken);
    }

    /// Eine vorhandene Sicherung mit demselben Zeitstempel wird nie überschrieben.
    void backupNeverOverwritesABackup()
    {
        QTemporaryDir d;
        const QString path = d.filePath(QStringLiteral("hierarchy.json"));
        writeAll(path, "{kaputt");
        // Für die nächsten Sekunden je eine Sicherung vorlegen: Welcher Zeitstempel beim
        // Schreiben auch gilt, er ist schon belegt.
        const QDateTime now = QDateTime::currentDateTime();
        for (int s = 0; s < 5; ++s)
            writeAll(path + QStringLiteral(".bak-") + now.addSecs(s).toString(QStringLiteral("yyyyMMdd-HHmmss")),
                     "alt-" + QByteArray::number(s));
        HierarchyStore st(path);
        st.setSaveDelayMs(0);
        st.load();
        QVERIFY(st.setMembership(worker(QStringLiteral("u1"))));
        for (int s = 0; s < 5; ++s)
            QCOMPARE(readAll(path + QStringLiteral(".bak-") + now.addSecs(s).toString(QStringLiteral("yyyyMMdd-HHmmss"))),
                     "alt-" + QByteArray::number(s));
        QVERIFY2(st.backupPath().contains(QRegularExpression(QStringLiteral("-\\d+$"))), qPrintable(st.backupPath()));
        QCOMPARE(readAll(st.backupPath()), QByteArray("{kaputt"));
    }

    void neverIsNeverWritten_data()
    {
        QTest::addColumn<QByteArray>("content");
        QTest::newRow("neuere fassung")
            << QByteArray(R"({"format":"qtmux-hierarchy","version":99,"families":[],"projects":[],"members":[]})");
        QTest::newRow("zu groß") << QByteArray(limits::kMaxReadBytes + 1, ' ');
    }
    void neverIsNeverWritten()
    {
        QFETCH(QByteArray, content);
        QTemporaryDir d;
        const QString path = d.filePath(QStringLiteral("hierarchy.json"));
        writeAll(path, content);
        HierarchyStore st(path);
        st.setSaveDelayMs(0);
        st.load();
        QCOMPARE(st.loadState(), HierarchyStore::LoadState::Refused);
        QVERIFY(st.setMembership(worker(QStringLiteral("u1"))));   // im Speicher geht es
        QVERIFY(st.hierarchy().membershipOf(QStringLiteral("u1")));
        QVERIFY(!st.saveNow());
        QCOMPARE(readAll(path), content);
        QVERIFY(backups(d.path()).isEmpty());
        QVERIFY(st.dirty());
    }

#if !defined(Q_OS_WIN)
    void aFifoIsNeitherReadNorReplaced()
    {
        QTemporaryDir d;
        const QString path = d.filePath(QStringLiteral("hierarchy.json"));
        QCOMPARE(::mkfifo(QFile::encodeName(path).constData(), 0600), 0);
        HierarchyStore st(path);
        st.setSaveDelayMs(0);
        st.load();                                    // darf nicht blockieren
        QCOMPARE(st.loadState(), HierarchyStore::LoadState::Refused);
        QVERIFY(st.setMembership(worker(QStringLiteral("u1"))));
        QVERIFY(!st.saveNow());
        QVERIFY(!QFileInfo(path).isFile());           // der FIFO steht noch
    }
#endif

    void failedWriteKeepsTheOldFile()
    {
        QTemporaryDir d;
        const QString path = d.filePath(QStringLiteral("hierarchy.json"));
        writeAll(path, sample().toJson());
        HierarchyStore st(path);
        st.setSaveDelayMs(0);
        st.load();
        QCOMPARE(st.loadState(), HierarchyStore::LoadState::Loaded);
        int failures = 0;
        connect(&st, &HierarchyStore::saveFailed, this, [&failures] { ++failures; });
        st.setWriterForTest([](const QString &, const QByteArray &, QString *err) {
            *err = QStringLiteral("Platte voll");
            return false;
        });
        QVERIFY(st.setMembership(worker(QStringLiteral("u-neu"))));
        QCOMPARE(failures, 1);
        QVERIFY(st.dirty());
        QVERIFY(st.lastWriteError().contains(QStringLiteral("Platte voll")));
        QCOMPARE(readAll(path), sample().toJson());
        st.setWriterForTest({});
        QVERIFY(st.saveNow());
        QVERIFY(st.lastWriteError().isEmpty());
        Hierarchy back;
        QVERIFY(Hierarchy::fromJson(readAll(path), &back).ok());
        QVERIFY(back.membershipOf(QStringLiteral("u-neu")));
    }

#if !defined(Q_OS_WIN)
    /// Echtes Scheitern ohne Naht: Ordner schreibgeschützt. QSaveFile darf die alte Datei
    /// nicht anfassen.
    void readOnlyFolderKeepsTheOldFile()
    {
        if (::geteuid() == 0) QSKIP("als root greift der Schreibschutz nicht");
        QTemporaryDir d;
        const QString path = d.filePath(QStringLiteral("hierarchy.json"));
        writeAll(path, sample().toJson());
        HierarchyStore st(path);
        st.setSaveDelayMs(0);
        st.load();
        QVERIFY(QFile::setPermissions(d.path(), QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        st.setMembership(worker(QStringLiteral("u-neu")));
        QFile::setPermissions(d.path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        QVERIFY(st.dirty());
        QCOMPARE(readAll(path), sample().toJson());
    }
#endif

    void writeIsDelayedAndCoalesced()
    {
        QTemporaryDir d;
        const QString path = d.filePath(QStringLiteral("hierarchy.json"));
        HierarchyStore st(path);
        st.setSaveDelayMs(80);
        st.load();
        int writes = 0;
        st.setWriterForTest([&writes](const QString &p, const QByteArray &data, QString *) {
            ++writes;
            QFile f(p);
            return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
        });
        for (int i = 0; i < 5; ++i) QVERIFY(st.setMembership(worker(QStringLiteral("u%1").arg(i))));
        QCOMPARE(writes, 0);
        QVERIFY(!QFileInfo::exists(path));
        QTRY_COMPARE_WITH_TIMEOUT(writes, 1, 2000);
        QVERIFY(!st.dirty());
        QTest::qWait(150);
        QCOMPARE(writes, 1);
        // Beim Beenden: sofort, ohne auf den Takt zu warten.
        QVERIFY(st.setMembership(worker(QStringLiteral("u9"))));
        QVERIFY(st.saveNow());
        QCOMPARE(writes, 2);
    }

    void closedSessionLosesItsMembership()
    {
        QTemporaryDir d;
        HierarchyStore st(d.filePath(QStringLiteral("hierarchy.json")));
        st.setSaveDelayMs(0);
        st.load();
        st.replace(sample());
        st.sessionClosed(QStringLiteral("u-anders"));          // unbekannt: nichts
        QVERIFY(st.hierarchy().membershipOf(QStringLiteral("u-w")));
        st.sessionClosed(QStringLiteral("u-w"));
        QVERIFY(!st.hierarchy().membershipOf(QStringLiteral("u-w")));
        HierarchyStore again(st.filePath());
        again.load();
        QVERIFY(!again.hierarchy().membershipOf(QStringLiteral("u-w")));
        QVERIFY(again.hierarchy().project(QStringLiteral("p1")));   // das Projekt bleibt
    }

    /// Zwei Profile, zwei Dateien: Schreiben in einem lässt die Datei des anderen unberührt.
    void profilesNeverTouchEachOther()
    {
        const QString before = QCoreApplication::applicationName();
        QCoreApplication::setApplicationName(QStringLiteral("QTmux-rollen-a"));
        const QString pathA = HierarchyStore::profileFilePath(HierarchyStore::fileName());
        QCoreApplication::setApplicationName(QStringLiteral("QTmux-rollen-b"));
        const QString pathB = HierarchyStore::profileFilePath(HierarchyStore::fileName());
        QCoreApplication::setApplicationName(before);
        QVERIFY(pathA != pathB);
        QVERIFY(pathA.contains(QStringLiteral("QTmux-rollen-a")));
        QVERIFY(pathB.contains(QStringLiteral("QTmux-rollen-b")));
        QDir().mkpath(QFileInfo(pathB).absolutePath());
        writeAll(pathB, sample().toJson());
        const QByteArray bBefore = readAll(pathB);
        {
            HierarchyStore a(pathA);
            a.setSaveDelayMs(0);
            a.load();
            QVERIFY(a.setMembership(worker(QStringLiteral("nur-in-a"))));
            QVERIFY(QFileInfo::exists(pathA));
        }
        QCOMPARE(readAll(pathB), bBefore);
        QFile::remove(pathA);
        QFile::remove(pathB);
    }

    void checkModeSetting()
    {
        QSettings().remove(QLatin1String(roleaudit::kSettingKey));
        QTemporaryDir d;
        HierarchyStore st(d.filePath(QStringLiteral("h.json")));
        QCOMPARE(st.checkMode(), roleaudit::Mode::Log);           // Vorgabe
        QSettings().setValue(QLatin1String(roleaudit::kSettingKey), QStringLiteral("off"));
        st.reloadSettings();
        QCOMPARE(st.checkMode(), roleaudit::Mode::Off);
        QSettings().setValue(QLatin1String(roleaudit::kSettingKey), QStringLiteral("enforce"));
        st.reloadSettings();
        // Wo es sich nicht einschalten lässt (Windows), wirkt auch der gespeicherte Wert nicht.
        QCOMPARE(st.checkMode(), roleenforce::switchable() ? roleaudit::Mode::Enforce : roleaudit::Mode::Log);
        QCOMPARE(st.unknownCaller(), roleenforce::UnknownCaller::Allow);   // Vorgabe „wie heute“
        QSettings().setValue(QLatin1String(roleenforce::kUnknownCallerKey), QStringLiteral("deny"));
        st.reloadSettings();
        QCOMPARE(st.unknownCaller(), roleenforce::UnknownCaller::Deny);
        QSettings().remove(QLatin1String(roleenforce::kUnknownCallerKey));
        st.reloadSettings();
        QCOMPARE(st.unknownCaller(), roleenforce::UnknownCaller::Allow);
        QSettings().setValue(QLatin1String(roleaudit::kSettingKey), QStringLiteral("quatsch"));
        st.reloadSettings();
        QCOMPARE(st.checkMode(), roleaudit::Mode::Log);
        QSettings().remove(QLatin1String(roleaudit::kSettingKey));
    }

    // --- QTMUX-213: „durchsetzen“ für den ersten Aufbau

    static QString storedLevel() { return QSettings().value(QLatin1String(roleaudit::kSettingKey)).toString(); }
    static hierarchy::Hierarchy oneProject()
    {
        hierarchy::Hierarchy h;
        hierarchy::Project p;
        p.id = p.name = p.shortName = QStringLiteral("P1");
        h.upsertProject(p);
        return h;
    }

    /// Ausgangslage × was danach gilt. „Datei“ ist, was beim Start dalag.
    void firstSetupSwitchesOnEnforcing_data()
    {
        QTest::addColumn<QString>("file");      // „-“ = keine Datei
        QTest::addColumn<QString>("chosen");    // gespeicherte Stufe vorher, leer = nie gewählt
        QTest::addColumn<bool>("switchable");
        QTest::addColumn<QString>("after");
        QTemporaryDir d;
        HierarchyStore w(d.filePath(QStringLiteral("h.json")));
        w.load();
        QVERIFY(w.commit(oneProject()));
        const auto textOf = [&w] { QFile f(w.filePath()); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString(); };
        const QString full = textOf();
        QVERIFY(w.commit({}));
        const QString empty = textOf();
        QVERIFY(!full.isEmpty() && !empty.isEmpty() && full != empty);
        QTest::newRow("neuer Aufbau") << "-" << "" << true << "enforce";
        QTest::newRow("gelesen und leer") << empty << "" << true << "enforce";
        QTest::newRow("Aufbau vorhanden, nie gewählt") << full << "" << true << "";
        QTest::newRow("Mitschreiben gewählt") << "-" << "log" << true << "log";
        QTest::newRow("Prüfung abgeschaltet") << "-" << "off" << true << "off";
        QTest::newRow("Durchsetzen gewählt") << "-" << "enforce" << true << "enforce";
        QTest::newRow("unlesbar") << "{kaputt" << "" << true << "";
        QTest::newRow("Datei ohne Inhalt") << "" << "" << true << "";
        QTest::newRow("Windows") << "-" << "" << false << "";
    }
    void firstSetupSwitchesOnEnforcing()
    {
        QFETCH(QString, file);
        QFETCH(QString, chosen);
        QFETCH(bool, switchable);
        QFETCH(QString, after);
        const auto cleanup = qScopeGuard([] { QSettings().remove(QLatin1String(roleaudit::kSettingKey)); });
        QSettings().remove(QLatin1String(roleaudit::kSettingKey));
        if (!chosen.isEmpty()) QSettings().setValue(QLatin1String(roleaudit::kSettingKey), chosen);
        QTemporaryDir d;
        const QString path = d.filePath(QStringLiteral("h.json"));
        if (file != QLatin1String("-")) writeAll(path, file.toUtf8());
        HierarchyStore st(path);
        st.setSwitchableForTest(switchable);
        st.load();
        const roleaudit::Mode before = st.checkMode();
        const bool promised = st.enforcesFirstSetup();
        QCOMPARE(promised, chosen.isEmpty() && after == QLatin1String("enforce"));
        QCOMPARE(storedLevel(), chosen);   // Laden und Fragen stellen nichts um
        QSignalSpy rights(&st, &HierarchyStore::rightsChanged);
        // Wer am Aufbau hängt, liest schon die neue Stufe.
        roleaudit::Mode seen = before;
        QObject::connect(&st, &HierarchyStore::changed, &st, [&] { seen = st.checkMode(); });
        hierarchy::Hierarchy h = st.hierarchy();
        h.upsertFamily({QStringLiteral("F1"), QStringLiteral("Familie")});
        QVERIFY(st.commitSetup(h));
        QCOMPARE(storedLevel(), after);
        QCOMPARE(st.checkMode(), promised ? roleaudit::Mode::Enforce : before);
        QCOMPARE(seen, st.checkMode());
        QCOMPARE(rights.count(), promised ? 1 : 0);
        QVERIFY(!st.enforcesFirstSetup());
        // Neustart und ein weiterer Aufbau ändern daran nichts.
        HierarchyStore again(path);
        again.setSwitchableForTest(switchable);
        again.load();
        QVERIFY(!again.enforcesFirstSetup());
        h.upsertFamily({QStringLiteral("F2"), QStringLiteral("Zweite")});
        QVERIFY(again.commitSetup(h));
        QCOMPARE(storedLevel(), after);
    }

    /// Scheitert das Anlegen, steht auch die Stufe wie vorher; ebenso nach dem Zurücknehmen.
    void aFailedOrRevertedFirstSetupLeavesTheLevel()
    {
        const auto cleanup = qScopeGuard([] { QSettings().remove(QLatin1String(roleaudit::kSettingKey)); });
        QSettings().remove(QLatin1String(roleaudit::kSettingKey));
        const auto absent = [] { return !QSettings().contains(QLatin1String(roleaudit::kSettingKey)); };
        QTemporaryDir d;
        HierarchyStore st(d.filePath(QStringLiteral("h.json")));
        st.setSwitchableForTest(true);
        st.load();
        QSignalSpy rights(&st, &HierarchyStore::rightsChanged);
        st.setWriterForTest([](const QString &, const QByteArray &, QString *why) {
            if (why) *why = QStringLiteral("Platte voll");
            return false;
        });
        QString why;
        QVERIFY(!st.commitSetup(oneProject(), &why));
        QVERIFY(why.contains(QStringLiteral("Platte voll")));
        QVERIFY(absent());
        QCOMPARE(st.checkMode(), roleaudit::Mode::Log);
        QCOMPARE(rights.count(), 0);
        st.setWriterForTest(nullptr);

        // Zurückgenommen: erst wenn wirklich nichts mehr da ist.
        QVERIFY(st.commitSetup(oneProject()));
        st.revertFirstSetup();
        QCOMPARE(storedLevel(), QStringLiteral("enforce"));
        QVERIFY(st.commit({}));
        st.revertFirstSetup();
        QVERIFY(absent());
        QCOMPARE(st.checkMode(), roleaudit::Mode::Log);
        QVERIFY(st.enforcesFirstSetup());

        // Hat der Mensch seither gewählt, bleibt seine Wahl.
        QVERIFY(st.commitSetup(oneProject()));
        QVERIFY(st.saveRights(roleaudit::Mode::Log, st.unknownCaller()));
        QVERIFY(st.commit({}));
        st.revertFirstSetup();
        QCOMPARE(storedLevel(), QStringLiteral("log"));
        QVERIFY(!st.enforcesFirstSetup());

        // Und eine Stufe, die nicht `commitSetup` gesetzt hat, nimmt niemand zurück.
        QVERIFY(st.saveRights(roleaudit::Mode::Enforce, st.unknownCaller()));
        st.revertFirstSetup();
        QCOMPARE(storedLevel(), QStringLiteral("enforce"));
    }

    /// Wer nur die Stufe für nicht erkannte Aufrufer ändert, hat die andere nicht gewählt.
    void theOtherSettingIsNoChoiceOfTheLevel()
    {
        const auto cleanup = qScopeGuard([] { QSettings().remove(QStringLiteral("roles")); });
        QSettings().remove(QStringLiteral("roles"));
        QTemporaryDir d;
        HierarchyStore st(d.filePath(QStringLiteral("h.json")));
        st.setSwitchableForTest(true);
        st.load();
        QVERIFY(st.saveRights(st.checkMode(), roleenforce::UnknownCaller::Deny));
        QVERIFY(!QSettings().contains(QLatin1String(roleaudit::kSettingKey)));
        QVERIFY(st.enforcesFirstSetup());
    }
};

}  // namespace qtmux

QTEST_GUILESS_MAIN(qtmux::TestHierarchyStore)
#include "tst_hierarchystore.moc"
