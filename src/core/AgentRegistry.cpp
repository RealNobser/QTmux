#include "AgentRegistry.h"

#include <QSet>
#include <algorithm>

namespace qtmux {

bool AgentInfo::matches(const QString &base) const {
    if (base.compare(command, Qt::CaseInsensitive) == 0) return true;
    for (const QString &a : aliases)
        if (base.compare(a, Qt::CaseInsensitive) == 0) return true;
    return false;
}

const QList<AgentInfo> &AgentRegistry::all() {
    // Vorlagen nur eintragen, wenn sie am echten CLI gegengeprüft wurden — ein
    // geratenes Flag lässt den Start scheitern und sieht wie ein QTmux-Fehler aus.
    // Verifiziert an `<agent> --help`: claude, agy, opencode, hermes (2026-07-28/29),
    // codex (2026-07-31, alle drei Wege). Alle übrigen bleiben bewusst leer und
    // starten damit frisch. Einen Picker per Kommandozeile haben nur claude und codex.
    //
    // Designierte Initialisierer (C++20): Ein neues Feld verschiebt damit keine Werte
    // mehr still nach hinten — vorher hätte ein Feld in der Mitte alle 9 Einträge
    // lautlos verdreht.
    static const QList<AgentInfo> kAgents = {
        {.id = QStringLiteral("claude"), .command = QStringLiteral("claude"),
         .displayName = QStringLiteral("Claude Code"),
         .resumeLastArgs = QStringLiteral("--continue"),
         .resumePickArgs = QStringLiteral("--resume"),
         .resumeIdArgs   = QStringLiteral("--resume {id}"),
         // QTMUX-166, an `claude --help` (2.1.353) abgelesen und am laufenden Programm
         // gemessen (2026-12-19): -c/--continue, -r/--resume [wert], --session-id <uuid>,
         // --fork-session. `--from-pr` und `--teleport` wählen ebenfalls eine Sitzung,
         // sind aber nicht gemessen und bleiben darum stehen.
         .sessionFlags      = {QStringLiteral("--continue"), QStringLiteral("-c"),
                               QStringLiteral("--fork-session")},
         .sessionValueFlags = {QStringLiteral("--resume"), QStringLiteral("-r"),
                               QStringLiteral("--session-id")},
         .sessionIdFlags    = {QStringLiteral("--resume"), QStringLiteral("-r"),
                               QStringLiteral("--session-id")},
         .startIdArgs       = QStringLiteral("--session-id {id}"),
         // QTMUX-210, an der Hilfe von 2.1.358 abgelesen (`claude --help` und die der Unterkommandos, 2026-12-26),
         // nicht ausgeführt. `--cloud` nimmt auch eine Beschreibung und beginnt dann neu; `agents` zeigt die
         // Sitzungen im Hintergrund, `respawn` startet sie wieder.
         .conversationWords = {QStringLiteral("--from-pr"), QStringLiteral("--teleport"), QStringLiteral("--cloud"),
                               QStringLiteral("attach"), QStringLiteral("agents"), QStringLiteral("respawn")},
         .plainFlags      = {QStringLiteral("--dangerously-skip-permissions"), QStringLiteral("--strict-mcp-config"),
                             QStringLiteral("--verbose")},
         .plainValueFlags = {QStringLiteral("--model"), QStringLiteral("--permission-mode"), QStringLiteral("--effort"),
                             QStringLiteral("--add-dir"), QStringLiteral("--mcp-config")},
         // QTMUX-139, am lebenden Claude Code abgelesen (2026-10-07): arbeitend steht
         // in der untersten Zeile „⏵⏵ auto mode on (shift+tab to cycle) · esc to
         // interrupt · …", darüber die Spinnerzeile mit laufender Uhr; am Prompt
         // wartend fehlt die Zeichenkette („✻ Cooked for 55s · done 8:35 PM").
         .workingMarkers = {QStringLiteral("esc to interrupt")},
         // QTMUX-167/172: `--model <name>` (an `claude --help` belegt; so starten die Worker
         // der Familie seit 2026-11-16). Ein SessionStart-Hook gibt Zusatzkontext über die
         // Standardausgabe an Claude Code (so dokumentiert, und darum schweigt
         // qtmux-agent-session.sh ohne Brief); gemessen in Tranche 5, Messung A6.
         .modelArgs = QStringLiteral("--model {model}"),
         .startContextFormat = QStringLiteral("{brief}")},

        // Codex fortsetzt über ein UNTERKOMMANDO, nicht über ein Flag: `codex resume`
        // zeigt den Picker, `--last` nimmt die jüngste, ein positionales SESSION_ID die
        // gemeldete. `codex resume` nimmt dieselben Optionen wie der Direktstart an
        // (-m/--model, -p/--profile, -s/--sandbox … am `--help` geprüft), eine bereits
        // getippte Optionsliste bleibt also gültig.
        // 🔑 Codex scrollt seinen Verlauf mit **Shift+Pfeil**, NICHT mit einfachen
        // Cursor-Tasten — obwohl es DECSET 1007 setzt und damit genau die anfordert.
        // Am laufenden Codex 0.146.0 gemessen (2026-08-03, isolierte Instanz): Shift+Up
        // scrollt zeilenweise hoch, 3× Shift+Down führt exakt zurück; ESC[A, ESC O A,
        // PageUp/PageDown und End bewirken **nichts**. Ohne diesen Eintrag wäre die
        // 1007-Auswertung für den Anwender wirkungslos geblieben.
        {.id = QStringLiteral("codex"), .command = QStringLiteral("codex"),
         .displayName = QStringLiteral("Codex"),
         .resumeLastArgs = QStringLiteral("resume --last"),
         .resumePickArgs = QStringLiteral("resume"),
         .resumeIdArgs   = QStringLiteral("resume {id}"),
         // `codex fork` verzweigt ein früheres Gespräch (laut Anleitungen Dritter, nicht gemessen).
         .conversationWords = {QStringLiteral("fork")},
         .scrollUpKeys   = QByteArrayLiteral("\x1b[1;2A"),
         .scrollDownKeys = QByteArrayLiteral("\x1b[1;2B")},

        {.id = QStringLiteral("gemini"), .command = QStringLiteral("gemini"),
         .displayName = QStringLiteral("Gemini")},

        {.id = QStringLiteral("antigravity"), .command = QStringLiteral("agy"),
         .displayName = QStringLiteral("AntiGravity"),
         .resumeLastArgs = QStringLiteral("--continue"),
         .resumeIdArgs   = QStringLiteral("--conversation {id}")},

        {.id = QStringLiteral("aider"), .command = QStringLiteral("aider"),
         .displayName = QStringLiteral("Aider")},

        // ⚠️ NICHT `cursor` (QTMUX-88): das ist der Editor-Starter, wie `code` bei VS Code.
        // Der Agent hieß bei Einführung `cursor-agent`; die Dokumentation installiert
        // inzwischen `agent` (cursor.com/docs/cli/installation, geprüft 2026-07-31) —
        // deshalb beide Namen. `agent` ist zugegeben generisch: nennt jemand ein eigenes
        // Skript so, bekommt dessen Session das Cursor-Etikett. Folgen sind begrenzt
        // (Titel/Icon; die Fortsetzungs-Vorlagen sind leer, es wird also kein Flag
        // untergeschoben) — und ein Streichen kostet ein Wort.
        {.id = QStringLiteral("cursor"), .command = QStringLiteral("cursor-agent"),
         .displayName = QStringLiteral("Cursor"),
         .aliases = {QStringLiteral("agent")}},

        {.id = QStringLiteral("qwen"), .command = QStringLiteral("qwen"),
         .displayName = QStringLiteral("Qwen Coder")},

        {.id = QStringLiteral("opencode"), .command = QStringLiteral("opencode"),
         .displayName = QStringLiteral("OpenCode"),
         .resumeLastArgs = QStringLiteral("--continue"),
         .resumeIdArgs   = QStringLiteral("--session {id}")},

        {.id = QStringLiteral("hermes"), .command = QStringLiteral("hermes"),
         .displayName = QStringLiteral("Hermes"),
         .resumeLastArgs = QStringLiteral("--continue"),
         .resumeIdArgs   = QStringLiteral("--resume {id}")},

        // --- 2026-07-31 ergänzt (QTMUX-88) -------------------------------------
        // Kommandonamen an der jeweiligen Primärquelle geprüft, Fortsetzungs-Vorlagen
        // NICHT (die CLIs sind hier nicht installiert) → bewusst leer.
        {.id = QStringLiteral("copilot"), .command = QStringLiteral("copilot"),
         .displayName = QStringLiteral("Copilot CLI")},

        {.id = QStringLiteral("crush"), .command = QStringLiteral("crush"),
         .displayName = QStringLiteral("Crush")},

        {.id = QStringLiteral("goose"), .command = QStringLiteral("goose"),
         .displayName = QStringLiteral("Goose")},

        // Amp fortsetzt laut Handbuch über `amp threads continue` — als Unterkommando
        // grundsätzlich eintragbar, aber nicht am echten CLI gegengeprüft. Bleibt leer,
        // bis jemand es laufen hat (dasselbe Muster wie codex).
        {.id = QStringLiteral("amp"), .command = QStringLiteral("amp"),
         .displayName = QStringLiteral("Amp")},

        // --- 2026-07-31, zweite Hälfte (QTMUX-88) ------------------------------
        // Jeder Kommandoname am **bin-Feld der npm-Registry** bzw. an der Hersteller-
        // dokumentation belegt — NICHT am Paket- oder Homebrew-Formelnamen. Genau da
        // lag der Fehler der Vorrecherche: `brew install gemini-cli` legt kein Kommando
        // `gemini-cli` an, die Formel macht `bin.install_symlink libexec.glob("bin/*")`
        // und verlinkt damit exakt das npm-`bin` (`gemini`). Fortsetzungs-Vorlagen
        // bleiben durchweg leer — keines dieser CLIs ist hier installiert, und ein
        // ungeprüftes Flag sieht für den Anwender wie ein QTmux-Fehler aus.
        {.id = QStringLiteral("junie"), .command = QStringLiteral("junie"),
         .displayName = QStringLiteral("Junie")},                 // @jetbrains/junie-cli

        {.id = QStringLiteral("grok"), .command = QStringLiteral("grok"),
         .displayName = QStringLiteral("Grok Build")},            // @xai-official/grok

        {.id = QStringLiteral("droid"), .command = QStringLiteral("droid"),
         .displayName = QStringLiteral("Droid")},                 // docs.factory.ai/cli

        // Kilo liefert als einziger tatsächlich ZWEI Kommandonamen aus
        // (npm @kilocode/cli, bin: {"kilo", "kilocode"}) — der einzige belegte Alias
        // dieser Runde, und einer, den die Vorrecherche nicht kannte.
        {.id = QStringLiteral("kilo"), .command = QStringLiteral("kilo"),
         .displayName = QStringLiteral("Kilo CLI"),
         .aliases = {QStringLiteral("kilocode")}},

        // ⚠️ `kiro-cli`, NICHT `kiro` (kiro.dev/docs/cli/installation) — derselbe
        // Fall wie cursor/cursor-agent: Kiro ist die IDE, kiro-cli der Agent.
        {.id = QStringLiteral("kiro"), .command = QStringLiteral("kiro-cli"),
         .displayName = QStringLiteral("Kiro")},

        // ⚠️ `auggie`, NICHT `augment` (npm @augmentcode/auggie, bin: {"auggie"}).
        {.id = QStringLiteral("augment"), .command = QStringLiteral("auggie"),
         .displayName = QStringLiteral("Auggie")},

        {.id = QStringLiteral("openclaw"), .command = QStringLiteral("openclaw"),
         .displayName = QStringLiteral("OpenClaw")},              // npm openclaw

        // ⚠️ `kimi`, NICHT `kimi-code-cli` (github.com/MoonshotAI/kimi-cli) — das
        // Produkt heißt „Kimi Code CLI", das Kommando ist kurz.
        {.id = QStringLiteral("kimi"), .command = QStringLiteral("kimi"),
         .displayName = QStringLiteral("Kimi Code")},

        {.id = QStringLiteral("iflow"), .command = QStringLiteral("iflow"),
         .displayName = QStringLiteral("iFlow CLI")},             // @iflow-ai/iflow-cli
    };
    return kAgents;
}

const AgentInfo *AgentRegistry::detect(const QString &commandLine, int *tokenIndex) {
    const QString trimmed = commandLine.trimmed();
    if (trimmed.isEmpty()) return nullptr;

    const QStringList tokens = trimmed.split(QChar(' '), Qt::SkipEmptyParts);
    for (int i = 0; i < tokens.size(); ++i) {
        const QString &token = tokens.at(i);
        // Umgebungs-Präfixe und Variablenzuweisungen überspringen (env, VAR=val).
        if (token == QLatin1String("env") || token.contains('=')) continue;
        if (token == QLatin1String("sudo") || token == QLatin1String("command")) continue;

        // Nur den Basisnamen ohne Pfad vergleichen (Unix '/' wie Windows '\').
        QString base = token;
        const int slash = qMax(base.lastIndexOf(QLatin1Char('/')),
                               base.lastIndexOf(QLatin1Char('\\')));
        if (slash >= 0) base = base.mid(slash + 1);
        // Auf Windows endet das Programm oft auf .exe/.cmd/.bat — abschneiden.
        for (const QString &suffix : {QStringLiteral(".exe"), QStringLiteral(".cmd"),
                                      QStringLiteral(".bat")}) {
            if (base.endsWith(suffix, Qt::CaseInsensitive)) {
                base.chop(suffix.size());
                break;
            }
        }

        for (const AgentInfo &a : all()) {
            if (a.matches(base)) {
                if (tokenIndex) *tokenIndex = i;
                return &a;
            }
        }
        // Erster echter Kommando-Token, der kein Präfix ist → kein Agent.
        return nullptr;
    }
    return nullptr;
}

/// Vorlage des Modus, oder leer.
static QString templateFor(const AgentInfo &a, ResumeMode mode) {
    switch (mode) {
    case ResumeMode::Last:     return a.resumeLastArgs;
    case ResumeMode::Pick:     return a.resumePickArgs;
    case ResumeMode::Reported: return a.resumeIdArgs;
    case ResumeMode::None:     break;
    }
    return {};
}

bool AgentRegistry::supportsResumeMode(const AgentInfo &a, ResumeMode mode) {
    return !templateFor(a, mode).trimmed().isEmpty();
}

QByteArray AgentRegistry::scrollKeysFor(const QString &agentId, bool up) {
    if (agentId.isEmpty()) return {};
    for (const AgentInfo &a : all())
        if (a.id == agentId) return up ? a.scrollUpKeys : a.scrollDownKeys;
    return {};
}

QStringList AgentRegistry::workingMarkersFor(const QString &agentId) {
    if (agentId.isEmpty()) return {};
    for (const AgentInfo &a : all())
        if (a.id == agentId) return a.workingMarkers;
    return {};
}

const AgentInfo *AgentRegistry::byId(const QString &agentId) {
    if (agentId.isEmpty()) return nullptr;
    for (const AgentInfo &a : all())
        if (a.id == agentId) return &a;
    return nullptr;
}

QString AgentRegistry::modelArgsFor(const QString &agentId, const QString &model) {
    const AgentInfo *a = byId(agentId);
    if (!a || a->modelArgs.isEmpty() || !a->modelArgs.contains(QLatin1String("{model}"))) return {};
    if (model.isEmpty() || !isSafeModelName(model)) return {};
    QString out = a->modelArgs;
    return out.replace(QLatin1String("{model}"), shellWord(model));
}

QString AgentRegistry::shellWord(const QString &word) {
    bool plain = !word.isEmpty() && word.front() != QLatin1Char('=');
    for (const QChar c : word) {
        const ushort u = c.unicode();
        const bool alnum = (u >= '0' && u <= '9') || (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z');
        if (!alnum && !QLatin1String("._:/-=+").contains(c)) { plain = false; break; }
    }
    return plain ? word : QLatin1Char('"') + word + QLatin1Char('"');
}

QString AgentRegistry::startContextFor(const QString &agentId, const QString &brief) {
    const AgentInfo *a = byId(agentId);
    if (!a || brief.isEmpty() || !a->startContextFormat.contains(QLatin1String("{brief}"))) return {};
    QString out = a->startContextFormat;
    return out.replace(QLatin1String("{brief}"), brief);
}

namespace {

// Ein Wort der Startzeile, wie die Shell es weitergibt. An dieser EINEN Zerlegung hängen `cleanStartLine`,
// `sessionRefInLine` und `conversationInLine` (QTMUX-224).
struct LineWord {
    enum class Kind { Word, Redirect, End };   // Umleitung samt Ziel · hier endet das Kommando: | ; & Zeilenumbruch
    QString raw;           // wie geschrieben, samt Anführungszeichen
    QString text;          // was beim Programm ankommt
    Kind kind = Kind::Word;
    bool open = false;     // das Anführungszeichen wird nicht geschlossen; das Wort reicht bis zum Zeilenende
    bool glued = false;    // ohne Leerraum an das vorige geschrieben
};

// `$(…)`, `<(…)`, `>(…)` oder `` `…` `` ab `at`: Stelle des letzten Zeichens, -1 ohne Ende. Was darin steht, sind Wörter
// eines anderen Kommandos.
qsizetype substitutionEnd(const QString &s, qsizetype at) {
    if (s.at(at) == QLatin1Char('`')) return s.indexOf(QLatin1Char('`'), at + 1);
    if (!QLatin1String("$<>").contains(s.at(at)) || at + 1 >= s.size() || s.at(at + 1) != QLatin1Char('(')) return -1;
    int depth = 0;
    QChar open;
    for (qsizetype i = at + 1; i < s.size(); ++i) {
        const QChar ch = s.at(i);
        if (ch == QLatin1Char('\\') && open != QLatin1Char('\'')) ++i;
        else if (!open.isNull()) { if (ch == open) open = QChar(); }
        else if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) open = ch;
        else if (ch == QLatin1Char('(')) ++depth;
        else if (ch == QLatin1Char(')') && --depth == 0) return i;
    }
    return -1;
}

QList<LineWord> splitWords(const QString &s, bool escapes) {
    using Kind = LineWord::Kind;
    QList<LineWord> out;
    LineWord w;
    QChar open;
    bool glued = false;
    bool target = false;   // das nächste Wort ist das Ziel einer Umleitung
    // Jede Suche nach einem fehlenden Ende läuft bis zum Schluss der Zeile. Nach so vielen vergeblichen sucht niemand mehr:
    // Die Zeile kann aus einer fremden Datei stammen, und lauter `$(` kosteten sonst quadratisch Zeit.
    int fruitless = 0;
    constexpr int kMostFruitless = 16;
    const auto flush = [&] {
        if (w.raw.isEmpty()) return;
        w.glued = glued;
        if (target && w.kind == Kind::Word) w.kind = Kind::Redirect;
        target = false;
        out << w;
        w = {};
        glued = true;
    };
    for (qsizetype i = 0; i < s.size(); ++i) {
        const QChar ch = s.at(i);
        const QChar next = i + 1 < s.size() ? s.at(i + 1) : QChar();
        const bool opens = ch == QLatin1Char('`') || (next == QLatin1Char('(') && QLatin1String("$<>").contains(ch));
        if (opens && fruitless < kMostFruitless && (open.isNull() || (open == QLatin1Char('"') && (ch == QLatin1Char('$') || ch == QLatin1Char('`'))))) {
            const qsizetype end = substitutionEnd(s, i);
            if (end < 0) ++fruitless;
            if (end >= 0) {
                w.raw += s.mid(i, end - i + 1);
                w.text += s.mid(i, end - i + 1);
                i = end;
                continue;
            }
        }
        if (open.isNull()) {
            // Ein maskierter Operator gehört zum Wort (`a\&b`), nach `\\` ist er wieder einer. `\ ` bleibt eine Grenze: So
            // endet auch ein Windows-Pfad. Steht hinter dem ohne Leerzeichen ein einzelner Operator (`C:\x\| more`),
            // gilt die Lesart der Unix-Shells, also kein Ende; cmd und PowerShell enden dort.
            if (ch == QLatin1Char('\\') && !next.isNull() && QLatin1String("|;&<>\\").contains(next)) {
                w.raw += ch;
                w.raw += next;
                if (next == QLatin1Char('\\')) w.text += ch;   // `\\server` bleibt, wie es dasteht
                w.text += next;
                ++i;
                continue;
            }
            if (ch == QLatin1Char(' ') || ch == QLatin1Char('\t')) {
                flush();
                glued = false;
                continue;
            }
            const bool both = ch == QLatin1Char('&') && next == QLatin1Char('>');   // `&>`
            if (both || ch == QLatin1Char('<') || ch == QLatin1Char('>')) {
                // Eine Zahl direkt davor gehört dazu (`2>`), sonst endet das Wort hier.
                if (both || !std::all_of(w.raw.cbegin(), w.raw.cend(), [](QChar c) { return c >= QLatin1Char('0') && c <= QLatin1Char('9'); }))
                    flush();
                w.raw += ch;
                while (i + 1 < s.size() && QLatin1String("&|").contains(s.at(i + 1))) w.raw += s.at(++i);   // `>&`, `>|`
                w.kind = Kind::Redirect;
                flush();
                target = true;
                continue;
            }
            if (QLatin1String("|;&\n\r").contains(ch)) {
                flush();
                w.raw = w.text = ch;
                w.kind = Kind::End;
                flush();
                continue;
            }
        }
        w.raw += ch;
        if (open.isNull()) {
            if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) { open = ch; continue; }
        } else if (ch == open) {
            open = QChar();
            continue;
        } else if (escapes && open == QLatin1Char('"') && ch == QLatin1Char('\\')
                   && (next == QLatin1Char('"') || next == QLatin1Char('\\'))) {
            w.raw += next;
            w.text += next;
            ++i;
            continue;
        }
        w.text += ch;
    }
    w.open = !open.isNull();
    flush();
    return out;
}

// Ende des Kommando-Tokens (`detect` zählt an Leerzeichen).
qsizetype commandEnd(const QString &line, int cmdIdx) {
    qsizetype at = 0;
    for (int i = 0;; ++i) {
        while (at < line.size() && line.at(at) == QLatin1Char(' ')) ++at;
        while (at < line.size() && line.at(at) != QLatin1Char(' ')) ++at;
        if (i == cmdIdx || at >= line.size()) return at;
    }
}

// Was hinter dem Kommando steht, und welche Wörter davon der Agent als Schalter liest. Diese Grenze gilt überall: beim
// Bereinigen, beim Einsetzen und bei der Frage, ob die Zeile ein Gespräch wählt.
struct AgentArgs {
    QString head;            // bis einschließlich Kommando
    QList<LineWord> all;
    QList<int> own;          // Stellen in `all`: ohne Umleitungen, bis `--` oder bis das Kommando endet
    const LineWord &at(qsizetype i) const { return all.at(own.at(i)); }
    qsizetype size() const { return own.size(); }

    AgentArgs(const QString &line, int cmdIdx) {
        const qsizetype end = commandEnd(line, cmdIdx);
        head = line.left(end);
        // `\"` in Anführungszeichen gilt als Zeichen; geht die Zeile so nicht auf, ist es das Ende eines
        // Windows-Pfads ("C:\x\").
        all = splitWords(line.mid(end), true);
        if (!all.isEmpty() && all.last().open)
            if (const QList<LineWord> plain = splitWords(line.mid(end), false); !plain.last().open) all = plain;
        for (int i = 0; i < all.size(); ++i) {
            const LineWord &w = all.at(i);
            if (w.kind == LineWord::Kind::End || w.raw == QLatin1String("--")) break;
            if (w.kind == LineWord::Kind::Word) own << i;
        }
    }
    // Die Zeile ohne die Wörter aus `gone` (Stellen in `own`). Alle anderen bleiben Zeichen für Zeichen.
    QString without(const QSet<int> &gone) const {
        QString out = head.split(QChar(' '), Qt::SkipEmptyParts).join(QChar(' '));
        bool cut = true;
        for (int i = 0; i < all.size(); ++i) {
            const qsizetype k = own.indexOf(i);
            if (k >= 0 && gone.contains(int(k))) { cut = true; continue; }
            if (cut || !all.at(i).glued) out += QLatin1Char(' ');
            out += all.at(i).raw;
            cut = false;
        }
        return out;
    }
};

struct Selection {
    QStringList flags;      // ohne Wert
    QStringList withValue;  // das nächste Wort, „flag=wert“ oder verklebt
    QStringList withRef;    // davon: der Wert ist die Kennung
};

struct SelectionHit {
    bool found = false;
    int last = 0;      // letztes Wort, das dazugehört
    QString rest;      // was vom Wort bleibt (`-cd` → `-d`)
    QString ref;       // Wert eines Schalters aus `withRef`, ungeprüft
};

// Wählt das Wort `i` ein Gespräch? `raw`: Der Schalter muss ohne Anführungszeichen dastehen, und ein offenes
// Anführungszeichen ist kein Treffer. So wird bereinigt; für einen Hinweis zählt das Wort selbst.
SelectionHit selectionAt(const Selection &sel, const AgentArgs &args, int i, bool raw) {
    const LineWord &w = args.at(i);
    const QString &t = raw ? w.raw : w.text;
    SelectionHit hit;
    hit.last = i;
    if (raw && w.open) return hit;

    const auto takeValue = [&](const QString &flag, qsizetype glued) {   // glued: ab hier steht der Wert im Wort, sonst -1
        QString value;
        if (glued >= 0) {
            value = w.text.mid(glued);
        } else if (i + 1 < args.size() && !args.at(i + 1).text.startsWith(QLatin1Char('-'))) {
            if (raw && args.at(i + 1).open) { hit.found = false; return; }
            value = args.at(i + 1).text;
            hit.last = i + 1;
        }
        // `\ ` außerhalb von Anführungszeichen: Der Wert geht im nächsten Wort weiter.
        if (glued >= 0 || hit.last > i)
            while (args.at(hit.last).raw.endsWith(QLatin1Char('\\')) && hit.last + 1 < args.size()) ++hit.last;
        hit.found = true;
        if (sel.withRef.contains(flag)) hit.ref = value;
    };

    if (sel.flags.contains(t)) {
        hit.found = true;
        return hit;
    }
    for (const QString &f : sel.withValue) {
        if (t == f) { takeValue(f, -1); return hit; }
        if (f.startsWith(QLatin1Char('-')) && t.startsWith(f + QLatin1Char('='))) { takeValue(f, f.size() + 1); return hit; }
    }
    // Kurzschalter verklebt: mit dem Wert (`-r<Kennung>`) oder miteinander (`-cd`, `-cr<Kennung>`).
    if (t.size() < 3 || t.at(0) != QLatin1Char('-') || t.at(1) == QLatin1Char('-')) return hit;
    for (qsizetype at = 1; at < t.size(); ++at) {
        const QString flag = QLatin1Char('-') + t.mid(at, 1);
        if (sel.flags.contains(flag)) { hit.found = true; continue; }
        if (sel.withValue.contains(flag)) { takeValue(flag, at + 1 < t.size() ? at + 1 : -1); return hit; }
        // Ein einzelner fremder Buchstabe am Ende ist ein eigener Schalter. Mehr ist nicht eindeutig.
        if (hit.found && at + 1 == t.size() && t.at(at).isLetter()) hit.rest = flag;
        else if (raw) hit.found = false;
        break;
    }
    return hit;
}

// Die Zeile ohne die Auswahl-Argumente des Agenten. `firstRef` (optional) bekommt den ersten Wert eines
// `sessionIdFlags`-Arguments.
QString withoutSessionArgs(const AgentInfo &a, const QString &line, int cmdIdx, QString *firstRef = nullptr) {
    const Selection sel{a.sessionFlags, a.sessionValueFlags, a.sessionIdFlags};
    AgentArgs args(line, cmdIdx);
    QSet<int> gone;
    for (int i = 0; i < args.size(); ++i) {
        const SelectionHit hit = selectionAt(sel, args, i, true);
        if (!hit.found) continue;
        if (firstRef && firstRef->isEmpty()) *firstRef = hit.ref;
        if (hit.rest.isEmpty()) gone << i;
        else args.all[args.own.at(i)].raw = hit.rest;
        while (i < hit.last) gone << ++i;
    }
    return args.without(gone);
}

// Fügt Argumente hinter dem Kommando ein; der Rest der Zeile bleibt, wie er ist.
QString withArgs(const QString &line, int cmdIdx, const QString &args) {
    const qsizetype at = commandEnd(line, cmdIdx);
    return line.left(at) + QLatin1Char(' ') + args + line.mid(at);
}

bool hasCleaning(const AgentInfo &a) {
    return !a.sessionFlags.isEmpty() || !a.sessionValueFlags.isEmpty();
}

} // namespace

QString AgentRegistry::cleanStartLine(const QString &commandLine) {
    int idx = -1;
    const AgentInfo *a = detect(commandLine, &idx);
    if (!a || idx < 0 || !hasCleaning(*a)) return commandLine;
    return withoutSessionArgs(*a, commandLine.trimmed(), idx);
}

namespace {
bool onlyAllowed(const QString &s, QLatin1String extra) {
    if (s.isEmpty() || s.size() > 128) return false;
    for (const QChar c : s) {
        const ushort u = c.unicode();
        const bool alnum = (u >= '0' && u <= '9') || (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z');
        if (!alnum && !extra.contains(c)) return false;
    }
    return true;
}
} // namespace

bool AgentRegistry::isSafeSessionRef(const QString &ref) {
    return onlyAllowed(ref, QLatin1String("._:-"));
}

bool AgentRegistry::isSafeModelName(const QString &model) {
    return onlyAllowed(model, QLatin1String("._:-/@[]"));
}

LineConversation AgentRegistry::conversationInLine(const QString &commandLine) {
    using Kind = LineConversation::Kind;
    int idx = -1;
    const AgentInfo *a = detect(commandLine, &idx);
    if (!a || idx < 0) return {};

    const AgentArgs args(commandLine.trimmed(), idx);
    Selection sel{a->sessionFlags, a->sessionValueFlags + a->conversationWords, a->sessionIdFlags};
    for (const QString &t : {a->resumeLastArgs, a->resumePickArgs, a->resumeIdArgs})
        if (const QString first = t.section(QChar(' '), 0, 0); !first.isEmpty() && !sel.flags.contains(first)) sel.withValue << first;
    if (!a->resumeIdArgs.isEmpty()) sel.withRef << a->resumeIdArgs.section(QChar(' '), 0, 0);

    bool chosen = false;
    for (int i = 0; i < args.size(); ++i) {
        const SelectionHit hit = selectionAt(sel, args, i, false);
        if (hit.found && !hit.ref.startsWith(QLatin1Char('-')) && isSafeSessionRef(hit.ref)) return {Kind::Chosen, hit.ref};
        chosen = chosen || hit.found;
    }
    if (chosen) return {Kind::Chosen, {}};

    // Neu beginnt er sicher nur, wenn jedes Wort bekannt ist. Vor dem Kommando steht dann nichts (`env`, `sudo`), und
    // dahinter weder eine Umleitung noch ein zweites Kommando.
    if (idx > 0 || args.size() != args.all.size()) return {};
    const auto plainValue = [](const QString &v) {
        if (v.isEmpty() || v.startsWith(QLatin1Char('-'))) return false;
        for (const QChar ch : v)            // nichts, woraus die Shell etwas anderes machte
            if (!ch.isLetterOrNumber() && !QLatin1String(" ._:/\\=@+,~-[]").contains(ch)) return false;
        return true;
    };
    for (int i = 0; i < args.size(); ++i) {
        if (args.at(i).open) return {};
        const QString &word = args.at(i).text;
        if (a->plainFlags.contains(word)) continue;
        const QString flag = word.section(QLatin1Char('='), 0, 0);
        if (!a->plainValueFlags.contains(flag)) return {};
        const bool attached = flag.size() < word.size();
        if (!attached && ++i >= args.size()) return {};
        if (args.at(i).open || !plainValue(attached ? word.mid(flag.size() + 1) : args.at(i).text)) return {};
    }
    return {Kind::None, {}};
}

QString AgentRegistry::sessionRefInLine(const QString &commandLine) {
    int idx = -1;
    const AgentInfo *a = detect(commandLine, &idx);
    if (!a || idx < 0 || a->sessionIdFlags.isEmpty()) return {};
    QString ref;
    withoutSessionArgs(*a, commandLine.trimmed(), idx, &ref);
    return isSafeSessionRef(ref) ? ref : QString();
}

QString AgentRegistry::withoutLeftOverRef(const QString &commandLine, const QString &ref) {
    int idx = -1;
    const AgentInfo *a = detect(commandLine, &idx);
    if (!a || idx < 0 || a->sessionIdFlags.isEmpty() || !isSafeSessionRef(ref)) return commandLine;
    const AgentArgs args(commandLine.trimmed(), idx);
    QSet<int> gone;
    QString before;
    for (int i = 0; i < args.size(); ++i) {
        const QString &raw = args.at(i).raw;
        const bool quoted = raw == QLatin1Char('"') + ref + QLatin1Char('"') || raw == QLatin1Char('\'') + ref + QLatin1Char('\'');
        // Hinter einem Schalter, der einen Wert haben könnte, ist es dessen Wert.
        const bool value = before.startsWith(QLatin1Char('-')) && !before.contains(QLatin1Char('=')) && !a->plainFlags.contains(before);
        if (quoted && !value) gone << i;
        before = raw;
    }
    return gone.isEmpty() ? commandLine : args.without(gone);
}

bool AgentRegistry::supportsStartId(const QString &commandLine) {
    const AgentInfo *a = detect(commandLine);
    return a && a->startIdArgs.contains(QLatin1String("{id}"));
}

RestorePlan AgentRegistry::restorePlan(const QString &storedLine, ResumeMode mode,
                                       const QString &rawRef, const QString &newRef,
                                       bool transition, bool aloneInDir) {
    RestorePlan p;
    const QString clean = withoutLeftOverRef(cleanStartLine(storedLine.trimmed()), rawRef.trimmed());
    if (clean.isEmpty() || !detect(clean)) return p;
    const QString ref = isSafeSessionRef(rawRef.trimmed()) ? rawRef.trimmed() : QString();
    const bool canGiveId = supportsStartId(clean) && isSafeSessionRef(newRef);
    // Hat die Vorlage des Modus etwas eingefügt? Sonst kann der Agent den Modus nicht.
    auto resumed = [&](ResumeMode m, const QString &r) {
        const QString cmd = resumeCommand(clean, m, r);
        return cmd != clean ? cmd : QString();
    };
    auto fresh = [&] { p.kind = RestoreKind::Fresh; p.command = clean; };
    auto freshWithId = [&] {
        p.kind = RestoreKind::FreshWithId;
        p.command = startCommandWithId(clean, newRef);
        p.ref = newRef;
    };

    switch (mode) {
    case ResumeMode::None:
        fresh();
        break;
    case ResumeMode::Last:
        if (const QString cmd = resumed(ResumeMode::Last, {}); !cmd.isEmpty()) {
            p.kind = RestoreKind::ContinueLast;
            p.command = cmd;
            p.fallback = clean;   // dieser Modus führt keine Kennungen
        } else fresh();
        break;
    case ResumeMode::Pick:
        if (const QString cmd = resumed(ResumeMode::Pick, {}); !cmd.isEmpty()) {
            p.kind = RestoreKind::Pick;
            p.command = cmd;
        } else fresh();
        break;
    case ResumeMode::Reported:
        if (!ref.isEmpty()) {
            if (const QString cmd = resumed(ResumeMode::Reported, ref); !cmd.isEmpty()) {
                p.kind = RestoreKind::ResumeRef;
                p.command = cmd;
                p.ref = ref;
                // Dieselbe Kennung wieder: Zu ihr gibt es dann kein Gespräch, sie ist frei.
                const bool reuse = supportsStartId(clean);
                p.fallback = reuse ? startCommandWithId(clean, ref) : clean;
                p.fallbackRef = reuse ? ref : QString();
            } else fresh();   // der Agent kann nicht gezielt fortsetzen
            break;
        }
        if (transition && aloneInDir) {
            if (const QString cmd = resumed(ResumeMode::Last, {}); !cmd.isEmpty()) {
                p.kind = RestoreKind::ContinueLast;
                p.command = cmd;
                p.fallback = canGiveId ? startCommandWithId(clean, newRef) : clean;
                p.fallbackRef = canGiveId ? newRef : QString();
                break;
            }
        }
        if (canGiveId) freshWithId();
        else fresh();
        break;
    }
    return p;
}

int AgentRegistry::migratedResumeMode(int storedMode, bool alreadyMigrated, bool *transition) {
    const bool change = !alreadyMigrated && storedMode == static_cast<int>(ResumeMode::Last);
    if (transition) *transition = change;
    return change ? static_cast<int>(ResumeMode::Reported) : storedMode;
}

QString AgentRegistry::startCommandWithId(const QString &commandLine,
                                          const QString &sessionRef) {
    const QString clean = cleanStartLine(commandLine);
    int idx = -1;
    const AgentInfo *a = detect(clean, &idx);
    const QString ref = sessionRef.trimmed();
    if (!a || idx < 0 || !isSafeSessionRef(ref) || !a->startIdArgs.contains(QLatin1String("{id}")))
        return clean;
    QString tmpl = a->startIdArgs.trimmed();
    tmpl.replace(QLatin1String("{id}"), ref);
    return withArgs(clean.trimmed(), idx, tmpl);
}

QString AgentRegistry::resumeCommand(const QString &rawLine, ResumeMode mode,
                                     const QString &sessionRef) {
    // Erst bereinigen, in JEDEM Modus: eine getippte Auswahl der Unterhaltung weicht
    // der des Modus. Agenten ohne belegte Bereinigung behalten ihre Zeile wie bisher.
    const QString commandLine = cleanStartLine(rawLine);
    if (mode == ResumeMode::None) return commandLine;
    int idx = -1;
    const AgentInfo *a = detect(commandLine, &idx);
    if (!a || idx < 0) return commandLine;

    QString tmpl = templateFor(*a, mode).trimmed();
    if (tmpl.isEmpty()) return commandLine;   // Agent kann diesen Weg nicht

    if (tmpl.contains(QLatin1String("{id}"))) {
        // Ohne Referenz NICHT auf einen anderen Weg ausweichen — lieber frisch
        // starten als stillschweigend eine fremde Unterhaltung aufmachen.
        // Dasselbe gilt für eine Kennung, die nicht in eine Startzeile darf.
        const QString ref = sessionRef.trimmed();
        if (!isSafeSessionRef(ref)) return commandLine;
        tmpl.replace(QLatin1String("{id}"), ref);
    }

    const QString line = commandLine.trimmed();
    const AgentArgs args(line, idx);
    const QStringList add = tmpl.split(QChar(' '), Qt::SkipEmptyParts);
    if (add.isEmpty()) return commandLine;
    // Idempotenz: steht das Argument schon da, nicht noch einmal einfügen — sonst
    // sammelt sich über mehrere Neustarts `--continue --continue …` an. Ein Prompttext, der es enthält,
    // zählt nicht, ebenso wenig der Schalter eines anderen Programms (`claude && git rebase --continue`).
    for (int i = 0; i < args.size(); ++i)
        if (args.at(i).raw == add.first()) return commandLine;

    // Ist die Vorlage ein UNTERKOMMANDO (erstes Zeichen kein '-', z. B. codex' `resume
    // --last`), darf die Zeile nicht schon ein eigenes Unterkommando tragen: aus
    // `codex exec "…"` würde sonst `codex resume --last exec "…"` — eine kaputte Zeile.
    // Bei Flag-Vorlagen (`--continue`) ist das Einfügen dagegen immer gültig, deshalb
    // hängt die Prüfung an der Form der Vorlage, nicht am Agenten.
    if (!add.first().startsWith(QLatin1Char('-')) && args.size() > 0
        && !args.at(0).raw.startsWith(QLatin1Char('-')))
        return commandLine;

    return withArgs(line, idx, tmpl);
}

} // namespace qtmux
