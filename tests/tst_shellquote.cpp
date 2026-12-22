// QTMUX-171: Pfade je Shell maskieren. Die Tabelle legt die Schreibweise fest, das Rücklesen an
// echten Shells prüft, dass sie stimmt: Das maskierte Wort muss wieder genau den Namen ergeben.
#include <QCoreApplication>
#include <QProcess>
#include <QStandardPaths>
#include <QtTest>

#include "ShellQuote.h"
#include "TestSpeaks.h"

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
    QStringList m_missing;

private slots:
    /// Eine Zeile am Ende, welche Shells hier nicht gelesen wurden.
    void cleanupTestCase()
    {
        m_missing.removeDuplicates();
        qInfo("NICHT GELESEN, weil auf diesem Rechner nicht vorhanden: %s",
              m_missing.isEmpty() ? "keine" : qPrintable(m_missing.join(QStringLiteral(", "))));
    }
    void table_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QString>("posix");
        QTest::addColumn<QString>("fish");
        QTest::addColumn<QString>("powershell");
        QTest::addColumn<QString>("strict");
        const auto row = [](const char *tag, const char *n, const char *p, const char *f, const char *ps, const char *u) {
            QTest::newRow(tag) << QString::fromUtf8(n) << QString::fromUtf8(p) << QString::fromUtf8(f)
                               << QString::fromUtf8(ps) << QString::fromUtf8(u);
        };
        row("schlicht", "/a/b-1_c.txt", "/a/b-1_c.txt", "/a/b-1_c.txt", "/a/b-1_c.txt", "/a/b-1_c.txt");
        row("Windows", "C:\\a\\b.txt", "'C:\\a\\b.txt'", "'C:\\\\a\\\\b.txt'", "'C:\\a\\b.txt'", "!");
        row("Windows mit /", "C:/a/b.txt", "'C:/a/b.txt'", "'C:/a/b.txt'", "'C:/a/b.txt'", "C:/a/b.txt");
        row("Leerzeichen", "/a b", "'/a b'", "'/a b'", "'/a b'", "!");
        row("Apostroph", "/a'b", "'/a'\\''b'", "'/a\\'b'", "'/a''b'", "!");
        row("Anführungszeichen", "/a\"b", "'/a\"b'", "'/a\"b'", "'/a\"b'", "!");
        row("Dollar", "/$HOME", "'/$HOME'", "'/$HOME'", "'/$HOME'", "!");
        row("Gravis", "/`id`", "'/`id`'", "'/`id`'", "'/`id`'", "!");
        row("Ausruf", "/a!", "'/a!'", "'/a!'", "'/a!'", "!");
        row("Semikolon", "/a;b", "'/a;b'", "'/a;b'", "'/a;b'", "!");
        row("Stern", "/*", "'/*'", "'/*'", "'/*'", "!");
        row("Tilde", "~/x", "'~/x'", "'~/x'", "'~/x'", "!");
        row("Option", "-rf", "'-rf'", "'-rf'", "'-rf'", "!");
        row("Umlaut", "/ü", "'/ü'", "'/ü'", "'/ü'", "/ü");
        row("Schrift", "/日本語", "'/日本語'", "'/日本語'", "'/日本語'", "/日本語");
        row("Rückstrich am Ende", "C:\\a b\\", "'C:\\a b\\'", "'C:\\\\a b\\\\'", "'C:\\a b\\'", "!");
        row("typografisch", "/‘a’", "'/‘a’'", "'/‘a’'", "'/‘‘a’’'", "!");
        row("typografisch doppelt", "/“a”", "'/“a”'", "'/“a”'", "'/“a”'", "!");
    }
    void table()
    {
        QFETCH(QString, name);
        const QList<std::pair<Style, const char *>> styles{{Style::Posix, "posix"}, {Style::Fish, "fish"},
            {Style::PowerShell, "powershell"}, {Style::Strict, "strict"}};
        for (const auto &[style, column] : styles) {
            const QString want = *static_cast<QString *>(QTest::qData(column, qMetaTypeId<QString>()));
            const shellquote::Result r = shellquote::quote(name, style);
            QVERIFY2(r.ok() == (want != U), column);
            if (r.ok()) QCOMPARE(r.text, want);
            else QCOMPARE(r.refusal, Refusal::NeedsQuoting);
        }
    }

    /// Die Liste der strengen Form ist kurz und positiv: Von ASCII steht genau das darin.
    void strictListIsExact()
    {
        QString ok;
        for (char32_t c = 0; c < 128; ++c)
            if (shellquote::isStrict(c)) ok += QChar(c);
        QCOMPARE(ok, QStringLiteral("-./0123456789:ABCDEFGHIJKLMNOPQRSTUVWXYZ_abcdefghijklmnopqrstuvwxyz"));
        for (const char32_t c : {U'ü', U'ß', U'日', U'٣', char32_t(0x0308)}) QVERIFY(shellquote::isStrict(c));
        for (const char32_t c : {U'\u00a0', U'«', U'’', U'€', U'😀', char32_t(0xFE0F), char32_t(0xE0100)}) QVERIFY(!shellquote::isStrict(c));
    }

    /// Zeilenumbruch und Steuerzeichen: abgelehnt, in jeder Shell, nie bereinigt.
    void controlCharactersAreRefused()
    {
        for (const Style s : {Style::Posix, Style::Fish, Style::PowerShell, Style::Strict}) {
            for (const char16_t bad : {u'\n', u'\r', u'\t', u'\0', u'\x1b', u'\x7f', u'\x85', u'\x9b', u'\u2028', u'\u2029',
                                       u'\u202e', u'\u2066', u'\u200e', u'\u200f', u'\u061c', u'\ufffd', u'\u200b', u'\u200d', u'\u2060', u'\ufeff', u'\u00ad', u'\u3164', char16_t(0xD800), char16_t(0xDC00)}) {
                const shellquote::Result r = shellquote::quote(QStringLiteral("/a") + QChar(bad) + QStringLiteral("b"), s);
                QCOMPARE(r.refusal, Refusal::ControlCharacter);
                QVERIFY(r.text.isEmpty());
            }
            QCOMPARE(shellquote::quote({}, s).refusal, Refusal::Empty);
            // Unsichtbare Zeichen jenseits der ersten Ebene (Tags).
            QCOMPARE(shellquote::quote(QStringLiteral("/a") + QString::fromUcs4(U"\U000E0041"), s).refusal, Refusal::ControlCharacter);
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
            QCOMPARE(shellquote::styleForProgram(QString::fromLatin1(other)), Style::Strict);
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
        row("sh, strenge Form", "/bin/sh", {"-c"}, Style::Strict);
        row("bash getippt, strenge Form", "bash", {"--norc", "--noprofile", "-i"}, Style::Strict, true);
        row("fish, strenge Form", "fish", {"--no-config", "-c"}, Style::Strict);
#else
        row("powershell", "powershell", {"-NoProfile", "-Command"}, Style::PowerShell);
        row("powershell, strenge Form", "powershell", {"-NoProfile", "-Command"}, Style::Strict);
        row("cmd, strenge Form", "cmd", {}, Style::Strict);
#endif
    }
    void readBack()
    {
        QFETCH(QString, shell);
        QFETCH(QStringList, args);
        QFETCH(Style, style);
        QFETCH(bool, typed);
        const QString exe = QStandardPaths::findExecutable(shell);
        if (exe.isEmpty()) m_missing << shell;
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
                QVERIFY(style == Style::Strict);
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
        QVERIFY(sent >= (style == Style::Strict ? 1 : 8));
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
