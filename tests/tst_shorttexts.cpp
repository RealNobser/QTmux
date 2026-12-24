#include <QtTest>

#include "AnnounceThrottle.h"
#include "PathShorten.h"
#include "TestSpeaks.h"

/// Zwei kleine reine Regeln der schmalen Leisten (QTMUX-204): Verzeichnis von vorn kürzen und
/// Ansagen für das Vorleseprogramm drosseln.

using qtmux::AnnounceThrottle;
using qtmux::shortenPathFront;

class TestShortTexts : public QObject {
    Q_OBJECT
private slots:
    void path_data()
    {
        QTest::addColumn<QString>("in");
        QTest::addColumn<int>("room");
        QTest::addColumn<QString>("out");
        const QString deep = QStringLiteral("~/projekte/messgeraet/firmware/kalibrierung");
        QTest::newRow("passt genau") << deep << int(deep.size()) << deep;
        QTest::newRow("eins zu viel") << deep << int(deep.size()) - 1
            << QStringLiteral("…/messgeraet/firmware/kalibrierung");
        QTest::newRow("letztes Verzeichnis") << deep << 14 << QStringLiteral("…/kalibrierung");
        QTest::newRow("fast zwei") << deep << 22 << QStringLiteral("…/kalibrierung");
        QTest::newRow("zwei") << deep << 23 << QStringLiteral("…/firmware/kalibrierung");
        QTest::newRow("mitten im Namen") << deep << 13 << QStringLiteral("…kalibrierung");
        QTest::newRow("gerade noch") << deep << 10 << QStringLiteral("…ibrierung");
        QTest::newRow("unter zehn entfällt") << deep << 9 << QString();
        QTest::newRow("kurz und ganz") << QStringLiteral("~") << 1 << QStringLiteral("~");
        QTest::newRow("kurz unter zehn") << QStringLiteral("/tmp/abc") << 8 << QStringLiteral("/tmp/abc");
        QTest::newRow("kein Platz") << deep << 0 << QString();
        QTest::newRow("negativ") << deep << -5 << QString();
        QTest::newRow("leer") << QString() << 20 << QString();
        QTest::newRow("Windows") << QStringLiteral("D:\\Projekte\\Messgeraet\\src") << 14
            << QStringLiteral("…\\src");
        QTest::newRow("Trenner am Ende") << QStringLiteral("/sehr/langes_verzeichnis/") << 12
            << QStringLiteral("…erzeichnis/");
        // Ein sichtbares Zeichen zählt einmal und wird nie zerschnitten: Emoji, zerlegter Umlaut.
        QTest::newRow("Emoji") << QStringLiteral("/abc/😀😀😀😀😀😀😀😀😀😀😀😀") << 10
            << QStringLiteral("…😀😀😀😀😀😀😀😀😀");
        QTest::newRow("zerlegter Umlaut") << QStringLiteral("/abc/xxxxxxu\u0308bergabe") << 10
            << QStringLiteral("…xu\u0308bergabe");
    }
    void path()
    {
        QFETCH(QString, in);
        QFETCH(int, room);
        QFETCH(QString, out);
        QCOMPARE(shortenPathFront(in, room), out);
    }

    void onlyRisingIsAnnounced()
    {
        AnnounceThrottle t;
        QCOMPARE(t.update(0, {2, 0, 0}).index, -1);           // Bezug beim Start, keine Ansage
        QCOMPARE(t.update(10, {2, 0, 0}).index, -1);
        QCOMPARE(t.update(20, {2, 1, 0}).index, 1);
        QCOMPARE(t.update(30, {2, 0, 0}).index, -1);          // sinkt: still
        QCOMPARE(t.update(6000, {1, 0, 0}).index, -1);
        QCOMPARE(t.update(12000, {2, 0, 0}).index, 0);        // von 1 wieder auf 2 ist ein Anstieg
    }

    void atMostEveryFiveSeconds()
    {
        AnnounceThrottle t;
        t.update(0, {0, 0});
        QCOMPARE(t.update(1000, {0, 1}).index, 1);
        AnnounceThrottle::Result r = t.update(2000, {0, 2});
        QCOMPARE(r.index, -1);
        QCOMPARE(r.retryInMs, 4000);
        QCOMPARE(t.update(5999, {0, 2}).index, -1);
        r = t.update(6000, {0, 2});                           // nachgeholt, sobald die Zeit um ist
        QCOMPARE(r.index, 1);
        QCOMPARE(r.retryInMs, -1);
        QCOMPARE(t.update(20000, {0, 2}).index, -1);          // und nur einmal
        // In der Sperrzeit gestiegen und wieder gesunken: nichts mehr zu sagen.
        QCOMPARE(t.update(20001, {1, 2}).index, 0);
        QCOMPARE(t.update(20002, {1, 3}).index, -1);
        QCOMPARE(t.update(20003, {1, 2}).index, -1);
        QCOMPARE(t.update(30000, {1, 2}).index, -1);
    }

    void severalOneAfterAnother()
    {
        AnnounceThrottle t;
        t.update(0, {0, 0, 0});
        AnnounceThrottle::Result r = t.update(100, {0, 1, 1});
        QCOMPARE(r.index, 1);
        QCOMPARE(r.retryInMs, AnnounceThrottle::kIntervalMs);
        r = t.update(5100, {0, 1, 1});
        QCOMPARE(r.index, 2);
        QCOMPARE(r.retryInMs, -1);
        QCOMPARE(t.update(20000, {1, 1}).index, -1);          // andere Zähler: neuer Bezug
    }

    // Springt die Uhr zurück, beginnt die Sperre neu und dauert nicht bis zur alten Zeit.
    void theClockJumpsBack()
    {
        AnnounceThrottle t;
        t.update(0, {0});
        QCOMPARE(t.update(1000000, {1}).index, 0);
        const AnnounceThrottle::Result r = t.update(100, {2});
        QCOMPARE(r.index, -1);
        QCOMPARE(r.retryInMs, AnnounceThrottle::kIntervalMs);
        QCOMPARE(t.update(5100, {2}).index, 0);
    }
};

QTEST_GUILESS_MAIN(TestShortTexts)
#include "tst_shorttexts.moc"
