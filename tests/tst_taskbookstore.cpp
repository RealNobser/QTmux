#include <QtTest>

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>

#include "Hierarchy.h"
#include "TaskBookStore.h"

using namespace qtmux;
using namespace qtmux::hierarchy;
using qtmux::roleaccess::Caller;

/// Ablage des Auftragsbuchs (QTMUX-169, Stufe 4, Teil 2): fehlend, beschädigt (Sicherung vor
/// dem ersten Schreiben, nur einmal), neuer und zu groß (nie schreiben), keine reguläre Datei,
/// gescheitertes Schreiben, verzögertes Schreiben, Rundreise.
class TestTaskBookStore : public QObject {
    Q_OBJECT

    static Hierarchy fixture()
    {
        Hierarchy h;
        Project p;
        p.id = QStringLiteral("P1");
        p.name = QStringLiteral("Eins");
        p.shortName = QStringLiteral("E");
        h.upsertProject(p);
        h.setMembership(Membership{"c1", NodeRef{NodeKind::Project, "P1"}, Role::Coordinator, {}});
        h.setMembership(Membership{"w1", NodeRef{NodeKind::Project, "P1"}, Role::Worker, {}});
        return h;
    }
    static QByteArray readAll(const QString &path)
    {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
    static void writeAll(const QString &path, const QByteArray &data)
    {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QCOMPARE(f.write(data), data.size());
    }
    static QStringList backups(const QString &dir)
    {
        return QDir(dir).entryList({QStringLiteral("taskbook.json.bak-*")}, QDir::Files, QDir::Name);
    }
    static taskbook::TaskRef assignOne(TaskBookStore &st)
    {
        const taskbook::Result r = st.assign(fixture(), Caller::session("c1"), "w1", "Aufgabe", {});
        if (!r.ok) qFatal("assign");
        return r.task.ref;
    }

private slots:
    void missingFileThenRoundTrip()
    {
        QTemporaryDir d;
        const QString path = d.filePath(TaskBookStore::fileName());
        TaskBookStore st(path);
        st.setSaveDelayMs(0);
        st.load();
        QCOMPARE(st.loadState(), TaskBookStore::LoadState::Missing);
        QVERIFY(!QFile::exists(path));   // Laden allein schreibt nichts
        QSignalSpy changed(&st, &TaskBookStore::taskChanged);
        const taskbook::TaskRef ref = assignOne(st);
        QCOMPARE(changed.size(), 1);
        QCOMPARE(changed.first().at(1).toInt(), ref.number);
        QVERIFY(QFile::exists(path));
        QVERIFY(st.apply(fixture(), Caller::session("w1"), ref, taskbook::Op::Start, {}).ok);
        // Abgelehntes ändert nichts und schreibt nicht.
        const QByteArray before = readAll(path);
        QVERIFY(!st.apply(fixture(), Caller::session("w1"), ref, taskbook::Op::Withdraw, {}).ok);
        QCOMPARE(changed.size(), 2);
        QCOMPARE(readAll(path), before);

        TaskBookStore again(path);
        again.load();
        QCOMPARE(again.loadState(), TaskBookStore::LoadState::Loaded);
        QCOMPARE(again.book(), st.book());
        QCOMPARE(again.book().find(ref)->state, taskbook::State::InProgress);
        QVERIFY(backups(d.path()).isEmpty());
    }

    void damagedFileGetsOneBackupBeforeWriting()
    {
        QTemporaryDir d;
        const QString path = d.filePath(TaskBookStore::fileName());
        const QByteArray junk("{ kaputt");
        writeAll(path, junk);
        TaskBookStore st(path);
        st.setSaveDelayMs(0);
        st.load();
        QCOMPARE(st.loadState(), TaskBookStore::LoadState::Unreadable);
        QVERIFY(st.writable());
        QCOMPARE(readAll(path), junk);   // Laden schreibt nichts
        QVERIFY(backups(d.path()).isEmpty());
        const taskbook::TaskRef ref = assignOne(st);
        QCOMPARE(backups(d.path()).size(), 1);
        QCOMPARE(readAll(d.filePath(backups(d.path()).first())), junk);
        QCOMPARE(st.backupPath(), d.filePath(backups(d.path()).first()));
        // Eine zweite Änderung legt keine zweite Sicherung an.
        QVERIFY(st.apply(fixture(), Caller::session("w1"), ref, taskbook::Op::Start, {}).ok);
        QCOMPARE(backups(d.path()).size(), 1);
        TaskBookStore again(path);
        again.load();
        QCOMPARE(again.loadState(), TaskBookStore::LoadState::Loaded);
        QCOMPARE(again.book().tasks().size(), 1);
    }

    void refusedFilesAreNeverWritten_data()
    {
        QTest::addColumn<QByteArray>("content");
        QTest::addColumn<bool>("directory");
        QTest::newRow("neuere Fassung") << QByteArray(R"({"format":"qtmux-taskbook","version":99,"tasks":[]})") << false;
        QTest::newRow("zu gross") << QByteArray(int(taskbook::limits::kMaxJsonBytes) + 1, ' ') << false;
        QTest::newRow("Verzeichnis") << QByteArray() << true;
    }
    void refusedFilesAreNeverWritten()
    {
        QFETCH(QByteArray, content);
        QFETCH(bool, directory);
        QTemporaryDir d;
        const QString path = d.filePath(TaskBookStore::fileName());
        if (directory) QVERIFY(QDir().mkpath(path));
        else writeAll(path, content);
        TaskBookStore st(path);
        st.setSaveDelayMs(0);
        st.load();
        QCOMPARE(st.loadState(), TaskBookStore::LoadState::Refused);
        QVERIFY(!st.writable());
        QVERIFY(!st.status().value("message").toString().isEmpty());
        // Arbeiten geht weiter, nur im Speicher.
        assignOne(st);
        QVERIFY(st.dirty());
        QVERIFY(!st.saveNow());
        QVERIFY(backups(d.path()).isEmpty());
        if (directory) QVERIFY(QFileInfo(path).isDir());
        else QCOMPARE(readAll(path), content);
    }

    void failedWriteIsReportedAndKeepsDirty()
    {
        QTemporaryDir d;
        const QString path = d.filePath(TaskBookStore::fileName());
        TaskBookStore st(path);
        st.setSaveDelayMs(0);
        int calls = 0;
        st.setWriterForTest([&](const QString &, const QByteArray &, QString *err) {
            ++calls;
            *err = QStringLiteral("Platte voll");
            return false;
        });
        st.load();
        QSignalSpy failed(&st, &TaskBookStore::saveFailed);
        assignOne(st);
        QCOMPARE(calls, 1);
        QCOMPARE(failed.size(), 1);
        QVERIFY(failed.first().first().toString().contains(QStringLiteral("Platte voll")));
        QVERIFY(st.dirty());
        QVERIFY(st.lastWriteError().contains(QStringLiteral("Platte voll")));
        st.setWriterForTest({});
        QVERIFY(st.saveNow());
        QVERIFY(!st.dirty());
        QVERIFY(st.lastWriteError().isEmpty());
        QVERIFY(QFile::exists(path));
    }

    void saveIsDelayedAndBundled()
    {
        QTemporaryDir d;
        const QString path = d.filePath(TaskBookStore::fileName());
        TaskBookStore st(path);
        st.setSaveDelayMs(80);
        int writes = 0;
        st.setWriterForTest([&](const QString &, const QByteArray &, QString *) { ++writes; return true; });
        st.load();
        const taskbook::TaskRef ref = assignOne(st);
        QVERIFY(st.apply(fixture(), Caller::session("w1"), ref, taskbook::Op::Start, {}).ok);
        QCOMPARE(writes, 0);
        QTRY_COMPARE(writes, 1);
        QTest::qWait(150);
        QCOMPARE(writes, 1);
        QVERIFY(!st.dirty());
        QVERIFY(st.saveNow());   // nichts zu tun
        QCOMPARE(writes, 1);
    }

    void statusHasFixedKeys()
    {
        QTemporaryDir d;
        TaskBookStore st(d.filePath(TaskBookStore::fileName()));
        st.setSaveDelayMs(0);
        st.load();
        assignOne(st);
        const QJsonObject s = st.status();
        for (const char *k : {"state", "message", "path", "writable", "backup", "lastWriteError", "dirty",
                              "open", "total"})
            QVERIFY2(s.contains(QLatin1String(k)), k);
        QCOMPARE(s.value("state").toString(), QStringLiteral("missing"));
        QCOMPARE(s.value("open").toInt(), 1);
        QCOMPARE(s.value("total").toInt(), 1);
    }
};

QTEST_GUILESS_MAIN(TestTaskBookStore)
#include "tst_taskbookstore.moc"
