#pragma once

#include "Hierarchy.h"
#include "RoleAccess.h"

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

/// Auftragsbuch (QTMUX-169, Stufe 4, Teil 2). Gui-frei, reine Daten und Regeln über dem
/// Bestand aus `Hierarchy`; die Ablage in einer Datei des Profils macht `TaskBookStore`.
///
/// Zustände (Zielbild, Abschnitt „Auftragsbuch“): beauftragt → in Arbeit → zur Prüfung →
/// Nachbesserung oder freigegeben → Auslieferung freigegeben → ausgeliefert. Dazu
/// „zurückgezogen“ (ANNAHME A11: Der Auftraggeber oder der Mensch zieht einen Auftrag zurück;
/// ohne diesen Ausgang bliebe ein überholter Auftrag für immer offen).
///
/// 🔑 Ein Urteil gilt für genau den Commit, der zur Prüfung gemeldet wurde. Meldet der
/// Empfänger einen neuen Commit, zählen die Urteile über den alten nicht mehr (sie bleiben im
/// Verlauf stehen). „Freigegeben“ entsteht nur, wenn jedes Tor der Kette für den gemeldeten
/// Commit bestanden oder vom Menschen ausgenommen ist; eine Kette ohne Tore ist mit der Meldung
/// sofort freigegeben. Eine Freigabe der Auslieferung gilt ebenso nur für ihren Commit.
///
/// 🔑 Wer welchen Übergang auslösen darf, steht an EINER Stelle (`whoMay`, Grund je
/// Ablehnung), getrennt davon, in welchem Zustand er möglich ist (`stateAllows`). Beides gilt
/// in JEDEM Modus der Rechte-Regel: Das Buch ist neu, es gibt kein heutiges Verhalten zu
/// schützen, und ein Urteil eines Unbefugten machte das Buch wertlos (ANNAHME A12).
///
/// Grenze (Zielbild): QTmux kann einen Push nicht verhindern. Die Freigabe der Auslieferung
/// wird verlangt, festgehalten und angezeigt, mehr nicht.
namespace qtmux::taskbook {

using hierarchy::Hierarchy;
using hierarchy::NodeRef;
using hierarchy::Role;
using roleaccess::Caller;

enum class State {
    Assigned,         ///< beauftragt
    InProgress,       ///< in Arbeit
    InReview,         ///< zur Prüfung
    Rework,           ///< Nachbesserung
    Approved,         ///< freigegeben (alle Tore bestanden oder ausgenommen)
    ReleaseApproved,  ///< Auslieferung freigegeben
    Released,         ///< ausgeliefert (abgeschlossen)
    Withdrawn         ///< zurückgezogen (abgeschlossen)
};
QString stateKey(State s);
std::optional<State> stateFromKey(const QString &key);
QList<State> allStates();
inline bool isClosed(State s) { return s == State::Released || s == State::Withdrawn; }

/// Handgriffe am Buch.
enum class Op {
    Assign,            ///< vergeben (ohne bestehenden Auftrag)
    Start,             ///< „in Arbeit“ melden
    Submit,            ///< „zur Prüfung“ melden, mit Commit
    Verdict,           ///< über ein Tor urteilen
    RequestException,  ///< Ausnahme von einem Tor erbitten
    GrantException,    ///< Ausnahme erteilen
    DeclineException,  ///< Ausnahme ablehnen
    ApproveRelease,    ///< Auslieferung freigeben
    SendBack,          ///< Auslieferung zurückweisen (→ Nachbesserung)
    MarkReleased,      ///< „ausgeliefert“ melden
    Withdraw,          ///< zurückziehen
    DescribeShipment   ///< angeben oder ändern, was ausgeliefert wird
};
QString opKey(Op o);
QList<Op> allOps();

/// Fester Grundschlüssel einer Ablehnung (sprachfrei; Text über `reasonText`).
enum class Reason {
    None,
    NoIdentity,            ///< Aufrufer nicht erkannt
    ClaimedIdentity,       ///< Identität nur behauptet (`sessionId`), nicht erkannt: ändert nichts
    NotMember,             ///< Sitzung ohne Zugehörigkeit oder ohne Rolle führt keine Aufträge
    AssignNotPermitted,    ///< diese Rolle vergibt keine Aufträge
    RecipientNotAllowed,   ///< an diesen Empfänger darf der Aufrufer nicht vergeben
    RecipientIsSelf,       ///< an sich selbst vergibt niemand
    RecipientOnly,         ///< das meldet nur der Empfänger
    AssignerOnly,          ///< das meldet nur der Auftraggeber (oder der Mensch)
    PartyOnly,             ///< nur Auftraggeber oder Empfänger
    NotAJudge,             ///< über dieses Tor urteilt diese Rolle bzw. dieses Prüfprofil nicht
    OwnTask,               ///< über den eigenen Auftrag urteilt niemand
    NotOnNode,             ///< der Prüfer steht weder am Projekt des Auftrags noch an dessen Familie
    HumanOnly,             ///< nur der Mensch (Ausnahmen)
    ReleaseHumanOnly,      ///< in diesem Projekt gibt nur der Mensch die Auslieferung frei
    NotReleaseApprover,    ///< nicht die Stelle, die nach der Auslieferungsregel freigibt
    WrongState,            ///< in diesem Zustand nicht möglich
    UnknownTask,
    UnknownGate,           ///< der Prüfschritt steht nicht in der Prüfkette
    AmbiguousGate,         ///< die Angabe trifft mehrere Prüfschritte (`Result::detail` nennt sie)
    NotItsTurn,            ///< ein Schritt davor ist noch nicht erledigt (`Result::detail` nennt ihn)
    CommitMissing,
    BadCommit,             ///< kein Commit-Kennzeichen (Hex, 7 bis 64 Zeichen)
    CommitMismatch,        ///< nicht der zur Prüfung gemeldete Commit
    Unchanged,             ///< derselbe Commit steht schon zur Prüfung
    NoPendingException,
    ExceptionPending,      ///< für dieses Tor ist schon eine Ausnahme erbeten oder erteilt
    TextTooLong,
    TitleMissing,
    BookFull,              ///< eine Grenze des Buchs ist erreicht
    NodeFull,              ///< D4: das Projekt (bzw. die Familie) hat die Höchstzahl offener Aufträge
    BookUnavailable,       ///< D5: das Buch lässt sich nicht speichern und nimmt nichts an
    GateDone,              ///< D11: das Tor ist für diese Meldung schon bestanden
    GatesOpen,             ///< D6: nicht alle Tore sind bestanden oder ausgenommen
    SubmissionMissing,     ///< E9: der Commit stand schon einmal zur Prüfung, die Nummer der Vorlage fehlt
    SubmissionMismatch,    ///< E9: das Urteil gilt einer anderen Vorlage als der heutigen
    Ambiguous,             ///< die Kennung trifft mehrere Aufträge (Knoten angeben)
    PartOfNotAllowed,      ///< „gehört zu“: nur ein offener Familien-Auftrag an den Vergebenden (Stufe 5)
    PartsOpen,             ///< Familien-Auftrag mit Teilen, die weder ausgeliefert noch zurückgezogen sind
    ShipmentBad,           ///< was ausgeliefert wird: Art unbekannt oder Ziel fehlt
    ShipmentUnseen         ///< Freigabe ohne oder mit einer anderen Angabe, als am Auftrag steht
};
QString reasonKey(Reason r);
/// Grund in der Sprache der App (`QCoreApplication::translate("qtmux::taskbook", …)`).
QString reasonText(Reason r);

enum class Verdict { Passed, Flagged };
QString verdictKey(Verdict v);

/// Stand eines Tores für den gemeldeten Commit.
enum class GateState { Open, Passed, Flagged, Waived };
QString gateStateKey(GateState g);

struct Judgement {
    QString gate;        ///< Kennung des Prüfschritts (`hierarchy::gateKey`)
    /// Name und Prüfanweisung des Schritts, wie sie beim Urteil galten (QTMUX-187): Der Mensch kann
    /// beides später ändern oder den Schritt entfernen. Bei einem abgeschlossenen Auftrag gekürzt.
    QString gateName;
    QString instructions;
    Verdict verdict = Verdict::Passed;
    QString commit;
    QString byUid;
    QString finding;     ///< Befund als Text
    qint64 atMs = 0;
    /// D6: zu welcher Meldung zur Prüfung das Urteil gehört (`Task::submission`). Ein Urteil
    /// gilt nur für seine Meldung, auch wenn später derselbe Commit noch einmal gemeldet wird.
    int submission = 0;
    bool operator==(const Judgement &) const = default;
};

struct Exception {
    enum class Status { Pending, Granted, Declined };
    QString gate;            ///< Kennung des Prüfschritts
    QString gateName;        ///< sein Name, als die Ausnahme erbeten bzw. erteilt wurde
    QString reason;          ///< Begründung des Erbittenden
    QString requestedBy;     ///< Sitzungskennung
    qint64 requestedMs = 0;
    Status status = Status::Pending;
    QString note;            ///< Begründung der Ablehnung
    qint64 decidedMs = 0;
    bool operator==(const Exception &) const = default;
};

/// Was ausgeliefert wird (R3-8): Art aus fester Liste und ein kurzes Ziel als Text (Zweig, Version).
/// Die Angabe des Agenten, von QTmux nicht geprüft.
struct Shipment {
    enum class Kind { Merge, Push, Tag, Release, Publish };
    Kind kind = Kind::Push;
    QString target;
    bool operator==(const Shipment &) const = default;
};
QString shipmentKey(Shipment::Kind k);
std::optional<Shipment::Kind> shipmentFromKey(const QString &key);
QList<Shipment::Kind> allShipmentKinds();
/// Art in der Sprache der App.
QString shipmentLabel(Shipment::Kind k);
/// „Push: main“, ohne Angabe ausdrücklich „nicht angegeben“.
QString shipmentText(const std::optional<Shipment> &s);

struct ReleaseApproval {
    QString commit;
    QString byUid;           ///< leer = der Mensch
    qint64 atMs = 0;
    bool operator==(const ReleaseApproval &) const = default;
};

/// Ein Eintrag im Verlauf.
struct Event {
    qint64 atMs = 0;
    QString op;              ///< `opKey`
    QString byUid;           ///< leer = der Mensch
    QString state;           ///< Zustand danach
    QString detail;          ///< Commit, Tor, Urteil … (nie mehr als `limits::kMaxDetail`)
    bool operator==(const Event &) const = default;
};

/// Auf einen Auftrag zeigen: Knoten + laufende Nummer (Kennung „A-<n>“ ist je Knoten eindeutig).
struct TaskRef {
    NodeRef node;
    int number = 0;
    bool operator==(const TaskRef &) const = default;
};

struct Task {
    TaskRef ref;
    QString projectId;       ///< Projekt, dessen Prüfkette und Auslieferungsregel gelten
    QString assignerUid;     ///< leer = der Mensch
    QString recipientUid;
    /// H3: die Rolle, in der der Empfänger ihn bekam (`None` = Buch von vorher, unbekannt).
    hierarchy::Role recipientRole = hierarchy::Role::None;
    /// J1: wer den Auftrag außer `assignerUid` und `recipientUid` je als Partei geführt hat (der
    /// Nachfolger auf dem Platz des Auftraggebers, sobald er handelt oder eine Meldung dazu bekommt, M1). Hängt nicht am Verlauf, der
    /// gekürzt wird. Voll (`kMaxParties`) gilt jede Sitzung als befangen, dann entscheidet der Mensch.
    QStringList formerParties;
    QString title;
    QString pointer;         ///< optionaler Verweis (Pfad oder Text)
    State state = State::Assigned;
    QString commit;          ///< zur Prüfung gemeldeter Commit (leer = noch keiner)
    QString branch;          ///< optional mit gemeldet
    qint64 submittedMs = 0;
    /// D6: laufende Nummer der Meldung zur Prüfung (jede Meldung zählt eins weiter).
    int submission = 0;
    /// D11: nach einer Rückgabe wartet der Auftrag auf eine neue Meldung; bis dahin führt kein
    /// Handgriff zurück zu „freigegeben“.
    bool awaitingSubmission = false;
    QList<Judgement> judgements;
    QList<Exception> exceptions;
    std::optional<ReleaseApproval> release;
    /// Was ausgeliefert wird; leer = nicht angegeben. Ändert es sich nach der Freigabe, verfällt sie.
    std::optional<Shipment> shipment;
    QList<Event> history;
    /// „Gehört zu“ (QTMUX-170, Stufe 5): der Familien-Auftrag, aus dem ein Coordinator diesen
    /// Auftrag in seinem Projekt vergeben hat. Kein Recht hängt daran, aber der Familien-Auftrag ist
    /// erst fertig, wenn seine Teile es sind (`Book::openPartsOf`).
    std::optional<TaskRef> partOf;
    int historyDropped = 0;  ///< wie viele älteste Verlaufseinträge der Grenze wegen fehlen
    qint64 createdMs = 0;
    qint64 updatedMs = 0;

    /// „A-15“
    QString label() const { return QStringLiteral("A-%1").arg(ref.number); }
    bool assignedByHuman() const { return assignerUid.isEmpty(); }
    bool operator==(const Task &) const = default;
};

/// Ein Auftrag an der Familie (vom Meta-Coordinator an einen Coordinator, Stufe 5)? Er hat
/// keine Tore (ANNAHME B3): Was er verlangt, liefern die Aufträge, die der Coordinator daraus in
/// seinem Projekt vergibt, und die laufen durch dessen Kette.
inline bool isFamilyTask(const Task &t) { return t.ref.node.kind == hierarchy::NodeKind::Family; }

namespace limits {
inline constexpr qint64 kMaxJsonBytes = 8 * 1024 * 1024;
/// Gelesen (und unverändert wieder geschrieben) wird etwas mehr: Die Übernahme eines Buchs vor
/// QTMUX-187 fügt Kennungen und Namen hinzu, ein volles soll danach nicht unlesbar sein. Wachsen
/// darf es über `kMaxJsonBytes` nicht. Die Hälfte dazu, weil lauter Urteile ohne Befund um gut ein
/// Drittel länger werden.
inline constexpr qint64 kMaxReadBytes = kMaxJsonBytes + kMaxJsonBytes / 2;
/// Offene Aufträge: darüber lehnt das Buch eine Vergabe ab (`BookFull`).
inline constexpr int kMaxOpenTasks = 2000;
/// D4: Offene Aufträge je Knoten (Projekt bzw. Familie, an dem der Auftrag hängt); darüber
/// `NodeFull`. Ein Fünftel der Gesamtzahl: EIN volles Projekt lässt den übrigen Platz. Fünf volle
/// (5 × 400 = 2000) sperren die Vergabe für alle, bis einer Aufträge abschließt; das ist
/// hingenommen (E7).
inline constexpr int kMaxOpenTasksPerNode = 400;
/// D4: Ein abgeschlossener Auftrag behält so viele Verlaufseinträge (der Rest wird gezählt),
/// nur die Urteile über seinen letzten Commit, und Befunde und Begründungen gekürzt.
inline constexpr int kMaxClosedHistory = 20;
inline constexpr int kMaxClosedText = 512;
/// Sicherheitsprüfung zu D4: Ein Sechzehntel der Größengrenze bleibt den Handgriffen vorbehalten,
/// die das Buch leeren (zurückziehen, als ausgeliefert melden); alles andere endet davor. Ein
/// Knoten (Projekt bzw. Familie) belegt höchstens ein Viertel der Grenze (2 MB von 8 MB). Vier
/// volle Knoten zusammen reichen also über die weiche Grenze (7,5 MB) und sperren, was wächst, für
/// alle (E7); leeren und einschränken geht weiter. Bevor das Buch
/// ablehnt, fallen die am längsten abgeschlossenen Aufträge weg (beim Knoten zuerst dessen
/// eigene). Was schrumpft, geht immer; die Datei wird nie größer als die Lesegrenze.
inline constexpr int kClearReserveDivisor = 16;
inline constexpr int kNodeShareDivisor = 4;
/// H8, J6: Dieser Rest vor der harten Grenze (256 KiB) gehört allein der letzten Stufe einer
/// Rücknahme (beanstanden, zurückgeben, Ausnahme ablehnen): dem Zustand ohne jede Spur, rund
/// 50 Bytes, samt der Kennung, die M1 dabei festhält (rund 60).
/// Meist braucht sie ihn nicht, denn davor gibt der Auftrag seinen Verlauf ab, und der ist nach einer
/// Meldung zur Prüfung größer als das neue Urteil. Er schützt den Auftrag ohne Verlauf (nach G7 oder
/// einer früheren kleinsten Form), wenn auch kein abgeschlossener mehr weichen kann, und reicht dann
/// für alle `kMaxOpenTasks`. Beides hält `tst_taskbook::everyRestrictionFitsAtTheRealLimit` fest.
inline constexpr int kRestrictFloorDivisor = 32;
/// H8: So viele zuletzt abgeschlossene Aufträge jedes Knotens verdrängt kein anderer Knoten, außer
/// (J6) ein Abschluss oder eine Rücknahme scheiterte sonst; dann weicht der älteste von ihnen.
inline constexpr int kKeptPerNode = 20;
/// Abgeschlossene Aufträge, die lesbar bleiben; darüber fällt der am längsten abgeschlossene
/// weg. Begründung im Bericht: Ein Auftrag mit Verlauf braucht in der Regel 1 bis 4 KB;
/// 1000 abgeschlossene bleiben so unter 4 MB, die Hälfte der Grenze der Datei.
inline constexpr int kMaxClosedTasks = 1000;
inline constexpr int kMaxParties = 32;       ///< je Auftrag, neben Auftraggeber und Empfänger
inline constexpr int kMaxHistory = 200;      ///< je Auftrag, älteste fallen weg (gezählt)
inline constexpr int kMaxJudgements = 256;   ///< je Auftrag, zuerst die über alte Commits
inline constexpr int kMaxExceptions = 64;    ///< je Auftrag
inline constexpr int kMaxTitle = 512;
inline constexpr int kMaxPointer = 4096;
inline constexpr int kMaxFinding = 8192;
inline constexpr int kMaxReason = 4096;
inline constexpr int kMaxDetail = 512;
inline constexpr int kMaxBranch = 256;
inline constexpr int kMaxShipmentTarget = 256;
inline constexpr int kMaxCounters = 4096;
}  // namespace limits

/// 2 (QTMUX-187): Urteile und Ausnahmen hängen an der Kennung des Prüfschritts.
inline constexpr int kFormatVersion = 2;

/// Ist das ein Commit-Kennzeichen (Hex, 7 bis 64 Zeichen)? Gespeichert wird klein geschrieben.
bool validCommit(const QString &commit);

/// Eine Benachrichtigung an eine Sitzung. Jede trägt die Kennung des Auftrags im Text.
struct Notice {
    QString toUid;
    QString kind;     ///< assigned, rework, reported, judged, review-requested, approved, …
    QString text;     ///< in der Sprache der App
    TaskRef ref;      ///< der Auftrag (für „noch nicht zugestellt“ in der Auskunft, D3)
    /// H1, J2: Der Auftrag ist damit zu Ende. Eine solche Notiz geht immer hinaus, auch wenn der
    /// Auftrag beim Zustellen schon aus dem Buch gefallen ist oder der Empfänger seinen Platz verlassen
    /// hat; darf er den Auftrag dann nicht sehen, mit `neutralEndText`.
    bool final = false;
    /// M4: der Platz (Knoten und Rolle), auf dem der Empfänger beim Ende saß und den Auftrag sah; leer =
    /// er sah ihn nicht. Ist der Auftrag fort, nennt ihn die Notiz nur, wenn er dort noch sitzt.
    QString seat;
    /// Bei `review-requested`: der Prüfschritt, der an der Reihe ist. Seine Prüfanweisung hängt erst die
    /// Zustellung an (`checkRequestBlock`), damit die heutige hinausgeht.
    QString gate;
    bool operator==(const Notice &) const = default;
};

/// Argumente eines Handgriffs.
struct OpArgs {
    QString commit;
    QString branch;
    QString gate;     ///< Prüfschritt, wie `resolveGate` ihn versteht
    Verdict verdict = Verdict::Passed;
    QString text;     ///< Befund, Begründung oder Notiz
    int submission = 0;   ///< nur Urteil: Nummer der geprüften Vorlage (E9), 0 = nicht genannt
    /// Bei `Submit` (freiwillig) und `DescribeShipment`: die neue Angabe. Bei `ApproveRelease`: die, die
    /// der Freigebende gesehen hat; sie muss die am Auftrag sein, sonst `ShipmentUnseen`.
    std::optional<Shipment> shipment;
};

/// Was ein Aufruf bewirkt hat.
struct Result {
    bool ok = false;
    Reason reason = Reason::None;
    Task task;                  ///< der Auftrag danach (bei Erfolg)
    QList<Notice> notices;
    /// Sicherheitsprüfung zu D4: Ein einschränkender Handgriff ging an der Grenze nur ohne den
    /// Text des Aufrufers (Befund, Begründung); der Zustand hat sich trotzdem geändert.
    bool textDropped = false;
    /// J6: Dabei gab der Auftrag außerdem Verlauf oder Urteile ab (`historyDropped`).
    bool traceDropped = false;
    /// Zusatz zum Grund, soweit der Aufrufer ihn wissen darf (bei `PartsOpen`: Zahl und Titel; bei
    /// `UnknownGate` und `AmbiguousGate` die Prüfschritte; bei `NotItsTurn` der, auf den gewartet wird;
    /// bei `WrongState` der Zustand und der nächste Schritt).
    QString detail;
    /// Ablehnung als Satz, mit Zusatz.
    QString message() const { return detail.isEmpty() ? reasonText(reason) : reasonText(reason) + QLatin1Char(' ') + detail; }
    bool ok_() const { return ok; }
};

/// Gehört der Knoten HEUTE zum Auftrag (G2)? Der Knoten des Auftrags selbst; bei einem
/// Familien-Auftrag jedes Projekt, das jetzt in der Familie steht; bei einem Projekt-Auftrag das
/// Projekt und dessen jetzige Familie. Sicht und Handgriffe setzen das voraus.
bool inScope(const Hierarchy &h, const NodeRef &node, const Task &t);

/// H3: Sitzt der Empfänger noch an dem Platz und in der Rolle, in der er den Auftrag bekam?
bool holdsRecipientSeat(const Hierarchy &h, const Task &t);
/// Hält `uid` heute den Platz, von dem aus der Auftrag vergeben wurde (Coordinator des Projekts
/// bzw. Meta-Coordinator der Familie)? Bei einem Auftrag des Menschen nie.
bool inAssignerSeat(const Hierarchy &h, const QString &uid, const Task &t);
/// J1: Hat `uid` diesen Auftrag je als Auftraggeber oder Empfänger geführt? Dann ist sie für ihn
/// befangen, gleich in welcher Rolle sie heute sitzt: kein Urteil, keine Freigabe.
bool isParty(const Task &t, const QString &uid);
/// J2: Das Ende eines Auftrags für jemanden, der ihn nicht (mehr) sehen darf: ohne Kennung und Titel.
QString neutralEndText();
/// Platz einer Sitzung als Text (`project:P1|worker`), leer ohne Rolle.
QString seatOf(const Hierarchy &h, const QString &uid);
/// M4: Darf die Notiz über das Ende eines Auftrags, der nicht mehr im Buch steht, ihn noch nennen?
bool endNoticeMayName(const Hierarchy &h, const Notice &n);
/// H4: Wer heute als Auftraggeber handelt: der ursprüngliche, solange er dort sitzt, sonst wer den
/// Platz übernommen hat, nie der Empfänger. Leer = nur der Mensch.
QStringList assignersToday(const Hierarchy &h, const Task &t);

/// Wer gibt die Auslieferung dieses Auftrags frei? Leer + `human = true` = der Mensch.
struct ReleaseApprovers {
    bool human = true;          ///< der Mensch darf immer (bei „nur der Mensch“ nur er)
    QStringList sessions;       ///< Sitzungen nach der Regel „nächsthöhere Stelle“
};
ReleaseApprovers releaseApprovers(const Hierarchy &h, const Task &t);

/// Die Tore, die für den Auftrag gelten: die Prüfkette seines Projekts, je Schlüssel einmal,
/// in Reihenfolge. Fehlt das Projekt oder ist es ein Auftrag an der Familie, ist die Kette leer.
QList<hierarchy::Gate> gatesOf(const Hierarchy &h, const Task &t);
/// Stand je Prüfschritt für den gemeldeten Commit. „Wartet auf Schritt n“ ist kein eigener Stand,
/// sondern `Open` samt `waitsFor`.
GateState gateState(const Task &t, const QString &gateKey);

/// 🔑 Die EINE Stelle, an der die Reihenfolge gilt (QTMUX-187, Punkt D): der erste Prüfschritt vor
/// diesem, der weder bestanden noch ausgenommen ist, samt Platz in der Kette (ab 1). Leer = der
/// Schritt ist an der Reihe. Urteil, Auskunft und Benachrichtigung fragen nur sie; gälte die
/// Reihenfolge nicht mehr, gäbe sie immer leer zurück.
struct GateAt {
    hierarchy::Gate gate;
    int number = 0;
};
std::optional<GateAt> waitsFor(const Hierarchy &h, const Task &t, const QString &gateKey);
/// Der Schritt, über den als Nächstes zu urteilen ist: offen und an der Reihe. Leer, wenn alles
/// erledigt ist oder eine Beanstandung aussteht.
std::optional<GateAt> gateInTurn(const Hierarchy &h, const Task &t);

/// Welchen Prüfschritt meint die Angabe? In dieser Folge, die erste, die trifft: Kennung · Name (ohne
/// Groß und klein) · alter Schlüssel (`test`, `review`, `review:<profil>`). Der Name geht vor, sonst
/// träfe `test` in der Kette „Test“, „Test 2“ immer beide. Mehrere Treffer = mehrdeutig.
QList<hierarchy::Gate> resolveGate(const Hierarchy &h, const Task &t, const QString &given);

/// Die Prüfanweisung eines Schritts, abgesetzt und mit Herkunft, für den Prüfer. Eine leere ergibt
/// den Satz, dass er nach eigenem Ermessen prüft. Leer, wenn der Schritt nicht in der Kette steht.
QString checkRequestBlock(const Hierarchy &h, const Task &t, const QString &gateKey);
/// Sind alle Tore der Kette für die gemeldete Fassung bestanden oder ausgenommen?
bool allGatesDone(const Hierarchy &h, const Task &t);
/// E9: Stand der gemeldete Commit schon in einer früheren Vorlage zur Prüfung? Dann sagt der
/// Commit allein nicht, welche Vorlage ein Prüfer gesehen hat. Im Zweifel (gekürzter Verlauf) ja.
bool commitReportedBefore(const Task &t);
/// Wer über dieses Tor des Auftrags urteilen darf (Stufe 5): Reviewer bzw. Tester mit passendem
/// Prüfprofil am Projekt des Auftrags ODER an dessen Familie, nie Empfänger oder Auftraggeber;
/// sortiert. Leer = das Tor ist unbesetzt. Jeder genannte darf urteilen, ein Urteil genügt
/// (ANNAHME B2). Ein Tor, das nicht in der Kette steht, hat niemanden.
QStringList gateJudges(const Hierarchy &h, const Task &t, const QString &gateKey);

/// Regel „wer darf“ (ohne Zustand). `gate` nur bei Urteil und Ausnahme. Bei `Assign` ist `t`
/// ein Entwurf mit `recipientUid`. Reine Funktion.
Reason whoMay(const Hierarchy &h, const Caller &c, Op op, const Task &t, const QString &gate = {});
/// Regel „in welchem Zustand“. `Assign` ist nur ohne Auftrag möglich (immer true).
bool stateAllows(Op op, State s);

/// Darf der Aufrufer den Auftrag sehen? Der Mensch alles; eine Sitzung mit Rolle als
/// Auftraggeber, Empfänger, freigebende Stelle oder wenn sie den Empfänger sehen darf
/// (`roleaccess::decide`, `View`): Ein Worker also nur seine eigenen.
bool mayView(const Hierarchy &h, const Caller &c, const Task &t);

/// Bezüge, die nicht mehr tragen (Sitzung ohne Zugehörigkeit, Projekt gelöscht). Gekennzeichnet,
/// nie gelöscht.
struct Orphans {
    bool assigner = false;
    bool recipient = false;
    bool node = false;
    bool project = false;
    /// Familien-Auftrag, dessen Projekt (das des Empfängers) nicht mehr zur Familie gehört
    /// (Projekt hat die Familie gewechselt oder verlassen, Stufe 5).
    bool family = false;
    bool any() const { return assigner || recipient || node || project || family; }
};
Orphans orphansOf(const Hierarchy &h, const Task &t);

/// Laufzeitnummer zu einer Sitzungskennung für Texte und Auskunft (-1 = läuft nicht).
using NumberOf = std::function<int(const QString &uid)>;

struct LoadResult {
    enum class Error { None, Empty, TooLarge, NotJson, Foreign, NewerVersion, BadVersion, Invalid, TooMany };
    Error error = Error::None;
    QString message;
    int version = 0;
    int cleaned = 0;         ///< wie `hierarchy::LoadResult::cleaned`
    bool ok() const { return error == Error::None; }
    /// wie `hierarchy::LoadResult::overwrite`
    hierarchy::LoadResult::Overwrite overwrite() const;
};

class Book {
public:
    const QList<Task> &tasks() const { return m_tasks; }
    const Task *find(const TaskRef &ref) const;
    /// Aufträge mit der Kennung „A-<n>“ (über alle Knoten).
    QList<TaskRef> byLabel(const QString &label) const;
    int openCount() const;

    /// Vergeben. Knoten und Projekt folgen aus dem Aufrufer: Coordinator → sein Projekt;
    /// Meta-Coordinator → seine Familie (Projekt = das des Empfängers); der Mensch → der Knoten
    /// des Empfängers.
    /// `partOf` (Stufe 5): ein offener Familien-Auftrag, dessen Empfänger der Vergebende ist;
    /// sonst `PartOfNotAllowed`.
    Result assign(const Hierarchy &h, const Caller &c, const QString &recipientUid,
                  const QString &title, const QString &pointer, qint64 nowMs,
                  const NumberOf &number = {}, const std::optional<TaskRef> &partOf = std::nullopt);
    /// Die Aufträge, die zu `ref` gehören (`partOf`), in Reihenfolge des Buchs.
    QList<TaskRef> partsOf(const TaskRef &ref) const;
    /// Die Teile davon, die weder ausgeliefert noch zurückgezogen sind. Solange es welche gibt, ist
    /// der Familien-Auftrag nicht fertig: `Submit`, `ApproveRelease` und `MarkReleased` lehnen mit
    /// `PartsOpen` ab. Zurückziehen geht immer, damit kein Auftrag an fremden Teilen hängen bleibt.
    QList<TaskRef> openPartsOf(const TaskRef &ref) const;
    /// Jeder andere Handgriff.
    Result apply(const Hierarchy &h, const Caller &c, const TaskRef &ref, Op op,
                 const OpArgs &args, qint64 nowMs, const NumberOf &number = {});

    /// D6: Nach einer Änderung der Prüfkette (nur der Mensch ändert sie) die offenen Aufträge neu
    /// beurteilen: Ein freigegebener Auftrag mit einem neuen, offenen Tor geht zurück zur Prüfung
    /// (eine Freigabe der Auslieferung verfällt), einer zur Prüfung ohne offenes Tor mehr wird
    /// freigegeben. Ein zurückgegebener Auftrag wartet weiter auf eine neue Meldung (D11).
    /// Liefert die Benachrichtigungen an die Betroffenen; `changed` die geänderten Aufträge.
    /// `previous` ist der Aufbau der letzten Beurteilung: Hat das Projekt seither eine andere
    /// Auslieferungsregel, bekommt eine neu zuständige Stelle Bescheid über das, was schon
    /// freigegeben auf sie wartet. Am Auftrag selbst ändert sich dabei nichts.
    QList<Notice> reevaluate(const Hierarchy &h, qint64 nowMs, QList<TaskRef> *changed = nullptr,
                             const Hierarchy *previous = nullptr);

    /// Aufträge, die der Aufrufer sehen darf, neueste zuerst.
    QList<Task> visibleTo(const Hierarchy &h, const Caller &c, bool includeClosed = true) const;
    /// Offene Aufträge, deren Empfänger die Sitzung ist.
    QList<Task> openFor(const QString &recipientUid) const;

    /// Auskunft über einen Auftrag (feste Schlüssel, für MCP und Oberfläche).
    /// D2: Mit `viewer` (Rolle mit begrenztem Blick) nennt sie die freigebende Stelle
    /// (`releaseBy`, `release.by`) nur, wenn der Fragende sie kennt: sich selbst, eine Sitzung,
    /// die er sehen darf, oder die Stelle, der er meldet (`reportTargets`). Sonst steht dort nur
    /// die Rolle (`{"role": …}`), ohne Kennung und Nummer. Ohne `viewer` (Mensch) alles.
    QJsonObject taskJson(const Hierarchy &h, const Task &t, const NumberOf &number = {},
                         const Caller *viewer = nullptr) const;

    QByteArray toJson() const;
    static LoadResult fromJson(const QByteArray &json, Book *out);

    bool operator==(const Book &o) const { return m_tasks == o.m_tasks && m_counters == o.m_counters; }

    /// D4: Größe von `toJson()` in Bytes, ohne das Buch zu serialisieren (wird je Änderung um
    /// den geänderten Auftrag fortgeschrieben; nur beim ersten Abruf einmal ganz gerechnet).
    qint64 bytes() const;
    /// Offene Aufträge an einem Knoten.
    int openCountAt(const hierarchy::NodeRef &node) const;
    /// Bytes der Aufträge an einem Knoten (offene und abgeschlossene, ohne Trennzeichen).
    qint64 bytesAt(const hierarchy::NodeRef &node) const;
    qint64 maxBytes() const;
    /// Harte Grenze ohne den Rest, der allein der kleinsten Form einer Rücknahme gehört.
    qint64 trimmedMaxBytes() const;
    /// Grenze für das Wachsen der üblichen Handgriffe (harte Grenze ohne Reserve).
    qint64 softMaxBytes() const { return maxBytes() - maxBytes() / limits::kClearReserveDivisor; }
    /// Anteil eines Knotens.
    qint64 nodeMaxBytes() const { return maxBytes() / limits::kNodeShareDivisor; }

    /// Test-Naht: Größengrenze für Buchtests ohne 8 MB (0 = `limits::kMaxJsonBytes`).
    void setMaxBytesForTest(qint64 n) { m_maxBytesForTest = n; }

private:
    Task *findMutable(const TaskRef &ref);
    void recompute(const Hierarchy &h, Task &t) const;
    void pruneClosed(const TaskRef &latest);
    /// Abgeschlossene in der Reihenfolge, in der sie Platz machen: die eigenen des Knotens, dann
    /// fremde, je die ältesten zuerst; die jüngsten `kKeptPerNode` jedes fremden nur mit `withProtected`.
    QList<int> closedInOrder(const QString &node, const TaskRef &keep, bool withProtected) const;
    void addEvent(Task &t, Op op, const Caller &c, const QString &detail, qint64 nowMs) const;
    static qint64 taskBytes(const Task &t);
    static void trimOwn(Task &t, qint64 limitBytes);
    /// Welche abgeschlossenen Aufträge (am längsten abgeschlossen zuerst) müssten wegfallen, damit
    /// das Buch `needTotal` und der Knoten `node` `needNode` Bytes frei hat? Nichts = es reicht
    /// nicht. Indizes absteigend.
    std::optional<QList<int>> planDrops(qint64 needTotal, qint64 needNode, const QString &node,
                                        const TaskRef &keep, bool withProtected = false) const;
    void dropAt(const QList<int> &indicesDescending);
    static qint64 frameBytes(const QMap<QString, int> &counters);

    QList<Task> m_tasks;
    QMap<QString, int> m_counters;   // "<kind>:<id>" → letzte vergebene Nummer
    qint64 m_maxBytesForTest = 0;
    bool m_namesPending = false;     // aus einem Buch vor QTMUX-187: Namen am Urteil noch nachtragen
    mutable qint64 m_bytes = -1;     // −1 = noch nicht gerechnet (dann auch m_nodeBytes nicht)
    mutable QMap<QString, qint64> m_nodeBytes;
};

/// Schlüssel eines Knotens für Zähler und Kennungen: `project:<id>` bzw. `family:<id>`.
QString nodeKey(const NodeRef &n);

/// Ein gespeicherter Schlüssel, der mit `nodeKey` beginnt, mit ersetzter Kennung, wenn sie beschädigt ist
/// (`hierarchy::safeId`). `tail`: Zeichen, ab dessen letztem Vorkommen etwas anderes folgt (`#5`, `|worker`).
QString safeNodeKey(const QString &stored, QChar tail = {});

/// Name eines Prüfschritts für die Anzeige und für Agenten. Gibt es ihn noch, gilt sein heutiger, auch wenn
/// am Urteil ein anderer steht: Den kann inzwischen ein anderer Schritt tragen. `then` nur für einen entfernten.
QString gateName(const Hierarchy &h, const Task &t, const QString &gate, const QString &then = {});

}  // namespace qtmux::taskbook
