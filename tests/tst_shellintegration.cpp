#include <QtTest>
#include <QRegularExpression>
#include <QProcessEnvironment>
#include <QProcess>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include "ShellIntegration.h"

using namespace qtmux;

// QTMUX-38: Die Shell-Helfer lagen nur im Repo — wer QTmux installiert, hatte sie nicht.
// Jetzt stecken sie als Ressource im Binary und werden auf Wunsch an einen stabilen Ort
// geschrieben.
class TestShellIntegration : public QObject {
    Q_OBJECT
private slots:
    void allBundledFilesExistInResources();
    void installWritesEveryFile();
    void shellScriptsBecomeExecutable();
    void secondRunReportsUnchanged();
    void changedFileIsRestored();
    void defaultTargetIsProfileIndependent();
    void hookExampleNamesAnExistingFile();
    void failsLoudlyOnUnwritableTarget();
    void bashReportsThePromptLast_data();
    void bashReportsThePromptLast();
};

// 🔑 Der eigentliche Wächter für die Ressource: qtmux_core ist eine STATISCHE Bibliothek,
// und ein Linker darf Objektdateien verwerfen, auf die niemand verweist. Fällt dieser Test,
// ist die Ressource zwar gebaut, aber nicht im Programm — und `install()` liefe in den
// "Mitgelieferte Datei fehlt"-Zweig.
void TestShellIntegration::allBundledFilesExistInResources() {
    const QStringList files = ShellIntegration::bundledFiles();
    QVERIFY(!files.isEmpty());
    for (const QString &f : files) {
        const QString res = QStringLiteral(":/shell-integration/") + f;
        QVERIFY2(QFile::exists(res), qPrintable(res));
        QFile fh(res);
        QVERIFY2(fh.open(QIODevice::ReadOnly), qPrintable(res));
        QVERIFY2(fh.size() > 0, qPrintable(res));
    }
    // Beide Haelften des Ereignisweges muessen dabei sein (Senden UND Warten) — genau
    // darauf verweist die Doku, und genau die fehlten dem Installationsnutzer.
    QVERIFY(files.contains(QStringLiteral("qtmux-emit.sh")));
    QVERIFY(files.contains(QStringLiteral("qtmux-wait.sh")));
    QVERIFY(files.contains(QStringLiteral("qtmux-emit.cmd")));
    QVERIFY(files.contains(QStringLiteral("qtmux-wait.cmd")));
    // Der Hook-Helfer für den Nachrichten-Eingang (send_message ohne Eingabezeile).
    QVERIFY(files.contains(QStringLiteral("qtmux-inbox.sh")));
    // Der Hook-Helfer, der die Kennung der Unterhaltung meldet (exakte Wiederherstellung).
    QVERIFY(files.contains(QStringLiteral("qtmux-agent-session.sh")));
    // Der Helfer für den Umstieg von einer Fassung ohne exakte Wiederherstellung.
    QVERIFY(files.contains(QStringLiteral("qtmux-migrate-sessions.sh")));
    QVERIFY(files.contains(QStringLiteral("qtmux-migrate-sessions.ps1")));   // dito unter Windows
}

void TestShellIntegration::installWritesEveryFile() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString target = tmp.filePath(QStringLiteral("shell-integration"));

    const ShellIntegrationResult r = ShellIntegration::install(target);
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.targetDir, target);
    QCOMPARE(r.written.size(), ShellIntegration::bundledFiles().size());
    QVERIFY(r.unchanged.isEmpty());

    for (const QString &f : ShellIntegration::bundledFiles()) {
        const QString path = target + QLatin1Char('/') + f;
        QVERIFY2(QFile::exists(path), qPrintable(path));
        // Inhaltsgleich mit der Ressource — sonst hilft die Datei nicht weiter.
        QFile a(QStringLiteral(":/shell-integration/") + f), b(path);
        QVERIFY(a.open(QIODevice::ReadOnly) && b.open(QIODevice::ReadOnly));
        QCOMPARE(b.readAll(), a.readAll());
    }
}

// Ohne Ausfuehrbar-Bit scheitert der Hook mit "Permission denied" — und zwar erst dann,
// wenn der Agent fertig ist, also genau im unguenstigsten Moment.
void TestShellIntegration::shellScriptsBecomeExecutable() {
#if defined(Q_OS_WIN)
    QSKIP("Ausführbar-Bit ist unter Windows bedeutungslos");
#else
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QVERIFY(ShellIntegration::install(tmp.path()).ok);
    for (const QString &f : ShellIntegration::bundledFiles()) {
        const QFileInfo fi(tmp.path() + QLatin1Char('/') + f);
        if (f.endsWith(QStringLiteral(".sh")))
            QVERIFY2(fi.isExecutable(), qPrintable(f));
        else
            QVERIFY2(!fi.isExecutable(), qPrintable(f));   // nur Skripte, nicht README.md
    }
#endif
}

// Zweiter Lauf darf nicht sinnlos schreiben: sonst wandern bei jedem Aufruf die
// Zeitstempel, und der Anwender kann nicht erkennen, ob sich wirklich etwas geaendert hat.
void TestShellIntegration::secondRunReportsUnchanged() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QVERIFY(ShellIntegration::install(tmp.path()).ok);

    const ShellIntegrationResult again = ShellIntegration::install(tmp.path());
    QVERIFY2(again.ok, qPrintable(again.error));
    QVERIFY(again.written.isEmpty());
    QCOMPARE(again.unchanged.size(), ShellIntegration::bundledFiles().size());
}

// Eine veraltete oder beschaedigte Datei muss wieder zur laufenden Fassung werden —
// das ist der Punkt "keine Versionsdrift" aus dem Ticket.
void TestShellIntegration::changedFileIsRestored() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QVERIFY(ShellIntegration::install(tmp.path()).ok);

    const QString victim = tmp.path() + QStringLiteral("/qtmux-emit.sh");
    { QFile f(victim); QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
      f.write("# kaputt\n"); }

    const ShellIntegrationResult r = ShellIntegration::install(tmp.path());
    QVERIFY2(r.ok, qPrintable(r.error));
    QCOMPARE(r.written, QStringList{QStringLiteral("qtmux-emit.sh")});

    QFile a(QStringLiteral(":/shell-integration/qtmux-emit.sh")), b(victim);
    QVERIFY(a.open(QIODevice::ReadOnly) && b.open(QIODevice::ReadOnly));
    QCOMPARE(b.readAll(), a.readAll());
}

// 🔑 Das Ziel darf NICHT vom Profil abhaengen: ein Hook-Eintrag gilt fuer alle Profile.
// QStandardPaths::AppDataLocation traegt den applicationName, und der bekommt bei
// --profile/QTMUX_PROFILE ein Suffix — der Pfad waere dann je Instanz ein anderer.
void TestShellIntegration::defaultTargetIsProfileIndependent() {
    const QString before = ShellIntegration::defaultTargetDir();
    QVERIFY(!before.isEmpty());
    QVERIFY(before.endsWith(QStringLiteral("/QTmux/shell-integration")));

    const QString oldName = QCoreApplication::applicationName();
    QCoreApplication::setApplicationName(QStringLiteral("QTmux-testprofil"));
    QCOMPARE(ShellIntegration::defaultTargetDir(), before);
    QCoreApplication::setApplicationName(oldName);
}

void TestShellIntegration::hookExampleNamesAnExistingFile() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QVERIFY(ShellIntegration::install(tmp.path()).ok);

    const QString line = ShellIntegration::hookCommandExample(tmp.path());
    QVERIFY(!line.isEmpty());
    // Der erste Token ist der Pfad; er MUSS auf eine tatsaechlich geschriebene Datei
    // zeigen — eine Beispielzeile, die ins Leere greift, ist schlimmer als keine.
    const QString path = line.left(line.indexOf(QStringLiteral(" done")));
    QVERIFY2(QFile::exists(path), qPrintable(path));
}

// Ein stiller Teilerfolg waere hier besonders teuer: Der Anwender traegt den Hook ein
// und merkt erst Wochen spaeter, dass nie ein Ereignis ankam.
void TestShellIntegration::failsLoudlyOnUnwritableTarget() {
#if defined(Q_OS_WIN)
    QSKIP("Rechte-Modell unterscheidet sich; der Pfad wird unter Unix geprüft");
#else
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString ro = tmp.filePath(QStringLiteral("nurlesen"));
    QVERIFY(QDir().mkpath(ro));
    QVERIFY(QFile::setPermissions(ro, QFileDevice::ReadOwner | QFileDevice::ExeOwner));

    const ShellIntegrationResult r = ShellIntegration::install(ro + QStringLiteral("/ziel"));
    QVERIFY(!r.ok);
    QVERIFY(!r.error.isEmpty());

    QFile::setPermissions(ro, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                  | QFileDevice::ExeOwner);   // sonst scheitert das Aufräumen
#endif
}

// Bash führt den DEBUG-Trap auch für PROMPT_COMMAND aus. Steht dort mehr als unser Befehl, kam nach dem Prompt (A) sofort
// „Befehl startet“ (C), und QTmux hielt die wartende Shell für beschäftigt. An der echten bash dieses Rechners.
void TestShellIntegration::bashReportsThePromptLast_data() {
    QTest::addColumn<QByteArray>("before");     // in der .bashrc vor unserer Datei
    QTest::addColumn<QByteArray>("after");      // und dahinter
    QTest::newRow("nichts") << QByteArray() << QByteArray();
    QTest::newRow("history -a") << QByteArray("PROMPT_COMMAND='history -a'\n") << QByteArray();
    QTest::newRow("Liste") << QByteArray("PROMPT_COMMAND=('history -a' 'printf ZWEITER')\n") << QByteArray();
    QTest::newRow("Prompt-Werkzeug") << QByteArray("werkzeug() { local x=1; PS1='P> '; }\nPROMPT_COMMAND=werkzeug\n") << QByteArray();
    QTest::newRow("danach eingetragen") << QByteArray() << QByteArray("PROMPT_COMMAND=\"$PROMPT_COMMAND; history -a\"\n");
    QTest::newRow("zweimal gelesen") << QByteArray() << QByteArray("source \"$QTMUX_FILE\"\n");
    QTest::newRow("set -u") << QByteArray("set -u\n") << QByteArray();
}
void TestShellIntegration::bashReportsThePromptLast() {
#ifdef Q_OS_WIN
    QSKIP("keine bash");
#else
    QFETCH(QByteArray, before);
    QFETCH(QByteArray, after);
    if (!QFileInfo::exists(QStringLiteral("/bin/bash"))) QSKIP("/bin/bash fehlt");
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("qtmux.bash")), rc = dir.filePath(QStringLiteral("rc"));
    QVERIFY(QFile::copy(QStringLiteral(QTMUX_SOURCE_DIR "/shell-integration/qtmux.bash"), file));
    QFile f(rc);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(before + "source \"$QTMUX_FILE\"\n" + after);
    f.close();
    QProcess p;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("QTMUX_FILE"), file);
    env.insert(QStringLiteral("HISTFILE"), dir.filePath(QStringLiteral("verlauf")));
    env.remove(QStringLiteral("PROMPT_COMMAND"));
    p.setProcessEnvironment(env);
    p.start(QStringLiteral("/bin/bash"), {QStringLiteral("--noprofile"), QStringLiteral("--rcfile"), rc, QStringLiteral("-i")});
    p.write("echo eins\nfalse\n\nexit\n");
    p.closeWriteChannel();
    QVERIFY(p.waitForFinished(20000));
    const QString out = QString::fromUtf8(p.readAllStandardOutput());
    QString order;
    static const QRegularExpression mark(QStringLiteral("\033\\]133;([^\007]*)\007|(eins|ZWEITER)"));
    for (auto it = mark.globalMatch(out); it.hasNext();) { const auto m = it.next(); order += (m.captured(1).isEmpty() ? m.captured(2) : m.captured(1)) + QLatin1Char(' '); }
    // Wer sich erst danach einträgt, sieht am allerersten Prompt noch ein C zu viel; ab dem zweiten stimmt es.
    if (!after.isEmpty() && order.startsWith(QStringLiteral("D;0 A C C "))) order.remove(6, 2);
    // Eine Liste führt bash erst ab 5.1 ganz aus, davor nur ihren ersten Eintrag. Läuft der zweite, dann vor jedem Prompt.
    if (before.contains("ZWEITER")) {
        QProcess v;
        v.start(QStringLiteral("/bin/bash"), {QStringLiteral("-c"), QStringLiteral("echo $((BASH_VERSINFO[0] * 100 + BASH_VERSINFO[1]))")});
        QVERIFY(v.waitForFinished(20000));
        const int version = v.readAllStandardOutput().trimmed().toInt();
        QVERIFY(version >= 300);
        QCOMPARE(order.count(QStringLiteral("ZWEITER A ")), version >= 501 ? 4 : 0);
        order.remove(QStringLiteral("ZWEITER "));
    }
    QVERIFY2(QRegularExpression(QStringLiteral("^D;0 A C eins D;0 A C D;1 A D;1 A C $")).match(order).hasMatch(), qPrintable(order));
#endif
}

QTEST_MAIN(TestShellIntegration)
#include "tst_shellintegration.moc"
