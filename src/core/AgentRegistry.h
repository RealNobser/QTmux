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
    /// Agent erkannt wird oder er keine solchen Argumente belegt hat. Argumente
    /// innerhalb von Anführungszeichen bleiben stehen (ein Prompttext darf „--continue“
    /// enthalten).
    static QString cleanStartLine(const QString &commandLine);

    /// Die Kennung der Unterhaltung, die in der Startzeile selbst steht
    /// (`AgentInfo::sessionIdFlags`), oder leer. Damit kennt QTmux die Kennung ohne
    /// jede Meldung des Agenten, wenn sie beim Start mitgegeben wurde.
    static QString sessionRefInLine(const QString &commandLine);

    /// Frischer Start mit vorgegebener Kennung: fügt `AgentInfo::startIdArgs` hinter dem
    /// Kommando-Token in die bereinigte Zeile ein. Unverändert (aber bereinigt) zurück,
    /// wenn der Agent das nicht kann oder `sessionRef` leer ist.
    static QString startCommandWithId(const QString &commandLine, const QString &sessionRef);

    /// Kann der Agent dieser Zeile mit einer vorgegebenen Kennung starten?
    static bool supportsStartId(const QString &commandLine);

    /// Darf diese Kennung einer Unterhaltung in eine Startzeile? Sie kommt von außen
    /// (vom Agenten gemeldet, aus einer getippten Zeile, aus dem gespeicherten Stand) und
    /// wird beim nächsten Start in eine Shell geschrieben: nur Buchstaben, Ziffern und
    /// `. _ : -`, höchstens 128 Zeichen. Alles andere gilt als „keine Kennung“.
    static bool isSafeSessionRef(const QString &ref);
    /// Dasselbe für den Namen eines Modells (zusätzlich `/ @ [ ]`).
    static bool isSafeModelName(const QString &model);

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
};

} // namespace qtmux
