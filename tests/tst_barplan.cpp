#include <QtTest>
#include <QRandomGenerator>

#include "BarPlan.h"
#include "TestSpeaks.h"

/// Umschaltregel der Leisten (QTMUX-204). Die Zahlen sind die Tabellen „Kleinste Fensterbreite je
/// Stufe“ des Entwurfs; die Breiten rechnet der Test wie der Entwurf (6,62 je Zeichen), keine
/// Schrift dieses Rechners. 0 in einer Tabelle steht für den Strich: Die Stufe spart dort nichts.

using namespace qtmux::barplan;

namespace {

constexpr qreal kChar = 6.62;

struct Words {
    QString sessions, owner, waiting, errors, stalled, inexact, mcpOff, vaultOff, vaultOn, mode, scheme;
};
Words german(bool dark)
{
    return {QStringLiteral("%1 Sessions"), QStringLiteral("Wartet auf Sie: %1"), QStringLiteral("%1 wartet"),
            QStringLiteral("%1 Fehler"), QStringLiteral("%1 steht still"), QStringLiteral("%1 nicht exakt"),
            QStringLiteral("MCP aus"), QStringLiteral("Vault zu"), QStringLiteral("Vault offen"),
            dark ? QStringLiteral("Dunkel") : QStringLiteral("Hell"),
            dark ? QStringLiteral("QTmux Dunkel") : QStringLiteral("QTmux Hell")};
}
Words english(bool dark)
{
    return {QStringLiteral("%1 sessions"), QStringLiteral("Waiting for you: %1"), QStringLiteral("%1 waiting"),
            QStringLiteral("%1 with errors"), QStringLiteral("%1 stalled"), QStringLiteral("%1 not exact"),
            QStringLiteral("MCP off"), QStringLiteral("Vault locked"), QStringLiteral("Vault unlocked"),
            dark ? QStringLiteral("Dark") : QStringLiteral("Light"),
            dark ? QStringLiteral("QTmux Dunkel") : QStringLiteral("QTmux Hell")};
}

QString textOf(Field f, Form form, const StatusState &s, const Words &w, const QString &grid)
{
    const auto count = [form](const QString &full, int n) {
        return form == Form::Icon ? QString::number(n) : full.arg(n);
    };
    switch (f) {
    case Field::Sessions:   return w.sessions.arg(s.sessions);
    case Field::OwnerWaits: return count(w.owner, s.ownerWaits);
    case Field::Waiting:    return count(w.waiting, s.waiting);
    case Field::Errors:     return count(w.errors, s.errors);
    case Field::Stalled:    return count(w.stalled, s.stalled);
    case Field::Inexact:    return count(w.inexact, s.inexact);
    case Field::Summary:
        return QString::number(s.ownerWaits + s.waiting + s.errors + s.stalled + s.inexact);
    case Field::Grid:       return grid;
    case Field::Mcp:
        return s.mcp == McpState::Off ? w.mcpOff : s.mcp == McpState::Local ? QStringLiteral("MCP :7345")
             : form == Form::Short ? QStringLiteral("LAN") : QStringLiteral("MCP LAN :7345");
    case Field::Vault:      return s.vaultOpen ? w.vaultOn : w.vaultOff;
    case Field::Broadcast:  return QStringLiteral("Broadcast");
    case Field::Design:     return form == Form::Short ? w.mode : w.mode + QStringLiteral(" · ") + w.scheme;
    }
    return {};
}
TextWidth measure(const StatusState &s, const Words &w, const QString &grid)
{
    return [=](Field f, Form form) { return textOf(f, form, s, w, grid).size() * kChar; };
}

StatusState quiet()
{
    StatusState s;
    s.sessions = 7;
    s.grid = true;
    s.mcp = McpState::Local;
    return s;
}
StatusState full()
{
    StatusState s;
    s.sessions = 12;
    s.ownerWaits = 1;
    s.waiting = 2;
    s.errors = 1;
    s.stalled = 1;
    s.inexact = 2;
    s.grid = true;
    s.mcp = McpState::Lan;
    s.vaultOpen = true;
    s.broadcast = true;
    return s;
}
HeaderState fullHeader()
{
    HeaderState h;
    h.mcp = McpState::Lan;
    h.vaultOpen = true;
    h.broadcast = true;
    h.overviewOpen = true;
    return h;
}

int firstFit(const QList<int> &table, int width)
{
    for (int k = 0; k < table.size(); ++k)
        if (table.at(k) > 0 && table.at(k) <= width) return k;
    return -1;
}

// Dieselbe Prüfung für beide Leisten: Bedarf je Stufe, Strich = Bedarf der Vorgängerin, und an
// jeder Grenze die richtige Stufe (genau passend diese, einen Punkt enger die nächste belegte).
template <typename At, typename Plan>
void checkTable(const QList<int> &table, At at, Plan plan)
{
    for (int k = 0; k < table.size(); ++k) {
        const qreal need = at(k).need;
        if (table.at(k) == 0) QCOMPARE(need, at(k - 1).need);
        else QCOMPARE(qRound(need), table.at(k));
    }
    for (int k = 0; k < table.size(); ++k) {
        if (table.at(k) == 0) continue;
        QCOMPARE(plan(table.at(k)).step, k);
        const int next = firstFit(table, table.at(k) - 1);
        if (next >= 0) QCOMPARE(plan(table.at(k) - 1).step, next);
    }
}

} // namespace

class TestBarPlan : public QObject {
    Q_OBJECT
private slots:
    void statusTable_data()
    {
        QTest::addColumn<bool>("isFull");
        QTest::addColumn<bool>("isEnglish");
        QTest::addColumn<bool>("dark");
        QTest::addColumn<QList<int>>("table");
        QTest::newRow("voll DE hell") << true << false << false
            << QList<int>{1431, 1345, 1302, 0, 0, 1246, 0, 1157, 1090, 1015, 953, 873, 793, 687, 641, 595, 475, 319};
        QTest::newRow("voll DE dunkel") << true << false << true
            << QList<int>{1458, 1358, 1302, 0, 0, 1246, 0, 1157, 1090, 1015, 953, 873, 793, 687, 641, 595, 475, 319};
        QTest::newRow("voll EN dunkel") << true << true << true
            << QList<int>{1471, 1372, 1329, 0, 0, 1273, 0, 1184, 1117, 1022, 960, 894, 841, 728, 675, 595, 475, 319};
        QTest::newRow("ruhig DE hell") << false << false << false
            << QList<int>{771, 685, 642, 566, 497, 447, 371, 288, 0, 0, 0, 0, 0, 0, 0, 0, 168, 0};
        QTest::newRow("ruhig EN hell") << false << true << false
            << QList<int>{805, 719, 669, 593, 497, 447, 371, 288, 0, 0, 0, 0, 0, 0, 0, 0, 168, 0};
    }
    void statusTable()
    {
        QFETCH(bool, isFull);
        QFETCH(bool, isEnglish);
        QFETCH(bool, dark);
        QFETCH(QList<int>, table);
        QCOMPARE(table.size(), kStatusSteps);
        const StatusState s = isFull ? full() : quiet();
        const TextWidth m = measure(s, isEnglish ? english(dark) : german(dark),
                                    isFull ? QStringLiteral("120×40") : QStringLiteral("80×29"));
        checkTable(table, [&](int k) { return statusAt(k, s, m); },
                   [&](int w) { return statusPlan(s, m, w); });
    }

    void headerTable_data()
    {
        QTest::addColumn<bool>("hint");
        QTest::addColumn<bool>("closable");
        QTest::addColumn<int>("textFull");
        QTest::addColumn<QList<int>>("table");
        QTest::newRow("verfügbar DE") << true << true << 134
            << QList<int>{1039, 1000, 950, 833, 739, 645, 553, 0, 476, 421, 233};
        QTest::newRow("available EN") << true << true << 128
            << QList<int>{1033, 994, 944, 827, 733, 639, 553, 0, 476, 421, 233};
        QTest::newRow("wird geladen DE") << true << false << 160
            << QList<int>{1038, 999, 949, 832, 738, 644, 526, 0, 476, 421, 233};
        QTest::newRow("fehlgeschlagen DE") << true << true << 154
            << QList<int>{1059, 1020, 970, 853, 759, 665, 553, 0, 476, 421, 233};
        QTest::newRow("ohne Hinweis") << false << false << 0
            << QList<int>{834, 795, 745, 628, 534, 440, 0, 0, 0, 385, 197};
    }
    void headerTable()
    {
        QFETCH(bool, hint);
        QFETCH(bool, closable);
        QFETCH(int, textFull);
        QFETCH(QList<int>, table);
        QCOMPARE(table.size(), kHeaderSteps);
        HeaderState s = fullHeader();
        s.hint = hint;
        s.hintClosable = closable;
        HeaderMetrics m;
        m.hintTextFull = textFull;
        m.hintTextShort = 42;
        checkTable(table, [&](int k) { return headerAt(k, s, m); },
                   [&](int w) { return headerPlan(s, m, w); });
    }

    // „Bei 720 Punkten steht im vollen Fall die Stufe ‚Wartet auf Sie wird Zeichen‘, auf Englisch
    // eine weiter“; dazu die drei Zustände des Entwurfs.
    void namedWidths()
    {
        const StatusState f = full(), q = quiet();
        const TextWidth de = measure(f, german(false), QStringLiteral("120×40"));
        const TextWidth en = measure(f, english(false), QStringLiteral("120×40"));
        const TextWidth ruhig = measure(q, german(false), QStringLiteral("80×29"));
        StatusPlan p = statusPlan(f, de, 720);
        QCOMPARE(p.step, int(OwnerWaitsIcon));
        QCOMPARE(p.field(Field::Waiting).form, Form::Full);
        QCOMPARE(p.field(Field::Errors).form, Form::Full);
        QCOMPARE(p.field(Field::OwnerWaits).form, Form::Icon);
        QCOMPARE(p.sessionWidth, 246.0 + 720 - 687);
        QCOMPARE(statusPlan(f, en, 720).step, int(WaitingIcon));
        QCOMPARE(statusPlan(q, ruhig, 720).step, int(SchemeGone));
        p = statusPlan(f, de, 1100);
        QCOMPARE(p.field(Field::Mcp).form, Form::Short);
        QCOMPARE(p.field(Field::Sessions).form, Form::Menu);
        QCOMPARE(p.field(Field::Grid).form, Form::Menu);
        QCOMPARE(p.field(Field::Vault).form, Form::Full);
        QCOMPARE(statusPlan(f, de, 1400).step, int(SchemeGone));

        HeaderState s;
        HeaderMetrics m;
        HeaderPlan h = headerPlan(s, m, 720);          // ruhig: Verbindungen, Hell/Dunkel und Über im Menü
        QCOMPARE(h.step, int(ConnectionsGone));
        QVERIFY(h.more && !h.shows(Button::Design) && !h.shows(Button::About) && !h.shows(Button::Ssh));
        QVERIFY(h.shows(Button::Overview) && h.shows(Button::SplitH) && h.shows(Button::Vault));
        QVERIFY(!h.searchShortText);
        QCOMPARE(h.dot, MoreDot::None);
        s = fullHeader();
        s.hint = s.hintClosable = true;
        m.hintTextFull = 134;
        m.hintTextShort = 42;
        h = headerPlan(s, m, 720);
        QCOMPARE(h.step, int(SplitGone));
        QVERIFY(h.searchAsButton && !h.shows(Button::Ssh) && !h.shows(Button::SplitH) && h.shows(Button::Vault) && h.shows(Button::Overview));
        QCOMPARE(h.hint, HintForm::Full);
        h = headerPlan(s, m, 1100);
        QVERIFY(!h.more);
        QCOMPARE(h.searchWidth, 241.0);
        QCOMPARE(headerPlan(s, m, 1400).searchWidth, 340.0);
    }

    // Zurück erst mit 24 Punkten mehr, als die größere Stufe braucht; enger sofort.
    void slack()
    {
        const QList<qreal> needs{500, 400, 400, 300};
        QCOMPARE(chooseStep(needs, 500), 0);
        QCOMPARE(chooseStep(needs, 499), 1);
        QCOMPARE(chooseStep(needs, 399), 3);           // Stufe 2 spart nichts und wird übersprungen
        QCOMPARE(chooseStep(needs, 100), 3);           // passt nichts: die letzte
        QCOMPARE(chooseStep(needs, 423, 3), 3);
        QCOMPARE(chooseStep(needs, 424, 3), 1);
        QCOMPARE(chooseStep(needs, 523, 3), 1);        // mehrere auf einmal, jede für sich
        QCOMPARE(chooseStep(needs, 524, 3), 0);
        QCOMPARE(chooseStep(needs, 500, 0), 0);        // von oben ohne Spielraum
        QCOMPARE(chooseStep(needs, 450, 2), 1);        // leere Stufe von früher
        QCOMPARE(chooseStep(needs, 424, 99), 1);
        QCOMPARE(chooseStep({}, 424, 3), 0);
        // Beide Leisten benutzen sie.
        const StatusState f = full();
        const TextWidth de = measure(f, german(false), QStringLiteral("120×40"));
        QCOMPARE(statusPlan(f, de, 710, WaitingIcon).step, int(WaitingIcon));
        QCOMPARE(statusPlan(f, de, 711, WaitingIcon).step, int(OwnerWaitsIcon));
        const HeaderState s = fullHeader();
        QCOMPARE(headerPlan(s, {}, 768, ConnectionsGone).step, int(ConnectionsGone));
        QCOMPARE(headerPlan(s, {}, 769, ConnectionsGone).step, int(SearchShort));
    }

    // Eine Zahl für alles erst ab zwei Arten von Meldungen; eine allein behält ihr Zeichen.
    void oneNumber()
    {
        StatusState s = full();
        const TextWidth m = measure(s, german(false), QStringLiteral("120×40"));
        StatusPlan p = statusPlan(s, m, 400);
        QCOMPARE(p.step, int(OneNumber));
        QCOMPARE(p.field(Field::Summary).form, Form::Icon);
        QCOMPARE(p.field(Field::Errors).form, Form::Summed);
        s.ownerWaits = s.waiting = s.stalled = s.inexact = 0;
        p = statusPlan(s, measure(s, german(false), QStringLiteral("120×40")), 10);
        QCOMPARE(p.step, int(TitleShrinks));
        QCOMPARE(p.field(Field::Summary).form, Form::Absent);
        QCOMPARE(p.field(Field::Errors).form, Form::Icon);
        QCOMPARE(p.sessionWidth, 0.0);                 // weniger als nichts gibt es nicht
    }

    void headerDetails()
    {
        HeaderState s = fullHeader();
        HeaderMetrics m;
        // Aktives weicht zuletzt und hinterlässt einen Punkt; MCP im Netz in `warn`.
        QCOMPARE(headerAt(CloseGone, s, m).dot, MoreDot::None);
        QCOMPARE(headerAt(ActiveGone, s, m).dot, MoreDot::Warn);
        s.mcp = McpState::Local;
        QVERIFY(!headerAt(QuietGone, s, m).shows(Button::Mcp));
        QCOMPARE(headerAt(QuietGone, s, m).dot, MoreDot::None);
        QCOMPARE(headerAt(ActiveGone, s, m).dot, MoreDot::Accent);
        // Die Übersicht: geschlossen weicht sie mit dem Ruhenden, offen zuletzt, dann mit Punkt.
        s = {};
        QVERIFY(headerAt(HintShort, s, m).shows(Button::Overview) && !headerAt(QuietGone, s, m).shows(Button::Overview));
        QCOMPARE(headerAt(ActiveGone, s, m).dot, MoreDot::None);
        s.overviewOpen = true;
        QVERIFY(headerAt(CloseGone, s, m).shows(Button::Overview) && !headerAt(ActiveGone, s, m).shows(Button::Overview));
        QCOMPARE(headerAt(ActiveGone, s, m).dot, MoreDot::Accent);
        // „LAN“ am Knopf nur bei ausgeblendeter Statusleiste, und das kostet 26 Punkte.
        s = fullHeader();
        const qreal before = headerAt(0, s, m).need;
        s.statusBarHidden = true;
        QVERIFY(headerAt(0, s, m).mcpLabel);
        QCOMPARE(headerAt(0, s, m).need, before + 26);
        QVERIFY(!headerAt(ActiveGone, s, m).mcpLabel);
        // Weichen die Verbindungsknöpfe, passt der ganze Suchtext wieder ins Feld.
        s.statusBarHidden = false;
        QVERIFY(headerPlan(s, m, 749).searchShortText);
        const HeaderPlan h = headerPlan(s, m, 739);
        QCOMPARE(h.step, int(ConnectionsGone));
        QCOMPARE(h.searchWidth, 241.0);
        QVERIFY(!h.searchShortText);
    }

    // Beliebige Zustände und Breiten: Es passt, nichts Wichtiges verlässt die Statusleiste, jede
    // Anzeige steht in Leiste oder Menü, und unter 24 Punkten Wackeln springt nichts hin und her.
    void random()
    {
        QRandomGenerator rnd(20261224);
        const auto coin = [&] { return rnd.bounded(2) == 1; };
        const auto few = [&] { return coin() ? 0 : int(rnd.bounded(1, 130)); };
        for (int round = 0; round < 1000; ++round) {
            StatusState s;
            s.sessions = 1 + few();
            s.ownerWaits = few();
            s.waiting = few();
            s.errors = few();
            s.stalled = few();
            s.inexact = few();
            s.grid = coin();
            s.mcp = McpState(rnd.bounded(3));
            s.vaultOpen = coin();
            s.broadcast = coin();
            const TextWidth m = measure(s, coin() ? german(coin()) : english(coin()), QStringLiteral("213×57"));
            const int width = rnd.bounded(200, 1700);
            const int previous = int(rnd.bounded(kStatusSteps + 1)) - 1;
            const StatusPlan p = statusPlan(s, m, width, previous);
            const qreal least = statusAt(kStatusSteps - 1, s, m).need;
            if (width >= least) {
                QVERIFY(p.need <= width);
                qreal sum = 2 * kStatusMargin + kStatusMore + kFieldSpacing + p.sessionWidth;
                for (const FieldPlan &f : p.fields) sum += f.inBar() ? f.width + kFieldSpacing : 0;
                QCOMPARE(sum, qreal(width));
                QVERIFY(p.sessionWidth >= kSessionReserveShrunk);
            }
            QCOMPARE(p.fields.size(), kFieldCount);
            const auto seen = [&](Field f) {
                const Form form = p.field(f).form;
                return p.field(f).inBar() || (form == Form::Summed && p.field(Field::Summary).inBar());
            };
            const std::pair<Field, bool> important[] = {
                {Field::OwnerWaits, s.ownerWaits > 0}, {Field::Waiting, s.waiting > 0},
                {Field::Errors, s.errors > 0}, {Field::Stalled, s.stalled > 0},
                {Field::Inexact, s.inexact > 0}, {Field::Mcp, s.mcp == McpState::Lan},
                {Field::Vault, s.vaultOpen}, {Field::Broadcast, s.broadcast}};
            for (const auto &[f, on] : important)
                if (on) QVERIFY2(seen(f), qPrintable(QStringLiteral("Feld %1 fehlt").arg(int(f))));
            for (const FieldPlan &f : p.fields) {
                const bool counter = f.field >= Field::OwnerWaits && f.field <= Field::Summary;
                if (!counter && !(f.field == Field::Grid && !s.grid)) QVERIFY(f.form != Form::Absent);
            }
            const int close = width + int(rnd.bounded(1, int(kSlack)));
            const int a = statusPlan(s, m, width, previous).step;
            const int b = statusPlan(s, m, close, a).step;
            const int c = statusPlan(s, m, width, b).step;
            QCOMPARE(statusPlan(s, m, close, c).step, c);

            HeaderState h;
            h.mcp = s.mcp;
            h.vaultOpen = s.vaultOpen;
            h.overviewOpen = coin();
            h.broadcast = s.broadcast;
            h.statusBarHidden = coin();
            h.hint = coin();
            h.hintClosable = coin();
            HeaderMetrics hm;
            hm.hintTextFull = rnd.bounded(90, 200);
            hm.hintTextShort = rnd.bounded(30, 60);
            const HeaderPlan q = headerPlan(h, hm, width, int(rnd.bounded(kHeaderSteps + 1)) - 1);
            if (width >= headerAt(kHeaderSteps - 1, h, hm).need) {
                QVERIFY(q.need <= width);
                QVERIFY(q.searchWidth <= hm.searchMax);
                const qreal floor = headerAt(q.step, h, hm).searchWidth;
                QVERIFY(q.need - floor + q.searchWidth <= width);
            }
            QCOMPARE(q.more, q.inBar.contains(false));
            const bool activeInMenu = (h.vaultOpen && !q.shows(Button::Vault)) || (h.overviewOpen && !q.shows(Button::Overview))
                || (h.broadcast && !q.shows(Button::Broadcast))
                || (h.mcp == McpState::Lan && !q.shows(Button::Mcp));
            QCOMPARE(q.dot != MoreDot::None, activeInMenu);
            const int d = headerPlan(h, hm, close, q.step).step;
            const int e = headerPlan(h, hm, width, d).step;
            QCOMPARE(headerPlan(h, hm, close, e).step, e);
        }
    }

    // Kaputte Eingaben ergeben einen Plan, keinen Absturz.
    void brokenMeasures()
    {
        for (const qreal w : {qQNaN(), -5.0, 0.0}) QCOMPARE(fieldWidth(w, false), kFieldMinWidth);
        for (const qreal w : {qInf(), 1e300}) {
            const qreal f = fieldWidth(w, true);
            QVERIFY(f > 1000 && f < 1e6);
        }
        HeaderState h;
        HeaderMetrics m;
        m.searchMax = 50;                       // kleiner als das Mindestmaß
        const HeaderPlan p = headerPlan(h, m, 1400);
        QCOMPARE(p.searchWidth, m.searchMin);
    }
};

QTEST_GUILESS_MAIN(TestBarPlan)
#include "tst_barplan.moc"
