#include <QtTest>
#include <QSettings>
#include <QTemporaryDir>

#include <memory>

#include "GitWorktrees.h"
#include "HierarchyStore.h"
#include "ITerminalBackend.h"
#include "RoleSetup.h"
#include "Session.h"
#include "SessionModel.h"
#include "Window.h"
#include "WindowModel.h"

/// Anbindung „Projekt anlegen“ und „Rollensatz“ (QTMUX-167/172, Stufe 2, Tranche 5): echtes
/// SessionModel, echte Ablage im Temp-Ordner, Einstellungen in einer eigenen INI-Datei, Git und
/// das Anlegen der Sitzungen als Attrappe (kein Prozess, kein Agent).

namespace qtmux {

using hierarchy::NodeKind;
using hierarchy::Role;

namespace {

class CaptureBackend final : public ITerminalBackend {
public:
    bool start(int, int) override { setState(BackendState::Running); return true; }
    void write(const QByteArray &d) override { captured += d; }
    void resize(int, int) override {}
    void terminate() override { setState(BackendState::Closed); }
    qint64 processId() const override { return -1; }
    QByteArray captured;
};

roleset::Environment fakeEnv()
{
    roleset::Environment e;
    e.isDirectory = [](const QString &d) { return d.startsWith(QLatin1String("/w/")); };
    e.isInstalled = [](const QString &) { return true; };
    auto n = std::make_shared<int>(0);
    e.newRef = [n] { return QStringLiteral("bbbbbbbb-0000-4000-8000-%1").arg(++*n, 12, 10, QLatin1Char('0')); };
    e.git.normalize = hierarchy::lexicalNormalizer;
    e.git.homeDir = QStringLiteral("/home/u");
    e.git.locate = [](const QString &dir) {
        gitrepo::Location l;
        if (!hierarchy::pathIsInside(hierarchy::lexicalNormalizer(dir), QStringLiteral("/w/alpha"))) return l;
        l.valid = true;
        l.workTreeRoot = l.mainRoot = QStringLiteral("/w/alpha");
        l.commonDir = l.gitDir = QStringLiteral("/w/alpha/.git");
        return l;
    };
    e.git.workTrees = [](const gitrepo::Location &) {
        gitrepo::WorkTreeList out;
        out.trees.append({QStringLiteral("/w/alpha"), gitrepo::TreeKind::Main, true});
        return out;
    };
    return e;
}

}  // namespace

class TestRoleSetup : public QObject {
    Q_OBJECT

    QTemporaryDir m_dir;

    struct Rig {
        QTemporaryDir dir;
        SessionModel sessions;
        HierarchyStore store;
        RoleSetup setup;
        QStringList lines;                 // abgesetzte Startzeilen
        QList<proposal::SessionInfo> infos;
        int failCreateAt = -1;             // das n-te Anlegen scheitert
        bool wrongUidAt2 = false;          // das zweite Anlegen liefert eine fremde Kennung
        int creates = 0;
        Rig() : store(dir.filePath(QStringLiteral("h.json")), dir.filePath(QStringLiteral("a.jsonl")))
        {
            store.setSaveDelayMs(0);
            store.load();
            setup.m_storeForTest = &store;
            setup.m_envForTest = fakeEnv;
            setup.m_infosForTest = [this] { return infos; };
            setup.m_createForTest = [this](const QString &, const QString &line) {
                lines << line;
                ++creates;
                if (creates == failCreateAt) return -1;
                if (wrongUidAt2 && creates == 2) sessions.setNextSessionUid(QStringLiteral("fremd-0000"));
                return serial();
            };
            setup.m_refreshDelayMs = 0;
        }
        int serial()
        {
            const int row = sessions.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
            auto *s = static_cast<Session *>(sessions.sessionAt(row));
            s->attachBackend(new CaptureBackend, Session::Type::Shell, 80, 24);
            s->start(80, 24);
            return row;
        }
        QString addSession(const QString &uid, const QString &dir, const QString &group)
        {
            sessions.setNextSessionUid(uid);
            const int row = serial();
            if (!group.isEmpty()) sessions.setSessionGroup(row, group);
            infos << proposal::SessionInfo{uid, dir, group};
            return uid;
        }
    };

private slots:
    void initTestCase()
    {
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
        QCoreApplication::setOrganizationName(QStringLiteral("qtmux-test"));
        QCoreApplication::setApplicationName(QStringLiteral("rolesetup"));
    }
    void init() { QSettings().clear(); }

    void groupBecomesProjectWithoutRoles()
    {
        Rig rig;
        const QString a = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000001"), "/w/alpha", "Team");
        const QString b = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000002"), "/w/alpha/src", "Team");
        QSignalSpy spy(&rig.setup, &RoleSetup::proposalsChanged);
        rig.setup.setSessions(&rig.sessions);   // zählt nur, öffnet nichts
        QTRY_VERIFY(rig.setup.hasProposals());
        QVERIFY(spy.count() >= 1);
        const QVariantMap p = rig.setup.proposals().first().toMap();
        QCOMPARE(p.value("key").toString(), QStringLiteral("group:Team"));
        QCOMPARE(p.value("sessions").toList().size(), 2);

        QCOMPARE(rig.setup.acceptProposal("group:Team", "Alpha neu", "AN", "Familie X"), QString());
        const auto &h = rig.store.hierarchy();
        QCOMPARE(h.projects().size(), 1);
        const hierarchy::Project pr = h.projects().first();
        QCOMPARE(pr.name, QStringLiteral("Alpha neu"));
        QCOMPARE(pr.shortName, QStringLiteral("AN"));
        QCOMPARE(h.family(pr.familyId)->name, QStringLiteral("Familie X"));
        for (const QString &uid : {a, b}) {
            QCOMPARE(h.membershipOf(uid)->role, Role::None);
            QCOMPARE(h.membershipOf(uid)->node.id, pr.id);
        }
        // Gruppen der Seitenleiste unverändert.
        for (Session *s : rig.sessions.sessions()) QCOMPARE(s->group(), QStringLiteral("Team"));
        QVERIFY(!rig.setup.hasProposals());
        QVERIFY(!rig.setup.acceptProposal("group:Team", {}, {}).isEmpty());   // gibt es nicht mehr
    }

    void laterAndNeverAgain()
    {
        Rig rig;
        rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000003"), "/w/alpha", "Team");
        rig.setup.setSessions(&rig.sessions);
        QTRY_VERIFY(rig.setup.hasProposals());
        rig.setup.postponeProposal("group:Team");
        QVERIFY(!rig.setup.hasProposals());
        {   // „Später“ gilt bis zum nächsten Start: eine neue Instanz schlägt wieder vor.
            Rig again;
            again.infos = rig.infos;
            again.setup.setSessions(&again.sessions);
            QTRY_VERIFY(again.setup.hasProposals());
            again.setup.rejectProposal("group:Team");
            QVERIFY(!again.setup.hasProposals());
        }
        Rig third;   // „Nicht mehr vorschlagen“ bleibt über den Neustart
        third.infos = rig.infos;
        third.setup.setSessions(&third.sessions);
        QTest::qWait(20);
        QVERIFY(!third.setup.hasProposals());
        QCOMPARE(third.setup.rejectedProposals(), QStringList{"group:Team"});
        third.setup.unrejectProposal("group:Team");
        QVERIFY(third.setup.hasProposals());
    }

    void suggestNeverCountsNothingAtStart()
    {
        Rig rig;
        rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000004"), "/w/alpha", "Team");
        QCOMPARE(rig.setup.suggestMode(), QStringLiteral("start"));
        rig.setup.setSuggestMode("never");
        rig.setup.setSessions(&rig.sessions);
        QTest::qWait(20);
        QVERIFY(!rig.setup.hasProposals());
        rig.setup.refreshProposals();   // auf Anfrage
        QVERIFY(rig.setup.hasProposals());
    }

    void templateIsStoredPerProfile()
    {
        Rig rig;
        QCOMPARE(rig.setup.roleSetTemplate(), QString::fromUtf8(roleset::toJson(roleset::defaultTemplate())));
        QVERIFY(!rig.setup.setRoleSetTemplate("{kaputt").isEmpty());
        const QString one = R"({"format":"qtmux-roleset","version":1,"slots":[{"role":"tester","agent":"claude"}]})";
        QCOMPARE(rig.setup.setRoleSetTemplate(one), QString());
        QVERIFY(rig.setup.roleSetTemplate().contains(QStringLiteral("tester")));
        rig.setup.resetRoleSetTemplate();
        QVERIFY(rig.setup.roleSetTemplate().contains(QStringLiteral("coordinator")));
    }

    void roleSetCreatesEverythingOrNothing()
    {
        Rig rig;
        rig.setup.setSessions(&rig.sessions);
        const QVariantMap plan = rig.setup.planRoleSet("/w/alpha");
        QVERIFY(plan.value("executable").toBool());
        // Falscher Abdruck: nichts.
        QVERIFY(!rig.setup.executeRoleSet("/w/alpha", "abc").value("ok").toBool());
        QCOMPARE(rig.sessions.count(), 0);

        // Die zweite Sitzung lässt sich nicht anlegen: alles zurück, und der Rückweg schreibt
        // nichts (N7 b: die Ablage wurde nie verändert).
        rig.failCreateAt = 2;
        QSignalSpy changed(&rig.store, &HierarchyStore::changed);
        const QVariantMap bad = rig.setup.executeRoleSet("/w/alpha", plan.value("fingerprint").toString());
        QVERIFY(!bad.value("ok").toBool());
        QVERIFY(!bad.value("error").toString().isEmpty());
        QCOMPARE(rig.sessions.count(), 0);
        QVERIFY(rig.store.hierarchy().projects().isEmpty());
        QVERIFY(!rig.store.hierarchy().hasMemberships());
        QCOMPARE(changed.count(), 0);
        QCOMPARE(rig.store.expectedStartBriefs(), 0);   // N7 a: kein Merker bleibt stehen

        rig.failCreateAt = -1;
        rig.creates = 0;
        rig.lines.clear();
        QSignalSpy placedSpy(&rig.setup, &RoleSetup::roleSetPlaced);
        const QVariantMap res = rig.setup.executeRoleSet("/w/alpha", plan.value("fingerprint").toString(), "Alpha", "AL");
        QVERIFY2(res.value("ok").toBool(), qPrintable(res.value("error").toString()));
        QCOMPARE(res.value("placement").toString(), QStringLiteral("pending"));
        const QVariantList made = res.value("sessions").toList();
        QCOMPARE(made.size(), 3);
        QCOMPARE(rig.sessions.count(), 3);
        const auto &h = rig.store.hierarchy();
        QCOMPARE(h.project(res.value("projectId").toString())->name, QStringLiteral("Alpha"));
        const QList<Role> roles{Role::Coordinator, Role::Reviewer, Role::Tester};
        for (int i = 0; i < 3; ++i) {
            const QVariantMap m = made.at(i).toMap();
            Session *s = rig.sessions.sessionById(m.value("id").toInt());
            QVERIFY(s);
            QCOMPARE(h.membershipOf(s->uid())->role, roles.at(i));
            QVERIFY(rig.store.expectsStartBrief(s->uid()));
            QVERIFY(!s->agentSessionRef().isEmpty());
            QVERIFY2(rig.lines.at(i).contains(QStringLiteral("--session-id ") + s->agentSessionRef()), qPrintable(rig.lines.at(i)));
            QCOMPARE(s->title(), QStringLiteral("AL ") + rolebrief::roleName(roles.at(i)));
            QCOMPARE(s->group(), QStringLiteral("AL"));
        }
        // Zweiter Lauf: der Coordinator ist schon da.
        const QVariantMap again = rig.setup.planRoleSet("/w/alpha");
        QVERIFY(again.value("projectExists").toBool());
        QVERIFY(again.value("sessions").toList().first().toMap().value("skipped").toBool());
        Q_UNUSED(placedSpy);   // Platzierung: eigene Tests unten
    }

    /// N1: Das Ergebnis hängt nicht an einem Window, das erst nach der Rückkehr entsteht. Ohne
    /// Ersatzstelle: Die Windows legt der Test NACH executeRoleSet an, wie die Oberfläche.
    void roleSetPlacementAfterReturn()
    {
        Rig rig;
        WindowModel windows;
        rig.setup.setWindows(&windows);
        rig.setup.setSessions(&rig.sessions);
        const QVariantMap plan = rig.setup.planRoleSet("/w/alpha");
        QSignalSpy placed(&rig.setup, &RoleSetup::roleSetPlaced);
        const QVariantMap res = rig.setup.executeRoleSet("/w/alpha", plan.value("fingerprint").toString(), "Alpha", "AL");
        QVERIFY2(res.value("ok").toBool(), qPrintable(res.value("error").toString()));
        QCOMPARE(placed.count(), 0);   // nie vor der Rückkehr
        for (const QVariant &v : res.value("sessions").toList()) {
            Session *s = rig.sessions.sessionById(v.toMap().value("id").toInt());
            QVERIFY(s && s->windowId() < 0);
            const int wrow = windows.createWindow();
            s->setWindowId(static_cast<Window *>(windows.windowAt(wrow))->id());
        }
        QTRY_COMPARE(placed.count(), 1);
        const QVariantMap r = placed.first().first().toMap();
        QVERIFY(r.value("ok").toBool());
        QVERIFY(r.value("unplaced").toList().isEmpty());
        for (int row = 0; row < windows.count(); ++row)
            QCOMPARE(static_cast<Window *>(windows.windowAt(row))->group(), QStringLiteral("AL"));
    }

    void roleSetPlacementTimesOutWithoutClosing()
    {
        Rig rig;
        rig.setup.m_placementTimeoutMs = 50;
        rig.setup.setSessions(&rig.sessions);
        const QVariantMap plan = rig.setup.planRoleSet("/w/alpha");
        QSignalSpy placed(&rig.setup, &RoleSetup::roleSetPlaced);
        const QVariantMap res = rig.setup.executeRoleSet("/w/alpha", plan.value("fingerprint").toString());
        QVERIFY(res.value("ok").toBool());
        QTRY_COMPARE(placed.count(), 1);
        const QVariantMap r = placed.first().first().toMap();
        QVERIFY(!r.value("ok").toBool());
        QCOMPARE(r.value("unplaced").toList().size(), 3);
        QVERIFY(!r.value("error").toString().isEmpty());
        QCOMPARE(rig.sessions.count(), 3);   // laufen weiter
        QTest::qWait(80);
        QCOMPARE(placed.count(), 1);         // genau einmal
    }

    /// N7 (a): Liefert das Anlegen eine fremde Kennung, wird auch diese Sitzung geschlossen,
    /// und kein Start-Merker bleibt stehen.
    void rollbackClosesSessionWithWrongUid()
    {
        Rig rig;
        rig.wrongUidAt2 = true;
        rig.setup.setSessions(&rig.sessions);
        const QVariantMap plan = rig.setup.planRoleSet("/w/alpha");
        const QVariantMap res = rig.setup.executeRoleSet("/w/alpha", plan.value("fingerprint").toString());
        QVERIFY(!res.value("ok").toBool());
        QCOMPARE(rig.sessions.count(), 0);
        QVERIFY(!rig.store.hierarchy().hasMemberships());
        QCOMPARE(rig.store.expectedStartBriefs(), 0);
        // Keine geplante Kennung bleibt als „erwartet den Brief beim Start“ stehen: Die Merker
        // sind nur über die Kennungen erreichbar; ein neuer Lauf mit sauberem Anlegen zeigt
        // genau seine drei.
        rig.wrongUidAt2 = false;
        rig.creates = 0;
        const QVariantMap ok = rig.setup.executeRoleSet("/w/alpha", plan.value("fingerprint").toString());
        QVERIFY(ok.value("ok").toBool());
        int expecting = 0;
        for (Session *s : rig.sessions.sessions())
            if (rig.store.expectsStartBrief(s->uid())) ++expecting;
        QCOMPARE(expecting, 3);
        QCOMPARE(rig.store.expectedStartBriefs(), 3);
    }

    /// N6: Ein gemerkter Vorschlag wird beim Annehmen gegen die laufenden Sitzungen abgeglichen.
    void acceptChecksRunningSessions()
    {
        Rig rig;
        const QString a = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000011"), "/w/alpha", "Team");
        const QString b = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000012"), "/w/alpha", "Team");
        rig.setup.setSessions(&rig.sessions);
        QTRY_VERIFY(rig.setup.hasProposals());
        // b wird geschlossen, nachdem der Vorschlag gezählt wurde.
        rig.infos.removeLast();
        rig.sessions.closeSession(rig.sessions.rowForId(rig.sessions.sessions().last()->id()));
        QCOMPARE(rig.setup.acceptProposal("group:Team", {}, {}), QString());
        QVERIFY(rig.store.hierarchy().membershipOf(a).has_value());
        QVERIFY(!rig.store.hierarchy().membershipOf(b).has_value());
    }

    void acceptRefusesWhenNoSessionRuns()
    {
        Rig rig;
        rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000013"), "/w/alpha", "Team");
        rig.setup.setSessions(&rig.sessions);
        QTRY_VERIFY(rig.setup.hasProposals());
        rig.infos.clear();
        QVERIFY(!rig.setup.acceptProposal("group:Team", {}, {}).isEmpty());
        QVERIFY(rig.store.hierarchy().projects().isEmpty());
    }

    /// N10: Gebunden vor dem Wiederherstellen (Modell leer), danach eingefügte Sitzungen werden
    /// gezählt.
    void proposalsAfterRestoreInsertsSessions()
    {
        Rig rig;
        rig.setup.m_refreshDelayMs = 30;
        rig.setup.setSessions(&rig.sessions);
        QTest::qWait(60);
        QVERIFY(!rig.setup.hasProposals());
        rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000014"), "/w/alpha", "Team");
        QVERIFY(!rig.setup.hasProposals());   // nicht synchron im Einfügen
        QTRY_VERIFY(rig.setup.hasProposals());
    }
};

}  // namespace qtmux

QTEST_GUILESS_MAIN(qtmux::TestRoleSetup)
#include "tst_rolesetup.moc"
