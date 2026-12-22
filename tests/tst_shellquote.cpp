// QTMUX-171: Pfade so schreiben, dass sie überall harmlos sind. Die Tabelle legt die Schreibweise
// fest, das Rücklesen an echten Shells prüft, dass sie stimmt: Es muss wieder genau der Name ankommen.
#include <QCoreApplication>
#include <QProcess>
#include <QStandardPaths>
#include <QtTest>

#include "ShellQuote.h"
#include "SkipSummary.h"
#include "TestSpeaks.h"

using namespace qtmux;
using shellquote::Refusal;

namespace {
/// Namen, die gehen; mit `/` davor.
QStringList goodNames()
{
    return {QStringLiteral("/einfach.txt"), QStringLiteral("/mit Leerzeichen"), QStringLiteral("/a  b"), QStringLiteral("/Foto - Kopie 2.png"),
            QStringLiteral("/Bildschirmfoto 2026-12-22 um 13.45.12.png"), QStringLiteral("/Screenshot 2026-12-22 at 1.45.12\u202fPM.png"),
            QStringLiteral("/Größe Übung.txt"), QStringLiteral("/日本語 テスト"), QStringLiteral("/a b/c d/e.txt"), QStringLiteral("/_x _y"),
            QStringLiteral("/geschu\u0308tzt\u00a0x"), QStringLiteral("/") + QString(3000, QLatin1Char('x')) + QStringLiteral(" y")};
}
}  // namespace

class TestShellQuote : public QObject {
    Q_OBJECT
    SkipSummary m_summary;

private slots:
    void init() { m_summary.caseStarted(); }
    void cleanupTestCase() { m_summary.print("test_shellquote"); }

    void table_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("text");   // leer = abgelehnt
        QTest::addColumn<int>("refusal");
        QTest::addColumn<QString>("what");
        const auto ok = [](const char *tag, const char *n, const char *t) {
            QTest::newRow(tag) << QString::fromUtf8(n) << QString::fromUtf8(t) << int(Refusal::None) << QString();
        };
        const auto no = [](const char *tag, const char *n, const char *what) {
            QTest::newRow(tag) << QString::fromUtf8(n) << QString() << int(Refusal::Character) << QString::fromUtf8(what);
        };
        const auto gap = [](const char *tag, const char *n) {
            QTest::newRow(tag) << QString::fromUtf8(n) << QString() << int(Refusal::Spacing) << QString();
        };
        ok("schlicht", "/a/b-1_c.txt", "/a/b-1_c.txt");
        ok("Windows mit /", "C:/a/b.txt", "C:/a/b.txt");
        ok("Netzpfad", "//srv/x", "//srv/x");
        ok("Umlaut", "/ü", "/ü");
        ok("Schrift", "/日本語", "/日本語");
        ok("Leerzeichen", "/a b", "'/a b'");
        ok("Leerzeichen im Ordner", "/a b/c", "'/a b/c'");
        ok("zwei Leerzeichen", "/a  b", "'/a  b'");
        ok("einzelner Bindestrich", "/Foto - Kopie.png", "'/Foto - Kopie.png'");
        ok("schmales Leerzeichen", "/1.45\u202fPM", "'/1.45\u202fPM'");
        // Zerfiele der Name in einer offenen Anführung, wäre das Wort danach etwas anderes.
        gap("Option", "/a -rf");
        gap("nach zwei Leerzeichen eine Option", "/a  -rf");
        gap("fremder Pfad", "/a /etc");
        gap("Ordner darüber", "/a ../b");
        gap("versteckte Datei", "/a .b");
        gap("Leerzeichen am Ende", "/a ");
        gap("Bindestrich am Ende", "/a -");
        gap("Akzent als erstes Zeichen des Worts", "/a \u0308b");
        const auto foreign = [](const char *tag, const char *n) {
            QTest::newRow(tag) << QString::fromUtf8(n) << QString() << int(Refusal::NotPlainPath) << QString();
        };
        foreign("relativ mit Strich", "-rf");
        foreign("Ordner darüber als Teil", "/a/../b");
        foreign("derselbe Ordner als Teil", "/a/./b");
        foreign("Ordner darüber am Ende", "/a/..");
        foreign("Gerät unter Windows", "//./COM1");
        ok("Punkte im Namen", "/a..b/...", "/a..b/...");
        // Der Doppelpunkt nur als Laufwerk.
        ok("Laufwerk mit Leerzeichen", "c:/a b", "'c:/a b'");
        no("Datenstrom", "C:/a.txt:geheim", ":");
        no("entfernter Rechner", "/x/b:c", ":");
        no("Wort mit Doppelpunkt", "/a b:c", ":");
        no("nach Leerzeichen", "/a :b", ":");
        no("zwei Buchstaben", "CD:/a", ":");
        no("Laufwerk anderer Schrift", "ä:/a", ":");
        // Striche, die PowerShell als „-“ liest, und Zeichen, aus denen eine alte Zeichentabelle etwas anderes macht.
        no("Halbgeviertstrich", "/a \u2013x", "\u2013");
        no("Geviertstrich", "/a\u2014b", "\u2014");
        no("waagerechter Strich", "/a\u2015b", "\u2015");
        no("Modifikator wie ein Apostroph", "/a\u02bcb", "\u02bc");
        no("Modifikator wie ^", "/a\u02c6b", "\u02c6");
        ok("japanisches Längenzeichen", "/ラーメン", "/ラーメン");
        no("Akzent am Anfang eines Namens", "/a/\u0308b", "\u0308");
        no("Apostroph", "/a'b", "'");
        no("Apostroph und Leerzeichen", "/Jörg's Büro", "'");
        no("Anführungszeichen", "/a\"b", "\"");
        no("Dollar", "/$HOME", "$");
        no("Kommando", "/$(id)", "$");
        no("Gravis", "/`id`", "`");
        no("Klammer", "/Datei (1).pdf", "(");
        no("Und", "/a & b", "&");
        no("Semikolon", "/a;b", ";");
        no("Ausruf", "/a!", "!");
        no("Stern", "/*", "*");
        no("Tilde", "~/x", "~");
        no("Rückstrich", "C:\\a", "\\");
        no("Prozent", "/100%", "%");
        no("Komma", "/a,b", ",");
        no("typografisch", "/‘a’", "‘");
        no("Emoji", "/a😀", "😀");
    }
    void table()
    {
        QFETCH(QString, name);
        QFETCH(QString, text);
        QFETCH(int, refusal);
        QFETCH(QString, what);
        const shellquote::Result r = shellquote::quote(name);
        QCOMPARE(int(r.refusal), refusal);
        QCOMPARE(r.text, text);
        QCOMPARE(r.what, what);
    }

    /// Die Liste ist kurz und positiv: Von ASCII steht genau das darin, dazu nur das Leerzeichen.
    void listIsExact()
    {
        QString ok, spaces;
        for (char32_t c = 0; c < 128; ++c) {
            if (shellquote::isPlain(c)) ok += QChar(c);
            if (shellquote::isSpace(c)) spaces += QChar(c);
        }
        QCOMPARE(ok, QStringLiteral("-./0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ_abcdefghijklmnopqrstuvwxyz"));
        QCOMPARE(spaces, QStringLiteral(" "));
        for (const char32_t c : {U'ü', U'ß', U'日', U'٣', char32_t(0x0308)}) QVERIFY(shellquote::isPlain(c));
        for (const char32_t c : {U'\u00a0', U'«', U'’', U'€', U'😀', char32_t(0xFE0F), char32_t(0xE0100), char32_t(0x180B), char32_t(0x02B0), char32_t(0x02FF)})
            QVERIFY(!shellquote::isPlain(c));
        for (const char32_t c : {char32_t(0x2003), char32_t(0x3000), char32_t(0x1680)}) QVERIFY(!shellquote::isSpace(c) && !shellquote::isPlain(c));
    }

    /// Der schlimmste Fall am echten Ablauf: In der Zeile steht schon eine offene Anführung. Dann
    /// zerfällt der Name in Wörter. Das erste nicht leere ist ein Stück des eigenen Pfads; kein weiteres beginnt mit
    /// `/`, `.` oder `-` (außer dem einzelnen Bindestrich), und nichts läuft.
    void brokenOpenQuoteStaysHarmless_data()
    {
        QTest::addColumn<QString>("shell");
        QTest::addColumn<QStringList>("args");
        QTest::newRow("sh") << "/bin/sh" << QStringList{"-c"};
        QTest::newRow("bash") << "bash" << QStringList{"--norc", "-c"};
        QTest::newRow("zsh") << "zsh" << QStringList{"-f", "-c"};
        QTest::newRow("dash") << "dash" << QStringList{"-c"};
        QTest::newRow("fish") << "fish" << QStringList{"--no-config", "-c"};
        QTest::newRow("pwsh") << "pwsh" << QStringList{"-NoProfile", "-Command"};
#ifdef Q_OS_WIN
        QTest::newRow("powershell") << "powershell" << QStringList{"-NoProfile", "-Command"};
#endif
    }
    void brokenOpenQuoteStaysHarmless()
    {
        QFETCH(QString, shell);
        QFETCH(QStringList, args);
        const QString exe = QStandardPaths::findExecutable(shell);
        if (exe.isEmpty()) SKIP_WITH_REASON(QStringLiteral("Die Shell „%1“ gibt es auf diesem Rechner nicht.").arg(shell));
        const QString call = (shell.contains("pwsh") || shell.contains("powershell") ? QStringLiteral("& '%1'") : QStringLiteral("'%1'"))
                                 .arg(QCoreApplication::applicationFilePath());
        QStringList names = goodNames();
        names.removeIf([](const QString &n) { return n.size() > 1000; });
        for (const QString &open : {QStringLiteral("'"), QStringLiteral("\"")})
            for (const QString &name : std::as_const(names)) {
                QProcess p;
                p.start(exe, args + QStringList{QStringLiteral("%1 --echo-args %2%3 %2").arg(call, open, shellquote::quote(name).text)});
                QVERIFY(p.waitForFinished(30000));
                QStringList got;
                for (const QByteArray &l : p.readAllStandardOutput().split('\n'))
                    if (l.startsWith("ARG:")) got << QString::fromUtf8(QByteArray::fromHex(l.mid(4).trimmed()));
                QVERIFY2(!got.isEmpty() && p.exitCode() == 0, qPrintable(name + p.readAllStandardError().left(200)));
                // PowerShell 7 macht aus der sofort wieder geschlossenen Anführung ein leeres Wort vorweg.
                while (got.size() > 1 && got.first().isEmpty()) got.removeFirst();
                for (qsizetype i = 1; i < got.size(); ++i) {
                    const QString w = got.at(i).trimmed();
                    QVERIFY2(w == QLatin1String("-") || !(w.startsWith('-') || w.startsWith('/') || w.startsWith('.')), qPrintable(got.join('|')));
                }
            }
    }

    /// Zeilenumbruch und Steuerzeichen: abgelehnt, in jeder Shell, nie bereinigt.
    void controlCharactersAreRefused()
    {
        for (const char *rest : {"b", " b"}) {
            for (const char16_t bad : {u'\n', u'\r', u'\t', u'\0', u'\x1b', u'\x7f', u'\x85', u'\x9b', u'\u2028', u'\u2029',
                                       u'\u202e', u'\u2066', u'\u200e', u'\u200f', u'\u061c', u'\ufffd', u'\u200b', u'\u200d', u'\u2060', u'\ufeff', u'\u00ad', u'\u3164', u'\u115f', u'\u1160', u'\uffa0', u'\u034f', u'\u17b4', u'\u17b5', char16_t(0xD800), char16_t(0xDC00)}) {
                const shellquote::Result r = shellquote::quote(QStringLiteral("/a") + QChar(bad) + QLatin1String(rest));
                QCOMPARE(r.refusal, Refusal::ControlCharacter);
                QVERIFY(r.text.isEmpty());
            }
            QCOMPARE(shellquote::quote({}).refusal, Refusal::Empty);
            // Unsichtbare Zeichen jenseits der ersten Ebene (Tags).
            QCOMPARE(shellquote::quote(QStringLiteral("/a") + QString::fromUcs4(U"\U000E0041")).refusal, Refusal::ControlCharacter);
            QCOMPARE(shellquote::quote(QStringLiteral("/a") + QString::fromUcs4(U"\U00016FE4")).refusal, Refusal::ControlCharacter);
        }
    }

    /// An echten Shells: Das Wort kommt als EIN Argument und Zeichen für Zeichen an. Der Test startet
    /// sich dafür selbst als Empfänger.
    void readBack_data()
    {
        QTest::addColumn<QString>("shell");
        QTest::addColumn<QStringList>("args");
        QTest::addColumn<bool>("typed");
        const auto row = [](const char *tag, const char *sh, QStringList a, bool typed = false) {
            QTest::newRow(tag) << QString::fromLatin1(sh) << a << typed;
        };
#ifndef Q_OS_WIN
        row("sh", "/bin/sh", {"-c"});
        row("bash", "bash", {"--norc", "-c"});
        row("zsh", "zsh", {"-f", "-c"});
        row("zsh rcquotes extendedglob", "zsh", {"-f", "-o", "rcquotes", "-o", "extendedglob", "-c"});
        row("dash", "dash", {"-c"});
        row("bash getippt", "bash", {"--norc", "--noprofile", "-i"}, true);
        row("fish", "fish", {"--no-config", "-c"});
        row("pwsh", "pwsh", {"-NoProfile", "-Command"});
#else
        row("powershell", "powershell", {"-NoProfile", "-Command"});
        row("pwsh", "pwsh", {"-NoProfile", "-Command"});
        row("cmd, nur ohne Leerzeichen", "cmd", {});
#endif
    }
    void readBack()
    {
        QFETCH(QString, shell);
        QFETCH(QStringList, args);
        QFETCH(bool, typed);
        const QString exe = QStandardPaths::findExecutable(shell);
        if (exe.isEmpty()) SKIP_WITH_REASON(QStringLiteral("Die Shell „%1“ gibt es auf diesem Rechner nicht.").arg(shell));
        const QString self = QCoreApplication::applicationFilePath();
        const bool ps = shell.contains(QLatin1String("pwsh")) || shell.contains(QLatin1String("powershell"));
        const bool cmd = shell == QLatin1String("cmd");
        int sent = 0;
        for (const QString &name : goodNames()) {
            const shellquote::Result q = shellquote::quote(name);
            QVERIFY(q.ok());
            if (cmd && q.text.startsWith(QLatin1Char('\''))) continue;   // cmd kennt keine einfachen Anführungszeichen
            ++sent;
            const QString selfWord = ps ? QStringLiteral("& '%1'").arg(self) : cmd ? QStringLiteral("\"%1\"").arg(QString(self).replace('/', '\\'))
                                                                                  : QStringLiteral("'%1'").arg(self);
            const QString line = QStringLiteral("%1 --echo-args %2").arg(selfWord, q.text);
            QProcess p;
            p.setProgram(exe);
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("HISTFILE"), QString());
            p.setProcessEnvironment(env);
#ifdef Q_OS_WIN
            if (cmd) p.setNativeArguments(QStringLiteral("/d /s /c \"%1\"").arg(line));
            else
#endif
                p.setArguments(typed ? args : args + QStringList{line});
            p.start();
            QVERIFY2(p.waitForStarted(), qPrintable(p.errorString()));
            if (typed) p.write("echo vorher\n" + line.toUtf8() + "\nexit\n");
            p.closeWriteChannel();
            QVERIFY(p.waitForFinished(20000));
            QStringList got;
            for (const QByteArray &l : p.readAllStandardOutput().split('\n'))
                if (const qsizetype at = l.indexOf("ARG:"); at >= 0) got << QString::fromUtf8(QByteArray::fromHex(l.mid(at + 4).trimmed()));
            // QProcess gibt Argumente unter macOS zerlegt weiter (NFD); die getippte Fassung prüft roh.
            if (!typed) for (QString &g : got) g = g.normalized(QString::NormalizationForm_C);
            QVERIFY2(got == QStringList{typed ? name : name.normalized(QString::NormalizationForm_C)}, qPrintable(QStringLiteral("%1 schrieb %2, an kam: %3 | %4")
                         .arg(shell, q.text.left(200), got.join(" , ").left(200), QString::fromUtf8(p.readAllStandardError()).right(200))));
        }
        QVERIFY(sent >= (cmd ? 1 : 8));
    }
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QStringList a = app.arguments();
    if (a.value(1) == QLatin1String("--echo-args")) {
        for (const QString &x : a.mid(2)) printf("ARG:%s\n", x.toUtf8().toHex().constData());
        return 0;
    }
    TestShellQuote t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_shellquote.moc"
