#include <QtTest>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "Hierarchy.h"
#include "RoleAccess.h"

using namespace qtmux::hierarchy;
using namespace qtmux::roleaccess;

/// Tests der Rechte je Rolle (QTMUX-167, Stufe 2): die Regel `decide`, die Auskunft `whoAmI`
/// und die Team-Liste. Ohne Platte, ohne Server.
///
/// Der Bestand für die Tabellen (`fixture()`):
///
///   Familie F1 ── m1 Meta-Coordinator, fr Reviewer, ft Tester   (an der Familie selbst)
///     ├─ Projekt P1 ── c1 Coordinator, w1 Worker, w1b Worker, r1 Reviewer, t1 Tester,
///     │                n1 ohne Rolle
///     └─ Projekt P2 ── c2 Coordinator, w2 Worker
///   Familie F2 ── m2 Meta-Coordinator
///     └─ Projekt P3 ── c3 Coordinator, w3 Worker
///   u  ── eine Sitzung ohne Zugehörigkeit
///
/// Aus Sicht von w1 liegen damit alle verlangten Lagen vor: selbst (w1), gleicher Knoten
/// (c1, w1b, r1, t1, n1), anderes Projekt derselben Familie (c2, w2), andere Familie (m2, c3,
/// w3), ohne Zugehörigkeit (u); dazu die Familie darüber (m1, fr, ft).
class TestRoleAccess : public QObject {
    Q_OBJECT

    static Membership member(const QString &uid, NodeKind kind, const QString &node, Role role,
                             const QString &profile = QString()) {
        return Membership{uid, NodeRef{kind, node}, role, profile};
    }
    static Project project(const QString &id, const QString &family, int max = 0) {
        Project p;
        p.id = id;
        p.name = QStringLiteral("Projekt ") + id;
        p.shortName = id;
        p.familyId = family;
        p.maxSessions = max;
        return p;
    }

    static Hierarchy fixture() {
        Hierarchy h;
        h.upsertFamily({"F1", "Familie eins"});
        h.upsertFamily({"F2", "Familie zwei"});
        h.upsertProject(project("P1", "F1"));
        h.upsertProject(project("P2", "F1"));
        h.upsertProject(project("P3", "F2"));
        const auto P = NodeKind::Project;
        const auto F = NodeKind::Family;
        h.setMembership(member("m1", F, "F1", Role::MetaCoordinator));
        h.setMembership(member("fr", F, "F1", Role::Reviewer));
        h.setMembership(member("ft", F, "F1", Role::Tester));
        h.setMembership(member("c1", P, "P1", Role::Coordinator));
        h.setMembership(member("w1", P, "P1", Role::Worker));
        h.setMembership(member("w1b", P, "P1", Role::Worker));
        h.setMembership(member("r1", P, "P1", Role::Reviewer, "intern"));
        h.setMembership(member("t1", P, "P1", Role::Tester));
        h.setMembership(member("n1", P, "P1", Role::None));
        h.setMembership(member("c2", P, "P2", Role::Coordinator));
        h.setMembership(member("w2", P, "P2", Role::Worker));
        h.setMembership(member("m2", F, "F2", Role::MetaCoordinator));
        h.setMembership(member("c3", P, "P3", Role::Coordinator));
        h.setMembership(member("w3", P, "P3", Role::Worker));
        return h;
    }

    /// Spalten der Sitzungstabelle, in dieser Reihenfolge.
    static QStringList columns() {
        return {"m1", "fr", "ft", "c1", "w1", "w1b", "r1", "t1", "n1",
                "c2", "w2", "m2", "c3", "w3", "u"};
    }

    static Caller callerFor(const QString &name) {
        if (name == QLatin1String("human")) return Caller::human();
        if (name == QLatin1String("unknown")) return Caller::unrecognized();
        return Caller::session(name);
    }

    static Action actionFor(const QString &key) {
        for (const Action a : allActions())
            if (actionKey(a) == key) return a;
        qFatal("unbekannte Handlung %s", qPrintable(key));
    }

    /// Die Rechte-Tabelle für Ziele, die Sitzungen sind.
    static QList<std::array<const char *, 3>> sessionRows() {
        // j = erlaubt, . = abgelehnt. Spalten wie columns():
        //            m1 fr ft c1 w1 w1b r1 t1 n1 c2 w2 m2 c3 w3 u
        const QList<std::array<const char *, 3>> rows{
            // Der Mensch, ein nicht erkannter Aufrufer, eine Sitzung ohne Zugehörigkeit und eine
            // „ohne Rolle“ an P1: alles wie heute (Bestandsschutz).
            {"human",   "view",         "jjjjjjjjjjjjjjj"},
            {"human",   "read-screen",  "jjjjjjjjjjjjjjj"},
            {"human",   "send-input",   "jjjjjjjjjjjjjjj"},
            {"human",   "send-message", "jjjjjjjjjjjjjjj"},
            {"human",   "close-session","jjjjjjjjjjjjjjj"},
            {"human",   "arrange",      "jjjjjjjjjjjjjjj"},
            {"human",   "report-self",  "jjjjjjjjjjjjjjj"},
            {"unknown", "view",         "jjjjjjjjjjjjjjj"},
            {"unknown", "read-screen",  "jjjjjjjjjjjjjjj"},
            {"unknown", "send-input",   "jjjjjjjjjjjjjjj"},
            {"unknown", "send-message", "jjjjjjjjjjjjjjj"},
            {"unknown", "close-session","jjjjjjjjjjjjjjj"},
            {"unknown", "arrange",      "jjjjjjjjjjjjjjj"},
            {"unknown", "report-self",  "jjjjjjjjjjjjjjj"},
            {"u",       "view",         "jjjjjjjjjjjjjjj"},
            {"u",       "read-screen",  "jjjjjjjjjjjjjjj"},
            {"u",       "send-input",   "jjjjjjjjjjjjjjj"},
            {"u",       "send-message", "jjjjjjjjjjjjjjj"},
            {"u",       "close-session","jjjjjjjjjjjjjjj"},
            {"u",       "arrange",      "jjjjjjjjjjjjjjj"},
            {"u",       "report-self",  "jjjjjjjjjjjjjjj"},
            {"n1",      "view",         "jjjjjjjjjjjjjjj"},
            {"n1",      "read-screen",  "jjjjjjjjjjjjjjj"},
            {"n1",      "send-input",   "jjjjjjjjjjjjjjj"},
            {"n1",      "send-message", "jjjjjjjjjjjjjjj"},
            {"n1",      "close-session","jjjjjjjjjjjjjjj"},
            {"n1",      "arrange",      "jjjjjjjjjjjjjjj"},
            {"n1",      "report-self",  "jjjjjjjjjjjjjjj"},
            //            m1 fr ft c1 w1 w1b r1 t1 n1 c2 w2 m2 c3 w3 u
            // Worker: nur sich selbst; meldet nach oben an c1.
            {"w1",      "view",         "....j.........."},
            {"w1",      "read-screen",  "....j.........."},
            {"w1",      "send-input",   "....j.........."},
            {"w1",      "send-message", "...jj.........."},
            {"w1",      "close-session","....j.........."},
            {"w1",      "arrange",      "....j.........."},
            {"w1",      "report-self",  "....j.........."},
            // Reviewer und Tester an P1: sehen und lesen P1, steuern nichts, melden an c1.
            {"r1",      "view",         "...jjjjjj......"},
            {"r1",      "read-screen",  "...jjjjjj......"},
            {"r1",      "send-input",   "......j........"},
            {"r1",      "send-message", "...j..j........"},
            {"r1",      "close-session","......j........"},
            {"r1",      "arrange",      "......j........"},
            {"r1",      "report-self",  "......j........"},
            {"t1",      "view",         "...jjjjjj......"},
            {"t1",      "read-screen",  "...jjjjjj......"},
            {"t1",      "send-input",   ".......j......."},
            {"t1",      "send-message", "...j...j......."},
            {"t1",      "close-session",".......j......."},
            {"t1",      "arrange",      ".......j......."},
            {"t1",      "report-self",  ".......j......."},
            //            m1 fr ft c1 w1 w1b r1 t1 n1 c2 w2 m2 c3 w3 u
            // Coordinator: sein Projekt ganz; meldet an m1.
            {"c1",      "view",         "...jjjjjj......"},
            {"c1",      "read-screen",  "...jjjjjj......"},
            {"c1",      "send-input",   "...jjjjjj......"},
            {"c1",      "send-message", "j..jjjjjj......"},
            {"c1",      "close-session","...jjjjjj......"},
            {"c1",      "arrange",      "...jjjjjj......"},
            {"c1",      "report-self",  "...j..........."},
            // Meta-Coordinator: sieht die ganze Familie, steuert nur c1 und c2, schreibt dazu
            // den Sitzungen an der Familie (Vorgabe F6).
            {"m1",      "view",         "jjjjjjjjjjj...."},
            {"m1",      "read-screen",  "jjjjjjjjjjj...."},
            {"m1",      "send-input",   "j..j.....j....."},
            {"m1",      "send-message", "jjjj.....j....."},
            {"m1",      "close-session","j..j.....j....."},
            {"m1",      "arrange",      "j..j.....j....."},
            {"m1",      "report-self",  "j.............."},
            // Reviewer und Tester an der Familie: sehen die Familie selbst (Vorgabe F7),
            // melden an m1.
            {"fr",      "view",         "jjj............"},
            {"fr",      "read-screen",  "jjj............"},
            {"fr",      "send-input",   ".j............."},
            {"fr",      "send-message", "jj............."},
            {"fr",      "close-session",".j............."},
            {"fr",      "arrange",      ".j............."},
            {"fr",      "report-self",  ".j............."},
            {"ft",      "view",         "jjj............"},
            {"ft",      "read-screen",  "jjj............"},
            {"ft",      "send-input",   "..j............"},
            {"ft",      "send-message", "j.j............"},
            {"ft",      "close-session","..j............"},
            {"ft",      "arrange",      "..j............"},
            {"ft",      "report-self",  "..j............"},
        };
        return rows;
    }

    static QStringList tableCallers() {
        return {"human", "unknown", "u", "n1", "w1", "r1", "t1", "c1", "m1", "fr", "ft"};
    }

    static QStringList uids(const QJsonArray &a) {
        QStringList out;
        for (const QJsonValue &v : a) out.append(v.toObject().value("uid").toString());
        return out;
    }

private slots:
    // --- Die Rechte-Tabelle -------------------------------------------------

    void sessionTable_data() {
        QTest::addColumn<QString>("caller");
        QTest::addColumn<QString>("action");
        QTest::addColumn<QString>("expected");
        for (const auto &r : sessionRows())
            QTest::addRow("%s %s", r[0], r[1]) << QString::fromLatin1(r[0])
                                               << QString::fromLatin1(r[1])
                                               << QString::fromLatin1(r[2]);
    }

    void sessionTable() {
        QFETCH(QString, caller);
        QFETCH(QString, action);
        QFETCH(QString, expected);
        const Hierarchy h = fixture();
        const QStringList cols = columns();
        QCOMPARE(expected.size(), cols.size());
        QString got;
        for (const QString &t : cols)
            got += decide(h, callerFor(caller), actionFor(action), Target::session(t)).allowed
                       ? QLatin1Char('j') : QLatin1Char('.');
        QCOMPARE(got, expected);
    }

    /// Die Tabelle deckt ALLE Kombinationen ab: jede Rolle als Aufrufer (dazu der Mensch, ein
    /// nicht erkannter Aufrufer, eine Sitzung ohne Zugehörigkeit), je jede Handlung mit
    /// Sitzungsziel, und das genau einmal.
    void sessionTableIsComplete() {
        const Hierarchy h = fixture();
        QSet<Role> roles;
        for (const QString &c : tableCallers())
            if (auto m = h.membershipOf(c)) roles.insert(m->role);
        for (const Role r : allRoles())
            QVERIFY2(roles.contains(r), qPrintable(roleKey(r)));
        const QStringList sessionActions{"view", "read-screen", "send-input", "send-message",
                                         "close-session", "arrange", "report-self"};
        QSet<QString> seen;
        for (const auto &r : sessionRows()) {
            const QString k = QString::fromLatin1(r[0]) + u' ' + QString::fromLatin1(r[1]);
            QVERIFY2(!seen.contains(k), qPrintable(k));
            seen.insert(k);
        }
        for (const QString &c : tableCallers())
            for (const QString &a : sessionActions)
                QVERIFY2(seen.contains(c + u' ' + a), qPrintable(c + u' ' + a));
        QCOMPARE(seen.size(), tableCallers().size() * sessionActions.size());
    }

    void nodeTable_data() {
        QTest::addColumn<QString>("caller");
        QTest::addColumn<QString>("expected");
        // Handlungen ohne Sitzungsziel. Spalten:
        //   erschaffen an P1 · an P2 · an F1 · an keinem Knoten · Auskunft ohne Ziel ·
        //   eigene Angabe ohne Ziel · Aufbau ändern · globale Einstellung
        const QList<std::array<const char *, 2>> rows{
            {"human",   "jjjjjjjj"},
            {"unknown", "jjjjjj.j"},
            {"u",       "jjjjjj.j"},
            {"n1",      "jjjjjj.j"},
            {"w1",      "....jj.."},
            {"r1",      "....jj.."},
            {"t1",      "....jj.."},
            {"c1",      "j...jj.."},
            {"m1",      "....jj.."},
            {"fr",      "....jj.."},
            {"ft",      "....jj.."},
        };
        for (const auto &r : rows)
            QTest::addRow("%s", r[0]) << QString::fromLatin1(r[0]) << QString::fromLatin1(r[1]);
    }

    void nodeTable() {
        QFETCH(QString, caller);
        QFETCH(QString, expected);
        const Hierarchy h = fixture();
        const Caller c = callerFor(caller);
        const QList<std::pair<Action, Target>> cols{
            {Action::CreateSession, Target::atNode({NodeKind::Project, "P1"})},
            {Action::CreateSession, Target::atNode({NodeKind::Project, "P2"})},
            {Action::CreateSession, Target::atNode({NodeKind::Family, "F1"})},
            {Action::CreateSession, Target::none()},
            {Action::View, Target::none()},
            {Action::ReportSelf, Target::none()},
            {Action::ChangeStructure, Target::none()},
            {Action::ChangeGlobalSetting, Target::none()},
        };
        QString got;
        for (const auto &[a, t] : cols)
            got += decide(h, c, a, t).allowed ? QLatin1Char('j') : QLatin1Char('.');
        QCOMPARE(got, expected);
    }

    // --- Bestandsschutz je Handlungsart ---------------------------------------

    void bestandsschutz_data() {
        QTest::addColumn<int>("action");
        for (const Action a : allActions())
            QTest::addRow("%s", qPrintable(actionKey(a))) << int(a);
    }

    /// Heute gibt es keinen Bestand: Jede Sitzung ist ohne Zugehörigkeit. Dann muss jede
    /// Handlung erlaubt sein, die es heute gibt, an jedem passenden Ziel. Einzige Ausnahme:
    /// den Aufbau ändert nur der Mensch (es gibt ihn heute nicht).
    void bestandsschutz() {
        QFETCH(int, action);
        const Action a = Action(action);
        const Hierarchy empty;
        const Hierarchy full = fixture();
        const QList<Target> targets =
            a == Action::CreateSession
                ? QList<Target>{Target::none(), Target::atNode({NodeKind::Project, "P1"})}
            : (a == Action::ChangeStructure || a == Action::ChangeGlobalSetting
               || a == Action::View || a == Action::ReportSelf)
                ? QList<Target>{Target::none(), Target::session("s2")}
                : QList<Target>{Target::session("s1"), Target::session("s2"),
                                Target::session("c1"), Target::session("w3")};
        for (const Hierarchy *h : {&empty, &full}) {
            for (const Caller &c : {Caller::session("s1"), Caller::unrecognized(),
                                    Caller::session("n1")}) {
                for (const Target &t : targets) {
                    const Decision d = decide(*h, c, a, t);
                    if (a == Action::ChangeStructure) {
                        QVERIFY(!d.allowed);
                        QCOMPARE(d.reason, Reason::StructureHumanOnly);
                    } else {
                        QVERIFY2(d.allowed, qPrintable(reasonKey(d.reason)));
                    }
                }
            }
            QVERIFY(decide(*h, Caller::human(), a,
                           a == Action::CreateSession ? Target::none()
                           : (a == Action::View || a == Action::ReportSelf
                              || a == Action::ChangeStructure || a == Action::ChangeGlobalSetting)
                               ? Target::none()
                               : Target::session("s2"))
                        .allowed);
        }
    }

    // --- Grundschlüssel -------------------------------------------------------

    void reasons_data() {
        QTest::addColumn<QString>("caller");
        QTest::addColumn<int>("action");
        QTest::addColumn<QString>("target");     // Sitzung, "node:P2" oder leer
        QTest::addColumn<QString>("reason");
        const auto row = [](const char *name, const char *c, Action a, const char *t, const char *r) {
            QTest::newRow(name) << QString::fromLatin1(c) << int(a) << QString::fromLatin1(t)
                                << QString::fromLatin1(r);
        };
        row("worker sieht Nachbarn nicht", "w1", Action::View, "w1b", "not-visible");
        row("reviewer sendet keine Eingabe", "r1", Action::SendInput, "w1", "not-controllable");
        row("meta steuert keinen Worker", "m1", Action::SendInput, "w1", "not-controllable");
        row("coordinator greift nicht in fremdes Projekt", "c1", Action::SendInput, "w2",
            "not-controllable");
        row("coordinator sieht fremdes Projekt nicht", "c1", Action::View, "c2", "not-visible");
        row("meta sieht fremde Familie nicht", "m1", Action::ReadScreen, "c3", "not-visible");
        row("worker an worker", "w1", Action::SendMessage, "w1b", "message-outside-chain");
        row("reviewer an worker", "r1", Action::SendMessage, "w1", "message-outside-chain");
        row("eigene Angabe fremd", "w1", Action::ReportSelf, "c1", "only-for-self");
        row("ziel ohne Zugehoerigkeit", "c1", Action::ReadScreen, "u", "target-outside-hierarchy");
        row("coordinator erschafft fremd", "c1", Action::CreateSession, "node:P2",
            "create-not-permitted");
        row("worker erschafft", "w1", Action::CreateSession, "node:P1", "create-not-permitted");
        row("aufbau aus Sitzung", "c1", Action::ChangeStructure, "", "structure-human-only");
        row("aufbau ohne Zugehoerigkeit", "u", Action::ChangeStructure, "", "structure-human-only");
        row("design aus Rolle", "m1", Action::ChangeGlobalSetting, "", "global-setting-human-only");
        row("lesen ohne Ziel", "human", Action::ReadScreen, "", "bad-target");
        row("sehen mit Knoten", "human", Action::View, "node:P1", "bad-target");
        row("erschaffen an Sitzung", "human", Action::CreateSession, "w1", "bad-target");
    }

    void reasons() {
        QFETCH(QString, caller);
        QFETCH(int, action);
        QFETCH(QString, target);
        QFETCH(QString, reason);
        Target t = Target::none();
        if (target.startsWith(QLatin1String("node:")))
            t = Target::atNode({NodeKind::Project, target.mid(5)});
        else if (!target.isEmpty())
            t = Target::session(target);
        const Decision d = decide(fixture(), callerFor(caller), Action(action), t);
        QVERIFY(!d.allowed);
        QCOMPARE(reasonKey(d.reason), reason);
        QCOMPARE(d.toJson().value("reason").toString(), reason);
    }

    void allowedHasNoReason() {
        const Decision d = decide(fixture(), Caller::session("c1"), Action::SendInput,
                                  Target::session("w1"));
        QVERIFY(d.allowed);
        QCOMPARE(d.reason, Reason::None);
    }

    /// Der Protokolleintrag nennt Rolle und Knoten beider Seiten.
    void decisionCarriesPlacements() {
        const Decision d = decide(fixture(), Caller::session("w1"), Action::ReadScreen,
                                  Target::session("c2"));
        const QJsonObject o = d.toJson();
        QCOMPARE(o.value("allowed").toBool(), false);
        QCOMPARE(o.value("callerKind").toString(), QStringLiteral("session"));
        QCOMPARE(o.value("caller").toObject().value("role").toString(), QStringLiteral("worker"));
        QCOMPARE(o.value("caller").toObject().value("node").toObject().value("id").toString(),
                 QStringLiteral("P1"));
        QCOMPARE(o.value("target").toObject().value("role").toString(),
                 QStringLiteral("coordinator"));
        QCOMPARE(o.value("target").toObject().value("node").toObject().value("kind").toString(),
                 QStringLiteral("project"));
        QCOMPARE(o.value("target").toObject().value("node").toObject().value("id").toString(),
                 QStringLiteral("P2"));
        // Ziel ohne Zugehörigkeit: member false, kein Knoten.
        const QJsonObject u = decide(fixture(), Caller::session("w1"), Action::View,
                                     Target::session("u")).toJson();
        QCOMPARE(u.value("target").toObject().value("member").toBool(), false);
        QVERIFY(!u.value("target").toObject().contains("node"));
    }

    // --- Höchstzahl ---------------------------------------------------------

    void sessionLimit_data() {
        QTest::addColumn<int>("max");
        QTest::addColumn<bool>("allowed");
        // P1 hat sechs Sitzungen (c1, w1, w1b, r1, t1, n1).
        QTest::newRow("ohne Höchstzahl") << 0 << true;
        QTest::newRow("Platz für eine") << 7 << true;
        QTest::newRow("genau erreicht") << 6 << false;
        QTest::newRow("überschritten") << 3 << false;
    }

    void sessionLimit() {
        QFETCH(int, max);
        QFETCH(bool, allowed);
        Hierarchy h = fixture();
        h.upsertProject(project("P1", "F1", max));
        const Decision d = decide(h, Caller::session("c1"), Action::CreateSession,
                                  Target::atNode({NodeKind::Project, "P1"}));
        QCOMPARE(d.allowed, allowed);
        if (!allowed)
            QCOMPARE(d.reason, Reason::SessionLimitReached);
        // Die Höchstzahl gilt dem Coordinator; der Mensch erschafft trotzdem.
        QVERIFY(decide(h, Caller::human(), Action::CreateSession,
                       Target::atNode({NodeKind::Project, "P1"})).allowed);
    }

    // --- Grenzfälle der Befehlskette ----------------------------------------

    /// Zwei Coordinators in P1 (Befund in check()): Der Worker darf an beide melden (F8);
    /// jeder Coordinator steuert weiter sein Projekt.
    void ambiguousSuperior() {
        Hierarchy h = fixture();
        h.setMembership(member("c1b", NodeKind::Project, "P1", Role::Coordinator));
        QCOMPARE(h.superiorOf("w1").irregularity, Superior::Irregularity::Ambiguous);
        QVERIFY(decide(h, Caller::session("w1"), Action::SendMessage, Target::session("c1")).allowed);
        QVERIFY(decide(h, Caller::session("w1"), Action::SendMessage, Target::session("c1b")).allowed);
        QVERIFY(!decide(h, Caller::session("w1"), Action::SendMessage, Target::session("c2")).allowed);
        QVERIFY(decide(h, Caller::session("c1b"), Action::SendInput, Target::session("w1")).allowed);
    }

    /// P2 ohne Coordinator: Der Worker hat niemanden, an den er meldet (der Mensch ist keine
    /// Sitzung); eigene Angaben gehen weiter.
    void vacantSuperior() {
        Hierarchy h = fixture();
        h.clearMembership("c2");
        QCOMPARE(h.superiorOf("w2").irregularity, Superior::Irregularity::Vacant);
        for (const QString &t : columns())
            if (t != QLatin1String("w2"))
                QVERIFY2(!decide(h, Caller::session("w2"), Action::SendMessage,
                                 Target::session(t)).allowed, qPrintable(t));
        QVERIFY(decide(h, Caller::session("w2"), Action::ReportSelf, Target::none()).allowed);
    }

    /// Coordinator eines Projekts ohne Familie: Vorgesetzter ist der Mensch; an m1 nicht.
    void coordinatorWithoutFamily() {
        Hierarchy h = fixture();
        h.upsertProject(project("P4", QString()));
        h.setMembership(member("c4", NodeKind::Project, "P4", Role::Coordinator));
        QVERIFY(!decide(h, Caller::session("c4"), Action::SendMessage, Target::session("m1")).allowed);
        QVERIFY(!decide(h, Caller::session("m1"), Action::SendInput, Target::session("c4")).allowed);
        QVERIFY(!decide(h, Caller::session("m1"), Action::View, Target::session("c4")).allowed);
    }

    /// Eine Rolle am falschen oder an einem verschwundenen Knoten trägt nur Rechte über sich.
    void misplacedOrUnknownNodeOnlySelf() {
        Hierarchy h = fixture();
        h.setMembership(member("cf", NodeKind::Family, "F1", Role::Coordinator));   // falscher Knoten
        h.setMembership(member("wx", NodeKind::Project, "weg", Role::Worker));      // Knoten fehlt
        h.setMembership(member("cx", NodeKind::Project, "weg", Role::Coordinator));
        QVERIFY(!decide(h, Caller::session("cf"), Action::View, Target::session("m1")).allowed);
        QVERIFY(!decide(h, Caller::session("cf"), Action::CreateSession,
                        Target::atNode({NodeKind::Family, "F1"})).allowed);
        QVERIFY(decide(h, Caller::session("cf"), Action::View, Target::session("cf")).allowed);
        QVERIFY(!decide(h, Caller::session("cx"), Action::SendInput, Target::session("wx")).allowed);
        QVERIFY(!decide(h, Caller::session("cx"), Action::CreateSession,
                        Target::atNode({NodeKind::Project, "weg"})).allowed);
    }

    // --- Auskunft „wer bin ich“ ---------------------------------------------

    void whoAmIWorker() {
        const QJsonObject o = whoAmI(fixture(), Caller::session("w1"));
        QCOMPARE(o.value("caller").toString(), QStringLiteral("session"));
        QCOMPARE(o.value("member").toBool(), true);
        QCOMPARE(o.value("role").toString(), QStringLiteral("worker"));
        const QJsonObject node = o.value("node").toObject();
        QCOMPARE(node.value("kind").toString(), QStringLiteral("project"));
        QCOMPARE(node.value("id").toString(), QStringLiteral("P1"));
        QCOMPARE(node.value("name").toString(), QStringLiteral("Projekt P1"));
        QCOMPARE(o.value("project").toObject().value("shortName").toString(), QStringLiteral("P1"));
        QCOMPARE(o.value("family").toObject().value("id").toString(), QStringLiteral("F1"));
        const QJsonObject sup = o.value("superior").toObject();
        QCOMPARE(sup.value("kind").toString(), QStringLiteral("session"));
        QCOMPARE(sup.value("sessionUid").toString(), QStringLiteral("c1"));
        QCOMPARE(sup.value("irregularity").toString(), QStringLiteral("none"));

        const QJsonObject r = o.value("rights").toObject();
        const auto scope = [&r](const char *a, const char *s) {
            return r.value(QLatin1String(a)).toObject().value(QLatin1String(s)).toString();
        };
        QCOMPARE(scope("view", "self"), QStringLiteral("yes"));
        QCOMPARE(scope("view", "node"), QStringLiteral("no"));
        QCOMPARE(scope("view", "other"), QStringLiteral("no"));
        QCOMPARE(scope("view", "general"), QStringLiteral("yes"));
        QCOMPARE(scope("send-input", "self"), QStringLiteral("yes"));
        QCOMPARE(scope("send-input", "node"), QStringLiteral("no"));
        QCOMPARE(scope("send-message", "node"), QStringLiteral("some"));   // nur der Coordinator
        QCOMPARE(scope("send-message", "other"), QStringLiteral("no"));
        QCOMPARE(scope("create-session", "node"), QStringLiteral("no"));
        QCOMPARE(scope("change-structure", "general"), QStringLiteral("no"));
        QCOMPARE(scope("change-global-setting", "general"), QStringLiteral("no"));
        // Jede Handlungsart steht drin.
        for (const Action a : allActions())
            QVERIFY2(r.contains(actionKey(a)), qPrintable(actionKey(a)));
    }

    void whoAmICoordinatorAndMeta() {
        const Hierarchy h = fixture();
        const QJsonObject c = whoAmI(h, Caller::session("c1")).value("rights").toObject();
        const auto sc = [](const QJsonObject &r, const char *a, const char *s) {
            return r.value(QLatin1String(a)).toObject().value(QLatin1String(s)).toString();
        };
        QCOMPARE(sc(c, "send-input", "node"), QStringLiteral("yes"));
        QCOMPARE(sc(c, "send-input", "other"), QStringLiteral("no"));
        QCOMPARE(sc(c, "send-message", "other"), QStringLiteral("some"));   // nur m1
        QCOMPARE(sc(c, "create-session", "node"), QStringLiteral("yes"));
        QCOMPARE(sc(c, "create-session", "other"), QStringLiteral("no"));
        QCOMPARE(whoAmI(h, Caller::session("c1")).value("superior").toObject()
                     .value("sessionUid").toString(), QStringLiteral("m1"));

        const QJsonObject m = whoAmI(h, Caller::session("m1")).value("rights").toObject();
        QCOMPARE(sc(m, "view", "node"), QStringLiteral("yes"));     // alles an der Familie
        QCOMPARE(sc(m, "view", "other"), QStringLiteral("some"));   // Projekte der Familie, nicht fremde
        QCOMPARE(sc(m, "send-input", "node"), QStringLiteral("no"));
        QCOMPARE(sc(m, "send-input", "other"), QStringLiteral("some"));   // nur Coordinators
        QCOMPARE(whoAmI(h, Caller::session("m1")).value("superior").toObject()
                     .value("kind").toString(), QStringLiteral("human"));
    }

    void whoAmIReviewerProfile() {
        const QJsonObject o = whoAmI(fixture(), Caller::session("r1"));
        QCOMPARE(o.value("reviewProfile").toString(), QStringLiteral("intern"));
        QCOMPARE(o.value("rights").toObject().value("read-screen").toObject()
                     .value("node").toString(), QStringLiteral("yes"));
    }

    void whoAmIOutsideHierarchy() {
        for (const Caller &c : {Caller::session("u"), Caller::unrecognized(), Caller::human()}) {
            const QJsonObject o = whoAmI(fixture(), c);
            QCOMPARE(o.value("member").toBool(), false);
            QCOMPARE(o.value("role").toString(), QStringLiteral("none"));
            QVERIFY(o.value("node").isNull());
            QVERIFY(o.value("project").isNull());
            QCOMPARE(o.value("superior").toObject().value("kind").toString(), QStringLiteral("none"));
            const QJsonObject r = o.value("rights").toObject();
            for (const Action a : allActions()) {
                const QJsonObject s = r.value(actionKey(a)).toObject();
                QVERIFY2(!s.contains("node"), qPrintable(actionKey(a)));
                const bool structure = a == Action::ChangeStructure;
                const bool human = c.kind == Caller::Kind::Human;
                for (auto it = s.begin(); it != s.end(); ++it)
                    QCOMPARE(it.value().toString(),
                             structure && !human ? QStringLiteral("no") : QStringLiteral("yes"));
            }
        }
        QCOMPARE(whoAmI(fixture(), Caller::human()).value("caller").toString(),
                 QStringLiteral("human"));
    }

    void whoAmIIrregularSuperior() {
        Hierarchy h = fixture();
        h.clearMembership("c2");
        const QJsonObject s = whoAmI(h, Caller::session("w2")).value("superior").toObject();
        QCOMPARE(s.value("kind").toString(), QStringLiteral("human"));
        QCOMPARE(s.value("irregularity").toString(), QStringLiteral("vacant"));
    }

    /// whoAmI darf den Bestand nicht verändern (es probt in Kopien).
    void whoAmILeavesStoreAlone() {
        const Hierarchy h = fixture();
        const Hierarchy before = h;
        whoAmI(h, Caller::session("m1"));
        QVERIFY(h == before);
    }

    // --- Team-Liste ---------------------------------------------------------

    void teamWorkerSeesNoNeighbours() {
        const QJsonArray t = teamOf(fixture(), Caller::session("w1"));
        QCOMPARE(uids(t), QStringList{"w1"});
        // Auch whoAmI nennt keinen Nachbarn: nur den Vorgesetzten, und den als Stelle.
        const QJsonObject o = whoAmI(fixture(), Caller::session("w1"));
        const QByteArray text = QJsonDocument(o).toJson();
        for (const char *n : {"w1b", "r1", "t1", "n1", "c2", "w2"})
            QVERIFY2(!text.contains(QByteArray("\"") + n + "\""), n);
    }

    void teamOfOtherRoles() {
        const Hierarchy h = fixture();
        QCOMPARE(uids(teamOf(h, Caller::session("r1"))),
                 (QStringList{"c1", "n1", "r1", "t1", "w1", "w1b"}));
        QCOMPARE(uids(teamOf(h, Caller::session("c1"))),
                 (QStringList{"c1", "n1", "r1", "t1", "w1", "w1b"}));
        QCOMPARE(uids(teamOf(h, Caller::session("m1"))),
                 (QStringList{"c1", "c2", "fr", "ft", "m1", "n1", "r1", "t1", "w1", "w1b", "w2"}));
        QCOMPARE(uids(teamOf(h, Caller::session("fr"))), (QStringList{"fr", "ft", "m1"}));
        QCOMPARE(teamOf(h, Caller::session("u")).size(), 14);
        QCOMPARE(teamOf(h, Caller::human()).size(), 14);
        const QJsonObject first = teamOf(h, Caller::session("r1")).first().toObject();
        QCOMPARE(first.value("role").toString(), QStringLiteral("coordinator"));
        QCOMPARE(first.value("node").toObject().value("id").toString(), QStringLiteral("P1"));
    }

    void keysAreStable() {
        QStringList keys;
        for (const Action a : allActions()) keys.append(actionKey(a));
        QCOMPARE(keys, (QStringList{"view", "read-screen", "send-input", "send-message",
                                    "create-session", "close-session", "arrange",
                                    "change-structure", "change-global-setting", "report-self"}));
    }
};

QTEST_GUILESS_MAIN(TestRoleAccess)
#include "tst_roleaccess.moc"
