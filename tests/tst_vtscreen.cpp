#include <QtTest>
#include <QSignalSpy>
#include <QElapsedTimer>
#include <QRandomGenerator>
#include <QSysInfo>
#include <QTemporaryDir>
#include <cstdio>
#include "HistoryDump.h"
#include "TerminalGrid.h"
#include "VtScreen.h"
#include "AltScroll.h"
#include "LinkDetector.h"
#include "Session.h"   // nur für die Gui-freie Vorrangregel effectiveWorkingDirectory()

using namespace qtmux;

// Farbkomponenten aus 0xRRGGBB (ohne QtGui).
static inline int chRed(quint32 c) { return (c >> 16) & 0xff; }
static inline int chBlue(quint32 c) { return c & 0xff; }

class TestVtScreen : public QObject {
    Q_OBJECT
private slots:
    void plainText();
    void ansiColor();
    void cursorAndDamage();
    void oscNotification();
    void oscPromptMarkers();
    void oscProgress();
    void oscAgentEvent();
    void trueColorRgb();
    void faintAttribute();
    void emojiPresentationWidth();
    void lineWrapContinuation();
    void mouseReporting();
    void linkDetectionOnScreenLine();
    void serializeAnsiRoundTrip();
    void clearViewportKeepsScrollback();
    void altScreenTracked();
    void altScrollModeTracked();
    void altScrollRule();
    void resetInputModesClearsMouse();
    void osc7WorkingDirectory();
    void osc7HostHandling();
    void osc7TakesPrecedenceOverPolling();
    void osc7NetworkPathIsDiscarded();
    void hyperlinkCellsCarryTheTarget();
    void hyperlinkEndsWhereItShould();
    void hyperlinkLimits();
    void titleInPieces();
    void clipboardTextInPieces();
    void historyIsBoundedInCellsToo();
    void anyBytesLeaveAWorkingScreen();
    void hyperlinkSurvivesSerialize();
    void serializeKeepsPaddedRowsApartUnderConPty();
    void oversizedOscIsDropped();
    void osc52WritesClipboard();
    void osc52QueryIsRefused();
};

// OSC 52: Ein Programm legt Text in die Zwischenablage. Das ist der einzige Weg für
// alles, was auf einem ENTFERNTEN Rechner läuft oder seine eigene Maus-Auswahl führt
// (Claude Code im Alt-Screen) — dort hat QTmux selbst gar keine Auswahl zum Kopieren.
void TestVtScreen::osc52WritesClipboard() {
    VtScreen vt(24, 80);
    QStringList erhalten;
    QObject::connect(&vt, &VtScreen::clipboardWriteRequested,
                     [&](const QString &t) { erhalten << t; });

    // Normalfall: Selektor 'c' (clipboard), Base64-Nutzlast.
    vt.inputWrite("\x1b]52;c;" + QByteArrayLiteral("Hallo Welt").toBase64() + "\x07");
    QCOMPARE(erhalten.size(), 1);
    QCOMPARE(erhalten.last(), QStringLiteral("Hallo Welt"));

    // UTF-8 muss unverfälscht ankommen (Base64 transportiert Bytes, keine Zeichen).
    vt.inputWrite("\x1b]52;c;" + QStringLiteral("Größe: 20 µm").toUtf8().toBase64() + "\x07");
    QCOMPARE(erhalten.last(), QStringLiteral("Größe: 20 µm"));

    // Ohne Selektor: libvterm setzt SELECT|CUT0 — der xterm-Standardfall, gilt als
    // „gemeint ist die Zwischenablage".
    vt.inputWrite("\x1b]52;;" + QByteArrayLiteral("ohne Selektor").toBase64() + "\x07");
    QCOMPARE(erhalten.last(), QStringLiteral("ohne Selektor"));

    // ST-Terminator (ESC \) statt BEL ist ebenso zulässig.
    vt.inputWrite("\x1b]52;c;" + QByteArrayLiteral("mit ST").toBase64() + "\x1b\\");
    QCOMPARE(erhalten.last(), QStringLiteral("mit ST"));

    // PRIMARY allein ist die X11-Maus-Auswahl (Mittelklick-Einfügen) und hat auf
    // macOS/Windows keine Entsprechung — sie darf die Zwischenablage NICHT kapern.
    const int vorher = erhalten.size();
    vt.inputWrite("\x1b]52;p;" + QByteArrayLiteral("nur primary").toBase64() + "\x07");
    QCOMPARE(erhalten.size(), vorher);

    // 🔑 ZERSTÜCKELT einspeisen: Vom PTY kommt eine Sequenz nicht garantiert am Stück,
    // erst recht nicht über eine SSH-Verbindung. libvterm hält den Dekodierzustand über
    // Fragmente hinweg (recvpartial) und ruft den Callback mehrfach — wer nur auf ein
    // einzelnes Stück hört, verliert genau dann den Text, wenn es darauf ankommt.
    {
        VtScreen vt2(24, 80);
        QStringList st;
        QObject::connect(&vt2, &VtScreen::clipboardWriteRequested,
                         [&](const QString &t) { st << t; });
        const QByteArray seq = "\x1b]52;c;"
                             + QByteArrayLiteral("Text ueber mehrere Bloecke").toBase64()
                             + "\x07";
        for (int i = 0; i < seq.size(); ++i) vt2.inputWrite(seq.mid(i, 1));   // Byte für Byte
        QCOMPARE(st.join(QString()), QStringLiteral("Text ueber mehrere Bloecke"));
    }
}

// 🔑 Sicherheitsgrenze: OSC 52 kann die Zwischenablage auch ABFRAGEN. Darauf antwortet
// QTmux nicht — sonst könnte jedes Programm im Terminal (auch eines auf einem fremden
// Rechner oder ein KI-Agent) mitlesen, was der Anwender zuletzt kopiert hat.
void TestVtScreen::osc52QueryIsRefused() {
    VtScreen vt(24, 80);
    QStringList erhalten;
    QByteArray anPty;
    QObject::connect(&vt, &VtScreen::clipboardWriteRequested,
                     [&](const QString &t) { erhalten << t; });
    QObject::connect(&vt, &VtScreen::outputToPty,
                     [&](const QByteArray &d) { anPty += d; });

    vt.inputWrite("\x1b]52;c;?\x07");
    QVERIFY2(erhalten.isEmpty(), "Abfrage darf nichts in die Zwischenablage schreiben");
    QVERIFY2(anPty.isEmpty(), "Abfrage darf NICHT beantwortet werden (Mitlesen verhindern)");

    // Schreiben funktioniert danach weiterhin — die Ablehnung darf den Kanal nicht stören.
    vt.inputWrite("\x1b]52;c;" + QByteArrayLiteral("danach").toBase64() + "\x07");
    QCOMPARE(erhalten.size(), 1);
    QCOMPARE(erhalten.last(), QStringLiteral("danach"));
}

// OSC 7 (QTMUX-108): Die Shell meldet ihr Arbeitsverzeichnis selbst. Geprüft wird der
// ECHTE Weg — Bytes durch den Parser —, nicht eine herausgelöste Hilfsfunktion.
void TestVtScreen::osc7WorkingDirectory() {
    VtScreen vt(24, 80);
    QSignalSpy spy(&vt, &VtScreen::workingDirectoryReported);
    QVERIFY(vt.reportedWorkingDirectory().isEmpty());   // ungemeldet = unbekannt

    // Normalfall, BEL-terminiert. Der Host fehlt („file:///…") → lokal.
    vt.inputWrite("\x1b]7;file:///Users/demo/Projekte\x07");
    QCOMPARE(vt.reportedWorkingDirectory(), QStringLiteral("/Users/demo/Projekte"));
    QVERIFY(vt.reportedWorkingDirectoryIsLocal());
    QVERIFY(vt.reportedWorkingDirectoryHost().isEmpty());
    QCOMPARE(spy.count(), 1);

    // Dieselbe Meldung erneut (OSC 7 kommt an JEDER Prompt) → kein weiteres Signal.
    vt.inputWrite("\x1b]7;file:///Users/demo/Projekte\x07");
    QCOMPARE(spy.count(), 1);

    // ST-terminiert (ESC \) statt BEL — beide Formen sind zulässig.
    vt.inputWrite("\x1b]7;file:///tmp/zwei\x1b\\");
    QCOMPARE(vt.reportedWorkingDirectory(), QStringLiteral("/tmp/zwei"));
    QCOMPARE(spy.count(), 2);

    // Prozent-Kodierung: Leerzeichen und UTF-8-Umlaute müssen dekodiert werden.
    vt.inputWrite("\x1b]7;file:///tmp/mit%20Leerzeichen/Gr%C3%BC%C3%9Fe\x07");
    QCOMPARE(vt.reportedWorkingDirectory(),
             QStringLiteral("/tmp/mit Leerzeichen/Grüße"));

    // Windows: der führende Trenner vor dem Laufwerksbuchstaben gehört zur URL, nicht
    // zum Pfad — sonst entstünde „/C:/Users/…", das kein Werkzeug öffnen kann.
    vt.inputWrite("\x1b]7;file:///C:/Users/demo\x07");
    QCOMPARE(vt.reportedWorkingDirectory(), QStringLiteral("C:/Users/demo"));
    // PowerShell kodiert den Doppelpunkt (EscapeDataString) — gleiches Ergebnis.
    vt.inputWrite("\x1b]7;file:///D%3A/Projekte\x07");
    QCOMPARE(vt.reportedWorkingDirectory(), QStringLiteral("D:/Projekte"));

    // Unbrauchbares darf den bekannten Stand NICHT überschreiben: fremdes Schema,
    // leerer Rumpf, Host ohne Pfad.
    const int before = spy.count();
    vt.inputWrite("\x1b]7;http://example.com/x\x07");
    vt.inputWrite("\x1b]7;\x07");
    vt.inputWrite("\x1b]7;file://rechner\x07");
    QCOMPARE(vt.reportedWorkingDirectory(), QStringLiteral("D:/Projekte"));
    QCOMPARE(spy.count(), before);
}

// Der Host-Teil entscheidet, ob der Pfad zu DIESER Maschine gehört. Fremde Hosts
// (SSH, Container) werden übernommen, aber als nicht-lokal gekennzeichnet — sonst
// liefe ein Pfad von einem anderen Rechner als lokales Verzeichnis weiter.
void TestVtScreen::osc7NetworkPathIsDiscarded() {
    // Der gemeldete Wert läuft als Arbeitsverzeichnis weiter, auch in die Dateizugriffe der Palette.
    // Darum genügt es nicht, ihn als „entfernt“ zu vermerken. Der alte Stand bleibt.
    const QList<QByteArray> reports{
        "\x1b]7;file:////server/share\x07",
        "\x1b]7;file://fremd//server/share\x07",
        "\x1b]7;file:///%2Fserver/share\x07",
        "\x1b]7;file:///%5C%5Cserver/share\x07",
        "\x1b]7;file:///%3F%3F/UNC/server/share\x07",
        "\x1b]7;file:///.//server/share\x07",
        "\x1b]7;file:///x/..//server/share\x07",
    };
    for (const QByteArray &report : reports) {
        VtScreen vt(5, 40);
        vt.inputWrite("\x1b]7;file:///opt/build\x07");
        QSignalSpy spy(&vt, &VtScreen::workingDirectoryReported);
        vt.inputWrite(report);
        QCOMPARE(spy.count(), 0);
        QCOMPARE(vt.reportedWorkingDirectory(), QStringLiteral("/opt/build"));
        QVERIFY(vt.reportedWorkingDirectoryIsLocal());
    }
}

void TestVtScreen::osc7HostHandling() {
    {   // "localhost" zählt als diese Maschine.
        VtScreen vt(24, 80);
        vt.inputWrite("\x1b]7;file://localhost/tmp/eins\x07");
        QCOMPARE(vt.reportedWorkingDirectory(), QStringLiteral("/tmp/eins"));
        QVERIFY(vt.reportedWorkingDirectoryIsLocal());
    }
    {   // Der eigene Rechnername ebenfalls (so meldet es bash mit gesetztem $HOSTNAME).
        const QString own = QSysInfo::machineHostName();
        if (!own.isEmpty()) {
            VtScreen vt(24, 80);
            vt.inputWrite(("\x1b]7;file://" + own + "/tmp/zwei\x07").toUtf8());
            QVERIFY2(vt.reportedWorkingDirectoryIsLocal(), qPrintable(own));
            // FQDN-Form derselben Maschine gilt genauso (Shells melden mal so, mal so).
            VtScreen vt2(24, 80);
            vt2.inputWrite(("\x1b]7;file://" + own.section('.', 0, 0)
                            + ".example.invalid/tmp/drei\x07").toUtf8());
            QVERIFY(vt2.reportedWorkingDirectoryIsLocal());
        }
    }
    {   // Fremder Rechner: Pfad und Host stehen bereit, aber als nicht-lokal.
        VtScreen vt(24, 80);
        QString host, path; bool local = true;
        QObject::connect(&vt, &VtScreen::workingDirectoryReported,
                         [&](const QString &p, const QString &h, bool l) {
                             path = p; host = h; local = l;
                         });
        vt.inputWrite("\x1b]7;file://qtmux-fremder-rechner/opt/build\x07");
        QCOMPARE(path, QStringLiteral("/opt/build"));
        QCOMPARE(host, QStringLiteral("qtmux-fremder-rechner"));
        QVERIFY(!local);
        QVERIFY(!vt.reportedWorkingDirectoryIsLocal());
        QCOMPARE(vt.reportedWorkingDirectoryHost(),
                 QStringLiteral("qtmux-fremder-rechner"));
    }
}

// Die Vorrangregel der Session (QTMUX-108): Eine lokale Meldung schlägt den gepollten
// Wert; ohne Meldung — oder bei einem fremden Rechner — bleibt der bisherige Weg gültig.
// (Liegt hier statt in tst_session, weil der Auftrag nur diese Testdatei umfasst.)
void TestVtScreen::osc7TakesPrecedenceOverPolling() {
    using qtmux::effectiveWorkingDirectory;
    // Gemeldet + lokal gewinnt — genau der PowerShell-Fall, wo der gepollte Wert
    // dauerhaft das Startverzeichnis zeigt.
    QCOMPARE(effectiveWorkingDirectory(QStringLiteral("D:/Projekte/QTmux"), true,
                                       QStringLiteral("C:/Windows/System32")),
             QStringLiteral("D:/Projekte/QTmux"));
    // Fremder Rechner (SSH/Container): der Pfad existiert hier nicht → gepollter Wert.
    QCOMPARE(effectiveWorkingDirectory(QStringLiteral("/opt/build"), false,
                                       QStringLiteral("/Users/demo")),
             QStringLiteral("/Users/demo"));
    // Keine Meldung → unverändertes Verhalten.
    QCOMPARE(effectiveWorkingDirectory(QString(), true, QStringLiteral("/Users/demo")),
             QStringLiteral("/Users/demo"));
}

// Alternate Screen (DECSET/DECRST 1049) wird verfolgt (QTMUX-104): daran hängt, ob
// TerminalItem Maus-Events an die App weiterleitet — im Primary Screen (Shell am Prompt)
// nicht, damit ein hängen gebliebenes Tracking-Flag den Prompt nicht mit Codes flutet.
void TestVtScreen::altScreenTracked() {
    VtScreen vt(24, 80);
    QVERIFY(!vt.altScreen());                 // Start: Primary Screen
    vt.inputWrite("\x1b[?1049h");             // TUI betritt Alternate Screen
    QVERIFY(vt.altScreen());
    vt.inputWrite("\x1b[?1049l");             // TUI verlässt ihn wieder
    QVERIFY(!vt.altScreen());
}

// Alternate Scroll (DECSET/DECRST 1007) wird verfolgt. Das ist der Modus, mit dem eine App
// das Rad als Cursor-Tasten anfordert, OHNE Maus-Tracking einzuschalten — der Codex-Agent
// macht genau das (1049h + 1007h, kein 1000/1002/1003/1006, am Binary gezählt). Ohne
// libvterm-Patch 3 lief 1007 in den `default:`-Zweig von set_dec_mode und war unsichtbar;
// der CSI-Fallback sieht ihn nie, weil „CSI ? Ps h" als Sequenz erkannt ist. Gegenprobe zum
// Bug „Scrollen unmöglich": ohne den Patch bleibt altScroll() dauerhaft false.
void TestVtScreen::altScrollModeTracked() {
    VtScreen vt(24, 80);
    QVERIFY(!vt.altScroll());                 // Start: die App hat nichts verlangt
    vt.inputWrite("\x1b[?1007h");
    QVERIFY(vt.altScroll());
    vt.inputWrite("\x1b[?1007l");
    QVERIFY(!vt.altScroll());
    // Mehrere Modi in EINER Sequenz (so schickt es crossterm) müssen beide ankommen.
    VtScreen vt2(24, 80);
    vt2.inputWrite("\x1b[?1049h\x1b[?1007h");
    QVERIFY(vt2.altScreen());
    QVERIFY(vt2.altScroll());
    // 1007 darf den Alt-Screen NICHT mitschalten (und umgekehrt) — es sind zwei Modi.
    VtScreen vt3(24, 80);
    vt3.inputWrite("\x1b[?1007h");
    QVERIFY(!vt3.altScreen());
}

// Die Gui-freie Entscheidungsregel (AltScroll.h). Sie liegt an EINER Stelle, damit
// TerminalItem nur noch fragt — dieselbe Machart wie `shouldPreventSleep` (QTMUX-89).
void TestVtScreen::altScrollRule() {
    using M = AltScrollMode;
    // Reihenfolge der Argumente: mode, altScreen, mouseTracking, appRequested(1007),
    //                            hasScrollback, hasAgentKeys
    // --- Alternate Screen (vim, less, htop) ---------------------------------
    // Vorgabe: nur auf ausdrückliche Anforderung der App (DECSET 1007).
    QVERIFY(wheelGoesToApp(M::OnlyWhenRequested, true, 0, true, false, false));
    QVERIFY(!wheelGoesToApp(M::OnlyWhenRequested, true, 0, false, false, false));
    // „Immer" deckt zusätzlich die Anzeigeprogramme ab, die 1007 nicht senden.
    QVERIFY(wheelGoesToApp(M::AlwaysInAltScreen, true, 0, false, false, false));
    // 🔑 Im Alt-Screen darf ein vorhandener lokaler Scrollback NICHT abhalten: der
    // stammt vom Primary Screen (Shell vor dem TUI) und wäre der falsche Inhalt.
    // Gegenprobe: mit `!hasScrollback` auch in diesem Zweig fällt die Zeile.
    QVERIFY(wheelGoesToApp(M::AlwaysInAltScreen, true, 0, false, /*hasScrollback*/true, false));

    // --- Primary Screen: der Codex-Fall ------------------------------------
    // Codex läuft NICHT im Alt-Screen und sendet kein 1007 (am laufenden Programm
    // gemessen) — es zählt allein, dass eine gemessene Taste vorliegt und QTmux selbst
    // nichts zu zeigen hat. Ohne diese Klausel bliebe das Ticket unbehoben; genau diese
    // Zeile ist der Kern des Fixes.
    QVERIFY(wheelGoesToApp(M::OnlyWhenRequested, /*alt*/false, 0, /*1007*/false,
                           /*hasScrollback*/false, /*hasAgentKeys*/true));
    // 🔑 Der eigene Verlauf hat Vorrang: sobald QTmux Scrollback hat, scrollt es selbst.
    // Das heilt auch „Agent beendet, Shell wieder da".
    QVERIFY(!wheelGoesToApp(M::OnlyWhenRequested, false, 0, false, /*hasScrollback*/true, true));
    // 🔑 Ohne gemessene Taste wird im Primary Screen NIE etwas geschickt — an einem
    // Shell-Prompt blättern Cursor-Tasten die Befehls-Historie durch. Gilt auch für
    // „Immer" und selbst bei hängen gebliebenem 1007-Flag nach einem TUI-Absturz.
    QVERIFY(!wheelGoesToApp(M::OnlyWhenRequested, false, 0, /*1007*/true, false, false));
    QVERIFY(!wheelGoesToApp(M::AlwaysInAltScreen, false, 0, /*1007*/true, false, false));

    // --- Maus-Tracking hat immer Vorrang -----------------------------------
    // Greift die App die Maus (z. B. Claude Code), meldet QTMUX-104 das Rad als Taste
    // 4/5 mitsamt Zelle — dieselbe Rastung darf nicht zusätzlich als Taste gehen.
    QVERIFY(!wheelGoesToApp(M::OnlyWhenRequested, true, /*mouse*/2, true, false, false));
    QVERIFY(!wheelGoesToApp(M::AlwaysInAltScreen, true, /*mouse*/1, false, false, false));
    QVERIFY(!wheelGoesToApp(M::OnlyWhenRequested, false, /*mouse*/3, false, false, true));

    // Persistierte Zahlen: unbekannt/negativ → die zurückhaltende Richtung, nie „immer".
    QCOMPARE(altScrollModeFromInt(0), M::OnlyWhenRequested);
    QCOMPARE(altScrollModeFromInt(1), M::AlwaysInAltScreen);
    QCOMPARE(altScrollModeFromInt(99), M::OnlyWhenRequested);
    QCOMPARE(altScrollModeFromInt(-1), M::OnlyWhenRequested);
}

// resetInputModes() löst hängendes Maus-Tracking (der manuelle Notausgang), ohne den
// Bildschirm zu leeren. Gegenprobe zum Bug: Tracking bleibt sonst != 0.
void TestVtScreen::resetInputModesClearsMouse() {
    VtScreen vt(24, 80);
    vt.inputWrite("eins\r\nzwei");            // etwas Inhalt
    vt.inputWrite("\x1b[?1000h\x1b[?1006h");  // ein TUI aktiviert Maus-Tracking …
    QVERIFY(vt.mouseTracking() != 0);
    // … und endet unsauber (kein DECRST). Der manuelle Reset räumt auf:
    vt.resetInputModes();
    QCOMPARE(vt.mouseTracking(), 0);
    // 🔑 Alternate Scroll (1007) wird dabei bewusst NICHT gelöscht (Begründung in
    // VtScreen::resetInputModes): ein hängendes 1007 schadet nicht, weil das Rad nur im
    // Alt-Screen zur Cursor-Taste wird — es zu löschen würde nur einem *laufenden* Codex
    // das Rad abschalten, der 1007h nie erneut sendet.
    vt.inputWrite("\x1b[?1007h");
    vt.resetInputModes();
    QVERIFY(vt.altScroll());
    // Inhalt bleibt erhalten (kein Clear).
    QVERIFY(vt.screenText().contains(QStringLiteral("eins")));
    QVERIFY(vt.screenText().contains(QStringLiteral("zwei")));
}

// „Bildschirm leeren" darf NICHTS verlieren (QTMUX-61): Alles oberhalb der Cursorzeile
// wandert in den Scrollback, die Cursorzeile rückt nach oben. Der Test misst genau das,
// was der Anwender fürchtet — dass der Verlauf weg ist.
void TestVtScreen::clearViewportKeepsScrollback() {
    VtScreen vt(10, 40);
    QCOMPARE(vt.scrollbackCount(), 0);
    // Fünf Zeilen Inhalt, danach steht der Cursor in Zeile 5 (0-basiert) — wie ein Prompt
    // unter bereits gelaufener Ausgabe.
    vt.inputWrite("eins\r\nzwei\r\ndrei\r\nvier\r\n$ ");
    QCOMPARE(vt.cursor().y(), 4);
    QVERIFY(vt.screenText().contains(QStringLiteral("eins")));

    QVERIFY(vt.clearViewportKeepScrollback());

    // Die vier Zeilen darüber liegen jetzt im Scrollback …
    QCOMPARE(vt.scrollbackCount(), 4);
    const QString sb = vt.scrollbackText();
    for (const char *w : {"eins", "zwei", "drei", "vier"})
        QVERIFY2(sb.contains(QLatin1String(w)), w);
    // … und sind vom sichtbaren Bildschirm verschwunden.
    QVERIFY(!vt.screenText().contains(QStringLiteral("eins")));
    // Die Prompt-Zeile steht oben, der Cursor sitzt darauf (Spalte erhalten).
    QCOMPARE(vt.cursor().y(), 0);
    QCOMPARE(vt.cursor().x(), 2);
    // Direkt an der Zelle prüfen: screenText() schneidet rechte Leerzeichen ab, ein
    // startsWith("$ ") schlüge also fehl, obwohl die Zeile korrekt steht.
    QCOMPARE(vt.cell(0, 0).text, QStringLiteral("$"));

    // Zweiter Aufruf ohne neue Ausgabe: der Prompt steht bereits oben, es darf NICHTS
    // passieren. Ohne die Nullprüfung läse ein Terminal CSI 0 S als „rolle um 1" und
    // schluckte die Prompt-Zeile.
    QVERIFY(!vt.clearViewportKeepScrollback());
    QCOMPARE(vt.scrollbackCount(), 4);
    // Direkt an der Zelle prüfen: screenText() schneidet rechte Leerzeichen ab, ein
    // startsWith("$ ") schlüge also fehl, obwohl die Zeile korrekt steht.
    QCOMPARE(vt.cell(0, 0).text, QStringLiteral("$"));
}

// Integration: ein per Terminal geschriebener Pfad/URL muss als exakt der String bei
// LinkDetector ankommen. Sichert die Kette VtScreen-Zellen → Zeilentext → Heuristik,
// die im GUI-Pfad (TerminalItem::absLineText) sonst nur manuell prüfbar wäre.
void TestVtScreen::linkDetectionOnScreenLine() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QFile fh(dir.filePath(QStringLiteral("report.txt")));
    QVERIFY(fh.open(QIODevice::WriteOnly)); fh.close();

    VtScreen vt(24, 80);
    vt.inputWrite("Fertig: ./report.txt und https://example.com/x");

    // Zeile 0 wie im GUI zu Text zusammensetzen (ein Zeichen je Spalte).
    QString line;
    for (int col = 0; col < 80; ++col) {
        const Cell c = vt.cell(0, col);
        line += c.text.isEmpty() ? QStringLiteral(" ") : c.text;
    }

    const auto spans = LinkDetector::detect(line, dir.path());
    QCOMPARE(spans.size(), 2);
    QCOMPARE(spans[0].kind, LinkDetector::Span::FilePath);
    QCOMPARE(spans[0].target,
             QFileInfo(dir.filePath(QStringLiteral("report.txt"))).absoluteFilePath());
    QCOMPARE(spans[1].kind, LinkDetector::Span::Url);
    QCOMPARE(spans[1].target, QStringLiteral("https://example.com/x"));
}

// Echtes 24-Bit-RGB (ESC[38;2;r;g;b) muss exakt durchgereicht werden.
void TestVtScreen::trueColorRgb() {
    VtScreen vt(24, 80);
    vt.inputWrite("\x1b[38;2;136;136;136mX");
    const Cell c = vt.cell(0, 0);
    QVERIFY(!c.fgDefault);
    QCOMPARE(c.fg, quint32(0x888888));   // unverfälscht, kein Quantisieren auf die Palette
}

// Faint/Dim (SGR 2) wird erkannt und über SGR 22 wieder aufgehoben (libvterm-Patch).
// Ohne den Patch ging das Attribut verloren -> gedimmter Text rendert weiß.
void TestVtScreen::faintAttribute() {
    {   // SGR 2 auf Default-Vordergrund: faint gesetzt, fg bleibt Default.
        VtScreen vt(24, 80);
        vt.inputWrite("\x1b[2mX");
        const Cell c = vt.cell(0, 0);
        QVERIFY(c.faint);
        QVERIFY(c.fgDefault);            // Abdunklung passiert erst beim Rendern (Theme-fg)
        QVERIFY(!c.bold);
    }
    {   // SGR 22 (normale Intensität) hebt Faint UND Bold auf.
        VtScreen vt(24, 80);
        vt.inputWrite("\x1b[1;2mX\x1b[22mY");
        QVERIFY(vt.cell(0, 0).faint);    // X: faint
        QVERIFY(!vt.cell(0, 1).faint);   // Y: nach 22 nicht mehr
        QVERIFY(!vt.cell(0, 1).bold);
    }
    {   // Normaler Text ist nicht faint.
        VtScreen vt(24, 80);
        vt.inputWrite("X");
        QVERIFY(!vt.cell(0, 0).faint);
    }
}

// Eine zu lange Eingabe bricht (Autowrap) auf die nächste Zeile um; diese Zeile ist
// dann eine Flow-Fortsetzung. Genutzt von Copy, um einen umbrochenen Befehl als EINE
// logische Zeile (ohne \n) zu kopieren statt fälschlich als mehrzeilig.
void TestVtScreen::emojiPresentationWidth() {
    // Unicode TR#51: Basiszeichen mit Text-Default + VS-16 (U+FE0F) ist die farbige
    // Emoji-Form und belegt ZWEI Zellen. Ohne diese Regel bleibt die Zelle einspaltig,
    // die Glyphe wird aber doppelt breit gezeichnet und beschädigt die Nachbarzelle
    // (Symptom: fremde Emoji-Bruchstücke auf ganz anderen Zeichen).
    {   // U+26A0 + VS-16: zwei Zellen, Folgezeichen erst in Spalte 2.
        VtScreen vt(24, 80);
        vt.inputWrite("\xe2\x9a\xa0\xef\xb8\x8fN");
        QCOMPARE(int(vt.cell(0, 0).width), 2);
        QCOMPARE(vt.cell(0, 2).text, QStringLiteral("N"));
    }
    {   // Dasselbe Basiszeichen OHNE VS-16 bleibt die einspaltige Textform.
        VtScreen vt(24, 80);
        vt.inputWrite("\xe2\x9a\xa0N");
        QCOMPARE(int(vt.cell(0, 0).width), 1);
        QCOMPARE(vt.cell(0, 1).text, QStringLiteral("N"));
    }
    {   // VS-15 (U+FE0E) erzwingt umgekehrt die Textform bei einem Emoji-Default.
        VtScreen vt(24, 80);
        vt.inputWrite("\xe2\x9c\x85\xef\xb8\x8eN");   // U+2705 + VS-15
        QCOMPARE(int(vt.cell(0, 0).width), 1);
    }
}

void TestVtScreen::lineWrapContinuation() {
    VtScreen vt(24, 10);                 // 10 Spalten breit
    vt.inputWrite("ABCDEFGHIJKLMNO");     // 15 Zeichen -> wickelt nach Spalte 10 um
    QVERIFY(!vt.lineContinuation(0));     // erste Zeile: keine Fortsetzung
    QVERIFY(vt.lineContinuation(1));      // zweite Zeile: weicher Umbruch der ersten
    // Ein echter Zeilenumbruch (CRLF) erzeugt KEINE Fortsetzung.
    VtScreen vt2(24, 10);
    vt2.inputWrite("AB\r\nCD");
    QVERIFY(!vt2.lineContinuation(1));
}

// Einfacher Text landet 1:1 in den Zellen.
void TestVtScreen::plainText() {
    VtScreen vt(24, 80);
    vt.inputWrite("Hi");
    QCOMPARE(vt.cell(0, 0).text, QStringLiteral("H"));
    QCOMPARE(vt.cell(0, 1).text, QStringLiteral("i"));
    QVERIFY(vt.cell(0, 0).fgDefault); // ohne SGR: Default-Farbe
}

// SGR-Sequenz "roter Vordergrund" (ESC[31m) muss eine konkrete Farbe setzen.
void TestVtScreen::ansiColor() {
    VtScreen vt(24, 80);
    vt.inputWrite("\x1b[31mR");
    const Cell c = vt.cell(0, 0);
    QCOMPARE(c.text, QStringLiteral("R"));
    QVERIFY(!c.fgDefault);          // explizite Farbe gesetzt
    QVERIFY(chRed(c.fg) > chBlue(c.fg)); // rotdominant
}

// Cursorbewegung und Damage-Signal.
void TestVtScreen::cursorAndDamage() {
    VtScreen vt(24, 80);
    QSignalSpy damageSpy(&vt, &VtScreen::damaged);
    vt.inputWrite("abc");
    QVERIFY(damageSpy.count() >= 1);
    QCOMPARE(vt.cursor(), QPoint(3, 0)); // Cursor hinter "abc"
}

// OSC 9 (Notification) wird geparst und als notify() ausgegeben.
void TestVtScreen::oscNotification() {
    VtScreen vt(24, 80);
    QString got;
    QObject::connect(&vt, &VtScreen::notify, [&](const QString &t) { got = t; });
    vt.inputWrite("\x1b]9;Build fertig\x07");
    QCOMPARE(got, QStringLiteral("Build fertig"));
}

// OSC 133 Prompt-Marker (C = Befehl läuft, D;exit = beendet).
void TestVtScreen::oscPromptMarkers() {
    VtScreen vt(24, 80);
    char kind = 0;
    int exitCode = -99;
    QObject::connect(&vt, &VtScreen::promptMarker, [&](char k, int e) { kind = k; exitCode = e; });

    vt.inputWrite("\x1b]133;C\x07");
    QCOMPARE(kind, 'C');

    vt.inputWrite("\x1b]133;D;1\x07");
    QCOMPARE(kind, 'D');
    QCOMPARE(exitCode, 1);
}

// OSC 9;4 (ConEmu/Windows-Terminal-Fortschritt) wird als progress() ausgegeben,
// während OSC 9;<text> weiterhin eine Notification bleibt.
void TestVtScreen::oscProgress() {
    VtScreen vt(24, 80);
    int state = -1, value = -1;
    QString note;
    QObject::connect(&vt, &VtScreen::progress, [&](int s, int v) { state = s; value = v; });
    QObject::connect(&vt, &VtScreen::notify, [&](const QString &t) { note = t; });

    vt.inputWrite("\x1b]9;4;1;42\x07");      // normal, 42 %
    QCOMPARE(state, 1);
    QCOMPARE(value, 42);

    vt.inputWrite("\x1b]9;4;0\x07");         // Fortschritt aus
    QCOMPARE(state, 0);

    vt.inputWrite("\x1b]9;Hallo Welt\x07");  // weiterhin Notification, kein Fortschritt
    QCOMPARE(note, QStringLiteral("Hallo Welt"));
    QCOMPARE(state, 0);                       // unverändert
}

// OSC 777;qtmux-event;<kind>;<text> wird als agentEvent() ausgegeben; das
// klassische OSC 777;notify bleibt eine Notification.
void TestVtScreen::oscAgentEvent() {
    VtScreen vt(24, 80);
    QString kind, text, note;
    QObject::connect(&vt, &VtScreen::agentEvent, [&](const QString &k, const QString &t) { kind = k; text = t; });
    QObject::connect(&vt, &VtScreen::notify, [&](const QString &t) { note = t; });

    vt.inputWrite("\x1b]777;qtmux-event;done;Build fertig\x07");
    QCOMPARE(kind, QStringLiteral("done"));
    QCOMPARE(text, QStringLiteral("Build fertig"));

    // ';' im Text bleibt erhalten (Tokens ab Index 2 wieder gejoint).
    vt.inputWrite("\x1b]777;qtmux-event;question;Soll ich A;B oder C?\x07");
    QCOMPARE(kind, QStringLiteral("question"));
    QCOMPARE(text, QStringLiteral("Soll ich A;B oder C?"));

    // Leerer Text ist zulässig.
    vt.inputWrite("\x1b]777;qtmux-event;info\x07");
    QCOMPARE(kind, QStringLiteral("info"));
    QCOMPARE(text, QString());

    // Klassisches notify bleibt Notification (kein agentEvent).
    kind.clear();
    vt.inputWrite("\x1b]777;notify;Titel;Text\x07");
    QCOMPARE(note, QStringLiteral("Titel: Text"));
    QCOMPARE(kind, QString());   // agentEvent NICHT gefeuert
}

// Maus-Reporting: DECSET 1000/1006 aktiviert Tracking; mouseButton/mouseMove
// erzeugen die passenden Escape-Sequenzen über outputToPty. Ohne Tracking (oder
// nach 1000l) darf nichts gesendet werden.
void TestVtScreen::mouseReporting() {
    VtScreen vt(24, 80);
    QByteArray out;
    QObject::connect(&vt, &VtScreen::outputToPty,
                     [&](const QByteArray &d) { out += d; });

    // Anfangs kein Tracking → mouseButton ist ein No-op.
    QCOMPARE(vt.mouseTracking(), 0);
    vt.mouseButton(1, true, 5, 10, Qt::NoModifier);
    QVERIFY(out.isEmpty());

    // DECSET 1000 (Klick-Tracking) einschalten.
    vt.inputWrite("\x1b[?1000h");
    QVERIFY(vt.mouseTracking() != 0);

    // Linksklick in Zelle (row 5, col 10) → X10-Maus-Report ESC [ M ...
    out.clear();
    vt.mouseButton(1, true, 5, 10, Qt::NoModifier);
    QVERIFY(!out.isEmpty());
    QVERIFY(out.startsWith("\x1b[M"));
    vt.mouseButton(1, false, 5, 10, Qt::NoModifier);   // Button wieder freigeben

    // Zusätzlich SGR-Encoding (1006): Report als ESC [ < b ; col ; row M/m,
    // 1-basiert. Linksklick in (row 5, col 10) → "\x1b[<0;11;6M".
    // (libvterm entprellt: ein Press wirkt nur als Zustandswechsel, daher sauberes
    // press→release-Paar.)
    vt.inputWrite("\x1b[?1006h");
    out.clear();
    vt.mouseButton(1, true, 5, 10, Qt::NoModifier);
    QCOMPARE(out, QByteArray("\x1b[<0;11;6M"));
    out.clear();
    vt.mouseButton(1, false, 5, 10, Qt::NoModifier);
    QCOMPARE(out, QByteArray("\x1b[<0;11;6m"));

    // Scrollrad hoch (Button 4) → SGR-Code 64.
    out.clear();
    vt.mouseButton(4, true, 5, 10, Qt::NoModifier);
    QCOMPARE(out, QByteArray("\x1b[<64;11;6M"));

    // Tracking wieder aus → keine Ausgabe mehr.
    vt.inputWrite("\x1b[?1000l");
    QCOMPARE(vt.mouseTracking(), 0);
    out.clear();
    vt.mouseButton(2, true, 5, 10, Qt::NoModifier);
    QVERIFY(out.isEmpty());
}

// Session-Restore Stufe 2 (QTMUX-81): serializeAnsi() muss Inhalt UND Attribute
// (Farbe, Truecolor, Bold, Underline) so ausgeben, dass ein Wieder-Einspeisen den
// Zustand reproduziert; weiche Umbrüche bleiben EINE logische Zeile (kein \r\n).
void TestVtScreen::serializeAnsiRoundTrip() {
    {   // Farb-/Attribut-Round-Trip in einen zweiten Screen.
        VtScreen a(24, 80);
        a.inputWrite("\x1b[31mR\x1b[0m\x1b[38;2;255;128;0mO\x1b[0m\x1b[1mB\x1b[0m\x1b[4mU\x1b[0mx");
        const QByteArray dump = a.serializeAnsi();
        QVERIFY(dump.contains("38;2;255;128;0"));      // Truecolor bleibt im Strom erhalten

        VtScreen b(24, 80);
        b.inputWrite(dump);
        QVERIFY(!b.cell(0, 0).fgDefault);              // R: gefärbt (Palette 1)
        QVERIFY(!b.cell(0, 1).fgDefault);              // O: Truecolor
        QCOMPARE(b.cell(0, 1).fg, quint32(0xff8000));  //    exakt erhalten
        QVERIFY(b.cell(0, 2).bold);                    // B: fett
        QVERIFY(b.cell(0, 3).underline);               // U: unterstrichen
        QCOMPARE(b.cell(0, 4).text, QStringLiteral("x"));
        QVERIFY(b.cell(0, 4).fgDefault);               // x: wieder Default
    }
    {   // Weicher Umbruch bleibt EIN logisches Stück (kein \r\n mitten im Wort).
        VtScreen a(24, 10);
        a.inputWrite("ABCDEFGHIJKLMNO");               // 15 > 10 Spalten -> Soft-Wrap
        QVERIFY(a.serializeAnsi().contains("ABCDEFGHIJKLMNO"));
    }
}

// --- Hyperlinks des Programms (OSC 8) ------------------------------------------------------
void TestVtScreen::hyperlinkCellsCarryTheTarget() {
    VtScreen vt(5, 40);
    // Beide Abschlüsse (BEL und ST), mit und ohne Parameter.
    vt.inputWrite("a \033]8;;https://example.com/x\007Link\033]8;;\007 b "
                  "\033]8;id=k:foo=bar;https://example.com/y\033\\Zwei\033]8;;\033\\");
    QCOMPARE(vt.cell(0, 0).link, quint32(0));
    const quint32 first = vt.cell(0, 2).link;
    QVERIFY(first != 0);
    for (int c = 2; c <= 5; ++c) QCOMPARE(vt.cell(0, c).link, first);
    QCOMPARE(vt.cell(0, 6).link, quint32(0));
    QCOMPARE(vt.hyperlink(first), QStringLiteral("https://example.com/x"));
    const quint32 second = vt.cell(0, 9).link;
    QVERIFY(second != 0 && second != first);
    QCOMPARE(vt.hyperlink(second), QStringLiteral("https://example.com/y"));
    QCOMPARE(vt.hyperlink(0), QString());
    QCOMPARE(vt.hyperlink(second + 1000), QString());
    // Gleiche Angaben, gleiche Kennung: So finden die Zeilen eines umbrochenen Links zusammen.
    vt.inputWrite("\r\n\033]8;;https://example.com/x\007nochmal\033]8;;\007");
    QCOMPARE(vt.cell(1, 0).link, first);
    // Ein anderer id-Parameter ist ein anderer Link, auch mit demselben Ziel.
    vt.inputWrite("\r\n\033]8;id=z;https://example.com/x\007anders\033]8;;\007");
    QVERIFY(vt.cell(2, 0).link != first);
    QCOMPARE(vt.hyperlink(vt.cell(2, 0).link), QStringLiteral("https://example.com/x"));
}

void TestVtScreen::hyperlinkEndsWhereItShould() {
    // SGR 0 und Cursor-Sichern/-Zurückholen beenden den Link nicht: OSC 8 ist kein SGR-Attribut.
    VtScreen vt(5, 40);
    vt.inputWrite("\0337\033]8;;https://example.com/x\007ab\033[0mcd");
    for (int c = 0; c < 4; ++c) QVERIFY2(vt.cell(0, c).link != 0, qPrintable(QString::number(c)));
    // Gespeichert wurde der Stift OHNE Link. Das Zurückholen setzt den Cursor an den Anfang,
    // der Link bleibt offen.
    vt.inputWrite("\0338ef");
    QCOMPARE(vt.cell(0, 0).text, QStringLiteral("e"));
    QVERIFY(vt.cell(0, 0).link != 0);
    // Gelöschte Zellen tragen keinen.
    vt.inputWrite("\r\033[K");
    QCOMPARE(vt.cell(0, 0).link, quint32(0));
    // Ein offen gebliebener Link (Programm abgebrochen) endet am nächsten Prompt …
    vt.inputWrite("\r\nxy\033]133;A\007zz");
    QVERIFY(vt.cell(1, 0).link != 0);
    QCOMPARE(vt.cell(1, 2).link, quint32(0));
    // … am Notausgang …
    vt.inputWrite("\r\n\033]8;;https://example.com/x\007a");
    vt.resetInputModes();
    vt.inputWrite("b");
    QVERIFY(vt.cell(2, 0).link != 0);
    QCOMPARE(vt.cell(2, 1).link, quint32(0));
    // … und bei einem Terminal-Reset.
    vt.inputWrite("\033]8;;https://example.com/x\007\033cq");
    QCOMPARE(vt.cell(0, 0).text, QStringLiteral("q"));
    QCOMPARE(vt.cell(0, 0).link, quint32(0));
    // Ein kaputtes OSC 8 ohne Trenner schließt ebenfalls.
    vt.inputWrite("\r\n\033]8;;https://example.com/x\007a\033]8\007b");
    QVERIFY(vt.cell(1, 0).link != 0);
    QCOMPARE(vt.cell(1, 1).link, quint32(0));
}

void TestVtScreen::hyperlinkLimits() {
    VtScreen vt(5, 40);
    // Ein überlanges Ziel wird nicht gekürzt, es ist keines. Und es lässt den vorigen Link
    // nicht offen: Der Text danach gehörte sonst zum falschen Ziel.
    const QByteArray longUri = "https://example.com/" + QByteArray(VtScreen::kMaxHyperlinkBytes, 'a');
    vt.inputWrite("\033]8;;https://example.com/vorher\007a\033]8;;" + longUri + "\007b");
    QCOMPARE(vt.hyperlink(vt.cell(0, 0).link), QStringLiteral("https://example.com/vorher"));
    QCOMPARE(vt.cell(0, 1).link, quint32(0));
    // Genau an der Grenze geht es noch.
    const QByteArray maxUri = "https://example.com/" + QByteArray(VtScreen::kMaxHyperlinkBytes - 20, 'a');
    vt.inputWrite("\033]8;;" + maxUri + "\007c\033]8;;\007");
    QCOMPARE(vt.hyperlink(vt.cell(0, 2).link), QString::fromLatin1(maxUri));
    // Die Tabelle hat eine Obergrenze: Der älteste Eintrag fällt heraus, neuere bleiben.
    const quint32 old = vt.cell(0, 0).link;
    for (int i = 0; i < VtScreen::kMaxHyperlinks - 1; ++i)
        vt.inputWrite("\033]8;;https://example.net/" + QByteArray::number(i) + "\007\033]8;;\007");
    QCOMPARE(vt.hyperlink(old), QString());
    QCOMPARE(vt.hyperlink(vt.cell(0, 2).link), QString::fromLatin1(maxUri));
    vt.inputWrite("\r\n\033]8;;https://example.net/neu\007d\033]8;;\007");
    QCOMPARE(vt.hyperlink(vt.cell(1, 0).link), QStringLiteral("https://example.net/neu"));
    // Ein verdrängtes Ziel bekommt bei erneuter Meldung eine NEUE Kennung, die alte bleibt tot.
    vt.inputWrite("\033]8;;https://example.com/vorher\007e\033]8;;\007");
    QVERIFY(vt.cell(1, 1).link != old);
    QCOMPARE(vt.hyperlink(vt.cell(1, 1).link), QStringLiteral("https://example.com/vorher"));
    QCOMPARE(vt.hyperlink(old), QString());
}

void TestVtScreen::hyperlinkSurvivesSerialize() {
    // Der wiederhergestellte Verlauf (QTMUX-81) behält die Links, auch über Zeilen hinweg,
    // und nichts dahinter erbt ein Ziel.
    VtScreen vt(8, 20);
    vt.inputWrite("\033]8;id=a;https://example.com/eins\007erste\033]8;;\007 Text\r\n"
                  "  \033]8;id=a;https://example.com/eins\007zweite\033]8;;\007\r\n"
                  "\033]8;;https://example.com/lang\007" + QByteArray(30, 'x') + "\033]8;;\007\r\nEnde");
    VtScreen back(8, 20);
    back.inputWrite(vt.serializeAnsi());
    back.inputWrite("danach");                      // jede Zeile des Abzugs endet mit CR LF
    QCOMPARE(back.screenText().trimmed(), vt.screenText().trimmed() + QStringLiteral("\ndanach"));
    QVERIFY(back.lineContinuation(3));
    const auto target = [&back](int row, int col) { return back.hyperlink(back.cell(row, col).link); };
    QCOMPARE(target(0, 0), QStringLiteral("https://example.com/eins"));
    QCOMPARE(target(0, 6), QString());
    QCOMPARE(target(1, 2), QStringLiteral("https://example.com/eins"));
    QCOMPARE(back.cell(0, 0).link, back.cell(1, 2).link);
    QCOMPARE(target(1, 0), QString());
    // Die weich umbrochene Zeile trägt ihr Ziel auf beiden Zeilen.
    QCOMPARE(target(2, 0), QStringLiteral("https://example.com/lang"));
    QCOMPARE(target(3, 9), QStringLiteral("https://example.com/lang"));
    QCOMPARE(target(3, 10), QString());
    QCOMPARE(target(4, 0), QString());              // „Ende“
    QCOMPARE(target(5, 0), QString());              // was danach ausgegeben wird, erbt nichts

    // Endet der Abzug mitten in einem Link, ist er danach trotzdem zu.
    VtScreen open(4, 20), reopened(4, 20);
    open.inputWrite("\033]8;;https://example.com/offen\007bis zum Ende");
    reopened.inputWrite(open.serializeAnsi());
    reopened.inputWrite("neu");
    QCOMPARE(reopened.hyperlink(reopened.cell(0, 0).link), QStringLiteral("https://example.com/offen"));
    QCOMPARE(reopened.cell(1, 0).text, QStringLiteral("n"));
    QCOMPARE(reopened.cell(1, 0).link, quint32(0));
}

// Der Verlaufs-Abzug liest weiche Umbrüche wie das Kopieren (`joinsPreviousLine`). Unter ConPTY
// trägt eine Zeile die Marke auch dann, wenn das Programm die vorige bis an den Rand mit
// Leerraum gefüllt und per Cursor verlassen hat. Ohne CRLF im Abzug klebten beide nach einem
// Neustart in anderer Breite für immer aneinander.
void TestVtScreen::serializeKeepsPaddedRowsApartUnderConPty() {
    const QByteArray bytes = "kurz" + QByteArray(16, ' ') + "naechste\r\n"
                             "https://example.com/ein/langer/pfad\r\nEnde";
    // Einmal steht alles auf dem Schirm, einmal liegen die vier Zeilen schon im Verlauf.
    struct Case { bool conPty; bool inScrollback; };
    for (const Case c : {Case{true, false}, Case{false, false}, Case{true, true}}) {
        const bool conPty = c.conPty, inScrollback = c.inScrollback;
        VtScreen vt(inScrollback ? 2 : 6, 20);
        vt.setReflow(conPty);
        vt.inputWrite(bytes);
        if (inScrollback) {
            vt.inputWrite("\r\n");
            QCOMPARE(vt.scrollbackCount(), 4);
            QVERIFY(vt.scrollbackContinuation(1));
            QVERIFY(vt.scrollbackContinuation(3));
        } else {
            QVERIFY(vt.lineContinuation(1));
            QVERIFY(vt.lineContinuation(3));
        }
        const QByteArray dump = vt.serializeAnsi();
        VtScreen back(6, 30);                            // wiederhergestellt in anderer Breite
        back.setReflow(conPty);
        back.inputWrite(dump);
        const QStringList rows = back.screenText().split(QLatin1Char('\n'));
        if (conPty) {
            QVERIFY2(dump.contains("kurz\r\n"), dump.constData());
            QCOMPARE(rows.value(0), QStringLiteral("kurz"));
            QCOMPARE(rows.value(1), QStringLiteral("naechste"));
            // Die wirklich überlange Zeile bricht das Terminal weiter selbst um.
            QCOMPARE(rows.value(2), QStringLiteral("https://example.com/ein/langer"));
            QCOMPARE(rows.value(3), QStringLiteral("/pfad"));
            QVERIFY(back.lineContinuation(3));
            QCOMPARE(rows.value(4), QStringLiteral("Ende"));
        } else {
            // Ohne ConPTY ist die Marke der Beleg für einen Umbruch des Terminals: eine Zeile.
            QCOMPARE(rows.value(0), QStringLiteral("kurz") + QString(16, QLatin1Char(' ')) + QStringLiteral("naechste"));
        }
    }
}

void TestVtScreen::oversizedOscIsDropped() {
    // Eine OSC-Sequenz ohne Ende ist Eingabe von außen. Über der Grenze wird sie verworfen,
    // nicht gesammelt, und sie wirkt nicht halb.
    VtScreen vt(5, 40);
    QSignalSpy notes(&vt, &VtScreen::notify);
    vt.inputWrite("\033]9;" + QByteArray(200000, 'x') + "\007");
    QCOMPARE(notes.count(), 0);
    vt.inputWrite("\033]9;kurz\007");
    QCOMPARE(notes.count(), 1);
    QCOMPARE(notes.first().first().toString(), QStringLiteral("kurz"));
    // Ein übergroßes OSC 8 ist kein Link und lässt den vorigen nicht offen.
    vt.inputWrite("\033]8;;https://example.com/vorher\007a\033]8;;https://example.com/"
                  + QByteArray(200000, 'a') + "\007x");
    QVERIFY(vt.cell(0, 0).link != 0);
    QCOMPARE(vt.cell(0, 1).link, quint32(0));
}

/// Text für die Zwischenablage, kodiert und geteilt an jeder Stelle, auch mit Füllzeichen mittendrin.
void TestVtScreen::clipboardTextInPieces()
{
    for (const char *text : {"abcdefghijkl", "abcdefghijk", "abcdefghij", "a"}) {
        const QByteArray whole = "\033]52;c;" + QByteArray(text).toBase64() + "\033\\";
        for (int cut = 1; cut < whole.size(); ++cut)
            for (int next = cut + 1; next <= whole.size(); ++next) {
                VtScreen vt(3, 20);
                QSignalSpy set(&vt, &VtScreen::clipboardWriteRequested);
                vt.inputWrite(whole.left(cut));
                vt.inputWrite(whole.mid(cut, next - cut));
                vt.inputWrite(whole.mid(next));
                QCOMPARE(set.count(), 1);
                QCOMPARE(set.first().first().toString(), QString::fromLatin1(text));
            }
    }
}

/// Der Verlauf zählt Zeilen, bei sehr breiten Bildschirmen auch Zellen; die Zeilennummern bleiben stimmig.
void TestVtScreen::historyIsBoundedInCellsToo()
{
    for (const int cols : {40, 1024, 4096}) {
        VtScreen vt(2, cols);
        vt.inputWrite(QByteArray("x\r\n").repeated(10100));
        QCOMPARE(vt.scrollbackCount(), cols == 4096 ? 2500 : 10000);
        QCOMPARE(vt.scrollbackCount() + vt.scrollbackDropped(), qint64(10100 - 1));
        QCOMPARE(vt.scrollbackLine(0).front().text, QStringLiteral("x"));
    }
}

/// Der Titel gilt erst, wenn er ganz da ist, gleich wo die Lesung ihn teilt.
void TestVtScreen::titleInPieces()
{
    const QByteArray whole("\033]2;Gr\xC3\xB6\xC3\x9F" "e\007");
    for (int cut = 1; cut < whole.size(); ++cut) {
        VtScreen vt(3, 20);
        QSignalSpy titles(&vt, &VtScreen::titleChanged);
        vt.inputWrite(whole.left(cut));
        vt.inputWrite(whole.mid(cut));
        QCOMPARE(titles.count(), 1);
        QCOMPARE(vt.title(), QStringLiteral("Größe"));
    }
    // Ein abgebrochener gilt nicht, auch nicht als Anfang des nächsten.
    VtScreen vt(3, 20);
    vt.inputWrite("\033]2;alt");
    vt.inputWrite("\030\033]2;neu\007");
    QCOMPARE(vt.title(), QStringLiteral("neu"));
}

/// Beliebige Bytes in beliebigen Stücken, dazwischen andere Größen. Geprüft wird, dass der Bildschirm danach noch arbeitet;
/// was dabei an fremdem Speicher berührt würde, zeigt derselbe Test unter dem Speicherprüfer. Länger mit
/// `QTMUX_FUZZ_SECONDS`, ein einzelner Lauf mit `QTMUX_FUZZ_SEED`. Die Stücke reichen von einem Byte bis zur größten Lesung
/// vom Terminal, damit jede feste Grenze der Bibliothek einmal in der Mitte und einmal am Rand liegt.
void TestVtScreen::anyBytesLeaveAWorkingScreen()
{
    const int seconds = qEnvironmentVariableIntValue("QTMUX_FUZZ_SECONDS");
    quint32 seed = quint32(qEnvironmentVariableIntValue("QTMUX_FUZZ_SEED"));
    const bool single = seed != 0;
    if (!single) seed = 1;
    static const QByteArrayList parts{
        "\033]", "\033P", "\033_", "\033\\", "\007", "\033]52;c;", "\033]8;;https://a.example\007", "\033]7;file:///x\007", "\033]133;A\007", "\033]0;",
        "\033[?1049h", "\033[?1049l", "\033[?69h", "\033#6", "\033#8", "\033c", "\033P$q", "\0337", "\0338", "\033(0", "\033D", "\033M", "\r\n", "\t",
        "\xE4\xB8\x80", "\xF0\x9F\x98\x80", "\xEF\xB8\x8F", "\xE2\x9A\xA0", "\xCC\x88", "\xE2\x80\x8D"};
    QElapsedTimer t;
    t.start();
    int runs = 0;
    do {
        // Vorher: Bricht der Lauf ab oder hängt er, steht hier, welcher es war.
        std::fprintf(stderr, "%u ", seed);
        const qint64 before = t.elapsed();
        QRandomGenerator r(seed);
        // Meist kleine Bildschirme, weil dort am meisten an den Rändern geschieht, manchmal bis zur Obergrenze.
        const auto anySize = [&r] {
            const int kind = r.bounded(40);
            return kind == 0 ? QSize(1 + r.bounded(kMaxCols + 10), 1 + r.bounded(60)) : kind == 1 ? QSize(1 + r.bounded(60), 1 + r.bounded(kMaxRows + 10))
                 : kind < 5 ? QSize(1 + r.bounded(600), 1 + r.bounded(300)) : QSize(1 + r.bounded(150), 1 + r.bounded(40));
        };
        const QSize first = anySize();
        VtScreen vt(first.height(), first.width());
        vt.setReflow(r.bounded(2));   // an wie unter Windows, aus wie sonst
        // Ein Zuhörer, der bei jeder Meldung liest, wie Auswahl und Links.
        const bool listens = r.bounded(4) == 0;
        if (listens) connect(&vt, &VtScreen::damaged, &vt, [&vt](const QRect &at) {
            for (int row = 0; row < vt.rows(); ++row) vt.lineContinuation(row);
            vt.cell(at.top(), at.left());
        });
        for (int round = r.bounded(12); round >= 0; --round) {
            QByteArray data;
            // Ein Teil der Läufe ist fast nur Text ohne Steuerzeichen: Nur so entstehen lange Textstücke.
            const int kinds = r.bounded(3) ? 6 : 1;
            for (int n = r.bounded(4) ? r.bounded(200) : r.bounded(3000); n >= 0; --n) {
                switch (kinds == 1 ? 6 : r.bounded(7)) {
                case 0: case 1: {
                    data += "\033[";
                    if (r.bounded(4) == 0) data += "?><="[r.bounded(4)];
                    for (int k = r.bounded(8) ? r.bounded(6) : r.bounded(60); k > 0; --k) {
                        if (r.bounded(5)) data += QByteArray::number(r.bounded(6) ? r.bounded(130u) : r.generate());
                        data += r.bounded(5) ? ';' : ':';
                    }
                    if (r.bounded(6) == 0) data += " !\"$'"[r.bounded(5)];
                    data += char(0x40 + r.bounded(63));
                    break;
                }
                case 2: case 3: data += parts.at(r.bounded(int(parts.size()))); break;
                case 4: data += char(r.bounded(256)); break;
                case 6: {   // gültige, abgebrochene und überlange Bytefolgen, dazwischen Buchstaben
                    static const QByteArrayList pieces{"\xE4\xB8", "\xF0\x9F\x98", "\xC3", "\x80", "\xBF\xBF", "\xFE", "\xFF", "\xFC\x84\x80\x80\x80\x80", "\xF8\x88\x80\x80\x80",
                                                       "\xC0\x80", "\xED\xA0\x80", "\xC3\xA4", "\xE4\xB8\x80", "\xCC\x88", "\xC2\x90"};
                    for (int k = 1 + r.bounded(8); k > 0; --k) data += r.bounded(3) ? QByteArray(1 + r.bounded(6), char(33 + r.bounded(90))) : pieces.at(r.bounded(int(pieces.size())));
                    break;
                }
                default: for (int k = r.bounded(30); k > 0; --k) data += char(32 + r.bounded(95));
                }
            }
            for (qsizetype at = 0; at < data.size();) {
                static constexpr int kEdges[] = {1024, 4096, 8192, 65536};
                const qsizetype n = r.bounded(3) ? 1 + r.bounded(300) : r.bounded(2) ? kEdges[r.bounded(4)] - 8 + r.bounded(16) : 1 + r.bounded(70000);
                vt.inputWrite(QByteArray(data.constData() + at, qMin(n, data.size() - at)));   // eigener Speicher je Stück
                at += n;
            }
            if (r.bounded(3) == 0) {
                const QSize next = anySize();
                vt.setSize(next.height(), next.width());
            }
            if (r.bounded(12) == 0) vt.setReflow(r.bounded(2));
            if (r.bounded(12) == 0) vt.clearViewportKeepScrollback();
        }
        vt.screenText();
        vt.scrollbackText();
        // Der eigene Verlauf, gespeichert und in einen anderen Bildschirm wieder eingelesen.
        QByteArray saved = historydump::header(vt.cols()) + vt.serializeAnsi();
        const int cols = historydump::takeHeader(saved);
        QCOMPARE(cols, vt.cols());
        VtScreen again(1 + r.bounded(40), r.bounded(2) ? cols : 1 + r.bounded(150));
        again.inputWrite(saved);
        again.serializeAnsi();
        vt.inputWrite("\030\033c\033[Ho");   // was offen blieb abbrechen, zurücksetzen
        QVERIFY2(vt.cell(0, 0).text == QStringLiteral("o"), qPrintable(QStringLiteral("QTMUX_FUZZ_SEED=%1").arg(seed)));
        // Erst danach geprüft; hängt ein Lauf ganz, nennt ihn der Startwert von oben.
        QVERIFY2(t.elapsed() - before < 20000, qPrintable(QStringLiteral("dauert zu lange, QTMUX_FUZZ_SEED=%1").arg(seed)));
        ++seed;
        ++runs;
    } while (!single && (seconds > 0 ? t.elapsed() < seconds * 1000 : runs < 150));
    std::fprintf(stderr, "\n");
    qInfo("%d Läufe in %lld ms", runs, t.elapsed());
}

QTEST_MAIN(TestVtScreen)
#include "tst_vtscreen.moc"
