// QTMUX-221: die Regel der Rückfrage vor dem Schließen, was eine Sitzung dafür misst, und der Wächter über qml/: Jeder Weg des
// Menschen, der etwas schließt, geht über `askClose` in Main.qml.
#include "TestSpeaks.h"

#include "CloseRule.h"
#include "PtyBackend.h"
#include "SerialBackend.h"
#include "Session.h"
#include "VtScreen.h"

#include <QDirIterator>
#include <QFile>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

using namespace qtmux;
using namespace qtmux::closerule;

namespace {

struct Found { QString file, code; int line; };

// Zeilen, in denen ein Name vorkommt, der ohne Rückfrage schließt. Ohne Klammer gesucht: Auch `onTriggered: win.closePane` schlösse.
QList<Found> closersIn(const QString &file, const QString &text)
{
    static const QRegularExpression name(QStringLiteral("\\b(closeWindowRow|closePane|closeSession|closeWindow|closeNow|shutdownAll)\\b"));
    static const QRegularExpression comment(QStringLiteral("(^|\\s)//.*$"));
    QList<Found> out;
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (int i = 0; i < lines.size(); ++i) {
        const QString code = QString(lines.at(i)).remove(comment).trimmed();
        if (code.contains(name)) out << Found{file, code, i + 1};
    }
    return out;
}

// Jede erlaubte Zeile genau einmal, mit Grund.
struct Allowed { const char *file, *code, *why; };
const Allowed kAllowed[] = {
    {"Main.qml", "window.closeWindowRow(row)", "MCP close_window"},
    {"Main.qml", "window.closePane()", "MCP close_pane"},
    {"Main.qml", "if (!closeCheck.mustAsk(window.confirmClose, t.sids)) { closeNow(windowId, sid); return }", "askClose: es gibt nichts zu fragen"},
    {"Main.qml", "function closeNow(windowId, sid) {", "schließt nach der Antwort"},
    {"Main.qml", "window.closeWindowRow(windows.rowForId(windowId))", "closeNow"},
    {"Main.qml", "window.closePane()", "closeNow"},
    {"Main.qml", "if (r >= 0) sessions.closeSession(r)", "closeNow"},
    {"Main.qml", "onConfirmed: (windowId, sid) => window.closeNow(windowId, sid)", "die Antwort des Dialogs"},
    {"Main.qml", "windows.closeWindow(closeRows[k])", "Fenster ohne Sitzung aufräumen"},
    {"Main.qml", "function closeWindowRow(row) {", "die Funktion selbst"},
    {"Main.qml", "windows.closeWindow(row)", "closeWindowRow"},
    {"Main.qml", "if (rr >= 0) sessions.closeSession(rr)", "closeWindowRow"},
    {"Main.qml", "function closePane() {", "die Funktion selbst"},
    {"Main.qml", "if (leafCount() <= 1) { window.closeWindowRow(windows.rowForId(window.activeWindowId)); return }", "closePane"},
    {"Main.qml", "if (r >= 0) sessions.closeSession(r)", "closePane"},
    {"Main.qml", "sessions.shutdownAll()", "onClosing, nach der Rückfrage des Beendens"},
    {"Main.qml", "if (!window._persisted) { window.persistWindows(); window._persisted = true; sessions.shutdownAll() }", "Ende der App"},
    {"bars/HeaderMenu.qml", "GroupLine { above: [\"ssh\", \"vault\"]; below: [\"closeSession\"] }", "Schlüssel eines Eintrags"},
    {"bars/HeaderMenu.qml", "Entry { key: \"closeSession\"; iconName: \"x\" }", "Schlüssel eines Eintrags"},
    {"bars/HeaderMenu.qml", "GroupLine { above: [\"ssh\", \"vault\", \"closeSession\"]; below: [\"splitH\"] }", "Schlüssel eines Eintrags"},
    {"bars/HeaderMenu.qml", "GroupLine { above: [\"ssh\", \"vault\", \"closeSession\", \"splitH\"]; below: [\"broadcast\", \"mcp\"] }", "Schlüssel eines Eintrags"},
    {"bars/HeaderMenu.qml", "GroupLine { above: [\"ssh\", \"vault\", \"closeSession\", \"splitH\", \"broadcast\", \"mcp\"]; below: [\"overview\", \"design\"] }", "Schlüssel eines Eintrags"},
    {"bars/HeaderBar.qml", "case \"closeSession\": return qsTr(\"Session schließen\")", "Schlüssel eines Eintrags"},
    {"bars/HeaderBar.qml", "closeSession: \"actCloseSession\", splitH: \"actSplitH\", splitV: \"actSplitV\", broadcast: \"actBroadcast\", overview: \"actOverview\",", "Schlüssel eines Eintrags"},
    {"bars/HeaderBar.qml", "if (key === \"closeSession\") return bar.hasSession && !bar.overviewOpen", "Schlüssel eines Eintrags"},
    {"bars/HeaderBar.qml", "case \"closeSession\": bar.closeRequested(); break", "meldet nur; Main.qml fragt"},
    {"bars/HeaderBar.qml", "ToolSeparator { visible: bar.shows(\"closeSession\") }", "Schlüssel eines Eintrags"},
    {"bars/HeaderBar.qml", "BarButton { key: \"closeSession\"; objectName: \"tbCloseSession\"; icon.source: bar.iconSrc(\"x\") }", "Schlüssel eines Eintrags"},
};

QStringList notAllowed(const QList<Found> &found)
{
    QList<const Allowed *> left;
    for (const Allowed &a : kAllowed) left << &a;
    QStringList bad;
    for (const Found &f : found) {
        const auto it = std::find_if(left.begin(), left.end(), [&f](const Allowed *a) {
            return f.file == QLatin1String(a->file) && f.code == QString::fromUtf8(a->code);
        });
        if (it != left.end()) left.erase(it);
        else bad << QStringLiteral("%1:%2 schließt an askClose vorbei: %3").arg(f.file).arg(f.line).arg(f.code);
    }
    for (const Allowed *a : left) bad << QStringLiteral("%1: steht nicht mehr da: %2").arg(QLatin1String(a->file), QString::fromUtf8(a->code));
    return bad;
}

} // namespace

// Eine Verbindung, die nichts tut.
class StillBackend : public ITerminalBackend {
public:
    bool start(int, int) override { setState(BackendState::Running); return true; }
    void write(const QByteArray &) override {}
    void resize(int, int) override {}
    void terminate() override {}
};

class TestCloseRule : public QObject {
    Q_OBJECT

    static QList<Found> allQml()
    {
        const QDir root(QStringLiteral(QTMUX_SOURCE_DIR "/qml"));
        QList<Found> out;
        QDirIterator it(root.path(), {QStringLiteral("*.qml"), QStringLiteral("*.js")}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            QFile f(it.next());
            if (f.open(QIODevice::ReadOnly)) out << closersIn(root.relativeFilePath(f.fileName()), QString::fromUtf8(f.readAll()).remove(QLatin1Char('\r')));
        }
        return out;
    }

private slots:
    void theStoredValueIsOneOfThree()
    {
        QCOMPARE(askFromStored(0), Ask::Always);
        QCOMPARE(askFromStored(1), Ask::WhenRunning);
        QCOMPARE(askFromStored(2), Ask::Never);
        for (int v : {-1, 3, 7, INT_MAX, INT_MIN}) QCOMPARE(askFromStored(v), Ask::Always);
    }

    void whatCountsAsRunning_data()
    {
        QTest::addColumn<Facts>("facts");
        QTest::addColumn<Work>("work");
        QTest::addColumn<bool>("whenRunning");
        using F = Foreground;
        QTest::newRow("Shell am Prompt") << Facts{.foreground = F::Shell} << Work::Idle << false;
        QTest::newRow("Programm im Vordergrund") << Facts{.foreground = F::Other} << Work::Busy << true;
        QTest::newRow("nicht feststellbar") << Facts{} << Work::Unknown << true;
        QTest::newRow("Agent") << Facts{.agent = true, .foreground = F::Other} << Work::Busy << true;
        QTest::newRow("Agent, Vordergrund nicht feststellbar") << Facts{.agent = true} << Work::Busy << true;
        QTest::newRow("Agent vermerkt, Shell vorn") << Facts{.agent = true, .foreground = F::Shell} << Work::Busy << true;
        QTest::newRow("SSH, seriell, Plugin") << Facts{.connection = true} << Work::Busy << true;
        QTest::newRow("offener Auftrag an der Shell") << Facts{.foreground = F::Shell, .openTask = true} << Work::Busy << true;
        QTest::newRow("beendet") << Facts{.ended = true} << Work::Ended << false;
        QTest::newRow("beendete Verbindung mit Auftrag") << Facts{.ended = true, .connection = true, .agent = true, .openTask = true} << Work::Ended << false;
    }
    void whatCountsAsRunning()
    {
        QFETCH(Facts, facts);
        QFETCH(Work, work);
        QFETCH(bool, whenRunning);
        QCOMPARE(workOf(facts), work);
        QCOMPARE(mustAsk(Ask::Always, {facts}), work != Work::Ended);
        QCOMPARE(mustAsk(Ask::WhenRunning, {facts}), whenRunning);
        QCOMPARE(mustAsk(Ask::Never, {facts}), false);
    }

    void oneSessionIsEnoughToAsk()
    {
        const Facts idle{.foreground = Foreground::Shell}, busy{.foreground = Foreground::Other}, ended{.ended = true};
        QVERIFY(!mustAsk(Ask::Always, {}));
        QVERIFY(!mustAsk(Ask::Always, {ended, ended}));
        QVERIFY(mustAsk(Ask::Always, {ended, idle}));
        QVERIFY(!mustAsk(Ask::WhenRunning, {ended, idle, idle}));
        QVERIFY(mustAsk(Ask::WhenRunning, {idle, ended, busy}));
        QVERIFY(!mustAsk(Ask::Never, {busy, busy}));
    }

    void aConnectionThatNeverOpenedHasEnded()
    {
        Session s;
        auto *port = new SerialBackend;
        port->setPortName(QStringLiteral("gibt-es-nicht"));
        s.attachBackend(port, Session::Type::Serial, 80, 24);
        s.start(80, 24);
        QCOMPARE(s.state(), BackendState::Error);
        QCOMPARE(workOf(s.closeFacts()), Work::Ended);
    }

    // Eine Sitzung über SSH, seriell oder mit einem Plugin ist als Verbindung offen, ohne dass sich ein Vordergrund messen ließe.
    void aConnectionIsBusy_data()
    {
        QTest::addColumn<int>("type");
        QTest::addColumn<Work>("work");
        QTest::newRow("SSH") << int(Session::Type::Ssh) << Work::Busy;
        QTest::newRow("seriell") << int(Session::Type::Serial) << Work::Busy;
        QTest::newRow("Plugin") << int(Session::Type::App) << Work::Busy;
        QTest::newRow("Gegenprobe: Shell") << int(Session::Type::Shell) << Work::Unknown;
    }
    void aConnectionIsBusy()
    {
        QFETCH(int, type);
        QFETCH(Work, work);
        Session s;
        s.attachBackend(new StillBackend, Session::Type(type), 80, 24);
        s.start(80, 24);
        QCOMPARE(s.closeFacts().connection, work == Work::Busy);
        QCOMPARE(workOf(s.closeFacts()), work);
    }

    // Eine Shell mit eigener Aufgabe ist kein wartender Prompt, auch wenn sie selbst im Vordergrund steht.
    void aShellWithATaskIsBusy_data()
    {
        QTest::addColumn<QString>("args");
        QTest::addColumn<bool>("plain");
        QTest::newRow("ohne") << QString() << true;
        QTest::newRow("-l") << QStringLiteral(" -l") << true;
        QTest::newRow("--login") << QStringLiteral(" --login") << true;
        QTest::newRow("--command=") << QStringLiteral(" --command=\"sleep 30\"") << false;
        QTest::newRow("--command mit Leerzeichen") << QStringLiteral(" --command \"sleep 30\"") << false;
        QTest::newRow("--init-command=") << QStringLiteral(" --init-command=bauen") << false;
        QTest::newRow("-c") << QStringLiteral(" -c \"sleep 30\"") << false;
    }
    void aShellWithATaskIsBusy()
    {
#ifdef Q_OS_WIN
        QSKIP("Unter Windows ist der Vordergrund nicht feststellbar.");
#else
        QFETCH(QString, args);
        QFETCH(bool, plain);
        QTemporaryDir dir;
        // Heißt `fish` und wartet: So hängt die Antwort allein an der Startzeile, und niemand braucht eine echte fish.
        QFile fish(dir.filePath(QStringLiteral("fish")));
        QVERIFY(fish.open(QIODevice::WriteOnly));
        fish.write("#!/bin/sh\nread x\n");
        fish.close();
        QVERIFY(fish.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        auto *pty = new PtyBackend;
        pty->setProgram(fish.fileName() + args);
        Session s;
        s.attachBackend(pty, Session::Type::Shell, 80, 24);
        s.start(80, 24);
        QCOMPARE(s.state(), BackendState::Running);
        QCOMPARE(pty->startedPlainShell(), plain);
        const Work want = plain ? Work::Idle : Work::Busy;
        QTRY_COMPARE(workOf(s.closeFacts()), want);
        QCOMPARE(mustAsk(Ask::WhenRunning, {s.closeFacts()}), !plain);
#endif
    }

    // An einer echten Shell: Was steht im Vordergrund?
    void aLocalShellIsMeasured()
    {
#ifdef Q_OS_WIN
        QSKIP("Unter Windows ist der Vordergrund nicht feststellbar; das prüft der Fall „nicht feststellbar“.");
#else
        QTemporaryDir dir;
        QFile script(dir.filePath(QStringLiteral("bauen.sh")));
        QVERIFY(script.open(QIODevice::WriteOnly));
        script.write("sleep 30\nsleep 30\n");
        script.close();
        const auto open = [](Session &s, const QString &program) {
            auto *pty = new PtyBackend;
            pty->setProgram(program);
            s.attachBackend(pty, Session::Type::Shell, 80, 24);
            s.start(80, 24);
            return s.state() == BackendState::Running;
        };
        const auto becomes = [](Session &s, Work want, const QString &name = {}) {
            QString program;
            const bool ok = QTest::qWaitFor([&] {
                program.clear();
                return workOf(s.closeFacts(&program)) == want && (name.isEmpty() || program == name);
            }, 10000);
            if (!ok) qInfo().noquote() << "gemessen" << int(workOf(s.closeFacts())) << program << "\nBildschirm:\n" + s.screenText();
            return ok;
        };
        Session shell;
        QVERIFY(open(shell, QStringLiteral("/bin/sh")));
        QVERIFY(becomes(shell, Work::Idle));
        shell.write("sleep 30\r");
        QVERIFY(becomes(shell, Work::Busy, QStringLiteral("sleep")));
        shell.write(QByteArray(1, 3));
        QVERIFY(becomes(shell, Work::Idle));
        // Grenzen, wie das Handbuch sie nennt: Angehaltenes und eine Schleife in der Shell selbst zählen nicht …
        shell.write("sleep 30\r");
        QVERIFY(becomes(shell, Work::Busy, QStringLiteral("sleep")));
        shell.write(QByteArray(1, 26));
        QVERIFY(becomes(shell, Work::Idle));
        shell.write("while :; do read x; done\r");
        QTest::qWait(200);
        QCOMPARE(workOf(shell.closeFacts()), Work::Idle);
        // … die Schleife doch, sobald die Shell den Beginn eines Kommandos meldet (OSC 133).
        shell.screen()->inputWrite("\x1b]133;C\x07");
        QCOMPARE(workOf(shell.closeFacts()), Work::Busy);
        shell.screen()->inputWrite("\x1b]133;D;0\x07");
        QCOMPARE(workOf(shell.closeFacts()), Work::Idle);

        // Ein Skript heißt im Vordergrund selbst `sh` und ist doch kein wartender Prompt. In einer eigenen Sitzung: Ein
        // Kommando gleich nach Strg+C an die Schleife oben verliert unter Linux (dash) sein erstes Zeichen an `read`.
        Session scripted;
        QVERIFY(open(scripted, QStringLiteral("/bin/sh")));
        QVERIFY(becomes(scripted, Work::Idle));
        scripted.write("sh " + script.fileName().toUtf8() + "\r");
        QVERIFY(becomes(scripted, Work::Busy));

        // Das Programm der Sitzung selbst ist keine Shell am Prompt.
        for (const QString &program : {QStringLiteral("/bin/sleep 30"), QStringLiteral("/bin/sh ") + script.fileName(),
                                       QStringLiteral("/bin/sh -c \"sleep 30; sleep 30\"")}) {
            Session s;
            QVERIFY(open(s, program));
            QVERIFY2(becomes(s, Work::Busy), qPrintable(program));
        }
        // `exec` tauscht das Programm unter derselben Prozessnummer aus.
        Session swapped;
        QVERIFY(open(swapped, QStringLiteral("/bin/sh")));
        QVERIFY(becomes(swapped, Work::Idle));
        swapped.write("exec sleep 30\r");
        QVERIFY(becomes(swapped, Work::Busy, QStringLiteral("sleep")));
#endif
    }

    void nothingInQmlClosesWithoutAsking()
    {
        const QList<Found> found = allQml();
        QVERIFY(found.size() >= 20);   // sonst las der Wächter ins Leere
        const QStringList bad = notAllowed(found);
        QVERIFY2(bad.isEmpty(), qPrintable(bad.join(QLatin1Char('\n'))));
    }
    // Der Wächter selbst: Eine neue Stelle fällt auf, auch eine zweite mit erlaubtem Wortlaut; ein Kommentar nicht.
    void theGuardSeesANewPlace()
    {
        for (const char *code : {"onClicked: win.closePane()", "onTriggered: window.closeWindowRow(row)", "sessions.closeSession(0)",
                                 "onTriggered: win.closePane", "win[\"closePane\"]()", "window.closePane()", "root.closeNow(id, -1)"}) {
            QList<Found> found = allQml();
            const QList<Found> more = closersIn(QStringLiteral("Main.qml"), QString::fromUtf8(code));
            QCOMPARE(more.size(), 1);
            QCOMPARE(notAllowed(found + more).size(), 1);
        }
        QVERIFY(closersIn(QStringLiteral("Main.qml"), QStringLiteral("    // closePane() schließt sofort")).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestCloseRule)
#include "tst_closerule.moc"
