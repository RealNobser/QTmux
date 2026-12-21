#pragma once

#include "Hierarchy.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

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
/// ⚠️ Wo das Zielbild schwieg, stand im Code „VORGABE (Owner-Frage Fn)“. Der Owner hat am
/// 2026-12-20 entschieden; diese Stellen tragen jetzt „ENTSCHIEDEN (Owner 2026-12-20, Fn)“ (Tabelle
/// im Zielbild, Abschnitt „Entscheide zur Rechte-Regel“). Offen ist nur F1 (nicht erkannter
/// Aufrufer, bis Stufe 4).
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
    ReportSelf,           ///< eigene Angaben melden (Ereignis, Zustand, Kennung, Posteingang)
    Focus                 ///< Fokus wechseln: aktives Window, Pane, Zoom (Ziel: keins)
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
    /// Woher die Identität einer Sitzung stammt (N5). `Detected`: über den Prozessbaum der
    /// Verbindung erkannt. `Claimed`: Die Verbindung gehört zu keiner Sitzung, und das Argument
    /// `sessionId` nennt sie (F1, bis Stufe 4 so gewollt). Die Rechte-Regel liest das Feld nicht; es
    /// steht im Protokoll und in `whoami`. Das Auftragsbuch liest es: Mit `Claimed` ändert dort
    /// niemand etwas (`taskbook::whoMay`, A17).
    enum class Source { Detected, Claimed };
    Kind kind = Kind::Unrecognized;
    QString sessionUid;
    Source source = Source::Detected;

    static Caller human() { return {Kind::Human, {}}; }
    static Caller session(const QString &uid) { return {Kind::Session, uid}; }
    static Caller claimedSession(const QString &uid) { return {Kind::Session, uid, Source::Claimed}; }
    static Caller unrecognized() { return {Kind::Unrecognized, {}}; }
};

/// `detected` oder `claimed` (Schlüssel in Protokoll und `whoami`).
QString callerSourceKey(Caller::Source s);

/// Worauf zielt die Handlung? Ein Window, ein Pane oder eine Gruppe löst der Aufrufer in die
/// Sitzungen darin auf und fragt je Sitzung (Zuordnung in `McpToolRoles.h`).
struct Target {
    enum class Kind {
        None,      ///< kein Ziel (allgemeine Auskunft, globale Einstellung, Aufbau; bei
                   ///< `ReportSelf` die eigene Sitzung; bei `CreateSession` „an keinem Knoten“)
        Session,   ///< eine Sitzung, `sessionUid`
        Node,      ///< ein Knoten (nur bei `CreateSession`)
        Unbounded  ///< alle Sitzungen, AUCH künftige (Abo ohne Quellenfilter); nur bei `View`
    };
    Kind kind = Kind::None;
    QString sessionUid;
    NodeRef node;

    static Target none() { return {}; }
    static Target session(const QString &uid) { return {Kind::Session, uid, {}}; }
    static Target atNode(const NodeRef &n) { return {Kind::Node, {}, n}; }
    static Target unbounded() { return {Kind::Unbounded, {}, {}}; }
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
    SessionLimitReached,     ///< Höchstzahl an Sitzungen des Projekts erreicht
    UnboundedTarget,         ///< „alle, auch künftige“ ist für einen begrenzten Blick nicht prüfbar
    EmptyTarget,             ///< das Ziel (Window, Pane, Gruppe) löst sich in keine Sitzung auf
    PeerCoordinator,         ///< zwei Coordinators desselben Projekts steuern einander nicht
    FocusHumanOnly           ///< der Fokus gehört dem Menschen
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

/// Hat der Aufrufer einen begrenzten Blick, also eine Sitzung mit Rolle? Der Mensch, ein nicht
/// erkannter Aufrufer und Sitzungen ohne Rolle nicht (Bestandsschutz).
bool restricted(const Hierarchy &h, const Caller &caller);

/// Urteil über ein Ziel, das die Anbindung in Sitzungen aufgelöst hat (Window, Pane, Gruppe,
/// alle): erlaubt nur, wenn es für JEDE erlaubt ist; das Ergebnis ist die erste Ablehnung.
/// 🔑 Eine LEERE Auflösung ist für einen Aufrufer mit Rolle eine Ablehnung (`EmptyTarget`):
/// null Prüfungen wären sonst still erlaubt. Ohne Rolle ist sie erlaubt wie heute.
/// (Prüfungen, bei denen „leer“ „nichts zu prüfen“ heißt, kennzeichnet die Tabelle als
/// `optional`; die Anbindung ruft diese Funktion dann gar nicht.)
Decision decideEach(const Hierarchy &h, const Caller &caller, Action action,
                    const QStringList &sessionUids);

/// Wem eine Sitzung nach oben melden darf: der Vorgesetzte laut `superiorOf`, bei mehrfach
/// besetzter Stelle jeder ihrer Inhaber; sortiert. Leer, wenn die Kette beim Menschen endet,
/// die Stelle unbesetzt ist oder die Sitzung in keiner Kette steht.
/// ENTSCHIEDEN (Owner 2026-12-20, F15 geht in der Regel zu `teamOf` auf): Wem eine Sitzung
/// melden darf, den darf sie auch mit Kennung und Rolle kennen (`whoAmI`, `teamOf`), ohne dass
/// daraus ein Recht zum Sehen oder Lesen wird.
QStringList reportTargets(const Hierarchy &h, const QString &sessionUid);

// --- Auflistungen ------------------------------------------------------------

/// Wie ein Eintrag einer Auflistung erscheint, der mehrere Sitzungen nennt (ein Window mit
/// seinen Panes, ein Abo mit Abonnent und Quellen).
/// ENTSCHIEDEN (Owner 2026-12-20, F16): Darf der Aufrufer ALLE genannten
/// Sitzungen sehen, erscheint der Eintrag ganz. Sonst erscheint er gekürzt um die fremden;
/// Angaben, die aus einer fremden Sitzung stammen (der Titel eines Windows folgt dem aktiven
/// Pane), lässt die Anbindung dann weg. Sieht er keine, erscheint der Eintrag nicht. Ein
/// Eintrag, der keine Sitzung nennt, erscheint ganz.
struct EntryView {
    enum class Mode { Full, Trimmed, Hidden };
    Mode mode = Mode::Full;
    QStringList shown;     ///< die sichtbaren genannten Sitzungen, in Eingabereihenfolge
    int withheld = 0;      ///< wie viele weggelassen wurden
};
EntryView entryView(const Hierarchy &h, const Caller &caller, const QStringList &namedSessions);

/// Darf ein Absender (etwa eines Eintrags in einer fremden Warteschlange) mit Kennung und Titel
/// genannt werden? Nur, wenn der Aufrufer ihn sehen darf; sonst erscheint der Eintrag ohne
/// beides. Ein leerer Absender (der Mensch, unbekannt) darf genannt werden.
bool mayIdentify(const Hierarchy &h, const Caller &caller, const QString &senderUid);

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
/// Vorgesetzten), `no`, `undetermined` (nicht bestimmbar: eine Probe ließ sich an einer
/// Grenze des Bestands nicht anlegen, oder es gab kein Ziel — nie ein falsches Nein).
/// `superior.sessions` nennt die Stellen aus `reportTargets` je {uid, role}.
/// 🔑 Abgeleitet aus `decide()`, nicht von Hand: geprüft wird gegen die echten Sitzungen
/// und gegen Proben je Rolle an jeder Art von Knoten (in einer Kopie des Bestands). Eine Probe,
/// die die eigene Befehlskette verändern würde (eine gedachte zweite oder erste Vorgesetzte),
/// zählt nicht: Die Angabe folgt dem tatsächlichen Bestand.
QJsonObject whoAmI(const Hierarchy &h, const Caller &caller);

/// Die Beteiligten, die der Aufrufer kennt: wen er sehen darf (`View` erlaubt), die Stellen,
/// an die er melden darf (`reportTargets`), und als Sitzung mit Rolle alle Sitzungen seines
/// Knotens (ENTSCHIEDEN, Owner 2026-12-20). Je {uid, role, node {kind, id}, visible, superior,
/// sameNode}, nach Kennung sortiert; die eigene Sitzung eingeschlossen. `visible` = darf sehen
/// und lesen, `superior` = gehört zu `reportTargets`, `sameNode` = derselbe Knoten. Kennen ist
/// kein Recht zum Lesen und keins für Nachrichten. Nur Sitzungen mit Zugehörigkeit: Was QTmux
/// sonst an Sitzungen hat, kennt der Bestand nicht.
QJsonArray teamOf(const Hierarchy &h, const Caller &caller);

/// Ein Knoten wie in `whoAmI` unter `node`: {kind, id, exists, name (sofern bekannt)}.
QJsonObject nodeJson(const Hierarchy &h, const NodeRef &node);

/// Schlüssel der Abweichung in der Befehlskette (`none`, `vacant`, `ambiguous`, …).
QString irregularityKey(hierarchy::Superior::Irregularity i);

}  // namespace qtmux::roleaccess
