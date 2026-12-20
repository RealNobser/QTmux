#include <QtTest>
#include "AgentRegistry.h"

using namespace qtmux;

// QTMUX-166: die aufbewahrte Startzeile eines Agenten. Sie beschreibt, WIE der Agent
// gestartet wird (Modell, Optionen), nicht WELCHE Unterhaltung er öffnet — das entscheidet
// beim Wiederherstellen der Modus zusammen mit der Kennung. Jeder Fall mit „gemessen“
// stammt aus der Messrunde vom 2026-12-19 (docs/design/rollen-hierarchie/).
class TestAgentStartLine : public QObject {
    Q_OBJECT
private slots:
    void cleanRemovesSessionSelection();
    void cleanKeepsQuotedTextAndForeignLines();
    void refIsReadFromTheLine();
    void onlySafeRefsReachAStartLine();
    void startWithGivenId();
    void resumeNeverCollidesWithTypedSelection();
    void resumeWithoutRefStartsFresh();
    void restorePlanKnownRef();
    void restorePlanWithoutRef();
    void restorePlanTransition();
    void restorePlanOtherModes();
    void resumeModeMigratesOnce();
};

void TestAgentStartLine::cleanRemovesSessionSelection() {
    auto clean = [](const char *s) { return AgentRegistry::cleanStartLine(QString::fromUtf8(s)); };
    QCOMPARE(clean("claude --continue --model opus"), QStringLiteral("claude --model opus"));
    QCOMPARE(clean("claude -c"), QStringLiteral("claude"));
    QCOMPARE(clean("claude --resume abc-1 --model x"), QStringLiteral("claude --model x"));
    QCOMPARE(clean("claude --resume"), QStringLiteral("claude"));
    // `--resume` ohne Wert: das nächste Flag ist KEIN Wert und bleibt stehen.
    QCOMPARE(clean("claude --resume --model x"), QStringLiteral("claude --model x"));
    QCOMPARE(clean("claude --resume=abc-1 --fork-session"), QStringLiteral("claude"));
    QCOMPARE(clean("claude --session-id 8d63 --model haiku --strict-mcp-config"),
             QStringLiteral("claude --model haiku --strict-mcp-config"));
    // Präfix und Pfad vor dem Kommando bleiben, nur dahinter wird entfernt.
    QCOMPARE(clean("env A=1 /usr/local/bin/claude -r abc-1 --verbose"),
             QStringLiteral("env A=1 /usr/local/bin/claude --verbose"));
    // Schon sauber: unverändert, auch beim zweiten Durchgang.
    QCOMPARE(clean("claude --model opus"), QStringLiteral("claude --model opus"));
}

void TestAgentStartLine::cleanKeepsQuotedTextAndForeignLines() {
    auto clean = [](const char *s) { return AgentRegistry::cleanStartLine(QString::fromUtf8(s)); };
    // Ein Prompttext in Anführungszeichen darf die Wörter enthalten.
    QCOMPARE(clean("claude \"was tut --continue genau\" --continue"),
             QStringLiteral("claude \"was tut --continue genau\""));
    QCOMPARE(clean("claude -p 'nimm --resume abc' -c"),
             QStringLiteral("claude -p 'nimm --resume abc'"));
    // Kein Agent, oder ein Agent ohne belegte Bereinigung: wörtlich zurück.
    QCOMPARE(clean("ls --continue"), QStringLiteral("ls --continue"));
    QCOMPARE(clean("codex resume --last"), QStringLiteral("codex resume --last"));
    QCOMPARE(clean("agy --continue"), QStringLiteral("agy --continue"));
    QCOMPARE(clean(""), QString());
}

// Die Kennung kommt von außen und wird beim nächsten Start in eine Shell geschrieben.
// Was dort nicht hinein darf, gilt als „keine Kennung“: der Agent startet frisch.
void TestAgentStartLine::onlySafeRefsReachAStartLine() {
    QVERIFY(AgentRegistry::isSafeSessionRef(QStringLiteral("8d63f0c2-1a2b-4c3d-9e8f-001122334455")));
    QVERIFY(AgentRegistry::isSafeSessionRef(QStringLiteral("ses_01.ab:c-d")));
    QVERIFY(!AgentRegistry::isSafeSessionRef(QString()));
    QVERIFY(!AgentRegistry::isSafeSessionRef(QString(129, QLatin1Char('a'))));
    QVERIFY(AgentRegistry::isSafeSessionRef(QString(128, QLatin1Char('a'))));
    for (const char *bad : {"a b", "a;b", "$(a)", "a`b", "a|b", "a&b", "a>b", "a'b", "a\"b",
                            "a\\b", "a\nb", "a*b", "~a", "a/b", "\xc3\xa4"}) {
        const QString ref = QString::fromUtf8(bad);
        QVERIFY2(!AgentRegistry::isSafeSessionRef(ref), bad);
        QCOMPARE(AgentRegistry::resumeCommand(QStringLiteral("claude --model x"), ResumeMode::Reported, ref),
                 QStringLiteral("claude --model x"));
        QCOMPARE(AgentRegistry::startCommandWithId(QStringLiteral("claude --model x"), ref),
                 QStringLiteral("claude --model x"));
    }
    // Auch aus einer getippten Zeile wird nur eine Kennung übernommen, die eine ist.
    QCOMPARE(AgentRegistry::sessionRefInLine(QStringLiteral("claude --resume $(x)")), QString());
    QVERIFY(AgentRegistry::isSafeModelName(QStringLiteral("claude-opus-5-5[1m]")));
    QVERIFY(AgentRegistry::isSafeModelName(QStringLiteral("vendor/model@2026")));
    QVERIFY(!AgentRegistry::isSafeModelName(QStringLiteral("x; y")));
}

void TestAgentStartLine::refIsReadFromTheLine() {
    auto ref = [](const char *s) { return AgentRegistry::sessionRefInLine(QString::fromUtf8(s)); };
    QCOMPARE(ref("claude --session-id 8d6309f7-a9bf --model haiku"), QStringLiteral("8d6309f7-a9bf"));
    QCOMPARE(ref("claude --resume abc-1"), QStringLiteral("abc-1"));
    QCOMPARE(ref("claude -r abc-1 --model x"), QStringLiteral("abc-1"));
    QCOMPARE(ref("claude --resume=abc-1"), QStringLiteral("abc-1"));
    // Keine Kennung in der Zeile: Auswahl beim Start, jüngste, gar nichts.
    QCOMPARE(ref("claude --resume"), QString());
    QCOMPARE(ref("claude --resume --model x"), QString());
    QCOMPARE(ref("claude --continue"), QString());
    QCOMPARE(ref("claude"), QString());
    // In Anführungszeichen ist es Text, keine Kennung.
    QCOMPARE(ref("claude \"--resume abc-1\""), QString());
    // Agenten ohne belegte Flags liefern nie etwas.
    QCOMPARE(ref("agy --conversation c9"), QString());
    QCOMPARE(ref("ls --resume abc-1"), QString());
}

void TestAgentStartLine::startWithGivenId() {
    QVERIFY(AgentRegistry::supportsStartId(QStringLiteral("claude --model x")));
    QVERIFY(!AgentRegistry::supportsStartId(QStringLiteral("gemini")));
    QVERIFY(!AgentRegistry::supportsStartId(QStringLiteral("ls")));

    QCOMPARE(AgentRegistry::startCommandWithId(QStringLiteral("claude --model haiku"), QStringLiteral("U-1")),
             QStringLiteral("claude --session-id U-1 --model haiku"));
    // Eine getippte Auswahl weicht der vorgegebenen Kennung.
    QCOMPARE(AgentRegistry::startCommandWithId(QStringLiteral("claude --continue"), QStringLiteral("U-1")),
             QStringLiteral("claude --session-id U-1"));
    QCOMPARE(AgentRegistry::startCommandWithId(QStringLiteral("claude --session-id ALT"), QStringLiteral("U-1")),
             QStringLiteral("claude --session-id U-1"));
    // Ohne Kennung oder ohne Vorlage: bereinigt, sonst unverändert.
    QCOMPARE(AgentRegistry::startCommandWithId(QStringLiteral("claude --continue"), QString()),
             QStringLiteral("claude"));
    QCOMPARE(AgentRegistry::startCommandWithId(QStringLiteral("gemini --foo"), QStringLiteral("U-1")),
             QStringLiteral("gemini --foo"));
}

void TestAgentStartLine::resumeNeverCollidesWithTypedSelection() {
    const auto L = ResumeMode::Last, P = ResumeMode::Pick, R = ResumeMode::Reported;
    // Gemessen (M8): aus der getippten Zeile `claude --resume` wurde `claude --continue --resume`.
    QCOMPARE(AgentRegistry::resumeCommand(QStringLiteral("claude --resume"), L),
             QStringLiteral("claude --continue"));
    // Gemessen (C7): `claude --continue --session-id <uuid> …` beendet Claude Code mit
    // „--session-id with --continue or --resume also needs --fork-session“.
    QCOMPARE(AgentRegistry::resumeCommand(
                 QStringLiteral("claude --session-id 8d63 --model haiku --strict-mcp-config"), L),
             QStringLiteral("claude --continue --model haiku --strict-mcp-config"));
    // Gezielt fortsetzen: die gemeldete Kennung ersetzt die getippte.
    QCOMPARE(AgentRegistry::resumeCommand(
                 QStringLiteral("claude --session-id ALT --model haiku"), R, QStringLiteral("NEU")),
             QStringLiteral("claude --resume NEU --model haiku"));
    QCOMPARE(AgentRegistry::resumeCommand(QStringLiteral("claude -c --model x"), P),
             QStringLiteral("claude --resume --model x"));
    // Ein Stand aus einer älteren Fassung (so gespeichert) wird beim Start geheilt.
    QCOMPARE(AgentRegistry::resumeCommand(QStringLiteral("claude --continue --resume"), L),
             QStringLiteral("claude --continue"));
    // „Nicht fortsetzen“ heißt frisch — nicht die getippte Auswahl wiederholen.
    QCOMPARE(AgentRegistry::resumeCommand(QStringLiteral("claude --continue --model x"), ResumeMode::None),
             QStringLiteral("claude --model x"));
}

void TestAgentStartLine::resumeWithoutRefStartsFresh() {
    // Gemeldete Sitzung ohne Kennung: frisch, und zwar ohne die getippte Auswahl. Vorher
    // blieb `--continue` stehen und öffnete die jüngste Unterhaltung des Ordners — bei
    // mehreren Agenten im selben Ordner eine fremde.
    QCOMPARE(AgentRegistry::resumeCommand(QStringLiteral("claude --continue --model x"),
                                          ResumeMode::Reported, QString()),
             QStringLiteral("claude --model x"));
}

// QTMUX-166: Wie ein aufbewahrter Agent zurückkommt, entscheidet EINE Regel.
using RK = RestoreKind;
static RestorePlan plan(const char *line, ResumeMode mode, const char *ref,
                        bool transition = false, bool alone = false) {
    return AgentRegistry::restorePlan(QString::fromUtf8(line), mode, QString::fromUtf8(ref),
                                      QStringLiteral("NEW-1"), transition, alone);
}

void TestAgentStartLine::restorePlanKnownRef() {
    const RestorePlan p = plan("claude --model haiku", ResumeMode::Reported, "REF-1");
    QCOMPARE(p.kind, RK::ResumeRef);
    QCOMPARE(p.command, QStringLiteral("claude --resume REF-1 --model haiku"));
    QCOMPARE(p.ref, QStringLiteral("REF-1"));
    QVERIFY(p.resuming());
    // Gemessen (C10, C11): `--resume` mit einer Kennung ohne Gespräch endet sofort. Der
    // eine frische Versuch nimmt DIESELBE Kennung wieder, damit sie am Pane bleibt.
    QCOMPARE(p.fallback, QStringLiteral("claude --session-id REF-1 --model haiku"));
    QCOMPARE(p.fallbackRef, QStringLiteral("REF-1"));
    // Der Übergang ändert nichts, wenn die Kennung bekannt ist.
    QCOMPARE(plan("claude --model haiku", ResumeMode::Reported, "REF-1", true, true).command,
             p.command);
    // Eine getippte Auswahl in einem alten Stand weicht der bekannten Kennung.
    QCOMPARE(plan("claude --continue", ResumeMode::Reported, "REF-1").command,
             QStringLiteral("claude --resume REF-1"));

    // Ein Agent ohne Vorlage „Kennung vorgeben“: frischer Versuch ohne Kennung.
    const RestorePlan c = plan("codex -m x", ResumeMode::Reported, "r-7");
    QCOMPARE(c.kind, RK::ResumeRef);
    QCOMPARE(c.command, QStringLiteral("codex resume r-7 -m x"));
    QCOMPARE(c.fallback, QStringLiteral("codex -m x"));
    QCOMPARE(c.fallbackRef, QString());

    // Eine Kennung, die nicht in eine Startzeile darf, gilt als keine.
    const RestorePlan bad = plan("claude", ResumeMode::Reported, "x; rm -rf ~");
    QCOMPARE(bad.kind, RK::FreshWithId);
    QCOMPARE(bad.command, QStringLiteral("claude --session-id NEW-1"));
}

void TestAgentStartLine::restorePlanWithoutRef() {
    // Ohne Kennung: frisch mit einer vorgegebenen — ab dann ist die Unterhaltung bekannt.
    const RestorePlan p = plan("claude --model haiku", ResumeMode::Reported, "");
    QCOMPARE(p.kind, RK::FreshWithId);
    QCOMPARE(p.command, QStringLiteral("claude --session-id NEW-1 --model haiku"));
    QCOMPARE(p.ref, QStringLiteral("NEW-1"));
    QVERIFY(!p.resuming());
    QCOMPARE(p.fallback, QString());   // ein frischer Start hat keinen zweiten Versuch
    // Kann der Agent das nicht: frisch, Unterhaltung unbekannt.
    const RestorePlan c = plan("codex -m x", ResumeMode::Reported, "");
    QCOMPARE(c.kind, RK::Fresh);
    QCOMPARE(c.command, QStringLiteral("codex -m x"));
    QCOMPARE(c.ref, QString());
    QCOMPARE(c.fallback, QString());
    // Keine Agenten-Zeile, leere Zeile: kein Plan.
    QCOMPARE(plan("ls -la", ResumeMode::Reported, "REF-1").kind, RK::NoAgent);
    QCOMPARE(plan("", ResumeMode::Reported, "").kind, RK::NoAgent);
    QCOMPARE(plan("ls -la", ResumeMode::Reported, "REF-1").command, QString());
}

void TestAgentStartLine::restorePlanTransition() {
    // Übergang nach der Umstellung der Einstellung: Steht der Agent ALLEIN in seinem
    // Verzeichnis, ist „die jüngste dort“ seine — er bekommt sie noch einmal.
    const RestorePlan one = plan("claude --model haiku", ResumeMode::Reported, "", true, true);
    QCOMPARE(one.kind, RK::ContinueLast);
    QCOMPARE(one.command, QStringLiteral("claude --continue --model haiku"));
    QCOMPARE(one.ref, QString());   // die Kennung meldet der Agent, QTmux kennt sie nicht
    QVERIFY(one.resuming());
    // Gibt es dort kein Gespräch, geht es frisch weiter, mit vorgegebener Kennung.
    QCOMPARE(one.fallback, QStringLiteral("claude --session-id NEW-1 --model haiku"));
    QCOMPARE(one.fallbackRef, QStringLiteral("NEW-1"));

    // Mehrere im selben Verzeichnis: geraten wird nicht (gemessen bekamen sonst alle
    // dieselbe Unterhaltung). Jeder startet frisch.
    const RestorePlan many = plan("claude --model haiku", ResumeMode::Reported, "", true, false);
    QCOMPARE(many.kind, RK::FreshWithId);
    QCOMPARE(many.command, QStringLiteral("claude --session-id NEW-1 --model haiku"));
    // Ohne Übergang gilt die Ausnahme nie, auch nicht für einen einzelnen Agenten.
    QCOMPARE(plan("claude", ResumeMode::Reported, "", false, true).kind, RK::FreshWithId);
    // Der Übergang gehört zum Modus „gemeldete Sitzung“ und zu keinem anderen.
    QCOMPARE(plan("claude", ResumeMode::None, "", true, true).kind, RK::Fresh);
    QCOMPARE(plan("claude", ResumeMode::Pick, "", true, true).kind, RK::Pick);
    // Ein Agent ohne „Kennung vorgeben“ im Übergang: der frische Versuch ohne Kennung.
    const RestorePlan c = plan("codex -m x", ResumeMode::Reported, "", true, true);
    QCOMPARE(c.kind, RK::ContinueLast);
    QCOMPARE(c.command, QStringLiteral("codex resume --last -m x"));
    QCOMPARE(c.fallback, QStringLiteral("codex -m x"));
    QCOMPARE(c.fallbackRef, QString());
}

void TestAgentStartLine::restorePlanOtherModes() {
    // „Gar nicht“: frisch und ohne vorgegebene Kennung — die Wahl des Anwenders.
    const RestorePlan none = plan("claude --continue --model x", ResumeMode::None, "REF-1");
    QCOMPARE(none.kind, RK::Fresh);
    QCOMPARE(none.command, QStringLiteral("claude --model x"));
    QCOMPARE(none.ref, QString());
    // „Jüngste im Verzeichnis“ (bewusst gewählt): wie bisher, die Kennung bleibt außen vor.
    const RestorePlan last = plan("claude --model x", ResumeMode::Last, "REF-1");
    QCOMPARE(last.kind, RK::ContinueLast);
    QCOMPARE(last.command, QStringLiteral("claude --continue --model x"));
    QCOMPARE(last.ref, QString());
    QCOMPARE(last.fallback, QStringLiteral("claude --model x"));
    QCOMPARE(last.fallbackRef, QString());
    // „Auswahl beim Start“: der Mensch wählt, es gibt keinen automatischen Versuch.
    const RestorePlan pick = plan("claude --model x", ResumeMode::Pick, "REF-1");
    QCOMPARE(pick.kind, RK::Pick);
    QCOMPARE(pick.command, QStringLiteral("claude --resume --model x"));
    QCOMPARE(pick.fallback, QString());
    QVERIFY(pick.resuming());
}

void TestAgentStartLine::resumeModeMigratesOnce() {
    bool t = false;
    // Gespeichertes „jüngste im Verzeichnis“ wird EINMAL „gemeldete Sitzung“.
    QCOMPARE(AgentRegistry::migratedResumeMode(1, false, &t), 3);
    QVERIFY(t);
    // Danach ist eine 1 die Wahl des Anwenders und bleibt.
    QCOMPARE(AgentRegistry::migratedResumeMode(1, true, &t), 1);
    QVERIFY(!t);
    // Jeder andere Wert bleibt, ohne Übergang.
    for (int m : {0, 2, 3}) {
        t = true;
        QCOMPARE(AgentRegistry::migratedResumeMode(m, false, &t), m);
        QVERIFY(!t);
    }
    QCOMPARE(AgentRegistry::migratedResumeMode(1, false, nullptr), 3);
}

QTEST_MAIN(TestAgentStartLine)
#include "tst_agentstartline.moc"
