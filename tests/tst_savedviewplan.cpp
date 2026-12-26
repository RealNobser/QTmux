#include <QtTest>
#include "TestSpeaks.h"

#include "SavedViewPlan.h"

/// Die Rechnung „was geschieht beim Wiederherstellen“ (QTMUX-210), Regeln B1 bis B7 des Auftrags.
namespace qtmux {

using namespace savedview;
using hierarchy::Hierarchy;
using hierarchy::NodeKind;
using hierarchy::NodeRef;
using hierarchy::Role;

namespace {

const QString kClaude = QStringLiteral("claude");
const NodeRef kProject{NodeKind::Project, QStringLiteral("p1")};
const NodeRef kFamily{NodeKind::Family, QStringLiteral("f1")};

SessionEntry shell(const QString &uid, const QString &dir = {})
{
    SessionEntry s;
    s.uid = uid;
    s.workingDir = dir;
    return s;
}
SessionEntry agent(const QString &uid, const QString &ref, const QString &line = kClaude)
{
    SessionEntry s = shell(uid);
    s.agentId = kClaude;
    s.agentCommand = line;
    s.agentSessionRef = ref;
    return s;
}
SessionEntry member(const QString &uid, Role role, const NodeRef &node = kProject, const QString &profile = {})
{
    SessionEntry s = shell(uid);
    s.role = role;
    s.node = node;
    s.reviewProfile = profile;
    return s;
}

SavedWindow window(const QString &name, const QList<SessionEntry> &sessions)
{
    SavedWindow w;
    w.name = name;
    w.sessions = sessions;
    if (sessions.size() > 1) {
        w.layout = {};
        for (int i = 0; i < sessions.size(); ++i) {
            w.layout.children << Layout::pane(i);
            w.layout.sizes << 1.0 / double(sessions.size());
        }
    }
    return w;
}
SavedView view(const QList<SavedWindow> &windows)
{
    SavedView v;
    v.windows = windows;
    return v;
}

Hierarchy structure()
{
    Hierarchy h;
    hierarchy::Project p;
    p.id = kProject.id;
    if (!h.upsertFamily({kFamily.id, QStringLiteral("F")}) || !h.upsertProject(p)) qFatal("structure");
    return h;
}

/// Eine Sicht von hier; fremde prüft `test_savedvieworigin`.
Plan plan(SavedView v, PlanInput in)
{
    v.installation = in.installation = QStringLiteral("hier");
    return planRestore(v, in);
}

const PlannedPane *paneOf(const Plan &p, const QString &uid)
{
    for (const PlannedWindow &w : p.windows)
        for (const PlannedPane &pane : w.panes)
            if (pane.session.uid == uid) return &pane;
    return nullptr;
}
QList<Reason> reasons(const Plan &p, const QString &uid)
{
    QList<Reason> out;
    for (const Note &n : p.notes)
        if (n.sessionUid == uid) out << n.reason;
    return out;
}
bool hasNoAgent(const PlannedPane *p)
{
    return p && !p->startAgent && p->session.agentCommand.isEmpty() && p->session.agentSessionRef.isEmpty() && p->session.agentId.isEmpty();
}

}  // namespace

class TestSavedViewPlan : public QObject {
    Q_OBJECT

private slots:
    void emptyProgramGetsEverything()
    {
        SavedWindow w = window("A", {shell("a"), shell("b")});
        w.group = QStringLiteral("G");
        w.activeSession = 1;
        SavedView v = view({w, window("B", {shell("c")})});
        v.activeWindow = 0;
        const Plan p = plan(v, {});
        QCOMPARE(p.windows.size(), 2);
        QVERIFY(p.kept.isEmpty());
        QVERIFY(p.notes.isEmpty());
        QCOMPARE(p.windows[0].name, QStringLiteral("A"));
        QCOMPARE(p.windows[0].group, QStringLiteral("G"));
        QVERIFY(!p.windows[0].partial);
        QCOMPARE(p.windows[0].activePane, 1);
        QVERIFY(p.windows[0].layout == w.layout);
        QCOMPARE(p.focusSession, QStringLiteral("b"));
    }

    // B1 und B7
    void runningSessionsAreKeptUntouched()
    {
        PlanInput in;
        in.running = {{"a", kClaude, "ref-a"}, {"fremd", {}, {}}};
        SavedView v = view({window("A", {agent("a", "ref-alt")}), window("B", {shell("b")})});
        const Plan p = plan(v, in);
        QCOMPARE(p.kept, QStringList{"a"});
        QCOMPARE(p.windows.size(), 1);
        QCOMPARE(p.windows[0].source, 1);
        QCOMPARE(p.focusSession, QStringLiteral("a"));
        // Nichts im Ausgang meint eine laufende Sitzung als neu oder geändert.
        for (const RunningSession &r : std::as_const(in.running)) {
            QVERIFY(!paneOf(p, r.uid));
            QVERIFY(reasons(p, r.uid).isEmpty());
        }
        // Auch nicht, wenn ihr Verzeichnis inzwischen fehlt oder ihre Rolle eine andere hat.
        in.structure = structure();
        QVERIFY(in.structure.setMembership({"fremd", kProject, Role::Coordinator, {}}));
        in.directoryExists = [](const QString &) { return false; };
        SessionEntry a = member("a", Role::Coordinator);
        a.workingDir = QStringLiteral("/weg");
        const Plan q = plan(view({window("A", {a})}), in);
        QCOMPARE(q.kept, QStringList{"a"});
        QVERIFY(q.windows.isEmpty());
        QVERIFY(q.notes.isEmpty());
        QCOMPARE(q.nextWindowId, in.nextWindowId);
        QCOMPARE(q.nextPaneId, in.nextPaneId);
    }

    // B2: Gespräch läuft in einer anderen Sitzung.
    void conversationRunningElsewhereIsNotStarted_data()
    {
        QTest::addColumn<bool>("startAgents");
        QTest::newRow("Agenten starten") << true;
        QTest::newRow("nur vormerken") << false;   // vorgemerkt startete ihn der nächste Neustart doppelt
    }
    void conversationRunningElsewhereIsNotStarted()
    {
        QFETCH(bool, startAgents);
        PlanInput in;
        in.startAgents = startAgents;
        in.running = {{"lebt", kClaude, "ref-1"}};
        SessionEntry program = shell("programm");
        program.program = QStringLiteral("claude --resume ref-1 --verbose");
        const Plan p = plan(view({window("W", {agent("a", "ref-1"), agent("zeile", {}, "claude --resume REF-1"), program,
                                                      agent("frei", "ref-2")})}), in);
        for (const QString &uid : {QStringLiteral("a"), QStringLiteral("zeile"), QStringLiteral("programm")}) {
            QVERIFY2(hasNoAgent(paneOf(p, uid)), qPrintable(uid));
            QCOMPARE(reasons(p, uid), QList<Reason>{Reason::ConversationRunning});
            QVERIFY(paneOf(p, uid)->session.program.isEmpty());
        }
        QCOMPARE(p.notes.first().detail, QStringLiteral("lebt"));
        QCOMPARE(paneOf(p, "frei")->session.agentSessionRef, QStringLiteral("ref-2"));
        QCOMPARE(paneOf(p, "frei")->startAgent, startAgents);
    }

    /// Eine Auswahl in Anführungszeichen zählt. Steht der Schalter selbst darin, bleibt sie in der Zeile und wirkt auch
    /// neben einer anderen Kennung; sonst geht sie wie jede andere aus der Zeile, und es gilt die Kennung der Sitzung.
    void quotedChoiceCountsToo_data()
    {
        QTest::addColumn<QString>("line");
        QTest::addColumn<bool>("stays");
        QTest::newRow("einfach") << "claude --resume='ref-1'" << false;
        QTest::newRow("doppelt") << "claude --resume=\"ref-1\"" << false;
        QTest::newRow("Wert") << "claude --resume \"ref-1\"" << false;
        QTest::newRow("verklebt") << "claude -r'ref-1'" << false;
        QTest::newRow("Schalter") << "claude \"--resume\" ref-1" << true;
        QTest::newRow("beides") << "claude '--resume' 'ref-1'" << true;
    }
    void quotedChoiceCountsToo()
    {
        QFETCH(QString, line);
        QFETCH(bool, stays);
        PlanInput in;
        in.running = {{"lebt", kClaude, "ref-1"}};
        SessionEntry program = shell("programm");
        program.program = line;
        const SavedView v = view({window("W", {agent("a", {}, line), agent("b", "ref-2", line), program})});
        const Plan p = plan(v, in);
        for (const QString &uid : {QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("programm")}) {
            if (uid == QLatin1String("b") && !stays) continue;
            QVERIFY(hasNoAgent(paneOf(p, uid)));
            QVERIFY(paneOf(p, uid)->session.program.isEmpty());
            QCOMPARE(reasons(p, uid), QList<Reason>{Reason::ConversationRunning});
        }
        const Plan q = plan(v, {});
        QVERIFY(paneOf(q, "a")->startAgent);
        QCOMPARE(reasons(q, "b"), stays ? QList<Reason>{Reason::ConversationTwice} : QList<Reason>{});
        if (!stays) {
            const SessionEntry b = paneOf(p, "b")->session;
            QVERIFY(paneOf(p, "b")->startAgent);
            QCOMPARE(b.agentCommand, QStringLiteral("claude"));
            QCOMPARE(b.agentSessionRef, QStringLiteral("ref-2"));
        }
        QCOMPARE(reasons(q, "programm"), QList<Reason>{Reason::ConversationTwice});
    }

    void otherAgentWithTheSameNumberIsAnotherConversation()
    {
        PlanInput in;
        in.running = {{"lebt", "codex", "7"}};
        QVERIFY(paneOf(plan(view({window("W", {agent("a", "7")})}), in), "a")->startAgent);
        in.running = {{"lebt", {}, "7"}};   // Agent unbekannt: im Zweifel nicht
        QVERIFY(hasNoAgent(paneOf(plan(view({window("W", {agent("a", "7")})}), in), "a")));
    }

    // B2: zweimal in der Sicht.
    void conversationTwiceInTheViewStartsOnce()
    {
        for (const bool start : {true, false}) {
            PlanInput in;
            in.startAgents = start;
            const Plan p = plan(view({window("A", {agent("a", "ref-1")}), window("B", {agent("b", {}, "claude --resume=ref-1"), agent("c", "ref-1")})}), in);
            QCOMPARE(paneOf(p, "a")->session.agentSessionRef, QStringLiteral("ref-1"));
            QCOMPARE(paneOf(p, "a")->startAgent, start);
            for (const QString &uid : {QStringLiteral("b"), QStringLiteral("c")}) {
                QVERIFY(hasNoAgent(paneOf(p, uid)));
                QCOMPARE(reasons(p, uid), QList<Reason>{Reason::ConversationTwice});
            }
        }
    }

    /// Der erste Eintrag kommt nicht zustande; dann bekommt der zweite das Gespräch.
    void conversationGoesToTheSessionThatIsCreated()
    {
        PlanInput in;
        in.directoryExists = [](const QString &d) { return d != QLatin1String("/weg"); };
        SessionEntry a = agent("a", "ref-1");
        a.workingDir = QStringLiteral("/weg");
        const Plan p = plan(view({window("A", {a, agent("b", "ref-1")})}), in);
        QVERIFY(paneOf(p, "b")->startAgent);
        QCOMPARE(reasons(p, "b"), QList<Reason>{});
    }

    /// Läuft in der Sitzung der Sicht ein Agent, der seine Kennung nicht gemeldet hat, gilt die aus der Sicht.
    void runningAgentWithoutKnownConversationCountsWithTheSavedOne()
    {
        PlanInput in;
        in.running = {{"a", kClaude, {}}};
        const Plan p = plan(view({window("A", {agent("b", "ref-1"), agent("a", "ref-1")})}), in);
        QCOMPARE(reasons(p, "b"), QList<Reason>{Reason::ConversationRunning});
        QVERIFY(hasNoAgent(paneOf(p, "b")));
    }

    void startLineCarriesNoChoiceOfConversation()
    {
        SessionEntry program = shell("p");
        program.program = QStringLiteral("claude --resume ref-9 --verbose");
        const SavedView v = view({window("A", {agent("a", "ref-1", "claude --continue --verbose"), program})});
        const Plan p = plan(v, {});
        QCOMPARE(paneOf(p, "a")->session.agentCommand, QStringLiteral("claude --verbose"));
        QCOMPARE(paneOf(p, "p")->session.program, QStringLiteral("claude --verbose"));
        QCOMPARE(paneOf(p, "p")->session.agentSessionRef, QStringLiteral("ref-9"));
        QVERIFY(paneOf(p, "p")->startAgent);

        // Ohne Häkchen startet auch der Agent nicht, der das Programm der Sitzung ist; vorgemerkt bleibt er.
        PlanInput in;
        in.startAgents = false;
        const Plan q = plan(v, in);
        QVERIFY(paneOf(q, "p")->session.program.isEmpty());
        QCOMPARE(paneOf(q, "p")->session.agentCommand, QStringLiteral("claude --verbose"));
        QCOMPARE(paneOf(q, "p")->session.agentId, kClaude);
        QCOMPARE(paneOf(q, "p")->session.agentSessionRef, QStringLiteral("ref-9"));
        QVERIFY(!paneOf(q, "p")->startAgent);
        QVERIFY(q.notes.isEmpty());

    }

    /// Eine gewählte Shell bleibt sie selbst, auch wenn in ihr ein Agent seine Kennung gemeldet hat (etwa über einen
    /// Alias gestartet). Ohne Startzeile startet nichts, und das Gespräch bleibt für andere frei.
    void reportedConversationDoesNotMakeTheProgramAnAgent_data()
    {
        QTest::addColumn<QString>("program");
        QTest::addColumn<QString>("ref");
        for (const char *program : {"/bin/zsh -l", "pwsh.exe", "/home/anna/start.sh", ""}) {
            QTest::addRow("%s ohne Kennung", program) << program << "";
            QTest::addRow("%s mit Kennung", program) << program << "ref-7";
        }
    }
    void reportedConversationDoesNotMakeTheProgramAnAgent()
    {
        QFETCH(QString, program);
        QFETCH(QString, ref);
        SessionEntry s = shell("s");
        s.program = program;
        s.agentSessionRef = ref;
        for (const bool start : {true, false}) {
            for (const bool runs : {true, false}) {
                PlanInput in;
                in.startAgents = start;
                if (runs) in.running = {{"lebt", kClaude, "ref-7"}};
                const Plan p = plan(view({window("W", {s, agent("a", "ref-7")})}), in);
                QVERIFY(hasNoAgent(paneOf(p, "s")));
                QCOMPARE(paneOf(p, "s")->session.program, program);
                QCOMPARE(reasons(p, "s"), ref.isEmpty() ? QList<Reason>{} : QList<Reason>{Reason::StartLineUnknown});
                QCOMPARE(reasons(p, "a"), runs ? QList<Reason>{Reason::ConversationRunning} : QList<Reason>{});
            }
        }
    }

    // B3
    void numbersAreNewAndUnique()
    {
        PlanInput in;
        in.nextWindowId = 41;
        in.nextPaneId = 107;
        in.running = {{"b", {}, {}}};
        const Plan p = plan(view({window("A", {shell("a"), shell("b"), shell("c")}), window("B", {shell("d")})}), in);
        QList<int> windows, panes;
        for (const PlannedWindow &w : p.windows) {
            windows << w.windowId;
            for (const PlannedPane &pane : w.panes) panes << pane.paneId;
        }
        QCOMPARE(windows, (QList<int>{41, 42}));
        QCOMPARE(panes, (QList<int>{107, 108, 109}));
        QCOMPARE(p.nextWindowId, 43);
        QCOMPARE(p.nextPaneId, 110);
    }

    // B4
    void missingPartBecomesItsOwnWindow()
    {
        // (a | (b / (c | d)))
        SavedWindow w = window("Name", {shell("a"), shell("b"), shell("c"), shell("d")});
        Layout inner;
        inner.children = {Layout::pane(2), Layout::pane(3)};
        inner.sizes = {0.2, 0.8};
        Layout middle;
        middle.orientation = Qt::Vertical;
        middle.children = {Layout::pane(1), inner};
        middle.sizes = {0.4, 0.6};
        w.layout = {};
        w.layout.children = {Layout::pane(0), middle};
        w.layout.sizes = {0.3, 0.7};
        w.activeSession = 3;
        w.group = QStringLiteral("G");

        PlanInput in;
        in.running = {{"a", {}, {}}, {"b", {}, {}}};
        const Plan p = plan(view({w}), in);
        QCOMPARE(p.windows.size(), 1);
        QVERIFY(p.windows[0].partial);
        QCOMPARE(p.windows[0].name, QStringLiteral("Name"));
        QCOMPARE(p.windows[0].group, QStringLiteral("G"));
        Layout expected = inner;   // beide äußeren Teilungen fallen zusammen, die innere behält ihre Anteile
        expected.children = {Layout::pane(0), Layout::pane(1)};
        QVERIFY(p.windows[0].layout == expected);
        QCOMPARE(p.windows[0].activePane, 1);

        // Fehlt nur ein Kind einer Dreiteilung, passen die Anteile nicht mehr.
        in.running = {{"b", {}, {}}};
        const Plan q = plan(view({window("W", {shell("a"), shell("b"), shell("c")})}), in);
        QCOMPARE(q.windows[0].layout.children.size(), 2);
        QVERIFY(q.windows[0].layout.sizes.isEmpty());

        // Bleibt eine einzige, ist sie das ganze Fenster.
        in.running = {{"a", {}, {}}, {"c", {}, {}}};
        const Plan r = plan(view({window("W", {shell("a"), shell("b"), shell("c")})}), in);
        QVERIFY(r.windows[0].layout == Layout::pane(0));
        QCOMPARE(r.windows[0].activePane, 0);
    }

    // B5
    void roleOnlyWhereItIsFree_data()
    {
        QTest::addColumn<int>("role");
        QTest::addColumn<bool>("atFamily");
        QTest::addColumn<QString>("holderProfile");
        QTest::addColumn<QString>("wantedProfile");
        QTest::addColumn<bool>("granted");
        QTest::newRow("Coordinator") << int(Role::Coordinator) << false << "" << "" << false;
        QTest::newRow("Meta-Coordinator") << int(Role::MetaCoordinator) << true << "" << "" << false;
        QTest::newRow("Tester") << int(Role::Tester) << false << "" << "" << true;
        QTest::newRow("Tester an der Familie") << int(Role::Tester) << true << "" << "" << true;
        QTest::newRow("Reviewer, gleiches Profil") << int(Role::Reviewer) << false << "x" << "x" << true;
        QTest::newRow("Reviewer, anderes Profil") << int(Role::Reviewer) << false << "x" << "y" << true;
        QTest::newRow("Worker") << int(Role::Worker) << false << "" << "" << true;
        QTest::newRow("ohne Rolle am Knoten") << int(Role::None) << false << "" << "" << true;
    }
    void roleOnlyWhereItIsFree()
    {
        QFETCH(int, role);
        QFETCH(bool, atFamily);
        QFETCH(QString, holderProfile);
        QFETCH(QString, wantedProfile);
        QFETCH(bool, granted);
        const NodeRef node = atFamily ? kFamily : kProject;
        const auto check = [&](const Plan &p, const QString &uid, bool yes, const QString &holder) {
            const PlannedPane *pane = paneOf(p, uid);
            QVERIFY(pane);
            QCOMPARE(pane->session.node.has_value(), yes);
            QCOMPARE(int(pane->session.role), yes ? role : int(Role::None));
            QCOMPARE(pane->session.reviewProfile, yes ? wantedProfile : QString());
            QCOMPARE(reasons(p, uid), yes ? QList<Reason>{} : QList<Reason>{Reason::RoleTaken});
            if (!yes) QCOMPARE(p.notes.last().detail, holder);
        };
        // Besetzt von einer Sitzung hier.
        PlanInput in;
        in.structure = structure();
        QVERIFY(in.structure.setMembership({"hier", node, Role(role), holderProfile}));
        check(plan(view({window("W", {member("neu", Role(role), node, wantedProfile)})}), in), "neu", granted, "hier");
        // Besetzt durch die Sicht selbst.
        in.structure = structure();
        const Plan p = plan(view({window("W", {member("erste", Role(role), node, holderProfile), member("neu", Role(role), node, wantedProfile)})}), in);
        QCOMPARE(int(paneOf(p, "erste")->session.role), role);
        check(p, "neu", granted, "erste");
    }

    void twoTestersOfAProjectBothReturn()
    {
        PlanInput in;
        in.structure = structure();
        const Plan p = plan(view({window("W", {member("eins", Role::Tester), member("zwei", Role::Tester)})}), in);
        for (const QString &uid : {QStringLiteral("eins"), QStringLiteral("zwei")}) {
            QCOMPARE(paneOf(p, uid)->session.role, Role::Tester);
            QVERIFY(paneOf(p, uid)->session.node == kProject);
        }
        QVERIFY(p.notes.isEmpty());
    }

    void roleNeedsItsNode()
    {
        PlanInput in;
        in.structure = structure();
        const NodeRef gone{NodeKind::Project, QStringLiteral("weg")};
        const Plan p = plan(view({window("W", {member("a", Role::Worker, gone), member("b", Role::Coordinator, kFamily), member("c", Role::Worker)})}), in);
        QCOMPARE(reasons(p, "a"), QList<Reason>{Reason::NodeMissing});
        QVERIFY(!paneOf(p, "a")->session.node);
        QCOMPARE(paneOf(p, "a")->session.role, Role::None);
        QCOMPARE(reasons(p, "b"), QList<Reason>{Reason::RoleMisplaced});
        QVERIFY(!paneOf(p, "b")->session.node);
        QCOMPARE(paneOf(p, "c")->session.role, Role::Worker);
    }

    void membershipStillHereWins()
    {
        PlanInput in;
        in.structure = structure();
        QVERIFY(in.structure.setMembership({"a", kProject, Role::Coordinator, {}}));
        const Plan same = plan(view({window("W", {member("a", Role::Coordinator)})}), in);
        QCOMPARE(paneOf(same, "a")->session.role, Role::Coordinator);
        QVERIFY(same.notes.isEmpty());
        // Beim Reviewer gehört das Prüfprofil dazu.
        QVERIFY(in.structure.setMembership({"r", kProject, Role::Reviewer, "x"}));
        QCOMPARE(reasons(plan(view({window("W", {member("r", Role::Reviewer, kProject, "x")})}), in), "r"), QList<Reason>{});
        QCOMPARE(reasons(plan(view({window("W", {member("r", Role::Reviewer, kProject, "y")})}), in), "r"),
                 QList<Reason>{Reason::RoleDiffersHere});
        for (const SessionEntry &s : {member("a", Role::Worker), shell("a")}) {
            const Plan p = plan(view({window("W", {s})}), in);
            QCOMPARE(paneOf(p, "a")->session.role, Role::Coordinator);
            QCOMPARE(reasons(p, "a"), QList<Reason>{Reason::RoleDiffersHere});
        }
    }

    // B6
    void missingDirectoryIsNamedNotCreated()
    {
        QStringList asked;
        PlanInput in;
        in.directoryExists = [&asked](const QString &d) {
            asked << d;
            return d == QLatin1String("/da");
        };
        SessionEntry ssh = shell("ssh", "/weg"), serial = shell("seriell", "/weg");
        ssh.kind = SessionKind::Ssh;
        serial.kind = SessionKind::Serial;
        const Plan p = plan(view({window("W", {shell("da", "/da"), shell("weg", "/weg"), shell("leer"), ssh, serial}),
                                         window("Ganz weg", {shell("weg2", "/weg")})}), in);
        QCOMPARE(p.windows.size(), 1);
        QVERIFY(p.windows[0].partial);
        QCOMPARE(p.windows[0].panes.size(), 4);
        QVERIFY(!paneOf(p, "weg"));
        QCOMPARE(p.notes, (QList<Note>{{"weg", 0, Reason::DirectoryMissing, "/weg"}, {"weg2", 1, Reason::DirectoryMissing, "/weg"}}));
        QVERIFY(preventsSession(Reason::DirectoryMissing));
        QCOMPARE(asked, (QStringList{"/da", "/weg", "/weg"}));   // nie für SSH, seriell oder ein leeres Feld
    }

    void networkPathsAreNotTouched()
    {
        PlanInput in;
        in.directoryExists = [](const QString &d) {
            qFatal("gefragt nach %s", qPrintable(d));
            return false;
        };
        for (const QString &dir : {QStringLiteral("\\\\server\\ablage"), QStringLiteral("//server/ablage"), QStringLiteral("\\/server"), QStringLiteral("/\\server"),
                                   QStringLiteral("/.//server/x"), QStringLiteral("/x/..//server/x"), QStringLiteral("\\??\\UNC\\server\\x")}) {
            const Plan p = plan(view({window("W", {shell("a", dir)})}), in);
            QVERIFY(paneOf(p, "a"));
            QCOMPARE(p.notes, (QList<Note>{{"a", 0, Reason::NetworkPath, dir}}));
            QVERIFY(!preventsSession(Reason::NetworkPath));
        }
        // Gegenprobe: Nach einem gewöhnlichen Pfad wird gefragt.
        in.directoryExists = [](const QString &) { return true; };
        for (const QString &dir : {QStringLiteral("/"), QStringLiteral("/home//x"), QStringLiteral("C:\\x")})
            QVERIFY(plan(view({window("W", {shell("a", dir)})}), in).notes.isEmpty());
    }

    void otherNetworkPathsAreNamed()
    {
        SessionEntry ssh = shell("ssh"), program = shell("programm"), quoted = shell("zitiert"), local = shell("lokal");
        ssh.kind = SessionKind::Ssh;
        ssh.identity = QStringLiteral("\\\\server\\schluessel");
        program.program = QStringLiteral("//server/x/start.exe -a");
        quoted.program = QStringLiteral("\"\\\\server\\mit leer\\x.exe\"");
        local.program = QStringLiteral("/bin/zsh -l");
        const Plan p = plan(view({window("W", {ssh, program, quoted, local})}), {});
        QCOMPARE(p.windows[0].panes.size(), 4);
        for (const QString &uid : {QStringLiteral("ssh"), QStringLiteral("programm"), QStringLiteral("zitiert")})
            QCOMPARE(reasons(p, uid), QList<Reason>{Reason::NetworkPath});
        QCOMPARE(p.notes.first().detail, ssh.identity);
        const QList<QPair<QString, bool>> ports{{QStringLiteral("\\\\server\\pipe\\x"), true}, {QStringLiteral("\\\\.\\UNC\\server\\x"), true},
                                                {QStringLiteral("\\\\.\\COM10"), false}, {QStringLiteral("COM3"), false},
                                                {QStringLiteral("/dev/ttyUSB0"), false}};
        for (const auto &[port, network] : ports) {
            SessionEntry serial = shell("seriell");
            serial.kind = SessionKind::Serial;
            serial.serialPort = port;
            QCOMPARE(reasons(plan(view({window("W", {serial})}), {}), "seriell"),
                     network ? QList<Reason>{Reason::NetworkPath} : QList<Reason>{});
        }
        QVERIFY(reasons(p, "lokal").isEmpty());
    }

    void sameSessionTwiceComesOnce()
    {
        const Plan p = plan(view({window("A", {shell("a")}), window("B", {shell("a")})}), {});
        QCOMPARE(p.windows.size(), 1);
        QCOMPARE(reasons(p, "a"), QList<Reason>{Reason::DuplicateSession});
    }

    void focusOnlyOnASessionThatIsThere()
    {
        PlanInput in;
        in.directoryExists = [](const QString &) { return false; };
        QVERIFY(plan(view({window("A", {shell("a", "/weg")})}), in).focusSession.isEmpty());
        QVERIFY(plan({}, in).windows.isEmpty());
    }
};

}  // namespace qtmux

QTEST_GUILESS_MAIN(qtmux::TestSavedViewPlan)
#include "tst_savedviewplan.moc"
