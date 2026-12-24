// Welche Meldungen (OSC 133 und 7) schickt eine echte zsh mit unserer Integration, und was merkt die Shell des Anwenders davon?
// D = Befehl beendet, A = Prompt, C = Befehl startet. Läuft an der zsh dieses Rechners mit eigenem ZDOTDIR, nie mit der .zshrc des
// Anwenders. Ohne zsh und unter Windows wird der Test übersprungen, sichtbar auch in ctest.
#include <QtTest>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QUrl>

#include <cstdio>
#ifndef Q_OS_WIN
#include <unistd.h>
#endif

#include "PtyBackend.h"

using namespace qtmux;

static QString zsh()
{
#ifndef Q_OS_WIN
    for (const char *path : {"/bin/zsh", "/usr/bin/zsh"})
        if (QFileInfo::exists(QString::fromLatin1(path))) return QString::fromLatin1(path);
#endif
    return {};
}

class TestZshIntegration : public QObject {
    Q_OBJECT

    QTemporaryDir m_dir;
    bool m_hung = false;

    /// Wartezeit je Schritt. Nach dem ersten Hänger kurz: So endet der Test mit benannten Fehlern statt an der Grenze von ctest.
    int patience() const { return m_hung ? 1000 : 20000; }
    void hung(const QByteArray &where, const QByteArray &out)
    {
        m_hung = true;
        QTest::qFail(("Die Shell hängt: " + where + ", zuletzt: " + out.right(300)).constData(), __FILE__, __LINE__);
    }

    /// Die .zshrc in unserem ZDOTDIR.
    bool writeRc(const QByteArray &text)
    {
        QFile f(m_dir.filePath(QStringLiteral(".zshrc")));
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
        f.write("QTMUX_FILE='" QTMUX_SOURCE_DIR "/shell-integration/qtmux.zsh'\nunset HISTFILE\nPS1='P> '\n" + text);
        return true;
    }
    /// Alles, was die Shell zu diesen Eingaben ans Terminal schreibt. Die letzte beendet sie.
    QString run(const QByteArray &rcText, const QByteArray &input)
    {
        if (!writeRc(rcText)) return QStringLiteral("(keine .zshrc)");
        PtyBackend pty;
        QByteArray out;
        connect(&pty, &ITerminalBackend::dataReceived, this, [&](const QByteArray &d) { out += d; });
        pty.setProgram(zsh());
        pty.setArguments({QStringLiteral("-i")});
        pty.setWorkingDirectory(m_dir.path());      // sonst das Home-Verzeichnis des Anwenders
        pty.start(200, 24);
        // Am Prompt tippen, wenn der Zeileneditor bereit ist: Er zeichnet das P> zuletzt.
        const auto prompts = [&] { return out.count("P> "); };
        const auto lines = input.split('\n');
        for (const QByteArray &line : lines.first(lines.size() - 1)) {
            if (!QTest::qWaitFor([&] { return prompts() > 0; }, patience())) {
                hung("kein Prompt", out);
                return QString::fromUtf8(out);
            }
            QTest::qWait(50);
            const auto before = prompts();
            pty.write(line + '\r');
            if (!QTest::qWaitFor([&] { return prompts() > before || pty.state() == BackendState::Closed; }, patience())) {
                hung("nach „" + line + "“", out);
                return QString::fromUtf8(out);
            }
        }
        if (!QTest::qWaitFor([&] { return pty.state() == BackendState::Closed; }, patience())) hung("lief nicht zu Ende", out);
        return QString::fromUtf8(out);
    }
    /// Nur die Meldungen und die genannten Wörter am Anfang einer Zeile oder hinter einer Meldung.
    static QString order(const QString &out, const QString &words = QStringLiteral("eins"))
    {
        QString o;
        const QRegularExpression mark(QStringLiteral("\033\\]133;([^\007]*)\007|(?:^|(?<=[\\r\\n\007\\]]))(%1)").arg(words), QRegularExpression::MultilineOption);
        for (auto it = mark.globalMatch(out); it.hasNext();) {
            const auto m = it.next();
            o += (m.captured(1).isEmpty() ? m.captured(2) : m.captured(1)) + QLatin1Char(' ');
        }
        return o;
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        qputenv("ZDOTDIR", m_dir.path().toUtf8());
        // Von Apples zsh-Einrichtung käme sonst eine zweite Meldung des Verzeichnisses.
        qunsetenv("TERM_PROGRAM");
        // Zwei Schalter, die Ubuntus /etc/zsh/zshrc dafür vorsieht. Es ruft compinit auf, und das fragt vor dem ersten Prompt nach,
        // wenn /usr/share/zsh für alle schreibbar ist (so auf den Runnern von GitHub). Und sein Zeileneditor schreibt je Zeile
        // Steuerzeichen auf die Standardausgabe, nach `exec > datei` also in die Datei.
        qputenv("skip_global_compinit", "1");
        qputenv("DEBIAN_PREVENT_KEYBOARD_CHANGES", "1");
        QProcess v;
        v.start(zsh(), {QStringLiteral("--version")});
        QVERIFY(v.waitForFinished(20000));
        qInfo() << v.readAllStandardOutput().trimmed();
    }

    /// Ein Start je eingegebenem Befehl, keiner nach einer leeren Zeile, mit jeder dieser Einstellungen des Anwenders.
    void theOrderOfTheReports_data()
    {
        QTest::addColumn<QByteArray>("before");     // in der .zshrc vor unserer Datei
        QTest::addColumn<QByteArray>("after");      // und dahinter
        const QByteArray none;
        QTest::newRow("nichts") << none << none;
        QTest::newRow("NO_CLOBBER") << none << QByteArray("setopt NO_CLOBBER\n");
        QTest::newRow("NO_UNSET") << QByteArray("setopt NO_UNSET\n") << none;
        QTest::newRow("POSIX_BUILTINS") << none << QByteArray("setopt POSIX_BUILTINS\n");
        QTest::newRow("IGNORE_BRACES") << QByteArray("setopt IGNORE_BRACES\n") << none;
        QTest::newRow("KSH_ARRAYS") << QByteArray("setopt KSH_ARRAYS\n") << none;
        QTest::newRow("zweimal gelesen") << none << QByteArray("source \"$QTMUX_FILE\"\n");
        QTest::newRow("precmd und preexec als Funktion") << QByteArray("precmd() { :; }\npreexec() { :; }\n") << none;
    }
    void theOrderOfTheReports()
    {
        QFETCH(QByteArray, before);
        QFETCH(QByteArray, after);
        const QString out = run(before + "source \"$QTMUX_FILE\"\n" + after, "echo eins\nfalse\n\nexit\n");
        QCOMPARE(order(out), QStringLiteral("D;0 A C eins D;0 A C D;1 A D;1 A C "));
        QCOMPARE(out.count(QStringLiteral("\033]7;file://")), 4);
    }

    /// Leitet der Anwender die ganze Shell um, steht in der Datei nur, was seine Befehle ausgeben. Die Meldungen kommen trotzdem.
    void aRedirectedShellStaysClean_data()
    {
        QTest::addColumn<QByteArray>("options");
        QTest::newRow("gewoehnlich") << QByteArray();
        QTest::newRow("NO_CLOBBER") << QByteArray("setopt NO_CLOBBER\n");
        QTest::newRow("Funktion printf") << QByteArray("printf() { echo FREMD; }\n");
    }
    void aRedirectedShellStaysClean()
    {
        QFETCH(QByteArray, options);
        const QString file = m_dir.filePath(QStringLiteral("alles"));
        QFile::remove(file);
        const QString out = run("OUT='" + file.toUtf8() + "'\nsource \"$QTMUX_FILE\"\n" + options, "exec > \"$OUT\"\necho eins\nfor x in a b; do echo $x; done\nexit\n");
        QFile f(file);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.read(4096), QByteArray("eins\na\nb\n"));
        QCOMPARE(order(out), QStringLiteral("D;0 A C D;0 A C D;0 A C D;0 A C "));
        QCOMPARE(out.count(QStringLiteral("\033]7;file://")), 4);
    }

    /// Umleitungen einzelner Befehle und der Fehlerausgabe: Die Datei enthält genau die Ausgabe. Das war schon immer so.
    void redirectedOutputStaysClean_data()
    {
        QTest::addColumn<QByteArray>("command");    // Ausgabe nach $OUT
        QTest::addColumn<QByteArray>("content");
        QTest::newRow("for") << QByteArray("for x in a b; do echo $x; done > \"$OUT\"") << QByteArray("a\nb\n");
        QTest::newRow("Klammer") << QByteArray("{ echo a; cd /; echo b; } > \"$OUT\"") << QByteArray("a\nb\n");
        QTest::newRow("Pipe") << QByteArray("{ echo a; echo b; } | cat > \"$OUT\"") << QByteArray("a\nb\n");
        QTest::newRow("Unter-Shell") << QByteArray("( exec > \"$OUT\"; echo a )") << QByteArray("a\n");
        QTest::newRow("Ersetzung") << QByteArray("x=$(echo a; echo b); echo \"$x\" > \"$OUT\"") << QByteArray("a\nb\n");
        QTest::newRow("Fehlerausgabe") << QByteArray("exec 2> \"$OUT\"; echo a >&2") << QByteArray("a\n");
    }
    void redirectedOutputStaysClean()
    {
        QFETCH(QByteArray, command);
        QFETCH(QByteArray, content);
        const QString file = m_dir.filePath(QStringLiteral("aus"));
        QFile::remove(file);
        const QString o = order(run("OUT='" + file.toUtf8() + "'\nsource \"$QTMUX_FILE\"\n", command + "\nexit\n"));
        QFile f(file);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.read(4096), content);
        QCOMPARE(o, QStringLiteral("D;0 A C D;0 A C "));
    }

    /// Ohne steuerndes Terminal (hier: Pipes und eine eigene Sitzung) keine Meldung und kein Fehler, auch mit ERR_EXIT.
    void withoutATerminalTheShellGoesOn_data()
    {
        QTest::addColumn<QByteArray>("options");
        QTest::newRow("gewoehnlich") << QByteArray();
        QTest::newRow("ERR_EXIT") << QByteArray("setopt ERR_EXIT\n");
        QTest::newRow("POSIX_BUILTINS") << QByteArray("setopt ERR_EXIT POSIX_BUILTINS\n");
    }
    void withoutATerminalTheShellGoesOn()
    {
        QFETCH(QByteArray, options);
        QVERIFY(writeRc("source \"$QTMUX_FILE\"\n" + options));
        QProcess p;
#ifndef Q_OS_WIN
        p.setChildProcessModifier([] { ::setsid(); });
#endif
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.setWorkingDirectory(m_dir.path());
        p.start(zsh(), {QStringLiteral("-i")});
        p.write("echo eins\necho zwei\nexit 5\n");
        p.closeWriteChannel();
        if (!p.waitForFinished(patience())) return hung("ohne Terminal", p.readAll());
        const QString out = QString::fromUtf8(p.readAll());
        QVERIFY2(out.contains(QStringLiteral("zwei")) && !out.contains(QStringLiteral("/dev/tty")), qPrintable(out));
        QCOMPARE(p.exitCode(), 5);
        QVERIFY2(!out.contains(QStringLiteral("\033]")), qPrintable(out));
    }

    /// Mit ERR_EXIT am Terminal: Ein Code ungleich 0, der die Shell nicht beendet, beendet sie auch durch uns nicht.
    void errExitDoesNotEndTheShellThroughUs()
    {
        const QString o = order(run("source \"$QTMUX_FILE\"\nsetopt ERR_EXIT\n", "! true\nfalse && true\necho eins\nexit\n"));
        QCOMPARE(o, QStringLiteral("D;0 A C D;1 A C D;1 A C eins D;0 A C "));
    }

    /// Funktionen des Anwenders mit den Namen eingebauter Befehle laufen durch uns nicht, auch nicht für das Verzeichnis (OSC 7).
    void functionsOfTheUserStayUnused()
    {
        const QString folder = m_dir.filePath(QStringLiteral("ein Ordner mit ä%"));
        QVERIFY(QDir().mkpath(folder));
        const QString out = run("cd '" + folder.toUtf8() + "'\nprintf() { echo FREMD; }\nprint() { echo FREMD; }\nsource \"$QTMUX_FILE\"\n", "echo eins\nexit\n");
        QCOMPARE(order(out), QStringLiteral("D;0 A C eins D;0 A C "));
        QVERIFY2(!out.contains(QStringLiteral("FREMD")), qPrintable(out));
        const QString path = QString::fromLatin1(QUrl::toPercentEncoding(folder, "/:"));
        QVERIFY2(QRegularExpression(QStringLiteral("\033\\]7;file://[^/\007]*%1\007").arg(QRegularExpression::escape(path))).match(out).hasMatch(), qPrintable(path + QLatin1Char('\n') + out));
    }

    /// Hat der Anwender printf abgeschaltet, bleiben wir still: keine Meldung, aber auch keine Fehlermeldung am Prompt.
    void aDisabledPrintfMakesNoNoise()
    {
        const QString out = run("source \"$QTMUX_FILE\"\ndisable printf\n", "echo eins\nexit\n");
        QCOMPARE(order(out), QStringLiteral("eins "));
        QVERIFY2(!out.contains(QStringLiteral("_qtmux")) && !out.contains(QStringLiteral("builtin")), qPrintable(out));
    }

    /// Einträge des Anwenders vor und nach unseren laufen weiter, in ihrer Reihenfolge, und sehen den Code des Befehls.
    void hooksOfTheUserKeepWorking()
    {
        const QByteArray hooks = "autoload -Uz add-zsh-hook\nv() { echo \"[v$?]\"; }\nw() { echo \"[w$1]\"; }\nn() { echo \"[n$?]\"; }\nm() { echo \"[m$1]\"; }\n";
        const QString out = run(hooks + "add-zsh-hook precmd v\nadd-zsh-hook preexec w\nsource \"$QTMUX_FILE\"\nadd-zsh-hook precmd n\nadd-zsh-hook preexec m\nPS1='%? P> '\n", "( exit 7 )\nexit\n");
        const QString o = order(out, QStringLiteral("\\[[vwnm][^\\]]*\\]"));
        QCOMPARE(o, QStringLiteral("[v0] D;0 A [n0] [w( exit 7 )] C [m( exit 7 )] [v7] D;7 A [n7] [wexit] C [mexit] "));
        QVERIFY2(out.contains(QStringLiteral("7 P> ")), qPrintable(out));
    }

    /// In einem Skript richtet die Datei nichts ein, auch wenn es selbst am Terminal läuft; die Helfer gibt es trotzdem.
    void aScriptIsLeftAlone()
    {
        const QString script = m_dir.filePath(QStringLiteral("skript"));
        QFile f(script);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("source '" QTMUX_SOURCE_DIR "/shell-integration/qtmux.zsh'\necho \"[$precmd_functions][$preexec_functions]\"\nqtmux-notify hallo\n");
        f.close();
        QProcess p;
        p.setWorkingDirectory(m_dir.path());
        p.start(zsh(), {script});
        if (!p.waitForFinished(patience())) return hung("Skript", p.readAll());
        QCOMPARE(p.readAllStandardOutput(), QByteArray("[][]\n\033]9;hallo\007"));
        QCOMPARE(order(run(QByteArray(), zsh().toUtf8() + " '" + script.toUtf8() + "'\nexit\n")), QString());
    }
};

#define main testMain
QTEST_GUILESS_MAIN(TestZshIntegration)
#undef main
int main(int argc, char **argv)
{
    // Als eigener Rückgabewert (SKIP_RETURN_CODE in CMakeLists.txt), wie in tst_bashintegration.cpp.
    if (zsh().isEmpty()) {
        std::printf("Keine zsh auf diesem Rechner, nichts gemessen.\n");
        return 77;
    }
    return testMain(argc, argv);
}
#include "tst_zshintegration.moc"
