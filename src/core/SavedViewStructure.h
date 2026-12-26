#pragma once

#include "FamilyRules.h"
#include "Hierarchy.h"
#include "ProjectDraft.h"
#include "SavedView.h"
#include "SavedViewPaths.h"
#include "TaskBook.h"

/// Aufbau einer gespeicherten Sicht gegen den hiesigen (QTMUX-210): vergleichen, und auf Wahl des Menschen einen neuen
/// Aufbau rechnen. Reine Werte; geschrieben wird allein über `HierarchyStore::commit` bzw. `commitSetup`.
///
/// 🔑 Übernehmen fügt hinzu oder ändert Familien und Projekte. Es entfernt keine, und Zugehörigkeiten von Sitzungen
/// fasst es nicht an. Die Stufe der Rechte wird verglichen; der Ausgang hat kein Feld, mit dem man sie ändern könnte.
namespace qtmux::savedview {

enum class Match {
    Equal,
    MissingHere,
    Differs,
    Conflict                        ///< wird nie übernommen, auch wenn gewählt
};

/// Ein Unterschied. `here` und `there` (Sicht) stehen im Wortlaut.
struct Difference {
    enum class What {
        Name, ShortName,
        Family,                     ///< Namen der Familien; leer = ohne Familie
        Release,                    ///< `next-higher`, `human-only`
        MaxSessions,
        DirectoryOnlyHere, DirectoryOnlyThere,
        DirectoryKind,              ///< `git-root`, `worktree`
        DirectoryOrder,             ///< bei allen Reihenfolgen: je Zeile ein Eintrag
        StepOnlyHere, StepOnlyThere, ///< Text: die Prüfanweisung; Art und Prüfprofil stehen im Projekt
        StepName, StepProfile, StepInstructions, StepOrder,
        ProfileOnlyHere, ProfileOnlyThere, ///< Text: die Beschreibung
        ProfileName, ProfileDescription, ProfileOrder,
        Other                       ///< ungleich, ohne dass ein Punkt darüber es nennt
    };
    What what = What::Other;
    QString id;                     ///< Kennung des Schritts bzw. Prüfprofils, bei Verzeichnissen der Pfad
    QString subject;                ///< sein Name (hier, sonst in der Sicht)
    QString here;
    QString there;
    bool operator==(const Difference &) const = default;
};

struct Conflict {
    enum class Kind {
        Directory,                  ///< ein anderes Projekt hier hat dasselbe Verzeichnis; `detail`: Pfad in der Sicht
        FamilyName,                 ///< eine andere Familie heißt so (hier oder weiter vorn in der Sicht)
        BadName,                    ///< Name, den die Regeln des Aufbaus ablehnen; `detail`: der Grund
        FamilyUnavailable,          ///< die Familie des Projekts gibt es hier nicht, und sie lässt sich nicht übernehmen
        StepMeansOther              ///< derselbe Schritt verlangt andere Prüfer; alte Urteile gälten sonst für ihn
    };
    Kind kind = Kind::Directory;
    QString id;                     ///< Kennung des anderen Projekts bzw. der Familie, des eigenen Schritts
    QString name;                   ///< dessen Name
    QString detail;
    bool operator==(const Conflict &) const = default;
};

struct FamilyComparison {
    QString id;
    Match match = Match::Equal;
    hierarchy::Family here;         ///< leer bei `MissingHere`
    hierarchy::Family there;
    QList<Difference> differences;
    QList<Conflict> conflicts;
};

struct ProjectComparison {
    QString id;
    Match match = Match::Equal;
    hierarchy::Project here;
    hierarchy::Project there;
    QList<Difference> differences;  ///< auch bei `Conflict`, wenn es das Projekt hier gibt
    QList<Conflict> conflicts;
    /// Familie, die es hier noch nicht gibt: Sie muss mit übernommen werden. Sonst leer.
    QString needsFamily;

    // Nur bei `Differs`: was die Übernahme dieses einen Projekts für offene Aufträge und Prüfer bedeutet.
    /// Wie in den Projekteinstellungen (`projectdraft::consequences`).
    projectdraft::Consequences consequences;
    /// Bei anderer Familie zusätzlich, wie beim Umzug dort (`familyrules::impactBetween`). Hier auch Familien-Aufträge.
    familyrules::Impact familyImpact;
    /// Reviewer, die ein Prüfprofil tragen, das in der Sicht anders heißt: Name dort → Sitzungen. Sie behalten den
    /// alten, denn Zugehörigkeiten ändert die Übernahme nicht.
    QList<QPair<QString, QStringList>> keepOldProfile;
};

/// Vergleich der Stufe der Rechte. Nur Auskunft.
struct RightsComparison {
    enum class Relation {
        NotSaved,                   ///< die Sicht nennt keine
        Same,
        Stricter,                   ///< die Sicht ist strenger
        Weaker,
        Mixed                       ///< in einem Punkt strenger, im anderen schwächer
    };
    Relation relation = Relation::NotSaved;
    Rights here;
    std::optional<Rights> there;
};
RightsComparison compareRights(const std::optional<Rights> &there, const Rights &here);

struct StructureInput {
    hierarchy::Hierarchy here;
    Rights rights;
    /// Auftragsbuch hier; ohne gibt es keine Aufträge. Muss nur während des Aufrufs leben.
    const taskbook::Book *book = nullptr;
    qint64 nowMs = 0;
    /// Für den Vergleich von Verzeichnissen. Nie für einen Netzpfad oder einen Pfad vom anderen System gerufen.
    hierarchy::PathNormalizer normalize = hierarchy::diskNormalizer;
    /// Das eigene System. Nur ein Test setzt ein anderes, damit beide Richtungen auf jedem Rechner laufen.
    PathSystem system = hostSystem();
};

struct StructureComparison {
    QList<FamilyComparison> families;   ///< in der Reihenfolge der Sicht
    QList<ProjectComparison> projects;
    RightsComparison rights;
    /// Hier gibt es weder Familien noch Projekte noch Zugehörigkeiten: Die Übernahme wäre der erste Aufbau
    /// (`HierarchyStore::commitSetup`).
    bool nothingHere = false;
    /// Abdruck von allem, wovon das Ergebnis abhängt: beide Aufbauten und die Folgen samt betroffener Aufträge.
    QByteArray stamp;
};
StructureComparison compareStructure(const SavedView &view, const StructureInput &input);

/// Kennungen, die der Mensch zum Übernehmen gewählt hat. Ohne Wahl ändert sich nichts.
struct StructureChoice {
    QStringList families;
    QStringList projects;
};

struct StructureAdoption {
    enum class Error {
        None,
        Changed,                    ///< seit dem Vergleich hat sich etwas geändert; `comparison` ist der neue
        UnknownChoice,              ///< gewählt ist etwas, das der Vergleich nicht nennt
        FamilyNotChosen,            ///< ein Projekt braucht eine Familie, die nicht mit gewählt ist
        Refused                     ///< der Aufbau nimmt eine Stelle nicht an, oder zwei gewählte Projekte haben dasselbe Verzeichnis
    };
    Error error = Error::None;
    QString message;                ///< Satz für den Menschen; leer bei Erfolg
    /// Der neue Aufbau; bei einem Fehler und ohne wirksame Wahl der hiesige.
    hierarchy::Hierarchy structure;
    QStringList conflicts;          ///< gewählt, aber wegen eines Konflikts übergangen
    StructureComparison comparison; ///< frisch gerechnet, auch bei einem Fehler
    bool ok() const { return error == Error::None; }
};
/// Rechnet den neuen Aufbau. `seen` ist der Vergleich, den der Mensch vor sich hatte; `input` der Stand von jetzt. Alles
/// oder nichts.
StructureAdoption adoptStructure(const SavedView &view, const StructureInput &input, const StructureComparison &seen,
                                 const StructureChoice &choice);

}  // namespace qtmux::savedview
