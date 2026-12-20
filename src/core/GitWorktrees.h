#pragma once

#include <QList>
#include <QString>

/// Git-Wurzel und Arbeitsbäume eines Verzeichnisses (QTMUX-167, Grundlage für den
/// Projektvorschlag). Gui-frei, ohne git-Prozess: Es werden nur die kleinen Dateien gelesen,
/// die git selbst als Zeiger anlegt (`.git`-Datei, `commondir`, `worktrees/*/gitdir`, bei
/// Bedarf `config`), wie in `GitInfo`.
///
/// Begriffe:
/// - **Arbeitsbaum** (`workTreeRoot`): das Verzeichnis, in dem das gefragte Verzeichnis liegt
///   und in dem `.git` steht. In einem Worktree ist das der Worktree, nicht das Haupt-Repo.
/// - **Gemeinsames Git-Verzeichnis** (`commonDir`): Objekte und Refs des Repositories. Ein
///   Worktree hat ein eigenes Git-Verzeichnis `<common>/worktrees/<name>` mit der Datei
///   `commondir`, die dorthin zurückzeigt.
/// - **Hauptwurzel** (`mainRoot`): der Arbeitsbaum, dem das gemeinsame Git-Verzeichnis gehört.
///   Sie ist die Kennung eines Repositories für den Projektvorschlag; alle Worktrees haben
///   dieselbe Hauptwurzel. Bei einem bare-Repository ist es das bare-Verzeichnis selbst.
///
/// 🔑 Ein **Submodul** ist ein eigenes Repository. Seine `.git`-Datei zeigt nach
/// `<super>/.git/modules/<name>`, dort liegt aber KEIN `commondir`. Daran wird es von einem
/// Worktree unterschieden: Die Hauptwurzel ist dann das Submodul-Verzeichnis selbst, die Suche
/// steigt nicht zum Superprojekt hoch.
///
/// 🔴 Der Inhalt von `.git`, `commondir`, `gitdir` und `config` ist Eingabe von außen (ein
/// entpacktes Archiv, ein fremdes Repo). Gelesen wird nur über `safefile::read` mit kleinen
/// Grenzen (`limits` unten): Ein Gerät, ein FIFO oder eine übergroße Datei an dieser Stelle
/// macht das Ergebnis ungültig, blockiert aber nicht und frisst keinen Speicher. Zeiger auf
/// Netzpfade (`//host/…`, `\\host\…`) werden nicht verfolgt, wie in `GitInfo`.
namespace qtmux::gitrepo {

/// Obergrenzen an EINER Stelle.
namespace limits {
/// `.git`-Datei, `commondir`, `worktrees/*/gitdir`: je eine Zeile mit einem Pfad. 8 KiB fassen
/// jeden Pfad, den ein Dateisystem erlaubt (PATH_MAX 4096), mit Vorsatz und Zeilenende.
inline constexpr qint64 kPointerFile = 8 * 1024;
/// `config` des gemeinsamen Git-Verzeichnisses. Echte Dateien liegen bei wenigen KiB; auch mit
/// vielen Remotes und Zweigen bleibt eine Datei unter 1 MiB.
inline constexpr qint64 kConfigFile = 1024 * 1024;
/// Einträge unter `<common>/worktrees/`. Mehr als ein paar Dutzend hat niemand; die Grenze
/// schützt vor einem Verzeichnis mit Millionen Einträgen (jeder kostet eine Dateilesung).
inline constexpr int kMaxWorkTrees = 512;
/// Ebenen der Aufwärtssuche. Greift nur bei sehr tiefen Pfaden (oder einem Ring); dann meldet
/// `locate` einen Fehlergrund statt still „kein Repository“.
inline constexpr int kMaxDepth = 128;
}  // namespace limits

/// Art eines Arbeitsbaums.
enum class TreeKind {
    Main,    ///< die Hauptwurzel (bei bare: das bare-Verzeichnis)
    Linked   ///< ein mit `git worktree add` angelegter Arbeitsbaum
};

/// Wo liegt ein Verzeichnis im Repository? Alle Pfade sind normalisiert (`normalizePath`).
struct Location {
    bool valid = false;        ///< false = kein Repository oder kaputter Zeiger (s. `error`)
    QString error;             ///< leer, wenn kein Repo gefunden wurde oder alles gut ist; sonst der Grund
    bool bare = false;         ///< bare-Repository: kein Arbeitsbaum, `workTreeRoot` leer
    TreeKind kind = TreeKind::Main;  ///< ist `workTreeRoot` die Hauptwurzel oder ein Worktree?
    bool submodule = false;    ///< Git-Verzeichnis unter `…/.git/modules/` oder `…/.git/worktrees/<n>/modules/`
    QString workTreeRoot;      ///< Arbeitsbaum, in dem das Verzeichnis liegt
    QString gitDir;            ///< eigenes Git-Verzeichnis (bei einem Worktree `<common>/worktrees/<n>`)
    QString commonDir;         ///< gemeinsames Git-Verzeichnis
    QString mainRoot;          ///< Hauptwurzel; leer, wenn sie sich nicht bestimmen lässt (s. `error`)
};

/// Ein Arbeitsbaum des Repositories.
struct WorkTree {
    QString path;              ///< normalisiert; bei einem fortgefallenen Worktree der zuletzt bekannte Pfad
    TreeKind kind = TreeKind::Main;
    bool exists = false;       ///< gibt es das Verzeichnis noch?
    bool operator==(const WorkTree &o) const {
        return path == o.path && kind == o.kind && exists == o.exists;
    }
};

/// Ergebnis von `workTrees`.
struct WorkTreeList {
    QList<WorkTree> trees;     ///< zuerst die Hauptwurzel, dann die Worktrees nach Pfad sortiert
    bool truncated = false;    ///< `limits::kMaxWorkTrees` erreicht, weitere Einträge nicht gelesen
};

/// Normalisiert einen Pfad für Vergleiche: Symlinks aufgelöst, wenn es den Pfad gibt; sonst wird
/// der längste vorhandene Elternteil aufgelöst und der Rest angehängt. Nie ein Schrägstrich am
/// Ende (außer bei der Wurzel).
/// ⚠️ Groß- und Kleinschreibung bleibt, wie sie ist; auf einem Dateisystem, das sie nicht
/// unterscheidet, können zwei Schreibweisen desselben Ordners verschieden aussehen.
QString normalizePath(const QString &path);

/// Wo liegt `dir` im Repository? Sucht von `dir` aufwärts nach `.git` (Verzeichnis oder Datei)
/// oder einem bare-Repository, wie `GitInfo::forDirectory`.
Location locate(const QString &dir);

/// Alle Arbeitsbäume des Repositories, zu dem `loc` gehört: die Hauptwurzel und jeder Eintrag
/// unter `<commonDir>/worktrees/*/gitdir`, je mit der Angabe, ob es das Verzeichnis noch gibt.
/// Ein Eintrag, dessen `gitdir` fehlt oder unlesbar ist, wird übersprungen; zwei Einträge mit
/// demselben Ziel erscheinen einmal. Die Grenze `kMaxWorkTrees` zählt jeden Eintrag, auch Dateien.
WorkTreeList workTrees(const Location &loc);

}  // namespace qtmux::gitrepo
