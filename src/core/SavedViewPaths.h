#pragma once

#include "SavedView.h"

#include <functional>

/// Ordner einer gespeicherten Sicht auf einem anderen Rechner (QTMUX-210): alter Anfang → neuer Anfang. Reine Rechnung;
/// ob es einen Ordner gibt, sagt der Aufrufer.
///
/// 🔑 Eine Sicht kann von einem anderen System stammen. Zerlegt wird darum nach der Form des Pfads und nicht mit
/// `QDir`, das nur die des eigenen Rechners kennt.
namespace qtmux::savedview {

enum class PathSystem {
    Unknown,                        ///< relativ, oder `//server/…` (beide Systeme schreiben das)
    Posix,                          ///< beginnt mit `/`
    Windows                         ///< Laufwerk oder `\\server`; Groß- und Kleinschreibung zählt nicht
};
PathSystem systemOf(const QString &path);
/// System, auf dem QTmux gerade läuft.
PathSystem hostSystem();

/// Darf man nach diesem Pfad hier fragen? Nicht nach einem Netzpfad (schon die Frage spräche den Server an) und nicht
/// nach einem Pfad vom anderen System: Den läse dieses als relativen oder als etwas auf dem eigenen Laufwerk.
bool mayAskFor(const QString &path, PathSystem host = hostSystem());
/// Führt schon die Frage nach diesem Pfad zu einem anderen Rechner? Netzpfade; in einer Sicht von außen (`outside`) auch
/// alles unter `/net/`: Dort hängt autofs den Rechner ein, dessen Name im Pfad steht.
/// Rechnet nur mit dem Text; Verknüpfungen löst `viewtravel::Folders` auf.
bool reachesOut(const QString &path, bool outside);

/// Zum Vergleich: ohne `.`, `..`, doppelte und schließende Trenner, bei Windows klein und mit `/`. Rein aus dem Text.
QString pathKey(const QString &path);

struct FolderRule {
    QString from;
    QString to;
    bool operator==(const FolderRule &) const = default;
};
/// Was an den Regeln nicht geht, ein Satz für den Menschen; leer = in Ordnung.
QString rulesProblem(const QList<FolderRule> &rules);

/// Der Pfad nach der Regel mit dem längsten passenden Anfang. Es gilt eine Regel, ihr Ergebnis wird nicht noch einmal
/// ersetzt. Passt keine, kommt der Pfad unverändert zurück; `nullopt`, wenn eine passt, das Ergebnis aber nicht geht
/// (zu lang, oder ein Name mit `\`, der unter Windows zwei Ordner ergäbe). Setzt geprüfte Regeln voraus.
std::optional<QString> replacedFolder(const QString &path, const QList<FolderRule> &rules);
/// Dasselbe für viele Pfade: Die Regeln werden einmal zerlegt.
std::function<std::optional<QString>(const QString &)> folderReplacer(const QList<FolderRule> &rules);

struct FolderReplacement {
    struct Change {
        QString sessionUid;         ///< leer bei einem Projektverzeichnis
        QString projectId;          ///< leer bei einer Sitzung
        QString from;
        QString to;
        bool operator==(const Change &) const = default;
    };
    /// Liegt unter einem alten Anfang und blieb, wie es war.
    struct Untouched {
        QString sessionUid;
        QString projectId;
        QString field;              ///< `workingDir`, `program`, `agentCommand`, `identity` oder `dirs`
        QString text;               ///< im Wortlaut
        bool operator==(const Untouched &) const = default;
    };
    QString problem;                ///< Satz für den Menschen; nicht leer = nichts ersetzt
    SavedView view;
    QList<Change> changes;
    QList<Untouched> untouched;
};
/// Ersetzt die Arbeitsverzeichnisse der Shells und die Verzeichnisse der Projekte. Programm, Startzeile und
/// SSH-Schlüssel ändert sie nie, sondern nennt sie; gesucht wird dort im Text, `~` und Variablen löst niemand auf.
FolderReplacement replaceFolders(const SavedView &view, const QList<FolderRule> &rules);

/// Ordner, die es hier nicht gibt, zusammengefasst als Vorschlag für `FolderRule::from`.
struct MissingFolders {
    struct Group {
        QString beginning;          ///< gemeinsamer Anfang; bei einem Ordner er selbst
        QStringList folders;        ///< wie in der Sicht
        bool operator==(const Group &) const = default;
    };
    QList<Group> groups;            ///< in der Reihenfolge der Sicht: erst Sitzungen, dann Projekte
    QStringList notAsked;           ///< Netzpfade
};
/// Womit `missingFolders` fragt.
struct FolderQuestions {
    /// Der oberste Ordner des Pfads, den es nicht gibt; leer, wenn alle da sind. Gerufen nur für Pfade, die `mayAskFor`
    /// erlaubt; vom anderen System gilt jeder als fehlend.
    std::function<QString(const QString &)> topMissing;
    std::function<bool()> giveUp;   ///< ja = Suche beenden mit dem, was da ist; leer = nie
    bool outside = false;           ///< wie bei `reachesOut`
    PathSystem host = hostSystem();
};
MissingFolders missingFolders(const SavedView &view, const FolderQuestions &ask);

}  // namespace qtmux::savedview
