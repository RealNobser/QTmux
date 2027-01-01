// QTMUX-130: Der wiederhergestellte Scrollback darf erst eingespielt werden, wenn das
// Pane vermessen ist.
//
// 🔑 Worum es geht: `VtScreen::serializeAnsi` schreibt weiche Umbrueche bewusst OHNE
// CRLF, damit das Terminal beim Einspielen selbst auf die aktuelle Breite umbricht.
// Beim Restore steht die Session aber noch auf den Startwerten 80x24 — die echte Breite
// kommt erst ueber `TerminalItem::applyPendingResize` (Layout + 60 ms Entprellung,
// QTMUX-86). Frueher wurde der Dump sofort eingespielt: umbrochen bei 80, und
// `vterm_set_size` reflowt den Scrollback nicht mehr — der falsche Umbruch war
// eingefroren und wurde beim naechsten Beenden erneut gespeichert.
//
// 🔑 `oldOrderWouldWrapAt80` ist der Gegentest zum Messmittel: Er zeigt, dass derselbe
// Dump in einem 80-Spalten-Screen nachweislich zerhackt wird. Ohne ihn koennte der
// Haupttest gruen sein, weil die Pruefung gar nichts unterscheidet.

#include <QtTest>

#include "HistoryDump.h"
#include "ITerminalBackend.h"
#include "ScreenLinks.h"
#include "Session.h"
#include "VtScreen.h"

using namespace qtmux;

// Backend-Attrappe: liefert Bytes genau dann, wenn der Test es will. Ein echtes PTY
// taugt hier nicht — geprueft wird die REIHENFOLGE zwischen Verlauf und Ausgabe, und
// die haengt an einem Prozessstart sonst vom Zufall ab.
class FakeBackend : public ITerminalBackend {
    Q_OBJECT
public:
    bool start(int cols, int rows) override {
        startCols = cols; startRows = rows;
        setState(BackendState::Running);
        return true;
    }
    void write(const QByteArray &) override {}
    void resize(int cols, int rows) override { resizeCols = cols; resizeRows = rows; }
    void terminate() override { setState(BackendState::Closed); }

    void feed(const QByteArray &data) { emit dataReceived(data); }

    int startCols = -1, startRows = -1;
    int resizeCols = -1, resizeRows = -1;
};

class TestRestoreHistory : public QObject {
    Q_OBJECT
private slots:
    void oldOrderWouldWrapAt80();
    void historyWrapsAtMeasuredWidth();
    void backendOutputStaysBelowRestoredHistory();
    void identicalSizeAlsoReleasesHistory();
    void historyArrivesEvenWithoutResize();
    void safetyNetUsesLastKnownWidth();
    void measuredWidthBeatsTheOneInTheFile();
    void headerMeasurementAndLimitsTogether();
    void pendingHistoryIsReportedUntilFlushed();
    void headerRoundTrip();
    void headerlessDumpStaysValid();
    void restoredMarkerAppearsAfterHistory();
    void restoredMarkerWithoutHistory();
    void freshSessionHasNoMarker();
    void restoredMarkerDoesNotAccumulate();
    void agentNoteSaysResuming();
    void agentNoteSaysFreshAndIsFiltered();
    void sessionNumbersOfAnEarlierRunAreNoLinks();

private:
    static QString rowText(const VtScreen &vt, int row);
    static QByteArray dumpWithLongLine(const QString &line);
};

QString TestRestoreHistory::rowText(const VtScreen &vt, int row) {
    QString s;
    for (int c = 0; c < vt.cols(); ++c) {
        const QString t = vt.cell(row, c).text;
        s += t.isEmpty() ? QStringLiteral(" ") : t;
    }
    while (s.endsWith(QLatin1Char(' '))) s.chop(1);
    return s;
}

// Erzeugt einen Dump so, wie ihn ein breites Fenster beim Beenden schreiben wuerde:
// eine Zeile, die breiter als 80 Spalten ist, aber in ihren Screen passte.
QByteArray TestRestoreHistory::dumpWithLongLine(const QString &line) {
    VtScreen wide(24, 120);
    wide.inputWrite(line.toUtf8() + "\r\n");
    return wide.serializeAnsi();
}

// Gegentest zum Messmittel: derselbe Dump in einem 80-Spalten-Screen wird zerhackt.
// Faellt dieser Test nicht, prueft der Haupttest unten nichts.
void TestRestoreHistory::oldOrderWouldWrapAt80() {
    const QString line(100, QLatin1Char('X'));
    const QByteArray dump = dumpWithLongLine(line);

    VtScreen narrow(24, 80);
    narrow.inputWrite(dump);

    QCOMPARE(rowText(narrow, 0).size(), 80);          // hart am alten Rand umbrochen
    QCOMPARE(rowText(narrow, 1).size(), 20);          // Rest in der Folgezeile
    QVERIFY(rowText(narrow, 0) != line);
}

// Kern: Der Verlauf wird auf die GEMESSENE Breite umbrochen, nicht auf die Startbreite.
void TestRestoreHistory::historyWrapsAtMeasuredWidth() {
    const QString line(100, QLatin1Char('X'));
    const QByteArray dump = dumpWithLongLine(line);

    Session sess;
    auto *fake = new FakeBackend;
    sess.attachBackend(fake, Session::Type::Shell, 80, 24);
    sess.setPendingHistory(dump);

    // Vor der Vermessung darf nichts im Screen stehen — sonst waere der Umbruch schon
    // gefallen und kein spaeteres resize koennte ihn noch heilen.
    QVERIFY(rowText(*sess.screen(), 0).isEmpty());

    sess.resize(120, 30);

    QCOMPARE(rowText(*sess.screen(), 0), line);       // vollstaendig in EINER Zeile
    QVERIFY(rowText(*sess.screen(), 1).isEmpty());
}

// Die zurueckgehaltene Backend-Ausgabe landet UNTER dem Verlauf, nicht darueber.
void TestRestoreHistory::backendOutputStaysBelowRestoredHistory() {
    const QString line(100, QLatin1Char('X'));
    const QByteArray dump = dumpWithLongLine(line);

    Session sess;
    auto *fake = new FakeBackend;
    sess.attachBackend(fake, Session::Type::Shell, 80, 24);
    sess.setPendingHistory(dump);

    // Die frische Shell meldet sich, bevor das Layout steht — der Normalfall.
    fake->feed(QByteArrayLiteral("PROMPT_MARKER\r\n"));
    QVERIFY(rowText(*sess.screen(), 0).isEmpty());    // noch zurueckgehalten

    sess.resize(120, 30);

    QCOMPARE(rowText(*sess.screen(), 0), line);
    QCOMPARE(rowText(*sess.screen(), 1), QStringLiteral("PROMPT_MARKER"));
}

// Trifft das Pane zufaellig genau die Startwerte 80x24, ist das trotzdem die erste
// gemessene Groesse — der Verlauf darf dort nicht haengenbleiben.
void TestRestoreHistory::identicalSizeAlsoReleasesHistory() {
    const QString line = QStringLiteral("KURZ_GENUG");
    const QByteArray dump = dumpWithLongLine(line);

    Session sess;
    auto *fake = new FakeBackend;
    sess.attachBackend(fake, Session::Type::Shell, 80, 24);
    sess.setPendingHistory(dump);
    QVERIFY(sess.hasPendingHistory());

    sess.resize(80, 24);                              // gleiche Groesse, echte Messung

    QVERIFY(!sess.hasPendingHistory());
    QCOMPARE(rowText(*sess.screen(), 0), line);
}

// Sicherheitsnetz: Kommt nie ein resize (headless, nie sichtbares Fenster), erscheint
// der Verlauf trotzdem — lieber ein 80-Spalten-Umbruch als eine leere Session.
void TestRestoreHistory::historyArrivesEvenWithoutResize() {
    const QString line = QStringLiteral("OHNE_RESIZE");
    const QByteArray dump = dumpWithLongLine(line);

    Session sess;
    auto *fake = new FakeBackend;
    sess.attachBackend(fake, Session::Type::Shell, 80, 24);
    sess.setPendingHistory(dump);

    QTRY_VERIFY_WITH_TIMEOUT(!sess.hasPendingHistory(), 5000);
    QCOMPARE(rowText(*sess.screen(), 0), line);
}

// Greift das Sicherheitsnetz (Fenster seit dem Neustart nie sichtbar, also nie
// vermessen), zaehlt die zuletzt bekannte Breite — NICHT der geratene Startwert 80.
// Ohne diese Regel traefe der Fehler weiterhin jedes nicht-aktive Fenster.
void TestRestoreHistory::safetyNetUsesLastKnownWidth() {
    const QString line(100, QLatin1Char('X'));
    const QByteArray dump = dumpWithLongLine(line);

    Session sess;
    auto *fake = new FakeBackend;
    sess.attachBackend(fake, Session::Type::Shell, 80, 24);
    sess.setPendingHistory(dump, 120);                // Breite aus der Dump-Kopfzeile

    QTRY_VERIFY_WITH_TIMEOUT(!sess.hasPendingHistory(), 5000);

    QCOMPARE(rowText(*sess.screen(), 0), line);       // ungebrochen, obwohl nie vermessen
    QCOMPARE(sess.cols(), 120);                       // Session meldet die uebernommene Breite
    QCOMPARE(fake->resizeCols, 120);                  // und das Backend weiss davon
}

// Die Breite aus der Datei gilt nur, solange nichts gemessen ist. Danach richten sich Sitzung, Programm und Bildschirm nach dem
// Fenster, auch wenn der Verlauf aus einem schmaleren oder breiteren stammt.
void TestRestoreHistory::measuredWidthBeatsTheOneInTheFile() {
    const QString line(100, QLatin1Char('X'));
    for (const int inFile : {110, 200}) {
        Session sess;
        auto *fake = new FakeBackend;
        sess.attachBackend(fake, Session::Type::Shell, 80, 24);
        sess.setPendingHistory(dumpWithLongLine(line), inFile);

        sess.resize(140, 30);

        QVERIFY(!sess.hasPendingHistory());
        QCOMPARE(sess.cols(), 140);
        QCOMPARE(fake->resizeCols, 140);
        QCOMPARE(sess.screen()->cols(), 140);
        QCOMPARE(rowText(*sess.screen(), 0), line);
    }
}

// Vom Dateikopf bis zum Bildschirm: Der Kopf gilt nur, wenn seine Breite eine ist und das Fenster nie gemessen wurde.
void TestRestoreHistory::headerMeasurementAndLimitsTogether() {
    const QString line(100, QLatin1Char('X'));
    struct Case { int inFile; int measured; int expected; };
    for (const Case c : {Case{kMaxCols + 1, 0, 80}, Case{kMaxCols + 1, 140, 140}, Case{120, 0, 120}, Case{120, 140, 140}, Case{120, kMaxCols + 1, kMaxCols}}) {
        QByteArray file = QByteArray(historydump::kHeaderPrefix) + QByteArray::number(c.inFile) + '\n' + dumpWithLongLine(line);
        const int fromHeader = historydump::takeHeader(file);
        QCOMPARE(fromHeader, c.inFile > kMaxCols ? 0 : c.inFile);
        Session sess;
        auto *fake = new FakeBackend;
        sess.attachBackend(fake, Session::Type::Shell, 80, 24);
        sess.setPendingHistory(file, fromHeader);
        if (c.measured) sess.resize(c.measured, 24);
        QTRY_VERIFY_WITH_TIMEOUT(!sess.hasPendingHistory(), 5000);
        QCOMPARE(sess.cols(), c.expected);
        QCOMPARE(sess.screen()->cols(), c.expected);
        if (c.expected != 80) QCOMPARE(fake->resizeCols, c.expected);
        QCOMPARE(rowText(*sess.screen(), 0), line.left(c.expected));
    }
}

// ⚠️ Waehrend der Verlauf aussteht, ist der Bildschirm leer. Wer in diesem Zustand
// speichert, ersetzt den Dump auf der Platte durch nichts — `SessionModel` fragt darum
// `hasPendingHistory()` ab, und diese Auskunft muss stimmen.
void TestRestoreHistory::pendingHistoryIsReportedUntilFlushed() {
    Session sess;
    auto *fake = new FakeBackend;
    sess.attachBackend(fake, Session::Type::Shell, 80, 24);
    QVERIFY(!sess.hasPendingHistory());               // ohne Restore nichts ausstehend

    sess.setPendingHistory(dumpWithLongLine(QStringLiteral("EGAL")));
    QVERIFY(sess.hasPendingHistory());
    QVERIFY(sess.screen()->serializeAnsi().isEmpty());  // genau der gefaehrliche Zustand

    sess.resize(120, 30);
    QVERIFY(!sess.hasPendingHistory());
    QVERIFY(!sess.screen()->serializeAnsi().isEmpty());

    // Ein leerer Dump aendert nichts (kein Zustand, der spaeter freigegeben werden muss).
    sess.setPendingHistory(QByteArray());
    QVERIFY(!sess.hasPendingHistory());
}

// Kopfzeile der Dump-Datei: schreiben und wieder abtrennen, ohne den Strom zu beruehren.
void TestRestoreHistory::headerRoundTrip() {
    const QByteArray dump = dumpWithLongLine(QStringLiteral("INHALT"));
    QByteArray datei = historydump::header(110) + dump;

    QCOMPARE(historydump::takeHeader(datei), 110);
    QCOMPARE(datei, dump);                            // exakt der urspruengliche Strom

    // Unbekannte Breite wird nicht als Zahl behauptet.
    QVERIFY(historydump::header(0).isEmpty());
    QVERIFY(historydump::header(-1).isEmpty());
    // Eine Breite, die kein Fenster hat, gilt als unbekannt; der Inhalt bleibt.
    for (const char *cols : {"4097", "0", "x"}) {
        QByteArray falsch = QByteArray(historydump::kHeaderPrefix) + cols + "\nInhalt";
        QCOMPARE(historydump::takeHeader(falsch), 0);
        QCOMPARE(falsch, QByteArray("Inhalt"));
    }
    QByteArray breit = historydump::header(4096) + "Inhalt";
    QCOMPARE(historydump::takeHeader(breit), 4096);
}

// ⚠️ Dumps aus einer aelteren Fassung haben keine Kopfzeile. Sie muessen unveraendert
// gueltig bleiben — ein Pflicht-Header haette jeden vorhandenen Verlauf entwertet.
void TestRestoreHistory::headerlessDumpStaysValid() {
    QByteArray alt = dumpWithLongLine(QStringLiteral("ALTBESTAND"));
    const QByteArray unveraendert = alt;

    QCOMPARE(historydump::takeHeader(alt), 0);        // keine Breite bekannt
    QCOMPARE(alt, unveraendert);                      // und nichts abgeschnitten

    // Halb geschriebene Datei (Kopfzeile ohne Zeilenumbruch): nichts wegwerfen.
    QByteArray abgeschnitten(historydump::kHeaderPrefix);
    abgeschnitten += "110";
    const QByteArray vorher = abgeschnitten;
    QCOMPARE(historydump::takeHeader(abgeschnitten), 0);
    QCOMPARE(abgeschnitten, vorher);
}

// Ehrlichkeits-Marker: Der wiederhergestellte Verlauf sieht ohne ihn vollstaendig
// lebendig aus, obwohl der Prozess dahinter tot ist (am Neustart gemessen: eine
// "PROZESS_LEBT"-Zeile im Verlauf, nichts lief mehr). Der Marker steht NACH dem
// Schnappschuss und VOR der ersten frischen Backend-Ausgabe.
void TestRestoreHistory::restoredMarkerAppearsAfterHistory() {
    const QString line(100, QLatin1Char('X'));
    const QByteArray dump = dumpWithLongLine(line);

    Session sess;
    auto *fake = new FakeBackend;
    sess.attachBackend(fake, Session::Type::Shell, 80, 24);
    sess.setPendingHistory(dump);
    sess.markRestored(QDateTime(QDate(2026, 8, 13), QTime(14, 30)));
    sess.resize(120, 30);

    const QString text = sess.screenText();
    QVERIFY2(text.contains(QStringLiteral("QTmux: Sitzung wiederhergestellt")),
             "Marker fehlt im wiederhergestellten Verlauf");
    QVERIFY2(text.contains(QStringLiteral("2026-08-13 14:30")),
             "Zeitstempel des Schnappschusses fehlt im Marker");
    // Reihenfolge: Verlauf zuerst, Marker danach.
    QVERIFY(text.indexOf(line) >= 0);
    QVERIFY(text.indexOf(QStringLiteral("QTmux:")) > text.indexOf(line));
}

// Auch im Modus "ohne Verlauf" ist die Shell frisch — Marker als erste Zeile,
// die Backend-Ausgabe (der frische Prompt) folgt DARUNTER.
void TestRestoreHistory::restoredMarkerWithoutHistory() {
    Session sess;
    auto *fake = new FakeBackend;
    sess.attachBackend(fake, Session::Type::Shell, 80, 24);
    sess.markRestored();                              // ohne Dump, ohne Zeit
    sess.resize(120, 30);
    fake->feed("FRISCHER_PROMPT$ ");

    const QString text = sess.screenText();
    const qsizetype marker = text.indexOf(QStringLiteral("QTmux: Sitzung wiederhergestellt"));
    const qsizetype prompt = text.indexOf(QStringLiteral("FRISCHER_PROMPT"));
    QVERIFY2(marker >= 0, "Marker fehlt im Modus ohne Verlauf");
    QVERIFY2(prompt >= 0, "Backend-Ausgabe kam nicht durch");
    QVERIFY2(marker < prompt, "Marker steht nicht VOR dem frischen Prompt");
    // Ohne Zeitangabe darf auch keine stehen.
    QVERIFY(!text.contains(QStringLiteral("Schnappschuss vom")));
}

// Gegentest: Eine NICHT wiederhergestellte Session traegt keinen Marker — sonst
// wuerde er zur Tapete und niemand laese ihn mehr.
void TestRestoreHistory::freshSessionHasNoMarker() {
    Session sess;
    auto *fake = new FakeBackend;
    sess.attachBackend(fake, Session::Type::Shell, 80, 24);
    sess.resize(120, 30);
    fake->feed("FRISCHER_PROMPT$ ");
    QVERIFY(!sess.screenText().contains(QStringLiteral("QTmux: Sitzung wiederhergestellt")));
}

// ⚠️ Beim E2E am ZWEITEN Neustart gemessen: Der eingespielte Marker wird beim
// naechsten Beenden Teil des Schnappschusses — ohne Filter steht nach jedem
// Neustart ein Marker mehr da (17:34 und 17:35 standen schon nebeneinander).
// Ein Marker, der zur Tapete wird, warnt nicht mehr.
void TestRestoreHistory::restoredMarkerDoesNotAccumulate() {
    // Runde 1: Verlauf + Marker einspielen, dann wie beim Beenden serialisieren.
    Session first;
    auto *fakeA = new FakeBackend;
    first.attachBackend(fakeA, Session::Type::Shell, 80, 24);
    first.setPendingHistory(dumpWithLongLine(QStringLiteral("ALTER_VERLAUF")));
    first.markRestored(QDateTime(QDate(2026, 8, 13), QTime(17, 34)));
    first.resize(120, 30);
    const QByteArray zweiterDump = first.screen()->serializeAnsi();
    QVERIFY(zweiterDump.contains("QTmux: Sitzung wiederhergestellt")); // Vorbedingung

    // Runde 2: derselbe Dump kommt beim naechsten Neustart zurueck.
    Session second;
    auto *fakeB = new FakeBackend;
    second.attachBackend(fakeB, Session::Type::Shell, 80, 24);
    second.setPendingHistory(zweiterDump);
    second.markRestored(QDateTime(QDate(2026, 8, 13), QTime(17, 35)));
    second.resize(120, 30);

    const QString text = second.screenText();
    QCOMPARE(text.count(QStringLiteral("QTmux: Sitzung wiederhergestellt")), 1);
    QVERIFY2(text.contains(QStringLiteral("17:35")) && !text.contains(QStringLiteral("17:34")),
             "Es muss der NEUE Marker uebrig bleiben, nicht der alte");
    QVERIFY(text.contains(QStringLiteral("ALTER_VERLAUF"))); // Verlauf selbst unangetastet
}

// Stufe 2b: Die Kette riss 2026-08-07 STILL (leere Kennung -> kommentarlos frischer
// Start). Deshalb sagt der Marker jetzt sichtbar, ob eine Fortsetzung angefordert
// wurde — "angefordert", nicht "fortgesetzt": ob der Agent fuendig wird, zeigt seine
// eigene Ausgabe darunter.
void TestRestoreHistory::agentNoteSaysResuming() {
    Session sess;
    auto *fake = new FakeBackend;
    sess.attachBackend(fake, Session::Type::Shell, 80, 24);
    sess.setRestoredAgent(QStringLiteral("claude"), QStringLiteral("claude"),
                          /*resuming=*/true);
    sess.markRestored();
    sess.resize(120, 30);
    const QString text = sess.screenText();
    QVERIFY2(text.contains(QStringLiteral("Fortsetzung der letzten Unterhaltung angefordert")),
             "Fortsetzungs-Hinweis fehlt — genau die Stille, die 2026-08-07 zur "
             "Abschaltung fuehrte");
    QVERIFY(!text.contains(QStringLiteral("ohne bisherige Unterhaltung")));
}

void TestRestoreHistory::agentNoteSaysFreshAndIsFiltered() {
    Session sess;
    auto *fake = new FakeBackend;
    sess.attachBackend(fake, Session::Type::Shell, 80, 24);
    sess.setRestoredAgent(QStringLiteral("claude"), QStringLiteral("claude"),
                          /*resuming=*/false);
    sess.setPendingHistory(dumpWithLongLine(QStringLiteral("VERLAUF_X")));
    sess.markRestored(QDateTime(QDate(2026, 8, 13), QTime(19, 0)));
    sess.resize(120, 30);
    const QString text = sess.screenText();
    QVERIFY2(text.contains(QStringLiteral("startet ohne bisherige Unterhaltung")),
             "Frisch-Start-Hinweis fehlt");

    // Und die Agent-Zeile traegt dieselbe Filter-Signatur wie der Hauptmarker —
    // sonst akkumulierte SIE ueber Neustarts, waehrend der Hauptmarker gefiltert wird.
    const QByteArray dump2 = sess.screen()->serializeAnsi();
    Session second;
    auto *fakeB = new FakeBackend;
    second.attachBackend(fakeB, Session::Type::Shell, 80, 24);
    second.setRestoredAgent(QStringLiteral("claude"), QStringLiteral("claude"), true);
    second.setPendingHistory(dump2);
    second.markRestored(QDateTime(QDate(2026, 8, 13), QTime(19, 5)));
    second.resize(120, 30);
    const QString t2 = second.screenText();
    QCOMPARE(t2.count(QStringLiteral("QTmux: Sitzung wiederhergestellt")), 1);
    QCOMPARE(t2.count(QStringLiteral("QTmux: Agent")), 1);   // nur die NEUE Note
    QVERIFY(t2.contains(QStringLiteral("Fortsetzung der letzten Unterhaltung angefordert")));
    QVERIFY(!t2.contains(QStringLiteral("startet ohne bisherige Unterhaltung")));
}

// Sitzungsnummern werden je Lauf neu vergeben: „#19“ im eingespielten Verlauf führt nirgends hin, in neuer
// Ausgabe schon. Das gilt auch, nachdem sich die Größe geändert hat.
void TestRestoreHistory::sessionNumbersOfAnEarlierRunAreNoLinks() {
    Session sess;
    auto *fake = new FakeBackend;
    sess.attachBackend(fake, Session::Type::Shell, 80, 24);
    sess.setPendingHistory(dumpWithLongLine(QStringLiteral("alt #19")));
    fake->feed(QByteArrayLiteral("wartend #19\r\n"));            // kommt vor der ersten Messung an

    // Nummer der Sitzung, auf die „#19“ in der Zeile mit diesem Anfang zeigt; 0 = kein Link, -1 = Zeile fehlt.
    const auto numberIn = [&sess](const QString &start) {
        const VtScreen &sc = *sess.screen();
        for (int row = 0; row < sc.scrollbackCount() + sc.rows(); ++row) {
            const ScreenLinks::Line line = ScreenLinks::logicalLine(sc, row);
            if (!line.text.startsWith(start + QStringLiteral(" #19"))) continue;
            return ScreenLinks::sessionAt(sc, line, {19}, row, int(start.size()) + 2).session;
        }
        return -1;
    };
    sess.resize(120, 30);
    fake->feed(QByteArrayLiteral("neu #19\r\n"));
    for (const QSize &size : {QSize(120, 30), QSize(60, 30), QSize(100, 12)}) {
        sess.resize(size.width(), size.height());
        QCOMPARE(numberIn(QStringLiteral("alt")), 0);
        QCOMPARE(numberIn(QStringLiteral("wartend")), 19);
        QCOMPARE(numberIn(QStringLiteral("neu")), 19);
    }
    fake->feed(QByteArrayLiteral("danach #19\r\n"));
    QCOMPARE(numberIn(QStringLiteral("danach")), 19);
    QCOMPARE(numberIn(QStringLiteral("alt")), 0);
}

QTEST_MAIN(TestRestoreHistory)
#include "tst_restorehistory.moc"
