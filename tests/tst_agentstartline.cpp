#include <QElapsedTimer>
#include <QtTest>

#include <algorithm>
#include <limits>

#include "AgentRegistry.h"
#include "RestoreReport.h"
#include "ActivityMark.h"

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
    void valuesInQuotesGoWithTheirFlag_data();
    void valuesInQuotesGoWithTheirFlag();
    void everythingElseStaysAsWritten_data();
    void everythingElseStaysAsWritten();
    void theCommandEndsWhereTheShellEndsIt_data();
    void theCommandEndsWhereTheShellEndsIt();
    void promptsSurviveTheRestart();
    void leftOverOfAnOlderVersionGoes();
    void aLineFullOfOpeningsStaysCheap();
    void agentsWithoutCleaningKeepTheirLine();
    void onlySafeRefsReachAStartLine();
    void startWithGivenId();
    void resumeNeverCollidesWithTypedSelection();
    void resumeWithoutRefStartsFresh();
    void restorePlanKnownRef();
    void restorePlanWithoutRef();
    void restorePlanTransition();
    void restorePlanOtherModes();
    void resumeModeMigratesOnce();
    void restoreOutcomeFollowsThePlan();
    void predictionMatchesWhatTheNextStartDoes();
    void noticeOnlyWhenItCameOutDifferently();
    void activityMarkIsRecognisedByKindNotByList();
    void namedWindowKeepsTheActivityMark();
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

// QTMUX-224: Was die Zeile an Auswahl trägt, geht samt Wert, in jeder Schreibweise. Danach entscheidet der Modus.
void TestAgentStartLine::valuesInQuotesGoWithTheirFlag_data() {
    QTest::addColumn<QString>("line");
    QTest::addColumn<QString>("rest");     // hinter „claude“
    QTest::addColumn<QString>("ref");
    const auto row = [](const char *line, const char *rest, const char *ref) {
        QTest::newRow(line) << QString::fromUtf8(line) << QString::fromUtf8(rest) << QString::fromUtf8(ref);
    };
    row("claude --resume \"U-1\"", "", "U-1");
    row("claude --resume 'U-1'", "", "U-1");
    row("claude -r \"U-1\" --model x", " --model x", "U-1");
    row("claude --session-id \"U-1\" --model x", " --model x", "U-1");
    row("claude --session-id='U-1'", "", "U-1");
    row("claude --resume=\"U-1\" --model x", " --model x", "U-1");
    row("claude --resume \"ein  Name\" --model x", " --model x", "");
    row("claude --resume='ein Name'", "", "");
    row("claude --resume \"\"", "", "");
    row("claude --resume \"sag \\\"hallo\\\" dazu\" --model x", " --model x", "");
    row("claude --resume ein\\ Name --model x", " --model x", "");
    row("claude -rU-1 --model x", " --model x", "U-1");
    row("claude -r\"U-1\"", "", "U-1");
    row("claude -crU-1", "", "U-1");
    row("claude -cr 'U-1' --model x", " --model x", "U-1");
    row("claude -cd", " -d", "");
    row("claude -cp \"hallo  du\"", " -p \"hallo  du\"", "");
    row("claude --resume \"--model\" x", " \"--model\" x", "");      // die Shell gibt einen Schalter weiter, keinen Wert
    row("claude --add-dir \"C:\\x\\\" --resume \"U-1\"", " --add-dir \"C:\\x\\\"", "U-1");
    row("claude --resume && ls", " && ls", "");
    row("claude \"hallo\" --resume \"U-1\"", " \"hallo\"", "U-1");
    row("claude --resume\t\"U-1\"\t--model x", " --model x", "U-1");
    // Ein eingesetztes Kommando ist ein Teil seines Wortes.
    row("claude --resume \"$(cat \"mein name\")\" --model x", " --model x", "");
    row("claude --resume $(cat a | tail -1) --model x", " --model x", "");
    row("claude \"$(cat \"a b\") --continue\" --resume \"U-1\"", " \"$(cat \"a b\") --continue\"", "U-1");
    row("claude \"$(echo ')' \\) \")\" --continue)\" --resume \"U-1\"", " \"$(echo ')' \\) \")\" --continue)\"", "U-1");
    row("claude \"kostet $(5\" --resume \"U-1\"", " \"kostet $(5\"", "U-1");
    row("claude 'a $(' --resume \"U-1\" ')'", " 'a $(' ')'", "U-1");      // in einfachen Anführungszeichen nur Text
    row("claude $(echo \\) | cat) --resume \"U-1\"", " $(echo \\) | cat)", "U-1");
    row("claude $(echo ')' | cat) --resume \"U-1\"", " $(echo ')' | cat)", "U-1");
    row("claude $(a $(b) | c) --resume \"U-1\"", " $(a $(b) | c)", "U-1");
    row("claude --resume < a.txt \"U-1\"", " < a.txt", "U-1");
    row("claude < a.txt --resume \"U-1\" --model x", " < a.txt --model x", "U-1");
    // Was der Agent nicht bekommt, bleibt: Umleitungen, das nächste Kommando.
    row("claude --resume \"U-1\"; ls", " ; ls", "U-1");
    row("claude --resume \"U-1\">a.log", " >a.log", "U-1");
    row("claude --resume >a.log \"U-1\"", " >a.log", "U-1");
    row("claude --resume=\"U-1\"&& ls -c", " && ls -c", "U-1");
}

void TestAgentStartLine::valuesInQuotesGoWithTheirFlag() {
    QFETCH(QString, line);
    QFETCH(QString, rest);
    QFETCH(QString, ref);
    const auto expected = [&](const char *args) { return QStringLiteral("claude") + QLatin1String(args) + rest; };
    QCOMPARE(AgentRegistry::cleanStartLine(line), expected(""));
    QCOMPARE(AgentRegistry::cleanStartLine(expected("")), expected(""));
    QCOMPARE(AgentRegistry::sessionRefInLine(line), ref);
    const auto command = [&](ResumeMode m, const char *r) {
        return AgentRegistry::restorePlan(line, m, QString::fromUtf8(r), QStringLiteral("NEW-1"), false, false).command;
    };
    QCOMPARE(command(ResumeMode::Reported, "REF-1"), expected(" --resume REF-1"));
    QCOMPARE(command(ResumeMode::Reported, ""), expected(" --session-id NEW-1"));
    QCOMPARE(command(ResumeMode::Last, "REF-1"), expected(" --continue"));
    QCOMPARE(command(ResumeMode::Pick, "REF-1"), expected(" --resume"));
    QCOMPARE(command(ResumeMode::None, "REF-1"), expected(""));
}

// Kein Wert eines solchen Schalters, oder nicht eindeutig: bleibt stehen, Zeichen für Zeichen.
void TestAgentStartLine::everythingElseStaysAsWritten_data() {
    QTest::addColumn<QString>("line");
    for (const char *line : {"claude \"bitte  --resume U-1   erklären\"", "claude '--continue'", "claude \"--resume\" U-1", "claude -- --resume U-1",
                             "claude \"sag \\\"x\\\" --continue\"", "claude -p \"a\" | tee -c x", "claude ; claude --continue",
                             "claude --resume \"U-1", "claude -cr \"U-1", "claude don't --continue", "claude -dc", "claude -cxyz",
                             "claude --resumed U-1", "claude -", "claude \"sag \\\"nimm --resume U-1\\\"\"", "claude --resume=\"U-1", "claude -c1", "claude >a.log -- --continue", "claude \n --continue", "claude & x --continue"})
        QTest::newRow(line) << QString::fromUtf8(line);
}

void TestAgentStartLine::everythingElseStaysAsWritten() {
    QFETCH(QString, line);
    QCOMPARE(AgentRegistry::cleanStartLine(line), line);
    QCOMPARE(AgentRegistry::sessionRefInLine(line), QString());
}

// Zeilen ohne Anführungszeichen, mit fester Erwartung. „Wie vorher“: Die Fassung vor QTMUX-224 lieferte dasselbe
// (2026-12-26 nebeneinander gemessen).
void TestAgentStartLine::theCommandEndsWhereTheShellEndsIt_data() {
    QTest::addColumn<QString>("line");
    QTest::addColumn<QString>("clean");
    QTest::addColumn<QString>("ref");
    QTest::addColumn<QString>("reported");   // Kennung R-9
    QTest::addColumn<QString>("last");
    const auto row = [](const char *line, const char *clean, const char *ref, const char *reported, const char *last) {
        QTest::newRow(line) << QString::fromUtf8(line) << QString::fromUtf8(clean) << QString::fromUtf8(ref) << QString::fromUtf8(reported) << QString::fromUtf8(last);
    };
    // Wie vorher:
    row("claude", "claude", "", "claude --resume R-9", "claude --continue");
    row("claude --model x", "claude --model x", "", "claude --resume R-9 --model x", "claude --continue --model x");
    row("claude --resume U-1", "claude", "U-1", "claude --resume R-9", "claude --continue");
    row("claude --model x --resume U-1 -d", "claude --model x -d", "U-1", "claude --resume R-9 --model x -d", "claude --continue --model x -d");
    row("claude --continue --model x", "claude --model x", "", "claude --resume R-9 --model x", "claude --continue --model x");
    row("claude --fork-session --resume U-1", "claude", "U-1", "claude --resume R-9", "claude --continue");
    row("claude --resume --model x", "claude --model x", "", "claude --resume R-9 --model x", "claude --continue --model x");
    row("claude --resume=U-1 -d", "claude -d", "U-1", "claude --resume R-9 -d", "claude --continue -d");
    row("env A=1 claude --continue -d", "env A=1 claude -d", "", "env A=1 claude --resume R-9 -d", "env A=1 claude --continue -d");
    row("sudo claude --resume U-1", "sudo claude", "U-1", "sudo claude --resume R-9", "sudo claude --continue");
    row("claude 2>err.log --resume U-1", "claude 2>err.log", "U-1", "claude --resume R-9 2>err.log", "claude --continue 2>err.log");
    row("claude 2>err.log --continue", "claude 2>err.log", "", "claude --resume R-9 2>err.log", "claude --continue 2>err.log");
    row("claude --resume U-1 2>err.log", "claude 2>err.log", "U-1", "claude --resume R-9 2>err.log", "claude --continue 2>err.log");
    row("claude --continue > a.log", "claude > a.log", "", "claude --resume R-9 > a.log", "claude --continue > a.log");
    row("claude > a.log --continue", "claude > a.log", "", "claude --resume R-9 > a.log", "claude --continue > a.log");
    row("claude > a.log --resume U-1", "claude > a.log", "U-1", "claude --resume R-9 > a.log", "claude --continue > a.log");
    row("claude 2>&1 --resume U-1", "claude 2>&1", "U-1", "claude --resume R-9 2>&1", "claude --continue 2>&1");
    row("claude --resume U-1 2>&1", "claude 2>&1", "U-1", "claude --resume R-9 2>&1", "claude --continue 2>&1");
    row("claude &>a.log --continue", "claude &>a.log", "", "claude --resume R-9 &>a.log", "claude --continue &>a.log");
    row("claude >& a.log --continue", "claude >& a.log", "", "claude --resume R-9 >& a.log", "claude --continue >& a.log");
    row("claude >>a.log --resume U-1 <b.txt", "claude >>a.log <b.txt", "U-1", "claude --resume R-9 >>a.log <b.txt", "claude --continue >>a.log <b.txt");
    row("claude --resume U-1 | tee a.log", "claude | tee a.log", "U-1", "claude --resume R-9 | tee a.log", "claude --continue | tee a.log");
    row("claude --continue && ls", "claude && ls", "", "claude --resume R-9 && ls", "claude --continue && ls");
    row("claude --resume U-1 ; ls -l", "claude ; ls -l", "U-1", "claude --resume R-9 ; ls -l", "claude --continue ; ls -l");
    row("claude --continue & ls", "claude & ls", "", "claude --resume R-9 & ls", "claude --continue & ls");
    row("claude --continue -- x", "claude -- x", "", "claude --resume R-9 -- x", "claude --continue -- x");
    row("claude --resume U-1 -- x", "claude -- x", "U-1", "claude --resume R-9 -- x", "claude --continue -- x");
    row("codex", "codex", "", "codex resume R-9", "codex resume --last");
    row("codex -m x", "codex -m x", "", "codex resume R-9 -m x", "codex resume --last -m x");
    row("codex exec x", "codex exec x", "", "codex exec x", "codex exec x");
    // Maskierte Zeichen und Umleitungen vor der Auswahl beenden nichts, auch das wie vorher:
    row("claude https://x.test/a\\?b=1\\&c=2 --resume U-1", "claude https://x.test/a\\?b=1\\&c=2", "U-1", "claude --resume R-9 https://x.test/a\\?b=1\\&c=2", "claude --continue https://x.test/a\\?b=1\\&c=2");
    row("claude -p a\\|b --session-id U-1", "claude -p a\\|b", "U-1", "claude --resume R-9 -p a\\|b", "claude --continue -p a\\|b");
    row("claude a\\;b --continue", "claude a\\;b", "", "claude --resume R-9 a\\;b", "claude --continue a\\;b");
    row("claude a\\>b --resume U-1", "claude a\\>b", "U-1", "claude --resume R-9 a\\>b", "claude --continue a\\>b");
    row("claude a\\<b --resume U-1", "claude a\\<b", "U-1", "claude --resume R-9 a\\<b", "claude --continue a\\<b");
    row("claude a\\\\\\&b --resume U-1", "claude a\\\\\\&b", "U-1", "claude --resume R-9 a\\\\\\&b", "claude --continue a\\\\\\&b");
    row("claude --add-dir C:\\x\\ --resume U-1", "claude --add-dir C:\\x\\", "U-1", "claude --resume R-9 --add-dir C:\\x\\", "claude --continue --add-dir C:\\x\\");
    row("claude --add-dir \\\\server\\x --resume U-1", "claude --add-dir \\\\server\\x", "U-1", "claude --resume R-9 --add-dir \\\\server\\x", "claude --continue --add-dir \\\\server\\x");
    row("claude < a.txt --resume U-1", "claude < a.txt", "U-1", "claude --resume R-9 < a.txt", "claude --continue < a.txt");
    row("claude $(git diff | head) --continue", "claude $(git diff | head)", "", "claude --resume R-9 $(git diff | head)", "claude --continue $(git diff | head)");
    row("claude $(a $(b|c) d) --resume U-1", "claude $(a $(b|c) d)", "U-1", "claude --resume R-9 $(a $(b|c) d)", "claude --continue $(a $(b|c) d)");
    row("claude `a|b` --resume U-1", "claude `a|b`", "U-1", "claude --resume R-9 `a|b`", "claude --continue `a|b`");
    row("claude <(a|b) --resume U-1", "claude <(a|b)", "U-1", "claude --resume R-9 <(a|b)", "claude --continue <(a|b)");
    row("claude --resume U-1 --add-dir C:\\x\\&& ls", "claude --add-dir C:\\x\\&& ls", "U-1", "claude --resume R-9 --add-dir C:\\x\\&& ls", "claude --continue --add-dir C:\\x\\&& ls");
    row("claude 2>>a.log --resume U-1", "claude 2>>a.log", "U-1", "claude --resume R-9 2>>a.log", "claude --continue 2>>a.log");
    row("claude <<EOF --resume U-1", "claude <<EOF", "U-1", "claude --resume R-9 <<EOF", "claude --continue <<EOF");
    row("claude <<<wort --resume U-1", "claude <<<wort", "U-1", "claude --resume R-9 <<<wort", "claude --continue <<<wort");
    row("claude 2> >(tee a|b) --resume U-1", "claude 2> >(tee a|b)", "U-1", "claude --resume R-9 2> >(tee a|b)", "claude --continue 2> >(tee a|b)");
    row("claude $(sed 's/\\' a|b) --resume U-1", "claude $(sed 's/\\' a|b)", "U-1", "claude --resume R-9 $(sed 's/\\' a|b)", "claude --continue $(sed 's/\\' a|b)");
    row("claude --add-dir C:\\x\\| more --continue", "claude --add-dir C:\\x\\| more", "", "claude --resume R-9 --add-dir C:\\x\\| more", "claude --continue --add-dir C:\\x\\| more");
    // Anders als vorher:
    row("claude a\\\\& b --resume U-1", "claude a\\\\& b --resume U-1", "", "claude --resume R-9 a\\\\& b --resume U-1", "claude --continue a\\\\& b --resume U-1");
    row("claude && git rebase --continue", "claude && git rebase --continue", "", "claude --resume R-9 && git rebase --continue", "claude --continue && git rebase --continue");
    row("claude | tool --resume x", "claude | tool --resume x", "", "claude --resume R-9 | tool --resume x", "claude --continue | tool --resume x");
    row("claude 2>&1 | tee -c x", "claude 2>&1 | tee -c x", "", "claude --resume R-9 2>&1 | tee -c x", "claude --continue 2>&1 | tee -c x");
    row("claude ; claude --continue", "claude ; claude --continue", "", "claude --resume R-9 ; claude --continue", "claude --continue ; claude --continue");
    row("claude -- --resume U-1", "claude -- --resume U-1", "", "claude --resume R-9 -- --resume U-1", "claude --continue -- --resume U-1");
    row("claude --resume U-1; ls", "claude ; ls", "U-1", "claude --resume R-9 ; ls", "claude --continue ; ls");
    row("claude --resume 2>err.log", "claude 2>err.log", "", "claude --resume R-9 2>err.log", "claude --continue 2>err.log");
    row("claude --resume U-1>a.log", "claude >a.log", "U-1", "claude --resume R-9 >a.log", "claude --continue >a.log");
    row("claude -rU-1", "claude", "U-1", "claude --resume R-9", "claude --continue");
    row("codex | tee x", "codex | tee x", "", "codex resume R-9 | tee x", "codex resume --last | tee x");
    row("codex 2>err.log", "codex 2>err.log", "", "codex resume R-9 2>err.log", "codex resume --last 2>err.log");
    row("codex 2>err.log -m x", "codex 2>err.log -m x", "", "codex resume R-9 2>err.log -m x", "codex resume --last 2>err.log -m x");
    row("claude --add-dir C:\\x\\&& ls -c", "claude --add-dir C:\\x\\&& ls -c", "", "claude --resume R-9 --add-dir C:\\x\\&& ls -c", "claude --continue --add-dir C:\\x\\&& ls -c");
    row("claude $(a|b) | tee -c x", "claude $(a|b) | tee -c x", "", "claude --resume R-9 $(a|b) | tee -c x", "claude --continue $(a|b) | tee -c x");
}

void TestAgentStartLine::theCommandEndsWhereTheShellEndsIt() {
    QFETCH(QString, line);
    QFETCH(QString, clean);
    QFETCH(QString, ref);
    QFETCH(QString, reported);
    QFETCH(QString, last);
    const auto command = [&](ResumeMode m) { return AgentRegistry::restorePlan(line, m, QStringLiteral("R-9"), QString(), false, false).command; };
    QCOMPARE(AgentRegistry::cleanStartLine(line), clean);
    QCOMPARE(AgentRegistry::sessionRefInLine(line), ref);
    QCOMPARE(command(ResumeMode::Reported), reported);
    QCOMPARE(command(ResumeMode::Last), last);
}

void TestAgentStartLine::promptsSurviveTheRestart() {
    // Der Prompttext enthält den Schalter des Modus: Fortgesetzt wird trotzdem, und der Text bleibt, wie er ist.
    const QString prompt = QStringLiteral("\"nimm  --resume   U-1  und --continue\"");
    const RestorePlan p = AgentRegistry::restorePlan(QStringLiteral("claude --resume 'ALT' ") + prompt, ResumeMode::Reported,
                                                     QStringLiteral("REF-1"), QString(), false, false);
    QCOMPARE(p.command, QStringLiteral("claude --resume REF-1 ") + prompt);
    QCOMPARE(p.fallback, QStringLiteral("claude --session-id REF-1 ") + prompt);
    QCOMPARE(AgentRegistry::resumeCommand(QStringLiteral("claude ") + prompt, ResumeMode::Last), QStringLiteral("claude --continue ") + prompt);
    // Steht das Argument schon da, kommt es nicht ein zweites Mal hinein.
    QCOMPARE(AgentRegistry::resumeCommand(QStringLiteral("agy --x --continue"), ResumeMode::Last), QStringLiteral("agy --x --continue"));
    QCOMPARE(AgentRegistry::resumeCommand(QStringLiteral("env A=1 codex -m \"a  b\""), ResumeMode::Last),
             QStringLiteral("env A=1 codex resume --last -m \"a  b\""));
}

// Ältere Fassungen bewahrten `claude --resume "<Kennung>"` als `claude "<Kennung>"` auf.
void TestAgentStartLine::leftOverOfAnOlderVersionGoes() {
    const auto command = [](const char *line, const char *ref = "U-1") {
        return AgentRegistry::restorePlan(QString::fromUtf8(line), ResumeMode::Reported, QString::fromUtf8(ref), QString(), false, false).command;
    };
    QCOMPARE(command("claude \"U-1\""), QStringLiteral("claude --resume U-1"));
    QCOMPARE(command("claude --verbose 'U-1' --model x"), QStringLiteral("claude --resume U-1 --verbose --model x"));
    QCOMPARE(command("claude --model=x \"U-1\""), QStringLiteral("claude --resume U-1 --model=x"));
    // Alles andere kann ein Prompttext oder der Wert eines Schalters sein.
    QCOMPARE(command("claude \"U-1\"", "U-2"), QStringLiteral("claude --resume U-2 \"U-1\""));
    QCOMPARE(command("claude \"U-1 \""), QStringLiteral("claude --resume U-1 \"U-1 \""));
    QCOMPARE(command("claude U-1"), QStringLiteral("claude --resume U-1 U-1"));
    QCOMPARE(command("claude --model x | grep \"U-1\""), QStringLiteral("claude --resume U-1 --model x | grep \"U-1\""));
    QCOMPARE(command("claude -- \"U-1\""), QStringLiteral("claude --resume U-1 -- \"U-1\""));
    QCOMPARE(command("claude --name \"U-1\""), QStringLiteral("claude --resume U-1 --name \"U-1\""));
    QCOMPARE(command("codex \"U-1\""), QStringLiteral("codex \"U-1\""));
    QCOMPARE(AgentRegistry::withoutLeftOverRef(QStringLiteral("claude \"\""), QString()), QStringLiteral("claude \"\""));
}

// Ohne eigene Auswahl-Schalter in der Registry bleibt die Zeile, auch mit Anführungszeichen; der Modus setzt nur ein.
void TestAgentStartLine::agentsWithoutCleaningKeepTheirLine() {
    for (const AgentInfo &a : AgentRegistry::all()) {
        const QString line = a.command + QStringLiteral(" --x \"a  b\"");
        QCOMPARE(AgentRegistry::cleanStartLine(line), line);
        for (const ResumeMode m : {ResumeMode::Last, ResumeMode::Pick, ResumeMode::Reported}) {
            const QString cmd = AgentRegistry::resumeCommand(line, m, QStringLiteral("U-1"));
            QVERIFY2(cmd.endsWith(QStringLiteral(" --x \"a  b\"")), qPrintable(cmd));
        }
        if (!a.sessionValueFlags.isEmpty()) continue;
        const QString chosen = a.command + QStringLiteral(" --resume \"U-1\"");
        QCOMPARE(AgentRegistry::cleanStartLine(chosen), chosen);
        QCOMPARE(AgentRegistry::sessionRefInLine(chosen), QString());
    }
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

// QTMUX-166, Wiederherstellungsbericht: Das Ergebnis je Agent folgt aus dem Plan.
void TestAgentStartLine::restoreOutcomeFollowsThePlan() {
    const QString line = QStringLiteral("claude --model opus");
    const QString ref = QStringLiteral("0f8fad5b-d9cb-469f-a165-70867728950e");
    const QString fresh = QStringLiteral("11111111-2222-4333-8444-555555555555");
    auto out = [&](const QString &l, ResumeMode m, const QString &r, bool transition, bool alone) {
        const RestorePlan p = AgentRegistry::restorePlan(l, m, r, fresh, transition, alone);
        return restoreOutcome(p, l, m, r, transition, alone);
    };
    // Bekannte Kennung: exakt. Nur das gilt als belegt.
    QCOMPARE(out(line, ResumeMode::Reported, ref, false, false), RestoreOutcome::Exact);
    QVERIFY(isExact(RestoreOutcome::Exact));
    // Kennung nicht bekannt: frisch — im einmaligen Übergang mit dem Grund „mehrere“.
    QCOMPARE(out(line, ResumeMode::Reported, {}, false, false), RestoreOutcome::UnknownId);
    QCOMPARE(out(line, ResumeMode::Reported, {}, true, false), RestoreOutcome::UnknownIdSeveral);
    QCOMPARE(out(line, ResumeMode::Reported, {}, true, true), RestoreOutcome::LatestInDirOnce);
    // Eine unbrauchbare Kennung ist keine.
    QCOMPARE(out(line, ResumeMode::Reported, QStringLiteral("a;b"), false, false), RestoreOutcome::UnknownId);
    // Die übrigen Einstellungen.
    QCOMPARE(out(line, ResumeMode::Last, ref, false, false), RestoreOutcome::LatestInDir);
    QCOMPARE(out(line, ResumeMode::Pick, ref, false, false), RestoreOutcome::Picked);
    QCOMPARE(out(line, ResumeMode::None, ref, false, false), RestoreOutcome::FreshBySetting);
    // Kein Agent, und eine Zeile, die die Registry nicht kennt.
    QCOMPARE(out(QString(), ResumeMode::Reported, ref, false, false), RestoreOutcome::NoAgent);
    QCOMPARE(out(QStringLiteral("unbekanntes-werkzeug --x"), ResumeMode::Reported, ref, false, false),
             RestoreOutcome::CannotResume);
    // Nichts außer „exakt“ gilt als exakt.
    for (int v = 0; v <= 9; ++v)
        QCOMPARE(isExact(restoreOutcomeFromInt(v)), v == 1);
    // Gezählt werden Agenten; wer das Fortsetzen abgeschaltet hat, zählt nicht.
    QVERIFY(!countsInReport(RestoreOutcome::NoAgent));
    QVERIFY(!countsInReport(RestoreOutcome::FreshBySetting));
    for (int v : {1, 2, 3, 4, 5, 6, 8, 9}) QVERIFY2(countsInReport(restoreOutcomeFromInt(v)), qPrintable(QString::number(v)));
    // Unbekannte Zahlen (auch aus einer neueren Version) versprechen nichts.
    QCOMPARE(restoreOutcomeFromInt(10), RestoreOutcome::NoAgent);
    QCOMPARE(restoreOutcomeFromInt(-3), RestoreOutcome::NoAgent);
    // Jeder Wert hat einen eigenen Kurznamen.
    QSet<QString> names;
    for (int v = 0; v <= 9; ++v) names << restoreOutcomeName(restoreOutcomeFromInt(v));
    QCOMPARE(names.size(), 10);
}

// Die Vorhersage und der nächste Start dürfen nicht auseinanderlaufen: Beide rechnen mit
// derselben Regel (ohne den einmaligen Übergang).
void TestAgentStartLine::predictionMatchesWhatTheNextStartDoes() {
    const QString ref = QStringLiteral("0f8fad5b-d9cb-469f-a165-70867728950e");
    const QString fresh = QStringLiteral("11111111-2222-4333-8444-555555555555");
    const QStringList lines{QStringLiteral("claude"), QStringLiteral("claude --model opus"),
                            QStringLiteral("codex"), QStringLiteral("aider"), QString(),
                            QStringLiteral("unbekanntes-werkzeug")};
    for (const QString &l : lines)
        for (ResumeMode m : {ResumeMode::None, ResumeMode::Last, ResumeMode::Pick, ResumeMode::Reported})
            for (const QString &r : {QString(), ref}) {
                const RestorePlan p = AgentRegistry::restorePlan(l, m, r, fresh, false, false);
                QVERIFY2(predictRestore(l, m, r) == restoreOutcome(p, l, m, r, false, false),
                         qPrintable(l + QLatin1Char('|') + QString::number(int(m)) + QLatin1Char('|') + r));
            }
    QCOMPARE(predictRestore(QStringLiteral("claude"), ResumeMode::Reported, ref), RestoreOutcome::Exact);
    QCOMPARE(predictRestore(QStringLiteral("claude"), ResumeMode::Reported, {}), RestoreOutcome::UnknownId);
}

// Die Hinweiszeile erscheint nur, wenn etwas anders kam, als vor dem Beenden angezeigt war.
void TestAgentStartLine::noticeOnlyWhenItCameOutDifferently() {
    using O = RestoreOutcome;
    // Exakt zurück: nie eine Überraschung.
    QVERIFY(!isSurprise(O::Exact, true, O::Exact));
    QVERIFY(!isSurprise(O::Exact, false, O::NoAgent));
    // Angezeigt war „exakt“, es kam anders: Überraschung.
    QVERIFY(isSurprise(O::ResumeFailed, true, O::Exact));
    QVERIFY(isSurprise(O::UnknownId, true, O::Exact));
    // Angezeigt war „nicht exakt“, und so kam es: keine.
    QVERIFY(!isSurprise(O::UnknownId, true, O::UnknownId));
    QVERIFY(!isSurprise(O::LatestInDir, true, O::LatestInDir));
    // Der gespeicherte Stand trug keine Vorhersage (ältere Version): Es war nichts angezeigt.
    QVERIFY(isSurprise(O::UnknownIdSeveral, false, O::NoAgent));
    QVERIFY(isSurprise(O::LatestInDirOnce, false, O::NoAgent));
    // Selbst gewählt oder abgeschaltet: nie.
    QVERIFY(!isSurprise(O::Picked, false, O::NoAgent));
    QVERIFY(!isSurprise(O::Picked, true, O::Exact));
    QVERIFY(!isSurprise(O::FreshBySetting, false, O::NoAgent));
    QVERIFY(!isSurprise(O::NoAgent, true, O::Exact));

    RestoreTally t;
    t.add(O::NoAgent, false, O::NoAgent);          // Sitzung ohne Agent: zählt nicht
    t.add(O::FreshBySetting, false, O::NoAgent);   // abgeschaltet: zählt nicht
    t.add(O::Exact, true, O::Exact);
    t.add(O::Exact, true, O::Exact);
    t.add(O::UnknownId, true, O::UnknownId);       // nicht exakt, aber so angezeigt
    QCOMPARE(t.agents, 3);
    QCOMPARE(t.exact, 2);
    QCOMPARE(t.notExact, 1);
    QCOMPARE(t.surprises, 0);
    QVERIFY(!t.showsNotice());
    t.add(O::ResumeFailed, true, O::Exact);
    QCOMPARE(t.agents, 4);
    QCOMPARE(t.notExact, 2);
    QCOMPARE(t.surprises, 1);
    QVERIFY(t.showsNotice());
}

// QTMUX-210: Eine Startzeile kann aus einer fremden Datei stammen. Lauter `$(` ohne Ende kosteten quadratisch Zeit.
void TestAgentStartLine::aLineFullOfOpeningsStaysCheap()
{
    const auto costs = [](int count) {
        const QString line = QStringLiteral("claude ") + QStringLiteral("$(").repeated(count);
        qint64 best = std::numeric_limits<qint64>::max();
        for (int i = 0; i < 3; ++i) {
            QElapsedTimer t;
            t.start();
            AgentRegistry::cleanStartLine(line);
            best = std::min(best, t.nsecsElapsed());
        }
        return best;
    };
    const qint64 few = costs(4000), many = costs(32000);     // achtmal so lang: linear 8, quadratisch 64
    QVERIFY2(many < 25 * few, qPrintable(QStringLiteral("%1 µs, %2 µs").arg(few / 1000).arg(many / 1000)));
    // Ein einzelnes offenes Zeichen ändert nichts an dem, was danach geschlossen dasteht.
    const QString mixed = QStringLiteral("claude --x '`' `a --resume b` $(c --continue)");
    QCOMPARE(AgentRegistry::cleanStartLine(mixed), mixed);
}

QTEST_MAIN(TestAgentStartLine)
// Das Zeichen vor dem Titel eines Agenten. Die Regel kennt die ART des Zeichens, keine
// Liste: Eine Liste kannte nur ✳ und Braille, und das Zeichen ging beim Umbenennen
// verloren, sobald der Agent ◐ zeigte.
void TestAgentStartLine::activityMarkIsRecognisedByKindNotByList() {
    using activitymark::leading;
    QCOMPARE(leading(QStringLiteral("\u2733 Claude Code")), QStringLiteral("\u2733"));      // ✳ Ruhe
    QCOMPARE(leading(QStringLiteral("\u2810 Claude Code")), QStringLiteral("\u2810"));      // Braille
    QCOMPARE(leading(QStringLiteral("\u25D0 Claude Code")), QStringLiteral("\u25D0"));      // ◐
    QCOMPARE(leading(QStringLiteral("\u25D1 plan")), QStringLiteral("\u25D1"));             // ◑
    QCOMPARE(leading(QStringLiteral("\u25D3 plan")), QStringLiteral("\u25D3"));             // ◓
    QCOMPARE(leading(QStringLiteral("\u2733\uFE0F plan")), QStringLiteral("\u2733\uFE0F")); // Emoji-Form
    QCOMPARE(leading(QStringLiteral("\U0001F916 bot")), QStringLiteral("\U0001F916"));      // außerhalb der BMP
    QCOMPARE(leading(QStringLiteral("\u2733")), QStringLiteral("\u2733"));                  // nur das Zeichen
    // Kein Aktivitätszeichen: Buchstaben, Ziffern, ASCII, Satzzeichen, Symbol ohne Abstand.
    QCOMPARE(leading(QString()), QString());
    QCOMPARE(leading(QStringLiteral("Zsh")), QString());
    QCOMPARE(leading(QStringLiteral("~ projekt")), QString());
    QCOMPARE(leading(QStringLiteral("$ make")), QString());
    QCOMPARE(leading(QStringLiteral("* stern")), QString());
    QCOMPARE(leading(QStringLiteral("+ plus")), QString());
    QCOMPARE(leading(QStringLiteral("\u00DCbersicht")), QString());                          // Ü
    QCOMPARE(leading(QStringLiteral("\u2014 Strich")), QString());                           // —
    QCOMPARE(leading(QStringLiteral("\u201EName\u201C")), QString());                       // „Name“
    QCOMPARE(leading(QStringLiteral("\u25D0plan")), QString());                              // ohne Abstand
    QCOMPARE(leading(QString(QChar(0xD83E))), QString());                                    // halbes Paar
}

void TestAgentStartLine::namedWindowKeepsTheActivityMark() {
    using activitymark::withName;
    const QString name = QStringLiteral("Meine Sitzung");
    // Ohne eigenen Namen gilt der Titel der Sitzung.
    QCOMPARE(withName(QString(), QStringLiteral("\u25D0 Claude Code")), QStringLiteral("\u25D0 Claude Code"));
    // Mit Namen: das Zeichen der Sitzung davor, und es folgt dem Zustand.
    QCOMPARE(withName(name, QStringLiteral("\u2733 Claude Code")), QStringLiteral("\u2733 Meine Sitzung"));
    QCOMPARE(withName(name, QStringLiteral("\u25D0 Claude Code")), QStringLiteral("\u25D0 Meine Sitzung"));
    QCOMPARE(withName(name, QStringLiteral("\u25D1 Claude Code")), QStringLiteral("\u25D1 Meine Sitzung"));
    // Sitzung ohne Zeichen (Shell): nur der Name.
    QCOMPARE(withName(name, QStringLiteral("Zsh")), name);
    QCOMPARE(withName(name, QString()), name);
    // Trägt der Name selbst ein Zeichen, wird nicht gedoppelt.
    QCOMPARE(withName(QStringLiteral("\u2733 Fest"), QStringLiteral("\u25D0 Claude Code")), QStringLiteral("\u2733 Fest"));
}

#include "tst_agentstartline.moc"
