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

/// Ein Tor der Prüfkette. Bei `Review` nennt `profile` das Prüfprofil.
struct Gate {
    GateKind kind = GateKind::Test;
    QString profile;
    bool operator==(const Gate &) const = default;
};

/// Wer gibt die Auslieferung frei?
enum class ReleaseRule {
    NextHigher,   ///< die nächsthöhere Stelle (Vorgabe)
    HumanOnly     ///< nur der Mensch
};

struct Project {
    QString id;                   ///< dauerhafte Kennung, NICHT der Name
    QString name;
    QString shortName;            ///< Kürzel
    QString familyId;             ///< leer = ohne Familie (Entscheid 12)
    QList<ProjectDir> dirs;
    QList<Gate> gates;            ///< geordnet, im Modell nicht begrenzt (Entscheid 16)
    QStringList reviewProfiles;
    int maxSessions = 0;          ///< 0 = keine Höchstzahl
    ReleaseRule release = ReleaseRule::NextHigher;
    bool operator==(const Project &) const = default;
};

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
        UnknownNode    ///< der Knoten der Zugehörigkeit existiert nicht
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
        UnknownReviewProfile       ///< Reviewer mit einem Prüfprofil, das sein Projekt nicht kennt
    };
    Kind kind;
    NodeRef node;                  ///< betroffener Knoten (bei SharedDirectory das erste Projekt)
    QStringList sessionUids;       ///< betroffene Sitzungen, sortiert
    QStringList projectIds;        ///< bei SharedDirectory: alle beteiligten Projekte
    QString detail;                ///< Verzeichnis, Prüfprofil oder Zahl, je nach Art
    bool operator==(const Finding &) const = default;
};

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
}  // namespace limits

/// Fassung der Ablage. Nur erhöhen, wenn eine ältere Fassung die neue falsch läse.
inline constexpr int kFormatVersion = 1;

class Hierarchy;

struct LoadResult {
    enum class Error {
        None,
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
    bool ok() const { return error == Error::None; }
    /// Darf der Aufrufer den Bestand an dieser Stelle neu schreiben? Nicht, wenn die Datei
    /// aus einer neueren Fassung stammt: Sonst gingen deren Felder verloren.
    bool mayOverwrite() const { return error != Error::NewerVersion; }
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

    const Family *family(const QString &id) const;
    const Project *project(const QString &id) const;
    bool hasNode(const NodeRef &node) const;

    /// Legt an oder ersetzt (gleiche Kennung). Leere Kennung → false, nichts geändert.
    bool upsertFamily(const Family &f);
    bool upsertProject(const Project &p);

    /// Entfernt das Projekt; seine Sitzungen werden zu „ohne Rolle, ohne Knoten“.
    bool removeProject(const QString &id);
    /// Entfernt die Familie; ihre Sitzungen werden zu „ohne Rolle, ohne Knoten“, ihre Projekte
    /// bleiben und stehen danach ohne Familie auf oberster Ebene.
    bool removeFamily(const QString &id);

    /// Setzt die Zugehörigkeit (ersetzt eine vorhandene: genau EIN Knoten je Sitzung).
    /// Leere Sitzungs- oder Knotenkennung → false. Ob der Knoten existiert und die Rolle dort
    /// passt, meldet `check()`, nicht diese Funktion.
    bool setMembership(const Membership &m);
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
    QList<Finding> check(const PathNormalizer &normalize = diskNormalizer) const;

    QByteArray toJson() const;
    /// Liest einen Bestand. Bei einem Fehler bleibt `*out` unverändert.
    static LoadResult fromJson(const QByteArray &json, Hierarchy *out);

    bool operator==(const Hierarchy &) const = default;

private:
    QList<Family> m_families;
    QList<Project> m_projects;
    QMap<QString, Membership> m_members;   // Schlüssel: sessionUid
};

}  // namespace qtmux::hierarchy
