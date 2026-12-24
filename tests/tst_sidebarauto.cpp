#include <QtTest>

#include "SidebarAuto.h"
#include "TestSpeaks.h"

/// Ein- und Ausklappen der Seitenleiste (QTMUX-204): die sieben Zeilen der Tabelle im Entwurf, je
/// Zeile ein Fall, dazu die Schwellen. Ohne Uhr: Die Regel wirkt sofort.

using qtmux::SidebarAuto;

class TestSidebarAuto : public QObject {
    Q_OBJECT
    static SidebarAuto wide() { return SidebarAuto::started(1100, 240, false); }

private slots:
    void thresholds()
    {
        QVERIFY(!wide().resized(845).collapsed());
        QVERIFY(wide().resized(844).collapsed());
        const SidebarAuto shut = wide().resized(844);
        QVERIFY(shut.resized(884).collapsed());
        QVERIFY(!shut.resized(885).collapsed());
        // Mit anderer Breite wandern sie mit.
        const SidebarAuto broad = SidebarAuto::started(1100, 300, false);
        QVERIFY(!broad.resized(905).collapsed());
        QVERIFY(broad.resized(904).collapsed());
        QVERIFY(broad.resized(904).resized(944).collapsed());
        QVERIFY(!broad.resized(904).resized(945).collapsed());
        // Ein noch nicht gelegtes Fenster sagt nichts.
        QVERIFY(wide().resized(0) == wide());
    }

    // Zeile 1 und 2: schmaler klappt ein, breiter mit der alten Breite wieder aus.
    void narrowerThenWider()
    {
        const SidebarAuto s = wide().resized(720);
        QVERIFY(s.collapsed() && s.autoCollapsed);
        QVERIFY(!s.userCollapsed);                  // die gespeicherte Wahl bleibt unberührt
        QCOMPARE(s.width, 240);
        QVERIFY(s.resized(1100) == wide());
    }

    // Zeile 3: im schmalen Fenster von Hand geöffnet bleibt offen, bis es einmal breit war.
    void openedByHandInNarrow()
    {
        SidebarAuto s = wide().resized(720).toggled(720);
        QVERIFY(!s.collapsed());
        for (int w : {719, 844, 720, 884, 600}) {
            s = s.resized(w);
            QVERIFY2(!s.collapsed(), qPrintable(QString::number(w)));
        }
        s = s.resized(885);
        QVERIFY(!s.collapsed());
        QVERIFY(s.resized(844).collapsed());        // danach gilt die Regel neu
        // Auch zwischen den Schwellen geöffnet: Der nächste Punkt weniger klappt sie nicht zu.
        s = wide().resized(844).resized(860).toggled(860);
        QVERIFY(!s.collapsed());
        QVERIFY(!s.resized(844).collapsed());
    }

    // Zeile 4: … und dort wieder zu zählt wie von selbst.
    void closedAgainInNarrow()
    {
        const SidebarAuto s = wide().resized(720).toggled(720).toggled(720);
        QVERIFY(s.collapsed());
        QVERIFY(!s.userCollapsed);
        QVERIFY(s.resized(800).collapsed());
        QVERIFY(!s.resized(1100).collapsed());
    }

    // Zwischen den Schwellen zugeklappt: Es zählt, wo sie geöffnet wurde.
    void closedBetweenTheThresholds()
    {
        const SidebarAuto since = wide().resized(860).toggled(860);     // offen seit dem breiten Fenster
        QVERIFY(since.collapsed() && since.userCollapsed);
        QVERIFY(since.resized(2000).collapsed());
        const SidebarAuto here = wide().resized(844).resized(860).toggled(860).toggled(860);
        QVERIFY(here.collapsed() && !here.userCollapsed);
        QVERIFY(!here.resized(2000).collapsed());
    }

    // Klick oder Ziehen vor dem ersten Layout: Das Fenster ist nicht „schmal“, die Regel gilt danach.
    void beforeTheFirstLayout()
    {
        const SidebarAuto s = SidebarAuto::started(0, 240, true).toggled(0);
        QVERIFY(!s.collapsed() && !s.openedNarrow);
        QVERIFY(s.resized(720).collapsed());
        QVERIFY(!wide().dragged(-1, 200).openedNarrow);
    }

    // Zeile 5: im breiten Fenster eingeklappt bleibt eingeklappt, in jeder Breite.
    void closedInWide()
    {
        SidebarAuto s = wide().toggled(1100);
        QVERIFY(s.userCollapsed);
        for (int w : {720, 1100, 844, 2000}) {
            s = s.resized(w);
            QVERIFY(s.collapsed() && !s.autoCollapsed);
        }
        QVERIFY(!s.toggled(2000).collapsed());
        // Öffnet der Mensch sie schmal, ist das seine neue Wahl.
        s = s.resized(720).toggled(720);
        QVERIFY(!s.collapsed() && !s.userCollapsed && s.openedNarrow);
    }

    // Zeile 6: im schmalen Fenster ziehen gilt wie ausklappen; die neue Breite bleibt.
    void draggedInNarrow()
    {
        const SidebarAuto s = wide().resized(720).dragged(720, 200);
        QVERIFY(!s.collapsed());
        QCOMPARE(s.width, 200);
        QVERIFY(!s.resized(700).collapsed());
        QVERIFY(s.resized(845).resized(804).collapsed());   // 200 + 5 + 640, dann unter 600
        QCOMPARE(wide().dragged(1100, SidebarAuto::kSnapWidth).width, SidebarAuto::kMinWidth);
        QCOMPARE(wide().dragged(1100, 900).width, SidebarAuto::kMaxWidth);
        // Zieht der Mensch sie im breiten Fenster so weit auf, dass es eng wird, klappt sie ihm
        // nicht unter der Hand zu.
        QVERIFY(!wide().dragged(900, 400).resized(899).collapsed());
    }

    // Zuziehen am Rand ist dasselbe wie der Klick, überall und auch nach einem Umweg über andere Breiten: Die Zwischenwerte
    // rechnen vom selben Anfang. Die gespeicherte Breite bleibt.
    void draggedShutIsAClick()
    {
        const QList<std::pair<int, SidebarAuto>> starts{
            {1100, wide()}, {860, wide().resized(860)}, {860, wide().resized(844).resized(860).toggled(860)}, {720, wide().resized(720).toggled(720)}};
        for (const auto &[window, from] : starts) {
            QVERIFY(!from.collapsed());
            const SidebarAuto shut = from.dragged(window, SidebarAuto::kSnapWidth - 1);
            QVERIFY(shut.collapsed());
            QCOMPARE(shut.width, 240);
            QVERIFY2(shut == from.toggled(window), qPrintable(QString::number(window)));
        }
        QVERIFY(wide().resized(860).dragged(860, 0).resized(1100).collapsed());         // offen seit breit: seine Wahl
        const SidebarAuto closed = wide().resized(720);                                 // schon zu: Es ändert sich nichts
        QVERIFY(closed.dragged(720, 100) == closed);
    }

    // Zeile 7: Neustart im schmalen Fenster.
    void startedInNarrow()
    {
        SidebarAuto s = SidebarAuto::started(720, 240, false);
        QVERIFY(s.collapsed() && s.autoCollapsed && !s.userCollapsed);
        QVERIFY(!s.resized(1100).collapsed());
        s = SidebarAuto::started(720, 240, true);
        QVERIFY(s.collapsed() && s.userCollapsed && !s.autoCollapsed);
        QVERIFY(s.resized(1100).collapsed());
        QVERIFY(!SidebarAuto::started(1100, 240, false).collapsed());
        QCOMPARE(SidebarAuto::started(1100, 9999, false).width, SidebarAuto::kMaxWidth);
    }
};

QTEST_GUILESS_MAIN(TestSidebarAuto)
#include "tst_sidebarauto.moc"
