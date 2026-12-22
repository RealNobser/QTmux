// QTMUX-171: Aus gezogenen Adressen den Text der Eingabezeile machen: nur Dateien, nichts
// nachsehen, Grenzen mit Ablehnung, alles oder nichts.
#include <QtTest>

#ifdef QTMUX_COUNT_FILE_ACCESS
#include <private/qabstractfileengine_p.h>
#endif

#include "DropText.h"
#include "SkipSummary.h"
#include "TestSpeaks.h"

using namespace qtmux;
using droptext::Os;
using pathreader::Target;

#ifdef QTMUX_COUNT_FILE_ACCESS
namespace {
/// Zählt jeden Zugriff auf das Dateisystem, den Qt in diesem Programm macht.
class CountingHandler : public QAbstractFileEngineHandler {
public:
    std::unique_ptr<QAbstractFileEngine> create(const QString &name) const override
    {
        ++calls;
        last = name;
        return {};   // nur zählen, das echte Dateisystem antwortet
    }
    mutable int calls = 0;
    mutable QString last;
};
}  // namespace
#endif

class TestDropText : public QObject {
    Q_OBJECT
    static QUrl f(const QString &p) { return QUrl::fromLocalFile(p); }
    static Target yes()
    {
        Target t;
        t.accepts = true;
        t.why = pathreader::Why::Accepted;
        return t;
    }
    /// Ein absoluter Pfad dieses Systems.
    static QString abs(const QString &rest)
    {
        return droptext::hostOs() == Os::Windows ? QStringLiteral("C:/") + rest : QStringLiteral("/") + rest;
    }

    SkipSummary m_summary;

private slots:
    void textThatOnlyNamesTheFiles()
    {
        const QList<QUrl> two{QUrl("file:///home/ich/a%20b.png"), QUrl("file:///home/ich/\xC3\xA4.txt")};
        for (const char *t : {"/home/ich/a b.png", "a b.png", "file:///home/ich/a%20b.png", "file:///home/ich/a b.png", "/home/ich/a b.png\n/home/ich/\xC3\xA4.txt\n", "file:///home/ich/%C3%A4.txt\r\n",
                              "a b.png\r\xC3\xA4.txt", "a\xCC\x88.txt", "\"/home/ich/a b.png\"", "'a b.png'", "file://localhost/home/ich/a%20b.png"})
            QVERIFY2(droptext::onlyNames(QString::fromUtf8(t), two), t);
        for (const char *t : {"", "\n", "geheim", "/home/ich/a b.png geheim", "a b.png\ngeheim", "/home/ich"}) QVERIFY2(!droptext::onlyNames(QString::fromUtf8(t), two), t);
        QVERIFY(droptext::onlyNames("~/x.png", {QUrl::fromLocalFile(QDir::homePath() + "/x.png")}));
        QVERIFY(droptext::onlyNames("C:\\bilder\\a.png", {QUrl("file:///C:/bilder/a.png")}) == (droptext::hostOs() == droptext::Os::Windows));
    }

    void init() { m_summary.caseStarted(); }
    void cleanupTestCase() { m_summary.print("test_droptext"); }

    void filesBecomeWords()
    {
        const auto quoted = droptext::fromPaths({"/a/eins.txt", "/a/zwei drei"}, yes(), Os::Unix);
        QCOMPARE(quoted.text, QStringLiteral("/a/eins.txt '/a/zwei drei' "));
        // Ein Windows-Pfad steht mit `/` da.
        const auto plain = droptext::fromPaths({"C:\\Users\\Jörg\\b c.txt", "\\\\srv\\x"}, yes(), Os::Windows);
        QVERIFY2(plain.ok(), qPrintable(plain.error));
        QCOMPARE(plain.text, QStringLiteral("'C:/Users/Jörg/b c.txt' //srv/x "));
        // Dieses System, von der Adresse her.
        const auto here = droptext::fromUrls({f(abs("a/zwei"))}, yes());
        QCOMPARE(here.text, abs("a/zwei") + QLatin1Char(' '));
        const auto local = droptext::fromUrls({QUrl("file://localhost/" + (droptext::hostOs() == Os::Windows ? QString("C:/a") : QString("a")))}, yes());
        QVERIFY2(local.ok() && !local.text.contains("localhost"), qPrintable(local.error));
    }

    /// Der Satz nennt das Stück des Pfads und das Zeichen, an dem es liegt, und wie es geht.
    void refusalsSayWhatIsWrong()
    {
        const auto say = [](const char *path, Os os = Os::Unix) { return droptext::fromPaths({QString::fromUtf8(path)}, yes(), os).error; };
        const QString paren = say("/x/Datei (1).pdf");
        QVERIFY2(paren.contains("„Datei (1).pdf“") && paren.contains("Zeichen (") && paren.contains("umbenennen"), qPrintable(paren));
        const QString folder = say("/Fotos & mehr/x.png");
        QVERIFY2(folder.contains("„Fotos & mehr“") && folder.contains("Zeichen &") && !folder.contains("x.png"), qPrintable(folder));
        const QString win = say("C:\\Program Files (x86)\\a.txt", Os::Windows);
        QVERIFY2(win.contains("„Program Files (x86)“") && win.contains("Zeichen ("), qPrintable(win));
        for (const char *p : {"/a -rf", "/ordner /x", "/a .b"}) QVERIFY2(say(p).contains("Leerzeichen") && say(p).contains("umbenennen"), p);
        QVERIFY(say("/ab c").isEmpty());
        QVERIFY(say("/a/../b").contains("„..“") && !say("/a/../b").contains("Leerzeichen"));
        // Nimmt niemand an, sagt der Satz, was fehlt.
        QStringList reasons;
        for (const pathreader::Why why : {pathreader::Why::NoShellMarks, pathreader::Why::NotAsked, pathreader::Why::ReaderHidden, pathreader::Why::InputHidden}) {
            Target t;
            t.why = why;
            const auto r = droptext::fromPaths({"/ab"}, t, Os::Unix);
            QVERIFY(!r.ok() && r.text.isEmpty() && !reasons.contains(r.error));
            reasons << r.error;
        }
        QVERIFY(reasons.at(0).contains("Shell-Integration") && !reasons.at(1).contains("Shell-Integration") && reasons.at(2).contains("anfordert"));
    }

    /// Nichts wird angesehen: kein Zugriff auf das Dateisystem, auch nicht für einen Netzpfad.
    void nothingIsLookedAt()
    {
#ifndef QTMUX_COUNT_FILE_ACCESS
        SKIP_WITH_REASON("Diese Qt-Installation bringt die private Schnittstelle zum Mitzählen nicht mit.");
#else
        CountingHandler disk;
        QFileInfo(QStringLiteral("/gibt/es/nicht")).exists();
        QVERIFY(disk.calls > 0);   // Positivkontrolle: Die Attrappe sieht Zugriffe
        disk.calls = 0;
        droptext::fromUrls({f(abs("gibt/es nicht")), QUrl("file://server.invalid/freigabe/a%20b")}, yes());
        droptext::fromUrls({f(abs("gibt/esnicht"))}, yes());
        droptext::fromPaths({"\\\\server.invalid\\freigabe\\a b"}, yes(), Os::Windows);
        QVERIFY2(disk.calls == 0, qPrintable(disk.last));
#endif
    }

    void onlyFilesOfThisComputer()
    {
        for (const char *u : {"https://example.org/bild.png", "http://x/", "ftp://x/y", "smb://server/x", "data:,x", "javascript:1", ""}) {
            // Auch neben einer Datei: alles oder nichts.
            const auto r = droptext::fromUrls({f(abs("a")), QUrl(QString::fromLatin1(u))}, yes());
            QVERIFY2(!r.ok(), u);
            QVERIFY(r.text.isEmpty());
        }
        QVERIFY(!droptext::fromUrls({}, yes()).ok());
        const auto remote = droptext::fromUrls({QUrl("file://server.invalid/freigabe/a")}, yes());
        QCOMPARE(remote.ok(), droptext::hostOs() == Os::Windows);
        if (!remote.ok()) QVERIFY(remote.error.contains("server.invalid"));
    }

    /// Z6: Nur absolute Pfade, denn `-rf` bliebe auch in Anführungszeichen eine Option. Die Quelle setzt
    /// die Adressliste hier selbst.
    void namesAreNeverOptions()
    {
        for (const char *u : {"file:-rf", "file:a/b", "file:", "file:///a#b", "file:///a?b", "file:///a#"}) {
            QMimeData m;
            m.setData("text/uri-list", QByteArray(u) + "\r\n");
            const auto r = droptext::fromUrls(m.urls(), yes());
            QVERIFY2(!r.ok() && r.text.isEmpty(), u);
        }
        for (const char *p : {"-rf", "a", "", "./a", "~/x"}) {
            QVERIFY2(!droptext::fromPaths({p}, yes(), Os::Unix).ok(), p);
            QVERIFY2(!droptext::fromPaths({p}, yes(), Os::Windows).ok(), p);
        }
        for (const char *p : {"C:", "C:a", "\\a", "/a", "\\\\", "1:\\a"}) QVERIFY2(!droptext::isAbsolute(p, Os::Windows), p);
        for (const char *p : {"C:\\a", "c:/a", "\\\\srv\\x", "//srv/x"}) QVERIFY2(droptext::isAbsolute(p, Os::Windows), p);
    }

    void namesThatDoNotFitAreNamed()
    {
        const auto nl = droptext::fromPaths({"/a", "/x/bö\nse"}, yes(), Os::Unix);
        QVERIFY(!nl.ok() && nl.text.isEmpty());
        QVERIFY2(nl.error.contains(QStringLiteral("bö\uFFFDse")) && !nl.error.contains(QLatin1Char('\n')), qPrintable(nl.error));
        const auto esc = droptext::fromPaths({"/x/a\x1b[201~\rrm"}, yes(), Os::Unix);
        QVERIFY(!esc.ok() && !esc.error.contains(QLatin1Char('\x1b')));
        const auto bidi = droptext::fromPaths({QStringLiteral("/x/a\u200fb\u061c")}, yes(), Os::Unix);
        QVERIFY(!bidi.ok() && !bidi.error.contains(QChar(0x200F)) && !bidi.error.contains(QChar(0x061C)));
        // Gemessen: `QUrl` macht aus Bytes, die kein UTF-8 sind, still U+FFFD, und aus `%00` ein Nullzeichen.
        const QString root = droptext::hostOs() == Os::Windows ? QStringLiteral("file:///C:/") : QStringLiteral("file:///");
        QCOMPARE(QUrl(root + "a%FF").toLocalFile().right(2), QStringLiteral("a\uFFFD"));
        for (const char *bad : {"a%FF.txt", "a%00b", "a%0Ab", "%ED%A0%80"})
            QVERIFY2(!droptext::fromUrls({QUrl(root + QLatin1String(bad))}, yes()).ok(), bad);
    }

    void limitsRefuseInsteadOfCutting()
    {
        QStringList many;
        for (int i = 0; i < droptext::kMaxFiles; ++i) many << QStringLiteral("/%1").arg(i);
        QVERIFY(droptext::fromPaths(many, yes(), Os::Unix).ok());
        many << "/mehr";
        const auto r = droptext::fromPaths(many, yes(), Os::Unix);
        QVERIFY(!r.ok() && r.text.isEmpty());
        QVERIFY(r.error.contains(QString::number(droptext::kMaxFiles)));
        const QString longName(droptext::kMaxTextBytes / 2 - 10, QLatin1Char('x'));
        QVERIFY(droptext::fromPaths({"/" + longName}, yes(), Os::Unix).ok());
        QVERIFY(!droptext::fromPaths({"/" + longName, "/a" + longName, "/" + QString(100, 'b')}, yes(), Os::Unix).ok());
        // Gezählt werden Bytes; wo zeilenweise gelesen wird, gilt eine eigene Grenze.
        QVERIFY(!droptext::fromPaths({"/" + QString(droptext::kMaxTextBytes / 2, QChar(0xFC))}, yes(), Os::Unix).ok());
        Target line = yes();
        line.maxBytes = 10;
        QVERIFY(droptext::fromPaths({"/12345678"}, line, Os::Unix).ok());
        QVERIFY(!droptext::fromPaths({"/123456789"}, line, Os::Unix).ok());
    }
};

QTEST_GUILESS_MAIN(TestDropText)
#include "tst_droptext.moc"
