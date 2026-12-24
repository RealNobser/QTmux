#include <QtTest>
#include <QSignalSpy>
#include <QTemporaryDir>

#include "gate_helpers.h"
#include "HierarchyStore.h"
#include "ITerminalBackend.h"
#include "Session.h"
#include "SessionAlert.h"
#include "SessionModel.h"
#include "SidebarModel.h"
#include "Window.h"
#include "WindowModel.h"
#include "TestSpeaks.h"

/// Meldezustand je Sitzung und Fenster (QTMUX-204): wartet, Fehler (auch eine fehlgeschlagene
/// Verbindung), steht still; der dringlichste je Fenster über alle Teilfenster; „zur nächsten
/// wechseln“ in der Reihenfolge der Seitenleiste. Echte Modelle, keine Oberfläche.

namespace qtmux {

using hierarchy::Membership;
using hierarchy::NodeKind;
using hierarchy::Project;
using hierarchy::Role;

namespace {

class FakeBackend final : public ITerminalBackend {
public:
    bool start(int, int) override { setState(BackendState::Running); return true; }
    void write(const QByteArray &) override {}
    void resize(int, int) override {}
    void terminate() override { setState(BackendState::Closed); }
    qint64 processId() const override { return -1; }
    void fail() { setState(BackendState::Error); }
    void recover() { setState(BackendState::Running); }
    void feed(const QByteArray &d) { emit dataReceived(d); }
};

QString uid(int n) { return QStringLiteral("c0000000-0000-4000-8000-%1").arg(n, 12, 10, QLatin1Char('0')); }

QString layout(const QList<int> &sids)
{
    QStringList leaves;
    for (int s : sids)
        leaves << QStringLiteral(R"({"paneId":%1,"sessionId":%2,"cfg":{"type":0}})").arg(1000 + s).arg(s);
    if (leaves.size() == 1) return leaves.constFirst();
    QStringList sizes(leaves.size(), QStringLiteral("1"));
    return QStringLiteral(R"({"orientation":1,"sizes":[%1],"children":[%2]})")
        .arg(sizes.join(QLatin1Char(',')), leaves.join(QLatin1Char(',')));
}

} // namespace

class TestSessionAlert : public QObject {
    Q_OBJECT

    struct Rig {
        QTemporaryDir dir;
        SessionModel sessions;
        WindowModel windows;
        HierarchyStore store;
        SidebarModel sidebar;
        QHash<int, FakeBackend *> backends;   // Nummer der Sitzung → Backend

        Rig() : store(dir.filePath(QStringLiteral("h.json")), dir.filePath(QStringLiteral("a.jsonl")))
        {
            store.setSaveDelayMs(0);
            store.load();
            sidebar.setPersistForTest(false);
            sidebar.setStoreForTest(&store);
            sidebar.setSessions(&sessions);
            sidebar.setWindows(&windows);
        }
        int add(int n)
        {
            sessions.setNextSessionUid(uid(n));
            auto *s = static_cast<Session *>(
                sessions.sessionAt(sessions.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600)));
            auto *b = new FakeBackend;
            s->attachBackend(b, Session::Type::Shell, 80, 24);
            s->start(80, 24);
            backends.insert(s->id(), b);
            return s->id();
        }
        Window *window(const QList<int> &sids)
        {
            auto *w = static_cast<Window *>(windows.windowAt(windows.createWindow()));
            w->setLayoutJson(layout(sids));
            return w;
        }
        void report(int sid, const char *what)
        {
            sessions.sessionById(sid)->requestActivity(QString::fromLatin1(what));
        }
        /// Ein Agent, der „arbeitet“ zeigt und dessen Bildschirm steht.
        void stall(int sid)
        {
            Session *s = sessions.sessionById(sid);
            s->setRestoredAgent(QStringLiteral("claude"), QStringLiteral("claude"));
            s->setStallThresholdMs(1000);
            s->setStallMaxGapMs(0);
            backends.value(sid)->feed("\x1b[2J\x1b[HArbeit (9s, esc to interrupt)");
            s->sampleStall(0);
            s->sampleStall(2000);
            QVERIFY(s->stalled());
        }
        QVariantMap of(const Window *w) const { return sessions.alertFor(w->sessionIds()); }
    };

private slots:
    void worstOfOne()
    {
        SessionAlerts a;
        QCOMPARE(a.worst(), SessionAlert::None);
        a.stalled = true;
        QCOMPARE(a.worst(), SessionAlert::Stalled);
        a.waiting = true;
        QCOMPARE(a.worst(), SessionAlert::Waiting);
        a.error = true;
        QCOMPARE(a.worst(), SessionAlert::Error);
        QVERIFY(a.has(SessionAlert::Stalled) && a.has(SessionAlert::Waiting));
        QVERIFY(!a.has(SessionAlert::None));
    }

    // Die ganze Tabelle: jeder Zustand allein und zusammen, gefordert oder nicht, vor dem Menschen oder nicht.
    void whatPulses()
    {
        for (int bits = 0; bits < 8; ++bits) {
            const SessionAlerts a{bool(bits & 1), bool(bits & 2), bool(bits & 4)};      // steht still, wartet, Fehler
            for (const bool inFront : {false, true}) {
                QVERIFY(alertPulses(a, true, inFront));         // gefordert: immer
                QVERIFY2(alertPulses(a, false, inFront) == (!inFront && (bits & 3) != 0), qPrintable(QString::number(bits)));
            }
        }
    }

    // Dieselbe Regel an einem Fenster mit zwei Teilfenstern.
    void theSessionInFrontDoesNotPulse()
    {
        Rig r;
        const int a = r.add(1), b = r.add(2);
        const QList<int> both{a, b};
        const auto pulses = [&](int front) { return r.sessions.alertFor(both, front).value(QStringLiteral("pulses")).toBool(); };
        QVERIFY(!pulses(-1));
        r.report(a, "waiting");
        QVERIFY(pulses(-1) && pulses(b));
        QVERIFY(!pulses(a));                 // der Mensch hat sie vor sich
        r.report(b, "waiting");
        QVERIFY(pulses(a) && pulses(b));     // die andere wartet auch
        r.report(b, "error");                // gezeigt wird der Fehler, der steht; a wartet noch
        QVERIFY(pulses(-1) && pulses(b));
        QVERIFY(!pulses(a));
        r.report(a, "idle");
        QVERIFY(!pulses(-1));                // ein Fehler allein
        r.report(b, "idle");
        // Vorn „wartet“, daneben „steht still“: Gezeigt wird das Dringlichere, gepulst wegen des anderen, auch ohne dass
        // es Aufmerksamkeit fordert.
        r.stall(b);
        r.sessions.sessionById(b)->setActive(true);
        QVERIFY(r.sessions.sessionById(b)->stalled() && !r.sessions.sessionById(b)->needsAttention());
        r.report(a, "waiting");
        QCOMPARE(r.sessions.alertFor(both, a).value(QStringLiteral("alert")).toInt(), int(SessionModel::WaitingAlert));
        QVERIFY(pulses(a));
        r.report(a, "idle");
        QVERIFY(!pulses(b));                 // vor dem Menschen
    }

    void nextWrapsAround()
    {
        const SessionAlerts none, wait{false, true, false}, err{false, false, true};
        const QList<SessionAlertEntry> l{{10, wait}, {20, none}, {30, err}, {40, wait}};
        QCOMPARE(nextWithAlert(l, SessionAlert::Waiting, 10), 40);
        QCOMPARE(nextWithAlert(l, SessionAlert::Waiting, 40), 10);
        QCOMPARE(nextWithAlert(l, SessionAlert::Waiting, 20), 40);
        QCOMPARE(nextWithAlert(l, SessionAlert::Error, 30), 30);      // die einzige: sie selbst
        QCOMPARE(nextWithAlert(l, SessionAlert::Waiting, -1), 10);    // unbekannt: von vorn
        QCOMPARE(nextWithAlert(l, SessionAlert::Stalled, 10), -1);
        QCOMPARE(nextWithAlert({}, SessionAlert::Error, 10), -1);
    }

    // Eine fehlgeschlagene Verbindung zählt als Fehler, ohne dass sich jemand selbst meldet, und
    // die Anzeige erfährt davon.
    void failedConnectionIsAnError()
    {
        Rig r;
        const int s = r.add(1);
        Window *w = r.window({s});
        QCOMPARE(r.sessions.errorCount(), 0);
        QCOMPARE(r.of(w).value(QStringLiteral("alert")).toInt(), int(SessionModel::NoAlert));
        QCOMPARE(r.of(w).value(QStringLiteral("sid")).toInt(), -1);
        QSignalSpy spy(&r.sessions, &SessionModel::countersChanged);
        r.backends.value(s)->fail();
        QVERIFY(spy.count() >= 1);
        QCOMPARE(r.sessions.errorCount(), 1);
        QCOMPARE(r.of(w).value(QStringLiteral("alert")).toInt(), int(SessionModel::ErrorAlert));
        QCOMPARE(r.sidebar.nextSessionWith(SessionModel::ErrorAlert, -1), s);
        // Meldet sie sich zusätzlich selbst, bleibt es eine.
        r.report(s, "error");
        QCOMPARE(r.sessions.errorCount(), 1);
        r.report(s, "idle");
        QCOMPARE(r.sessions.errorCount(), 1);
        spy.clear();
        r.backends.value(s)->recover();
        QVERIFY(spy.count() >= 1);
        QCOMPARE(r.sessions.errorCount(), 0);
        // Der echte Weg: Ein serieller Anschluss, den es nicht gibt.
        QVERIFY(r.sessions.createSerialSession(QStringLiteral("qtmux-test-kein-port"), 9600) >= 0);
        QCOMPARE(r.sessions.errorCount(), 1);
    }

    // Fehler vor wartet vor steht still, über alle Teilfenster.
    void worstOfAWindow()
    {
        Rig r;
        const int a = r.add(1), b = r.add(2), c = r.add(3), d = r.add(4);
        Window *w = r.window({a, b, c});
        Window *other = r.window({d});
        r.stall(a);
        QCOMPARE(r.sessions.stalledCount(), 1);
        QCOMPARE(r.of(w).value(QStringLiteral("alert")).toInt(), int(SessionModel::StalledAlert));
        QCOMPARE(r.of(w).value(QStringLiteral("sid")).toInt(), a);
        r.report(c, "waiting");
        QCOMPARE(r.of(w).value(QStringLiteral("alert")).toInt(), int(SessionModel::WaitingAlert));
        QCOMPARE(r.of(w).value(QStringLiteral("sid")).toInt(), c);
        r.report(b, "error");
        const QVariantMap all = r.of(w);
        QCOMPARE(all.value(QStringLiteral("alert")).toInt(), int(SessionModel::ErrorAlert));
        QCOMPARE(all.value(QStringLiteral("sid")).toInt(), b);
        QCOMPARE(all.value(QStringLiteral("errors")).toInt(), 1);
        QCOMPARE(all.value(QStringLiteral("waiting")).toInt(), 1);
        QCOMPARE(all.value(QStringLiteral("stalled")).toInt(), 1);
        QCOMPARE(r.of(other).value(QStringLiteral("alert")).toInt(), int(SessionModel::NoAlert));
        QVERIFY(r.sessions.alertFor({9999}).value(QStringLiteral("sid")).toInt() == -1);
    }

    // Die Zahl kennt alle Sitzungen, der Sprung nur die in Fenstern. Im Programm gibt es den Unterschied nur
    // für den Augenblick zwischen dem Anlegen einer Sitzung und ihrem Fenster; der Klick tut dann nichts.
    void aSessionWithoutAWindow()
    {
        Rig r;
        const int homeless = r.add(1), s = r.add(2);
        r.window({s});
        r.report(homeless, "error");
        QCOMPARE(r.sessions.errorCount(), 1);
        QCOMPARE(r.sidebar.nextSessionWith(SessionModel::ErrorAlert, s), -1);
        r.window({homeless});
        QCOMPARE(r.sidebar.nextSessionWith(SessionModel::ErrorAlert, s), homeless);
    }

    // Die Reihenfolge ist die der Seitenleiste, nicht die des Anlegens: Im Projekt steht der
    // Coordinator oben, Fenster ohne Projekt stehen davor.
    void nextFollowsTheSidebar()
    {
        Rig r;
        const int worker = r.add(1), coord = r.add(2), loose = r.add(3), pane = r.add(4);
        r.window({worker});
        r.window({coord});
        r.window({loose, pane});
        for (int s : {worker, coord, loose, pane}) r.report(s, "waiting");
        const auto round = [&](int from) {
            QList<int> out;
            for (int i = 0, at = from; i < 4; ++i)
                out << (at = r.sidebar.nextSessionWith(SessionModel::WaitingAlert, at));
            return out;
        };
        QCOMPARE(round(worker), (QList<int>{coord, loose, pane, worker}));
        Project p;
        p.id = QStringLiteral("ge");
        p.name = QStringLiteral("Geraet");
        QVERIFY(r.store.upsertProject(gatehelp::old(p)));
        QVERIFY(r.store.setMembership(Membership{uid(1), {NodeKind::Project, p.id}, Role::Worker, {}}));
        QVERIFY(r.store.setMembership(Membership{uid(2), {NodeKind::Project, p.id}, Role::Coordinator, {}}));
        QCOMPARE(round(worker), (QList<int>{loose, pane, coord, worker}));
        // Eingeklapptes zählt mit, wie in der Zahl.
        r.sidebar.setCollapsed(QStringLiteral("project"), p.id, true);
        QCOMPARE(round(worker), (QList<int>{loose, pane, coord, worker}));
        r.report(coord, "busy");
        QCOMPARE(r.sidebar.nextSessionWith(SessionModel::WaitingAlert, pane), worker);
        QCOMPARE(r.sidebar.nextSessionWith(SessionModel::ErrorAlert, pane), -1);
    }
};

} // namespace qtmux

QTEST_GUILESS_MAIN(qtmux::TestSessionAlert)
#include "tst_sessionalert.moc"
