#include <QtTest>
#include "OwnSettings.h"
#include "TestSpeaks.h"

#include "HierarchyStore.h"
#include "InstallationId.h"
#include "SavedViewPlan.h"
#include "SettingsIo.h"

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
        QVERIFY(!installationId(dir.filePath("verweis")).ok());
        QVERIFY(!QFileInfo::exists(dir.filePath("nirgends")));
#endif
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
                                           agent("e", {}, "claude --continue"), agent("f", {}, "claude --resume \"ref-6\"")};
        PlanInput in;
        in.installation = here;
        const Plan own = planRestore(viewOf(sessions, here), in);
        QVERIFY(!own.foreign && own.notes.isEmpty());
        QCOMPARE(own.windows[0].panes[0].session.agentSessionRef, QStringLiteral("ref-1"));

        for (const QString &origin : {newId(), QString()}) {
            const Plan p = planRestore(viewOf(sessions, origin), in);
            QVERIFY(p.foreign);
            QCOMPARE(p.notes, (QList<Note>{{"a", 0, Reason::ConversationElsewhere, "ref-1"}, {"b", 1, Reason::ConversationElsewhere, "ref-2"},
                                          {"d", 3, Reason::ConversationInLine, "ref-4"}, {"e", 4, Reason::ConversationElsewhere, {}},
                                          {"f", 5, Reason::ConversationElsewhere, {}}}));
            for (const PlannedWindow &w : p.windows) {
                QVERIFY(w.panes[0].startAgent);
                QCOMPARE(w.panes[0].session.agentSessionRef, QString());
            }
            QCOMPARE(p.windows[0].panes[0].session.agentCommand, QStringLiteral("claude --model opus"));
            QCOMPARE(p.windows[1].panes[0].session.agentCommand, QStringLiteral("claude"));
        }
        // Ohne eigene Kennung lässt es sich nicht sagen: Dann gilt sie als fremd.
        QVERIFY(isForeign(viewOf({}, here), {}) && isForeign(viewOf({}, {}), {}));

        // Läuft das Gespräch hier doch, startet es auch aus einer fremden Sicht nicht ein zweites Mal.
        in.running = {{"x", "claude", "ref-1"}};
        const Plan p = planRestore(viewOf({sessions[0]}, newId()), in);
        QCOMPARE(p.notes, (QList<Note>{{"a", 0, Reason::ConversationRunning, "x"}}));
        QVERIFY(!p.windows[0].panes[0].startAgent);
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

QTEST_GUILESS_MAIN(qtmux::TestSavedViewOrigin)
#include "tst_savedvieworigin.moc"
