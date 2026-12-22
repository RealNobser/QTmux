#pragma once

#include <QQuickItem>
#include <QTimer>
#include <QFont>
#include <QColor>
#include <QImage>
#include <QPointer>
#include "DropText.h"
#include "GlyphAtlas.h"
#include "ImagePreview.h"
#include "LinkDetector.h"
#include "PastedImages.h"
#include "RemoteFiles.h"
#include "ScreenLinks.h"
#include "StoredImage.h"
#include "TerminalSearch.h"
#include "TerminalSelection.h"

#include <functional>

QT_BEGIN_NAMESPACE
class QWheelEvent;
class QPainter;
class QSGNode;
QT_END_NAMESPACE

namespace qtmux {

class Session;
class VtScreen;
struct Cell;

/// QML-Item, das eine zugewiesene Session darstellt.
///
/// Rendering über den Scene-Graph mit GPU-Glyph-Atlas (QTMUX-6): Hintergrund/Cursor/
/// Selektion als farbige Quads, Glyphen als texturierte Quads aus einem dynamischen
/// Atlas (siehe GlyphAtlas + Glyph-Material); Ligaturen laufen ebenfalls im GPU-Pfad
/// (Glyph-Index-Atlas + Run-Shaping). Als Rückfallnetz existiert ein
/// QPainter-in-QImage-Pfad (`gpuRendering=false`).
/// Besitzt die Session NICHT — die gehört dem SessionModel (ermöglicht Split-Panes
/// und Session-Wechsel ohne Neustart).
class TerminalItem : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QObject *session READ session WRITE setSession NOTIFY sessionChanged)
    Q_PROPERTY(int pointSize READ pointSize WRITE setPointSize NOTIFY fontChanged)
    Q_PROPERTY(QString fontFamily READ fontFamily WRITE setFontFamily NOTIFY fontChanged)
    Q_PROPERTY(bool ligatures READ ligatures WRITE setLigatures NOTIFY fontChanged)
    Q_PROPERTY(bool gpuRendering READ gpuRendering WRITE setGpuRendering NOTIFY gpuRenderingChanged)
    Q_PROPERTY(QColor backgroundColor READ backgroundColor WRITE setBackgroundColor NOTIFY colorsChanged)
    Q_PROPERTY(QColor foregroundColor READ foregroundColor WRITE setForegroundColor NOTIFY colorsChanged)
    Q_PROPERTY(QColor cursorColor READ cursorColor WRITE setCursorColor NOTIFY colorsChanged)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
    Q_PROPERTY(bool broadcast READ broadcast WRITE setBroadcast NOTIFY broadcastChanged)
    Q_PROPERTY(bool copyOnSelect READ copyOnSelect WRITE setCopyOnSelect NOTIFY copyOnSelectChanged)
    Q_PROPERTY(bool rightClickPaste READ rightClickPaste WRITE setRightClickPaste NOTIFY rightClickPasteChanged)
    /// `qtmux::AltScrollMode` als int (0 = nur auf Anforderung der App, 1 = immer im
    /// Alt-Screen). Persistiert als `window/altScrollMode`; Regeln in core/AltScroll.h.
    Q_PROPERTY(int altScrollMode READ altScrollMode WRITE setAltScrollMode NOTIFY altScrollModeChanged)
    Q_PROPERTY(bool pasteWarnMultiline READ pasteWarnMultiline WRITE setPasteWarnMultiline NOTIFY pasteWarnMultilineChanged)
    // Darf ein Programm im Terminal die Zwischenablage SETZEN (OSC 52)? Für Text aus einer
    // SSH-Sitzung, einem Container oder einer TUI mit eigener Maus-Auswahl ist das der
    // einzige Weg — dort hat QTmux selbst keine Auswahl. Abschaltbar, weil damit auch ein
    // unbeaufsichtigter Agent die Ablage überschreiben kann; das LESEN bleibt immer
    // verwehrt (s. VtScreen: kein query-Callback).
    Q_PROPERTY(bool appClipboardWrite READ appClipboardWrite WRITE setAppClipboardWrite
               NOTIFY appClipboardWriteChanged)
    // Die Anwendung hält gerade die Maus (Tracking + Alt-Screen) — ein Ziehen markiert
    // dann DORT, nicht in QTmux. Treibt den Hinweis „Shift halten zum Markieren".
    Q_PROPERTY(bool appMouseHint READ appMouseHint NOTIFY appMouseHintChanged)
    // Ziel des Links unter der Maus (leer = keiner). Treibt den QML-Tooltip „⌘-Klick zum
    // Öffnen"; die Erkennung läuft beim einfachen Drüberfahren, das Öffnen bleibt Cmd/Ctrl.
    Q_PROPERTY(QString hoverLinkTarget READ hoverLinkTarget NOTIFY hoverLinkChanged)
    // Was eine Link-Geste bewirkt hat (leer = nichts zu melden), einige Sekunden sichtbar.
    // Ohne das sehen drei Fälle gleich aus: kein Link an der Stelle, das System lehnt ab,
    // das Ziel kann die Geste nicht.
    Q_PROPERTY(QString linkNotice READ linkNotice NOTIFY linkNoticeChanged)
    // Bildvorschau (QTMUX-171): solange die Link-Taste gehalten wird und die Maus auf einem lokalen Bild
    // steht. `previewName` leer = keine; `previewImage` leer = es gibt nur `previewText` zu sagen.
    Q_PROPERTY(bool hoverLinkPreviewable READ hoverLinkPreviewable NOTIFY hoverLinkChanged)
    // Dasselbe am anderen Ende einer SSH-Sitzung: der Bildpfad unter der Maus und der Rechner, auf dem er gilt.
    // Kein Link, nichts zum Klicken.
    Q_PROPERTY(QString remoteImage READ remoteImage NOTIFY hoverLinkChanged)
    Q_PROPERTY(QString remoteHost READ remoteHost NOTIFY hoverLinkChanged)
    // Ein Bild ist unterwegs zum anderen Ende, oder es kam an und steht nicht in der Eingabezeile.
    Q_PROPERTY(QString transferText READ transferText NOTIFY transferChanged)
    Q_PROPERTY(int transferPercent READ transferPercent NOTIFY transferChanged)
    Q_PROPERTY(bool transferHasPath READ transferHasPath NOTIFY transferChanged)
    Q_PROPERTY(bool transferRunning READ transferRunning NOTIFY transferChanged)
    Q_PROPERTY(QString previewName READ previewName NOTIFY previewChanged)
    Q_PROPERTY(QImage previewImage READ previewImage NOTIFY previewChanged)
    Q_PROPERTY(QString previewText READ previewText NOTIFY previewChanged)
    Q_PROPERTY(QPointF previewAnchor READ previewAnchor NOTIFY previewChanged)
    Q_PROPERTY(qreal cellWidth READ cellWidth NOTIFY fontChanged)
    Q_PROPERTY(qreal cellHeight READ cellHeight NOTIFY fontChanged)
    // Link unter dem letzten Rechtsklick (leer = keiner). Wird unmittelbar vor
    // `contextMenuRequested` gesetzt — das Kontextmenü bietet dann „Link kopieren" an.
    Q_PROPERTY(QString contextLinkTarget READ contextLinkTarget NOTIFY contextLinkChanged)
    // Scrollback-Suche (QTMUX-71): Find-Bar aktiv? Trefferzahl? aktueller Treffer (1-basiert,
    // 0 = keiner) — treiben die QML-Find-Bar (Anzeige „3/12", Weiter/Zurück-Aktivierung).
    Q_PROPERTY(bool searchActive READ searchActive NOTIFY searchChanged)
    Q_PROPERTY(int matchCount READ matchCount NOTIFY searchChanged)
    Q_PROPERTY(int currentMatch READ currentMatch NOTIFY searchChanged)
public:
    explicit TerminalItem(QQuickItem *parent = nullptr);
    ~TerminalItem() override;

    QObject *session() const;
    void setSession(QObject *session);

    int pointSize() const { return m_pointSize; }
    void setPointSize(int s);

    QString fontFamily() const { return m_font.family(); }
    void setFontFamily(const QString &family);
    bool ligatures() const { return m_ligatures; }
    void setLigatures(bool on);

    /// GPU-Glyph-Atlas-Rendering (Standard). Aus = QPainter-Fallback. Ligaturen werden
    /// im GPU-Pfad über einen Glyph-Index-Atlas + Run-Shaping unterstützt (QTMUX-6-
    /// Folgeoptimierung); nur bei `gpuRendering=false` greift der QPainter-Fallback.
    bool gpuRendering() const { return m_gpu; }
    void setGpuRendering(bool on);

    QColor backgroundColor() const { return m_defaultBg; }
    void setBackgroundColor(const QColor &c);
    QColor foregroundColor() const { return m_defaultFg; }
    void setForegroundColor(const QColor &c);
    QColor cursorColor() const { return m_cursorColor; }
    void setCursorColor(const QColor &c);

    /// Broadcast-Modus: Eingabe geht nicht an die eigene Session, sondern wird
    /// per `inputForBroadcast`-Signal nach außen gereicht (QML → an alle Sessions).
    bool broadcast() const { return m_broadcast; }
    void setBroadcast(bool on);

    // Komfortoptionen (PuTTY-Stil), via QML/Settings gesetzt.
    bool copyOnSelect() const { return m_copyOnSelect; }
    void setCopyOnSelect(bool b) { if (b != m_copyOnSelect) { m_copyOnSelect = b; emit copyOnSelectChanged(); } }
    bool rightClickPaste() const { return m_rightClickPaste; }
    void setRightClickPaste(bool b) { if (b != m_rightClickPaste) { m_rightClickPaste = b; emit rightClickPasteChanged(); } }
    int altScrollMode() const { return m_altScrollMode; }
    void setAltScrollMode(int m) { if (m != m_altScrollMode) { m_altScrollMode = m; emit altScrollModeChanged(); } }
    bool pasteWarnMultiline() const { return m_pasteWarnMultiline; }
    void setPasteWarnMultiline(bool b) { if (b != m_pasteWarnMultiline) { m_pasteWarnMultiline = b; emit pasteWarnMultilineChanged(); } }
    bool appClipboardWrite() const { return m_appClipboardWrite; }
    void setAppClipboardWrite(bool b) { if (b != m_appClipboardWrite) { m_appClipboardWrite = b; emit appClipboardWriteChanged(); } }
    bool appMouseHint() const { return m_appMouseHint; }

    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) override;

    /// Kopiert die aktuelle Maus-Selektion in die Zwischenablage (leer = nichts).
    Q_INVOKABLE void copy();
    /// Fügt den Zwischenablage-Text in die Session ein (Zeilenumbrüche -> CR).
    /// Bei mehrzeiligem Inhalt + aktiver Warnung wird stattdessen
    /// `multilinePasteWarning` ausgelöst (QML bestätigt via confirmPaste()).
    Q_INVOKABLE void paste();
    /// Dateien, die der Mensch auf dieses Pane gezogen hat (QTMUX-171): ihre Pfade in die
    /// Eingabezeile, ohne abzuschicken, auf dem Weg jeder Einfügung. Immer nur DIESE Sitzung, auch
    /// wenn die Eingabe an alle geht: Ob ein Pane Pfade annimmt, ist je Pane verschieden. Bei `false` ist
    /// nichts eingefügt, und die Pille sagt warum.
    Q_INVOKABLE bool dropUrls(const QList<QUrl> &urls);
    /// Ein Bild aus der Zwischenablage (QTMUX-171): als PNG in den Ordner von QTmux, den Pfad in die
    /// Eingabezeile, nach denselben Regeln wie beim Ziehen und ohne abzuschicken. `paste()` ruft es, wenn
    /// kein Text da ist. Bei `false` ist nichts abgelegt und nichts eingefügt.
    bool pasteImage();
    StoredImage &storedImageForTest() { return m_stored; }
    void setPasteFolderForTest(const QString &dir) { m_pasteFolderForTest = dir; }
    /// Führt eine zuvor zurückgehaltene (mehrzeilige) Einfügung aus.
    Q_INVOKABLE void confirmPaste();
    /// Verwirft eine zurückgehaltene Einfügung.
    Q_INVOKABLE void cancelPaste();
    /// Öffnet die ausführbare Datei, für die `executableOpenRequested` nachgefragt hat. Das Ziel
    /// merkt sich das Item selbst: QML sagt nur Ja oder Nein und kann kein anderes nennen.
    Q_INVOKABLE void confirmOpenExecutable();
    /// Verwirft die Rückfrage, nichts wird geöffnet.
    Q_INVOKABLE void cancelOpenExecutable();
    /// Ob aktuell etwas selektiert ist (für Menü-Aktivierung).
    Q_INVOKABLE bool hasSelection() const { return m_selection.hasSelection(); }
    /// Selektiert den GESAMTEN Inhalt: Scrollback + Live-Screen (Design 1a, Teil A).
    /// Bewusst inklusive Historie — die Selektion rechnet ohnehin in absoluten
    /// Inhaltszeilen, und „alles" heißt beim Terminal die ganze Sitzung, nicht nur
    /// das Sichtfenster.
    Q_INVOKABLE void selectAll();

    // --- Scrollback-Suche (QTMUX-71) -------------------------------------------------
    bool searchActive() const { return m_searchActive; }
    int matchCount() const { return static_cast<int>(m_matches.size()); }
    int currentMatch() const { return m_currentMatch < 0 ? 0 : m_currentMatch + 1; }  // 1-basiert
    /// Find-Bar öffnen (⌘/Strg+F). Ohne Query zunächst nur sichtbar schalten.
    Q_INVOKABLE void beginSearch();
    /// Suchbegriff setzen/ändern → Treffer neu berechnen und zum ersten sinnvollen springen.
    Q_INVOKABLE void updateSearch(const QString &query);
    /// Zum nächsten/vorigen Treffer (mit Umlauf), scrollt ihn in den sichtbaren Bereich.
    Q_INVOKABLE void searchNext();
    Q_INVOKABLE void searchPrev();
    /// Find-Bar schließen und Trefferhervorhebung löschen.
    Q_INVOKABLE void endSearch();

signals:
    void sessionChanged();
    void fontChanged();
    void gpuRenderingChanged();
    void colorsChanged();
    void selectionChanged();
    /// Rechtsklick im Terminal — QML öffnet daraufhin das Kontextmenü (Kopieren/Einfügen).
    void contextMenuRequested();
    /// Cmd/Strg+Mausrad — QML passt die globale Schriftgröße an (delta +1/−1).
    void zoomRequested(int delta);
    /// Im Broadcast-Modus: getippte/eingefügte Bytes, die QML an ALLE Sessions verteilt.
    void inputForBroadcast(const QByteArray &data);
    void broadcastChanged();
    void copyOnSelectChanged();
    void rightClickPasteChanged();
    void altScrollModeChanged();
    void pasteWarnMultilineChanged();
    void appClipboardWriteChanged();
    void appMouseHintChanged();
    /// Mehrzeilige Einfügung erkannt — QML fragt nach (lineCount = Zeilenzahl).
    void multilinePasteWarning(int lineCount);
    /// Klick auf einen Datei-Link, dessen Ziel das System AUSFÜHREN würde (QTMUX-151). Geöffnet
    /// ist noch nichts: QML fragt nach und antwortet mit confirmOpenExecutable() oder
    /// cancelOpenExecutable(). `path` ist der vollständige lokale Pfad.
    void executableOpenRequested(const QString &path);
    void linkNoticeChanged();
    /// Link unter der Maus hat gewechselt (Ziel geändert) — QML aktualisiert den Tooltip.
    void hoverLinkChanged();
    void previewChanged();
    void transferChanged();
    /// Link unter dem letzten Rechtsklick hat gewechselt (s. contextLinkTarget).
    void contextLinkChanged();
    /// Such-Zustand geändert (aktiv/Trefferzahl/aktueller Treffer) — QML-Find-Bar folgt.
    void searchChanged();

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;   // Cmd/Ctrl loslassen → Link-Hervorhebung aus
    void wheelEvent(QWheelEvent *event) override;
    void geometryChange(const QRectF &newGeo, const QRectF &oldGeo) override;
    void itemChange(ItemChange change, const ItemChangeData &data) override;   // DPR-/Monitorwechsel
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void hoverMoveEvent(QHoverEvent *event) override;
    void hoverLeaveEvent(QHoverEvent *event) override;

private:
    void recomputeGrid();
    /// Überträgt das aktuelle Raster auf die Session (Bildschirm + PTY/SIGWINCH).
    /// Läuft **verzögert** über `m_resizeTimer` — Begründung dort (QTMUX-86).
    void applyPendingResize();
    void applyFontFeatures();   // Ligaturen je nach m_ligatures (de)aktivieren
    /// Effektive Vordergrundfarbe einer Zelle: Default→Theme-fg bzw. explizite
    /// RGB-Farbe, bei Faint (SGR 2) Richtung Hintergrund abgedunkelt.
    QColor effectiveFg(const Cell &c) const;
    /// Effektiver Renderpfad: GPU, wenn aktiviert. Ligaturen laufen seit dem
    /// Glyph-Index-Atlas + Run-Shaping (2d6c51b) ebenfalls im GPU-Pfad — nur
    /// gpuRendering=false erzwingt noch den QPainter-Fallback.
    bool useGpu() const { return m_gpu; }
    /// Zeichnet den kompletten Terminalinhalt in logischen Koordinaten (Fallback +
    /// gemeinsame Logik). `painter` muss bereits auf Hintergrund/Font gesetzt sein.
    void paintContents(QPainter *painter);
    QByteArray encodeKey(QKeyEvent *event) const;
    /// Eingabe-Bytes zustellen: im Broadcast-Modus per Signal nach außen, sonst an
    /// die eigene Session. Zentral genutzt von Tastatur- und Paste-Eingabe.
    void sendInput(const QByteArray &bytes);
    /// Führt die eigentliche Einfügung aus: bracketed (falls App DECSET 2004 aktiv)
    /// an die eigene Session, oder im Broadcast-Modus roh an alle.
    void doPaste(const QByteArray &data);
    VtScreen *screen() const;
    QPoint cellAt(const QPointF &pos) const;     // Pixel -> Viewport-Zelle (col, sichtbare Zeile)
    QPoint absCellAt(const QPointF &pos) const;  // Pixel -> Selektionszelle (col, ABSOLUTE Inhalts-Zeile)
    QString selectedText() const;
    /// Text einer ABSOLUTEN Inhalts-Zeile (Scrollback oder Live), ein Zeichen je Spalte —
    /// Grundlage der Scrollback-Suche.
    QString absLineText(int absRow) const;
    /// Arbeitsverzeichnis der Session (für relative Link-Pfade); leer, wenn keine.
    QString sessionCwd() const;
    /// Link unter `pos`. Die EINE Stelle für Hover, Klick und Kontextmenü: das Erkennungs-
    /// ergebnis wird je logischer Zeile gemerkt, bis sich deren Text ändert. Damit öffnet
    /// der Klick genau das, was die Pille nennt, auch wenn das Arbeitsverzeichnis gerade
    /// nicht lesbar ist, und das Fahren innerhalb einer Zeile löst keine Syscalls je Pixel aus.
    ScreenLinks::Hit linkAt(const QPointF &pos);
    /// Aktualisiert Unterstreichung und Pille für `pos`.
    void updateHoverLink(const QPointF &pos);
    /// Führt die Geste auf `hit` aus und meldet das Ergebnis über linkNotice.
    void activateLink(ScreenLinks::Gesture gesture, const ScreenLinks::Hit &hit);
    void showLinkNotice(const QString &text);
    /// Falsch, wenn die Sitzung beendet ist; dann sagt es die Pille.
    bool sessionTakesInput();
    /// Setzt den fertigen Text ein und sagt, was dazu zu wissen ist; `note` steht davor.
    bool insertPath(const droptext::Result &r, const pathreader::Target &target, const QString &note = {});
    static QString cutLinkNotice();
    /// Ziel des Links unter `pos` (URL oder aufgelöster Dateipfad); leer, wenn dort keiner liegt.
    QString linkTargetAt(const QPointF &pos);
    void clearSelection();
    void onDamaged();                            // Damage + Scroll-Anker nachführen
    /// Zeigt kurz „Die Anwendung steuert die Maus · Shift halten zum Markieren".
    /// Ausgelöst, wenn jemand ohne Shift zieht, während die Anwendung die Maus hält —
    /// ohne diesen Hinweis sieht es aus, als markiere QTmux und verliere den Text
    /// (die Auswahl gehört dann der Anwendung, QTmux hat gar keine).
    void showAppMouseHint();
    int maxScrollOffset() const;                 // = Scrollback-Zeilenzahl
    void scrollByLines(int lines);               // + = in die Historie, - = zurück
    /// Quelle einer sichtbaren Zeile (0..rows-1): true + sbIndex = Scrollback-Zeile,
    /// false + liveRow = Live-Screen-Zeile. Berücksichtigt den Scroll-Offset.
    bool viewportSource(int screenRow, int &sbIndex, int &liveRow) const;

    QPointer<Session> m_session;

    QFont m_font;
    int m_pointSize = 13;
    bool m_ligatures = false;   // Programmier-Ligaturen (Run-Rendering) opt-in
    bool m_gpu = true;          // GPU-Glyph-Atlas (Standard) vs. QPainter-Fallback
    // GPU-Pfad: Inhalt (Hintergrund/Glyphen/Unterstreichung) nur neu aufbauen, wenn
    // sich der Inhalt geändert hat. Cursor-/Selektions-Updates rebuilden nur das
    // (billige) dynamische Overlay. Gesetzt von Damage/Scroll/Resize/Font/Farbe.
    bool m_geomDirty = true;
    /// QTMUX-86: Größenänderungen der Session werden **entprellt**. Beim Auf-/Abbauen des
    /// Pane-Baums (Window-Wechsel, Teilen, Zoom) durchläuft ein Pane binnen Millisekunden
    /// Zwischenhöhen — gemessen z. B. 418×56 (= 2 Zeilen), danach 418×278 (= 14). Würde
    /// jede davon durchgereicht, schiebt libvterm bei 2 Zeilen den ganzen sichtbaren
    /// Bildschirm in den Scrollback. Ein TUI holt sich das per SIGWINCH zurück, eine
    /// einfache Shell (cmd/PowerShell) zeichnet NICHT neu → das Pane bleibt leer, obwohl
    /// die Session lebt. Nur die Größe, bei der das Layout zur Ruhe kommt, zählt.
    QTimer m_resizeTimer;
    GlyphAtlas m_atlas;         // genutzt vom GPU-Pfad (in updatePaintNode)
    qreal m_cellW = 8;
    qreal m_cellH = 16;
    qreal m_baseline = 12;
    qreal m_gridDpr = 1;   // Geräte-Pixel-Dichte, auf die cellW/cellH/baseline gesnappt sind
    int m_cols = 80;
    int m_rows = 24;

    QColor m_defaultFg{0xe6, 0xe7, 0xee};
    QColor m_defaultBg{0x1e, 0x1f, 0x29};
    QColor m_cursorColor{0xe6, 0xe7, 0xee};

    // Maus-Auswahl. Regel und Begründung in core/TerminalSelection.h: markiert genau den
    // ausgewählten Text oder verschwindet. m_selecting = Maustaste gerade unten.
    TerminalSelection m_selection;
    bool m_selecting = false;
    // Maus-Weiterleitung an die App (Tracking aktiv): merkt, ob der laufende
    // Klick/Drag an die App gemeldet wird, plus die zuletzt gemeldete Zelle.
    bool m_mouseReporting = false;
    QPoint m_lastMouseCell{-1, -1};
    bool m_broadcast = false;          // Eingabe an alle Sessions (siehe sendInput)
    bool m_copyOnSelect = false;       // Auswahl automatisch kopieren (PuTTY-Stil)
    bool m_rightClickPaste = false;    // Rechtsklick fügt ein statt Kontextmenü
    int m_altScrollMode = 0;           // qtmux::AltScrollMode (0 = nur auf Anforderung)
    bool m_pasteWarnMultiline = true;  // Vor mehrzeiligem Einfügen warnen
    bool m_appClipboardWrite = true;   // OSC 52: Programm darf die Zwischenablage setzen
    bool m_appMouseHint = false;       // „Shift halten zum Markieren" gerade anzeigen?
    QTimer m_appMouseHintTimer;        // blendet den Hinweis wieder aus
    QPoint m_appMouseDragStart{-1, -1}; // Startzelle eines an die App gehenden Drags
    void imageStored(const pastedimages::Result &stored);
    struct StoringFor { QSize size; QPointer<Session> session; quint64 serial = 0; };
    StoringFor m_storingFor;            // ein eingefügtes Bild wird gerade abgelegt, für diese Lage
    StoredImage m_stored;
    QString remoteImageAt(const QPointF &pos) const;
    bool pasteImageRemotely(const pathreader::Target &target, const QImage &image);
    void setTransfer(const QString &text, bool running, int percent = -1);
    RemoteFiles *previewSource();       // meldet sich hier an, höchstens einmal je Sitzung
    QString m_remoteImage;
    QPointer<RemoteFiles> m_previewSource;
    bool m_fetching = false;
    QString m_transferText, m_transferPath;
    int m_transferPercent = -1;
    bool m_transferRunning = false;
    QPointer<RemoteFiles> m_transferVia;
    QPointer<QObject> m_transferContext;   // solange es ihn gibt, hört das Pane auf die Übertragung
    void updatePreview();
    void hidePreview();
    ImagePreview m_preview;
    QTimer m_previewTimer;              // fragt die Taste ab, solange ein Bild unter der Maus steht
    std::function<bool()> m_previewKeyHeld;
    QString m_previewPath;              // angefordert oder gezeigt
    int m_previewHeldTicks = 0;
    QString m_previewName, m_previewText;
    QImage m_previewImage;
    QPointF m_previewAnchor;
    QString m_pasteFolderForTest;
    QByteArray m_pendingPaste;         // zurückgehaltene Einfügung (Multiline-Warnung)

    // Scrollback-Ansicht: 0 = Live-Boden, >0 = so viele Zeilen in die Historie.
    int m_scrollOffset = 0;
    // Letzte Summe aus Scrollback + herausgefallenen Zeilen, für die Anker-Nachführung.
    // scrollbackCount() allein steht an der Grenze still, obwohl der Text weiterrollt.
    qint64 m_lastSbTotal = 0;

    // Klickbarer Link unter der Maus. Die Erkennung/Unterstreichung läuft schon beim
    // einfachen Drüberfahren (Auffindbarkeit); der Klick zum Öffnen bleibt Cmd/Ctrl.
    // Rollt Text unter einer ruhenden Maus weiter, bewertet Qt die Stelle selbst neu: Am
    // sichtbaren Fenster liefert es je Frame einen synthetischen Hover nach (an der lebenden
    // Instanz gemessen). Ein eigener Timer dafür wäre doppelt.
    QPointF m_lastHoverPos{-1, -1};
    QList<ScreenLinks::Segment> m_hoverSegments;   // leer = kein aktiver Link
    QString m_hoverTarget;

    // Erkennung der zuletzt betrachteten logischen Zeile (s. linkAt). Schlüssel: erste Zeile
    // + Text; die Spannen hängen an nichts anderem, was der Anwender sehen könnte.
    int m_linkCacheFirstRow = -2;
    QString m_linkCacheText;
    QList<LinkDetector::Span> m_linkCacheSpans;

    QString m_linkNotice;
    std::function<bool(const QString &)> m_revealFn;
    /// Lokaler Pfad, für den gerade nachgefragt wird (leer = keine Rückfrage offen).
    QString m_pendingExecutable;
    /// Gibt `url` an das System und meldet das Ergebnis; `shown` steht in der Pille.
    void openUrlAndReport(const QUrl &url, const QString &shown);
    QTimer m_linkNoticeTimer;

    // Link unter dem letzten Rechtsklick (leer = keiner) — Grundlage für den
    // Kontextmenü-Eintrag „Link kopieren".
    QString m_contextLink;

    // Scrollback-Suche (QTMUX-71). m_matches sind Treffer über den GESAMTEN Inhalt
    // (Scrollback + sichtbar), `line` = absolute Inhalts-Zeile; m_currentMatch = Index
    // des aktiven Treffers (-1 = keiner).
    bool m_searchActive = false;
    QString m_searchQuery;
    QList<TerminalSearch::Match> m_matches;
    int m_currentMatch = -1;
    void recomputeMatches();     // Treffer aus dem aktuellen Inhalt neu bestimmen
    void scrollToMatch(int idx); // m_scrollOffset so setzen, dass der Treffer sichtbar ist

public:
    QString hoverLinkTarget() const { return m_hoverTarget; }
    QString remoteImage() const { return m_remoteImage; }
    QString remoteHost() const;
    QString transferText() const { return m_transferText; }
    bool transferHasPath() const { return !m_transferPath.isEmpty(); }
    int transferPercent() const { return m_transferPercent; }
    bool transferRunning() const { return m_transferRunning; }
    Q_INVOKABLE void cancelTransfer();
    /// Pfad des angekommenen Bildes in die Zwischenablage; danach ist die Karte weg.
    Q_INVOKABLE void copyTransferPath();
    Q_INVOKABLE void dismissTransfer();
    bool hoverLinkPreviewable() const { return !previewCandidate().isEmpty(); }
    QString previewName() const { return m_previewName; }
    QImage previewImage() const { return m_previewImage; }
    QString previewText() const { return m_previewText; }
    QPointF previewAnchor() const { return m_previewAnchor; }
    /// Lokales Bild unter der Maus, für das es eine Vorschau geben darf; leer = keins. Webadressen,
    /// Netzpfade und Sitzungen am anderen Ende nie: Dort meint der Pfad eine andere Datei.
    QString previewCandidate() const;
    /// Zählt die gehaltene Taste? Nur sie allein, und nur im Vordergrund: Die Tasten eines anderen Programms gehen
    /// QTmux nichts an.
    static bool previewKeyCounts(Qt::ApplicationState state, Qt::KeyboardModifiers held)
    { return state == Qt::ApplicationActive && held == Qt::ControlModifier; }
    void setPreviewKeyForTest(std::function<bool()> held) { m_previewKeyHeld = std::move(held); }
    QString linkNotice() const { return m_linkNotice; }
    qreal cellWidth() const { return m_cellW; }
    qreal cellHeight() const { return m_cellH; }
    /// Ersetzt den Dateimanager-Start. Für Tests: Die Geste soll prüfbar sein, ohne dass bei
    /// jedem Testlauf ein Finder- oder Explorer-Fenster aufgeht.
    void setRevealFunction(std::function<bool(const QString &)> fn) { m_revealFn = std::move(fn); }
    QString contextLinkTarget() const { return m_contextLink; }
    /// Pfad, für den eine Rückfrage offen ist (leer = keine). Für Tests.
    QString pendingExecutable() const { return m_pendingExecutable; }
};

} // namespace qtmux
