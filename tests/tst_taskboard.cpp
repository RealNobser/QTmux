#include <QtTest>
#include <QSignalSpy>
#include <QTemporaryDir>

#include "gate_helpers.h"
#include "HierarchyStore.h"
#include "Session.h"
#include "SessionModel.h"
#include "TaskBoard.h"
#include "TaskBookStore.h"

/// „Wartet auf Sie“ und Kacheldaten (QTMUX-169, Stufe 4, Teil 4), ohne QML: Ausnahme erteilen
/// und ablehnen, Auslieferung freigeben und zurückgeben, unbesetzte Stelle, „Später“, Kachel
/// mit Toren und Zählform ab fünf Toren.
namespace qtmux {

using hierarchy::Gate;
using hierarchy::GateKind;
using hierarchy::Membership;
using hierarchy::NodeKind;
using hierarchy::NodeRef;
using hierarchy::Role;
using roleaccess::Caller;
using taskbook::Op;
using taskbook::OpArgs;

namespace {

const QString kC = QStringLiteral("c0000000-0000-4000-8000-000000000001");
const QString kW = QStringLiteral("a1000000-0000-4000-8000-000000000002");
const QString kT = QStringLiteral("b1000000-0000-4000-8000-000000000003");
const QString kA = QStringLiteral("aaaaaaa1111");
const QString kB = QStringLiteral("bbbbbbb2222");

hierarchy::Hierarchy bestand(QList<Gate> gates, hierarchy::ReleaseRule rule, bool coordinator = true,
                             const QString &pid = QStringLiteral("P1"), const QString &extraProfile = {})
{
    hierarchy::Hierarchy h;
    hierarchy::Project p;
    p.id = pid;
    p.name = QStringLiteral("Eins");
    p.shortName = QStringLiteral("E1");
    p.gates = gates;
    p.reviewProfiles = {QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c"), QStringLiteral("d")};
    if (!extraProfile.isEmpty()) p.reviewProfiles << extraProfile;
    p.release = rule;
    h.upsertProject(gatehelp::old(p));
    const NodeRef P{NodeKind::Project, pid};
    if (coordinator) h.setMembership(Membership{kC, P, Role::Coordinator, {}});
    h.setMembership(Membership{kW, P, Role::Worker, {}});
    h.setMembership(Membership{kT, P, Role::Tester, {}});
    return h;
}

}  // namespace

class TestTaskBoard : public QObject {
    Q_OBJECT

    struct Rig {
        QTemporaryDir dir;
        SessionModel sessions;
        HierarchyStore store;
        TaskBookStore book;
        TaskBoard board;
        QMap<QString, int> ids;
        Rig(QList<Gate> gates, hierarchy::ReleaseRule rule, bool coordinator = true,
            const QString &pid = QStringLiteral("P1"), const QString &extraProfile = {})
            : store(dir.filePath(QStringLiteral("hierarchy.json")), dir.filePath(QStringLiteral("role-audit.jsonl"))),
              book(dir.filePath(TaskBookStore::fileName()))
        {
            store.setSaveDelayMs(0);
            store.load();
            store.replace(bestand(gates, rule, coordinator, pid, extraProfile));
            book.setSaveDelayMs(0);
            book.load();
            for (const QString &uid : {kC, kW, kT}) {
                sessions.setNextSessionUid(uid);
                const int row = sessions.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
                ids.insert(uid, static_cast<Session *>(sessions.sessionAt(row))->id());
            }
            board.setStoresForTest(&store, &book);
            board.setSessions(&sessions);
        }
        const hierarchy::Hierarchy &h() const { return store.hierarchy(); }
        /// c → w, in Arbeit, zur Prüfung mit Commit A.
        taskbook::TaskRef inReview()
        {
            const taskbook::Result r = book.assign(h(), Caller::session(kC), kW, QStringLiteral("Bauen"), {});
            if (!r.ok) qFatal("assign");
            apply(kW, r.task.ref, Op::Start);
            OpArgs a;
            a.commit = kA;
            apply(kW, r.task.ref, Op::Submit, a);
            return r.task.ref;
        }
        void apply(const QString &uid, const taskbook::TaskRef &ref, Op op, const OpArgs &a = {})
        {
            if (!book.apply(h(), Caller::session(uid), ref, op, a).ok) qFatal("apply %s", qPrintable(taskbook::opKey(op)));
        }
        QVariantMap only(const QString &kind) const
        {
            QVariantMap found;
            int n = 0;
            for (const QVariant &v : board.waiting())
                if (v.toMap().value("kind").toString() == kind) { found = v.toMap(); ++n; }
            return n == 1 ? found : QVariantMap{};
        }
    };

    static QList<Gate> twoGates()
    {
        return {Gate{GateKind::Test, {}}, Gate{GateKind::Review, QStringLiteral("a")}};
    }

private slots:
    void exceptionGrantedAndDeclined()
    {
        Rig rig(twoGates(), hierarchy::ReleaseRule::HumanOnly);
        QCOMPARE(rig.board.waitingCount(), 0);
        const taskbook::TaskRef ref = rig.inReview();
        QSignalSpy changed(&rig.board, &TaskBoard::waitingChanged);
        QSignalSpy notices(&rig.book, &TaskBookStore::noticesRaised);
        OpArgs a;
        a.gate = QStringLiteral("review:a");
        a.text = QStringLiteral("kein Reviewer");
        rig.apply(kW, ref, Op::RequestException, a);
        QVERIFY(changed.size() >= 1);
        const QVariantMap item = rig.only("exception");
        QCOMPARE(item.value("taskId").toString(), QStringLiteral("A-1"));
        QCOMPARE(item.value("gate").toString(), gatehelp::id("P1", "review:a"));
        QCOMPARE(item.value("reason").toString(), QStringLiteral("kein Reviewer"));
        QCOMPARE(item.value("bySession").toInt(), rig.ids.value(kW));
        notices.clear();
        QCOMPARE(rig.board.grant(item.value("key").toString(), QStringLiteral("ok")), QString());
        QVERIFY(rig.only("exception").isEmpty());
        QCOMPARE(taskbook::gateState(*rig.book.book().find(ref), gatehelp::id("P1", "review:a")), taskbook::GateState::Waived);
        // Die Benachrichtigung entsteht (zugestellt wird sie vom Server über das Signal).
        QCOMPARE(notices.size(), 1);
        bool toWorker = false;
        for (const taskbook::Notice &n : notices.first().first().value<QList<taskbook::Notice>>())
            toWorker |= n.toUid == kW && n.kind == QLatin1String("exception-granted");
        QVERIFY(toWorker);
        // Ablehnen: nächste Bitte, am anderen Tor.
        a.gate = QStringLiteral("test");
        rig.apply(kW, ref, Op::RequestException, a);
        const QString key = rig.only("exception").value("key").toString();
        QCOMPARE(rig.board.decline(key, QStringLiteral("nein")), QString());
        QVERIFY(rig.only("exception").isEmpty());
        QVERIFY(!rig.board.grant(key).isEmpty());   // nichts mehr zu erteilen
    }

    /// D5: Nimmt das Buch nichts an, steht das zuerst unter „Wartet auf Sie“, mit dem Grund; die
    /// Handgriffe des Menschen lehnen mit dem eigenen Grund ab; „Erteilen“ versucht das Speichern
    /// M4: Entfielen beim Laden vorgemerkte Meldungen, steht das zur Kenntnis in der Liste; abgehakt ist
    /// es fort. Das Buch nimmt derweil Änderungen an.
    void lostDeliveryIsShownOnce()
    {
        Rig rig(twoGates(), hierarchy::ReleaseRule::HumanOnly);
        QFile f(rig.book.filePath());
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write("{\"delivery\":{\"version\":99},\"format\":\"qtmux-taskbook\",\"tasks\":[],\"version\":1}") > 0);
        f.close();
        rig.book.load();
        QVERIFY2(rig.book.acceptsChanges(), qPrintable(rig.book.problem()));
        const QVariantMap item = rig.only("book");
        QCOMPARE(item.value("reason").toString(), rig.book.deliveryProblem());
        QCOMPARE(item.value("retry").toBool(), false);
        QCOMPARE(rig.board.decline(item.value("key").toString()), QString());
        QVERIFY(rig.only("book").isEmpty());
    }

    /// erneut.
    void bookThatCannotBeSavedShowsAndRefuses()
    {
        Rig rig(twoGates(), hierarchy::ReleaseRule::HumanOnly);
        const taskbook::TaskRef ref = rig.inReview();
        OpArgs a;
        a.gate = QStringLiteral("review:a");
        rig.apply(kW, ref, Op::RequestException, a);
        const QString exceptionKey = rig.only("exception").value("key").toString();
        QVERIFY(rig.only("book").isEmpty());
        bool fail = true;
        rig.book.setRetryDelayMs(0);
        rig.book.setWriterForTest([&](const QString &, const QByteArray &, QString *err) {
            if (fail) *err = QStringLiteral("Platte voll");
            return !fail;
        });
        a.gate = QStringLiteral("test");
        rig.apply(kW, ref, Op::RequestException, a);   // angenommen, das Schreiben scheitert
        const QVariantMap item = rig.only("book");
        QVERIFY(!item.isEmpty());
        QCOMPARE(rig.board.waiting().first().toMap().value("kind").toString(), QStringLiteral("book"));
        QVERIFY(item.value("reason").toString().contains(QStringLiteral("Platte voll")));
        QVERIFY(item.value("retry").toBool());
        QCOMPARE(rig.board.grant(exceptionKey), taskbook::reasonText(taskbook::Reason::BookUnavailable));
        QCOMPARE(rig.board.decline("book"), rig.book.problem());
        QVERIFY(!rig.board.grant("book").isEmpty());   // scheitert noch
        fail = false;
        QCOMPARE(rig.board.grant("book"), QString());
        QVERIFY(rig.only("book").isEmpty());
        QCOMPARE(rig.board.grant(exceptionKey), QString());
    }

    /// D5: Ein unlesbares Buch: kein erneuter Versuch, nur der Grund.
    void unreadableBookShows()
    {
        QTemporaryDir d;
        const QString path = d.filePath(TaskBookStore::fileName());
        {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("{ kaputt");
        }
        Rig rig(twoGates(), hierarchy::ReleaseRule::HumanOnly);
        TaskBookStore broken(path);
        broken.load();
        rig.board.setStoresForTest(&rig.store, &broken);
        const QVariantMap item = rig.only("book");
        QVERIFY(!item.isEmpty());
        QVERIFY(!item.value("retry").toBool());
        QCOMPARE(item.value("reason").toString(), broken.problem());
        QCOMPARE(rig.board.grant("book"), broken.problem());
    }

    /// Eine Bitte, die der Mensch nicht beantworten kann, wartet nicht auf ihn: Das Tor ist aus der
    /// Kette genommen, oder es ist inzwischen bestanden. Wird die Sache wieder offen, steht sie wieder da.
    void unanswerableExceptionsAreHidden()
    {
        Rig rig(twoGates(), hierarchy::ReleaseRule::HumanOnly);
        const taskbook::TaskRef ref = rig.inReview();
        OpArgs a;
        a.gate = QStringLiteral("review:a");
        rig.apply(kW, ref, Op::RequestException, a);
        const QString key = rig.only("exception").value("key").toString();
        QVERIFY(!key.isEmpty());
        auto gates = [&rig](const QList<Gate> &g) {
            hierarchy::Project p = *rig.h().project(QStringLiteral("P1"));
            p.gates = g;
            QVERIFY(rig.store.upsertProject(gatehelp::old(p)));
        };
        auto refused = [&rig, &ref](const QString &gate) {
            OpArgs x;
            x.gate = gate;
            return !rig.book.apply(rig.h(), Caller::human(), ref, Op::GrantException, x).ok
                   && !rig.book.apply(rig.h(), Caller::human(), ref, Op::DeclineException, x).ok;
        };
        gates({Gate{GateKind::Test, {}}});
        QVERIFY2(refused(a.gate), "Positivkontrolle: Das Buch lehnt beide Antworten ab");
        QVERIFY2(rig.only("exception").isEmpty(), "Tor aus der Kette genommen, die Bitte wartet weiter");
        QVERIFY(rig.board.waitingAll().isEmpty());   // zählt auch an Kachel und Kopf nicht
        gates(twoGates());
        QCOMPARE(rig.only("exception").value("key").toString(), key);

        // Zweiter Fall: erbeten, dann doch bestanden; mit dem letzten Tor ist der Auftrag freigegeben.
        gates({Gate{GateKind::Test, {}}});
        a.gate = QStringLiteral("test");
        rig.apply(kW, ref, Op::RequestException, a);
        QCOMPARE(rig.only("exception").value("gate").toString(), gatehelp::id("P1", "test"));
        a.commit = kA;
        rig.apply(kT, ref, Op::Verdict, a);
        QCOMPARE(rig.book.book().find(ref)->state, taskbook::State::Approved);
        QVERIFY2(refused(a.gate), "Positivkontrolle: Das Buch lehnt beide Antworten ab");
        QVERIFY2(rig.only("exception").isEmpty(), "Tor bestanden, die Bitte wartet weiter");
        // Ein neuer Commit öffnet das Tor wieder, und mit ihm die Bitte.
        a.commit = QStringLiteral("bbbbbbb2222");
        rig.apply(kW, ref, Op::Submit, a);
        QCOMPARE(rig.only("exception").value("gate").toString(), gatehelp::id("P1", "test"));
        QCOMPARE(rig.board.grant(rig.only("exception").value("key").toString()), QString());

        // Bestanden, während ein anderes Tor noch offen ist; und eine Bitte, während der Auftrag nach
        // einer Beanstandung wieder in Arbeit ist: Bis zur nächsten Meldung nimmt das Buch nichts an.
        Rig two(twoGates(), hierarchy::ReleaseRule::HumanOnly);
        const taskbook::TaskRef r2 = two.inReview();
        a.gate = QStringLiteral("test");
        two.apply(kW, r2, Op::RequestException, a);
        a.commit = kA;
        two.apply(kT, r2, Op::Verdict, a);
        QCOMPARE(two.book.book().find(r2)->state, taskbook::State::InReview);
        QVERIFY(two.only("exception").isEmpty());
        a.gate = QStringLiteral("review:a");
        two.apply(kW, r2, Op::RequestException, a);
        a.gate = QStringLiteral("test");
        a.verdict = taskbook::Verdict::Flagged;
        two.apply(kT, r2, Op::Verdict, a);
        QVERIFY(two.board.waiting().size() == 2);   // Rework: beide Tore offen bzw. beanstandet
        two.apply(kW, r2, Op::Start, {});
        QCOMPARE(two.book.book().find(r2)->state, taskbook::State::InProgress);
        QVERIFY(two.board.waiting().isEmpty());
        a.commit = QStringLiteral("bbbbbbb2222");
        two.apply(kW, r2, Op::Submit, a);
        QCOMPARE(two.board.waiting().size(), 2);
    }

    /// Was die Dialoge zeigen: je Tor Stand, Prüfer und Befund, und nur, solange genau dieser Eintrag
    /// wartet. Ein Urteil über eine frühere Vorlage zählt nicht mit.
    void detailsForTheDialogs()
    {
        Rig rig(twoGates(), hierarchy::ReleaseRule::HumanOnly);
        const taskbook::TaskRef ref = rig.inReview();
        OpArgs a;
        a.gate = QStringLiteral("review:a");
        a.text = QStringLiteral("kein Reviewer");
        rig.apply(kW, ref, Op::RequestException, a);
        QString ask = rig.only("exception").value("key").toString();
        QVariantMap d = rig.board.details(ask);
        QVERIFY(d.value("ok").toBool());
        QCOMPARE(d.value("kind").toString(), QStringLiteral("exception"));
        QCOMPARE(d.value("recipientId").toInt(), rig.ids.value(kW));
        QCOMPARE(d.value("reason").toString(), QStringLiteral("kein Reviewer"));
        QCOMPARE(qint64(d.value("requestedMs").toDouble()), rig.book.book().find(ref)->exceptions.first().requestedMs);
        QCOMPARE(d.value("judgedMs").toDouble(), 0.0);
        auto gate = [&d](int i) { return d.value("gates").toList().at(i).toMap(); };
        QCOMPARE(d.value("gates").toList().size(), 2);
        // Offen: wer urteilen darf. Für „review:a“ gibt es niemanden.
        QCOMPARE(gate(0).value("state").toString(), QStringLiteral("open"));
        QCOMPARE(gate(0).value("by").toList().size(), 1);
        QCOMPARE(gate(0).value("by").toList().first().toMap().value("id").toInt(), rig.ids.value(kT));
        QVERIFY(gate(1).value("by").toList().isEmpty());
        // Beanstandet, dann neuer Commit: Das Urteil gilt der alten Vorlage.
        a = {};
        a.gate = QStringLiteral("test");
        a.commit = kA;
        a.verdict = taskbook::Verdict::Flagged;
        a.text = QStringLiteral("rot");
        rig.apply(kT, ref, Op::Verdict, a);
        d = rig.board.details(ask);
        QCOMPARE(gate(0).value("state").toString(), QStringLiteral("flagged"));
        QCOMPARE(gate(0).value("finding").toString(), QStringLiteral("rot"));
        a = {};
        a.commit = QStringLiteral("bbbbbbb2222");
        a.branch = QStringLiteral("zweig");
        rig.apply(kW, ref, Op::Submit, a);
        QVERIFY(!rig.board.details(ask).value("ok").toBool());   // die Bitte wartet jetzt mit der neuen Vorlage
        ask = rig.only("exception").value("key").toString();
        d = rig.board.details(ask);
        QCOMPARE(d.value("commit").toString(), QStringLiteral("bbbbbbb2222"));
        QCOMPARE(d.value("branch").toString(), QStringLiteral("zweig"));
        QCOMPARE(gate(0).value("state").toString(), QStringLiteral("open"));
        QVERIFY(gate(0).value("finding").toString().isEmpty());
        a.gate = QStringLiteral("test");
        a.verdict = taskbook::Verdict::Passed;
        a.text = QStringLiteral("gut");
        rig.apply(kT, ref, Op::Verdict, a);
        d = rig.board.details(ask);
        QCOMPARE(gate(0).value("state").toString(), QStringLiteral("passed"));
        QCOMPARE(gate(0).value("by").toList().first().toMap().value("id").toInt(), rig.ids.value(kT));
        QCOMPARE(gate(0).value("finding").toString(), QStringLiteral("gut"));
        QVERIFY(d.value("judgedMs").toDouble() > 0);
        // „Später“ blendet nur aus; erteilt gibt es den Eintrag nicht mehr.
        rig.board.later(ask);
        QVERIFY(rig.board.details(ask).value("ok").toBool());
        QCOMPARE(rig.board.grant(ask), QString());
        QCOMPARE(rig.board.details(ask), (QVariantMap{{"ok", false}}));
        const QString release = rig.only("release").value("key").toString();
        d = rig.board.details(release);
        QVERIFY(d.value("ok").toBool() && d.value("humanRule").toBool());
        QCOMPARE(gate(1).value("state").toString(), QStringLiteral("waived"));
        QVERIFY(gate(1).value("by").toList().isEmpty());
        // Läuft der Empfänger nicht mehr, steht kein Titel da.
        rig.sessions.closeSession(1);
        QCOMPARE(rig.board.details(release).value("recipientId").toInt(), -1);
        // Beanstandet, dann ausgenommen: Es zählt die Ausnahme, das Urteil steht nicht mehr da.
        Rig waived({Gate{GateKind::Test, {}}}, hierarchy::ReleaseRule::HumanOnly);
        const taskbook::TaskRef rw = waived.inReview();
        a = {};
        a.gate = QStringLiteral("test");
        a.commit = kA;
        a.verdict = taskbook::Verdict::Flagged;
        a.text = QStringLiteral("rot");
        waived.apply(kT, rw, Op::Verdict, a);
        waived.apply(kW, rw, Op::RequestException, a);
        QCOMPARE(waived.board.grant(waived.only("exception").value("key").toString()), QString());
        QCOMPARE(waived.book.book().find(rw)->state, taskbook::State::Approved);
        d = waived.board.details(waived.only("release").value("key").toString());
        QVERIFY(d.value("ok").toBool());
        QCOMPARE(gate(0).value("state").toString(), QStringLiteral("waived"));
        QVERIFY(gate(0).value("by").toList().isEmpty() && gate(0).value("finding").toString().isEmpty());
        // Andere Arten und Unsinn: nichts.
        Rig empty({}, hierarchy::ReleaseRule::HumanOnly, false);
        const QString vacancy = empty.only("vacancy").value("key").toString();
        QVERIFY(!vacancy.isEmpty());
        for (const QString &k : {vacancy, QString(), QStringLiteral("release|x"), QStringLiteral("exception|a|b|c|d")})
            QVERIFY2(!empty.board.details(k).value("ok").toBool(), qPrintable(k));
        Rig next({}, hierarchy::ReleaseRule::NextHigher);
        next.inReview();
        QVERIFY(!next.board.details(next.only("release").value("key").toString()).value("humanRule").toBool());
    }

    /// Offene Aufträge eines Knotens; Stand und Zähler wie an der Kachel.
    void openTasksOfANode()
    {
        Rig rig(twoGates(), hierarchy::ReleaseRule::HumanOnly);
        rig.inReview();
        QVariantList l = rig.board.openTasks(QStringLiteral("project"), QStringLiteral("P1"));
        QCOMPARE(l.size(), 1);
        const QVariantMap t = l.first().toMap(), tile = rig.board.tileFor(rig.ids.value(kW));
        for (const char *k : {"taskId", "title", "state", "gates", "gateCount", "passed", "waitsForYou", "waitsForOthers", "releaseBy"})
            QCOMPARE(t.value(QLatin1String(k)), tile.value(QLatin1String(k)));
        QCOMPARE(t.value("sid").toInt(), rig.ids.value(kW));
        rig.store.clearMembership(kW);   // verwaist: an keiner Kachel, aber in der Liste
        QVERIFY(!rig.board.tileFor(rig.ids.value(kW)).value("hasTask").toBool());
        l = rig.board.openTasks(QStringLiteral("project"), QStringLiteral("P1"));
        QCOMPARE(l.size(), 1);
        QCOMPARE(l.first().toMap().value("sid").toInt(), -1);
        QVERIFY(rig.board.openTasks(QStringLiteral("family"), QStringLiteral("P1")).isEmpty());
        QVERIFY(rig.board.openTasks(QStringLiteral("project"), QStringLiteral("gibtsnicht")).isEmpty());
        const auto r = rig.book.apply(rig.h(), Caller::human(), rig.book.book().tasks().first().ref, Op::Withdraw, {});
        QVERIFY(r.ok);
        QVERIFY(rig.board.openTasks(QStringLiteral("project"), QStringLiteral("P1")).isEmpty());
    }

    /// Der Mensch beendet einen Auftrag: nur am gesehenen Stand, „ausgeliefert“ erst nach Freigabe.
    /// Hält ein offener Teil den Familien-Auftrag auf, nennt die Ablehnung ihn beim Namen.
    void refusalNamesTheOpenParts()
    {
        Rig rig({}, hierarchy::ReleaseRule::HumanOnly);
        QVERIFY(rig.store.upsertFamily({QStringLiteral("F"), QStringLiteral("Werk")}));
        hierarchy::Project p = *rig.h().project(QStringLiteral("P1"));
        p.familyId = QStringLiteral("F");
        QVERIFY(rig.store.upsertProject(gatehelp::old(p)));
        QVERIFY(rig.store.setMembership({kT, {NodeKind::Family, QStringLiteral("F")}, Role::MetaCoordinator, {}}));
        const taskbook::Result fam = rig.book.assign(rig.h(), Caller::session(kT), kC, QStringLiteral("Ganzes"), {});
        QVERIFY(fam.ok);
        OpArgs a;
        a.commit = kA;
        rig.apply(kC, fam.task.ref, Op::Start);
        rig.apply(kC, fam.task.ref, Op::Submit, a);
        const QString key = rig.only("release").value("key").toString();
        const taskbook::Result late = rig.book.assign(rig.h(), Caller::session(kC), kW, QStringLiteral("Nachzügler"), {}, {}, fam.task.ref);
        QVERIFY(late.ok);
        QVERIFY2(rig.board.grant(key).contains(QStringLiteral("Nachzügler")), qPrintable(rig.board.grant(key)));
        rig.apply(kC, late.task.ref, Op::Withdraw);
        QCOMPARE(rig.board.grant(key), QString());
    }

    /// R3-8: Freigegeben wird, was dastand. Eine andere Angabe ist ein neuer Eintrag, der alte Schlüssel
    /// gibt nichts frei; auch „ausgeliefert“ gilt nur für den gezeigten Stand.
    void humanApprovesTheShownShipment()
    {
        Rig rig({}, hierarchy::ReleaseRule::HumanOnly);
        const taskbook::TaskRef ref = rig.inReview();
        const QString bare = rig.only("release").value("key").toString();
        QCOMPARE(rig.board.details(bare).value("shipment").toString(), taskbook::shipmentText(std::nullopt));
        OpArgs a;
        const auto say = [&](taskbook::Shipment::Kind k, const QString &to) { a.shipment = taskbook::Shipment{k, to}; rig.apply(kW, ref, Op::DescribeShipment, a); };
        QStringList keys{bare};
        for (const QString &to : {QStringLiteral("main"), QStringLiteral("a|b %1"), QStringLiteral("a")}) {
            say(taskbook::Shipment::Kind::Push, to);
            const QString key = rig.only("release").value("key").toString();
            QVERIFY(!key.isEmpty() && !keys.contains(key));
            for (const QString &old : std::as_const(keys)) {
                QVERIFY(!rig.board.details(old).value("ok").toBool());
                QVERIFY(!rig.board.grant(old).isEmpty());
            }
            keys << key;
            QCOMPARE(rig.board.details(key).value("shipment").toString(), taskbook::shipmentText(a.shipment));
        }
        say(taskbook::Shipment::Kind::Tag, QStringLiteral("a"));   // gleiches Ziel, andere Art
        QVERIFY(!keys.contains(rig.only("release").value("key").toString()));
        QCOMPARE(rig.board.grant(rig.only("release").value("key").toString()), QString());
        const QString node = taskbook::nodeKey(ref.node);
        const QVariantMap d = rig.board.closeDetails(node, ref.number);
        QVERIFY(d.value("canReport").toBool() && d.value("shipmentStated").toBool());
        QCOMPARE(d.value("shipment").toString(), taskbook::shipmentText(a.shipment));
        // Der Empfänger heißt auch hier wie in der Seitenleiste.
        rig.sessions.setNameRule([](const Session *) { return QStringLiteral("Fenstername"); });
        QCOMPARE(rig.board.closeDetails(node, ref.number).value("recipient").toString(), QStringLiteral("Fenstername"));
        rig.sessions.setNameRule({});
        // Eine Änderung danach lässt die Freigabe verfallen; mit neuer Freigabe gilt der alte Schlüssel nicht.
        say(taskbook::Shipment::Kind::Tag, QStringLiteral("b"));
        QVERIFY(!rig.board.closeDetails(node, ref.number).value("canReport").toBool());
        QCOMPARE(rig.board.grant(rig.only("release").value("key").toString()), QString());
        QVERIFY(!rig.board.reportReleased(d.value("key").toString()).isEmpty());
        QCOMPARE(rig.book.book().find(ref)->state, taskbook::State::ReleaseApproved);
        QCOMPARE(rig.board.reportReleased(rig.board.closeDetails(node, ref.number).value("key").toString()), QString());
    }

    void humanFinishesATask()
    {
        Rig rig({}, hierarchy::ReleaseRule::HumanOnly);
        const taskbook::TaskRef ref = rig.inReview();   // ohne Tore sofort „freigegeben“
        const QString node = taskbook::nodeKey(ref.node);
        auto state = [&] { return rig.book.book().find(ref)->state; };
        QVariantMap d = rig.board.closeDetails(node, ref.number);
        QVERIFY(d.value("ok").toBool() && !d.value("canReport").toBool());
        QCOMPARE(d.value("place").toString(), QStringLiteral("Eins"));
        QCOMPARE(d.value("recipientId").toInt(), rig.ids.value(kW));
        QVERIFY(!rig.board.reportReleased(d.value("key").toString()).isEmpty());
        QCOMPARE(state(), taskbook::State::Approved);
        QCOMPARE(rig.board.grant(rig.only("release").value("key").toString()), QString());
        // Der Schlüssel von vorher gilt nicht mehr.
        QVERIFY(!rig.board.withdraw(d.value("key").toString()).isEmpty());
        QCOMPARE(state(), taskbook::State::ReleaseApproved);
        d = rig.board.closeDetails(node, ref.number);
        QVERIFY(d.value("canReport").toBool());
        QCOMPARE(rig.board.reportReleased(d.value("key").toString()), QString());
        QCOMPARE(state(), taskbook::State::Released);
        QVERIFY(!rig.board.closeDetails(node, ref.number).value("ok").toBool());
        QVERIFY(!rig.board.withdraw(d.value("key").toString()).isEmpty());
        QCOMPARE(state(), taskbook::State::Released);

        // Zurückziehen, auch verwaist, mit Begründung im Verlauf.
        Rig other(twoGates(), hierarchy::ReleaseRule::HumanOnly);
        const taskbook::TaskRef r2 = other.inReview();
        other.store.clearMembership(kW);
        d = other.board.closeDetails(taskbook::nodeKey(r2.node), r2.number);
        QCOMPARE(d.value("recipientId").toInt(), -1);
        QCOMPARE(other.board.withdraw(d.value("key").toString(), QStringLiteral("überholt")), QString());
        QCOMPARE(other.book.book().find(r2)->state, taskbook::State::Withdrawn);
        QCOMPARE(other.book.book().find(r2)->history.last().detail, QStringLiteral("überholt"));
        for (const QString &k : {QString(), QStringLiteral("finish|x|1"), QStringLiteral("finish")})
            QVERIFY2(!other.board.withdraw(k).isEmpty(), qPrintable(k));
    }

    /// Freigegeben wird die Angabe aus dem Schlüssel: Steht am Auftrag inzwischen eine andere, lehnt das
    /// Buch mit seinem eigenen Grund ab. Mit dem neuen Schlüssel gelingt es, auch mit Sonderzeichen im Ziel.
    void grantCarriesTheShipmentThatWasShown()
    {
        Rig rig({}, hierarchy::ReleaseRule::HumanOnly);
        const taskbook::TaskRef ref = rig.inReview();
        const auto say = [&](const std::optional<taskbook::Shipment> &s) { OpArgs a; a.shipment = s; rig.apply(kW, ref, Op::DescribeShipment, a); };
        const auto key = [&] { return rig.only("release").value("key").toString(); };
        const QString unseen = taskbook::reasonText(taskbook::Reason::ShipmentUnseen);
        const QString none = key();
        say(taskbook::Shipment{taskbook::Shipment::Kind::Push, QStringLiteral("main")});
        const QString push = key();
        QCOMPARE(rig.board.grant(none), unseen);
        say(taskbook::Shipment{taskbook::Shipment::Kind::Tag, QStringLiteral("v1|2:3 %7C")});
        QCOMPARE(rig.board.grant(push), unseen);
        QVERIFY(!rig.board.decline(push).isEmpty());   // zurückweisen: weiter nur am gezeigten Stand
        QCOMPARE(rig.book.book().find(ref)->state, taskbook::State::Approved);
        QCOMPARE(rig.board.grant(key()), QString());
        QCOMPARE(rig.book.book().find(ref)->state, taskbook::State::ReleaseApproved);
    }

    /// Eine Ausnahme gilt für die gezeigte Vorlage: Nach einer neuen, auch mit einem zurückgeholten Commit, ist der alte
    /// Schlüssel ungültig, und ein „Später“ blendet den neuen Eintrag nicht aus.
    void exceptionKeyNamesTheSubmission()
    {
        Rig rig(twoGates(), hierarchy::ReleaseRule::HumanOnly);
        const taskbook::TaskRef ref = rig.inReview();
        OpArgs a;
        a.gate = QStringLiteral("review:a");
        a.text = QStringLiteral("kein Reviewer");
        rig.apply(kW, ref, Op::RequestException, a);
        QString old = rig.only("exception").value("key").toString();
        QCOMPARE(rig.board.details(old).value("requestedMs").toLongLong(), rig.book.book().find(ref)->exceptions.first().requestedMs);
        rig.board.later(old);
        QStringList seen{old};
        for (const QString &commit : {kB, kA}) {
            OpArgs s;
            s.commit = commit;
            rig.apply(kW, ref, Op::Submit, s);
            const QString now = rig.only("exception").value("key").toString();
            QVERIFY2(!now.isEmpty(), "„Später“ für die alte Vorlage verbirgt die neue");
            QVERIFY(!seen.contains(now));
            seen << now;
            QVERIFY(!rig.board.details(old).value("ok").toBool());
            QVERIFY(!rig.board.grant(old).isEmpty() && !rig.board.decline(old).isEmpty());
            QCOMPARE(rig.book.book().find(ref)->exceptions.first().status, taskbook::Exception::Status::Pending);
            old = now;
        }
        QCOMPARE(rig.board.grant(old), QString());
        QCOMPARE(rig.book.book().find(ref)->exceptions.first().status, taskbook::Exception::Status::Granted);
    }

    /// D6: Ein `|` in Kennung, Tor oder Profil zerlegt keinen Schlüssel.
    void keysSurviveABar()
    {
        const QString pid = QStringLiteral("P|1|2");
        const QString profile = QStringLiteral("a|b");
        Rig rig({Gate{GateKind::Test, {}}, Gate{GateKind::Review, profile}}, hierarchy::ReleaseRule::HumanOnly, true,
                pid, profile);
        QCOMPARE(rig.h().project(pid) != nullptr, true);
        const taskbook::TaskRef ref = rig.inReview();
        OpArgs a;
        a.gate = QStringLiteral("review:a|b");
        rig.apply(kW, ref, Op::RequestException, a);
        const QVariantMap item = rig.only("exception");
        QCOMPARE(item.value("gate").toString(), gatehelp::id(pid, "review:a|b"));
        const QString key = item.value("key").toString();
        QCOMPARE(key.count(QLatin1Char('|')), 6);   // genau sieben Teile
        QCOMPARE(rig.board.grant(key), QString());
        QCOMPARE(taskbook::gateState(*rig.book.book().find(ref), gatehelp::id(pid, "review:a|b")),
                 taskbook::GateState::Waived);
        // Unbesetzte Stelle mit derselben Kennung: drei Teile.
        Rig empty({}, hierarchy::ReleaseRule::HumanOnly, false, pid);
        bool vacancy = false;
        for (const QVariant &v : empty.board.waiting()) {
            const QVariantMap m = v.toMap();
            if (m.value("kind") != QLatin1String("vacancy")) continue;
            vacancy = true;
            QCOMPARE(m.value("key").toString().count(QLatin1Char('|')), 2);
            QCOMPARE(m.value("node").toString(), QStringLiteral("project:") + pid);
        }
        QVERIFY(vacancy);
        // Ein Schlüssel mit unmaskiertem Teil trifft nichts.
        QVERIFY(!rig.board.grant(QStringLiteral("exception|project:P|1|2|1|test|1|a|1")).isEmpty());
    }

    void releaseOnlyWhereTheHumanDecides()
    {
        // Ohne Tore ist der Auftrag nach der Meldung freigegeben (E16); nur der Mensch gibt frei.
        Rig rig({}, hierarchy::ReleaseRule::HumanOnly);
        const taskbook::TaskRef ref = rig.inReview();
        QCOMPARE(rig.book.book().find(ref)->state, taskbook::State::Approved);
        QString key = rig.only("release").value("key").toString();
        QVERIFY(!key.isEmpty());
        QCOMPARE(rig.board.grant(key), QString());
        QCOMPARE(rig.book.book().find(ref)->state, taskbook::State::ReleaseApproved);
        QVERIFY(rig.only("release").isEmpty());
        // Der Schlüssel gilt dem gesehenen Commit: Kommt dazwischen ein neuer, gibt der alte nichts frei.
        Rig race({}, hierarchy::ReleaseRule::HumanOnly);
        const taskbook::TaskRef rr = race.inReview();
        const QString seen = race.only("release").value("key").toString();
        QVERIFY(seen.contains(kA));
        OpArgs b;
        b.commit = QStringLiteral("bbbbbbb2222");
        race.apply(kW, rr, Op::Submit, b);   // ohne Tore sofort wieder „freigegeben“
        QCOMPARE(race.book.book().find(rr)->state, taskbook::State::Approved);
        QVERIFY(!race.board.grant(seen).isEmpty());
        QVERIFY(!race.board.decline(seen).isEmpty());
        QCOMPARE(race.book.book().find(rr)->state, taskbook::State::Approved);
        race.board.later(seen);
        QVERIFY(race.only("release").value("key").toString().contains(QStringLiteral("bbbbbbb2222")));
        // Zurückgeben.
        Rig back({}, hierarchy::ReleaseRule::HumanOnly);
        const taskbook::TaskRef r2 = back.inReview();
        key = back.only("release").value("key").toString();
        QCOMPARE(back.board.decline(key, QStringLiteral("noch nicht")), QString());
        QCOMPARE(back.book.book().find(r2)->state, taskbook::State::Rework);

        // „Nächsthöhere Stelle“ mit einem Meta-Coordinator darüber: Er gibt frei, nicht der
        // Mensch; bei „Wartet auf Sie“ steht nichts (A14).
        Rig meta({}, hierarchy::ReleaseRule::NextHigher);
        hierarchy::Hierarchy h = meta.store.hierarchy();
        h.upsertFamily({QStringLiteral("F1"), QStringLiteral("Familie")});
        hierarchy::Project p = *h.project(QStringLiteral("P1"));
        p.familyId = QStringLiteral("F1");
        h.upsertProject(gatehelp::old(p));
        h.setMembership(Membership{QStringLiteral("f0000000-0000-4000-8000-00000000000a"),
                                   NodeRef{NodeKind::Family, "F1"}, Role::MetaCoordinator, {}});
        meta.store.replace(h);
        meta.sessions.setNextSessionUid(QStringLiteral("f0000000-0000-4000-8000-00000000000a"));
        const int metaRow = meta.sessions.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600);
        const taskbook::TaskRef r3 = meta.inReview();
        QCOMPARE(meta.book.book().find(r3)->state, taskbook::State::Approved);
        QVERIFY(meta.only("release").isEmpty());
        // Stufe 5: Läuft der Meta-Coordinator nicht (Sitzung geschlossen), wartet die Freigabe
        // auf den Menschen, mit Grund.
        QSignalSpy changed(&meta.board, &TaskBoard::waitingChanged);
        meta.sessions.closeSession(metaRow);
        QVERIFY(changed.count() >= 1);
        QCOMPARE(meta.only("release").value("why").toString(), QStringLiteral("not-running"));
        QVERIFY(meta.board.grant(meta.only("release").value("key").toString()).isEmpty());
        QCOMPARE(meta.book.book().find(r3)->state, taskbook::State::ReleaseApproved);
        // Ohne jemanden darüber bleibt es beim Menschen.
        Rig alone({}, hierarchy::ReleaseRule::NextHigher);
        alone.inReview();
        QVERIFY(!alone.only("release").isEmpty());
        QCOMPARE(alone.only("release").value("why").toString(), QStringLiteral("human-only"));
        // Projekt in einer Familie ohne Meta-Coordinator: die Stelle ist unbesetzt.
        Rig vacant({}, hierarchy::ReleaseRule::NextHigher);
        hierarchy::Hierarchy hv = vacant.store.hierarchy();
        hv.upsertFamily({QStringLiteral("F1"), QStringLiteral("Familie")});
        hierarchy::Project pv = *hv.project(QStringLiteral("P1"));
        pv.familyId = QStringLiteral("F1");
        hv.upsertProject(gatehelp::old(pv));
        vacant.store.replace(hv);
        vacant.inReview();
        QCOMPARE(vacant.only("release").value("why").toString(), QStringLiteral("vacant"));
    }

    /// Stufe 5: Eine Familie mit Sitzungen an ihr, aber ohne Meta-Coordinator ist eine
    /// unbesetzte Stelle; mit Meta-Coordinator nicht, ohne Sitzungen an ihr auch nicht.
    void familyVacancy()
    {
        Rig rig({}, hierarchy::ReleaseRule::HumanOnly);
        hierarchy::Hierarchy h = rig.store.hierarchy();
        h.upsertFamily({QStringLiteral("F1"), QStringLiteral("Familie")});
        rig.store.replace(h);
        auto familyVacancies = [&] {
            int n = 0;
            for (const QVariant &v : rig.board.waiting())
                n += v.toMap().value("key").toString() == QLatin1String("vacancy|family:F1|meta-coordinator");
            return n;
        };
        QCOMPARE(familyVacancies(), 0);   // leere Familie
        h.setMembership(Membership{QStringLiteral("e0000000-0000-4000-8000-00000000000e"),
                                   NodeRef{NodeKind::Family, "F1"}, Role::Reviewer, QStringLiteral("a")});
        rig.store.replace(h);
        QCOMPARE(familyVacancies(), 1);
        h.setMembership(Membership{QStringLiteral("f0000000-0000-4000-8000-00000000000a"),
                                   NodeRef{NodeKind::Family, "F1"}, Role::MetaCoordinator, {}});
        rig.store.replace(h);
        QCOMPARE(familyVacancies(), 0);
    }

    void vacancyOnlyLater()
    {
        Rig rig(twoGates(), hierarchy::ReleaseRule::HumanOnly, false);
        const QVariantMap v = rig.only("vacancy");
        QCOMPARE(v.value("projectId").toString(), QStringLiteral("P1"));
        QCOMPARE(v.value("role").toString(), QStringLiteral("coordinator"));
        QVERIFY(!rig.board.grant(v.value("key").toString()).isEmpty());
        QVERIFY(!rig.board.decline(v.value("key").toString()).isEmpty());
        rig.board.later(v.value("key").toString());
        QVERIFY(rig.only("vacancy").isEmpty());
        // „Später“ gilt bis zum nächsten Start: eine neue Tafel zeigt sie wieder.
        TaskBoard fresh;
        fresh.setStoresForTest(&rig.store, &rig.book);
        QCOMPARE(fresh.waitingCount(), 1);
        // Besetzt: weg.
        hierarchy::Hierarchy h = rig.store.hierarchy();
        h.setMembership(Membership{kC, NodeRef{NodeKind::Project, "P1"}, Role::Coordinator, {}});
        rig.store.replace(h);
        QCOMPARE(fresh.waitingCount(), 0);
    }

    void tileShowsTaskAndGates()
    {
        Rig rig(twoGates(), hierarchy::ReleaseRule::HumanOnly);
        QVERIFY(!rig.board.tileFor(rig.ids.value(kW)).value("hasTask").toBool());
        const taskbook::TaskRef ref = rig.inReview();
        OpArgs v;
        v.gate = QStringLiteral("test");
        v.commit = kA;
        v.verdict = taskbook::Verdict::Flagged;
        rig.apply(kT, ref, Op::Verdict, v);
        const QVariantMap tile = rig.board.tileFor(rig.ids.value(kW));
        QVERIFY(tile.value("hasTask").toBool());
        QCOMPARE(tile.value("taskId").toString(), QStringLiteral("A-1"));
        QCOMPARE(tile.value("state").toString(), QStringLiteral("rework"));
        QCOMPARE(tile.value("gateCount").toInt(), 2);
        QCOMPARE(tile.value("flagged").toInt(), 1);
        QCOMPARE(tile.value("open").toInt(), 1);
        QVERIFY(!tile.value("showCount").toBool());
        const QVariantList gates = tile.value("gates").toList();
        QCOMPARE(gates.at(0).toMap().value("state").toString(), QStringLiteral("flagged"));
        QCOMPARE(gates.at(1).toMap().value("state").toString(), QStringLiteral("open"));
        QCOMPARE(gates.at(0).toMap().value("name").toString(), QStringLiteral("Test"));
        QCOMPARE(gates.at(1).toMap().value("name").toString(), QStringLiteral("Review a"));
        QCOMPARE(tile.value("more").toInt(), 0);
        // Der Tester hat keinen eigenen Auftrag.
        QVERIFY(!rig.board.tileFor(rig.ids.value(kT)).value("hasTask").toBool());
        QVERIFY(!rig.board.tileFor(9999).value("hasTask").toBool());
    }

    /// V4: Die Kachel zeigt nur, was die Sitzung heute führt. Jeder Weg, der den Bezug löst, nimmt
    /// den Auftrag von der Kachel; im Buch bleibt er, und kehrt der Bezug zurück, ist er wieder da.
    void orphanedTaskLeavesTheTile_data()
    {
        QTest::addColumn<QString>("what");
        for (const char *w : {"umgehängt", "andere Rolle", "ohne Zugehörigkeit", "Projekt gelöscht"}) QTest::newRow(w) << QString::fromUtf8(w);
    }
    void orphanedTaskLeavesTheTile()
    {
        QFETCH(QString, what);
        Rig rig(twoGates(), hierarchy::ReleaseRule::HumanOnly);
        const taskbook::TaskRef ref = rig.inReview();
        OpArgs a;
        a.gate = QStringLiteral("test");
        a.text = QStringLiteral("kein Tester");
        rig.apply(kW, ref, Op::RequestException, a);
        const int w = rig.ids.value(kW);
        QVERIFY(rig.board.tileFor(w).value("hasTask").toBool());
        QCOMPARE(rig.only("exception").value("sid").toInt(), w);
        const hierarchy::Hierarchy before = rig.h();
        hierarchy::Hierarchy h = before;
        hierarchy::Project two;
        two.id = QStringLiteral("P2");
        two.name = QStringLiteral("Zwei");
        h.upsertProject(gatehelp::old(two));
        if (what == QStringLiteral("umgehängt")) h.setMembership(Membership{kW, {NodeKind::Project, two.id}, Role::Worker, {}});
        else if (what == QLatin1String("andere Rolle")) h.setMembership(Membership{kW, {NodeKind::Project, "P1"}, Role::Reviewer, {QStringLiteral("a")}});
        else if (what == QStringLiteral("ohne Zugehörigkeit")) h.clearMembership(kW);
        else if (what == QStringLiteral("Projekt gelöscht")) h.removeProject(QStringLiteral("P1"));
        else QFAIL("unbekannter Fall");
        rig.store.replace(h);
        QVERIFY(rig.book.book().find(ref));
        QVERIFY(!rig.board.tileFor(w).value("hasTask").toBool());
        // Die Bitte steht weiter im Seitenfeld, aber an keiner Kachel. Ohne Projekt gibt es keine
        // Prüfkette mehr, und das Buch nähme keine Antwort an.
        if (what == QStringLiteral("Projekt gelöscht")) QVERIFY(rig.only("exception").isEmpty());
        else QCOMPARE(rig.only("exception").value("sid").toInt(), -1);
        rig.store.replace(before);
        QVERIFY(rig.board.tileFor(w).value("hasTask").toBool());
        // Ein Auftrag, dessen AUFTRAGGEBER fort ist, bleibt beim Empfänger.
        h = before;
        h.clearMembership(kC);
        rig.store.replace(h);
        QVERIFY(rig.board.tileFor(w).value("hasTask").toBool());
    }

    // L1: Ein Auftrag ohne Projekt, den die Ablage stehen lassen musste (der Aufbau fehlte beim Laden),
    // steht genau einmal im Feld, auch wenn er auf eine Freigabe wartete, an keiner Kachel, und geht mit
    // dem Zurückziehen. Ohne solche Aufträge gibt es die Art nicht.
    void taskWithoutProjectWaitsForYou()
    {
        Rig rig({}, hierarchy::ReleaseRule::HumanOnly);
        const taskbook::TaskRef ref = rig.inReview();
        QVERIFY(!rig.only("release").isEmpty() && rig.only("orphan").isEmpty());
        QVERIFY(rig.store.removeProject("P1"));
        rig.book.followHierarchy(&rig.store);
        QCOMPARE(rig.board.waitingCount(), 1);
        const QVariantMap m = rig.only("orphan");
        QCOMPARE(m.value("node").toString(), taskbook::nodeKey(ref.node));
        QCOMPARE(m.value("number").toInt(), ref.number);
        QCOMPARE(m.value("title").toString(), QStringLiteral("Bauen"));
        QCOMPARE(m.value("sid").toInt(), -1);
        rig.board.later(m.value("key").toString());
        QCOMPARE(rig.board.waitingCount(), 0);
        QCOMPARE(rig.board.laterCount(), 1);
        const QVariantMap d = rig.board.closeDetails(m.value("node").toString(), ref.number);
        QVERIFY(d.value("ok").toBool() && !d.value("canReport").toBool());
        QSignalSpy changed(&rig.board, &TaskBoard::waitingChanged);
        QCOMPARE(rig.board.withdraw(d.value("key").toString(), {}), QString());
        QTRY_VERIFY(changed.count() > 0);
        QCOMPARE(rig.board.laterCount(), 0);
        QCOMPARE(rig.book.book().find(ref)->state, taskbook::State::Withdrawn);
    }

    void fiveGatesShowACount()
    {
        QList<Gate> five{Gate{GateKind::Test, {}}};
        for (const char *p : {"a", "b", "c", "d"}) five << Gate{GateKind::Review, QString::fromLatin1(p)};
        Rig rig(five, hierarchy::ReleaseRule::HumanOnly);
        rig.inReview();
        QVERIFY(rig.book.assign(rig.h(), Caller::session(kC), kW, QStringLiteral("Zweiter"), {}).ok);
        const QVariantMap tile = rig.board.tileFor(rig.ids.value(kW));
        QCOMPARE(tile.value("gateCount").toInt(), 5);
        QVERIFY(tile.value("showCount").toBool());
        QCOMPARE(tile.value("more").toInt(), 1);
        Rig four(QList<Gate>(five.begin(), five.begin() + 4), hierarchy::ReleaseRule::HumanOnly);
        four.inReview();
        QVERIFY(!four.board.tileFor(four.ids.value(kW)).value("showCount").toBool());
    }

    // R8: „A-1“ gibt es in jedem Projekt. Wartet die in P1 auf den Menschen, darf die in P2 das
    // Kennzeichen nicht erben.
    void sameNumberInTwoProjects()
    {
        Rig rig({}, hierarchy::ReleaseRule::HumanOnly);
        rig.inReview();
        hierarchy::Project two;
        two.id = QStringLiteral("P2");
        two.name = QStringLiteral("Zwei");
        QVERIFY(rig.store.upsertProject(gatehelp::old(two)));
        QVERIFY(rig.store.setMembership({kT, {NodeKind::Project, two.id}, Role::Worker, {}}));
        const taskbook::Result r = rig.book.assign(rig.h(), Caller::human(), kT, QStringLiteral("Anderer"), {});
        QVERIFY(r.ok);
        const QVariantMap one = rig.board.tileFor(rig.ids.value(kW)), other = rig.board.tileFor(rig.ids.value(kT));
        QCOMPARE(one.value("taskId").toString(), other.value("taskId").toString());
        QVERIFY(one.value("waitsForYou").toBool() && !one.value("waitsForOthers").toBool());
        QVERIFY(!other.value("waitsForYou").toBool() && !other.value("waitsForOthers").toBool());
    }

    /// QTMUX-187: die Prüfschritte eines Auftrags für die Oberfläche.
    void checksOfATask()
    {
        const auto step = [](const char *id, const char *name, GateKind kind, const char *profile, const char *text) {
            return Gate{kind, QString::fromUtf8(profile), QString::fromUtf8(id), QString::fromUtf8(name), QString::fromUtf8(text)};
        };
        const QList<Gate> chain{step("u", "Unit-Tests", GateKind::Test, "", "Alle."), step("g", "Am Gerät", GateKind::Test, "", ""),
                                step("s", "Sicherheit", GateKind::Review, "a", "Lesen.")};
        Rig rig(chain, hierarchy::ReleaseRule::HumanOnly);
        const taskbook::TaskRef ref = rig.inReview();
        OpArgs a;
        a.gate = QStringLiteral("u");
        a.commit = kA;
        a.text = QStringLiteral("42 Fälle");
        rig.apply(kT, ref, Op::Verdict, a);
        QVERIFY(!rig.board.checks("project:P1", ref.number).value("steps").toList().at(0).toMap().value("instructionsChanged").toBool());
        // Danach ändert der Mensch die Anweisung: Am Urteil steht die von damals.
        hierarchy::Project p = *rig.h().project("P1");
        p.gates[0].instructions = QStringLiteral("Neue Anweisung.");
        QVERIFY(rig.store.upsertProject(gatehelp::old(p)));
        const QVariantMap r = rig.board.checks("project:P1", ref.number);
        QVERIFY(r.value("ok").toBool());
        const QVariantList s = r.value("steps").toList();
        QCOMPARE(s.size(), 3);
        const auto at = [&s](int i, const char *key) { return s.at(i).toMap().value(QString::fromLatin1(key)); };
        QCOMPARE(at(0, "state").toString(), QStringLiteral("passed"));
        QCOMPARE(at(0, "by").toStringList(), QStringList{kT});
        QCOMPARE(at(0, "instructions").toString(), QStringLiteral("Alle."));
        QVERIFY(at(0, "asJudged").toBool() && at(0, "atMs").toDouble() > 0);
        QVERIFY(at(0, "instructionsChanged").toBool() && !at(1, "instructionsChanged").toBool());
        {   // Ohne Kopie am Urteil (damals keine, oder das Buch ließ sie fallen) behauptet niemand eine Abweichung.
            QList<Gate> bare = chain;
            bare[0].instructions.clear();
            Rig other(bare, hierarchy::ReleaseRule::HumanOnly);
            const taskbook::TaskRef r2 = other.inReview();
            other.apply(kT, r2, Op::Verdict, a);
            hierarchy::Project q = *other.h().project("P1");
            q.gates[0].instructions = QStringLiteral("Später.");
            QVERIFY(other.store.upsertProject(gatehelp::old(q)));
            const QVariantMap first = other.board.checks("project:P1", r2.number).value("steps").toList().first().toMap();
            QVERIFY(first.value("asJudged").toBool() && !first.value("instructionsChanged").toBool());
            QCOMPARE(first.value("instructions").toString(), QString());
        }
        QCOMPARE(at(0, "finding").toString(), QStringLiteral("42 Fälle"));
        QCOMPARE(at(1, "state").toString(), QStringLiteral("open"));
        QCOMPARE(at(1, "waitsFor").toInt(), 0);
        QCOMPARE(at(1, "by").toStringList(), QStringList{kT});
        QVERIFY(!at(1, "noChecker").toBool() && !at(1, "asJudged").toBool());
        QCOMPARE(at(2, "waitsFor").toInt(), 2);
        QCOMPARE(at(2, "kind").toString(), QStringLiteral("review"));
        QCOMPARE(at(2, "instructions").toString(), QStringLiteral("Lesen."));
        QVERIFY(at(2, "noChecker").toBool());      // im Projekt gibt es keinen Reviewer
        a.gate = QStringLiteral("s");
        QVERIFY(rig.book.apply(rig.h(), Caller::human(), ref, Op::GrantException, a).ok);
        const QVariantMap waived = rig.board.checks("project:P1", ref.number).value("steps").toList().at(2).toMap();
        QCOMPARE(waived.value("state").toString(), QStringLiteral("waived"));
        QVERIFY(waived.value("atMs").toDouble() > 0 && waived.value("by").toStringList().isEmpty() && !waived.value("noChecker").toBool());
        QVERIFY(!rig.board.checks("project:P1", 99).value("ok").toBool());
        // Kachel und Liste kennen den Stand „wartet“ nicht als eigenen Wert.
        for (const QVariant &g : rig.board.tileFor(rig.ids.value(kW)).value("gates").toList())
            QVERIFY(QStringList({"open", "passed", "flagged", "waived"}).contains(g.toMap().value("state").toString()));
    }

    /// Hinweise nach dem Lesen beschädigter Dateien; abhaken schreibt die bereinigte Fassung.
    void cleanedFilesAreTold()
    {
        Rig rig({Gate{GateKind::Test, {}}}, hierarchy::ReleaseRule::HumanOnly);
        QVERIFY(rig.board.cleanedNotices().isEmpty());
        const QString path = rig.store.filePath();
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QByteArray data = f.readAll();
        f.close();
        data.replace("\"name\":\"Test\"", "\"name\":\"Te\\u200bst\"");
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write(data) == data.size());
        f.close();
        rig.store.load();
        const QVariantList n = rig.board.cleanedNotices();
        QCOMPARE(n.size(), 1);
        QCOMPARE(n.first().toMap().value("key").toString(), QStringLiteral("structure"));
        QVERIFY(!n.first().toMap().value("text").toString().isEmpty());
        QSignalSpy changed(&rig.board, &TaskBoard::waitingChanged);
        rig.board.dismissCleaned(QStringLiteral("structure"));
        QVERIFY(changed.size() >= 1 && rig.board.cleanedNotices().isEmpty());
    }

    void withoutStoresNothing()
    {
        TaskBoard b;
        b.setStoresForTest(nullptr, nullptr);
        HierarchyStore::setInstance(nullptr);
        TaskBookStore::setInstance(nullptr);
        QCOMPARE(b.waitingCount(), 0);
        QVERIFY(!b.tileFor(1).value("hasTask").toBool());
        QVERIFY(!b.grant(QStringLiteral("release|project:P1|1")).isEmpty());
    }
};

}  // namespace qtmux

QTEST_GUILESS_MAIN(qtmux::TestTaskBoard)
#include "tst_taskboard.moc"
