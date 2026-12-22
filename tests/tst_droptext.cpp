// QTMUX-171: Aus gezogenen Adressen den Text der Eingabezeile machen: nur Dateien, nichts
// nachsehen, Grenzen mit Ablehnung, alles oder nichts.
#include <QtTest>

#include "DropText.h"

using namespace qtmux;
using shellquote::Style;

class TestDropText : public QObject {
    Q_OBJECT
    static QUrl f(const QString &p) { return QUrl::fromLocalFile(p); }

private slots:
    void filesBecomeWords()
    {
        const droptext::Result r = droptext::fromUrls({f("/a/eins.txt"), f("/a/zwei drei"), f("/a/Jörg's")}, Style::Posix);
        QVERIFY2(r.ok(), qPrintable(r.error));
#ifndef Q_OS_WIN
        QCOMPARE(r.text, QStringLiteral("/a/eins.txt '/a/zwei drei' '/a/Jörg'\\''s' "));
#endif
        QVERIFY(!r.text.contains(QLatin1Char('\r')) && !r.text.contains(QLatin1Char('\n')));
        // Es gibt sie nicht, und das stört nicht: QTmux sieht nicht nach.
        QVERIFY(droptext::fromUrls({f("/gibt/es/nicht")}, Style::Unknown).ok());
        QVERIFY(droptext::fromUrls({QUrl("file://localhost/a/b")}, Style::Unknown).text.count("localhost") == 0);
    }

    /// Ein Netzpfad bleibt Text. Zeitmessung statt Annahme: Nachsehen dauerte bei einem Rechner, den
    /// es nicht gibt, Sekunden.
    void networkPathsAreNotTouched()
    {
        QElapsedTimer t;
        t.start();
        const droptext::Result r = droptext::fromUrls({QUrl("file://server.invalid/freigabe/a%20b")}, Style::Posix);
        QVERIFY(r.ok());
        QVERIFY(r.text.contains(QLatin1String("server.invalid")) && r.text.contains(QLatin1String("a b")));
        QVERIFY(t.elapsed() < 500);
    }

    void onlyFiles()
    {
        for (const char *u : {"https://example.org/bild.png", "http://x/", "ftp://x/y", "smb://server/x", "data:,x", "javascript:1", ""}) {
            // Auch neben einer Datei: alles oder nichts.
            const droptext::Result r = droptext::fromUrls({f("/a"), QUrl(QString::fromLatin1(u))}, Style::Posix);
            QVERIFY2(!r.ok(), u);
            QVERIFY(r.text.isEmpty());
        }
        QVERIFY(!droptext::fromUrls({}, Style::Posix).ok());
    }

    void namesThatDoNotFitAreNamed()
    {
        const droptext::Result nl = droptext::fromUrls({f("/a"), f("/x/bö\nse")}, Style::Posix);
        QVERIFY(!nl.ok() && nl.text.isEmpty());
        QVERIFY2(nl.error.contains(QStringLiteral("bö\uFFFDse")) && !nl.error.contains(QLatin1Char('\n')), qPrintable(nl.error));
        const droptext::Result esc = droptext::fromUrls({f("/x/a\x1b[201~\rrm")}, Style::Posix);
        QVERIFY(!esc.ok() && !esc.error.contains(QLatin1Char('\x1b')));
        QVERIFY(!droptext::fromUrls({f("/x/$a")}, Style::Unknown).ok());
        QVERIFY(droptext::fromUrls({f("/x/$a")}, Style::Posix).ok());
    }

    void limitsRefuseInsteadOfCutting()
    {
        QList<QUrl> many;
        for (int i = 0; i < droptext::kMaxFiles; ++i) many << f(QStringLiteral("/%1").arg(i));
        QVERIFY(droptext::fromUrls(many, Style::Posix).ok());
        many << f("/mehr");
        const droptext::Result r = droptext::fromUrls(many, Style::Posix);
        QVERIFY(!r.ok() && r.text.isEmpty());
        QVERIFY(r.error.contains(QString::number(droptext::kMaxFiles)));
        const QString longName(droptext::kMaxTextBytes / 2 - 10, QLatin1Char('x'));
        QVERIFY(droptext::fromUrls({f("/" + longName)}, Style::Posix).ok());
        QVERIFY(!droptext::fromUrls({f("/" + longName), f("/a" + longName), f("/" + QString(100, 'b'))}, Style::Posix).ok());
        // Gezählt werden Bytes, und cmd hat eine eigene, kleinere Grenze.
        QVERIFY(!droptext::fromUrls({f("/" + QString(droptext::kMaxTextBytes / 2, QChar(0xFC)))}, Style::Posix).ok());
        QVERIFY(!droptext::fromUrls({f("/" + longName)}, Style::Cmd).ok());
    }

    /// cmd: je Name ein `%` ist erlaubt, zwei in einer Zeile ergäben zusammen `%…%`.
    void percentAcrossFiles()
    {
        QVERIFY(droptext::fromUrls({f("/50%")}, Style::Cmd).ok());
        QVERIFY(!droptext::fromUrls({f("/50%"), f("/60%")}, Style::Cmd).ok());
        QVERIFY(droptext::fromUrls({f("/50%"), f("/60%")}, Style::Posix).ok());
    }
};

QTEST_GUILESS_MAIN(TestDropText)
#include "tst_droptext.moc"
