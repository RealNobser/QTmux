#pragma once

#include <QList>
#include <QtGlobal>

#include <functional>

namespace qtmux::barplan {

/// Umschaltregel der Status- und der Kopfleiste (QTMUX-204): Was steht bei dieser Breite wie da?
/// Gui-frei und ohne Zustand. Die Breiten misst der Aufrufer, die bisherige Stufe merkt er sich.
///
/// 🔑 Regel des Entwurfs: „Das Wort geht, das Zeichen bleibt.“ Was ruht, weicht zuerst ins
/// Mehr-Menü; ein wichtiger Zustand verliert nur sein Wort, nie sein Zeichen. Beide Leisten haben
/// eine feste Folge von Stufen; es gilt die erste, die passt.
///
/// 🔑 Neu gerechnet wird bei Breite, Zustand, Sprache und Schrift, NICHT beim Titel der
/// Sitzung: Er ist hier bewusst kein Eingang, dafür steht eine feste Reserve. Ein wechselnder
/// Titel verschiebt so keine Anzeige.

/// So viel mehr Platz muss frei sein, bevor eine größere Stufe zurückkommt.
inline constexpr qreal kSlack = 24;

/// Erste Stufe, deren Bedarf in `width` passt; passt keine, die letzte. `previous` ist die zuletzt
/// gewählte Stufe (-1 = keine): Zurück geht es je Stufe erst mit `slack` Punkten Spielraum, enger
/// wird es sofort. Stufen ohne Inhalt haben den Bedarf ihrer Vorgängerin und kommen nie heraus.
int chooseStep(const QList<qreal> &needs, qreal width, int previous = -1, qreal slack = kSlack);

enum class McpState { Off, Local, Lan };

// --- Statusleiste --------------------------------------------------------------------

/// Felder in der Reihenfolge der Leiste, von links nach rechts (davor die Sitzung, danach Mehr).
enum class Field {
    Sessions, OwnerWaits, Waiting, Errors, Stalled, Inexact, Summary,
    Grid, Mcp, Vault, Broadcast, Design
};
inline constexpr int kFieldCount = int(Field::Design) + 1;

enum class Form {
    Absent,   ///< gibt es gerade nicht (Meldung mit 0, kein Raster); „0 Sessions“ steht da
    Full,     ///< ausgeschrieben
    Short,    ///< kürzerer Text: MCP „LAN“, Design ohne Farbschema
    Icon,     ///< nur Zeichen; bei Zählern Zeichen und Zahl
    Menu,     ///< nur im Mehr-Menü
    Summed    ///< in der gemeinsamen Zahl aller Meldungen enthalten
};

/// Stufen der Statusleiste; der Wert k heißt: Schritte 1 bis k sind gegangen.
enum StatusStep {
    StatusAll, SchemeGone, DesignGone, BroadcastOffGone, VaultLockedGone, GridGone, McpLocalGone,
    SessionsGone, McpLanShort, VaultOpenIcon, BroadcastOnIcon, InexactIcon, StalledIcon,
    OwnerWaitsIcon, WaitingIcon, ErrorsIcon, TitleShrinks, OneNumber
};
inline constexpr int kStatusSteps = OneNumber + 1;

struct StatusState {
    int sessions = 0;
    int ownerWaits = 0;
    int waiting = 0;
    int errors = 0;
    int stalled = 0;
    int inexact = 0;
    bool grid = false;         ///< Rastergröße bekannt (es gibt ein Terminal)
    McpState mcp = McpState::Off;
    bool vaultOpen = false;
    bool broadcast = false;
};

/// Breite des TEXTES eines Felds in dieser Form (Zeichen und Abstände rechnet der Plan dazu).
/// Bei `Icon` ist das für Zähler die Zahl; für Vault und Broadcast wird nicht gefragt.
using TextWidth = std::function<qreal(Field, Form)>;

inline constexpr qreal kFieldMinWidth = 28;
inline constexpr qreal kFieldPadding = 7;     ///< links und rechts
inline constexpr qreal kFieldIcon = 12;
inline constexpr qreal kFieldIconGap = 4;     ///< zwischen Zeichen und Text
inline constexpr qreal kFieldSpacing = 2;
inline constexpr qreal kStatusMargin = 6;     ///< links und rechts
inline constexpr qreal kStatusMore = 28;      ///< Mehr-Knopf, immer da
inline constexpr qreal kSessionReserve = 246;
inline constexpr qreal kSessionReserveShrunk = 126;   ///< ab `TitleShrinks`

/// Ganze Breite eines Felds, auf Punkte aufgerundet. `textWidth` 0 = nur Zeichen.
qreal fieldWidth(qreal textWidth, bool icon);
/// Trägt das Feld in diesem Zustand ein Zeichen? (Wichtiges immer, Ruhiges nie.)
bool hasIcon(Field f, const StatusState &s);

struct FieldPlan {
    Field field = Field::Sessions;
    Form form = Form::Absent;
    qreal width = 0;           ///< ganze Breite in der Leiste, 0 = steht dort nicht
    bool inBar() const { return form == Form::Full || form == Form::Short || form == Form::Icon; }
};

struct StatusPlan {
    int step = 0;
    QList<FieldPlan> fields;   ///< alle Felder in der Reihenfolge der Leiste
    qreal need = 0;            ///< kleinste Breite, in die diese Stufe passt
    /// Was der aktiven Sitzung bleibt, samt ihrem Innenabstand. Nur unter der letzten Stufe
    /// kleiner als die Reserve.
    qreal sessionWidth = 0;
    FieldPlan field(Field f) const { return fields.value(int(f)); }
};

/// Dieselbe Stufe unabhängig von der Breite (für Bedarf und Tests).
StatusPlan statusAt(int step, const StatusState &s, const TextWidth &text);
/// Der Plan für `width` Punkte Leiste; `previousStep` wie bei `chooseStep`.
StatusPlan statusPlan(const StatusState &s, const TextWidth &text, qreal width,
                      int previousStep = -1);

// --- Kopfleiste ----------------------------------------------------------------------

/// Knöpfe in der Reihenfolge der Leiste. Neue Sitzung, Pfeil, Suche, Einstellungen und (sobald
/// etwas gewichen ist) Mehr stehen immer da und fehlen darum hier.
enum class Button {
    Ssh, Serial, Connections, Vault, CloseSession, SplitH, SplitV, Broadcast,
    Overview, Design, Mcp, About
};
inline constexpr int kButtonCount = int(Button::About) + 1;

enum HeaderStep {
    HeaderAll, InfoGone, SearchShort, ConnectionsGone, SearchButton, SplitGone, HintShort,
    QuietGone, HintIcon, CloseGone, ActiveGone
};
inline constexpr int kHeaderSteps = ActiveGone + 1;

enum class HintForm { None, Full, Short, Icon };
enum class MoreDot { None, Accent, Warn };

struct HeaderState {
    McpState mcp = McpState::Off;
    bool vaultOpen = false;
    bool broadcast = false;
    bool overviewOpen = false;
    bool statusBarHidden = false;   ///< dann steht „LAN“ am MCP-Knopf
    bool hint = false;              ///< Update-Hinweis da
    bool hintClosable = false;      ///< mit Schließkreuz
};

/// Maße der Kopfleiste. Vorgaben aus dem Entwurf; wer anders misst, setzt sie.
struct HeaderMetrics {
    qreal button = 36;
    qreal caret = 22;
    qreal separator = 13;           ///< samt Abstand
    qreal spacing = 3;
    qreal margin = 8;
    qreal mcpLan = 62;
    qreal searchMin = 180;
    qreal searchMinShort = 130;
    qreal searchMax = 340;
    qreal hintGap = 6;              ///< zwischen Leiste und Hinweis
    qreal hintIcon = 30;
    qreal hintLead = 28;            ///< Rand und Zeichen vor dem Text
    qreal hintClose = 37;           ///< hinter dem Text, mit Schließkreuz
    qreal hintTail = 10;            ///< hinter dem Text, ohne
    qreal hintTextFull = 0;         ///< gemessen
    qreal hintTextShort = 0;        ///< gemessen
};

struct HeaderPlan {
    int step = 0;
    QList<bool> inBar;              ///< je `Button`; falsch = im Mehr-Menü
    bool shows(Button b) const { return inBar.value(int(b), true); }
    bool more = false;              ///< Mehr-Knopf da
    MoreDot dot = MoreDot::None;    ///< ein aktiver Knopf liegt im Menü
    bool mcpLabel = false;          ///< „LAN“ am MCP-Knopf
    bool searchAsButton = false;
    /// Breite des Suchfelds (als Knopf die des Knopfs).
    qreal searchWidth = 0;
    /// „Suchen …“ statt „Befehl suchen …“. Hängt an der Breite, nicht an der Stufe: Weichen die
    /// Verbindungsknöpfe, ist das Feld wieder breit genug für den ganzen Text.
    bool searchShortText = false;
    HintForm hint = HintForm::None;
    qreal hintWidth = 0;
    qreal need = 0;
};

HeaderPlan headerAt(int step, const HeaderState &s, const HeaderMetrics &m);
HeaderPlan headerPlan(const HeaderState &s, const HeaderMetrics &m, qreal width,
                      int previousStep = -1);

} // namespace qtmux::barplan
