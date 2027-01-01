#pragma once

#include "Hierarchy.h"
#include "ProjectProposal.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>

/// Rollensatz für ein Projektverzeichnis (QTMUX-172, Stufe 2, Tranche 5). Ein Handgriff legt
/// für ein Verzeichnis den ganzen Satz passender Sitzungen an: Coordinator, Reviewer, Tester,
/// je mit dem Agenten und dem Modell, das zur Rolle gehört. Worker legt der Coordinator selbst
/// an. Zielbild, Abschnitt „Rollensatz“.
///
/// Gui-frei, zwei Teile:
/// - **Vorlage** (`Template`): welche Rollen mit welchem Agenten, Modell und Zusatzoptionen.
///   Gespeichert je Profil (die Anbindung legt sie in den Einstellungen ab), nicht fest
///   verdrahtet; `defaultTemplate()` ist nur die Auslieferungsvorgabe.
/// - **Plan** (`plan`): rein, aus Verzeichnis, Vorlage, Registry und Aufbau — was angelegt
///   würde und was dagegen spricht. Der Plan ist das, was ein Dialog VOR dem Ausführen zeigt;
///   ausgeführt wird in der Anbindung (kein MCP-Werkzeug, F10: den Aufbau ändert nur der
///   Mensch).
///
/// 🔑 Die Startzeile entsteht nur aus Vorlagen der Registry (`AgentInfo::modelArgs`,
/// `startIdArgs`): Kein Modellname und kein Flag steht hier im Code außer in der
/// Auslieferungsvorgabe. Was ein Agent nicht belegt hat, wird nicht geraten, sondern im Plan
/// genannt.
namespace qtmux::roleset {

using hierarchy::Hierarchy;
using hierarchy::Role;

/// Eine Zeile der Vorlage.
struct Slot {
    Role role = Role::Worker;
    QString agentId;      ///< `AgentInfo::id`
    QString model;        ///< leer = das Modell, mit dem der Agent von selbst startet
    QString extraArgs;    ///< weitere Optionen, durch Leerzeichen getrennt (leer = keine)
    bool operator==(const Slot &) const = default;
};

struct Template {
    QList<Slot> entries;      ///< die Zeilen für ein Projekt
    /// Die Zeile für eine Familie (QTMUX-170): immer der Meta-Coordinator, nur Agent, Modell und
    /// Zusatzoptionen sind wählbar.
    Slot family{Role::MetaCoordinator, QStringLiteral("claude"), {}, {}};
    bool operator==(const Template &) const = default;
};

namespace limits {
inline constexpr int kMaxSlots = 16;
inline constexpr int kMaxTextLength = 256;    ///< Agent, Modell, Zusatzoptionen
inline constexpr qint64 kMaxJsonBytes = 64 * 1024;
}  // namespace limits

/// Fassung der Ablage der Vorlage.
inline constexpr int kTemplateFormatVersion = 1;

/// Auslieferungsvorgabe (Owner 2026-12-21): Coordinator (Claude Code, Opus), Reviewer (Claude
/// Code, Fable), Tester (Claude Code, Opus); an der Familie der Meta-Coordinator wie der Coordinator.
Template defaultTemplate();

/// Ablage der Vorlage als kompaktes JSON.
QByteArray toJson(const Template &t);
/// Liest eine Vorlage; bei einem Fehler bleibt `*out` unverändert und `why` nennt den Grund.
/// Abgelehnt wird, was in keinen Plan dürfte: unbekannte Rolle, eine Rolle, die nicht an ein
/// Projekt gehört (Meta-Coordinator), „ohne Rolle“, zu viele Zeilen, zu lange Texte,
/// Zeichen, die nicht in eine Startzeile dürfen. Fehlt `family` (Vorlage von vorher), gilt dafür
/// die Auslieferungsvorgabe.
bool fromJson(const QByteArray &json, Template *out, QString *why = nullptr);

/// Darf diese Zeichenkette als Zusatzoptionen in eine Startzeile? Nur Buchstaben, Ziffern,
/// Leerzeichen und `- _ = . / : , @ +`. Alles andere (Anführungszeichen, `; | & $ \``,
/// Zeilenumbrüche) wird nicht in eine Shell geschrieben.
bool isSafeExtraArgs(const QString &args);

// --- Plan ---------------------------------------------------------------------

/// Zugang zur Umgebung, für Tests austauschbar.
struct Environment {
    std::function<bool(const QString &dir)> isDirectory;
    /// Ist das Kommando des Agenten aufrufbar (im Suchpfad)?
    std::function<bool(const QString &command)> isInstalled;
    /// Eine frische Gesprächskennung, die QTmux dem Agenten vorgibt.
    std::function<QString()> newRef;
    /// Laufende Sitzungsnummer zu einer Kennung (-1 = läuft nicht), für die Texte.
    std::function<int(const QString &uid)> sessionNumber;
    /// Namen, die Fenster schon tragen: Ein neues heißt nie wie ein vorhandenes.
    std::function<QStringList()> windowNames;
    proposal::GitSource git;
    /// Der echte Zugang: Platte, Suchpfad, UUID, Git über `GitSource::disk()`.
    static Environment disk();
};

/// Was gegen den Plan oder eine seiner Zeilen spricht.
enum class Problem {
    NoDirectory,         ///< das Verzeichnis gibt es nicht (oder es ist keins)
    HomeOrRoot,          ///< Heimatverzeichnis oder Dateisystemwurzel: kein Projektverzeichnis
    EmptyTemplate,       ///< die Vorlage hat keine Zeile
    LimitReached,        ///< die Höchstzahl des Projekts würde überschritten
    NothingToCreate,     ///< jede Zeile ist übersprungen
    CoordinatorExists,   ///< das Projekt hat schon einen Coordinator (Zeile übersprungen)
    AgentUnknown,        ///< die Registry kennt den Agenten nicht (Zeile übersprungen)
    AgentNotInstalled,   ///< QTmux findet das Kommando nicht im eigenen PATH (nur Hinweis, die Zeile startet)
    BadModel,            ///< das Modell darf nicht in eine Startzeile (Zeile übersprungen)
    BadExtraArgs,        ///< die Zusatzoptionen dürfen nicht in eine Startzeile (Zeile übersprungen)
    ModelNotSettable,    ///< der Agent belegt keine Modellangabe: startet mit seinem eigenen Modell
    MetaCoordinatorExists,   ///< die Familie hat schon einen Meta-Coordinator (Zeile übersprungen)
    NoFamily,            ///< die Familie gibt es nicht
    ChooseDirectory,     ///< kein Verzeichnis genannt und keines vorzuschlagen
    NoStartId            ///< der Agent nimmt keine vorgegebene Kennung: nach einem Neustart nicht exakt
};
QString problemKey(Problem p);

struct Issue {
    Problem kind = Problem::NoDirectory;
    int slot = -1;        ///< Zeile der Vorlage, -1 = der ganze Plan
    QString detail;       ///< Zahl, Kommando oder Sitzungsnummer, je nach Art
    /// Verhindert das Ausführen insgesamt (sonst: die Zeile wird übersprungen bzw. nur
    /// gewarnt).
    bool blocking = false;
    bool operator==(const Issue &) const = default;
};
/// Lesbarer Satz zu einem Befund (übersetzt, Kontext „qtmux::roleset“).
QString issueText(const Issue &i);

struct PlannedSession {
    int slot = -1;
    Role role = Role::Worker;
    QString agentId;
    QString model;
    QString extraArgs;    ///< Zusatzoptionen der Zeile; der Mensch sieht sie vor dem Anlegen
    QString title;        ///< Vorschlag für den Namen des Windows („QT Coordinator“)
    QString baseLine;     ///< Startzeile ohne vorgegebene Kennung (für den Abdruck)
    QString startLine;    ///< abzusetzende Zeile (mit vorgegebener Kennung, wo der Agent sie nimmt)
    QString ref;          ///< vorgegebene Gesprächskennung, leer = keine
    bool skipped = false; ///< wird nicht angelegt (Grund in `Plan::issues` mit dieser `slot`)
    bool operator==(const PlannedSession &) const = default;
};

/// Die Sitzung, aus der heraus der Mensch den Satz anlegt (QTMUX-209).
struct Origin {
    QString uid;            ///< leer = es gibt keine
    bool exists = false;    ///< steht noch in QTmux
    QString workingDir;     ///< leer = nicht bekannt
};
/// Was mit ihr geschieht. Sie wird höchstens Mitglied ohne Rolle; ein vorhandener Platz bleibt, wie er ist.
struct PlannedOrigin {
    enum class Outcome { None, Joins, Gone, HasPlace, NoDirectory, OtherDirectory, LimitReached };
    QString uid;
    Outcome outcome = Outcome::None;
    hierarchy::NodeRef place;   ///< bei `HasPlace`
    QString detail;             ///< bei `HasPlace` Name des Projekts oder der Familie, bei `LimitReached` die Zahl
    bool joins() const { return outcome == Outcome::Joins; }
};
/// Der Satz dazu; `label` nennt die Sitzung. Leer ohne Ausgangssitzung.
QString originText(const PlannedOrigin &o, const QString &label);

struct Plan {
    QString dir;                        ///< normalisiert
    /// J8: Netzpfad (`//server/…` oder `\\server\…`): Der Plan fasst ihn nicht an, denn schon das
    /// Nachsehen kann lange warten und meldet den Benutzer am fremden Rechner an. Ob es ihn gibt, zeigt
    /// sich erst beim ausdrücklichen Anlegen. ⚠️ Erkannt wird die Schreibweise: Ein verbundenes
    /// Laufwerk (`Z:`), eine eingehängte Freigabe (`/Volumes/…`) oder eine Verknüpfung dorthin sieht
    /// aus wie ein lokaler Pfad und wird angesehen; Repository und Worktrees liest QTmux dort nie.
    bool dirUnchecked = false;
    bool projectExists = false;
    QString projectId;                  ///< bei `projectExists`
    QString name;                       ///< Vorschlag bzw. Name des vorhandenen Projekts
    QString shortName;
    QString familyId;                   ///< nur beim Rollensatz für eine Familie (`planFamily`)
    QString familyName;                 ///< Familie des vorhandenen Projekts (leer = ohne, oder neu)
    QList<hierarchy::ProjectDir> dirs;  ///< nur bei neuem Projekt
    QList<PlannedSession> sessions;     ///< je Zeile der Vorlage eine, in Reihenfolge
    QList<Issue> issues;
    PlannedOrigin origin;               ///< nur beim Rollensatz für ein Projekt

    /// Ausführbar: kein blockierender Befund und mindestens eine Zeile, die angelegt wird.
    bool executable() const;
    int createCount() const;
    /// Abdruck ohne die zufälligen Kennungen: Hat sich zwischen Anzeige und Ausführen etwas
    /// geändert, unterscheidet er sich. Die Ausgangssitzung zählt mit ihrer Kennung, nie mit ihrem Titel.
    QByteArray fingerprint() const;
};

/// Der Satz dazu für den Dialog („Netzpfad, wird erst beim Anlegen geprüft.“).
QString uncheckedDirText();
/// Der Plan. Rein; ändert nichts und fasst keinen Netzpfad an.
Plan plan(const QString &dir, const Template &tpl, const Hierarchy &h, const Environment &env, const Origin &origin = {});

/// Benennt die Sitzungen des Plans neu: Kürzel (an einer Familie ihr Name) und Rolle, bei Bedarf
/// hochgezählt („KI Reviewer 2“), bis der Name weder in `env.windowNames` noch im Plan vorkommt.
/// `plan` tut es selbst; noch einmal nötig, wenn der Mensch das Kürzel geändert hat.
void nameSessions(Plan *p, const Environment &env);

/// Rollensatz für eine Familie: eine Sitzung, der Meta-Coordinator, in `dir`. Leeres `dir` = der
/// Vorschlag (`familyDirectory`). Das Heimatverzeichnis und die Wurzel sind hier erlaubt, aber
/// genannt: Vorgeschlagen werden sie nie, wählen darf sie der Mensch.
Plan planFamily(const QString &familyId, const QString &dir, const Template &tpl, const Hierarchy &h,
                const Environment &env);
/// Das gemeinsame Elternverzeichnis der Projektverzeichnisse der Familie (Worktrees zählen nur,
/// wenn ein Projekt sonst nichts nennt). Leer, wenn es keines gibt oder es das Heimatverzeichnis, ein
/// Verzeichnis darüber oder die Wurzel wäre. Fasst keinen Netzpfad an.
QString familyDirectory(const Hierarchy &h, const QString &familyId, const Environment &env);

}  // namespace qtmux::roleset
