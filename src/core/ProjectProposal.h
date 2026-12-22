#pragma once

#include "GitWorktrees.h"
#include "Hierarchy.h"

#include <QFlags>
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>

/// Projektvorschläge aus Git-Wurzeln und aus bestehenden Gruppen (QTMUX-167, Stufe 2).
///
/// Reine Funktionen: Sie ändern nichts und liefern nur Vorschläge, die der Mensch bestätigt
/// (Dialog „Projekt anlegen“). Der Zugriff auf das Dateisystem läuft über `GitSource`; Tests
/// setzen dort eigene Funktionen ein und kommen ohne Platte aus.
///
/// Regeln, die für alle Vorschläge gelten:
/// - Eine Sitzung, die schon eine Zugehörigkeit hat, wird nicht noch einmal vorgeschlagen.
/// - Eine Wurzel, die die Dateisystemwurzel oder das Heimatverzeichnis ist, zählt nicht als
///   Repository; ein Vorschlag ohne Namen entsteht nie.
/// - Ein Repository gehört schon zu einem Projekt, wenn seine Hauptwurzel oder einer seiner
///   bestehenden Worktrees in einem Projektverzeichnis liegt (`projectForDirectory`).
/// - Vorgeschlagen werden nur Verzeichnisse, die es gibt; ein fortgefallener Worktree nicht.
/// - Ein Submodul ist ein eigenes Repository und bekommt einen eigenen Vorschlag.
namespace qtmux::proposal {

/// Was der Vorschlag über eine Sitzung wissen muss.
struct SessionInfo {
    QString uid;           ///< dauerhafte `Session::uid`
    QString workingDir;
    QString group;         ///< Gruppenname, leer = ohne Gruppe
};

/// Zugang zum Dateisystem, für Tests austauschbar.
struct GitSource {
    std::function<gitrepo::Location(const QString &dir)> locate;
    std::function<gitrepo::WorkTreeList(const gitrepo::Location &)> workTrees;
    hierarchy::PathNormalizer normalize;
    /// Heimatverzeichnis: Eine Wurzel dort (etwa ein Repository der Einstellungsdateien) wird
    /// nie vorgeschlagen, sonst würde jede Sitzung unter dem Heimatverzeichnis dazugehören.
    QString homeDir;
    /// Der echte Zugang: `gitrepo::locate`, `gitrepo::workTrees`, `diskNormalizer`,
    /// `QDir::homePath()`.
    static GitSource disk();
};

enum class Source {
    GitRoot,   ///< aus einer Git-Hauptwurzel, die noch zu keinem Projekt gehört
    Group      ///< Umstieg einer bestehenden Gruppe (Entscheid „Gruppen werden zu Projekten“)
};

/// Anlass, aus dem ein Vorschlag vom Regelfall abweicht. Jeder Anlass ist eine Vorgabe, die der
/// Owner noch bestätigen muss (Bericht zu QTMUX-167).
enum class Occasion : unsigned {
    None = 0,
    /// Eine Wurzel wird auch von Sitzungen einer anderen Gruppe genutzt. Vorgabe: Jede Gruppe
    /// behält ihren Vorschlag, die Wurzel steht in beiden (`sharedWithGroups`); bestätigt der
    /// Mensch beide, meldet `check()` das geteilte Verzeichnis.
    RootSharedByGroups = 1u << 0,
    /// Die Sitzungen der Gruppe liegen in mehreren Repositories. Vorgabe: EIN Projekt mit allen
    /// Wurzeln als Verzeichnisse.
    GroupSpansRepos = 1u << 1,
    /// Keine Sitzung der Gruppe liegt in einem Repository. Vorgabe: Vorschlag ohne Verzeichnisse.
    GroupWithoutRepo = 1u << 2,
    /// Sitzungen eines Repositories der Gruppe stehen ohne Gruppe da. Vorgabe: Sie kommen mit in
    /// den Vorschlag (`ungroupedSessionUids` nennt sie), denn über das Verzeichnis gehörten sie
    /// ohnehin dazu.
    RepoSplitAcrossGroup = 1u << 3,
    /// Eine Wurzel der Gruppe gehört schon zu einem Projekt; sie fehlt im Vorschlag.
    RootAlreadyInProject = 1u << 4,
    /// Eine mitgenommene Sitzung ohne Gruppe (`RepoSplitAcrossGroup`) steht auch in einem
    /// anderen Gruppenvorschlag, weil zwei Gruppen ihre Wurzel teilen. Vorgabe: Sie steht in
    /// beiden; wer sie bekommt, entscheidet der Mensch (Frage an den Owner).
    UngroupedInSeveralGroups = 1u << 5,
    /// Kein freies Kürzel mehr (alle zweistelligen vergeben); `shortName` ist leer und muss
    /// im Dialog gesetzt werden.
    NoFreeShortName = 1u << 6,
};
Q_DECLARE_FLAGS(Occasions, Occasion)

struct ProposedDir {
    QString path;
    hierarchy::DirKind kind = hierarchy::DirKind::GitRoot;
    bool operator==(const ProposedDir &) const = default;
};

struct Proposal {
    Source source = Source::GitRoot;
    QString name;
    QString shortName;
    QStringList repoRoots;              ///< Hauptwurzeln, die der Vorschlag umfasst
    QList<ProposedDir> dirs;            ///< je Wurzel zuerst die Wurzel, dann ihre Worktrees
    QStringList sessionUids;            ///< Sitzungen, die dazugehören würden (Reihenfolge der Eingabe)
    QString groupName;                  ///< nur bei `Source::Group`
    QStringList ungroupedSessionUids;   ///< bei `RepoSplitAcrossGroup`: die mitgenommenen ohne Gruppe
    QStringList sharedWithGroups;       ///< bei `RootSharedByGroups`: die anderen Gruppen
    Occasions occasions;
};

/// Je Git-Hauptwurzel, die noch zu keinem Projekt gehört und nicht abgelehnt ist, ein Vorschlag.
/// Reihenfolge: wie die Wurzeln zuerst in `sessions` auftauchen.
QList<Proposal> fromGitRoots(const QList<SessionInfo> &sessions,
                             const hierarchy::Hierarchy &existing,
                             const QStringList &rejectedRoots, const GitSource &git);

/// Je bestehender Gruppe ein Vorschlag (Umstieg). Die Liste abgelehnter Wurzeln gilt hier NICHT:
/// Eine Gruppe hat der Mensch selbst angelegt (Vorgabe, Frage an den Owner).
QList<Proposal> fromGroups(const QList<SessionInfo> &sessions,
                           const hierarchy::Hierarchy &existing, const GitSource &git);

/// Beides zusammen: zuerst die Gruppen, dann die Wurzeln, die kein Gruppenvorschlag umfasst.
/// So entsteht für ein Repository nie ein Gruppen- und zugleich ein Wurzelvorschlag.
QList<Proposal> proposeAll(const QList<SessionInfo> &sessions,
                           const hierarchy::Hierarchy &existing,
                           const QStringList &rejectedRoots, const GitSource &git);

/// Vorschlag für ein beliebiges Verzeichnis (Wunsch der Oberfläche Z2, „Projekt aus einem
/// Verzeichnis“): die Git-Hauptwurzel mit ihren Worktrees, sonst das Verzeichnis selbst (E9).
/// Entsteht auch, wenn keine Sitzung dort läuft oder die Wurzel abgelehnt war; die Sitzungen
/// sind die noch nicht zugeordneten, die im Repository bzw. im Verzeichnis arbeiten.
struct DirectoryProposal {
    enum class Refusal {
        None,
        NoDirectory,   ///< leerer Pfad
        HomeOrRoot,    ///< Dateisystemwurzel oder Heimatverzeichnis
        InProject      ///< das Verzeichnis oder sein Repository gehört schon zu `projectId`
    };
    Refusal refusal = Refusal::None;
    QString projectId;
    Proposal proposal;   ///< nur bei `Refusal::None`; ohne Repository ist `repoRoots` leer
};
DirectoryProposal forDirectory(const QString &dir, const QList<SessionInfo> &sessions,
                               const hierarchy::Hierarchy &existing, const GitSource &git);

/// Kürzel-Vorschlag: die ersten zwei Buchstaben (oder Ziffern) des Namens, groß geschrieben.
/// Ist das schon vergeben (`taken`, ohne Unterschied der Schreibung), dann der erste mit einem
/// späteren Buchstaben, dann der erste mit einer Ziffer 2…9, dann der erste mit einem
/// beliebigen Buchstaben, dann jedes freie Paar aus A–Z und 0–9. Ohne Buchstaben: „PR“.
/// 🔑 Das Ergebnis ist nie vergeben; ist alles vergeben, ist es LEER („kein freies Kürzel“).
QString suggestShortName(const QString &name, const QStringList &taken);

}  // namespace qtmux::proposal

Q_DECLARE_OPERATORS_FOR_FLAGS(qtmux::proposal::Occasions)
