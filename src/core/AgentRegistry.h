#pragma once

#include <QString>
#include <QStringList>
#include <QList>

namespace qtmux {

/// Metadaten zu einem bekannten KI-Agenten-CLI.
struct AgentInfo {
    QString id;          // stabiler Schlüssel (z. B. "antigravity") — QML mappt darauf Icon/Farbe
    QString command;     // AKTUELLER Kommandoname (z. B. "agy")
    QString displayName; // Anzeigename in der Sidebar (z. B. "AntiGravity")

    /// Weitere Kommandonamen desselben Agenten (QTMUX-88): frühere Namen nach einer
    /// Umbenennung, Wrapper-Skripte. Nur **belegte** Namen eintragen — ein geratener
    /// Alias erkennt entweder nie etwas oder, schlimmer, ein fremdes Programm.
    QStringList aliases;

    // --- Fortsetzen einer Unterhaltung (QTMUX-85/98) ------------------------
    // Je Weg eine Argument-Vorlage. LEER heißt immer: dieser Agent kann das nicht
    // bzw. es ist nicht am `--help` verifiziert — dann startet er frisch, statt an
    // einem geratenen Flag zu scheitern. Nur EINE der drei wird verwendet, je nach
    // eingestelltem Modus.
    QString resumeLastArgs;  // jüngste Unterhaltung im Verzeichnis (z. B. "--continue")
    QString resumePickArgs;  // interaktive Auswahl beim Start (z. B. "--resume" ohne Wert)
    QString resumeIdArgs;    // gezielt per ID; MUSS den Platzhalter {id} enthalten

    // --- Bereinigte Startzeile und vorgegebene Kennung (QTMUX-166) -----------
    // Argumente, die NUR auswählen, WELCHE Unterhaltung geöffnet wird. Sie gehören nicht
    // zur „Art, wie dieser Agent gestartet wird“ und werden aus der aufbewahrten
    // Startzeile entfernt — sonst trifft beim Wiederherstellen die Vorlage des Modus auf
    // die getippte Auswahl (gemessen 2026-12-19: `claude --continue --resume`, und
    // `--continue --session-id <uuid>` beendet Claude Code mit einem Fehler).
    // LEER heißt: nicht belegt, die Zeile bleibt wie getippt.
    QStringList sessionFlags;       // ohne Wert (z. B. "--continue", "-c")
    QStringList sessionValueFlags;  // mit Wert als nächstem Token oder als "flag=wert"
    // Welche der `sessionValueFlags` tragen die Kennung der Unterhaltung selbst? Aus
    // ihnen liest QTmux die Kennung schon beim Start ab (z. B. "--session-id").
    QStringList sessionIdFlags;
    // Frischer Start mit einer von QTmux VORGEGEBENEN Kennung; MUSS {id} enthalten.
    // Nur eintragen, wenn der Agent die Form der Kennung (bei Claude Code eine UUID)
    // annimmt und sie danach wirklich trägt (gemessen 2026-12-19, Hook und Dateiname).
    QString startIdArgs;
    // Nur zum ERKENNEN, ob eine Startzeile ein früheres Gespräch öffnet (`conversationInLine`), nie zum
    // Einfügen oder Bereinigen. `conversationWords`: weitere Wörter dafür, Schalter wie Unterkommandos; die
    // Vorlagen und die Auswahl-Argumente oben zählen ohnehin. `plainFlags` und `plainValueFlags` (mit Wert):
    // Schalter, die mit der Wahl des Gesprächs nichts zu tun haben, an der Hilfe des Programms abgelesen.
    // Was in keiner Liste steht, gilt als „nicht bekannt“, auch ein Schalter einer späteren Fassung.
    QStringList conversationWords;
    QStringList plainFlags;
    QStringList plainValueFlags;

    // --- Mausrad in der Vollbild-Oberfläche des Agenten ---------------------
    // Tastenfolge, mit der DIESER Agent seinen eigenen Verlauf scrollt. LEER heißt:
    // die xterm-üblichen Cursor-Tasten (ESC[A/ESC[B) verwenden, so wie DECSET 1007 es
    // vorsieht. Einen Eintrag bekommt nur, wer nachweislich etwas anderes braucht —
    // ein geratenes Kürzel landet mitten in der Oberfläche des Agenten.
    QByteArray scrollUpKeys;
    QByteArray scrollDownKeys;

    // --- Stillstand-Erkennung (QTMUX-139) ------------------------------------
    // Wörtliche Teilzeichenketten, die in den UNTERSTEN Bildschirmzeilen stehen, solange
    // der Agent arbeitet (und nur dann) — Regel in core/StallDetector.h. LEER heißt:
    // nicht belegt → für diesen Agenten gibt es keine Stillstand-Meldung. Nur am
    // laufenden Agenten abgelesene Werte eintragen: ein Merkmal, das auch am wartenden
    // Prompt steht, meldete jeden Agenten in der Mittagspause als „hängt".
    QStringList workingMarkers;

    // --- Modell und Rollenbrief (QTMUX-167/172, Stufe 2, Tranche 5) ----------
    // Wie dieser Agent beim Start sein Modell bekommt; MUSS {model} enthalten. LEER heißt:
    // nicht belegt, ein Rollensatz kann das Modell dann nicht vorgeben (der Plan sagt es).
    QString modelArgs;
    // Wie der Agent beim Beginn eines Gesprächs Zusatzkontext von einem Hook annimmt; MUSS
    // {brief} enthalten und beschreibt, was der Hook auf die Standardausgabe schreibt.
    // LEER heißt: kann der Agent nicht (oder nicht gemessen) — dann liefert QTmux auf diesem
    // Weg keinen Rollenbrief.
    QString startContextFormat;

    /// Passt ein Kommando-Basisname (ohne Pfad und ohne .exe/.cmd/.bat) auf diesen
    /// Agenten? Vergleicht `command` UND alle `aliases`, Groß-/Kleinschreibung egal.
    bool matches(const QString &base) const;
};

/// Fortsetzungs-Weg beim Wiederherstellen (QTMUX-98). Die Werte sind persistiert
/// (`window/resumeAgentMode`) — Reihenfolge daher nicht ändern, nur anhängen.
enum class ResumeMode {
    None = 0,    // gar nicht fortsetzen (Vorgabe)
    Last = 1,    // jüngste Unterhaltung im Arbeitsverzeichnis — ⚠️ bei mehreren
                 // Agenten im selben Ordner bekommen alle dieselbe
    Pick = 2,    // Auswahl beim Start; nichts wird geraten, kostet einen Klick je Pane
    Reported = 3 // exakt die vom Agenten gemeldete Sitzung (set_agent_session)
};

/// Was beim Wiederherstellen eines Agenten geschieht (QTMUX-166). Die Werte gehen als
/// Zahl an die Oberfläche — nur anhängen.
enum class RestoreKind {
    NoAgent = 0,      // die Zeile startet keinen bekannten Agenten
    Fresh = 1,        // frischer Start, die Unterhaltung ist danach nicht bekannt
    FreshWithId = 2,  // frischer Start mit einer von QTmux vorgegebenen Kennung
    ResumeRef = 3,    // genau die Unterhaltung mit der bekannten Kennung
    ContinueLast = 4, // die jüngste Unterhaltung im Verzeichnis
    Pick = 5          // der Agent zeigt seine Auswahl
};

/// Der Plan für EINEN Agenten: was abgesetzt wird, welche Kennung danach am Pane gilt
/// und womit es EINMAL frisch weitergeht, wenn das Fortsetzen scheitert.
struct RestorePlan {
    RestoreKind kind = RestoreKind::NoAgent;
    QString command;      // die abzusetzende Zeile
    QString ref;          // Kennung der Unterhaltung danach (leer = nicht bekannt)
    QString fallback;     // Zeile des einen frischen Versuchs; leer = es gibt keinen
    QString fallbackRef;  // Kennung, die nach dem frischen Versuch gilt
    /// Wurde eine frühere Unterhaltung angefordert (im Unterschied zum frischen Start)?
    bool resuming() const {
        return kind == RestoreKind::ResumeRef || kind == RestoreKind::ContinueLast
               || kind == RestoreKind::Pick;
    }
};

/// Öffnet eine Startzeile, so wie sie dasteht, ein früheres Gespräch (QTMUX-210)?
struct LineConversation {
    enum class Kind {
        None,     // nein, der Agent beginnt neu: das Kommando allein oder nur mit Schaltern aus `plainFlags`/`plainValueFlags`
        Chosen,   // ja, ein bekanntes Wort dafür steht darin
        Unknown   // alles andere: unbekannter Schalter, freier Text, etwas vor dem Kommando, kein bekannter Agent
    };
    Kind kind = Kind::Unknown;
    QString ref;  // Kennung, falls die Zeile eine nennt; leer bei „jüngstes“ und bei der Auswahl beim Start
    bool operator==(const LineConversation &) const = default;
};

/// Registry bekannter Agenten-CLIs. Erweiterbar — neue Agenten hier eintragen.
/// Erkennung erfolgt über den ersten Token einer getippten Kommandozeile.
class AgentRegistry {
public:
    static const QList<AgentInfo> &all();

    /// Liefert den Agenten zu einer Kommandozeile, oder nullptr wenn keiner passt.
    /// Berücksichtigt führende Pfade und Umgebungs-Präfixe (z. B. "env FOO=1 agy").
    /// `tokenIndex` (optional) erhält den Index des erkannten Kommando-Tokens —
    /// nötig, weil Präfixe wie `env FOO=1` davor stehen können.
    static const AgentInfo *detect(const QString &commandLine, int *tokenIndex = nullptr);

    /// Ergänzt eine erkannte Agenten-Kommandozeile um die Fortsetzungs-Argumente des
    /// gewählten Modus (QTMUX-85/98). `sessionRef` wird nur bei ResumeMode::Reported
    /// gebraucht und ersetzt dort den Platzhalter {id}.
    ///
    /// Eingefügt wird DIREKT hinter dem Kommando-Token, nicht am Ende — nur so bleibt
    /// sowohl `claude --resume <id> --foo` als auch eine Subkommando-Form
    /// (`agent resume --last --foo`) gültig.
    ///
    /// Die Zeile wird vorher bereinigt (`cleanStartLine`): eine getippte Auswahl der
    /// Unterhaltung weicht der des Modus. Das gilt für JEDEN Modus, auch None — „nicht
    /// fortsetzen“ heißt frisch starten, nicht die getippte Auswahl wiederholen.
    ///
    /// Ohne Einfügung zurück, wenn kein Agent erkannt wird, die Vorlage des Modus leer
    /// ist, bei Reported keine `sessionRef` vorliegt, oder der erste Token der Vorlage
    /// schon in der Zeile steht (Idempotenz bei Agenten ohne belegte Bereinigung).
    static QString resumeCommand(const QString &commandLine, ResumeMode mode,
                                 const QString &sessionRef = {});

    /// Die Startzeile ohne die Argumente, die nur eine Unterhaltung auswählen
    /// (`AgentInfo::sessionFlags`, `sessionValueFlags`). Unverändert zurück, wenn kein
    /// Agent erkannt wird oder er keine solchen Argumente belegt hat. Ein Wert
    /// geht mit seinem Schalter, auch in Anführungszeichen (`--resume "x"`), mit `=` und verklebt (`-r<Kennung>`,
    /// `-cd` → `-d`). Alles andere bleibt Zeichen für Zeichen: ein Prompttext, auch wenn er „--continue“ enthält oder
    /// ist, was hinter `--` steht oder hinter dem Ende des Kommandos (`|`, `;`, `&`, Zeilenumbruch; eine Umleitung
    /// wie `2>&1`, ein maskierter Operator und ein eingesetztes Kommando `$(…)` beenden es nicht), und was nicht eindeutig ist.
    static QString cleanStartLine(const QString &commandLine);

    /// Die Kennung der Unterhaltung, die in der Startzeile selbst steht
    /// (`AgentInfo::sessionIdFlags`), oder leer. Damit kennt QTmux die Kennung ohne
    /// jede Meldung des Agenten, wenn sie beim Start mitgegeben wurde.
    static QString sessionRefInLine(const QString &commandLine);

    /// Fassungen vor 1.14.0 machten aus `claude --resume "<Kennung>"` die Zeile `claude "<Kennung>"` und bewahrten sie
    /// so auf (QTMUX-224). Nimmt diesen Rest heraus: nur ein Wort in Anführungszeichen, das genau die Kennung derselben
    /// Sitzung ist und nicht hinter einem Schalter steht, der einen Wert haben könnte.
    static QString withoutLeftOverRef(const QString &commandLine, const QString &ref);

    /// Öffnet diese Zeile ein früheres Gespräch? Anders als `cleanStartLine` und `sessionRefInLine` gilt das für jeden
    /// Agenten und auch für Schalter in Anführungszeichen (`"--resume" x`), denn die Shell reicht sie ohne diese weiter. Ein Prompttext
    /// in Anführungszeichen ist EIN Wort und wählt nichts. Das Ergebnis ist für einen Hinweis gedacht: Ein bekanntes
    /// Wort zählt überall in der Zeile, und „beginnt neu“ steht nur da, wo jedes Wort bekannt ist.
    static LineConversation conversationInLine(const QString &commandLine);

    /// Frischer Start mit vorgegebener Kennung: fügt `AgentInfo::startIdArgs` hinter dem
    /// Kommando-Token in die bereinigte Zeile ein. Unverändert (aber bereinigt) zurück,
    /// wenn der Agent das nicht kann oder `sessionRef` leer ist.
    static QString startCommandWithId(const QString &commandLine, const QString &sessionRef);

    /// Kann der Agent dieser Zeile mit einer vorgegebenen Kennung starten?
    static bool supportsStartId(const QString &commandLine);

    /// Die EINE Stelle, die entscheidet, wie ein aufbewahrter Agent zurückkommt
    /// (QTMUX-166). `storedLine` ist die aufbewahrte Startzeile, `ref` die bekannte
    /// Kennung (leer oder unsicher = keine), `newRef` eine frische Kennung für den Fall,
    /// dass QTmux sie vorgibt.
    ///
    /// Im Modus „gemeldete Sitzung“ OHNE bekannte Kennung startet der Agent frisch mit
    /// `newRef`, wenn er das kann — ab dann ist seine Unterhaltung bekannt. Einzige
    /// Ausnahme ist der Übergang nach der einmaligen Umstellung der Einstellung
    /// (`transition`): Steht der Agent ALLEIN in seinem Verzeichnis (`aloneInDir`), ist
    /// „die jüngste dort“ eindeutig seine, und er bekommt sie noch einmal. Bei mehreren
    /// wäre das geraten (zwei Agenten bekämen dieselbe Unterhaltung, gemessen): jeder
    /// startet frisch.
    ///
    /// `fallback` ist der eine frische Versuch nach einem gescheiterten Fortsetzen:
    /// Gemessen an Claude Code 2.1.353 endet `--resume` mit einer Kennung, zu der es kein
    /// Gespräch gibt, sofort — auch für eine vorgegebene Kennung, unter der nie eine
    /// Anfrage gestellt wurde. Der Versuch nimmt dieselbe Kennung wieder.
    static RestorePlan restorePlan(const QString &storedLine, ResumeMode mode,
                                   const QString &ref, const QString &newRef,
                                   bool transition, bool aloneInDir);

    /// Einmalige Umstellung der Einstellung beim ersten Start einer Fassung mit
    /// QTMUX-166: Ein gespeichertes „jüngste im Verzeichnis“ wird „gemeldete Sitzung“
    /// (Entscheid des Anwenders, 2026-12-20), und `*transition` sagt, dass für die
    /// nächste Wiederherstellung die Übergangsregel aus `restorePlan` gilt. Jeder andere
    /// Wert bleibt; nach der Umstellung (`alreadyMigrated`) bleibt auch eine 1 — dann hat
    /// der Anwender sie gewählt.
    static int migratedResumeMode(int storedMode, bool alreadyMigrated, bool *transition);

    /// Darf diese Kennung einer Unterhaltung in eine Startzeile? Sie kommt von außen
    /// (vom Agenten gemeldet, aus einer getippten Zeile, aus dem gespeicherten Stand) und
    /// wird beim nächsten Start in eine Shell geschrieben: nur Buchstaben, Ziffern und
    /// `. _ : -`, höchstens 128 Zeichen. Alles andere gilt als „keine Kennung“.
    static bool isSafeSessionRef(const QString &ref);
    /// Dasselbe für den Namen eines Modells (zusätzlich `/ @ [ ]`).
    static bool isSafeModelName(const QString &model);

    /// Ein Wort für eine Startzeile, die in eine Shell getippt wird (N2, Tranche 5): bleibt
    /// wie es ist, wenn es nur aus Buchstaben, Ziffern und `. _ : / - = +` besteht und nicht
    /// mit `=` beginnt; sonst steht es in doppelten Anführungszeichen. Damit deutet keine Shell
    /// es: zsh und bash kein Muster (`[1m]`), zsh keine `=`-Erweiterung, PowerShell kein `@`
    /// am Wortanfang und kein Komma als Liste, und cmd nimmt die Anführungszeichen beim
    /// Zerlegen der Argumente weg.
    /// ⚠️ Nur für Text, der schon durch `isSafeModelName`, `isSafeSessionRef` oder eine
    /// gleich strenge Regel ging: Ein `"`, `$`, `` ` ``, `\`, `!` oder `%` darin trügen auch
    /// doppelte Anführungszeichen nicht.
    static QString shellWord(const QString &word);

    /// Kann dieser Agent den Modus überhaupt? (leere Vorlage = nein) — die UI kann
    /// damit erklären, warum ein Agent trotz gesetztem Modus frisch startet.
    static bool supportsResumeMode(const AgentInfo &a, ResumeMode mode);

    /// Tastenfolge, mit der der Agent `agentId` seinen Verlauf um eine Zeile scrollt
    /// (`up` = nach oben). **Leer** heißt „nichts Besonderes bekannt" — der Aufrufer
    /// nimmt dann die xterm-üblichen Cursor-Tasten, wie DECSET 1007 sie vorsieht.
    ///
    /// 🔑 Warum das überhaupt je Agent nötig ist: Codex fordert per 1007 Cursor-Tasten
    /// an, reagiert aber nur auf **Shift+Pfeil** (am laufenden Programm gemessen). Wer
    /// hier einen Eintrag ergänzt, misst ihn vorher — ein geratenes Kürzel landet
    /// mitten in der Oberfläche des Agenten und richtet dort Schaden an.
    static QByteArray scrollKeysFor(const QString &agentId, bool up);

    /// Merkmale „arbeitet gerade" des Agenten `agentId` (QTMUX-139); leer = keine
    /// Stillstand-Erkennung für ihn.
    static QStringList workingMarkersFor(const QString &agentId);

    /// Der Agent mit diesem Schlüssel (`AgentInfo::id`), oder nullptr.
    static const AgentInfo *byId(const QString &agentId);

    /// Die Argumente, mit denen der Agent `agentId` das Modell `model` bekommt
    /// (`AgentInfo::modelArgs`, Platzhalter durch `shellWord(model)` ersetzt). Leer, wenn der
    /// Agent das nicht belegt hat, das Modell leer ist oder es nicht in eine Startzeile darf
    /// (`isSafeModelName`).
    static QString modelArgsFor(const QString &agentId, const QString &model);

    /// Was ein Hook beim Gesprächsbeginn auf die Standardausgabe schreibt, damit der Agent
    /// `agentId` den Text `brief` als Zusatzkontext bekommt (`AgentInfo::startContextFormat`).
    /// Leer, wenn der Agent das nicht kann oder `brief` leer ist.
    static QString startContextFor(const QString &agentId, const QString &brief);
};

} // namespace qtmux
