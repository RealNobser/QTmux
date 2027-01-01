#include <QtTest>

#include "AgentRegistry.h"
#include "GitWorktrees.h"
#include "Hierarchy.h"
#include "RoleBrief.h"
#include "RoleSet.h"

using namespace qtmux;
using namespace qtmux::hierarchy;
using namespace qtmux::roleset;

/// Tests des Rollensatzes (QTMUX-172, Stufe 2, Tranche 5): Vorlage und Plan, ohne Platte.
/// Die Umgebung ist eine Attrappe: ein Repository `/w/alpha` mit Worktree `/w/alpha-wt`, ein
/// Verzeichnis ohne Repository `/w/plain`, Heimatverzeichnis `/home/u`; installiert ist nur,
/// was `installed` nennt.
class TestRoleSet : public QObject {
    Q_OBJECT

    QStringList installed{QStringLiteral("claude")};
    int refCounter = 0;

    Environment env()
    {
        Environment e;
        e.isDirectory = [](const QString &d) {
            return d.startsWith(QLatin1String("/w/")) || d == QLatin1String("/home/u") || d == QLatin1String("/");
        };
        e.isInstalled = [this](const QString &cmd) { return installed.contains(cmd); };
        e.newRef = [this] { return QStringLiteral("aaaaaaaa-0000-4000-8000-%1").arg(++refCounter, 12, 10, QLatin1Char('0')); };
        e.sessionNumber = [](const QString &uid) { return uid == QLatin1String("c-old") ? 42 : -1; };
        e.git.normalize = lexicalNormalizer;
        e.git.homeDir = QStringLiteral("/home/u");
        e.git.locate = [](const QString &dir) {
            gitrepo::Location l;
            const QString d = lexicalNormalizer(dir);
            for (const QString &root : {QStringLiteral("/w/alpha"), QStringLiteral("/w/alpha-wt")}) {
                if (!pathIsInside(d, root)) continue;
                l.valid = true;
                l.kind = root.endsWith(QLatin1String("-wt")) ? gitrepo::TreeKind::Linked : gitrepo::TreeKind::Main;
                l.workTreeRoot = root;
                l.mainRoot = QStringLiteral("/w/alpha");
                l.commonDir = QStringLiteral("/w/alpha/.git");
                l.gitDir = l.commonDir;
            }
            return l;
        };
        e.git.workTrees = [](const gitrepo::Location &) {
            gitrepo::WorkTreeList out;
            out.trees.append({QStringLiteral("/w/alpha"), gitrepo::TreeKind::Main, true});
            out.trees.append({QStringLiteral("/w/alpha-wt"), gitrepo::TreeKind::Linked, true});
            return out;
        };
        return e;
    }

    static Hierarchy withAlpha(int maxSessions = 0, bool coordinator = true)
    {
        Hierarchy h;
        Project p;
        p.id = QStringLiteral("PA");
        p.name = QStringLiteral("alpha");
        p.shortName = QStringLiteral("AL");
        p.maxSessions = maxSessions;
        p.dirs << ProjectDir{QStringLiteral("/w/alpha"), DirKind::GitRoot};
        h.upsertProject(p);
        if (coordinator)
            h.setMembership(Membership{QStringLiteral("c-old"), NodeRef{NodeKind::Project, "PA"}, Role::Coordinator, {}});
        return h;
    }

    static bool has(const Plan &p, Problem k, int slot = -2)
    {
        for (const Issue &i : p.issues)
            if (i.kind == k && (slot == -2 || i.slot == slot)) return true;
        return false;
    }

private slots:
    void defaultTemplateRoundTrips()
    {
        const Template t = defaultTemplate();
        QCOMPARE(t.entries.size(), 3);
        QCOMPARE(t.entries.at(0).role, Role::Coordinator);
        QCOMPARE(t.entries.at(1).role, Role::Reviewer);
        QCOMPARE(t.entries.at(2).role, Role::Tester);
        for (const Slot &s : t.entries) QCOMPARE(s.agentId, QStringLiteral("claude"));
        const QString opus = QStringLiteral("claude-opus-5-6");
        QCOMPARE(t.entries.at(0).model, opus);
        QCOMPARE(t.entries.at(2).model, opus);
        QCOMPARE(t.family.model, opus);
        Template back;
        QVERIFY(fromJson(toJson(t), &back));
        QCOMPARE(back, t);
    }

    void templateRejectsWhatMayNotStart_data()
    {
        QTest::addColumn<QByteArray>("json");
        const QByteArray head = R"({"format":"qtmux-roleset","version":1,"slots":[)";
        QTest::newRow("kein JSON") << QByteArray("{");
        QTest::newRow("falsches Format") << QByteArray(R"({"format":"x","version":1,"slots":[]})");
        QTest::newRow("falsche Fassung") << QByteArray(R"({"format":"qtmux-roleset","version":9,"slots":[]})");
        QTest::newRow("Rolle unbekannt") << head + R"({"role":"boss","agent":"claude"}]})";
        QTest::newRow("ohne Rolle") << head + R"({"role":"none","agent":"claude"}]})";
        QTest::newRow("Meta an Projekt") << head + R"({"role":"meta-coordinator","agent":"claude"}]})";
        QTest::newRow("Agent leer") << head + R"({"role":"worker","agent":""}]})";
        QTest::newRow("Agent mit Shellzeichen") << head + R"({"role":"worker","agent":"claude;id"}]})";
        QTest::newRow("Modell mit Shellzeichen") << head + R"({"role":"worker","agent":"claude","model":"x; rm"}]})";
        QTest::newRow("Optionen mit Shellzeichen") << head + R"j({"role":"worker","agent":"claude","extraArgs":"--a $(id)"}]})j";
        QByteArray many = head;
        for (int i = 0; i <= roleset::limits::kMaxSlots; ++i) many += QByteArray(i ? "," : "") + R"({"role":"worker","agent":"claude"})";
        QTest::newRow("zu viele Zeilen") << many + "]}";
    }
    void templateRejectsWhatMayNotStart()
    {
        QFETCH(QByteArray, json);
        Template t = defaultTemplate();
        QString why;
        QVERIFY(!fromJson(json, &t, &why));
        QVERIFY(!why.isEmpty());
        QCOMPARE(t, defaultTemplate());   // unverändert
    }

    void planForNewRepository()
    {
        const Plan p = plan(QStringLiteral("/w/alpha/src/../src"), defaultTemplate(), Hierarchy{}, env());
        QVERIFY(!p.projectExists);
        QCOMPARE(p.name, QStringLiteral("alpha"));
        QVERIFY(!p.shortName.isEmpty());
        QCOMPARE(p.dirs.size(), 2);   // Wurzel und Worktree
        QCOMPARE(p.sessions.size(), 3);
        QVERIFY(p.executable());
        const PlannedSession &c = p.sessions.at(0);
        QCOMPARE(c.title, p.shortName + QStringLiteral(" Coordinator"));
        QCOMPARE(c.baseLine, QStringLiteral("claude --model claude-opus-5-6"));
        QVERIFY2(c.startLine.contains(QStringLiteral("--session-id ") + c.ref), qPrintable(c.startLine));
        QCOMPARE(AgentRegistry::sessionRefInLine(c.startLine), c.ref);
        QVERIFY(p.sessions.at(1).baseLine.contains(QStringLiteral("claude-fable-5-2")));
        QVERIFY(p.sessions.at(0).ref != p.sessions.at(2).ref);
    }

    /// Kein Fenster heißt wie ein vorhandenes, gleich wem das gehört; im Plan selbst auch keines doppelt.
    void namesCountUpAgainstTheWindows()
    {
        Environment e = env();
        Template t = defaultTemplate();
        t.entries << Slot{Role::Tester, QStringLiteral("claude"), QString(), {}};
        const auto titles = [&](const Plan &p) { QStringList out; for (const auto &s : p.sessions) out << s.title; return out; };
        const Plan fresh = plan(QStringLiteral("/w/alpha"), t, Hierarchy{}, e);
        const QString k = fresh.shortName;
        QVERIFY(!k.isEmpty());
        QCOMPARE(titles(fresh), (QStringList{k + " Coordinator", k + " Reviewer", k + " Tester", k + " Tester 2"}));
        e.windowNames = [&] { return QStringList{k + " Reviewer", k.toLower() + " tester", k + " Tester 3", "anderes"}; };
        Plan p = plan(QStringLiteral("/w/alpha"), t, Hierarchy{}, e);
        QCOMPARE(titles(p), (QStringList{k + " Coordinator", k + " Reviewer 2", k + " Tester 2", k + " Tester 4"}));
        p.shortName = QStringLiteral("ZZ");
        nameSessions(&p, e);
        QCOMPARE(titles(p), (QStringList{"ZZ Coordinator", "ZZ Reviewer", "ZZ Tester", "ZZ Tester 2"}));
        p.shortName.clear();
        nameSessions(&p, e);
        QCOMPARE(titles(p).first(), QStringLiteral("Coordinator"));
        Hierarchy h;
        h.upsertFamily({"F", "Werkzeuge"});
        const QString meta = QStringLiteral("Werkzeuge ") + rolebrief::roleName(Role::MetaCoordinator);
        e.windowNames = [&] { return QStringList{meta}; };
        QCOMPARE(titles(planFamily("F", "/w/alpha", t, h, e)), QStringList{meta + " 2"});
    }

    /// J8: Planen fasst keinen Netzpfad an, in keiner Schreibweise und auf jeder Plattform (reine
    /// Textprüfung), auch nicht den eines vorhandenen Projekts. Der Plan sagt es in einem eigenen Feld.
    void planningNeverTouchesANetworkPath()
    {
        QStringList touched;
        Environment e = env();
        const auto note = [&touched](const QString &d) { touched << d; };
        e.isDirectory = [note](const QString &d) { note(d); return d.startsWith(QLatin1String("/w/")); };
        e.git.normalize = [note](const QString &d) { note(d); return lexicalNormalizer(d); };
        const auto locate = e.git.locate;
        e.git.locate = [note, locate](const QString &d) { note(d); return locate(d); };
        for (const auto &[typed, dir] : std::initializer_list<std::pair<const char *, const char *>>{
                 {"//server/share/Projekt", "//server/share/Projekt"},
                 {"\\\\server\\share\\Projekt", "//server/share/Projekt"},
                 {"  //server/share/x/../Projekt/ ", "//server/share/Projekt"},
                 {"/w/..//server/share/Projekt", "//server/share/Projekt"}}) {
            const Plan p = plan(QString::fromLatin1(typed), defaultTemplate(), Hierarchy{}, e);
            QVERIFY2(p.dirUnchecked && !has(p, Problem::NoDirectory), typed);
            QCOMPARE(p.dir, QString::fromLatin1(dir));
            QCOMPARE(p.name, QStringLiteral("Projekt"));
            QCOMPARE(p.dirs, (QList<ProjectDir>{{p.dir, DirKind::GitRoot}}));
            QVERIFY(p.executable());
        }
        for (const char *other : {"\\\\?\\UNC\\server\\share\\x", "//?/UNC/server/share/x", "\\??\\UNC\\server\\share\\x", "/??/UNC/server/x",
                                  "\\/server/share/x", "/\\server\\share\\x", "/.//server/share/x", "///server/share/x"}) {
            const Plan p = plan(QString::fromLatin1(other), defaultTemplate(), Hierarchy{}, e);
            QVERIFY2(p.dirUnchecked, other);
        }
        // Ein Projekt mit einem Netzpfad: wiedererkannt am Text, auch beim Planen eines anderen.
        Hierarchy h;
        Project net;
        net.id = net.name = QStringLiteral("Netz");
        net.dirs = {{QStringLiteral("//server/share/Projekt"), DirKind::GitRoot}};
        QVERIFY(h.upsertProject(net));
        QCOMPARE(plan(QStringLiteral("//server/share/Projekt/unten"), defaultTemplate(), h, e).projectId, net.id);
        for (const QString &d : std::as_const(touched))
            QVERIFY2(d == QLatin1String("/home/u"), qPrintable(d));   // nur das Heimatverzeichnis
        const Plan local = plan("/w/alpha", defaultTemplate(), h, e);
        QVERIFY(!local.dirUnchecked && !local.projectExists);
        QVERIFY(touched.contains(QStringLiteral("/w/alpha")));   // Positivkontrolle der Attrappe
        for (const QString &d : std::as_const(touched)) QVERIFY2(!d.contains(QLatin1String("server")), qPrintable(d));
    }

    void planBlocksWithoutProperDirectory()
    {
        for (const QString &d : {QStringLiteral("/nirgends"), QString()}) {
            const Plan p = plan(d, defaultTemplate(), Hierarchy{}, env());
            QVERIFY(has(p, Problem::NoDirectory));
            QVERIFY(!p.executable());
        }
        for (const QString &d : {QStringLiteral("/home/u"), QStringLiteral("/")}) {
            const Plan p = plan(d, defaultTemplate(), Hierarchy{}, env());
            QVERIFY2(has(p, Problem::HomeOrRoot), qPrintable(d));
            QVERIFY(!p.executable());
        }
        QVERIFY(has(plan("/w/alpha", Template{}, Hierarchy{}, env()), Problem::EmptyTemplate));
    }

    /// QTMUX-209: Die Ausgangssitzung kommt nur mit, wenn sie nirgends hingehört und im Projekt arbeitet.
    void originJoinsOnlyFromInsideTheProject()
    {
        using O = PlannedOrigin::Outcome;
        const auto of = [&](const Hierarchy &h, const QString &dir, bool exists = true) {
            return plan(QStringLiteral("/w/alpha"), defaultTemplate(), h, env(), Origin{QStringLiteral("o"), exists, dir});
        };
        QCOMPARE(plan(QStringLiteral("/w/alpha"), defaultTemplate(), Hierarchy{}, env()).origin.outcome, O::None);
        // Neues Projekt: Wurzel und Worktree, mit Ordnergrenze.
        for (const char *in : {"/w/alpha", "/w/alpha/src/x", "/w/alpha/src/..", "/w/alpha-wt/tief"})
            QVERIFY2(of({}, QString::fromLatin1(in)).origin.joins(), in);
        for (const char *out : {"/w/alpha2", "/w/alph", "/w", "/w/alpha/..", "/home/u"})
            QCOMPARE(of({}, QString::fromLatin1(out)).origin.outcome, O::OtherDirectory);
        QCOMPARE(of({}, {}).origin.outcome, O::NoDirectory);
        QCOMPARE(of({}, QStringLiteral("/w/alpha"), false).origin.outcome, O::Gone);
        // Vorhandenes Projekt; es führt nur die Wurzel.
        QVERIFY(of(withAlpha(), QStringLiteral("/w/alpha/src")).origin.joins());
        QCOMPARE(of(withAlpha(), QStringLiteral("/w/alpha2")).origin.outcome, O::OtherDirectory);
        // Darin liegt ein anderes Projekt: Was dort arbeitet, gehört zu jenem.
        for (Hierarchy h : {Hierarchy{}, withAlpha()}) {
            Project inner;
            inner.id = inner.name = QStringLiteral("Innen");
            inner.dirs << ProjectDir{QStringLiteral("/w/alpha/innen"), DirKind::GitRoot};
            QVERIFY(h.upsertProject(inner));
            QCOMPARE(of(h, QStringLiteral("/w/alpha/innen/x")).origin.outcome, O::OtherDirectory);
            QVERIFY(of(h, QStringLiteral("/w/alpha/innen2")).origin.joins());
            // Ein vorhandener Platz bleibt, auch im selben Projekt und ohne Rolle.
            h.upsertFamily({"F", "Werkzeuge"});
            for (const auto &[node, name] : {std::pair{NodeRef{NodeKind::Project, "Innen"}, "Innen"}, std::pair{NodeRef{NodeKind::Family, "F"}, "Werkzeuge"}}) {
                QVERIFY(h.setMembership(Membership{QStringLiteral("o"), node, Role::None, {}}));
                const PlannedOrigin o = of(h, QStringLiteral("/w/alpha")).origin;
                QCOMPARE(o.outcome, O::HasPlace);
                QCOMPARE(o.detail, QString::fromLatin1(name));
                QVERIFY(originText(o, "L").contains(QString::fromLatin1(name)));
            }
        }
    }

    /// Sie zählt für die Höchstzahl mit, aber der Satz geht vor.
    void originCountsForTheLimit()
    {
        using O = PlannedOrigin::Outcome;
        const auto of = [&](int most) {     // der Coordinator ist da, zwei Zeilen kommen dazu
            return plan(QStringLiteral("/w/alpha"), defaultTemplate(), withAlpha(most), env(), Origin{QStringLiteral("o"), true, QStringLiteral("/w/alpha")});
        };
        QVERIFY(of(0).origin.joins() && of(4).origin.joins());
        const Plan tight = of(3);
        QCOMPARE(tight.origin.outcome, O::LimitReached);
        QVERIFY(tight.executable());
        QVERIFY(originText(tight.origin, "L").contains(QLatin1Char('3')));
        QVERIFY(!of(2).executable() && !of(2).origin.joins());
    }

    void originIsPartOfTheFingerprint()
    {
        const auto print = [&](const QString &uid, const QString &dir, bool exists = true) {
            return plan(QStringLiteral("/w/alpha"), defaultTemplate(), Hierarchy{}, env(), Origin{uid, exists, dir}).fingerprint();
        };
        const QByteArray in = print("o", "/w/alpha");
        QCOMPARE(print("o", "/w/alpha/src"), in);       // dieselbe Entscheidung
        QVERIFY(print("p", "/w/alpha") != in);
        QVERIFY(print("o", "/w/beta") != in);
        QVERIFY(print("o", "/w/alpha", false) != in);
        QVERIFY(print({}, {}) != in);
        // Ein Titel mit Platzhaltern bleibt wörtlich.
        PlannedOrigin o;
        o.outcome = PlannedOrigin::Outcome::HasPlace;
        o.place = NodeRef{NodeKind::Project, "P"};
        o.detail = QStringLiteral("Alpha");
        QVERIFY(originText(o, QStringLiteral("„%2 %1“")).startsWith(QStringLiteral("„%2 %1“ ")));
    }

    void existingProjectKeepsItsCoordinator()
    {
        const Plan p = plan(QStringLiteral("/w/alpha"), defaultTemplate(), withAlpha(), env());
        QVERIFY(p.projectExists);
        QCOMPARE(p.projectId, QStringLiteral("PA"));
        QVERIFY(p.sessions.at(0).skipped);
        QVERIFY(has(p, Problem::CoordinatorExists, 0));
        QVERIFY(issueText(p.issues.at(0)).contains(QStringLiteral("#42")));
        QCOMPARE(p.createCount(), 2);
        QVERIFY(p.executable());
        // Zwei Coordinator-Zeilen in einer Vorlage: nur der erste.
        Template two = defaultTemplate();
        two.entries.prepend(two.entries.first());
        const Plan q = plan(QStringLiteral("/w/plain"), two, Hierarchy{}, env());
        QVERIFY(!q.sessions.at(0).skipped);
        QVERIFY(q.sessions.at(1).skipped);
    }

    void limitBlocks()
    {
        const Plan p = plan(QStringLiteral("/w/alpha"), defaultTemplate(), withAlpha(2), env());
        QVERIFY(has(p, Problem::LimitReached));   // 1 vorhanden + 2 neu > 2
        QVERIFY(!p.executable());
        QVERIFY(plan(QStringLiteral("/w/alpha"), defaultTemplate(), withAlpha(3), env()).executable());
    }

    /// Aus dem Dock gestartet findet QTmux den Agenten nicht, die Shell der Sitzung schon: nur ein Hinweis.
    void agentOutsideOwnPathStillStarts()
    {
        const Plan found = plan(QStringLiteral("/w/alpha"), defaultTemplate(), Hierarchy{}, env());
        QVERIFY(!has(found, Problem::AgentNotInstalled));
        installed.clear();
        const Plan p = plan(QStringLiteral("/w/alpha"), defaultTemplate(), Hierarchy{}, env());
        for (int slot : {0, 1, 2}) QVERIFY(has(p, Problem::AgentNotInstalled, slot));
        for (const Issue &i : p.issues) QVERIFY2(!i.blocking, qPrintable(issueText(i)));
        QVERIFY(p.executable());
        QCOMPARE(p.createCount(), 3);
        for (const PlannedSession &s : p.sessions)
            QVERIFY2(!s.skipped && s.startLine.startsWith(QStringLiteral("claude ")), qPrintable(s.startLine));
        installed << QStringLiteral("claude");
    }

    void unknownAgentSkipsAndCanBlock()
    {
        Template t = defaultTemplate();
        t.entries[2].agentId = QStringLiteral("gibtsnicht");
        const Plan q = plan(QStringLiteral("/w/alpha"), t, Hierarchy{}, env());
        QVERIFY(has(q, Problem::AgentUnknown, 2));
        QCOMPARE(q.createCount(), 2);
    }

    void plainDirectoryBecomesProject()
    {
        const Plan p = plan(QStringLiteral("/w/plain"), defaultTemplate(), Hierarchy{}, env());
        QCOMPARE(p.name, QStringLiteral("plain"));
        QCOMPARE(p.dirs.size(), 1);
        QCOMPARE(p.dirs.first().path, QStringLiteral("/w/plain"));
        QVERIFY(p.executable());
    }

    /// N2: Ein Modellname wie `name[1m]` und Zusatzoptionen, die eine Shell deuten würde,
    /// kommen gequotet in die Startzeile. Reine Zeichenkettenprüfung nach den Regeln von zsh
    /// und bash (Muster `[…]`, `=`-Erweiterung am Wortanfang) und PowerShell (`@` am
    /// Wortanfang): Außerhalb doppelter Anführungszeichen steht keines dieser Zeichen.
    void modelAndExtrasAreQuoted()
    {
        Template t;
        t.entries << Slot{Role::Worker, QStringLiteral("claude"), QStringLiteral("claude-opus-5-5[1m]"),
                          QStringLiteral("--permission-mode=plan =ls @args --a,b")};
        const Plan p = plan(QStringLiteral("/w/plain"), t, Hierarchy{}, env());
        QCOMPARE(p.sessions.size(), 1);
        const PlannedSession &s = p.sessions.first();
        QCOMPARE(s.baseLine, QStringLiteral(R"(claude --model "claude-opus-5-5[1m]" --permission-mode=plan "=ls" "@args" "--a,b")"));
        // Außerhalb der Anführungszeichen: kein [ ] und kein Wort, das mit = oder @ beginnt.
        QString outside;
        bool in = false;
        for (const QChar c : s.startLine) {
            if (c == QLatin1Char('"')) { in = !in; outside += QLatin1Char(' '); continue; }
            outside += in ? QLatin1Char('x') : c;
        }
        QVERIFY(!in);
        QVERIFY2(!outside.contains(QLatin1Char('[')) && !outside.contains(QLatin1Char(']')), qPrintable(outside));
        for (const QString &w : outside.split(QLatin1Char(' '), Qt::SkipEmptyParts))
            QVERIFY2(!w.startsWith(QLatin1Char('=')) && !w.startsWith(QLatin1Char('@')), qPrintable(w));
        // Die exakte Wiederherstellung erkennt dieselbe Zeile: Agent, vorgegebene Kennung,
        // und beim Fortsetzen bleibt das gequotete Modell stehen.
        QVERIFY(AgentRegistry::detect(s.startLine));
        QCOMPARE(AgentRegistry::sessionRefInLine(s.startLine), s.ref);
        const QString clean = AgentRegistry::cleanStartLine(s.startLine);
        QVERIFY2(clean.contains(QStringLiteral(R"(--model "claude-opus-5-5[1m]")")), qPrintable(clean));
        QVERIFY2(!clean.contains(s.ref), qPrintable(clean));
        const RestorePlan rp = AgentRegistry::restorePlan(s.startLine, ResumeMode::Reported, s.ref, QString(), false, true);
        QVERIFY2(rp.command.contains(QStringLiteral(R"(--model "claude-opus-5-5[1m]")")), qPrintable(rp.command));
    }

    void shellWordKeepsPlainWords()
    {
        for (const QString &w : {QStringLiteral("claude-opus-5-5"), QStringLiteral("a/b:c.d"), QStringLiteral("--x=1+3")})
            QCOMPARE(AgentRegistry::shellWord(w), w);
        QCOMPARE(AgentRegistry::shellWord(QStringLiteral("=x")), QStringLiteral("\"=x\""));
        QCOMPARE(AgentRegistry::shellWord(QStringLiteral("a@b")), QStringLiteral("\"a@b\""));
        QCOMPARE(AgentRegistry::shellWord(QStringLiteral("m[1m]")), QStringLiteral("\"m[1m]\""));
        QCOMPARE(AgentRegistry::shellWord(QStringLiteral("a,b")), QStringLiteral("\"a,b\""));
    }

    void fingerprintIgnoresRefsButNotState()
    {
        const Plan a = plan(QStringLiteral("/w/alpha"), defaultTemplate(), Hierarchy{}, env());
        const Plan b = plan(QStringLiteral("/w/alpha"), defaultTemplate(), Hierarchy{}, env());
        QVERIFY(a.sessions.first().ref != b.sessions.first().ref);
        QCOMPARE(a.fingerprint(), b.fingerprint());
        const Plan c = plan(QStringLiteral("/w/alpha"), defaultTemplate(), withAlpha(), env());
        QVERIFY(a.fingerprint() != c.fingerprint());
    }

    // --- Familie (QTMUX-170) ----------------------------------------------------

    /// Eine Vorlage von vorher hat keine Zeile für die Familie; eine andere Rolle nimmt sie nicht.
    void familyRowOfTheTemplate()
    {
        const Template t = defaultTemplate();
        QCOMPARE(t.family.role, Role::MetaCoordinator);
        Template back;
        QVERIFY(fromJson(R"({"format":"qtmux-roleset","version":1,"slots":[]})", &back));
        QCOMPARE(back.family, t.family);
        QVERIFY(fromJson(R"({"format":"qtmux-roleset","version":1,"slots":[],"family":{"role":"meta-coordinator","agent":"codex","model":"m"}})", &back));
        QCOMPARE(back.family.agentId, QStringLiteral("codex"));
        for (const char *bad : {R"({"role":"worker","agent":"claude"})", R"({"role":"meta-coordinator","agent":""})",
                                R"({"role":"meta-coordinator","agent":"claude","extraArgs":"; ls"})", "3"}) {
            const Template before = back;
            const QByteArray j = QByteArray(R"({"format":"qtmux-roleset","version":1,"slots":[],"family":)") + bad + "}";
            QString why;
            QVERIFY2(!fromJson(j, &back, &why) && !why.isEmpty(), bad);
            QCOMPARE(back, before);
        }
    }

    void familyDirectoryIsTheCommonParent_data()
    {
        QTest::addColumn<QStringList>("dirs");   // je Eintrag ein Projekt, „wt:“ = Worktree
        QTest::addColumn<QString>("expected");
        QTest::newRow("zwei Nachbarn") << QStringList{"/w/x/a", "/w/x/b"} << "/w/x";
        QTest::newRow("verschieden tief") << QStringList{"/w/x/a", "/w/x/tief/b"} << "/w/x";
        QTest::newRow("gleicher Anfang im Namen") << QStringList{"/w/x/ab/a", "/w/x/abc/b"} << "/w/x";
        QTest::newRow("ein Projekt") << QStringList{"/w/x/a"} << "/w/x";
        QTest::newRow("eines im anderen") << QStringList{"/w/x/a", "/w/x/a/b"} << "/w/x";
        QTest::newRow("Worktree zählt nicht mit") << QStringList{"/w/x/a", "wt:/anders/b;/w/x/b"} << "/w/x";
        QTest::newRow("nur Worktrees") << QStringList{"wt:/w/y/a", "wt:/w/y/b"} << "/w/y";
        QTest::newRow("nur die Wurzel gemeinsam") << QStringList{"/w/a", "/v/b"} << "";
        QTest::newRow("direkt an der Wurzel") << QStringList{"/a", "/b"} << "";
        QTest::newRow("Heimatverzeichnis") << QStringList{"/home/u/a", "/home/u/b"} << "";
        QTest::newRow("über dem Heimatverzeichnis") << QStringList{"/home/u/a", "/home/v/b"} << "";
        QTest::newRow("unter dem Heimatverzeichnis") << QStringList{"/home/u/p/a", "/home/u/p/b"} << "/home/u/p";
        QTest::newRow("Netz, eine Freigabe") << QStringList{"//server/share/a", "//server/share/b"} << "//server/share";
        QTest::newRow("Netz, zwei Freigaben") << QStringList{"//server/s1/a", "//server/s2/b"} << "";
        QTest::newRow("ohne Verzeichnis") << QStringList{""} << "";
        QTest::newRow("keine Projekte") << QStringList{} << "";
    }
    void familyDirectoryIsTheCommonParent()
    {
        QFETCH(QStringList, dirs);
        QFETCH(QString, expected);
        Hierarchy h;
        h.upsertFamily({"F", "Familie"});
        for (int i = 0; i < dirs.size(); ++i) {
            Project p;
            p.id = p.name = QStringLiteral("P%1").arg(i);
            p.familyId = QStringLiteral("F");
            for (QString d : dirs.at(i).split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
                const bool wt = d.startsWith(QLatin1String("wt:"));
                p.dirs << ProjectDir{wt ? d.mid(3) : d, wt ? DirKind::Worktree : DirKind::GitRoot};
            }
            h.upsertProject(p);
        }
        Project other;   // gehört nicht zur Familie
        other.id = other.name = QStringLiteral("X");
        other.dirs << ProjectDir{QStringLiteral("/z/x"), DirKind::GitRoot};
        h.upsertProject(other);
        QCOMPARE(familyDirectory(h, "F", env()), expected);
        QCOMPARE(familyDirectory(h, {}, env()), QString());
    }

    void familyPlan()
    {
        Hierarchy h;
        h.upsertFamily({"F", "Werkzeuge"});
        Project a;
        a.id = a.name = QStringLiteral("A");
        a.familyId = QStringLiteral("F");
        a.dirs << ProjectDir{QStringLiteral("/w/x/a"), DirKind::GitRoot};
        h.upsertProject(a);
        Plan p = planFamily("F", {}, defaultTemplate(), h, env());
        QVERIFY(p.executable());
        QCOMPARE(p.dir, QStringLiteral("/w/x"));
        QCOMPARE(p.sessions.size(), 1);
        QCOMPARE(p.sessions.first().role, Role::MetaCoordinator);
        QCOMPARE(p.sessions.first().title, QStringLiteral("Werkzeuge ") + rolebrief::roleName(Role::MetaCoordinator));
        QVERIFY(p.sessions.first().startLine.contains(p.sessions.first().ref));
        QVERIFY(p.dirs.isEmpty() && p.projectId.isEmpty());
        QCOMPARE(p.fingerprint(), planFamily("F", "/w/x", defaultTemplate(), h, env()).fingerprint());
        QVERIFY(p.fingerprint() != planFamily("F", "/w/y", defaultTemplate(), h, env()).fingerprint());
        // Heimat und Wurzel: nie vorgeschlagen, gewählt aber erlaubt, mit Hinweis.
        for (const char *dir : {"/home/u", "/"}) {
            p = planFamily("F", dir, defaultTemplate(), h, env());
            QVERIFY(p.executable() && has(p, Problem::HomeOrRoot));
        }
        p = planFamily("F", "/fehlt", defaultTemplate(), h, env());
        QVERIFY(!p.executable() && has(p, Problem::NoDirectory));
        QVERIFY(has(planFamily("G", "/w/x", defaultTemplate(), h, env()), Problem::NoFamily));
        a.dirs.clear();
        h.upsertProject(a);
        p = planFamily("F", {}, defaultTemplate(), h, env());
        QVERIFY(!p.executable() && has(p, Problem::ChooseDirectory));
        // Schon besetzt: übersprungen und genannt.
        h.setMembership({"c-old", {NodeKind::Family, "F"}, Role::MetaCoordinator, {}});
        p = planFamily("F", "/w/x", defaultTemplate(), h, env());
        QVERIFY(!p.executable() && has(p, Problem::MetaCoordinatorExists, 0) && p.sessions.first().skipped);
        QVERIFY(issueText(p.issues.first()).contains(QStringLiteral("#42")));
        QVERIFY(p.sessions.first().startLine.isEmpty());
        // Ein Netzpfad wird beim Planen nicht angesehen.
        h.clearMembership("c-old");
        Environment e = env();
        e.isDirectory = [](const QString &d) { if (d.startsWith("//")) qFatal("Netzpfad angefasst"); return true; };
        p = planFamily("F", "//server/share/x", defaultTemplate(), h, e);
        QVERIFY(p.dirUnchecked && p.executable());
    }
};

QTEST_GUILESS_MAIN(TestRoleSet)
#include "tst_roleset.moc"
