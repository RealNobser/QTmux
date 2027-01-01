#pragma once

#include <QObject>
#include <QByteArray>
#include <QHash>
#include <QString>
#include <QRect>
#include <QPoint>
#include <deque>
#include <limits>
#include <vector>

struct VTerm;
struct VTermScreen;
struct VTermState;

namespace qtmux {

struct ColorScheme;

/// Eine gerenderte Terminalzelle in Qt-freundlicher Form.
struct Cell {
    QString text;                 // ein Graphem (meist 1 Codepoint)
    quint32 fg = 0;               // 0xRRGGBB, gueltig nur wenn !fgDefault
    quint32 bg = 0;               // 0xRRGGBB, gueltig nur wenn !bgDefault
    bool fgDefault = true;        // Theme-Vordergrund verwenden
    bool bgDefault = true;        // Theme-Hintergrund verwenden
    bool bold = false;
    bool faint = false;           // SGR 2 (dim) — Vordergrund abgedunkelt rendern
    bool italic = false;
    bool underline = false;
    bool reverse = false;
    quint8 width = 1;             // 1 = normal, 2 = doppelt breit (CJK)
    quint32 link = 0;             // Hyperlink des Programms (OSC 8): Kennung für
                                  // VtScreen::hyperlink(), 0 = keiner
    bool restored = false;        // aus dem Verlauf eines früheren Laufs (inputRestored)
};

/// Wrapper um libvterm: parst VT-/ANSI-Bytes, hält den Screen-State + Scrollback
/// und meldet Damage-Regionen, damit das TerminalItem nur Geändertes neu rendert.
class VtScreen : public QObject {
    Q_OBJECT
public:
    explicit VtScreen(int rows, int cols, QObject *parent = nullptr);
    ~VtScreen() override;

    /// Bytes vom Backend (PTY/SSH/…) in den Parser geben.
    void inputWrite(const QByteArray &data);
    /// Dasselbe für den gespeicherten Verlauf eines früheren Laufs: Seine Zellen tragen `Cell::restored`, auch nachdem sie
    /// gerollt oder umgebrochen sind. Sitzungsnummern darin meinen heute andere Sitzungen.
    void inputRestored(const QByteArray &data);

    /// „Bildschirm leeren" **unter Erhalt des Scrollbacks** (QTMUX-61): Alles oberhalb der
    /// Cursorzeile wandert in den Scrollback, die Cursorzeile (typischerweise der Prompt)
    /// rückt an den oberen Rand. Nichts geht verloren — im Gegensatz zum `clear` der Shell,
    /// das je nach Agent/TUI den Verlauf verwirft.
    ///
    /// Bewusst hier statt in der GUI: Die Sequenz wird in den **eigenen** Parser gespeist
    /// (nicht ans PTY geschickt), die Shell bemerkt davon nichts und muss nichts neu zeichnen.
    /// Gerollt wird mit CSI S (Scroll Up); dabei ruft libvterm für jede oben hinausgeschobene
    /// Zeile den sb_pushline-Callback — genau darüber landet sie im Scrollback.
    /// ⚠️ Der Cursor wandert bei CSI S **nicht** mit, er muss anschließend gesetzt werden;
    /// sonst stünde er auf einer inzwischen leeren Zeile unterhalb des Prompts.
    /// Steht der Cursor bereits in Zeile 0, passiert nichts (CSI 0 S würde sonst als
    /// „scrolle um 1" gelesen und eine Zeile ohne Not verschlucken).
    /// @return true, wenn tatsächlich gerollt wurde.
    bool clearViewportKeepScrollback();

    void setSize(int rows, int cols);
    int rows() const { return m_rows; }
    int cols() const { return m_cols; }

    /// Zelle des sichtbaren Bildschirms (0-basiert).
    Cell cell(int row, int col) const;

    /// Sichtbarer Bildschirm als Klartext (Zeilen mit \n, rechte Leerzeichen entfernt).
    QString screenText() const;
    /// Gesamte Scrollback-Historie als Klartext (älteste Zeile zuerst), ohne den
    /// sichtbaren Bildschirm. Leer, wenn kein Scrollback vorhanden.
    QString scrollbackText() const;

    /// Scrollback + sichtbaren Bildschirm als ANSI-Byte-Strom serialisieren, der beim
    /// Wiedereinspeisen über inputWrite() Inhalt UND Attribute (Farben/Bold/…) farbgetreu
    /// reproduziert (Session-Restore, QTMUX-81 Stufe 2). SGR wird nur bei Stiländerung
    /// emittiert, rechte Leerzellen werden getrimmt, jede Zeile endet mit CR/LF.
    QByteArray serializeAnsi() const;

    QPoint cursor() const { return m_cursor; }
    bool cursorVisible() const { return m_cursorVisible; }
    QString title() const { return m_title; }

    /// Ziel eines vom Programm ausgezeichneten Hyperlinks (OSC 8), wie gesendet. `id` ist
    /// `Cell::link`. Leer, wenn die Kennung unbekannt ist: 0, oder so alt, dass ihr Eintrag
    /// verdrängt wurde (`kMaxHyperlinks`). Das Ziel ist UNGEPRÜFT, es stammt aus fremder
    /// Ausgabe; ob es geöffnet werden darf, entscheidet `LinkDetector::declaredTarget`.
    QString hyperlink(quint32 id) const;
    /// Obergrenzen für das, was ein Programm per OSC 8 ablegen darf. Ein längeres Ziel wird
    /// nicht gekürzt, sondern ist kein Link: Ein gekürztes Ziel wäre ein anderes Ziel.
    static constexpr int kMaxHyperlinks = 2048;
    static constexpr int kMaxHyperlinkBytes = 2048;

    int scrollbackCount() const { return static_cast<int>(m_scrollback.size()); }
    /// Wie viele Zeilen seit Sitzungsbeginn oben aus dem Scrollback gefallen sind (Grenze
    /// kMaxScrollback). `absolute Zeile + scrollbackDropped()` ist eine Zeilennummer, die
    /// sich bei keinem Scrollen ändert; die absolute Zeile rutscht an der Grenze dagegen
    /// bei jeder neuen Zeile um eins.
    qint64 scrollbackDropped() const { return m_scrollbackDropped; }
    /// Scrollback-Zeile (0 = älteste).
    const std::vector<Cell> &scrollbackLine(int index) const { return m_scrollback[index].cells; }
    /// Ist die Scrollback-Zeile ein weicher Umbruch (Flow-Fortsetzung) der vorigen?
    /// (Für Copy: an solchen Grenzen KEIN \n einfügen — eine logische Zeile.)
    bool scrollbackContinuation(int index) const { return m_scrollback[index].continuation; }
    /// Ist die sichtbare Zeile `row` eine Flow-Fortsetzung der vorigen Zeile?
    bool lineContinuation(int row) const;
    /// Gehört die Zeile `absRow` (0 = älteste Scrollback-Zeile, danach der Sichtbereich) beim
    /// Kopieren und im Verlaufs-Abzug zur vorigen Zeile, also OHNE Zeilenumbruch dazwischen?
    ///
    /// Am forkpty-Host ist das die Fortsetzungs-Marke, unverändert. Unter ConPTY sagt die Marke
    /// weniger (s. `conPtyHost`): Dort trägt sie auch eine Zeile, die mit der vorigen nichts
    /// zu tun hat. Sicher erkennen lässt sich das nicht, die Bytes sind dieselben. Deshalb gilt
    /// dort nur eine Regel, die nie zusätzlich verbindet: Endet die vorige Zeile am Rand mit
    /// mindestens zwei leeren Zellen, zählt die Marke nicht. Ein Umbruch dort fiele ohnehin in
    /// Leerraum; ein Wort oder ein Befehl, der über den Rand läuft, bleibt eine Zeile.
    /// Für den Reflow gilt die Regel NICHT: Er muss so rechnen wie ConPTY selbst.
    bool joinsPreviousLine(int absRow) const;

    /// Bracketed-Paste-Markierungen (ESC[200~ / ESC[201~) ausgeben — libvterm sendet
    /// sie über die Output-Callback NUR, wenn die Anwendung DECSET 2004 aktiviert hat.
    /// Eine Einfügung wird zwischen startPaste()/endPaste() geklammert.
    void startPaste();
    void endPaste();

    /// Maus-Tracking-Modus der Anwendung: 0=aus, 1=Klick, 2=Drag, 3=Move (aus
    /// DECSET 1000/1002/1003). Ist er ungleich 0, sollen Maus-/Scrollrad-Events an
    /// die Anwendung gemeldet werden (statt lokal zu scrollen/selektieren).
    int mouseTracking() const { return m_mouseTracking; }
    /// Ist der **Alternate Screen** aktiv (DECSET 1049)? Vollbild-TUIs — Agenten,
    /// vim, htop, less — laufen dort; eine Shell am Prompt ist im Primary Screen.
    /// Das Maus-Reporting wird nur im Alt-Screen weitergeleitet (QTMUX-102-Nachbar):
    /// So schickt ein nach einem TUI-Abbruch **hängen gebliebenes** Tracking-Flag keine
    /// SGR-Codes mehr in die zurückkehrende Shell, ohne die TUI-Maus zu brechen.
    bool altScreen() const { return m_altScreen; }
    /// Hat die Anwendung **Alternate Scroll** verlangt (DECSET 1007)? Damit bittet sie
    /// das Terminal, Mausrad-Bewegungen im Alt-Screen als **Cursor-Tasten** zu schicken —
    /// ohne Maus-Tracking einzuschalten. Genau das tut der Codex-Agent: er setzt 1049h +
    /// 1007h und **kein** 1000/1002/1003/1006 (am Binary belegt). Ohne Auswertung ist das
    /// Rad in so einer App tot, weil im Alt-Screen auch der lokale Scrollback leer ist.
    bool altScroll() const { return m_altScroll; }
    /// Bei einer Größenänderung den **sichtbaren Bildschirm neu umbrechen** (libvterm-
    /// Reflow): weich umbrochene Zeilen werden auf die neue Breite verteilt, was oben
    /// nicht mehr passt, wandert mit Fortsetzungs-Flag in den Scrollback.
    ///
    /// 🔑 Eingeschaltet nur für Sessions, deren PTY-Host **ConPTY** ist (Session
    /// entscheidet, s. `Session::conPtyHost`). ConPTY bricht seinen eigenen Puffer bei
    /// jeder Größenänderung um und malt danach den Sichtbereich ab `ESC[H` neu — ohne
    /// zu scrollen. Was bei ihm dabei über den Sichtbereich hinausgeschoben wurde,
    /// erfährt das Terminal nie; es muss dieselbe Umverteilung SELBST machen, sonst
    /// überschreibt die Neuzeichnung die oberste(n) Zeile(n), und sie fehlen für immer
    /// im Verlauf (am Windows-11-Mitschnitt gemessen: cmd ohne Clink 1 Zeile, mit Clink
    /// bis 2 Zeilen je Runde — Clink macht die Zeilen länger). Windows Terminal und
    /// xterm.js reflowen aus demselben Grund selbst.
    /// Der Scrollback selbst wird NICHT umgebrochen (feste `Cell`-Vektoren).
    void setReflow(bool on);
    bool reflow() const { return m_reflow; }
    /// Kommen die Bytes aus ConPTY? Dasselbe Kennzeichen wie `reflow()`, hier für eine zweite
    /// Folge: Unter ConPTY belegt eine Fortsetzungs-Marke nicht, dass zwei Zeilen
    /// zusammengehören. Die Windows-Konsole merkt sich eine Zeile als „umbrochen“, sobald ein
    /// Programm in ihre letzte Spalte schreibt, und nimmt das nur bei einem Zeilenvorschub aus
    /// dieser Zeile zurück. Verlässt das Programm die Zeile per Cursor-Befehl (Claude Code tut
    /// das: `CR`, `ESC[1B`), bleibt der Vermerk, auch über `ESC[2K` hinweg. ConPTY gibt so eine
    /// Zeile ohne CRLF aus, bei kürzerem Inhalt mit Leerzeichen bis zum Rand aufgefüllt, und
    /// das nächste Zeichen bricht hier ganz regulär um. Der Bytestrom ist derselbe wie bei
    /// einer wirklich überlangen Zeile (an Windows 10.0.26200 mit Probe-Bytes gemessen,
    /// Feature-Referenz „Fortsetzungs-Marken unter ConPTY“). Folgen: `joinsPreviousLine`
    /// und die Randregel in `ScreenLinks`.
    bool conPtyHost() const { return m_reflow; }
    /// Hängende Eingabe-Reporting-Modi lösen (Maus-Tracking, SGR-Maus, Bracketed Paste)
    /// und Attribute/Cursor normalisieren — **ohne** den Bildschirm zu leeren oder den
    /// Alt-Screen umzuschalten. Der manuelle Notausgang, wenn ein TUI unsauber endete
    /// (Crash, `kill`, SSH-Abbruch) und Modi zurückließ. Die Sequenzen gehen in den
    /// EIGENEN Parser (nicht ans PTY) → `m_mouseTracking` wird über den normalen
    /// cbSetMouse-Pfad sauber auf 0 gesetzt.
    void resetInputModes();
    /// Mausbewegung an die Anwendung melden (0-basierte Zelle). No-op ohne Tracking;
    /// libvterm sendet nur, wenn der aktive Modus die Bewegung verlangt.
    void mouseMove(int row, int col, Qt::KeyboardModifiers mods);
    /// Maustaste an die Anwendung melden. button: 1=links, 2=mitte, 3=rechts,
    /// 4=Rad hoch, 5=Rad runter. Setzt intern erst die Position, dann das Ereignis.
    void mouseButton(int button, bool pressed, int row, int col,
                     Qt::KeyboardModifiers mods);

    /// Zuletzt von der Shell SELBST gemeldetes Arbeitsverzeichnis (OSC 7, QTMUX-108),
    /// bereits prozent-dekodiert und ohne den URL-Anteil. Leer, wenn nie gemeldet.
    /// 🔑 Für PowerShell, `ssh` und Container ist das der EINZIGE belastbare Weg: dort
    /// steht das Win32-/Prozess-Arbeitsverzeichnis nicht für das, was der Anwender sieht
    /// (`Set-Location` ruft kein `SetCurrentDirectory`) — oder es gehört einer ganz
    /// anderen Maschine.
    QString reportedWorkingDirectory() const { return m_reportedDir; }
    /// Host-Teil der letzten OSC-7-Meldung, roh wie gemeldet (leer = kein Host angegeben).
    QString reportedWorkingDirectoryHost() const { return m_reportedHost; }
    /// Gehört das gemeldete Verzeichnis zu DIESER Maschine (leerer Host, `localhost`
    /// oder der eigene Rechnername)? Bei false ist der Pfad zwar gültig, aber auf einem
    /// fremden Rechner — er darf also nicht als lokales Verzeichnis weiterverwendet werden.
    bool reportedWorkingDirectoryIsLocal() const { return m_reportedLocal; }

    /// Setzt die libvterm-Palette (16 ANSI-Farben + Default-fg/bg) aus einem Schema
    /// und stößt eine vollständige Neuzeichnung an. Default-fg/bg rendert das
    /// TerminalItem über das Theme; hier v. a. für korrekte ANSI-/Reverse-Farben.
    void applyColorScheme(const ColorScheme &scheme);

signals:
    /// Geänderter Bereich in Zellkoordinaten (col/row).
    void damaged(const QRect &cells);
    void cursorMoved();
    void bell();
    void titleChanged(const QString &title);
    /// Antworten des Terminals (z. B. Device-Status), die zurück ins Backend müssen.
    void outputToPty(const QByteArray &data);
    /// Desktop-/App-Notification (OSC 9 bzw. OSC 777).
    void notify(const QString &text);
    /// Fortschritt (OSC 9;4): state 0=aus, 1=normal, 2=Fehler, 3=unbestimmt,
    /// 4=pausiert/Warnung; value 0..100 (bei 3 ohne Bedeutung).
    void progress(int state, int value);
    /// Shell-Integrations-Prompt-Marker (OSC 133): kind 'A'/'B'/'C'/'D'.
    /// exitCode gilt nur für 'D' (sonst -1).
    void promptMarker(char kind, int exitCode);
    /// Strukturiertes Agenten-Ereignis (OSC 777 ; qtmux-event ; <kind> ; <text>):
    /// kind = done/question/error/info. Für die Inter-Agenten-Benachrichtigung.
    void agentEvent(const QString &kind, const QString &text);
    /// Die Shell hat ihr Arbeitsverzeichnis gemeldet (OSC 7, QTMUX-108). `path` ist
    /// dekodiert, `host` roh wie gemeldet, `local` = gehört zu dieser Maschine.
    /// Feuert nur bei echten Änderungen — die Shell sendet OSC 7 an JEDER Prompt.
    void workingDirectoryReported(const QString &path, const QString &host, bool local);
    /// Ein Programm möchte Text in die Zwischenablage legen (OSC 52); der Text ist
    /// bereits Base64-dekodiert. Gui-frei gehalten — das Setzen der Zwischenablage macht
    /// das TerminalItem, `qtmux_core` kennt QClipboard nicht.
    /// 🔑 Der einzige Weg, auf dem ein Programm auf einem ENTFERNTEN Rechner (SSH,
    /// Container) oder eines mit EIGENER Maus-Auswahl (Agenten-TUI im Alt-Screen) Text in
    /// die lokale Zwischenablage bekommt: Dort hat QTmux selbst gar keine Auswahl.
    void clipboardWriteRequested(const QString &text);

public:
    // Interne Handler — von den C-Callbacks in VtScreen.cpp aufgerufen.
    // (public, da die freien libvterm-Callbacks darauf zugreifen; nutze sie nicht direkt.)
    void cbDamage(int startRow, int startCol, int endRow, int endCol);
    void cbMoveCursor(int row, int col, bool visible);
    void cbBell();
    bool cbResize(int rows, int cols);
    void cbSetTitle(const QString &title);
    /// Ein Titel kann in Stücken ankommen; gesetzt wird er erst ganz.
    void cbTitlePart(const char *str, int len, bool initial, bool final);
    void cbPushScrollback(std::vector<Cell> &&line, bool continuation);
    void cbOutput(const QByteArray &data);
    void cbSetMouse(int mode);
    void cbSetAltScreen(bool on);
    void cbSetAltScroll(bool on);
    /// Sammelt die (von libvterm bereits Base64-dekodierten) OSC-52-Fragmente.
    void cbSelectionSet(unsigned mask, const char *str, int len, bool initial, bool final);
    /// Sammelt OSC-Fragmente (libvterm liefert sie ggf. stückweise) und parst sie.
    void cbOsc(int command, const char *str, int len, bool initial, bool final);

private:
    VTerm *m_vt = nullptr;
    VTermScreen *m_screen = nullptr;
    VTermState *m_state = nullptr;   // für vterm_state_get_lineinfo (Flow-Continuation)
    int m_rows = 0;
    int m_cols = 0;
    QPoint m_cursor{0, 0};
    bool m_cursorVisible = true;
    QString m_title;
    QByteArray m_titlePart;
    int m_mouseTracking = 0;   // VTERM_PROP_MOUSE: 0=aus,1=Klick,2=Drag,3=Move
    bool m_altScreen = false;  // VTERM_PROP_ALTSCREEN: Vollbild-TUI aktiv (DECSET 1049)
    bool m_altScroll = false;  // VTERM_PROP_ALTSCROLL: Rad als Cursor-Tasten (DECSET 1007)
    bool m_reflow = false;     // libvterm-Reflow bei setSize (nur ConPTY, s. setReflow)

    // OSC 52: Puffer, in den libvterm das Base64 dekodiert, plus der eingesammelte Text.
    // `kMaxClipboardBytes` deckelt, was ein Programm ablegen darf — ein Agent, der
    // versehentlich eine Logdatei durchreicht, soll die Zwischenablage nicht sprengen.
    static constexpr int kSelectionBufSize = 4096;
    static constexpr int kMaxClipboardBytes = 1 << 20;   // 1 MiB
    char m_selectionBuf[kSelectionBufSize] = {};
    QByteArray m_selectionText;
    bool m_selectionOverflow = false;

    // Scrollback-Zeile + ob sie ein weicher Umbruch der vorigen ist (für Copy).
    struct SbLine {
        std::vector<Cell> cells;
        bool continuation = false;
    };
    std::deque<SbLine> m_scrollback;
    qint64 m_scrollbackDropped = 0;
    static constexpr int kMaxScrollback = 10000;
    /// Zeilen liegen in voller Breite da, auch leere. Bis 1024 Spalten gilt allein die Zahl der Zeilen; darüber werden es
    /// weniger, damit der Verlauf nicht mit der Breite wächst (rund 0,5 GB ohne den Text, bei 4096 Spalten sonst 2 GB).
    static constexpr qint64 kMaxScrollbackCells = qint64(kMaxScrollback) * 1024;
    qint64 m_scrollbackCells = 0;

    int m_oscCommand = -1;     // aktuell gesammelte OSC-Nummer
    QByteArray m_oscBuffer;    // akkumulierte OSC-Fragmente bis 'final'
    bool m_oscOverflow = false; // Sequenz über kMaxOscBytes: wird als Ganzes verworfen
    static constexpr int kMaxOscBytes = 1 << 16;

    // OSC 8: Die Zelle trägt nur eine Kennung, das Ziel steht hier. Schlüssel ist
    // `<id-Parameter>;<Ziel>`: Gleiche Angaben bekommen dieselbe Kennung, so gehören die
    // Zeilen eines umbrochenen Links zusammen. Kennung = m_linkBase + Index. Ist die Tabelle
    // voll, fällt der älteste Eintrag heraus; seine Zellen sind dann keine Links mehr.
    quint32 internHyperlink(const QByteArray &idParam, const QByteArray &uri);
    void setPenHyperlink(quint32 id);
    /// Kennung des Stifts für Text ohne Hyperlink aus einem früheren Lauf. internHyperlink vergibt sie nie.
    static constexpr int kRestoredMark = std::numeric_limits<int>::max();
    bool m_restoring = false;
    std::deque<QByteArray> m_linkKeys;
    QHash<QByteArray, quint32> m_linkIds;
    quint32 m_linkBase = 1;

    QString m_reportedDir;        // OSC 7: gemeldetes Arbeitsverzeichnis (dekodiert)
    QString m_reportedHost;       // OSC 7: Host-Teil, roh wie gemeldet
    bool m_reportedLocal = true;  // OSC 7: gehört der Pfad zu dieser Maschine?
};

} // namespace qtmux
