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
        int failPlacementAt = -1;          // die n-te Platzierung scheitert
        int placements = 0;
        Rig() : store(dir.filePath(QStringLiteral("h.json")), dir.filePath(QStringLiteral("a.jsonl")))
        {
            store.setSaveDelayMs(0);
            store.load();
            setup.m_storeForTest = &store;
            setup.m_envForTest = fakeEnv;
            setup.m_infosForTest = [this] { return infos; };
            setup.m_createForTest = [this](const QString &, const QString &line) {
                lines << line;
                return serial();
            };
            setup.m_placedForTest = [this](Session *) { return ++placements != failPlacementAt; };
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
        QVERIFY(rig.setup.hasProposals());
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
        QVERIFY(rig.setup.hasProposals());
        rig.setup.postponeProposal("group:Team");
        QVERIFY(!rig.setup.hasProposals());
        {   // „Später“ gilt bis zum nächsten Start: eine neue Instanz schlägt wieder vor.
            Rig again;
            again.infos = rig.infos;
            again.setup.setSessions(&again.sessions);
            QVERIFY(again.setup.hasProposals());
            again.setup.rejectProposal("group:Team");
            QVERIFY(!again.setup.hasProposals());
        }
        Rig third;   // „Nicht mehr vorschlagen“ bleibt über den Neustart
        third.infos = rig.infos;
        third.setup.setSessions(&third.sessions);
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

        // Die zweite Sitzung bekommt kein Fenster: alles zurück.
        rig.failPlacementAt = 2;
        const QVariantMap bad = rig.setup.executeRoleSet("/w/alpha", plan.value("fingerprint").toString());
        QVERIFY(!bad.value("ok").toBool());
        QVERIFY(!bad.value("error").toString().isEmpty());
        QCOMPARE(rig.sessions.count(), 0);
        QVERIFY(rig.store.hierarchy().projects().isEmpty());
        QVERIFY(!rig.store.hierarchy().hasMemberships());

        rig.failPlacementAt = -1;
        rig.lines.clear();
        const QVariantMap res = rig.setup.executeRoleSet("/w/alpha", plan.value("fingerprint").toString(), "Alpha", "AL");
        QVERIFY2(res.value("ok").toBool(), qPrintable(res.value("error").toString()));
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
    }
};

}  // namespace qtmux

QTEST_GUILESS_MAIN(qtmux::TestRoleSetup)
#include "tst_rolesetup.moc"
