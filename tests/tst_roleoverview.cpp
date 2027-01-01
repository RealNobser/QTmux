#include <QtTest>
#include "VtScreen.h"
#include "TestSpeaks.h"
#include <QSettings>
#include <QTemporaryDir>

#include "HierarchyStore.h"
#include "ITerminalBackend.h"
#include "MembershipInfo.h"
#include "RoleAccess.h"
#include "RoleOverview.h"
#include "Session.h"
#include "SessionModel.h"
#include "TaskBookStore.h"
#include "Window.h"
#include "WindowModel.h"

/// Viewmodel der Übersicht (QTMUX-168, Stufe 3, Teil 2): echtes SessionModel, echte Ablage im
/// Temp-Ordner, keine Oberfläche. Geprüft wird je Regel an einer Tabelle: was gelesen wird, was
/// die Vorab-Auskunft sagt, dass ein Handgriff mit neuem Befund nichts ändert und seinen Grund
/// nennt, und dass ein erlaubter Handgriff in der Ablage und in `whoami` ankommt.

namespace qtmux {

using hierarchy::Family;
using hierarchy::Membership;
using hierarchy::NodeKind;
using hierarchy::Project;
using hierarchy::Role;

namespace {

class NullBackend final : public ITerminalBackend {
public:
    using ITerminalBackend::setState;   // Zustand von außen setzen
    bool start(int, int) override { setState(BackendState::Running); return true; }
    void write(const QByteArray &) override {}
    void resize(int, int) override {}
    void terminate() override { setState(BackendState::Closed); }
    qint64 processId() const override { return -1; }
};

QString uid(int n) { return QStringLiteral("a0000000-0000-4000-8000-%1").arg(n, 12, 10, QLatin1Char('0')); }

}  // namespace

class TestRoleOverview : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;

    /// Aufbau: Familie „Fam“ mit Projekten „alpha“ (Höchstzahl 3, Prüfprofil „sicherheit“) und
    /// „beta“; Projekt „solo“ ohne Familie. Sitzungen 1–6 laufen, 7 gehört zu alpha und läuft
    /// nicht. Besetzung: 1 Meta an Fam, 2 Coordinator alpha, 3 Worker alpha, 7 Tester alpha,
    /// 4 Coordinator beta; 5 und 6 ohne Zugehörigkeit.
    struct Rig {
        QTemporaryDir dir;
        SessionModel sessions;
        HierarchyStore store;
        RoleOverview view;
        QHash<QString, int> ids;   // Kennung → laufende Nummer
        QHash<QString, NullBackend *> backends;   // Kennung → Backend (Zustand von außen setzen)

        Rig() : store(dir.filePath(QStringLiteral("h.json")), dir.filePath(QStringLiteral("a.jsonl")))
        {
            store.setSaveDelayMs(0);
            store.load();
            view.setStoreForTest(&store);
            for (int n = 1; n <= 6; ++n) addRunning(uid(n));
            view.setSessions(&sessions);
            QVERIFY(store.upsertFamily(Family{QStringLiteral("fam"), QStringLiteral("Fam")}));
            Project a;
            a.id = QStringLiteral("alpha");
            a.name = QStringLiteral("Alpha");
            a.shortName = QStringLiteral("AL");
            a.familyId = QStringLiteral("fam");
            a.maxSessions = 3;
            a.reviewProfiles = {QStringLiteral("sicherheit")};
            QVERIFY(store.upsertProject(a));
            Project b;
            b.id = QStringLiteral("beta");
            b.name = QStringLiteral("Beta");
            b.familyId = QStringLiteral("fam");
            QVERIFY(store.upsertProject(b));
            Project s;
            s.id = QStringLiteral("solo");
            s.name = QStringLiteral("Solo");
            QVERIFY(store.upsertProject(s));
            set(1, NodeKind::Family, "fam", Role::MetaCoordinator);
            set(2, NodeKind::Project, "alpha", Role::Coordinator);
            set(3, NodeKind::Project, "alpha", Role::Worker);
            set(7, NodeKind::Project, "alpha", Role::Tester);
            set(4, NodeKind::Project, "beta", Role::Coordinator);
        }
        void addRunning(const QString &u)
        {
            sessions.setNextSessionUid(u);
            const int row = sessions.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
            auto *s = static_cast<Session *>(sessions.sessionAt(row));
            auto *b = new NullBackend;
            s->attachBackend(b, Session::Type::Shell, 80, 24);
            s->start(80, 24);
            ids.insert(u, s->id());
            backends.insert(u, b);
        }
        void set(int n, NodeKind k, const char *id, Role r, const QString &profile = {})
        {
            QString why;
            QVERIFY2(store.setMembership(Membership{uid(n), {k, QString::fromLatin1(id)}, r, profile}, &why),
                     qPrintable(why));
        }
        QVariantMap option(int n, const QString &kind, const QString &id, const QString &role)
        {
            for (const QVariant &v : view.roleOptions(uid(n), kind, id))
                if (v.toMap().value("role").toString() == role) return v.toMap();
            return {};
        }
        QString nr(int n) const { return QStringLiteral("#%1").arg(ids.value(uid(n))); }
        QByteArray snapshot() const { return store.hierarchy().toJson(); }
    };

    static QVariantMap projectNamed(const QVariantMap &st, const QString &id)
    {
        for (const QVariant &f : st.value("families").toList())
            for (const QVariant &p : f.toMap().value("projects").toList())
                if (p.toMap().value("id") == id) return p.toMap();
        for (const QVariant &p : st.value("projects").toList())
            if (p.toMap().value("id") == id) return p.toMap();
        return {};
    }
    static QStringList uids(const QVariantList &l)
    {
        QStringList out;
        for (const QVariant &v : l) out << v.toMap().value("uid").toString();
        return out;
    }

private slots:
    void initTestCase()
    {
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
        QCoreApplication::setOrganizationName(QStringLiteral("qtmux-test"));
        QCoreApplication::setApplicationName(QStringLiteral("roleoverview"));
    }
    void init() { QSettings().clear(); }

    // --- Lesen ------------------------------------------------------------------------

    void structureGroupsByNode()
    {
        Rig rig;
        const QVariantMap st = rig.view.structure();
        const QVariantList fams = st.value("families").toList();
        QCOMPARE(fams.size(), 1);
        const QVariantMap fam = fams.first().toMap();
        QCOMPARE(fam.value("name").toString(), QStringLiteral("Fam"));
        QCOMPARE(uids(fam.value("sessions").toList()), QStringList{uid(1)});
        QCOMPARE(fam.value("projectCount").toInt(), 2);
        QCOMPARE(fam.value("sessionCount").toInt(), 5);   // 1 an der Familie, 3 alpha, 1 beta

        // Projekte ohne Familie stehen eigenständig.
        QCOMPARE(st.value("projects").toList().size(), 1);
        QCOMPARE(st.value("projects").toList().first().toMap().value("id").toString(), QStringLiteral("solo"));

        const QVariantMap a = projectNamed(st, "alpha");
        QCOMPARE(a.value("shortName").toString(), QStringLiteral("AL"));
        QCOMPARE(a.value("familyName").toString(), QStringLiteral("Fam"));
        QCOMPARE(a.value("sessionCount").toInt(), 3);
        QCOMPARE(a.value("maxSessions").toInt(), 3);
        QCOMPARE(uids(a.value("coordinators").toList()), QStringList{uid(2)});
        QCOMPARE(uids(a.value("doers").toList()), QStringList{uid(3)});
        QCOMPARE(uids(a.value("checkers").toList()), QStringList{uid(7)});
        const QVariantMap counts = a.value("roleCounts").toMap();
        QCOMPARE(counts.value("coordinator").toInt(), 1);
        QCOMPARE(counts.value("worker").toInt(), 1);
        QCOMPARE(counts.value("tester").toInt(), 1);
        QVERIFY(a.value("findings").toList().isEmpty());

        // Sitzungen ohne Zugehörigkeit: nur laufende, nach Nummer.
        QCOMPARE(uids(st.value("unassigned").toList()), (QStringList{uid(5), uid(6)}));
    }

    void sessionEntries_data()
    {
        QTest::addColumn<int>("n");
        QTest::addColumn<bool>("running");
        QTest::addColumn<QString>("role");
        QTest::addColumn<QString>("nodeKind");
        QTest::addColumn<QString>("nodeId");
        QTest::newRow("meta an der Familie") << 1 << true << "meta-coordinator" << "family" << "fam";
        QTest::newRow("worker") << 3 << true << "worker" << "project" << "alpha";
        QTest::newRow("läuft nicht") << 7 << false << "tester" << "project" << "alpha";
        QTest::newRow("ohne Zugehörigkeit") << 5 << true << "none" << "none" << "";
    }
    void sessionEntries()
    {
        QFETCH(int, n);
        QFETCH(bool, running);
        QFETCH(QString, role);
        QFETCH(QString, nodeKind);
        QFETCH(QString, nodeId);
        Rig rig;
        const QVariantMap s = rig.view.session(uid(n));
        QCOMPARE(s.value("running").toBool(), running);
        QCOMPARE(s.value("role").toString(), role);
        QCOMPARE(s.value("nodeKind").toString(), nodeKind);
        QCOMPARE(s.value("nodeId").toString(), nodeId);
        QCOMPARE(s.value("id").toInt(), running ? rig.ids.value(uid(n)) : -1);
        QVERIFY(!s.value("briefState").toString().isEmpty());
        if (running) QCOMPARE(rig.view.uidForId(rig.ids.value(uid(n))), uid(n));
    }

    void findingsAppearAtTheProject()
    {
        Rig rig;
        // Bestand mit Befund an der Ablage vorbei (wie ein älterer Stand): zwei Coordinators.
        rig.set(5, NodeKind::Project, "beta", Role::Coordinator);
        const QVariantList f = projectNamed(rig.view.structure(), "beta").value("findings").toList();
        QCOMPARE(f.size(), 1);
        QCOMPARE(f.first().toMap().value("kind").toInt(), int(hierarchy::Finding::Kind::SeveralCoordinators));
        QVERIFY(f.first().toMap().value("text").toString().contains(rig.nr(5)));
    }

    // Nachbesserung P10: Befunde am Familienknoten stehen an der Familie, nicht verloren.
    void findingsAppearAtTheFamily()
    {
        Rig rig;
        rig.set(5, NodeKind::Family, "fam", Role::MetaCoordinator);   // zweiter Meta-Coordinator
        QVariantMap fam;
        for (const QVariant &v : rig.view.structure().value("families").toList())
            if (v.toMap().value("id").toString() == QLatin1String("fam")) fam = v.toMap();
        const QVariantList f = fam.value("findings").toList();
        QCOMPARE(f.size(), 1);
        QCOMPARE(f.first().toMap().value("kind").toInt(), int(hierarchy::Finding::Kind::SeveralMetaCoordinators));
        QVERIFY(f.first().toMap().value("text").toString().contains(rig.nr(5)));
        QVERIFY(f.first().toMap().value("text").toString().contains(rig.nr(1)));
    }

    // Nachbesserung P6: Eine Neuberechnung wegen Titel oder Lauf-Zustand greift nicht auf die
    // Platte zu; erst eine Änderung am Aufbau löst die Verzeichnisse neu auf.
    void structureDoesNotTouchTheDiskAgain()
    {
        Rig rig;
        Project d;
        d.id = QStringLiteral("dirs");
        d.name = QStringLiteral("Dirs");
        d.dirs = {{rig.dir.path(), hierarchy::DirKind::GitRoot}};
        QVERIFY(rig.store.upsertProject(d));
        rig.view.structure();
        const int first = rig.view.diskLookups();
        QVERIFY2(first >= 1, "Positivkontrolle: das Verzeichnis wurde einmal aufgelöst");
        for (int i = 0; i < 5; ++i) {
            qobject_cast<Session *>(rig.sessions.sessionAt(0))->setTitle(QStringLiteral("T%1").arg(i));
            rig.view.structure();
        }
        QCOMPARE(rig.view.diskLookups(), first);
        QVERIFY(rig.view.assign(uid(5), "project", "solo", "worker").isEmpty());
        rig.view.structure();
        QVERIFY(rig.view.diskLookups() > first);
    }

    // Nachbesserung P6, P11: Gezählt wird, was die Übersicht zeigt, gebündelt; Fremdes zählt
    // nicht, und bei `active == false` zählt nichts.
    // Zweite Nachbesserung, R6: Übersicht und Seitenleiste/Flyout sagen über dieselbe Sitzung
    // dasselbe, für jede Rolle, am Projekt, an der Familie, ohne Rolle und an einem Knoten, den
    // es nicht mehr gibt.
    void overviewAndSidebarReadTheSame()
    {
        Rig rig;
        rig.set(5, NodeKind::Project, "solo", Role::Reviewer);
        rig.set(6, NodeKind::Project, "solo", Role::None);
        const auto &h = rig.store.hierarchy();
        int compared = 0;
        auto same = [&](const QVariantMap &s, const QVariantMap &node, bool family) {
            const QVariantMap e = membershipinfo::entry(h, s.value("uid").toString());
            QVERIFY(!e.isEmpty());
            for (const char *k : {"role", "nodeKind", "nodeId"})
                QCOMPARE(s.value(QLatin1String(k)), e.value(QLatin1String(k)));
            if (e.value("role").toString() != QLatin1String("none")) QCOMPARE(s.value("roleName"), e.value("roleName"));
            QCOMPARE(node.value("name"), e.value(family ? "familyName" : "projectName"));
            if (!family) QCOMPARE(node.value("familyName").toString(), e.value("familyName").toString());
            ++compared;
        };
        const QVariantMap st = rig.view.structure();
        QVariantList projects = st.value("projects").toList();
        for (const QVariant &f : st.value("families").toList()) {
            for (const QVariant &s : f.toMap().value("sessions").toList()) same(s.toMap(), f.toMap(), true);
            projects += f.toMap().value("projects").toList();
        }
        for (const QVariant &p : projects)
            for (const char *group : {"coordinators", "doers", "checkers", "others"})
                for (const QVariant &s : p.toMap().value(QLatin1String(group)).toList()) same(s.toMap(), p.toMap(), false);
        QCOMPARE(compared, 7);
        QCOMPARE(rig.view.session(uid(6)).value("roleName").toString(), QStringLiteral("ohne Rolle"));
    }

    // R7: Was kostet ein Öffnen der Übersicht und eine Änderung bei 60 Sitzungen und zehn
    // Projekten (je zwei Verzeichnisse, die es gibt)? Die Zeiten stehen im Log; hart geprüft wird
    // nur die Zahl der Plattenzugriffe, denn Zeiten schwanken mit dem Rechner.
    void costOfOpeningAndChanging()
    {
        QTemporaryDir disk;
        Rig rig;
        for (int n = 8; n <= 61; ++n) rig.addRunning(uid(n));
        for (int p = 0; p < 7; ++p) {
            Project x;
            x.id = QStringLiteral("p%1").arg(p);
            x.name = x.id;
            if (p % 2) x.familyId = QStringLiteral("fam");
            QVERIFY(rig.store.upsertProject(x));
        }
        QStringList ids;
        for (const Project &p : rig.store.hierarchy().projects()) ids << p.id;
        QCOMPARE(ids.size(), 10);
        for (const QString &id : ids) {
            Project x = *rig.store.hierarchy().project(id);
            for (int d = 0; d < 2; ++d) {
                const QString path = disk.filePath(QStringLiteral("%1/%2/quellen").arg(id).arg(d));
                QVERIFY(QDir().mkpath(path));
                x.dirs << hierarchy::ProjectDir{path, d ? hierarchy::DirKind::Worktree : hierarchy::DirKind::GitRoot};
            }
            x.maxSessions = 0;
            QVERIFY(rig.store.upsertProject(x));
        }
        for (int n = 8; n <= 57; ++n)
            rig.set(n, NodeKind::Project, qPrintable(ids.at(n % 10)), n % 3 ? Role::Worker : Role::Tester);
        QCOMPARE(rig.sessions.rowCount(), 60);
        auto timed = [&](const char *what, int lookups) {
            const int before = rig.view.diskLookups();
            QElapsedTimer t;
            t.start();
            const QVariantMap st = rig.view.structure();
            const double ms = double(t.nsecsElapsed()) / 1e6;
            QVERIFY(!st.isEmpty());
            qInfo("%s: %.2f ms, %d Verzeichnisse aufgelöst", what, ms, rig.view.diskLookups() - before);
            QCOMPARE(rig.view.diskLookups() - before, lookups);
        };
        timed("Öffnen (erstes Mal)", 20);
        timed("Öffnen (wieder)", 0);
        rig.set(57, NodeKind::Project, "p0", Role::Worker);
        timed("nach einer Änderung der Zugehörigkeit", 20);
        static_cast<Session *>(rig.sessions.sessionAt(3))->setTitle(QStringLiteral("neuer Titel"));
        timed("nach einem neuen Titel", 0);
        QElapsedTimer t;
        t.start();
        rig.view.roleOptions(uid(9), "project", "p1");
        rig.view.capabilities(uid(9), "project", "p1", "worker");
        qInfo("Dialog, je Wahl: %.2f ms", double(t.nsecsElapsed()) / 1e6);
    }

    void revisionFollowsChanges()
    {
        Rig rig;
        QTest::qWait(1);   // Bündel aus dem Aufbau abwarten
        QSignalSpy spy(&rig.view, &RoleOverview::changed);
        const int before = rig.view.revision();
        QVERIFY(rig.view.assign(uid(5), "project", "solo", "worker").isEmpty());
        QTRY_COMPARE(rig.view.revision(), before + 1);
        rig.addRunning(uid(8));
        QTRY_COMPARE(rig.view.revision(), before + 2);
        auto *s3 = qobject_cast<Session *>(rig.sessions.sessionAt(2));
        QVERIFY(s3);
        s3->setTitle(QStringLiteral("neuer Titel"));
        QTRY_COMPARE(rig.view.revision(), before + 3);
        QCOMPARE(spy.count(), 3);
    }
    /// Der Name kommt vom Fenster: Umbenannt, zählt die Übersicht neu, und nur dann. Ein neuer Titel zieht
    /// auch die übrigen Sitzungen desselben Fensters nach.
    void revisionFollowsWindowNames()
    {
        Rig rig;
        QString window = QStringLiteral("Build");
        auto *s1 = qobject_cast<Session *>(rig.sessions.sessionAt(0)), *s2 = qobject_cast<Session *>(rig.sessions.sessionAt(1));
        s1->setWindowId(7);
        s2->setWindowId(7);
        rig.sessions.setNameRule([&](const Session *s) { return s->windowId() == 7 ? window + s1->title() : s->title(); });
        QTest::qWait(1);
        int before = rig.view.revision();
        emit rig.sessions.displayNamesChanged();
        QTest::qWait(10);
        QCOMPARE(rig.view.revision(), before);
        window = QStringLiteral("Leitung");
        emit rig.sessions.displayNamesChanged();
        QTRY_COMPARE(rig.view.revision(), before + 1);
        QVERIFY(rig.view.session(uid(2)).value("title").toString().startsWith(window));
        s1->setTitle(QStringLiteral("anderer Titel"));
        QTRY_COMPARE(rig.view.revision(), before + 2);
        // Ist der Name von s2 mitgemerkt, gibt es danach nichts mehr zu zählen.
        emit rig.sessions.displayNamesChanged();
        QTest::qWait(10);
        QCOMPARE(rig.view.revision(), before + 2);
    }

    void revisionIgnoresWhatTheOverviewDoesNotShow()
    {
        Rig rig;
        QTest::qWait(1);
        const int before = rig.view.revision();
        auto *s3 = qobject_cast<Session *>(rig.sessions.sessionAt(2));
        QVERIFY(s3);
        // Zustand und gleicher Titel: SessionModel meldet dataChanged samt TitleRole.
        QSignalSpy data(&rig.sessions, &QAbstractItemModel::dataChanged);
        for (int i = 0; i < 20; ++i)
            rig.backends.value(uid(3))->setState(i % 2 ? BackendState::Running : BackendState::WaitingInput);
        s3->setTitle(s3->title());
        QVERIFY(data.count() >= 20);   // die Ursache war da …
        QTest::qWait(20);
        QCOMPARE(rig.view.revision(), before);   // … gezählt wurde nichts
    }
    void revisionBundlesAndPausesWhileInactive()
    {
        Rig rig;
        QTest::qWait(1);
        const int before = rig.view.revision();
        // Zehn Änderungen in einem Lauf: ein Schritt.
        for (int i = 0; i < 10; ++i)
            qobject_cast<Session *>(rig.sessions.sessionAt(i % 6))->setTitle(QStringLiteral("T%1").arg(i));
        QTest::qWait(20);
        QCOMPARE(rig.view.revision(), before + 1);
        // Geschlossen: nichts, auch nicht bei echten Änderungen; beim Einschalten ein Schritt.
        rig.view.setActive(false);
        QVERIFY(rig.view.assign(uid(5), "project", "solo", "worker").isEmpty());
        rig.addRunning(uid(9));
        qobject_cast<Session *>(rig.sessions.sessionAt(0))->setTitle(QStringLiteral("anders"));
        QTest::qWait(20);
        QCOMPARE(rig.view.revision(), before + 1);
        rig.view.setActive(true);
        QCOMPARE(rig.view.revision(), before + 2);   // sofort, nicht erst im nächsten Lauf
        QTest::qWait(20);
        QCOMPARE(rig.view.revision(), before + 2);
    }

    // --- Vorab-Auskunft ---------------------------------------------------------------

    void roleOptions_data()
    {
        QTest::addColumn<int>("n");
        QTest::addColumn<QString>("kind");
        QTest::addColumn<QString>("id");
        QTest::addColumn<QString>("role");
        QTest::addColumn<bool>("allowed");
        QTest::addColumn<QString>("reasonPart");   // %N = Nummer der Sitzung N

        // Meta-Coordinator: nur an einer Familie, je Familie einer.
        QTest::newRow("meta am Projekt") << 5 << "project" << "solo" << "meta-coordinator" << false << "nur an einer Familie";
        QTest::newRow("meta an besetzter Familie") << 5 << "family" << "fam" << "meta-coordinator" << false << "Familie hat schon einen (%1)";
        QTest::newRow("meta selbst bleibt") << 1 << "family" << "fam" << "meta-coordinator" << true << "";
        // Coordinator: nur am Projekt, je Projekt einer.
        QTest::newRow("coord an Familie") << 5 << "family" << "fam" << "coordinator" << false << "nur an einem Projekt";
        QTest::newRow("coord besetzt") << 5 << "project" << "beta" << "coordinator" << false << "Projekt hat schon einen (%4)";
        QTest::newRow("coord frei") << 5 << "project" << "solo" << "coordinator" << true << "";
        QTest::newRow("coord selbst bleibt") << 2 << "project" << "alpha" << "coordinator" << true << "";
        // Höchstzahl: alpha ist mit 3 voll; wer schon drin ist, darf die Rolle wechseln.
        QTest::newRow("voll, neu") << 5 << "project" << "alpha" << "worker" << false << "Höchstzahl erreicht (3)";
        QTest::newRow("voll, Rollenwechsel") << 3 << "project" << "alpha" << "reviewer" << true << "";
        // Reviewer und Tester an einer Familie (gemeinsam für ihre Projekte).
        QTest::newRow("reviewer an Familie") << 5 << "family" << "fam" << "reviewer" << true << "";
        QTest::newRow("tester an Familie") << 5 << "family" << "fam" << "tester" << true << "";
        QTest::newRow("worker an Familie") << 5 << "family" << "fam" << "worker" << false << "nur an einem Projekt";
        // Ohne Rolle geht immer; ohne Knoten geht nur „ohne Rolle“.
        QTest::newRow("ohne Rolle") << 5 << "project" << "beta" << "none" << true << "";
        QTest::newRow("kein Knoten, Rolle") << 5 << "none" << "" << "worker" << false << "nur mit Projekt oder Familie";
        QTest::newRow("kein Knoten, ohne Rolle") << 3 << "none" << "" << "none" << true << "";
        QTest::newRow("Knoten fehlt") << 5 << "project" << "gibtsnicht" << "worker" << false << "gibt es nicht";
    }
    void roleOptions()
    {
        QFETCH(int, n);
        QFETCH(QString, kind);
        QFETCH(QString, id);
        QFETCH(QString, role);
        QFETCH(bool, allowed);
        QFETCH(QString, reasonPart);
        Rig rig;
        const QVariantMap o = rig.option(n, kind, id, role);
        QVERIFY2(!o.isEmpty(), "Rolle fehlt in der Auswahl");
        QCOMPARE(o.value("allowed").toBool(), allowed);
        const QString reason = o.value("reason").toString();
        if (allowed) {
            QVERIFY2(reason.isEmpty(), qPrintable(reason));
        } else {
            QString part = reasonPart;
            for (int k = 1; k <= 7; ++k) part.replace(QStringLiteral("%%1").arg(k), rig.nr(k));
            QVERIFY2(reason.contains(part), qPrintable(reason + QStringLiteral(" ≠ ") + part));
        }
    }

    void roleOptionsOrderAndNames()
    {
        Rig rig;
        QStringList keys;
        for (const QVariant &v : rig.view.roleOptions(uid(5), "project", "solo"))
            keys << v.toMap().value("role").toString();
        QCOMPARE(keys, (QStringList{"meta-coordinator", "coordinator", "worker", "reviewer", "tester", "none"}));
    }

    void existingFindingDoesNotBlockItsRepair()
    {
        Rig rig;
        rig.set(5, NodeKind::Project, "beta", Role::Coordinator);   // zwei Coordinators in beta
        // Behebung: einer wird Worker. Das darf nicht am vorhandenen Befund scheitern.
        QVERIFY(rig.option(5, "project", "beta", "worker").value("allowed").toBool());
        QCOMPARE(rig.view.assign(uid(5), "project", "beta", "worker"), QString());
        QCOMPARE(rig.store.hierarchy().membershipOf(uid(5))->role, Role::Worker);
        // Verschlimmerung (ein dritter) bleibt gesperrt.
        rig.set(5, NodeKind::Project, "beta", Role::Coordinator);
        QVERIFY(!rig.option(6, "project", "beta", "coordinator").value("allowed").toBool());
    }

    void existingFindingBlocksNothingElse()
    {
        Rig rig;
        rig.set(5, NodeKind::Project, "beta", Role::Coordinator);   // Befund in beta
        // Ein Handgriff anderswo ist davon unberührt.
        QVERIFY(rig.option(6, "project", "solo", "worker").value("allowed").toBool());
        QCOMPARE(rig.view.assign(uid(6), "project", "solo", "worker"), QString());
        // Eine Teil-Behebung (drei Coordinators, einer geht) bleibt möglich, obwohl der Befund
        // danach mit zwei Sitzungen weiter besteht.
        rig.set(6, NodeKind::Project, "beta", Role::Coordinator);
        QCOMPARE(rig.view.assign(uid(6), "project", "beta", "worker"), QString());
        QCOMPARE(rig.store.hierarchy().membershipOf(uid(6))->role, Role::Worker);
    }

    void dropCheck_data()
    {
        QTest::addColumn<int>("n");
        QTest::addColumn<QString>("kind");
        QTest::addColumn<QString>("id");
        QTest::addColumn<QString>("role");
        QTest::addColumn<bool>("allowed");
        QTest::addColumn<QString>("textPart");
        QTest::addColumn<bool>("chooseRole");
        QTest::newRow("Chip auf Projekt") << 5 << "project" << "solo" << "" << true << "Loslassen: in „Solo“ aufnehmen, Rolle wählen …" << false;
        QTest::newRow("Zeichen auf Sitzung") << 3 << "" << "" << "reviewer" << true << "Loslassen: Rolle Reviewer wählen …" << false;
        QTest::newRow("Coord auf besetztes Projekt") << 5 << "project" << "beta" << "coordinator" << false << "Nicht möglich: „Beta“ hat schon einen Coordinator" << false;
        QTest::newRow("Meta auf Projekt") << 5 << "project" << "solo" << "meta-coordinator" << false << "Nicht möglich: Ein Meta-Coordinator gehört an eine Familie." << false;
        // Nachbesserung P10: Eine Sitzung, deren Rolle am Ziel nicht geht, sperrt das Ziel nicht;
        // das Ablegen öffnet den Dialog ohne Rolle (`chooseRole`). Vorher: gesperrt mit Grund.
        QTest::newRow("Coordinator-Chip auf Familie") << 2 << "family" << "fam" << "" << true << "Loslassen: in „Fam“ aufnehmen, andere Rolle wählen …" << true;
        QTest::newRow("Coordinator-Chip auf besetztes Projekt") << 2 << "project" << "beta" << "" << true << "Loslassen: in „Beta“ aufnehmen, andere Rolle wählen …" << true;
        QTest::newRow("Rolle ohne Projekt") << 5 << "" << "" << "worker" << false << "Nicht möglich: Die Sitzung gehört zu keinem Projekt." << false;
        QTest::newRow("volles Projekt") << 5 << "project" << "alpha" << "" << false << "mehr erlaubt das Projekt nicht" << false;
        QTest::newRow("aus dem Projekt") << 3 << "none" << "" << "" << true << "aus dem Projekt nehmen" << false;
    }
    void dropCheck()
    {
        QFETCH(int, n);
        QFETCH(QString, kind);
        QFETCH(QString, id);
        QFETCH(QString, role);
        QFETCH(bool, allowed);
        QFETCH(QString, textPart);
        QFETCH(bool, chooseRole);
        Rig rig;
        const QVariantMap d = rig.view.dropCheck(uid(n), kind, id, role);
        QCOMPARE(d.value("allowed").toBool(), allowed);
        QCOMPARE(d.value("chooseRole").toBool(), chooseRole);
        QVERIFY2(d.value("text").toString().contains(textPart), qPrintable(d.value("text").toString()));
    }

    void capabilitiesFollowTheRule_data()
    {
        QTest::addColumn<QString>("role");
        QTest::addColumn<QStringList>("present");
        QTest::addColumn<QStringList>("absent");
        QTest::newRow("worker") << "worker"
                                << QStringList{"Steuert: sich selbst", "Erschafft Sitzungen: nein", "Meldet an: "}
                                << QStringList{"Steuert: sich selbst, die Sitzungen"};
        QTest::newRow("coordinator") << "coordinator"
                                     << QStringList{"Erschafft Sitzungen: ja", "die Sitzungen des Projekts"}
                                     << QStringList{"Erschafft Sitzungen: nein"};
        QTest::newRow("reviewer") << "reviewer"
                                  << QStringList{"Sieht und liest: ", "Steuert: sich selbst"}
                                  << QStringList{"Erschafft Sitzungen: ja", "Steuert: sich selbst, die Sitzungen"};
        QTest::newRow("none") << "none" << QStringList{"Eine Sitzung wie bisher."} << QStringList{"Steuert"};
    }
    void capabilitiesFollowTheRule()
    {
        QFETCH(QString, role);
        QFETCH(QStringList, present);
        QFETCH(QStringList, absent);
        Rig rig;
        const QString text = rig.view.capabilities(uid(5), "project", "solo", role).join('\n');
        for (const QString &p : present) QVERIFY2(text.contains(p), qPrintable(p + QStringLiteral(" fehlt in:\n") + text));
        for (const QString &a : absent) QVERIFY2(!text.contains(a), qPrintable(a + QStringLiteral(" steht in:\n") + text));
        // Abgeleitet, nicht abgeschrieben: der Steuer-Umfang stimmt mit whoami derselben Probe.
        if (role == QLatin1String("worker")) {
            hierarchy::Hierarchy trial = rig.store.hierarchy();
            QVERIFY(trial.setMembership({uid(5), {NodeKind::Project, "solo"}, Role::Worker, {}}));
            const QJsonObject r = roleaccess::whoAmI(trial, roleaccess::Caller::session(uid(5)))
                                      .value("rights").toObject().value("send-input").toObject();
            QCOMPARE(r.value("self").toString(), QStringLiteral("yes"));
            QCOMPARE(r.value("node").toString(), QStringLiteral("no"));
        }
    }

    // An der Familie: Der Meta-Coordinator liest alles, steuert aber nur die Coordinators. Ein Prüfer
    // dort steuert niemanden. Beide Hälften stehen auch in der Regel selbst.
    void atAFamilyTheBoxNamesOnlyTheCoordinators()
    {
        Rig rig;
        const auto lineOf = [](const QStringList &all, const QString &start) {
            for (const QString &l : all) if (l.startsWith(start)) return l;
            return QString();
        };
        const QStringList meta = rig.view.capabilities(uid(1), "family", "fam", "meta-coordinator");
        QCOMPARE(lineOf(meta, "Sieht und liest: "),
                 QStringLiteral("Sieht und liest: sich selbst, die Sitzungen der Familie, die Sitzungen der Projekte darin"));
        QCOMPARE(lineOf(meta, "Steuert: "), QStringLiteral("Steuert: sich selbst, die Coordinators der Projekte darin"));
        const auto steers = [&](int n) {
            return roleaccess::decide(rig.store.hierarchy(), roleaccess::Caller::session(uid(1)),
                                      roleaccess::Action::SendInput, roleaccess::Target::session(uid(n))).allowed;
        };
        QVERIFY(steers(2) && steers(4) && !steers(3) && !steers(7));
        for (const char *role : {"reviewer", "tester"}) {
            const QStringList c = rig.view.capabilities(uid(5), "family", "fam", role);
            QCOMPARE(lineOf(c, "Steuert: "), QStringLiteral("Steuert: sich selbst"));
            QVERIFY2(lineOf(c, "Sieht und liest: ").contains("die Sitzungen der Projekte darin"), role);
        }
    }

    // Der Kasten nennt die Aufgabe und behauptet keine Sperre: QTmux hindert einen Prüfer nicht daran, in
    // seinem Terminal etwas zu ändern.
    void judgesAreToldTheirTaskNotALock()
    {
        Rig rig;
        for (const char *role : {"reviewer", "tester"}) {
            const QString all = rig.view.capabilities(uid(5), "project", "beta", role).join(u'\n');
            QVERIFY2(all.contains(QStringLiteral("Ändern ist Sache des Workers.")), qPrintable(all));
            QVERIFY2(!all.contains(QStringLiteral("ändert nichts")), qPrintable(all));
        }
    }

    void workerReportsToItsCoordinator()
    {
        Rig rig;
        const QStringList c = rig.view.capabilities(uid(5), "project", "beta", "worker");
        QVERIFY2(c.join('\n').contains(QStringLiteral("Meldet an: ") + rig.view.session(uid(4)).value("label").toString()),
                 qPrintable(c.join('\n')));
    }

    // Zum Vergleichen dieselben Sätze, die vorgesetzte Stelle aber mit ihrer Kennung: Ein neuer Titel ändert nur
    // den Text, eine andere Sitzung beides.
    void theStateNamesWhoIsAboveByItsKey()
    {
        Rig rig;
        const auto text = [&] { return rig.view.capabilities(uid(5), "project", "beta", "worker"); };
        const auto state = [&] { return rig.view.capabilityState(uid(5), "project", "beta", "worker"); };
        QCOMPARE(QString(text().join(u'\n')).replace(rig.view.session(uid(4)).value("label").toString(), uid(4)), state().join(u'\n'));
        const QStringList said = text(), was = state();
        rig.sessions.sessionById(rig.ids.value(uid(4)))->setTitle(QStringLiteral("Anderer Titel"));
        QVERIFY(text() != said);
        QCOMPARE(state(), was);
        QVERIFY(rig.store.clearMembership(uid(4)));
        QVERIFY(state() != was);
    }

    // --- Ändern -----------------------------------------------------------------------

    void assignReachesStoreAndWhoami()
    {
        Rig rig;
        QCOMPARE(rig.view.assign(uid(5), "project", "solo", "coordinator"), QString());
        const QJsonObject who = roleaccess::whoAmI(rig.store.hierarchy(), roleaccess::Caller::session(uid(5)));
        QCOMPARE(who.value("role").toString(), QStringLiteral("coordinator"));
        // Reviewer mit Prüfprofil; ein Tester trägt keins.
        QCOMPARE(rig.view.assign(uid(3), "project", "alpha", "reviewer", "sicherheit"), QString());
        QCOMPARE(rig.store.hierarchy().membershipOf(uid(3))->reviewProfile, QStringLiteral("sicherheit"));
        QCOMPARE(rig.view.assign(uid(3), "project", "alpha", "tester", "sicherheit"), QString());
        QVERIFY(rig.store.hierarchy().membershipOf(uid(3))->reviewProfile.isEmpty());
        // Wegnehmen.
        QCOMPARE(rig.view.assign(uid(3), "none", "", "none"), QString());
        QVERIFY(!rig.store.hierarchy().membershipOf(uid(3)));
    }

    void refusedAssignChangesNothing_data()
    {
        QTest::addColumn<int>("n");
        QTest::addColumn<QString>("kind");
        QTest::addColumn<QString>("id");
        QTest::addColumn<QString>("role");
        QTest::addColumn<QString>("profile");
        QTest::newRow("zweiter Coordinator") << 5 << "project" << "beta" << "coordinator" << "";
        QTest::newRow("zweiter Meta") << 6 << "family" << "fam" << "meta-coordinator" << "";
        QTest::newRow("Worker an Familie") << 5 << "family" << "fam" << "worker" << "";
        QTest::newRow("über Höchstzahl") << 5 << "project" << "alpha" << "worker" << "";
        QTest::newRow("unbekanntes Prüfprofil") << 5 << "project" << "solo" << "reviewer" << "gibtsnicht";
        QTest::newRow("unbekannte Rolle") << 5 << "project" << "solo" << "chef" << "";
        QTest::newRow("Rolle ohne Knoten") << 3 << "none" << "" << "worker" << "";
        // Nachbesserung P5: läuft nicht und ist dem Aufbau unbekannt (Dialog über das Ende hinaus offen).
        QTest::newRow("läuft nicht, unbekannt") << 8 << "project" << "solo" << "worker" << "";
    }

    // F18: Eine Sitzung, die nicht läuft, aber dem Aufbau bekannt ist (wartet auf den Neustart),
    // darf weiter umgehängt werden. Gegenprobe zur Zeile „läuft nicht, unbekannt“ oben.
    void assignToStoppedSessionKnownToTheHierarchy()
    {
        Rig rig;
        QCOMPARE(rig.view.assign(uid(7), "project", "solo", "worker"), QString());
        const auto m = rig.store.hierarchy().membershipOf(uid(7));
        QVERIFY(m);
        QCOMPARE(m->node.id, QStringLiteral("solo"));
    }
    void refusedAssignChangesNothing()
    {
        QFETCH(int, n);
        QFETCH(QString, kind);
        QFETCH(QString, id);
        QFETCH(QString, role);
        QFETCH(QString, profile);
        Rig rig;
        const QByteArray before = rig.snapshot();
        const QString why = rig.view.assign(uid(n), kind, id, role, profile);
        QVERIFY2(!why.isEmpty(), "abgelehnt ohne Grund");
        QCOMPARE(rig.snapshot(), before);
    }

    void projectEdits()
    {
        Rig rig;
        QCOMPARE(rig.view.renameProject("alpha", "  Alpha neu "), QString());
        QCOMPARE(rig.store.hierarchy().project("alpha")->name, QStringLiteral("Alpha neu"));
        QCOMPARE(rig.view.setProjectShortName("alpha", "AN"), QString());
        QCOMPARE(rig.store.hierarchy().project("alpha")->shortName, QStringLiteral("AN"));
        const QByteArray before = rig.snapshot();
        QVERIFY(!rig.view.renameProject("alpha", "  ").isEmpty());
        QVERIFY(!rig.view.setProjectShortName("alpha", "").isEmpty());
        QVERIFY(!rig.view.setProjectShortName("alpha", "VIELZU").isEmpty());
        QVERIFY(!rig.view.renameProject("gibtsnicht", "x").isEmpty());
        // R12: Zeilenumbruch, Steuer- und Richtungszeichen gingen sonst in Rückfragen und Briefe.
        for (const QString &bad : {QStringLiteral("A\nB"), QStringLiteral("A\x1b[31mB"), QStringLiteral("A\u202eB")})
            QVERIFY(!rig.view.renameProject("alpha", bad).isEmpty());
        QVERIFY(!rig.view.setProjectShortName("alpha", QStringLiteral("A\nB")).isEmpty());
        QCOMPARE(rig.snapshot(), before);
        // Löschen: die Sitzungen werden frei, nichts wird geschlossen.
        const int count = rig.sessions.rowCount();
        QVERIFY(rig.store.removeProject("alpha"));
        QVERIFY(!rig.store.hierarchy().project("alpha"));
        QVERIFY(!rig.store.hierarchy().membershipOf(uid(2)));
        QCOMPARE(rig.sessions.rowCount(), count);
        QVERIFY(rig.view.structure().value("unassigned").toList().size() >= 4);
    }

    // R11: Ein Auftrag gehört zu Knoten UND Rolle. Was beim Wechsel zurückbleibt, steht vorher da.
    void consequencesNameTheTasksLeftBehind()
    {
        using qtmux::roleaccess::Caller;
        Rig rig;
        TaskBookStore book(rig.dir.filePath(QStringLiteral("t.json")));
        book.setSaveDelayMs(0);
        book.load();
        rig.view.setBookForTest(&book);
        QCOMPARE(rig.view.consequences(uid(3), "project", "alpha", "tester"), QString());   // kein Auftrag
        for (const char *t : {"Eins", "Zwei"})
            QVERIFY(book.assign(rig.store.hierarchy(), Caller::session(uid(2)), uid(3), QString::fromLatin1(t), {}).ok);
        const QByteArray before = rig.snapshot();
        // Unverändert: keine Folge.
        QCOMPARE(rig.view.consequences(uid(3), "project", "alpha", "worker"), QString());
        // Andere Rolle, anderer Knoten, ohne Zugehörigkeit: Beide Aufträge bleiben zurück.
        const QString left = QStringLiteral("Offene Aufträge, die zurückbleiben und als verwaist gelten: 2.");
        QVERIFY(rig.view.consequences(uid(3), "project", "alpha", "tester").contains(left));
        QVERIFY(rig.view.consequences(uid(3), "project", "beta", "worker").contains(left));
        QVERIFY(rig.view.consequences(uid(3), "none", "", "none").contains(left));
        // Der Auftraggeber geht: ebenso.
        QVERIFY(rig.view.consequences(uid(2), "none", "", "none").contains(left));
        // Wer nichts damit zu tun hat: nichts.
        QCOMPARE(rig.view.consequences(uid(5), "project", "beta", "worker"), QString());
        QCOMPARE(rig.snapshot(), before);
    }

    void familyEdits()
    {
        Rig rig;
        QVERIFY(rig.store.removeFamily("fam"));
        QVERIFY(!rig.store.hierarchy().family("fam"));
        QVERIFY(!rig.store.hierarchy().membershipOf(uid(1)));
        QVERIFY(rig.store.hierarchy().project("alpha"));   // Projekte bleiben, ohne Familie
        QCOMPARE(rig.view.structure().value("projects").toList().size(), 3);
    }

    void nodeChoicesAndProfiles()
    {
        Rig rig;
        QStringList labels;
        for (const QVariant &v : rig.view.nodeChoices()) labels << v.toMap().value("label").toString();
        QCOMPARE(labels.first(), QStringLiteral("Kein Projekt"));
        QVERIFY(labels.contains(QStringLiteral("Alpha (Fam)")));
        QVERIFY(labels.contains(QStringLiteral("Solo")));
        QCOMPARE(rig.view.reviewProfiles("project", "alpha"), (QStringList{QString(), "sicherheit"}));
        QCOMPARE(rig.view.reviewProfiles("family", "fam"), (QStringList{QString(), "sicherheit"}));
        QCOMPARE(rig.view.reviewProfiles("project", "solo"), QStringList{QString()});
    }

    /// QTMUX-187: wen man zum Prüfer machen könnte.
    void sessionsWithoutRoleForAProject()
    {
        Rig rig;
        QTemporaryDir work;
        const QString dir = QFileInfo(work.path()).canonicalFilePath();
        QVERIFY(QDir(dir).mkpath("alpha/src") && QDir(dir).mkpath("beta"));
        for (const char *name : {"alpha", "beta"}) {
            Project p = *rig.store.hierarchy().project(QString::fromLatin1(name));
            p.dirs = {{dir + QLatin1Char('/') + QString::fromLatin1(name), hierarchy::DirKind::GitRoot}};
            QVERIFY(rig.store.upsertProject(p));
        }
        const auto standsIn = [&](int n, const QString &path) {
            for (int r = 0; r < rig.sessions.rowCount(); ++r)
                if (auto *s = static_cast<Session *>(rig.sessions.sessionAt(r)); s->uid() == uid(n))
                    s->screen()->inputWrite("\033]7;file://" + QByteArray(path.startsWith('/') ? "" : "/") + path.toUtf8() + "\033\\");
        };
        const auto got = [&](const char *project) {
            QStringList out;
            for (const QVariant &v : rig.view.sessionsWithoutRole(QString::fromLatin1(project)))
                out << v.toMap().value("uid").toString() + (v.toMap().value("inProject").toBool() ? QStringLiteral("+") : QString());
            return out;
        };
        // 5 und 6 haben keine Zugehörigkeit; 1 bis 4 haben eine Rolle.
        QCOMPARE(got("alpha"), (QStringList{uid(5), uid(6)}));
        standsIn(6, dir + QStringLiteral("/alpha/src"));
        QCOMPARE(got("alpha"), (QStringList{uid(6) + "+", uid(5)}));
        QCOMPARE(got("beta"), (QStringList{uid(5), uid(6)}));
        // Zum Projekt gehörig, aber ohne Rolle: gehört hierher und nirgends sonst hin.
        rig.set(5, NodeKind::Project, "beta", Role::None);
        QCOMPARE(got("beta"), (QStringList{uid(5) + "+", uid(6)}));
        QCOMPARE(got("alpha"), QStringList{uid(6) + "+"});
        QCOMPARE(got("gibt es nicht"), QStringList{});
    }
};

}  // namespace qtmux

QTEST_GUILESS_MAIN(qtmux::TestRoleOverview)
#include "tst_roleoverview.moc"
