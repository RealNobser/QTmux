#pragma once

#include "Hierarchy.h"
#include "RoleAudit.h"
#include "RoleEnforce.h"

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <optional>

/// Eine gespeicherte Sicht (QTMUX-210): das Format. Gui-frei, reine Daten. Was beim Wiederherstellen geschieht,
/// rechnet `SavedViewPlan.h`; die Dateien verwaltet `SavedViewStore.h`.
///
/// 🔑 Eine Sicht reist zwischen Rechnern und ist darum eine Eingabe von außen. Zwei Regeln für Texte:
///  - Was nur angezeigt wird (Namen, Gruppen), wird beim Lesen und Schreiben bereinigt (`plaintext::oneLine`).
///    Den Namen der Sicht tippt der Mensch; beim Schreiben wird er darum abgelehnt statt geändert (`nameProblem`).
///  - Was wirkt (Pfad, Programm, Startzeile, Rechner, Benutzer …), wird nie geändert: Bereinigt wäre es etwas
///    anderes als das, was der Mensch gesehen hat. Eine Sitzung, in der so ein Text ein Steuer-, Format- oder
///    Richtungszeichen trägt, fällt darum weg, beim Schreiben wie beim Lesen, und `Result::omitted` nennt sie. Der
///    Rest der Sicht bleibt: Ein Zeilenumbruch im Ordnernamen ist unter Unix erlaubt.
/// Es gibt keine Felder für Vault, Passwörter, MCP-Token und Proxy-Benutzer. Unbekannte Felder liest das Format
/// nicht und schreibt es darum auch nicht zurück; für Einstellungen gilt die Erlaubnisliste `isSettingKey`.
namespace qtmux::savedview {

/// Fassung des Formats. Nur erhöhen, wenn eine ältere Fassung die neue falsch läse.
inline constexpr int kFormatVersion = 1;

/// Grenzen der Eingabe, weit über jedem echten Gebrauch. Schreiben und Lesen prüfen dieselben.
namespace limits {
/// Verläufe machen fast die ganze Datei aus (Base64, also ein Drittel mehr als im Terminal).
inline constexpr qint64 kMaxFileBytes = 64 * 1024 * 1024;
/// Je Bereich, vor Base64. Der Verlauf für den Neustart darf mehr (`safefile::limits::kHistoryDump`), liegt
/// aber je Bereich in einer eigenen Datei; hier teilen sich alle eine.
inline constexpr qint64 kMaxHistoryBytes = 8 * 1024 * 1024;
inline constexpr int kMaxWindows = 256;
inline constexpr int kMaxSessionsPerWindow = 64;
inline constexpr int kMaxSessions = 1024;           ///< in der ganzen Sicht
inline constexpr int kMaxSplitDepth = 32;           ///< Teilungen ineinander
/// Klammertiefe des JSON, geprüft VOR dem Zerlegen: zwei je Teilung, der Rest ist fester Rahmen.
inline constexpr int kMaxJsonDepth = 2 * kMaxSplitDepth + 16;
inline constexpr int kMaxName = 200;                ///< Sicht, Fenster, Gruppe
inline constexpr int kMaxText = 1024;               ///< Rechner, Benutzer, Anschluss, Plugin, Prüfprofil
inline constexpr int kMaxPath = 4096;
inline constexpr int kMaxCommand = 8192;            ///< Programm und Startzeile
inline constexpr int kMaxCollapsedGroups = 512;
inline constexpr int kMaxSettings = 512;
inline constexpr int kMaxSettingText = 64 * 1024;   ///< ein Farbschema liegt als Text darin
inline constexpr int kMaxSettingItems = 256;        ///< Einträge einer Liste
}  // namespace limits

enum class SessionKind { Shell, Ssh, Serial, Plugin };

/// Eine Sitzung: was `SessionModel::sessionConfig` liefert, dazu Zugehörigkeit und Verlauf.
struct SessionEntry {
    QString uid;                    ///< `Session::uid`, je Sicht einmal
    SessionKind kind = SessionKind::Shell;
    QString workingDir;
    QString program;
    QString host;
    int sshPort = 22;
    QString user;
    QString identity;
    QString serialPort;
    int baud = 115200;
    QString pluginId;
    QString pluginType;
    QString agentId;
    QString agentCommand;
    /// Nur, was in eine Startzeile darf (`AgentRegistry::isSafeSessionRef`, `isSafeModelName`); anderes wird leer.
    QString agentSessionRef;
    QString agentModel;

    /// Zugehörigkeit; ohne Wert hängt die Sitzung an keinem Knoten.
    std::optional<hierarchy::NodeRef> node;
    hierarchy::Role role = hierarchy::Role::None;
    QString reviewProfile;

    /// Verlauf wie in `history/<Bereich>.ans`; leer = nicht mitgespeichert.
    QByteArray history;

    bool operator==(const SessionEntry &) const = default;
};

/// Übersetzt den Eintrag von `SessionModel::sessionConfig` und zurück. Unbekannte Schlüssel fallen weg.
/// `nullopt` bei einer Art, die dieses Format nicht kennt.
std::optional<SessionEntry> sessionFromConfig(const QVariantMap &config);
QVariantMap sessionToConfig(const SessionEntry &s);

/// Der Teilungsbaum eines Fensters. Ein Blatt nennt eine Stelle in der Liste daneben (`SavedWindow::sessions`,
/// im Plan `PlannedWindow::panes`), eine Teilung hat mindestens zwei Kinder.
struct Layout {
    int leaf = -1;                  ///< >= 0: Blatt; -1: Teilung
    Qt::Orientation orientation = Qt::Horizontal;
    QList<Layout> children;
    QList<double> sizes;            ///< Anteile, je Kind einer; leer = gleich verteilt

    static Layout pane(int index)
    {
        Layout l;
        l.leaf = index;
        return l;
    }
    bool isLeaf() const { return leaf >= 0; }
    bool operator==(const Layout &o) const;
};

/// Der Baum ohne die Blätter, die `newIndex` mit -1 streicht; die übrigen zeigen danach auf ihre neue Stelle. Eine
/// Teilung mit nur einem Kind fällt zusammen, Anteile bleiben nur, wenn ihre Zahl noch passt. Ohne Blatt: nichts.
std::optional<Layout> reducedLayout(const Layout &layout, const QList<int> &newIndex);

/// Passen die Anteile zu `children` Kindern (Zahl, je 0 bis 1)? Sonst zählen sie nicht.
bool sizesFit(const QList<double> &sizes, qsizetype children);

struct SavedWindow {
    QString name;
    QString group;
    QList<SessionEntry> sessions;   ///< mindestens eine; jede steht genau einmal im Baum
    int activeSession = 0;          ///< aktiver Bereich als Stelle in `sessions`
    Layout layout = Layout::pane(0);
    bool operator==(const SavedWindow &) const = default;
};

/// Ansicht des Hauptfensters.
struct Appearance {
    int sidebarWidth = 0;           ///< 0 = nicht angegeben
    bool sidebarCollapsed = false;
    bool statusBarVisible = true;
    QStringList collapsedGroups;
    QRect geometry;                 ///< Inhalt ohne Rahmen; leer = nicht angegeben. Eingepasst wird beim Anwenden
    bool operator==(const Appearance &) const = default;
};

/// Stufe der Rechte, wie sie beim Speichern stand. Nur zum Anzeigen; nichts ändert sie von selbst.
struct Rights {
    roleaudit::Mode mode = roleaudit::Mode::Log;
    roleenforce::UnknownCaller unknownCaller = roleenforce::UnknownCaller::Allow;
    bool operator==(const Rights &) const = default;
};

struct SavedView {
    QString id;                     ///< Kennung in der Schreibweise von `Session::uid`; daraus der Dateiname
    QString name;
    qint64 createdMs = 0;           ///< Millisekunden seit 1970, UTC
    /// Zufällige Kennung der Installation, von der die Sicht stammt; gleiche Schreibweise. Nie ein Rechnername.
    QString installation;

    QList<SavedWindow> windows;
    int activeWindow = 0;           ///< Stelle in `windows`
    Appearance appearance;

    /// Einstellungen der Erlaubnisliste: Wahrheitswert, Zahl, Text oder Liste von Texten.
    QJsonObject settings;
    /// Familien und Projekte. Zugehörigkeiten stehen NUR an den Sitzungen; Schreiben und Lesen nehmen sie hier
    /// heraus, sonst reisten Sitzungen mit, die nicht zur Sicht gehören.
    std::optional<hierarchy::Hierarchy> structure;
    std::optional<Rights> rights;

    bool operator==(const SavedView &) const = default;
};

/// Neue Kennung für eine Sicht oder eine Installation.
QString newId();
/// Kennung in der Schreibweise, die QTmux selbst schreibt?
bool isId(const QString &id);

/// Darf diese Einstellung in eine Sicht? Aussehen und Bedienung, sonst nichts: kein Zugang, keine Rechte, keine
/// Updates, keine Verbindungen, keine Agenten, keine Standard-Shell (sie startet ein Programm).
bool isSettingKey(const QString &key);
/// Die Erlaubnisliste dahinter: Schlüssel, oder mit `/` am Ende alles darunter.
QStringList settingPatterns();

/// Was beim Schreiben oder Lesen wegfiel, während der Rest der Sicht blieb.
struct Omission {
    enum class What {
        Session,         ///< `key`: Kennung der Sitzung
        History,         ///< nur ihr Verlauf; `key`: Kennung der Sitzung
        Setting,         ///< `key`: Schlüssel der Einstellung
        Project          ///< `key`: Name des Projekts
    };
    What what = What::Session;
    QString key;
    QString window;      ///< Name des Fensters, bei Sitzung und Verlauf
    QString message;     ///< Satz für den Menschen
    bool operator==(const Omission &) const = default;
};

struct Result {
    enum class Error {
        None,
        Empty,           ///< keine Daten
        TooLarge,
        TooDeep,
        NotJson,
        Foreign,         ///< keine Sicht von QTmux
        NewerVersion,    ///< auch: der Aufbau darin stammt aus einer neueren Fassung
        BadVersion,
        Invalid,         ///< falscher Typ, unbekannter Wert, doppelte Kennung …
        TooMany
    };
    Error error = Error::None;
    QString message;     ///< Satz für den Menschen; leer bei Erfolg
    int version = 0;     ///< gelesene Fassung, auch bei `NewerVersion`
    int cleaned = 0;     ///< so viele Texte wurden bereinigt
    QList<Omission> omitted;
    bool ok() const { return error == Error::None; }
};

/// Was am Namen einer Sicht nicht geht; leer = in Ordnung.
QString nameProblem(const QString &name);

/// Schreibt die Sicht. Was sich nicht darstellen lässt, fällt weg und steht in `omitted`. Was hier gelingt, liest
/// `fromJson` wieder, ohne dass noch etwas wegfällt.
/// Bei einem Fehler bleibt `*out` unverändert.
Result toJson(const SavedView &view, QByteArray *out);
/// Liest eine Sicht. Bei einem Fehler bleibt `*out` unverändert.
Result fromJson(const QByteArray &json, SavedView *out);

}  // namespace qtmux::savedview
