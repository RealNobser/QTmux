// QTMUX-171: Pfade je Shell maskieren. Die Tabelle legt die Schreibweise fest, das Rücklesen an
// echten Shells prüft, dass sie stimmt: Das maskierte Wort muss wieder genau den Namen ergeben.
#include <QCoreApplication>
#include <QProcess>
#include <QStandardPaths>
#include <QtTest>

#include "ShellQuote.h"

using namespace qtmux;
using shellquote::Refusal;
using shellquote::Style;
Q_DECLARE_METATYPE(Style)

namespace {
const QString U = QStringLiteral("!");   // Platzhalter in der Tabelle: abgelehnt

/// Namen, an denen sich Shells unterscheiden; ohne `/`, damit sie überall als Name taugen.
QStringList nastyNames()
{
    return {QStringLiteral("einfach.txt"), QStringLiteral("mit Leerzeichen"), QStringLiteral("Jörg's Büro"),
            QStringLiteral("''"), QStringLiteral("'!x'"), QStringLiteral("a\"b"), QStringLiteral("$HOME"),
            QStringLiteral("$(id)"), QStringLiteral("`id`"), QStringLiteral("wow!"), QStringLiteral("a!b!c"),
            QStringLiteral("!!"), QStringLiteral("100%"), QStringLiteral("%PATH%"), QStringLiteral("a&b"), QStringLiteral("a;b|c"),
            QStringLiteral("*.txt"), QStringLiteral("[a]?{b,c}"), QStringLiteral("~"), QStringLiteral("~root"),
            QStringLiteral("-rf"), QStringLiteral("=ls"), QStringLiteral("#kein Kommentar"), QStringLiteral("a\\b"), QStringLiteral("a\\b c\\d"),
            QStringLiteral("ende\\"), QStringLiteral("\\\\'"), QStringLiteral("^x^"), QStringLiteral("<a>(b)"),
            QStringLiteral("日本語 😀"), QStringLiteral("‘typografisch’ “auch”"), QString(3000, QLatin1Char('x')) + " y"};
}
}  // namespace

class TestShellQuote : public QObject {
    Q_OBJECT

private slots:
    void table_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("posix");
        QTest::addColumn<QString>("fish");
        QTest::addColumn<QString>("powershell");
        QTest::addColumn<QString>("unknown");
        const auto row = [](const char *tag, const char *n, const char *p, const char *f, const char *ps, const char *u) {
            QTest::newRow(tag) << QString::fromUtf8(n) << QString::fromUtf8(p) << QString::fromUtf8(f)
                               << QString::fromUtf8(ps) << QString::fromUtf8(u);
        };
        row("schlicht", "/a/b-1_c.txt", "/a/b-1_c.txt", "/a/b-1_c.txt", "/a/b-1_c.txt", "/a/b-1_c.txt");
        row("Windows", "C:\\a\\b.txt", "'C:\\a\\b.txt'", "'C:\\\\a\\\\b.txt'", "'C:\\a\\b.txt'", "\"C:\\a\\b.txt\"");
        row("Leerzeichen", "/a b", "'/a b'", "'/a b'", "'/a b'", "\"/a b\"");
        row("Apostroph", "/a'b", "'/a'\\''b'", "'/a\\'b'", "'/a''b'", "\"/a'b\"");
        row("Anführungszeichen", "/a\"b", "'/a\"b'", "'/a\"b'", "'/a\"b'", "!");
        row("Dollar", "/$HOME", "'/$HOME'", "'/$HOME'", "'/$HOME'", "!");
        row("Gravis", "/`id`", "'/`id`'", "'/`id`'", "'/`id`'", "!");
        row("Ausruf", "/a!", "'/a!'", "'/a!'", "'/a!'", "!");
        row("Prozent", "/100%", "'/100%'", "'/100%'", "'/100%'", "!");
        row("Und", "/a&b", "'/a&b'", "'/a&b'", "'/a&b'", "\"/a&b\"");
        row("Semikolon", "/a;b", "'/a;b'", "'/a;b'", "'/a;b'", "\"/a;b\"");
        row("Pipe", "/a|b", "'/a|b'", "'/a|b'", "'/a|b'", "\"/a|b\"");
        row("Stern", "/*", "'/*'", "'/*'", "'/*'", "\"/*\"");
        row("Tilde", "~/x", "'~/x'", "'~/x'", "'~/x'", "\"~/x\"");
        row("Umlaut", "/ü", "'/ü'", "'/ü'", "'/ü'", "\"/ü\"");
        row("Rückstrich am Ende", "C:\\a b\\", "'C:\\a b\\'", "'C:\\\\a b\\\\'", "'C:\\a b\\'", "!");
        row("Netzpfad", "\\\\srv\\x", "'\\\\srv\\x'", "'\\\\\\\\srv\\\\x'", "'\\\\srv\\x'", "!");
        row("typografisch", "/‘a’", "'/‘a’'", "'/‘a’'", "'/‘‘a’’'", "\"/‘a’\"");
        row("typografisch doppelt", "/“a”", "'/“a”'", "'/“a”'", "'/“a”'", "!");
    }
    void table()
    {
        QFETCH(QString, name);
        const QList<std::pair<Style, const char *>> styles{{Style::Posix, "posix"}, {Style::Fish, "fish"},
            {Style::PowerShell, "powershell"}, {Style::Unknown, "unknown"}};
        for (const auto &[style, column] : styles) {
            const QString want = *static_cast<QString *>(QTest::qData(column, qMetaTypeId<QString>()));
            const shellquote::Result r = shellquote::quote(name, style);
            QVERIFY2(r.ok() == (want != U), column);
            if (r.ok()) QCOMPARE(r.text, want);
            else QCOMPARE(r.refusal, Refusal::ReaderUnknown);
        }
    }

    /// Kann davor eine Anführung offen sein, geht in jeder Schreibweise nur ein Name, der ohne
    /// Anführungszeichen auskommt und auch darin nichts bewirkt.
    void openQuoteAllowsOnlyInertNames()
    {
        for (const Style st : {Style::Posix, Style::Fish, Style::PowerShell, Style::Unknown}) {
            for (const char *good : {"/a/b-1_c.txt", "/Büro/日本語/😀.md"}) {
                const shellquote::Result r = shellquote::quote(QString::fromUtf8(good), st, false);
                QVERIFY2(r.ok(), good);
                QCOMPARE(r.text, QString::fromUtf8(good));   // ohne Anführungszeichen
            }
            for (const char *bad : {"/a b", "/$(id)", "/a;b", "/a'b", "C:\\a.txt", "/a&b", "/*", "/a(b)", "/«a»", "/a\u00a0b", "-x"})
                QCOMPARE(shellquote::quote(QString::fromUtf8(bad), st, false).refusal, Refusal::QuoteMayBeOpen);
        }
    }

    /// Zeilenumbruch und Steuerzeichen: abgelehnt, in jeder Shell, nie bereinigt.
    void controlCharactersAreRefused()
    {
        for (const Style s : {Style::Posix, Style::Fish, Style::PowerShell, Style::Unknown}) {
            for (const char16_t bad : {u'\n', u'\r', u'\t', u'\0', u'\x1b', u'\x7f', u'\x85', u'\x9b', u'\u2028', u'\u2029',
                                       u'\u202e', u'\u2066', u'\u200e', u'\u200f', u'\u061c', u'\ufffd', char16_t(0xD800), char16_t(0xDC00)}) {
                const shellquote::Result r = shellquote::quote(QStringLiteral("/a") + QChar(bad) + QStringLiteral("b"), s);
                QCOMPARE(r.refusal, Refusal::ControlCharacter);
                QVERIFY(r.text.isEmpty());
            }
            QCOMPARE(shellquote::quote({}, s).refusal, Refusal::Empty);
            // Zusammengesetzte Emoji (mit U+200D) sind gewöhnliche Namen.
            QVERIFY(shellquote::quote(QStringLiteral("/👩\u200d💻"), s).ok());
        }
    }

    void styles()
    {
        QCOMPARE(shellquote::styleForProgram("/bin/zsh"), Style::Posix);
        QCOMPARE(shellquote::styleForProgram("-bash"), Style::Posix);
        QCOMPARE(shellquote::styleForProgram("/opt/homebrew/bin/fish"), Style::Fish);
        QCOMPARE(shellquote::styleForProgram("C:\\Windows\\System32\\WindowsPowerShell\\v1.0\\powershell.EXE"), Style::PowerShell);
        QCOMPARE(shellquote::styleForProgram("pwsh"), Style::PowerShell);
        for (const char *other : {"", "cmd.exe", "tcsh", "csh", "nu", "vim", "elvish", "wsl.exe"})
            QCOMPARE(shellquote::styleForProgram(QString::fromLatin1(other)), Style::Unknown);
    }

    /// An echten Shells: Das Wort kommt als EIN Argument und Zeichen für Zeichen an. Der Test startet
    /// sich dafür selbst als Empfänger.
    void readBack_data()
    {
        QTest::addColumn<QString>("shell");
        QTest::addColumn<QStringList>("args");
        QTest::addColumn<Style>("style");
        QTest::addColumn<bool>("typed");
        const auto row = [](const char *tag, const char *sh, QStringList a, Style st, bool typed = false) {
            QTest::newRow(tag) << QString::fromLatin1(sh) << a << st << typed;
        };
#ifndef Q_OS_WIN
        row("sh", "/bin/sh", {"-c"}, Style::Posix);
        row("bash", "bash", {"--norc", "-c"}, Style::Posix);
        row("zsh", "zsh", {"-f", "-c"}, Style::Posix);
        row("zsh rcquotes extendedglob", "zsh", {"-f", "-o", "rcquotes", "-o", "extendedglob", "-c"}, Style::Posix);
        row("dash", "dash", {"-c"}, Style::Posix);
        // Getippt, mit eingeschaltetem Verlauf: Hier wirkt das `!`.
        row("bash getippt", "bash", {"--norc", "--noprofile", "-i"}, Style::Posix, true);
        row("fish", "fish", {"--no-config", "-c"}, Style::Fish);
        row("pwsh", "pwsh", {"-NoProfile", "-Command"}, Style::PowerShell);
        row("sh, Shell unbekannt", "/bin/sh", {"-c"}, Style::Unknown);
        row("bash getippt, Shell unbekannt", "bash", {"--norc", "--noprofile", "-i"}, Style::Unknown, true);
        row("fish, Shell unbekannt", "fish", {"--no-config", "-c"}, Style::Unknown);
#else
        row("powershell", "powershell", {"-NoProfile", "-Command"}, Style::PowerShell);
        row("powershell, Shell unbekannt", "powershell", {"-NoProfile", "-Command"}, Style::Unknown);
        row("cmd, Shell unbekannt", "cmd", {}, Style::Unknown);
#endif
    }
    void readBack()
    {
        QFETCH(QString, shell);
        QFETCH(QStringList, args);
        QFETCH(Style, style);
        QFETCH(bool, typed);
        const QString exe = QStandardPaths::findExecutable(shell);
        if (exe.isEmpty()) QSKIP(qPrintable(QStringLiteral("Die Shell „%1“ gibt es auf diesem Rechner nicht.").arg(shell)));
        const QString self = QCoreApplication::applicationFilePath();
        const bool ps = shell.contains(QLatin1String("pwsh")) || shell.contains(QLatin1String("powershell"));
        const bool cmd = shell == QLatin1String("cmd");
        int sent = 0;
        for (const QString &name : nastyNames()) {
            // Ein `"` steht in keinem Windows-Namen, und PowerShell 5.1 reicht es kaputt weiter.
            if ((ps || cmd) && name.contains(QLatin1Char('"'))) continue;
            // PowerShell verschluckt auf dem Weg zum Programm einen Rückstrich am Ende (nicht die Maskierung).
            if (ps && name.endsWith(QLatin1Char('\\')) && name.contains(QLatin1Char(' '))) continue;
            const shellquote::Result q = shellquote::quote(name, style);
            if (!q.ok()) {
                QVERIFY(style == Style::Unknown);
                continue;
            }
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
            QVERIFY2(got == QStringList{name}, qPrintable(QStringLiteral("%1 schrieb %2, an kam: %3 | %4")
                         .arg(shell, q.text.left(200), got.join(" , ").left(200), QString::fromUtf8(p.readAllStandardError()).right(200))));
        }
        QVERIFY(sent >= 8);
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
