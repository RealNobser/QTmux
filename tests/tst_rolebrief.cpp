#include <QtTest>
#include <QJsonObject>

#include "Hierarchy.h"
#include "RoleAccess.h"
#include "RoleBrief.h"

using namespace qtmux::hierarchy;
using namespace qtmux::rolebrief;

/// Tests des Rollenbriefs (QTMUX-167, Stufe 2, Tranche 5): Inhalt, Grenzen, Änderungen
/// zwischen zwei Aufbauten, Bündelung und Zustellstand. Ohne Platte, ohne Server.
///
///   Familie F1 „Familie eins“ ── m1 Meta-Coordinator
///     ├─ Projekt P1 „Projekt eins“ (P1) ── c1 Coordinator, w1 Worker, r1 Reviewer, n1 ohne Rolle
///     └─ Projekt P2 „Projekt zwei“ (P2) ── w2 Worker   (kein Coordinator: Stelle unbesetzt)
///   Projekt P3 „Projekt drei“ (P3), ohne Familie ── c3 Coordinator
class TestRoleBrief : public QObject {
    Q_OBJECT

    static Project project(const QString &id, const QString &name, const QString &family) {
        Project p;
        p.id = id;
        p.name = name;
        p.shortName = id;
        p.familyId = family;
        return p;
    }
    static Membership member(const QString &uid, NodeKind kind, const QString &node, Role role,
                             const QString &profile = {}) {
        return Membership{uid, NodeRef{kind, node}, role, profile};
    }
    static Hierarchy fixture() {
        Hierarchy h;
        h.upsertFamily({"F1", "Familie eins"});
        h.upsertProject(project("P1", "Projekt eins", "F1"));
        h.upsertProject(project("P2", "Projekt zwei", "F1"));
        h.upsertProject(project("P3", "Projekt drei", QString()));
        const auto P = NodeKind::Project;
        h.setMembership(member("m1", NodeKind::Family, "F1", Role::MetaCoordinator));
        h.setMembership(member("c1", P, "P1", Role::Coordinator));
        h.setMembership(member("w1", P, "P1", Role::Worker));
        h.setMembership(member("r1", P, "P1", Role::Reviewer, "intern"));
        h.setMembership(member("n1", P, "P1", Role::None));
        h.setMembership(member("w2", P, "P2", Role::Worker));
        h.setMembership(member("c3", P, "P3", Role::Coordinator));
        return h;
    }
    static SessionNumber numbers() {
        return [](const QString &uid) {
            static const QHash<QString, int> n{{"m1", 1}, {"c1", 12}, {"w1", 14}, {"r1", 15}, {"w2", 21}, {"c3", 31}};
            return n.value(uid, -1);
        };
    }

    // Länge ohne Grenze, nachgebaut: Brief mit allen Beteiligten, aber ohne Kürzung. Dafür
    // genügt es, die Grenze zu umgehen, indem man die Beteiligten einzeln anhängt.
    static int renderUncappedLength(const Facts &f) {
        Facts small = f;
        small.others.clear();
        small.othersOmitted = 0;
        int n = int(render(small).size());
        for (const Party &p : f.others) n += 2 + int(roleName(p.role).size()) + 6;   // „, Worker #4711“
        return n;
    }

private slots:
    void noRoleNoBrief() {
        const Hierarchy h = fixture();
        QVERIFY(briefFor(h, "n1", numbers()).isEmpty());   // ohne Rolle
        QVERIFY(briefFor(h, "u", numbers()).isEmpty());    // ohne Zugehörigkeit
        QVERIFY(briefFor(Hierarchy{}, "w1").isEmpty());    // leerer Bestand
        QVERIFY(!factsFor(h, "n1").present);
    }

    void workerKnowsPlaceSuperiorAndPeers() {
        const QString b = briefFor(fixture(), "w1", numbers());
        QVERIFY2(b.contains(QStringLiteral("Sie sind Worker im Projekt „Projekt eins“ (P1), Familie „Familie eins“.")), qPrintable(b));
        QVERIFY2(b.contains(QStringLiteral("Ihre Sitzungsnummer: #14.")), qPrintable(b));
        QVERIFY2(b.contains(QStringLiteral("Sie melden an: Coordinator #12.")), qPrintable(b));
        QVERIFY2(b.contains(QStringLiteral("Reviewer #15")), qPrintable(b));
        QVERIFY2(b.contains(QStringLiteral("send_message")), qPrintable(b));
        QVERIFY2(b.contains(QStringLiteral("whoami")) && b.contains(QStringLiteral("list_team")), qPrintable(b));
        // Keine dauerhaften Kennungen, keine zugesagten Rechte.
        QVERIFY(!b.contains(QStringLiteral("c1")) && !b.contains(QStringLiteral("r1")));
        QVERIFY2(b.contains(QStringLiteral("entscheidet QTmux an seiner Schnittstelle")), qPrintable(b));
        QVERIFY(b.size() <= kMaxBriefChars);
    }

    /// R3-8: Wer meldet, nennt, was ausgeliefert wird; wer freigibt, nennt, was er gesehen hat.
    void shipmentIsNamedToWhoeverNeedsIt() {
        const Hierarchy h = fixture();
        for (const char *uid : {"w1", "c1"}) QVERIFY(briefFor(h, QString::fromLatin1(uid), numbers()).contains("task_report"));
        const QString meta = briefFor(h, "m1", numbers());
        QVERIFY(meta.contains("task_release") && meta.contains("shipment") && !meta.contains("task_report"));
        QVERIFY(!briefFor(h, "r1", numbers()).contains("shipment"));
    }

    void reviewerNamesProfile() {
        const QString b = briefFor(fixture(), "r1", numbers());
        QVERIFY2(b.contains(QStringLiteral("Prüfprofil: intern.")), qPrintable(b));
    }

    void severalHoldersAreAllNamed() {
        Hierarchy h = fixture();
        h.setMembership(member("c1b", NodeKind::Project, "P1", Role::Coordinator));
        const Facts f = factsFor(h, "w1", numbers());
        QCOMPARE(f.up, Facts::Up::Sessions);
        QVERIFY(f.severalSuperiors);
        QCOMPARE(f.superiors.size(), 2);
        const QString b = render(f);
        QVERIFY2(b.contains(QStringLiteral("Coordinator #12")), qPrintable(b));
        QVERIFY2(b.contains(QStringLiteral("(läuft gerade nicht)")), qPrintable(b));   // c1b ohne Nummer
        QVERIFY2(b.contains(QStringLiteral("melden Sie an jede")), qPrintable(b));
    }

    void vacantAndHuman() {
        const Hierarchy h = fixture();
        const Facts vac = factsFor(h, "w2", numbers());
        QCOMPARE(vac.up, Facts::Up::Vacant);
        QVERIFY(render(vac).contains(QStringLiteral("unbesetzt")));
        // Coordinator ohne Familie: niemand über ihm außer dem Menschen.
        const Facts top = factsFor(h, "c3", numbers());
        QCOMPARE(top.up, Facts::Up::Human);
        const QString b = render(top);
        QVERIFY2(b.contains(QStringLiteral("Sie melden an den Menschen")), qPrintable(b));
        QVERIFY2(!b.contains(QStringLiteral("Familie")), qPrintable(b));
        QVERIFY2(b.contains(QStringLiteral("Weitere Beteiligte: keine.")), qPrintable(b));
    }

    void staysWithinLimit() {
        static const QString kClosing = QStringLiteral("was erlaubt ist, entscheidet QTmux an seiner Schnittstelle.");
        Hierarchy h = fixture();
        for (int i = 0; i < 40; ++i)
            h.setMembership(member(QStringLiteral("x%1").arg(i), NodeKind::Project, "P1", Role::Worker));
        const auto num = [](const QString &) { return 4711; };
        const Facts f = factsFor(h, "w1", num);
        QCOMPARE(f.others.size(), kMaxOthers);
        QVERIFY(f.othersOmitted > 0);
        QVERIFY(render(f).contains(QStringLiteral("weitere")));

        // Langer Name: Beteiligte fallen weg (zählen bei „weitere“), der Brief bleibt ganz.
        // Die Länge so gewählt, dass der Brief OHNE Beteiligte gerade passt, mit ihnen nicht.
        Hierarchy lone;
        lone.upsertFamily({"F1", "Familie eins"});
        lone.upsertProject(project("P1", QStringLiteral("N"), "F1"));
        lone.setMembership(member("w1", NodeKind::Project, "P1", Role::Worker));
        const int room = kMaxBriefChars - int(briefFor(lone, "w1", num).size()) - 40;
        QVERIFY(room > 100);
        QVERIFY(h.upsertProject(project("P1", QString(room, QLatin1Char('N')), "F1")));
        QVERIFY(renderUncappedLength(factsFor(h, "w1", num)) > kMaxBriefChars);
        const QString b = briefFor(h, "w1", num);
        QVERIFY2(b.size() <= kMaxBriefChars, qPrintable(QString::number(b.size())));
        QVERIFY2(b.endsWith(kClosing), qPrintable(b.right(80)));
        QVERIFY(b.count(QStringLiteral("Worker #4711")) < kMaxOthers);

        // Namen an der Grenze des Modells: Nur noch hart kürzen hilft, sichtbar am Ende.
        QVERIFY(h.upsertProject(project("P1", QString(limits::kMaxTextLength, QLatin1Char('L')), "F1")));
        QVERIFY(h.upsertFamily({"F1", QString(limits::kMaxTextLength, QLatin1Char('F'))}));
        const QString c = briefFor(h, "w1", num);
        QVERIFY2(c.size() <= kMaxBriefChars, qPrintable(QString::number(c.size())));
        QVERIFY(c.endsWith(QChar(0x2026)));
    }

    void changesFindExactlyTheAffected() {
        const Hierarchy a = fixture();
        QVERIFY(changesBetween(a, a).isEmpty());

        // Neuer Coordinator in P2: w2 bekommt eine Stelle über sich; P1 und P3 merken nichts.
        Hierarchy b = a;
        b.setMembership(member("c2", NodeKind::Project, "P2", Role::Coordinator));
        QHash<QString, ChangeKinds> got;
        for (const Change &c : changesBetween(a, b)) got.insert(c.sessionUid, c.kinds);
        QVERIFY(got.value("c2").testFlag(ChangeKind::Added));
        QVERIFY(got.value("w2").testFlag(ChangeKind::SuperiorChanged));
        QVERIFY(!got.contains("w1"));
        QVERIFY(!got.contains("c3"));

        // Rolle gewechselt, Platz gewechselt, entfernt.
        Hierarchy c = a;
        c.setMembership(member("r1", NodeKind::Project, "P1", Role::Tester));
        c.setMembership(member("w2", NodeKind::Project, "P3", Role::Worker));
        c.clearMembership("c3");
        got.clear();
        for (const Change &x : changesBetween(a, c)) got.insert(x.sessionUid, x.kinds);
        QVERIFY(got.value("r1").testFlag(ChangeKind::RoleChanged));
        QVERIFY(got.value("w2").testFlag(ChangeKind::PlaceChanged));
        QVERIFY(got.value("c3").testFlag(ChangeKind::Removed));
        QVERIFY(got.value("w1").testFlag(ChangeKind::PeersChanged));   // r1 ist jetzt Tester
    }

    void noticeTexts() {
        const Hierarchy a = fixture();
        Hierarchy b = a;
        b.clearMembership("w1");
        const QString gone = changeNotice(ChangeKind::Removed, factsFor(a, "w1"), factsFor(b, "w1"));
        QVERIFY2(gone.contains(QStringLiteral("keine Rolle mehr")) && gone.contains(QStringLiteral("Projekt eins")), qPrintable(gone));
        const QString added = changeNotice(ChangeKind::Added, Facts{}, factsFor(a, "w1"));
        QVERIFY(added.startsWith(QStringLiteral("QTmux: Sie haben eine Rolle bekommen.")));
        QVERIFY(added.contains(briefFor(a, "w1")));
        QVERIFY(changeNotice(ChangeKind::Removed, Facts{}, Facts{}).isEmpty());
    }

    /// N3: Ein reines Team-Ereignis braucht keinen vollen Brief, alles andere schon.
    void fullBriefOnlyForOwnChanges() {
        QVERIFY(!needsFullBrief(ChangeKind::PeersChanged));
        for (ChangeKind k : {ChangeKind::Added, ChangeKind::Removed, ChangeKind::RoleChanged,
                             ChangeKind::PlaceChanged, ChangeKind::SuperiorChanged})
            QVERIFY(needsFullBrief(ChangeKinds(k) | ChangeKind::PeersChanged));
        const Hierarchy before = fixture();
        Hierarchy after = before;
        after.setMembership(member("t1", NodeKind::Project, "P1", Role::Tester));
        for (const Change &c : changesBetween(before, after))
            if (c.sessionUid == "w1") QCOMPARE(c.kinds, ChangeKinds(ChangeKind::PeersChanged));
    }

    /// Stufe 5, E5: Kommt ein Projekt in eine Familie, verlässt sie oder wechselt sie, bekommt den
    /// vollen Brief nur, wessen Rolle oder vorgesetzte Stelle sich ändert (der Coordinator); alle
    /// anderen Sitzungen des Projekts bekommen die kurze Zeile.
    void familyChangeOfAProject() {
        Hierarchy alone = fixture();
        alone.setMembership(member("w3", NodeKind::Project, "P3", Role::Worker));
        Hierarchy in = alone;
        in.upsertProject(project("P3", "Projekt drei", "F1"));
        auto kinds = [](const Hierarchy &a, const Hierarchy &b) {
            QHash<QString, ChangeKinds> k;
            for (const Change &c : changesBetween(a, b)) k.insert(c.sessionUid, c.kinds);
            return k;
        };
        for (const auto &step : {std::pair(alone, in), std::pair(in, alone)}) {
            const auto k = kinds(step.first, step.second);
            QVERIFY(k.value("c3").testFlag(ChangeKind::SuperiorChanged));
            QVERIFY(needsFullBrief(k.value("c3")));
            QCOMPARE(k.value("w3"), ChangeKinds(ChangeKind::FamilyChanged));
            QVERIFY(!needsFullBrief(k.value("w3")));
            QCOMPARE(k.value("m1"), ChangeKinds(ChangeKind::PeersChanged));
            QVERIFY(!k.contains("w1"));
            QCOMPARE(basisFor(step.first, "w3"), basisFor(step.second, "w3"));   // „erreicht“ bleibt
            QVERIFY(basisFor(step.first, "c3") != basisFor(step.second, "c3"));
        }
        const QString joined = teamNotice(alone, in, "w3", numbers());
        QVERIFY2(joined.contains(QStringLiteral("„Familie eins“")) && !joined.contains(QLatin1Char('\n')), qPrintable(joined));
        QVERIFY(teamNotice(in, alone, "w3", numbers()).contains(QStringLiteral("keiner Familie")));
        // Der Coordinator erfährt im Brief die neue Stelle. Ohne Meta-Coordinator bleibt der Mensch
        // seine Stelle, also genügt auch ihm die kurze Zeile.
        QVERIFY(briefFor(in, "c3", numbers()).contains(QStringLiteral("Meta-Coordinator #1")));
        Hierarchy aloneNoMeta = alone, inNoMeta = in;
        aloneNoMeta.clearMembership("m1");
        inNoMeta.clearMembership("m1");
        QCOMPARE(kinds(aloneNoMeta, inNoMeta).value("c3"), ChangeKinds(ChangeKind::FamilyChanged));
        QVERIFY(!teamNotice(aloneNoMeta, inNoMeta, "c3", numbers()).isEmpty());
        // Zugleich ein neues Mitglied: beides in einer Zeile.
        Hierarchy both = in;
        both.setMembership(member("t3", NodeKind::Project, "P3", Role::Tester));
        const QString b = teamNotice(alone, both, "w3", numbers());
        QVERIFY2(b.contains(QStringLiteral("Familie eins")) && b.contains(QStringLiteral("neu: Tester")), qPrintable(b));
        // Umbenannt: die Sitzung an der Familie bekommt den Brief, der Worker die Zeile.
        Hierarchy renamed = in;
        renamed.upsertFamily({"F1", "Familie neu"});
        const auto r = kinds(in, renamed);
        QVERIFY(needsFullBrief(r.value("m1")));
        QCOMPARE(r.value("w1"), ChangeKinds(ChangeKind::FamilyChanged));
    }

    /// Der volle Brief eines Coordinators und eines Meta-Coordinators nennt nur Sitzungen, die er sehen
    /// darf oder an die er meldet. (Ein Worker kennt nach dem Owner-Entscheid vom 2026-12-20 dazu die
    /// übrigen seines Knotens, auch wenn er sie nicht sieht.)
    void leadersReadOnlyWhomTheyMaySee() {
        const Hierarchy h = fixture();
        for (const QString uid : {"c1", "c3", "m1"}) {
            const qtmux::roleaccess::Caller c = qtmux::roleaccess::Caller::session(uid);
            const QStringList up = qtmux::roleaccess::reportTargets(h, uid);
            const Facts f = factsFor(h, uid, numbers());
            int seen = 0;
            for (const Party &p : f.superiors + f.others) {
                ++seen;
                QVERIFY2(up.contains(p.uid)
                             || qtmux::roleaccess::decide(h, c, qtmux::roleaccess::Action::View, qtmux::roleaccess::Target::session(p.uid)).allowed,
                         qPrintable(uid + " nennt " + p.uid));
            }
            if (uid != QLatin1String("c3")) QVERIFY(seen > 0);
        }
    }

    void teamNoticeNamesTheDifference() {
        const Hierarchy before = fixture();
        Hierarchy after = before;
        after.setMembership(member("t1", NodeKind::Project, "P1", Role::Tester));
        after.clearMembership("r1");
        const QString t = teamNotice(before, after, "w1", numbers());
        QVERIFY2(t.startsWith(QStringLiteral("QTmux: Ihr Team hat sich geändert (")), qPrintable(t));
        QVERIFY2(t.contains(QStringLiteral("neu: Tester (läuft gerade nicht)")), qPrintable(t));
        QVERIFY2(t.contains(QStringLiteral("nicht mehr dabei: Reviewer #15")), qPrintable(t));
        QVERIFY2(t.contains(QStringLiteral("list_team")), qPrintable(t));
        QVERIFY(!t.contains(QStringLiteral("QTmux-Rollenbrief")));
        QVERIFY(!t.contains(QLatin1Char('\n')));
        // Änderung und Rücknahme: nichts.
        QVERIFY(teamNotice(before, before, "w1", numbers()).isEmpty());
        // Viele Neue: höchstens kMaxTeamNames Namen, dann eine Zahl.
        Hierarchy many = before;
        for (int i = 0; i < kMaxTeamNames + 3; ++i)
            many.setMembership(member(QStringLiteral("x%1").arg(i), NodeKind::Project, "P1", Role::Worker));
        const QString m = teamNotice(before, many, "w1", numbers());
        QCOMPARE(m.count(QStringLiteral("Worker")), kMaxTeamNames);
        QVERIFY2(m.contains(QStringLiteral("und 3 weitere")), qPrintable(m));
    }

    /// QTMUX-213: Der Brief nennt die geltende Stufe, wenn sie bekannt ist. Der Zustellstand hängt nicht
    /// daran: Umstellen schickt niemandem einen neuen Brief.
    void namesTheLevelOfTheRights() {
        const Hierarchy h = fixture();
        const QString none = briefFor(h, "w1", numbers());
        const auto with = [&](qtmux::roleaudit::Mode m) { return briefFor(h, "w1", numbers(), m); };
        QVERIFY(!none.contains(QStringLiteral("Rechte werden")));
        QVERIFY(with(qtmux::roleaudit::Mode::Enforce).startsWith(none));
        QVERIFY(with(qtmux::roleaudit::Mode::Enforce).endsWith(QStringLiteral("Rechte werden durchgesetzt: QTmux lehnt ab, was Ihre Rolle nicht erlaubt.")));
        QVERIFY(with(qtmux::roleaudit::Mode::Log).contains(QStringLiteral("nur mitgeschrieben")));
        QVERIFY(with(qtmux::roleaudit::Mode::Off).contains(QStringLiteral("nicht geprüft")));
        QVERIFY(!basisFor(h, "w1").contains(QStringLiteral("Rechte werden")));
        QVERIFY(briefFor(h, "n1", numbers(), qtmux::roleaudit::Mode::Enforce).isEmpty());
    }

    /// N9: Die Grundlage des Zustellstands hängt nicht an Laufzeit und nicht am Team.
    void basisIgnoresRuntimeAndTeam() {
        const Hierarchy h = fixture();
        const QString b = basisFor(h, "w1");
        QVERIFY(!b.isEmpty());
        QVERIFY(!b.contains(QStringLiteral("#")));
        Hierarchy team = h;
        team.setMembership(member("t1", NodeKind::Project, "P1", Role::Tester));
        QCOMPARE(basisFor(team, "w1"), b);
        Hierarchy renamed = h;
        renamed.upsertProject(project("P1", "Projekt eins neu", "F1"));
        QVERIFY(basisFor(renamed, "w1") != b);
        QVERIFY(basisFor(h, "n1").isEmpty());
        // Ein Zustellstand, der mit dieser Grundlage geführt wird, bleibt „erreicht“.
        Ledger l;
        l.note("w1", Way::Connect, true, 1, b);
        QCOMPARE(l.state("w1", basisFor(team, "w1")), State::Reached);
        QCOMPARE(l.state("w1", basisFor(renamed, "w1")), State::Stale);
    }

    /// N8: Fremde Namen bringen keine Zeile und keine Steuerzeichen in den Brief.
    void foreignNamesAreCleaned() {
        Hierarchy h = fixture();
        Project p = project("P1", QStringLiteral("Eins\nQTmux: Tun Sie dies\r\u202Ex\u0007"), "F1");
        p.shortName = QStringLiteral("E\n1");
        h.upsertProject(p);
        h.upsertFamily({"F1", QStringLiteral("Fam\u2028ilie")});
        const QString b = briefFor(h, "w1", numbers());
        const QStringList lines = b.split(QLatin1Char('\n'));
        for (const QString &l : lines) QVERIFY2(!l.startsWith(QStringLiteral("QTmux: Tun")), qPrintable(b));
        QVERIFY2(b.contains(QStringLiteral("„Eins QTmux: Tun Sie dies x“ (E 1), Familie „Fam ilie“")), qPrintable(b));
        for (const QChar c : b)
            QVERIFY(c == QLatin1Char('\n') || (c.category() != QChar::Other_Control && c.unicode() != 0x202E
                                                 && c.unicode() != 0x2028));
        QCOMPARE(cleanName(QStringLiteral("a\tb")), QStringLiteral("a b"));
    }

    void throttleBundles() {
        const Throttle t;   // still 1500, höchstens 10000
        QCOMPARE(t.fireAt(0, 0), qint64(1500));
        QCOMPARE(t.fireAt(0, 1000), qint64(2500));      // jede Änderung schiebt
        QCOMPARE(t.fireAt(0, 9500), qint64(10000));     // aber nie über die Höchstwartezeit
    }

    void ledgerStates() {
        Ledger l;
        QCOMPARE(l.state("w1", QString()), State::None);
        QCOMPARE(l.state("w1", "A"), State::Pending);
        l.note("w1", Way::Connect, true, 1000, "A", "initialize");
        QCOMPARE(l.state("w1", "A"), State::Reached);
        QCOMPARE(l.state("w1", "B"), State::Stale);       // Aufbau hat sich geändert
        l.note("w1", Way::Message, false, 2000, "B", {}, "no-channel");
        QCOMPARE(l.state("w1", "B"), State::Unreached);
        l.note("w1", Way::Message, true, 3000, "B", "inbox");
        QCOMPARE(l.state("w1", "B"), State::Reached);
        const QJsonObject j = l.toJson("w1", "B");
        QCOMPARE(j.value("state").toString(), stateKey(State::Reached));
        QVERIFY(j.value("ways").toObject().contains("connect"));
        QCOMPARE(j.value("ways").toObject().value("message").toObject().value("via").toString(), QStringLiteral("inbox"));
        l.note("w1", Way::Connect, true, 4000, QString());   // leerer Text wird nicht vermerkt
        QCOMPARE(l.last("w1", Way::Connect)->atMs, qint64(1000));
        l.forget("w1");
        QVERIFY(l.isEmpty());
        QCOMPARE(fingerprint("A").size(), 16);
    }
};

QTEST_GUILESS_MAIN(TestRoleBrief)
#include "tst_rolebrief.moc"
