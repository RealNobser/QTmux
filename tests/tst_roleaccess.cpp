#include <QtTest>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <array>
#include <utility>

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
        // MSVC kennt qFatal nicht als „kehrt nie zurück“ (Warnung C4715); unerreichbar.
        return Action::View;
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
            {"c1",      "send-input",   "...jjj..j......"},   // D1: Prüfer nicht
            {"c1",      "send-message", "j..jjjjjj......"},
            {"c1",      "close-session","...jjj..j......"},
            {"c1",      "arrange",      "...jjj..j......"},
            {"c1",      "report-self",  "...j..........."},
            // Meta-Coordinator: sieht die ganze Familie, steuert nur c1 und c2, schreibt dazu
            // den Sitzungen an der Familie (entschieden F6).
            {"m1",      "view",         "jjjjjjjjjjj...."},
            {"m1",      "read-screen",  "jjjjjjjjjjj...."},
            {"m1",      "send-input",   "j..j.....j....."},
            {"m1",      "send-message", "jjjj.....j....."},
            {"m1",      "close-session","j..j.....j....."},
            {"m1",      "arrange",      "j..j.....j....."},
            {"m1",      "report-self",  "j.............."},
            // Reviewer und Tester an der Familie: sehen die Familie und ihre Projekte P1, P2
            // (entschieden F7), steuern nichts, melden an m1.
            {"fr",      "view",         "jjjjjjjjjjj...."},
            {"fr",      "read-screen",  "jjjjjjjjjjj...."},
            {"fr",      "send-input",   ".j............."},
            {"fr",      "send-message", "jj............."},
            {"fr",      "close-session",".j............."},
            {"fr",      "arrange",      ".j............."},
            {"fr",      "report-self",  ".j............."},
            {"ft",      "view",         "jjjjjjjjjjj...."},
            {"ft",      "read-screen",  "jjjjjjjjjjj...."},
            {"ft",      "send-input",   "..j............"},
            {"ft",      "send-message", "j.j............"},
            {"ft",      "close-session","..j............"},
            {"ft",      "arrange",      "..j............"},
            {"ft",      "report-self",  "..j............"},
            // Stufe 5 (QTMUX-170): die zweite Familie und ein zweites Projekt der ersten als
            // Aufrufer; nichts sickert von einer Familie in die andere.
            {"m2",      "view",         "...........jjj."},
            {"m2",      "read-screen",  "...........jjj."},
            {"m2",      "send-input",   "...........jj.."},
            {"m2",      "send-message", "...........jj.."},
            {"m2",      "close-session","...........jj.."},
            {"m2",      "arrange",      "...........jj.."},
            {"m2",      "report-self",  "...........j..."},
            {"c3",      "view",         "............jj."},
            {"c3",      "read-screen",  "............jj."},
            {"c3",      "send-input",   "............jj."},
            {"c3",      "send-message", "...........jjj."},
            {"c3",      "close-session","............jj."},
            {"c3",      "arrange",      "............jj."},
            {"c3",      "report-self",  "............j.."},
            {"w3",      "view",         ".............j."},
            {"w3",      "read-screen",  ".............j."},
            {"w3",      "send-input",   ".............j."},
            {"w3",      "send-message", "............jj."},
            {"w3",      "close-session",".............j."},
            {"w3",      "arrange",      ".............j."},
            {"w3",      "report-self",  ".............j."},
            {"c2",      "view",         ".........jj...."},
            {"c2",      "read-screen",  ".........jj...."},
            {"c2",      "send-input",   ".........jj...."},
            {"c2",      "send-message", "j........jj...."},
            {"c2",      "close-session",".........jj...."},
            {"c2",      "arrange",      ".........jj...."},
            {"c2",      "report-self",  ".........j....."},
        };
        return rows;
    }

    static QStringList tableCallers() {
        return {"human", "unknown", "u", "n1", "w1", "r1", "t1", "c1", "m1", "fr", "ft", "m2", "c3", "w3", "c2"};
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
            {"m2",      "....jj.."},
            {"c3",      "....jj.."},   // erschafft nur an P3 (nicht in den Spalten)
            {"w3",      "....jj.."},
            {"c2",      ".j..jj.."},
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
            : a == Action::Focus ? QList<Target>{Target::none()}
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
                           : (a == Action::View || a == Action::ReportSelf || a == Action::Focus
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

    /// Heißt etwas Echtes wie ein gedachter Knoten der Auskunft, ändert das keine Antwort.
    void whoAmIIsNotFooledByProbeNames_data() {
        QTest::addColumn<QString>("project");
        QTest::addColumn<QString>("family");
        QTest::addColumn<QString>("worker");
        for (const char *prefix : {"probe:", "probe2:"})
            for (const char *kind : {"-loose", "-foreign", "-sibling", "-family", "1", "7"}) {
                const QString id = QLatin1String(prefix) + QLatin1String(kind);
                QTest::newRow(qPrintable("Projekt " + id)) << id << "F" << "w";
                QTest::newRow(qPrintable("Familie " + id)) << "P" << id << "w";
                QTest::newRow(qPrintable("Sitzung " + id)) << "P" << "F" << id;
            }
    }
    void whoAmIIsNotFooledByProbeNames() {
        QFETCH(QString, project);
        QFETCH(QString, family);
        QFETCH(QString, worker);
        const auto rights = [](const QString &pid, const QString &fid, const QString &w, int caller) {
            Hierarchy h;
            h.upsertFamily({fid, "Familie"});
            h.upsertProject(TestRoleAccess::project(pid, fid));
            // Belegt den ersten Vorsatz; mit `probe2:` ist dann auch der nächste vergeben.
            h.upsertProject(TestRoleAccess::project("probe:-other", fid));
            const NodeRef p{NodeKind::Project, pid}, f{NodeKind::Family, fid};
            h.setMembership({"m", f, Role::MetaCoordinator, {}});
            h.setMembership({"c", p, Role::Coordinator, {}});
            h.setMembership({w, p, Role::Worker, {}});
            const QJsonObject o = whoAmI(h, Caller::session(QStringList{"m", "c", w}.at(caller)));
            return QJsonDocument(QJsonObject{{"rights", o.value("rights")}, {"superior", o.value("superior").toObject().value("kind")}}).toJson();
        };
        for (int caller = 0; caller < 3; ++caller)
            QCOMPARE(rights(project, family, worker, caller), rights("P", "F", "w", caller));
    }

    void whoAmICoordinatorAndMeta() {
        const Hierarchy h = fixture();
        const QJsonObject c = whoAmI(h, Caller::session("c1")).value("rights").toObject();
        const auto sc = [](const QJsonObject &r, const char *a, const char *s) {
            return r.value(QLatin1String(a)).toObject().value(QLatin1String(s)).toString();
        };
        QCOMPARE(sc(c, "send-input", "node"), QStringLiteral("some"));   // D1: nicht die Prüfer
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

    /// Stufe 5: Wer an der Familie eine Rolle hat, erfährt ihre Projekte, auch eines ohne
    /// Sitzung; fremde nie. Sitzungen eines Projekts und solche ohne Rolle nur den Namen.
    void whoAmIFamilyProjects() {
        Hierarchy h = fixture();
        h.upsertProject(project("P9", "F1"));   // ohne Sitzung
        h.upsertProject(project("P8", ""));
        h.setMembership(member("fn", NodeKind::Family, "F1", Role::None));
        const auto family = [&h](const char *uid) {
            return whoAmI(h, Caller::session(QString::fromLatin1(uid))).value("family").toObject();
        };
        for (const char *uid : {"m1", "fr", "ft"}) {
            QStringList ids;
            for (const QJsonValue &v : family(uid).value("projects").toArray()) ids << v.toObject().value("id").toString();
            QCOMPARE(ids, (QStringList{"P1", "P2", "P9"}));
        }
        QCOMPARE(family("m2").value("projects").toArray().size(), 1);
        for (const char *uid : {"c1", "w1", "r1", "fn"}) {
            QCOMPARE(family(uid).value("id").toString(), QStringLiteral("F1"));
            QVERIFY2(!family(uid).contains("projects"), uid);
        }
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

    /// Entschieden 2026-12-20: Ein Worker kennt Kennung und Rolle aller Sitzungen seines
    /// Projekts, aber ohne Recht zum Sehen oder Lesen und ohne neuen Nachrichtenweg.
    void teamWorkerKnowsHisProject() {
        const Hierarchy h = fixture();
        const QJsonArray t = teamOf(h, Caller::session("w1"));
        QCOMPARE(uids(t), (QStringList{"c1", "n1", "r1", "t1", "w1", "w1b"}));
        for (const QJsonValue &v : t) {
            const QJsonObject e = v.toObject();
            const QString uid = e.value("uid").toString();
            QCOMPARE(e.value("sameNode").toBool(), true);
            QCOMPARE(e.value("visible").toBool(), uid == QLatin1String("w1"));
            QCOMPARE(e.value("superior").toBool(), uid == QLatin1String("c1"));
        }
        for (const char *other : {"w1b", "r1", "t1", "c1"}) {
            QVERIFY(!decide(h, Caller::session("w1"), Action::ReadScreen, Target::session(other)).allowed);
            QVERIFY(!decide(h, Caller::session("w1"), Action::View, Target::session(other)).allowed);
        }
        // Nachrichten weiter nur nach oben (F5).
        QVERIFY(!decide(h, Caller::session("w1"), Action::SendMessage, Target::session("w1b")).allowed);
        QVERIFY(!decide(h, Caller::session("w1"), Action::SendMessage, Target::session("r1")).allowed);
        // Kein anderes Projekt: c2, w2 (P2), c3 (P3) erscheinen nicht.
        for (const char *n : {"c2", "w2", "c3", "w3", "m1"}) QVERIFY2(!uids(t).contains(n), n);
        // whoAmI nennt weiterhin keinen Nachbarn: nur den Vorgesetzten.
        const QByteArray text = QJsonDocument(whoAmI(h, Caller::session("w1"))).toJson();
        for (const char *n : {"w1b", "r1", "t1", "n1", "c2", "w2"})
            QVERIFY2(!text.contains(QByteArray("\"") + n + "\""), n);
        // Eine Sitzung „ohne Rolle“ kennt ohnehin alle (Bestandsschutz), aus eigenem Grund.
        QCOMPARE(teamOf(h, Caller::session("n1")).size(), 14);
    }

    /// Wer an der Familie hängt, kennt die Sitzungen an der Familie; ein Coordinator kennt
    /// seinen Meta-Coordinator nur als Vorgesetzten, nicht als „derselbe Knoten“.
    void teamSameNodeFlag() {
        const Hierarchy h = fixture();
        for (const QJsonValue &v : teamOf(h, Caller::session("c1"))) {
            const QJsonObject e = v.toObject();
            QCOMPARE(e.value("sameNode").toBool(), e.value("node").toObject().value("id").toString() == "P1");
        }
        for (const QJsonValue &v : teamOf(h, Caller::session("ft"))) {
            const QJsonObject e = v.toObject();
            QCOMPARE(e.value("sameNode").toBool(), e.value("node").toObject().value("id").toString() == "F1");
        }
    }

    void teamOfOtherRoles() {
        const Hierarchy h = fixture();
        QCOMPARE(uids(teamOf(h, Caller::session("r1"))),
                 (QStringList{"c1", "n1", "r1", "t1", "w1", "w1b"}));
        // Dazu sein Vorgesetzter m1 (F15), ohne Recht zum Sehen.
        QCOMPARE(uids(teamOf(h, Caller::session("c1"))),
                 (QStringList{"c1", "m1", "n1", "r1", "t1", "w1", "w1b"}));
        QVERIFY(!decide(h, Caller::session("c1"), Action::View, Target::session("m1")).allowed);
        QCOMPARE(uids(teamOf(h, Caller::session("m1"))),
                 (QStringList{"c1", "c2", "fr", "ft", "m1", "n1", "r1", "t1", "w1", "w1b", "w2"}));
        // Gemeinsame Prüfer an der Familie kennen und sehen auch die Projekte darin (F7),
        // nicht aber P3 (andere Familie) oder F2.
        QCOMPARE(uids(teamOf(h, Caller::session("fr"))),
                 (QStringList{"c1", "c2", "fr", "ft", "m1", "n1", "r1", "t1", "w1", "w1b", "w2"}));
        QCOMPARE(teamOf(h, Caller::session("u")).size(), 14);
        QCOMPARE(teamOf(h, Caller::human()).size(), 14);
        const QJsonObject first = teamOf(h, Caller::session("r1")).first().toObject();
        QCOMPARE(first.value("role").toString(), QStringLiteral("coordinator"));
        QCOMPARE(first.value("node").toObject().value("id").toString(), QStringLiteral("P1"));
    }

    // --- Nachbesserung ---------------------------------------------------------

    /// Befund 2: „alle, auch künftige“ ist für jede Rolle abgelehnt, ohne Rolle erlaubt.
    void unboundedTarget() {
        const Hierarchy h = fixture();
        for (const char *c : {"w1", "r1", "t1", "c1", "m1", "fr", "ft"}) {
            const Decision d = decide(h, Caller::session(c), Action::View, Target::unbounded());
            QVERIFY2(!d.allowed, c);
            QCOMPARE(d.reason, Reason::UnboundedTarget);
        }
        for (const Caller &c : {Caller::human(), Caller::unrecognized(), Caller::session("u"),
                                Caller::session("n1")})
            QVERIFY(decide(h, c, Action::View, Target::unbounded()).allowed);
        // Nur „sehen“ verträgt diese Zielart.
        QCOMPARE(decide(h, Caller::human(), Action::SendInput, Target::unbounded()).reason,
                 Reason::BadTarget);
        QCOMPARE(decide(h, Caller::human(), Action::ReportSelf, Target::unbounded()).reason,
                 Reason::BadTarget);
    }

    /// Befund 10: Eine leere Auflösung ist für eine Rolle eine Ablehnung, ohne Rolle erlaubt.
    void decideEachEmptyAndMixed() {
        const Hierarchy h = fixture();
        const Decision empty = decideEach(h, Caller::session("c1"), Action::Arrange, {});
        QVERIFY(!empty.allowed);
        QCOMPARE(empty.reason, Reason::EmptyTarget);
        QCOMPARE(empty.toJson().value("reason").toString(), QStringLiteral("empty-target"));
        for (const Caller &c : {Caller::human(), Caller::unrecognized(), Caller::session("u"),
                                Caller::session("n1")})
            QVERIFY(decideEach(h, c, Action::Arrange, {}).allowed);
        QVERIFY(decideEach(h, Caller::session("c1"), Action::Arrange, {"w1", "w1b"}).allowed);
        // Eine fremde Sitzung im Window genügt zur Ablehnung.
        const Decision mixed =
            decideEach(h, Caller::session("c1"), Action::Arrange, {"w1", "w2", "w1b"});
        QVERIFY(!mixed.allowed);
        QCOMPARE(mixed.reason, Reason::NotControllable);
        QCOMPARE(mixed.target.node.id, QStringLiteral("P2"));
        // Die Gestalt bleibt geprüft, auch wenn leer: Erschaffen zielt auf einen Knoten.
        QCOMPARE(decideEach(h, Caller::human(), Action::CreateSession, {}).reason,
                 Reason::BadTarget);
        QCOMPARE(decideEach(h, Caller::session("c1"), Action::ChangeStructure, {}).reason,
                 Reason::StructureHumanOnly);
    }

    /// Befund 6: Einträge einer Auflistung ganz, gekürzt oder gar nicht.
    void entryViewRule_data() {
        QTest::addColumn<QString>("caller");
        QTest::addColumn<QStringList>("named");
        QTest::addColumn<QString>("mode");
        QTest::addColumn<QStringList>("shown");
        QTest::newRow("alle sichtbar") << "c1" << QStringList{"w1", "w1b"} << "full"
                                       << QStringList{"w1", "w1b"};
        QTest::newRow("gemischt") << "c1" << QStringList{"w2", "w1", "u"} << "trimmed"
                                  << QStringList{"w1"};
        QTest::newRow("keiner sichtbar") << "w1" << QStringList{"c1", "w1b"} << "hidden"
                                         << QStringList{};
        QTest::newRow("nennt keine") << "w1" << QStringList{} << "full" << QStringList{};
        QTest::newRow("eigene") << "w1" << QStringList{"w1"} << "full" << QStringList{"w1"};
        QTest::newRow("ohne Rolle sieht alles") << "n1" << QStringList{"w3", "u"} << "full"
                                                << QStringList{"w3", "u"};
        QTest::newRow("meta, fremde Familie") << "m1" << QStringList{"c1", "c3"} << "trimmed"
                                              << QStringList{"c1"};
    }

    void entryViewRule() {
        QFETCH(QString, caller);
        QFETCH(QStringList, named);
        QFETCH(QString, mode);
        QFETCH(QStringList, shown);
        const EntryView v = entryView(fixture(), callerFor(caller), named);
        const QString m = v.mode == EntryView::Mode::Full      ? QStringLiteral("full")
                          : v.mode == EntryView::Mode::Trimmed ? QStringLiteral("trimmed")
                                                               : QStringLiteral("hidden");
        QCOMPARE(m, mode);
        QCOMPARE(v.shown, shown);
        QCOMPARE(v.withheld, named.size() - shown.size());
    }

    void mayIdentifySenders() {
        const Hierarchy h = fixture();
        QVERIFY(mayIdentify(h, Caller::session("c1"), QStringLiteral("w1")));
        QVERIFY(!mayIdentify(h, Caller::session("c1"), QStringLiteral("c2")));
        QVERIFY(!mayIdentify(h, Caller::session("c1"), QStringLiteral("u")));
        QVERIFY(mayIdentify(h, Caller::session("c1"), QString()));      // der Mensch
        QVERIFY(mayIdentify(h, Caller::session("u"), QStringLiteral("c2")));
    }

    /// Befund 9: Wem gemeldet werden darf, der steht in whoAmI und teamOf; eine Linie mit decide.
    void reportTargetsOneLine() {
        Hierarchy h = fixture();
        QCOMPARE(reportTargets(h, "w1"), QStringList{"c1"});
        QCOMPARE(reportTargets(h, "c1"), QStringList{"m1"});
        QCOMPARE(reportTargets(h, "fr"), QStringList{"m1"});
        QCOMPARE(reportTargets(h, "m1"), QStringList{});
        QCOMPARE(reportTargets(h, "n1"), QStringList{});
        QCOMPARE(reportTargets(h, "u"), QStringList{});
        // (b) Zwei Coordinators: beide, mit Kennung, in whoAmI und teamOf.
        h.setMembership(member("c1b", NodeKind::Project, "P1", Role::Coordinator));
        QCOMPARE(reportTargets(h, "w1"), (QStringList{"c1", "c1b"}));
        const QJsonArray sup = whoAmI(h, Caller::session("w1")).value("superior").toObject()
                                   .value("sessions").toArray();
        QCOMPARE(sup.size(), 2);
        QCOMPARE(sup.at(1).toObject().value("uid").toString(), QStringLiteral("c1b"));
        QCOMPARE(sup.at(1).toObject().value("role").toString(), QStringLiteral("coordinator"));
        QStringList superiors;
        for (const QJsonValue &v : teamOf(h, Caller::session("w1")))
            if (v.toObject().value("superior").toBool()) superiors.append(v.toObject().value("uid").toString());
        QCOMPARE(superiors, (QStringList{"c1", "c1b"}));
        // Jede genannte Stelle ist per Nachricht erreichbar, keine andere Sitzung.
        for (const Membership &m : h.memberships()) {
            if (m.sessionUid == QLatin1String("w1")) continue;
            QCOMPARE(decide(h, Caller::session("w1"), Action::SendMessage,
                            Target::session(m.sessionUid)).allowed,
                     reportTargets(h, "w1").contains(m.sessionUid));
        }
    }

    /// Befund 9 (c): Ein Coordinator ohne Meta-Coordinator darf an keinen Fremden melden; die
    /// Auskunft folgt dem Bestand, keine Probe ergänzt ihm einen Vorgesetzten.
    void whoAmIFollowsActualChain() {
        Hierarchy h = fixture();
        h.clearMembership("m1");
        const QJsonObject r = whoAmI(h, Caller::session("c1")).value("rights").toObject();
        QCOMPARE(r.value("send-message").toObject().value("other").toString(),
                 QStringLiteral("no"));
        QCOMPARE(whoAmI(h, Caller::session("c1")).value("superior").toObject()
                     .value("sessions").toArray().size(), 0);
        // Ein Worker ohne Coordinator ebenso: am eigenen Knoten niemand.
        h.clearMembership("c1");
        QCOMPARE(whoAmI(h, Caller::session("w1")).value("rights").toObject()
                     .value("send-message").toObject().value("node").toString(),
                 QStringLiteral("no"));
    }

    /// Befund 7: Allein im Bestand trägt NUR die Probe die Angabe. Ohne die Proben wäre jeder
    /// dieser Werte „undetermined“.
    void whoAmIAloneInStore_data() {
        QTest::addColumn<int>("role");
        QTest::addColumn<bool>("atFamily");
        QTest::addColumn<QString>("action");
        QTest::addColumn<QString>("node");
        QTest::addColumn<QString>("other");
        const auto row = [](const char *name, Role r, bool fam, const char *a, const char *n,
                            const char *o) {
            QTest::newRow(name) << int(r) << fam << QString::fromLatin1(a)
                                << QString::fromLatin1(n) << QString::fromLatin1(o);
        };
        row("worker sieht", Role::Worker, false, "view", "no", "no");
        row("worker meldet", Role::Worker, false, "send-message", "no", "no");
        row("reviewer liest", Role::Reviewer, false, "read-screen", "yes", "no");
        row("reviewer steuert", Role::Reviewer, false, "send-input", "no", "no");
        row("tester liest", Role::Tester, false, "read-screen", "yes", "no");
        row("coordinator steuert", Role::Coordinator, false, "send-input", "some", "no");   // D1
        row("coordinator schreibt", Role::Coordinator, false, "send-message", "yes", "no");
        row("meta sieht", Role::MetaCoordinator, true, "view", "yes", "some");
        row("meta steuert", Role::MetaCoordinator, true, "send-input", "no", "some");
        row("meta schreibt", Role::MetaCoordinator, true, "send-message", "yes", "some");
        // Entschieden F7: an der Familie auch die Projekte darin (die Probe „Projekt in
        // derselben Familie“), nicht die fremden.
        row("familienreviewer liest", Role::Reviewer, true, "read-screen", "yes", "some");
        row("familientester steuert", Role::Tester, true, "send-input", "no", "no");
        row("ohne rolle", Role::None, false, "send-input", "yes", "yes");
    }

    void whoAmIAloneInStore() {
        QFETCH(int, role);
        QFETCH(bool, atFamily);
        QFETCH(QString, action);
        QFETCH(QString, node);
        QFETCH(QString, other);
        Hierarchy h;
        h.upsertFamily({"F", "Familie"});
        h.upsertProject(project("P", "F"));
        h.setMembership(member("solo", atFamily ? NodeKind::Family : NodeKind::Project,
                               atFamily ? "F" : "P", Role(role)));
        const QJsonObject r = whoAmI(h, Caller::session("solo")).value("rights").toObject()
                                  .value(action).toObject();
        QCOMPARE(r.value("node").toString(), node);
        QCOMPARE(r.value("other").toString(), other);
    }

    /// Befund 8: An der Grenze des Bestands (keine Probe-Knoten anlegbar) steht
    /// „undetermined“, kein falsches Nein.
    void whoAmIUndeterminedAtLimit() {
        Hierarchy h;
        h.upsertFamily({"F", "Familie"});
        for (int i = 0; i < limits::kMaxProjects; ++i)
            QVERIFY(h.upsertProject(project(QStringLiteral("P%1").arg(i), "F")));
        QVERIFY(!h.upsertProject(project("zu-viel", "F")));
        h.setMembership(member("c", NodeKind::Project, "P0", Role::Coordinator));
        const QJsonObject r = whoAmI(h, Caller::session("c")).value("rights").toObject();
        QCOMPARE(r.value("view").toObject().value("other").toString(),
                 QStringLiteral("undetermined"));
        QCOMPARE(r.value("create-session").toObject().value("other").toString(),
                 QStringLiteral("undetermined"));
        // Am eigenen Knoten ließen sich die Proben anlegen: dort bleibt die Angabe bestimmt
        // („some“: Worker ja, Prüfer nein, D1).
        QCOMPARE(r.value("send-input").toObject().value("node").toString(), QStringLiteral("some"));
        QCOMPARE(r.value("create-session").toObject().value("node").toString(),
                 QStringLiteral("yes"));
    }

    void whoAmIUndeterminedAtMemberLimit() {
        Hierarchy h;
        h.upsertProject(project("P", QString()));
        for (int i = 0; i < limits::kMaxMembers - 1; ++i)
            QVERIFY(h.setMembership(member(QStringLiteral("x%1").arg(i), NodeKind::Project, "Q",
                                           Role::Worker)));   // an einem fremden, fehlenden Knoten
        QVERIFY(h.setMembership(member("c", NodeKind::Project, "P", Role::Coordinator)));
        QVERIFY(!h.setMembership(member("voll", NodeKind::Project, "P", Role::Worker)));
        const QJsonObject r = whoAmI(h, Caller::session("c")).value("rights").toObject();
        QCOMPARE(r.value("send-input").toObject().value("node").toString(),
                 QStringLiteral("undetermined"));
    }

    /// Hält die Annahme, unter der „ohne Zugehörigkeit“ in whoAmI keine eigene Probe braucht:
    /// Für jede Rolle und jede Handlung gilt ein Ziel ohne Zugehörigkeit wie eines in einer
    /// fremden Familie. Ändert der Owner F4, wird dieser Test rot und die Probe nötig.
    void outsideBehavesLikeForeignForRoles() {
        const Hierarchy h = fixture();
        for (const char *c : {"w1", "r1", "t1", "c1", "m1", "fr", "ft"})
            for (const Action a : allActions()) {
                if (a == Action::CreateSession || a == Action::ChangeStructure
                    || a == Action::ChangeGlobalSetting)
                    continue;
                for (const char *foreign : {"m2", "c3", "w3"})
                    QCOMPARE(decide(h, Caller::session(c), a, Target::session("u")).allowed,
                             decide(h, Caller::session(c), a, Target::session(foreign)).allowed);
            }
    }

    /// Befund 11, entschieden 2026-12-20 (F14): Zwei Coordinators eines Projekts steuern
    /// einander nicht (eigener Grundschlüssel); sehen, lesen und schreiben einander weiter und
    /// verfügen beide über die übrigen Sitzungen des Projekts.
    void twoCoordinatorsDoNotControlEachOther() {
        Hierarchy h = fixture();
        h.setMembership(member("c1b", NodeKind::Project, "P1", Role::Coordinator));
        for (const Action a : {Action::SendInput, Action::CloseSession, Action::Arrange}) {
            for (const auto &[from, to] : {std::pair{"c1", "c1b"}, std::pair{"c1b", "c1"}}) {
                const Decision d = decide(h, Caller::session(from), a, Target::session(to));
                QVERIFY2(!d.allowed, qPrintable(actionKey(a)));
                QCOMPARE(reasonKey(d.reason), QStringLiteral("peer-coordinator"));
            }
            QVERIFY(decide(h, Caller::session("c1b"), a, Target::session("w1")).allowed);
            QVERIFY(decide(h, Caller::session("c1"), a, Target::session("n1")).allowed);
            QVERIFY(decide(h, Caller::session("c1b"), a, Target::session("c1b")).allowed);   // sich selbst
        }
        for (const Action a : {Action::View, Action::ReadScreen, Action::SendMessage})
            QVERIFY2(decide(h, Caller::session("c1"), a, Target::session("c1b")).allowed, qPrintable(actionKey(a)));
        // Der Meta-Coordinator steuert beide weiter; ein Coordinator eines ANDEREN Projekts
        // bleibt „nicht steuerbar“, nicht „gleichrangig“.
        QVERIFY(decide(h, Caller::session("m1"), Action::CloseSession, Target::session("c1b")).allowed);
        QCOMPARE(reasonKey(decide(h, Caller::session("c1"), Action::CloseSession, Target::session("c2")).reason),
                 QStringLiteral("not-controllable"));
        // Ein Bestand mit nur einem Coordinator ist davon nicht berührt.
        QVERIFY(decide(fixture(), Caller::session("c1"), Action::CloseSession, Target::session("w1")).allowed);
        // whoAmI sagt es ehrlich: c1 steuert nur „some“ seines Projekts. Seit D1 gilt das auch
        // allein, denn die gedachte Probe eines Prüfers an seinem Knoten ist nie steuerbar.
        const auto right = [](const Hierarchy &hh, const char *who) {
            return whoAmI(hh, Caller::session(who)).value("rights").toObject().value("send-input")
                .toObject().value("node").toString();
        };
        QCOMPARE(right(h, "c1"), QStringLiteral("some"));
        QCOMPARE(right(fixture(), "c1"), QStringLiteral("some"));   // D1: r1, t1 nicht
    }

    /// Entschieden 2026-12-20 (F12): Der Fokus gehört dem Menschen. Jede Rolle, auch der
    /// Coordinator und auch zur eigenen Sitzung, wird abgelehnt; ohne Rolle bleibt er frei.
    void focusBelongsToTheHuman() {
        const Hierarchy h = fixture();
        for (const char *who : {"m1", "fr", "ft", "c1", "w1", "r1", "t1", "c2", "w3"}) {
            const Decision d = decide(h, Caller::session(who), Action::Focus, Target::none());
            QVERIFY2(!d.allowed, who);
            QCOMPARE(reasonKey(d.reason), QStringLiteral("focus-human-only"));
        }
        for (const Caller &c : {Caller::human(), Caller::unrecognized(), Caller::session("u"),
                                Caller::session("n1")})
            QVERIFY(decide(h, c, Action::Focus, Target::none()).allowed);
        // Nur ohne Ziel: ein Sitzungsziel ist ein Fehler der Anbindung.
        QCOMPARE(decide(h, Caller::session("c1"), Action::Focus, Target::session("c1")).reason,
                 Reason::BadTarget);
        // whoAmI nennt es: „general“ = no für eine Rolle, yes ohne.
        QCOMPARE(whoAmI(h, Caller::session("c1")).value("rights").toObject().value("focus")
                     .toObject().value("general").toString(), QStringLiteral("no"));
        QCOMPARE(whoAmI(h, Caller::session("n1")).value("rights").toObject().value("focus")
                     .toObject().value("general").toString(), QStringLiteral("yes"));
    }

    void keysAreStable() {
        QStringList keys;
        for (const Action a : allActions()) keys.append(actionKey(a));
        QCOMPARE(keys, (QStringList{"view", "read-screen", "send-input", "send-message",
                                    "create-session", "close-session", "arrange",
                                    "change-structure", "change-global-setting", "report-self",
                                    "focus"}));
    }
};

QTEST_GUILESS_MAIN(TestRoleAccess)
#include "tst_roleaccess.moc"
