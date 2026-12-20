#pragma once

#include "Hierarchy.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>

/// Rechte je Rolle (QTMUX-167, Stufe 2): Darf dieser Aufrufer diese Handlung an diesem Ziel
/// ausführen? Gui-frei, eine reine Funktion über dem Bestand aus `Hierarchy` — nach dem
/// Muster von `src/server/McpAccess`: Die Regel steht an genau EINER Stelle und ist testbar
/// (`tests/tst_roleaccess.cpp`).
///
/// 🔑 Die Regel kennt keinen Modus. Ob ein „abgelehnt“ nur protokolliert („wäre abgelehnt
/// worden“, Stufe 2) oder durchgesetzt wird (Stufe 4), entscheidet der Aufrufer.
///
/// 🔑 Bestandsschutz: Der Mensch, ein nicht erkannter Aufrufer und jede Sitzung ohne Rolle
/// (mit oder ohne Knoten) dürfen alles, was sie heute dürfen. Einzige Ausnahme ist der Aufbau
/// selbst (`ChangeStructure`), den es heute nicht gibt: den ändert nur der Mensch.
///
/// ⚠️ Wo das Zielbild schweigt, steht im Code „VORGABE (Owner-Frage Fn)“. Die Fragen stehen
/// im Bericht der Tranche; die Vorgaben sind bewusst eng gewählt.
///
/// Vorgesehen, nicht gebaut: Das Auftragsbuch (Stufe 4) wird eine weitere Zielart „Auftrag“.
/// Lesen eines Auftrags folgt dann dem Knoten des Auftrags wie `View` einer Sitzung dort,
/// dazu liest jeder Empfänger seinen eigenen Auftrag (Worker: nur diesen).
namespace qtmux::roleaccess {

using hierarchy::Hierarchy;
using hierarchy::NodeKind;
using hierarchy::NodeRef;
using hierarchy::Role;

/// Handlungsarten. So geschnitten, dass die Tabelle „Rechte je Rolle“ damit entscheidbar ist,
/// nicht feiner.
enum class Action {
    View,                 ///< sehen, auflisten (ohne Ziel: allgemeine Auskunft wie list_shells)
    ReadScreen,           ///< Bildschirm und Scrollback lesen
    SendInput,            ///< Eingabe senden (Text, Tasten, Warteschlange)
    SendMessage,          ///< Nachricht über den Posteingang
    CreateSession,        ///< Sitzung erschaffen (Ziel: Knoten, an dem sie hängen wird)
    CloseSession,         ///< Sitzung schließen, stoppen
    Arrange,              ///< umordnen, umbenennen, fokussieren, beschreiben
    ChangeStructure,      ///< Aufbau ändern: Familien, Projekte, Rollen, Prüfkette
    ChangeGlobalSetting,  ///< globale Einstellung (Design …)
    ReportSelf            ///< eigene Angaben melden (Ereignis, Zustand, Kennung, Posteingang)
};

QString actionKey(Action a);
QList<Action> allActions();

/// Wer ruft?
struct Caller {
    enum class Kind {
        Human,          ///< der Mensch (Oberfläche)
        Session,        ///< eine Sitzung, `sessionUid` = dauerhafte `Session::uid`
        Unrecognized    ///< nicht erkannt: aus dem Netz oder ein Prozess außerhalb jeder Sitzung
    };
    Kind kind = Kind::Unrecognized;
    QString sessionUid;

    static Caller human() { return {Kind::Human, {}}; }
    static Caller session(const QString &uid) { return {Kind::Session, uid}; }
    static Caller unrecognized() { return {Kind::Unrecognized, {}}; }
};

/// Worauf zielt die Handlung? Ein Window, ein Pane oder eine Gruppe löst der Aufrufer in die
/// Sitzungen darin auf und fragt je Sitzung (Zuordnung in `McpToolRoles.h`).
struct Target {
    enum class Kind {
        None,      ///< kein Ziel (allgemeine Auskunft, globale Einstellung, Aufbau; bei
                   ///< `ReportSelf` die eigene Sitzung; bei `CreateSession` „an keinem Knoten“)
        Session,   ///< eine Sitzung, `sessionUid`
        Node       ///< ein Knoten (nur bei `CreateSession`)
    };
    Kind kind = Kind::None;
    QString sessionUid;
    NodeRef node;

    static Target none() { return {}; }
    static Target session(const QString &uid) { return {Kind::Session, uid, {}}; }
    static Target atNode(const NodeRef &n) { return {Kind::Node, {}, n}; }
};

/// Fester Grundschlüssel einer Ablehnung (für Protokoll und spätere Texte).
enum class Reason {
    None,                    ///< erlaubt
    StructureHumanOnly,      ///< den Aufbau ändert nur der Mensch
    GlobalSettingHumanOnly,  ///< globale Einstellungen nicht aus einer Rolle heraus
    BadTarget,               ///< die Handlung verträgt diese Zielart nicht (Fehler der Anbindung)
    TargetOutsideHierarchy,  ///< das Ziel gehört zu keinem Knoten
    NotVisible,              ///< sehen und lesen nicht erlaubt
    NotControllable,         ///< steuern nicht erlaubt
    MessageOutsideChain,     ///< Nachricht weder nach oben noch an eine geführte Sitzung
    OnlyForSelf,             ///< eigene Angaben nur für die eigene Sitzung
    CreateNotPermitted,      ///< diese Rolle erschafft hier keine Sitzungen
    SessionLimitReached      ///< Höchstzahl an Sitzungen des Projekts erreicht
};

QString reasonKey(Reason r);

/// Platz einer Partei im Baum, für den Protokolleintrag.
struct Placement {
    bool member = false;      ///< hat eine Zugehörigkeit
    Role role = Role::None;
    NodeRef node;             ///< nur bedeutsam, wenn `member` oder Ziel = Knoten
    bool hasNode = false;
    QJsonObject toJson() const;
    bool operator==(const Placement &) const = default;
};

struct Decision {
    bool allowed = true;
    Reason reason = Reason::None;
    Caller::Kind callerKind = Caller::Kind::Unrecognized;
    Placement caller;
    Placement target;
    /// Feste Schlüssel: allowed, reason, callerKind, caller{…}, target{…}.
    QJsonObject toJson() const;
};

/// Das Urteil. Rein: liest nur `h`, ändert nichts.
Decision decide(const Hierarchy &h, const Caller &caller, Action action, const Target &target);

// --- Auskunft „wer bin ich“ und Team-Liste ---------------------------------

/// Daten für ein späteres `whoami`, feste Schlüssel, keine Texte:
/// `caller` (human | session | unrecognized), `member`, `role`, `node` {kind, id, name},
/// `project` {id, name, shortName}, `family` {id, name}, `superior` {kind: human | session |
/// none, sessionUid, irregularity}, `reviewProfile`, `rights`.
///
/// `rights` je Handlungsart ein Objekt mit den Bereichen, die für sie Sinn ergeben:
/// `self` (die eigene Sitzung), `node` (Sitzungen des eigenen Knotens bzw. bei
/// `CreateSession` der eigene Knoten), `other` (alles andere), `general` (ohne Ziel). Wert
/// je Bereich: `yes` (für jedes geprüfte Ziel), `some` (für manche, z. B. nur den
/// Vorgesetzten), `no`.
/// 🔑 Abgeleitet aus `decide()`, nicht von Hand: geprüft wird gegen die echten Sitzungen
/// und gegen Proben je Rolle an jeder Art von Knoten (in einer Kopie des Bestands).
QJsonObject whoAmI(const Hierarchy &h, const Caller &caller);

/// Die Beteiligten, die der Aufrufer sehen darf (`View` erlaubt), je {uid, role, node
/// {kind, id}}, nach Kennung sortiert; die eigene Sitzung eingeschlossen. Nur Sitzungen mit
/// Zugehörigkeit: Was QTmux sonst an Sitzungen hat, kennt der Bestand nicht.
QJsonArray teamOf(const Hierarchy &h, const Caller &caller);

/// Schlüssel der Abweichung in der Befehlskette (`none`, `vacant`, `ambiguous`, …).
QString irregularityKey(hierarchy::Superior::Irregularity i);

}  // namespace qtmux::roleaccess
