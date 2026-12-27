#include <QtTest>
#include "TestSpeaks.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTemporaryDir>

#include "HierarchyStore.h"
#include "SavedViewStore.h"

#if !defined(Q_OS_WIN)
#include <sys/stat.h>
#include <unistd.h>
#endif

/// Ablage der gespeicherten Sichten (QTMUX-210). Nur in einem eigenen Ordner, nie im echten Profil.
namespace qtmux {

using namespace savedview;
using SE = StoreResult::Error;

namespace {

QString uid(int n) { return QStringLiteral("00000000-0000-4000-8000-%1").arg(n, 12, 10, QLatin1Char('0')); }

SavedView sample(int n, const QString &name = QStringLiteral("Sicht"))
{
    SavedView v;
    v.id = uid(n);
    v.name = name;
    v.createdMs = 1000 + n;
    v.installation = uid(999);
    SavedWindow w;
    SessionEntry s;
    s.uid = uid(500);
    s.workingDir = QStringLiteral("/home/anna/projekt");
    w.sessions = {s};
    v.windows = {w};
    return v;
}

QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
void writeAll(const QString &path, const QByteArray &data)
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(data) != data.size()) qFatal("writeAll");
}
QByteArray json(const SavedView &v)
{
    QByteArray out;
    if (!toJson(v, &out).ok()) qFatal("toJson");
    return out;
}

}  // namespace

class TestSavedViewStore : public QObject {
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_dir;
    QString folder() const { return m_dir->path() + QStringLiteral("/views"); }
    QString file(int n) const { return folder() + QLatin1Char('/') + uid(n) + QStringLiteral(".json"); }

private slots:
    void init()
    {
        m_dir = std::make_unique<QTemporaryDir>();
        QVERIFY(m_dir->isValid());
    }

    void folderSitsNextToTheHierarchy()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCOMPARE(QFileInfo(SavedViewStore::profileFolder()).path(),
                 QFileInfo(HierarchyStore::profileFilePath(HierarchyStore::fileName())).path());
        QCOMPARE(QFileInfo(SavedViewStore::profileFolder()).fileName(), QStringLiteral("views"));
    }

    void saveListLoadRenameRemove()
    {
        const SavedViewStore store(folder());
        QVERIFY(store.list().views.isEmpty());   // der Ordner fehlt noch
        QVERIFY(!QFileInfo::exists(folder()));   // Auflisten legt ihn nicht an
        QVERIFY(store.save(sample(1, "Alt")).ok());
        QVERIFY(store.save(sample(2, "Neu")).ok());
        const ViewList l = store.list();
        QCOMPARE(l.views.size(), 2);
        QCOMPARE(l.skipped, 0);
        QCOMPARE(l.views[0].name, QStringLiteral("Neu"));
        QCOMPARE(l.views[0].id, uid(2));
        QCOMPARE(l.views[0].windows, 1);
        QCOMPARE(l.views[0].sessions, 1);
        QVERIFY(!l.views[0].hasHistory);

        SavedView v;
        QVERIFY(store.load(uid(1), &v).ok());
        QVERIFY(v == sample(1, "Alt"));
        QVERIFY(store.rename(uid(1), QStringLiteral(" Umbenannt ")).ok());
        QVERIFY(store.load(uid(1), &v).ok());
        QVERIFY(v == sample(1, "Umbenannt"));   // sonst nichts geändert
        QCOMPARE(QDir(folder()).entryList(QDir::Files).size(), 2);   // auch kein Rest vom Schreiben

        // Ersetzen, Verlauf in der Liste
        v.windows[0].sessions[0].history = "x";
        QVERIFY(store.save(v).ok());
        QVERIFY(store.list().views[1].hasHistory);

        QVERIFY(store.remove(SavedViewStore::fileNameFor(uid(1))).ok());
        QVERIFY(!QFileInfo::exists(file(1)));
        QVERIFY(QFileInfo::exists(file(2)));
        QCOMPARE(store.load(uid(1), &v).error, SE::NotFound);
        QCOMPARE(store.remove(SavedViewStore::fileNameFor(uid(1))).error, SE::NotFound);
    }

    /// Mit Abdruck wird nur ersetzt, wonach gefragt wurde. Geprüft wird beim Schreiben, nicht vorher.
    void replacingNeedsTheSameFile()
    {
        const SavedViewStore store(folder());
        QVERIFY(store.save(sample(1)).ok());
        const QString stamp = store.list().views.constFirst().stamp;
        QVERIFY(store.save(sample(1, "Anders"), stamp).ok());
        const QByteArray now = readAll(file(1));
        QCOMPARE(store.save(sample(1), stamp).error, SE::Changed);
        QCOMPARE(readAll(file(1)), now);
        QVERIFY(store.remove(SavedViewStore::fileNameFor(uid(1))).ok());
        QCOMPARE(store.save(sample(1), stamp).error, SE::Changed);
        QVERIFY(!QFile::exists(file(1)));
    }

    /// Kurz gesperrt (Windows, gleich nach dem Schreiben) heißt nicht unlesbar; viele Sperren halten die Liste nicht lange auf.
    void aShortLockIsWaitedFor()
    {
        const SavedViewStore plain(folder());
        for (int i = 1; i <= 20; ++i) QVERIFY(plain.save(sample(i)).ok());
        int busy = 3;
        const auto reader = [&](const QString &path, qint64 most) {
            if (busy == 0) return safefile::read(path, most);
            if (busy > 0) --busy;
            safefile::Result r;
            r.busy = true;
            r.error = QStringLiteral("gesperrt");
            return r;
        };
        const SavedViewStore store(folder(), reader);
        SavedView v;
        QVERIFY(store.load(uid(1), &v).ok());
        busy = 3;
        QVERIFY(store.rename(uid(1), QStringLiteral("Neu")).ok());
        busy = -1;
        QElapsedTimer t;
        t.start();
        const ViewList l = store.list();
        QVERIFY2(t.elapsed() < 4 * safefile::kBusyWaitMs, qPrintable(QString::number(t.elapsed())));
        QCOMPARE(l.views.size(), 20);
        QVERIFY(std::none_of(l.views.cbegin(), l.views.cend(), [](const ViewInfo &i) { return i.status.ok(); }));
        const QByteArray before = readAll(file(2));
        QCOMPARE(store.save(sample(2, "Anders")).error, SE::Unreadable);   // gesperrt wird nicht ersetzt
        QCOMPARE(readAll(file(2)), before);
    }

    void onlyTheUserMayRead()
    {
#ifdef Q_OS_WIN
        QSKIP("Rechte nach Unix-Art gibt es hier nicht.");
#else
        const mode_t before = umask(0);
        const SavedViewStore store(folder());
        const bool saved = store.save(sample(1)).ok();
        struct stat st {};
        const int fresh = stat(QFile::encodeName(file(1)).constData(), &st) == 0 ? int(st.st_mode & 0777) : -1;
        // Eine offene Datei wird beim nächsten Schreiben geschlossen.
        chmod(QFile::encodeName(file(1)).constData(), 0666);
        const bool renamed = store.rename(uid(1), QStringLiteral("Neu")).ok();
        const int again = stat(QFile::encodeName(file(1)).constData(), &st) == 0 ? int(st.st_mode & 0777) : -1;
        umask(before);
        QVERIFY(saved);
        QVERIFY(renamed);
        QCOMPARE(fresh, 0600);
        QCOMPARE(again, 0600);
#endif
    }

    void unreadableFilesAreListedAndLeftAlone_data()
    {
        QTest::addColumn<QByteArray>("content");
        QTest::addColumn<int>("error");
        QJsonObject newer = QJsonDocument::fromJson(json(sample(1))).object();
        newer["version"] = kFormatVersion + 1;
        QTest::newRow("kaputt") << QByteArray("{\"format\":\"qtmux-view\"") << int(SE::BadContent);
        QTest::newRow("leer") << QByteArray() << int(SE::BadContent);
        QTest::newRow("fremd") << QByteArray("{\"a\":1}") << int(SE::BadContent);
        QTest::newRow("neuer") << QJsonDocument(newer).toJson() << int(SE::BadContent);
        QTest::newRow("andere Kennung") << json(sample(7)) << int(SE::WrongId);
        QTest::newRow("zu groß") << json(sample(1)) + QByteArray(limits::kMaxFileBytes, ' ') << int(SE::Unreadable);
    }
    void unreadableFilesAreListedAndLeftAlone()
    {
        QFETCH(QByteArray, content);
        QFETCH(int, error);
        const SavedViewStore store(folder());
        QVERIFY(store.save(sample(2)).ok());
        writeAll(file(1), content);

        const ViewList l = store.list();
        QCOMPARE(l.views.size(), 2);
        QVERIFY(l.views[0].status.ok());
        QCOMPARE(int(l.views[1].status.error), error);
        QVERIFY(!l.views[1].status.message.isEmpty());

        SavedView v = sample(3);
        QCOMPARE(int(store.load(uid(1), &v).error), error);
        QVERIFY(v == sample(3));
        QCOMPARE(int(store.save(sample(1)).error), error);
        QCOMPARE(int(store.rename(uid(1), "Neu").error), error);
        QVERIFY(store.remove(SavedViewStore::fileNameFor(uid(2))).ok());   // die andere löschen
        QCOMPARE(readAll(file(1)), content);

        QVERIFY(store.remove(l.views[1].fileName).ok());   // genau sie, auf Wunsch
        QVERIFY(!QFileInfo::exists(file(1)));
    }

    void renameDoesNotDropWhatItCannotRead()
    {
        const SavedViewStore store(folder());
        QVERIFY(store.save(sample(1)).ok());
        QByteArray content = readAll(file(1));
        content.replace("/home/anna/projekt", "/home/anna/zwei\\nZeilen");
        writeAll(file(1), content);
        const StoreResult listed = store.list().views[0].status;
        QVERIFY(listed.ok());
        QCOMPARE(listed.view.omitted.size(), 1);
        QCOMPARE(store.rename(uid(1), "Neu").error, SE::PartlyReadable);
        QCOMPARE(readAll(file(1)), content);
    }

    void saveNamesTheHistoryItDropped()
    {
        // Sieben große Verläufe sind einer zu viel; der dritte ist der größte.
        SavedView v = sample(1);
        SavedWindow &w = v.windows[0];
        w.name = QStringLiteral("Fenster");
        const SessionEntry first = w.sessions[0];
        w.sessions.clear();
        QList<Layout> panes;
        for (int i = 0; i < 7; ++i) {
            w.sessions << first;
            w.sessions.last().uid = uid(500 + i);
            w.sessions.last().history = QByteArray(limits::kMaxHistoryBytes - (i == 2 ? 0 : 3000), 'x');
            panes << Layout::pane(i);
        }
        w.layout.leaf = -1;
        w.layout.children = panes;
        const SavedViewStore store(folder());
        const StoreResult saved = store.save(v);
        QVERIFY2(saved.ok(), qPrintable(saved.message));
        QCOMPARE(saved.view.omitted.size(), 1);
        QCOMPARE(saved.view.omitted[0].what, Omission::What::History);
        QCOMPARE(saved.view.omitted[0].key, uid(502));
        QCOMPARE(saved.view.omitted[0].window, QStringLiteral("Fenster"));
        QVERIFY(!saved.view.omitted[0].message.isEmpty());

        // Auf der Platte fehlt genau dieser Verlauf.
        SavedView back;
        QVERIFY(store.load(uid(1), &back).ok());
        w.sessions[2].history.clear();
        QVERIFY(back == v);
    }

    void renameDoesNotDropAHistory()
    {
        // Eine Datei genau an der Grenze: Ein Zeichen mehr im Namen passt nicht mehr hinein.
        SavedView v = sample(1);
        SavedWindow &w = v.windows[0];
        const SessionEntry first = w.sessions[0];
        w.sessions.clear();
        QList<Layout> panes;
        for (int i = 0; i < 6; ++i) {
            w.sessions << first;
            w.sessions.last().uid = uid(500 + i);
            w.sessions.last().history = QByteArray(limits::kMaxHistoryBytes - 3000, 'x');
            panes << Layout::pane(i);
        }
        w.name = QStringLiteral("n");
        w.layout.leaf = -1;
        w.layout.children = panes;
        const qsizetype gap = limits::kMaxFileBytes - json(v).size();
        QVERIFY(gap > 0 && gap / 4 * 3 / 6 < 3000);
        for (int i = 0; i < 6; ++i) w.sessions[i].history.append(QByteArray(gap / 24 * 3, 'x'));
        w.name.append(QString(gap % 24, QLatin1Char('n')));
        const SavedViewStore store(folder());
        const StoreResult saved = store.save(v);
        QVERIFY2(saved.ok(), qPrintable(saved.message));
        QVERIFY(saved.view.omitted.isEmpty());
        const QByteArray content = readAll(file(1));
        QCOMPARE(content.size(), limits::kMaxFileBytes);

        const StoreResult longer = store.rename(uid(1), QStringLiteral("Sicht2"));
        QCOMPARE(longer.error, SE::PartlyReadable);
        QVERIFY(!longer.message.isEmpty());
        QCOMPARE(longer.view.omitted.size(), 1);
        QCOMPARE(longer.view.omitted[0].what, Omission::What::History);
        QVERIFY(readAll(file(1)) == content);

        QVERIFY(store.rename(uid(1), QStringLiteral("Titel")).ok());   // gleich lang
        SavedView back;
        QVERIFY(store.load(uid(1), &back).ok());
        v.name = QStringLiteral("Titel");
        QVERIFY(back == v);
    }

    void noNameLeavesTheFolder()
    {
        const SavedViewStore store(folder());
        const QString outside = m_dir->path() + QStringLiteral("/hierarchy.json");
        writeAll(outside, "bleibt");
        // Der Name der Sicht ist nur Inhalt.
        QVERIFY(store.save(sample(1, "../hierarchy")).ok());
        QCOMPARE(store.list().views[0].name, QStringLiteral("../hierarchy"));
        QCOMPARE(QDir(folder()).entryList(QDir::Files), QStringList{SavedViewStore::fileNameFor(uid(1))});
        SavedView v;
        for (const QString &bad : {QStringLiteral("../hierarchy"), QString(), QStringLiteral("."), outside, uid(1).toUpper().replace('0', 'A')}) {
            QVERIFY(SavedViewStore::fileNameFor(bad).isEmpty());
            QCOMPARE(store.load(bad, &v).error, SE::BadName);
            QCOMPARE(store.rename(bad, "x").error, SE::BadName);
            SavedView s = sample(1);
            s.id = bad;
            QCOMPARE(store.save(s).error, SE::BadName);
        }
        for (const QString &bad : {QStringLiteral("../hierarchy.json"), outside, QString(), QStringLiteral("../views/%1.json").arg(uid(1))})
            QCOMPARE(store.remove(bad).error, SE::NotFound);
        QCOMPARE(readAll(outside), QByteArray("bleibt"));
        QVERIFY(QFileInfo::exists(file(1)));
    }

    void badRequestsChangeNothing()
    {
        const SavedViewStore store(folder());
        QVERIFY(store.save(sample(1)).ok());
        const QByteArray before = readAll(file(1));
        QCOMPARE(store.rename(uid(1), "a\nb").error, SE::BadRequest);
        QCOMPARE(store.rename(uid(1), "  ").error, SE::BadRequest);
        QCOMPARE(store.save(sample(1, {})).error, SE::BadRequest);
        QCOMPARE(readAll(file(1)), before);
    }

    void strangeNamesAreListed()
    {
        const SavedViewStore store(folder());
        QVERIFY(store.save(sample(1)).ok());
        writeAll(folder() + "/meine.json", json(sample(1)));
        writeAll(folder() + "/notiz.txt", "x");   // heißt nicht wie eine Sicht
        const ViewList l = store.list();
        QCOMPARE(l.views.size(), 2);
        QCOMPARE(l.views[1].fileName, QStringLiteral("meine.json"));
        QCOMPARE(l.views[1].status.error, SE::BadName);
        QVERIFY(store.remove("meine.json").ok());
    }

    void directoryInsteadOfAFile()
    {
        const SavedViewStore store(folder());
        QVERIFY(QDir().mkpath(file(1)));
        writeAll(file(1) + "/inhalt", "bleibt");
        QCOMPARE(store.list().views[0].status.error, SE::NotRegular);
        QCOMPARE(store.save(sample(1)).error, SE::NotRegular);
        QCOMPARE(store.remove(SavedViewStore::fileNameFor(uid(1))).error, SE::NotRegular);
        QCOMPARE(readAll(file(1) + "/inhalt"), QByteArray("bleibt"));
    }

    void pipeAndLinkDoNotHold()
    {
#ifdef Q_OS_WIN
        QSKIP("FIFO und Verweis dieser Art gibt es nur unter Unix.");
#else
        const SavedViewStore store(folder());
        QVERIFY(QDir().mkpath(folder()));
        QCOMPARE(mkfifo(QFile::encodeName(file(1)).constData(), 0600), 0);
        const QString target = m_dir->path() + QStringLiteral("/draußen.json");
        writeAll(target, json(sample(2)));
        QVERIFY(QFile::link(target, file(2)));
        QVERIFY(QFile::link(m_dir->path() + QStringLiteral("/nichts"), file(3)));   // verwaist

        QElapsedTimer t;
        t.start();
        const ViewList l = store.list();
        QCOMPARE(l.views.size(), 3);
        for (const ViewInfo &i : l.views) QCOMPARE(i.status.error, SE::NotRegular);
        for (int n = 1; n <= 3; ++n) {
            SavedView v;
            QCOMPARE(store.load(uid(n), &v).error, SE::NotRegular);
            QCOMPARE(store.save(sample(n)).error, SE::NotRegular);
            QVERIFY(store.remove(SavedViewStore::fileNameFor(uid(n))).ok());
        }
        QVERIFY2(t.elapsed() < 5000, "Ein FIFO hat angehalten.");
        QCOMPARE(readAll(target), json(sample(2)));   // gelöscht wurde der Verweis
        QVERIFY(store.list().views.isEmpty());
#endif
    }

    void numberOfViewsIsLimited()
    {
        const SavedViewStore store(folder());
        QVERIFY(QDir().mkpath(folder()));
        for (int i = 0; i < kMaxViews; ++i) writeAll(file(i), json(sample(i)));
        QCOMPARE(store.save(sample(kMaxViews)).error, SE::TooManyViews);
        QVERIFY(!QFileInfo::exists(file(kMaxViews)));
        QVERIFY(store.save(sample(0, "Ersetzt")).ok());   // Ersetzen geht weiter
        writeAll(file(kMaxViews), json(sample(kMaxViews)));
        const ViewList l = store.list();
        QCOMPARE(l.views.size(), kMaxViews);
        QCOMPARE(l.skipped, 1);
    }

    void failedWriteKeepsTheOldFile()
    {
#ifdef Q_OS_WIN
        QSKIP("Der Schreibschutz eines Ordners wirkt hier nicht so.");
#else
        if (geteuid() == 0) QSKIP("root darf überall schreiben.");
        const SavedViewStore store(folder());
        QVERIFY(store.save(sample(1)).ok());
        const QByteArray before = readAll(file(1));
        QVERIFY(QFile::setPermissions(folder(), QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        const StoreResult r = store.save(sample(1, "Neu"));
        QVERIFY(QFile::setPermissions(folder(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
        QCOMPARE(r.error, SE::WriteFailed);
        QVERIFY(!r.message.isEmpty());
        QCOMPARE(readAll(file(1)), before);
#endif
    }
};

}  // namespace qtmux

QTEST_GUILESS_MAIN(qtmux::TestSavedViewStore)
#include "tst_savedviewstore.moc"
