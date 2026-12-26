// QTMUX-236: Ein anderer Prozess hält Aufbau oder Auftragsbuch beim Start gesperrt. Kurz: Der Stand ist da und wird weiter
// gespeichert. Länger: Die Datei bleibt unberührt, und das Hauptfenster sagt es. Die Sperre ist ein nachgestellter Leser;
// `aRealLock` nimmt die wirkliche und läuft nur unter Windows.
#include "SafeFileRead.h"
#include "SceneStill.h"
#include "Theme.h"
#include "UiTestEnv.h"
#include "UnseenMain.h"

#include <QElapsedTimer>
#include <QtQml/QQmlExtensionPlugin>

#ifdef Q_OS_WIN
#include <thread>
#endif

Q_IMPORT_QML_PLUGIN(QTmuxPlugin)

using namespace qtmux;
using namespace qtmux::hierarchy;

namespace {
QByteArray bytesOf(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("nicht lesbar");
}
void put(const QString &path, const QByteArray &data)
{
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(f.write(data), data.size());
}
Membership seat(const char *uid, Role role) { return {QString::fromLatin1(uid), {NodeKind::Project, QStringLiteral("p1")}, role, {}}; }
Hierarchy sample()
{
    Hierarchy h;
    Project p;
    p.id = QStringLiteral("p1");
    p.name = QStringLiteral("Eins");
    p.shortName = QStringLiteral("E");
    if (!h.upsertProject(p) || !h.setMembership(seat("c1", Role::Coordinator)) || !h.setMembership(seat("w1", Role::Worker))) qFatal("sample");
    return h;
}
taskbook::Result assign(TaskBookStore &st, const char *title)
{
    return st.assign(sample(), roleaccess::Caller::session(QStringLiteral("c1")), QStringLiteral("w1"), QString::fromLatin1(title), {});
}
/// Beide Dateien, wie ein früherer Lauf sie schrieb.
void fill(const QString &structure, const QString &tasks)
{
    HierarchyStore hs(structure);
    hs.load();
    hs.replace(sample());
    QVERIFY(hs.saveNow());
    TaskBookStore ts(tasks);
    ts.load();
    QVERIFY(assign(ts, "Aufgabe").ok);
    QVERIFY(ts.saveNow());
}
/// Gesperrt für die ersten `times` Versuche, `-1` = immer.
safefile::Reader locked(int times, int *reads, bool busy = true)
{
    return [=](const QString &path, qint64 most) {
        if (times < 0 || *reads < times) {
            ++*reads;
            safefile::Result r;
            r.error = QStringLiteral("gesperrt");
            r.busy = busy;
            return r;
        }
        ++*reads;
        return safefile::read(path, most);
    };
}
QQuickItem *itemNamed(QQuickItem *root, const QString &name)
{
    if (!root || !root->isVisible()) return nullptr;
    if (root->objectName() == name) return root;
    for (QQuickItem *c : root->childItems())
        if (QQuickItem *hit = itemNamed(c, name)) return hit;
    return nullptr;
}
} // namespace

class TestStartLock : public QObject {
    Q_OBJECT
    UnseenMain m_main;

private slots:
    void initTestCase()
    {
        QGuiApplication::setQuitOnLastWindowClosed(false);
        m_main.prepare(QStringLiteral("QTmux-startlock"));
    }
    void cleanup() { m_main.stop(); }

    void onlyALockIsWaitedFor()
    {
        QTemporaryDir d;
        const QString path = d.filePath("datei");
        put(path, "inhalt");
        int reads = 0;
        const safefile::Result late = safefile::readWaiting(path, 100, locked(3, &reads));
        QVERIFY(late.ok);
        QCOMPARE(late.data, QByteArray("inhalt"));
        QCOMPARE(reads, 4);

        reads = 0;
        QElapsedTimer t;
        t.start();
        const safefile::Result never = safefile::readWaiting(path, 100, locked(-1, &reads));
        QVERIFY(!never.ok && never.busy && reads > 1);
        QVERIFY2(t.elapsed() >= safefile::kBusyWaitMs - 20 && t.elapsed() < 5000, qPrintable(QString::number(t.elapsed())));

        reads = 0;
        QVERIFY(!safefile::readWaiting(path, 100, locked(-1, &reads, false)).ok);
        QCOMPARE(reads, 1);
        QVERIFY(!safefile::readWaiting(path, 3, safefile::read).busy);               // zu groß
        QVERIFY(!safefile::readWaiting(d.filePath("fehlt"), 3, safefile::read).busy);
        QVERIFY(!safefile::readWaiting(d.path(), 3, safefile::read).busy);
    }

    void aShortLockCostsNothing()
    {
        QTemporaryDir d;
        const QString structure = d.filePath("hierarchy.json"), tasks = d.filePath("taskbook.json");
        fill(structure, tasks);
        int reads = 0;
        HierarchyStore hs(structure);
        hs.setReaderForTest(locked(3, &reads));
        hs.load();
        QCOMPARE(hs.loadState(), HierarchyStore::LoadState::Loaded);
        QVERIFY(!hs.lockedAtLoad() && hs.hierarchy().membershipOf("w1"));
        QVERIFY(hs.setMembership(seat("w2", Role::Worker)) && hs.saveNow());
        reads = 0;
        TaskBookStore ts(tasks);
        ts.setReaderForTest(locked(3, &reads));
        ts.load();
        QCOMPARE(ts.loadState(), TaskBookStore::LoadState::Loaded);
        QVERIFY(!ts.lockedAtLoad());
        QCOMPARE(ts.book().tasks().size(), 1);
        QVERIFY(assign(ts, "Zweite").ok && ts.saveNow());

        HierarchyStore hs2(structure);
        hs2.load();
        QVERIFY(hs2.hierarchy().membershipOf("w1") && hs2.hierarchy().membershipOf("w2"));
        TaskBookStore ts2(tasks);
        ts2.load();
        QCOMPARE(ts2.book().tasks().size(), 2);
    }

    // Auch nicht, wenn die Sperre später in derselben Laufzeit endet.
    void aLongLockLeavesTheFilesAlone()
    {
        QTemporaryDir d;
        const QString structure = d.filePath("hierarchy.json"), tasks = d.filePath("taskbook.json");
        fill(structure, tasks);
        const QByteArray s0 = bytesOf(structure), t0 = bytesOf(tasks);
        const QStringList files = QDir(d.path()).entryList(QDir::Files);
        {
            int reads = 0;
            HierarchyStore hs(structure);
            hs.setSaveDelayMs(0);
            hs.setReaderForTest(locked(-1, &reads));
            hs.load();
            TaskBookStore ts(tasks);
            ts.setSaveDelayMs(0);
            ts.setReaderForTest(locked(-1, &reads));
            ts.load();
            ts.followHierarchy(&hs);
            QVERIFY(hs.lockedAtLoad() && ts.lockedAtLoad());
            QCOMPARE(hs.loadState(), HierarchyStore::LoadState::Refused);
            QCOMPARE(ts.loadState(), TaskBookStore::LoadState::Refused);

            QString why;
            Hierarchy h = sample();
            QVERIFY(!hs.commit(h, &why) && !why.isEmpty());
            QVERIFY(!hs.commitSetup(h, &why));
            hs.replace(h);
            hs.sessionClosed("w1");
            QVERIFY(!hs.saveNow());
            QVERIFY(!assign(ts, "Neu").ok);
            ts.saveNow();
        }
        QCOMPARE(bytesOf(structure), s0);
        QCOMPARE(bytesOf(tasks), t0);
        QCOMPARE(QDir(d.path()).entryList(QDir::Files), files);
    }

    // Kein anderer Fehler gilt als Sperre.
    void otherErrorsAreNoLock_data()
    {
        QTest::addColumn<QByteArray>("content");
        QTest::addColumn<bool>("readable");
        QTest::newRow("kein JSON") << QByteArray("{kaputt") << true;
        QTest::newRow("neuere Fassung") << QByteArray(R"({"format":"qtmux-hierarchy","version":99})") << true;
        QTest::newRow("zu groß") << QByteArray(2 * qMax(hierarchy::limits::kMaxReadBytes, taskbook::limits::kMaxReadBytes) + 1, ' ') << true;
        QTest::newRow("kein Recht") << QByteArray("{}") << false;
    }
    void otherErrorsAreNoLock()
    {
        QFETCH(QByteArray, content);
        QFETCH(bool, readable);
        QTemporaryDir d;
        const QString path = d.filePath("datei.json");
        put(path, content);
        if (!readable) {
#ifdef Q_OS_WIN
            QSKIP("Leserecht entziehen geht hier nur unter Unix.");
#endif
            QVERIFY(QFile::setPermissions(path, QFile::WriteOwner));
            if (QFile f(path); f.open(QIODevice::ReadOnly)) QSKIP("Dieser Benutzer darf alles lesen.");
        }
        int reads = 0;
        const safefile::Reader counted = [&](const QString &p, qint64 most) { ++reads; return safefile::read(p, most); };
        HierarchyStore hs(path);
        hs.setReaderForTest(counted);
        hs.load();
        QCOMPARE(reads, 1);
        QVERIFY(!hs.lockedAtLoad() && !hs.status().value("message").toString().isEmpty());
        TaskBookStore ts(path);
        ts.setReaderForTest(counted);
        ts.load();
        QCOMPARE(reads, 2);
        QVERIFY(!ts.lockedAtLoad() && !ts.problem().isEmpty());
    }

    // Die wirkliche Sperre, die ein zweiter Faden nach kurzer Zeit löst bzw. hält.
    void aRealLock()
    {
#ifdef Q_OS_WIN
        QTemporaryDir d;
        const QString structure = d.filePath("hierarchy.json"), tasks = d.filePath("taskbook.json");
        fill(structure, tasks);
        const auto hold = [](const QString &path) {
            const QString native = QDir::toNativeSeparators(path);
            return CreateFileW(reinterpret_cast<const wchar_t *>(native.utf16()), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        };
        HANDLE h = hold(structure);
        QVERIFY(h != INVALID_HANDLE_VALUE);
        std::thread release([h] { Sleep(100); CloseHandle(h); });
        HierarchyStore hs(structure);
        hs.load();
        release.join();
        QCOMPARE(hs.loadState(), HierarchyStore::LoadState::Loaded);

        h = hold(tasks);
        QVERIFY(h != INVALID_HANDLE_VALUE);
        TaskBookStore ts(tasks);
        ts.load();
        CloseHandle(h);
        QVERIFY2(ts.lockedAtLoad(), qPrintable(ts.problem()));

        // Ein gesperrter Bereich: Öffnen geht, Lesen nicht.
        const QString native = QDir::toNativeSeparators(structure);
        h = CreateFileW(reinterpret_cast<const wchar_t *>(native.utf16()), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        QVERIFY(h != INVALID_HANDLE_VALUE);
        QVERIFY(LockFile(h, 0, 0, MAXDWORD, 0));
        const safefile::Result part = safefile::read(structure, 1 << 20);
        CloseHandle(h);
        QVERIFY2(!part.ok && part.busy, qPrintable(part.error));
#else
        QSKIP("Diese Sperre gibt es nur unter Windows.");
#endif
    }

    void theWindowSaysSo_data()
    {
        QTest::addColumn<bool>("structure");
        QTest::addColumn<bool>("tasks");
        QTest::addColumn<QString>("lang");
        QTest::addColumn<bool>("dark");
        QTest::addColumn<int>("width");
        QTest::addColumn<QString>("title");
        QTest::newRow("nichts gesperrt") << false << false << "de" << false << 1000 << QString();
        QTest::newRow("Aufbau") << true << false << "de" << false << 1000 << "Familien, Projekte und Rollen sind nicht geladen.";
        QTest::newRow("Aufträge") << false << true << "de" << true << 1000 << "Die Aufträge sind nicht geladen.";
        QTest::newRow("beides, klein") << true << true << "de" << false << 420 << "Familien, Projekte, Rollen und Aufträge sind nicht geladen.";
        QTest::newRow("beides, englisch") << true << true << "en" << true << 1000 << "Families, projects, roles and tasks are not loaded.";
    }
    void theWindowSaysSo()
    {
        QFETCH(bool, structure);
        QFETCH(bool, tasks);
        QFETCH(QString, lang);
        QFETCH(bool, dark);
        QFETCH(int, width);
        QFETCH(QString, title);
        HierarchyStore *hs = HierarchyStore::instance();
        TaskBookStore *ts = TaskBookStore::instance();
        int reads = 0;
        hs->setReaderForTest(safefile::read);
        ts->setReaderForTest(safefile::read);
        QFile::remove(hs->filePath());
        QFile::remove(ts->filePath());
        fill(hs->filePath(), ts->filePath());
        const QByteArray s0 = bytesOf(hs->filePath()), t0 = bytesOf(ts->filePath());
        if (structure) hs->setReaderForTest(locked(-1, &reads));
        if (tasks) ts->setReaderForTest(locked(-1, &reads));
        hs->load();
        ts->load();
        m_main.start(lang);
        if (QTest::currentTestFailed()) return;
        qmlEngine(m_main.win)->singletonInstance<Theme *>("QTmux", "Theme")->setMode(dark ? Theme::Dark : Theme::Light);
        m_main.win->resize(width, 600);
        m_main.win->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_main.win));
        QVERIFY(sceneStill(m_main.win));
        QQuickItem *notice = qobject_cast<QQuickItem *>(m_main.named("lockedNotice"));
        QVERIFY(notice);
        QCOMPARE(notice->isVisible(), !title.isEmpty());
        if (const QString dir = qEnvironmentVariable("QTMUX_TEST_PICTURES"); !dir.isEmpty())
            QVERIFY(m_main.win->grabWindow().save(dir + QStringLiteral("/startlock-%1%2-%3-%4.png").arg(int(structure)).arg(int(tasks)).arg(lang).arg(width)));
        if (!title.isEmpty()) {
            QQuickItem *head = itemNamed(notice, QStringLiteral("noticeTitle")), *text = itemNamed(notice, QStringLiteral("noticeText"));
            QVERIFY(head && text);
            QCOMPARE(head->property("text").toString(), title);
            QVERIFY(text->property("text").toString().contains(lang == u"de" ? QStringLiteral("Starten Sie QTmux neu") : QStringLiteral("Restart QTmux")));
            QCOMPARE(text->property("text").toString().contains(lang == u"de" ? QStringLiteral("Rechte der Rollen") : QStringLiteral("role permissions")), structure);
            // Ganz zu lesen, und das Terminal behält seinen Platz darunter.
            QVERIFY(!text->property("truncated").toBool());
            QVERIFY(text->mapToItem(notice, QPointF(0, text->height())).y() <= notice->height());
            QVERIFY(notice->mapToScene(QPointF(notice->width(), 0)).x() <= m_main.win->width() + 0.5);
            QVERIFY2(notice->height() < m_main.win->height() - 150, qPrintable(QString::number(notice->height())));
        }
        m_main.win->close();
        QTRY_VERIFY(!m_main.win->isVisible());
        m_main.stop();
        hs->saveNow();
        ts->saveNow();
        // Wer nicht geladen ist, schreibt auch beim Beenden nicht.
        if (structure) QCOMPARE(bytesOf(hs->filePath()), s0);
        if (tasks) QCOMPARE(bytesOf(ts->filePath()), t0);
    }
};

int main(int argc, char **argv)
{
    if (argc > 1 && qstrcmp(argv[1], "--test-shell") == 0) return testShell();
#ifdef Q_OS_WIN
    endChildrenWithThisProcess();
#endif
    QTEST_SET_MAIN_SOURCE_PATH
    qputenv("QTMUX_NO_GPU", "1");
    qputenv("QTMUX_REDUCE_MOTION", "1");
    QGuiApplication app(argc, argv);
    qtmux_test::applyWideFontIfAsked();
    TestStartLock t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_startlock.moc"
