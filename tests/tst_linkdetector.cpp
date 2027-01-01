#include <QtTest>
#include <QElapsedTimer>
#include <QDir>
#include <QScopeGuard>
#include <QTemporaryDir>

#include "LinkDetector.h"

using namespace LinkDetector;

class TestLinkDetector : public QObject {
    Q_OBJECT

private slots:
    void urlHttp();
    void urlTrailingPunctuation();
    void urlKeepsBalancedParen();
    void disallowedSchemeIgnored();
    void mailto();
    void filePathAbsoluteExists();
    void filePathRelativeToCwd();
    void nonexistentPathIgnored();
    void networkPathsAreNeverLinks();
    void candidatePerPlatform_data();
    void candidatePerPlatform();
    void urlToOpenPerPlatform_data();
    void urlToOpenPerPlatform();
    void declaredFilePathPerPlatform_data();
    void declaredFilePathPerPlatform();
    void textNamesFilePerPlatform_data();
    void textNamesFilePerPlatform();
    void processDirectoryNeverDecides();
    void barewordFileInCwd();
    void sessionRefsByTheirText_data();
    void sessionRefsByTheirText();
    void aListOfNumbersStaysCheap();
    void aSessionNeverReachesTheSystem();
    void multipleSpansOrdered();
};

void TestLinkDetector::urlHttp() {
    const auto s = detect(QStringLiteral("siehe https://example.com/x hier"));
    QCOMPARE(s.size(), 1);
    QCOMPARE(s.first().kind, Span::Url);
    QCOMPARE(s.first().target, QStringLiteral("https://example.com/x"));
}

void TestLinkDetector::urlTrailingPunctuation() {
    const auto s = detect(QStringLiteral("Link: https://example.com/pfad."));
    QCOMPARE(s.size(), 1);
    // Der abschließende Punkt gehört nicht zur URL.
    QCOMPARE(s.first().target, QStringLiteral("https://example.com/pfad"));
}

void TestLinkDetector::urlKeepsBalancedParen() {
    const auto s = detect(QStringLiteral("(https://en.wikipedia.org/wiki/C_(Sprache))"));
    QCOMPARE(s.size(), 1);
    // Die zur URL gehörende Klammer bleibt, die umschließende nicht.
    QCOMPARE(s.first().target, QStringLiteral("https://en.wikipedia.org/wiki/C_(Sprache)"));
}

void TestLinkDetector::disallowedSchemeIgnored() {
    QVERIFY(detect(QStringLiteral("javascript:alert(1)")).isEmpty());
    QVERIFY(detect(QStringLiteral("data:text/html,<b>x")).isEmpty());
    QVERIFY(!isAllowedScheme(QStringLiteral("javascript")));
    QVERIFY(isAllowedScheme(QStringLiteral("HTTPS")));  // case-insensitiv
}

void TestLinkDetector::mailto() {
    const auto s = detect(QStringLiteral("Mail an mailto:a@b.de bitte"));
    QCOMPARE(s.size(), 1);
    QCOMPARE(s.first().target, QStringLiteral("mailto:a@b.de"));
}

void TestLinkDetector::filePathAbsoluteExists() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString f = dir.filePath(QStringLiteral("log.txt"));
    QFile fh(f); QVERIFY(fh.open(QIODevice::WriteOnly)); fh.close();

    const auto s = detect(QStringLiteral("Fehler in %1 gefunden").arg(f));
    QCOMPARE(s.size(), 1);
    QCOMPARE(s.first().kind, Span::FilePath);
    QCOMPARE(s.first().target, QFileInfo(f).absoluteFilePath());
}

void TestLinkDetector::filePathRelativeToCwd() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QFile fh(dir.filePath(QStringLiteral("data.csv")));
    QVERIFY(fh.open(QIODevice::WriteOnly)); fh.close();

    const auto s = detect(QStringLiteral("siehe ./data.csv"), dir.path());
    QCOMPARE(s.size(), 1);
    QCOMPARE(s.first().target, QFileInfo(dir.filePath(QStringLiteral("data.csv"))).absoluteFilePath());
}

void TestLinkDetector::nonexistentPathIgnored() {
    // Ohne existierende Datei kein Treffer — die Existenzprüfung ist der Filter.
    QVERIFY(detect(QStringLiteral("nope /gibt/es/nicht/xyz.bin"), QString()).isEmpty());
}

void TestLinkDetector::networkPathsAreNeverLinks() {
    // Unter POSIX ist `//tmp/x` dieselbe Datei wie `/tmp/x`: Sie existiert, und trotzdem darf kein
    // Link entstehen. Das belegt, dass die Regel greift, nicht bloß eine fehlende Datei.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QFile fh(dir.filePath(QStringLiteral("x.txt")));
    QVERIFY(fh.open(QIODevice::WriteOnly)); fh.close();
    const QString abs = QFileInfo(fh.fileName()).absoluteFilePath();
#if !defined(Q_OS_WIN)
    QVERIFY(QFileInfo::exists(QLatin1Char('/') + abs));
    QVERIFY(detect(QLatin1Char('/') + abs).isEmpty());
    QVERIFY(QFileInfo::exists(QStringLiteral("/./") + abs));
    QVERIFY(detect(QStringLiteral("/./") + abs).isEmpty());
    // Auch ein Arbeitsverzeichnis in dieser Form (es kann per OSC 7 aus der Ausgabe stammen).
    QVERIFY(detect(QStringLiteral("./x.txt"), QLatin1Char('/') + QFileInfo(abs).absolutePath()).isEmpty());
    QCOMPARE(detect(QStringLiteral("./x.txt"), QFileInfo(abs).absolutePath()).size(), qsizetype(1));
#endif
    QVERIFY(detect(QStringLiteral("\\\\server\\share\\x.txt")).isEmpty());
    QVERIFY(detect(QStringLiteral("//server/share/x.txt")).isEmpty());
    QVERIFY(detect(QStringLiteral("file://server/share/x.txt")).isEmpty());
    QVERIFY(detect(QStringLiteral("file:////server/share/x.txt")).isEmpty());
    QCOMPARE(detect(QStringLiteral("file:///tmp/x.txt")).size(), qsizetype(1));
    QVERIFY(detect(QStringLiteral("file://localhost/tmp/x.txt")).isEmpty());
    // Kodiert: Auch so ergibt das beim Öffnen einen Netzpfad.
    QVERIFY(detect(QStringLiteral("file:///%2Fserver/share/x.txt")).isEmpty());
    QVERIFY(detect(QStringLiteral("file:///%5Cserver/share/x.txt")).isEmpty());
    QVERIFY(detect(QStringLiteral("file:///%5C%5Cserver/share/x.txt")).isEmpty());
    QVERIFY(detect(QStringLiteral("file://localhost/%2Fserver/share/x.txt")).isEmpty());
    // Ein kodiertes Zeichen mitten im Pfad bleibt ein lokaler Pfad.
    QCOMPARE(detect(QStringLiteral("file:///tmp/a%20b.txt")).size(), qsizetype(1));
    QVERIFY(isRemoteFileUrl(QUrl(QStringLiteral("file:///%2Fserver/x"))));
    QVERIFY(isRemoteFileUrl(QUrl(QStringLiteral("file://server/x"))));
    QVERIFY(isRemoteFileUrl(QUrl(QStringLiteral("file://localhost/tmp/x"))));
    // Ungültig: `fromUserInput` machte daraus beim Klick eine http-URL.
    QVERIFY(detect(QStringLiteral("file://%2Fserver/x")).isEmpty());
    QVERIFY(!isRemoteFileUrl(QUrl::fromLocalFile(QFileInfo(abs).absolutePath())));
    QVERIFY(isNetworkPath(QStringLiteral("/\\server\\share")));
    QVERIFY(!isNetworkPath(QStringLiteral("/tmp//x")));
    QVERIFY(isNetworkPath(QStringLiteral("\\??\\UNC\\server\\share")));
    QVERIFY(isNetworkPath(QStringLiteral("/??/UNC/server/share")));
    QVERIFY(detect(QStringLiteral("file:///%3F%3F/UNC/server/share/x.txt")).isEmpty());
    // Punkt-Segmente: `QDir::cleanPath` macht daraus `//server/…`.
    QVERIFY(isNetworkPath(QStringLiteral("/.//server/x")));
    QVERIFY(isNetworkPath(QStringLiteral("/..//server/x")));
    QVERIFY(isNetworkPath(QStringLiteral("/x/..//server/y")));
    QVERIFY(isNetworkPath(QStringLiteral("/a/b/../..//server")));
    QVERIFY(isNetworkPath(QStringLiteral("/.\\\\server\\x")));
    QVERIFY(isNetworkPath(QStringLiteral("/./??/UNC/server")));
    QVERIFY(detect(QStringLiteral("file:///.//server/share/x.txt")).isEmpty());
    QVERIFY(detect(QStringLiteral("file:///x/..//server/share/x.txt")).isEmpty());
    QVERIFY(!isNetworkPath(QStringLiteral("/x/.//y")));
    QVERIFY(!isNetworkPath(QStringLiteral("/a/b/..//c")));
    QVERIFY(!isNetworkPath(QStringLiteral("/tmp/../x")));
    QVERIFY(!isNetworkPath(QStringLiteral("/")));
    QVERIFY(!isNetworkPath(QStringLiteral("/x/..")));
    QVERIFY(!isNetworkPath(QStringLiteral("/??")));
    QVERIFY(!isNetworkPath(QStringLiteral("/?x/y")));
    QVERIFY(!isNetworkPath(QStringLiteral("/??x")));
    QVERIFY(!isNetworkPath(QStringLiteral("C:\\x")));
}

void TestLinkDetector::candidatePerPlatform_data() {
    using P = FileManagerReveal::Platform;
    QTest::addColumn<int>("platform");
    QTest::addColumn<QString>("word");
    QTest::addColumn<QString>("cwd");
    QTest::addColumn<QString>("expected");
    QTest::addColumn<bool>("network");
    const auto row = [](const char *name, P p, const char *word, const char *cwd, const char *expected, bool network = false) {
        QTest::newRow(name) << int(p) << QString::fromLatin1(word) << QString::fromLatin1(cwd) << QString::fromLatin1(expected) << network;
    };
    // Laufwerk plus Trenner: absolut, gleich was das Arbeitsverzeichnis sagt.
    row("Windows, Laufwerk", P::Windows, "D:\\a\\b.txt", "", "D:\\a\\b.txt");
    row("Windows, Laufwerk klein, Schraegstrich", P::Windows, "d:/a/b.txt", "C:/x", "d:/a/b.txt");
    // Trenner ohne Laufwerk: das Laufwerk der Sitzung, sonst nichts.
    row("Windows, Trenner", P::Windows, "\\a\\b.txt", "D:/x/y", "D:\\a\\b.txt");
    row("Windows, Schraegstrich", P::Windows, "/a/b.txt", "d:\\x", "d:/a/b.txt");
    row("Windows, Trenner ohne cwd", P::Windows, "\\a\\b.txt", "", "");
    row("Windows, Trenner, cwd ohne Laufwerk", P::Windows, "/a/b.txt", "/c/x", "");
    row("Windows, Trenner, cwd laufwerk-relativ", P::Windows, "/a/b.txt", "C:x", "");
    row("Windows, Trenner, cwd Freigabe", P::Windows, "\\a\\b.txt", "\\\\server\\x", "", true);
    // Hier lässt QDir::filePath die Freigabe weg; nur die eigene Prüfung des Arbeitsverzeichnisses sieht sie.
    row("Windows, Schraegstrich, cwd Freigabe", P::Windows, "/a/b.txt", "//server/x", "", true);
    // Laufwerk-relativ: nie, auch nicht mit passendem Arbeitsverzeichnis.
    row("Windows, laufwerk-relativ", P::Windows, "C:a\\b.txt", "", "");
    row("Windows, laufwerk-relativ mit cwd", P::Windows, "C:a\\b.txt", "C:/x", "");
    row("Windows, kein Laufwerksbuchstabe", P::Windows, "1:\\a", "C:/x", "");
    row("Windows, Ressource", P::Windows, ":/a/b.txt", "C:/x", "");
    // Relativ wie bisher, gegen ein Arbeitsverzeichnis, das selbst eindeutig ist.
    row("Windows, relativ", P::Windows, "a/b.txt", "C:/x", "C:/x/a/b.txt");
    row("Windows, relativ ohne cwd", P::Windows, "a/b.txt", "", "");
    row("Windows, relativ, cwd ohne Laufwerk", P::Windows, "a/b.txt", "/c/x", "");
    row("Windows, Netzpfad", P::Windows, "\\\\server\\x", "C:/x", "", true);
    row("Windows, relativ, cwd Freigabe", P::Windows, "a/b.txt", "//server/x", "", true);
    // Ohne Laufwerke bleibt alles, wie es war.
    for (const P p : {P::MacOS, P::Linux}) {
        const QByteArray os = p == P::MacOS ? "macOS, " : "Linux, ";
        row((os + "absolut").constData(), p, "/a/b.txt", "", "/a/b.txt");
        row((os + "absolut mit cwd").constData(), p, "/a/b.txt", "/x", "/a/b.txt");
        row((os + "relativ").constData(), p, "a/b.txt", "/x", "/x/a/b.txt");
        row((os + "relativ ohne cwd").constData(), p, "a/b.txt", "", "");
        row((os + "Netzpfad").constData(), p, "//server/x", "/x", "", true);
#ifndef Q_OS_WIN
        // Auf einem Windows-Rechner setzt schon QDir::filePath diese beiden anders zusammen.
        row((os + "Doppelpunkt im Namen").constData(), p, "C:a/b.txt", "/x", "/x/C:a/b.txt");
        row((os + "umgekehrter Trenner").constData(), p, "\\a\\b", "/x", "/x/\\a\\b");
#endif
    }
}

void TestLinkDetector::candidatePerPlatform() {
    QFETCH(int, platform);
    QFETCH(QString, word);
    QFETCH(QString, cwd);
    QFETCH(QString, expected);
    QFETCH(bool, network);
    bool saysNetwork = !network;
    QCOMPARE(candidatePath(word, cwd, &saysNetwork, FileManagerReveal::Platform(platform)), expected);
    QCOMPARE(saysNetwork, network);
}

void TestLinkDetector::urlToOpenPerPlatform_data() {
    using P = FileManagerReveal::Platform;
    QTest::addColumn<int>("platform");
    QTest::addColumn<QString>("target");
    QTest::addColumn<bool>("isPath");
    QTest::addColumn<QString>("expected");      // lokaler Pfad bzw. Adresse; leer = nicht öffnen
    const auto url = [](const char *name, P p, const char *t, const char *expected) {
        QTest::newRow(name) << int(p) << QString::fromLatin1(t) << false << QString::fromLatin1(expected);
    };
    url("Windows, Laufwerk", P::Windows, "file:///C:/a/b.txt", "C:/a/b.txt");
    url("Windows, Laufwerk kodiert", P::Windows, "file:///d%3A/a%20b.txt", "d:/a b.txt");
    url("Windows, Fragment entfaellt", P::Windows, "FILE:///C:/a.html?x=1#y", "C:/a.html");
    url("Windows, ohne Laufwerk", P::Windows, "file:///a/b.txt", "");
    url("Windows, nur Trenner", P::Windows, "file:///", "");
    url("Windows, umgekehrter Trenner", P::Windows, "file:///%5Ca%5Cb.txt", "");
    url("Windows, laufwerk-relativ", P::Windows, "file:///C:a/b.txt", "");
    url("Windows, nur Laufwerk", P::Windows, "file:///C:", "");
    url("Windows, kein Laufwerksbuchstabe", P::Windows, "file:///1:/a.txt", "");
    url("Windows, Laufwerk erst nach Punkten", P::Windows, "file:///x/../C:/a.txt", "");
    url("Windows, Ressource", P::Windows, "file::/a.txt", "");
    url("Windows, Strich statt Doppelpunkt", P::Windows, "file:///C|/x", "");
    url("Windows, Laufwerk mit umgekehrtem Trenner", P::Windows, "file:///c:\\x", "c:/x");
    // Bleibt am Laufwerk: Über dessen Wurzel führt kein `..` hinaus.
    url("Windows, Punkte hinter dem Laufwerk", P::Windows, "file:///C:/x/../..//server/y", "C:/x/../..//server/y");
    for (const P p : {P::Windows, P::MacOS, P::Linux}) {
        const QByteArray os = p == P::Windows ? "Windows, " : p == P::MacOS ? "macOS, " : "Linux, ";
        url((os + "Rechner").constData(), p, "file://server/share/x.txt", "");
        url((os + "localhost").constData(), p, "file://localhost/tmp/x", "");
        url((os + "vier Trenner").constData(), p, "file:////server/share/x.txt", "");
        url((os + "Rechner kodiert").constData(), p, "file:///%2Fserver/share/x.txt", "");
        url((os + "Laufwerk als Rechner").constData(), p, "file://C:/x", "");
        url((os + "Netzpfad nach Punkten").constData(), p, "file:///x/..//server/y", "");
        url((os + "LOCALHOST").constData(), p, "file://LOCALHOST/x", "");
        url((os + "127.0.0.1").constData(), p, "file://127.0.0.1/x", "");
        url((os + "Benutzer und Port").constData(), p, "file://user@server:80/x", "");
        // Ungültig: Qt vergisst den Rechner und nennt den Rest als lokalen Pfad.
        url((os + "Punkt als Rechner").constData(), p, "file://./x", "");
        url((os + "Trenner im Rechner").constData(), p, "file://a%2Fb/C:/x", "");
        // Wörtlich, nichts geraten: Eine Zahl hinter dem Schema ist kein Port.
        url((os + "mailto mit Zahl").constData(), p, "mailto:80", "mailto:80");
        url((os + "mailto").constData(), p, "mailto:a@example.com", "mailto:a@example.com");
        url((os + "Adresse mit Port").constData(), p, "HTTPS://Example.com:8443/a", "https://example.com:8443/a");
        url((os + "ungueltige Adresse").constData(), p, "https://example.com:99999/a", "");
        url((os + "Adresse").constData(), p, "https://example.com/a?b#c", "https://example.com/a?b#c");
        url((os + "Schema nicht freigegeben").constData(), p, "ssh://example.com/a", "");
    }
    for (const P p : {P::MacOS, P::Linux}) {
        const QByteArray os = p == P::MacOS ? "macOS, " : "Linux, ";
        url((os + "Datei").constData(), p, "file:///a/b.txt", "/a/b.txt");
        url((os + "Anfrage und Fragment").constData(), p, "file:///a/b.html?x=1#y", "/a/b.html");
        QTest::newRow((os + "Pfad").constData()) << int(p) << QStringLiteral("/a/b#c.txt") << true << QStringLiteral("/a/b#c.txt");
    }
    QTest::newRow("Windows, Pfad") << int(P::Windows) << QStringLiteral("C:/a/b#c.txt") << true << QStringLiteral("C:/a/b#c.txt");
    QTest::newRow("Windows, Pfad ohne Laufwerk") << int(P::Windows) << QStringLiteral("/a/b.txt") << true << QString();
}

void TestLinkDetector::urlToOpenPerPlatform() {
    QFETCH(int, platform);
    QFETCH(QString, target);
    QFETCH(bool, isPath);
    QFETCH(QString, expected);
    const auto p = FileManagerReveal::Platform(platform);
    const QUrl url = urlToOpen(target, isPath ? Span::FilePath : Span::Url, p);
    // `C:\x` und `C:/x` sind dasselbe; umgesetzt wird es erst auf Windows.
    const auto same = [p](QString path) {
        return p == FileManagerReveal::Platform::Windows ? path.replace(QLatin1Char('\\'), QLatin1Char('/')) : path;
    };
    QCOMPARE(url.isLocalFile() ? same(localPathOfUrl(url, p)) : url.toString(), expected);
    // Geöffnet wird, was der Hinweis nennt: dasselbe Schema, derselbe Rechner.
    if (!isPath && !url.isEmpty()) {
        QCOMPARE(url.scheme(), target.section(QLatin1Char(':'), 0, 0).toLower());
        QCOMPARE(url.host(), QUrl(target).host());
    }
    QVERIFY(!url.isLocalFile() || !(url.hasQuery() || url.hasFragment()));
    if (!isPath && target.startsWith(QLatin1String("file"), Qt::CaseInsensitive))
        QCOMPARE(same(localPathOfUrl(QUrl(target), p)), expected);
}

// Was ein Programm als Linkziel nennt (OSC 8): der lokale Pfad, leer = gesperrt. Ohne Platte.
void TestLinkDetector::declaredFilePathPerPlatform_data() {
    using P = FileManagerReveal::Platform;
    QTest::addColumn<int>("platform");
    QTest::addColumn<QString>("uri");
    QTest::addColumn<QString>("expected");
    const auto row = [](const QByteArray &name, P p, const QByteArray &uri, const char *expected) {
        QTest::newRow(name.constData()) << int(p) << QString::fromUtf8(uri) << QString::fromUtf8(expected);
    };
    for (const P p : {P::Windows, P::MacOS, P::Linux}) {
        const bool win = p == P::Windows;
        const QByteArray os = win ? "Windows, " : p == P::MacOS ? "macOS, " : "Linux, ";
        const QByteArray root = win ? "file:///C:" : "file://";
        row(os + "Datei", p, root + "/a/b.txt", win ? "C:/a/b.txt" : "/a/b.txt");
        row(os + "kodiert", p, root + "/a/%C3%9Cb%20er%20%231.txt", win ? "C:/a/Üb er #1.txt" : "/a/Üb er #1.txt");
        row(os + "Punkte", p, root + "/a/./x/../b.txt", win ? "C:/a/b.txt" : "/a/b.txt");
        row(os + "gross geschrieben", p, "FILE" + root.mid(4) + "/a/b.txt", win ? "C:/a/b.txt" : "/a/b.txt");
        // Gesperrt.
        row(os + "Rechner", p, "file://server/C:/a/b.txt", "");
        row(os + "localhost", p, "file://localhost/C:/a/b.txt", "");
        row(os + "LOCALHOST", p, "file://LOCALHOST/a/b.txt", "");
        row(os + "127.0.0.1", p, "file://127.0.0.1/C:/a/b.txt", "");
        row(os + "vier Trenner", p, "file:////server/share/x.txt", "");
        row(os + "Rechner kodiert", p, "file:///%2Fserver/share/x.txt", "");
        row(os + "Rechner mit Gegenstrich", p, "file:///%5Cserver/share/x.txt", "");
        row(os + "NT-Praefix", p, "file:///%3F%3F/UNC/server/share/x.txt", "");
        row(os + "Netzpfad nach Punkten", p, "file:///x/..//server/y", "");
        row(os + "Trenner im Rechner", p, "file://a%2Fb/C:/x", "");
        row(os + "Ressource", p, "file::/a.txt", "");
        row(os + "keine Datei", p, "https://example.com/a", "");
        row(os + "Leerzeichen roh", p, root + "/a/b c.txt", "");
        row(os + "Leerzeichen am Ende", p, root + "/a/b.txt%20", "");
        row(os + "Zeilenumbruch", p, root + "/a/b%0Ac.txt", "");
        row(os + "Escape", p, root + "/a/b%1B%5D.txt", "");
        row(os + "Null", p, root + "/a/b%00.txt", "");
        row(os + "geschuetztes Leerzeichen", p, root + "/a/b%C2%A0c.txt", "");
        row(os + "Richtungsumkehr", p, root + "/a/b%E2%80%AEtxt.exe", "");
        row(os + "Zeichen ohne Breite", p, root + "/a/b%E2%80%8Bc.txt", "");
        row(os + "kein UTF-8", p, root + "/a/b%FF.txt", "");
    }
    row("Windows, ohne Laufwerk", P::Windows, "file:///a/b.txt", "");
    row("Windows, laufwerk-relativ", P::Windows, "file:///C:a/b.txt", "");
    row("Windows, Gegenstrich", P::Windows, "file:///C:%5Ca%5Cb.txt", "C:/a/b.txt");
}

void TestLinkDetector::declaredFilePathPerPlatform() {
    QFETCH(int, platform);
    QFETCH(QString, uri);
    QFETCH(QString, expected);
    QCOMPARE(declaredFilePath(uri, FileManagerReveal::Platform(platform)), expected);
}

// Meint der sichtbare Text dieselbe Datei wie das Ziel? Nur dann öffnet sie.
void TestLinkDetector::textNamesFilePerPlatform_data() {
    using P = FileManagerReveal::Platform;
    QTest::addColumn<int>("platform");
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("path");
    QTest::addColumn<QString>("cwd");
    QTest::addColumn<bool>("same");
    for (const P p : {P::Windows, P::MacOS, P::Linux}) {
        const bool win = p == P::Windows;
        const QByteArray os = win ? "Windows, " : p == P::MacOS ? "macOS, " : "Linux, ";
        const QString root = win ? QStringLiteral("C:") : QString();
        const QString url = win ? QStringLiteral("file:///C:") : QStringLiteral("file://");
        const auto row = [&](const char *name, const QString &text, const QString &path, bool same,
                             const QString &cwd = QStringLiteral("/w/p")) {
            QTest::newRow((os + name).constData()) << int(p) << text << root + path
                                                   << (cwd.isEmpty() ? cwd : root + cwd) << same;
        };
        row("voller Pfad", root + "/a/b.txt", "/a/b.txt", true);
        row("Leerzeichen im Namen", root + "/a/b c d.txt", "/a/b c d.txt", true);
        row("relativ", "src/x.cpp", "/w/p/src/x.cpp", true);
        row("relativ mit Punkten", "../q/./x.cpp", "/w/q/x.cpp", true);
        row("relativ, anderes Verzeichnis", "src/x.cpp", "/w/p/src/x.cpp", false, "/w/q");
        row("relativ, Verzeichnis unbekannt", "src/x.cpp", "/w/p/src/x.cpp", false, "");
        row("Satzzeichen am Ende", root + "/a/b.txt.", "/a/b.txt", true);
        row("Klammer am Ende", root + "/a/b.txt)", "/a/b.txt", true);
        row("Klammern im Namen", root + "/a/b(1)", "/a/b(1)", true);
        row("ausgeschriebene Adresse", url + "/a/b.txt", "/a/b.txt", true);
        row("ausgeschriebene Adresse, kodiert", url + "/a/b%20c.txt", "/a/b c.txt", true);
        // Weicht ab.
        row("andere Datei", root + "/a/c.txt", "/a/b.txt", false);
        row("anderes Wort", "das Bild", "/a/b.txt", false);
        row("nur der Name", "b.txt", "/w/p/b.txt", true);
        row("nur der Name, Leerzeichen", "b c.txt", "/w/p/b c.txt", true);
        row("nur der Name, Punkt am Ende", "b.txt.", "/w/p/b.txt", true);
        row("nur der Name, anderes Verzeichnis", "b.txt", "/w/p/b.txt", false, "/w/q");
        row("nur der Name, Verzeichnis darunter", "b.txt", "/w/p/q/b.txt", false);
        row("nur der Name, Verzeichnis unbekannt", "b.txt", "/w/p/b.txt", false, "");
        row("Home allein", "~", "/w/p/~", false);
        row("Doppelpunkt im Namen", "a.txt:x", "/w/p/a.txt:x", !win);
        row("wie ein Laufwerk", "C:x.txt", "/w/p/C:x.txt", !win);
        // Arbeitsverzeichnis im Netz: Ohne die Sperre ergäbe eines der beiden Ziele „gleich“.
        for (const char *target : {"/server/w/b.txt", "//server/w/b.txt"})
            for (const char *text : {"b.txt", "./b.txt"})
                QTest::newRow((os + "Verzeichnis im Netz, " + text + " gegen " + target).constData())
                    << int(p) << QString::fromLatin1(text) << QString::fromLatin1(target)
                    << QStringLiteral("//server/w") << false;
        row("nur der Name, Grossschreibung", "B.txt", "/w/p/b.txt", false);
        row("Punkt", ".", "/w/p", false);
        row("zwei Punkte", "..", "/w", false);
        row("drei Punkte", "...", "/w/p", false);
        row("Web-Adresse", "https://example.com/a/b.txt", "/a/b.txt", false);
        row("Adresse mit Rechner", "file://localhost/a/b.txt", "/a/b.txt", false);
        row("nur der Anfang", root + "/a/b", "/a/b.txt", false);
        row("Gross- und Kleinschreibung", root + "/a/B.txt", "/a/b.txt", false);
        row("Unicode-Form", root + QStringLiteral("/a/U\u0308.txt"), QStringLiteral("/a/\u00DC.txt"), false);
        row("Text davor", "siehe " + root + "/a/b.txt", "/a/b.txt", false);
        row("Leerzeichen am Anfang", " " + root + "/a/b.txt", "/a/b.txt", false);
        row("Leerzeichen am Ende", root + "/a/b.txt ", "/a/b.txt", false);
        row("verstecktes Zeichen", root + QStringLiteral("/a/b\u200B.txt"), "/a/b.txt", false);
        row("Richtungsumkehr", root + QStringLiteral("/a/\u202Eb.txt"), "/a/b.txt", false);
        row("leer", "", "/a/b.txt", false);
    }
    QTest::newRow("Windows, Gegenstriche") << int(P::Windows) << QStringLiteral("C:\\a\\b.txt")
                                           << QStringLiteral("C:/a/b.txt") << QStringLiteral("C:/w") << true;
    QTest::newRow("Windows, anderes Laufwerk") << int(P::Windows) << QStringLiteral("D:/a/b.txt")
                                               << QStringLiteral("C:/a/b.txt") << QStringLiteral("C:/w") << false;
    const QString home = QDir::homePath();
#ifdef Q_OS_WIN
    const P host = P::Windows;
#else
    const P host = P::MacOS;
#endif
    QTest::newRow("Home-Verzeichnis") << int(host) << QStringLiteral("~/a b.txt") << home + QStringLiteral("/a b.txt")
                                      << QString() << true;
    QTest::newRow("Home-Verzeichnis allein") << int(host) << QStringLiteral("~") << home << QString() << true;
}

void TestLinkDetector::textNamesFilePerPlatform() {
    QFETCH(int, platform);
    QFETCH(QString, text);
    QFETCH(QString, path);
    QFETCH(QString, cwd);
    QFETCH(bool, same);
    QCOMPARE(textNamesFile(text, path, cwd, FileManagerReveal::Platform(platform)), same);
}

void TestLinkDetector::processDirectoryNeverDecides() {
    // An der echten Platte: Der Prozess steht in einem Ordner, in dem es das Genannte GIBT. Ein Link
    // darf daraus nie werden, denn die Sitzung steht woanders oder ihr Verzeichnis ist unbekannt.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString base = QFileInfo(dir.path()).canonicalFilePath();
    QVERIFY(QDir(base).mkpath(QStringLiteral("prozess/unter")));
    QVERIFY(QDir(base).mkpath(QStringLiteral("sitzung")));
    QFile file(base + QStringLiteral("/prozess/unter/x.txt"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.close();
    const QString before = QDir::currentPath();
    const auto restore = qScopeGuard([&before] { QDir::setCurrent(before); });
    QVERIFY(QDir::setCurrent(base + QStringLiteral("/prozess")));
    const QString session = base + QStringLiteral("/sitzung");

    QVERIFY(QFileInfo::exists(QStringLiteral("unter/x.txt")));
    for (const QString &cwd : {QString(), session}) QVERIFY(detect(QStringLiteral("unter/x.txt"), cwd).isEmpty());
#ifdef Q_OS_WIN
    const QString drive = base.left(2);
    QCOMPARE(drive.at(1), QLatin1Char(':'));
    const QString driveRelative = drive + QStringLiteral("unter\\x.txt");
    const QString rootRelative = QDir::toNativeSeparators(file.fileName()).mid(2);
    // Vorbedingung: Beide Formen findet Windows vom Prozess aus. Sonst bewiese der Rest nichts.
    QVERIFY(QFileInfo::exists(driveRelative));
    QVERIFY(QFileInfo::exists(rootRelative));
    for (const QString &cwd : {QString(), session, base + QStringLiteral("/prozess")})
        QVERIFY2(detect(driveRelative, cwd).isEmpty(), qPrintable(cwd));
    QVERIFY(detect(rootRelative, QString()).isEmpty());
    QVERIFY(detect(rootRelative, QStringLiteral("/c/ordner")).isEmpty());
    const auto spans = detect(rootRelative, session);
    QCOMPARE(spans.size(), qsizetype(1));
    QCOMPARE(QFileInfo(spans.first().target).canonicalFilePath(), QFileInfo(file.fileName()).canonicalFilePath());
#endif
}

void TestLinkDetector::barewordFileInCwd() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QFile fh(dir.filePath(QStringLiteral("README.md")));
    QVERIFY(fh.open(QIODevice::WriteOnly)); fh.close();
    // Ein Wort ohne Slash ist nur „pathish", wenn es existiert — hier tut es das.
    // (looksPathish verlangt einen Trenner; ein bareword erreicht die Existenzprüfung
    //  daher NICHT. Dieser Test dokumentiert die bewusste Grenze: bareword ⇒ kein Link.)
    QVERIFY(detect(QStringLiteral("siehe README.md"), dir.path()).isEmpty());
}

void TestLinkDetector::sessionRefsByTheirText_data() {
    QTest::addColumn<QString>("line");
    QTest::addColumn<QStringList>("refs");
    const auto row = [](const char *line, const QStringList &refs = {}) { QTest::newRow(line) << QString::fromUtf8(line) << refs; };
    // Verweise
    row("#19", {"#19"});
    row("Worker #19 ist fertig", {"#19"});
    row("an #2, #3 und #4.", {"#2", "#3", "#4"});
    row("(#19) [#20] \"#21\" „#22“ `#23` *#24*", {"#19", "#20", "#21", "#22", "#23", "#24"});
    row("fragen Sie #19!", {"#19"});
    row("#19: fertig", {"#19"});
    row("Ergebnis von #19", {"#19"});
    row("│#19│", {"#19"});
    row("✅#19 \xF0\x9F\x98\x80#20", {"#19", "#20"});
    row("#19 – #20", {"#19", "#20"});
    row("Tester #4", {"#4"});
    row("Kein Fehler. #19 prüft weiter", {"#19"});
    row("#19's Bericht", {});
    // Andere Nummern
    for (const char *s : {"QTMUX-219", "QTMUX-#219", "C#7", "repo#12", "owner/repo#12", "#112233", "#1a2b3c", "#12ab", "color=#123", "##19", "#19#", "#",
                          "# 19", "#0", "#07", "#123456", "#99999999999999999999", "#19-fix", "#19.5", "#19_x", "#19%", "#19/2", "&#19;",
                          "https://example.com/a#12", "https://example.com/?a=(#12)", "foo://x/,#12", "docs/a.md#12", "a/#12", "[Ziel](#12)",
                          "PR #12", "pr #12", "PRs #12, #13 und #14", "Issue #12", "issue: #12", "issues #12/#13", "Pull Request #12", "Merge request (#12)",
                          "Ticket #12", "Fixes #12", "closes #12", "Aufträge #12 und #13", "Zeile #12", "build #12", "Frage #12",
                          "PR `#12`", "PR **#12**", "**PR:** #12", "**PR**: #12", "Issue \"#12\"", "PR „#12“", "PRs `#12`, `#13`", "Nr. #12"})
        row(s);
}

void TestLinkDetector::sessionRefsByTheirText() {
    QFETCH(QString, line);
    QFETCH(QStringList, refs);
    QStringList got;
    for (const Span &s : sessionRefs(line)) {
        QCOMPARE(s.kind, Span::Session);
        QCOMPARE(line.mid(s.start, s.length), s.target);
        QVERIFY(sessionNumber(s.target) > 0);
        got << s.target;
    }
    QCOMPARE(got, refs);
    for (const Span &s : detect(line)) QVERIFY(s.kind != Span::Session);      // die übrige Erkennung bleibt, wie sie war
}

void TestLinkDetector::aListOfNumbersStaysCheap() {
    // Fremder Text, an dem ein Ausdruck mit verschachtelten Wiederholungen hängen bliebe.
    for (const QString &part : {QStringLiteral("#1 "), QStringLiteral("#1  ,  "), QStringLiteral("#1 und "), QStringLiteral("x"), QStringLiteral(" ")}) {
        const QString line = QLatin1Char('!') + part.repeated(4000) + QStringLiteral("!#5");
        QElapsedTimer clock;
        clock.start();
        const auto refs = sessionRefs(line, line.size() - 1);
        QCOMPARE(refs.size(), 1);
        QCOMPARE(refs.first().target, QStringLiteral("#5"));
        QVERIFY2(clock.elapsed() < 1000, qPrintable(QString::number(clock.elapsed())));
    }
    QVERIFY(sessionRefs(QStringLiteral("an #19 und #20"), 2).isEmpty());
    QCOMPARE(sessionRefs(QStringLiteral("an #19 und #20"), 3).size(), 1);
}

void TestLinkDetector::aSessionNeverReachesTheSystem() {
    for (const auto p : {FileManagerReveal::Platform::MacOS, FileManagerReveal::Platform::Windows, FileManagerReveal::Platform::Linux})
        for (const char *t : {"#19", "https://example.com/x", "/tmp"})
            QVERIFY(urlToOpen(QString::fromLatin1(t), Span::Session, p).isEmpty());
}

void TestLinkDetector::multipleSpansOrdered() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QFile fh(dir.filePath(QStringLiteral("a.txt")));
    QVERIFY(fh.open(QIODevice::WriteOnly)); fh.close();

    const auto s = detect(QStringLiteral("./a.txt und https://x.io/y"), dir.path());
    QCOMPARE(s.size(), 2);
    QVERIFY(s[0].start < s[1].start);
    QCOMPARE(s[0].kind, Span::FilePath);
    QCOMPARE(s[1].kind, Span::Url);
}

QTEST_MAIN(TestLinkDetector)
#include "tst_linkdetector.moc"
