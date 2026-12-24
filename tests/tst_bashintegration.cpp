// Welche Meldungen (OSC 133) schickt eine echte bash mit unserer Integration, und was merkt die Shell des Anwenders davon?
// D = Befehl beendet, A = Prompt, C = Befehl startet. Läuft an der /bin/bash dieses Rechners: macOS hat 3.2 (Start über den
// DEBUG-Trap), Linux 5.x (über PS0). Ohne bash und unter Windows wird der Test übersprungen, sichtbar auch in ctest.
//
// Die fremden Werkzeuge hier sind Nachbildungen ihres Mechanismus, nicht die Werkzeuge selbst.
#include <QtTest>
#include "TestSpeaks.h"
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

class TestBashIntegration : public QObject {
    Q_OBJECT

    QTemporaryDir m_dir;
    int m_version = 0;          // 302 für 3.2

    QString writeRc(const QByteArray &text)
    {
        const QString rc = m_dir.filePath(QStringLiteral("rc"));
        QFile f(rc);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return {};
        f.write("QTMUX_FILE='" QTMUX_SOURCE_DIR "/shell-integration/qtmux.bash'\nHISTFILE=\"" + m_dir.path().toUtf8() + "/verlauf\"\nunset PROMPT_COMMAND\n" + text);
        return rc;
    }
    static QStringList arguments(const QString &rc)
    {
        return {QStringLiteral("--noprofile"), QStringLiteral("--rcfile"), rc, QStringLiteral("-i")};
    }
    /// Alles, was die Shell zu diesen Eingaben ans Terminal schreibt. Die letzte beendet sie.
    QString run(const QByteArray &rcText, const QByteArray &input, const QByteArray &prompt = "133;A")
    {
        PtyBackend pty;
        QByteArray out;
        connect(&pty, &ITerminalBackend::dataReceived, this, [&](const QByteArray &d) { out += d; });
        pty.setProgram(QStringLiteral("/bin/bash"));
        pty.setArguments(arguments(writeRc(rcText)));
        pty.start(200, 24);
        // Erst am Prompt tippen: Vorher zeigt das Terminal die Zeilen selbst an, mitten in der Ausgabe.
        const auto prompts = [&] { return out.count(prompt); };
        const auto lines = input.split('\n');
        for (const QByteArray &line : lines.first(lines.size() - 1)) {
            const auto before = prompts();
            if (!QTest::qWaitFor([&] { return prompts() > 0; }, 20000)) break;
            QTest::qWait(30);
            pty.write(line + '\r');
            if (!QTest::qWaitFor([&] { return prompts() > before || pty.state() == BackendState::Closed; }, 20000)) break;
        }
        if (!QTest::qWaitFor([&] { return pty.state() == BackendState::Closed; }, 20000)) return QStringLiteral("(lief nicht zu Ende)") + QString::fromUtf8(out);
        return QString::fromUtf8(out);
    }
    /// Nur die Meldungen und die genannten Wörter.
    static QString order(const QString &out, const QString &words = QStringLiteral("eins|ZWEITER"))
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
        QProcess v;
        v.start(QStringLiteral("/bin/bash"), {QStringLiteral("-c"), QStringLiteral("echo $((BASH_VERSINFO[0] * 100 + BASH_VERSINFO[1]))")});
        QVERIFY(v.waitForFinished(20000));
        m_version = v.readAllStandardOutput().trimmed().toInt();
        QVERIFY(m_version >= 300);
        qInfo() << "bash" << m_version;
    }

    /// Ein Start je eingegebenem Befehl, keiner aus PROMPT_COMMAND und keiner nach einer leeren Zeile, gleich wer sich dort wo und
    /// wann einträgt.
    void onlyTypedCommandsStart_data()
    {
        QTest::addColumn<QByteArray>("before");     // in der .bashrc vor unserer Datei
        QTest::addColumn<QByteArray>("after");      // und dahinter
        const QByteArray none, second("PROMPT_COMMAND=(\"${PROMPT_COMMAND[@]}\" 'printf \"ZWEITER\\n\"')\n");
        QTest::newRow("nichts") << none << none;
        QTest::newRow("history -a") << QByteArray("PROMPT_COMMAND='history -a'\n") << none;
        QTest::newRow("Liste") << QByteArray("PROMPT_COMMAND=('history -a')\n" + second) << none;
        QTest::newRow("Liste, danach erweitert") << QByteArray("PROMPT_COMMAND=('history -a')\n") << second;
        QTest::newRow("Funktion") << QByteArray("werkzeug() { local x=1; PS1='P> '; }\nPROMPT_COMMAND=werkzeug\n") << none;
        QTest::newRow("mehrere") << QByteArray("w() { local x=1; }\nPROMPT_COMMAND=$' history -a ;w x\\n\\t:  ;'\n") << none;
        QTest::newRow("PS0 des Anwenders") << QByteArray("PS0='[ps0]'\n") << none;
        QTest::newRow("extdebug") << QByteArray("w() { local x=1; x=2; }\nPROMPT_COMMAND=w\n") << QByteArray("shopt -s extdebug\n");
        QTest::newRow("danach, hinten") << none << QByteArray("PROMPT_COMMAND=\"$PROMPT_COMMAND; history -a\"\n");
        QTest::newRow("danach, vorne") << none << QByteArray("PROMPT_COMMAND=\"history -a; $PROMPT_COMMAND\"\n");
        QTest::newRow("zweimal gelesen") << none << QByteArray("source \"$QTMUX_FILE\"\n");
        QTest::newRow("zweimal, Werkzeug davor") << none << QByteArray("PROMPT_COMMAND=\"history -a; $PROMPT_COMMAND\"\nsource \"$QTMUX_FILE\"\n");
        QTest::newRow("set -u") << QByteArray("set -u\n") << none;
        QTest::newRow("set -T") << QByteArray("werkzeug() { local x=1; x=2; }\nPROMPT_COMMAND=werkzeug\n") << QByteArray("set -T\n");
    }
    void onlyTypedCommandsStart()
    {
        QFETCH(QByteArray, before);
        QFETCH(QByteArray, after);
        QString o = order(run(before + "source \"$QTMUX_FILE\"\n" + after, "echo eins\nfalse\n\nexit\n"));
        // Eine Liste führt bash erst ab 5.1 ganz aus, davor nur ihren ersten Eintrag. Läuft der zweite, dann vor jedem Prompt.
        if (before.contains("ZWEITER") || after.contains("ZWEITER")) {
            QCOMPARE(o.count(QStringLiteral("ZWEITER ")), m_version >= 501 ? 4 : 0);
            o.remove(QStringLiteral("ZWEITER "));
        }
        // Ein Werkzeug vor unserem Eintrag bestimmt den Code hinter D.
        QVERIFY2(QRegularExpression(QStringLiteral("^D;0 A C eins D;0 A C D;\\d A D;\\d A C $")).match(o).hasMatch(), qPrintable(o));
        if (!after.contains("; $PROMPT_COMMAND")) QVERIFY2(o.contains(QStringLiteral("eins D;0 A C D;1 A D;1 A")), qPrintable(o));
    }

    /// Was sich nicht als einfacher Eintrag lesen lässt, meldet vor bash 4.4 am Prompt weiter einen Start. Gewollt: Lieber gilt die
    /// Shell fälschlich als beschäftigt, als dass ein laufender Befehl als Wartezeit gilt.
    void aTangledEntryCountsAsACommand()
    {
        const QString o = order(run("PROMPT_COMMAND='if [ -n \"$HOME\" ]; then history -a; fi; true && test 1 -lt 2'\nsource \"$QTMUX_FILE\"\n", "echo eins\n\nexit\n"));
        // Eine Meldung je Prompt: Den getippten Befehl deckt sie mit ab, QTmux hält die Shell bis zum nächsten D für beschäftigt.
        QCOMPARE(o, m_version >= 404 ? QStringLiteral("D;0 A C eins D;0 A D;0 A C ") : QStringLiteral("D;0 A C eins D;0 A C D;0 A C "));
    }

    /// Aus PROMPT_COMMAND läuft durch uns nichts, was die Shell allein nicht liefe: Diesen Eintrag verwirft sie als Syntaxfehler.
    void nothingRunsThatTheShellWouldNotRun()
    {
        const QByteArray made = m_dir.path().toUtf8() + "/angelegt";
        const QByteArray entry = "_qtmux_body() { echo MEINE; }\nPROMPT_COMMAND=':; }; echo x > \"" + made + "\"; { :'\n";
        const QString out = run(entry + "source \"$QTMUX_FILE\"\n", "echo eins\n_qtmux_body\nexit\n", "$ ");       // unser Eintrag fällt mit weg
        QVERIFY(!QFileInfo::exists(QString::fromUtf8(made)));
        QVERIFY2(out.contains(QStringLiteral("MEINE")), qPrintable(out));
    }

    /// Setzt jemand PS0 nach uns neu, stimmt es ab dem nächsten Prompt wieder, und sein Inhalt bleibt.
    void aNewPs0KeepsTheStart()
    {
        if (m_version < 404) QSKIP("PS0 gibt es erst ab bash 4.4.");
        const QString out = run("source \"$QTMUX_FILE\"\n", "PS0='[neu]'\necho eins\nexit\n");
        QCOMPARE(order(out), QStringLiteral("D;0 A C D;0 A C eins D;0 A C "));
        QCOMPARE(out.count(QStringLiteral("\033]133;C\007[neu]")), 2);
    }

    /// Grenze: Setzt ein Werkzeug hinter uns PS0 bei JEDEM Prompt, kommt ab bash 4.4 nie ein Start. Was der Anwender an DEBUG-Traps
    /// hat oder nicht hat, bleibt dabei unberührt.
    void aToolThatSetsPs0EveryTime_data()
    {
        QTest::addColumn<QByteArray>("entry");
        QTest::addColumn<bool>("trap");
        QTest::newRow("ohne Trap") << QByteArray("PROMPT_COMMAND=w\n") << false;
        QTest::newRow("Liste") << QByteArray("PROMPT_COMMAND=(w ' history -a ')\n") << false;
        QTest::newRow("mit eigenem Trap") << QByteArray("trap 't=1' DEBUG\nPROMPT_COMMAND=w\n") << true;
    }
    void aToolThatSetsPs0EveryTime()
    {
        QFETCH(QByteArray, entry);
        QFETCH(bool, trap);
        const QString out = run("w() { PS0='[neu]'; }\n" + entry + "source \"$QTMUX_FILE\"\n", "echo eins\necho eins\necho eins\n\necho eins\ntrap -p DEBUG\nexit\n");
        const QString start = m_version >= 404 || trap ? QString() : QStringLiteral("C ");
        QCOMPARE(order(out), QStringLiteral("D;0 A %1eins D;0 A %1eins D;0 A %1eins D;0 A D;0 A %1eins D;0 A %1D;0 A %1").arg(start));
        QCOMPARE(out.contains(QStringLiteral("'t=1' DEBUG")), trap);
        QCOMPARE(out.contains(QStringLiteral("_qtmux_preexec' DEBUG")), m_version < 404 && !trap);
    }

    /// Was ein Befehl in eine Datei schreibt, ist genau seine Ausgabe. Der Trap der alten bash läuft in zusammengesetzten Befehlen erst
    /// nach der Umleitung, seine Standardausgabe ist dann schon die Datei. Der Start wird trotzdem gemeldet, einmal.
    void redirectedOutputStaysClean_data()
    {
        QTest::addColumn<QByteArray>("setup");
        QTest::addColumn<QByteArray>("command");    // Ausgabe nach $OUT
        QTest::addColumn<QByteArray>("content");
        const QByteArray none, traced("set -T\n"), debug("shopt -s extdebug\n"), f("f() { echo a; echo b; }\n");
        QTest::newRow("for") << none << QByteArray("for x in a b; do echo \"$x\"; done > \"$OUT\"") << QByteArray("a\nb\n");
        QTest::newRow("Klammer") << none << QByteArray("{ echo a; echo b; } > \"$OUT\"") << QByteArray("a\nb\n");
        QTest::newRow("gelesene Datei") << none << QByteArray(". \"$SCRIPT\" > \"$OUT\"") << QByteArray("a\nb\n");
        QTest::newRow("eval") << none << QByteArray("eval 'echo a' > \"$OUT\"") << QByteArray("a\n");
        QTest::newRow("einfach") << none << QByteArray("echo a > \"$OUT\"") << QByteArray("a\n");
        QTest::newRow("Pipe") << none << QByteArray("{ echo a; echo b; } | cat > \"$OUT\"") << QByteArray("a\nb\n");
        QTest::newRow("while") << none << QByteArray("while read x; do echo \"$x\"; done < \"$IN\" > \"$OUT\"") << QByteArray("a\nb\n");
        QTest::newRow("if") << none << QByteArray("if true; then echo a; fi > \"$OUT\"") << QByteArray("a\n");
        QTest::newRow("Ersetzung") << none << QByteArray("x=$(for i in a b; do echo $i; done); printf '%s' \"$x\" > \"$OUT\"") << QByteArray("a\nb");
        QTest::newRow("Funktion, set -T") << QByteArray(f + traced) << QByteArray("f > \"$OUT\"") << QByteArray("a\nb\n");
        QTest::newRow("Funktion, extdebug") << QByteArray(f + debug) << QByteArray("f > \"$OUT\"") << QByteArray("a\nb\n");
        QTest::newRow("gelesene Datei, set -T") << traced << QByteArray(". \"$SCRIPT\" > \"$OUT\"") << QByteArray("a\nb\n");
        QTest::newRow("Ersetzung, set -T") << traced << QByteArray("x=$(for i in a b; do echo $i; done); printf '%s' \"$x\" > \"$OUT\"") << QByteArray("a\nb");
    }
    void redirectedOutputStaysClean()
    {
        QFETCH(QByteArray, setup);
        QFETCH(QByteArray, command);
        QFETCH(QByteArray, content);
        const auto put = [&](const char *name, const char *text) { QFile f(m_dir.filePath(QString::fromLatin1(name))); return f.open(QIODevice::WriteOnly) && f.write(text) > 0; };
        QVERIFY(put("skript", "echo a\necho b\n") && put("ein", "a\nb\n"));
        const QString file = m_dir.filePath(QStringLiteral("aus"));
        QFile::remove(file);
        const QByteArray dir = m_dir.path().toUtf8();
        const QString o = order(run("OUT='" + dir + "/aus' IN='" + dir + "/ein' SCRIPT='" + dir + "/skript'\nsource \"$QTMUX_FILE\"\n" + setup, command + "\nexit\n"));
        QFile f(file);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.read(4096), content);
        QCOMPARE(o, QStringLiteral("D;0 A C D;0 A C "));
    }

    /// Dasselbe, wenn der Anwender die ganze Shell umleitet: In der Datei steht nur, was die Befehle ausgeben.
    void aRedirectedShellStaysClean()
    {
        const QString file = m_dir.filePath(QStringLiteral("alles"));
        QFile::remove(file);
        const QString o = order(run("OUT='" + file.toUtf8() + "'\nsource \"$QTMUX_FILE\"\n", "exec > \"$OUT\"\necho eins\nfor x in a b; do echo $x; done\nexit\n"));
        QFile f(file);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.read(4096), QByteArray("eins\na\nb\n"));
        QCOMPARE(o, QStringLiteral("D;0 A C D;0 A C D;0 A C D;0 A C "));
    }

    /// Ohne steuerndes Terminal (hier: Pipes und eine eigene Sitzung) keine Meldung und kein Fehler, auch mit `set -e`.
    void withoutATerminalTheShellGoesOn_data()
    {
        QTest::addColumn<QByteArray>("options");
        QTest::newRow("gewoehnlich") << QByteArray();
        QTest::newRow("set -e") << QByteArray("set -e\n");
    }
    void withoutATerminalTheShellGoesOn()
    {
        QFETCH(QByteArray, options);
        QProcess p;
#ifndef Q_OS_WIN
        p.setChildProcessModifier([] { ::setsid(); });
#endif
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(QStringLiteral("/bin/bash"), arguments(writeRc("source \"$QTMUX_FILE\"\nPS1='P> '\n" + options)));
        p.write("echo eins\necho zwei\nexit 5\n");
        p.closeWriteChannel();
        QVERIFY(p.waitForFinished(20000));
        const QString out = QString::fromUtf8(p.readAll());
        QVERIFY2(out.contains(QStringLiteral("zwei")) && !out.contains(QStringLiteral("/dev/tty")), qPrintable(out));
        QCOMPARE(p.exitCode(), 5);
        QVERIFY2(!out.contains(QStringLiteral("133;A")) && !out.contains(QStringLiteral("133;D")), qPrintable(out));
    }

    /// Mit `set -e` am Terminal: Ein Code ungleich 0, der die Shell nicht beendet, beendet sie auch durch uns nicht.
    void errexitDoesNotEndTheShellThroughUs()
    {
        const QString o = order(run("source \"$QTMUX_FILE\"\nset -e\n", "! true\nfalse && true\necho eins\nexit\n"));
        QCOMPARE(o, QStringLiteral("D;0 A C D;1 A C D;1 A C eins D;0 A C "));
    }

    /// Funktionen des Anwenders mit den Namen eingebauter Befehle laufen durch uns nicht.
    void functionsOfTheUserStayUnused()
    {
        const QString folder = m_dir.filePath(QStringLiteral("ein Ordner mit ä"));
        QVERIFY(QDir().mkpath(folder));
        const QString out = run("cd '" + folder.toUtf8() + "'\nprintf() { echo FREMD; }\ntrap() { echo FREMD; }\nread() { echo FREMD; }\nPROMPT_COMMAND='history -a'\nsource \"$QTMUX_FILE\"\n", "echo eins\nexit\n");
        QCOMPARE(order(out, QStringLiteral("eins|FREMD")), QStringLiteral("D;0 A C eins D;0 A C "));
        // Auch das Verzeichnis (OSC 7): Seine Kodierung läuft in einer Unter-Shell mit eigenem printf.
        const QString path = QString::fromLatin1(QUrl::toPercentEncoding(folder, "/:"));
        QVERIFY2(QRegularExpression(QStringLiteral("\033\\]7;file://[^/\007]*%1\007").arg(QRegularExpression::escape(path))).match(out).hasMatch(), qPrintable(path + QLatin1Char('\n') + out));
    }

    /// Vor bash 5.1 läuft von einer Liste nur der erste Eintrag. Tippt der Mensch einen Befehl, der einem anderen gleicht, meldet er
    /// darum einen Start. Und ein IFS, das der Anwender festgesetzt hat, stört nicht.
    void onlyWhatRunsIsCompared()
    {
        const QString out = run("PROMPT_COMMAND=('history -a' 'echo eins')\nsource \"$QTMUX_FILE\"\nreadonly IFS\n", "echo eins\nexit\n");
        const QString own = m_version >= 501 ? QStringLiteral("eins ") : QString();      // hier läuft auch der zweite, nach A
        QCOMPARE(order(out), QStringLiteral("D;0 A %1C eins D;0 A %1C ").arg(own));
        QVERIFY2(!out.contains(QStringLiteral("readonly variable")), qPrintable(out));
    }

    /// Ein leeres Stück in PROMPT_COMMAND trifft keinen Befehl, auch wenn die Shell FUNCNAME nicht mehr kennt.
    void anEmptyPieceHidesNothing()
    {
        const QString o = order(run("source \"$QTMUX_FILE\"\nPROMPT_COMMAND=\"$PROMPT_COMMAND; ;\"\nPROMPT_COMMAND=${PROMPT_COMMAND/; ;/$'\\n\\n'}\nunset FUNCNAME\n", "echo eins\nexit\n"));
        QCOMPARE(o, QStringLiteral("D;0 A C eins D;0 A C "));
    }

    /// Eine getippte Unter-Shell löst den Trap der alten bash nicht aus: kein Start. Das war immer so.
    void aTypedSubshell()
    {
        const QString o = order(run("source \"$QTMUX_FILE\"\n", "( echo eins )\nexit\n"));
        QCOMPARE(o, m_version >= 404 ? QStringLiteral("D;0 A C eins D;0 A C ") : QStringLiteral("D;0 A eins D;0 A C "));
    }

    /// Ein DEBUG-Trap, den der Anwender schon hat, bleibt in jeder bash: Die alte stellt ihn nach dem Lesen unserer Datei wieder her.
    /// Dort meldet dann niemand einen Start.
    void anExistingDebugTrap()
    {
        const QString out = run("trap 'echo \"[trap]\"' DEBUG\nsource \"$QTMUX_FILE\"\n", "echo eins\nexit\n");
        QCOMPARE(out.mid(out.indexOf(QStringLiteral("133;A"))).contains(QStringLiteral("[trap]")), true);
        QCOMPARE(order(out).count(QStringLiteral("C ")), m_version >= 404 ? 2 : 0);
    }

    /// Die Ausgabe von $(…) gehört dem Anwender, auch wenn der Trap in Unter-Shells läuft.
    void subshellsStayClean()
    {
        const QString out = run("source \"$QTMUX_FILE\"\nset -T\n", "x=$(true; printf abc)\nprintf '<%q>\\n' \"$x\"\nexit\n");
        QVERIFY2(out.contains(QStringLiteral("<abc>")), qPrintable(out));
    }

    /// In einem Skript richtet die Datei nichts ein; die Helfer gibt es trotzdem.
    void aScriptIsLeftAlone()
    {
        const QString rc = writeRc("source \"$QTMUX_FILE\"\necho \"[${PROMPT_COMMAND-}][${PS0-}][$(trap -p DEBUG)]\"\nqtmux-notify hallo\n");
        QProcess p;
        p.start(QStringLiteral("/bin/bash"), {rc});
        QVERIFY(p.waitForFinished(20000));
        QCOMPARE(p.readAllStandardOutput(), QByteArray("[][][]\n\033]9;hallo\007"));
    }

    /// Ein Werkzeug, das Funktionen vor jedem Befehl und vor jedem Prompt aufruft und dafür der letzte Eintrag in PROMPT_COMMAND
    /// bleiben muss: Es arbeitet weiter, und unsere Meldungen stimmen auch mit ihm.
    void aPreexecToolKeepsWorking_data()
    {
        QTest::addColumn<bool>("toolFirst");
        QTest::newRow("vor unserer Datei") << true;
        QTest::newRow("danach") << false;
    }
    void aPreexecToolKeepsWorking()
    {
        QFETCH(bool, toolFirst);
        const QByteArray tool = R"BASH(
bp_before() { printf '[preexec]'; }
bp_run() {
    [ -n "$bp_on" ] || return 0
    case $'\n'"$PROMPT_COMMAND"$'\n' in *$'\n'"$BASH_COMMAND"$'\n'*) bp_on=; return 0 ;; esac
    bp_on=
    bp_before
    [ -z "$bp_old" ] || eval "$bp_old"
    return 0
}
bp_first() { printf '[precmd]'; }
bp_last() { bp_on=1; }
bp_install() {
    bp_old=$(printf '%s\n' "$bp_trap" | sed "s/^trap -- '\(.*\)' DEBUG\$/\1/")
    trap bp_run DEBUG
    local rest=${PROMPT_COMMAND//$'bp_trap=$(trap -p DEBUG)\ntrap - DEBUG\nbp_install'/:}
    PROMPT_COMMAND=$'bp_first\n'"$rest"$'\nbp_last'
    bp_first; bp_last
}
PROMPT_COMMAND="${PROMPT_COMMAND:+$PROMPT_COMMAND$'\n'}"$'bp_trap=$(trap -p DEBUG)\ntrap - DEBUG\nbp_install'
)BASH";
        const QByteArray ours = "source \"$QTMUX_FILE\"\n";
        const QString out = run(toolFirst ? tool + ours : ours + tool, "echo eins\nfalse\n\nexit\n");
        QCOMPARE(out.count(QStringLiteral("[preexec]")), 3);
        QCOMPARE(out.count(QStringLiteral("[precmd]")), 4);
        // Vor jedem getippten Befehl beides, die Funktion des Werkzeugs und unser Start: Der Trap ruft erst sie und dann uns, PS0
        // kommt vor dem Trap. Vor dem Prompt setzt sich dieses Werkzeug selbst an die erste Stelle, gleich wer zuerst geladen war.
        const QString o = order(out, QStringLiteral("eins|\\[preexec\\]|\\[precmd\\]"));
        const QString start = m_version >= 404 ? QStringLiteral("C \\[preexec\\] ") : QStringLiteral("\\[preexec\\] C ");
        const QString prompt = QStringLiteral("\\[precmd\\] D;%1 A ");
        const QString want = start + QStringLiteral("eins ") + prompt.arg(0) + start + prompt.arg(QStringLiteral("\\d")) + prompt.arg(QStringLiteral("\\d")) + start + QLatin1Char('$');
        QVERIFY2(QRegularExpression(want).match(o).hasMatch(), qPrintable(o));
    }

    /// PROMPT_COMMAND bleibt, was es war: Text oder Liste. Manche Werkzeuge richten sich nach dem Typ; vor bash 5.1 läuft von einer
    /// Liste nur der erste Eintrag, wir liefen dann nie.
    void theTypeStays_data()
    {
        QTest::addColumn<QByteArray>("before");
        QTest::addColumn<bool>("list");
        QTest::newRow("nichts") << QByteArray() << false;
        QTest::newRow("Text") << QByteArray("PROMPT_COMMAND='history -a'\n") << false;
        QTest::newRow("Liste") << QByteArray("PROMPT_COMMAND=('history -a' ':')\n") << true;
    }
    void theTypeStays()
    {
        QFETCH(QByteArray, before);
        QFETCH(bool, list);
        // TYP'' statt TYP: Im Terminal steht auch die Eingabe.
        const QByteArray look = "case $(declare -p PROMPT_COMMAND) in 'declare -a'*) echo TYP''=liste ;; *) echo TYP''=text ;; esac\n";
        const QString out = run(before + "source \"$QTMUX_FILE\"\n" + look, look + ":\n" + look + "exit\n");
        QCOMPARE(out.count(QStringLiteral("TYP=liste")), list ? 3 : 0);
        QCOMPARE(out.count(QStringLiteral("TYP=text")), list ? 0 : 3);
    }
    /// So wählt es ein solches Werkzeug, eingetragen nach uns und vorne.
    void aToolThatAsksForTheTypeKeepsUs()
    {
        const QByteArray tool = "x() { :; }\ncase $(declare -p PROMPT_COMMAND) in\n'declare -a'*) PROMPT_COMMAND=(x \"${PROMPT_COMMAND[@]}\") ;;\n"
                                "*) PROMPT_COMMAND=\"x${PROMPT_COMMAND:+;$PROMPT_COMMAND}\" ;;\nesac\n";
        const QString o = order(run("source \"$QTMUX_FILE\"\n" + tool, "echo eins\n\nexit\n"));
        QVERIFY2(QRegularExpression(QStringLiteral("^D;0 A C eins D;0 A D;0 A C $")).match(o).hasMatch(), qPrintable(o));
    }

    /// Der Anwender sieht den Code seines Befehls, in PROMPT_COMMAND hinter uns und im Prompt.
    void theExitCodeStaysVisible()
    {
        const QString out = run("PROMPT_COMMAND='e=$?; echo \"PC=$e\"'\nsource \"$QTMUX_FILE\"\nPS1='PS=$? '\n", "(exit 7)\nexit 0\n");
        QVERIFY2(out.contains(QStringLiteral("PC=7")), qPrintable(out));
        QVERIFY2(out.contains(QStringLiteral("PS=7")), qPrintable(out));
    }

    /// Während man tippt, beginnt kein Befehl: weder beim Vervollständigen durch eine Funktion noch durch eine Taste, an die ein
    /// Befehl gebunden ist. Das Zweite lässt sich vor bash 4.4 nicht erkennen.
    void nothingStartsWhileTyping()
    {
        const QString rc = writeRc("source \"$QTMUX_FILE\"\nPS1='P> '\n_qqt() { local x; x=1; COMPREPLY=(ab ac); }\ncomplete -F _qqt qqt\n"
                                   "taste() { echo TASTE; }\nbind -x '\"\\C-t\": taste'\n");
        PtyBackend pty;
        QByteArray out;
        connect(&pty, &ITerminalBackend::dataReceived, this, [&](const QByteArray &d) { out += d; });
        pty.setProgram(QStringLiteral("/bin/bash"));
        pty.setArguments(arguments(rc));
        pty.start(80, 24);
        QTRY_VERIFY2_WITH_TIMEOUT(out.contains("133;A") && out.contains("P> "), out.constData(), 20000);
        out.clear();
        pty.write("qqt ");
        for (int tab = 0; tab < 50 && !(out.contains("ab") && out.contains("ac")); ++tab) {
            pty.write("\t");
            QTest::qWait(100);
        }
        QVERIFY2(out.contains("ab") && out.contains("ac"), out.constData());
        QCOMPARE(order(QString::fromUtf8(out)), QString());
        out.clear();
        pty.write("\x14");
        QTRY_VERIFY2_WITH_TIMEOUT(out.contains("TASTE"), out.constData(), 20000);
        QTest::qWait(100);
        QCOMPARE(order(QString::fromUtf8(out)), m_version >= 404 ? QString() : QStringLiteral("C "));
        pty.terminate();
    }
};

#define main testMain
QTEST_GUILESS_MAIN(TestBashIntegration)
#undef main
int main(int argc, char **argv)
{
    // Als eigener Rückgabewert (SKIP_RETURN_CODE in CMakeLists.txt): Ein Ausdruck über die Ausgabe griff auf dem Windows-Runner
    // nicht, dort stand „Passed“.
#ifdef Q_OS_WIN
    const bool bash = false;        // auch nicht die von Git: Sie hängt an keiner Pseudo-Konsole von QTmux
#else
    const bool bash = QFileInfo::exists(QStringLiteral("/bin/bash"));
#endif
    if (!bash) {
        std::printf("Kein /bin/bash, nichts gemessen.\n");
        return 77;
    }
    return testMain(argc, argv);
}
#include "tst_bashintegration.moc"
