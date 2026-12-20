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

QTEST_MAIN(TestAgentStartLine)
#include "tst_agentstartline.moc"
