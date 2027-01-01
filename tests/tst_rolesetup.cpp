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
#include "VtScreen.h"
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
        for (const QString &root : {QStringLiteral("/w/alpha"), QStringLiteral("/w/zweites")}) {
            if (!hierarchy::pathIsInside(hierarchy::lexicalNormalizer(dir), root)) continue;
            l.valid = true;
            l.workTreeRoot = l.mainRoot = root;
            l.commonDir = l.gitDir = root + QStringLiteral("/.git");
        }
        return l;
    };
    e.git.workTrees = [](const gitrepo::Location &l) {
        gitrepo::WorkTreeList out;
        out.trees.append({l.mainRoot, gitrepo::TreeKind::Main, true});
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
        WindowModel windows;
        HierarchyStore store;
        RoleSetup setup;
        QStringList lines;                 // abgesetzte Startzeilen
        QList<proposal::SessionInfo> infos;
        int failCreateAt = -1;             // das n-te Anlegen scheitert
        bool wrongUidAt2 = false;          // das zweite Anlegen liefert eine fremde Kennung
        int creates = 0;
        CaptureBackend *lastBackend = nullptr;
        Rig() : store(dir.filePath(QStringLiteral("h.json")), dir.filePath(QStringLiteral("a.jsonl")))
        {
            store.setSaveDelayMs(0);
            store.load();
            setup.m_storeForTest = &store;
            setup.setWindows(&windows);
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
            lastBackend = new CaptureBackend;
            s->attachBackend(lastBackend, Session::Type::Shell, 80, 24);
            s->start(80, 24);
            return row;
        }
        QString addSession(const QString &uid, const QString &dir, const QString &group)
        {
            sessions.setNextSessionUid(uid);
            const int row = serial();
            // Z5: die Gruppe sitzt am Fenster, wie in der App.
            const int wrow = windows.createWindow();
            if (!group.isEmpty()) windows.setWindowGroup(wrow, group);
            static_cast<Session *>(sessions.sessionAt(row))->setWindowId(static_cast<Window *>(windows.windowAt(wrow))->id());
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
        for (int row = 0; row < rig.windows.count(); ++row)
            QCOMPARE(static_cast<Window *>(rig.windows.windowAt(row))->group(), QStringLiteral("Team"));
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

    /// „Später“ räumt nur den Hinweis weg: Der Vorschlag bleibt in der Liste, gekennzeichnet, auch nach
    /// dem nächsten Zählen, und lässt sich annehmen.
    void laterHidesOnlyTheHint()
    {
        Rig rig;
        const QString a = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000013"), "/w/alpha", "Team");
        rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000014"), "/w/beta", "Zwei");
        rig.setup.setSessions(&rig.sessions);
        QTRY_COMPARE(rig.setup.proposalCount(), 2);
        rig.setup.postponeProposal("group:Team");
        QCOMPARE(rig.setup.proposalCount(), 1);
        rig.setup.postponeProposal("group:Zwei");
        QVERIFY(!rig.setup.hasProposals());
        rig.setup.refreshProposals();
        QVERIFY(!rig.setup.hasProposals());
        const QVariantList all = rig.setup.proposals();
        QCOMPARE(all.size(), 2);
        for (const QVariant &p : all) QVERIFY(p.toMap().value("postponed").toBool());
        QCOMPARE(rig.setup.acceptProposal("group:Team", "Alpha", "AL"), QString());
        QVERIFY(rig.store.hierarchy().membershipOf(a));
    }

    /// Angebot „Projekt aus … anlegen“ je Sitzung: Git-Wurzel und bloßes Verzeichnis ja;
    /// Heimatverzeichnis, fremdes Verzeichnis, unbekannte Sitzung und ein Projektverzeichnis nein.
    void projectOfferPerSession()
    {
        Rig rig;
        const QString git = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000015"), "/w/alpha/src", {});
        const QString plain = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000016"), "/w/notizen", {});
        const QString home = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000017"), "/home/u", {});
        rig.setup.setSessions(&rig.sessions);
        QCOMPARE(rig.setup.projectOfferFor(git).value("name").toString(), QStringLiteral("alpha"));
        QCOMPARE(rig.setup.projectOfferFor(git).value("dir").toString(), QStringLiteral("/w/alpha/src"));
        QCOMPARE(rig.setup.projectOfferFor(plain).value("name").toString(), QStringLiteral("notizen"));
        QVERIFY(rig.setup.projectOfferFor(home).isEmpty());
        QVERIFY(rig.setup.projectOfferFor(QStringLiteral("gibt-es-nicht")).isEmpty());
        QCOMPARE(rig.setup.projectIdOfDirectory("/w/alpha/src"), QString());
        const QVariantMap p = rig.setup.proposalForDirectory("/w/alpha/src");
        QCOMPARE(rig.setup.acceptProposal(p.value("key").toString(), "Alpha", "AL"), QString());
        QVERIFY(rig.setup.projectOfferFor(git).isEmpty());
        QCOMPARE(rig.setup.projectIdOfDirectory("/w/alpha/src"), rig.store.hierarchy().projects().first().id);
    }

    /// Arbeitet eine Sitzung des Vorschlags schon in einem ANDEREN Projekt, sagt er es; das eigene zählt nicht.
    void proposalNamesDirectoriesElsewhere()
    {
        Rig rig;
        hierarchy::Hierarchy h;
        for (const auto &[id, dir] : {std::pair{"A", "/w/alpha"}, std::pair{"B", "/w/beta"}}) {
            hierarchy::Project p{.id = id, .name = id, .shortName = id};
            p.dirs = {{dir, hierarchy::DirKind::GitRoot}};
            QVERIFY(h.upsertProject(p));
        }
        QVERIFY(h.upsertProject({.id = "P", .name = "Gemischt", .shortName = "GE"}));
        rig.store.replace(h);
        const QString one = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000031"), "/w/alpha", "Gemischt");
        rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000032"), "/w/beta", "Gemischt");
        rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000033"), "/w/alpha", "Nur A");
        rig.setup.setSessions(&rig.sessions);
        QTRY_COMPARE(rig.setup.proposalCount(), 2);
        for (const QVariant &v : rig.setup.proposals()) {
            const QVariantMap p = v.toMap();
            const bool mixed = p.value("key") == QVariant("group:Gemischt");
            QCOMPARE(p.value("dirsElsewhere").toBool(), mixed);
            QCOMPARE(p.value("joinNameOnly").toBool(), mixed);
            QCOMPARE(p.value("joinProjectId").toString(), mixed ? QStringLiteral("P") : QStringLiteral("A"));
        }

        // Hängt die einzige gewählte Sitzung inzwischen woanders, meldet das Hinzufügen keinen Erfolg.
        QVERIFY(rig.store.setMembership({one, {hierarchy::NodeKind::Project, "A"}, hierarchy::Role::None, {}}));
        const QString why = rig.setup.acceptProposal("group:Gemischt", {}, {}, {}, QStringList{}, QStringList{one}, "P");
        QVERIFY2(why.startsWith(QStringLiteral("Es ändert sich nichts")), qPrintable(why));
        QCOMPARE(rig.store.hierarchy().membershipOf(one)->node.id, QStringLiteral("A"));
    }

    /// Zurückgestelltes und mit × Ausgeblendetes bleibt still, auch wenn eine Sitzung in eine Gruppe kommt und
    /// derselbe Vorschlag damit anders heißt. Eine Gruppe mit etwas Neuem meldet sich.
    void quietProposalsStayQuietInAGroup()
    {
        for (const bool dismiss : {false, true}) {
            Rig rig;
            rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000041"), "/w/alpha/src", {});
            rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000042"), "/w/zweites", {});
            rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000043"), "/home/u", {});
            rig.setup.setSessions(&rig.sessions);
            const auto hints = [&] {
                QStringList out;
                for (const QVariant &v : rig.setup.proposals())
                    if (!v.toMap().value("postponed").toBool() && !v.toMap().value("dismissed").toBool()) out << v.toMap().value("key").toString();
                out.sort();
                return out;
            };
            QTRY_COMPARE(hints(), (QStringList{QStringLiteral("root:/w/alpha"), QStringLiteral("root:/w/zweites")}));
            const auto inGroup = [&](int i, const QString &g) {
                rig.infos[i].group = g;
                rig.setup.refreshProposals();
            };
            if (dismiss) {
                rig.setup.dismissProposals();
            } else {
                // Der Fall des Owners: nur der erste zurückgestellt. Der zweite war nie gezeigt und bleibt gemeldet,
                // unabhängig von der Gruppe.
                rig.setup.postponeProposal("root:/w/alpha");
                QCOMPARE(hints(), QStringList{QStringLiteral("root:/w/zweites")});
                inGroup(0, QStringLiteral("alpha"));
                QCOMPARE(hints(), QStringList{QStringLiteral("root:/w/zweites")});
                // Kommt ein nie gezeigtes Verzeichnis dazu, ist die Gruppe etwas Neues.
                inGroup(1, QStringLiteral("alpha"));
                QCOMPARE(hints(), QStringList{QStringLiteral("group:alpha")});
                inGroup(1, {});
                inGroup(0, {});
                rig.setup.postponeProposal("root:/w/zweites");
            }
            QCOMPARE(hints(), QStringList{});
            inGroup(0, QStringLiteral("alpha"));
            QCOMPARE(hints(), QStringList{});
            QCOMPARE(rig.setup.hasProposals(), dismiss);
            // Die Sitzung im Heimatverzeichnis stand in keinem Vorschlag: Ihre Gruppe ist neu.
            inGroup(2, QStringLiteral("neu"));
            QCOMPARE(hints(), QStringList{QStringLiteral("group:neu")});
        }
    }

    /// Zwei Gruppen im selben Repository: „Später“ bei der einen lässt die andere stehen. × blendet beide aus.
    void postponingOneGroupKeepsTheOther()
    {
        for (const bool dismiss : {false, true}) {
            Rig rig;
            rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000051"), "/w/alpha/a", "Eins");
            rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000052"), "/w/alpha/b", "Zwei");
            rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000053"), "/w/alpha/c", {});   // steht in beiden
            rig.setup.setSessions(&rig.sessions);
            QTRY_COMPARE(rig.setup.proposalCount(), 2);
            const auto flag = [&](const char *key, const char *name) {
                for (const QVariant &v : rig.setup.proposals())
                    if (v.toMap().value("key").toString() == QLatin1String(key)) return v.toMap().value(name).toBool();
                return false;
            };
            const QVariantList all = rig.setup.proposals();
            QCOMPARE(all.at(0).toMap().value("dirs"), all.at(1).toMap().value("dirs"));   // Positivkontrolle
            if (dismiss) {
                rig.setup.dismissProposals();
                QVERIFY(flag("group:Eins", "dismissed") && flag("group:Zwei", "dismissed"));
                continue;
            }
            rig.setup.postponeProposal("group:Eins");
            QVERIFY(flag("group:Eins", "postponed"));
            QVERIFY(!flag("group:Zwei", "postponed"));
            QCOMPARE(rig.setup.proposalCount(), 1);
            // Umbenannt ist es weiter derselbe Vorschlag.
            rig.infos[0].group = QStringLiteral("Uno");
            rig.setup.refreshProposals();
            QVERIFY(flag("group:Uno", "postponed"));
            QVERIFY(!flag("group:Zwei", "postponed"));
        }
    }

    /// Passt ein Vorschlag zu einem Projekt, das es gibt (Verzeichnis vor Name), nennt er es und lässt sich
    /// dorthin annehmen: kein zweites Projekt, Name und Kürzel bleiben, Neues kommt dazu.
    void proposalJoinsTheMatchingProject()
    {
        Rig rig;
        hierarchy::Hierarchy h;
        QVERIFY(h.upsertProject({.id = "P", .name = "Geraet", .shortName = "GE"}));
        hierarchy::Project other{.id = "A", .name = "Alpha", .shortName = "AL"};
        other.dirs = {{"/w/alpha", hierarchy::DirKind::GitRoot}};
        QVERIFY(h.upsertProject(other));
        rig.store.replace(h);
        const QString home = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000021"), "/home/u", "geraet");
        const QString inA = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000022"), "/w/alpha/src", "Geraet 2");
        rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000023"), "/w/neu", "Neu");
        rig.setup.setSessions(&rig.sessions);
        QTRY_COMPARE(rig.setup.proposalCount(), 3);
        QHash<QString, QString> join;
        for (const QVariant &v : rig.setup.proposals())
            join.insert(v.toMap().value("key").toString(), v.toMap().value("joinProjectId").toString() + "|" + v.toMap().value("joinProjectName").toString());
        QCOMPARE(join.value("group:geraet"), QStringLiteral("P|Geraet"));
        QCOMPARE(join.value("group:Geraet 2"), QStringLiteral("A|Alpha"));
        QCOMPARE(join.value("group:Neu"), QStringLiteral("|"));
        // Vorbelegen darf der Dialog nur, was am Verzeichnis hängt.
        for (const QVariant &v : rig.setup.proposals())
            QCOMPARE(v.toMap().value("joinNameOnly").toBool(), v.toMap().value("key") == QVariant("group:geraet"));

        QVERIFY(!rig.setup.acceptProposal("group:geraet", {}, {}, {}, {}, {}, "weg").isEmpty());
        QCOMPARE(rig.setup.acceptProposal("group:geraet", "egal", "XX", "Fam", {}, {}, "P"), QString());
        QCOMPARE(rig.setup.acceptProposal("group:Geraet 2", {}, {}, {}, {}, {}, "A"), QString());
        const auto &now = rig.store.hierarchy();
        QCOMPARE(now.projects().size(), 2);
        QVERIFY(now.families().isEmpty());
        QCOMPARE(now.project("P")->name, QStringLiteral("Geraet"));
        QCOMPARE(now.project("P")->shortName, QStringLiteral("GE"));
        QCOMPARE(now.membershipOf(home)->node.id, QStringLiteral("P"));
        QCOMPARE(now.membershipOf(inA)->node.id, QStringLiteral("A"));
        QCOMPARE(now.project("A")->dirs.size(), 1);

        // Ein Verzeichnis gleichen Namens: Es kommt zum Projekt dazu, einmal.
        QVariantMap p = rig.setup.proposalForDirectory("/w/geraet");
        QCOMPARE(p.value("joinProjectId").toString(), QStringLiteral("P"));
        QCOMPARE(rig.setup.acceptProposal(p.value("key").toString(), {}, {}, {}, {}, {}, "P"), QString());
        QCOMPARE(rig.store.hierarchy().project("P")->dirs.size(), 1);
        QCOMPARE(rig.setup.projectIdOfDirectory("/w/geraet"), QStringLiteral("P"));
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

    /// Z7: Was über Agent und Modell hinaus gestartet wird, steht je Zeile für sich im Plan, auch wenn
    /// es mit dem Modellwort endet; ebenso für die Familie.
    void planNamesTheExtraOptions()
    {
        Rig rig;
        hierarchy::Hierarchy h;
        h.upsertFamily({"F", "Werkzeuge"});
        rig.store.replace(h);
        QCOMPARE(rig.setup.setRoleSetTemplate(R"({"format":"qtmux-roleset","version":1,
            "slots":[{"role":"tester","agent":"claude","model":"opus","extraArgs":"  --add-dir   x --fallback-model opus "},{"role":"worker","agent":"claude","model":"opus"}],
            "family":{"role":"meta-coordinator","agent":"claude","extraArgs":"--verbose"}})"), QString());
        const QVariantList rows = rig.setup.planRoleSet("/w/alpha").value("sessions").toList();
        QCOMPARE(rows.at(0).toMap().value("extraArgs").toString(), QStringLiteral("--add-dir x --fallback-model opus"));
        QVERIFY(rows.at(1).toMap().contains("extraArgs") && rows.at(1).toMap().value("extraArgs").toString().isEmpty());
        const QVariantList family = rig.setup.planFamilySet("F", "/w/x").value("sessions").toList();
        QCOMPARE(family.first().toMap().value("extraArgs").toString(), QStringLiteral("--verbose"));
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
            // QTMUX-214: gewählt, nicht vom Agenten gemeldet.
            QCOMPARE(s->agentModel(), roleset::defaultTemplate().entries.at(i).model);
            QCOMPARE(int(s->agentModelSource()), int(AgentModelSource::Chosen));
            QVERIFY2(rig.lines.at(i).contains(QStringLiteral("--session-id ") + s->agentSessionRef()), qPrintable(rig.lines.at(i)));
            QCOMPARE(s->title(), QStringLiteral("AL ") + rolebrief::roleName(roles.at(i)));
            QVERIFY(s->group().isEmpty());   // im Projekt gibt es keine Gruppe
        }
        // Zweiter Lauf: der Coordinator ist schon da.
        const QVariantMap again = rig.setup.planRoleSet("/w/alpha");
        QVERIFY(again.value("projectExists").toBool());
        QVERIFY(again.value("sessions").toList().first().toMap().value("skipped").toBool());
        Q_UNUSED(placedSpy);   // Platzierung: eigene Tests unten
    }

    /// QTMUX-209: Die Ausgangssitzung wird Mitglied ohne Rolle, wenn sie keinen Platz hat und im Projekt arbeitet.
    /// Sonst ändert sich an ihr nichts, auch nicht Titel, Fenstername oder Brief.
    void theOriginJoinsWithoutARole_data()
    {
        QTest::addColumn<QString>("dir");
        QTest::addColumn<bool>("placed");       // hat schon eine Rolle in einem anderen Projekt
        QTest::addColumn<bool>("projectExists");
        QTest::addColumn<bool>("joins");
        for (const bool there : {false, true}) {
            const char *p = there ? "vorhanden" : "neu";
            QTest::addRow("%s, im Verzeichnis", p) << "/w/alpha/src" << false << there << true;
            QTest::addRow("%s, anderes Verzeichnis", p) << "/w/alpha2" << false << there << false;
            QTest::addRow("%s, Verzeichnis unbekannt", p) << "" << false << there << false;
            QTest::addRow("%s, schon anderswo", p) << "/w/alpha" << true << there << false;
        }
    }
    void theOriginJoinsWithoutARole()
    {
        QFETCH(QString, dir);
        QFETCH(bool, placed);
        QFETCH(bool, projectExists);
        QFETCH(bool, joins);
        Rig rig;
        rig.setup.setSessions(&rig.sessions);
        if (projectExists) {
            QCOMPARE(rig.setup.proposalForDirectory("/w/alpha").value("error").toString(), QString());
            QCOMPARE(rig.setup.acceptProposal("root:/w/alpha", "Alpha", "AL"), QString());
        }
        const QString uid = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-0000000000a1"), dir, {});
        const QString other = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-0000000000a2"), "/w/alpha", {});
        if (placed) {
            hierarchy::Project p2;
            p2.id = QStringLiteral("P2");
            p2.name = QStringLiteral("Zweites");
            QVERIFY(rig.store.upsertProject(p2));
            QVERIFY(rig.store.setMembership({uid, {NodeKind::Project, "P2"}, Role::Worker, {}}));
        }
        const auto was = rig.store.hierarchy().membershipOf(uid);
        auto *self = static_cast<Session *>(rig.sessions.sessionAt(0));
        QCOMPARE(self->uid(), uid);
        self->setTitle(QStringLiteral("Meine %1"));

        const QVariantMap plan = rig.setup.planRoleSet("/w/alpha", uid);
        QCOMPARE(plan.value("projectExists").toBool(), projectExists);
        const QVariantMap origin = plan.value("origin").toMap();
        QCOMPARE(origin.value("joins").toBool(), joins);
        const QString label = QStringLiteral("„Meine %1“ (#") + QString::number(self->id()) + QStringLiteral(") ");
        QVERIFY2(origin.value("text").toString().startsWith(label), qPrintable(origin.value("text").toString()));
        QVERIFY(rig.setup.planRoleSet("/w/alpha").value("origin").toMap().isEmpty());
        // Ein neuer Titel ändert am Plan nichts.
        self->setTitle(QStringLiteral("anders"));
        const QVariantMap res = rig.setup.executeRoleSet("/w/alpha", plan.value("fingerprint").toString(), "Alpha", "AL", {}, uid);
        QVERIFY2(res.value("ok").toBool(), qPrintable(res.value("error").toString()));
        QCOMPARE(rig.sessions.count(), 5);
        QCOMPARE(rig.lines.size(), 3);
        const QString pid = res.value("projectId").toString();
        const auto check = [&](const hierarchy::Hierarchy &h) {
            const auto m = h.membershipOf(uid);
            if (joins) {
                QVERIFY(m);
                QCOMPARE(*m, (hierarchy::Membership{uid, {NodeKind::Project, pid}, Role::None, {}}));
            } else {
                QVERIFY(m == was);
            }
            QVERIFY(!h.membershipOf(other));            // nur die eine
        };
        check(rig.store.hierarchy());
        QCOMPARE(self->title(), QStringLiteral("anders"));
        QVERIFY(rig.windows.windowById(self->windowId())->name().isEmpty());
        QVERIFY(!rig.store.expectsStartBrief(uid));
        // Übersteht den Neustart.
        QVERIFY(rig.store.saveNow());
        HierarchyStore again(rig.dir.filePath(QStringLiteral("h.json")), rig.dir.filePath(QStringLiteral("a2.jsonl")));
        again.load();
        QVERIFY(again.hierarchy().project(pid));
        check(again.hierarchy());
    }

    /// Der Pfad, den die Shell eines anderen Rechners meldet (OSC 7), ist kein Verzeichnis hier: Die Ausgangssitzung
    /// kommt nur mit, wenn sie auf diesem Rechner im Projekt arbeitet.
    void theOriginOnAnotherComputerStaysOut()
    {
        for (const bool remote : {false, true}) {
            Rig rig;
            rig.setup.m_infosForTest = nullptr;         // das Verzeichnis kommt aus der Sitzung selbst
            rig.setup.setSessions(&rig.sessions);
            const QString uid = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-0000000000a1"), {}, {});
            auto *self = static_cast<Session *>(rig.sessions.sessionAt(0));
            QCOMPARE(self->uid(), uid);
            self->screen()->inputWrite(QByteArray("\033]7;file://") + (remote ? "qtmux-fremder-rechner" : "") + "/w/alpha/src\033\\");
            QCOMPARE(self->workingDirectory(), QStringLiteral("/w/alpha/src"));         // beide Male derselbe Pfad
            QCOMPARE(self->workingDirectoryIsRemote(), remote);

            const QVariantMap plan = rig.setup.planRoleSet("/w/alpha", uid);
            QCOMPARE(plan.value("origin").toMap().value("uid").toString(), uid);
            QCOMPARE(plan.value("origin").toMap().value("joins").toBool(), !remote);
            const QVariantMap res = rig.setup.executeRoleSet("/w/alpha", plan.value("fingerprint").toString(), "Alpha", "AL", {}, uid);
            QVERIFY2(res.value("ok").toBool(), qPrintable(res.value("error").toString()));
            const auto m = rig.store.hierarchy().membershipOf(uid);
            QCOMPARE(bool(m), !remote);
            if (m) QCOMPARE(*m, (hierarchy::Membership{uid, {NodeKind::Project, res.value("projectId").toString()}, Role::None, {}}));
        }
    }

    /// Endet sie oder bekommt sie einen Platz, während der Dialog offen steht, gilt der gezeigte Plan nicht mehr.
    void theOriginChangedSinceShown()
    {
        for (const bool ends : {true, false}) {
            Rig rig;
            rig.setup.setSessions(&rig.sessions);
            const QString uid = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-0000000000a1"), "/w/alpha", {});
            const QString print = rig.setup.planRoleSet("/w/alpha", uid).value("fingerprint").toString();
            if (ends) {
                rig.sessions.closeSession(0);
            } else {
                hierarchy::Project p2;
                p2.id = QStringLiteral("P2");
                p2.name = QStringLiteral("Zweites");
                QVERIFY(rig.store.upsertProject(p2));
                QVERIFY(rig.store.setMembership({uid, {NodeKind::Project, "P2"}, Role::None, {}}));
            }
            const int before = rig.sessions.count();
            const QVariantMap res = rig.setup.executeRoleSet("/w/alpha", print, {}, {}, {}, uid);
            QVERIFY(!res.value("ok").toBool());
            QVERIFY2(res.value("error").toString().startsWith(QStringLiteral("Seit der Anzeige hat sich etwas geändert.")), qPrintable(res.value("error").toString()));
            QCOMPARE(rig.sessions.count(), before);
            QVERIFY(!rig.setup.planRoleSet("/w/alpha", uid).value("origin").toMap().value("joins").toBool());
        }
    }

    /// Scheitert der Satz, gehört sie wieder nirgends hin und läuft weiter, auch wenn sich eine andere Sitzung
    /// nicht schließen lässt. Ein neues Projekt bleibt nur, wenn noch jemand darin steht.
    void theOriginIsReleasedAgain_data()
    {
        QTest::addColumn<QString>("when");
        QTest::addColumn<bool>("stubborn");
        for (const char *w : {"anlegen", "speichern", "platzieren"})
            for (const bool s : {false, true}) QTest::addRow("%s%s", w, s ? ", eine bleibt" : "") << QString::fromLatin1(w) << s;
        QTest::addRow("platzieren, inzwischen mit Rolle") << "rolle" << false;
    }
    void theOriginIsReleasedAgain()
    {
        QFETCH(QString, when);
        QFETCH(bool, stubborn);
        Rig rig;
        rig.setup.m_placementTimeoutMs = 50;
        rig.setup.setSessions(&rig.sessions);
        const QString uid = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-0000000000a1"), "/w/alpha", {});
        const int self = static_cast<Session *>(rig.sessions.sessionAt(0))->id();
        QStringList closed;
        QString stays;
        rig.setup.m_closeForTest = [&](int row) {
            const QString u = static_cast<Session *>(rig.sessions.sessionAt(row))->uid();
            closed << u;
            if (stubborn && stays.isEmpty()) stays = u;
            if (u != stays) rig.sessions.closeSession(row);
        };
        if (when == QLatin1String("anlegen")) rig.failCreateAt = 3;
        if (when == QLatin1String("speichern"))
            rig.store.setWriterForTest([](const QString &, const QByteArray &, QString *why) {
                if (why) *why = QStringLiteral("Platte voll");
                return false;
            });
        QSignalSpy placed(&rig.setup, &RoleSetup::roleSetPlaced);
        const QString print = rig.setup.planRoleSet("/w/alpha", uid).value("fingerprint").toString();
        const QVariantMap res = rig.setup.executeRoleSet("/w/alpha", print, "Alpha", "AL", {}, uid);
        if (when == QLatin1String("platzieren") || when == QLatin1String("rolle")) {
            QVERIFY2(res.value("ok").toBool(), qPrintable(res.value("error").toString()));
            QVERIFY(rig.store.hierarchy().membershipOf(uid));      // Positivkontrolle: Sie war dabei
            if (when == QLatin1String("rolle"))
                QVERIFY(rig.store.setMembership({uid, {NodeKind::Project, res.value("projectId").toString()}, Role::Worker, {}}));
            QTRY_COMPARE(placed.count(), 1);
            QVERIFY(!placed.first().first().toMap().value("ok").toBool());
        } else {
            QVERIFY(!res.value("ok").toBool());
        }
        const auto &h = rig.store.hierarchy();
        QVERIFY(!closed.isEmpty() && !closed.contains(uid));
        QVERIFY(rig.sessions.sessionById(self));
        QCOMPARE(rig.sessions.count(), stubborn ? 2 : 1);
        if (when == QLatin1String("rolle")) {           // das tat der Mensch
            QCOMPARE(h.membershipOf(uid)->role, Role::Worker);
            QCOMPARE(h.projects().size(), 1);
            return;
        }
        QVERIFY(!h.membershipOf(uid));
        QCOMPARE(h.projects().size(), stubborn ? 1 : 0);
        if (stubborn) QVERIFY(h.membershipOf(stays));
    }

    /// QTMUX-170: Der Meta-Coordinator einer Familie mit einem Handgriff; zurückgenommen wird wie
    /// beim Projekt, die Familie bleibt.
    void familySet()
    {
        Rig rig;
        rig.setup.m_placementTimeoutMs = 50;
        rig.setup.setSessions(&rig.sessions);
        hierarchy::Hierarchy h;
        h.upsertFamily({"F", "Werkzeuge"});
        hierarchy::Project p;
        p.id = p.name = QStringLiteral("A");
        p.familyId = QStringLiteral("F");
        p.dirs << hierarchy::ProjectDir{QStringLiteral("/w/x/a"), hierarchy::DirKind::GitRoot};
        h.upsertProject(p);
        rig.store.replace(h);
        const hierarchy::Hierarchy before = rig.store.hierarchy();
        const QVariantMap plan = rig.setup.planFamilySet("F");
        QVERIFY(plan.value("executable").toBool());
        QCOMPARE(plan.value("familyId").toString(), QStringLiteral("F"));
        QCOMPARE(plan.value("suggestedDir").toString(), QStringLiteral("/w/x"));
        QCOMPARE(plan.value("dir").toString(), QStringLiteral("/w/x"));
        const QString print = plan.value("fingerprint").toString();
        QVERIFY(!rig.setup.executeFamilySet("F", "/w/x", "abc").value("ok").toBool());
        QVERIFY(!rig.setup.executeFamilySet("F", "/w/y", print).value("ok").toBool());
        QCOMPARE(rig.sessions.count(), 0);

        // Kein Fenster binnen der Frist: ganz zurück.
        QSignalSpy placed(&rig.setup, &RoleSetup::roleSetPlaced);
        QVariantMap res = rig.setup.executeFamilySet("F", "/w/x", print);
        QVERIFY2(res.value("ok").toBool(), qPrintable(res.value("error").toString()));
        QTRY_COMPARE(placed.count(), 1);
        QVariantMap r = placed.takeFirst().first().toMap();
        QVERIFY(!r.value("ok").toBool() && r.value("rolledBack").toBool());
        QCOMPARE(r.value("familyId").toString(), QStringLiteral("F"));
        QCOMPARE(rig.sessions.count(), 0);
        QCOMPARE(rig.store.hierarchy(), before);

        // Die Sitzung lässt sich nicht anlegen: nichts gespeichert.
        rig.failCreateAt = rig.creates + 1;
        QVERIFY(!rig.setup.executeFamilySet("F", "/w/x", print).value("ok").toBool());
        QCOMPARE(rig.store.hierarchy(), before);
        rig.failCreateAt = -1;

        rig.setup.m_placementTimeoutMs = 10000;
        res = rig.setup.executeFamilySet("F", "/w/x", print);
        QVERIFY(res.value("ok").toBool());
        Session *s = rig.sessions.sessionById(res.value("sessions").toList().first().toMap().value("id").toInt());
        QVERIFY(s);
        const auto m = rig.store.hierarchy().membershipOf(s->uid());
        QVERIFY(m && m->role == Role::MetaCoordinator);
        QCOMPARE(m->node, (hierarchy::NodeRef{NodeKind::Family, "F"}));
        QVERIFY(rig.store.expectsStartBrief(s->uid()));
        QCOMPARE(s->title(), QStringLiteral("Werkzeuge ") + rolebrief::roleName(Role::MetaCoordinator));
        QVERIFY(s->group().isEmpty());
        const int wrow = rig.windows.createWindow();
        s->setWindowId(static_cast<Window *>(rig.windows.windowAt(wrow))->id());
        QTRY_COMPARE(placed.count(), 1);
        QVERIFY(placed.first().first().toMap().value("ok").toBool());
        QCOMPARE(static_cast<Window *>(rig.windows.windowAt(wrow))->name(), s->title());
        QVERIFY(!rig.setup.planFamilySet("F").value("executable").toBool());   // schon besetzt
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
            QVERIFY(static_cast<Window *>(windows.windowAt(row))->group().isEmpty());
    }

    /// Zweiter Rollensatz im selben Projekt: Die Namen zählen gegen die Fenster hoch. Und sie folgen dem
    /// Kürzel, das der Mensch eingab, nicht dem vorgeschlagenen.
    void secondRoleSetGetsNewNames()
    {
        Rig rig;
        rig.setup.setSessions(&rig.sessions);
        QStringList names;
        for (int round = 0; round < 2; ++round) {
            const QVariantMap plan = rig.setup.planRoleSet("/w/alpha");
            QSignalSpy placed(&rig.setup, &RoleSetup::roleSetPlaced);
            const QVariantMap res = rig.setup.executeRoleSet("/w/alpha", plan.value("fingerprint").toString(), "Alpha", "ZQ");
            QVERIFY2(res.value("ok").toBool(), qPrintable(res.value("error").toString()));
            for (const QVariant &v : res.value("sessions").toList()) {
                auto *w = static_cast<Window *>(rig.windows.windowAt(rig.windows.createWindow()));
                rig.sessions.sessionById(v.toMap().value("id").toInt())->setWindowId(w->id());
            }
            QTRY_COMPARE(placed.count(), 1);
        }
        for (const Window *w : rig.windows.windows()) names << w->name();
        QCOMPARE(names, (QStringList{"ZQ Coordinator", "ZQ Reviewer", "ZQ Tester", "ZQ Reviewer 2", "ZQ Tester 2"}));
    }

    /// Schutz gegen Rückschritt (auch vor QTMUX-168 grün, als die Fenster noch eine Gruppe bekamen):
    /// Die Rücknahme kennt ihre Sitzungen, nicht einen Namen: Sie findet sie auch umbenannt und
    /// umgruppiert, und ein fremdes Fenster mit demselben Namen in der Kürzel-Gruppe bleibt.
    void rollbackFindsItsSessionsWithoutAGroup()
    {
        Rig rig;
        rig.setup.m_placementTimeoutMs = 300;
        const QString other = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-0000000000f1"), "/w/fremd", "AL");
        static_cast<Window *>(rig.windows.windowAt(0))->setName(QStringLiteral("AL Coordinator"));
        rig.setup.setSessions(&rig.sessions);
        const QVariantMap plan = rig.setup.planRoleSet("/w/alpha");
        QSignalSpy placed(&rig.setup, &RoleSetup::roleSetPlaced);
        const QVariantMap res = rig.setup.executeRoleSet("/w/alpha", plan.value("fingerprint").toString(), "Alpha", "AL");
        QVERIFY2(res.value("ok").toBool(), qPrintable(res.value("error").toString()));
        const QVariantList list = res.value("sessions").toList();
        QCOMPARE(list.size(), 3);
        for (int i = 0; i < 2; ++i) {   // die dritte bekommt kein Fenster
            auto *w = static_cast<Window *>(rig.windows.windowAt(rig.windows.createWindow()));
            rig.sessions.sessionById(list.at(i).toMap().value("id").toInt())->setWindowId(w->id());
            w->setName(QStringLiteral("umbenannt"));
            w->setGroup(QStringLiteral("woanders"));
        }
        QTRY_COMPARE(placed.count(), 1);
        const QVariantMap r = placed.first().first().toMap();
        QVERIFY(!r.value("ok").toBool() && r.value("rolledBack").toBool());
        QCOMPARE(rig.sessions.count(), 1);
        QCOMPARE(static_cast<Session *>(rig.sessions.sessionAt(0))->uid(), other);
        QVERIFY(rig.store.hierarchy().projects().isEmpty());
    }

    /// Das Fenster heißt nach der Rolle und bleibt so, auch wenn die Sitzung nach dem Erkennen den
    /// Titel des Agenten trägt. Einen Namen, den der Mensch schon gab, rührt niemand an.
    void roleSetNamesItsWindows()
    {
        Rig rig;
        rig.setup.setSessions(&rig.sessions);
        const QVariantMap plan = rig.setup.planRoleSet("/w/alpha");
        QSignalSpy placed(&rig.setup, &RoleSetup::roleSetPlaced);
        const QVariantMap res = rig.setup.executeRoleSet("/w/alpha", plan.value("fingerprint").toString(), "Alpha", "AL");
        QVERIFY2(res.value("ok").toBool(), qPrintable(res.value("error").toString()));
        QList<Window *> made;
        const QVariantList list = res.value("sessions").toList();
        QCOMPARE(list.size(), 3);
        for (int i = 0; i < 3; ++i) {
            Session *s = rig.sessions.sessionById(list.at(i).toMap().value("id").toInt());
            QVERIFY(s);
            // Wie in der App: Die Startzeile kann erkannt sein, bevor es das Fenster gibt.
            s->setRestoredAgent(QStringLiteral("claude"), QStringLiteral("claude"), false);
            QCOMPARE(s->title(), QStringLiteral("Claude Code"));
            made << static_cast<Window *>(rig.windows.windowAt(
                rig.windows.createWindow(i == 2 ? QStringLiteral("Mein Name") : QString())));
            s->setWindowId(made.last()->id());
        }
        QTRY_COMPARE(placed.count(), 1);
        QCOMPARE(made.at(0)->name(), QStringLiteral("AL Coordinator"));
        QCOMPARE(made.at(1)->name(), QStringLiteral("AL Reviewer"));
        QCOMPARE(made.at(2)->name(), QStringLiteral("Mein Name"));
        // Danach gehört der Name dem Menschen.
        made.at(0)->setName(QStringLiteral("Leitung"));
        rig.sessions.sessionById(list.at(0).toMap().value("id").toInt())->setTitle(QStringLiteral("anders"));
        QCOMPARE(made.at(0)->name(), QStringLiteral("Leitung"));
    }

    /// Z3 (Annahme): Läuft die Platzierung in den Zeitablauf, nimmt der Kern den Lauf zurück
    /// wie bei einem Fehlschlag in der Mitte: Sitzungen, Zugehörigkeiten, das neue Projekt.
    void roleSetPlacementTimeoutRollsBack()
    {
        Rig rig;
        rig.setup.m_placementTimeoutMs = 50;
        rig.setup.setSessions(&rig.sessions);
        const QVariantMap plan = rig.setup.planRoleSet("/w/alpha");
        QSignalSpy placed(&rig.setup, &RoleSetup::roleSetPlaced);
        const QVariantMap res = rig.setup.executeRoleSet("/w/alpha", plan.value("fingerprint").toString());
        QVERIFY(res.value("ok").toBool());
        QCOMPARE(rig.sessions.count(), 3);
        QTRY_COMPARE(placed.count(), 1);
        const QVariantMap r = placed.first().first().toMap();
        QVERIFY(!r.value("ok").toBool());
        QVERIFY(r.value("rolledBack").toBool());
        QVERIFY(!r.value("projectKept").toBool());
        QCOMPARE(r.value("unplaced").toList().size(), 3);
        QVERIFY(r.value("error").toString().contains(QStringLiteral("zurückgenommen")));
        QCOMPARE(rig.sessions.count(), 0);
        QVERIFY(rig.store.hierarchy().projects().isEmpty());
        QVERIFY(!rig.store.hierarchy().hasMemberships());
        QCOMPARE(rig.store.expectedStartBriefs(), 0);
        QTest::qWait(80);
        QCOMPARE(placed.count(), 1);         // genau einmal
    }

    /// QTMUX-213: Projekt und Rollensatz als erster Aufbau schalten „durchsetzen“ ein. Scheitert das
    /// Anlegen oder nimmt sich der Rollensatz zurück, steht die Stufe wie vorher.
    void theFirstProjectEnforces()
    {
        const auto level = [] { return QSettings().value(QLatin1String(roleaudit::kSettingKey)).toString(); };
        {
            Rig rig;
            rig.store.setSwitchableForTest(true);
            rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000091"), "/w/alpha", "Team");
            rig.setup.setSessions(&rig.sessions);
            QTRY_VERIFY(rig.setup.hasProposals());
            QCOMPARE(level(), QString());
            QCOMPARE(rig.setup.acceptProposal("group:Team", {}, {}), QString());
            QCOMPARE(level(), QStringLiteral("enforce"));
            QCOMPARE(rig.store.checkMode(), roleaudit::Mode::Enforce);
        }
        QSettings().clear();
        Rig rig;
        rig.store.setSwitchableForTest(true);
        rig.setup.m_placementTimeoutMs = 50;
        rig.setup.setSessions(&rig.sessions);
        const QString print = rig.setup.planRoleSet("/w/alpha").value("fingerprint").toString();
        rig.failCreateAt = 2;
        QVERIFY(!rig.setup.executeRoleSet("/w/alpha", print).value("ok").toBool());
        QVERIFY(!QSettings().contains(QLatin1String(roleaudit::kSettingKey)));
        rig.failCreateAt = -1;
        QSignalSpy placed(&rig.setup, &RoleSetup::roleSetPlaced);
        QVERIFY(rig.setup.executeRoleSet("/w/alpha", print).value("ok").toBool());
        QCOMPARE(level(), QStringLiteral("enforce"));
        QTRY_COMPARE(placed.count(), 1);      // keine Fenster: zurückgenommen
        QVERIFY(placed.first().first().toMap().value("rolledBack").toBool());
        QVERIFY(rig.store.hierarchy().projects().isEmpty());
        QVERIFY(!QSettings().contains(QLatin1String(roleaudit::kSettingKey)));
        QCOMPARE(rig.store.checkMode(), roleaudit::Mode::Log);
    }

    /// Z3: Ein Projekt, das der Lauf nicht angelegt hat, bleibt; ebenso eines, in das inzwischen
    /// jemand anderes gekommen ist, und die Sitzung, die der Mensch hineingetan hat.
    void roleSetTimeoutKeepsWhatTheRunDidNotCreate()
    {
        {
            Rig rig;
            rig.setup.m_placementTimeoutMs = 50;
            rig.setup.setSessions(&rig.sessions);
            QCOMPARE(rig.setup.proposalForDirectory("/w/alpha").value("error").toString(), QString());
            QCOMPARE(rig.setup.acceptProposal("root:/w/alpha", "Alpha", "AL"), QString());
            const QVariantMap plan = rig.setup.planRoleSet("/w/alpha");
            QVERIFY(plan.value("projectExists").toBool());
            QSignalSpy placed(&rig.setup, &RoleSetup::roleSetPlaced);
            QVERIFY(rig.setup.executeRoleSet("/w/alpha", plan.value("fingerprint").toString()).value("ok").toBool());
            QTRY_COMPARE(placed.count(), 1);
            QVERIFY(placed.first().first().toMap().value("rolledBack").toBool());
            QCOMPARE(rig.store.hierarchy().projects().size(), 1);   // war schon da
            QVERIFY(!rig.store.hierarchy().hasMemberships());
            QCOMPARE(rig.sessions.count(), 0);
        }
        {
            Rig rig;
            rig.setup.m_placementTimeoutMs = 80;
            rig.setup.setSessions(&rig.sessions);
            const QVariantMap plan = rig.setup.planRoleSet("/w/alpha");
            QSignalSpy placed(&rig.setup, &RoleSetup::roleSetPlaced);
            const QVariantMap res = rig.setup.executeRoleSet("/w/alpha", plan.value("fingerprint").toString());
            QVERIFY(res.value("ok").toBool());
            const QString pid = res.value("projectId").toString();
            // Währenddessen ordnet der Mensch eine eigene Sitzung dem neuen Projekt zu.
            const QString mine = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000031"), "/w/alpha", {});
            hierarchy::Hierarchy h = rig.store.hierarchy();
            QVERIFY(h.setMembership({mine, {NodeKind::Project, pid}, Role::Worker, {}}));
            rig.store.replace(h);
            QTRY_COMPARE(placed.count(), 1);
            const QVariantMap r = placed.first().first().toMap();
            // Z6: Das Projekt blieb, also ist nicht alles zurückgenommen, und der Satz nennt es.
            QVERIFY(!r.value("rolledBack").toBool());
            QCOMPARE(r.value("remaining").toList().size(), 1);
            QCOMPARE(r.value("remaining").toList().first().toMap().value("kind").toString(), QStringLiteral("project"));
            QVERIFY(r.value("error").toString().contains(QStringLiteral("nur zum Teil")));
            QVERIFY(r.value("projectKept").toBool());
            QVERIFY(rig.store.hierarchy().project(pid));
            QCOMPARE(rig.store.hierarchy().sessionsOf({NodeKind::Project, pid}), QStringList{mine});
            QCOMPARE(rig.sessions.count(), 1);   // nur die des Menschen
        }
    }

    /// Z6 (a): Schließt der Mensch eine Sitzung des Satzes, bevor sie ein Fenster hat, ist das kein
    /// Zeitablauf: Der Rest bleibt, samt Projekt, und das Ergebnis nennt sie.
    void closedByTheHumanIsNoTimeout_data()
    {
        QTest::addColumn<int>("closeCount");
        QTest::newRow("eine") << 1;
        QTest::newRow("alle") << 3;
    }
    void closedByTheHumanIsNoTimeout()
    {
        QFETCH(int, closeCount);
        Rig rig;
        rig.setup.m_placementTimeoutMs = 150;
        rig.setup.setSessions(&rig.sessions);
        const QVariantMap plan = rig.setup.planRoleSet("/w/alpha");
        QSignalSpy placed(&rig.setup, &RoleSetup::roleSetPlaced);
        const QVariantMap res = rig.setup.executeRoleSet("/w/alpha", plan.value("fingerprint").toString());
        QVERIFY(res.value("ok").toBool());
        QList<int> ids;
        for (const QVariant &v : res.value("sessions").toList()) ids << v.toMap().value("id").toInt();
        QTest::qWait(10);   // der erste Blick nach der Rückkehr ist vorbei
        // Der Mensch schließt; die übrigen bekommen ihr Fenster wie in der App.
        for (int i = 0; i < closeCount; ++i) rig.sessions.closeSession(rig.sessions.rowForId(ids.at(i)));
        for (int i = closeCount; i < ids.size(); ++i) {
            const int wrow = rig.windows.createWindow();
            rig.sessions.sessionById(ids.at(i))->setWindowId(static_cast<Window *>(rig.windows.windowAt(wrow))->id());
        }
        QTRY_COMPARE(placed.count(), 1);
        const QVariantMap r = placed.first().first().toMap();
        QVERIFY(r.value("ok").toBool());
        QCOMPARE(r.value("closed").toList().size(), closeCount);
        QCOMPARE(r.value("closed").toList().first().toInt(), ids.first());
        QVERIFY(r.value("unplaced").toList().isEmpty());
        QTest::qWait(200);   // über die Frist hinaus: nichts wird nachträglich zurückgenommen
        QCOMPARE(placed.count(), 1);
        QCOMPARE(rig.sessions.count(), 3 - closeCount);
        QVERIFY(rig.store.hierarchy().project(res.value("projectId").toString()));
    }

    /// Z6 (a): Eine geschlossen, eine ohne Fenster: Der Zeitablauf gilt der zweiten, und das Ergebnis
    /// hält beides auseinander.
    void closedAndUnplacedAreToldApart()
    {
        Rig rig;
        rig.setup.m_placementTimeoutMs = 60;
        rig.setup.setSessions(&rig.sessions);
        const QVariantMap plan = rig.setup.planRoleSet("/w/alpha");
        QSignalSpy placed(&rig.setup, &RoleSetup::roleSetPlaced);
        const QVariantMap res = rig.setup.executeRoleSet("/w/alpha", plan.value("fingerprint").toString());
        const int first = res.value("sessions").toList().first().toMap().value("id").toInt();
        rig.sessions.closeSession(rig.sessions.rowForId(first));
        QTRY_COMPARE(placed.count(), 1);
        const QVariantMap r = placed.first().first().toMap();
        QVERIFY(!r.value("ok").toBool());
        QCOMPARE(r.value("closed").toList(), QVariantList{first});
        QCOMPARE(r.value("unplaced").toList().size(), 2);
        QVERIFY(r.value("rolledBack").toBool());
        QVERIFY(r.value("remaining").toList().isEmpty());
        QCOMPARE(rig.sessions.count(), 0);
    }

    /// Z6 (b): Gemeldet wird, was wirklich geschah. Eine Sitzung, die sich nicht schließen lässt,
    /// behält ihren Platz und wird samt Projekt genannt; ein gescheitertes Schreiben auch. Danach
    /// geht ein neuer Lauf.
    void rollbackReportsWhatRemained()
    {
        Rig rig;
        rig.setup.m_placementTimeoutMs = 50;
        rig.setup.setSessions(&rig.sessions);
        QSignalSpy placed(&rig.setup, &RoleSetup::roleSetPlaced);
        const auto run = [&] {
            const QVariantMap plan = rig.setup.planRoleSet("/w/alpha");
            return rig.setup.executeRoleSet("/w/alpha", plan.value("fingerprint").toString(), "Alpha", "AL", "Neu");
        };
        QVariantMap res = run();
        QVERIFY2(res.value("ok").toBool(), qPrintable(res.value("error").toString()));
        const int stubborn = res.value("sessions").toList().first().toMap().value("id").toInt();
        const QString uid = rig.sessions.sessionById(stubborn)->uid();
        rig.setup.m_closeForTest = [&](int row) {
            if (row != rig.sessions.rowForId(stubborn)) rig.sessions.closeSession(row);
        };
        QTRY_COMPARE(placed.count(), 1);
        QVariantMap r = placed.last().first().toMap();
        QVERIFY(!r.value("rolledBack").toBool());
        QVERIFY(r.value("saved").toBool());
        QStringList kinds;
        for (const QVariant &v : r.value("remaining").toList()) kinds << v.toMap().value("kind").toString();
        QCOMPARE(kinds, (QStringList{"session", "project", "family"}));
        const QString text = r.value("error").toString();
        QStringList undone;
        for (const QVariant &v : r.value("undone").toList()) undone << v.toMap().value("name").toString();
        QCOMPARE(undone, (QStringList{QStringLiteral("Sitzung „AL Reviewer“"), QStringLiteral("Sitzung „AL Tester“")}));
        QVERIFY2(text.contains(QStringLiteral("Sitzung „AL Coordinator“")) && !text.contains(uid) && text.contains(QStringLiteral("„Alpha“"))
                     && text.contains(QStringLiteral("„Neu“")), qPrintable(text));
        QVERIFY(!text.contains(QStringLiteral("wurde zurückgenommen")));
        QCOMPARE(rig.sessions.count(), 1);
        QVERIFY(rig.store.hierarchy().membershipOf(uid));   // nicht ohne Rolle weiterlaufen

        // Aufräumen, dann ein Lauf, dessen Rücknahme sich nicht speichern lässt.
        rig.setup.m_closeForTest = nullptr;
        rig.sessions.closeSession(rig.sessions.rowForId(stubborn));
        rig.store.replace({});
        res = run();
        QVERIFY(res.value("ok").toBool());
        rig.store.setWriterForTest([](const QString &, const QByteArray &, QString *why) {
            if (why) *why = QStringLiteral("Platte voll");
            return false;
        });
        QTRY_COMPARE(placed.count(), 2);
        r = placed.last().first().toMap();
        QVERIFY(!r.value("saved").toBool());
        QVERIFY(!r.value("rolledBack").toBool());
        QVERIFY(r.value("remaining").toList().isEmpty());
        QVERIFY(r.value("error").toString().contains(QStringLiteral("nicht speichern")));
        QCOMPARE(rig.sessions.count(), 0);

        // Danach ist alles bedienbar.
        rig.store.setWriterForTest(nullptr);
        QVERIFY(run().value("ok").toBool());
        QTRY_COMPARE(placed.count(), 3);
        QVERIFY(placed.last().first().toMap().value("rolledBack").toBool());
    }

    /// H7: Scheitert der Lauf mitten im Anlegen und lässt sich dabei eine Sitzung nicht schließen, läuft
    /// sie nicht ohne Rolle weiter, und das Ergebnis nennt sie mit denselben Feldern wie nach Z6.
    void failureHalfwayReportsWhatRemained_data()
    {
        QTest::addColumn<bool>("wrongUid");
        QTest::newRow("Anlegen scheitert") << false;
        QTest::newRow("fremde Kennung") << true;
    }
    void failureHalfwayReportsWhatRemained()
    {
        QFETCH(bool, wrongUid);
        Rig rig;
        rig.setup.setSessions(&rig.sessions);
        const auto run = [&] {
            rig.creates = 0;
            return rig.setup.executeRoleSet("/w/alpha", rig.setup.planRoleSet("/w/alpha").value("fingerprint").toString(),
                                            "Alpha", "AL", "Neu");
        };
        if (wrongUid) rig.wrongUidAt2 = true;
        else rig.failCreateAt = 3;
        // Alles schließbar: sauber zurück, mit Auskunft.
        QVariantMap r = run();
        QVERIFY(!r.value("ok").toBool() && r.value("rolledBack").toBool() && r.value("saved").toBool());
        QCOMPARE(r.value("undone").toList().size(), 2);
        QVERIFY(r.value("error").toString().endsWith(QStringLiteral("Der Rollensatz wurde zurückgenommen.")));   // M3
        QCOMPARE(r.value("onDisk").toString(), QStringLiteral("before"));
        QVERIFY(r.value("remaining").toList().isEmpty());
        QCOMPARE(rig.sessions.count(), 0);
        QVERIFY(rig.store.hierarchy().projects().isEmpty());

        // Die zweite Sitzung (Reviewer) lässt sich nicht schließen.
        int stubborn = -1;
        rig.setup.m_closeForTest = [&](int row) {
            const int id = static_cast<Session *>(rig.sessions.sessionAt(row))->id();
            if (stubborn < 0 && rig.sessions.count() == 1) stubborn = id;
            if (id != stubborn) rig.sessions.closeSession(row);
        };
        r = run();
        QVERIFY(stubborn > 0);
        QVERIFY(!r.value("ok").toBool() && !r.value("rolledBack").toBool());
        QStringList undone, kinds;
        for (const QVariant &v : r.value("undone").toList()) undone << v.toMap().value("name").toString();
        for (const QVariant &v : r.value("remaining").toList()) kinds << v.toMap().value("kind").toString();
        QCOMPARE(undone, (QStringList{QStringLiteral("Sitzung „AL Coordinator“")}));
        QCOMPARE(kinds, (QStringList{"session", "project", "family"}));
        QVERIFY2(r.value("error").toString().contains(QStringLiteral("AL Reviewer")), qPrintable(r.value("error").toString()));
        QCOMPARE(rig.sessions.count(), 1);
        const auto m = rig.store.hierarchy().membershipOf(rig.sessions.sessionById(stubborn)->uid());
        QVERIFY(m);
        QCOMPARE(m->role, Role::Reviewer);
        QCOMPARE(rig.store.hierarchy().sessionsOf(m->node).size(), 1);
    }

    /// M2: Scheitert das Speichern und bleibt dabei eine Sitzung offen, steht im Aufbau von Anfang an
    /// nur, was bleibt, und der Satz sagt, dass auf der Platte der Stand von vorher liegt.
    void unsavedRunWithAStubbornSession()
    {
        Rig rig;
        rig.setup.setSessions(&rig.sessions);
        rig.store.setWriterForTest([](const QString &, const QByteArray &, QString *why) {
            if (why) *why = QStringLiteral("Platte voll");
            return false;
        });
        int stubborn = -1;
        rig.setup.m_closeForTest = [&](int row) {
            const int id = static_cast<Session *>(rig.sessions.sessionAt(row))->id();
            if (stubborn < 0) stubborn = id;
            if (id != stubborn) rig.sessions.closeSession(row);
        };
        int most = 0;
        connect(&rig.store, &HierarchyStore::changed, this, [&] {
            for (const auto &p : rig.store.hierarchy().projects())
                most = std::max(most, int(rig.store.hierarchy().sessionsOf(hierarchy::NodeRef{hierarchy::NodeKind::Project, p.id}).size()));
        });
        const QVariantMap r = rig.setup.executeRoleSet(
            "/w/alpha", rig.setup.planRoleSet("/w/alpha").value("fingerprint").toString(), "Alpha", "AL", {});
        QVERIFY(!r.value("ok").toBool() && !r.value("saved").toBool() && !r.value("rolledBack").toBool());
        QCOMPARE(r.value("onDisk").toString(), QStringLiteral("before"));
        const QString text = r.value("error").toString();
        QVERIFY2(text.contains(QStringLiteral("Stand von vorher")) && !text.contains(QStringLiteral("alte Stand")), qPrintable(text));
        QCOMPARE(most, 1);   // nie der ganze Satz, auch nicht zwischendurch
        QVERIFY(rig.store.hierarchy().membershipOf(rig.sessions.sessionById(stubborn)->uid()));
        QVERIFY(!QFile::exists(rig.store.filePath()));
    }

    /// M3: Angenommen wird, was der zuletzt gelieferte Vorschlag zeigte: „Anderes Verzeichnis“ für eine
    /// Wurzel, die schon vorgeschlagen ist, kennt auch die Sitzung, die seither dazukam.
    void acceptsWhatWasShownLast()
    {
        Rig rig;
        const QString a = QStringLiteral("a0000000-0000-4000-8000-000000000081"), b = QStringLiteral("a0000000-0000-4000-8000-000000000082");
        rig.addSession(a, "/w/alpha", {});
        rig.setup.setSessions(&rig.sessions);
        QTRY_COMPARE(rig.setup.proposals().size(), 1);
        rig.setup.m_refreshDelayMs = 600000;   // ab jetzt zählt er nicht von selbst
        QCoreApplication::processEvents();
        rig.addSession(b, "/w/alpha", {});
        const QVariantMap shown = rig.setup.proposalForDirectory("/w/alpha");
        QCOMPARE(shown.value("sessions").toList().size(), 2);
        QCOMPARE(shown.value("key"), rig.setup.m_proposals.first().repoRoots.isEmpty() ? QVariant() : QVariant(RoleSetup::keyOf(rig.setup.m_proposals.first())));
        QCOMPARE(rig.setup.acceptProposal(shown.value("key").toString(), {}, {}, {}, {}, QStringList{a, b}), QString());
        QVERIFY(rig.store.hierarchy().membershipOf(a) && rig.store.hierarchy().membershipOf(b));
    }

    /// M4: „Gespeichert“ meldet die Vorlage nur, wenn die Einstellungen sie angenommen haben.
    void templateIsSavedOrRefused()
    {
        Rig rig;
        const QString before = rig.setup.roleSetTemplate();
        QJsonObject o = QJsonDocument::fromJson(before.toUtf8()).object();
        QJsonArray e = o.value("slots").toArray();
        e.removeLast();
        o.insert("slots", e);
        const QString other = QString::fromUtf8(QJsonDocument(o).toJson());
        QSignalSpy changed(&rig.setup, &RoleSetup::roleSetTemplateChanged);
        rig.setup.m_settingsFailForTest = true;
        QCOMPARE(rig.setup.setRoleSetTemplate(other), QStringLiteral("Die Vorlage ließ sich nicht speichern."));
        QCOMPARE(rig.setup.roleSetTemplate(), before);
        QCOMPARE(changed.count(), 0);
        rig.setup.m_settingsFailForTest = false;
        QCOMPARE(rig.setup.setRoleSetTemplate(other), QString());
        QVERIFY(rig.setup.roleSetTemplate() != before);
        rig.setup.resetRoleSetTemplate();
    }

    /// J8: Ein Netzpfad wird beim Planen nur genannt; geprüft wird er, wenn der Mensch anlegt.
    void networkPathIsCheckedOnlyWhenCreating()
    {
        Rig rig;
        int looks = 0;
        bool there = false;
        rig.setup.m_envForTest = [&] {
            roleset::Environment e = fakeEnv();
            e.isDirectory = [&](const QString &d) { ++looks; return there && d == QLatin1String("//server/share/Neu"); };
            return e;
        };
        rig.setup.setSessions(&rig.sessions);
        const QVariantMap p = rig.setup.planRoleSet("//server/share/Neu");
        QCOMPARE(p.value("dirUnchecked").toBool(), true);
        QCOMPARE(p.value("dirNote").toString(), QStringLiteral("Netzpfad, wird erst beim Anlegen geprüft."));
        QCOMPARE(p.value("executable").toBool(), true);
        QCOMPARE(looks, 0);
        const QString print = p.value("fingerprint").toString();
        const QVariantMap no = rig.setup.executeRoleSet("//server/share/Neu", print, "Neu", "NE", {});
        QCOMPARE(no.value("ok").toBool(), false);
        QCOMPARE(no.value("error").toString(), QStringLiteral("Dieses Verzeichnis gibt es nicht."));
        QCOMPARE(looks, 1);
        QCOMPARE(rig.sessions.count(), 0);
        QVERIFY(rig.store.hierarchy().projects().isEmpty());
        there = true;
        QVERIFY(rig.setup.executeRoleSet("//server/share/Neu", print, "Neu", "NE", {}).value("ok").toBool());
        const QVariantMap local = rig.setup.planRoleSet("/w/alpha");
        QVERIFY(!local.value("dirUnchecked").toBool() && local.value("dirNote").toString().isEmpty());
    }

    /// J4: „Gelungen“ heißt gespeichert, beim Übernehmen eines Vorschlags und beim Rollensatz.
    void nothingIsDoneThatIsNotSaved()
    {
        Rig rig;
        rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000071"), "/w/alpha", "Team");
        rig.setup.setSessions(&rig.sessions);
        QTRY_VERIFY(rig.setup.hasProposals());
        QSignalSpy changed(&rig.store, &HierarchyStore::changed);
        rig.store.setWriterForTest([](const QString &, const QByteArray &, QString *why) {
            if (why) *why = QStringLiteral("Platte voll");
            return false;
        });
        QVERIFY(rig.setup.acceptProposal("group:Team", {}, {}).contains("Platte voll"));
        const QString print = rig.setup.planRoleSet("/w/alpha").value("fingerprint").toString();
        const QVariantMap r = rig.setup.executeRoleSet("/w/alpha", print, "Alpha", "AL", "Neu");
        QVERIFY(!r.value("ok").toBool());
        QVERIFY(r.value("error").toString().contains("Platte voll"));
        QCOMPARE(r.value("rolledBack").toBool(), true);
        QCOMPARE(r.value("undone").toList().size(), 3);
        QVERIFY(r.value("remaining").toList().isEmpty());
        QCOMPARE(rig.sessions.count(), 1);
        QCOMPARE(rig.store.expectedStartBriefs(), 0);
        QVERIFY(rig.store.hierarchy().projects().isEmpty() && rig.store.hierarchy().families().isEmpty());
        QCOMPARE(changed.count(), 0);
        QVERIFY(rig.setup.hasProposals());   // der Vorschlag ist noch da
        rig.store.setWriterForTest(nullptr);
        QCOMPARE(rig.setup.acceptProposal("group:Team", {}, {}), QString());
        HierarchyStore again(rig.store.filePath());
        again.load();
        QCOMPARE(again.hierarchy(), rig.store.hierarchy());
    }

    void projectNamesWithoutControlCharacters()
    {
        Rig rig;
        rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000061"), "/w/alpha", "Team");
        rig.setup.setSessions(&rig.sessions);
        QTRY_VERIFY(rig.setup.hasProposals());
        QVERIFY(!rig.setup.acceptProposal("group:Team", "a\nb", {}).isEmpty());
        QVERIFY(!rig.setup.acceptProposal("group:Team", "ab", "\u202e").isEmpty());
        QVERIFY(rig.store.hierarchy().projects().isEmpty());
        const QString print = rig.setup.planRoleSet("/w/alpha").value("fingerprint").toString();
        QVERIFY(!rig.setup.executeRoleSet("/w/alpha", print, "a\nb").value("ok").toBool());
        QCOMPARE(rig.sessions.count(), 1);
    }

    /// Keine Meldung nennt dem Menschen eine Kennung: Eine Sitzung, die zwischen Anzeige und
    /// Übernehmen geschlossen wurde, erscheint mit dem Titel, den sie im Vorschlag hatte.
    void messagesNameTitlesNotIds()
    {
        Rig rig;
        rig.setup.m_infosForTest = nullptr;
        const QString a = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000051"), {}, "Team");
        rig.sessions.sessions().last()->setTitle(QStringLiteral("Werkbank"));
        rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000052"), {}, "Team");
        const QString other = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000053"), {}, {});
        rig.sessions.sessions().last()->setTitle(QStringLiteral("Fremde"));
        rig.setup.setSessions(&rig.sessions);
        QTRY_VERIFY(rig.setup.hasProposals());
        const auto accept = [&](const QString &uid) {
            return rig.setup.acceptProposal("group:Team", {}, {}, {}, {}, QStringList{uid});
        };
        QString why = accept(other);
        QVERIFY2(why.contains(QStringLiteral("„Fremde“")) && !why.contains(other), qPrintable(why));
        rig.sessions.closeSession(0);
        why = accept(a);
        QVERIFY2(why.contains(QStringLiteral("„Werkbank“")) && why.contains(QStringLiteral("läuft nicht mehr"))
                     && !why.contains(a), qPrintable(why));
    }

    /// Stufe 5: Rollensatz mit Familie. Freiwillig; ein bekannter Name nimmt die vorhandene, ein
    /// neuer legt sie an, und eine Rücknahme entfernt auch die neu angelegte.
    void roleSetWithFamily()
    {
        Rig rig;
        rig.setup.m_placementTimeoutMs = 50;
        rig.setup.setSessions(&rig.sessions);
        QVERIFY(rig.store.upsertFamily({"F1", "Werkzeuge"}));
        QVERIFY(rig.store.upsertFamily({"F2", "andere"}));
        QCOMPARE(rig.setup.familyNames(), (QStringList{"andere", "Werkzeuge"}));
        QVariantMap plan = rig.setup.planRoleSet("/w/alpha");
        QCOMPARE(plan.value("family").toString(), QString());
        const QString print = plan.value("fingerprint").toString();

        // Neue Familie, dann Zeitablauf: beides wieder fort.
        QSignalSpy placed(&rig.setup, &RoleSetup::roleSetPlaced);
        QVariantMap res = rig.setup.executeRoleSet("/w/alpha", print, "Alpha", "AL", " Neu ");
        QVERIFY2(res.value("ok").toBool(), qPrintable(res.value("error").toString()));
        const QString neu = rig.store.hierarchy().project(res.value("projectId").toString())->familyId;
        QCOMPARE(rig.store.hierarchy().family(neu)->name, QStringLiteral("Neu"));
        QTRY_COMPARE(placed.count(), 1);
        QCOMPARE(rig.store.hierarchy().families().size(), 2);
        QVERIFY(rig.store.hierarchy().projects().isEmpty());

        // Vorhandene Familie: keine zweite, und sie überlebt die Rücknahme.
        res = rig.setup.executeRoleSet("/w/alpha", print, "Alpha", "AL", "werkzeuge");
        QVERIFY(res.value("ok").toBool());
        const QString pid = res.value("projectId").toString();
        QCOMPARE(rig.store.hierarchy().project(pid)->familyId, QStringLiteral("F1"));
        QTRY_COMPARE(placed.count(), 2);
        QCOMPARE(rig.store.hierarchy().families().size(), 2);

        // Vorhandenes Projekt: Der Plan nennt seine Familie, eine andere lehnt ab.
        QCOMPARE(rig.setup.proposalForDirectory("/w/alpha").value("error").toString(), QString());
        QCOMPARE(rig.setup.acceptProposal("root:/w/alpha", "Alpha", "AL", "WERKZEUGE"), QString());
        QCOMPARE(rig.store.hierarchy().families().size(), 2);
        plan = rig.setup.planRoleSet("/w/alpha");
        QCOMPARE(plan.value("family").toString(), QStringLiteral("Werkzeuge"));
        const QString print2 = plan.value("fingerprint").toString();
        const int before = rig.sessions.count();
        QVERIFY(!rig.setup.executeRoleSet("/w/alpha", print2, {}, {}, "andere").value("ok").toBool());
        QCOMPARE(rig.sessions.count(), before);
        QVERIFY(rig.setup.executeRoleSet("/w/alpha", print2, {}, {}, "werkzeuge").value("ok").toBool());
    }

    /// Z4: Die Test-Naht wirkt nur mit gesetztem Profil.
    void failAtSeamOnlyWithProfile()
    {
        // Räumt die Umgebung auch, wenn ein Vergleich vorzeitig zurückkehrt (sonst träfe die
        // Naht die folgenden Tests).
        struct EnvGuard {
            QByteArray profile = qgetenv("QTMUX_PROFILE");
            bool had = qEnvironmentVariableIsSet("QTMUX_PROFILE");
            ~EnvGuard()
            {
                qunsetenv("QTMUX_ROLESET_FAIL_AT");
                if (had) qputenv("QTMUX_PROFILE", profile); else qunsetenv("QTMUX_PROFILE");
            }
        } guard;
        qputenv("QTMUX_ROLESET_FAIL_AT", "2");
        {
            qunsetenv("QTMUX_PROFILE");
            Rig rig;
            rig.setup.setSessions(&rig.sessions);
            const QVariantMap plan = rig.setup.planRoleSet("/w/alpha");
            QVERIFY(rig.setup.executeRoleSet("/w/alpha", plan.value("fingerprint").toString()).value("ok").toBool());
            QCOMPARE(rig.sessions.count(), 3);
        }
        {
            qputenv("QTMUX_PROFILE", "   ");   // leer gesetzt zählt als kein Profil
            Rig rig;
            rig.setup.setSessions(&rig.sessions);
            const QVariantMap plan = rig.setup.planRoleSet("/w/alpha");
            QVERIFY(rig.setup.executeRoleSet("/w/alpha", plan.value("fingerprint").toString()).value("ok").toBool());
        }
        {
            qputenv("QTMUX_PROFILE", "rollen-test");
            Rig rig;
            rig.setup.setSessions(&rig.sessions);
            const QVariantMap plan = rig.setup.planRoleSet("/w/alpha");
            const QVariantMap res = rig.setup.executeRoleSet("/w/alpha", plan.value("fingerprint").toString());
            QVERIFY(!res.value("ok").toBool());
            QVERIFY(res.value("error").toString().contains(QStringLiteral("Zeile 2")));
            QCOMPARE(rig.creates, 2);             // an Zeile 2, nach dem Anlegen
            QCOMPARE(rig.sessions.count(), 0);
            QVERIFY(rig.store.hierarchy().projects().isEmpty());
            QCOMPARE(rig.store.expectedStartBriefs(), 0);
        }
    }

    /// Z1: Auswahl beim Annehmen; was nicht zum Vorschlag gehört, lehnt ab.
    void acceptTakesASelection()
    {
        Rig rig;
        const QString a = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000021"), "/w/alpha", "Team");
        const QString b = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000022"), "/w/alpha", "Team");
        rig.setup.setSessions(&rig.sessions);
        QTRY_VERIFY(rig.setup.hasProposals());
        const auto refuse = [&](const QVariant &dirs, const QVariant &sessions, const char *part) {
            const QString why = rig.setup.acceptProposal("group:Team", {}, {}, {}, dirs, sessions);
            QVERIFY2(why.contains(QString::fromUtf8(part)), qPrintable(why));
            QVERIFY(rig.store.hierarchy().projects().isEmpty());
        };
        refuse(QStringList{"/w/fremd"}, {}, "„/w/fremd“ gehört nicht zu diesem Vorschlag");
        refuse({}, QStringList{QStringLiteral("x-nicht-dabei")}, "Eine ausgewählte Sitzung gehört nicht zu diesem Vorschlag");
        // Eine ausgewählte, die inzwischen nicht mehr läuft.
        rig.infos.removeLast();
        refuse({}, QStringList{b}, "läuft nicht mehr");
        rig.infos << proposal::SessionInfo{b, "/w/alpha", "Team"};

        QCOMPARE(rig.setup.acceptProposal("group:Team", {}, {}, {}, QVariantList{}, QVariantList{QVariant(a)}), QString());
        const auto &h = rig.store.hierarchy();
        QCOMPARE(h.projects().size(), 1);
        QVERIFY(h.projects().first().dirs.isEmpty());   // leere Liste = kein Verzeichnis
        QVERIFY(h.membershipOf(a).has_value());
        QVERIFY(!h.membershipOf(b).has_value());
    }

    /// Z2: Vorschlag aus einem beliebigen Verzeichnis.
    void proposalForAnyDirectory()
    {
        Rig rig;
        const QString a = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000041"), "/w/alpha/src", {});
        rig.setup.setSessions(&rig.sessions);
        QTRY_VERIFY(rig.setup.hasProposals());
        rig.setup.rejectProposal("root:/w/alpha");   // abgelehnt: kommt trotzdem auf Anfrage
        QVERIFY(!rig.setup.hasProposals());

        const QVariantMap git = rig.setup.proposalForDirectory("/w/alpha/src/tief");
        QCOMPARE(git.value("error").toString(), QString());
        QCOMPARE(git.value("key").toString(), QStringLiteral("root:/w/alpha"));
        QCOMPARE(git.value("dirs").toList().size(), 1);
        QCOMPARE(git.value("dirs").toList().first().toMap().value("path").toString(), QStringLiteral("/w/alpha"));
        QCOMPARE(git.value("sessions").toList().size(), 1);
        QCOMPARE(git.value("sessions").toList().first().toMap().value("uid").toString(), a);

        const QVariantMap plain = rig.setup.proposalForDirectory("/w/plain");
        QCOMPARE(plain.value("error").toString(), QString());
        QCOMPARE(plain.value("key").toString(), QStringLiteral("dir:/w/plain"));
        QCOMPARE(plain.value("name").toString(), QStringLiteral("plain"));
        QVERIFY(plain.value("sessions").toList().isEmpty());   // nichts offen dort
        QCOMPARE(rig.setup.acceptProposal("dir:/w/plain", {}, {}), QString());
        QCOMPARE(rig.store.hierarchy().projects().size(), 1);
        QCOMPARE(rig.store.hierarchy().projects().first().dirs.first().path, QStringLiteral("/w/plain"));

        const QVariantMap inside = rig.setup.proposalForDirectory("/w/plain/unter");
        QVERIFY(inside.value("error").toString().contains(QStringLiteral("„plain“")));
        QCOMPARE(inside.value("projectName").toString(), QStringLiteral("plain"));
        QVERIFY(!inside.value("projectId").toString().isEmpty());
        QVERIFY(!rig.setup.proposalForDirectory("/gibt/es/nicht").value("error").toString().isEmpty());
        QVERIFY(!rig.setup.proposalForDirectory({}).value("error").toString().isEmpty());

        // Angenommen über dieselbe acceptProposal; danach gehört das Repository dazu.
        QCOMPARE(rig.setup.acceptProposal("root:/w/alpha", "Alpha", "AL"), QString());
        QVERIFY(rig.store.hierarchy().membershipOf(a).has_value());
        QVERIFY(rig.setup.proposalForDirectory("/w/alpha").value("error").toString().contains(QStringLiteral("„Alpha“")));
    }

    /// Z2, Kern: Heimat und Wurzel nie; ein Repository, dessen ANDERER Worktree schon in einem
    /// Projekt liegt, gehört dazu (nicht nur das Verzeichnis selbst).
    void forDirectoryCore()
    {
        using R = proposal::DirectoryProposal::Refusal;
        proposal::GitSource g = fakeEnv().git;
        g.locate = [](const QString &dir) {
            gitrepo::Location l;
            const QString d = hierarchy::lexicalNormalizer(dir);
            if (!hierarchy::pathIsInside(d, "/w/beta") && !hierarchy::pathIsInside(d, "/w/beta-wt")) return l;
            l.valid = true;
            l.mainRoot = QStringLiteral("/w/beta");
            l.workTreeRoot = hierarchy::pathIsInside(d, "/w/beta-wt") ? QStringLiteral("/w/beta-wt") : l.mainRoot;
            return l;
        };
        g.workTrees = [](const gitrepo::Location &) {
            gitrepo::WorkTreeList out;
            out.trees.append({QStringLiteral("/w/beta"), gitrepo::TreeKind::Main, true});
            out.trees.append({QStringLiteral("/w/beta-wt"), gitrepo::TreeKind::Linked, true});
            return out;
        };
        hierarchy::Hierarchy h;
        QCOMPARE(proposal::forDirectory("/home/u", {}, h, g).refusal, R::HomeOrRoot);
        QCOMPARE(proposal::forDirectory("/", {}, h, g).refusal, R::HomeOrRoot);
        QCOMPARE(proposal::forDirectory("  ", {}, h, g).refusal, R::NoDirectory);
        const proposal::DirectoryProposal free = proposal::forDirectory("/w/beta-wt/x", {}, h, g);
        QCOMPARE(free.refusal, R::None);
        QCOMPARE(free.proposal.dirs.size(), 2);
        QCOMPARE(free.proposal.name, QStringLiteral("beta"));
        hierarchy::Project pr;
        pr.id = QStringLiteral("P");
        pr.name = QStringLiteral("Beta");
        pr.dirs = {hierarchy::ProjectDir{QStringLiteral("/w/beta"), hierarchy::DirKind::GitRoot}};
        QVERIFY(h.upsertProject(pr));
        const proposal::DirectoryProposal taken = proposal::forDirectory("/w/beta-wt", {}, h, g);
        QCOMPARE(taken.refusal, R::InProject);
        QCOMPARE(taken.projectId, QStringLiteral("P"));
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

    /// Z5: Am echten Modell, ohne Attrappe: Die Gruppe kommt vom Fenster (wie Oberfläche und
    /// `set_window_group` sie setzen); eine nur an der Sitzung gesetzte Gruppe ist keine Quelle.
    void groupsComeFromTheWindow()
    {
        Rig rig;
        rig.setup.m_infosForTest = nullptr;   // der echte Weg
        rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000021"), {}, "Alpha");
        rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000022"), {}, "Alpha");
        rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000023"), {}, "Beta");
        // Bestand von vorher: Gruppe nur an der Sitzung, ihr Fenster ohne Gruppe.
        const QString old = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-000000000024"), {}, {});
        rig.sessions.setSessionGroup(rig.sessions.rowForId(rig.sessions.sessions().last()->id()), "Gamma");
        rig.setup.setSessions(&rig.sessions);
        QTRY_VERIFY(rig.setup.hasProposals());
        QStringList keys;
        for (const QVariant &v : rig.setup.proposals()) keys << v.toMap().value("key").toString();
        keys.sort();
        QCOMPARE(keys, (QStringList{"group:Alpha", "group:Beta"}));
        for (const QVariant &v : rig.setup.proposals()) {
            const QVariantMap p = v.toMap();
            QCOMPARE(p.value("sessions").toList().size(), p.value("key") == QLatin1String("group:Alpha") ? 2 : 1);
        }
        // Eine Gruppe am Fenster umbenennen (wie die Oberfläche): der Vorschlag folgt.
        rig.windows.renameGroup("Beta", "Delta");
        auto keysNow = [&] {
            QStringList k;
            for (const QVariant &v : rig.setup.proposals()) k << v.toMap().value("key").toString();
            k.sort();
            return k;
        };
        QTRY_COMPARE(keysNow(), (QStringList{"group:Alpha", "group:Delta"}));   // ohne Anstoß von Hand
        Q_UNUSED(old);
    }

    /// E11, Regel 8: die Grenzfälle des Umstiegs am echten Fenstermodell, ohne Attrappe für die
    /// Sitzungen: Verzeichnis per OSC 7 wie von einer Shell gemeldet, Gruppe am Fenster.
    void groupEdgeCasesOverTheRealModel()
    {
        Rig rig;
        rig.setup.m_infosForTest = nullptr;
        const auto at = [&](int n, const char *dir, const QString &group) {
            const QString uid = rig.addSession(QStringLiteral("a0000000-0000-4000-8000-0000000000%1").arg(n), {}, group);
            emit rig.lastBackend->dataReceived("\x1b]7;file://localhost" + QByteArray(dir) + "\x07");
            return uid;
        };
        at(41, "/w/alpha", "Team");
        const QString loose = at(42, "/w/alpha/src", {});       // dasselbe Repository, ohne Gruppe
        at(43, "/w/alpha", "Zweite");                            // Wurzel in zwei Gruppen
        at(44, "/w/ohne-git", "Lose");                           // Gruppe ohne Repository
        QCOMPARE(rig.sessions.sessions().first()->workingDirectory(), QStringLiteral("/w/alpha"));
        rig.setup.setSessions(&rig.sessions);
        QTRY_VERIFY(rig.setup.hasProposals());
        QHash<QString, QVariantMap> by;
        for (const QVariant &v : rig.setup.proposals()) by.insert(v.toMap().value("key").toString(), v.toMap());
        QStringList keys = by.keys();
        keys.sort();
        QCOMPARE(keys, (QStringList{"group:Lose", "group:Team", "group:Zweite"}));   // kein root: daneben
        QVERIFY(by["group:Team"].value("occasions").toStringList().contains("root-shared-by-groups"));
        QVERIFY(by["group:Lose"].value("occasions").toStringList().contains("group-without-repo"));
        Q_UNUSED(loose);
        // Nach dem Binden: Eine Fenstergruppe setzen zählt neu, ohne Anstoß von Hand.
        for (int row = 0; row < rig.windows.count(); ++row)
            if (static_cast<Window *>(rig.windows.windowAt(row))->group().isEmpty()) {
                rig.windows.setWindowGroup(row, "Später");
                break;
            }
        const auto has = [&](const char *key) {
            for (const QVariant &v : rig.setup.proposals())
                if (v.toMap().value("key").toString() == QString::fromUtf8(key)) return true;
            return false;
        };
        QTRY_VERIFY(has("group:Später"));
        // „Nicht mehr vorschlagen“ für eine Gruppe am Fenster.
        rig.setup.rejectProposal("group:Zweite");
        QVERIFY(!has("group:Zweite"));
        QCOMPARE(rig.setup.acceptProposal("group:Später", {}, {}), QString());
        QVERIFY(rig.store.hierarchy().membershipOf(loose));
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
