#pragma once

#include <QByteArray>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

/// Familien, Projekte, Rollen und Zugehörigkeit (QTMUX-167, Stufe 2). Gui-frei, reine Daten
/// und Regeln; keine Verdrahtung in `Session` oder `SessionModel`.
///
/// Der Baum entsteht durch Zugehörigkeit: Familie ⊃ Projekt ⊃ Sitzung. Jede Sitzung hängt an
/// genau EINEM Knoten (Projekt oder Familie) oder an keinem. Ein Projekt braucht keine
/// Familie (Entscheid 12), es steht dann auf oberster Ebene.
///
/// 🔑 Der Bestand wird NICHT hart gesperrt: Wer etwas Widersprüchliches einträgt (zwei
/// Coordinators in einem Projekt), bekommt es von `check()` als Befund gemeldet. Welche Befunde
/// später zur Sperre werden, entscheidet der Owner. Hart abgelehnt werden nur Einträge, die
/// strukturell nichts bedeuten (leere Kennung).
namespace qtmux::hierarchy {

// --- Rollen ---------------------------------------------------------------

/// Rollen. Die Reihenfolge ist ohne Bedeutung; abgelegt wird der Schlüssel (`roleKey`), nie
/// die Zahl. Der Beobachter kommt später hinzu.
enum class Role {
    None,             ///< ohne Rolle: eine Sitzung wie bisher
    MetaCoordinator,
    Coordinator,
    Worker,
    Reviewer,
    Tester
};

/// Was eine Rolle ausmacht, an EINER Stelle. Hier hängt später das Rechtebündel an
/// (Stufe 4); heute stehen hier nur die Regeln, die das Datenmodell selbst braucht.
struct RoleTraits {
    const char *key;            ///< fester Schlüssel für die Ablage
    bool atProject;             ///< darf an einem Projekt hängen
    bool atFamily;              ///< darf an einer Familie hängen
    bool uniquePerNode;         ///< höchstens eine je Knoten (Coordinator, Meta-Coordinator)
    bool usesReviewProfile;     ///< trägt ein Prüfprofil (Reviewer)
};

const RoleTraits &traits(Role role);
inline QString roleKey(Role role) { return QString::fromLatin1(traits(role).key); }
/// Schlüssel → Rolle; unbekannt → `std::nullopt`.
std::optional<Role> roleFromKey(const QString &key);
/// Alle Rollen in fester Reihenfolge (für Tests und spätere Auswahllisten).
QList<Role> allRoles();

// --- Knoten ---------------------------------------------------------------

struct Family {
    QString id;      ///< dauerhafte Kennung
    QString name;
    bool operator==(const Family &) const = default;
};

enum class DirKind { GitRoot, Worktree };

struct ProjectDir {
    QString path;
    DirKind kind = DirKind::GitRoot;
    bool operator==(const ProjectDir &) const = default;
};

enum class GateKind { Test, Review };

/// Ein Prüfschritt der Prüfkette (im Code „Gate“). Bei `Review` nennt `profile` das Prüfprofil;
/// leer = jeder Reviewer des Knotens. Bei `Test` ist `profile` ohne Bedeutung (Tester tragen kein
/// Prüfprofil); bis QTMUX-187 war es dort die Beschriftung, heute ist das der Name.
///
/// 🔑 Name und Prüfanweisung setzt nur der Mensch; kein MCP-Werkzeug ändert sie.
struct Gate {
    GateKind kind = GateKind::Test;
    QString profile;
    /// Feste Kennung (QTMUX-187). Urteile, Ausnahmen und Bitten im Auftragsbuch hängen an ihr,
    /// nicht an Art, Name oder Stelle: Umbenennen und Umsortieren lassen sie, wo sie sind. Leer nur
    /// vor dem Eintragen; `upsertProject` vergibt dann eine neue.
    QString id;
    QString name;            ///< 1 bis `kMaxGateName` Zeichen, eine Zeile; leer = Vorgabe beim Eintragen
    QString instructions;    ///< Prüfanweisung, wörtlich für den Prüfer; darf leer sein
    bool operator==(const Gate &) const = default;
};

/// Schlüssel eines Prüfschritts bis QTMUX-187: `test`, `test:<text>`, `review`, `review:<profil>`.
/// Nur noch für die Übernahme alter Ablagen und als Kurzform in MCP (`taskbook::resolveGate`).
QString legacyGateKey(const Gate &g);
/// Schlüssel → Prüfschritt ohne Kennung; unbekannt oder leer → `std::nullopt`.
std::optional<Gate> gateFromKey(const QString &key);
/// Kennung eines Schritts aus einer alten Ablage. NUR für die Übernahme (`adoptProject`): Bekäme ein neu
/// angelegter Schritt sie, lebte ein Urteil über einen längst entfernten wieder auf. Berechnet, nicht ausgewürfelt: Aufbau und
/// Auftragsbuch sind zwei Dateien und kommen so unabhängig voneinander auf dieselbe, auch wenn QTmux
/// zwischen dem Schreiben der einen und der anderen endet.
QString derivedGateId(const QString &projectId, const QString &legacyKey);
/// Kennung eines eingetragenen Schritts, vor dem Eintragen der alte Schlüssel.
inline QString gateKey(const Gate &g) { return g.id.isEmpty() ? legacyGateKey(g) : g.id; }
/// Vorgabename: „Test“, „Review“, „Review {Profil}“, bei einem alten Test mit Beschriftung diese.
QString defaultGateName(const Gate &g);
/// Darf eine Sitzung mit dieser Rolle (und diesem Prüfprofil) über das Tor urteilen?
/// Test-Tor: jeder Tester. Review-Tor: jeder Reviewer, bei gesetztem Prüfprofil nur einer mit
/// genau diesem Profil. Wo die Sitzung hängt, prüft das Auftragsbuch.
bool gateAccepts(const Gate &g, Role role, const QString &reviewProfile);

/// Wer gibt die Auslieferung frei?
enum class ReleaseRule {
    NextHigher,   ///< die nächsthöhere Stelle (Vorgabe)
    HumanOnly     ///< nur der Mensch
};

/// Was zu einem Prüfprofil über seinen Namen hinaus gehört (QTMUX-187).
struct ProfileDetail {
    QString id;              ///< feste Kennung, bleibt beim Umbenennen
    QString description;     ///< was ein Reviewer damit kann oder darf; steht im Rollenbrief
    bool operator==(const ProfileDetail &) const = default;
};

struct Project {
    QString id;                   ///< dauerhafte Kennung, NICHT der Name
    QString name;
    QString shortName;            ///< Kürzel
    QString familyId;             ///< leer = ohne Familie (Entscheid 12)
    QList<ProjectDir> dirs;
    QList<Gate> gates;            ///< geordnet, im Modell nicht begrenzt (Entscheid 16)
    /// Prüfprofile in Reihenfolge, über ihren NAMEN: Darauf verweisen Schritte und Reviewer.
    /// Umbenannt wird darum in einem Handgriff mit allen Verweisen (`familyrules::changeSettings`).
    QStringList reviewProfiles;
    /// Zu jedem Namen in `reviewProfiles` genau ein Eintrag, sobald das Projekt im Bestand steht.
    QMap<QString, ProfileDetail> profileDetails;
    int maxSessions = 0;          ///< 0 = keine Höchstzahl
    /// Vorgabe für ein NEUES Projekt: nur der Mensch (QTMUX-169). Fehlt das Feld in einer
    /// Ablage, liest `fromJson` weiter `next-higher` (so stand es bis Stufe 2 in jeder Datei,
    /// geschrieben wird das Feld immer): Ein Bestand lädt unverändert.
    ReleaseRule release = ReleaseRule::HumanOnly;
    bool operator==(const Project &) const = default;
};

/// Eine Kennung aus einer Ablage: Projekt, Familie, Sitzung, Prüfschritt. Trägt sie verbotene Zeichen, wird
/// aus ihr eine neue BERECHNET, nicht bereinigt: Bereinigt könnte sie einer anderen gleichen und deren Rechte
/// erben, oder leer werden, und eine leere Sitzungskennung heißt im Auftragsbuch „der Mensch“. Aufbau und
/// Auftragsbuch rufen beide diese Stelle; was zusammengehört, bleibt zusammen.
QString safeId(const QString &stored);

/// Übernimmt ein Projekt aus einer Ablage (`fromJson`): Fehlende Kennungen werden berechnet
/// (`derivedGateId`), fehlende Namen vergeben. Um verbotene Zeichen kümmert sich `fromJson` danach. Zwei Schritte mit
/// derselben Kennung werden EINER (der erste); so zählten zwei alte mit demselben Schlüssel schon immer.
/// Vorgabenamen bekommen bei Gleichstand eine Zahl.
void adoptProject(Project *p);

enum class NodeKind { Project, Family };

struct NodeRef {
    NodeKind kind = NodeKind::Project;
    QString id;
    bool operator==(const NodeRef &) const = default;
};

/// Zugehörigkeit einer Sitzung. `sessionUid` ist die dauerhafte `Session::uid`.
struct Membership {
    QString sessionUid;
    NodeRef node;
    Role role = Role::None;
    QString reviewProfile;        ///< nur bei Reviewern bedeutsam
    bool operator==(const Membership &) const = default;
};

// --- Abfragen -------------------------------------------------------------

/// Vorgesetzter nach der strikten Befehlskette.
struct Superior {
    enum class Kind {
        NotInChain,   ///< keine Zugehörigkeit oder „ohne Rolle“: steht in keiner Kette
        Human,        ///< der Mensch
        Session       ///< eine Sitzung, `sessionUid`
    };
    /// Warum die Antwort vom Regelfall abweicht. Bei allem außer `None` ist `kind` = `Human`:
    /// Wo die Kette nicht trägt, entscheidet der Mensch.
    enum class Irregularity {
        None,
        Vacant,        ///< die zuständige Stelle ist unbesetzt
        Ambiguous,     ///< die zuständige Stelle ist mehrfach besetzt (Befund in `check()`)
        Misplaced,     ///< die Rolle hängt an einem Knoten, an den sie nicht gehört
        UnknownNode,   ///< der Knoten der Zugehörigkeit existiert nicht
        UnknownFamily  ///< Coordinator eines Projekts, dessen Familie es nicht gibt (Befund in `check()`)
    };
    Kind kind = Kind::NotInChain;
    QString sessionUid;
    Irregularity irregularity = Irregularity::None;
    bool operator==(const Superior &) const = default;
};

/// Befund der Bestandsprüfung.
struct Finding {
    enum class Kind {
        SeveralCoordinators,       ///< mehr als ein Coordinator in einem Projekt
        SeveralMetaCoordinators,   ///< mehr als ein Meta-Coordinator in einer Familie
        TooManySessions,           ///< Höchstzahl des Projekts überschritten
        UnknownNode,               ///< Zugehörigkeit zu einem Knoten, den es nicht gibt
        UnknownFamily,             ///< Projekt in einer Familie, die es nicht gibt
        SharedDirectory,           ///< dasselbe Verzeichnis in zwei Projekten
        MisplacedRole,             ///< Rolle am falschen Knoten
        UnknownReviewProfile,      ///< Reviewer mit einem Prüfprofil, das sein Projekt nicht kennt
        DuplicateGate,             ///< zwei Prüfschritte mit demselben Namen in einer Kette
        UnknownGateProfile         ///< Review-Tor mit einem Prüfprofil, das das Projekt nicht führt
    };
    Kind kind;
    NodeRef node;                  ///< betroffener Knoten (bei SharedDirectory das erste Projekt)
    QStringList sessionUids;       ///< betroffene Sitzungen, sortiert
    QStringList projectIds;        ///< bei SharedDirectory: alle beteiligten Projekte
    QString detail;                ///< Verzeichnis, Prüfprofil oder Zahl, je nach Art
    /// Bei `SeveralCoordinators` und `TooManySessions`: wie viele der genannten Sitzungen gerade
    /// nicht laufen (N7). Eine Zugehörigkeit fällt nur beim endgültigen Schließen weg; eine
    /// Sitzung, die nicht zurückkam, zählt also weiter mit. -1 = ohne Laufzeitwissen geprüft
    /// (`check()` ohne `isRunning`) und bei allen übrigen Arten.
    int notRunning = -1;
    bool operator==(const Finding &) const = default;
};

/// Läuft die Sitzung mit dieser Kennung gerade? Liefert die Anbindung (der Kern kennt keine
/// laufenden Sitzungen).
using RunningCheck = std::function<bool(const QString &sessionUid)>;

/// Bereitet einen Pfad für den Vergleich vor. Die Vorgabe (`diskNormalizer`) löst Symlinks auf
/// und bereinigt; Tests ohne Platte nehmen `lexicalNormalizer`.
using PathNormalizer = std::function<QString(const QString &)>;
QString diskNormalizer(const QString &path);
QString lexicalNormalizer(const QString &path);

/// Liegt `path` in `dir` oder ist es `dir` selbst? Beide normalisiert. `/a/b` passt NICHT auf
/// `/a/bc`. Unter Windows ohne Unterschied der Groß- und Kleinschreibung.
bool pathIsInside(const QString &path, const QString &dir);

// --- Ablage ---------------------------------------------------------------

namespace limits {
inline constexpr qint64 kMaxJsonBytes = 4 * 1024 * 1024;
/// Gelesen wird etwas mehr als geschrieben: Die Übernahme einer alten Ablage fügt Kennungen und
/// Namen hinzu, und eine volle Datei soll danach nicht unlesbar sein. Wachsen darf sie nicht mehr.
inline constexpr qint64 kMaxReadBytes = 2 * kMaxJsonBytes;
inline constexpr int kMaxFamilies = 256;
inline constexpr int kMaxProjects = 1024;
inline constexpr int kMaxMembers = 4096;
inline constexpr int kMaxDirsPerProject = 256;
/// Schutzgrenze für die Eingabe, keine Grenze des Modells (die Prüfkette ist nicht begrenzt,
/// Entscheid 16). 256 Tore sind weit jenseits jeder sinnvollen Kette.
inline constexpr int kMaxGatesPerProject = 256;
inline constexpr int kMaxReviewProfiles = 256;
inline constexpr int kMaxTextLength = 1024;     ///< Kennung, Name, Kürzel, Prüfprofil
inline constexpr int kMaxPathLength = 4096;
inline constexpr int kMaxGateName = 120;
inline constexpr int kMaxInstructions = 2000;
/// Zwei bis drei Sätze; sie gehen in jeden Rollenbrief des Reviewers.
inline constexpr int kMaxProfileDescription = 300;
}  // namespace limits

/// Fassung der Ablage. Nur erhöhen, wenn eine ältere Fassung die neue falsch läse.
/// 2 (QTMUX-187): Prüfschritte mit Kennung, Name und Prüfanweisung, Prüfprofile mit Kennung und
/// Beschreibung.
inline constexpr int kFormatVersion = 2;

class Hierarchy;

struct LoadResult {
    enum class Error {
        None,
        Empty,           ///< keine Daten (leere Eingabe): wie „keine Datei“
        TooLarge,
        NotJson,
        Foreign,         ///< kein Hierarchie-Dokument (Formatkennung fehlt oder falsch)
        NewerVersion,    ///< aus einer neueren QTmux-Fassung: nicht lesen, nicht überschreiben
        BadVersion,
        Invalid,         ///< Feld mit falschem Typ, unbekannter Wert, doppelte Kennung …
        TooMany          ///< eine Anzahlgrenze überschritten
    };
    Error error = Error::None;
    QString message;             ///< lesbarer Grund; leer bei Erfolg
    int version = 0;             ///< gelesene Fassung (auch bei NewerVersion)
    /// Aus so vielen Texten nahm das Lesen Steuer-, Format- oder Richtungszeichen heraus. Dann gehört vor das
    /// nächste Schreiben eine Sicherung, und der Mensch soll davon erfahren.
    int cleaned = 0;
    bool ok() const { return error == Error::None; }

    /// Darf der Aufrufer die Quelle danach neu schreiben?
    enum class Overwrite {
        Allowed,       ///< gelesen, oder es gab nichts zu lesen (leere Eingabe)
        AfterBackup,   ///< kaputt oder fremd: erst eine Sicherung der Quelle anlegen
        Never          ///< neuere Fassung oder zu groß: nicht überschreiben, sonst gehen Daten verloren
    };
    Overwrite overwrite() const
    {
        switch (error) {
        case Error::None:
        case Error::Empty:
            return Overwrite::Allowed;
        case Error::NewerVersion:
        case Error::TooLarge:
            return Overwrite::Never;
        default:
            return Overwrite::AfterBackup;
        }
    }
    /// Ohne Weiteres überschreiben? Nur bei `Overwrite::Allowed`.
    bool mayOverwrite() const { return overwrite() == Overwrite::Allowed; }
};

// --- Bestand --------------------------------------------------------------

class Hierarchy {
public:
    /// Neue dauerhafte Kennung (UUID ohne Klammern).
    static QString newId();

    const QList<Family> &families() const { return m_families; }
    const QList<Project> &projects() const { return m_projects; }
    /// Zugehörigkeiten, nach Sitzungskennung sortiert.
    QList<Membership> memberships() const { return m_members.values(); }
    /// Gibt es überhaupt eine Zugehörigkeit? (Schneller Weg der Rechte-Regel, ohne Kopie.)
    bool hasMemberships() const { return !m_members.isEmpty(); }

    const Family *family(const QString &id) const;
    const Project *project(const QString &id) const;
    bool hasNode(const NodeRef &node) const;

    /// Legt an oder ersetzt (gleiche Kennung). Abgelehnt (false, nichts geändert, `why` nennt
    /// den Grund) wird, was `fromJson` nicht wieder läse: leere Kennung, Text über den Grenzen,
    /// zu viele Einträge, ein leerer Verzeichnispfad, eine Höchstzahl außerhalb 0…kMaxMembers
    /// und alles, was die Ablage über `kMaxJsonBytes` brächte.
    bool upsertFamily(const Family &f, QString *why = nullptr);
    bool upsertProject(const Project &p, QString *why = nullptr);

    /// Entfernt das Projekt; seine Sitzungen werden zu „ohne Rolle, ohne Knoten“.
    bool removeProject(const QString &id);
    /// Entfernt die Familie; ihre Sitzungen werden zu „ohne Rolle, ohne Knoten“, ihre Projekte
    /// bleiben und stehen danach ohne Familie auf oberster Ebene.
    bool removeFamily(const QString &id);

    /// Setzt die Zugehörigkeit (ersetzt eine vorhandene: genau EIN Knoten je Sitzung).
    /// Abgelehnt wie bei `upsert*` (leere oder überlange Kennungen, zu viele Zugehörigkeiten,
    /// Ablage zu groß). Ob der Knoten existiert und die Rolle dort passt, meldet `check()`.
    bool setMembership(const Membership &m, QString *why = nullptr);
    /// Macht die Sitzung zu „ohne Rolle, ohne Knoten“.
    bool clearMembership(const QString &sessionUid);

    std::optional<Membership> membershipOf(const QString &sessionUid) const;
    /// Sitzungen am Knoten (nur direkt daran, nicht die Sitzungen der Projekte einer Familie).
    QStringList sessionsOf(const NodeRef &node) const;

    /// Projekt, dessen Verzeichnis-Eintrag am längsten auf `path` passt; leer = keins.
    /// Bei gleich langen Treffern gewinnt das zuerst eingetragene Projekt (`check()` meldet den
    /// geteilten Eintrag).
    QString projectForDirectory(const QString &path,
                                const PathNormalizer &normalize = diskNormalizer) const;

    Superior superiorOf(const QString &sessionUid) const;

    /// Alle Befunde in fester Reihenfolge. `normalize` gilt für den Vergleich der Verzeichnisse.
    /// Mit `isRunning` tragen die Befunde zu Coordinators und Höchstzahl `notRunning`.
    QList<Finding> check(const PathNormalizer &normalize = diskNormalizer,
                         const RunningCheck &isRunning = {}) const;

    /// Kompaktes JSON. Was die Schnittstelle angenommen hat, liest `fromJson` wieder.
    QByteArray toJson() const;
    /// Liest einen Bestand. Bei einem Fehler bleibt `*out` unverändert.
    static LoadResult fromJson(const QByteArray &json, Hierarchy *out);

    /// Größe von `toJson()` in Bytes, ohne zu serialisieren (laufend mitgeführt).
    qint64 storedSize() const;

    bool operator==(const Hierarchy &o) const
    {
        return m_families == o.m_families && m_projects == o.m_projects && m_members == o.m_members;
    }

private:
    /// Prüft, ob die Ablage mit `delta` Bytes mehr noch in `kMaxJsonBytes` passt.
    bool fitsAfter(qint64 delta, QString *why) const;

    QList<Family> m_families;
    QList<Project> m_projects;
    QMap<QString, Membership> m_members;   // Schlüssel: sessionUid
    mutable qint64 m_bytes = -1;           // Größe von toJson(); -1 = neu berechnen
};

}  // namespace qtmux::hierarchy
