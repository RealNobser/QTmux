// QTMUX-171: Aus gezogenen Adressen den Text der Eingabezeile machen: nur Dateien, nichts
// nachsehen, Grenzen mit Ablehnung, alles oder nichts.
#include <QtTest>

#ifdef QTMUX_COUNT_FILE_ACCESS
#include <private/qabstractfileengine_p.h>
#endif

#include "DropText.h"
#include "TestSpeaks.h"

using namespace qtmux;
using droptext::Os;
using pathreader::Target;
using shellquote::Style;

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
    static Target to(Style s, pathreader::Why why = pathreader::Why::LineNotEmpty)
    {
        Target t;
        t.accepts = true;
        t.style = s;
        t.why = s == Style::Strict ? why : pathreader::Why::Free;
        return t;
    }
    /// Ein absoluter Pfad dieses Systems.
    static QString abs(const QString &rest)
    {
        return droptext::hostOs() == Os::Windows ? QStringLiteral("C:/") + rest : QStringLiteral("/") + rest;
    }

private slots:
    void filesBecomeWords()
    {
        const auto quoted = droptext::fromPaths({"/a/eins.txt", "/a/zwei drei", "/a/Jörg's"}, to(Style::Posix), Os::Unix);
        QCOMPARE(quoted.text, QStringLiteral("/a/eins.txt '/a/zwei drei' '/a/Jörg'\\''s' "));
        // Streng: ohne jede Maskierung, ein Windows-Pfad mit `/`.
        const auto plain = droptext::fromPaths({"C:\\Users\\Jörg\\b.txt", "\\\\srv\\x"}, to(Style::Strict), Os::Windows);
        QVERIFY2(plain.ok(), qPrintable(plain.error));
        QCOMPARE(plain.text, QStringLiteral("C:/Users/Jörg/b.txt //srv/x "));
        // Dieses System, von der Adresse her.
        const auto here = droptext::fromUrls({f(abs("a/zwei"))}, to(Style::Strict));
        QCOMPARE(here.text, abs("a/zwei") + QLatin1Char(' '));
        const auto local = droptext::fromUrls({QUrl("file://localhost/" + (droptext::hostOs() == Os::Windows ? QString("C:/a") : QString("a")))}, to(Style::Strict));
        QVERIFY2(local.ok() && !local.text.contains("localhost"), qPrintable(local.error));
    }

    /// Der Satz nennt das Stück des Pfads, das ihn auslöst, den wahren Grund und den Weg.
    void refusalsNamePieceReasonAndWay()
    {
        using pathreader::Why;
        const auto say = [](const char *path, Why why) { return droptext::fromPaths({QString::fromUtf8(path)}, to(Style::Strict, why), Os::Unix).error; };
        const QString folder = say("/Eigene Dateien/x.txt", Why::LineNotEmpty);
        QVERIFY2(folder.contains("„Eigene Dateien“") && !folder.contains("x.txt") && folder.contains("Strg+C"), qPrintable(folder));
        QVERIFY(say("/a b", Why::NoShellMarks).contains("Shell-Integration"));
        QVERIFY(say("/a b", Why::OtherProgram).contains("Gerade liest ein Programm"));
        QVERIFY(say("/a b", Why::ShellUnknown).contains("kennt QTmux nicht"));
        QVERIFY(say("/ab", Why::NoShellMarks).isEmpty());
        for (const Why why : {Why::OtherProgram, Why::LineNotEmpty, Why::NoShellMarks}) {
            Target t = to(Style::Strict, why);
            t.accepts = false;
            const auto r = droptext::fromPaths({"/ab"}, t, Os::Unix);
            QVERIFY(!r.ok() && r.text.isEmpty());
            QCOMPARE(r.error.contains("keine Einfügung erwartet"), why == Why::OtherProgram);
        }
    }

    /// Nichts wird angesehen: kein Zugriff auf das Dateisystem, auch nicht für einen Netzpfad.
    void nothingIsLookedAt()
    {
#ifndef QTMUX_COUNT_FILE_ACCESS
        QSKIP("Diese Qt-Installation bringt die private Schnittstelle zum Mitzählen nicht mit.");
#else
        CountingHandler disk;
        QFileInfo(QStringLiteral("/gibt/es/nicht")).exists();
        QVERIFY(disk.calls > 0);   // Positivkontrolle: Die Attrappe sieht Zugriffe
        disk.calls = 0;
        droptext::fromUrls({f(abs("gibt/es nicht")), QUrl("file://server.invalid/freigabe/a%20b")}, to(Style::Posix));
        droptext::fromUrls({f(abs("gibt/esnicht"))}, to(Style::Strict));
        droptext::fromPaths({"\\\\server.invalid\\freigabe\\a b"}, to(Style::PowerShell), Os::Windows);
        QVERIFY2(disk.calls == 0, qPrintable(disk.last));
#endif
    }

    void onlyFilesOfThisComputer()
    {
        for (const char *u : {"https://example.org/bild.png", "http://x/", "ftp://x/y", "smb://server/x", "data:,x", "javascript:1", ""}) {
            // Auch neben einer Datei: alles oder nichts.
            const auto r = droptext::fromUrls({f(abs("a")), QUrl(QString::fromLatin1(u))}, to(Style::Posix));
            QVERIFY2(!r.ok(), u);
            QVERIFY(r.text.isEmpty());
        }
        QVERIFY(!droptext::fromUrls({}, to(Style::Posix)).ok());
        const auto remote = droptext::fromUrls({QUrl("file://server.invalid/freigabe/a")}, to(Style::Strict));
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
            const auto r = droptext::fromUrls(m.urls(), to(Style::Posix));
            QVERIFY2(!r.ok() && r.text.isEmpty(), u);
        }
        for (const char *p : {"-rf", "a", "", "./a", "~/x"}) {
            QVERIFY2(!droptext::fromPaths({p}, to(Style::Posix), Os::Unix).ok(), p);
            QVERIFY2(!droptext::fromPaths({p}, to(Style::PowerShell), Os::Windows).ok(), p);
        }
        for (const char *p : {"C:", "C:a", "\\a", "/a", "\\\\", "1:\\a"}) QVERIFY2(!droptext::isAbsolute(p, Os::Windows), p);
        for (const char *p : {"C:\\a", "c:/a", "\\\\srv\\x", "//srv/x"}) QVERIFY2(droptext::isAbsolute(p, Os::Windows), p);
    }

    void namesThatDoNotFitAreNamed()
    {
        const auto nl = droptext::fromPaths({"/a", "/x/bö\nse"}, to(Style::Posix), Os::Unix);
        QVERIFY(!nl.ok() && nl.text.isEmpty());
        QVERIFY2(nl.error.contains(QStringLiteral("bö\uFFFDse")) && !nl.error.contains(QLatin1Char('\n')), qPrintable(nl.error));
        const auto esc = droptext::fromPaths({"/x/a\x1b[201~\rrm"}, to(Style::Posix), Os::Unix);
        QVERIFY(!esc.ok() && !esc.error.contains(QLatin1Char('\x1b')));
        const auto bidi = droptext::fromPaths({QStringLiteral("/x/a\u200fb\u061c")}, to(Style::Posix), Os::Unix);
        QVERIFY(!bidi.ok() && !bidi.error.contains(QChar(0x200F)) && !bidi.error.contains(QChar(0x061C)));
        // Gemessen: `QUrl` macht aus Bytes, die kein UTF-8 sind, still U+FFFD, und aus `%00` ein Nullzeichen.
        const QString root = droptext::hostOs() == Os::Windows ? QStringLiteral("file:///C:/") : QStringLiteral("file:///");
        QCOMPARE(QUrl(root + "a%FF").toLocalFile().right(2), QStringLiteral("a\uFFFD"));
        for (const char *bad : {"a%FF.txt", "a%00b", "a%0Ab", "%ED%A0%80"})
            QVERIFY2(!droptext::fromUrls({QUrl(root + QLatin1String(bad))}, to(Style::Posix)).ok(), bad);
    }

    void limitsRefuseInsteadOfCutting()
    {
        QStringList many;
        for (int i = 0; i < droptext::kMaxFiles; ++i) many << QStringLiteral("/%1").arg(i);
        QVERIFY(droptext::fromPaths(many, to(Style::Posix), Os::Unix).ok());
        many << "/mehr";
        const auto r = droptext::fromPaths(many, to(Style::Posix), Os::Unix);
        QVERIFY(!r.ok() && r.text.isEmpty());
        QVERIFY(r.error.contains(QString::number(droptext::kMaxFiles)));
        const QString longName(droptext::kMaxTextBytes / 2 - 10, QLatin1Char('x'));
        QVERIFY(droptext::fromPaths({"/" + longName}, to(Style::Posix), Os::Unix).ok());
        QVERIFY(!droptext::fromPaths({"/" + longName, "/a" + longName, "/" + QString(100, 'b')}, to(Style::Posix), Os::Unix).ok());
        // Gezählt werden Bytes; wo zeilenweise gelesen wird, gilt eine eigene Grenze.
        QVERIFY(!droptext::fromPaths({"/" + QString(droptext::kMaxTextBytes / 2, QChar(0xFC))}, to(Style::Posix), Os::Unix).ok());
        Target line = to(Style::Posix);
        line.maxBytes = 10;
        QVERIFY(droptext::fromPaths({"/12345678"}, line, Os::Unix).ok());
        QVERIFY(!droptext::fromPaths({"/123456789"}, line, Os::Unix).ok());
    }
};

QTEST_GUILESS_MAIN(TestDropText)
#include "tst_droptext.moc"
