#include <QtTest>
#include "gate_helpers.h"
#include "TestSpeaks.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>

#include "Hierarchy.h"
#include "HierarchyStore.h"
#include "TaskBookStore.h"

using namespace qtmux;
using namespace qtmux::hierarchy;
using qtmux::roleaccess::Caller;

/// Ablage des Auftragsbuchs (QTMUX-169, Stufe 4, Teil 2): fehlend, beschädigt, neuer und zu groß
/// (nie schreiben, nichts annehmen, D5), keine reguläre Datei, gescheitertes Schreiben,
/// verzögertes Schreiben, Rundreise, Neubeurteilung bei geänderter Prüfkette (D6).
class TestTaskBookStore : public QObject {
    Q_OBJECT

    static Hierarchy fixture()
    {
        Hierarchy h;
        Project p;
        p.id = QStringLiteral("P1");
        p.name = QStringLiteral("Eins");
        p.shortName = QStringLiteral("E");
        h.upsertProject(gatehelp::old(p));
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

    /// D5: Ein unlesbares Buch nimmt keine Änderung an und wird nie geschrieben; die Zählung
    /// beginnt nicht neu, solange das alte daliegt.
    void damagedFileAcceptsNoChange()
    {
        QTemporaryDir d;
        const QString path = d.filePath(TaskBookStore::fileName());
        const QByteArray junk("{ kaputt");
        writeAll(path, junk);
        TaskBookStore st(path);
        st.setSaveDelayMs(0);
        st.load();
        QCOMPARE(st.loadState(), TaskBookStore::LoadState::Unreadable);
        QVERIFY(!st.writable());
        QVERIFY(!st.acceptsChanges());
        QVERIFY(!st.problem().isEmpty());
        QSignalSpy notices(&st, &TaskBookStore::noticesRaised);
        const taskbook::Result r = st.assign(fixture(), Caller::session("c1"), "w1", "Aufgabe", {});
        QVERIFY(!r.ok);
        QCOMPARE(r.reason, taskbook::Reason::BookUnavailable);
        QVERIFY(st.book().tasks().isEmpty());
        QVERIFY(!st.dirty());
        QVERIFY(st.saveNow());   // nichts zu tun
        QCOMPARE(readAll(path), junk);
        QVERIFY(backups(d.path()).isEmpty());
        QCOMPARE(notices.size(), 0);
        QCOMPARE(st.status().value("acceptsChanges").toBool(), false);
        QCOMPARE(st.status().value("problem").toString(), st.problem());
    }

    void refusedFilesAreNeverWritten_data()
    {
        QTest::addColumn<QByteArray>("content");
        QTest::addColumn<bool>("directory");
        QTest::newRow("neuere Fassung") << QByteArray(R"({"format":"qtmux-taskbook","version":99,"tasks":[]})") << false;
        QTest::newRow("zu gross") << QByteArray(int(taskbook::limits::kMaxReadBytes) + 1, ' ') << false;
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
        // D5: keine Änderung, auch nicht im Speicher.
        QCOMPARE(st.assign(fixture(), Caller::session("c1"), "w1", "Aufgabe", {}).reason,
                 taskbook::Reason::BookUnavailable);
        QVERIFY(!st.dirty());
        QVERIFY(st.saveNow());   // nichts zu tun
        QVERIFY(backups(d.path()).isEmpty());
        if (directory) QVERIFY(QFileInfo(path).isDir());
        else QCOMPARE(readAll(path), content);
    }

    /// D5: Scheitert das Schreiben, nimmt das Buch ab dann nichts an, bis ein erneuter Versuch
    /// gelingt; Benachrichtigungen gehen erst nach gelungenem Schreiben hinaus.
    void failedWriteBlocksChangesAndHoldsNotices()
    {
        QTemporaryDir d;
        const QString path = d.filePath(TaskBookStore::fileName());
        TaskBookStore st(path);
        st.setSaveDelayMs(0);
        st.setRetryDelayMs(0);   // in diesem Test nur von Hand erneut
        bool fail = true;
        int calls = 0;
        st.setWriterForTest([&](const QString &, const QByteArray &, QString *err) {
            ++calls;
            if (fail) *err = QStringLiteral("Platte voll");
            return !fail;
        });
        st.load();
        QSignalSpy failed(&st, &TaskBookStore::saveFailed);
        QSignalSpy notices(&st, &TaskBookStore::noticesRaised);
        const taskbook::TaskRef ref = assignOne(st);   // angenommen; das Schreiben scheitert danach
        QCOMPARE(calls, 1);
        QCOMPARE(failed.size(), 1);
        QVERIFY(failed.first().first().toString().contains(QStringLiteral("Platte voll")));
        QCOMPARE(notices.size(), 0);   // erst speichern, dann benachrichtigen
        QVERIFY(st.dirty());
        QVERIFY(!st.acceptsChanges());
        QVERIFY(st.problem().contains(QStringLiteral("Platte voll")));
        const taskbook::Result r = st.apply(fixture(), Caller::session("w1"), ref, taskbook::Op::Start, {});
        QCOMPARE(r.reason, taskbook::Reason::BookUnavailable);
        QCOMPARE(st.book().find(ref)->state, taskbook::State::Assigned);
        fail = false;
        QVERIFY(st.saveNow());
        QVERIFY(!st.dirty());
        QVERIFY(st.acceptsChanges());
        QVERIFY(st.lastWriteError().isEmpty());
        QCOMPARE(notices.size(), 1);
        QVERIFY(st.apply(fixture(), Caller::session("w1"), ref, taskbook::Op::Start, {}).ok);
    }

    /// D5: Der erneute Versuch läuft von selbst.
    void retryRunsByItself()
    {
        QTemporaryDir d;
        TaskBookStore st(d.filePath(TaskBookStore::fileName()));
        st.setSaveDelayMs(0);
        st.setRetryDelayMs(30);
        int calls = 0;
        st.setWriterForTest([&](const QString &, const QByteArray &, QString *err) {
            ++calls;
            if (calls < 3) *err = QStringLiteral("noch nicht");
            return calls >= 3;
        });
        st.load();
        QSignalSpy notices(&st, &TaskBookStore::noticesRaised);
        assignOne(st);
        QVERIFY(!st.acceptsChanges());
        QTRY_VERIFY(st.acceptsChanges());
        // J2: der vierte Lauf schreibt, dass die Notiz hinaus ist (geschrieben war sie vorgemerkt).
        QCOMPARE(calls, 4);
        QCOMPARE(notices.size(), 1);
    }

    /// D5: Auch mit verzögertem Schreiben kommen die Benachrichtigungen erst danach.
    void noticesFollowTheDelayedSave()
    {
        QTemporaryDir d;
        TaskBookStore st(d.filePath(TaskBookStore::fileName()));
        st.setSaveDelayMs(60);
        st.load();
        QSignalSpy notices(&st, &TaskBookStore::noticesRaised);
        assignOne(st);
        QCOMPARE(notices.size(), 0);
        QTRY_COMPARE(notices.size(), 1);
        QVERIFY(!st.dirty());
    }

    /// D6: Ändert der Mensch die Prüfkette in der Ablage der Hierarchie, beurteilt das Buch die
    /// offenen Aufträge neu und benachrichtigt nach dem Speichern.
    void followsTheGateChain()
    {
        QTemporaryDir d;
        HierarchyStore hs(d.filePath(QStringLiteral("hierarchy.json")), d.filePath(QStringLiteral("role-audit.jsonl")));
        hs.setSaveDelayMs(0);
        hs.load();
        Hierarchy h = fixture();
        Project p = *h.project("P1");
        p.gates = {Gate{GateKind::Test, {}}};
        h.upsertProject(gatehelp::old(p));
        h.setMembership(Membership{"t1", NodeRef{NodeKind::Project, "P1"}, Role::Tester, {}});
        hs.replace(h);
        TaskBookStore st(d.filePath(TaskBookStore::fileName()));
        st.setSaveDelayMs(0);
        st.load();
        st.followHierarchy(&hs);
        const taskbook::TaskRef ref = assignOne(st);
        QVERIFY(st.apply(hs.hierarchy(), Caller::session("w1"), ref, taskbook::Op::Start, {}).ok);
        taskbook::OpArgs a;
        a.commit = QStringLiteral("aaaaaaa1111");
        QVERIFY(st.apply(hs.hierarchy(), Caller::session("w1"), ref, taskbook::Op::Submit, a).ok);
        QCOMPARE(st.book().find(ref)->state, taskbook::State::InReview);
        QSignalSpy notices(&st, &TaskBookStore::noticesRaised);
        // Das einzige Tor fällt weg: frei.
        p.gates.clear();
        h.upsertProject(gatehelp::old(p));
        hs.replace(h);
        QCOMPARE(st.book().find(ref)->state, taskbook::State::Approved);
        QVERIFY(!st.dirty());
        QCOMPARE(notices.size(), 1);
        // Und zurück: wieder zur Prüfung.
        p.gates = {Gate{GateKind::Test, {}}};
        h.upsertProject(gatehelp::old(p));
        hs.replace(h);
        QCOMPARE(st.book().find(ref)->state, taskbook::State::InReview);
        // Die Datei trägt den neuen Stand.
        TaskBookStore again(d.filePath(TaskBookStore::fileName()));
        again.load();
        QCOMPARE(again.book().find(ref)->state, taskbook::State::InReview);
    }

    /// Sicherheitsprüfung zu D6: Ändert sich die Kette, während das Buch nichts annimmt, läuft
    /// die Neubeurteilung nach, sobald das Speichern wieder gelingt.
    void reevaluationWaitsForTheBook()
    {
        QTemporaryDir d;
        HierarchyStore hs(d.filePath(QStringLiteral("hierarchy.json")), d.filePath(QStringLiteral("role-audit.jsonl")));
        hs.setSaveDelayMs(0);
        hs.load();
        Hierarchy h = fixture();
        Project p = *h.project("P1");
        p.gates = {Gate{GateKind::Test, {}}};
        h.upsertProject(gatehelp::old(p));
        h.setMembership(Membership{"t1", NodeRef{NodeKind::Project, "P1"}, Role::Tester, {}});
        hs.replace(h);
        TaskBookStore st(d.filePath(TaskBookStore::fileName()));
        st.setSaveDelayMs(0);
        st.setRetryDelayMs(0);
        bool fail = false;
        st.setWriterForTest([&](const QString &, const QByteArray &, QString *err) {
            if (fail) *err = QStringLiteral("Platte voll");
            return !fail;
        });
        st.load();
        st.followHierarchy(&hs);
        const taskbook::TaskRef ref = assignOne(st);
        QVERIFY(st.apply(hs.hierarchy(), Caller::session("w1"), ref, taskbook::Op::Start, {}).ok);
        taskbook::OpArgs a;
        a.commit = QStringLiteral("aaaaaaa1111");
        fail = true;
        QVERIFY(st.apply(hs.hierarchy(), Caller::session("w1"), ref, taskbook::Op::Submit, a).ok);
        QVERIFY(!st.acceptsChanges());
        p.gates.clear();
        h.upsertProject(gatehelp::old(p));
        hs.replace(h);
        QCOMPARE(st.book().find(ref)->state, taskbook::State::InReview);   // noch nicht
        fail = false;
        QVERIFY(st.saveNow());
        QCOMPARE(st.book().find(ref)->state, taskbook::State::Approved);
        QVERIFY(!st.dirty());
    }

    /// L1: Kein offener Auftrag lebt ohne Projekt weiter, gleich wann es verschwand. Nur ein Aufbau,
    /// der sich nicht lesen ließ, zieht nichts zurück; dann nennt die Ablage die Aufträge.
    void tasksWithoutTheirProject_data()
    {
        QTest::addColumn<QString>("hierarchyFile");   // was beim Start daliegt
        QTest::addColumn<bool>("withdrawn");
        QTest::newRow("gelesen, Projekt fehlt") << "ohne P1" << true;   // Ende zwischen den beiden Dateien
        QTest::newRow("Datei fehlt") << "" << false;
        QTest::newRow("Datei kaputt") << "{kaputt" << false;
        QTest::newRow("Datei aus neuerer Fassung") << "neuer" << false;
    }
    void tasksWithoutTheirProject()
    {
        QFETCH(QString, hierarchyFile);
        QFETCH(bool, withdrawn);
        QTemporaryDir d;
        const QString book = d.filePath(TaskBookStore::fileName()), hier = d.filePath(QStringLiteral("hierarchy.json"));
        {
            TaskBookStore st(book);
            st.setSaveDelayMs(0);
            st.load();
            assignOne(st);
        }
        QByteArray data = hierarchyFile.toUtf8();
        if (hierarchyFile == QLatin1String("ohne P1") || hierarchyFile == QLatin1String("neuer")) {
            Hierarchy h = fixture();
            h.removeProject("P1");
            data = h.toJson();
            if (hierarchyFile == QLatin1String("neuer")) data.replace("\"version\":2", "\"version\":99");
        }
        if (!data.isEmpty()) {
            QFile f(hier);
            QVERIFY(f.open(QIODevice::WriteOnly) && f.write(data) == data.size());
        }
        HierarchyStore hs(hier, {});
        hs.setSaveDelayMs(0);
        hs.load();
        TaskBookStore st(book);
        st.setSaveDelayMs(0);
        st.load();
        QList<taskbook::Notice> told;
        connect(&st, &TaskBookStore::noticesRaised, this, [&told](const QList<taskbook::Notice> &n) { told += n; });
        QCOMPARE(st.book().openCount(), 1);
        st.followHierarchy(&hs);
        QCOMPARE(st.book().openCount(), withdrawn ? 0 : 1);
        QCOMPARE(st.tasksWithoutProject().size(), withdrawn ? 0 : 1);
        if (withdrawn) {
            QStringList who;
            for (const taskbook::Notice &n : std::as_const(told)) {
                who << n.toUid;
                QVERIFY(n.final && !n.text.contains(QStringLiteral("A-1")));   // niemand sieht ihn mehr
            }
            who.sort();
            QCOMPARE(who, (QStringList{"c1", "w1"}));   // Empfänger und Auftraggeber
            TaskBookStore again(book);
            again.load();
            QCOMPARE(again.book().openCount(), 0);
        } else {
            // Der Mensch kann ihn zurückziehen.
            QVERIFY(st.apply(hs.hierarchy(), Caller::human(), st.tasksWithoutProject().first(), taskbook::Op::Withdraw, {}).ok);
            QVERIFY(st.tasksWithoutProject().isEmpty());
        }
    }

    /// L1: Verschwindet das Projekt, während das Buch nichts annimmt, holt das nächste Speichern es
    /// nach, auch wenn noch nie beurteilt wurde, und die Beteiligten erfahren, worum es ging.
    void projectVanishesWhileTheBookIsBlocked_data()
    {
        QTest::addColumn<bool>("judgedBefore");
        QTest::newRow("schon beurteilt") << true;
        QTest::newRow("noch nie beurteilt") << false;
    }
    void projectVanishesWhileTheBookIsBlocked()
    {
        QFETCH(bool, judgedBefore);
        QTemporaryDir d;
        {
            HierarchyStore first(d.filePath(QStringLiteral("hierarchy.json")), {});
            first.setSaveDelayMs(0);
            first.load();
            first.replace(fixture());
        }
        HierarchyStore hs(d.filePath(QStringLiteral("hierarchy.json")), {});
        hs.setSaveDelayMs(0);
        hs.load();
        TaskBookStore st(d.filePath(TaskBookStore::fileName()));
        st.setSaveDelayMs(0);
        st.setRetryDelayMs(0);
        bool fail = false;
        st.setWriterForTest([&](const QString &, const QByteArray &, QString *) { return !fail; });
        st.load();
        if (judgedBefore) st.followHierarchy(&hs);
        fail = true;
        const taskbook::TaskRef ref = assignOne(st);
        QVERIFY(!st.acceptsChanges());
        if (!judgedBefore) st.followHierarchy(&hs);
        QVERIFY(hs.removeProject("P1"));
        QVERIFY(!taskbook::isClosed(st.book().find(ref)->state));
        QCOMPARE(st.tasksWithoutProject(), QList<taskbook::TaskRef>{ref});   // sichtbar, bis es gelingt
        QList<taskbook::Notice> told;
        connect(&st, &TaskBookStore::noticesRaised, this, [&told](const QList<taskbook::Notice> &n) { told += n; });
        fail = false;
        QVERIFY(st.saveNow());
        QCOMPARE(st.book().find(ref)->state, taskbook::State::Withdrawn);
        QVERIFY(st.tasksWithoutProject().isEmpty());
        QVERIFY(!st.dirty());
        QStringList closed;
        for (const taskbook::Notice &n : std::as_const(told))
            if (n.kind == QLatin1String("closed")) closed << n.toUid;
        closed.sort();
        QCOMPARE(closed, (QStringList{"c1", "w1"}));
    }

    /// J2: Vorgemerkte Notizen und Verluste überstehen einen Neustart; ein Stand ohne sie bleibt
    /// lesbar; Fremdes und Unbekanntes darin fällt heraus, ohne das Buch zu verlieren. Endet QTmux
    /// zwischen Schreiben und Zustellen, steht die Notiz schon als vorgemerkt in der Datei.
    void deliveryStateSurvivesARestart()
    {
        QTemporaryDir d;
        const QString path = d.filePath(TaskBookStore::fileName());
        TaskBookStore st(path);
        st.setSaveDelayMs(0);
        st.load();
        QByteArray atWrite;   // was beim Benachrichtigen schon in der Datei steht
        connect(&st, &TaskBookStore::noticesRaised, this, [&] {
            QFile f(path);
            QVERIFY(f.open(QIODevice::ReadOnly));
            atWrite = f.readAll();
        });
        const taskbook::TaskRef ref = assignOne(st);
        QVERIFY(QJsonDocument::fromJson(atWrite).object().value("delivery").toObject().value("pending").toArray().size() == 1);
        const auto onDisk = [&] {
            QFile f(path);
            return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
        };
        QVERIFY(!onDisk().contains("delivery"));   // zugestellt: steht nicht mehr da
        const taskbook::Notice n{QStringLiteral("w1"), QStringLiteral("closed"), QStringLiteral("A-1 „Ä“: zurückgezogen."), ref, true};
        st.delivery().pending[QStringLiteral("w1")] << n;
        st.delivery().lost[Delivery::taskKey(ref)][QStringLiteral("c1")] = 3;
        st.deliveryChanged();
        {
            TaskBookStore again(path);
            again.load();
            QCOMPARE(again.loadState(), TaskBookStore::LoadState::Loaded);
            QCOMPARE(again.book().tasks().size(), 1);
            QCOMPARE(again.delivery(), st.delivery());
        }
        const auto write = [&](const QJsonObject &delivery) {
            QJsonObject o = onDisk();
            o.insert("delivery", delivery);
            QFile f(path);
            return f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(o).toJson()) > 0;
        };
        QJsonObject part = onDisk().value("delivery").toObject();
        QJsonObject bad = part.value("pending").toArray().first().toObject();
        bad.insert("text", QStringLiteral("zwei\nZeilen"));
        QJsonArray list = part.value("pending").toArray();
        list.append(bad);
        list.append(7);
        part.insert("pending", list);
        QVERIFY(write(part));
        TaskBookStore cleaned(path);
        cleaned.load();
        QCOMPARE(cleaned.delivery(), st.delivery());
        part.insert("version", 99);
        QVERIFY(write(part));
        TaskBookStore later(path);
        later.load();
        QCOMPARE(later.book().tasks().size(), 1);
        QCOMPARE(later.delivery(), Delivery{});
    }

    /// M4: Ein beschädigter oder übergroßer Teil der Zustellung kostet nicht das Buch. Der Mensch
    /// erfährt es, und das Buch nimmt weiter Änderungen an.
    void damagedDeliveryCostsOnlyItself_data()
    {
        QTest::addColumn<QByteArray>("part");
        QTest::newRow("abgeschnitten") << QByteArray("{\"version\":1,\"pending\":[{\"to\":\"w");
        QTest::newRow("kein JSON") << QByteArray("{\"version\":1,,}}");
        QTest::newRow("kein Objekt") << QByteArray("7}");
        QTest::newRow("andere Fassung") << QByteArray("{\"version\":99}}");
        QTest::newRow("zu groß") << QByteArray("{\"version\":1,\"pending\":[\"") + QByteArray(Delivery::kMaxBytes * 2, 'x') + "\"]}}";
    }
    void damagedDeliveryCostsOnlyItself()
    {
        QFETCH(QByteArray, part);
        QTemporaryDir d;
        const QString path = d.filePath(TaskBookStore::fileName());
        {
            TaskBookStore st(path);
            st.setSaveDelayMs(0);
            st.load();
            // Der Trenner im Titel eines Auftrags führt nicht in die Irre.
            QVERIFY(st.assign(fixture(), Caller::session("c1"), "w1", QStringLiteral(",\"delivery\":{"), {}).ok);
        }
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadWrite));
        QByteArray data = f.readAll();
        QVERIFY(data.endsWith('}') && !QJsonDocument::fromJson(data).object().contains("delivery"));
        data.chop(1);
        QVERIFY(f.resize(0) && f.seek(0) && f.write(data + ",\"delivery\":" + part) > 0);
        f.close();
        TaskBookStore st(path);
        st.setSaveDelayMs(0);
        st.load();
        QCOMPARE(st.loadState(), TaskBookStore::LoadState::Loaded);
        QCOMPARE(st.book().tasks().size(), 1);
        QCOMPARE(st.book().tasks().first().title, QStringLiteral(",\"delivery\":{"));
        QCOMPARE(st.delivery(), Delivery{});
        QVERIFY(!st.deliveryProblem().isEmpty() && st.acceptsChanges());
        st.dismissDeliveryProblem();   // abgehakt: kommt auch nach einem Neustart nicht wieder
        QVERIFY(st.deliveryProblem().isEmpty());
        {
            TaskBookStore next(path);
            next.load();
            QVERIFY(next.deliveryProblem().isEmpty());
        }
        QVERIFY(st.assign(fixture(), Caller::session("c1"), "w1", "weiter", {}).ok);
        TaskBookStore again(path);
        again.load();
        QVERIFY(again.deliveryProblem().isEmpty());
        QCOMPARE(again.book().tasks().size(), 2);
    }

    /// J2: Der Teil der Zustellung bleibt begrenzt; was weicht, wird gezählt.
    void deliveryStateIsBounded()
    {
        QTemporaryDir d;
        const QString path = d.filePath(TaskBookStore::fileName());
        TaskBookStore st(path);
        st.setSaveDelayMs(0);
        st.load();
        const taskbook::TaskRef ref = assignOne(st);
        for (int i = 0; i < 200; ++i)
            for (int k = 0; k < 40; ++k)
                st.delivery().pending[QStringLiteral("u%1").arg(i)]
                    << taskbook::Notice{QStringLiteral("u%1").arg(i), "x", QString(200, QLatin1Char('a')), ref};
        st.deliveryChanged();
        QVERIFY(QFileInfo(path).size() <= st.book().bytes() + Delivery::kMaxBytes + 64);
        TaskBookStore again(path);
        again.load();
        int kept = 0, lost = 0;
        for (const auto &q : again.delivery().pending) kept += int(q.size());
        for (const int n : again.delivery().lost.value(Delivery::taskKey(ref))) lost += n;
        QVERIFY(kept > 1000);
        QCOMPARE(kept + lost, 200 * 40);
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
        // J2: Der zweite Lauf schreibt, dass die Notizen hinaus sind (geschrieben waren sie vorgemerkt).
        QTRY_COMPARE(writes, 2);
        QTest::qWait(250);                          // und kein dritter
        QCOMPARE(writes, 2);
        QVERIFY(!st.dirty());
        QVERIFY(st.saveNow());   // nichts zu tun
        QCOMPARE(writes, 2);
    }

    void statusHasFixedKeys()
    {
        QTemporaryDir d;
        TaskBookStore st(d.filePath(TaskBookStore::fileName()));
        st.setSaveDelayMs(0);
        st.load();
        assignOne(st);
        const QJsonObject s = st.status();
        for (const char *k : {"state", "message", "path", "writable", "acceptsChanges", "problem",
                              "lastWriteError", "dirty", "open", "total"})
            QVERIFY2(s.contains(QLatin1String(k)), k);
        QCOMPARE(s.value("state").toString(), QStringLiteral("missing"));
        QCOMPARE(s.value("open").toInt(), 1);
        QCOMPARE(s.value("total").toInt(), 1);
    }
};

QTEST_GUILESS_MAIN(TestTaskBookStore)
#include "tst_taskbookstore.moc"
