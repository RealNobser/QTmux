#include <QtTest>
#include <QDir>
#include <QFile>
#include <QScopeGuard>
#include <QTemporaryDir>

#include "ScreenLinks.h"
#include "VtScreen.h"
#include "file_link_capture.h"
#include "link_wrap_captures.h"

using namespace qtmux;
using ScreenLinks::Gesture;
using FileManagerReveal::Platform;

/// Bildschirmzellen ↔ Links, an echten Bytes im VtScreen.
class TestScreenLinks : public QObject {
    Q_OBJECT

    // Emoji und Hilfen: 😀 belegt zwei Spalten und zwei QChar.
    static QByteArray emoji() { return QByteArray("\xF0\x9F\x98\x80"); }

    using Blocked = ScreenLinks::Hit::Blocked;
    static QByteArray bytes(const linkwrapcap::Bytes &b) {
        return QByteArray(b.bytes, static_cast<qsizetype>(b.size));
    }
    // Die Probe-Adressen der Mitschnitte: https://example.com/<fall>/n001/…/n030?fall=<fall>&ende=1
    static QString probeUrl(const char *tag, int parts = 30) {
        QString u = QStringLiteral("https://example.com/%1/").arg(QLatin1String(tag));
        for (int i = 1; i <= parts; ++i)
            u += QStringLiteral("n%1%2").arg(i, 3, 10, QLatin1Char('0')).arg(i < parts ? "/" : "");
        return u + QStringLiteral("?fall=%1&ende=1").arg(QLatin1String(tag));
    }
    static int firstInk(const VtScreen &sc, int row) {
        for (int c = 0; c < sc.cols(); ++c)
            if (!sc.cell(row, c).text.trimmed().isEmpty()) return c;
        return -1;
    }
    static int lastInk(const VtScreen &sc, int row) {
        for (int c = sc.cols() - 1; c >= 0; --c)
            if (!sc.cell(row, c).text.trimmed().isEmpty()) return c;
        return -1;
    }
    // Trifft JEDE Zelle von c0 bis c1 der Zeile dasselbe, vollständige Ziel?
    static bool everyCellOpens(const VtScreen &sc, int row, int c0, int c1, const QString &target,
                               int segments) {
        if (c0 < 0 || c1 < c0) return false;
        for (int c = c0; c <= c1; ++c) {
            const auto hit = ScreenLinks::linkAt(sc, row, c);
            if (hit.target != target || hit.segments.size() != segments) {
                qWarning() << "Zeile" << row << "Spalte" << c << "liefert" << hit.target
                           << "mit" << hit.segments.size() << "Abschnitten";
                return false;
            }
        }
        return true;
    }
    // Liefert irgendeine Zelle der Zeile ein Ziel? Dann welches (leer = keine).
    static QStringList targetsInRow(const VtScreen &sc, int row) {
        QStringList out;
        for (int c = 0; c < sc.cols(); ++c) {
            const auto hit = ScreenLinks::linkAt(sc, row, c);
            if (hit.valid() && !out.contains(hit.target)) out << hit.target;
        }
        return out;
    }

private slots:
    // --- Sitzungsnummern (QTMUX-222) ---
    static ScreenLinks::Hit ref(const VtScreen &sc, int row, int col, const QList<int> &open = {1, 12, 19, 192}) {
        return ScreenLinks::sessionAt(sc, ScreenLinks::logicalLine(sc, row), open, row, col);
    }
    void sessionRefNeedsAnOpenSession() {
        VtScreen sc(5, 40);
        sc.inputWrite("an #19 und #20");
        QCOMPARE(ref(sc, 0, 3).target, QStringLiteral("#19"));
        QCOMPARE(ref(sc, 0, 5).session, 19);
        QVERIFY(!ref(sc, 0, 2).valid() && !ref(sc, 0, 6).valid());
        QVERIFY(!ref(sc, 0, 12).valid());
        QCOMPARE(ref(sc, 0, 12).blocked, Blocked::SessionClosed);
        QVERIFY(ref(sc, 0, 12, {20}).valid());
        QVERIFY(!ScreenLinks::linkAt(sc, 0, 3).valid());        // die übrigen Wege kennen Sitzungen nicht
    }
    void sessionRefAcrossWrapsAndWideCharacters() {
        VtScreen sc(5, 10);
        sc.inputWrite("abcdefg #192");                          // das Terminal bricht in der Nummer um
        for (const auto &[row, col] : {std::pair{0, 8}, std::pair{0, 9}, std::pair{1, 0}, std::pair{1, 1}}) {
            const auto hit = ref(sc, row, col);
            QCOMPARE(hit.session, 192);
            QCOMPARE(hit.segments.size(), 2);
        }
        VtScreen wide(5, 40);
        wide.inputWrite(emoji() + emoji() + " #19");
        QCOMPARE(ref(wide, 0, 5).segments, (QList<ScreenLinks::Segment>{{0, 5, 7}}));
        QVERIFY(!ref(wide, 0, 4).valid());
    }
    void sessionRefBrokenByTheProgram() {
        VtScreen cut(5, 10);
        cut.inputWrite("abcdefg #1\r\n92 x");                   // „#1“ oder „#192“? Unklar, also keiner
        QVERIFY(!ref(cut, 0, 8).valid());
        QCOMPARE(ref(cut, 0, 8).blocked, Blocked::MaybeCut);
        VtScreen word(5, 10);
        word.inputWrite("abcdef #19\r\nund weiter");
        QCOMPARE(ref(word, 0, 8).session, 19);
        VtScreen pr(5, 11);                                       // „PR“ endet genau am Rand
        pr.inputWrite("im neuen PR\x1b[2;1H#12 ist da");
        QVERIFY(!ref(pr, 1, 1).valid());
        VtScreen plain(5, 12);
        plain.inputWrite("der Worker\r\n  #12 ist da");
        QCOMPARE(ref(plain, 1, 3).session, 12);
        VtScreen url(5, 21);
        url.inputWrite("https://example.com/x\r\n#12");         // vielleicht der Rest der Adresse
        QVERIFY(!ref(url, 1, 1).valid());
    }
    void declaredHyperlinkBeatsASessionRef() {
        VtScreen sc(5, 40);
        sc.inputWrite("\x1b]8;;https://example.com/pull/19\x1b\\#19\x1b]8;;\x1b\\ #19");
        QCOMPARE(ScreenLinks::linkAt(sc, 0, 1).target, QStringLiteral("https://example.com/pull/19"));
        QVERIFY(ref(sc, 0, 5).valid());
    }
    void sessionRefFromAnEarlierRunIsNone() {
        // Der gespeicherte Verlauf wird mit Attributen und Hyperlinks eingespielt; danach schreibt das Programm.
        VtScreen was(6, 40);
        was.inputWrite("\x1b[1malt #19\x1b[0m\r\n\x1b]8;;https://example.com/x\x1b\\Ziel\x1b]8;;\x1b\\ alt #19\r\n");
        VtScreen sc(6, 40);
        sc.inputRestored(was.serializeAnsi());
        sc.inputWrite("neu #19\r\n");
        QVERIFY(!ref(sc, 0, 5).valid() && ref(sc, 0, 5).blocked == Blocked::None);
        QVERIFY(!ref(sc, 1, 10).valid());
        QCOMPARE(ScreenLinks::linkAt(sc, 1, 1).target, QStringLiteral("https://example.com/x"));
        QCOMPARE(ScreenLinks::linkAt(sc, 1, 10).target, QString());
        QCOMPARE(ref(sc, 2, 5).session, 19);
        QCOMPARE(sc.cell(0, 5).link, 0u);
        for (int i = 0; i < 10; ++i) sc.inputWrite("zeile\r\n");        // beides rollt in den Verlauf
        QVERIFY(!ref(sc, 0, 5).valid());
        QCOMPARE(ref(sc, 2, 5).session, 19);
        sc.inputWrite("\x1b[2J\x1b[Hneu #19");                          // über altem Platz steht neuer Text
        QCOMPARE(ref(sc, sc.scrollbackCount(), 5).session, 19);
        // Der nächste Abzug enthält nichts von der Marke.
        QVERIFY(!sc.serializeAnsi().contains("2147483647"));
    }

    // --- Gesten: alle drei Plattformen auf jedem Host -------------------------------------
    void gestures_data() {
        QTest::addColumn<int>("platform");
        QTest::addColumn<int>("mods");
        QTest::addColumn<int>("expected");
        const int ctrl = Qt::ControlModifier, shift = Qt::ShiftModifier, alt = Qt::AltModifier,
                  meta = Qt::MetaModifier, none = Qt::NoModifier;
        const int win = int(Platform::Windows), lin = int(Platform::Linux), mac = int(Platform::MacOS);
        const int N = int(Gesture::None), O = int(Gesture::Open), R = int(Gesture::Reveal);

        QTest::newRow("win plain") << win << none << N;
        QTest::newRow("win strg") << win << ctrl << O;
        QTest::newRow("win strg+umschalt") << win << (ctrl | shift) << R;
        QTest::newRow("win altgr") << win << (ctrl | alt) << N;
        QTest::newRow("win altgr+umschalt") << win << (ctrl | alt | shift) << N;
        QTest::newRow("win umschalt") << win << shift << N;

        QTest::newRow("linux strg") << lin << ctrl << O;
        QTest::newRow("linux strg+umschalt") << lin << (ctrl | shift) << R;
        QTest::newRow("linux strg+alt") << lin << (ctrl | alt) << N;

        QTest::newRow("mac plain") << mac << none << N;
        QTest::newRow("mac cmd") << mac << ctrl << O;
        QTest::newRow("mac cmd+alt") << mac << (ctrl | alt) << R;
        QTest::newRow("mac ctrl physisch") << mac << meta << N;
        QTest::newRow("mac cmd+ctrl physisch") << mac << (ctrl | meta) << N;
        QTest::newRow("mac cmd+umschalt") << mac << (ctrl | shift) << O;
    }

    void gestures() {
        QFETCH(int, platform);
        QFETCH(int, mods);
        QFETCH(int, expected);
        QCOMPARE(int(ScreenLinks::gestureFor(Qt::KeyboardModifiers(mods), Platform(platform))), expected);
    }

    // --- Spalten und Zeichen ---------------------------------------------------------------
    void plainLineMapsOneToOne() {
        VtScreen sc(5, 60);
        sc.inputWrite("siehe https://example.com/x hier\r\n");
        const auto hit = ScreenLinks::linkAt(sc, 0, 6);
        QCOMPARE(hit.target, QStringLiteral("https://example.com/x"));
        QCOMPARE(hit.segments.size(), 1);
        QCOMPARE(hit.segments[0].row, 0);
        QCOMPARE(hit.segments[0].c0, 6);
        QCOMPARE(hit.segments[0].c1, 26);
        QVERIFY(!ScreenLinks::linkAt(sc, 0, 5).valid());
        QVERIFY(ScreenLinks::linkAt(sc, 0, 26).valid());
        QVERIFY(!ScreenLinks::linkAt(sc, 0, 27).valid());
    }

    void emojiBeforeALinkKeepsTheColumns() {
        // Vorher: ein Zeichen je Spalte plus Surrogate, die Treffer rutschten je Emoji um eins nach
        // rechts. Unterstrichen war also eine Zelle hinter dem Link, und sein Anfang war tot.
        VtScreen sc(5, 60);
        sc.inputWrite(emoji() + " https://example.com/x\r\n");
        // Spalten: 0–1 Emoji, 2 Leerzeichen, ab 3 der Link (21 Zeichen, bis Spalte 23).
        const auto hit = ScreenLinks::linkAt(sc, 0, 3);
        QCOMPARE(hit.target, QStringLiteral("https://example.com/x"));
        QCOMPARE(hit.segments[0].c0, 3);
        QCOMPARE(hit.segments[0].c1, 23);
        QVERIFY(!ScreenLinks::linkAt(sc, 0, 2).valid());
        QVERIFY(!ScreenLinks::linkAt(sc, 0, 24).valid());
    }

    void severalEmojiStayAligned() {
        VtScreen sc(5, 60);
        sc.inputWrite(emoji() + emoji() + emoji() + " https://example.com/x\r\n");
        const auto hit = ScreenLinks::linkAt(sc, 0, 7);
        QVERIFY(hit.valid());
        QCOMPARE(hit.segments[0].c0, 7);
        QVERIFY(!ScreenLinks::linkAt(sc, 0, 6).valid());
    }

    void wideCharSpacerAddsNoSpaceToTheText() {
        VtScreen sc(5, 60);
        sc.inputWrite("https://example.com/\xE4\xB8\xAD\xE6\x96\x87/x\r\n");   // zwei CJK-Zeichen
        const auto hit = ScreenLinks::linkAt(sc, 0, 0);
        QCOMPARE(hit.target, QStringLiteral("https://example.com/") + QString::fromUtf8("\xE4\xB8\xAD\xE6\x96\x87") + QStringLiteral("/x"));
    }

    // --- Weiche Umbrüche --------------------------------------------------------------------
    void softWrappedUrlIsOneLink() {
        VtScreen sc(5, 20);
        sc.inputWrite("https://example.com/ganz/lang/und/noch/weiter\r\n");
        const QString full = QStringLiteral("https://example.com/ganz/lang/und/noch/weiter");
        // Jede Zeile des umbrochenen Links trifft dasselbe, vollständige Ziel.
        for (int row = 0; row < 3; ++row) {
            const auto hit = ScreenLinks::linkAt(sc, row, 0);
            QCOMPARE(hit.target, full);
            QCOMPARE(hit.segments.size(), 3);
            QCOMPARE(hit.segments[0].row, 0);
            QCOMPARE(hit.segments[0].c1, 19);
            QCOMPARE(hit.segments[2].row, 2);
            QCOMPARE(hit.segments[2].c1, full.size() - 41);
        }
    }

    void softWrappedUrlAcrossTheScrollbackBorder() {
        VtScreen sc(2, 20);
        sc.inputWrite("https://example.com/ganz/lang/und/noch/weiter\r\nx\r\n");
        QVERIFY(sc.scrollbackCount() > 0);
        const auto hit = ScreenLinks::linkAt(sc, 0, 3);
        QCOMPARE(hit.target, QStringLiteral("https://example.com/ganz/lang/und/noch/weiter"));
    }

    void hardBreakEndsTheLink() {
        VtScreen sc(5, 40);
        sc.inputWrite("https://example.com/a\r\nweiter/text\r\n");
        QCOMPARE(ScreenLinks::linkAt(sc, 0, 3).target, QStringLiteral("https://example.com/a"));
        QVERIFY(!ScreenLinks::linkAt(sc, 1, 3).valid());
    }

    void overlongChainIsNoLinkInsteadOfACutOne() {
        VtScreen sc(60, 10);
        QByteArray url = "https://example.com/";
        url += QByteArray(10 * 50, 'a');          // 52 Zeilen, weit über die Kettengrenze
        sc.inputWrite(url + "\r\n");
        QVERIFY(!ScreenLinks::linkAt(sc, 0, 2).valid());
        QVERIFY(!ScreenLinks::linkAt(sc, 30, 2).valid());
        // Eine Kette knapp innerhalb der Grenze bleibt vollständig.
        VtScreen ok(30, 10);
        QByteArray shortUrl = "https://example.com/";
        shortUrl += QByteArray(10 * 12, 'a');
        ok.inputWrite(shortUrl + "\r\n");
        QCOMPARE(ScreenLinks::linkAt(ok, 3, 2).target, QString::fromLatin1(shortUrl));
    }

    void cutAtTrailingPunctuationIsNoLink() {
        // Die Kette endet genau hinter einem Punkt. Der Detektor kürzt ihn weg, der Treffer endet
        // also vor dem Schnitt und sähe vollständig aus. In Wahrheit läuft der Link weiter.
        VtScreen sc(60, 10);
        const int cut = 10 * (ScreenLinks::kMaxChainRows + 1);       // Zeilen 0 bis 16 aus Sicht von Zeile 0
        QByteArray url = "https://example.com/";
        url += QByteArray(cut - 1 - url.size(), 'a');
        url += '.';
        url += QByteArray(100, 'b');
        sc.inputWrite(url + "\r\n");
        QVERIFY(ScreenLinks::logicalLine(sc, 0).cutBottom);
        QVERIFY(!ScreenLinks::linkAt(sc, 0, 2).valid());
    }

    void cutHeadDoesNotExposeAnInnerUrl() {
        // Ganz gelesen ist das EIN Link. Fehlt der Anfang, fände der Detektor nur noch das innere
        // Ziel, und ein Klick öffnete eine andere Adresse als die, die dasteht.
        VtScreen sc(60, 10);
        QByteArray url = "https://example.com/?u=";
        url += QByteArray(10 * 30 - url.size() - 5, 'a');
        url += "=https://c.example/x";
        sc.inputWrite(url + "\r\n");
        const int last = (url.size() - 1) / 10;
        QVERIFY(ScreenLinks::logicalLine(sc, last).cutTop);
        QVERIFY(!ScreenLinks::linkAt(sc, last, 2).valid());
    }

    void wordsAwayFromTheCutStayLinks() {
        // Nur das Wort am Schnitt fällt weg, nicht alles auf der abgeschnittenen Zeile.
        VtScreen sc(60, 10);
        QByteArray text = QByteArray(10 * 30, 'a');
        text += " https://b.example/x ";
        text += QByteArray(10 * 30, 'c');
        sc.inputWrite(text + "\r\n");
        const auto hit = ScreenLinks::linkAt(sc, 30, 2);
        QVERIFY(ScreenLinks::logicalLine(sc, 30).cutTop);
        QVERIFY(ScreenLinks::logicalLine(sc, 30).cutBottom);
        QCOMPARE(hit.target, QStringLiteral("https://b.example/x"));
    }

    void headFallenOutOfTheScrollbackIsSafe() {
        // Eine einzige lange Zeile über die Scrollback-Grenze hinaus: Die älteste verbliebene
        // Zeile ist dann eine Fortsetzung, ihr Anfang ist weg. Die Kette darf nicht auf Zeile -1
        // laufen (Lesen vor dem Puffer), und ein Link, dem der Anfang fehlt, ist keiner.
        VtScreen sc(3, 10);
        sc.inputWrite("https://example.com/" + QByteArray(10 * 10020, 'a'));
        QVERIFY(sc.scrollbackDropped() > 0);
        QVERIFY(sc.scrollbackContinuation(0));
        const auto line = ScreenLinks::logicalLine(sc, 0);
        QCOMPARE(line.firstRow, 0);
        QVERIFY(line.cutTop);
        QVERIFY(!ScreenLinks::linkAt(sc, 0, 2).valid());
    }


    // --- Vom Programm umbrochene Links (Owner-Befund 2026-11-13) ---------------------------
    // Die Vorlagen sind wörtliche Stücke aus Mitschnitten von Claude Code, s. link_wrap_captures.h.
    // Claude Code bricht lange Adressen SELBST um und setzt die Folgezeilen per Cursor: Es gibt
    // keine Fortsetzungs-Marke. 1.9.11 öffnete auf der ersten Zeile das abgeschnittene Stück.

    void claudeFullscreenHardWrapNeverOpensACutTarget() {
        VtScreen sc(29, 84);
        sc.inputWrite("\033[?1049h\033[2J\033[1;3H" + bytes(linkwrapcap::kFullscreenCodeBlock));
        QVERIFY(sc.altScreen());
        QCOMPARE(lastInk(sc, 0), 83);                       // bis in die letzte Spalte geschrieben
        QVERIFY(!sc.lineContinuation(1));                    // und trotzdem keine Marke
        QCOMPARE(firstInk(sc, 1), 2);
        // Keine Zeile öffnet ein Ziel: nicht das abgeschnittene, nicht ein zusammengesetztes.
        for (int row = 0; row < 3; ++row) QCOMPARE(targetsInRow(sc, row), QStringList());
        const auto head = ScreenLinks::linkAt(sc, 0, 10);
        QCOMPARE(head.blocked, Blocked::MaybeCut);
        QVERIFY(head.segments.isEmpty());                    // nichts wird unterstrichen
        // Die Folgezeilen sagen bei einem Klick dasselbe statt „Kein Link an dieser Stelle“.
        QVERIFY(ScreenLinks::continuesCutLink(sc, 1, 5));
        QVERIFY(ScreenLinks::continuesCutLink(sc, 2, 5));
    }

    void sameScreenDifferentMeaning() {
        // 🔑 Der Grund, warum NICHT zusammengesetzt wird. Beide Bilder sind echt: links eine
        // Adresse, die Claude Code mitten im Wort umbricht, rechts eine, die genau am Rand
        // endet, mit einem neuen Wort darunter. Volle Zeile, keine Marke, Folgezeile ab Spalte
        // 2. Wer die erste zusammensetzt, öffnet bei der zweiten `…xxZdanach`.
        VtScreen wrapped(29, 84), complete(29, 84);
        wrapped.inputWrite("\033[1;3H" + bytes(linkwrapcap::kFullscreenCodeBlock));
        complete.inputWrite("\033[1;3H" + bytes(linkwrapcap::kClassicWordAfterEdge));
        for (const VtScreen *sc : {&wrapped, &complete}) {
            QCOMPARE(lastInk(*sc, 0), 83);
            QVERIFY(!sc->lineContinuation(1));
            QCOMPARE(firstInk(*sc, 1), 2);
        }
        QCOMPARE(complete.cell(1, 2).text, QStringLiteral("d"));     // „danach folgt …“
        QCOMPARE(targetsInRow(complete, 0), QStringList());
        QCOMPARE(targetsInRow(complete, 1), QStringList());
        QCOMPARE(ScreenLinks::linkAt(complete, 0, 20).blocked, Blocked::MaybeCut);
    }

    void twoUrlsBelowEachOtherAreNeverGlued() {
        VtScreen sc(29, 84);
        sc.inputWrite("\033[1;3H" + bytes(linkwrapcap::kClassicTwoUrlsBelowEachOther));
        QCOMPARE(lastInk(sc, 0), 83);
        QCOMPARE(targetsInRow(sc, 0), QStringList());        // erste Adresse: unklar, also keine
        QCOMPARE(ScreenLinks::linkAt(sc, 0, 20).blocked, Blocked::MaybeCut);
        // Die zweite steht für sich und bleibt ein Link, mit genau ihrem Ziel.
        QCOMPARE(targetsInRow(sc, 1), QStringList{QStringLiteral("https://example.com/r4b/s01/s02/s03/s04Z")});
        QCOMPARE(targetsInRow(sc, 2), QStringList());
    }

    void toolOutputWrappedBeforeTheEdge() {
        // Die Werkzeugausgabe bricht Claude Code sechs Spalten vor dem Rand um. Die mittlere
        // Zeile verrät es: ein einziges Wort, das in derselben Spalte endet.
        VtScreen sc(29, 84);
        sc.inputWrite("\033[1;6H" + bytes(linkwrapcap::kClassicToolOutput));
        QCOMPARE(lastInk(sc, 0), 78);
        QCOMPARE(lastInk(sc, 1), 78);
        for (int row = 0; row < 3; ++row) QCOMPARE(targetsInRow(sc, row), QStringList());
        QCOMPARE(ScreenLinks::linkAt(sc, 0, 20).blocked, Blocked::MaybeCut);
    }

    void urlBeforeTheEdgeStaysALink() {
        // Die Regel trifft nur den Rand. Eine Adresse, die davor endet, ist vollständig.
        VtScreen sc(5, 40);
        sc.inputWrite("https://example.com/abcdefghijklmnopq\r\nweiter im Text\r\n");   // 37 Zeichen
        QCOMPARE(lastInk(sc, 0), 36);
        QCOMPARE(ScreenLinks::linkAt(sc, 0, 5).target, QStringLiteral("https://example.com/abcdefghijklmnopq"));
    }

    void urlAtTheEdgeFollowedByNothingStaysALink() {
        VtScreen sc(5, 40);
        sc.inputWrite("https://example.com/abcdefghijklmnopqrst\r\n\r\nspaeter\r\n");    // genau 40
        QCOMPARE(lastInk(sc, 0), 39);
        QVERIFY(ScreenLinks::linkAt(sc, 0, 5).valid());
    }

    void urlAtTheEdgeFollowedByTextIsNoLink() {
        // Auch ohne Einrückung, auch mit einem Wort, das nie zu einer Adresse gehören würde:
        // Am Bildschirm ist das nicht von einer umbrochenen Adresse zu unterscheiden.
        VtScreen sc(5, 40);
        sc.inputWrite("https://example.com/abcdefghijklmnopqrst\r\nweiter und mehr\r\n");
        QVERIFY(!sc.lineContinuation(1));
        const auto hit = ScreenLinks::linkAt(sc, 0, 5);
        QVERIFY(!hit.valid());
        QCOMPARE(hit.blocked, Blocked::MaybeCut);
        // Die Rückmeldung „vielleicht die Fortsetzung“ gilt dem ersten Wort darunter, nicht
        // jedem Wort der Zeile und keiner leeren Stelle.
        QVERIFY(ScreenLinks::continuesCutLink(sc, 1, 2));
        QVERIFY(!ScreenLinks::continuesCutLink(sc, 1, 12));          // „mehr“
        QVERIFY(!ScreenLinks::continuesCutLink(sc, 1, 6));           // Leerzeichen
        QVERIFY(!ScreenLinks::continuesCutLink(sc, 2, 0));
    }

    void urlAtTheEdgeAboveSomethingThatCannotContinueIt() {
        // Beginnt die nächste Zeile mit einem Zeichen, das in keiner Adresse steht (hier ein
        // Anführungszeichen und ein Rahmen), kann sie keine Fortsetzung sein.
        for (const QByteArray &below : {QByteArray("\"so\" steht es da"), QByteArray("\xE2\x94\x94\xE2\x94\x80\xE2\x94\x80")}) {
            VtScreen sc(5, 40);
            sc.inputWrite("https://example.com/abcdefghijklmnopqrst\r\n" + below + "\r\n");
            QCOMPARE(lastInk(sc, 0), 39);
            QCOMPARE(ScreenLinks::linkAt(sc, 0, 5).target, QStringLiteral("https://example.com/abcdefghijklmnopqrst"));
        }
    }

    void indentedNextLineIsNotAttached() {
        // Eingerückte Folgezeile, die NICHT dazugehört: kein zusammengesetztes Ziel.
        VtScreen sc(5, 40);
        sc.inputWrite("https://example.com/abcdefghijklmnopqrst\r\n    eingerueckt/weiter\r\n");
        for (int row = 0; row < 2; ++row) QCOMPARE(targetsInRow(sc, row), QStringList());
    }

    void oneColumnBeforeTheEdgeCounts() {
        // Claude Code bricht die Eingabe des Anwenders eine Spalte vor dem Rand um.
        VtScreen sc(5, 40);
        sc.inputWrite("https://example.com/abcdefghijklmnopqrs\r\n  t/uvw\r\n");          // 39 Zeichen
        QCOMPARE(lastInk(sc, 0), 38);
        QCOMPARE(ScreenLinks::linkAt(sc, 0, 5).blocked, Blocked::MaybeCut);
    }

    void softWrapWithATrailingWordStaysALink() {
        // Gegenprobe: Hat das TERMINAL umbrochen, steht die Marke da, und sie zählt. Die
        // Adresse endet in der letzten Spalte, der Rest der Zeile folgt nach einem Leerzeichen.
        VtScreen sc(5, 40);
        sc.inputWrite("https://example.com/abcdefghijklmnopqrst und weiter\r\n");
        QVERIFY(sc.lineContinuation(1));
        QCOMPARE(ScreenLinks::linkAt(sc, 0, 5).target, QStringLiteral("https://example.com/abcdefghijklmnopqrst"));
    }

    void conPtyMarksDoNotVouch() {
        // Unter ConPTY entstehen Marken, die mit dem Inhalt nichts zu tun haben: Es löscht mit
        // Leerzeichen-Läufen über Zeilengrenzen, die Marke bleibt stehen, die Zeile wird danach
        // per Cursor neu beschrieben. Dasselbe Bild wie oben, aber kein Beleg.
        for (const bool conPty : {false, true}) {
            VtScreen sc(5, 40);
            sc.setReflow(conPty);
            sc.inputWrite("\033[1;1H" + QByteArray(41, ' '));           // Überlauf: Marke auf Zeile 2
            QVERIFY(sc.lineContinuation(1));
            sc.inputWrite("\033[1;1Hhttps://example.com/abcdefghijklmnopqrst\033[2;3Huvw/xyz");
            QVERIFY(sc.lineContinuation(1));                             // sie klebt
            const auto hit = ScreenLinks::linkAt(sc, 0, 5);
            if (conPty) {
                QVERIFY(!hit.valid());
                QCOMPARE(hit.blocked, Blocked::MaybeCut);
                QVERIFY(ScreenLinks::continuesCutLink(sc, 1, 3));
            } else {
                QVERIFY(hit.valid());
            }
        }
    }

    void conPtySoftWrapAfterASpaceStaysALink() {
        // Gewöhnlicher Fließtext bleibt auch unter ConPTY ein Link: Adresse, ein Leerzeichen,
        // dann bricht das Terminal um. Die vorletzte Spalte zählt dort nur OHNE Marke.
        VtScreen sc(5, 40);
        sc.setReflow(true);
        sc.inputWrite("https://example.com/abcdefghijklmnopqrs weiter im Text\r\n");      // 39 Zeichen
        QCOMPARE(lastInk(sc, 0), 38);
        QVERIFY(sc.lineContinuation(1));
        QCOMPARE(firstInk(sc, 1), 0);
        QCOMPARE(ScreenLinks::linkAt(sc, 0, 5).target, QStringLiteral("https://example.com/abcdefghijklmnopqrs"));
    }

    void tableCellFilledToItsBorder() {
        // Tabellen zeichnet Claude Code mit Rahmen und bricht in der Zelle um.
        const QByteArray bar = "\xE2\x94\x82";   // │
        const auto row = [&bar](const QByteArray &a, const QByteArray &b) {     // Zellen 2 und 32 breit
            return bar + ' ' + a.leftJustified(2) + ' ' + bar + ' ' + b.leftJustified(32) + ' ' + bar + "\r\n";
        };
        VtScreen sc(5, 60);
        sc.inputWrite(row("ab", "https://example.com/abcdefghijkl") + row("cd", "mnop/qrst"));
        QCOMPARE(lastInk(sc, 0), 40);
        QCOMPARE(targetsInRow(sc, 0), QStringList());
        QCOMPARE(ScreenLinks::linkAt(sc, 0, 10).blocked, Blocked::MaybeCut);
        QVERIFY(ScreenLinks::continuesCutLink(sc, 1, 8));
        QVERIFY(!ScreenLinks::continuesCutLink(sc, 1, 2));           // Nachbarzelle
        // Gegenprobe: Die Zelle ist nicht voll, die Adresse also zu Ende.
        VtScreen ok(5, 60);
        ok.inputWrite(row("ab", "https://example.com/abcdefg") + row("cd", "mnop/qrst"));
        QCOMPARE(targetsInRow(ok, 0), QStringList{QStringLiteral("https://example.com/abcdefg")});
        // Die Zelle darunter ist leer: Auch dann ist die Adresse zu Ende.
        VtScreen empty(5, 60);
        empty.inputWrite(row("ab", "https://example.com/abcdefghijkl") + row("cd", ""));
        QCOMPARE(targetsInRow(empty, 0), QStringList{QStringLiteral("https://example.com/abcdefghijkl")});
        // Und eine volle Zelle über dem Tabellenende bleibt ein Link.
        VtScreen last(5, 60);
        last.inputWrite(row("ab", "https://example.com/abcdefghijkl")
                        + "\xE2\x94\x94" + QByteArray("\xE2\x94\x80").repeated(39) + "\xE2\x94\x98\r\n");
        QCOMPARE(targetsInRow(last, 0), QStringList{QStringLiteral("https://example.com/abcdefghijkl")});
    }

    void equalLengthUrlsBelowEachOtherStayLinks() {
        // Alltag: Listen gleich langer Adressen. Jede steht für sich.
        VtScreen sc(5, 60);
        sc.inputWrite("https://example.com/eins\r\nhttps://example.com/zwei\r\nhttps://example.com/drei\r\n");
        QCOMPARE(targetsInRow(sc, 0), QStringList{QStringLiteral("https://example.com/eins")});
        QCOMPARE(targetsInRow(sc, 1), QStringList{QStringLiteral("https://example.com/zwei")});
    }

    void equalLengthPathsBelowEachOtherStayLinks() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("src")));
        for (const char *name : {"src/a.txt", "src/b.txt"}) {
            QFile f(dir.filePath(QLatin1String(name)));
            QVERIFY(f.open(QIODevice::WriteOnly));
        }
        VtScreen sc(5, 60);
        sc.inputWrite("src/a.txt\r\nsrc/b.txt\r\n");
        QVERIFY(ScreenLinks::linkAt(sc, 0, 2, dir.path()).valid());
        QVERIFY(ScreenLinks::linkAt(sc, 1, 2, dir.path()).valid());
    }

    void wideCharAtTheSoftWrapDoesNotCutTheLink() {
        // Passt ein breites Zeichen nicht mehr in die letzte Spalte, bricht das Terminal davor um
        // und lässt die Spalte leer. Als Leerzeichen gelesen endete die Adresse dort.
        VtScreen sc(5, 20);
        const QByteArray wide = "\xE4\xB8\xAD";                          // 中, zwei Spalten
        sc.inputWrite("https://example.com/" + wide.repeated(1) + "abcdefghijklmnopq" + wide + "/ende\r\n");
        // 20 + 2 + 17 = 39 Spalten: Das zweite 中 müsste in Spalte 39 beginnen und passt nicht.
        QVERIFY(sc.cell(1, 19).text.isEmpty());
        QVERIFY(sc.lineContinuation(2));
        const QString full = QStringLiteral("https://example.com/") + QString::fromUtf8(wide)
                           + QStringLiteral("abcdefghijklmnopq") + QString::fromUtf8(wide) + QStringLiteral("/ende");
        for (int row = 0; row < 3; ++row) QCOMPARE(ScreenLinks::linkAt(sc, row, 1).target, full);
    }

    // --- Vom Programm umbrochene DATEIPFADE (QTMUX-186) ---------------------------------------
    // Die Platte ist der Beweis: Zusammengesetzt wird nur, was es gibt.

    // Schreibt `text` so, wie Claude Code umbricht: bis in die letzte Spalte, dann `\r`, Cursor
    // nach rechts auf die Einrückung, eine Zeile tiefer. Keine Fortsetzungs-Marke.
    static QByteArray claudeWrap(const QString &text, int cols, int indent) {
        QByteArray out = "\033[1;1H";
        int col = 0;
        for (const QChar c : text) {
            if (col == cols) {
                out += '\r';                                  // `ESC[0C` ginge eine Spalte weiter
                if (indent > 0) out += "\033[" + QByteArray::number(indent) + 'C';
                out += "\033[1B";
                col = indent;
            }
            out += QString(c).toUtf8();
            ++col;
        }
        return out;
    }
    static bool make(const QString &path) {
        if (path.endsWith(QLatin1Char('/'))) return QDir().mkpath(path);
        QFile f(path);
        return QDir().mkpath(QFileInfo(path).path()) && f.open(QIODevice::WriteOnly);
    }
    // Ein Wurzelordner ohne Verweis im Pfad; auf ihn bezogen rechnen alle Fälle ihre Breite aus.
    static QString root(const QTemporaryDir &dir) { return QFileInfo(dir.path()).canonicalFilePath(); }

    void wrappedPathOpensTheWholeTarget() {
        // Der Owner-Befund: Einrückung zwei, Pfad bis an den Rand, Rest an der Einrückung, `/:` am Ende.
        QTemporaryDir dir;
        const QString path = root(dir) + QStringLiteral("/designanfrage-qtmux-projekteinstellungen-2026-12-23/");
        QVERIFY(make(path));
        const QString lead = QStringLiteral("  Sie liegt im Ordner ");
        const int cols = int(lead.size() + path.size()) - 30;
        VtScreen sc(10, cols);
        sc.inputWrite(claudeWrap(lead + path + QLatin1Char(':'), cols, 2));
        QCOMPARE(lastInk(sc, 0), cols - 1);
        QVERIFY(!sc.lineContinuation(1));
        QCOMPARE(firstInk(sc, 1), 2);
        QVERIFY(everyCellOpens(sc, 0, int(lead.size()), cols - 1, path, 2));
        QVERIFY(everyCellOpens(sc, 1, 2, 2 + 30 - 1, path, 2));
        QVERIFY(!ScreenLinks::linkAt(sc, 1, 2 + 30).valid());                  // der Doppelpunkt
        QVERIFY(!ScreenLinks::linkAt(sc, 0, int(lead.size()) - 1).valid());
        const auto hit = ScreenLinks::linkAt(sc, 1, 5);
        QCOMPARE(hit.kind, LinkDetector::Span::FilePath);
        QVERIFY(!hit.declared);
        QCOMPARE(hit.segments, (QList<ScreenLinks::Segment>{{0, int(lead.size()), cols - 1}, {1, 2, 31}}));
    }

    void wrappedPathForms_data() {
        QTest::addColumn<QString>("lead");
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("after");
        QTest::addColumn<int>("indent");
        QTest::newRow("Liste") << "- Datei: " << "abcdefghijklmnopqrstuvwxyz.txt" << " liegt da" << 2;
        QTest::newRow("Leerzeichen am Ende") << "x " << "abcdefghijklmnopqrstuvwxyz.txt" << " " << 0;
        QTest::newRow("Punkt am Ende") << "  " << "abcdefghijklmnopqrstuvwxyz.txt" << "." << 2;
        QTest::newRow("Umlaute") << "  " << QString::fromUtf8("gr\xC3\xBC\xC3\x9F" "e-\xC3\xA4\xC3\xB6\xC3\xBC-\xC3\xA4\xC3\xB6\xC3\xBC-noch-laenger.txt") << "" << 2;
    }
    void wrappedPathForms() {
        QFETCH(QString, lead);
        QFETCH(QString, name);
        QFETCH(QString, after);
        QFETCH(int, indent);
        QTemporaryDir dir;
        const QString path = root(dir) + QLatin1Char('/') + name;
        QVERIFY(make(path));
        const int cols = int(lead.size() + path.size()) - 12;
        VtScreen sc(10, cols);
        sc.inputWrite(claudeWrap(lead + path + after, cols, indent));
        QVERIFY(everyCellOpens(sc, 0, int(lead.size()), cols - 1, path, 2));
        QVERIFY(everyCellOpens(sc, 1, indent, indent + 11, path, 2));
        QVERIFY(!ScreenLinks::linkAt(sc, 1, indent + 12).valid());
    }

    void wrappedPathWithWideCharacters() {
        // Das breite Zeichen passt nicht mehr in die letzte Spalte, der Rand bleibt eine Spalte leer.
        QTemporaryDir dir;
        const QString path = root(dir) + QStringLiteral("/a") + QString::fromUtf8(emoji() + emoji()) + QStringLiteral("b.txt");
        QVERIFY(make(path));
        const QByteArray upTo = (root(dir) + QStringLiteral("/a")).toUtf8() + emoji();
        const int used = int(root(dir).size()) + 2 + 2;
        VtScreen sc(5, used + 1);
        sc.inputWrite(upTo + "\r\033[2C\033[1B" + emoji() + "b.txt");
        QVERIFY(sc.cell(0, used).text.trimmed().isEmpty());
        QVERIFY(everyCellOpens(sc, 0, 0, used - 1, path, 2));               // auch rechte Hälften
        QVERIFY(everyCellOpens(sc, 1, 2, 8, path, 2));
    }

    void wrappedPathOverSeveralRows_data() {
        QTest::addColumn<int>("rows");
        for (int rows = 2; rows <= ScreenLinks::kMaxPathRows; ++rows)
            QTest::newRow(qPrintable(QString::number(rows))) << rows;
    }
    void wrappedPathOverSeveralRows() {
        // Die Breite folgt aus der Länge des Pfads, denn wie lang der temporäre Ordner ist, sagt
        // das System. Die Abschnitte ergeben genau den Pfad: keiner fehlt, keiner ist zu viel.
        QFETCH(int, rows);
        QTemporaryDir dir;
        const QString path = root(dir) + QLatin1Char('/') + QString(120, QLatin1Char('d')) + QStringLiteral("/ende.txt");
        QVERIFY(make(path));
        const int cols = (int(path.size()) + 2 * (rows - 1)) / rows + 4;
        VtScreen sc(10, cols);
        sc.inputWrite(claudeWrap(path + QStringLiteral(" x"), cols, 2));
        for (int row = 0; row < rows; ++row) {
            QCOMPARE(targetsInRow(sc, row), QStringList{path});
            const auto hit = ScreenLinks::linkAt(sc, row, 3);
            QCOMPARE(hit.segments.size(), rows);
            QString shown;
            for (const auto &seg : hit.segments)
                for (int c = seg.c0; c <= seg.c1; ++c) shown += sc.cell(seg.row, c).text;
            QCOMPARE(shown, path);
        }
        QCOMPARE(targetsInRow(sc, rows), QStringList());
    }

    void wrappedPathInAQuote() {
        // Claude Code zeichnet `▎`, andere Programme `│`. Der Balken gehört nicht zum Pfad.
        for (const QByteArray &bar : {QByteArray("\xE2\x96\x8E"), QByteArray("\xE2\x94\x82")}) {
            QTemporaryDir dir;
            const QString path = root(dir) + QStringLiteral("/abcdefghijklmnopqrstuvwxyz.txt");
            QVERIFY(make(path));
            const int cols = 2 + int(path.size()) - 10;
            VtScreen sc(5, cols);
            sc.inputWrite(bar + ' ' + path.left(path.size() - 10).toUtf8() + "\r\033[1B" + bar + ' '
                          + path.right(10).toUtf8() + " folgt");
            QVERIFY(everyCellOpens(sc, 0, 2, cols - 1, path, 2));
            QVERIFY(everyCellOpens(sc, 1, 2, 11, path, 2));
            QVERIFY(!ScreenLinks::linkAt(sc, 1, 0).valid());
        }
    }

    void wrappedPathInATableCell() {
        const QByteArray bar = "\xE2\x94\x82";
        QTemporaryDir dir;
        const QString path = root(dir) + QStringLiteral("/abcdefghijklmnopqrstuvwxyz.txt");
        QVERIFY(make(path));
        const int w = int(path.size()) - 10;
        VtScreen sc(5, w + 30);
        const auto row = [&](const QByteArray &a, const QByteArray &b, const QByteArray &c) {
            return bar + ' ' + a.leftJustified(2) + ' ' + bar + ' ' + b.leftJustified(w) + ' ' + bar + ' '
                 + c.leftJustified(4) + ' ' + bar + "\r\n";
        };
        sc.inputWrite(row("ab", path.left(w).toUtf8(), "eins") + row("", path.mid(w).toUtf8(), "zwei"));
        QVERIFY(everyCellOpens(sc, 0, 7, 7 + w - 1, path, 2));
        QVERIFY(everyCellOpens(sc, 1, 7, 16, path, 2));
        QVERIFY(!ScreenLinks::linkAt(sc, 1, 7 + w + 3).valid());            // Nachbarzelle
    }

    void wrappedPathUnderConPty() {
        // Die Marke klebt aus einem früheren Überlauf (s. conPtyMarksDoNotVouch) und belegt nichts.
        QTemporaryDir dir;
        const QString path = root(dir) + QStringLiteral("/abcdefghijklmnopqrstuvwxyz.txt");
        QVERIFY(make(path));
        const int cols = int(path.size()) - 10;
        VtScreen sc(5, cols);
        sc.setReflow(true);
        sc.inputWrite("\033[1;1H" + QByteArray(cols + 1, ' '));
        QVERIFY(sc.lineContinuation(1));
        sc.inputWrite(claudeWrap(path, cols, 2));
        QVERIFY(sc.lineContinuation(1));
        QVERIFY(everyCellOpens(sc, 0, 0, cols - 1, path, 2));
        QVERIFY(everyCellOpens(sc, 1, 2, 11, path, 2));
    }

    void wrappedPathWithoutADriveTakesTheOneOfTheSession() {
        // Zusammengesetzt gilt dieselbe Regel wie auf einer Zeile (QTMUX-188).
#ifndef Q_OS_WIN
        QSKIP("Pfade ohne Laufwerk gibt es nur unter Windows; die Regel prueft tst_linkdetector ueberall");
#endif
        QTemporaryDir dir;
        const QString path = root(dir) + QStringLiteral("/abcdefghijklmnopqrstuvwxyz.txt");
        QVERIFY(make(path));
        const QString bare = QDir::toNativeSeparators(path).mid(2);
        // Der Prozess muss auf dem Laufwerk des Ordners stehen (auf dem CI-Windows baut er auf einem
        // anderen): Nur dann fände Windows die Datei auch ohne Laufwerk, und „kein Link“ beweist etwas.
        const QString before = QDir::currentPath();
        const auto restore = qScopeGuard([&before] { QDir::setCurrent(before); });
        QVERIFY(QDir::setCurrent(root(dir)));
        QVERIFY(QFileInfo::exists(bare));
        const int cols = int(bare.size()) - 10;
        VtScreen sc(5, cols);
        sc.inputWrite(claudeWrap(bare, cols, 2));
        for (int row = 0; row < 2; ++row) {
            QVERIFY(!ScreenLinks::linkAt(sc, row, 3).valid());
            QCOMPARE(QFileInfo(ScreenLinks::linkAt(sc, row, 3, root(dir)).target).canonicalFilePath(), path);
        }
    }

    void wrappedRelativePathNeedsTheWorkingDirectory() {
        QTemporaryDir dir;
        QVERIFY(make(root(dir) + QStringLiteral("/unter/ordner/abcdefghijkl.txt")));
        VtScreen sc(5, 20);
        sc.inputWrite(claudeWrap(QStringLiteral("unter/ordner/abcdefghijkl.txt"), 20, 2));
        QVERIFY(!ScreenLinks::linkAt(sc, 0, 3).valid());
        for (int row = 0; row < 2; ++row) {
            const auto hit = ScreenLinks::linkAt(sc, row, 3, root(dir));
            QCOMPARE(hit.target, root(dir) + QStringLiteral("/unter/ordner/abcdefghijkl.txt"));
        }
    }

    void wrappedPathAcrossTheScrollbackBorder() {
        QTemporaryDir dir;
        const QString path = root(dir) + QStringLiteral("/abcdefghijklmnopqrstuvwxyz.txt");
        QVERIFY(make(path));
        const int cols = int(path.size()) - 10;
        VtScreen sc(2, cols);
        sc.inputWrite(claudeWrap(path, cols, 2) + "\r\nx");
        QCOMPARE(sc.scrollbackCount(), 1);
        for (int row = 0; row < 2; ++row) QCOMPARE(targetsInRow(sc, row), QStringList{path});
    }

    void aNewWordBelowACompletePathIsNotAttached() {
        // Der Pfad endet genau am Rand, darunter beginnt ein neues Wort. Das Zusammengesetzte gibt
        // es nicht, also bleibt es beim Bild von heute: nicht geöffnet, vielleicht abgeschnitten.
        QTemporaryDir dir;
        const QString path = root(dir) + QStringLiteral("/datei.txt");
        QVERIFY(make(path));
        VtScreen sc(5, int(path.size()));
        sc.inputWrite(claudeWrap(path + QStringLiteral("danach folgt Text"), int(path.size()), 2));
        for (int row = 0; row < 2; ++row) QCOMPARE(targetsInRow(sc, row), QStringList());
        QCOMPARE(ScreenLinks::linkAt(sc, 0, 5).blocked, Blocked::MaybeCut);
        QVERIFY(ScreenLinks::continuesCutLink(sc, 1, 3));
    }

    void ofTwoExistingTargetsTheWholeOneWins() {
        // Stück und Zusammengesetztes gibt es beide. Das Stück allein war schon bisher kein Link
        // (es endet am Rand); das ganze erklärt, was auf BEIDEN Zeilen steht.
        QTemporaryDir dir;
        const QString shortPath = root(dir) + QStringLiteral("/bericht");
        QVERIFY(make(shortPath));
        QVERIFY(make(shortPath + QStringLiteral("-neu.txt")));
        VtScreen sc(5, int(shortPath.size()));
        sc.inputWrite(claudeWrap(shortPath + QStringLiteral("-neu.txt"), int(shortPath.size()), 2));
        for (int row = 0; row < 2; ++row)
            QCOMPARE(targetsInRow(sc, row), QStringList{shortPath + QStringLiteral("-neu.txt")});
    }

    void gapChainEndingAtTheEdgeIsNoLink() {
        // Bewusste Lücke 1: Zeile 1+2 gibt es, aber Zeile 2 reicht wieder bis an den Rand und
        // darunter steht Text. Das Ziel könnte abgeschnitten sein. Darum kein Link.
        QTemporaryDir dir;
        const QString base = root(dir) + QLatin1Char('/');
        const int cols = int(base.size()) + 4;
        const QString path = base + QString(4 + cols - 2, QLatin1Char('d'));
        QVERIFY(make(path));
        VtScreen sc(5, cols);
        sc.inputWrite(claudeWrap(path + QStringLiteral("danach folgt Text"), cols, 2));
        QCOMPARE(lastInk(sc, 1), cols - 1);
        for (int row = 0; row < 3; ++row) QCOMPARE(targetsInRow(sc, row), QStringList());
        // Gegenprobe: Folgt nichts, ist dasselbe Ziel vollständig.
        VtScreen ok(5, cols);
        ok.inputWrite(claudeWrap(path, cols, 2));
        for (int row = 0; row < 2; ++row) QCOMPARE(targetsInRow(ok, row), QStringList{path});
    }

    void gapAnotherAbsolutePathBelowIsNotAttached() {
        // Bewusste Lücke 2: Die Folgezeile ist selbst ein vorhandener Pfad. Dass es auch das
        // Zusammengesetzte gibt (Spiegel eines Baums), beweist dann nichts.
#ifdef Q_OS_WIN
        QSKIP("Ein absoluter Pfad mit Laufwerk kann nicht in einem anderen stehen");
#endif
        QTemporaryDir dir;
        const QString own = root(dir) + QStringLiteral("/quelle/datei.txt");
        const QString mirror = root(dir) + QStringLiteral("/spiegel");
        QVERIFY(make(own));
        QVERIFY(make(mirror + own));
        VtScreen sc(5, int(mirror.size()));
        sc.inputWrite(mirror.toUtf8() + "\r\033[1B" + own.toUtf8());
        QCOMPARE(targetsInRow(sc, 0), QStringList());
        QCOMPARE(ScreenLinks::linkAt(sc, 0, 5).blocked, Blocked::MaybeCut);
        QCOMPARE(targetsInRow(sc, 1), QStringList{own});                    // der eigene bleibt einer
        // Gegenprobe: Ohne den eigenen Pfad gehört beides zusammen, auch wenn der Umbruch vor `/` liegt.
        QVERIFY(QFile::remove(own));
        for (int row = 0; row < 3; ++row) QCOMPARE(targetsInRow(sc, row), QStringList{mirror + own});
    }

    void gapAnotherRelativePathBelow() {
        // Dieselbe Lücke relativ: `doc/` über `src/neu/`, beide im Arbeitsverzeichnis, und
        // zufällig gibt es auch doc/src/neu.
        QTemporaryDir dir;
        const QString cwd = root(dir) + QLatin1Char('/');
        QVERIFY(make(cwd + QStringLiteral("dokumentation/src/neu/")));
        QVERIFY(make(cwd + QStringLiteral("src/neu/")));
        VtScreen sc(5, 14);
        sc.inputWrite("dokumentation/\r\033[1Bsrc/neu/");
        QVERIFY(!ScreenLinks::linkAt(sc, 0, 3, root(dir)).valid());
        QCOMPARE(ScreenLinks::linkAt(sc, 0, 3, root(dir)).blocked, Blocked::MaybeCut);
        QCOMPARE(ScreenLinks::linkAt(sc, 1, 3, root(dir)).target, cwd + QStringLiteral("src/neu/"));
        // Meinen beide Lesarten dieselbe Datei, ist es ein umbrochener Pfad.
        const int w = int(cwd.size());
        VtScreen same(5, w);
        same.inputWrite(claudeWrap(cwd + QStringLiteral("src/neu/"), w, 0));
        for (int row = 0; row < 2; ++row)
            QCOMPARE(ScreenLinks::linkAt(same, row, 3, root(dir)).segments.size(), 2);
    }

    void gapToolOutputWrappedBeforeTheEdge() {
        // Bewusste Lücke 3: Werkzeugausgabe bricht Claude Code sechs Spalten vor dem Rand um. Gleich
        // lange Ordner untereinander sehen genauso aus und sind heute zwei richtige Links.
        QTemporaryDir dir;
        const QString cwd = root(dir) + QLatin1Char('/');
        const QString path = cwd + QStringLiteral("abcdefghijklmnopqrstuvwxyz.txt");
        QVERIFY(make(path));
        const int w = int(path.size()) - 10;
        VtScreen sc(5, w + 6);
        sc.inputWrite(claudeWrap(path, w, 0));
        for (int row = 0; row < 2; ++row) QCOMPARE(targetsInRow(sc, row), QStringList());
        QVERIFY(make(cwd + QStringLiteral("doc/src/")));
        QVERIFY(make(cwd + QStringLiteral("src/")));
        VtScreen list(5, 40);
        list.inputWrite("doc/\r\nsrc/\r\n");
        QCOMPARE(ScreenLinks::linkAt(list, 0, 1, root(dir)).target, cwd + QStringLiteral("doc/"));
        QCOMPARE(ScreenLinks::linkAt(list, 1, 1, root(dir)).target, cwd + QStringLiteral("src/"));
    }

    void addressBelowAPathAndPathBelowAnAddress() {
        QTemporaryDir dir;
        const QString path = root(dir) + QStringLiteral("/datei.txt");
        QVERIFY(make(path));
        const int cols = int(path.size());
        const QByteArray url = "https://example.com/" + QByteArray(cols - 20, 'a');
        VtScreen above(5, cols);
        above.inputWrite(path.toUtf8() + "\r\033[1Bhttps://example.com/x");
        QCOMPARE(ScreenLinks::linkAt(above, 0, 3).blocked, Blocked::MaybeCut);   // wie bisher
        QCOMPARE(targetsInRow(above, 1), QStringList{QStringLiteral("https://example.com/x")});
        // Eine Adresse wird nie zusammengesetzt, auch nicht, wenn ihr Rest zufällig ein Pfad ist.
        QVERIFY(make(root(dir) + QStringLiteral("/n1/") + QString(cols, QLatin1Char('b'))));
        VtScreen below(5, cols);
        below.inputWrite(url + "\r\033[1Bn1/" + QByteArray(cols - 3, 'b') + "\r\033[1Bbbb");
        QCOMPARE(ScreenLinks::linkAt(below, 0, 3, root(dir)).blocked, Blocked::MaybeCut);
        for (int row = 1; row < 3; ++row) QVERIFY(!ScreenLinks::linkAt(below, row, 1, root(dir)).valid());
        // Auch nicht, wenn der Rest mit einem Trenner beginnt und wie ein absoluter Pfad aussieht.
        const QString rest = root(dir) + QStringLiteral("/n2-") + QString(cols, QLatin1Char('b'));
        QVERIFY(make(rest));
        VtScreen absolute(6, cols);
        absolute.inputWrite(claudeWrap(QString::fromLatin1(url) + rest, cols, 0));
        for (int row = 0; row < 4; ++row) QCOMPARE(targetsInRow(absolute, row), QStringList());
    }

    void declaredHyperlinkIsNeverPartOfAPath() {
        QTemporaryDir dir;
        const QString path = root(dir) + QStringLiteral("/abcdefghijklmnopqrstuvwxyz.txt");
        QVERIFY(make(path));
        const int cols = int(path.size()) - 10;
        VtScreen sc(5, cols);
        sc.inputWrite(path.left(cols).toUtf8() + "\r\033[1B\033]8;;https://example.org/ziel\033\\"
                      + path.mid(cols).toUtf8() + "\033]8;;\033\\");
        QVERIFY(!ScreenLinks::linkAt(sc, 0, 3).valid());
        QCOMPARE(ScreenLinks::linkAt(sc, 1, 3).target, QStringLiteral("https://example.org/ziel"));
    }

    void wordRunningSoftlyIntoAnotherLinkIsNoPath_data() {
        QTest::addColumn<QByteArray>("tail");
        QTest::newRow("Adresse") << QByteArray("x=https://example.com/a");
        QTest::newRow("Hyperlink") << QByteArray("\033]8;;https://example.org/ziel\033\\-fort\033]8;;\033\\");
    }
    void wordRunningSoftlyIntoAnotherLinkIsNoPath() {
        // Zeile 1 bricht das Programm um, Zeile 2 das Terminal: Das Wort geht in Zeile 3 weiter, dort
        // aber als Adresse oder mit einem Ziel des Programms. Den Anfang gibt es, gemeint ist er nicht.
        QFETCH(QByteArray, tail);
        QTemporaryDir dir;
        const QString base = root(dir) + QLatin1Char('/');
        const int cols = int(base.size()) + 4;
        const QString path = base + QString(4 + cols, QLatin1Char('d'));
        QVERIFY(make(path));
        VtScreen sc(6, cols);
        sc.inputWrite(path.left(cols).toUtf8() + "\r\033[1B" + path.mid(cols).toUtf8() + tail + "\r\n");
        QVERIFY(!sc.lineContinuation(1));
        QVERIFY(sc.lineContinuation(2));
        for (int row = 0; row < 2; ++row) QVERIFY(!targetsInRow(sc, row).contains(path));
        QCOMPARE(targetsInRow(sc, 0), QStringList());
        // Gegenprobe: Ohne die Fortsetzung ist derselbe Text der ganze Pfad.
        VtScreen ok(6, cols);
        ok.inputWrite(claudeWrap(path, cols, 0));
        for (int row = 0; row < 2; ++row) QCOMPARE(targetsInRow(ok, row), QStringList{path});
        // Und beginnt der andere Link auf einer eigenen Zeile des Programms, endet der Pfad davor.
        VtScreen apart(6, cols);
        apart.inputWrite(claudeWrap(path, cols, 0) + "\r\033[1B" + tail);
        QVERIFY(!apart.lineContinuation(2));
        for (int row = 0; row < 2; ++row) QCOMPARE(targetsInRow(apart, row), QStringList{path});
    }

    void wrappedNetworkPathIsNeverProbed_data() {
        QTest::addColumn<QByteArray>("head");
        QTest::addColumn<QByteArray>("tail");
        QTest::newRow("UNC") << QByteArray("\\\\server\\freigabe\\ab") << QByteArray("cd\\datei.txt");
        QTest::newRow("Schraegstriche") << QByteArray("//server/freigabe/ab") << QByteArray("cd/datei.txt");
        QTest::newRow("erst zusammengesetzt") << QByteArray("/") << QByteArray("/server/freigabe");
        QTest::newRow("erst zusammengesetzt, Punkte") << QByteArray("/x/..") << QByteArray("//server/freigabe");
        QTest::newRow("Punkte ueber zwei Zeilen") << QByteArray("/x/.") << QByteArray("././/server/freigabe");
        QTest::newRow("Netzpfad darunter") << QByteArray("/tmp") << QByteArray("//server/freigabe");
        QTest::newRow("erst gegen das Arbeitsverzeichnis") << QByteArray("../..") << QByteArray("//server/freigabe");
#ifndef Q_OS_WIN
        // Unter Windows beginnt das Home-Verzeichnis mit einem Laufwerk; `C:/..//x` bleibt lokal.
        const QByteArray up = QByteArray("/..").repeated(QDir::homePath().count(QLatin1Char('/')));
        QTest::newRow("erst nach der Tilde") << QByteArray("~" + up) << QByteArray("//server/freigabe");
#endif
    }
    void wrappedNetworkPathIsNeverProbed() {
        QFETCH(QByteArray, head);
        QFETCH(QByteArray, tail);
        const int cols = 60;                     // zwei Zeilen: Keine andere Grenze greift
        VtScreen sc(5, cols);
        sc.inputWrite(QByteArray(cols - 1 - head.size(), 'x') + ' ' + head + "\r\033[1B" + tail);
        QCOMPARE(lastInk(sc, 0), cols - 1);
        QCOMPARE(firstInk(sc, 2), -1);
        for (int row = 0; row < 2; ++row)
            for (int col = 0; col < cols; ++col) {
                ScreenLinks::PathProbe probe;
                probe.cwd = QStringLiteral("/x/y");
                QVERIFY(!ScreenLinks::pathAcrossRows(sc, row, col, probe).valid());
                QCOMPARE(probe.checks, 0);
                QVERIFY2(probe.known.isEmpty(), "die Sperre greift erst beim Aufloesen");
            }
    }

    void networkWorkingDirectoryIsNeverProbed() {
        bool network = false;
        QVERIFY(LinkDetector::candidatePath(QStringLiteral("a/b"), QStringLiteral("//server/x"), &network).isEmpty());
        QVERIFY(network);
        QVERIFY(LinkDetector::candidatePath(QStringLiteral("//server/x"), QString(), &network).isEmpty());
        QVERIFY(network);
        QVERIFY(LinkDetector::candidatePath(QStringLiteral("wort"), QDir::tempPath(), &network).isEmpty());
        QVERIFY(!network);
        ScreenLinks::PathProbe probe;
        probe.cwd = QStringLiteral("//server/x");
        QVERIFY(probe.resolve(QStringLiteral("a/b")).isEmpty());
        QCOMPARE(probe.checks, 0);
    }

    void hiddenCharactersAndOverlongPathsAreRefused() {
        QTemporaryDir dir;
        const QString plain = root(dir) + QStringLiteral("/abcdefghijkl");
        // U+00AD (weiches Trennzeichen) erreicht den Schirm. Zeichen ohne Breite wie U+202E
        // verschluckt schon das Terminal; an ihnen ließe sich diese Sperre nicht prüfen.
        {
            const QString hidden = plain + QChar(0x00AD) + QStringLiteral("gpj.txt");
            QVERIFY(make(hidden));
            QVERIFY(LinkDetector::hasHiddenCharacter(hidden));
            VtScreen sc(5, int(plain.size()));
            sc.inputWrite(plain.toUtf8() + "\r\033[1B" + hidden.mid(plain.size()).toUtf8());
            for (int row = 0; row < 2; ++row) QCOMPARE(targetsInRow(sc, row), QStringList());
        }
        // Zu lang: `/./././…` nennt etwas, das es gibt, wird aber gar nicht erst geprüft.
        const QString longPath = QStringLiteral("/.").repeated(ScreenLinks::kMaxPathLength / 2 + 1);
        VtScreen wide(5, 800);
        wide.inputWrite(claudeWrap(longPath, 800, 0));
        ScreenLinks::PathProbe probe;
        QVERIFY(!ScreenLinks::pathAcrossRows(wide, 0, 5, probe).valid());
        QCOMPARE(probe.checks, 0);
    }

    void pathOverTooManyRowsIsNoLink() {
        QTemporaryDir dir;
        const QString base = root(dir) + QLatin1Char('/');
        for (const int rows : {ScreenLinks::kMaxPathRows, ScreenLinks::kMaxPathRows + 1}) {
            const int cols = 60;
            QString path = base + QString(120, QLatin1Char('d'));
            if (path.size() % cols == 0) path += QLatin1Char('d');       // Umbruch nicht vor `/`
            path += QLatin1Char('/');
            path += QString(cols * rows - 4 - path.size(), QLatin1Char('e'));
            QVERIFY(make(path));
            VtScreen sc(10, cols);
            sc.inputWrite(claudeWrap(path, cols, 0));
            QVERIFY(firstInk(sc, rows - 1) >= 0);
            QCOMPARE(firstInk(sc, rows), -1);
            QVERIFY(QFileInfo::exists(path));
            QCOMPARE(ScreenLinks::linkAt(sc, 0, 5).valid(), rows == ScreenLinks::kMaxPathRows);
        }
    }

    void aChainOverALimitIsNoLinkOnAnyRow_data() {
        QTest::addColumn<QString>("limit");
        QTest::addColumn<bool>("absolute");
        for (const char *limit : {"Zeilen", "Laenge", "Zeichen"})
            for (const bool absolute : {false, true})
                QTest::addRow("%s, %s", limit, absolute ? "absolut" : "relativ") << QString::fromLatin1(limit) << absolute;
    }
    void aChainOverALimitIsNoLinkOnAnyRow() {
        // Die Zeilen ab der zweiten wären für sich ein vorhandenes Ziel. Gedruckt ist ein anderes,
        // das an einer Grenze scheitert: Dann öffnet KEINE Zeile etwas Zusammengesetztes.
        QFETCH(QString, limit);
        QFETCH(bool, absolute);
        QTemporaryDir dir;
        const int rows = limit == QLatin1String("Zeilen") ? ScreenLinks::kMaxPathRows + 1 : 3;
        const int cols = limit == QLatin1String("Laenge") ? 600 : 60;
        // Ziel der Zeilen ab der zweiten; `./` füllt auf, ohne das Ziel zu ändern.
        QString rest = absolute ? root(dir) + QLatin1Char('/') : QStringLiteral("aa/");
        QVERIFY(make(root(dir) + QStringLiteral("/aa/ende.txt")));
        if (absolute) rest += QStringLiteral("aa/");
        const int fill = limit == QLatin1String("Laenge") ? cols + 100 : cols * (rows - 1) - 20;
        while (rest.size() < fill) rest += QStringLiteral("./");
        rest += QStringLiteral("ende.txt");
        QString first(cols, QLatin1Char('v'));
        first[1] = QLatin1Char('/');
        if (limit == QLatin1String("Zeichen")) first[5] = QChar(0x00AD);
        VtScreen sc(10, cols);
        sc.inputWrite(claudeWrap(first + rest, cols, 0));
        QVERIFY(firstInk(sc, rows - 1) >= 0);
        QCOMPARE(firstInk(sc, rows), -1);
        for (int row = 0; row < rows; ++row)
            for (int col = 0; col < cols; ++col) {
                ScreenLinks::PathProbe probe;
                probe.cwd = root(dir);
                QVERIFY2(!ScreenLinks::pathAcrossRows(sc, row, col, probe).valid(),
                         qPrintable(QStringLiteral("Zeile %1 Spalte %2").arg(row).arg(col)));
                QCOMPARE(probe.checks, 0);
            }
        // Was am Ende jede Zeile nennt: nichts, denn jede reicht an den Rand oder ist nur ein Rest.
        for (int row = 0; row < rows; ++row)
            for (int col = 0; col < cols; ++col) {
                const auto hit = ScreenLinks::linkAt(sc, row, col, root(dir));
                QVERIFY2(!hit.valid(), qPrintable(QStringLiteral("Zeile %1 Spalte %2: %3").arg(row).arg(col).arg(hit.target)));
            }
        // Gegenprobe: Ohne die erste Zeile ist es ein Link.
        VtScreen ok(10, cols);
        ok.inputWrite(claudeWrap(rest, cols, 0));
        ScreenLinks::PathProbe probe;
        probe.cwd = root(dir);
        QVERIFY(ScreenLinks::pathAcrossRows(ok, 1, 1, probe).valid());
    }

    void gapFolderBeforeTheEdgeAndAWordBelow() {
        // Bewusste Lücke 4: Der Ordner endet auf `/`, dahinter ist noch eine Spalte frei, darunter
        // beginnt ein Wort, das es in dem Ordner gibt. Das kann ein neues Wort sein.
        QTemporaryDir dir;
        const QString folder = root(dir) + QStringLiteral("/ordner/");
        QVERIFY(make(folder + QStringLiteral("test")));
        VtScreen sc(5, int(folder.size()) + 1);
        sc.inputWrite(folder.toUtf8() + "\r\033[1Btest folgt");
        for (int row = 0; row < 2; ++row) QCOMPARE(targetsInRow(sc, row), QStringList());
        QCOMPARE(ScreenLinks::linkAt(sc, 0, 3).blocked, Blocked::MaybeCut);
        // Bis in die letzte Spalte geschrieben: umbrochen, wie Claude Code es hinter einem Trenner tut.
        VtScreen full(5, int(folder.size()));
        full.inputWrite(claudeWrap(folder + QStringLiteral("test folgt"), int(folder.size()), 2));
        for (int row = 0; row < 2; ++row)
            QCOMPARE(targetsInRow(full, row), QStringList{folder + QStringLiteral("test")});
        // Mitten im Namen zählt auch die vorletzte Spalte (so bricht Claude Code die Eingabe um).
        const QString half = folder + QStringLiteral("te");
        VtScreen name(5, int(half.size()) + 1);
        name.inputWrite(half.toUtf8() + "\r\033[2C\033[1Bst folgt");
        for (int row = 0; row < 2; ++row)
            QCOMPARE(targetsInRow(name, row), QStringList{folder + QStringLiteral("test")});
    }

    void folderAtTheEdgeAndAWideCharacterBelow() {
        // Hinter dem Trenner ist eine Spalte frei, aber das breite Zeichen passte dort nicht mehr:
        // Der Rand ist voll. Ein schmales an derselben Stelle ist Lücke 4.
        const QString wide = QString::fromUtf8("\xE4\xB8\xAD");               // zwei Spalten
        QTemporaryDir dir;
        const QString folder = root(dir) + QStringLiteral("/ordner/");
        QVERIFY(make(folder + wide + QLatin1Char('x')));
        QVERIFY(make(folder + QStringLiteral("yx")));
        for (const QString &name : {wide + QLatin1Char('x'), QStringLiteral("yx")}) {
            VtScreen sc(5, int(folder.size()) + 1);
            sc.inputWrite(folder.toUtf8() + "\r\033[2C\033[1B" + name.toUtf8() + " folgt");
            const QStringList expected = name.startsWith(wide) ? QStringList{folder + name} : QStringList();
            for (int row = 0; row < 2; ++row) QCOMPARE(targetsInRow(sc, row), expected);
        }
    }

    void gapFolderAtTheEdgeOfATableCell() {
        // Lücke 4 in einer Tabelle: Der Trenner füllt die Zelle bis zum Rand, doch dahinter steht noch
        // das Leerzeichen vor dem Rahmen. Darunter kann ein neues Wort stehen.
        const QByteArray bar = "\xE2\x94\x82";
        QTemporaryDir dir;
        const QString folder = root(dir) + QStringLiteral("/ordner/");
        QVERIFY(make(folder + QStringLiteral("test")));
        const auto cells = [&](const QString &a, const QString &b) {
            const int w = int(a.size());
            return bar + ' ' + a.toUtf8() + ' ' + bar + "\r\n" + bar + ' ' + b.toUtf8().leftJustified(w) + ' ' + bar + "\r\n";
        };
        VtScreen sc(5, int(folder.size()) + 20);
        sc.inputWrite(cells(folder, QStringLiteral("test")));
        for (int row = 0; row < 2; ++row) QCOMPARE(targetsInRow(sc, row), QStringList());
        QCOMPARE(ScreenLinks::linkAt(sc, 0, 5).blocked, Blocked::MaybeCut);
        // Gegenprobe: Mitten im Namen umbrochen ist es ein Link.
        VtScreen name(5, int(folder.size()) + 20);
        name.inputWrite(cells(folder + QStringLiteral("te"), QStringLiteral("st")));
        for (int row = 0; row < 2; ++row) QCOMPARE(targetsInRow(name, row), QStringList{folder + QStringLiteral("test")});
    }

    void gapMissingPathAboveAnExistingOne() {
        // Bewusste Lücke 5: Das Zusammengesetzte gibt es nicht, die untere Zeile für sich schon. Eine
        // Liste zweier Pfade sieht genauso aus. Die untere öffnet ihren eigenen, die obere nichts.
        QTemporaryDir dir;
        const QString cwd = root(dir) + QLatin1Char('/');
        const QString own = cwd + QStringLiteral("quelle/datei.txt");
        QVERIFY(make(own));
        const QString missing = cwd + QStringLiteral("fehlt");
        VtScreen absolute(5, int(missing.size()));
        absolute.inputWrite(claudeWrap(missing, int(missing.size()), 0) + "\r\033[1B" + own.toUtf8());
        QCOMPARE(targetsInRow(absolute, 0), QStringList());
        QCOMPARE(targetsInRow(absolute, 1), QStringList{own});
        VtScreen relative(5, 20);
        relative.inputWrite("fehlt/abcdefghijklmn\r\033[1Bquelle/datei.txt");
        for (int col = 0; col < 20; ++col) QVERIFY(!ScreenLinks::linkAt(relative, 0, col, root(dir)).valid());
        QCOMPARE(ScreenLinks::linkAt(relative, 1, 3, root(dir)).target, own);
    }

    void probesAreFewAndRemembered() {
        QTemporaryDir dir;
        const QString path = root(dir) + QStringLiteral("/abcdefghijklmnopqrstuvwxyz.txt");
        QVERIFY(make(path));
        const int cols = int(path.size()) - 10;
        VtScreen sc(5, cols);
        sc.inputWrite(claudeWrap(path + QStringLiteral(" und Text"), cols, 2));
        ScreenLinks::PathProbe probe;
        for (int col = 0; col < cols; ++col) ScreenLinks::pathAcrossRows(sc, 0, col, probe);
        QCOMPARE(probe.checks, 1);                 // eine für die ganze Zeile
        // Gewöhnlicher Text fragt nie.
        VtScreen prose(5, 20);
        prose.inputWrite("ganz normaler Text a\r\nund noch mehr/Text\r\n");
        ScreenLinks::PathProbe none;
        for (int row = 0; row < 2; ++row)
            for (int col = 0; col < 20; ++col) ScreenLinks::pathAcrossRows(prose, row, col, none);
        QCOMPARE(none.checks, 0);
        // Schlimmster Fall: fünf volle Zeilen, und jeden Abschnitt der Kette gibt es auch für sich.
        const QStringList names{QStringLiteral("a/"), QStringLiteral("b/"), QStringLiteral("c/"),
                                QStringLiteral("d/"), QStringLiteral("e/")};
        for (int from = 0; from < names.size(); ++from)
            QVERIFY(make(root(dir) + QLatin1Char('/') + names.mid(from).join(QString())));
        VtScreen worst(6, 2);
        worst.inputWrite(claudeWrap(names.join(QString()), 2, 0));
        int most = 0;
        for (int row = 0; row < 6; ++row) {
            ScreenLinks::PathProbe one;
            one.cwd = root(dir);
            for (int col = 0; col < 2; ++col) ScreenLinks::pathAcrossRows(worst, row, col, one);
            most = std::max(most, one.checks);
        }
        qInfo() << "schlimmster Fall, Pruefungen je Zeile:" << most;
        QVERIFY(most <= ScreenLinks::kMaxPathRows * (ScreenLinks::kMaxPathRows + 1) / 2);
    }

    // --- Hyperlinks des Programms (OSC 8) -----------------------------------------------------
    // Mit FORCE_HYPERLINK=1 nennt Claude Code das Ziel selbst, auf jeder Zeile dasselbe.

    void claudeFullscreenOsc8OpensTheFullTargetOnEveryLine() {
        VtScreen sc(29, 84);
        sc.inputWrite("\033[?1049h\033[2J\033[1;21H" + bytes(linkwrapcap::kFullscreenOsc8));
        const QString full = probeUrl("A");
        QCOMPARE(lastInk(sc, 0), 83);
        QVERIFY(!sc.lineContinuation(1));
        QVERIFY(everyCellOpens(sc, 0, 20, 83, full, 3));
        QVERIFY(everyCellOpens(sc, 1, firstInk(sc, 1), lastInk(sc, 1), full, 3));
        // Dritte Zeile: Hinter der Adresse geht der Satz weiter, der gehört nicht mehr dazu.
        const int end = firstInk(sc, 2) + int(QStringLiteral("/n026/n027/n028/n029/n030?fall=A&ende=1").size()) - 1;
        QVERIFY(everyCellOpens(sc, 2, firstInk(sc, 2), end, full, 3));
        QVERIFY(!ScreenLinks::linkAt(sc, 2, end + 1).valid());
        const auto hit = ScreenLinks::linkAt(sc, 1, 10);
        QVERIFY(hit.declared);
        QCOMPARE(hit.segments[0], (ScreenLinks::Segment{0, 20, 83}));
        QCOMPARE(hit.segments[1].row, 1);
        QCOMPARE(hit.segments[2].row, 2);
    }

    void claudeClassicOsc8ToolOutput() {
        VtScreen sc(29, 84);
        sc.inputWrite("\033[1;6H" + bytes(linkwrapcap::kClassicOsc8ToolOutput));
        const QString full = probeUrl("D");
        for (int row = 0; row < 3; ++row)
            QVERIFY(everyCellOpens(sc, row, firstInk(sc, row), lastInk(sc, row), full, 3));
    }

    void osc8ArrivesThroughConPty() {
        // ConPTY reicht OSC 8 durch, mit eigener id (`u-…%…`) und ST statt BEL. Die Marken
        // dort sind kein Maßstab, das Ziel kommt vom Programm.
        VtScreen sc(29, 84);
        sc.setReflow(true);
        sc.inputWrite(bytes(linkwrapcap::kConPtyOsc8));
        const QString full = probeUrl("A");
        QVERIFY(everyCellOpens(sc, 19, 20, 83, full, 3));
        QVERIFY(everyCellOpens(sc, 20, firstInk(sc, 20), lastInk(sc, 20), full, 3));
        QVERIFY(everyCellOpens(sc, 21, firstInk(sc, 21), lastInk(sc, 21), full, 3));
    }

    void declaredTargetBeatsTheVisibleText() {
        // Was geöffnet wird, nennt die Pille: das Ziel des Programms, nicht der Text davor.
        VtScreen sc(5, 60);
        sc.inputWrite("\033]8;;https://example.org/ziel\033\\https://example.com/text\033]8;;\033\\ danach\r\n");
        const auto hit = ScreenLinks::linkAt(sc, 0, 5);
        QCOMPARE(hit.target, QStringLiteral("https://example.org/ziel"));
        QVERIFY(hit.declared);
        QCOMPARE(hit.segments, (QList<ScreenLinks::Segment>{{0, 0, 23}}));
        QVERIFY(!ScreenLinks::linkAt(sc, 0, 26).valid());
    }

    void declaredTargetWithoutAUrlAsText() {
        VtScreen sc(5, 60);
        sc.inputWrite("siehe \033]8;id=x;https://example.org/doku\007die Doku\033]8;;\007.\r\n");
        QCOMPARE(ScreenLinks::linkAt(sc, 0, 8).target, QStringLiteral("https://example.org/doku"));
        QVERIFY(!ScreenLinks::linkAt(sc, 0, 5).valid());
        QVERIFY(!ScreenLinks::linkAt(sc, 0, 14).valid());       // der Punkt dahinter
    }

    void refusedDeclaredTargets_data() {
        QTest::addColumn<QByteArray>("uri");
        QTest::addColumn<bool>("file");
        QTest::newRow("javascript") << QByteArray("javascript:alert(1)") << false;
        QTest::newRow("fremdes Schema") << QByteArray("vscode://datei/x") << false;
        QTest::newRow("data") << QByteArray("data:text/html,x") << false;
        QTest::newRow("ohne Schema") << QByteArray("example.com/x") << false;
        QTest::newRow("relativer Pfad") << QByteArray("src/main.cpp") << false;
        QTest::newRow("UNC") << QByteArray("\\\\server\\freigabe\\x") << false;
        QTest::newRow("Leerzeichen") << QByteArray("https://example.com/a b") << false;
        // Eine Datei, die es hier nicht gibt, oder ein gesperrtes Ziel.
        QTest::newRow("file fehlt") << QByteArray("file:///gibt-es-nicht/datei.txt") << true;
        QTest::newRow("file Laufwerk, fehlt") << QByteArray("file:///C:/gibt-es-nicht/datei.exe") << true;
        QTest::newRow("file gross geschrieben, fehlt") << QByteArray("FILE:///gibt-es-nicht/datei.txt") << true;
        QTest::newRow("file ohne Schraegstriche, fehlt") << QByteArray("file:/gibt-es-nicht/datei.txt") << true;
        QTest::newRow("file mit Rechner") << QByteArray("file://server/freigabe/x") << true;
        QTest::newRow("file localhost") << QByteArray("file://localhost/etc/hosts") << true;
        QTest::newRow("file Netzpfad") << QByteArray("file:////server/freigabe/x") << true;
        QTest::newRow("file kodierter Netzpfad") << QByteArray("file:///%2Fserver/freigabe/x") << true;
        QTest::newRow("file Punkt-Segmente") << QByteArray("file:///x/..//server/y") << true;
        // Zeichen, die die Pille anders zeigt, als sie beim Öffnen ankommen.
        QTest::newRow("Richtungsumkehr U+202E") << QByteArray("https://example.com/\xE2\x80\xAEgpj.exe") << false;
        QTest::newRow("Richtungs-Isolat U+2066") << QByteArray("https://example.com/\xE2\x81\xA6x") << false;
        QTest::newRow("Leerzeichen ohne Breite U+200B") << QByteArray("https://example.com/a\xE2\x80\x8B" "b") << false;
        QTest::newRow("weiches Trennzeichen U+00AD") << QByteArray("https://exam\xC2\xADple.com/") << false;
        QTest::newRow("Byte-Reihenfolge-Marke U+FEFF") << QByteArray("https://example.com/\xEF\xBB\xBFx") << false;
        QTest::newRow("Tag-Zeichen U+E0041") << QByteArray("https://example.com/\xF3\xA0\x81\x81x") << false;
        QTest::newRow("Zeilentrenner U+2028") << QByteArray("https://example.com/a\xE2\x80\xA8" "b") << false;
    }

    void refusedDeclaredTargets() {
        // Wird das Ziel eines Programms abgelehnt, öffnet auch der Text an der Stelle nichts:
        // Er ist nicht das Ziel.
        QFETCH(QByteArray, uri);
        QFETCH(bool, file);
        VtScreen sc(5, 60);
        sc.inputWrite("\033]8;;" + uri + "\033\\https://example.com/sichtbar\033]8;;\033\\\r\n");
        QVERIFY(sc.cell(0, 3).link != 0);
        const auto hit = ScreenLinks::linkAt(sc, 0, 3);
        QVERIFY(!hit.valid());
        QCOMPARE(hit.blocked, file ? Blocked::RefusedFile : Blocked::Refused);
        QCOMPARE(hit.refused, QString::fromUtf8(uri));
        QVERIFY(hit.segments.isEmpty());
    }

    // --- Hyperlinks des Programms auf eine Datei ------------------------------------------------

private:
    struct FileTree {
        QTemporaryDir dir;
        QString base, path;         // `path` ist `<base>/bilder/<name>`
        QByteArray uri;
        bool ok = false;
        explicit FileTree(const QString &name = QStringLiteral("bild.png")) {
            base = QFileInfo(dir.path()).canonicalFilePath();
            if (!dir.isValid() || !QDir(base).mkpath(QStringLiteral("bilder"))) return;
            path = base + QStringLiteral("/bilder/") + name;
            QFile f(path);
            ok = f.open(QIODevice::WriteOnly);
            uri = QUrl::fromLocalFile(path).toEncoded();
        }
        QByteArray link(const QByteArray &text, const QByteArray &id = "k") const {
            return "\033]8;id=" + id + ";" + uri + "\033\\" + text + "\033]8;;\033\\";
        }
    };
    enum class Mode { Opens, RevealOnly, Blocked };
    static Mode modeOf(const ScreenLinks::Hit &hit) {
        return !hit.valid() ? Mode::Blocked : hit.revealOnly ? Mode::RevealOnly : Mode::Opens;
    }

private slots:
    void declaredFileOpensOnlyIfTheTextNamesIt() {
        FileTree t;
        QVERIFY(t.ok);
        const QByteArray full = t.path.toUtf8();
        VtScreen sc(8, 300);
        // Je Zeile eine eigene Kennung, sonst wären es die Zeilen EINES Links.
        int id = 0;
        for (const QByteArray &text : {full, QByteArray("bilder/bild.png"), t.uri,
                                       QByteArray("https://example.com/harmlos"),
                                       QByteArray("bilder/anderes.png"), QByteArray("bild.png")})
            sc.inputWrite(t.link(text, QByteArray::number(++id)) + "\r\n");
        for (int row = 0; row < 6; ++row) {
            const auto hit = ScreenLinks::linkAt(sc, row, 3, t.base);
            QVERIFY2(hit.valid(), qPrintable(QString::number(row)));
            QVERIFY(hit.declared);
            QCOMPARE(hit.kind, LinkDetector::Span::FilePath);
            QCOMPARE(hit.target, t.path);              // genannt wird immer das wirkliche Ziel
            QCOMPARE(hit.revealOnly, row > 2);
            QCOMPARE(hit.segments.size(), 1);
        }
        // Der relative Text meint nach einem Wechsel des Arbeitsverzeichnisses eine andere Datei.
        QVERIFY(ScreenLinks::linkAt(sc, 1, 3, t.base + QStringLiteral("/bilder")).revealOnly);
        QVERIFY(ScreenLinks::linkAt(sc, 1, 3).revealOnly);
        // Der bloße Name zählt nur in dem Ordner, in dem die Datei liegt. Im Text bleibt er kein Link.
        QVERIFY(!ScreenLinks::linkAt(sc, 5, 3, t.base + QStringLiteral("/bilder")).revealOnly);
        QVERIFY(ScreenLinks::linkAt(sc, 5, 3).revealOnly);
        VtScreen text(5, 60);
        text.inputWrite("bild.png\r\n");
        QVERIFY(!ScreenLinks::linkAt(text, 0, 3, t.base + QStringLiteral("/bilder")).valid());
        QVERIFY(!ScreenLinks::linkAt(sc, 0, 3).revealOnly);
        // Gibt es die Datei nicht mehr, bleibt nichts zu zeigen.
        QVERIFY(QFile::remove(t.path));
        QCOMPARE(ScreenLinks::linkAt(sc, 0, 3, t.base).blocked, Blocked::RefusedFile);
        QCOMPARE(ScreenLinks::linkAt(sc, 3, 3, t.base).blocked, Blocked::RefusedFile);
    }

    void lockedFileTargetsNeverAskTheDisk_data() {
        QTest::addColumn<QByteArray>("uri");
        for (const char *uri : {"file://server/freigabe/x", "file://localhost/etc/hosts", "file:////server/freigabe/x",
                                "file:///%2Fserver/freigabe/x", "file:///%5C%5Cserver/freigabe/x", "file:///x/..//server/y",
                                "file:///%3F%3F/UNC/server/x", "file://a%2Fb/x", "file:///tmp/a%0Ab", "file:///tmp/%E2%80%AEx"})
            QTest::newRow(uri) << QByteArray(uri);
    }
    void lockedFileTargetsNeverAskTheDisk() {
        QFETCH(QByteArray, uri);
        // Auch dann nicht, wenn der Text dasselbe sagt.
        for (const QByteArray &text : {uri, QByteArray("//server/freigabe/x"), QByteArray("harmlos")}) {
            VtScreen sc(5, 120);
            sc.inputWrite("\033]8;;" + uri + "\033\\" + text + "\033]8;;\033\\\r\n");
            ScreenLinks::PathProbe probe;
            probe.cwd = QDir::tempPath();
            const auto hit = ScreenLinks::hyperlinkAt(sc, 0, 2, probe);
            QCOMPARE(hit.blocked, Blocked::RefusedFile);
            QVERIFY(!hit.valid());
            QCOMPARE(probe.checks, 0);
        }
        // Positivkontrolle: Der Zähler zählt, und eine zweite Frage kostet nichts.
        FileTree t;
        QVERIFY(t.ok);
        VtScreen sc(5, 300);
        sc.inputWrite(t.link(t.path.toUtf8()) + "\r\n");
        ScreenLinks::PathProbe probe;
        QVERIFY(ScreenLinks::hyperlinkAt(sc, 0, 2, probe).valid());
        QVERIFY(ScreenLinks::hyperlinkAt(sc, 0, 5, probe).valid());
        QCOMPARE(probe.checks, 1);
    }

    void wrappedFileLinkIsOneLink() {
        // Vom Programm über drei Zeilen verteilt, einmal genau an einem Leerzeichen.
        FileTree t(QStringLiteral("ein Name mit Platz.png"));
        QVERIFY(t.ok);
        const QByteArray text = "bilder/ein Name mit Platz.png";
        VtScreen sc(8, 40);
        sc.inputWrite("Write(" + t.link(text.left(11)) + "\r\n      " + t.link(text.mid(11, 9)) + "\r\n      "
                      + t.link(text.mid(20)) + ")\r\n");
        for (int row = 0; row < 3; ++row) {
            const auto hit = ScreenLinks::linkAt(sc, row, 7, t.base);
            QCOMPARE(modeOf(hit), Mode::Opens);
            QCOMPARE(hit.target, t.path);
            QCOMPARE(hit.segments.size(), 3);
        }
        // Fehlt ein Stück, ist es ein anderer Text.
        VtScreen cut(8, 40);
        cut.inputWrite("Write(" + t.link(text.left(11)) + "\r\n      " + t.link(text.mid(20)) + ")\r\n");
        QCOMPARE(modeOf(ScreenLinks::linkAt(cut, 0, 7, t.base)), Mode::RevealOnly);
        QCOMPARE(modeOf(ScreenLinks::linkAt(cut, 1, 7, t.base)), Mode::RevealOnly);
        // Vom Terminal umbrochen: dasselbe Ergebnis.
        VtScreen soft(8, 20);
        soft.inputWrite(t.link(text) + "\r\n");
        QCOMPARE(modeOf(ScreenLinks::linkAt(soft, 0, 3, t.base)), Mode::Opens);
        QCOMPARE(modeOf(ScreenLinks::linkAt(soft, 1, 3, t.base)), Mode::Opens);
    }

    void sameTargetOnNeighbouringRowsStaysTwoLinks() {
        // Die Kennung hängt am Ziel. Kopfzeile und Meldung darunter sind zwei Links, jeder für sich ganz.
        FileTree t;
        QVERIFY(t.ok);
        const QByteArray text = "bilder/bild.png";
        VtScreen sc(8, 60);
        sc.inputWrite("Write(" + t.link(text) + ")\r\n  Wrote 2 lines to " + t.link(text) + "\r\n  und "
                      + t.link("das Bild") + " dazu\r\n");
        for (const auto &[row, col] : {std::pair{0, 8}, std::pair{1, 22}}) {
            const auto hit = ScreenLinks::linkAt(sc, row, col, t.base);
            QCOMPARE(modeOf(hit), Mode::Opens);
            QCOMPARE(hit.segments.size(), 1);
            QCOMPARE(hit.segments.first().row, row);
        }
        QCOMPARE(modeOf(ScreenLinks::linkAt(sc, 2, 8, t.base)), Mode::RevealOnly);
    }

    void fileLinkThatRunsOnIsNotComplete() {
        // Über den Zeilenrand hinweg schließt dieselbe Kennung an: Der Text ist dort nicht zu Ende,
        // auch wenn das Stück allein das Ziel nennt.
        FileTree t;
        QVERIFY(t.ok);
        const QByteArray text = "bilder/bild.png";
        for (const QByteArray &rest : {QByteArray(".exe"), QByteArray("weiter"), text}) {
            VtScreen sc(8, 40);
            sc.inputWrite("Datei " + t.link(text) + "\r\n  " + t.link(rest) + "\r\n");
            QCOMPARE(modeOf(ScreenLinks::linkAt(sc, 0, 8, t.base)), Mode::RevealOnly);
            QCOMPARE(modeOf(ScreenLinks::linkAt(sc, 1, 3, t.base)), Mode::RevealOnly);
        }
        // Auch hinter einer Zitat-Marke und in einer Tabellenzelle, neben der noch etwas steht.
        const QByteArray bar = "\xE2\x96\x8E ", box = "\xE2\x94\x82 ";
        const QList<std::pair<QByteArray, QByteArray>> frames = {
            {bar, ""}, {"> ", ""}, {"> > ", ""}, {box, " " + box + "12 KB " + box}, {"| ", " | 12 KB |"}};
        for (const auto &[before, after] : frames) {
            for (const bool more : {true, false}) {
                VtScreen sc(8, 60);
                sc.inputWrite(before + t.link(text) + after + "\r\n" + before
                              + (more ? t.link(".exe") : QByteArray("x")) + "\r\n");
                QCOMPARE(modeOf(ScreenLinks::linkAt(sc, 0, 5, t.base)), more ? Mode::RevealOnly : Mode::Opens);
            }
        }
    }

    void fileLinkWithMoreRowsThanAreReadIsNotComplete() {
        // Die betrachteten Zeilen nennen zusammen genau das Ziel; erst die nächste zeigt, dass es weitergeht.
        FileTree t(QStringLiteral("abcdefghijklmnopqrst.png"));
        QVERIFY(t.ok);
        const QByteArray text = "bilder/abcdefghijklmnopqrst.png";
        const int n = ScreenLinks::kMaxChainRows;
        QByteArrayList down{text.left(text.size() - n)}, up;
        for (qsizetype i = text.size() - n; i < text.size(); ++i) down << text.mid(i, 1);
        for (int i = 0; i < n; ++i) up << text.mid(i, 1);
        up << text.mid(n);
        for (const bool more : {false, true}) {
            const Mode expected = more ? Mode::RevealOnly : Mode::Opens;
            VtScreen below(40, 60), above(40, 60);
            for (const QByteArray &piece : std::as_const(down)) below.inputWrite("  " + t.link(piece) + "\r\n");
            if (more) below.inputWrite("  " + t.link("x") + "\r\n");
            QCOMPARE(modeOf(ScreenLinks::linkAt(below, 0, 2, t.base)), expected);
            if (more) above.inputWrite("  " + t.link("x") + "\r\n");
            for (const QByteArray &piece : std::as_const(up)) above.inputWrite("  " + t.link(piece) + "\r\n");
            QCOMPARE(modeOf(ScreenLinks::linkAt(above, n + (more ? 1 : 0), 2, t.base)), expected);
        }
    }

    void fileLinkWithWordAcrossATerminalWrap() {
        // Das Nachbarwort steht auf der anderen Seite eines Umbruchs des Terminals.
        FileTree t;
        QVERIFY(t.ok);
        for (const bool word : {true, false}) {
            const Mode expected = word ? Mode::RevealOnly : Mode::Opens;
            VtScreen before(5, 20);
            before.inputWrite("1234567890123456789" + QByteArray(word ? "." : " ") + t.link("bilder/bild.png") + "\r\n");
            QCOMPARE(modeOf(ScreenLinks::linkAt(before, 1, 2, t.base)), expected);
            // Ein breites Zeichen passt nicht mehr in die letzte Spalte; die bleibt leer.
            VtScreen after(5, 17);
            after.inputWrite("(" + t.link("bilder/bild.png") + (word ? "\xE6\x97\xA5" : ") x") + "\r\n");
            QCOMPARE(modeOf(ScreenLinks::linkAt(after, 0, 2, t.base)), expected);
        }
        FileTree wide(QStringLiteral("\u65E5.png"));
        QVERIFY(wide.ok);
        for (const bool word : {true, false}) {
            VtScreen sc(5, 10);
            sc.inputWrite("12345678" + QByteArray(word ? "." : " ") + wide.link("\xE6\x97\xA5.png") + "\r\n");
            QCOMPARE(modeOf(ScreenLinks::linkAt(sc, 1, 0, wide.base + QStringLiteral("/bilder"))),
                     word ? Mode::RevealOnly : Mode::Opens);
        }
    }

    // Trägt in der Nachbarzeile auch eine andere Tabellenzelle denselben Link, zählt das Stück der eigenen Spalte.
    void fileLinkGoesOnInItsOwnColumn() {
        FileTree t;
        QVERIFY(t.ok);
        const QByteArray bar = "\xE2\x94\x82";
        for (const bool more : {true, false}) {
            VtScreen sc(4, 60);
            sc.inputWrite(bar + " a               " + bar + " " + t.link("bilder/bild.png") + " " + bar + "\r\n"
                          + bar + " Text " + t.link("das Bild") + "   " + bar + " " + (more ? t.link(".exe") : QByteArray("x")) + " " + bar);
            QCOMPARE(modeOf(ScreenLinks::linkAt(sc, 0, 21, t.base)), more ? Mode::RevealOnly : Mode::Opens);
        }
        VtScreen sc(4, 60);                 // dasselbe nach oben
        sc.inputWrite(bar + " " + t.link("x/") + " " + bar + " " + t.link("Bild") + " Text " + bar + "\r\n"
                      + bar + " " + t.link("bilder/bild.png") + " " + bar + " a " + bar);
        QCOMPARE(modeOf(ScreenLinks::linkAt(sc, 1, 4, t.base)), Mode::RevealOnly);
    }

    void fileLinkWhoseStartLeftTheHistory() {
        FileTree t;
        QVERIFY(t.ok);
        for (const bool wrapped : {true, false}) {
            VtScreen sc(4, 20);
            sc.inputWrite(t.link(QByteArray(20, 'x') + (wrapped ? "" : "\r\n") + "bilder/bild.png") + "\r\n");
            for (int i = 0; sc.scrollbackDropped() < 1 && i < 20000; ++i)
                sc.inputWrite("z\r\n");
            QCOMPARE(sc.scrollbackDropped(), 1);
            QCOMPARE(modeOf(ScreenLinks::linkAt(sc, 0, 2, t.base)), wrapped ? Mode::RevealOnly : Mode::Opens);
        }
    }

    void fileLinkInsideAWordIsNotComplete_data() {
        QTest::addColumn<QByteArray>("before");
        QTest::addColumn<QByteArray>("after");
        QTest::addColumn<bool>("opens");
        QTest::newRow("frei") << QByteArray("x ") << QByteArray(" y") << true;
        QTest::newRow("Klammern") << QByteArray("Write(") << QByteArray(")") << true;
        QTest::newRow("eckige Klammern") << QByteArray("[") << QByteArray("]") << true;
        QTest::newRow("Anfuehrung") << QByteArray("\"") << QByteArray("\"") << true;
        QTest::newRow("Satzende") << QByteArray("x ") << QByteArray("." ) << true;
        QTest::newRow("Klammer und Komma") << QByteArray("(") << QByteArray("), y") << true;
        QTest::newRow("Rahmen") << QByteArray("\xE2\x94\x82") << QByteArray("\xE2\x94\x82") << true;
        QTest::newRow("Endung dahinter") << QByteArray("x ") << QByteArray(".exe") << false;
        QTest::newRow("Ordner dahinter") << QByteArray("x ") << QByteArray("/y") << false;
        QTest::newRow("Zeilennummer dahinter") << QByteArray("x ") << QByteArray(":12") << false;
        QTest::newRow("Wort nach der Klammer") << QByteArray("(") << QByteArray(")y") << false;
        QTest::newRow("Punkt davor") << QByteArray("x .") << QByteArray(" y") << false;
        QTest::newRow("Tilde davor") << QByteArray("~") << QByteArray(" y") << false;
        QTest::newRow("Wort davor") << QByteArray("x/y") << QByteArray(" y") << false;
        QTest::newRow("Doppelpunkt davor") << QByteArray("x:") << QByteArray(" y") << false;
    }
    void fileLinkInsideAWordIsNotComplete() {
        QFETCH(QByteArray, before);
        QFETCH(QByteArray, after);
        QFETCH(bool, opens);
        FileTree t;
        QVERIFY(t.ok);
        VtScreen sc(5, 80);
        sc.inputWrite(before + t.link("bilder/bild.png") + after + "\r\n");
        const int col = static_cast<int>(QString::fromUtf8(before).size()) + 2;
        QCOMPARE(modeOf(ScreenLinks::linkAt(sc, 0, col, t.base)), opens ? Mode::Opens : Mode::RevealOnly);
        // Dasselbe Wort über einen Umbruch des Terminals hinweg: Der Link endet in der letzten Spalte.
        const int width = static_cast<int>(QString::fromUtf8(before).size()) + 15;
        VtScreen edge(5, width);
        edge.inputWrite(before + t.link("bilder/bild.png") + after + "\r\n");
        QCOMPARE(modeOf(ScreenLinks::linkAt(edge, 0, col, t.base)), opens ? Mode::Opens : Mode::RevealOnly);
    }

    void fileLinkWithHiddenCharacterInTheText() {
        FileTree t;
        QVERIFY(t.ok);
        for (const char *text : {"bilder/bild\xE2\x80\x8B.png", "bilder/\xE2\x80\xAE" "bild.png"}) {
            VtScreen sc(5, 80);
            sc.inputWrite(t.link(text) + "\r\n");
            QCOMPARE(modeOf(ScreenLinks::linkAt(sc, 0, 3, t.base)), Mode::RevealOnly);
        }
    }

    void claudeFileLinksFromACapture() {
#ifdef Q_OS_WIN
        QSKIP("Der Mitschnitt nennt Pfade ohne Laufwerk.");
#endif
        VtScreen sc(40, 60);
        sc.inputWrite(QByteArray(filelinkcap::kClaudeFileLinks,
                                 static_cast<qsizetype>(filelinkcap::kClaudeFileLinksSize)));
        // Die Dateien des Mitschnitts gibt es hier nicht; die Antwort der Platte ist vorgegeben.
        const QString base = QStringLiteral("/private/tmp/osc8-demo/projekt");
        const QStringList files = {
            base + QStringLiteral("/bilder/notiz mit Ümlaut #1.md"),
            base + QStringLiteral("/bilder/ein-sehr-langer-dateiname-der-ueber-den-rand-der-zeile-hinausgeht-und-umbrochen-wird.md"),
            base + QStringLiteral("/bilder/bild.png")};
        ScreenLinks::PathProbe probe;
        probe.cwd = base;
        for (const QString &f : files) probe.known.insert(QChar(QChar::Null) + f, f);
        QHash<QString, QList<int>> rowsOf;      // Ziel -> Zeilen, auf denen es öffnet
        QStringList shown;
        for (int row = 0; row < 40; ++row) {
            for (int col = 0; col < 60; ++col) {
                if (!sc.cell(row, col).link) continue;
                const auto hit = ScreenLinks::hyperlinkAt(sc, row, col, probe);
                QVERIFY2(hit.valid(), qPrintable(hit.refused));
                QVERIFY(files.contains(hit.target));
                const auto here = std::find_if(hit.segments.cbegin(), hit.segments.cend(), [&](const auto &s) {
                    return s.row == row && col >= s.c0 && col <= s.c1;
                });
                QVERIFY(here != hit.segments.cend());
                if (!hit.revealOnly) {
                    if (!rowsOf[hit.target].contains(row)) rowsOf[hit.target] << row;
                } else if (col == here->c0) {
                    QString text;
                    for (int c = here->c0; c <= here->c1; ++c) text += sc.cell(row, c).text;
                    shown << text;
                }
            }
        }
        QCOMPARE(rowsOf.value(files[0]).size(), 4);     // Kopf und Meldung, je zwei Zeilen
        QCOMPARE(rowsOf.value(files[1]).size(), 6);     // je drei
        QCOMPARE(rowsOf.value(files[2]).size(), 1);
        QCOMPARE(shown, (QStringList{QStringLiteral("das Bild"), QStringLiteral("Adresse")}));
        QCOMPARE(probe.checks, 0);
    }

    void declaredTargetRejectsWhatThePillCannotShow() {
        // Direkt an der Prüfung, ohne Terminal davor: Sie darf sich nicht darauf verlassen, was
        // ein Parser durchreicht.
        const QString base = QStringLiteral("https://example.com/a");
        QCOMPARE(LinkDetector::declaredTarget(base), base);
        for (const char32_t cp : {char32_t(0x1B), char32_t(0x7F), char32_t(0x85), char32_t(0x9C),
                                  char32_t(0xAD), char32_t(0x200D), char32_t(0x202A), char32_t(0x202E),
                                  char32_t(0x2069), char32_t(0x2029), char32_t(0xFEFF),
                                  char32_t(0xE0001), char32_t(0xE007F)}) {
            // Nicht über QString::fromUcs4: Das liest ein führendes U+FEFF als Marke und entfernt es.
            const QString uri = base + QStringView(QChar::fromUcs4(cp)).toString() + QStringLiteral("b");
            QCOMPARE(uri.size(), base.size() + (cp > 0xFFFF ? 2 : 1) + 1);
            QVERIFY2(LinkDetector::declaredTarget(uri).isEmpty(),
                     qPrintable(QStringLiteral("U+%1").arg(uint(cp), 4, 16, QLatin1Char('0'))));
        }
        // Eine halbe Ersatzzeichen-Folge ist kein Zeichen, gleich an welcher Stelle.
        QVERIFY(LinkDetector::declaredTarget(base + QChar(0xD83D)).isEmpty());
        QVERIFY(LinkDetector::declaredTarget(base + QChar(0xDE00) + QStringLiteral("b")).isEmpty());
        // Gegenprobe: Buchstaben und Bildzeichen bleiben erlaubt, auch jenseits von U+FFFF.
        for (const QString &ok : {QString::fromUtf8("https://example.com/gr\xC3\xBC\xC3\x9F" "e"),
                                  QString::fromUtf8("https://example.com/\xF0\x9F\x98\x80"),
                                  QString::fromUtf8("https://example.com/\xE6\x97\xA5\xE6\x9C\xAC")})
            QCOMPARE(LinkDetector::declaredTarget(ok), ok);
    }

    void allowedDeclaredTargets() {
        for (const QByteArray &uri : {QByteArray("https://example.com/x?a=1&b=2#teil"),
                                      QByteArray("http://example.com/"), QByteArray("mailto:jemand@example.com"),
                                      QByteArray("ftp://example.com/datei"),
                                      // Buchstaben und Bildzeichen jenseits von ASCII sind keine
                                      // Formatzeichen, auch nicht jenseits von U+FFFF.
                                      QByteArray("https://example.com/gr\xC3\xBC\xC3\x9F" "e"),
                                      QByteArray("https://example.com/\xF0\x9F\x98\x80")}) {
            VtScreen sc(5, 60);
            sc.inputWrite("\033]8;;" + uri + "\033\\Text\033]8;;\033\\\r\n");
            QCOMPARE(ScreenLinks::linkAt(sc, 0, 1).target, QString::fromUtf8(uri));
        }
    }

    void networkPathAcrossAWrapIsNoLink() {
        // Netzpfade bleiben gesperrt, gleich wie sie auf den Schirm kommen: weich umbrochen,
        // hart umbrochen oder als Hyperlink des Programms.
        VtScreen soft(5, 20);
        soft.inputWrite("\\\\server\\freigabe\\ordner\\datei.txt\r\n");
        QVERIFY(soft.lineContinuation(1));
        VtScreen url(5, 20);
        url.inputWrite("file://server/freigabe/ordner/datei.txt\r\n");
        VtScreen hard(5, 20);
        hard.inputWrite("file://server/freiga\r\nbe/ordner/datei.txt\r\n");
        for (const VtScreen *sc : {&soft, &url, &hard})
            for (int row = 0; row < 2; ++row) QCOMPARE(targetsInRow(*sc, row), QStringList());
    }

    void sameIdOnTwoLinesIsOneLink() {
        VtScreen sc(5, 30);
        sc.inputWrite("\033]8;id=a;https://example.com/eins\033\\erste Zeile\033]8;;\033\\\r\n"
                      "  \033]8;id=a;https://example.com/eins\033\\zweite\033]8;;\033\\ und \033]8;id=b;https://example.com/zwei\033\\andere\033]8;;\033\\\r\n");
        const auto hit = ScreenLinks::linkAt(sc, 1, 3);
        QCOMPARE(hit.target, QStringLiteral("https://example.com/eins"));
        QCOMPARE(hit.segments, (QList<ScreenLinks::Segment>{{0, 0, 10}, {1, 2, 7}}));
        const auto other = ScreenLinks::linkAt(sc, 1, 14);
        QCOMPARE(other.target, QStringLiteral("https://example.com/zwei"));
        QCOMPARE(other.segments.size(), 1);
    }

    void hyperlinkOnAWideCharacter() {
        VtScreen sc(5, 30);
        sc.inputWrite("\033]8;;https://example.com/w\033\\\xE4\xB8\xAD\xE6\x96\x87\033]8;;\033\\x\r\n");
        for (int col = 0; col < 4; ++col)                 // beide Hälften beider Zeichen
            QCOMPARE(ScreenLinks::linkAt(sc, 0, col).target, QStringLiteral("https://example.com/w"));
        QVERIFY(!ScreenLinks::linkAt(sc, 0, 4).valid());
    }

    void hyperlinkInTheScrollback() {
        VtScreen sc(3, 30);
        sc.inputWrite("\033]8;;https://example.com/alt\033\\oben\033]8;;\033\\\r\n1\r\n2\r\n3\r\n4\r\n");
        QVERIFY(sc.scrollbackCount() >= 2);
        QCOMPARE(ScreenLinks::linkAt(sc, 0, 1).target, QStringLiteral("https://example.com/alt"));
    }

    void droppedHyperlinkFallsBackToTheText() {
        // Ist die Tabelle voll, fällt der älteste Eintrag heraus. Seine Zellen sind dann Text
        // wie jeder andere: Eine Adresse darin wird erkannt, ein beliebiges Wort nicht.
        VtScreen sc(5, 60);
        sc.inputWrite("\033]8;;https://example.org/ziel\033\\Wort\033]8;;\033\\ "
                      "\033]8;;https://example.org/zwei\033\\https://example.com/text\033]8;;\033\\\r\n");
        QCOMPARE(ScreenLinks::linkAt(sc, 0, 1).target, QStringLiteral("https://example.org/ziel"));
        for (int i = 0; i < VtScreen::kMaxHyperlinks; ++i)
            sc.inputWrite("\033]8;;https://example.net/" + QByteArray::number(i) + "\033\\\033]8;;\033\\");
        QVERIFY(sc.hyperlink(sc.cell(0, 1).link).isEmpty());
        QVERIFY(!ScreenLinks::linkAt(sc, 0, 1).valid());
        QCOMPARE(ScreenLinks::linkAt(sc, 0, 8).target, QStringLiteral("https://example.com/text"));
    }

    // --- Ränder des Erkennens -----------------------------------------------------------------
    void boxCharactersEndALink() {
        VtScreen sc(5, 60);
        sc.inputWrite("\xE2\x94\x82https://example.com/x\xE2\x94\x82\r\n");   // │…│
        QCOMPARE(ScreenLinks::linkAt(sc, 0, 5).target, QStringLiteral("https://example.com/x"));
    }

    void relativePathNeedsAKnownWorkingDirectory() {
        // Ohne Arbeitsverzeichnis darf kein relativer Pfad gegen das Verzeichnis von QTmux selbst
        // aufgelöst werden: Das träfe eine fremde Datei.
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("unter")));
        QFile f(dir.filePath(QStringLiteral("unter/datei.txt")));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();
        const QString saved = QDir::currentPath();
        QVERIFY(QDir::setCurrent(dir.path()));

        VtScreen sc(5, 60);
        sc.inputWrite("unter/datei.txt\r\n");
        QVERIFY(!ScreenLinks::linkAt(sc, 0, 2).valid());
        const auto hit = ScreenLinks::linkAt(sc, 0, 2, dir.path());
        QVERIFY(QDir::setCurrent(saved));
        QVERIFY(hit.valid());
        QCOMPARE(hit.kind, LinkDetector::Span::FilePath);
        QVERIFY(hit.target.endsWith(QStringLiteral("unter/datei.txt")));
    }

    void outOfRangeRowsAreSafe() {
        VtScreen sc(5, 20);
        QCOMPARE(ScreenLinks::logicalLine(sc, -1).firstRow, -1);
        QCOMPARE(ScreenLinks::logicalLine(sc, 100).firstRow, -1);
        QVERIFY(!ScreenLinks::linkAt(sc, 100, 0).valid());
    }
};

QTEST_GUILESS_MAIN(TestScreenLinks)
#include "tst_screenlinks.moc"
