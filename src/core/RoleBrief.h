#pragma once

#include "Hierarchy.h"
#include "RoleAudit.h"

#include <QByteArray>
#include <QFlags>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>

#include <functional>
#include <optional>

/// Rollenbrief (QTMUX-167, Stufe 2, Tranche 5): Jede Sitzung mit Rolle erfährt von selbst,
/// welche Rolle sie hat, zu welchem Projekt (oder welcher Familie) sie gehört, an wen sie
/// meldet, wer sonst beteiligt ist und wie sie meldet. Zielbild, Abschnitt „Rollenbrief“.
///
/// Gui-frei, reine Funktionen über dem Bestand aus `Hierarchy`. Was der Kern nicht weiß (welche
/// Sitzung gerade unter welcher Nummer läuft), reicht die Anbindung als Funktion herein.
///
/// 🔑 Der Brief ist Kontext, keine Sperre. Er verspricht nichts, was die Regel
/// (`RoleAccess.h`) nicht gibt, und nennt nur, was die Sitzung ohnehin kennen darf (F15: die
/// Beteiligten aus `teamOf`, je Rolle und Sitzungsnummer, keine Titel).
///
/// 🔑 Ohne Zugehörigkeit, an einem Knoten „ohne Rolle“ (F9) oder ohne Bestand gibt es KEINEN
/// Brief (leerer Text): Dann ändert sich gegenüber heute nichts, auf keinem der Wege.
///
/// Drei Wege nutzen ihn (Zielbild): beim Verbinden (Anweisungstext des MCP-Servers), beim
/// Beginn eines Gesprächs (Hook des Agenten, Vorlage `AgentInfo::startContextFormat`) und bei
/// Änderungen im Betrieb (Nachricht, `changesBetween` und `Throttle` hier). Der vierte Weg,
/// auf Abruf, sind `whoami` und `list_team`.
namespace qtmux::rolebrief {

using hierarchy::Hierarchy;
using hierarchy::NodeRef;
using hierarchy::Role;

/// Laufende Sitzungsnummer zu einer dauerhaften Kennung; -1 = läuft gerade nicht.
using SessionNumber = std::function<int(const QString &sessionUid)>;

/// So viele übrige Beteiligte nennt der Brief einzeln, der Rest erscheint als Zahl („und 3
/// weitere“). Hält den Brief kurz; die volle Liste liefert `list_team`.
inline constexpr int kMaxOthers = 12;
/// Richtwert für die Länge (Zeichen) bei voll besetzter Liste. Ein Test hält ihn fest.
inline constexpr int kMaxBriefChars = 1200;
/// Dazu höchstens so viel für die Beschreibung des Prüfprofils. Sie verdrängt keinen Beteiligten.
inline constexpr int kMaxProfileChars = 500;

/// Eine genannte Sitzung.
struct Party {
    QString uid;
    Role role = Role::None;
    NodeRef node;
    int number = -1;              ///< laufende Sitzungsnummer, -1 = läuft nicht
    QString nodeShortName;        ///< Kürzel des Projekts, wenn der Knoten ein anderer ist als der eigene
    bool operator==(const Party &) const = default;
};

/// Was der Brief sagt, als Daten (der Text entsteht in `render`).
struct Facts {
    bool present = false;         ///< false = kein Brief (ohne Zugehörigkeit oder ohne Rolle)
    QString sessionUid;
    Role role = Role::None;
    NodeRef node;
    bool nodeExists = false;
    QString nodeName;             ///< Name des Projekts bzw. der Familie
    QString shortName;            ///< Kürzel des Projekts
    QString familyName;           ///< Familie des Projekts (leer = ohne Familie)
    QString reviewProfile;
    /// Beschreibung des Prüfprofils (QTMUX-187), vom Menschen in den Projekteinstellungen gesetzt. Eine
    /// je Wortlaut: An der Familie kann dasselbe Prüfprofil in mehreren Projekten beschrieben sein.
    QStringList profileDescriptions;
    int ownNumber = -1;

    /// Wohin die Kette führt.
    enum class Up {
        Sessions,     ///< an `superiors` (bei mehrfach besetzter Stelle an jede, F8)
        Human,        ///< über der Sitzung steht kein Agent: an den Menschen
        Vacant,       ///< die zuständige Stelle ist unbesetzt
        Unclear       ///< Zugehörigkeit unvollständig (Knoten fehlt, Rolle am falschen Ort …)
    };
    Up up = Up::Human;
    bool severalSuperiors = false;
    QList<Party> superiors;
    QList<Party> others;          ///< ohne sich selbst und ohne `superiors`, höchstens `kMaxOthers`
    int othersOmitted = 0;
    /// Geltende Stufe der Rechte (QTMUX-213); ohne Wert nennt der Brief keine.
    std::optional<roleaudit::Mode> mode;

    bool operator==(const Facts &) const = default;
};

/// Die Fakten des Briefs für eine Sitzung. `number` darf leer sein (dann gilt jede als „läuft
/// nicht“).
Facts factsFor(const Hierarchy &h, const QString &sessionUid, const SessionNumber &number = {},
               std::optional<roleaudit::Mode> mode = {});

/// Der Brief als Text in der Sprache des installierten Übersetzers (Kontext
/// „qtmux::rolebrief“). Leer, wenn `!f.present`.
QString render(const Facts &f);

/// `render(factsFor(…))`.
QString briefFor(const Hierarchy &h, const QString &sessionUid, const SessionNumber &number = {},
                 std::optional<roleaudit::Mode> mode = {});

/// Grundlage des Zustellstands (N9, Nachbesserung Tranche 5): der Brief ohne Laufzeit (keine
/// Sitzungsnummern, kein „läuft gerade nicht“), ohne die übrigen Beteiligten, ohne die Stufe der
/// Rechte (sie zu ändern schickt niemandem einen Brief; die nächste Auskunft nennt sie) und ohne die
/// Familie eines Projekts. Ändert sich
/// genau dann, wenn eine Sitzung den vollen Brief neu bekommt (`needsFullBrief`): Eine reine
/// Änderung im Team lässt den Stand „erreicht“, ein Neustart einer Nachbarsitzung auch. Leer,
/// wenn es keinen Brief gibt.
QString basisFor(const Hierarchy &h, const QString &sessionUid);

/// Entfernt Steuerzeichen, Zeilenumbrüche und Richtungszeichen aus einem fremden Namen, bevor
/// er in einen Brief kommt (N8): Ein Projektname darf keine Zeile anfangen, die wie eine
/// Anweisung von QTmux aussieht.
QString cleanName(const QString &name);

/// Anzeigename einer Rolle (übersetzt), wie im Entwurf.
QString roleName(Role r);

// --- Änderungen im Betrieb (Weg 3) -------------------------------------------

/// Warum eine Sitzung einen neuen Brief braucht.
enum class ChangeKind : unsigned {
    None = 0,
    Added = 1u << 0,           ///< hat jetzt eine Rolle, vorher keine (oder keine Zugehörigkeit)
    Removed = 1u << 1,         ///< hatte eine Rolle, jetzt keine mehr
    RoleChanged = 1u << 2,     ///< andere Rolle oder anderes Prüfprofil
    PlaceChanged = 1u << 3,    ///< anderer Knoten, oder Name oder Kürzel des Knotens geändert
    SuperiorChanged = 1u << 4, ///< die Stelle, an die sie meldet, ist eine andere
    PeersChanged = 1u << 5,    ///< die übrigen Beteiligten (Kennung oder Rolle) sind andere
    FamilyChanged = 1u << 6    ///< die Familie des eigenen Projekts ist eine andere oder heißt anders
};
Q_DECLARE_FLAGS(ChangeKinds, ChangeKind)

struct Change {
    QString sessionUid;
    ChangeKinds kinds;
    bool operator==(const Change &) const = default;
};

/// Welche Sitzungen betrifft der Wechsel von Aufbau `before` nach Aufbau `after`? Verglichen
/// wird je Sitzung, was ihr Brief über den Aufbau sagt (ohne Sitzungsnummern: die sind
/// Laufzeit, kein Aufbau). Nach Kennung sortiert; Sitzungen ohne Rolle vorher und nachher
/// erscheinen nie.
QList<Change> changesBetween(const Hierarchy &before, const Hierarchy &after);

/// Braucht die Sitzung den vollen Brief neu? Ja bei jeder Änderung an der eigenen Rolle, am
/// eigenen Knoten oder an der Stelle darüber; nein bei einer reinen Änderung im Team (N3) und
/// wenn nur die Familie des Projekts wechselt (E5: Ein Worker behält Rolle und Vorgesetzten;
/// beim Coordinator ändert sich dabei die Stelle darüber, er bekommt den Brief deshalb).
bool needsFullBrief(ChangeKinds kinds);

/// Die kurze Zeile für eine reine Änderung im Team (N3): wer neu ist, wer nicht mehr dabei
/// ist, wer eine andere Rolle hat, höchstens `kMaxTeamNames` Namen, dann eine Zahl. Davor ein
/// Satz, wenn die Familie des eigenen Projekts eine andere ist (Stufe 5). Leer,
/// wenn sich unterm Strich nichts geändert hat (eine Änderung und ihre Rücknahme).
QString teamNotice(const Hierarchy &before, const Hierarchy &after, const QString &sessionUid,
                   const SessionNumber &number = {});
inline constexpr int kMaxTeamNames = 6;

/// Bündelung der Team-Zeilen: länger als die Briefe, weil sie nichts Eigenes betreffen
/// (Ruhezeit 30 s, spätestens 3 min nach der ersten Änderung).
inline constexpr qint64 kTeamQuietMs = 30000;
inline constexpr qint64 kTeamMaxWaitMs = 180000;

/// Die Nachricht an eine betroffene Sitzung: erste Zeile nennt den Anlass (der Mensch sieht
/// sie als Vorschau), darunter der neue Brief. Bei `Removed` ein kurzer Satz, dass die Rolle
/// entfallen ist (`before` = Fakten vor dem Wechsel). Leer, wenn es nichts zu sagen gibt.
QString changeNotice(ChangeKinds kinds, const Facts &before, const Facts &after);

/// Bündeln: Viele Änderungen in kurzer Folge (Rollensatz, Annahme eines Vorschlags) ergeben je
/// Sitzung EINE Nachricht. Zugestellt wird, wenn `quietMs` lang nichts mehr geändert wurde,
/// spätestens `maxWaitMs` nach der ersten Änderung (sonst schöbe eine Kette von Änderungen die
/// Nachricht beliebig hinaus).
struct Throttle {
    qint64 quietMs = 1500;
    qint64 maxWaitMs = 10000;
    /// Zeitpunkt der Zustellung (gleiche Uhr wie die Eingaben).
    qint64 fireAt(qint64 firstChangeMs, qint64 lastChangeMs) const;
};

// --- Zustellstand je Sitzung --------------------------------------------------

/// Über welchen Weg ein Brief ging.
enum class Way { Connect, SessionStart, Message };
QString wayKey(Way w);

/// Zustand für die Anzeige „kein Weg hat den Agenten erreicht“.
enum class State {
    None,        ///< kein Brief fällig (keine Rolle)
    Pending,     ///< noch kein Weg versucht (der Agent hat sich noch nicht verbunden)
    Reached,     ///< der aktuelle Brief ist über mindestens einen Weg übergeben
    Stale,       ///< übergeben ist nur ein älterer Brief; der neue ist noch nicht versucht
    Unreached    ///< der aktuelle Brief ist nicht übergeben, und ein Versuch ist gescheitert
};
QString stateKey(State s);

/// Kurzer Abdruck eines Brieftexts (zum Vergleich „aktuell oder älter“), 16 Hexzeichen.
QByteArray fingerprint(const QString &text);

/// Hält je Sitzung fest, welcher Brief über welchen Weg ging. Nur zur Laufzeit; nach einem
/// Neustart von QTmux beginnt alles bei `Pending`.
/// 🔑 „Übergeben“ heißt: an den Client des Agenten gegeben. Ob das Modell ihn gelesen hat,
/// weiß QTmux nicht (wie bei `message_status`).
class Ledger {
public:
    struct Attempt {
        bool ok = false;
        qint64 atMs = 0;         ///< Uhrzeit (ms seit Epoche)
        QByteArray print;        ///< Abdruck des Texts
        QString via;             ///< Unterweg, etwa `task`, `inbox` (bei Message)
        QString detail;          ///< Grund eines Fehlschlags (ohne Inhalte)
        bool operator==(const Attempt &) const = default;
    };
    /// Vermerkt einen Versuch. Ein leerer Text wird nicht vermerkt.
    void note(const QString &sessionUid, Way way, bool ok, qint64 atMs, const QString &text,
              const QString &via = {}, const QString &detail = {});
    /// Vergisst eine Sitzung (endgültig geschlossen).
    void forget(const QString &sessionUid);
    State state(const QString &sessionUid, const QString &currentText) const;
    /// {state, current, ways: {connect|sessionStart|message: {ok, at, via?, detail?}}}; `at` als
    /// ISO-Zeit (UTC). Bei `None` nur {state}.
    QJsonObject toJson(const QString &sessionUid, const QString &currentText) const;
    /// Letzter Versuch je Weg (für Tests).
    std::optional<Attempt> last(const QString &sessionUid, Way way) const;
    bool isEmpty() const { return m_entries.isEmpty(); }

private:
    struct Entry {
        std::optional<Attempt> ways[3];
    };
    QHash<QString, Entry> m_entries;
};

}  // namespace qtmux::rolebrief

Q_DECLARE_OPERATORS_FOR_FLAGS(qtmux::rolebrief::ChangeKinds)
