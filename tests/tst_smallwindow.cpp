#include <QtTest>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSignalSpy>

#include <memory>

#include "BarPlan.h"
#include "PathShorten.h"
#include "SmallWindow.h"
#include "TestSpeaks.h"

/// Brücke zum Kern des kleinen Fensters (QTMUX-204): QML bindet und ruft, heraus kommt dasselbe wie
/// aus dem Kern mit denselben Eingaben. Die Regeln selbst prüfen test_barplan, test_sidebarauto und
/// test_shorttexts.

using namespace qtmux;
using namespace qtmux::barplan;

class TestSmallWindow : public QObject {
    Q_OBJECT
    QQmlEngine m_engine;

    std::unique_ptr<QObject> make(const QByteArray &body)
    {
        QQmlComponent c(&m_engine);
        c.setData("import QtQml\nimport Small\n" + body, QUrl(QStringLiteral("qrc:/probe.qml")));
        std::unique_ptr<QObject> o(c.create());
        if (!o) qWarning().noquote() << c.errorString();
        return o;
    }
    static QVariantMap map(const QObject *o, const char *p) { return o->property(p).toMap(); }

    static constexpr const char *kStatus = R"(StatusBarPlan {
        property int waitingNow: 2
        property string mcpNow: "lan"
        property bool open: true
        input: ({ sessions: 12, ownerWaits: 1, waiting: waitingNow, errors: 1, stalled: 1, inexact: 2, grid: true,
                  mcp: mcpNow, vaultOpen: open, broadcast: false,
                  widths: { sessions: {full: 80}, ownerWaits: {full: 110, icon: 7}, waiting: {full: 60, icon: 7},
                            errors: {full: 55, icon: 7}, stalled: {full: 80, icon: 7}, inexact: {full: 90, icon: 7},
                            summary: {icon: 7}, grid: {full: 45}, mcp: {full: 90, short: 20},
                            vault: {full: 70}, broadcast: {full: 60}, design: {full: 120, short: 27} } })
    })";
    static StatusState state()
    {
        StatusState s;
        s.sessions = 12; s.ownerWaits = 1; s.waiting = 2; s.errors = 1; s.stalled = 1; s.inexact = 2;
        s.grid = true; s.mcp = McpState::Lan; s.vaultOpen = true;
        return s;
    }
    static qreal width(Field f, Form form)
    {
        const bool full = form == Form::Full;
        switch (f) {
        case Field::Sessions: return 80;
        case Field::OwnerWaits: return full ? 110 : 7;
        case Field::Waiting: return full ? 60 : 7;
        case Field::Errors: return full ? 55 : 7;
        case Field::Stalled: return full ? 80 : 7;
        case Field::Inexact: return full ? 90 : 7;
        case Field::Summary: return 7;
        case Field::Grid: return 45;
        case Field::Mcp: return full ? 90 : 20;
        case Field::Vault: return 70;
        case Field::Broadcast: return 60;
        case Field::Design: return full ? 120 : 27;
        }
        return 0;
    }

private slots:
    void initTestCase()
    {
        qmlRegisterType<StatusBarPlan>("Small", 1, 0, "StatusBarPlan");
        qmlRegisterType<HeaderBarPlan>("Small", 1, 0, "HeaderBarPlan");
        qmlRegisterType<SidebarAutoState>("Small", 1, 0, "SidebarAutoState");
        qmlRegisterType<RiseAnnouncer>("Small", 1, 0, "RiseAnnouncer");
    }
    void init() { QTest::failOnWarning(QRegularExpression(QStringLiteral("."))); }

    void statusBarEqualsTheCore()
    {
        const auto o = make(kStatus);
        QVERIFY(o);
        QVERIFY(map(o.get(), "plan").isEmpty());     // noch keine Breite: kein Plan
        QCOMPARE(o->property("step").toInt(), -1);
        const QStringList names{"sessions", "ownerWaits", "waiting", "errors", "stalled", "inexact",
                                "summary", "grid", "mcp", "vault", "broadcast", "design"};
        const QStringList forms{"absent", "full", "short", "icon", "menu", "summed"};
        int previous = -1;
        QSet<QString> seen;
        // Hin und zurück, damit auch die gemerkte Stufe stimmen muss.
        for (int i = 0; i <= 280; ++i) {
            const int w = i <= 140 ? 1600 - 10 * i : 200 + 10 * (i - 140);
            o->setProperty("available", w);
            const StatusPlan want = statusPlan(state(), &TestSmallWindow::width, w, previous);
            const QVariantMap got = map(o.get(), "plan");
            QCOMPARE(got.value("step").toInt(), want.step);
            QCOMPARE(o->property("step").toInt(), want.step);
            QCOMPARE(got.value("need").toReal(), want.need);
            QCOMPARE(got.value("sessionWidth").toReal(), want.sessionWidth);
            const QVariantMap fields = got.value("fields").toMap();
            QCOMPARE(fields.size(), names.size());
            for (int f = 0; f < names.size(); ++f) {
                const QVariantMap one = fields.value(names.at(f)).toMap();
                QCOMPARE(one.value("form").toString(), forms.at(int(want.fields.at(f).form)));
                QCOMPARE(one.value("width").toReal(), want.fields.at(f).width);
                QCOMPARE(one.value("inBar").toBool(), want.fields.at(f).inBar());
                seen << one.value("form").toString();
            }
            previous = want.step;
        }
        QCOMPARE(seen.size(), forms.size());         // jede Form kam vor
    }

    void statusBarFollowsItsInput()
    {
        const auto o = make(kStatus);
        QVERIFY(o);
        o->setProperty("available", 1500);
        QSignalSpy spy(o.get(), SIGNAL(planChanged()));
        o->setProperty("available", 1500);
        QCOMPARE(spy.count(), 0);
        o->setProperty("waitingNow", 0);
        QCOMPARE(spy.count(), 1);
        const auto form = [&](const char *f) {
            return map(o.get(), "plan").value("fields").toMap().value(f).toMap().value("form").toString();
        };
        QCOMPARE(form("waiting"), QStringLiteral("absent"));
        o->setProperty("available", 700);
        QCOMPARE(form("vault"), QStringLiteral("icon"));
        o->setProperty("open", false);
        QCOMPARE(form("vault"), QStringLiteral("menu"));
        o->setProperty("mcpNow", QStringLiteral("local"));
        QCOMPARE(form("mcp"), QStringLiteral("menu"));
        o->setProperty("available", 0);              // ausgeblendet: vergisst auch die Stufe
        QCOMPARE(o->property("step").toInt(), -1);
    }

    void mistakesAreLoud()
    {
        QTest::ignoreMessage(QtWarningMsg, "SmallWindow: Eingang \"hintClosable\" fehlt");
        QTest::ignoreMessage(QtWarningMsg, "SmallWindow: Eingang \"hintClosabel\" unbekannt");
        const auto o = make("HeaderBarPlan { available: 900; input: ({ mcp: \"off\", vaultOpen: false, broadcast: false,"
                            " overviewOpen: false, statusBarHidden: false, hint: false, hintClosabel: true }) }");
        QVERIFY(o);
        QTest::ignoreMessage(QtWarningMsg, "SmallWindow: Breite \"mcp.short\" fehlt");
        const auto s = make(R"(StatusBarPlan { available: 5000
            input: ({ sessions: 1, ownerWaits: 0, waiting: 0, errors: 0, stalled: 0, inexact: 0, grid: false, mcp: "lan",
                      vaultOpen: true, broadcast: true, widths: { sessions: {full: 9}, mcp: {full: 9}, vault: {full: 9},
                      broadcast: {full: 9}, design: {full: 9, short: 9} } }) })");
        QVERIFY(s);
        // Falscher Typ: gälte sonst still als 0 oder falsch.
        QTest::ignoreMessage(QtWarningMsg, "SmallWindow: Eingang \"hint\" ist kein Ja/Nein-Wert");
        QTest::ignoreMessage(QtWarningMsg, "SmallWindow: Eingang \"hintTextFull\" ist keine Zahl");
        const auto t = make("HeaderBarPlan { available: 900; input: ({ mcp: \"off\", vaultOpen: false, broadcast: false,"
                            " overviewOpen: false, statusBarHidden: false, hint: \"ja\", hintClosable: true, hintTextFull: undefined, hintTextShort: 4.5 }) }");
        QVERIFY(t);
        QTest::ignoreMessage(QtWarningMsg, "SmallWindow: Eingang \"waiting\" ist keine Zahl");
        QTest::ignoreMessage(QtWarningMsg, "SmallWindow: Breite \"mcp.short\" ist keine Zahl");
        const auto u = make(R"(StatusBarPlan { available: 5000
            input: ({ sessions: 1, ownerWaits: 0, waiting: "viele", errors: 0, stalled: 0, inexact: 0, grid: false, mcp: "lan",
                      vaultOpen: true, broadcast: true, widths: { sessions: {full: 9}, mcp: {full: 9, short: "9"}, vault: {full: 9},
                      broadcast: {full: 9}, design: {full: 9, short: 9} } }) })");
        QVERIFY(u);
    }

    void headerBarEqualsTheCore()
    {
        const auto o = make(R"(HeaderBarPlan { input: ({ mcp: "lan", vaultOpen: true, broadcast: false, overviewOpen: true, statusBarHidden: true,
            hint: true, hintClosable: true, hintTextFull: 134, hintTextShort: 42, mcpLan: 70 }) })");
        QVERIFY(o);
        HeaderState s;
        s.mcp = McpState::Lan; s.vaultOpen = true; s.overviewOpen = true; s.statusBarHidden = true; s.hint = true; s.hintClosable = true;
        HeaderMetrics m;
        m.hintTextFull = 134; m.hintTextShort = 42; m.mcpLan = 70;
        const QStringList names{"ssh", "serial", "connections", "vault", "closeSession", "splitH", "splitV",
                                "broadcast", "overview", "design", "mcp", "about"};
        int previous = -1;
        for (int i = 0; i <= 200; ++i) {
            const int w = i <= 100 ? 1200 - 10 * i : 200 + 10 * (i - 100);
            o->setProperty("available", w);
            const HeaderPlan want = headerPlan(s, m, w, previous);
            const QVariantMap got = map(o.get(), "plan");
            QCOMPARE(got.value("step").toInt(), want.step);
            QCOMPARE(got.value("need").toReal(), want.need);
            const QVariantMap shows = got.value("shows").toMap();
            QCOMPARE(shows.size(), names.size());
            for (int b = 0; b < names.size(); ++b)
                QCOMPARE(shows.value(names.at(b)).toBool(), want.shows(Button(b)));
            QCOMPARE(got.value("more").toBool(), want.more);
            QCOMPARE(got.value("dot").toString(), QStringList({"none", "accent", "warn"}).at(int(want.dot)));
            QCOMPARE(got.value("mcpLabel").toBool(), want.mcpLabel);
            QCOMPARE(got.value("searchAsButton").toBool(), want.searchAsButton);
            QCOMPARE(got.value("searchWidth").toReal(), want.searchWidth);
            QCOMPARE(got.value("searchShortText").toBool(), want.searchShortText);
            QCOMPARE(got.value("hint").toString(), QStringList({"none", "full", "short", "icon"}).at(int(want.hint)));
            QCOMPARE(got.value("hintWidth").toReal(), want.hintWidth);
            previous = want.step;
        }
    }

    void sidebarAndPath()
    {
        const auto o = make(R"(SidebarAutoState {
            property StatusBarPlan paths: StatusBarPlan {}
            property string shortened: paths.shortenPath("~/projekte/messgeraet/firmware/kalibrierung", 14)
            function narrow() { start(1100, 240, false); resized(720) }
        })");
        QVERIFY(o);
        QCOMPARE(o->property("shortened").toString(), QStringLiteral("…/kalibrierung"));
        QSignalSpy spy(o.get(), SIGNAL(changed()));
        QVERIFY(QMetaObject::invokeMethod(o.get(), "narrow"));
        QCOMPARE(spy.count(), 1);                    // der Start entspricht der Vorgabe
        QVERIFY(o->property("collapsed").toBool() && o->property("autoCollapsed").toBool());
        QVERIFY(!o->property("userCollapsed").toBool());
        auto *s = qobject_cast<SidebarAutoState *>(o.get());
        QVERIFY(s);
        s->toggle(720);
        QVERIFY(!s->collapsed());
        s->dragged(720, 200);
        QCOMPARE(s->width(), 200);
        s->start(860, 240, false);                  // im Band, offen seit breit
        s->dragStarted();
        for (const int to : {230, 160, 100}) s->dragged(860, to);
        s->dragEnded();
        QVERIFY(s->userCollapsed() && s->width() == 240);
        // Was während des Zugs sonst geschieht (Kürzel, neue Fensterbreite), überschreibt seine nächste Bewegung: Stand, Wahl
        // und gespeicherte Breite sind danach wie nach dem Zug allein.
        for (const int end : {100, 300}) {
            const auto after = [&](bool disturbed) {
                s->start(1100, 240, false);
                s->dragStarted();
                s->dragged(1100, 200);
                if (disturbed) { s->toggle(1100); if (!s->collapsed()) qWarning("Kürzel ohne Wirkung"); s->resized(700); s->resized(1100); }
                s->dragged(1100, end);
                s->dragEnded();
                return QList<int>{s->collapsed(), s->width(), s->userCollapsed(), s->autoCollapsed()};
            };
            QTest::failOnWarning(QRegularExpression(QStringLiteral("Kürzel ohne")));
            const QList<int> alone = after(false);
            QCOMPARE(after(true), alone);
            QCOMPARE(alone, (end < 140 ? QList<int>{1, 240, 1, 0} : QList<int>{0, 300, 0, 0}));
        }
        s->start(1100, 300, true);
        QVERIFY(s->userCollapsed() && s->width() == 300);
    }

    void announcerSpeaksOnRise()
    {
        const auto o = make("RiseAnnouncer { property int a: 0; property int b: 1; property int last: -1; values: [a, b]"
                            "\n onAnnounce: (i) => last = i }");
        QVERIFY(o);
        QCOMPARE(o->property("last").toInt(), -1);
        o->setProperty("b", 2);
        QCOMPARE(o->property("last").toInt(), 1);
        QSignalSpy spy(o.get(), SIGNAL(announce(int)));
        o->setProperty("a", 1);                      // in der Sperrzeit: wird nachgeholt
        QCOMPARE(spy.count(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 3 * AnnounceThrottle::kIntervalMs);
        QCOMPARE(o->property("last").toInt(), 0);
    }
};

QTEST_GUILESS_MAIN(TestSmallWindow)
#include "tst_smallwindow.moc"
