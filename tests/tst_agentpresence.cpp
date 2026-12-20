#include <QtTest>
#include <QSignalSpy>
#include <QSettings>
#include <QTemporaryDir>
#include <QFile>
#include "AgentPresence.h"
#include "ITerminalBackend.h"
#include "PtyBackend.h"
#include "Session.h"
#include "SessionModel.h"

using namespace qtmux;

// QTMUX-166: Läuft in der Sitzung ein Agent, und darf eine eingegebene Zeile als sein
// Start gelten? Jeder Fall mit „gemessen“ stammt aus der Messrunde vom 2026-12-19
// (docs/design/rollen-hierarchie/messrunde-wiederherstellung.md, Nummern M…).
//
// Kein Test startet einen echten Agenten: Agenten-Zeilen zeigen auf einen Pfad, den es
// nicht gibt, oder auf ein Attrappen-Skript in einem Temp-Verzeichnis.
class TestAgentPresence : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    // Regeln
    void inputGateRules();
    void presenceRules();
    // Session ohne PTY (Vordergrund vorgegeben)
    void lineInsideRunningAgentIsNotAStart();
    void startLineIsCleanedAndRefIsRead();
    void endedAgentIsForgotten();
    void suspendedAgentStays();
    void agentThatNeverCameUpEndsAfterGrace();
    void programAgentNeverTakesInputAsStart();
    // Session mit echter Shell
    void foregroundIsMeasuredAtTheRealPty();
    void agentBehindAForeignProgramStaysAsBefore();
    void loginScriptAgentIsNoted();
    void restoredAgentKeepsItsStoredLine();
    void markersEndTheAgentWhereForegroundIsUnknown();
    // Fortsetzen gescheitert: einmal frisch
    void retryRules();
    void failedResumeStartsFreshOnce();
    void restoreOutcomeFollowsTheAgent();
    void noRetryAfterInputOrLate();
    void typedStartDropsTheRetry();
    void backendRespawnsOnceAndNotAfterTerminate();
    void programAgentWithFailedResumeKeepsItsPane();
    void programAgentIsNotRestartedAfterInputOrClose();
    // Modell
    void savedConfigForgetsAnEndedAgent();
    void programAgentIsStoredCleanWithItsRef();
};

void TestAgentPresence::initTestCase() {
    // Eigene Settings-Domain: das Modell sichert seinen Stand (wie tst_sessiongroups).
    QCoreApplication::setOrganizationName(QStringLiteral("QTmux"));
    QCoreApplication::setApplicationName(QStringLiteral("QTmuxAgentPresenceTest"));
}

void TestAgentPresence::init() { QSettings().clear(); }

void TestAgentPresence::inputGateRules() {
    using F = Foreground;
    // Die Shell wartet: ja. Ein anderes Programm hält das Terminal: nein.
    QVERIFY(inputMayStartAgent({.foreground = F::Shell}));
    QVERIFY(!inputMayStartAgent({.foreground = F::Other}));
    // Der Vordergrund schlägt die zweitbesten Zeichen in beide Richtungen.
    QVERIFY(inputMayStartAgent({.foreground = F::Shell, .promptMarkersSeen = true,
                                .commandRunning = true, .altScreen = true}));
    // Der Prozess der Sitzung ist selbst der Agent: nie.
    QVERIFY(!inputMayStartAgent({.programIsAgent = true, .foreground = F::Shell}));
    // Nicht messbar: Marken der Shell, sonst Vollbild, sonst wie früher (ja).
    QVERIFY(!inputMayStartAgent({.promptMarkersSeen = true, .commandRunning = true}));
    QVERIFY(inputMayStartAgent({.promptMarkersSeen = true, .commandRunning = false}));
    QVERIFY(!inputMayStartAgent({.altScreen = true}));
    // `commandRunning` ohne je gesehene Marken ist kein Zeichen.
    QVERIFY(inputMayStartAgent({.commandRunning = true}));
    QVERIFY(inputMayStartAgent({}));

    QVERIFY(isShellProcessName(QStringLiteral("zsh")));
    QVERIFY(isShellProcessName(QStringLiteral("-bash")));   // Login-Shell
    QVERIFY(isShellProcessName(QStringLiteral("fish\n")));
    QVERIFY(!isShellProcessName(QStringLiteral("node")));
    QVERIFY(!isShellProcessName(QStringLiteral("ssh")));
    QVERIFY(!isShellProcessName(QStringLiteral("zsh-helper")));
    QVERIFY(!isShellProcessName(QString()));
}

void TestAgentPresence::presenceRules() {
    using F = Foreground;
    QCOMPARE(agentPresence({.foreground = F::Other}), Presence::Running);
    // Nicht messbar heißt: nichts ändern.
    QCOMPARE(agentPresence({.foreground = F::Unknown, .seenRunning = true}), Presence::Running);
    // Shell zurück, Agent war gesehen: fort — außer seine Gruppe lebt noch (Strg-Z).
    QCOMPARE(agentPresence({.foreground = F::Shell, .seenRunning = true}), Presence::Ended);
    QCOMPARE(agentPresence({.foreground = F::Shell, .seenRunning = true, .agentGroupAlive = true}),
             Presence::Running);
    // Nie gesehen: erst nach der Schonfrist beendet.
    QCOMPARE(agentPresence({.foreground = F::Shell, .msSinceStart = kAgentStartGraceMs - 1}),
             Presence::Starting);
    QCOMPARE(agentPresence({.foreground = F::Shell, .msSinceStart = kAgentStartGraceMs}),
             Presence::Ended);
}

// Gemessen (M5, M6): Im laufenden Agenten überschrieb „claude soll die Tests bauen“ die
// aufbewahrte Startzeile, und „agent hilf mir bitte“ machte aus der Sitzung „Cursor“.
void TestAgentPresence::lineInsideRunningAgentIsNotAStart() {
    Session sess;
    sess.setPresenceProbeForTest(Foreground::Shell, false);
    sess.write("claude --model drei\r");
    QCOMPARE(sess.agentId(), QStringLiteral("claude"));
    QCOMPARE(sess.agentCommand(), QStringLiteral("claude --model drei"));

    sess.setPresenceProbeForTest(Foreground::Other, true);   // der Agent hält das Terminal
    sess.write("agent hilf mir bitte\r");
    sess.write("claude soll die Tests bauen\r");
    QCOMPARE(sess.agentId(), QStringLiteral("claude"));
    QCOMPARE(sess.agentCommand(), QStringLiteral("claude --model drei"));
}

void TestAgentPresence::startLineIsCleanedAndRefIsRead() {
    Session sess;
    sess.setPresenceProbeForTest(Foreground::Shell, false);
    // Gemessen (C7): mit der Kennung in der aufbewahrten Zeile scheiterte der Neustart.
    sess.write("claude --session-id 8d63-u1 --model haiku --strict-mcp-config\r");
    QCOMPARE(sess.agentCommand(), QStringLiteral("claude --model haiku --strict-mcp-config"));
    QCOMPARE(sess.agentSessionRef(), QStringLiteral("8d63-u1"));
    QVERIFY(sess.agentStateKnown());

    // Ein neuer Start ohne Kennung ist eine andere Unterhaltung: die alte gilt nicht mehr.
    sess.write("claude --continue --model haiku\r");
    QCOMPARE(sess.agentCommand(), QStringLiteral("claude --model haiku"));
    QCOMPARE(sess.agentSessionRef(), QString());
}

// Gemessen (M7): Ein beendeter Agent blieb vermerkt und wurde nach dem Neustart wieder
// gestartet.
void TestAgentPresence::endedAgentIsForgotten() {
    Session sess;
    sess.setTitle(QStringLiteral("zsh"));
    const QString shellTitle = sess.title();
    sess.setPresenceProbeForTest(Foreground::Shell, false);
    sess.write("claude --session-id u1 --model x\r");
    QCOMPARE(sess.title(), QStringLiteral("Claude Code"));
    QSignalSpy ended(&sess, &Session::agentEnded);

    sess.setPresenceProbeForTest(Foreground::Other, true);
    sess.refreshAgentPresence();
    QCOMPARE(sess.agentId(), QStringLiteral("claude"));
    QCOMPARE(ended.count(), 0);

    sess.setPresenceProbeForTest(Foreground::Shell, false);   // Shell zurück, Gruppe fort
    sess.refreshAgentPresence();
    QCOMPARE(ended.count(), 1);
    QCOMPARE(sess.agentId(), QString());
    QCOMPARE(sess.agentCommand(), QString());
    QCOMPARE(sess.agentSessionRef(), QString());
    QVERIFY(sess.agentStateKnown());            // „kein Agent“ ist jetzt gewusst
    QCOMPARE(sess.title(), shellTitle);

    sess.refreshAgentPresence();                // ein zweiter Takt meldet nicht noch einmal
    QCOMPARE(ended.count(), 1);
}

void TestAgentPresence::suspendedAgentStays() {
    Session sess;
    sess.setPresenceProbeForTest(Foreground::Shell, false);
    sess.write("claude\r");
    sess.setPresenceProbeForTest(Foreground::Other, true);
    sess.refreshAgentPresence();
    // Strg-Z: die Shell hält das Terminal wieder, die Gruppe des Agenten lebt.
    sess.setPresenceProbeForTest(Foreground::Shell, true);
    sess.refreshAgentPresence();
    QCOMPARE(sess.agentId(), QStringLiteral("claude"));
}

void TestAgentPresence::agentThatNeverCameUpEndsAfterGrace() {
    Session sess;
    sess.setPresenceProbeForTest(Foreground::Shell, false);
    sess.write("claude --model x\r");
    sess.setAgentStartAgeForTest(1000);
    sess.refreshAgentPresence();
    QCOMPARE(sess.agentId(), QStringLiteral("claude"));   // die Shell startet ihn noch
    sess.setAgentStartAgeForTest(kAgentStartGraceMs + 1);
    sess.refreshAgentPresence();
    QCOMPARE(sess.agentId(), QString());                  // „command not found“ o. Ä.
}

void TestAgentPresence::programAgentNeverTakesInputAsStart() {
    Session sess;
    sess.setProgramAgent(QStringLiteral("/opt/x/claude --session-id u9 --model x"));
    QVERIFY(sess.programIsAgent());
    QCOMPARE(sess.agentId(), QStringLiteral("claude"));
    QCOMPARE(sess.agentSessionRef(), QStringLiteral("u9"));
    QCOMPARE(sess.title(), QStringLiteral("Claude Code"));
    sess.setPresenceProbeForTest(Foreground::Shell, false);   // selbst dann nicht
    sess.write("qwen --model y\r");
    QCOMPARE(sess.agentId(), QStringLiteral("claude"));
    sess.setAgentStartAgeForTest(kAgentStartGraceMs + 1);
    sess.refreshAgentPresence();                              // endet nie „zur Shell“
    QCOMPARE(sess.agentId(), QStringLiteral("claude"));

    Session plain;
    plain.setProgramAgent(QStringLiteral("/bin/zsh -l"));
    QVERIFY(!plain.programIsAgent());
    QVERIFY(!plain.agentStateKnown());
}

// Fängt ab, was die Sitzung Richtung Terminal schreibt.
class CaptureBackend final : public ITerminalBackend {
public:
    bool start(int, int) override { setState(BackendState::Running); return true; }
    void write(const QByteArray &d) override { captured += d; }
    void resize(int, int) override {}
    void terminate() override { setState(BackendState::Closed); }
    void feed(const QByteArray &d) { emit dataReceived(d); }
    QByteArray captured;
};

void TestAgentPresence::retryRules() {
    QVERIFY(mayRetryFresh(true, 0, false));
    QVERIFY(mayRetryFresh(true, kResumeFailWindowMs - 1, false));
    QVERIFY(!mayRetryFresh(false, 100, false));                // kein Versuch hinterlegt
    QVERIFY(!mayRetryFresh(true, 100, true));                  // jemand hat eingegeben
    QVERIFY(!mayRetryFresh(true, kResumeFailWindowMs, false)); // zu spät: kein Fehlstart
    QVERIFY(!mayRetryFresh(true, -1, false));                  // Startzeile nie abgesetzt
    // Das Fenster muss das Erkennen nach der Anlauf-Frist einschließen.
    QVERIFY(kResumeFailWindowMs > kAgentStartGraceMs + 2000);
}

// Ein wiederhergestellter Agent an einer Attrappe: Startskript abgesetzt, Uhr läuft.
struct RestoredRig {
    Session sess;
    CaptureBackend *backend = new CaptureBackend;   // die Session besitzt ihn
    explicit RestoredRig(const QString &fallback, const QString &fallbackRef) {
        sess.setLoginScript(QStringLiteral("claude --resume REF-1 --model haiku"));
        sess.attachBackend(backend, Session::Type::Shell, 80, 24);
        sess.setPresenceProbeForTest(Foreground::Shell, false);
        sess.setRestoredAgent(QStringLiteral("claude"), QStringLiteral("claude --model haiku"), true);
        sess.setAgentSessionRef(QStringLiteral("REF-1"));
        sess.setResumeFallback(fallback, fallbackRef);
        sess.start(80, 24);
        backend->feed("$ ");
    }
    bool launched() {
        for (int i = 0; i < 50 && !backend->captured.contains("--resume REF-1"); ++i)
            QTest::qWait(100);
        return backend->captured.contains("claude --resume REF-1 --model haiku\r");
    }
};

// Gemessen (C10, C11): `--resume` mit einer Kennung ohne Gespräch endet sofort an der
// Shell. Die Sitzung kam dann als nackte Shell zurück.
void TestAgentPresence::failedResumeStartsFreshOnce() {
    RestoredRig r(QStringLiteral("claude --session-id REF-1 --model haiku"), QStringLiteral("REF-1"));
    QVERIFY(r.launched());
    QCOMPARE(r.sess.agentRestoreNote(), 2);
    QSignalSpy failed(&r.sess, &Session::agentResumeFailed);
    QSignalSpy ended(&r.sess, &Session::agentEnded);
    r.backend->captured.clear();

    // Der Agent lief kurz und ist fort: die Shell wartet wieder.
    r.sess.setPresenceProbeForTest(Foreground::Other, true);
    r.sess.refreshAgentPresence();
    r.sess.setPresenceProbeForTest(Foreground::Shell, false);
    r.sess.refreshAgentPresence();
    QCOMPARE(failed.count(), 1);
    QCOMPARE(ended.count(), 0);
    QCOMPARE(r.backend->captured, QByteArray("claude --session-id REF-1 --model haiku\r"));
    QCOMPARE(r.sess.agentId(), QStringLiteral("claude"));
    QCOMPARE(r.sess.agentCommand(), QStringLiteral("claude --model haiku"));   // aufbewahrt bleibt die Zeile
    QCOMPARE(r.sess.agentSessionRef(), QStringLiteral("REF-1"));
    QCOMPARE(r.sess.agentRestoreNote(), 3);
    QVERIFY(!r.sess.hasResumeFallback());

    // Endet auch der frische Start, gibt es KEINEN zweiten Versuch.
    r.backend->captured.clear();
    r.sess.setPresenceProbeForTest(Foreground::Other, true);
    r.sess.refreshAgentPresence();
    r.sess.setPresenceProbeForTest(Foreground::Shell, false);
    r.sess.refreshAgentPresence();
    QCOMPARE(failed.count(), 1);
    QCOMPARE(ended.count(), 1);
    QCOMPARE(r.backend->captured, QByteArray());
    QCOMPARE(r.sess.agentId(), QString());
}

// QTMUX-166, Wiederherstellungsbericht: Das Ergebnis steht an der Sitzung und folgt dem
// Agenten — es kippt, wenn das Fortsetzen scheitert, und verschwindet mit ihm.
void TestAgentPresence::restoreOutcomeFollowsTheAgent() {
    {
        RestoredRig r(QStringLiteral("claude --session-id REF-1 --model haiku"), QStringLiteral("REF-1"));
        QSignalSpy changed(&r.sess, &Session::restoreOutcomeChanged);
        r.sess.setRestoreOutcome(1, 1);                       // exakt, und so war es angezeigt
        QCOMPARE(changed.count(), 1);
        r.sess.setRestoreOutcome(1, 1);                       // unverändert: kein Signal
        QCOMPARE(changed.count(), 1);
        // Das Absetzen der Startzeile ist kein neuer Start: Das Ergebnis bleibt.
        QVERIFY(r.launched());
        QCOMPARE(r.sess.restoreOutcome(), 1);
        QCOMPARE(r.sess.restorePredicted(), 1);
        // Das Fortsetzen scheitert: frisch gestartet, und das Ergebnis sagt es.
        r.sess.setPresenceProbeForTest(Foreground::Other, true);
        r.sess.refreshAgentPresence();
        r.sess.setPresenceProbeForTest(Foreground::Shell, false);
        r.sess.refreshAgentPresence();
        QCOMPARE(r.sess.restoreOutcome(), 9);
        QCOMPARE(r.sess.restorePredicted(), 1);               // angezeigt war „exakt“
        QCOMPARE(changed.count(), 2);
        // Endet auch der frische Start, ist die Sitzung nicht mehr betroffen.
        r.sess.setPresenceProbeForTest(Foreground::Other, true);
        r.sess.refreshAgentPresence();
        r.sess.setPresenceProbeForTest(Foreground::Shell, false);
        r.sess.refreshAgentPresence();
        QCOMPARE(r.sess.agentId(), QString());
        QCOMPARE(r.sess.restoreOutcome(), 0);
        QCOMPARE(r.sess.restorePredicted(), -1);
        QCOMPARE(changed.count(), 3);
    }
    {   // Ohne festgehaltenes Ergebnis erfindet ein gescheitertes Fortsetzen keines.
        RestoredRig r(QStringLiteral("claude --session-id REF-1"), QStringLiteral("REF-1"));
        QVERIFY(r.launched());
        r.sess.setPresenceProbeForTest(Foreground::Other, true);
        r.sess.refreshAgentPresence();
        r.sess.setPresenceProbeForTest(Foreground::Shell, false);
        r.sess.refreshAgentPresence();
        QCOMPARE(r.sess.agentRestoreNote(), 3);
        QCOMPARE(r.sess.restoreOutcome(), 0);
    }
    {   // Ein neuer, getippter Start ist keine Wiederherstellung.
        RestoredRig r(QStringLiteral("claude --session-id REF-1"), QStringLiteral("REF-1"));
        r.sess.setRestoreOutcome(2, -1);
        QVERIFY(r.launched());
        QCOMPARE(r.sess.restoreOutcome(), 2);
        r.sess.setPresenceProbeForTest(Foreground::Shell, false);
        r.sess.writeFromUser("claude --model opus\r");
        QCOMPARE(r.sess.restoreOutcome(), 0);
    }
    {   // Unbekannte Zahlen aus dem gespeicherten Stand versprechen nichts.
        Session s;
        s.setRestoreOutcome(42, 99);
        QCOMPARE(s.restoreOutcome(), 0);
        QCOMPARE(s.restorePredicted(), 0);
        s.setRestoreOutcome(8, -5);
        QCOMPARE(s.restoreOutcome(), 8);
        QCOMPARE(s.restorePredicted(), -1);
    }
}

void TestAgentPresence::noRetryAfterInputOrLate() {
    {   // Der Mensch hat den Agenten selbst beendet (`/exit`): nicht wiederholen.
        RestoredRig r(QStringLiteral("claude --session-id REF-1"), QStringLiteral("REF-1"));
        QVERIFY(r.launched());
        r.sess.setPresenceProbeForTest(Foreground::Other, true);
        r.sess.refreshAgentPresence();
        r.sess.write("/exit\r");
        r.backend->captured.clear();
        r.sess.setPresenceProbeForTest(Foreground::Shell, false);
        r.sess.refreshAgentPresence();
        QCOMPARE(r.backend->captured, QByteArray());
        QCOMPARE(r.sess.agentId(), QString());
        // Mit dem Agenten ist auch der hinterlegte Versuch fort.
        QVERIFY(!r.sess.hasResumeFallback());
    }
    {   // Eine Eingabe VOR dem Absetzen der Startzeile (der Mensch tippt schon in die
        // Shell) zählt nicht: Gemessen wird ab dem Start des Agenten.
        RestoredRig r(QStringLiteral("claude --session-id REF-1"), QStringLiteral("REF-1"));
        r.sess.write("ls\r");
        QVERIFY(r.launched());
        r.sess.setPresenceProbeForTest(Foreground::Other, true);
        r.sess.refreshAgentPresence();
        r.backend->captured.clear();
        r.sess.setPresenceProbeForTest(Foreground::Shell, false);
        r.sess.refreshAgentPresence();
        QCOMPARE(r.backend->captured, QByteArray("claude --session-id REF-1\r"));
    }
    {   // Der Agent lief lange und endete dann: kein Fehlstart.
        RestoredRig r(QStringLiteral("claude --session-id REF-1"), QStringLiteral("REF-1"));
        QVERIFY(r.launched());
        r.sess.setPresenceProbeForTest(Foreground::Other, true);
        r.sess.refreshAgentPresence();
        r.backend->captured.clear();
        r.sess.setAgentStartAgeForTest(kResumeFailWindowMs);
        r.sess.setPresenceProbeForTest(Foreground::Shell, false);
        r.sess.refreshAgentPresence();
        QCOMPARE(r.backend->captured, QByteArray());
        QCOMPARE(r.sess.agentId(), QString());
    }
    {   // Kein Versuch hinterlegt (frischer Start, Auswahl beim Start): wie bisher.
        RestoredRig r(QString(), QStringLiteral("REF-1"));
        QVERIFY(r.launched());
        QVERIFY(!r.sess.hasResumeFallback());
        r.sess.setPresenceProbeForTest(Foreground::Other, true);
        r.sess.refreshAgentPresence();
        r.backend->captured.clear();
        r.sess.setPresenceProbeForTest(Foreground::Shell, false);
        r.sess.refreshAgentPresence();
        QCOMPARE(r.backend->captured, QByteArray());
        QCOMPARE(r.sess.agentId(), QString());
    }
    {   // Der Agent kam nie hoch (Anlauf-Frist): auch das ist ein gescheitertes Fortsetzen.
        RestoredRig r(QStringLiteral("claude --session-id REF-1"), QStringLiteral("REF-1"));
        QVERIFY(r.launched());
        r.backend->captured.clear();
        r.sess.setAgentStartAgeForTest(kAgentStartGraceMs + 1);
        r.sess.refreshAgentPresence();
        QCOMPARE(r.backend->captured, QByteArray("claude --session-id REF-1\r"));
        QCOMPARE(r.sess.agentId(), QStringLiteral("claude"));
    }
}

// Tippt der Mensch selbst einen neuen Start, gehört der hinterlegte Versuch nicht dazu.
void TestAgentPresence::typedStartDropsTheRetry() {
    RestoredRig r(QStringLiteral("claude --session-id REF-1"), QStringLiteral("REF-1"));
    QVERIFY(r.launched());
    r.sess.write("claude --model opus\r");
    QVERIFY(!r.sess.hasResumeFallback());
    QCOMPARE(r.sess.agentCommand(), QStringLiteral("claude --model opus"));
}

#if defined(Q_OS_WIN)
#define SKIP_WITHOUT_FOREGROUND() QSKIP("ConPTY kennt keine Vordergrund-Prozessgruppe")
#else
#define SKIP_WITHOUT_FOREGROUND() do {} while (false)
#endif

// Wartet, bis `cond` gilt (höchstens 10 s).
template <typename F> static bool waitFor(F cond) {
    for (int i = 0; i < 100; ++i) {
        if (cond()) return true;
        QTest::qWait(100);
    }
    return cond();
}

static PtyBackend *plainShell() {
    auto *pty = new PtyBackend;
    pty->setProgram(QStringLiteral("/bin/sh"));   // ohne die Startdateien des Anwenders
    return pty;
}

// Das Messgerät selbst: am Prompt die Shell, während eines Kommandos nicht.
void TestAgentPresence::foregroundIsMeasuredAtTheRealPty() {
    SKIP_WITHOUT_FOREGROUND();
    Session sess;
    PtyBackend *pty = plainShell();
    sess.attachBackend(pty, Session::Type::Shell, 80, 24);
    sess.start(80, 24);
    QVERIFY(waitFor([&] { return sess.foreground() == Foreground::Shell; }));
    QCOMPARE(pty->foregroundProcessGroup(), pty->processId());
    // Ein fremdes Programm ohne vermerkten Agenten: nicht deutbar (es könnte `ssh` sein).
    sess.write("sleep 30\r");
    QVERIFY(waitFor([&] { return sess.foreground() == Foreground::Unknown; }));
    QVERIFY(pty->foregroundProcessGroup() != pty->processId());
    sess.write("\x03");                                    // Strg-C
    QVERIFY(waitFor([&] { return sess.foreground() == Foreground::Shell; }));

    // Verschachtelte Shell: nicht mehr der Prozess der Sitzung, aber ein Prompt.
    sess.write("/bin/sh\r");
    QVERIFY(waitFor([&] { return pty->foregroundProcessGroup() != pty->processId(); }));
    QVERIFY(waitFor([&] { return sess.foreground() == Foreground::Shell; }));
    const qint64 nested = pty->foregroundProcessGroup();
    QVERIFY(nested != pty->processId());

    // Ein Agent hinter einem Shell-Skript heißt selbst `sh`. Dass er läuft, sagt die
    // Gruppe: eine andere als die, die beim Absetzen der Startzeile das Terminal hielt.
    QTemporaryDir dir;
    const QString stub = dir.filePath(QStringLiteral("qwen"));
    {
        QFile f(stub);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("#!/bin/sh\nsleep 30\necho nie\n");
    }
    QVERIFY(QFile::setPermissions(stub, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    sess.write(stub.toUtf8() + "\r");
    QCOMPARE(sess.agentId(), QStringLiteral("qwen"));
    QVERIFY(waitFor([&] { return sess.foreground() == Foreground::Other; }));
    sess.setAgentStartAgeForTest(kAgentStartGraceMs + 1);   // die Schonfrist ist vorbei
    sess.refreshAgentPresence();
    QCOMPARE(sess.agentId(), QStringLiteral("qwen"));       // er läuft: bleibt vermerkt
    sess.write("\x03");
    QVERIFY(waitFor([&] { return pty->foregroundProcessGroup() == nested; }));
    QVERIFY(waitFor([&] { sess.refreshAgentPresence(); return sess.agentId().isEmpty(); }));
}

// Hinter `ssh` oder `tmux` in einer lokalen Shell steht selbst wieder ein Prompt, den man
// von hier nicht sieht. Ein dort gestarteter Agent wird vermerkt wie früher und gilt
// nicht nach der Schonfrist als beendet — erst wenn das fremde Programm endet.
void TestAgentPresence::agentBehindAForeignProgramStaysAsBefore() {
    SKIP_WITHOUT_FOREGROUND();
    Session sess;
    PtyBackend *pty = plainShell();
    sess.attachBackend(pty, Session::Type::Shell, 80, 24);
    sess.start(80, 24);
    QVERIFY(waitFor([&] { return sess.foreground() == Foreground::Shell; }));
    sess.write("cat\r");                                   // steht für `ssh`: liest Zeilen
    QVERIFY(waitFor([&] { return pty->foregroundProcessGroup() != pty->processId(); }));
    sess.write("/nonexistent-qtmux/qwen --model x\r");
    QCOMPARE(sess.agentId(), QStringLiteral("qwen"));
    sess.setAgentStartAgeForTest(kAgentStartGraceMs + 1);
    sess.refreshAgentPresence();
    QCOMPARE(sess.agentId(), QStringLiteral("qwen"));       // nicht messbar: bleibt
    sess.write("\x04");                                    // Strg-D beendet `cat`
    QVERIFY(waitFor([&] { return pty->foregroundProcessGroup() == pty->processId(); }));
    sess.refreshAgentPresence();
    QCOMPARE(sess.agentId(), QString());                    // die Shell ist zurück
}

// Gemessen (M4): Eine über `loginScript` gestartete Sitzung kam als nackte Shell zurück.
void TestAgentPresence::loginScriptAgentIsNoted() {
    SKIP_WITHOUT_FOREGROUND();
    Session sess;
    sess.setLoginScript(QStringLiteral("/nonexistent-qtmux/qwen --model x"));
    sess.attachBackend(plainShell(), Session::Type::Shell, 80, 24);
    sess.start(80, 24);
    QVERIFY(waitFor([&] { return sess.agentId() == QStringLiteral("qwen"); }));
    QCOMPARE(sess.agentCommand(), QStringLiteral("/nonexistent-qtmux/qwen --model x"));
    // Das Programm gibt es nicht: die Shell ist zurück, und nach der Schonfrist gilt
    // der Agent als nie gestartet — gemessen am echten PTY, nicht vorgegeben.
    QVERIFY(waitFor([&] { return sess.foreground() == Foreground::Shell; }));
    sess.setAgentStartAgeForTest(kAgentStartGraceMs + 1);
    sess.refreshAgentPresence();
    QCOMPARE(sess.agentId(), QString());
}

// Beim Wiederherstellen trägt die abgesetzte Zeile die Argumente der Fortsetzung. Die
// aufbewahrte Zeile darf sie nicht übernehmen — bei `codex resume <id>` ließen sie sich
// nicht wieder herauslösen, und der nächste Start hängte sie ein zweites Mal an.
void TestAgentPresence::restoredAgentKeepsItsStoredLine() {
    SKIP_WITHOUT_FOREGROUND();
    Session sess;
    sess.setLoginScript(QStringLiteral("/nonexistent-qtmux/codex -m x resume r-1"));
    sess.attachBackend(plainShell(), Session::Type::Shell, 80, 24);
    sess.setRestoredAgent(QStringLiteral("codex"), QStringLiteral("/nonexistent-qtmux/codex -m x"), true);
    sess.setAgentSessionRef(QStringLiteral("r-1"));
    sess.start(80, 24);
    // Die Startzeile wurde abgesetzt, sobald die Shell die Fehlermeldung zeigt.
    QVERIFY(waitFor([&] { return sess.screenText().contains(QStringLiteral("nonexistent-qtmux")); }));
    QCOMPARE(sess.agentCommand(), QStringLiteral("/nonexistent-qtmux/codex -m x"));
    QCOMPARE(sess.agentSessionRef(), QStringLiteral("r-1"));
    // Vor dem Absetzen lief keine Uhr; jetzt läuft sie, und der Agent kann enden.
    QVERIFY(waitFor([&] { return sess.foreground() == Foreground::Shell; }));
    sess.setAgentStartAgeForTest(kAgentStartGraceMs + 1);
    sess.refreshAgentPresence();
    QCOMPARE(sess.agentId(), QString());
}

// Das Backend allein, auf jeder Plattform: Endet das Programm von selbst, wird einmal
// nach einem Ersatz gefragt; nach terminate() nie.
void TestAgentPresence::backendRespawnsOnceAndNotAfterTerminate() {
#if defined(Q_OS_WIN)
    const QString first = QStringLiteral("cmd.exe /c exit 1");
    const QString second = QStringLiteral("cmd.exe /c \"echo ZWEITER-LAUF& ping -n 60 127.0.0.1 >nul\"");
#else
    const QString first = QStringLiteral("/bin/sh -c \"exit 1\"");
    const QString second = QStringLiteral("/bin/sh -c \"echo ZWEITER-LAUF; sleep 60\"");
#endif
    {
        PtyBackend pty;
        QByteArray out;
        QList<BackendState> states;
        connect(&pty, &ITerminalBackend::dataReceived, this, [&](const QByteArray &d) { out += d; });
        connect(&pty, &ITerminalBackend::stateChanged, this, [&](BackendState s) { states << s; });
        int asked = 0;
        pty.setProgram(first);
        pty.setRespawn([&] { return ++asked == 1 ? second : QString(); });
        QVERIFY(pty.start(80, 24));
        QVERIFY(waitFor([&] { return out.contains("ZWEITER-LAUF"); }));
        QCOMPARE(asked, 1);
        QCOMPARE(pty.state(), BackendState::Running);
        QVERIFY(!states.contains(BackendState::Closed));   // die Sitzung sah nie ein Ende
        QVERIFY(pty.processId() > 0);
        // Ein gewolltes Ende fragt nicht mehr.
        pty.terminate();
        QVERIFY(waitFor([&] { return pty.state() == BackendState::Closed; }));
        QCOMPARE(asked, 1);
    }
    {   // Ohne Ersatz schließt das Backend wie immer — und fragt genau einmal.
        PtyBackend pty;
        int asked = 0;
        pty.setProgram(first);
        pty.setRespawn([&] { ++asked; return QString(); });
        QVERIFY(pty.start(80, 24));
        QVERIFY(waitFor([&] { return pty.state() == BackendState::Closed; }));
        QCOMPARE(asked, 1);
    }
    {   // Wird das Backend zerstört, während das Programm läuft, fragt niemand mehr.
        int asked = 0;
        {
            PtyBackend pty;
            pty.setProgram(second);
            pty.setRespawn([&] { ++asked; return second; });
            QVERIFY(pty.start(80, 24));
            QTest::qWait(300);
        }
        QTest::qWait(300);
        QCOMPARE(asked, 0);
    }
}

// Attrappe eines Agenten als PROGRAMM der Sitzung: `--resume` endet wie Claude Code bei
// einer Kennung ohne Gespräch (gemessen, C10), jeder andere Start läuft und hinterlässt
// eine Zeile in `log`.
static QString resumeFailingStub(const QTemporaryDir &dir) {
    const QString stub = dir.filePath(QStringLiteral("claude"));
    QFile f(stub);
    if (!f.open(QIODevice::WriteOnly)) return {};
    f.write("#!/bin/sh\n"
            "for a in \"$@\"; do\n"
            "  if [ \"$a\" = \"--resume\" ]; then echo 'No conversation found'; exit 1; fi\n"
            "done\n"
            "echo \"LAEUFT $*\" >> \"$(dirname \"$0\")/log\"\n"
            "echo \"STUB-LAEUFT $*\"\n"
            "sleep 60\n");
    f.close();
    QFile::setPermissions(stub, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return stub;
}
static QByteArray stubLog(const QTemporaryDir &dir) {
    QFile f(dir.filePath(QStringLiteral("log")));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// Gemessen 2026-12-20 in der Messinstanz: Scheiterte das Fortsetzen eines Agenten, der
// das Programm der Sitzung ist, endete das Programm und der Pane verschwand ganz.
void TestAgentPresence::programAgentWithFailedResumeKeepsItsPane() {
    SKIP_WITHOUT_FOREGROUND();   // Attrappe ist ein Shell-Skript
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString stub = resumeFailingStub(dir);
    QVERIFY(!stub.isEmpty());

    SessionModel m;
    const int row = m.createShellSession(QString(), stub + QStringLiteral(" --resume u-7 --model x"));
    QVERIFY(row >= 0);
    Session *s = m.sessions().at(row);
    QSignalSpy failed(s, &Session::agentResumeFailed);
    QCOMPARE(s->agentSessionRef(), QStringLiteral("u-7"));
    // Die Ersatzzeile trägt hier eine ANDERE Kennung (so im Übergang): Sie gilt danach.
    m.setResumeFallback(row, stub + QStringLiteral(" --session-id n-1 --model x"), QStringLiteral("n-1"));
    QVERIFY(waitFor([&] { return s->screenText().contains(QStringLiteral("STUB-LAEUFT --session-id n-1")); }));
    QCOMPARE(m.count(), 1);                       // der Pane ist geblieben
    QCOMPARE(m.sessions().at(0), s);
    QCOMPARE(failed.count(), 1);
    QCOMPARE(s->agentRestoreNote(), 3);
    QCOMPARE(s->agentSessionRef(), QStringLiteral("n-1"));
    QCOMPARE(s->agentId(), QStringLiteral("claude"));
    QVERIFY(!s->hasResumeFallback());
    QCOMPARE(stubLog(dir), QByteArray("LAEUFT --session-id n-1 --model x\n"));

    // Scheitert auch die Ersatzzeile, gibt es keinen zweiten Versuch: die Sitzung endet.
    SessionModel m2;
    const int r2 = m2.createShellSession(QString(), stub + QStringLiteral(" --resume u-8"));
    m2.setResumeFallback(r2, stub + QStringLiteral(" --resume u-8 --zweitens"), QStringLiteral("u-8"));
    QVERIFY(waitFor([&] { return m2.count() == 0; }));
}

void TestAgentPresence::programAgentIsNotRestartedAfterInputOrClose() {
    SKIP_WITHOUT_FOREGROUND();
    {   // Jemand hat etwas eingegeben: Das Ende ist dann kein Fehlstart.
        QTemporaryDir dir;
        const QString stub = resumeFailingStub(dir);
        SessionModel m;
        // Ein Programm, das die Eingabe abwartet und dann wie ein gescheitertes Fortsetzen endet.
        const int row = m.createShellSession(
            QString(), QStringLiteral("/bin/sh -c \"read x; exit 1\""));
        m.sessions().at(row)->setProgramAgent(stub);   // gilt als Agent, ohne einer zu sein
        m.setResumeFallback(row, stub + QStringLiteral(" --session-id u-9"), QStringLiteral("u-9"));
        QTest::qWait(300);
        m.sessions().at(row)->write("x\r");
        QVERIFY(waitFor([&] { return m.count() == 0; }));
        QTest::qWait(500);
        QCOMPARE(stubLog(dir), QByteArray());
    }
    {   // Der Pane wird geschlossen, während der Agent läuft: kein Ersatz.
        QTemporaryDir dir;
        const QString stub = resumeFailingStub(dir);
        SessionModel m;
        const int row = m.createShellSession(QString(), stub + QStringLiteral(" --model lang"));
        m.setResumeFallback(row, stub + QStringLiteral(" --session-id u-9"), QStringLiteral("u-9"));
        QVERIFY(waitFor([&] { return stubLog(dir).contains("--model lang"); }));
        m.closeSession(row);
        QTest::qWait(1500);
        QCOMPARE(stubLog(dir), QByteArray("LAEUFT --model lang\n"));
    }
    {   // Zu spät: Ein Agent, der lange lief, wird nicht neu gestartet.
        QTemporaryDir dir;
        const QString stub = resumeFailingStub(dir);
        SessionModel m;
        const int row = m.createShellSession(
            QString(), QStringLiteral("/bin/sh -c \"sleep 1; exit 1\""));
        Session *s = m.sessions().at(row);
        s->setProgramAgent(stub);
        m.setResumeFallback(row, stub + QStringLiteral(" --session-id u-9"), QStringLiteral("u-9"));
        s->setAgentStartAgeForTest(kResumeFailWindowMs);
        QVERIFY(waitFor([&] { return m.count() == 0; }));
        QCOMPARE(stubLog(dir), QByteArray());
    }
}

// Der Weg für ConPTY: kein Vordergrund, aber eine Shell, die ihren Zustand meldet.
void TestAgentPresence::markersEndTheAgentWhereForegroundIsUnknown() {
    SKIP_WITHOUT_FOREGROUND();   // braucht nur /bin/sh und printf
    Session sess;
    sess.setPresenceProbeForTest(Foreground::Unknown, false);
    sess.attachBackend(plainShell(), Session::Type::Shell, 80, 24);
    sess.start(80, 24);
    QVERIFY(waitFor([&] { return sess.msSinceLastOutput() >= 0; }));
    sess.write("/nonexistent-qtmux/qwen\r");
    QCOMPARE(sess.agentId(), QStringLiteral("qwen"));
    QSignalSpy ended(&sess, &Session::agentEnded);
    // Ein Ende-Zeichen OHNE vorherigen Beginn gehört zu einem früheren Kommando.
    sess.write("printf '\\033]133;D;0\\007'\r");
    QTest::qWait(600);
    QCOMPARE(ended.count(), 0);
    sess.write("printf '\\033]133;C\\007'; printf '\\033]133;D;0\\007'\r");
    QVERIFY(waitFor([&] { return ended.count() == 1; }));
    QCOMPARE(sess.agentId(), QString());
}

void TestAgentPresence::savedConfigForgetsAnEndedAgent() {
    SKIP_WITHOUT_FOREGROUND();
    SessionModel m;
    const int row = m.createShellSession(QString(), QStringLiteral("/bin/sh"));
    QVERIFY(row >= 0);
    Session *s = m.sessions().at(row);
    // Vorgemerkt (Wiederherstellung abgeschaltet): bleibt stehen, solange die Sitzung
    // selbst nichts weiß.
    m.seedAgentConfig(row, QStringLiteral("qwen"), QStringLiteral("qwen --alt"), QStringLiteral("r-alt"));
    QCOMPARE(m.sessionConfig(row).value(QStringLiteral("agentCommand")).toString(),
             QStringLiteral("qwen --alt"));

    s->setPresenceProbeForTest(Foreground::Shell, false);
    s->write("/nonexistent-qtmux/qwen --neu\r");
    QCOMPARE(m.sessionConfig(row).value(QStringLiteral("agentCommand")).toString(),
             QStringLiteral("/nonexistent-qtmux/qwen --neu"));
    // Ein neuer Start ohne Kennung: die vorgemerkte alte Kennung gilt nicht weiter.
    QCOMPARE(m.sessionConfig(row).value(QStringLiteral("agentSessionRef")).toString(), QString());

    s->setAgentStartAgeForTest(kAgentStartGraceMs + 1);
    s->refreshAgentPresence();
    const QVariantMap cfg = m.sessionConfig(row);
    QCOMPARE(cfg.value(QStringLiteral("agentCommand")).toString(), QString());
    QCOMPARE(cfg.value(QStringLiteral("agentId")).toString(), QString());
    QCOMPARE(cfg.value(QStringLiteral("agentSessionRef")).toString(), QString());
}

// Gemessen (M2): Ein Agent als `program` wurde nicht erkannt.
void TestAgentPresence::programAgentIsStoredCleanWithItsRef() {
    SKIP_WITHOUT_FOREGROUND();
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString stub = dir.filePath(QStringLiteral("claude"));
    {
        QFile f(stub);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("#!/bin/sh\nsleep 30\n");
    }
    QVERIFY(QFile::setPermissions(stub, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

    SessionModel m;
    const int row = m.createShellSession(QString(), stub + QStringLiteral(" --session-id u-7 --model x"));
    QVERIFY(row >= 0);
    QCOMPARE(m.sessions().at(row)->agentId(), QStringLiteral("claude"));
    const QVariantMap cfg = m.sessionConfig(row);
    QCOMPARE(cfg.value(QStringLiteral("program")).toString(), stub + QStringLiteral(" --model x"));
    QCOMPARE(cfg.value(QStringLiteral("agentSessionRef")).toString(), QStringLiteral("u-7"));
    QCOMPARE(cfg.value(QStringLiteral("agentId")).toString(), QStringLiteral("claude"));
    QCOMPARE(cfg.value(QStringLiteral("agentCommand")).toString(), QString());

    // Beim Wiederherstellen startet die Sitzung mit den Argumenten der Fortsetzung;
    // aufbewahrt bleibt die Zeile ohne sie — auch wo die Registry sie nicht herauslöst.
    m.setStoredProgram(row, QStringLiteral("codex -m x"));
    QCOMPARE(m.sessionConfig(row).value(QStringLiteral("program")).toString(), QStringLiteral("codex -m x"));

    // Eine gewöhnliche Shell bleibt, was sie war.
    const int plain = m.createShellSession(QString(), QStringLiteral("/bin/sh"));
    QCOMPARE(m.sessionConfig(plain).value(QStringLiteral("program")).toString(), QStringLiteral("/bin/sh"));
    QCOMPARE(m.sessionConfig(plain).value(QStringLiteral("agentId")).toString(), QString());
}

QTEST_MAIN(TestAgentPresence)
#include "tst_agentpresence.moc"
