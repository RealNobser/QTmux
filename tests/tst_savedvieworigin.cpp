#include <QtTest>
#include "OwnSettings.h"
#include "TestSpeaks.h"

#include "HierarchyStore.h"
#include "InstallationId.h"
#include "SavedViewPlan.h"
#include "SettingsIo.h"

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

/// Herkunft einer gespeicherten Sicht (QTMUX-210): Kennung der Installation, und was eine fremde Sicht bedeutet.
namespace qtmux {

using namespace savedview;

class TestSavedViewOrigin : public QObject {
    Q_OBJECT

    static SavedView viewOf(const QList<SessionEntry> &sessions, const QString &installation)
    {
        SavedView v;
        v.installation = installation;
        for (const SessionEntry &s : sessions) {
            SavedWindow w;
            w.sessions = {s};
            v.windows << w;
        }
        return v;
    }
    static SessionEntry agent(const QString &uid, const QString &ref, const QString &line)
    {
        SessionEntry s;
        s.uid = uid;
        s.agentId = "claude";
        s.agentSessionRef = ref;
        s.agentCommand = line;
        return s;
    }
    static void write(const QString &path, const QByteArray &data)
    {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write(data) == data.size());
    }

private slots:
    void initTestCase()
    {
        QVERIFY(qtmux_test::useOwnSettings("savedvieworigin"));
        QStandardPaths::setTestModeEnabled(true);
    }

    void staysTheSame()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("neu/installation-id");
        const InstallationId a = installationId(path);
        QVERIFY2(a.ok(), qPrintable(a.message));
        QVERIFY(isId(a.id) && a.message.isEmpty());
        QCOMPARE(installationId(path).id, a.id);
        QVERIFY(installationId(dir.filePath("anderes/installation-id")).id != a.id);
        QCOMPARE(QDir(dir.filePath("neu")).entryList(QDir::Files | QDir::Hidden), QStringList{"installation-id"});   // kein Rest
#if !defined(Q_OS_WIN)
        QVERIFY(!(QFileInfo(path).permissions() & (QFileDevice::ReadGroup | QFileDevice::ReadOther)));
#endif
    }

    void everyProfileHasItsOwn()
    {
        const QString name = QCoreApplication::applicationName();
        const auto back = qScopeGuard([&] { QCoreApplication::setApplicationName(name); });
        const QString one = installationIdFile();
        QCOMPARE(QFileInfo(one).absolutePath(), QFileInfo(HierarchyStore::profileFilePath("x")).absolutePath());
        QCoreApplication::setApplicationName(name + "-zwei");
        QVERIFY(installationIdFile() != one);
    }

    void brokenContentIsKeptAndSaid()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("id");
        for (const QByteArray &bad : {QByteArray(), QByteArray("keine Kennung"), QByteArray(5000, 'a'), QByteArray("\0\1", 2),
                                      newId().toUtf8() + "\n" + newId().toUtf8()}) {
            write(path, bad);
            const InstallationId r = installationId(path);
            QVERIFY(!r.ok() && !r.message.isEmpty());
            QFile f(path);
            QVERIFY(f.open(QIODevice::ReadOnly));
            QCOMPARE(f.readAll(), bad);
        }
        QVERIFY(QFile::remove(path));
        QVERIFY(QDir().mkpath(path));       // ein Ordner an ihrer Stelle
        QVERIFY(!installationId(path).ok());
    }

    void noPlaceToWrite()
    {
        QTemporaryDir dir;
        write(dir.filePath("datei"), "x");
        const InstallationId r = installationId(dir.filePath("datei/installation-id"));    // auf jedem System nicht anzulegen
        QVERIFY(!r.ok() && !r.message.isEmpty());
#if !defined(Q_OS_WIN)
        const QString closed = dir.filePath("zu");
        QVERIFY(QDir().mkpath(closed));
        QVERIFY(QFile::setPermissions(closed, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        const auto open = qScopeGuard([&] { QFile::setPermissions(closed, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner); });
        if (QFile probe(closed + "/probe"); probe.open(QIODevice::WriteOnly)) QSKIP("Dieser Benutzer darf überall schreiben (root).");
        QVERIFY(!installationId(closed + "/installation-id").ok());
        QVERIFY(QFile::link(dir.filePath("nirgends"), dir.filePath("verweis")));
        const InstallationId dangling = installationId(dir.filePath("verweis"));
        QVERIFY(!dangling.ok() && dangling.message.contains("lesen"));     // er gilt als vorhanden, nicht als „noch nichts da“
        QVERIFY(!QFileInfo::exists(dir.filePath("nirgends")));
#endif
    }

    // Mehrere Prozesse legen zugleich die erste Kennung an, viele Runden. Alle bekommen die, die danach in der Datei
    // steht. Die Kinder sind dieses Programm selbst (`main` unten); sie beginnen jede Runde zur selben Uhrzeit.
    void severalProcessesGetTheSame()
    {
        constexpr int kProcesses = 8, kRounds = 60;
        QTemporaryDir dir;
        std::vector<std::unique_ptr<QProcess>> children;
        for (int i = 0; i < kProcesses; ++i) {
            auto &p = children.emplace_back(std::make_unique<QProcess>());
            p->setProcessChannelMode(QProcess::ForwardedErrorChannel);
            p->start(QCoreApplication::applicationFilePath(), {"--create-ids", dir.path(), QString::number(kRounds)});
            QVERIFY2(p->waitForStarted(10000), qPrintable(p->errorString()));
        }
        const auto line = [](QProcess &p) {
            QDeadlineTimer limit(20000);
            while (!p.canReadLine() && !limit.hasExpired() && p.state() != QProcess::NotRunning) p.waitForReadyRead(200);
            return QString::fromUtf8(p.readLine()).trimmed();
        };
        for (auto &p : children) QCOMPARE(line(*p), QStringLiteral("ready"));
        const QByteArray start = QByteArray::number(QDateTime::currentMSecsSinceEpoch() + 300) + '\n';
        for (auto &p : children) QVERIFY(p->write(start) == start.size() && p->waitForBytesWritten(5000));

        QList<QStringList> got(kRounds);
        for (auto &p : children)
            for (int r = 0; r < kRounds; ++r) got[r] << line(*p);
        for (auto &p : children) QVERIFY(p->waitForFinished(20000) && p->exitStatus() == QProcess::NormalExit && p->exitCode() == 0);
        int lost = 0;
        for (int r = 0; r < kRounds; ++r) {
            const QDir folder(dir.filePath(QString::number(r)));
            QCOMPARE(folder.entryList(QDir::Files | QDir::Hidden), QStringList{"installation-id"});
            const InstallationId now = installationId(folder.filePath("installation-id"));
            QVERIFY2(now.ok(), qPrintable(now.message));
            if (got[r] != QStringList(kProcesses, now.id)) {
                if (!lost++) qWarning().noquote() << "Runde" << r << "in der Datei" << now.id << "geliefert" << got[r];
            }
        }
        QCOMPARE(lost, 0);
    }

    void anotherOneWasFaster()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("installation-id"), theirs = newId();
        const InstallationId r = installationId(path, [&](const QString &from, const QString &to, QString *why) {
            write(to, theirs.toUtf8());                 // genau dazwischen
            return publishNew(from, to, why);
        });
        QCOMPARE(r.id, theirs);
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden), QStringList{"installation-id"});
    }

    // Unter Windows ist eine Datei gleich nach dem Anlegen kurz gesperrt. Hier stellt eine Attrappe das auf jedem System nach.
    void aShortLockIsWaitedFor_data()
    {
        QTest::addColumn<bool>("there");
        QTest::addColumn<int>("locked");        // so oft; -1 bleibt gesperrt
        QTest::addColumn<bool>("busy");
        QTest::addColumn<bool>("ok");
        QTest::newRow("kurz, vorhanden") << true << 3 << true << true;
        QTest::newRow("kurz, selbst angelegt") << false << 3 << true << true;
        QTest::newRow("bleibt gesperrt") << true << -1 << true << false;
        QTest::newRow("bleibt gesperrt, selbst angelegt") << false << -1 << true << false;
        QTest::newRow("anderer Fehler: sofort") << true << -1 << false << false;
    }
    void aShortLockIsWaitedFor()
    {
        QFETCH(bool, there);
        QFETCH(int, locked);
        QFETCH(bool, busy);
        QFETCH(bool, ok);
        QTemporaryDir dir;
        const QString path = dir.filePath("installation-id");
        if (there) write(path, newId().toUtf8());
        int reads = 0, published = 0;
        QElapsedTimer t;
        t.start();
        const InstallationId r = installationId(path,
            [&](const QString &from, const QString &to, QString *why) { ++published; return publishNew(from, to, why); },
            [&](const QString &p, qint64 most) {
                if (locked < 0 || reads < locked) { ++reads; safefile::Result f; f.error = "gesperrt"; f.busy = busy; return f; }
                ++reads;
                return safefile::read(p, most);
            });
        QCOMPARE(r.ok(), ok);
        QCOMPARE(published, there ? 0 : 1);             // nie eine neue Kennung, weil das Lesen scheiterte
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString inFile = QString::fromUtf8(f.readAll()).trimmed();
        if (ok) {
            QCOMPARE(r.id, inFile);
            QCOMPARE(reads, locked + 1);
        } else {
            QVERIFY2(r.message.contains("gesperrt"), qPrintable(r.message));
            QVERIFY(isId(inFile));
            QCOMPARE(reads > 1, busy);
            QVERIFY2(t.elapsed() < 5000, qPrintable(QString::number(t.elapsed())));      // begrenzt
        }
    }
    // Die wirkliche Sperre: Nur Windows kennt sie, und nur dort sagt der Leser „busy“.
    void aRealLockIsRecognised()
    {
#ifdef Q_OS_WIN
        QTemporaryDir dir;
        const QString path = dir.filePath("installation-id"), id = newId();
        write(path, id.toUtf8());
        const QString native = QDir::toNativeSeparators(path);
        HANDLE h = CreateFileW(reinterpret_cast<const wchar_t *>(native.utf16()), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        QVERIFY(h != INVALID_HANDLE_VALUE);
        const safefile::Result r = safefile::read(path, 1024);
        const InstallationId held = installationId(path);
        CloseHandle(h);
        QVERIFY2(!r.ok && r.busy, qPrintable(r.error));
        QVERIFY(!held.ok());
        QCOMPARE(installationId(path).id, id);
#else
        QSKIP("Diese Sperre gibt es nur unter Windows; die Regel dazu prüft aShortLockIsWaitedFor.");
#endif
    }

    void theNameCannotBeGiven()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("installation-id");
        const InstallationId r = installationId(path, [](const QString &, const QString &, QString *why) {
            *why = "geht hier nicht";
            return false;
        });
        QVERIFY(!r.ok() && r.message.contains("geht hier nicht"));
        QVERIFY(QDir(dir.path()).isEmpty(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot));      // auch kein Rest
        QVERIFY(installationId(path).ok());             // beim nächsten Mal geht es

        // Der Handgriff selbst: ersetzt nichts und nennt den Grund.
        write(dir.filePath("neu"), "neu");
        write(dir.filePath("alt"), "alt");
        QString why;
        QVERIFY(!publishNew(dir.filePath("neu"), dir.filePath("alt"), &why) && !why.isEmpty());
        QFile old(dir.filePath("alt"));
        QVERIFY(old.open(QIODevice::ReadOnly));
        QCOMPARE(old.readAll(), QByteArray("alt"));
        why.clear();
        QVERIFY(!publishNew(dir.filePath("fehlt"), dir.filePath("ziel"), &why) && !why.isEmpty());
    }

    // Was ein beendeter Prozess liegen ließ, hält niemanden auf.
    void aLeftOverDraftStopsNobody()
    {
        QTemporaryDir dir;
        write(dir.filePath("installation-id." + newId()), "halb");
        QVERIFY(installationId(dir.filePath("installation-id")).ok());
    }

    void isNotExported()
    {
        const auto tidy = qScopeGuard([] { QFile::remove(installationIdFile()); });
        const InstallationId r = installationId(installationIdFile());
        QVERIFY2(r.ok(), qPrintable(r.message));
        QSettings().setValue("ui/language", "de");
        const QByteArray exported = SettingsIo().exportJson();
        QVERIFY(exported.contains("ui/language"));      // der Export ist nicht einfach leer
        QVERIFY(!exported.contains(r.id.toUtf8()));
        for (const QString &key : QSettings().allKeys()) QVERIFY(!QSettings().value(key).toString().contains(r.id));
    }

    void foreignAgentsBeginAnew()
    {
        const QString here = newId();
        const QList<SessionEntry> sessions{agent("a", "ref-1", "claude --model opus"), agent("b", {}, "claude --resume ref-2"), agent("c", {}, "claude"),
                                           agent("d", {}, "claude --resume=\"ref-4\""),
                                           agent("e", {}, "claude --continue"), agent("f", {}, "claude --resume \"ref-6\""),
                                           agent("g", {}, "claude \"--resume\" ref-7"), agent("h", "ref-8", "claude --model x \"ref-8\"")};
        PlanInput in;
        in.installation = here;
        const Plan own = planRestore(viewOf(sessions, here), in);
        QVERIFY(!own.foreign && own.notes.isEmpty());
        QCOMPARE(own.windows[0].panes[0].session.agentSessionRef, QStringLiteral("ref-1"));

        for (const QString &origin : {newId(), QString()}) {
            const Plan p = planRestore(viewOf(sessions, origin), in);
            QVERIFY(p.foreign);
            QCOMPARE(p.notes, (QList<Note>{{"a", 0, Reason::ConversationElsewhere, "ref-1"}, {"b", 1, Reason::ConversationElsewhere, "ref-2"},
                                          {"d", 3, Reason::ConversationElsewhere, "ref-4"}, {"e", 4, Reason::ConversationElsewhere, {}},
                                          {"f", 5, Reason::ConversationElsewhere, "ref-6"}, {"g", 6, Reason::ConversationInLine, "ref-7"},
                                          {"h", 7, Reason::ConversationElsewhere, "ref-8"}}));
            for (const PlannedWindow &w : p.windows) {
                QVERIFY(w.panes[0].startAgent);
                QCOMPARE(w.panes[0].session.agentSessionRef, QString());
            }
            QCOMPARE(p.windows[0].panes[0].session.agentCommand, QStringLiteral("claude --model opus"));
            for (int i : {1, 3, 5}) QCOMPARE(p.windows[i].panes[0].session.agentCommand, QStringLiteral("claude"));
            QCOMPARE(p.windows[7].panes[0].session.agentCommand, QStringLiteral("claude --model x"));    // Rest einer älteren Fassung
        }
        // Der Rest einer älteren Fassung geht auch aus dem Programm.
        SessionEntry program = agent("p", "ref-8", {});
        program.program = "claude 'ref-8' --model x";
        QCOMPARE(planRestore(viewOf({program}, newId()), in).windows[0].panes[0].session.program, QStringLiteral("claude --model x"));

        // Ohne eigene Kennung lässt es sich nicht sagen: Dann gilt sie als fremd.
        QVERIFY(isForeign(viewOf({}, here), {}) && isForeign(viewOf({}, {}), {}));

        // Läuft das Gespräch hier doch, startet es auch aus einer fremden Sicht nicht ein zweites Mal.
        in.running = {{"x", "claude", "ref-1"}};
        const Plan p = planRestore(viewOf({sessions[0]}, newId()), in);
        QCOMPARE(p.notes, (QList<Note>{{"a", 0, Reason::ConversationRunning, "x"}}));
        QVERIFY(!p.windows[0].panes[0].startAgent);
    }

    // Was `cleanStartLine` nicht kennt, bleibt in der Zeile. Es sieht aber nie wie ein gewöhnlicher Start aus.
    void otherAgentsInAForeignView()
    {
        const QString here = newId();
        SessionEntry program = agent("p", {}, {});
        program.program = "codex resume --last";
        SessionEntry both = agent("b", {}, "claude");
        both.program = "codex resume ref-8";
        const QList<SessionEntry> sessions{agent("a", {}, "codex resume ref-1"), agent("l", {}, "codex resume --last"), program, agent("n", {}, "codex --model x"),
                                           agent("r", "ref-5", "codex"), agent("g", "ref-6", "gemini --resume"), both, agent("o", {}, "./start.sh"),
                                           agent("h", {}, "claude attach ref-9"), agent("w", {}, "claude --cloud ref-9"), agent("z", {}, "claude --model x")};
        PlanInput in;
        in.installation = here;
        QCOMPARE(planRestore(viewOf(sessions, here), in).notes, QList<Note>());
        const Plan p = planRestore(viewOf(sessions, newId()), in);
        QCOMPARE(p.notes, (QList<Note>{{"a", 0, Reason::ConversationInLine, "ref-1"}, {"l", 1, Reason::ConversationInLine, {}},
                                      {"p", 2, Reason::ConversationInLine, {}}, {"n", 3, Reason::ConversationUnknown, {}}, {"r", 4, Reason::ConversationElsewhere, "ref-5"},
                                      {"g", 5, Reason::ConversationUnknown, "ref-6"}, {"b", 6, Reason::ConversationInLine, {}},
                                      {"o", 7, Reason::ConversationUnknown, {}}, {"h", 8, Reason::ConversationInLine, {}},
                                      {"w", 9, Reason::ConversationInLine, {}}}));
        QCOMPARE(p.windows[0].panes[0].session.agentCommand, QStringLiteral("codex resume ref-1"));      // bleibt, wie sie ist
        for (const PlannedWindow &w : p.windows) QCOMPARE(w.panes[0].session.agentSessionRef, QString());
    }

    // Auch als Unterkommando startet dasselbe Gespräch nicht zweimal.
    void aSubcommandCountsAgainstDoubleStarts()
    {
        const QString here = newId();
        PlanInput in;
        in.installation = here;
        in.running = {{"x", "codex", "ref-2"}};
        const Plan p = planRestore(viewOf({agent("a", {}, "codex resume ref-1"), agent("b", {}, "codex resume ref-1"), agent("c", {}, "codex resume ref-2")}, here), in);
        QCOMPARE(p.notes, (QList<Note>{{"b", 1, Reason::ConversationTwice, "a"}, {"c", 2, Reason::ConversationRunning, "x"}}));
    }

    // `-r<Kennung>` in einem Stück wirkt wie `-r <Kennung>`.
    void aGluedFlagCountsAgainstDoubleStarts()
    {
        const QString here = newId();
        PlanInput in;
        in.installation = here;
        in.running = {{"x", "claude", "ref-2"}};
        const Plan p = planRestore(viewOf({agent("a", {}, "claude -rref-1"), agent("b", {}, "claude -r ref-1"), agent("c", {}, "claude -rref-2")}, here), in);
        QCOMPARE(p.notes, (QList<Note>{{"b", 1, Reason::ConversationTwice, "a"}, {"c", 2, Reason::ConversationRunning, "x"}}));
    }

    void everythingThatActsIsListed()
    {
        SessionEntry program;
        program.uid = "p";
        program.program = "/opt/x/run --alles 'mit Text'";
        program.workingDir = "//server/teil";
        SessionEntry ssh;
        ssh.uid = "s";
        ssh.kind = SessionKind::Ssh;
        ssh.identity = "//server/schluessel";
        ssh.agentCommand = "claude --resume ref-9 --x";
        SessionEntry plain;
        plain.uid = "leer";
        SessionEntry gone;
        gone.uid = "weg";
        gone.program = "/opt/weg";
        gone.workingDir = "/weg";
        PlanInput in;
        in.directoryExists = [](const QString &) { return false; };
        in.running = {{"laeuft", {}, {}}};
        SessionEntry running = program;
        running.uid = "laeuft";
        in.startAgents = false;
        const Plan p = planRestore(viewOf({program, ssh, plain, gone, running}, newId()), in);
        using K = Effect::Kind;
        QCOMPARE(p.effects, (QList<Effect>{{K::Program, "p", 0, program.program}, {K::NetworkPath, "p", 0, "//server/teil"},
                                          {K::StartLine, "s", 1, "claude --x"}, {K::NetworkPath, "s", 1, "//server/schluessel"}}));
    }
};

}  // namespace qtmux

/// Kind von `severalProcessesGetTheSame`: `--create-ids <Ordner> <Runden>`, die Startzeit kommt über die Eingabe.
static int createIds(const QString &folder, int rounds)
{
    QTextStream in(stdin), out(stdout);
    out << "ready" << Qt::endl;
    const qint64 start = in.readLine().toLongLong();
    if (start <= 0) return 2;
    for (int r = 0; r < rounds; ++r) {
        // Bis kurz davor schlafen: Acht wartende Prozesse sollen einen kleinen Rechner nicht belegen.
        for (qint64 left; (left = start + r * 15 - QDateTime::currentMSecsSinceEpoch()) > 0;)
            if (left > 2) QThread::msleep(left - 2);
        const qtmux::savedview::InstallationId id = qtmux::savedview::installationId(folder + QStringLiteral("/%1/installation-id").arg(r));
        out << (id.ok() ? id.id : id.message) << Qt::endl;
    }
    return 0;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.size() == 4 && args[1] == QLatin1String("--create-ids")) return createIds(args[2], args[3].toInt());
    qtmux::TestSavedViewOrigin test;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&test, argc, argv);
}

#include "tst_savedvieworigin.moc"
