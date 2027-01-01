# QTmux — Feature-Referenz (Mechanik & teuer erkaufte Lektionen)

> **Wann lesen:** immer dann, wenn an einem der unten beschriebenen Bereiche gearbeitet wird
> — die Abschnitte erklären *warum* etwas so gebaut ist und welche Falle es dort schon gab.
> Ausgelagert am **2026-08-06** aus der `CLAUDE.md`, weil sie in jeder Session vollständig
> geladen wird, dieses Nachschlagewerk aber nur beim Anfassen des jeweiligen Features
> gebraucht wird. **Pflegeregeln unverändert:** je Sachverhalt EINE Stelle, kein
> Status-Changelog (Stände stehen im „Arbeitsstand" der `CLAUDE.md`), ⚠️- und 🔑-Zeilen
> nicht umformulieren — sie sind der eigentliche Wert.

## Feature-Referenz (kompakt, mit Lektionen)

### Rendering (GPU-Glyph-Atlas, QTMUX-6)
`TerminalItem` = `QQuickItem` mit eigenem `QSGMaterial` + RHI-Shadern
(`src/terminal/shaders/glyph.{vert,frag}`, via `qt_add_shaders`); `GlyphAtlas` rastert
zellweise Alpha-Masken (Shelf-Packer, wächst in der Höhe) + **Glyph-Index-Atlas** für
Ligaturen (`glyphByIndex`, `QTextLayout`-Run-Shaping — Atlas durch Glyph-Zahl des Fonts
begrenzt). Farb-Emojis: `tileHasColor()`-Erkennung, Vertex-Alpha als Mono/Farb-Selektor
im Shader. **Damage-Gating:** teurer Inhalt nur bei `m_geomDirty`, Overlay
(Selektion/Cursor/Scrollbalken) billig bei jedem Update.
- 🔑 Custom-Material: Textur in `updateSampledImage` per **`commitTextureOperations`**
  hochladen — sonst Glyphen unsichtbar (`QSGSimpleTextureNode` macht es intern, wir nicht).
- 🔑 **Renderpfad-Tests müssen beweisen, dass der Pfad aktiv ist** (Fallback absichtlich
  brechen oder loggen) — der GPU-Ligatur-Code war einmal toter Code (`useGpu()`-Bedingung
  nicht geändert) und die „Verifikation" lief unbemerkt über den korrekten Fallback.
- Fallback: `gpuRendering=false` / Env `QTMUX_NO_GPU=1` → `QPainter`-Pfad (Run-basiert).
- 🔑 **Keine Glyphe darf über ihre Kachel hinausmalen (QTMUX-97).** `glyph()` zeichnet mit
  hartem `setClipRect(rect)`; passt die **Tinte** trotz korrekter Zellzahl nicht, wird
  proportional eingepasst (gemessen am `tightBoundingRect`, **nicht** am Advance — Emoji-
  Bitmaps haben Seitenränder, ein Advance-Vergleich verkleinerte sonst jedes Doppelzellen-
  Emoji grundlos). Vorher blutete ein Farb-Emoji (**2,15 Zellen breit**) in die
  **Nachbarkachel** des Shelf-Packers; der Überhang blieb dort stehen (spätere Glyphen
  werden nur *darüber*gemalt) und — perfider — `tileHasColor()` stempelte den verunreinigten
  Nachbarn als **Farb-Glyphe** ab, die der Shader dann nicht mehr einfärbt. Symptome daher
  zweierlei: fremde Emoji-Bruchstücke auf beliebigen Zeichen **und einzelne Buchstaben in
  Emoji-Farbe**. Wen es traf, entschied allein die Einfüge-Reihenfolge in den Atlas → wirkte
  zufällig. Die Wurzel lag aber in libvterm (VS-16-Breite, s. o.): Der Atlas-Clip ist das
  Sicherheitsnetz, die Zellbreite der Fix. Messung: Überhang **21 px → 0 px**; live per MCP
  `read_screen` gegengeprüft (114 Spalten: **57** ⚠️ pro Zeile statt 100 in einer).

### Terminal-Verhalten
- **Scrollback** (Cap 10000) in `VtScreen`; **Soft-Wrap-Copy** via
  `sb_pushline4`-Continuation-Flags (eine logische Zeile ohne `\n` am weichen Umbruch).
  Kopieren und Verlaufs-Abzug fragen dafür `VtScreen::joinsPreviousLine`; unter ConPTY zählt
  die Marke dort nicht in jedem Fall (s. „Fortsetzungs-Marken unter ConPTY“).
- **Auswahl (`core/TerminalSelection`, Gui-frei):** Sie markiert genau den ausgewählten Text oder
  sie verschwindet, nie fremden Text (Owner-Befund 2026-11-04). Zwei Mechanismen:
  **stabile Zeilennummern** (`absolute Zeile + VtScreen::scrollbackDropped()`) halten sie beim
  Rollen in den Scrollback und an der 10000-Zeilen-Grenze am Text; ein **Inhaltsvergleich** der
  markierten Live-Zeilen bei jedem `damaged` fängt alles, was Text bewegt, ohne dass sich eine
  Nummer ändert (Neumalen an Ort und Stelle, Scroll-Region, Alt-Screen, Reflow, `ESC[2J`).
  🔑 Vorher stand sie in nackten absoluten Zeilen: An der Grenze rutschte sie je neuer Zeile um
  eins (`zeile 10043` → `neu`), Neumalen wurde gar nicht bemerkt, ein Sessionwechsel im selben
  Item behielt sie, und die lineare Zellnummer `zeile*spalten+spalte` lief nach dem Schmalziehen
  in die Nachbarzeile über. Gleicher Text an gleicher Stelle zählt als derselbe, Attribute zählen
  nicht. „Alles auswählen“ ist die Ausnahme: Es meint den ganzen Inhalt und wächst mit.
  Scrollback-Zeilen ändern sich nie, ihr Vergleichstext wird vergessen, die Prüfung kostet also
  höchstens einen Bildschirm je Änderung. Nicht umgesetzt: Mitwandern bei Scroll-Regionen und im
  Alt-Screen (ginge über libvterms `moverect`), dort verschwindet die Auswahl.
  Tests `tst_terminalselection` (je Bewegungsart, dazu ein Zufallslauf auf die Regel selbst),
  `tst_terminalitem` (Verdrahtung).
- **Maus-Reporting:** `VtScreen` trackt `VTERM_PROP_MOUSE` (DECSET 1000/1002/1003);
  `TerminalItem` leitet Rad/Klick/Drag an libvterm (X10/SGR-Sequenzen), sonst lokaler
  Scrollback/Selektion; **Shift+Drag** selektiert immer lokal. macOS: Cmd=ControlModifier,
  physisches Ctrl=Meta. libvterm **entprellt** (Tests brauchen press→release-Paare).
  Hover-only-Tracking (1003 ohne Taste) nicht gemeldet.
  🔑 **Nur im Alternate Screen weiterleiten (QTMUX-104).** Bedingung ist
  `appMouseActive() = mouseTracking() != 0 && altScreen()`. Grund: Endet ein Maus-TUI
  **unsauber** (Crash, `kill`, SSH-Abbruch), kommt kein `DECRST` und das Tracking-Flag bleibt
  hängen — die zurückkehrende Shell füllte sich sonst bei jeder Mausbewegung mit SGR-Codes
  (`35;63;49M…`). Vollbild-TUIs (Agenten, vim, htop, less) laufen im Alt-Screen, ihre Maus
  bleibt also intakt; die Shell am Prompt ist im Primary Screen → dort nie weiterleiten.
  🔑 **Voraussetzung: `vterm_screen_enable_altscreen(m_screen, 1)`** im Konstruktor (VOR
  `reset`). Ohne das meldet libvterm **kein** `VTERM_PROP_ALTSCREEN`, und `altScreen()` bliebe
  immer false (Gegenprobe: Test `altScreenTracked` FAIL). Nebeneffekt ist zugleich korrektes
  Terminal-Verhalten: Nach einem TUI kehrt der vorherige Shell-Inhalt zurück (Alt-Screen-Puffer);
  am Scrollback-Dump (QTMUX-81, `serializeAnsiRoundTrip`) ändert sich nichts.
  ⚠️ **Falle beim Testen des Alt-Screen-Inhalts über MCP:** `1049h` blendet um, ein echtes TUI
  **löscht** den Alt-Screen selbst — ein Testskript ohne `\033[2J` zeigt darum Reste des
  Primary, was wie ein fehlender Wechsel aussieht. Mit `clear`/sleep im Alt-Screen sauber
  messbar (dann nur der Alt-Inhalt sichtbar).
  🔑 **Manueller Notausgang (QTMUX-104):** `VtScreen::resetInputModes()` speist DECRST-Sequenzen
  (1000/1002/1003/1006 Maus, 2004 Bracketed Paste, SGR-Reset, Cursor sichtbar) in den EIGENEN
  Parser — `m_mouseTracking` geht über den regulären `cbSetMouse`-Pfad auf 0, **ohne** Bildschirm
  oder Alt-Screen anzutasten. In der GUI „Terminal-Eingabe zurücksetzen" (Ctrl/Cmd+Shift+I,
  Menü, Palette). Für die Fälle, in denen auch der Alt-Screen hängt. Tests
  `altScreenTracked`, `resetInputModesClearsMouse`.
  🔑 **1007 wird dabei bewusst NICHT gelöscht** (QTMUX-128): Ein hängendes Alternate-Scroll-Flag
  richtet keinen Schaden an (das Rad wird nur im Alt-Screen zur Taste), aber es zu löschen würde
  einem *laufenden* Codex das Rad abschalten — der sendet 1007h nie erneut.
- **Mausrad, wenn die App ihren Verlauf selbst zeichnet (QTMUX-128):** QTmux kann nur scrollen,
  was in **seinem** Scrollback liegt, und dorthin gelangen ausschließlich Zeilen, die oben aus
  dem **Primary** Screen herausgeschoben wurden. Zwei Fälle füllen ihn nie: ein Vollbild-TUI im
  Alt-Screen (libvterm schiebt Alt-Screen-Zeilen bewusst nicht hinein) — **und** eine Anwendung,
  die im Primary Screen einen festen Sichtbereich an Ort und Stelle neu zeichnet. Dann ist
  `scrollByLines` ein No-op und das Rad wirkt „festgenagelt" (genau der Anwenderbefund). Regel
  Gui-frei in [src/core/AltScroll.h](../src/core/AltScroll.h) (`wheelGoesToApp`, Enum
  `AltScrollMode`), Einstellung `window/altScrollMode` (Eingabe & Zwischenablage, Palette,
  Suchindex), Tastenfolge je Agent in der `AgentRegistry` (`scrollKeysFor`).
  🔑 **Der teuerste Irrtum dieses Tickets — zwei falsche Schlüsse in Folge, beide von einer
  Messung widerlegt:** (1) „Live-Bildschirm == Scrollback ⇒ Alt-Screen" ist **kein** gültiger
  Schluss — ein leerer Scrollback heißt nur, dass nie etwas oben herausgeschoben wurde. Codex
  läuft nachweislich im **Primary** Screen (`altScreen()` = false, im `wheelEvent` protokolliert).
  (2) Codex **bringt `ESC[?1007h` im Binary mit, sendet es aber nicht** — und reagiert auch nicht
  auf das, was 1007 verspricht: einfache Cursor-Tasten, SS3-Form, PageUp/PageDown und End
  bewirken bei ihm **nichts**, es scrollt allein auf **Shift+Pfeil** (`ESC[1;2A`/`B`; am
  laufenden Codex 0.146.0 gemessen, Rundlauf exakt umkehrbar). Eine Umsetzung nach reiner
  Sequenz-Archäologie hätte also fehlerfrei gebaut, getestet und beim Anwender **nichts**
  bewirkt.
  🔑 **Zwei Klauseln tragen die Sicherheit:** Im Primary Screen wird nur delegiert, wenn (a) für
  den erkannten Agenten eine **gemessene** Taste vorliegt und (b) QTmux selbst **keinen**
  Scrollback hat. (a) verhindert Tasten ins Blaue — an einem Shell-Prompt blättern Cursor-Tasten
  die Befehls-Historie durch; (b) gibt dem eigenen Verlauf des Anwenders Vorrang und heilt
  zugleich „Agent beendet, Shell wieder da". Im Alt-Screen wird (b) bewusst **nicht** geprüft:
  Was dort liegt, stammt vom Primary Screen und wäre der falsche Inhalt.
  ⚠️ **Bekannte Grenze:** Der Weg hängt an der Agenten-**Erkennung**, und die prüft nur den
  ersten Token (`cd X; codex` erkennt nichts, s. QTMUX-88) — dann bleibt das Rad tot. Das war
  zugleich die Gegenkontrolle: identische App, unerkannter Agent → keine Wirkung.
- **Kopieren nimmt die Auswahl, nicht den Fokus (QTMUX-105):** Cmd+C/Kopieren läuft über
  `window.copyActiveSelection()` — bevorzugt das aktive Pane, fällt aber auf das erste Pane
  mit `hasSelection` zurück. `activeHasSelection` (treibt `actCopy.enabled` und damit den
  Cmd+C-Shortcut) berücksichtigt **jedes** Pane, nicht nur das aktive; dazu meldet jedes Pane
  in [SplitNode.qml](../qml/SplitNode.qml) sein `selectionChanged` ans Fenster. 🔑 **Warum:**
  Der sporadische „Cmd+C kopiert nichts"-Bug entstand, weil der Fokus nach dem Selektieren
  wegwandern kann (anderes Pane, Statusleiste, Flyout, Suchfeld — mit Design 1a/2a mehr
  Fokus-Fänger); `activeTerminal.copy()` fand dann keine Auswahl. `TerminalItem::copy()`
  protokolliert den **Problemfall** (leerer `selectedText()`) leise nach Console.app —
  fängt eine etwaige andere Ursache (reine Whitespace-Auswahl wird zu `""` getrimmt), ohne
  Rauschen im Normalbetrieb. Ohne Bedienungshilfen-Recht nicht per synthetischem Cmd+C
  reproduzierbar → Code-Review + Diagnose.
- **Bildschirm leeren, Verlauf behalten (QTMUX-61):** `VtScreen::clearViewportKeepScrollback()`
  schiebt alles **oberhalb der Cursorzeile** in den Scrollback; die Prompt-Zeile rückt nach
  oben. Umgesetzt als **CSI `<n>` S** (Scroll Up) in den **eigenen** Parser (`inputWrite`) —
  nicht ans PTY: Ein getipptes `clear` verwirft je nach Agent/TUI den Verlauf und landete im
  Eingabefeld eines laufenden Agenten. Danach muss der Cursor per CSI H **selbst** gesetzt
  werden, CSI S bewegt ihn nicht mit (Gegenprobe ohne diese Zeile: Test FAIL).
  Bei Cursor in Zeile 0 passiert nichts — CSI **0** S würde als „rolle um 1" gelesen und die
  Prompt-Zeile schlucken. Kürzel `Ctrl/Cmd+Shift+K` (nicht Ctrl+K — das gehört der Shell),
  Ansicht-Menü, Palette. Test `tst_vtscreen::clearViewportKeepsScrollback`.
  🔑 `screenText()` schneidet **rechte Leerzeichen** ab — ein `startsWith("$ ")` im Test
  scheitert also, obwohl die Zeile korrekt steht; direkt an `cell(0,0)` prüfen.
- **Tasten:** Übersetzungslogik Gui-frei in `src/core/KeyEncoding.cpp` (`encodeKeyBytes`,
  Test `test_keyencoding`); `TerminalItem::encodeKey` delegiert nur. F1–F12 als
  xterm/VT220-Sequenzen (F-Tasten gehören der Shell — keine globalen F-Tasten-Shortcuts);
  **Shift/Alt+Enter → ESC CR** (QTMUX-43: Umbruch einfügen statt absenden in Agenten-TUIs
  wie Claude Code — dieselbe Sequenz, die `/terminal-setup` anderswo auf Shift+Enter legt;
  klassische Shells binden ESC CR nicht, unter ConPTY kann das ESC die Eingabe verwerfen —
  bewusst in Kauf genommen, unmodifiziertes Enter bleibt CR). Copy/Paste macOS Cmd+C/V,
  sonst Ctrl+Shift+C/V; Smart Ctrl+C (Auswahl→Copy, sonst SIGINT). Bracketed Paste +
  Multiline-Warnung; Copy-on-Select + Rechtsklick-Paste optional.
- **Meta-Kodierung Alt+&lt;Zeichen&gt; → `ESC`+Zeichen (QTMUX-84):** `encodeMetaSequence`
  (eigene Funktion, damit sie **plattformunabhängig** testbar bleibt) + Gate
  `metaPrefixEnabled()` = **Windows/Linux, auf macOS aus** (dort erzeugt Option
  Sonderzeichen und physisches Ctrl ist bereits Meta). Damit kommen Claude Codes **Alt+V**
  (Bild aus der Zwischenablage — unter Windows, weil Ctrl+V dort Text-Paste ist) und die
  readline-Kürzel Alt+B/F/D beim Agenten an. Kodiert wird im `default`-Zweig, Enter (QTMUX-43),
  Backspace und die Steuertasten bleiben also unberührt.
  🔑 **Teuerste Falle: AltGr meldet Windows als Ctrl+Alt.** Ohne die Ausnahme
  `if (mods & Qt::ControlModifier) return {}` würden auf deutschen Tastaturen `@` (AltGr+q),
  `€`, `\ ~ | [ ] { }` zerstört — der Fix wäre schlimmer als der Fehler. Am echten Layout
  gegengeprüft (`keybd_event` mit VK_RMENU): `altgr:@` bleibt `@`.
  🔑 Zwei Quellen für das Zeichen: ist `text()` gefüllt (Linux), wird es layout-treu
  übernommen; ist es leer (Windows bei Alt+Buchstabe), wird das Zeichen aus dem **Key-Code**
  gebildet (`Qt::Key_V == 'V'`, ohne Shift kleingeschrieben). Nicht-ASCII-Keycodes ohne
  `text()` werden abgelehnt, statt ein Zeichen zu erfinden.
- **Klickbare Links (QTMUX-39):** `LinkDetector` (Gui-frei) findet **URLs**
  (Scheme-Whitelist http/https/ftp/mailto/file — KI-Output darf keinen beliebigen Handler
  starten) und **existierende Dateipfade** (gegen Session-CWD; die `QFileInfo::exists`-Prüfung
  IST der Fehlalarm-Filter). Unterstreichung + Hand-Cursor schon beim **Hover**, Pane-Pille
  „⌘/Strg-Klick zum Öffnen: <ziel>" (`hoverLinkTarget`); das **Öffnen** bleibt an
  Cmd/Ctrl-Klick (`QDesktopServices::openUrl`) — bewusste Geste gegen versehentliches Öffnen.
  🔑 Erkennung lief zuerst nur bei gehaltenem Modifier (Syscall-Sparen) — ohne sichtbaren
  Hinweis fand der Anwender die Geste nicht. Jetzt Hover, aber **je logischer Zeile gemerkt**
  (`TerminalItem::linkAt`), nicht je Pixel. Klick läuft **vor** der App-Maus-Weiterleitung.
  **Zellen ↔ Link (`core/ScreenLinks`, Gui-frei, Owner-Befund 2026-11-04):** Hover, Klick und
  Kontextmenü gehen durch dieselbe Stelle, der Klick öffnet also, was die Pille nennt (vorher
  erkannte er neu; ein geändertes oder gerade nicht lesbares Arbeitsverzeichnis machte einen
  unterstrichenen relativen Pfad tot). Die **logische Zeile** verbindet weiche Umbrüche
  (höchstens `kMaxChainRows` je Richtung; ein Link, der die Grenze oder den fehlenden Anfang an
  der Scrollback-Grenze berührt, zählt nicht, sonst öffnete er ein abgeschnittenes Ziel). Vorher
  war ein umbrochener Link ab der zweiten Zeile tot und in der ersten abgeschnitten. Jede
  `QChar`-Stelle kennt ihre Zelle: Vorher verschob jedes Emoji den Treffer um eine Spalte, der
  Anfang des Links war tot und die Unterstreichung stand daneben. Rahmenzeichen (U+2500–257F)
  beenden einen Treffer. Ohne Arbeitsverzeichnis zählen nur absolute Pfade.
  **Unter Windows heißt absolut nur „Laufwerk plus Trenner“** (QTMUX-188, Textregel an einer Stelle,
  `LinkDetector::isAbsolutePath`, Plattform als Parameter, darum überall prüfbar). `QDir::isAbsolutePath`
  zählt auch `\ordner\datei` und `C:ordner\datei` dazu, und Windows löst beide gegen Laufwerk und
  Verzeichnis des PROZESSES auf, also gegen die von QTmux. Der Trenner am Anfang bekommt deshalb das
  Laufwerk des Arbeitsverzeichnisses der Sitzung; ist es unbekannt oder ohne Laufwerk (`/c/…` aus einer
  POSIX-Shell), entsteht kein Link. Laufwerk-relativ ist nie einer: Welches Verzeichnis die Shell auf
  dem anderen Laufwerk hat, weiß QTmux nicht. Dasselbe gilt für zusammengesetzte Pfade (QTMUX-186).
  Dieselbe Regel gilt für ausgeschriebene `file:`-Adressen (`localPathOfUrl`): Ohne Laufwerk bleibt
  `file:///ordner/datei` unter Windows als Adresse hervorgehoben, aber nichts fragt dafür die Platte, und
  beide Gesten sagen, dass sie nichts tun. Das Laufwerk der Sitzung bekommt sie nicht: Eine Adresse meint
  einen vollständigen Ort, kein Ziel relativ zur Sitzung. Die Pille sagt beim Überfahren trotzdem „… zum
  Öffnen“; erst der Klick lehnt ab. Was ein Klick übergibt, entscheidet `urlToOpen`, und zwar wörtlich:
  `QUrl::fromUserInput` machte aus `mailto:80` ein `http://mailto:80`.
  🔴 **Netzpfade werden nie geprüft oder geöffnet** (`LinkDetector::isNetworkPath`: zwei führende
  Trenner, auch gemischt, auch nach Punkt-Segmenten wie `/.//host` (`QDir::cleanPath` macht daraus
  `//host`), oder das NT-Präfix `\??\`; `isRemoteFileUrl`: prüft `toLocalFile`, also auch jeden Host
  samt `localhost` und kodierte Formen wie `file:///%2Fhost/…`): Die Erkennung läuft schon
  beim Überfahren, und `QFileInfo::exists` auf `\\host\share\x` baut unter Windows eine
  SMB-Verbindung zu diesem Rechner auf. Fremde Terminal-Ausgabe plus eine Mausbewegung hätten so
  die Windows-Anmeldung (NTLM) an einen fremden Server geschickt, und zwar für JEDES Wort der
  logischen Zeile. Die Prüfung steht vor dem ersten Dateizugriff, auch in
  `FileManagerReveal::localPathFor` und für das Arbeitsverzeichnis. 🔴 **Noch schärfer war OSC 7:**
  `ESC]7;file:////host/share` galt als lokal, `refreshGitBranch` las das Verzeichnis sofort aus,
  ganz ohne Mausbewegung, und der Wert lief weiter in den Befehls-Scan der Palette und „Arbeitsverzeichnis
  öffnen“. Eine solche Meldung verwirft `VtScreen` jetzt ganz, und ein `gitdir:`-Zeiger auf einen
  Netzpfad wird nicht verfolgt (`GitInfo`, auch nach dem Auflösen, also auch nicht innerhalb einer
  Freigabe: Eine verknüpfte Arbeitskopie auf einem Netzlaufwerk zeigt keinen Git-Zweig). Das gepollte UNC-Verzeichnis des Prozesses bleibt erlaubt:
  Das stammt nicht aus der Ausgabe.
  Preis: Ein bewusst ausgegebener UNC-Pfad ist kein Link mehr, und eine Shell, die ihr UNC-Verzeichnis
  per OSC 7 meldet, wird dabei überhört (es gilt der gepollte Wert, unter PowerShell also der Startort).
  Eine `file:`-URL öffnet immer den lokalen Pfad, Anfrage und Fragment entfallen (`#abschnitt` einer
  HTML-Datei wirkt also nicht).
  **Rückmeldung (`linkNotice`, in der Pille):** Jede Geste sagt, was geschah: „Wird geöffnet“,
  „Das System konnte das Ziel nicht öffnen“ (`openUrl` = false, z. B. Datei ohne verknüpftes
  Programm), „Kein Link an dieser Stelle“, „Anzeigen geht nur bei lokalen Dateien“. Vorher sahen
  alle vier gleich aus: nichts passiert. Das macht einen Befund „geht nicht immer“ erst
  unterscheidbar.
  **Vom Programm umbrochene Links (Owner-Befund 2026-11-13).** Claude Code bricht lange Adressen
  selbst um, in beiden Renderern: Es schreibt bis an den Rand und setzt die Folgezeile per
  Cursor (`\r ESC[2C ESC[1B`), eingerückt, im Zitat mit Balken, in Tabellen mit Rahmen. Eine
  Fortsetzungs-Marke entsteht dabei nicht. 1.9.11 öffnete auf der ersten Zeile das abgeschnittene
  Stück und erkannte die übrigen gar nicht.
  🔑 **Zusammensetzen geht bei ADRESSEN nicht, gemessen:** Eine hart umbrochene Adresse und eine Adresse, die
  genau am Rand endet und der ein neues Wort folgt, ergeben dasselbe Bild (volle Zeile, keine
  Marke, Folgezeile ab der Einrückung). Auch die Bytes unterscheiden sich nicht. Jede Heuristik
  öffnete bei der zweiten `…adressewort`. Dasselbe gilt für zwei Adressen untereinander im
  Codeblock. Darum zwei Wege:
  1. **Hyperlinks des Programms (OSC 8, QTMUX-40).** Das Programm nennt das Ziel selbst, jede
     Zelle trägt es (`Cell::link`, Ziel über `VtScreen::hyperlink`). libvterm trägt nur eine
     Kennung durch die Zellen (Patch 5), das Ziel steht in einer Tabelle in `VtScreen`
     (höchstens `kMaxHyperlinks` Einträge, je höchstens `kMaxHyperlinkBytes`; ein längeres Ziel
     ist keines, der älteste Eintrag fällt heraus und seine Zellen sind wieder Text). Gleiche
     Angaben (`id`-Parameter und Ziel) bekommen dieselbe Kennung, so gehören die Zeilen eines
     umbrochenen Links zusammen. `ScreenLinks::hyperlinkAt` hat Vorrang vor der Texterkennung.
     Für das Ziel gelten engere Grenzen als für Text (`LinkDetector::declaredTarget`), weil
     es nicht das ist, was der Anwender liest: Schema-Liste, kein Leerraum, keine Steuer- und
     keine Formatzeichen (Richtungsumkehr U+202E, Zeichen ohne Breite; je Codepunkt geprüft,
     sonst zeigte die Pille etwas anderes, als geöffnet wird). Wird ein Ziel abgelehnt, öffnet
     auch der Text an der Stelle nichts, die Pille nennt das Ziel. Für `file:` gilt die eigene Regel
     „Dateien als Linkziel“ unten.
     SGR 0 und Cursor-Zurückholen beenden einen Link nicht; ein Reset, der Notausgang
     „Terminal-Eingabe zurücksetzen“ und der Prompt-Marker OSC 133;A tun es, sonst trüge nach
     einem Abbruch alles Folgende das alte Ziel. Der Verlaufs-Abzug (`serializeAnsi`) gibt die
     Links mit. ConPTY reicht OSC 8 durch (Windows 10.0.26200 gemessen, eigene `id`, ST statt BEL).
     **Dateien als Linkziel (QTMUX-263, Owner-Entscheid 2027-01-01).** Bis 1.14.2 galt der Entscheid
     vom 2026-11-15: nie eine Datei aus OSC 8, weil der sichtbare Text nicht sagt, wohin der Link
     führt. Seither entscheidet der Vergleich von Text und Ziel (`LinkDetector::declaredFilePath`,
     `textNamesFile`, `ScreenLinks::hyperlinkAt`):
     - **Der vollständige sichtbare Text nennt genau diese Datei:** Der Link verhält sich wie der Pfad
       im Text, samt Rückfrage vor ausführbaren Dateien. Gelesen wird der Text nach denselben Regeln
       (`~`, relativ zum Arbeitsverzeichnis der Session, Satzzeichen am Ende) oder als `file:///…`.
       Anders als im Text zählt auch der bloße Name ohne Trenner (`Write(README.md)`), wenn
       Arbeitsverzeichnis und Name genau das Ziel ergeben; ohne bekanntes Arbeitsverzeichnis nicht.
       Das Verzeichnis kann aus der Ausgabe stammen (OSC 7), die Pille nennt darum den vollen Pfad.
     - **Sonst nur zeigen** (`Hit::revealOnly`): nie öffnen. Zeigen-Geste, „Link kopieren“ und der
       Menüeintrag zum Zeigen gehen. Die Pille nennt das wirkliche Ziel und „Linktext weicht ab · nur
       zeigen mit …“; ein ⌘-/Strg-Klick nennt die Geste.
     - 🔴 **Gesperrt** (`Hit::Blocked::RefusedFile`), vor jedem Zugriff auf die Platte: jeder Rechner im
       Ziel, auch `localhost` und der eigene Name, Netzpfade, ungültige Adressen, versteckte Zeichen in
       der Adresse oder im dekodierten Pfad. Danach, mit einer Prüfung: was es hier nicht gibt.
       Einfache Leerzeichen im Namen sind erlaubt, außer am Anfang und Ende. `ls --hyperlink` und
       andere Programme, die den Rechnernamen ins Ziel schreiben, bleiben damit ohne Dateilink.
     - **Verglichen wird der aufgeräumte Pfad Zeichen für Zeichen, auf jeder Plattform.** Andere
       Groß- und Kleinschreibung, andere Unicode-Form oder eine symbolische Verknüpfung dazwischen
       gilt als Abweichung: Ob beides dieselbe Datei ist, hinge am Dateisystem, und im Zweifel wird
       nicht geöffnet.
     - 🔑 **Die Kennung hängt am Ziel, nicht am Link** (Claude Code 2.1.358, gemessen). Der Kopf
       `Write(<Pfad>)` und „Wrote … to <Pfad>“ direkt darunter tragen dieselbe; alles derselben Kennung
       zusammenzufassen ergäbe den Pfad doppelt. Zusammen gehören darum
       nur die Zeilen um die Stelle, die aneinander anschließen: hinter dem oberen und vor dem unteren
       Stück steht nichts, bis zum Zeilenrand oder zum Rahmen der Tabellenzelle (Zitat-Marken zählen
       nicht). Ihr ganzer Text muss das Ziel nennen, nie nur ein Teil, und daneben darf kein Zeichen
       stehen, das im Text zum selben Wort gehörte; fehlt hinter einem Umbruch des Terminals der Anfang im Verlauf, gilt er als abweichend (hat das Programm selbst umbrochen, ist das nicht zu sehen: Dann zählt der verbliebene Text). Satzzeichen und schließende Klammern dahinter
       zählen wie beim Text-Pfad nicht, davor trennt nur eine öffnende Klammer.
       Unter Windows zählt ein bloßer Name mit `:` nicht (laufwerk-relativ oder Datenstrom).
       Lücken, bewusst; dort wird nur gezeigt: (1) Steht dieselbe Datei als Link auf zwei Zeilen
       untereinander und sonst nichts daneben, sieht das aus wie ein Umbruch. (2) Fällt ein
       Leerzeichen im Namen beim Umbruch genau hinter den Rand, lässt Claude Code es weg (gemessen);
       der Text ist dann nicht mehr vollständig.
     - Zwischen Überfahren und Klick gilt `contradictsPill` auch für „öffnen“ gegen „nur zeigen“.
     Gemessen ist die Form `file:///voller/pfad`, prozentkodiert, ohne Rechner, Umfang genau der Pfad,
     an den Köpfen von Write und Read, der Meldung darunter und an Markdown-Links. ⚠️ Nicht gemessen
     ist die Zeile `[image] <Pfad> (<Größe>)`.
  2. **Kein abgeschnittenes Ziel** (`ScreenLinks::mayContinueBelow`, `Hit::Blocked::MaybeCut`).
     Ein Text-Link ist keiner, wenn er am Rand endet und die nächste Zeile Text enthält, der ihn
     fortsetzen könnte. Drei Formen: letzte oder vorletzte Spalte (die vorletzte, weil Claude
     Code die Eingabe des Anwenders dort umbricht); eine bis an ihren Rahmen gefüllte
     Tabellenzelle, wenn dieselbe Zelle darunter Text hat; und für Adressen ein Block, dessen
     nächste Zeile ein einziges Wort mit derselben Endspalte ist (Werkzeugausgabe, sechs Spalten
     vor dem Rand), außer darunter beginnt erkennbar ein eigener Link. Die Pille sagt „Nicht
     geöffnet: Der Link ist am Zeilenrand umbrochen …“, auch auf den Folgezeilen
     (`continuesCutLink`, nur beim Klick). Preis: Eine vollständige Adresse, die zufällig am Rand
     endet und der Text folgt, öffnet nicht mehr.
     ⚠️ Lücke: Ein Zweizeiler, den ein Programm schmaler als das Fenster umbricht, ist nicht
     erkennbar; dort öffnet die erste Zeile weiter das abgeschnittene Stück.
  **Vom Programm umbrochene Dateipfade (QTMUX-186, Owner-Befund 2026-12-23).** Für Pfade gibt es
  einen Beweis, den Adressen nicht haben: die Platte. `ScreenLinks::pathAcrossRows` setzt sie über
  höchstens `kMaxPathRows` (5) Zeilen und `kMaxPathLength` (1024) Zeichen zusammen und liefert
  einen Link nur, wenn das GANZE Ziel existiert; Unterstrich, Pille, Klick und Kontextmenü meinen
  dann auf jeder Zeile dasselbe. Beginn ist ein Wort, das schon auf seiner Zeile einen Trenner hat
  (oder `~`) und bis an den Rand reicht (Rand- und Zellenform wie oben), Fortsetzung das erste Wort
  darunter, auch hinter einem Zitat-Balken (`▎`, `│`) in derselben Spalte. Nie dabei: Adressen,
  Zellen mit OSC-8-Ziel, Netzpfade (vor jeder Prüfung abgewiesen, auch wenn einer erst durch das
  Zusammensetzen entstünde), Ziele mit Steuer-, Format- oder Richtungszeichen.
  Scheitert die Kette an einer Grenze (Zeilen, Länge, verstecktes Zeichen, Netzpfad), ist KEINE
  ihrer Zeilen ein zusammengesetzter Link: Ein Anfang weiter unten nennte ein anderes Ziel als das
  gedruckte. Eine Adresse oder ein vom Programm genanntes Ziel DARUNTER beendet die Kette (läuft
  dasselbe Wort nur über einen Umbruch des Terminals dort hinein, gibt es keinen Treffer); was
  unter einer am Rand endenden Adresse steht, gehört vielleicht zu ihr und wird nie
  zusammengesetzt, auch wenn es wie ein absoluter Pfad beginnt.
  Bewusste Lücken, je mit Test (`gap…` in `tst_screenlinks`); lieber kein Link als der falsche:
  1. **Kette am Rand:** Reicht auch die letzte passende Zeile bis an den Rand und steht darunter
     Text, könnte das Ziel abgeschnitten sein, auch wenn es das Stück gibt.
  2. **Eigener Pfad darunter:** Gibt es die Fortsetzung für sich als absoluten Pfad, wird nicht
     zusammengesetzt (`/spiegel` über `/etc/hosts`). Als relativen Pfad nur dann nicht, wenn es auch
     das Stück darüber gibt und beide Lesarten verschiedene Dateien meinen.
  3. **Werkzeugausgabe:** Claude Code bricht sie sechs Spalten vor dem Rand um. Gleich lange
     Ordner untereinander (`doc/`, `src/`) sehen genauso aus und sind zwei richtige Links.
  4. **Ordner vor dem Rand, Wort darunter:** Endet das obere Stück auf einen Trenner und bleibt
     dahinter noch Platz (vorletzte Spalte, Tabellenzelle), kann darunter ein neues Wort stehen,
     das es in dem Ordner zufällig gibt. Reicht der Trenner bis in die letzte Spalte, wird
     zusammengesetzt: So bricht Claude Code um. Endet dort zufällig ein vollständiger Ordner und
     gibt es das nächste Wort in ihm, nennt der Link Ordner plus Wort; die Pille zeigt es vorher.
  5. **Nicht vorhandener Pfad, untere Zeile vorhanden:** Gibt es das Zusammengesetzte nicht, wohl
     aber die untere Zeile für sich als Pfad, öffnet die untere ihren eigenen und die obere nichts.
     Am Bild ist das von einer Liste zweier Pfade nicht zu unterscheiden; die Pille nennt das Ziel.
  Kosten: im Normalfall eine Prüfung je Zeile unter der Maus, höchstens 15 (gemessen im
  gebauten schlimmsten Fall 9). `PathProbe` merkt sie, solange die Maus auf derselben
  logischen Zeile bleibt, längstens bis die Session ein neues Arbeitsverzeichnis MELDET
  (`workingDirectoryChanged`). Zwischen Wechsel und Meldung gilt noch das alte; laufend gefragt wird
  nicht. Ein Wort, das weder an einen Rand reicht noch unter einem solchen steht, fragt nie.
  **Klick und Kontextmenü nehmen, was die Pille nennt, oder nichts**, bei jeder Art von Link
  (`TerminalItem::contradictsPill`). Sie prüfen frisch, bei sichtbarer Pille gegen das Verzeichnis,
  für das sie gilt. Weicht das Ergebnis ab, öffnet nichts („Nicht geöffnet: …“ mit dem gezeigten
  Ziel), und die Pille wechselt auf das neue; erst der nächste Klick meint es. Lag die Maus schon
  auf der Zelle und es war KEIN Link gezeigt, gilt dasselbe ohne Hinweis: Die Pille
  erscheint in dem Augenblick und sagt es selbst. Am sichtbaren Fenster kommt das selten vor, denn
  Qt schickt in jedem Bild, in dem sich etwas ändert, ein Überfahren an die ruhende Maus nach; die
  Pille folgt also dem Inhalt (`pillFollowsTheContentUnderARestingMouse`). Ging dem
  Klick kein Überfahren voraus (Fenster gerade erst aktiv, Session gewechselt, Maus zuletzt auf
  einer anderen Zelle ohne Link), gibt es nichts zu widersprechen: Dann gilt das frische Ergebnis
  gegen das heutige Arbeitsverzeichnis.
  **Sitzungsnummern (QTMUX-222).** „#19“ im Text führt mit derselben Geste zur Sitzung, wenn es sie gerade gibt. Erkannt
  wird nur am Text (`LinkDetector::sessionRefs`, ohne Dateizugriff), nach Hyperlink, Pfad und Adresse
  (`ScreenLinks::sessionAt`); die offenen Nummern gibt `Main.qml` hinein (`openSessionIds`). Kein Verweis ist, was ein
  Wort davor beansprucht (`claimsNumber`: PR, Issue, Ticket …, auch in Aufzählungen und über den Zeilenwechsel), mehr als fünf
  Ziffern hat oder an Buchstaben, Adressen und Pfaden hängt. Bewusste Lücken: „#123“ als Farbwert und „(#12)“ am Ende
  eines Commit-Titels sind Verweise, wenn eine solche Sitzung offen ist; die Pille nennt sie vorher.
  - **Die Art `Span::Session` geht nie an das System** (`urlToOpen` liefert nichts) und steht nicht im Kontextmenü.
    `hoverLinkTarget` ist leer, die Pille liest `hoverSession`. Das Signal `sessionLinkActivated` kommt erst nach dem
    Mausereignis, denn der Wechsel baut die Panes neu auf. Ist die Sitzung inzwischen zu, sagt es der Hinweis.
  - 🔑 **Nummern gelten je Lauf.** Zellen des eingespielten Verlaufs tragen `Cell::restored` (`VtScreen::inputRestored`, eine
    eigene Kennung im Stift, `kRestoredMark`) und sind nie Verweise; das hält auch nach Rollen, Umbruch und Neumalen. Eine
    Zeilengrenze täte das nicht: Ein Vollbildprogramm schreibt auf dieselben Zeilen. Gibt ein Programm alten Text selbst noch
    einmal aus (fortgesetzte Unterhaltung, `cat` eines Protokolls), ist das nicht zu erkennen. Darum nennt die Pille
    immer, seit wann die Nummer gilt (`Session::numberSinceMs`).
  - **Rückweg** `actLastSession` (⌘⇧J / Strg+Umschalt+J): `shownSids` merkt jede gezeigte Sitzung, gleich wodurch
    gewechselt wurde, und überspringt geschlossene.
  **Rückfrage vor dem Öffnen ausführbarer Dateien (QTMUX-151, Owner-Entscheid 2026-11-15).**
  Ein Datei-Link aus dem Text, dessen Ziel das System AUSFÜHREN würde, öffnet erst nach einer
  Rückfrage. Der Pfad stammt aus fremder Ausgabe; ohne sie startete ein Strg-/Cmd-Klick das
  Programm sofort. Die Regel steht Gui-frei in `ExecutableTarget::asksBeforeOpen` und ist auf
  jedem Host für alle drei Plattformen prüfbar:
  - **Windows:** der Name entscheidet. Gefragt wird bei jeder Datei **ohne Endung** (die Shell
    hängt beim Öffnen selbst eine Programm-Endung an, `werkzeug` startet `werkzeug.exe`), bei
    jedem **benannten Datenstrom** (`notiz.txt:x`, `werkzeug.exe::$DATA`) und nach Endung: die
    Vorgabe von PATHEXT (`.com .exe .bat .cmd .vbs .vbe .js .jse .wsf .wsh .msc`, gilt immer),
    was PATHEXT auf dem Rechner zusätzlich nennt, Installer (`.msi .msp .msix .msixbundle .appx
    .appxbundle .appinstaller .application .appref-ms .gadget .diagcab`), Abbilder (`.iso .img
    .vhd .vhdx`), Verknüpfungen (`.lnk .url .pif .settingcontent-ms .website .library-ms
    .search-ms .searchconnector-ms`; die ersten drei auch dann, wenn Qt ein Verzeichnis meldet,
    weil es einer `.lnk` auf einen Ordner folgt), Programme unter anderem Namen (`.scr .cpl
    .xll`), Skripte (`.ps1 .psc1 .hta .jar .jnlp .wsc .sct .ws .chm .py .pyw`) und `.reg`. Punkte und Leerzeichen am Ende
    zählen nicht (Windows ignoriert sie beim Öffnen), nur der letzte Abschnitt entscheidet.
  - **macOS:** nach Endung, **auch als Verzeichnis** (dort sind das Bündel): `.app .command
    .tool .terminal .pkg .mpkg .prefPane .saver .workflow .action .fileloc .inetloc .webloc .dmg
    .jar`. Dazu
    jede Datei mit einem Ausführungsrecht.
  - **Linux:** jede Datei mit einem Ausführungsrecht, dazu `.desktop .AppImage .run .sh .jar
    .deb .rpm .flatpakref .flatpak .snap`.
  - Geprüft werden der genannte Pfad und sein Ziel hinter symbolischen Verknüpfungen.
  - **Ohne Rückfrage:** URLs, Verzeichnisse (außer den macOS-Bündeln oben), gewöhnliche Dateien
    und die Zeigen-Geste (sie führt nichts aus). Ein Hyperlink des Programms, dessen Text die Datei
    nennt, fragt genauso; einer mit anderem Text öffnet nie.
  Ablauf: `TerminalItem` merkt sich den Pfad und sendet `executableOpenRequested(path)`. Das QML
  (`qml/dialogs/ExecOpenDialog.qml`) zeigt den vollständigen Pfad und antwortet mit
  `confirmOpenExecutable()` oder `cancelOpenExecutable()`. QML nennt dabei nie ein Ziel, und eine
  Bestätigung gilt einmal. Die Vorgabe ist Abbrechen: `Dialog.Open` zählt in `AppDialog` nicht als
  Bestätigen-Knopf, Enter lehnt ab. Es gibt bewusst kein „nicht mehr fragen“.
  🔴 Grenzen: Es ist eine Verbotsliste, und die ist nie vollständig. Ein Typ, der fehlt, öffnet
  ohne Rückfrage (Dokumente mit Makros, was ein nachinstalliertes Programm an sich bindet). Die gründlichere Bauart wäre umgekehrt: nur bekannte, harmlose Typen
  ohne Frage öffnen, oder das System fragen (Windows `AssocIsDangerous`, macOS der Typ laut
  LaunchServices). Owner-Entscheid 2026-11-15: Die Verbotsliste geht so raus, die Umkehrung ist
  QTMUX-156 und nicht umgesetzt. Auf Laufwerken ohne
  Unix-Rechte (FAT, viele Netzlaufwerke) trägt unter macOS und Linux jede Datei ein
  Ausführungsrecht, dort fragt QTmux bei jeder Datei. Im Zweifel wird gefragt. Tests: `test_executabletarget` (Regel), `test_execopendialog`
  (Vorgabe, Knöpfe, voller Pfad), `test_terminalitem` (Klick je Fall; die Antwort gibt der Test,
  ein modaler Dialog hinge offscreen für immer).
  🔑 **Unter ConPTY belegt eine Fortsetzungs-Marke nichts** (`VtScreen::conPtyHost`). Am
  Windows-Mitschnitt trägt fast jede Zeile von Claude Code eine. Dort zählt die Randregel
  deshalb auch mit Marke, auf macOS und Linux ist die Marke der Beleg, dass das Terminal
  umbrochen hat. Eine Shell unter ConPTY schickt lange Zeilen dagegen am Stück, auch beim
  Neumalen nach einer Größenänderung; ihre Links bleiben ganz
  (`tst_conptyreplay::wrappedUrlStaysOneLinkThroughEveryResize`). Woher die Marken kommen und
  was sie für Kopieren, Verlaufs-Abzug und Reflow bedeuten: „Fortsetzungs-Marken unter ConPTY“
  weiter unten. (Hier stand als Ursache „ConPTY löscht mit Leerzeichen-Läufen über
  Zeilengrenzen“. Das war die Wirkung, nicht die Ursache.)
  **Ankündigung (`window/announceHyperlinks`, Vorgabe aus):** Claude Code sendet OSC 8 nur, wenn
  es das Terminal für fähig hält. Eine Abfrage gibt es nicht, es liest die Umgebung (Binary
  2.1.323: `FORCE_HYPERLINK`, sonst Namenslisten für `TERM_PROGRAM` u. a., `WT_SESSION`,
  `VTE_VERSION`). In einer QTmux-Sitzung kommt ohne Zutun kein OSC 8 (gemessen: 0). Der Schalter
  unter Einstellungen › Terminal › Links setzt `FORCE_HYPERLINK=1` für NEUE lokale Sitzungen
  (`SessionModel::shellEnvironment`). Dann trägt bei Claude Code jede Zeile eines umbrochenen
  Links das volle Ziel: Fließtext, Listen, Zitate, Tabellen, im klassischen Renderer auch die
  Werkzeugausgabe. **Codeblöcke zeichnet es nicht aus**, dort bleibt Weg 2. Während eine Antwort
  noch einläuft, nennt es für Sekundenbruchteile ein unfertiges Ziel. 🔑 Aus als Vorgabe: Wer
  die Variable auswertet, prüft nicht mehr, ob die Ausgabe ein Terminal ist, und schreibt die
  Auszeichnung auch in Dateien und Pipes.
  **Rechtsklick auf einen Link** bietet im Kontextmenü zusätzlich „Link kopieren" an
  (Owner-Wunsch 2026-08-09): `TerminalItem` hält das Ziel unmittelbar vor
  `contextMenuRequested` in `contextLinkTarget` fest (`linkTargetAt`),
  `popupTermContextMenu` übernimmt es einmalig beim
  Öffnen; kopiert wird das **aufgelöste** Ziel (bei Dateipfaden also der absolute Pfad).
  Bewusst nur kopieren, nicht öffnen — das Öffnen bleibt die Cmd/Ctrl-Geste.
  Tests: `tst_linkdetector`, `tst_screenlinks` (Gesten aller drei Plattformen auf jedem Host,
  Zellen, Umbrüche, Randregel und OSC 8 an wörtlichen Stücken echter Mitschnitte aus
  `tests/link_wrap_captures.h` und `tests/file_link_capture.h`), `tst_terminalitem` (echte Maus-Ereignisse am echten Item, ohne
  Fenster), `tst_vtscreen` (`hyperlink*`, `oversizedOscIsDropped`, `linkDetectionOnScreenLine`),
  `tst_conptyreplay` (Shell unter ConPTY über vier Größenänderungen).
- **Im Finder/Explorer/Dateimanager zeigen (QTMUX-138, Owner-Wunsch 2026-09-30):** zweite
  Geste auf erkannten Links — **macOS ⌘⌥-Klick**, **Windows/Linux Strg+Umschalt-Klick** —
  plus Kontextmenü-Eintrag „Im Finder zeigen" / „Im Explorer anzeigen" / „Im Dateimanager
  anzeigen" direkt unter „Link kopieren"; die Hover-Pille nennt die Geste, sobald das Ziel
  lokal existiert. Befehle (Gui-frei in `FileManagerReveal`, Test `tst_filemanagerreveal`
  prüft **alle drei Plattformen auf jedem Host**): macOS `open -R <pfad>` · Windows
  `explorer.exe` mit **`/select,` und dem Pfad als getrennten Argumenten** (so quotet QProcess
  nur den Pfad → `/select, "C:\a b\x"`; zusammengesetzt würde das Ganze gequotet und
  Explorer öffnet nur „Dokumente") · Linux `dbus-send … FileManager1.ShowItems
  array:string:file://…` mit Rückfall **`xdg-open <Elternordner>`**, wenn dbus-send fehlt
  oder ≠ 0 endet. 🔑 Die file://-URI ist **vollständig** prozentkodiert (bis auf `/`) —
  dbus-send trennt `array:string:` an **Kommas**, ein Dateiname `a,b.txt` wäre sonst zwei
  URIs. Ordner-Links zeigen den Ordner markiert im Elternordner.
  **Kombi-Begründung:** Die Geste enthält den Öffnen-Modifier und wird darum **vor**
  `isLinkModifier` geprüft. macOS ⌘⌥ = die übliche „Reveal"-Kombi (⌥⌘R in Xcode/VS Code).
  Windows/Linux **nicht Strg+Alt** (= AltGr, s. `isLinkModifier`) und **nicht Alt** (Alt+Klick
  verschiebt unter vielen Linux-Fenstermanagern das Fenster); Shift kollidiert nicht, weil
  ein Linksklick mit Shift keine Auswahl **erweitert** (er beginnt eine neue) und die
  Link-Gesten ohnehin **vor** der App-Maus-Weiterleitung liegen.
  **Sicherheit:** Pfad nur als Element der Argumentliste (`QProcess`, nie eine Shell); gezeigt
  wird nur, was **lokal existiert** (`localPathFor`: absoluter Pfad oder file://, dann
  `QFileInfo::exists`) — ein in einer SSH-Session ausgegebener Remote-Pfad bleibt wirkungslos,
  sofern es ihn lokal nicht zufällig gibt (dieselbe Grenze wie beim Öffnen). Der Pfad ist
  immer absolut; ein Dateiname `-R` wird nie Option.
  **Nicht-Datei-Links (http/https/mailto/ftp):** die Geste tut **bewusst nichts** (Klick
  verbraucht, keine Auswahl, **kein** Browser) — sie verlangt „zeigen", ein unverlangt
  startender Browser wäre die Überraschung; Menüeintrag und Pillen-Hinweis fehlen dort.
  Gemessen an der Zweitinstanz: Spion per `QDesktopServices::setUrlHandler("https")` sah
  bei ⌘⌥ **keinen** Öffnen-Versuch, bei ⌘ allein genau einen.

### PTY-Layer
- `UnixPty`: forkpty, O_NONBLOCK-Master. **⚠️ `write()` ist gepuffert** (`pending` +
  `pendingPos` + Write-`QSocketNotifier`, nur aktiv solange etwas wartet) — der Kernel
  nimmt nur ~1 KB pro `::write()`; ohne Pufferung ging alles darüber **still verloren**
  (QTMUX-28; Regressionstest `tst_pty::largeWriteIsNotTruncated`).
- `terminate()`: Prozessbaum-Kill (SIGHUP→SIGKILL via `descendantPids`); das Abernten
  läuft im **detached Thread** (blockierendes `waitpid` auf schwere node-Bäume fror sonst
  die GUI sekundenlang ein); App-Quit-Sonderpfad `Pty::s_quitting` = synchron ohne
  `waitpid` (damit `nohup`-Nachfahren vor Prozessende sterben).
- **Login-Shell:** `argv[0] = "-zsh"` (optionaler `argv0`-Parameter in `Pty::start`) —
  nur für echte Shells ohne eigene Args; sonst fehlen `~/.zprofile`/Homebrew-PATH.
- `currentWorkingDirectory()`: macOS libproc, Linux `/proc`, Windows PEB — Funktionstest
  bestanden; Details und die prinzipielle PowerShell-Grenze im ConPTY-Abschnitt oben.

### Sessions & UI
- **Persistenz:** Session-Liste (Typ, Serial/SSH-Parameter, CWD) via QSettings;
  `m_shuttingDown`-Guard (sonst leert `shutdownAll` den gespeicherten Zustand),
  `m_restoring`-Guard (Restore erbt kein fremdes CWD, führt keine Login-Scripts aus).
  Neue Shell **erbt das Live-CWD** der aktiven Session (nur Shell-Quellen, explizites
  Verzeichnis hat Vorrang).
- **Wiederhergestellter Verlauf wartet auf die Pane-Breite (QTMUX-130).** Der Scrollback wird
  als ANSI-Strom gesichert (`VtScreen::serializeAnsi`), in dem weiche Umbrüche **bewusst
  ohne CRLF** stehen — das Terminal soll beim Einspielen selbst auf die aktuelle Breite
  umbrechen. (Was ein weicher Umbruch ist, sagt `joinsPreviousLine`, dieselbe Antwort wie beim
  Kopieren.) Genau daran scheiterte der Restore: `SessionModel` hängt jedes Backend mit den
  geratenen Startwerten **80×24** an, und `Main.qml` lud den Dump unmittelbar danach; die
  echte Breite kommt aber erst über `TerminalItem::applyPendingResize` (Layout + 60 ms
  Entprellung, QTMUX-86). Der Verlauf wurde also bei 80 Spalten **hart in Zellen** umbrochen —
  und `vterm_set_size` reflowt den Scrollback nicht (feste `Cell`-Vektoren), der Umbruch war
  eingefroren. Beim nächsten Beenden wurde er als weiche Fortsetzung gespeichert und erneut
  bei 80 zerhackt: **der Zustand heilte nie von selbst.**
  🔑 **Neu:** `loadHistoryFor` übergibt nur noch (`Session::setPendingHistory`), eingespielt
  wird beim ersten echten `Session::resize()`. Solange puffert die Session auch die
  **Backend-Ausgabe** (`onBackendData`) — sonst stünde das frische Prompt *über* der Historie.
  ⚠️ **Die drei Fälle, die man dabei übersieht:** (1) Ein Pane, das zufällig genau 80×24 trifft,
  bekommt ein `resize` mit unveränderten Werten — der frühe Ausstieg dort muss trotzdem
  freigeben, sonst hängt der Verlauf. (2) Ein Fenster, das seit dem Neustart **nie sichtbar
  war**, wird nie vermessen; dafür trägt die Dump-Datei eine optionale Kopfzeile
  (`core/HistoryDump.h`, `QTMUX-HISTORY 1 cols=<n>`), aus der das Sicherheitsnetz nach 1,5 s
  die **zuletzt bekannte** Breite nimmt statt der geratenen 80. Alte Dumps ohne Kopfzeile
  bleiben gültig (Breite unbekannt = 0). (3) Wer speichert, **solange der Verlauf aussteht**,
  sichert einen leeren Bildschirm und **löscht damit den Dump auf der Platte** — `saveHistory`
  und `saveHistoryFor` steigen bei `hasPendingHistory()` aus.
  📋 Belegt am lebenden Objekt (offscreen-Instanz, 84 Spalten, Zeile aus 100 Zeichen):
  alter Stand `34449de` bricht nach dem Neustart bei **80** um (80 + 26), der neue bei **84**
  (84 + 22) — also genau dort, wo die Anwendung selbst umbrochen hätte. Tests:
  `test_restorehistory` (11 Fälle, inkl. Gegentest `oldOrderWouldWrapAt80`).
  🔑 **Unter ConPTY schiebt der Restore den Verlauf VOR der ersten Shell-Ausgabe komplett in
  den Scrollback** (Clink-Auftrag 2026-11-03, `Session::flushPendingHistory`, nur bei
  `Session::conPtyHost()`): Jede ConPTY-Session beginnt mit `ESC[2J ESC[H` — am Mitschnitt
  löschte das von 40 eingespielten Zeilen die letzten 27 **samt** Wiederherstellungs-Marker.
  QTMUX-130 war nur unter macOS am lebenden Objekt belegt, dort löscht keine Shell. Folge:
  Unter Windows steht der Verlauf nach dem Neustart direkt **über** dem Bildschirm (einmal
  hochscrollen), nicht mehr darauf. Eine angefangene letzte Zeile wird vorher per CRLF
  abgeschlossen. Tests `test_conptyreplay` (`restoredHistorySurvivesConPtyStart`,
  `restoredHistoryWithOpenLastLine`, Gegenprobe `restoreWithoutFixLosesHistory`).
- **Gruppen in der Sidebar (QTMUX-42/45, seit QTMUX-83 **Window**-Gruppen):** Frei benannte,
  einklappbare Gruppen mit Kopfzeile + Anzahl; Farbe aus dem Namen gehasht. Zuordnung per
  Rechtsklick, Palette oder MCP (`set_window_group`, `set_session_group` wirkt aufs Window
  der Session). 🔑 Angezeigt über **`ListView.section`** → verlangt **zusammenhängende
  Blöcke**, also sortiert das **Model** um, nicht die View. Drei Fallen (Model-Teil durch
  `tst_sessiongroups` abgesichert): Umgruppieren darf **nicht** über `moveSession` laufen
  (Drag übernimmt bewusst die Gruppe der Nachbarschaft und überschriebe die neue);
  **gruppenlose** Einträge sind KEIN schützenswerter Block (unsichtbare Section — sonst
  springt die erste Zuordnung ans Listenende); `groups()`/`groupSize()` sind Funktionen ohne
  Property → QML braucht den Anker `groupsChanged`/`groupsRevision`, sonst frieren Kopfzeile
  und Kontextmenü ein.
  🔑 **Einzug statt nur Farbe:** Gruppierte Kacheln sind 12 px eingerückt (Form erkennbar,
  nicht nur Farbe), die Farbmarke sitzt in der Einzugsspalte, der rote MCP-Controller-Tab am
  Rand der Kachel — vorher teilten sich beide den Kachelrand und die Marke war per
  `!mcpController` abgeschaltet, also genau an der interessantesten Kachel unsichtbar.
  Eingerückt wird der **Inhalt über Margins**, NICHT die Delegate-Wurzel: ein `x`-Binding
  dort ist wirkungslos (die ListView setzt die Querachse selbst) und schob die Marke aus dem
  `clip:true`-Viewport. Ein inneres `card`-Rechteck trägt Auswahl/Hover.
- **Befehlspalette (Strg/Cmd+K):** Das Such-/Befehlsfeld in der Toolbar ist die zentrale
  Sammelstelle **aller** Funktionen — feste Befehle plus dynamisch je Plugin-Backend, je
  Verbindungsprofil, je Sitzungsgruppe und je offener Session („Wechseln zu: …"). Sie wird
  bei **jedem Öffnen** neu gebaut (`buildCommands()` in `openFor()`), dynamische Einträge
  sind also immer aktuell; Kürzel-Anzeige kommt live aus `Hotkeys.bindings`. 🔑 Neue
  Funktionen gehören HIER hinein, sonst entsteht die Schieflage aus QTMUX-46: Ein Schalter
  lag nur im Einstellungsdialog (`confirmQuit`), Gruppen nur im Rechtsklick — beides in der
  Palette unauffindbar. Faustregel: Was per MCP steuerbar ist, muss auch die Palette können
  (Ausnahme Vault — bewusste Sicherheitsgrenze).
- **ConPTY malt nach jeder Größenänderung neu — QTmux muss selbst reflowen (Clink-Auftrag
  2026-11-03):** ConPTY bricht seinen eigenen Puffer auf die neue Breite um und schreibt
  danach den ganzen Sichtbereich ab `ESC[H` neu (`ESC[?25l ESC[8;<r>;<c>t ESC[H Zeile…ESC[K
  CRLF …`), **ohne** zu scrollen. Werden lange Zeilen beim Schmalziehen mehrzeilig, rutscht
  bei ConPTY die oberste Zeile in dessen Verlauf — QTmux sieht keinen Scroll, überschreibt
  sie und hat sie **für immer verloren**. Gemessen an einer Windows-11-Maschine (Mitschnitt
  der rohen ConPTY-Bytes, abgespielt durch `VtScreen`): cmd **ohne** Clink verlor 1 von 60
  Zeilen, mit Clink (Vorgabe) 1, mit Clink-„Enhanced Defaults“ 2 — Clink verlängert die
  Zeilen (Farb-Prompt, Autosuggest-Hinweis „F2=List Suggestions“, Zeitstempel im
  `history`) und zeichnet nach dem Resize selbst neu. Abhilfe: `VtScreen::setReflow(true)`
  (libvterms vendierter, bisher brachliegender Reflow) **nur** für ConPTY-Sessions — die
  Weiche ist `Session::conPtyHost()` (Windows + `PtyBackend`, also auch System-ssh; per
  `qobject_cast`, weil eine neue virtuelle Methode in `ITerminalBackend` die Plugin-ABI
  bräche). Danach 0 verlorene, 0 doppelte Zeilen in allen drei Varianten. forkpty-Sessions
  (macOS/Linux) bleiben **ohne** Reflow, unverändert. Der Scrollback selbst wird weiter
  nicht umgebrochen (feste `Cell`-Vektoren, `sb_popline` liefert 0). Windows Terminal und
  xterm.js reflowen aus demselben Grund selbst. Test `test_conptyreplay`
  (`resizeKeepsEveryLine` mit echten Bytes, Gegenprobe `resizeWithoutFixLosesLines`);
  Bytes in `tests/conpty_captures.h` als Escape-Literale (kein CRLF-Umbau auf Windows-
  Runnern), Domäne/Host/Benutzer längengleich ersetzt (öffentliches Repo).
  🔴 **Reflow nur MIT libvterm-Patch 4** (CLAUDE.md, Abschnitt libvterm): Der vendierte Reflow
  stürzt sonst über gewöhnliche Terminal-Ausgabe ab (`abort()`, Lesen vor dem Puffer). Wer
  libvterm aktualisiert, muss den Patch mitnehmen; der Zufallslauf
  `reflowRandomResizesStayConsistent` fällt sonst.
  🔑 **Doppelter Inhalt mit Claude Code nach einer Größenänderung ist KEIN ConPTY- und kein
  Reflow-Fehler (Resize-Auftrag 2026-11-04, gemessen an 2.1.316; 2.1.303, .310, .312 haben im
  Paket dieselbe Löschfolge):** Der **klassische** Renderer sendet weder `ESC[3J` noch `ESC[2J`,
  sondern `ESC[H (ESC[2K ESC[1B)×Zeilen ESC[H` und malt dann nur die letzten Zeilen seines
  Frames in der neuen Breite. Der Scrollback behält die alte Breite, das Gespräch steht an der
  Naht zweimal, und die Naht liegt mitten im Text. Das Bild entsteht **ohne ConPTY und ohne
  Clink** genauso (Mac-Mitschnitt durch `VtScreen`). Der Vollbild-Renderer ist nicht betroffen:
  Alt-Screen, Scrollback 0. Abhilfe beim Anwender: `/tui fullscreen`.
  ⚠️ Eine Abhilfe in QTmux müsste Scrollback-Zeilen per Textvergleich löschen, und die beiden
  Kopien sind nicht gleich: Claude Code kürzt Werkzeugausgaben breitenabhängig (schmal „+5 lines“,
  breit „+3 lines“). Prototyp am Mitschnitt: Toleranz 10 % schneidet auch **ohne** Größenänderung
  und löscht Text, der darunter fehlt; 3 % löscht noch Text, der darunter fehlt; 0 % trifft nur 4 von
  47 Zeilen. Unter ConPTY gibt es zudem kein Byte-Merkmal, die Neuzeichnung sieht aus wie ConPTYs
  eigene. Deshalb bisher nicht gebaut (Tests `classicRendererRepaintKeepsScrollback`,
  `fullscreenRendererLeavesNoScrollback`).
  ⚠️ **Der Reflow legt beim SCHMALziehen eine Kopie drauf:** Lange Zeilen des alten Frames werden
  umgebrochen, die oberen wandern in den Scrollback, dann malt die Anwendung neu (gemessen 181×55 →
  100×40: 157 statt 143 Scrollback-Zeilen). Für die Shell ist genau das die Abhilfe gegen
  Zeilenverlust, beides lässt sich an den Bytes nicht unterscheiden.
  ⚠️ `ESC[3J` reicht ConPTY durch, QTmux wertet es nicht aus (`sb_clear` in `VtScreen` ist nicht
  gesetzt), andere Terminals löschen dabei den Scrollback. Offene Entscheidung, gälte für alle
  Plattformen; Test `eraseScrollbackSequenceIsIgnored`.
  🔑 **Fortsetzungs-Marken unter ConPTY (Auftrag 2026-11-14, gemessen an Windows 10.0.26200
  mit einem Probe-Programm).** Die Windows-Konsole merkt sich eine Zeile als „umbrochen“,
  sobald ein Programm in ihre **letzte Spalte** schreibt, und nimmt das nur bei einem
  **Zeilenvorschub aus dieser Zeile** zurück. Verlässt das Programm die Zeile anders, bleibt
  der Vermerk: `CR ESC[1B` (so tut es Claude Code), `ESC[<z>;1H`, `ESC[E`. Auch `ESC[2K`
  löscht ihn nicht. ConPTY gibt eine so vermerkte Zeile **ohne CRLF** aus, bei kürzerem Inhalt
  mit Leerzeichen bis zum Rand aufgefüllt, das nächste Zeichen bricht im Terminal regulär um,
  und die Folgezeile trägt die Marke. 39 Zeichen in 40 Spalten tun es nicht, 40 mit `CR LF`
  auch nicht. Mit der klassischen Konsolen-Schnittstelle (ohne VT) entsteht keine Marke.
  - **Nicht unterscheidbar:** Der Bytestrom ist derselbe wie bei einer wirklich überlangen
    Zeile (`CCCC…C` + `n` gegen `EEEE…E` + `E`). ConPTY selbst hält beides für eine Zeile:
    Nach einer Größenänderung malt es `BBBB…Bnach02` nebeneinander. Was QTmux bekommt, hängt
    zudem am Zeitpunkt: Dieselbe Schreibfolge, in kleinen Stücken geschrieben, kommt einmal
    mit und einmal ohne Umbruch an.
  - **Wer betroffen ist:** jedes Programm, das den Schirm per Cursor malt. Claude Code in
    beiden Renderern (klassisch: 12 von 94 und 64 von 151 Zeilen, Vollbild: 24 von 29), am
    Mac dieselbe Ausgabe mit 0 Marken. PowerShell 5.1 bei `Write-Host` einer genau
    fensterbreiten Zeile (der Prompt danach klebt daran). cmd mit und ohne Clink in den
    Proben nicht (`type`, `echo`, `dir`).
  - **Kopieren und Verlaufs-Abzug (`VtScreen::joinsPreviousLine`):** Ein sicheres Kriterium
    gibt es nicht. Es gilt eine Regel, die nie zusätzlich verbindet: Endet die vorige Zeile am
    Rand mit **mindestens zwei leeren Zellen**, zählt die Marke unter ConPTY nicht. Das trifft
    die Zeilen, die ein Programm mit Leerraum bis an den Rand gefüllt hat, und die von ConPTY
    aufgefüllten (86 der 100 falschen Marken in den drei Claude-Mitschnitten). Ein Wort, ein
    Befehl, eine Adresse über den Rand bleibt eine Zeile, auch mit EINEM Leerzeichen in der
    letzten Spalte (jede Wortgrenze, die dorthin fällt). Am forkpty-Host gilt die Marke
    unverändert. Preis: Fällt der Umbruch einer wirklich überlangen Zeile in einen Lauf aus
    zwei oder mehr Leerzeichen (breite Tabellen), steht dort beim Kopieren ein Zeilenumbruch.
    ⚠️ Grenze: Eine bis in die letzte Spalte mit **Zeichen** gefüllte Zeile klebt weiter an der
    nächsten (Trennlinie und `❯` darunter, randvoller Text, `Write-Host`). Das abzustellen
    hieße, unter Windows keinem Umbruch mehr zu trauen: Dann zerfiele jeder lange Befehl beim
    Kopieren, und cmd führt beim Einfügen die erste Hälfte aus.
  - **Der Reflow rechnet mit den Marken, wie sie sind.** ConPTY bricht seinen Puffer mit
    denselben Vermerken um und malt danach neu. Gemessen an zwei Mitschnitten mit Claude-Inhalt
    beim Schmalziehen auf 60 Spalten, gezählt in Zeichen ohne Leerraum (5117 bzw. 4442 davor):
    mit Marken 14 bzw. 0 doppelt, ohne Marken 89 bzw. 0 doppelt, ohne Reflow fehlen 179 bzw.
    193. Das verklebte Bild nach einer Größenänderung
    (`lorem         ipsum` in einer Zeile, Umbruch mitten im Wort) malt ConPTY selbst, QTmux
    kann es nicht richtigstellen. Claude Code übermalt es gleich darauf mit seiner eigenen
    Neuzeichnung; an der Dopplung dort (QTMUX-153) haben die Marken keinen Anteil.
  - Tests: `tst_conptyreplay` (`fullRowLeftWithoutLineFeedArrivesAsSoftWrap`,
    `copyBreaksWhereAProgramPaddedToTheEdge`, `shellSoftWrapCopiesAsOneLine`,
    `reflowFollowsConPtyNotTheCopyRule`) mit wörtlichen Mitschnitt-Stücken aus
    `tests/conpty_wrap_captures.h`, `tst_terminalselection` (die Regel und ihre Grenzen),
    `tst_vtscreen::serializeKeepsPaddedRowsApartUnderConPty`.
  - Nicht gemessen: ein neueres ConPTY, das die Ausgabe des Programms durchreicht statt sie
    neu zu malen (Windows Terminal und VS Code liefern ihr eigenes mit). Dort entstünde der
    Vermerk im Terminal gar nicht erst. Das wäre die Abhilfe an der Wurzel, und eine
    Abhängigkeit mehr.
  ⚠️ **Nebenbefunde aus denselben Mitschnitten:** ConPTY schaltet zu Beginn
  `ESC[?9001h` (win32-input-mode) und `ESC[?1004h` (Fokus-Meldungen) ein — beides kennt
  QTmux nicht, ConPTY fällt still auf normale VT-Eingabe zurück. ConPTY reicht DECSET
  1003/1006 einer Anwendung nur durch, wenn sie VT-Eingabe (`ENABLE_VIRTUAL_TERMINAL_INPUT`)
  eingeschaltet hat, **bevor** sie die Sequenz schreibt — sonst verschluckt ConPTY sie
  (mit und ohne Clink gleich). Mit Clink `terminal.mouse_input=on` fordert ConPTY für Clinks
  Zeileneingabe selbst `ESC[?1003;1006h` an; QTmux bleibt dort trotzdem bei der lokalen
  Auswahl, weil das Prompt nicht im Alt-Screen steht (QTMUX-104).
- **Session-Größe wird entprellt (QTMUX-86):** `recomputeGrid()` reicht das Raster **nicht
  sofort** an die Session, sondern über einen 60-ms-Einmal-Timer (`m_resizeTimer` →
  `applyPendingResize`). Grund: Beim Auf-/Abbauen des Pane-Baums (Window-Wechsel, Teilen,
  Zoom) durchläuft ein Pane binnen Millisekunden Zwischenhöhen — **gemessen 418×56 = 2 Zeilen**,
  Millisekunden später 418×278 = 14. Bei 2 Zeilen schiebt libvterm den **ganzen sichtbaren
  Bildschirm in den Scrollback**. Ein TUI holt sich das per SIGWINCH zurück, eine einfache
  Shell (`cmd`/PowerShell) zeichnet **nicht** neu → das Pane bleibt leer, obwohl die Session
  lebt und korrekt gezeichnet wird. Genau daher die Nicht-Determinismus-Erfahrung: es hängt am
  Inhalt, nicht am Zufall. Belegt per A/B am instrumentierten `Session::resize` (identischer
  Detektor): **ohne** Fix 34 angekommene Resizes, davon 2 auf ≤ 5 Zeilen — **mit** Fix 7, davon 0.
  Zusätzlich Gui-frei abgesichert: `gridFor()` ([src/core/TerminalGrid.h](../src/core/TerminalGrid.h),
  Test `test_terminalgrid`) liefert bei nicht positiver Größe `valid=false` → ohne belastbare
  Größe wird gar nichts abgeleitet (früher wurde auf 1×1 geklemmt; ein 1-Spalten-Reflow kürzt
  jede Zeile auf ihr erstes Zeichen — im Scrollback als einzelne `H` aus `H:\…>` sichtbar).
  🔑 **Merke:** Nicht die Anzeige war schuld, sondern eine **transiente Layout-Größe, die bis
  ins PTY durchgereicht wurde**. Wer hier etwas ändert, prüft nicht Pixel, sondern die
  **angekommenen** Größen (`Session::resize` protokollieren).
- **Session-ID in der Kachel (QTMUX-44):** Jede Sidebar-Kachel zeigt neben dem Titel klein
  und monospaced `#<id>` — die **stabile** `Session::id()`, also genau die Nummer, mit der
  man die Session per MCP anspricht (`send_text`, `set_session_group` …). Model-Rolle
  `IdRole`/`"sessionId"`; im Delegate `required property int sessionId`. Bewusst NICHT der
  Zeilenindex (der wandert beim Umsortieren/Gruppieren).
- **Fenster darf nicht neben dem Bildschirm starten (2026-07-31):** `window.ensureWindowOnScreen(win)`
  in [qml/Main.qml](../qml/Main.qml), gerufen als **erstes** in `Component.onCompleted` und aus
  `PrefsWindow.open()` (über `host.app`, **vor** `show()`). Prüft, ob das Fensterrechteck
  mindestens 120 × 120 px mit *irgendeinem* Bildschirm überlappt; sonst wird die Größe in den
  Bildschirm eingepasst und das Fenster **zentriert**.
  🔑 **Warum** (Diagnose, Messfalle `GetWindowRect` vs. `window.x/y` und das A/B stehen in
  [[app-startet-nicht-fenster-ausserhalb]]): Die Geometrie wird persistiert
  (`window/x|y|width|height`, für den Dialog `ui/prefsX|Y`), der Monitor aber nicht — fehlt er
  beim nächsten Start, läuft QTmux korrekt und ist trotzdem **unsichtbar**. Ein paar Pixel
  Überlappung reichen als Kriterium NICHT (ein Fenster, das mit 5 px am Rand klebt, ist
  genauso unbedienbar) — daher die 120-px-Schwelle.
- **Rückfrage vor dem Schließen (QTMUX-221):** Jeder Weg des Menschen (× an Kachel und Pane, Menüs,
  Kopfleiste, Kürzel, Palette) geht über `askCloseWindow`/`askClosePane` in `Main.qml`; die Handler der
  MCP-Werkzeuge schließen weiter ohne Frage. Wächter: `test_closerule` sucht in `qml/` nach direkten
  Aufrufen. `window/confirmClose`: 0 immer (Vorgabe, auch bei unbekanntem Wert), 1 nur wenn etwas läuft,
  2 nie. Was „läuft“ heißt, entscheidet Gui-frei `closerule` (`src/core/CloseRule.h`) aus
  `Session::closeFacts`: Agent, offene Verbindung, offener Auftrag oder ein anderes Programm im
  Vordergrund des PTY als die gestartete Shell. Hintergrundjobs, mit Strg+Z Angehaltenes und
  eine Schleife in der Shell ohne OSC-133-Marken zählen nicht; ist der Vordergrund nicht
  feststellbar (Windows), wird gefragt. `CloseAskDialog` merkt sich Kennungen, keine Zeilen, und liest
  vor dem Schließen neu: Hat sich Wesentliches geändert, bleibt er offen und zeigt den neuen Stand.
  Beim letzten Fenster fragt nur einer: die Beenden-Rückfrage, wenn sie an ist, sonst dieser Dialog.
- **Beenden mit Rückfrage (QTMUX-41):** Dialog listet die offenen Sitzungen auf, bevor
  alles geschlossen wird; abschaltbar (`window/confirmQuit`, **Vorgabe an**; Einstellungen →
  **Allgemein**, Abschnitt „Fenster" — dazu Datei-Menü und Palette, QTMUX-46).
  🔑 Zentraler Wächter ist **`Window.onClosing`** (`close.accepted = false`), NICHT die
  Beenden-Aktion: Seit **Qt 6.5** läuft auch ein Anwendungs-Quit (natives macOS-App-Menü,
  Cmd+Q, `Qt.quit()`) über das Schließen aller Fenster und bricht ab, wenn ein Fenster
  ablehnt — dadurch greift dieselbe Rückfrage auch für Schließkreuz und Alt+F4.
  `quitConfirmed` schaltet die Frage für den bestätigten Durchlauf ab (sonst fragt der
  Wächter beim `close()` aus `onAccepted` erneut).
- **Einstellungsfenster (QTMUX-47):** Nicht-modales `qml/PrefsWindow.qml` (Rail + View) mit
  neun Kategorie-Seiten `qml/prefs/Cat*.qml` auf einem `CatPage`-Gerüst. 🔑 **Brücken-Muster:**
  ein eigenes `Window` sieht die IDs aus `Main.qml` NICHT → `app`/`sessions`/`mcp` und die noch
  modalen Editier-Dialoge werden als `property var` hineingereicht (`host.*`); globale
  Registries (Theme/App/ColorSchemes/Profiles/Hotkeys/Vault/AgentEvents/Plugins) sind
  Context-Properties und überall direkt. Kürzel-Aufnahme inline; `prefs.capturing` deaktiviert
  währenddessen ALLE App-Shortcuts. **Abo-Matrix**: Toggle-Kacheln (TapHandler), KEINE
  CheckBoxen — deren `checked`-Bindung bräche beim Klick und die Kreuzeffekte (leere Liste =
  „alle") ließen Stände veralten. **Suche**: `PrefAnchor` je Sektion (nicht je Grid-Zelle, das
  bräche die GridLayouts) + `host.pendingSetting` blendet ~1,2 s auf.
  🔑 **Fallen:** `MultiEffect` braucht `import QtQuick.Effects` **je Datei**; typografisches
  Schluss-Anführungszeichen in `qsTr` (gerades `"` bricht den String); verschachtelte
  Repeater-Delegates brauchen `pragma ComponentBehavior: Bound` + qualifizierte IDs.
  Headless-Verifikation: das Fenster referenziert alle 9 Cat-Typen → ein defekter Typ bricht
  den App-Start; Seiten einzeln über vorgeseedetes `ui.prefsCategory` instanziierbar.
  🔑 **Vollständigkeit prüfen** (Audit 2026-07-29, Stand: lückenlos): Quelle echter
  Nutzer-Einstellungen ist der `Settings`-Block **`window/*`** in
  [qml/Main.qml](../qml/Main.qml) (plus `ui/language`, `ui/themeMode`, `mcp/port` aus C++).
  Seit 2026-07-30 gibt es dort einen **zweiten** Block **`ui/*`** — der hält bewusst nur
  **Ansichtszustand** (Seitenleiste ein-/ausgeklappt, ihre Breite, Statusleiste sichtbar)
  und gehört wie `windows/*` **nicht** in den Dialog. Wer auditiert, liest beide Blöcke und sortiert
  Zustand aus. Jeden Alias von dort gegen
  [qml/prefs/](../qml/prefs/) greppen — was fehlt, ist entweder eine Lücke oder bewusst
  **Laufzeitzustand** (`newSessionType`, `collapsedGroups`; die gehören NICHT in den Dialog).
  Alles unter `windows/*` in [WindowModel.cpp](../src/viewmodels/WindowModel.cpp) ist ebenfalls
  Zustand, keine Einstellung.
  🔑 **Zeilenformat seit Design 1a, Stufe 5:** eine Einstellung = eine `PrefRow` (Titel +
  Beschreibung links, Control rechts) in einer gerahmten `PrefGroup`; ≤ 3 Optionen als
  `SegmentedControl`, Booleans als `AppSwitch`. Alle vier liegen in [qml/Ui/](../qml/Ui/) und
  sind in `CMakeLists.txt` (`QML_FILES`) eingetragen — **eine neue QML-Datei ohne diesen
  Eintrag existiert zur Laufzeit nicht**. Die freistehenden Erklärtexte unter den früheren
  CheckBoxen sind damit weg; **listenartige** Seiten (Hotkeys/Verbindungen/Vault/
  Erweiterungen) bleiben bewusst außen vor.
  🔑 **`SegmentedControl` schreibt `currentIndex` NIE selbst** — es meldet nur
  `activated(index)`, wie `AppComboBox.onActivated`. Ein internes Setzen zerrisse die Bindung
  der Aufrufstelle (`currentIndex: Theme.mode`) beim ersten Klick; danach zeigte der
  Umschalter seinen eigenen Zustand statt den der Einstellung — dieselbe Falle wie bei der
  Abo-Matrix.
  🔑 **`font.pixelSize` ist ein `int`.** Die Anweisung nennt 11,5 px; eine Gleitkommazahl
  scheitert erst zur **Laufzeit** („Invalid property assignment: int expected") und reißt dann
  den GANZEN App-Start mit, weil `PrefsWindow` alle neun Kategorien referenziert. Nach jeder
  QML-Änderung darum einmal starten (`QT_FORCE_STDERR_LOGGING=1`), nicht nur bauen — der Build
  ist dafür blind.
  🔑 **Schrift auf Akzentflächen: `Theme.accentText`** (neu) statt eines weißen Literals — sie
  entscheidet über die **Luminanz des Akzents**, weil ein Schema mit hellem ANSI-Blau sonst
  weiß auf hell zeichnete. Chrome-Farben bleiben damit vollständig schema-abgeleitet.
  🔑 **Rail-Badges dürfen den Kategorienamen nicht verdrängen:** „QTmux Dunkel" ließ in der
  236-px-Rail nur „Erscheinu…" übrig. Das Badge zeigt darum den Schemanamen **ohne den
  eigenen Präfix** („Dunkel") und ist zusätzlich auf 84 px gedeckelt.
- **„MCP-Server aktiv“ ist eine Wahl, kein Zustand (QTMUX-252):** `window/mcpEnabled` (Vorgabe an; `mcpEnabled` in
  `Main.qml`) hält, was der Mensch will, `mcp.listening`, ob der Server hört. Alle Wege (Schalter im Dialog, Menü, Kopf- und
  Statusleiste, Palette) gehen über `setMcpEnabled`/`toggleMcp`; nur dort ändert sich die Wahl, und dort kommt der Hinweis,
  dass sich die Sitzungen nicht verständigen können. Ein belegter Port und das Anhalten beim Übernehmen von Port, Adresse oder
  Netzzugang ändern sie nicht; neu gestartet wird danach, wenn die Wahl „an“ ist. Zurücksetzen schaltet ihn ein
  (`SettingsIo::resetOnlyKeys`), Export, Import und gespeicherte Sicht kennen den Schlüssel nicht. Test `test_settingsfixes`.
- **Löschen fragt (QTMUX-252):** `qml/dialogs/DeleteEntryDialog.qml` für Verbindungsprofil und Geheimnis. Beide Listen kennen
  Einträge nur am Namen, darum schließt JEDE Änderung ihrer Liste die Frage; Enter bricht immer ab.
- **Nichts Selbstangelegtes geht still verloren (QTMUX-253, Test `test_silentloss`):**
  - *Zurücksetzen:* `PrefsWindow.askReset` fragt mit `ResetAskDialog.qml`, wenn `lossesOf` etwas nennt (Profile, eingelesene
    Farbschemata, eigene Kürzel, Vorlage des Rollensatzes), vor „alles“ immer. Auch die Knöpfe auf den Seiten gehen diesen Weg.
    **Wer eine Kategorie um etwas Selbstangelegtes erweitert, ergänzt `lossesOf`.** Ändert sich etwas davon, schließt die Frage.
  - *Import:* Eine Datei ersetzt die Listen der Profile und Farbschemata als Ganzes; `SettingsIo::importLosses` nennt in der
    Vorschau, was danach fehlt.
  - *Namen:* `ConnectionProfileRegistry::storeProfile` und `SecretsVault::addSecret` lehnen einen vergebenen Namen ab; die Dialoge
    sperren „OK“ schon beim Tippen (`AppDialog.okAllowed`). Groß- und Kleinschreibung unterscheidet Namen, Leerzeichen am Rand nicht.
  - *Tresor schreiben:* `QSaveFile`, und bei einem Fehlschlag gilt auch im Speicher wieder der alte Stand (`writeFailed`). 🔴 Bis
    1.14.0 leerte `QFile` mit `Truncate` die Datei vor dem Schreiben, und das Ergebnis prüfte niemand: Auf einer vollen Platte
    war der ganze Tresor verloren und der Vorgang galt als gelungen (nachgestellt mit einer Größengrenze je Prozess).
  - *Ablage der Profile:* `beginWriteArray` lässt Blöcke hinter einer kürzer gewordenen Liste stehen. `persist` räumt darum die
    Gruppe vorher aus, `load` die Reste früherer Fassungen (`storedNames` sagt, was gilt, auch ohne lesbare Zahl). Sonst nahm der Export Rechner und Benutzer gelöschter Profile mit.
- **Zurücksetzen / Export / Import (Design 1a, Stufe 6):** `SettingsIo`
  ([src/viewmodels/SettingsIo.h](../src/viewmodels/SettingsIo.h), Context-Property `SettingsIo`)
  plus die zwei Textknöpfe in der Kopfzeile. Export als JSON mit Kopf
  (`format: "qtmux-settings"`), Import erst als **Vorschau** der zu ändernden Schlüssel.
  🔑 **Zentraler Entwurf: eine ALLOWLIST, und Export und Reset arbeiten auf derselben Menge**
  (`patternsFor(<kategorie>)`, Präfix wenn das Muster auf `/` endet). Die Anweisung sagt „alle
  Schlüssel der Domain außer dem Vault" — dagegen sprechen zwei Dinge: (1) eine Blocklist
  müsste bei **jedem** neuen Schlüssel gepflegt werden, und ein vergessener landet in einer
  Datei, die der Anwender weitergibt; (2) unter `windows/*` und `sessions/*` liegt das
  Fenster-/Pane-Layout samt Session-Liste — ein „alles zurücksetzen" darf die Arbeit des
  Anwenders nicht mitnehmen. Der Vault ist doppelt außen vor: er steht ohnehin nicht in
  QSettings, sondern verschlüsselt in `vault.json`. Wächter dagegen: `tst_settingsio`
  (8 Fälle; Gegentest mit `windows/` in der Allowlist → **4 Fehlschläge**, u. a.
  `resetAllKeepsWindowLayout`).
  🔑 **Ein QML-`Settings`-Alias liest seinen Schlüssel NUR beim Aufbau.** Entfernt oder
  überschreibt `SettingsIo` einen Schlüssel, zeigt die laufende App weiter den alten Wert.
  Deshalb `window.applySettingValue(key)` in [qml/Main.qml](../qml/Main.qml), von
  `SettingsIo.changed` je Schlüssel gerufen; die **Standardwerte stehen dort, wo die Property
  deklariert ist** (nicht doppelt in C++). Drei Schlüssel kennen ihren Standard nur in C++
  (System-Sprache, System-Design, `QTMUX_MCP_PORT`) → `App.reloadLanguage()`, `Theme.reload()`,
  `mcp.reloadPort()`, alle drei **ohne** erneutes Persistieren (sonst schriebe ein Reset den
  Standard sofort wieder in die Einstellungen). `colorSchemes/*`, `hotkeys/*`, `profiles/*`
  halten C++-Registries → dort neues `reload()` (bei den Schemata mit vollständigem Neuaufbau,
  weil `loadPersisted` importierte Schemata nur **anhängt**).
  🔴 **Fehlt EIN Schlüssel, gingen ohne Gegenmittel andere verloren (QTMUX-246).** Trifft QML-`Settings` beim Laden auf
  einen Schlüssel, den es in der Ablage noch nicht gibt, merkt es die Werte ALLER Eigenschaften des Blocks zum Schreiben vor.
  Was im Block weiter unten steht, ist da noch nicht geladen und geht mit seiner Vorgabe in die Ablage. Die laufende Sitzung
  zeigt weiter die richtigen Werte, der Verlust wirkt erst beim nächsten Start. Jede Version mit einem neuen Schlüssel mitten
  im Block löst das aus (gemessen: `window/confirmClose` in 1.14.0 nahm „Agenten wiederherstellen“ und vier weitere mit).
  Darum hat jeder Block ein `Component.onCompleted`, das nach dem Laden ein Änderungssignal auslöst: Dann merkt `Settings`
  alles neu vor, jetzt mit den geladenen Werten. Ein neuer Block braucht dieselbe Zeile. Wächter `test_settingsupgrade`:
  Er liest die Schlüssel aus den Blöcken selbst und lässt jeden einmal fehlen, **ein neuer Schlüssel erreicht den Test von
  selbst**. Für Tests heißt das auch: Ein Probewert nur in der Ablage hält bei diesen Schlüsseln nicht, die nächste Änderung
  irgendeiner Einstellung des Blocks überschreibt ihn mit dem laufenden Wert.
  ⚠️ **Bewusst nicht bekämpft:** Setzt `applySettingValue` eine Property auf ihren Standard,
  merkt QML-`Settings` die Änderung und schreibt den Standardwert zurück — der Wert ist danach
  korrekt der Standard, der Schlüssel kann aber wieder auftauchen. Das zu verhindern hieße, die
  Settings-Bindung zu umgehen.
  🔑 `FileDialog.selectedFile` ist **kein Namensvorschlag**: ein nicht existierender Pfad
  erzeugt „Cannot set … because it doesn't exist". Stattdessen `defaultSuffix` + `currentFolder`.
- **bash: wann ein Befehl beginnt (QTMUX-207).** Versionen ohne diese Korrektur meldeten auch die Befehle aus dem `PROMPT_COMMAND` des
  Anwenders als Start; die wartende Shell galt als beschäftigt. Ab bash 4.4 meldet jetzt `PS0`, also nur eine eingegebene
  Zeile. Davor (macOS: 3.2) vergleicht der DEBUG-Trap mit den einfachen Einträgen in `PROMPT_COMMAND`, als Text; bei
  verwickelten (Verzweigung, Pipeline) bleibt es beim alten Verhalten. 🔑 Im Zweifel wird gemeldet: Einer Shell, die
  fälschlich als wartend gilt, tippt die Warteschlange Text in das laufende Programm. 🔑 Das Ende von `PROMPT_COMMAND` und sein
  Typ (Text oder Liste) gehören dem Anwender, und was dort hinter uns steht, sieht den Code des Befehls (mit `set -e` immer 0): Manche Werkzeuge müssen dort die Letzten sein oder richten sich nach dem Typ.
  🔴 Alle Meldungen gehen ans Terminal (`/dev/tty`), nie auf die Standardausgabe: In `for …; done > datei` und nach `exec > datei`
  ist das die Datei des Anwenders. Ohne diese Korrektur standen dort unsere Steuerzeichen (gemessen
  an 3.2). Ohne steuerndes Terminal (`ssh host bash -i` ohne `-t`) gibt es keine Meldung. Der Trap meldet einmal je
  Prompt.
  Einen Start melden vor 4.4 auch: Einträge mit Verzweigung, Pipeline oder Umleitung, eine mit `bind -x` gebundene Taste, mit
  `set -T` die Vervollständigung mit Tab. Keinen melden vor 4.4: ein getippter Befehl, der wörtlich einem Eintrag gleicht, eine
  getippte Unter-Shell `( … )`, eine Pipeline nur aus zusammengesetzten Gliedern (beide gelten, solange sie laufen, als
  wartend) und jede Shell, in der der Anwender schon einen DEBUG-Trap hat (seiner bleibt). Ab 4.4:
  Überschreibt jemand `PS0`, stellt der nächste Prompt unser Stück wieder voran. Setzt es ein Werkzeug hinter uns bei JEDEM
  Prompt neu, kommt nie ein Start: Die Shell gilt dann auch während eines Befehls als wartend. ⚠️ Kein DEBUG-Trap als Ersatz:
  In einer Funktion gesetzt, verdrängt er ab bash 4.4 den des Anwenders (gemessen an 5.2; 3.2 stellt ihn wieder her und
  täuscht). Vermutlich keinen Start meldet eine im Editor bearbeitete Zeile. `PS0` geht wie der Prompt auf die Fehlerausgabe: Nach `exec 2> datei` steht beides dort. Test `test_bashintegration`.
- **Agent-Awareness:** OSC 133 (Prompt-Marker → Activity-Ring), OSC 9/777 (Notify),
  OSC 9;4 (Progress-Balken), Bell → Attention-Pulse (blau); MCP-Controller-Tab rot.
  🔑 **Reduzierte Bewegung (QTMUX-47):** `App.reduceMotion` (AppController, beim Start
  ermittelt — macOS CoreFoundation `com.apple.universalaccess/reduceMotion`, Windows
  `SPI_GETCLIENTAREAANIMATION`, sonst false; Env-Override `QTMUX_REDUCE_MOTION` für Tests)
  schaltet die drei Sidebar-Puls-Animationen ab (`running: … && !App.reduceMotion`) → Ring
  in Akzentfarbe und Rahmen statisch statt pulsierend.
- **Umfang der Wiederherstellung ist eine WAHL (QTMUX-99):** `window/restoreSessionMode` =
  `qtmux::RestoreMode` — 0 gar nicht · 1 ohne Verlauf · 2 alles (**Vorgabe**, bisheriges
  Verhalten). Regeln Gui-frei in [src/core/RestoreMode.h](../src/core/RestoreMode.h), QML fragt
  ausschließlich über `windows.restoresLayout/restoresHistory/persistsOnQuit` — so wird ein
  defekter Wert an EINER Stelle normalisiert statt an dreien. Erreichbar in Einstellungen →
  **Allgemein** (Abschnitt „Fenster", direkt beim Beenden-Schalter — das eine steuert das
  Ende, das andere den nächsten Start), Datei-Menü, Palette, Suchindex.
  🔑 **Der Kern des Tickets ist NICHT das Nicht-Laden, sondern das Nicht-Speichern.** Bei
  Modus 0 kehrt `persistWindows()` sofort zurück: Sonst schriebe das erste Beenden die eine
  frisch geöffnete Session über den gesamten gespeicherten Stand — ein einmaliges Umstellen
  wäre unwiderruflich. Aus demselben Grund unterbleibt dort auch `pruneHistoryExcept`, sonst
  räumt es die `.ans`-Dumps des eingefrorenen Stands als „verwaist" weg. E2E-belegt: mit
  Wächter ist der gespeicherte Stand nach einem Modus-0-Durchlauf **bitidentisch**
  (gleicher shasum), ohne Wächter bleibt von zwei Windows **eines** übrig und die alten
  Arbeitsverzeichnisse sind weg.
  🔑 **Unbekannte Werte → `Full`, nie `None`** (`restoreModeFromInt`): `None` unterdrückt ja
  zusätzlich das Speichern; ein defekter oder aus einer neueren Version stammender Wert würde
  sonst still den letzten Stand einfrieren und sähe für den Anwender wie Totalverlust aus.
  Tests `tst_windowmodel::restoreModeGatesLayoutHistoryAndPersistence` und
  `unknownRestoreModeFallsBackToFull` (Gegenprobe mit umgedrehter Fallback-Richtung: FAIL).
  🔑 Modus 1 ruft statt `loadHistoryFor` nur `skipHistoryFor`: Liegt für den Bereich schon ein Dump, überschreibt ihn
  dieser Lauf nicht, auch nicht nach dem Umstellen auf „Alles“ im Betrieb (QTMUX-239, `m_historySkipped`). Was der Bereich
  in diesem Lauf zeigt, wird dafür nicht gespeichert; Bereiche ohne Dump werden es. Ein geschlossener Bereich verliert
  seinen Dump beim Beenden wie immer. Test: `test_historykept`.
- **Verlauf nie größer als lesbar (QTMUX-239):** Über `kHistoryDump` (64 MB) lässt `historydump::newestOf` die ältesten
  Zeilen weg; sonst läse der nächste Start die Datei nicht, und das Terminal speicherte keinen Verlauf mehr. Bliebe so
  weniger als die Hälfte des Erlaubten, weil eine Zeile überlang ist, wird sie selbst an einer Zeichengrenze gekürzt.
  Bleibt nach dem Kürzen kein Text, gilt der alte Verlauf weiter.
- **Verlauf ganz oder gar nicht (QTMUX-239):** `saveHistoryFor` schreibt über `QSaveFile`. ⚠️ Ein nur teilweise
  geschriebener Block (Platte voll) steht allein im Rückgabewert von `write`; ohne die Prüfung ersetzte `commit` den alten
  Verlauf durch einen halben. Bleibt nach einem harten Ende eine Zwischendatei liegen
  (macOS, Windows; unter Linux ist sie bis zum Abschluss meist namenlos), räumt `pruneHistoryExcept` sie weg.
- **Ehrlichkeits-Marker in wiederhergestellten Sessions (`Session::markRestored`):** Nach
  einem Neustart sieht eine `Full`-Session **vollständig lebendig** aus — Titel, Verzeichnis,
  kompletter Verlauf — aber der Prozess dahinter ist **immer** tot (am Neustart gemessen,
  2026-08-13: „PROZESS_LEBT_PID …" stand im Verlauf, nichts lief; das Kind stirbt bei
  SIGTERM wie SIGKILL über den PTY-Master). Deshalb schreibt der Restore eine gedimmt-
  kursive Trennzeile „── QTmux: Sitzung wiederhergestellt …" in den Puffer — **nach** dem
  Schnappschuss (mit dessen mtime als Zeitstempel), im Modus „ohne Verlauf" als erste Zeile
  ohne Zeit; in **beiden** Modi, denn die Shell ist in beiden frisch. Läuft über denselben
  pendingHistory-Rückhalte-Mechanismus wie der Verlauf (QTMUX-130) und steht damit immer
  VOR der ersten frischen Backend-Ausgabe.
  ⚠️ **Der Filter ist die halbe Miete:** Der eingespielte Marker wird beim nächsten Beenden
  Teil des Schnappschusses — ohne `stripRestoreMarkers` stünde nach jedem Neustart ein
  Marker mehr da (beim E2E am zweiten Neustart real gemessen: 17:34 und 17:35 nebeneinander);
  ein Marker, der zur Tapete wird, warnt nicht mehr. Die Filter-Signatur „── QTmux: " ist
  sprachunabhängig (DE/EN identisch) und überlebt einen Sprachwechsel zwischen Neustarts.
  Tests: `tst_restorehistory` (`restoredMarkerAppearsAfterHistory`, `…WithoutHistory`,
  `freshSessionHasNoMarker`, `restoredMarkerDoesNotAccumulate`).
- **Ruhezustand verhindern (QTMUX-89):** `SleepInhibitor` ([src/core/SleepInhibitor.h](../src/core/SleepInhibitor.h),
  plattform-gekapselt wie `GlobalHotkey`) — macOS `IOPMAssertionCreateWithName`
  (`PreventUserIdleSystemSleep`, IOKit-Framework), Windows `SetThreadExecutionState`
  (⚠️ **pro Thread**: Setzen und Aufheben aus demselben Thread), **Linux noch Stub**
  (login1/DBus wäre hier nicht lauffähig prüfbar — eine hängende Sperre ist schlimmer als
  keine). Nur **System**schlaf, nie das Display. Schalter `window/preventSleep`,
  **Vorgabe AUS** (Anwender-Vorgabe: ungefragt den Ruhezustand aushebeln ist ein Ärgernis);
  Einstellungen → Allgemein → „Energie" mit Live-Anzeige, ob gerade gesperrt ist, dazu Palette
  und Suchindex. Regel Gui-frei in `shouldPreventSleep` (Test `tst_session::sleepInhibitRule`).
  🔑 **`Activity` allein ist als Auslöser UNBRAUCHBAR** — der Startwert ist `Running`, damit
  der Sidebar-Ring sofort grün ist. Eine Shell **ohne** Shell-Integration meldet nie etwas und
  bliebe für immer „beschäftigt": Der Rechner schliefe nie wieder ein. Deshalb zählt nur, was
  eine Session **selbst gemeldet** hat (`Session::activityReported()`, gesetzt von OSC 133 und
  MCP `set_activity`) — ungemeldet heißt **unbekannt**, nicht „arbeitet". Dieselbe Linie wie
  QTMUX-30/37: QTmux leitet nichts ab. Empirisch aufgefallen: `pmset -g assertions` zeigte die
  Sperre direkt nach dem Start, ohne dass irgendwer arbeitete.
  🔑 **Die erste Meldung ist oft `busy` und ändert den Startwert `Running` gar nicht** →
  `setActivity` feuert kein `activityChanged`, und die Neuberechnung liefe nie an. Deshalb
  `markActivityReported()`, das beim Übergang „ungemeldet → gemeldet" **einmal**
  `activityChanged` auslöst. Symptom vorher: Die Sperre kam erst beim **zweiten** `busy`
  (nach einem Umweg über `waiting`) — sah aus wie ein Wettlauf, war aber ein fehlendes Signal.
  🔑 `Waiting` zählt bewusst **nicht** als Arbeiten: Da wartet der Agent auf einen Menschen,
  und dann darf der Rechner schlafen (Gegenprobe im Test: FAIL, wenn man es mitzählt).
  Abnahme mit `pmset -g assertions` über alle Zustände, inkl. Freigabe beim Beenden.
- **Stillstand erkennen (QTMUX-139):** Eine Agent-Session, die sichtbar **arbeitet**, deren
  Bildschirm aber seit `window/stallMinutes` (Vorgabe **5**, `0` = aus; Prefs „Agenten & MCP ›
  Überwachung") **unverändert** steht, setzt `needsAttention` mit eigenem Text („Agent steht seit
  N min still — evtl. verdeckter Systemdialog?") und löst sich selbst auf, sobald sich der
  Bildschirm wieder bewegt. Anlass 2026-10-07: eine Claude-Session hing **4 h 48 min** in einem
  unsichtbaren TCC-Dialog, Uhr eingefroren, 0 % CPU — QTmux zeigte nur ein altes „question".
  Kern Gui-frei in [src/core/StallDetector.h](../src/core/StallDetector.h) (Zeit injiziert), Test
  `test_stalldetector` (Mutationsprobe: jede der neun Bedingungen einzeln entfernt → rot).
  🔑 **Das Signal ist das EINFRIEREN, nicht die Stille.** Ein lebender Claude Code zählt seine
  Uhr jede Sekunde hoch — **auch während ein Befehl ohne Ausgabe läuft** (gemessen 2026-10-07:
  „Running 1 shell command · 3s…" → „· 9s…", „(3m 7s" → „(3m 13s"). Ein langer stiller Build
  unter einem Agenten löst also **konstruktiv nicht** aus; eine Meldung heißt immer: der Agent
  kommt nicht mehr dazu, seine Oberfläche zu zeichnen. Darum ist die Vorgabe mit 5 min knapp:
  schon eine stehende Minute ist bei einem lebenden Agenten nie normal, die Reserve deckt kurze
  Blockaden ab. Gewöhnliche Shells (ohne `agentId`) werden **nie** bewertet — dort wäre
  Stille tatsächlich legitim und die Meldung bloßes Rauschen.
  🔑 **Merkmal „arbeitet" je Agent in der Registry** (`AgentInfo::workingMarkers`, leer = keine
  Erkennung — Registry-Linie „nie raten"): wörtliche Teilzeichenkette in den **untersten drei
  nicht-leeren** Bildschirmzeilen. Claude Code: `esc to interrupt` (am lebenden Objekt: arbeitend
  steht es in der Fußzeile `⏵⏵ auto mode on (shift+tab to cycle) · esc to interrupt · …`, am
  wartenden Prompt fehlt es — dort steht `✻ Cooked for 55s · done …`). Nur unten, weil weiter
  oben dieselbe Zeile auch nach dem Beenden des Agenten noch im Bild stehen kann (Ctrl+Z,
  darunter ein Shell-Prompt). Codex u. a. bleiben leer, bis jemand ihren Bildschirm am
  laufenden Agenten abgelesen hat. Der wartende Prompt ist **kein** Stillstand — das deckt das
  bestehende `question`/`done`-Ereignis ab.
  - **Abtastung** im `SessionModel`-Takt von 5 s (`kStallTickMs`), Timer läuft nur bei
    eingeschalteter Erkennung. Billig: Der Bildschirm kann sich nur durch Backend-Ausgabe
    ändern — kam seit der letzten Abtastung nichts (Zähler `m_outputSeq`), werden Fingerabdruck
    und Merkmal wiederverwendet; ein stehender Agent kostet also keinen Bildschirm-Durchlauf.
    Uhr ist monoton (`QElapsedTimer`); eine Lücke über drei Takte (Ruhezustand, hängende
    Event-Loop) setzt die Beobachtung neu an, statt nach dem Aufwachen „seit 2 h" zu melden.
  - **Auch die fokussierte Session wird markiert** (anders als Bell/`question`): Fokus in QTmux
    sagt nichts darüber, ob ein Mensch hinsieht — im Anlassfall arbeitete der Owner per Remote
    Desktop. Fokussieren quittiert wie gewohnt (`setActive` löscht `needsAttention`), der
    Stillstand selbst bleibt in `stalled`/`stallNote` sichtbar.
  - **Selbstauflösung nimmt nur die EIGENE Markierung zurück** (`m_attentionFromStall`): Kommt
    während des Stillstands ein echter Grund hinzu (Rückfrage, Bell), bleibt `needsAttention`
    stehen.
  - **Sichtbar:** Pane-Rand pulsiert + Dock-Hüpfen (bestehende `needsAttention`-Mechanik),
    Statusleiste „· N steht still", Flyout-Zustandstext = `stallNote`, MCP `list_sessions`
    `stalled` (immer) + `stalledForMs`/`stallNote` (nur bei Stillstand). Bewusst **kein**
    `post_event`: Ein Ereignis unter der Session-ID gäbe vor, der Agent selbst habe gemeldet,
    und überschriebe dessen `lastAgentEvent*`.
  - Abnahme am laufenden Objekt (Zweitinstanz, Schwelle 1 min, 2026-10-07): Attrappen namens
    `claude` per `send_keys` gestartet (so erkennt QTmux den Agenten wie echt) — eingefrorene
    Uhr → nach ~70 s `stalled`/`needsAttention`, Uhr läuft wieder → binnen eines Takts
    aufgelöst; „Prompt wartet" und „Uhr tickt" 15/15 Abtastungen ohne Meldung.
- **AgentRegistry: Aliase, Kommandonamen, Unterkommando-Vorlagen (QTMUX-88):** Die Liste der
  bekannten CLIs ist **einziger Pflegeort** (nirgends im QML oder README gedoppelt — geprüft).
  `AgentInfo` hat neben `command` jetzt `aliases`, und `AgentInfo::matches()` ist die EINE Stelle,
  die Namen vergleicht (`detect` ruft nur noch sie). Einträge stehen als **designierte
  Initialisierer** (C++20) da — ein neues Feld verschiebt damit keine Werte mehr lautlos.
  🔑 **Der Fehler, um den es ging:** eingetragen war `cursor` — das ist der **Editor**-Starter (wie
  `code` bei VS Code). Der Agent hieß `cursor-agent` und wird laut Dokumentation inzwischen als
  `agent` installiert; beide sind eingetragen, `cursor` **keiner** von beiden (Test hält das
  ausdrücklich fest). Wirkung vorher: `cursor .` machte eine Editor-Session zur „Cursor"-Agenten-
  Session, und der echte Agent wurde nie erkannt.
  ⚠️ Der Alias **`agent` ist generisch** — ein eigenes Skript dieses Namens erbt das Cursor-Etikett;
  bewusst in Kauf genommen, Begründung am Eintrag.
  🔑 **Codex fortsetzt über ein UNTERKOMMANDO** (`codex resume [--last] [SESSION_ID]`, am `--help`
  belegt 2026-07-31) — damit kann Codex als **zweiter** Agent alle drei Modi aus QTMUX-98, inkl.
  Picker. Dafür hat `resumeCommand` einen Wächter: Trägt die Zeile schon ein eigenes Unterkommando,
  darf eine Unterkommando-Vorlage nicht davor rutschen (aus `codex exec "…"` würde sonst
  `codex resume --last exec "…"`). Die Prüfung hängt an der **Form der Vorlage** (erstes Zeichen
  kein `-`), nicht am Agenten — gilt also für jeden künftigen Eintrag dieser Art.
  Jetzt **22 Einträge** (Vorlagen bei allen Nachträgen leer, weil die CLIs hier nicht installiert
  sind — ein ungeprüftes Flag sieht wie ein QTmux-Fehler aus).
  🔑 **Ein Paketname ist kein Kommandoname — die teuerste Lektion der zweiten Runde.** Aus der
  Ticket-Recherche kamen `gemini-cli`/`qwen-code`/`iflow-cli` (npm- bzw. Homebrew-**Paket**namen,
  als Kommando nirgends existent) und drei falsche Kommandonamen: `augment` → **`auggie`**,
  `kiro` → **`kiro-cli`** (Kiro ist die IDE — derselbe Fall wie cursor/cursor-agent),
  `kimi-code-cli` → **`kimi`**. **Prüfweg für jeden künftigen Eintrag:**
  `curl -s https://registry.npmjs.org/<paket>/latest | python3 -c "…d['bin']"` — er nennt das
  tatsächlich installierte Kommando und schlägt damit jede Doku-Seite.
  Wächter: `registryNamesAreUniqueAndDetectable` und `packageNamesAreNotCommandNames` (hält die
  Paketnamen und die bewussten Ausschlüsse `air`/`warp`/`cline` als **nicht** erkennbar fest).
  🔑 Bei einer Namenskorrektur ist die **Positivkontrolle Pflicht** — sonst „behebt" man den
  Fehler auch dadurch, dass gar nichts mehr erkannt wird (per Stub-Agent unter absolutem Pfad
  belegt: `kiro-cli` → „Kiro", `kiro`/`augment` → agentId leer).
- **Agenten überleben den Neustart (QTMUX-85):** Ein Agent läuft **nicht** als `program` —
  er wird in eine Shell **getippt** und in `Session::observeInput` über
  `AgentRegistry::detect` erkannt. Deshalb speichert die Session die erkannte Zeile in
  `m_agentCommand` (vor dem `m_inputLine.clear()`, dort ging sie bisher verloren);
  `sessionConfig()` legt sie als `agentCommand`/`agentId` ins Blatt-`cfg`. Beim Restore baut
  `_createSessionFromCfg` daraus ein **Login-Script** (QTMUX-23) — nicht `program`: Letzteres
  wird direkt exec't und bei argumentloser Angabe als Login-Shell markiert (`argv0 = "-claude"`),
  der Agent liefe ohne Shell-Umgebung und sein `exit` schlösse das Pane.
  Schalter `window/restoreAgents`, **Vorgabe AUS**.
  - **Mitgeführte Eingabezeile** (`core/TypedLine`): Durch sie geht alles, was getippt wird, darum hält
    sie so wenig wie möglich. Höchstens 8192 Zeichen; eine längere Zeile gilt nicht mehr als Agentenstart
    (abgeschnitten wäre sie beim Wiederherstellen eine andere), bis zum nächsten Enter auch dann nicht,
    wenn sie wieder kürzer wird. Solange das Terminal Eingaben verbirgt, wird nichts mitgeführt. Der
    eigene Puffer der Zeile wird überschrieben, wenn sie wegfällt; Kopien auf dem Weg ins Terminal
    (Schreibpuffer des PTY, Erkennung) nicht. „Verborgen“ erkennt
    `Pty::hidesInput` am Zustand des Terminals: zeilenweises Lesen ohne Echo, wie bei sudo, ssh und
    `read -s`. Kein Echo allein genügt nicht, das hat auch jede Shell am Prompt. ⚠️ Nicht erkannt:
    unter Windows (ConPTY gibt den Modus nicht heraus), Abfragen auf einem anderen Rechner (sudo in einer
    SSH-Sitzung), serielle Verbindungen und Plugins (kein PTY, also keine Prüfung) und Programme, die
    ihre Abfrage selbst zeichnen (pinentry; vermutlich auch sudo mit Sternchen je Zeichen, nicht
    gemessen). Gemessen sind sudo in der Vorgabe, `getpass` von Python, `stty -echo` und `read -s`. Dort bleibt die Zeile bis zum Enter im Speicher, gespeichert oder über MCP
    gezeigt wird sie nie. Test: `test_typedline`.
- ✅ **REAKTIVIERT seit 2026-08-13 (Owner-Entscheid Stufe 2b, QTMUX-132)** — nach der
  Abschaltung vom 2026-08-07 (`6788a82`, „arbeitete nicht zuverlässig"). 🔑 **Die
  Ursachen-Rekonstruktion in Stufe 2 ergab:** Die konkrete damalige Ursache ist nirgends
  verschriftlicht; die drei unten dokumentierten Fallen waren es nachweislich NICHT (alle
  mit `1fc4f4d` am 2026-07-28 gefixt, zehn Tage vor der Abschaltung, Umsetzung damit
  E2E-verifiziert). Die Mechanik ist heute nachweislich intakt (Stub bekam exakt
  `--resume <ref>`; echtes claude lädt Wochen alte IDs). Die plausibelste Ursache war
  eine **still reißende Kennungs-Kette** (leere/veraltete Ref → kommentarlos frischer
  Start bzw. „No conversation found"): `set_agent_session` ist Holschuld des Agenten,
  nimmt `sessionId` (nicht `id`!) und muss nach `/clear`/`/resume` erneut gemeldet werden.
  **Konsequenz der Reaktivierung — die Stille ist verboten:** Der Ehrlichkeits-Marker
  schreibt eine zweite Zeile „── QTmux: Agent — Fortsetzung der letzten Unterhaltung
  angefordert ──" bzw. „… startet ohne bisherige Unterhaltung ──" (Signatur bewusst
  filtergleich, `stripRestoreMarkers` räumt auch sie). „Angefordert", nicht „fortgesetzt":
  ob der Agent fündig wird, zeigt seine Ausgabe direkt darunter — E2E-belegt steht bei
  leerem Verzeichnis „No conversation found to continue" unmittelbar unter der Note.
  Vorgabe war von da an Modus 1 (`--continue`); seit QTMUX-166 ist sie Modus 3, und ein
  gespeicherter Modus 1 wird einmal umgestellt (Absatz „Wie ein Agent zurückkommt“ unten).
  Jeder andere gespeicherte Wert gewinnt weiter, auch eine gespeicherte 0.
  ⚠️ **Modus-1-Randbedingung, E2E real erwischt:** „Jüngste im Verzeichnis" greift sich
  auch die Konversation eines GERADE AKTIVEN fremden Claude im selben Ordner (die
  Messinstanz lud die laufende Unterhaltung der bauenden Session — zwei Instanzen auf
  einer Konversation). Im Update-Szenario (alle Worker beendet, dann Neustart) ist die
  jüngste die richtige; parallel arbeitende Zweit-Clauden im selben Verzeichnis sind mit
  Modus 1 tabu → dann Modus 3.
- **Unterhaltung fortsetzen ist eine WAHL, kein Schalter (QTMUX-98):** `window/resumeAgentMode`
  = `qtmux::ResumeMode` — 0 gar nicht · 1 **jüngste** im Verzeichnis · 2 **Auswahl**
  beim Start · 3 die vom Agenten **gemeldete** Sitzung (Vorgabe seit QTMUX-166). Je Modus eine Argument-Vorlage in
  `AgentInfo` (`resumeLastArgs`/`resumePickArgs`/`resumeIdArgs`, Letztere mit Platzhalter
  `{id}`); leer = der Agent kann das nicht → er startet frisch, es wird **nie** auf einen
  anderen Weg ausgewichen. Am `--help` verifiziert (2026-07-29): `--continue` für claude/agy/
  opencode/hermes, per ID `--resume {id}` (claude, hermes), `--conversation {id}` (agy),
  `--session {id}` (opencode); **einen Picker hat nur Claude Code** (`--resume` ohne Wert).
  🔑 **Warum eine Wahl:** `--continue` heißt wörtlich „jüngste Unterhaltung **im Verzeichnis**".
  Wer einen Agenten je Verzeichnis fährt, ist damit exakt bedient; wer mehrere im selben Ordner
  laufen lässt (hier der Normalfall — etwa 5 Panes in einem Ordner, 3 in einem anderen), bekäme in **allen**
  dieselbe. E2E-belegt: Modus 1 → beide Panes `--continue`; Modus 3 → `--session
  unterhaltung-EINS` bzw. `-ZWEI`.
  🔑 **Die ID kann QTmux nicht selbst ermitteln — vier Wege gemessen, alle tot:** MCP-Server
  ruft keinen Client (und ein beschäftigter Agent pollt nicht, QTMUX-37); in die PTY tippen
  landet im Eingabefeld der TUI und die Antwort wäre Scraping (gegen QTMUX-30); `lsof` findet
  nichts, weil Claude Code die `.jsonl` nicht offen hält; `ps eww` zeigt nur die **Start**-
  Umgebung, `CLAUDE_CODE_SESSION_ID` wird erst zur Laufzeit gesetzt (nur an Kindprozesse
  vererbt). Deshalb **meldet der Agent** per MCP `set_agent_session` — und muss das nach
  `/resume`/`/clear` **erneut** tun, weil sich die Kennung dabei ändert.
  🔑 **Drei Fallen, jede einzeln erlebt:** (1) Die Startzeile MUSS als `loginScript`-Argument
  von `create*Session` mitgehen — **vor** dem Start. Nachträglich gesetzt kann der Prompt
  schon durch sein, und `armLoginScript` wird erst beim **nächsten** Output scharf; eine
  wartende Shell liefert keinen mehr, der Agent startete nie. (2) `runLoginScript` schreibt
  **direkt ans Backend** und läuft an `observeInput` vorbei → Kennung und Titel muss
  `Session::setRestoredAgent` selbst setzen, sonst steht in der Sidebar weiter „zsh".
  (3) `sessionConfig()` braucht den **Rückfall** auf den vorgemerkten `cfg`-Wert
  (`seedAgentConfig`): Ein einziger Start mit **abgeschaltetem** Schalter schrieb sonst den
  leeren Laufzeitwert zurück und **löschte** den gespeicherten Befehl — ein späteres
  Einschalten fand nichts mehr vor. `resumeCommand` setzt die Argumente **hinter dem
  Kommando-Token** ein (nicht am Ende, sonst bräche eine Subkommando-Form) und ist
  idempotent, sonst sammelt sich `--continue --continue …` über Neustarts an.
  Tests: `tst_agent` (Einfügen/Idempotenz/unbekannt), `tst_session`
  (`agentCommandLineIsRemembered`, `restoredAgentSetsIdentityAndRunsCommand`).
- **Exakte Wiederherstellung, erste Tranche (QTMUX-166):** behebt, was die Messrunde vom
  2026-12-19 fand ([Messbericht](design/rollen-hierarchie/messrunde-wiederherstellung.md),
  dort auch die Nachmessungen). Die Bausteine:
  - **Die aufbewahrte Zeile sagt, WIE der Agent startet, nicht WELCHE Unterhaltung.**
    `AgentRegistry::cleanStartLine` nimmt heraus, was nur eine Unterhaltung auswählt
    (`AgentInfo::sessionFlags`, `sessionValueFlags` samt Wert); `sessionRefInLine` liest eine
    Kennung aus der Zeile (`sessionIdFlags`). Der Wert geht auch in Anführungszeichen, mit `=` und verklebt
    (`-r<Kennung>`) mit seinem Schalter (QTMUX-224); vorher blieb er als Prompttext stehen. Bereinigen, Einsetzen,
    `conversationInLine` und `withoutLeftOverRef` lesen dieselbe Zerlegung (`AgentArgs`); sie allein sagt, wo die
    Schalter des Agenten enden: bei `--`, `|`, `;`, `&` und Zeilenumbruch. Eine Umleitung (`2>&1`, `> datei`) beendet
    das Kommando nicht und ist nie ein Wert. Ein maskierter Operator (`a\&b`) und ein eingesetztes Kommando
    (`$(git diff | head)`) gehören zu ihrem Wort. Grenze: Ein Windows-Pfad auf `\` mit einem einzelnen Operator ohne
    Leerzeichen dahinter (`C:\x\| more`) wird wie in einer Unix-Shell gelesen, das Kommando endet dort also nicht.
    Zwei seltene Grenzen mehr: Ein maskiertes `` \` `` oder `\$(` in doppelten Anführungszeichen gilt als Beginn eines eingesetzten
    Kommandos; das wirkt nur, wenn dessen Ende erst in einem späteren Wort steht (``claude "a\`b" --resume <Kennung> "c\`d"``), dann bleibt die
    alte Auswahl stehen. Und `${X:-a|b}` ohne Anführungszeichen endet am `|`; eine Auswahl dahinter bleibt stehen. Ein Prompttext bleibt Zeichen für Zeichen, ebenso alles hinter dem Ende.
    Trägt eine gespeicherte Zeile den Rest schon (`claude "<Kennung>"`), nimmt `withoutLeftOverRef` ihn beim
    Wiederherstellen heraus, nur bei genau der Kennung derselben Sitzung. `resumeCommand` bereinigt zuerst und fügt dann die
    Vorlage des Modus ein. Vorher traf ein getipptes `--continue` auf die Vorlage `--resume
    <id>`, und eine vorgegebene `--session-id` ließ den Neustart scheitern. Leere Listen = die
    Zeile bleibt, wie sie ist (alle Agenten außer Claude Code, mangels Messung).
  - **QTmux gibt die Kennung selbst vor.** Im Modus „gemeldete Sitzung“ ohne bekannte Kennung
    startet ein Agent mit `AgentInfo::startIdArgs` (Claude Code: `--session-id {id}`) frisch,
    und die Kennung steht ab da im Pane-Eintrag; beim nächsten Start heißt es `--resume <id>`.
    Ohne Vorlage startet der Agent frisch ohne Kennung, wie bisher. In den Modi 0, 1 und 2
    gilt nach dem Start keine Kennung als bekannt (vorher blieb die alte stehen).
  - **Erkannt wird ein Agent nur dort, wo ein Prompt der Shell steht**, und sein Ende wird
    gesehen. Regeln Gui-frei in `src/core/AgentPresence.{h,cpp}`, Messwert ist die
    Vordergrund-Prozessgruppe des PTY (`Pty::foregroundProcessGroup`, `tcgetpgrp`): Hält die
    Shell das Terminal, zählt eine getippte Agentenzeile als Start; hält es der vermerkte
    Agent, ist dieselbe Zeile ein Prompttext an ihn. Ist die Shell zurück und die Gruppe des
    Agenten fort, vergisst die Sitzung ihn (Kennung, Zeile, Titel; Signal `agentEnded`),
    geprüft im 1,5-s-Takt des Modells. Strg-Z zählt nicht als Ende. Ein Agent, der nie hochkam
    („command not found“), gilt nach `kAgentStartGraceMs` als nicht gestartet.
    🔑 Ob der Agent läuft, sagt die **Gruppe**, nicht der Name: maßgeblich ist, wer das Terminal
    hielt, als die Startzeile kam. Ein Agent hinter einem Shell-Skript heißt selbst `sh`. Der
    Name dient nur dazu, ohne vermerkten Agenten eine verschachtelte Shell zu erkennen.
    ⚠️ **Grenzen, bewusst:** Hinter einem fremden Programm (`ssh` oder `tmux` in einer lokalen
    Shell) ist nichts messbar, dort bleibt das frühere Verhalten samt seiner Schwächen. Unter
    Windows kennt ConPTY keine Vordergrund-Gruppe; dort entscheiden die Marken der
    Shell-Integration (OSC 133: Beginn und Ende des Kommandos), ohne sie das Vollbild, sonst
    gilt die Zeile wie früher. `cd …; claude` und `exec claude` werden weiter nicht erkannt
    (erstes Wort).
  - **Starts über `program` und Startskript sind Agenten.** `Session::setProgramAgent` (aus
    `createShellSession`) und `runLoginScript` vermerken sie; so startet ein steuernder Agent
    seine Worker über MCP. Ein Programm-Agent wird beim Wiederherstellen über die Programmzeile
    fortgesetzt, aufbewahrt bleibt sie ohne diese Argumente (`setStoredProgram`).
  - **Der Agent meldet seine Kennung selbst, über einen Hook.** `shell-integration/
    qtmux-agent-session.sh` liest als SessionStart-Hook von Claude Code `session_id` und
    `model` von der Standardeingabe und ruft `set_agent_session`. Damit stimmt die Kennung auch
    nach `/clear` (neue Kennung, gemessen) und schon vor dem ersten Neustart; die Vorgabe durch
    QTmux oben ist der Weg ohne Hook. `set_agent_session` nimmt dazu `model` an (nur Auskunft,
    `Session::agentModel`, im Pane-Eintrag als `agentModel`); `list_sessions` nennt beides.
    🔑 **Das Modell kann alt sein, und die Auskunft sagt es** (QTMUX-214): `agentModelSource`
    (`core/AgentModelSource.h`) nennt die Herkunft, nur `switched` ist ein gemeldeter Wechsel. Eine
    Meldung ohne Modell lässt den Wert stehen und stuft ihn auf `earlier` herab. Gespeichert wird die
    Herkunft nicht: Nach einem Neustart gilt `restored`. Für Claude Code folgt dasselbe Skript als
    PostModelSwitch-Hook dem Wechsel (`to_model`); der SessionStart-Hook allein sieht ihn nicht, und
    seine Eingabe trägt nicht immer ein Modell (an 2.1.358 mit `-p` fehlte es). Der Stop-Hook nennt es
    auch, je Zug und zusammen mit dem Antworttext; darum nicht er.
    🔑 **Eine Kennung ist eine Eingabe von außen, die in einer Startzeile landet.**
    `AgentRegistry::isSafeSessionRef` lässt nur Buchstaben, Ziffern und `. _ : -` zu (128
    Zeichen); geprüft wird an vier Stellen: im Skript, in `set_agent_session`, beim Lesen aus
    einer getippten Zeile und beim Einsetzen in die Startzeile (dort heißt „unsicher“ frisch
    starten, auch für einen älteren gespeicherten Stand).
    ⚠️ Der Hook steht nicht von selbst in den Einstellungen des Anwenders; QTmux trägt ihn
    (noch) nicht ein. Die Quelle (`startup`, `resume`, `clear`, `compact`) wird nicht
    übertragen: Die geänderte Kennung ist die Auskunft.
  - **Wie ein Agent zurückkommt, entscheidet eine Stelle:** `AgentRegistry::restorePlan`
    liefert aus aufbewahrter Zeile, Modus und Kennung die abzusetzende Zeile, die Kennung, die
    danach am Pane gilt, und die Zeile eines einzigen frischen Versuchs. `Main.qml` fragt nur
    noch (`sessions.agentRestorePlan`). Im Modus 3 heißt das: bekannte Kennung → gezielt
    fortsetzen; keine Kennung → frisch mit vorgegebener Kennung, sonst frisch ohne.
    **Vorgabe ist Modus 3.** Ein gespeicherter Modus 1 wird beim ersten Start einmal auf 3
    gestellt (`migratedResumeMode`, Merker `window/resumeModeMigrated`); wer danach wieder 1
    wählt, behält sie. Weil nach der Umstellung noch keine Kennung bekannt ist, gilt für die
    erste Wiederherstellung mit Agenten eine **Übergangsregel** (`window/resumeTransition`):
    Steht ein Agent allein in seinem Verzeichnis, bekommt er noch einmal die jüngste
    Unterhaltung dort; stehen dort mehrere, startet jeder frisch mit eigener Kennung, denn
    sonst bekämen alle dasselbe Gespräch (gemessen, C6). „Allein“ zählt die Agenten, die
    gerade zurückkommen, je Sitzungsart, Rechner, Verzeichnis und Agent (`_agentDirKey`).
  - **Umstieg mit laufenden Agenten:** `shell-integration/qtmux-migrate-sessions.sh` meldet die
    Kennungen VOR dem Update an die alte Fassung nach, dann greift die Übergangsregel nicht.
    Die alte Fassung hat `set_agent_session` schon, nimmt dort ein `sessionId`-Argument an und
    speichert die Kennung beim sauberen Beenden mit. Zuordnung: Claude Code führt je Prozess
    `sessions/<pid>.json` (`sessionId`, `procStart`; undokumentiert, belegt an 2.1.339 und
    2.1.353), der Prozess trägt `QTMUX_SESSION_ID` in der Umgebung. Riegel: Startzeit des
    Prozesses gegen `procStart` (liegengebliebene Datei, Prozessnummer neu vergeben), zwei
    Kennungen in einer Sitzung melden nichts, gegen eine Fassung mit `restoreOutcome` tut es
    nichts (dort zählte aus einer QTmux-Sitzung heraus die aufrufende Sitzung). Gemessen Ende
    zu Ende: 1.11.0 mit Modus 1 und zwei Agenten in einem Ordner → melden → sauber beenden →
    neue Fassung startet jeden mit `--resume <eigene Kennung>`. ⚠️ macOS gibt die Umgebung
    seiner Systemprogramme (`/bin/sh`, `/bin/sleep`) über `ps` nicht heraus: eine Attrappe als
    Shell-Skript ist für das Skript unsichtbar, der Test nimmt darum `idle_agent_helper`.
    **Windows:** `shell-integration/qtmux-migrate-sessions.ps1`, gleiche Ausgabe, gleiche
    Exit-Codes, Schalter auch als `-Apply`/`-Out`/`-Port`/`-Force`. `procStart` ist dort die
    Erzeugungszeit als FILETIME (dezimal; gegen `Process.StartTime.ToFileTimeUtc()`). Die
    Umgebung eines fremden Prozesses liest das Skript per eingebettetem C# aus dessen PEB
    (`NtQueryInformationProcess` + `ReadProcessMemory`, x64-Offsets 0x20/0x80, seitenweise bis
    `\0\0`), wie `Pty::currentWorkingDirectory()`; nur 64-Bit-PowerShell, sonst Exit 3. Die Datei
    ist UTF-8 **mit** BOM (PS 5.1 läse sie sonst als ANSI). Derselbe Testfall in `tst_mcphttp`
    prüft unter Windows die `.ps1` (Startzeit unabhängig über `GetProcessTimes`).
    ⚠️ **Hintergrund-Agenten** (`"kind":"bg"` in `sessions/<pid>.json`, Kindprozesse von
    `claude`, erben `QTMUX_SESSION_ID`) zählen in beiden Fassungen nicht, sonst wird die Sitzung
    ihres Hauptagenten MEHRDEUTIG; ohne `kind` (ältere Claude-Code-Fassungen) zählt der Prozess
    wie bisher. Gefunden am 2026-12-21 am echten Umstieg unter Windows (Claude Code 2.1.353).
    Leitfaden für Anwender: [umstieg-exakte-wiederherstellung.md](umstieg-exakte-wiederherstellung.md).
  - **Scheitert das Fortsetzen, startet der Agent einmal frisch.** Gemessen an Claude Code
    2.1.353 (C10, C11): `--resume` mit einer Kennung ohne Gespräch endet sofort, und unter
    einer vorgegebenen Kennung entsteht erst mit der ersten Anfrage ein Gespräch. Die Sitzung
    kam dann als nackte Shell zurück. Jetzt hinterlegt der Plan die frische Zeile
    (`Session::setResumeFallback`; dieselbe Kennung wieder, wo der Agent sie annimmt). Endet
    der Agent innerhalb von `kResumeFailWindowMs`, ohne dass jemand etwas eingegeben hat
    (`mayRetryFresh`), setzt `Session::agentGone` sie ab: Signal `agentResumeFailed`,
    `agentRestoreNote()` = 3. Einen zweiten Versuch gibt es nicht; wer den Agenten selbst
    beendet, bekommt ihn nicht zurück. Im Modus „Auswahl beim Start“ ist kein Versuch
    hinterlegt.
    ⚠️ Ist der Agent das **Programm** der Sitzung, endet mit ihm das Backend und der Pane
    verschwände ganz (so gemessen). Dort fragt `PtyBackend` vor dem Schließen nach einem
    Ersatzprogramm (`setRespawn`, `Session::takeProgramRetry`) und startet es in einem
    frischen Pty; die Sitzung sieht kein Ende. Nie nach `terminate()`, nie beim Beenden der
    Anwendung, nie beim Abbau des Backends.
  🔑 `sessionConfig()` unterscheidet jetzt „die Sitzung weiß es“ (`agentStateKnown`: erkannt,
  wiederhergestellt oder beendet, dann gilt ihr Stand, auch der leere) von „nur vorgemerkt“
  (Rückfall aus Falle 3 oben, unverändert für den abgeschalteten Schalter).
  Tests: `tst_agentstartline`, `tst_agentpresence` (Regeln, echte `/bin/sh`, Modell); die
  Gegenproben je Stelle stehen im Messbericht.
- **Dauerhafte Sitzungskennung (QTMUX-166):** `Session::id()` ist ein Zähler der laufenden
  Anwendung, nach jedem Neustart neu vergeben. Daneben trägt jede Sitzung `Session::uid()`,
  eine UUID, die `sessionConfig()` als `sessionUid` in den Pane-Eintrag schreibt und die beim
  Wiederherstellen zurückkommt. Sie steht als `QTMUX_SESSION_UID` in der Umgebung der Shell
  und als `uid` in MCP `list_sessions`. Wer eine Sitzung über einen Neustart hinweg meint
  (später Rollen und Aufträge), nimmt sie; die Werkzeuge adressieren weiter über `id`.
  🔑 Die Kennung muss **vor** dem Anlegen feststehen, weil sie in die Umgebung geht: Die
  Wiederherstellung meldet sie mit `SessionModel::setNextSessionUid` an, die nächste
  create-Methode verbraucht sie (`newSession`), und `_createSessionFromCfg` leert sie danach
  in jedem Fall — sonst erbte nach einem gescheiterten Anlegen eine fremde Sitzung die
  Kennung. Angenommen wird nur die eigene Schreibweise (`Session::isValidUid`: 36 Zeichen,
  klein, ohne Klammern); eine Kennung, die schon eine laufende Sitzung trägt (doppelter
  Eintrag, Duplikat eines Panes), bekommt die neue nicht. Ein Stand ohne `sessionUid` (aus
  einer älteren Version) ergibt beim ersten Start neue Kennungen, die ab dann bleiben.
  Tests in `tst_sessiongroups` (`uid…`, `storedUid…`), acht Gegenproben im Messbericht.
- **Laufend speichern (QTMUX-166):** Bis dahin schrieb nur das saubere Beenden den Stand;
  nach einem Absturz oder Stromausfall kam der vom letzten Beenden zurück. Jetzt schreibt
  `autosaveWindows()` in `qml/Main.qml` ihn 2 s nach einer Änderung an Windows, Panes oder
  Sitzungen und sonst alle 30 s — aber nur, wenn er sich geändert hat
  (`WindowModel::writeWindowsIfChanged`, Abdruck des zuletzt Geschriebenen).
  🔑 **Nie einen halben Stand über einen ganzen:** `persistsContinuously` (RestoreMode.h)
  sperrt während des Starts (die Wiederherstellung läuft noch), nach dem Beenden, ohne
  Window und im Modus „gar nicht wiederherstellen“.
  ⚠️ Geschrieben wird die **Struktur**, nicht der Verlauf: Die Dumps je Pane schreibt weiter
  nur das Beenden. Nach einem Absturz kommen Windows, Panes, Verzeichnisse und Agenten auf
  dem Stand von höchstens 30 s davor zurück, der Verlauf auf dem des letzten Beendens.
  ⚠️ Das aktive Window liest der Takt frisch aus `layout`, ohne `syncActiveTree()` — das
  zählte `windowsRevision` hoch und ließe alle Kacheln im Takt neu rechnen.
  **Versionsfeld und Sicherung:** `windows/schema` (`WindowModel::kWindowsSchema` = 2; ohne
  Feld = 1, der Stand bis 1.11.x, bleibt lesbar). Überschreibt QTmux zum ersten Mal einen
  Stand anderer Fassung, legt es ihn vorher als `restore-backup-schema<n>.json` im
  Datenordner des Profils ab (neben `history/`); eine vorhandene Sicherung bleibt stehen.
  Eine ältere Version liest den neuen Stand weiter (sie kennt das Feld nicht und ignoriert
  die Zusätze im Pane-Eintrag). Tests in `tst_windowmodel`, siebzehn Gegenproben und die
  Probe mit hartem Ende im Messbericht.
- **Wiederherstellungsbericht, der Kern (QTMUX-166):** [RestoreReport.h](../src/core/RestoreReport.h)
  beantwortet zwei Fragen mit derselben Antwortmenge (`RestoreOutcome`): die **Vorhersage**
  für eine laufende Sitzung (`predictRestore`: käme der Agent mit genau seinem Gespräch
  zurück?) und das **Ergebnis** beim Start (`restoreOutcome`). Beide leiten sich aus
  `AgentRegistry::restorePlan` ab — eine zweite Stelle, die rät, sagte etwas anderes voraus,
  als der Start dann tut (Test `predictionMatchesWhatTheNextStartDoes`).
  Als exakt gilt nur das Belegte: mit der bekannten Kennung fortgesetzt. Gezählt werden
  Agenten, nicht Sitzungen ohne Agent und nicht die, bei denen das Fortsetzen abgeschaltet
  ist. Die Hinweiszeile erscheint nur bei einer **Überraschung** (`isSurprise`): Es kam
  anders, als vor dem Beenden angezeigt war. Dafür schreibt das Speichern die Vorhersage als
  `restorePredicted` in den Pane-Eintrag; fehlt sie (Stand einer älteren Version), war nichts
  angezeigt, und jede Abweichung zählt.
  Das Ergebnis steht an der Sitzung (`Session::restoreOutcome`): Es wird „Fortsetzen
  gescheitert“, wenn der eine frische Versuch greift, und verschwindet, sobald der Agent
  endet oder neu gestartet wird. `SessionModel::restoreReport` liefert Zahlen, Einträge und
  `affected` (nicht exakt zurück UND auch jetzt nicht exakt wiederherstellbar: die Größe für
  das Kennzeichen an der Kachel, das mit der Hierarchie kommt); MCP `list_sessions` nennt je
  Sitzung `restoreOutcome`.
- **Wiederherstellungsbericht, die Oberfläche (QTMUX-166):** [RestoreNotice.qml](../qml/Ui/RestoreNotice.qml)
  ist die Hinweiszeile über der Terminalfläche (36 px, kein Fenster, kein Fokuswechsel) mit
  der Liste hinter „Welche?“; sie zeichnet und textet nur, Zahlen und Einträge kommen aus
  `restoreReport`. Drei Anzeigen, drei Bedingungen: Die **Hinweiszeile** erscheint nur bei
  einer Überraschung und verschwindet mit × oder 15 s nach der ersten Eingabe
  (`SessionModel::ownerTyped`). Der **Zähler der Statusleiste** („n nicht exakt“) steht
  unabhängig davon, solange ein nicht exakt zurückgekehrter Agent läuft; ein Klick holt die
  Zeile mit offener Liste zurück. Die **Zeile im Flyout** ist die Vorhersage für die Sitzung
  („Exakt wiederherstellbar“ oder „Nicht exakt wiederherstellbar“ samt Grund) und fehlt, wo
  kein Agent läuft oder das Fortsetzen abgeschaltet ist.
  🔑 Der Zähler hing zuerst an `affected`. Am Bild fiel auf, dass er nach einem gescheiterten
  Fortsetzen fehlte: Der frische Start bekommt seine Kennung von QTmux und wäre damit sofort
  wieder exakt wiederherstellbar, das alte Gespräch bleibt trotzdem verloren, und nach × gab
  es keinen Weg zurück zur Liste.
  **Hartes Ende:** `storeWindows` schreibt `windows/clean` und `windows/savedAt` mit. Der Takt
  im laufenden Betrieb vermerkt „nicht sauber“, das Speichern beim Beenden „sauber“; schon der
  erste Takt nach dem Start nimmt den Vermerk des vorigen Endes zurück. Findet der Start
  `clean == false` vor, zeigt die Hinweiszeile „Nicht sauber beendet. Stand von … wiederhergestellt;
  der Verlauf im Terminal kann älter sein.“ (die Dumps je Pane schreibt nur das Beenden), auch
  wenn alle Agenten exakt zurück sind. Fehlt das Feld (Stand einer älteren Fassung), gilt der
  Stand als sauber. Grenze: Ein Ende in den ersten Sekunden nach dem Start, vor dem ersten
  Takt, sieht sauber aus; der Stand ist dann aber auch derselbe.
  **Tastatur:** Tab erreicht die Zeile nie, das Terminal braucht es selbst (am echten Fenster
  gemeldet). Der Weg ist die Befehlspalette, „Wiederherstellungsbericht zeigen“
  (`showRestoreReport`, derselbe Handgriff wie der Klick auf den Zähler). Die offene Liste nimmt
  den Fokus (Pfeiltasten, Tab, Enter, Esc) und gibt ihn beim Schließen ans Terminal zurück; die
  Hinweiszeile selbst nimmt ihn nie.
  ⚠️ Als Ort je Eintrag steht der Gruppenname (Projekte gibt es noch nicht). Gezählt und
  genannt werden Agenten, nicht Sitzungen; der Entwurf schreibt „Sitzungen“.
- **Gruppen bleiben beisammen (QTMUX-166):** `Window::setGroup` kürzt den Namen (ein
  nachgestelltes Leerzeichen ergab eine zweite Gruppe gleichen Namens), und
  `WindowModel::normalizeGroups` zieht nach dem Wiederherstellen verstreute Mitglieder hinter
  den ersten Block ihrer Gruppe. Die Seitenleiste bildet Gruppen über Nachbarschaft
  (ListView-Section); ein Stand mit zwei Blöcken desselben Namens zeigte zwei Gruppen.
- **Shell-Helfer stecken im Binary (QTMUX-38):** `src/core/ShellIntegration.{h,cpp}` (Gui-frei)
  plus `qt_add_resources(qtmux_core "shell_integration" …)`; `qtmux --install-shell-integration
  [ZIEL]` schreibt sie heraus, nennt den Pfad **und die fertige Hook-Zeile**. Standardziel
  `<GenericDataLocation>/QTmux/shell-integration`.
  🔑 **Warum nicht mitpaketieren** (der Grund, warum es jahrelang liegen blieb): Für DMG und MSI
  ginge das — das **AppImage hat aber gar keinen stabilen Pfad**, es wird bei jedem Start unter
  einem anderen `/tmp/.mount_XXXXXX` gemountet. Ein Hook-Eintrag in einer `settings.json` muss
  Neustarts überleben; Mitpaketieren löst den Linux-Fall also grundsätzlich nicht. Aus dem
  Programm geschrieben gilt **ein** Weg für alle drei Plattformen, und die Dateien passen
  zwangsläufig zur laufenden Version (keine Drift gegenüber einzeln von GitHub Gezogenem).
  🔑 **`GenericDataLocation`, NICHT `AppDataLocation`:** Letzteres trägt den `applicationName`,
  und der bekommt bei `--profile`/`QTMUX_PROFILE` ein Suffix — das Ziel wanderte je Instanz,
  obwohl ein Hook-Eintrag für alle Profile gilt. Test `defaultTargetIsProfileIndependent`.
  🔑 **Windows: GUI-App ohne stdout — und zwei Fallen, beide gemessen.** `qtmux` MUSS
  `WIN32_EXECUTABLE` sein (ConPTY, s. o.) und hat damit keine eigene Ausgabe.
  `runInstallShellIntegration` hängt sich per `AttachConsole(ATTACH_PARENT_PROCESS)` +
  `freopen_s("CONOUT$")` an — **aber nur, wenn `GetStdHandle(STD_OUTPUT_HANDLE)` kein gültiges
  Handle liefert.** Ohne diese Bedingung schreibt `freopen` an einer bestehenden Umleitung
  (`> datei`, PowerShell-Pipe) **vorbei** ins Konsolenfenster: erste Messung am portablen ZIP
  = Dateien korrekt geschrieben, Exit 0, Ausgabe spurlos weg — exakt das „wirkt kaputt", das
  das Ticket vorhergesagt hatte. `SetConsoleOutputCP(CP_UTF8)` nur, wenn es eine Konsole gibt
  (sonst Mojibake bei Umlauten).
  ⚠️ **Bleibt bewusst ungelöst:** Die Shell **wartet nicht** auf ein GUI-Programm. Der Prompt
  ist sofort zurück, die Ausgabe erscheint gleich danach (die Dateien werden vollständig
  geschrieben — nach 3 s gemessen: 11/11). PowerShells `>` schließt seine Zieldatei dabei zu
  früh und bleibt **0 Bytes**; `cmd /c "… > datei"` trägt (763 Bytes gemessen), weil cmd das
  Handle vererbt statt selbst zu lesen. Ein Konsolen-Subsystem ist keine Option, ein zweites
  `qtmux-cli.exe` wäre genau das Extra-Artefakt in allen Paketen, das dieses Ticket vermeiden
  wollte. Steht so in der Doku.
  🔑 Der Befehl läuft **vor** der `QGuiApplication` mit eigener `QCoreApplication` und beendet
  den Prozess selbst — sonst blitzt auf macOS ein Dock-Icon auf und Qt fährt eine GUI-Umgebung
  hoch, die niemand braucht. Eigene Argument-Schleife, weil das Ziel **optional** ist (die
  bestehende Schleife sieht nur `--x <wert>`-Paare).
  Tests: `tst_shellintegration` (8 Fälle) — darunter der Wächter, dass die Ressource aus der
  **statischen** `qtmux_core` überhaupt im Programm landet (ein Linker darf Objektdateien
  verwerfen, auf die niemand verweist), Ausführbar-Bit nur für `.sh`, Idempotenz, und dass eine
  veränderte Datei wieder auf die mitgelieferte Fassung zurückgesetzt wird.
  **Am Artefakt abgenommen, alle drei Pakete** (2026-07-31): DMG gemountet und die App daraus
  gestartet · portables ZIP auf dem Windows-Bau-Rechner entpackt · AppImage aus dem CI-Lauf `30641780941` auf
  dem Linux-Bau-Server — je 11/11 Dateien. Dazu E2E: das **installierte** `qtmux-emit.sh` stellte einer
  isolierten Instanz ein Ereignis zu (`seq 1`, `sourceSessionId 2`).
  🔑 Das AppImage lässt sich dort **nur im Container** starten (`libOpenGL.so.0` fehlt
  auf dem aufgeräumten Host) — die Meldung sieht nach einem kaputten Paket aus, ist aber die
  Umgebung. Mit `sudo /opt/docker/buildenv/buildenv.sh` + `APPIMAGE_EXTRACT_AND_RUN=1` läuft es.
- **AgentEventHub** (Gui-frei, Ringpuffer 256, monotone `seq`): Inter-Agenten-Ereignisse
  `done|question|error|info` via OSC `777;qtmux-event` oder MCP `post_event`; Zustellung
  über MCP-Long-Poll `wait_for_events`. **⚠️ Hook-stdout wird vom Agenten gekapselt** —
  aus KI-Hooks immer `post_event` (HTTP) statt OSC nutzen.
- **Split-Layout je Window (QTMUX-83):** rekursiver JS-Baum **pro Window** — Blatt
  `{paneId, sessionId}` (stabile `Session::id()`, **kein** Row-Index mehr → kein Remap beim
  Umsortieren), Split `{orientation, children}`; QML-Rekursion via Loader —
  **`setSource(url,{props})` VOR dem Laden** (sonst evaluieren Bindungen mit
  `win===undefined` und brechen dauerhaft). `pruneLeaves(pred)` entfernt Blätter gelöschter
  Sessions (sonst teilen sich Panes eine Session und kämpfen um `resize()` → Verzerrung).
  Pane-Reorder: `DragHandler(target:null)` + manueller Szenen-Hit-Test (Qt-`Drag`/`DropArea`
  war fragil). Extern (MCP) erzeugte Sessions werden per `_wrapPending` in ein Window verpackt.
- 🔑 **Niemals ein ListView-Delegat als `DragHandler.target` (QTMUX-100).** Ein ListView
  vergibt die `y` seiner Delegates **selbst** und leitet daraus die Ausdehnung des Inhalts ab.
  Zieht man die **letzte** Kachel nach oben, schrumpft diese Ausdehnung, Flickable korrigiert
  `contentY` ins Negative — und schiebt damit **alle übrigen** Kacheln nach unten. Die
  Korrektur verschiebt die gezogene Kachel erneut gegenüber dem Zeiger → nächste Korrektur:
  eine **Rückkopplung**, die erst endet, wenn nichts mehr im Bild ist. Gemessen (3 Kacheln,
  ohne Gruppen): letzte Kachel `contentY` 0 → −6 → −52 → −100 → −163 → −213 …, erste und
  mittlere Kachel dagegen konstant 0. Daher auch der Anwender-Befund „nur ohne Gruppen": ein
  Section-Header hält die Ausdehnung unten fest. **Richtig ist `target: null` + rein optischer
  Versatz per `transform: Translate { y: … }`** aus `activeTranslation`; die Zielzeile beim
  Loslassen aus Layout-`y` **plus** Versatz. Gilt für Kachel- **und** Gruppen-Header-Drag.
  🔑 **Positivkontrolle ist hier Pflicht**, sonst „behebt" man den Fehler, indem man den Drag
  abschaltet: Der Versatz muss dem Zeiger 1:1 folgen (gemessen: Maus −372 px → `dy −372`) und
  das Loslassen muss umsortieren (`#1 #2 #3` → `#3 #1 #2`).
  Der Versatz ist zusätzlich auf den Inhaltsbereich geklemmt (QTMUX-102, `[-tile.y,
  contentHeight-tile.height-tile.y]`) — sonst zieht man die Kachel aus dem Bild und sieht
  nicht mehr, was man gerade bewegt.
- **ToolTips (QTMUX-101):** [qml/Ui/AppToolTip.qml](../qml/Ui/AppToolTip.qml), Verzögerung 600 ms.
  Wie bei `ThemedMenu`/`AppPopupBg` gilt: Popups erben die Window-`palette` **nicht** → Farben
  explizit aus `Theme`, sonst dunkle Schrift auf dunklem Grund. In beiden Designs per
  `--screenshot` abgenommen. Die Sidebar-Kachel zeigt darin vollen Titel, `#Session-ID` und
  Arbeitsverzeichnis — die Kachel elidiert, und bei mehreren Agenten im selben Projekt sind
  die Titel vorne identisch.
  🔑 **`qsTr`-Plurale brauchen Handpflege:** `FinishSourceLanguageTs.cmake` füllt die
  `numerusform` der **Quellsprache** nicht automatisch — die deutschen Pluralformen (z. B.
  `%n Einträge`) sind inzwischen von Hand nachgetragen (beide `.ts` stehen auf
  0 unfinished). Bei neuen Plural-Strings also entweder die Zahl erst ab 2 anzeigen und
  eine feste Form nehmen, oder die deutschen Pluralformen direkt mitpflegen.
- **Seitenleiste in eigenen Dateien (QTMUX-167, Stufe 2, Tranche 4, 2026-12-21):** Die Leiste
  steht unter `qml/sidebar/`: [Sidebar.qml](../qml/sidebar/Sidebar.qml) (Kopfzeile, Liste,
  Neu-Knopfzeile; dazu `rowNearestTo` und `groupColor`),
  [SidebarGroupHeader.qml](../qml/sidebar/SidebarGroupHeader.qml),
  [SidebarTile.qml](../qml/sidebar/SidebarTile.qml),
  [SidebarFlyout.qml](../qml/sidebar/SidebarFlyout.qml),
  [WindowContextMenu.qml](../qml/sidebar/WindowContextMenu.qml) und
  [GroupContextMenu.qml](../qml/sidebar/GroupContextMenu.qml). Regel: **Die Dateien zeigen nur
  und melden.** Zustand (Breite, eingeklappt, eingeklappte Gruppen, `Settings`), Splitter,
  Dialoge, Toast und jeder Modellaufruf bleiben in `Main.qml`, das die Signale mit dem Code
  von vorher behandelt. Kein Bezeichner aus `Main.qml` steht in `qml/sidebar/`.
  - Was eine Kachel zeigt, kommt als **ein** Objekt aus `describeWindow(w)` in `Main.qml`;
    gebunden mit `(sessionsRevision, windowsRevision, describeWindow(…))`. Der Rechtsklick
    beschreibt das Window **im Moment des Klicks** neu (Verzeichnis, tippende Session).
  - Auskünfte aus `Main.qml` reisen als Funktions-Eigenschaften
    (`stateText: function(sid) { return window.sidebarStateText(sid) }`, Muster aus
    `RestoreNotice.groupOf`); Bindungen verfolgen auch die Lesezugriffe darin.
  - Die Klemme beim Ziehen liest `tile.ListView.view.contentHeight`, das Anhängsel der
    Delegat-Wurzel. Im `DragHandler` ist `ListView.view` nicht gesetzt.
  - Die Menü-**Instanzen** bleiben in `Main.qml` (Elternteil und Fokusrückgabe der Popups
    unverändert); die Leiste meldet nur, welches Menü sie braucht. Der Chevron löst
    `actToggleSidebar.trigger()` aus, bleibt also gesperrt, solange ein Kürzel aufgenommen wird.
  - Die Hilfsfunktion für Icons heißt in den Dateien `iconSrc`, weil `icon` an einer
    Menü-Wurzel mit `Menu.icon` kollidiert; `test_icons` erfasst beide Namen.
  - ⚠️ Bekannt (QTMUX-174): In den beiden Puls-Animationen der Kachel setzt
    `onStopped: parent.opacity = 1.0` das `parent` der Kachel, nicht Punkt bzw. Rahmen
    (auf einer Animation gibt es kein `parent`). qmllint meldet es in `SidebarTile.qml`.
  - Test `test_sidebarqml` lädt die echten Dateien in ein Attrappen-Modul und bedient Menüs,
    Gruppenkopf, Kacheln in einer echten `ListView` und die ganze Leiste mit Maus-Ereignissen.
- **Einklappbare Seitenleiste + Statusleiste (Design 1a/2a, 2026-07-30):** Zustand in einem
  **zweiten** `Settings`-Block `ui/*` (`sidebarWidth`, `sidebarCollapsed`, `statusBarVisible`).
  Breite [180, 420]; **unter 140 px rastet sie ein** (52 px), Zwischenwerte werden nicht
  gehalten — die gespeicherte Breite bleibt immer im Bereich, sonst endet ein Aufklappen in
  einer unbrauchbar schmalen Liste. Der Splitter ist **neu** (die Leiste war ein festes
  240-px-`Rectangle`; die `SplitView`s gehören den Panes), `DragHandler` mit `target: null`
  wie bei QTMUX-100. Eingeklappt zeigt **dieselbe Kachel** einen zweiten Inhalt (Icon +
  Nummer + Statuspunkt) statt eines zweiten Delegates — sonst müsste die
  Rückkopplungsfalle aus QTMUX-100 zweimal richtig vermieden werden.
  **Von selbst ein und aus (QTMUX-204).** Blieben dem Terminal bei offener Leiste unter 600 Punkte, klappt sie ein, ab 640
  wieder aus (bei 240 Punkten Leiste unter 845 und ab 885 Fensterbreite). Die Regel steht in `core/SidebarAuto.h`, angebunden
  über `SidebarAutoState` in `Main.qml`. 🔑 `window.sidebarCollapsed` und `window.sidebarWidth` sind die **Wahl des
  Menschen** und das Einzige, was gespeichert wird; was zu sehen ist, sagt nur `sidebarAuto.collapsed`. Wer für eine Anzeige
  `window.sidebarCollapsed` liest, zeigt im schmalen Fenster das Falsche. Klick, Kürzel, Menü und Befehl gehen über
  `toggleSidebar()`, der Rand über `sidebarAuto.dragStarted/dragged/dragEnded`. Zuziehen bedeutet dasselbe wie der Klick: Ein
  Zug rechnet immer vom Stand bei seinem Beginn, was er unterwegs streift, ändert weder die Wahl noch die gespeicherte
  Breite. Die Regel startet einmal in `Component.onCompleted`, wenn Einstellungen und Fensterbreite stehen. Steht die Tastatur
  in der Leiste, wenn sie einklappt, geht sie ins Terminal, gleich auf welchem Weg (`foldSidebar`). Von selbst springt die Leiste im selben Augenblick wie das Fenster
  (`sidebarSudden` schaltet die Animation ab), damit ein laufendes Programm genau eine neue Größe bekommt; wartete die Regel
  250 ms, wären es zwei. Von Hand bleibt die Animation: Jedes ihrer Bilder beginnt die Entprellung des Terminals neu
  (60 ms nach der letzten Änderung), auch das ergibt eine Größe, solange kein Bild länger braucht. Test `test_sidebarmain` am echten Hauptfenster.
  🔑 **Der Chevron ist in BEIDEN Zuständen sichtbar** (2026-07-31): Er war eingeklappt
  ausgeblendet — Begründung damals „kein Platz, Splitter/Kürzel/Ansicht-Menü bleiben als
  Wege". Das trug nicht (Anwender-Befund): Ohne sichtbaren Knopf findet man den Rückweg
  nicht, Kürzel und Menü muss man erst kennen, und der Splitter ist eine unbeschriftete
  Kante. Eingeklappt weicht daher der **Schriftzug** („QTmux" → unsichtbar) und der Chevron
  rückt mittig; die Spitze zeigt, was der Klick tut (`rotation: 90` = links = einklappen,
  `-90` = rechts = ausklappen). Statusleiste als
  `footer` (`qml/bars/StatusBar.qml`, Felder `StatusField.qml`); die Aggregat-Zähler liegen in
  `SessionModel` (`waitingCount`/`errorCount` + `countersChanged`, Test
  `tst_sessiongroups::statusBarCounters`) — **nicht** in `WindowModel`, das kennt keine
  Sessions.
  🔑 **Rastergröße „80×24" (QTMUX-120) kommt aus der SESSION, nie aus dem `TerminalItem`.**
  `Session` hielt `m_cols`/`m_rows` längst; es fehlte nur die Veröffentlichung als
  `Q_PROPERTY cols/rows` (NOTIFY `sizeChanged`), die Leiste bindet über
  `window.windowGridText()`. Der Grund für die Quelle ist QTMUX-86: Ans Item gebunden zeigt
  die Anzeige die **transienten** Layout-Zwischengrößen (beim Window-Wechsel und beim Teilen
  gemessen 80×2), denn dorthin gelangt die Größe erst nach der 60-ms-Entprellung
  (`applyPendingResize`). Was in `Session` steht, ist genau das, was auch im PTY ankommt.
  Ohne Session blendet sich das Feld aus — eine Größe ohne Terminal wäre eine Erfindung.
  Test `tst_session::gridSizeIsPublishedAndSignalled` (Signal nur bei echter Änderung).
  🔑 **Kein Text ohne `elide` in eine Leiste (QTMUX-121).** Das `Text` im `StatusField` hatte
  weder `elide` noch Breitengrenze; die `Layout.maximumWidth` an der Aufrufstelle begrenzt nur
  das **Item**, der Text darin malte einfach weiter — bei einem langen Arbeitsverzeichnis über
  „x Sessions", Rastergröße und „UTF-8" hinweg. Mit `~` als CWD bleibt das unsichtbar, deshalb
  fiel es erst bei der Bildabnahme auf.
  ⚠️ **Der naheliegende Fix ist eine Bindungsschleife** (selbst hineingelaufen): `width` aus
  `sf.width` zu rechnen schließt einen Kreis, denn die Feldbreite kommt ja aus
  `sfRow.implicitWidth`, also aus der Textbreite. QML löst das mit **0** auf → die ganze
  Statusleiste war leer. Richtig ist eine **eigene** Property (`maxLabelWidth`, 0 = unbegrenzt),
  die nur das eine lange Feld setzt.
  **Kleines Fenster: Statusleiste (QTMUX-204).** Welche Anzeige in welcher Form dasteht, entscheidet allein
  `core/BarPlan.h` (Stufen, Reserve für die Sitzung, 24 Punkte Spielraum beim Zurückkehren); `StatusBar.qml` gibt dem
  Plan über `StatusBarPlan` (`viewmodels/SmallWindow.h`) Zustand und Textbreiten und setzt die Feldbreiten, die er nennt.
  `fieldText(key, form)` ist die eine Quelle für Anzeige und Messung.
  🔑 Gemessen wird im Handler `onFactsChanged`, nicht in einer Bindung: Diese hinge an der `TextMetrics`, die die Messung
  selbst ändert (Schleife). Der Titel gehört nicht zu `facts`, darum verschiebt er keine Anzeige und löst keine Messung aus.
  Zustand und Breiten gehen in EINEM Wert an den Plan, sonst rechnete er dazwischen mit fremden Breiten. Ein Test setzt
  `textWidth` auf eine feste Breite je Zeichen und prüft die Form, nie Punkte. Das Mehr-Menü (`StatusMenu.qml`) zeigt
  ALLE Anzeigen; eine Zeile handelt erst nach dem Schließen, weil der Fokus-Wächter des offenen Menüs die Tastatur sonst
  zurückholt. Klick auf „wartet“, „Fehler“, „steht still“: `openNextSessionWith` in `Main.qml`.
  **Kleines Fenster: Kopfleiste (QTMUX-204).** Welcher Knopf dasteht und welcher ins Mehr-Menü (`HeaderMenu.qml`) weicht,
  entscheidet `headerPlan` in `core/BarPlan.h`, angebunden über `HeaderBarPlan`; `HeaderBar.qml` misst nur die Texte des
  Update-Hinweises und „LAN“. Name, Kürzel, Zustand, Sperre und Handlung eines Knopfs stehen einmal in der Leiste
  (`buttonName`, `buttonShortcut`, `buttonState`, `buttonEnabled`, `act`), Leiste und Menü nehmen sie dort.
  Der Knopf „Übersicht“ (QTMUX-226) löst `actOverview` aus und zeigt `overviewVisible`, er hat keinen eigenen Zustand.
  🔑 Das Suchfeld ist in jeder Stufe dasselbe Objekt und liegt NEBEN der Knopfreihe: Wird es zum Knopf, klappt es über den
  Nachbarn auf, solange es die Tastatur hat.
  🔑 `IconToolButton.keepsFocus`: Unter Windows und Linux nimmt ein Knopf beim Klick den Fokus, dem Terminal also die
  Tastatur; in der Leiste nicht. In den Einstellungen bleibt die Vorgabe von Qt, dort muss Tab wirken.
  **Die Leisten mit der Tastatur (QTMUX-204).** Eine Leiste ist eine Station: Man betritt sie über die Befehlssuche oder ein
  eigenes Kürzel (`actHeaderBarKeys`, `actStatusBarKeys`, ab Werk leer), nie mit Tab aus dem Terminal und nie mit einem Klick.
  Die Tasten beider Leisten stehen einmal in `BarStation.qml`; jeder Halt reicht Drücken und Loslassen dorthin. Die Reihe
  Kopfleiste, Seitenleiste, Statusleiste, Terminal kennt allein `nextStation` in `Main.qml`; bei offener Übersicht steht sie
  an der Stelle des Terminals, und die Seitenleiste entfällt. In der Seitenleiste sind auch Neu-Knopf und Pfeil Haltepunkte.
  🔑 Ausgelöst wird beim LOSLASSEN: Beim Drücken bekäme das Loslassen, was eben aufging, und ein Menü löste seine erste
  Zeile aus; eine Sitzung, die beim Drücken entstünde, bekäme die Wiederholungen der gehaltenen Taste als Eingabe. Das gilt
  für jeden Halt, auch in der Seitenleiste (`navPress`/`navRelease`) und am Zahnrad der MCP-Zeile. Gedrückt zählt nur, was am
  selben Halt losgelassen wird; sobald die Tastatur woanders hingeht (nächster Halt, Klick, Dialog, anderes Fenster), ist es
  vergessen, bei Esc und Tab sofort. Mit Strg, Alt oder ⌘ geschieht nichts.
  🔑 Ein unsichtbar gewordenes Element behält in Qt den Fokus, ein gesperrtes verliert nur `activeFocus`, und die Tasten
  gehen dann an die Leiste, wo sie niemand nimmt. `BarStation.lost` gibt sie weiter: verschwunden an den Mehr-Knopf, gesperrt
  an den nächsten Halt, sonst ans Terminal; einen Durchlauf später, weil der Plan mehrere Teile nacheinander umblendet. In
  einem offenen Mehr-Menü geht es an der nächsten Zeile weiter (`BarMenu._moveOn`).
  🔑 Ein Popup gibt die Tastatur beim Schließen dorthin zurück, wo sie war, auch auf einen inzwischen verborgenen Halt:
  `BarStation` sieht darum bei jedem Wechsel von `activeFocusItem` nach. Solange ein Dialog oder Menü offen ist, gilt kein Halt
  als gehalten (`held()`), und das Weichen fasst die Tastatur nicht an.
  🔑 Gefragt wird `focus`, nicht `activeFocus`: Das gibt es nur im aktiven Fenster, und ein Zähler fällt auch dahinter auf 0.
  Die Kopfleiste ist ein Fokusbereich und merkt sich ihren Halt, wenn die Tastatur im Terminal ist (`BarStation.scoped`).
  Das Element mit der Tastatur trägt Rolle und Namen, nicht ein Kind darin; je Leiste prüft `everyStopSaysWhatItIs` jeden Halt.
  Beide Mehr-Menüs sind `BarMenu.qml`. 🔑 Es geht seine Zeilen selbst durch: Die Pfeiltasten von Qt überspringen, was keinen
  Tab-Fokus nimmt (Auskünfte, die vorgelesen werden sollen), aber nicht, was unsichtbar ist.
  **Vorlesen:** Steigt eine Zahl, sagt `Accessible.announce` den Namen der Anzeige, höchstens alle fünf Sekunden
  (`RiseAnnouncer`, Regel in `core/AnnounceThrottle.h`); nicht vor `announcesRises` (Ende des Wiederherstellens) und nicht bei
  ausgeblendeter Statusleiste. Kommt ein Zähler erst kurz nach dem Start an, wird er angesagt. Beides ist so gewollt, bis der
  Owner anders entscheidet.
  🔑 Ohne offene Liste behält das Suchfeld die Tastatur nie (`cmdPopup.onClosed`), und `runCurrent` führt aus einer
  geschlossenen nichts aus: Sonst träfe Enter nach einem Klick auf die Leiste einen Befehl, den niemand sieht.
  Die Kurzformen des Hinweises baut `UpdateHint.qml` (`shortText`), der Hub kennt nur den ganzen Satz; die Prozentzahl
  kommt aus diesem Satz, weil nur er gedrosselt ist.
  **Kleines Fenster: Kachel und Seitenleiste (QTMUX-204).** Den Zustand an der Kachel zeichnet `SidebarStateSign.qml` an allen
  drei Stellen (Kachel, eingeklappt, Flyout): „Fehler“, „wartet“, „steht still“ als Zeichen der Statusleiste, sonst der Punkt.
  Welcher gilt, sagt allein `SessionModel::alertFor` über alle Panes. 🔑 Das Zeichen geht dem blauen Punkt vor.
  Ob es pulst, sagt `alertPulses` (core/SessionAlert.h): „wartet“ und „steht still“ immer, außer an der Sitzung, die der Mensch
  vor sich hat (`window.frontSid`: das Teilfenster, in dem er arbeitet, nicht das daneben), „Fehler“ nur, solange jemand
  Aufmerksamkeit fordert; er bleibt an einer Shell bis zum nächsten Befehl stehen, sie pulste sonst dauernd. Es genügt EINE
  solche Sitzung im Fenster, auch wenn die Kachel den dringlicheren Zustand einer anderen zeigt.
  Klappt die Leiste, schließt `foldSidebar` das Menü, das zuletzt aus ihr geöffnet wurde (`Sidebar.openMenu`): Wer dort
  ein neues Menü öffnet, trägt es ein.
  Unter 210 Punkten ZIELBREITE der Leiste (`Sidebar.narrow`, `SidebarTile.barWidth`; an der animierten Breite flackerte es) weichen Pane-Zahl, Verzeichnis
  neben dem Branch und das × ohne Zeiger; der Projektkopf zeigt Glocke und Zahl. Alles steht weiter im ToolTip bzw. Flyout.
  Der vorgelesene Name (`spokenName`) ist in jeder Breite gleich. Das Broadcast-Band ist `BroadcastBand.qml`.
  🔑 **Drei QML-Fallen, jede einzeln erlebt:** (1) `Behavior on Layout.preferredWidth` ist
  **ungültig** — auf einer *attached property* erlaubt QML kein `Behavior`; es braucht eine
  eigene Property (hier `animWidth`). (2) Der **Inhalt eines `Popup` entsteht mit dem
  Delegate**, nicht beim Öffnen, und `Date.now()` ist nicht reaktiv → eine gerechnete Dauer
  steht sonst für immer auf „seit 0 s" (am Bild aufgefallen); Abhilfe ist ein `tick`-Anker,
  den ein Timer nur bei offenem Popup hochzählt. (3) Im eingeklappten Zustand muss der
  `AppToolTip` **abgeschaltet** werden, sonst stehen ToolTip und Flyout übereinander.
  🔑 **`Ctrl+B` gehört der Shell** (tmux-Präfix, readline `backward-char`): Der Umschalter
  liegt auf **macOS `Ctrl+B`** (= Cmd+B) und **Windows/Linux `Ctrl+Shift+L`** — dieselbe Linie
  wie `actFind`/`actClearScreen`. Und: `actVault` und `actClearScreen` lagen **beide** auf
  `Ctrl+Shift+K` (in Qt „ambiguous", also feuerte keiner zuverlässig) — „Bildschirm leeren"
  behält die Taste, der Vault hat keine Vorgabe mehr. Wächter dagegen:
  `tst_hotkeys::defaultsAreConflictFree`.
- **Verzeichnis auf der Kachel (2026-07-30):** Zweite, gedimmte Zeile unter dem Titel
  (`tile.dispDir` → `window.prettyDir`, `ElideLeft`, ausgeblendet wenn leer). 🔑 **Warum
  nötig:** Der Kacheltitel kommt **ausschließlich** aus dem OSC-0/2-Titel der Shell — Claude
  Code schreibt dort inzwischen das **Gesprächsthema** (`✳ …`), `cmd.exe` setzt **gar nichts**
  (bleibt ewig „Eingabeaufforderung"). Der Ort war damit nirgends direkt ablesbar; der ToolTip
  aus QTMUX-101 zeigt ihn nur beim Hover und bleibt der Fallback für den **vollen** Pfad.
  `prettyDir` kürzt Home zu `~` und **vergleicht** auf einer normalisierten Kopie
  (`QDir::homePath()` liefert `/`, die Shell unter Windows `\`), **zeigt** aber den
  Originalpfad — sonst stünde dort `C:/Windows/System32`. Der Home-Vergleich geht gegen
  Gleichheit bzw. `home + "/"`, sonst würde `/Users/annabel` als Home `/Users/anna` gelesen.
  ⚠️ Bei **PowerShell**-Sessions **ohne** gesourcte Shell-Integration steht hier dauerhaft das
  Startverzeichnis — nicht die Anzeige ist schuld, sondern `Set-Location` (Begründung im
  ConPTY-Abschnitt). Mit der Integration meldet die Shell ihr Verzeichnis per OSC 7 (QTMUX-108)
  und die Zeile folgt.
- **Git-Branch auf der Kachel (QTMUX-58):** `Session::refreshGitBranch()` führt ihn im
  1500-ms-Takt des `SessionModel` nach (Rollen `gitBranch`/`gitDetached`), die Kachel zeigt ihn
  **vor** dem Verzeichnis (`⎇ main …/projekt`; bei detached `➟ <shortSha>`), der ToolTip
  ungekürzt. 🔑 **Eigene Methode, nicht Teil von `refreshWorkingDirectory()`:** Letzteres
  steigt bei OSC-7-Sessions sofort aus (die Shell meldet ja selbst) — der Branch würde dort nie
  aktualisiert. Und `git checkout` wechselt den Branch, **ohne** dass sich das Verzeichnis
  ändert; die Prüfung darf also nicht am Verzeichnis-Vergleich hängen.
  🔑 **Bei einem Verzeichnis auf einem FREMDEN Rechner bleibt der Branch leer** (QTMUX-108):
  Existiert der gemeldete Pfad hier zufällig auch, läse man den Branch eines **anderen**
  Repositories und hängte ihn an diese Kachel. Test `gitBranchStaysEmptyForRemoteDirectory`
  (Gegentest ohne die Sperre: FAIL).
- **Vorrang der Eingabe des Menschen (QTMUX-157):** Ein Agent hängte seine Meldung an
  einen halb getippten Satz des Owners und schickte beides ab (Befund 2026-11-15). Kern
  ist der Merker „der Mensch hat getippt und noch nicht abgeschickt“ als **reine
  Zustandsfunktion** `nextOwnerDraft` in [OwnerDraft.h](../src/core/OwnerDraft.h)
  (`Clean`/`Counted`/`Open`; Regeln und Begründungen dort).
  🔑 **Die Herkunft einer Eingabe kennt nur der Aufrufer.** Tastatur, Mausrad, MCP
  `send_keys`, Einfügen, `send_text` und die Warteschlange mündeten alle in
  `Session::write()` — an den Bytes ist ein Tastendruck des Menschen nicht von einem
  `send_keys` zu unterscheiden. Darum zwei eigene Eingänge: `Session::writeFromUser`
  (aus `TerminalItem::sendInput`, also `keyPressEvent`) und `pasteFromUser` (aus
  `doPaste`); die Broadcast-Eingabe des Menschen geht über
  `SessionModel::writeToAllFromUser`, eine Einfügung an alle über `SessionModel::pasteFromUser`, das je Session
  `Session::pasteFromUser` ruft. Bis QTMUX-252 ging sie als Tastendruck hinaus: ohne Rahmen (Modus 2004), ohne Entfernen des
  Endzeichens, ohne Rückfrage. Die Rückfrage bei „an alle“ merkt sich Text und Sitzungen; wer später dazukommt, bekommt
  nichts. `write`/`writePasted`/`writeWithEnter` bleiben der
  maschinelle Weg und fassen den Merker nie an (sonst sperrte sich ein Agent mit seinem
  eigenen `send_text` aus). Das Mausrad ist Navigation und bleibt bei `write`.
  Wirkung: `mayDispatchNext` blockt bei `ownerTyping` in **beiden** Zweigen (auch bei
  `Waiting` — dass der Agent auf eine Antwort wartet, heißt gerade, dass der Mensch sie
  vielleicht eben tippt); MCP `send_text`/`send_keys` **lehnen ab** (Begründung in
  [docs/MCP.md](MCP.md)), `force` überstimmt. Schickt der Mensch ab, stellt die Session
  ihre Ruhe-Uhr neu — sonst fiele ein wartender Eintrag bei einer Session ohne eigene
  Zustandsmeldung im selben Augenblick hinter sein Enter. Anzeige: `Session::queueNote`
  („Von … — Nachricht wartet“) ersetzt an der Kachel die Verzeichniszeile; Dialog
  `queueViewDialog` zeigt Absender und Text und hat bewusst **keinen** Bestätigen-Knopf
  (Enter darf dort nichts auslösen, was in einen Entwurf schreiben könnte).
  ⚠️ **Bekannte Grenze (Dauer-Merker ohne Entwurf):** Eine einzelne Taste, die das
  Programm sofort verbraucht (Ziffer im Auswahldialog), sieht wie ein Entwurf aus; der
  Merker steht dann bis Enter/Strg-C oder zur Freigabe in der Oberfläche. Einen
  Zeitablauf gibt es bewusst nicht. ⚠️ Auto-Vorschläge des Programms stehen in
  `read_screen` wie getippter Text in der Eingabezeile — der Merker steht dabei NICHT.
  Tests: `test_ownerdraft` (Regel), `test_inputpriority` (Session), `test_terminalitem`
  (Tasten am Item), `test_mcpmessage` (MCP); 32 Mutationsproben, s. Bericht.
- **Nachrichten zwischen Sessions ohne Eingabezeile (QTMUX-157, MCP `send_message`):**
  Claude Code öffnet je Sitzung einen Unix-Socket für „Nachrichten zwischen Sitzungen“.
  Die Sitzung meldet ihn selbst (`set_agent_inbox`, per SessionStart-Hook
  `shell-integration/qtmux-inbox.sh`) — QTmux sucht ihn bewusst nicht im
  Sitzungsregister von Claude Code (`~/.claude/sessions/<pid>.json` trüge ihn; das ist
  eine interne Datei). Regeln und Rahmen Gui-frei in
  [AgentInbox.h](../src/core/AgentInbox.h), das Schreiben in
  [AgentInboxClient.cpp](../src/server/AgentInboxClient.cpp) (`QLocalSocket`, darum nicht in
  `qtmux_core`).
  🔑 **Der Rahmen ist nicht dokumentiert** — am 2026-11-15 an 2.1.323 mitgeschnitten
  (eine JSON-Zeile, `type:"user"`, Inhalt in `<cross-session-message from-name="…">`).
  Der Socket antwortet nie; ein geändertes Format ist am Senden nicht zu erkennen.
  🔑 **QTmux behauptet nicht, eine Claude-Sitzung zu sein:** keine `from`-Adresse (eine
  fremde anzugeben ließe Antworten des Empfängers an der Prüfung „erwarteter Prozess“
  scheitern), kein `from-mode` (damit ließe sich die Zurückhalte-Regel des Empfängers
  umgehen). Der Absendername wird so normalisiert, wie Claude Code ihn selbst
  normalisiert — sonst verwirft der Empfänger die Namensangabe (er prüft den Rahmen
  gegen seine eigene Schreibweise); ein Ende-Tag im Text wird entschärft.
  🔑 **Bindung an das Objekt:** Vor dem Schreiben liest der Client die PID des Lauschers
  (`LOCAL_PEERPID`/`SO_PEERCRED`) und der Server prüft, dass sie im Prozessbaum der
  Session-Shell liegt. Socket-Namen tragen die PID, PIDs werden wiederverwendet.
  🔑 **Kein Rückfall in die nackte Shell:** Scheitert der Eingang und hat die
  Session-Shell keinen Kindprozess, wird nicht eingereiht — die Nachricht liefe dort als
  Befehl. Eingereiht wird nur, wenn ein Nachfahre der Shell belegt ist; Unklares (nur Windows,
  `procinfo::Below`) wird abgelehnt, mit eigenem Text. (Bei der Probe am lebenden Objekt aufgefallen, nicht am Schreibtisch.)
  ⚠️ Gemessen: Ohne den ausdrücklichen Zusatz „nicht per SendMessage antworten“ suchte der
  Empfänger in seiner eigenen Sitzungsliste nach einem ähnlich benannten Ziel.
  Der Schreibvorgang läuft im GUI-Thread mit Zeitgrenze (1,5 s); ein halb geschriebener
  Rahmen ist für den Empfänger keine Nachricht. Windows: nicht gebaut (Named Pipe mit
  Anmeldepflicht, nicht gemessen). Tests: `test_agentinbox`, `test_mcpmessage`.
- **Prompt-Warteschlange (QTMUX-90):** `Session` hält eine `PromptQueue`, stempelt bei jeder
  Backend-Ausgabe eine `QElapsedTimer` (das ist `msSinceLastOutput`) und versucht die Abgabe
  über einen Timer, der **nur läuft, solange etwas ansteht**; abgegeben wird über
  `writeWithEnter` (QTMUX-31 — ein Eintrag landet typischerweise in genau der TUI, die einen
  Block mit `\r` als Einfügen wertet). Erreichbar über Palette („In die Warteschlange
  einreihen …"), `sessions.queueText()` und MCP **`queue_text`**; Zähler als Abzeichen auf der
  Kachel. Ein `static_assert` in [Session.cpp](../src/core/Session.cpp) nagelt die
  Zahlen-Spiegelung `ActivityCode` ↔ `Session::Activity` fest — ein Verstoß bricht den
  **Build** (gegengetestet: `Waiting`/`Error` vertauscht → Compile-Fehler).
  ⚠️ **Bekannte Grenze, am laufenden Programm gemessen:** Meldet die Session ihren Zustand
  nicht, entscheidet die **Ruhe im Ausgabestrom** (500 ms) — ein *stiller* Langläufer wie
  `sleep 6` oder ein Build ohne Ausgabe gilt damit als „frei", und der Eintrag geht zu früh
  raus. Das ist bewusst so belassen: Der naheliegende Zusatz „hat die Shell einen
  Kindprozess?" (`ProcessInfo::descendantPids`) würde bei einem laufenden **Agenten-TUI** die
  Warteschlange dauerhaft blockieren — und Agenten sind der Hauptanwendungsfall. Für sie
  greift ohnehin der gemeldete Zweig (OSC 133 / `set_activity`), und sie geben während der
  Arbeit Ausgabe aus. In einer Shell ist der Schaden gering, weil sie die Eingabe puffert.
- **Arbeitsverzeichnis per OSC 7 (QTMUX-108):** `VtScreen` wertet `ESC ] 7 ; file://host/pfad`
  aus (`case 7` im OSC-Fallback — libvterm behandelt nur 0/1/2/52 selbst), dekodiert die
  Prozent-Kodierung und trennt den Host ab; `Session` nimmt die Meldung an, sie hat **Vorrang**
  vor dem gepollten `Pty::currentWorkingDirectory()`, und sobald gemeldet wird, **schweigt das
  Polling** (sonst überschriebe es die genauere Angabe im 1500-ms-Takt).
  🔑 **Ein Pfad von einem FREMDEN Host wird angezeigt, aber nicht als lokales CWD
  weitergereicht.** An `currentWorkingDirectory()` hängen Persistenz und die CWD-Vererbung an
  neue Shells — ein Verzeichnis der Gegenstelle existiert hier womöglich gar nicht. Genau daran
  hängt auch das Gate in `refreshWorkingDirectory()`: Beim entfernten Fall fällt
  `currentWorkingDirectory()` bewusst auf den gepollten Wert zurück, der nicht in die Anzeige
  gespeichert werden darf. **Nur dieser Fall prüft das Gate** — bei einer *lokalen* Meldung
  greift die Vorrangregel ohnehin, der erste Gegentest bestand deshalb fälschlich.
  🔑 **Der Fehler, den kein Unit-Test fand:** `printf '%d' "'$str"` liefert in bash für Bytes
  ≥ 0x80 eine **negative** Zahl (signed char) — das erste Skript schrieb
  `%FFFFFFFFFFFFFFC3` statt `%C3`, also war **jeder Umlaut im Pfad** kaputt. Sichtbar erst im
  realen Skriptlauf; Abhilfe `$((byte & 0xFF))` in `qtmux.bash`/`.zsh`.
  Tests `tst_vtscreen` (3 Fälle) + `tst_session::osc7*` (2, volle Kette PTY→libvterm→Session).
  **Offen:** `pwsh` (nur PS 5.1 belegt), Linux-Lauf, `cmd.exe` (hat keinen Prompt-Hook), und
  die GUI kennzeichnet einen **entfernten** Pfad nicht als solchen.
- **Projekt-Befehle in der Befehlspalette (QTMUX-96):** `ProjectCommands::scan(dir)` (Gui-frei)
  liest `.claude/commands`, `.claude/skills`, `.gemini/commands` (TOML), `.junie/commands`,
  `.agents/skills`; `filterForAgent()` blendet auf den erkannten Agenten ein — **kein** erkannter
  Agent heißt **alles zeigen** (dieselbe Linie wie QTMUX-30: nichts ableiten; der Anwender tippt
  den Agenten oft erst noch, und ein verborgener Befehl sieht aus wie ein fehlender). QML-Brücke
  `App.projectCommands(dir, agentId)`, Absenden über `sessions.sendText(row, text, submit)` →
  `Session::writeWithEnter`. 🔑 **Die Enter-Verzögerung ist hier kein Detail:** Ein Palette-Befehl
  landet typischerweise in einem Agenten-TUI, und dort wird ein `\r` im selben Block als
  Einfügen gewertet (QTMUX-31).
  🔑 **Bei Skills bestimmt das VERZEICHNIS den Befehl**, `name:` im Frontmatter ist nur
  Anzeige-Label (an den echten Bäumen unter `~/.hermes/skills`, `~/.cursor/skills-cursor`
  gegengeprüft). Und die Ticket-Annahme `/db:reset` für verschachtelte `.claude/commands` ist in
  der aktuellen Doku **nicht belegt** (dort nur „File name without extension"); dokumentiert ist
  die Namespace-Regel allein bei Gemini CLI. Verkettet wird trotzdem einheitlich mit `:` — eine
  begründete Entscheidung, keine Messung.
  🔑 **Die neue Funktion legte einen alten Layout-Fehler frei — Befund der Bildabnahme.** Im
  Palette-Delegate hat der **Titel** `Layout.fillWidth: true` (Minimum also 0), die
  Beschreibung (`sub`) hatte **weder `elide` noch Deckel** und bekam ihre volle
  `implicitWidth`: Sie quetschte den **Befehlsnamen auf null**, ausgerechnet bei den ausführlich
  beschriebenen Einträgen. Jahrelang unauffällig, weil `sub` bis dahin nur kurze Tastenkürzel
  trug — die Projekt-Befehle sind die ersten Einträge mit langen Beschreibungen. Fix:
  `elide` + `Layout.maximumWidth: cmdRow.width * 0.55` an der Beschreibung.
  **Merke:** Ein neuer Datentyp in einer bestehenden Liste ist ein Layout-Risiko; kein Test
  findet so etwas, nur der Blick aufs Bild.
- **Umbenennen erhält den Aktivitäts-Indikator (QTMUX-116):** `windowTitle(w)` gab bei gesetztem
  custom `w.name` bisher sofort den Namen zurück und verwarf damit den Session-Titel samt
  führendem Aktivitäts-Indikator (Agenten wie Claude Code setzen `✳` U+2733 im Ruhezustand, einen
  Braille-Spinner U+2800–28FF beim Arbeiten an den Anfang des OSC-Titels). Diese Zeichen kann der
  Anwender im Umbenennen-Dialog nicht tippen. `windowTitle` stellt den Indikator jetzt dem Namen
  **dynamisch** voran — aus dem aktuellen Session-Titel gelesen (`dispTitle` hängt an
  `sessionsRevision`), NICHT statisch in `w.name` gespeichert, damit er dem Wechsel `✳↔Spinner`
  folgt; Doppelungs-Schutz, wenn der Name schon einen trägt.
  ⚠️ **Die Erkennung war eine Zeichenliste und veraltete** (gemeldet 2026-12-20): Sie kannte nur
  `✳` und Braille; neuere Fassungen von Claude Code drehen beim Arbeiten `◐ ◓ ◑ ◒`, und genau
  dann ging das Zeichen an umbenannten Fenstern verloren. Die Regel steht seither Gui-frei in
  [ActivityMark.h](../src/core/ActivityMark.h) und nennt die ART des Zeichens statt einzelner
  Zeichen: ein führendes Symbol außerhalb von ASCII, optional mit U+FE0F, gefolgt von einem
  Leerzeichen oder dem Titelende. ASCII (`~ projekt`, `$ make`), Buchstaben und Satzzeichen
  gehören zum Titel. Tests in `tst_agentstartline`, neun Gegenproben; am lebenden Objekt:
  `◐ Mein Name` beim Arbeiten, `✳ Mein Name` in Ruhe.
  🔑 **Der MCP-`rename_window`-Parameter heißt `name`, nicht `title`** — ein Aufruf mit `title`
  setzt still den leeren Namen (also gar keinen) und sieht dann wie „Rename wirkt nicht" aus.
- **Arbeitsverzeichnis (QTMUX-103):** `windowWorkingDir(w)` liefert das CWD des **aktiven**
  Panes, leer bei seriellen/Plugin-Sessions — daran hängen „Arbeitsverzeichnis öffnen" und
  „Pfad kopieren" ihr `enabled`. Geöffnet wird über `App.openLocalPath` (C++,
  `QUrl::fromLocalFile` + `QDesktopServices`) statt per `"file://" + pfad` in QML: nur so
  werden Leerzeichen kodiert und aus `C:\Pfad` ein gültiges `file:///C:/Pfad`.
  ⚠️ `Session::workingDirectory()` ist ein **Cache**, den `SessionModel` alle **1500 ms**
  auffrischt — direkt nach dem Start ist er noch leer. Wer ihn in einem Test ausliest, misst
  sonst „" und hält die Funktion für kaputt (genau so passiert).
- 🔑 `TerminalItem::setSession` ruft `recomputeGrid` **bedingungslos** — die Regel „ohne
  belastbare Größe nichts ableiten" liegt seit QTMUX-86 in `gridFor()` (s. o.), also an
  EINER Stelle. Vorher stand sie nur in `setSession`, und `geometryChange` hatte sie nicht
  (der Kommentar in [TerminalItem.cpp](../src/terminal/TerminalItem.cpp) direkt über dem
  `recomputeGrid()`-Aufruf in `setSession` hält das fest — Zeilennummern veralten, der
  Anker­satz nicht).
- **Backend-Ownership:** Backend gehört NUR dem `unique_ptr` (kein `setParent`);
  stateChanged-Handler nimmt den State aus dem **Signal-Argument** (feuert während der
  Backend-Zerstörung).

### Rollen und Hierarchie, Stufe 2 (QTMUX-167, ohne Oberfläche)

Zielbild und alle Entscheide: [docs/design/rollen-hierarchie/Zielbild.md](design/rollen-hierarchie/Zielbild.md).
Alles Gui-frei in `src/core`: Datenmodell [Hierarchy.h](../src/core/Hierarchy.h) (Familien,
Projekte, Zugehörigkeit je `Session::uid` mit Rolle), Projektvorschlag aus Git
[ProjectProposal.h](../src/core/ProjectProposal.h), die Regel
[RoleAccess.h](../src/core/RoleAccess.h) (`decide`, `whoAmI`, `teamOf`), die Zuordnung je
MCP-Werkzeug [McpToolRoles.h](../src/core/McpToolRoles.h), Ablage
[HierarchyStore.h](../src/core/HierarchyStore.h) und Beurteilung samt Protokoll
[RoleAudit.h](../src/core/RoleAudit.h). Der Server liefert nur die Sicht auf die laufenden
Sitzungen und Windows (`LiveWorld` in `McpServer.cpp`).

- **Ablage:** eine eigene Datei je Profil, `hierarchy.json` neben den übrigen Profildaten
  (`QStandardPaths::AppDataLocation`, der Anwendungsname trägt `QTMUX_PROFILE`; im Selbsttest
  unter `<Selbsttest>/data/`), nicht in den Einstellungen. Gelesen über `safefile::read` mit der
  Grenze des Formats (4 MiB). Das Urteil des Formats entscheidet: nicht lesbar → leer arbeiten,
  vor dem ersten Schreiben `hierarchy.json.bak-<yyyyMMdd-HHmmss>` anlegen (nie überschreibend,
  bei belegtem Namen mit Zähler; scheitert die Sicherung, wird nicht geschrieben); neuere
  Fassung, zu groß oder keine reguläre Datei → in dieser Laufzeit **nie** schreiben. Beides
  steht im Log und in `HierarchyStore::status()`. Geschrieben wird atomar (`QSaveFile`),
  2 s nach der letzten Änderung und beim Beenden; ein gescheitertes Schreiben lässt die alte
  Datei stehen und bleibt „dirty“.
- **Gesperrt beim Start (QTMUX-236):** Hält ein anderer Prozess `hierarchy.json` oder `taskbook.json` gerade gesperrt
  (`safefile::Result::busy`, nur unter Windows), lesen beide Ablagen über `safefile::readWaiting` bis zu einer halben
  Sekunde lang erneut, jede für sich, zusammen also höchstens eine Sekunde beim Start. Jeder andere Fehler kommt sofort
  zurück. Bleibt die Sperre, gilt die Datei wie eine verweigerte: nie schreiben, auch wenn die Sperre später endet
  (`lockedAtLoad`).
- **Aufbau nicht lesbar (QTMUX-237):** `HierarchyStore::problemKey()` nennt den Grund (`locked`, `damaged`, `empty`, `newer`,
  `too-large`, `no-access`, `not-a-file`). Solange `structureUnknown()` gilt, lässt `McpServer::auditCall` unter
  „durchsetzen“ nur durch, was `roleenforce::changesNothing` als Lesen kennt (`judgeWithoutStructure`, Grund
  `structure-not-loaded`). Eine fehlende Datei zählt nicht dazu, „protokollieren“ und „aus“ ändern nichts.
  🔑 Es endet, wenn ein neuer Aufbau **in der Datei steht** (`m_replaced`, gesetzt nach dem Schreiben), nicht schon, wenn er
  im Speicher liegt; wird er wieder geleert, gilt erneut nur Lesen. Eine verweigerte Datei (`Refused`) schreibt QTmux nie,
  dort hilft nur der nächste Start. Über der Terminalfläche steht so lange `LockedNotice.qml` (aus `TaskBoard::notLoaded`),
  nicht schließbar, mit Grund und Abhilfe; Übersicht und Einstellungsseite behaupten nicht, es gebe keine Projekte.
  Tests: `test_mcpenforce`, `test_mcptaskbook`, `test_startlock`, `test_rolesettingspage`.
- **Verlauf nicht lesbar (QTMUX-238):** Ist ein gespeicherter Verlauf da, lässt sich aber nicht lesen, startet das
  Terminal leer, und QTmux überschreibt und löscht die Datei in dieser Laufzeit nicht (`SessionModel::m_historyUnread`:
  Speichern, Schließen des Bereichs, Aufräumen). Auf Sperren wartet es für alle Verläufe zusammen höchstens eine halbe
  Sekunde. Der alte Verlauf kommt beim nächsten Start zurück; was in der Zwischenzeit im Terminal stand, wird dafür nicht
  gespeichert. Der Wiederherstellungsbericht nennt die Terminals. ⚠️ Eine auf Dauer nicht lesbare Datei bleibt liegen, und
  der Hinweis kommt bei jedem Start wieder. Test: `test_historykept`.
- **Zugehörigkeit:** EINE Prozess-Instanz (`HierarchyStore::instance()`, angelegt in
  `main.cpp`), weil Server, Sitzungsmodell und Windows im QML entstehen. Endgültiges Schließen
  (`SessionModel::closeSession`, auch das Ende der Shell) nimmt die Zugehörigkeit; das Beenden
  von QTmux nicht (`m_shuttingDown`), ein Neustart ändert also nichts. ⚠️ **F18, offen beim
  Owner:** Auf vier Wegen bleibt eine Zugehörigkeit für immer, obwohl die Sitzung nicht mehr
  läuft: Wiederherstellung abgeschaltet · Sitzung entfällt beim Wiederherstellen · Absturz kurz
  nach dem Schließen, vor dem verzögerten Speichern · Datei beim Schließen gesperrt oder nicht
  schreibbar. Sie zählt dann weiter zur Höchstzahl, zu „mehrere Coordinators“ und als Stelle,
  an die gemeldet wird. Gekennzeichnet, nicht gelöscht: `running` in `list_team` und `whoami`
  (dort auch je `superior.sessions`), `notRunning` bei der Ablehnung `session-limit-reached` und
  in `Hierarchy::check()` (Befunde `SeveralCoordinators`, `TooManySessions`, nur mit
  `RunningCheck`, sonst -1). Beim Start gleicht QTmux nichts ab (Entscheid, Zielbild,
  Abschnitt „F18“). Den Aufbau ändert kein MCP-Werkzeug.
- **Protokollmodus:** Einstellung `roles/checkMode` (`off`, `log` = gilt ohne gespeicherten Wert;
  `enforce` lehnt seit Stufe 4 ab, Abschnitt „Rechte-Regel durchsetzen“). `McpServer::auditCall` steht am Anfang von `callTool` und in
  den drei Abzweigen davor (alter Weg `wait_for_events`; neuer Weg `wait_for_events`,
  `await_events`, `await_message`). 🔑 **Er lehnt nichts ab und kürzt nichts.** Eine
  gewollte Wirkung hat er seit QTMUX-213: Was ein Coordinator anlegt, wird Worker (die Folge unten
  legt darum mit `withoutRole` an), und `whoami` nennt die Stufe. Beleg ist
  `tst_mcproleaudit::sameAnswersWithAndWithoutDenials`: dieselbe Folge über alle Werkzeuge aus
  `tools/list` beider Fassungen, über HTTP und aus drei Aufrufern (Worker, Coordinator, Sitzung
  ohne Zugehörigkeit), je in einem Kindprozess mit abgeschalteter Prüfung und im
  Protokollmodus, Antworten byteweise verglichen. Wartende Werkzeuge laufen mit kurzer Frist,
  Tasks werden über `tasks/get` abgeholt. Fehlt ein gelistetes Werkzeug in der Folge, wird der
  Test rot; Felder, die zwischen zwei gleichen Läufen wechseln, blendet er je Werkzeug und Feld
  aus (Liste `volatileFields` mit Begründung).
  Schneller Weg ohne Aufbau: eine Abfrage, kein Eintrag. Aufrufe nicht erkannter Aufrufer
  zählt nur ein Zähler je Werkzeug. Ein Fehler in der Beurteilung (auch eine Ausnahme) lässt
  den Aufruf laufen und ergibt einen Eintrag `error`; aus einer Ausnahme wird nur der Typname
  übernommen, nie ihr Text.
- **Protokoll:** Ring (512) plus `role-audit.jsonl` im selben Ordner, Zeilen-JSON, Obergrenze
  1 MiB, danach EINE Generation `.1` (die ältere fällt weg); eine Zeile über der Grenze wird nie
  geschrieben. Gleiche Einträge (Werkzeug, Prüfung, Aufrufer, Ziel, Grund) innerhalb von 10 s
  **ab dem ersten** werden zusammengefasst (`count`, `first`, `last`); gemessen ab dem letzten
  hätte eine Schleife gleicher Aufrufe die Datei nie erreicht. Die Summe der Zähler bleibt exakt.
  Fällt ein offener Eintrag aus dem Ring, wird er vorher geschrieben. Liegt an der Stelle der
  Datei oder ihrer Generation `.1` keine reguläre Datei (Verweis, FIFO, Verzeichnis), wird dort
  weder geschrieben noch rotiert; unter POSIX öffnet QTmux mit `O_NOFOLLOW|O_NONBLOCK` und prüft
  danach per `fstat`, ob es eine reguläre Datei ist. Werkzeugnamen, die QTmux nicht kennt,
  gehen als `(unknown)` in Einträge und Zähler (sonst wüchse der Speicher mit jedem neuen
  Namen). Eine nur behauptete Identität (Argument `sessionId` ohne erkannten Prozess) steht als
  `caller.source: "claimed"` im Eintrag, als `<rolle>:claimed` in den Zählern und als
  `callerSource` in `whoami`. Zähler je Grund und Rolle in `AuditLog::counters()`. **Nie
  Inhalte:** kein Text, kein Bildschirm, keine Nachricht, keine Titel, keine Gruppennamen; ein
  Fehlertext nennt nur Kennungen und Argumentnamen. Format und Beispiel: `docs/MCP.md`,
  Abschnitt „Rollen und Hierarchie“.
- **Auflösung der Ziele** (`roleaudit::evaluate`): jede Zielart der Zuordnung, Auflistungen je
  Eintrag (`entryView`), Absender einer Warteschlange (`mayIdentify`), die übersprungene
  Nachbarsektion von `move_group`. Ungültige Kennungen in `sources` sind ein Fehler, kein
  stilles Streichen (sonst würde aus einer Liste „alle, auch künftige“).
- **MCP:** `whoami` und `list_team` (nur lesend), `list_sessions` mit `role` und `node`. Der
  Aufrufer kommt allein aus `mcpaccess::resolveCaller`; ein `sessionId`, das eine andere
  Sitzung nennt, ist ein Fehler.
- **Grenzen:** Durchgesetzt wird nichts. Ein nicht erkannter Aufrufer (Netz, Prozess außerhalb
  jeder Sitzung) darf alles und kann per `sessionId` jede Sitzung für `whoami` annehmen
  (offen bis zum Durchsetzen). Ereignisse aus `await_events` und `wait_for_events` werden beim
  Ausliefern nicht je Quelle beurteilt, nur der Aufruf selbst. Das Protokoll ist über MCP nicht
  lesbar.

### Rollenbrief, Rollensatz, Projekt anlegen (QTMUX-167/172, Stufe 2, Tranche 5, ohne Oberfläche)

- **Brief** (`core/RoleBrief`): aus Aufbau und laufenden Sitzungsnummern; Rolle, Projekt oder
  Familie, Pflicht der Rolle, Stelle darüber (mehrfach besetzt: alle; unbesetzt, Mensch,
  unklar je eigener Satz), höchstens zwölf übrige Beteiligte, Weg der Meldung. Keine dauerhaften
  Kennungen, keine zugesagten Rechte. Höchstens 1200 Zeichen: erst fallen Beteiligte weg (sie
  zählen bei „und N weitere“), dann Vorgesetzte bis auf einen, zuletzt wird hart gekürzt. Ohne
  Rolle kein Brief. Übersetzung im Kontext `qtmux::rolebrief`.
- **Änderungen** (`changesBetween`): je Sitzung, deren Brief sich ändert: hinzugekommen,
  entfernt, Rolle, Platz, Stelle darüber, Team, Familie des Projekts. `changeNotice` setzt eine Kopfzeile davor;
  entfernt gibt einen eigenen Satz ohne Brief. Den vollen Brief braucht nur eine eigene
  Änderung (`needsFullBrief`, nicht die Familie des Projekts, E5); sie und eine Team-Änderung ergeben `teamNotice`, eine Zeile mit
  neu, nicht mehr dabei, andere Rolle (höchstens `kMaxTeamNames` Namen). Fremde Namen gehen
  durch `cleanName` (Steuerzeichen, Zeilenumbrüche, Richtungszeichen fallen weg). Zustellung
  im Server (`deliverBriefChanges`, `deliverTeamNotices`): Team-Zeilen länger gebündelt und nie
  an den Auslöser (Aufrufer des Werkzeugs, das den Aufbau änderte), ein Zeitbudget je Lauf mit
  Rest im nächsten, keine Nachricht, wenn der Stand schon `reached` ist.
- **Zustellstand** (`rolebrief::Ledger` im `HierarchyStore`, nur zur Laufzeit): je Sitzung und
  Weg der letzte Versuch mit Abdruck der Grundlage `basisFor` (Brief ohne Sitzungsnummern,
  ohne die übrigen Beteiligten und ohne die Familie des Projekts; abgefragt über `HierarchyStore::briefState`). `reached`, wenn
  ein gelungener Versuch den heutigen Stand trägt; `unreached`, wenn ein Fehlschlag nach der letzten Übergabe liegt;
  `stale`, wenn nur ältere Fassungen übergeben sind. Die drei Wege und `whoami.brief`: MCP.md,
  „Rollenbrief“.
- **Rollensatz** (`core/RoleSet`; ein als solcher geschriebener Netzpfad wird beim Planen nicht angefasst, `dirUnchecked`
  und `dirNote`, geprüft erst beim Anlegen, J8; verbundene Laufwerke, eingehängte Freigaben und Verknüpfungen
  dorthin sind am Text nicht zu erkennen): Vorlage je Profil (JSON `qtmux-roleset` v1, höchstens 16
  Zeilen; Rolle muss an ein Projekt gehören, Modell und Zusatzoptionen dürfen nur Zeichen
  enthalten, die gefahrlos in eine Startzeile gehen). Vorgabe Coordinator (Opus), Reviewer
  (Fable), Tester (Opus), alle Claude Code. Der Plan ist rein: Projekt neu (Vorschlag aus der
  Git-Wurzel, ohne Repository das Verzeichnis selbst) oder vorhanden, je Zeile Titel,
  Startzeile aus den Registry-Vorlagen `modelArgs` und `startIdArgs` mit vorgegebener Kennung.
  Blockierend: kein Verzeichnis, Heimatverzeichnis oder Wurzel, leere Vorlage, Höchstzahl
  überschritten, nichts anzulegen. Nur die Zeile überspringend: Coordinator schon da, Agent
  unbekannt, Modell oder Optionen ungültig. Findet QTmux das Kommando nicht, ist das nur ein Hinweis
  (`AgentNotInstalled`): Es startet in der Shell der Sitzung, und die hat einen eigenen `PATH`; aus Dock
  oder Finder gestartet kennt die App `~/.local/bin` nicht. Der Abdruck (`fingerprint`)
  lässt die zufälligen Kennungen aus.
  **Ausgangssitzung** (QTMUX-209, `roleset::Origin`, Feld `origin` des Plans): Sie wird Mitglied ohne Rolle, wenn sie
  nirgends hingehört und ihr Arbeitsverzeichnis zum Projekt zählt (`projectForDirectory`, ein neues Projekt probeweise
  eingetragen). Damit darf der Coordinator sie steuern (`controllable`); der Dialog sagt das vorher. Kommt sie nicht mit, nennt
  `originText` den Grund. Für die Höchstzahl zählt sie mit, der Satz geht aber vor. Im Abdruck stehen
  ihre Kennung und die Entscheidung, nicht der Titel. Beide Rückwege nehmen nur die Zuordnung zurück, geschlossen wird sie nie;
  hat der Mensch ihr inzwischen eine Rolle gegeben, bleibt sie. Aus dem Kontextmenü ist es die Sitzung der angeklickten Kachel,
  aus Menü und Palette die aktive, am Projektkopf und bei einer Familie keine.
- **Rollensatz für eine Familie** (`roleset::planFamily`, `RoleSetup::planFamilySet` und
  `executeFamilySet`): eine Sitzung, der Meta-Coordinator, mit Agent und Modell aus der Zeile `family`
  der Vorlage. Ohne genanntes Verzeichnis gilt der Vorschlag `suggestedDir`, das gemeinsame
  Elternverzeichnis der Projekte (`familyDirectory`; Worktrees zählen nur, wenn ein Projekt sonst nichts
  nennt). Heimatverzeichnis, alles darüber und die Wurzel schlägt QTmux nie vor, wählen darf sie der Mensch. Ausführen und
  Zurücknehmen laufen durch denselben Code wie beim Projekt (`runPlan`); Ergebnis und `roleSetPlaced`
  tragen dann `familyId` statt `projectId`, eine Gruppe bekommt das Fenster nicht.
- **Anbindung** (`viewmodels/RoleSetup`, QML-Typ, kein MCP-Werkzeug): Vorschläge aus
  `ProjectProposal` als Liste; die Gruppe einer Sitzung ist die Gruppe ihres Fensters (Z5, eine
  Quelle; `Session::group()` ist Bestand aus der Zeit vor dem Window-Modell), neu gezählt bei
  jeder Änderung der Fenstergruppen; Übernehmen legt das Projekt an und ordnet die Sitzungen OHNE
  Rolle zu, die Gruppen der Seitenleiste bleiben; die Familie ist freiwillig (`familyNames`,
  Parameter `family` beim Übernehmen und beim Rollensatz: bekannter Name nimmt die vorhandene,
  ein neuer legt sie an; für ein vorhandenes Projekt lehnt der Rollensatz eine andere ab); „Später“ räumt bis zum Neustart nur den Hinweis fort (Menü, Palette und Übersicht zeigen den Vorschlag weiter). 🔑 Gemerkt sind Schlüssel, Verzeichnisse UND Sitzungen (`RoleSetup::Quiet`; Verzeichnisse allein genügen nur nach ×, denn zwei Gruppen können eine Wurzel teilen): In eine Gruppe gelegt, trägt derselbe Vorschlag einen anderen Schlüssel und käme sonst wieder; × am Hinweis (`dismissProposals`) merkt ebenso. Eine Gruppe mit etwas nie Gezeigtem meldet sich, „Nicht mehr
  vorschlagen“ je Profil und widerrufbar (auch für Gruppen). Beim Start wird nur gezählt
  (`hasProposals`), nie etwas geöffnet; `suggestMode` `start` | `never`. Rollensatz ausführen:
  nur bei gleichem Abdruck, alles oder nichts. Zugehörigkeit vor dem Start, Start über den Weg
  der exakten Wiederherstellung (Startzeile als Startskript, Kennung und Modell vermerkt;
  Modell und Zusatzoptionen gequotet über `AgentRegistry::shellWord`, sobald eine Shell sie
  deuten könnte), Fenster über `sessionCreated` wie jede neue Sitzung. Das Window entsteht
  erst nach der Rückkehr (QML); das Ergebnis sagt `placement: pending`, `roleSetPlaced` meldet
  danach, ob alle ein Window bekamen (und gibt ihm den Rollennamen, solange es keinen hat; der Titel der Sitzung folgt dem Agenten), oder nach 10 s, wer keines
  hat. Dann nimmt der Kern den Lauf zurück (Z3, Annahme, Owner-Frage im Zielbild): Er
  schließt die Sitzungen dieses Laufs und entfernt ihre Zugehörigkeiten und das Projekt, wenn
  der Lauf es angelegt hat und niemand sonst darin steht (sonst `projectKept`), ebenso eine von ihm
  angelegte, leere Familie. Das Signal nennt, was wirklich geschah (Z6): `rolledBack` nur, wenn
  nichts übrig und der Stand gespeichert ist, sonst `remaining` und `saved`; der Satz in `error`
  nennt das Übrige. Schließt der Mensch vorher eine der Sitzungen, steht sie unter `closed` und gilt
  nicht als Zeitablauf, der Rest des Satzes bleibt. Scheitert der Lauf schon beim Anlegen, trägt das
  Ergebnis von `executeRoleSet` dieselben Felder (H7); eine Sitzung, die sich nicht schließen lässt,
  behält Rolle und Projekt. Scheitert das Anlegen, werden alle angelegten Sitzungen
  geschlossen (auch eine mit falscher Kennung), die Start-Merker geräumt, und der Aufbau wird
  nur zurückgesetzt, wenn er sich geändert hatte. Übernehmen gleicht den Vorschlag gegen die
  laufenden Sitzungen ab. Auswahl beim Übernehmen (Z1): `acceptProposal` nimmt optional die
  Verzeichnisse und die Sitzungen (`uid`), die übernommen werden; was nicht zum Vorschlag
  gehört oder nicht mehr läuft, lehnt ab. `proposalForDirectory(dir)` (Z2) liefert einen
  Vorschlag für ein beliebiges Verzeichnis (Git-Wurzel mit Worktrees, sonst das Verzeichnis
  selbst, Schlüssel `dir:<pfad>`), auch ohne Sitzung dort und auch für eine abgelehnte Wurzel;
  gehört das Verzeichnis oder ein Worktree seines Repositorys schon zu einem Projekt, kommt
  dessen Name in der Ablehnung. **Testhilfe** (Z4): Mit gesetztem `QTMUX_PROFILE` lässt
  `QTMUX_ROLESET_FAIL_AT=<n>` den Rollensatz nach dem Anlegen der Sitzung in Zeile n
  scheitern, damit die Rücknahme am echten Ablauf zu sehen ist; ohne Profil (auch leer
  gesetzt) wirkt die Variable nie. Gezählt wird nach jeder Einfügung (Wiederherstellung) gebündelt
  (1,5 s), nicht synchron beim Binden.
- **Gemessen an echtem Claude Code 2.1.353** (isolierte Instanz, 2026-12-21): Brief in den
  Anweisungen und im Hook-Kontext kommen beim Start an; nach `/clear` läuft der Hook erneut,
  die Verbindung nicht, die Anweisungen bleiben im Kontext; nach `--resume` verbindet sich der
  Client neu und der Hook läuft, das Modell sieht den Hook-Block dann aber nicht als neuen
  Eintrag.

### Oberfläche: Projekt anlegen und Rollensatz (QTMUX-167/172, Stufe 2, Tranche 6)

- **Hinweis** `qml/sidebar/ProjectHint.qml`: eine Zeile über der Liste, gestrichelter Rand
  (`QtQuick.Shapes`, Entscheid 20), „Projekt erkannt: {Name}“ und „Ansehen …“. Sichtbar nur bei
  `RoleSetup.hasProposals` und ausgeklappter Leiste; sonst belegt er keinen Platz (die Leiste ist
  dann pixelgleich mit dem Stand davor). Er nennt den ersten Vorschlag; der Dialog blättert.
  Gezählt wird nach dem Einfügen von Sitzungen (Start, Wiederherstellung, neue Sitzung) und
  nach jeder Änderung der Fenstergruppen, nicht nach `cd`: Der Hinweis zu einem Verzeichnis, in das eine laufende
  Sitzung wechselt, erscheint erst mit der nächsten neuen Sitzung oder dem nächsten Start.
- **Dialog „Projekt anlegen“** `qml/dialogs/ProjectCreateDialog.qml` (440 px, Texte des
  Entwurfs wörtlich, ohne Feld „Familie“ bis Stufe 5): Name und Kürzel, Verzeichnisse mit
  „Git-Wurzel“ bzw. „Worktree“, Sitzungen, je mit Häkchen, je Grenzfall (`occasions`) ein Satz,
  Hinweis „noch keine Rolle“. Knöpfe „Nicht mehr vorschlagen“, „Später“, Hauptknopf „Projekt
  anlegen“; Enter = Hauptknopf, Esc schließt ohne Änderung, danach Fokus ins aktive Pane. Die
  Sitzungsliste scrollt ab sechs Zeilen und wächst nicht aus dem Fenster. Über Menü Ansicht und
  Befehlspalette („Projekt anlegen …“) zählt der Dialog neu, zeigt auch die
  mit „Später“ zurückgestellten (`postponed`; „Später“ räumt nur den Hinweis weg) und zusätzlich die abgelehnten
  Vorschläge; er beginnt beim ersten nicht zurückgestellten. **Er führt durch alle Vorschläge:** Nach jeder
  Entscheidung („Später“ zählt mit) steht der nächste offene da, mit einem Satz, was eben geschah; nach dem
  letzten schließt er. ‹ › und ×/Esc entscheiden nichts, nach jedem Wechsel gilt die Sperrzeit. Passt nur
  der NAME eines vorhandenen Projekts (`joinNameOnly`), ist „hinzufügen“ angeboten, aber nicht vorbelegt.
  Aus „Rolle und Zugehörigkeit“ (`startFor`) zeigt er nur das eine Verzeichnis, mit „Abbrechen“. Abgelehnte
  holt man mit „Wieder vorschlagen“ zurück, dazu „Anderes Verzeichnis …“ (Ordnerdialog,
  `proposalForDirectory`; gehört das Verzeichnis schon zu einem Projekt, steht der Satz im Dialog).
  Ein Verzeichnis ohne Git-Projekt (`dir:`) heißt auch so und bietet kein „Nicht mehr
  vorschlagen“. 🔑 **Angenommen wird, was der Mensch gesehen hat:** Der Dialog schickt immer die
  Listen des Angehakten (leer = nichts), nie „alles“; vor jeder Handlung vergleicht er mit dem
  heutigen Vorschlag (`freshOf`). Kam etwas dazu oder ist Angehaktes fort, nennt er Zahl, Art
  und Namen, zeigt den neuen Stand (Neues ohne Häkchen) und legt erst beim nächsten Mal an. Gibt es den Vorschlag nicht mehr (Gruppe
  umbenannt), lädt er neu und merkt sich keinen toten Schlüssel. Sitzungen heißen wie in der
  Seitenleiste (`Main.sessionNameOf` über `windowTitle`, eine Quelle); hat ihr Fenster mehrere,
  folgt der eigene Titel. Der Name wird beim Zeigen gemerkt, damit eine Meldung ihn auch nach dem
  Ende der Sitzung nennt. Ohne Rolle schickt der Kern den
  Agenten keine Nachricht.
- **Dialog „Rollensatz anlegen“** `qml/dialogs/RoleSetDialog.qml` (kein Entwurf, Aufbau wie
  oben): Verzeichnis (Vorgabe das des aktiven Fensters, Feld oder „Auswählen …“), Projekt neu
  (Name, Kürzel änderbar) oder vorhanden, je Zeile Rolle, Agent und Modell, übersprungene Zeilen
  blass mit Grund, blockierende Befunde rot. Enter im Verzeichnisfeld plant nur neu (der Plan,
  den der Mensch sieht, ist der, der läuft); sonst Enter = Hauptknopf. Nach `executeRoleSet`
  wartet der Dialog auf `roleSetPlaced` derselben `projectId` (Esc und Klick daneben schließen
  dann nicht); bei Erfolg Toast „Rollensatz angelegt: …“, sonst der Satz des Kerns; er
  nennt auch, was sich nicht zurücknehmen ließ. Von Hand geschlossene Sitzungen (`closed`) zählen
  im Toast nicht mit. Name und Kürzel bleiben nach einem Fehlschlag stehen. Ein offener Dialog
  startet nicht neu, sonst ginge das Ergebnis des laufenden Satzes verloren. Der Dialog schließt
  selbst nie eine Sitzung. **Familie** (Stufe 5): Das Feld erscheint nur, wenn es Familien gibt;
  Vorgabe „keine“, erkannt am Platz in der Liste, nicht am Wort (eine Familie darf so heißen). Ein
  vorhandenes Projekt behält seine, der Dialog nennt sie nur. Wege: Menü Agent,
  Befehlspalette, Kontextmenü einer Kachel (Verzeichnis der Kachel). Die Vorlage ist an der
  Oberfläche nicht änderbar. **Grenze:** Das Verzeichnisfeld plant 300 ms nach der letzten Taste
  auf dem GUI-Thread. An fünf Repos bis 2095 Dateien und 12 Worktrees dauerte das höchstens 1 ms
  (2026-12-22, warmer Cache). Einen Netzpfad (`\\server`, `//server`) fasst der
  Kern beim Planen nicht an; der Dialog zeigt dessen Satz (`dirNote`), geprüft wird beim Anlegen, und
  ein Server, der nicht antwortet, hält die Oberfläche dann so lange an. Ein eingehängtes, hängendes
  Laufwerk erkennt auch der Kern nicht.
- **Einstellungsseite „Rollensatz“** (`qml/prefs/CatRollensatz.qml`, Zeile in `RoleSlotRow.qml`): die Vorlage als Liste
  (Rolle, Agent, Modell, Optionen), dazu die feste Zeile der Familie und der Schalter für den Hinweis „Projekt
  erkannt“ (`roles/suggestMode`). Jede Änderung geht sofort als ganze Vorlage an `setRoleSetTemplate`; lehnt der Kern
  ab, steht sein Satz da, das Getippte bleibt, und der letzte gültige Stand gilt. Die Liste der Agenten kommt aus
  `App.agentChoices()`. Zurücksetzen und Import schreiben an `RoleSetup` vorbei (`SettingsIo`), darum liest die
  Seite dort mit. 🔑 Die Vorlage liegt als `QByteArray`; Qt schriebe das in JSON als Base64, `exportJson` macht
  Text daraus. 🔑 Wechselt man die Einstellungsseite, übernimmt `selectCategory` vorher das Feld mit Fokus;
  bis dahin ging auf jeder Seite verloren, was man gerade tippte.
- **Projekteinstellungen** (QTMUX-187; `qml/dialogs/ProjectSettingsDialog.qml`, Seiten in `qml/dialogs/settings/`, Kern
  `ProjectSettingsDraft`; Übersicht, Kopf-Menü der Seitenleiste, Palette). Entwurf: `docs/design/projekteinstellungen/`.
  Links der Weg eines Auftrags (`PathList`, zugleich die Auswahl), rechts die gewählte Stelle, unten die Folgenzeile.
  - Der Entwurf liegt in `ProjectDraft`. Entferntes bleibt bis zum Speichern durchgestrichen stehen und kommt mit allem
    zurück. Nach jeder Eingabe fragt der Dialog `plan`. 🔑 Eine Seite entsteht je Stelle neu, ihre Felder lesen den Entwurf
    nur dabei; so reißt keine Bindung beim Tippen.
  - Ist ein offener Auftrag betroffen, heißt der Hauptknopf „Folgen ansehen …“ und zeigt nur die Folgenseite
    (`ConsequencesPage`); „Speichern“ dort ist die Bestätigung, bei einer schweren Folge erst mit Häkchen. Der Kern liefert
    Arten und Werte, die Sätze stehen im QML; eine unbekannte Art steht mit einem allgemeinen Satz da.
  - Hat ein Prüfschritt durch die Änderung danach keinen Prüfer (`step-without-checker`), ist das schwer (Owner 2026-12-23):
    Folgenseite und Häkchen, auch ohne offene Aufträge. Dasselbe Häkchen verlangt „Rolle und Zugehörigkeit“, wenn die Sitzung
    die letzte ist, die über einen Schritt urteilen darf (`RoleOverview::stepsLeftWithoutChecker`), und jeder Wechsel der
    Familie samt „Familie auflösen“ (`blocked` in den Plänen von `FamilySetup`; Satz: `familyrules::lostStepsText`). Ohne
    Rückfrage bleibt, was kein Mensch im Dialog tut: eine Sitzung endet, ein Rollensatz wird zurückgenommen, ein Agent per MCP.
  - „Wer heute prüfen kann“ zählt nur laufende Sitzungen (Owner 2026-12-23). Läuft keine, warnen Liste und Seite wie bei einem
    Schritt ohne Prüfer. Das ist reine Anzeige: Urteilen und Speichern richten sich danach, wer darf, nicht, wer läuft.
  - 🔑 Prüfer und Träger eines Prüfprofils stehen vor dem Speichern so da wie danach (QTMUX-265): `projectdraft::staff` wendet
    den Entwurf mit `apply` auf eine Kopie an, statt ein zweites Mal auszulegen, wer bei Umbenennen, Entfernen und
    Neuanlegen welchen Namen trägt. Nur die Rückfrage vor dem Entfernen nennt die heutigen Träger (`leftWith`).
  - Ändert jemand anderes dieselben Einstellungen, sagt es die Folgenzeile; „Speichern“ lehnt der Kern dann ab, und der
    Dialog zeigt, was er aus dem Entwurf nahm. Auf der Folgenseite bleibt stehen, was der Mensch gerade liest.
  - Esc und „Abbrechen“ gehen eine Stufe zurück; mit Änderungen fragt die Fußzeile „Änderungen verwerfen?“, auch nach einem
    Klick neben den Dialog. 🔑 `NoAutoClose` meldet den nicht: Er kommt über `Overlay.pressed` ohne Ort, ob die Maus im Dialog
    steht, sagt ein `HoverHandler`. Schließt jemand das Fenster oder beendet QTmux, fragt zuerst der Dialog
    (`draftHoldsWindow` in `Main.qml`), auch wenn sein Entwurf hinter dem Rollen-Dialog wartet; ein schon bestätigtes Beenden
    hält er nicht auf. „Beenden und aktualisieren“ lehnt QTmux dann ab und fragt (`draftHoldsUpdate`); danach löst der Mensch
    es erneut aus. Beim Abmelden und bei SIGTERM geht der Entwurf verloren, ohne Rückfrage.
  - Verlorener eigener Text (Prüfanweisung, Beschreibung) bleibt nach „von anderer Stelle geändert“ zum Kopieren stehen, bis der
    Dialog schließt, auch über mehrere solche Fälle (`rescued`). Ist etwas davon noch nicht kopiert oder steht Text im Kasten
    „Neues Prüfprofil“, fragt der Dialog vor dem Schließen und nennt, was verloren ginge (`unsaved`, `question`). Nach dem Speichern bleibt er für
    einen nicht kopierten Text offen und sagt es (`saved`). Der angefangene Inhalt des Kastens liegt im Dialog (`newName`,
    `newAbout`, `newFor`) und übersteht Esc und den Wechsel der Stelle. Scheitert das Speichern, steht der Grund in der Folgenzeile, und der Entwurf bleibt.
  - Ohne Prüfer führt „Sitzung zum Tester machen …“ zu „Rolle und Zugehörigkeit“ und zurück (`away`, `resume()`); der
    Entwurf bleibt, die Rolle gilt sofort. Kam der Mensch von dort, fehlt der Knopf. Unter 640 px Breite eine Spalte.
- **Rollensatz für eine Familie:** derselbe Dialog mit `startFamily(id)`: nur der Meta-Coordinator, Vorgabe das gemeinsame
  Elternverzeichnis der Projekte. 🔑 Trägt eine Zeile Zusatzoptionen (`extraArgs` aus dem Kern,
  nicht geraten), zeigt der Plan die ganze Startzeile und oben einen Hinweis: Zusatzoptionen können aus einer importierten Einstellungsdatei stammen und dem Agenten Rückfragen abnehmen.
- **Einstellungsseite „Rechte der Rollen“** (`qml/prefs/CatRechte.qml` auf `RoleRights`): Schalter „Rechte durchsetzen“, Stufe für
  nicht erkannte Programme, darunter die Zahlen aus dem Protokoll. Die Seite sagt, ab wann sie gelten, und nennt es, wenn das
  Protokoll nicht so weit zurückreicht. 🔑 Beide Einstellungen stehen nicht in `SettingsIo`: Weder Import noch
  „Zurücksetzen“ soll still Rechte abschalten.
- **Niedriges oder schmales Fenster:** Der Inhalt aller Rollen-Dialoge rollt (`qml/Ui/DialogBody.qml`), die
  Knopfzeile bleibt stehen; Meldungen haben darüber eine eigene Fläche, damit man sie sieht, bevor der
  nächste Klick wirkt. Reicht deren Platz nicht, rollen Bild auf und Bild ab sie. Passen die Knöpfe nicht nebeneinander, stehen sie untereinander. Was den
  Tastaturfokus bekommt, rollt in Sicht, auch in den Listen; diese legen dafür alle Zeilen an. Ein Knopf, den die Maus
  drückt, rollt nicht: Er rückte sonst unter dem Zeiger weg, und der Klick ginge verloren.
- **Fokus nach einem Dialog** (`rescueFocus` in `qml/Main.qml`): Endet hinter einem offenen Dialog die Sitzung,
  die den Fokus zurückbekäme, fiele er auf den bloßen Fensterinhalt, und Tasten gingen ins Leere. Die Regel
  hängt am Hauptfenster (`onActiveFocusItemChanged`), gilt also für jeden Dialog darin, auch für neue.
- **Fokus** (`qml/Ui/DialogFocusGuard.qml`; jeder `AppDialog` trägt ihn, dazu Update- und Proxy-Dialog, alle Menüs
  im Fenster und die Liste des Wiederherstellungs-Hinweises): Fenster, die entstehen oder
  verschwinden, während ein Dialog offen ist (Rollensatz und Rücknahme, ein Agent per MCP), legen
  den Fokus ins Terminal des aktiven Panes; Enter und Esc gingen dann dorthin (am echten Ablauf
  gemessen) und könnten die Rückfrage eines eben gestarteten Agenten beantworten. 🔑 Solange der
  Dialog offen ist, landet kein Tastendruck dahinter: Der Wächter holt den Fokus sofort dorthin zurück, wo er im Dialog lag,
  und während der Dialog wartet, schluckt eine Senke jede Taste. Ausnahme: Endet das Warten, geht er ins
  erste Feld (Rollensatz: Verzeichnis), nicht auf den Knopf, der das Warten auslöste; sonst liefe das
  nächste Enter nach einem Fehlschlag sofort wieder los. Zurückgeholt wird nur von Inhalt
  außerhalb der Overlay-Ebene: Popups über dem Dialog behalten ihn. Wohin zuerst, sagt
  `focusTarget`, das Warten `focusWaits`. Gemessen ohne ihn: Alle 17 älteren Dialoge, fünf Menüs und die Liste
  gaben die Tastatur ab, auch die Master-Passwort-Eingabe. Test je Dialog in `test_overviewmain`; ein
  neuer modaler Dialog in `Main.qml` ohne Eintrag dort macht ihn rot. Die **Befehlspalette** ist kein
  Dialog (ihr Feld steht in der Kopfzeile): Solange sie offen ist, nimmt kein Pane von selbst den Fokus
  (`paletteOpen`); ein Klick daneben oder Esc schließt sie. Die Suchleiste im Pane hat keinen Schutz.
- 🔑 **Native Menüleiste (macOS):** Sie bleibt bei offenem modalem Dialog bedienbar. Darum startet
  ein offener Rollensatz-Dialog nicht neu, und sein Eintrag ist beim Warten ausgegraut; „Projekt
  anlegen …“ öffnet sich darüber, danach kehrt der Fokus zurück (alles gemessen). Messfalle: Qt
  hängt die Menüs erst an, wenn das Fenster aktiv ist; in einer Testinstanz im Hintergrund trägt
  `NSApp.mainMenu` nur die Vorgaben, ein „nicht gefunden“ dort sagt nichts.
- 🔑 **ToolTip und ruhender Zeiger:** Verschwindet der Hinweis, rückt die erste Kachel unter den
  Zeiger und zeigt nach 0,6 s ihren ToolTip oberhalb. Kam der Hinweis zurück, blieb der ToolTip
  bis zur nächsten Zeigerbewegung offen, verdeckte ihn und nahm den ersten Klick an (gemessen).
  Zwei Regeln: Der ToolTip einer Kachel schließt, sobald sie unter dem Zeiger wegrückt, und bleibt
  bis zu dessen nächster Bewegung zu (`tipDismissed` in `SidebarTile.qml`). Und kein `AppToolTip`
  nimmt je einen Klick an: Qt hält auch bei nicht modalen Popups Ereignisse fest, die auf ihnen
  liegen (`enabled: false` genügt nicht); eine `containmentMask` ohne Punkte hebt das auf. Tests
  `restingPointerHitsTheHint`, `toolTipLetsClicksThrough` (`test_sidebarqml`).
- **Flyout und Tooltip** zeigen „Projekt: {Name}“ bzw. „Projekt: {Name} · {Rolle}“ aus
  `SessionModel::membershipFor(sessionId)` (nur lesend, Signal `membershipsChanged` aus
  `HierarchyStore::changed`); ohne Zugehörigkeit keine Zeile.
- **Texte von außen** erscheinen in der ganzen App als reiner Text, auch in „Wartende Nachrichten“,
  der SFTP-Liste und den Einstellungen; Menüeinträge mit fremden Namen (Gruppen, Shells, Plugins)
  sind `qml/Ui/NameMenuItem.qml`. Regel und Wächter (`test_plaintext`, liest jede QML-Datei):
  `qml/CLAUDE.md`. Einzige Auszeichnung: die Änderungshinweise des Updaters, vom Hub maskiert.
- **Tests:** `test_roledialogsqml` (beide Dialoge gegen eine Attrappe von `RoleSetup`: Aufrufe,
  Häkchen, Enter/Esc/Tab, Tasten beim Warten, Größe, englische Texte), `test_rolesetupqml`
  (dieselben Dialoge am echten `RoleSetup`: Auswahl als Liste, Fortgefallenes, tote Schlüssel,
  Rücknahme; die Verdrahtung in `Main.qml` nur am Quelltext, bedient in der E2E), `test_sidebarqml`
  (Hinweis samt Klick, Menüeintrag, Texte als PlainText in der Leiste, `tileRuntimeStates`),
  `test_plaintext` (alle QML-Dateien), `test_sessionmembership`.

### Rechte-Regel durchsetzen (QTMUX-169, Stufe 4, Teil 5)

- **Urteil im Kern** (`core/RoleEnforce`): `judge(modus, unknownCaller, bestand, aufrufer,
  werkzeug, evaluation)`. Abgelehnt wird nur unter `enforce` mit Aufbau, nie für den Menschen und
  für Sitzungen ohne Rolle. Für eine Sitzung mit Rolle lehnt die erste Ablehnung ab, die keine
  Auflistung ist (`AllSessions`, `Senders` kürzt der Server). Ein Fehler der Beurteilung lehnt
  ab (`target-unresolved`, Ausnahme `role-check-failed`): lieber nein als ungeprüft, sonst würde
  etwa eine gestrichene ungültige Quelle aus einer Liste „alle“. Test `test_roleenforce` als
  Tabelle über Modus, Aufbau, Aufrufer und Ablehnungsart.
- **Schalter für den Menschen** (`viewmodels/RoleRights`): `setEnforcing` und `setUnknownCaller`
  schreiben die Einstellung und gelten sofort (`HierarchyStore::saveRights`; der Server fragt den Modus
  bei jedem Aufruf). Aus heißt `log`, nicht `off`: Die Auskunft daneben braucht das Protokoll. `refusals`
  zählt daraus je Rolle und Werkzeug, was abgelehnt worden wäre (`wouldRefuse`) und was abgelehnt wurde
  (`refused`; Einträge unter `enforce` tragen `enforced`). Gezählt werden Aufrufe, nicht Prüfungen,
  ohne gekürzte Auflistungen und ohne nicht erkannte Aufrufer; keine Sitzung wird genannt. Wie weit das
  zurückreicht, begrenzt nur die Größe (zwei Dateien zu je 1 MB); `complete` und `since` sagen es, und
  belegt ist nur die Zeit ab dem ältesten Eintrag. Eine Näherung: Gleiche Aufrufe binnen zehn Sekunden
  sind ein Eintrag und zählen ganz, wenn der letzte im Zeitraum liegt.
  Unter Windows lässt sich „durchsetzen“ noch nicht einschalten (`roleenforce::switchable`), bis die
  Zuordnung der Aufrufer dort in der CI belegt ist; ein gespeicherter Wert wirkt dort nicht
  (`effectiveMode`), ausschalten geht immer. Test: `test_rolerights`.
- **Aufrufer, dessen Prozesskette unter Windows reißt** (Startzeit unbekannt oder ein Elternprozess
  jünger als sein Kind): Er gilt als nicht erkannt. Unter der Vorgabe `allow` dürfte er damit MEHR als
  dieselbe Sitzung mit Rolle. Vorschlag, noch nicht gebaut und Voraussetzung für das Freischalten:
  Unterscheiden, ob der Aufrufer sicher zu keiner Sitzung gehört (Netz, Kette bis zum Ende belegt) oder
  ob die Kette riss; der zweite Fall wird unter `enforce` wie `deny` behandelt, mit einem eigenen Grund,
  unabhängig von `roles/unknownCaller`.
- **Ein Aufrufer, der sich nicht mehr feststellen lässt, wird nicht bedient** (`McpServer::lookUpClient`,
  `judgeTrace`, Grund `caller-not-traceable`): in jedem Modus, auch ohne Aufbau, unabhängig von
  `roles/unknownCaller`. Die Statistik je Rolle zählt diese Einträge nicht.
  Wächter: `test_mcpenforce` (`untraceable…`), `test_procowner`.
- **Verbunden, aber das Programm ist nicht zu finden** (Grund `caller-not-identified`, etwa ein anderer
  Benutzer): unter `enforce` mit Aufbau (auch einem nicht ladbaren) abgelehnt, unabhängig von `roles/unknownCaller`; sonst wie jeder
  nicht erkannte Aufrufer. Ein feststellbares Programm außerhalb jeder Sitzung bleibt bei
  `roles/unknownCaller`. `initialize` geht durch, damit der Aufrufer den Grund am Werkzeugaufruf liest.
  Wächter: `test_mcpenforce` (`unidentified…`, `outsideProgram…`, `waitingCallers…`).
- **Nicht erkannte Aufrufer** (E18, `roles/unknownCaller`): `allow` (Vorgabe), `read`
  (`changesNothing`: alle Prüfungen Sehen oder Bildschirm-Lesen, dazu `whoami` und
  `message_status`), `deny`. Unter `read` und `deny` zählt eine nur behauptete Sitzung mit
  (F20). Unter `allow` ist `enforce` gegenüber einem nicht erkannten Aufrufer keine Grenze,
  unter `read` liest er mehr als eine Rolle, eine harte Grenze gibt nur `deny`. QTmux setzt die
  Rechte nur an seiner Schnittstelle durch und schützt die Dateien des Profils nicht vor
  Prozessen desselben Benutzers (MCP.md, „Wie weit ‚durchsetzen‘ reicht“).
- **Anbindung** (`McpServer::auditCall` gibt das Urteil zurück): Ablehnung vor dem Werkzeug in
  `callTool` und in den Abzweigen davor; danach `trimForRole` (Auflistungen, Absender) und
  `adoptCreatedSession` (F11, nächster Punkt). Ereignisse filtert `visibleEventsFor` beim Ausliefern je Quelle. D7:
  Jedes Ereignis trägt Kennung und Platz seiner Quelle beim Entstehen (`AgentEventHub::setStamp`,
  gesetzt vom MCP-Server); ist die Quelle geschlossen und ihre Zugehörigkeit gelöscht, urteilt
  das Ausliefern auf einer Kopie der Hierarchie mit diesem Platz (die echte bleibt unberührt).
  Kürzen und Filtern nur unter `enforce` (doppelt gesichert: in `callTool` und in den Funktionen
  selbst).
- **Neue Sitzungen eines Coordinators** (`adoptCreatedSession`, seit QTMUX-213 auch bei `log`): sofort
  Worker in seinem Projekt; welche Werkzeuge anlegen, sagt die Regeltabelle. `withoutRole` verzichtet
  darauf, unter `enforce` wird es vor dem Anlegen abgelehnt (`roleenforce::withoutRoleRefused`), denn eine
  Sitzung ohne Rolle wäre dort frei. Scheitert die Zuordnung, nennt die Antwort den Grund; unter `enforce`
  ist die Sitzung dann wieder zu und der Aufruf ein Fehler. Formen: MCP.md, „Neue Sitzungen“.
- **„Durchsetzen“ für den ersten Aufbau** (QTMUX-213, Owner 2026-12-25): Die Handgriffe, die einen Aufbau
  ANLEGEN (Projekt, Familie, Rollensatz), gehen über `HierarchyStore::commitSetup` statt `commit`. Gibt es
  noch keinen Aufbau und fehlt der Schlüssel `roles/checkMode`, speichert es zuerst `enforce` und dann den
  Aufbau; scheitert eines, steht beides wie vorher, und nimmt sich ein Rollensatz ganz zurück, holt
  `revertFirstSetup` die Stufe zurück. 🔑 „Kein Aufbau“ muss gewusst sein: Eine unlesbare oder leere
  Datei zählt nicht dazu (`m_emptyIsTrue`), sonst stellte der Neuaufbau nach einem Schaden still um. Ein
  weiterer Weg, der einen Aufbau anlegt, muss `commitSetup` nehmen und den Hinweis `Ui/FirstSetupNote.qml`
  zeigen. `saveRights` macht aus einer nie gewählten Stufe keine gewählte, wenn der Mensch nur die andere
  Einstellung ändert.
- **Stufe ablesbar:** `whoami.rightsMode` und die letzte Zeile des Rollenbriefs, beide bei jeder Auskunft
  frisch. Der Zustellstand hängt nicht daran: Umstellen schickt niemandem einen neuen Brief.
- **Belege:** `test_mcpenforce` (je Rolle über HTTP, Stufen, Kürzen, Filtern, Übernahme je Werkzeug und Stufe, Höchstzahl, gescheiterte Prüfung, kein Werkzeug schaltet um) und in `test_mcproleaudit` ein
  Kindlauf mit `enforce` und `deny` ohne Aufbau, byteweise gleich dem Lauf ohne Aufbau.

### Prüfschritte (QTMUX-187)

„Tor“ heißt in allen Texten „Prüfschritt“ (englisch „check“); im Code und in den Feldern von MCP bleibt
`gate`. Entwurf: [docs/design/projekteinstellungen/](design/projekteinstellungen/README.md).

- **Kennung statt Schlüssel:** Ein Schritt (`hierarchy::Gate`) hat `id`, `name`, `kind`, `profile` und
  `instructions`. Urteile, Ausnahmen und Bitten hängen an `id`; Umbenennen und Umsortieren lassen sie
  gelten. Ändert sich, WER urteilen darf (andere Art, anderes verlangtes Prüfprofil, von „jeder Reviewer“
  auf eines oder zurück), gibt es eine neue; verglichen wird die Kennung des Prüfprofils, ein umbenanntes
  ist dasselbe. Am Urteil stehen Name und Prüfanweisung von damals; an der Größengrenze des Buchs weicht bei
  einer Beanstandung zuerst die Anweisung, zuletzt der Name, und ein „bestanden“ mit langer Anweisung wird
  dort früher abgelehnt als eines ohne.
- 🔑 **Übernahme ohne Reihenfolge:** Aufbau und Auftragsbuch sind zwei Dateien. Die Kennung eines alten
  Schritts wird darum aus Projekt und altem Schlüssel BERECHNET (`derivedGateId`); beide kommen
  unabhängig auf dieselbe, auch wenn QTmux zwischen beiden Schreibvorgängen endet. Umgestellt (Fassung 2)
  wird mit dem ersten Schreiben, davor eine Sicherung `….bak-<Zeit>`; scheitert sie, wird nicht
  geschrieben. Wer nur startet und beendet, behält die alten Dateien. Die berechnete Kennung vergibt NUR
  `adoptProject` beim Lesen; `upsertProject` würfelt, sonst lebte an einem neuen Schritt ein altes Urteil auf. Gelesen wird mehr, als geschrieben
  werden darf (`kMaxReadBytes`), sonst sperrte sich ein volles altes Buch selbst aus.
- **Reihenfolge an EINER Stelle:** `taskbook::waitsFor`. Urteil (`NotItsTurn`), Auskunft und
  Benachrichtigung (`gateInTurn`) fragen nur sie. „Wartet auf Schritt n“ ist kein eigener Stand, sondern
  `open` mit einem Zusatzfeld; Kachel und alte Aufrufer zeigen „offen“.
- **Ausnahme bei einer Beanstandung:** Ist danach noch ein Schritt offen, geht der Auftrag zurück „zur
  Prüfung“. In „Nachbesserung“ könnte der nächste Prüfer nicht urteilen, und derselbe Commit ließe sich
  nicht noch einmal melden.
- **Text an Agenten** (`core/PlainText`), zwei Türen statt vieler Ausgaben. Was im Speicher steht, ist
  sauber, und keine Ausgabe bereinigt noch einmal für sich.
  - **Eintragen:** Text des MENSCHEN lehnt `validProject` bzw. `validMembership` ab, wenn Steuer-, Format- oder
    Richtungszeichen darin stehen (dieselbe Regel nennt der Entwurf je Feld), dazu die Längen (Name 120,
    Prüfanweisung 2000, Beschreibung eines Prüfprofils 300). Text eines AGENTEN (Titel, Befund, Bitte …) wird
    still bereinigt: Ein Urteil soll nicht an einem Zeichen scheitern.
  - **Lesen** einer Ablage, die von Hand geändert oder beschädigt sein kann: Sie wird bereinigt, nicht abgelehnt.
    🔑 Verschiedenes wird dabei nie gleich: Fiele ein Name mit einem anderen zusammen, bekommt der bereinigte
    eine Zahl („intern 2“), überall, wo er steht; sonst vereinigten sich zwei Kreise von Prüfern still. Eine
    beschädigte Kennung (Projekt, Familie, Sitzung, Prüfschritt) wird in beiden Dateien zur selben neuen (`safeId`), nie bereinigt:
    Sie träfe sonst eine fremde oder würde leer, und leer heißt im Auftragsbuch „der Mensch“.
    Doppelte sucht das Lesen erst danach. `LoadResult::cleaned` zählt,
    `cleanedNotice()` an beiden Ablagen (für QML `TaskBoard::cleanedNotices`) sagt es dem Menschen, und vor
    dem nächsten Schreiben entsteht eine Sicherung.
  - 🔑 **Mensch und Agent bleiben unterscheidbar:** Text des Menschen steht als Zitat mit `> ` vor jeder Zeile
    unter einem Satz mit seiner Herkunft. Text eines Agenten (Titel, Verweis, Notiz, Ziel) steht in
    Benachrichtigungen nur in Anführungszeichen und über `agentText`, das Anführungs- und Zitatzeichen darin
    ersetzt. Die Bitte um Prüfung nennt gar keinen; sie trägt die Kennung.
  - Die Prüfanweisung hängt erst die Zustellung an, damit die heutige hinausgeht.
- **Entwurf der Projekteinstellungen** (`core/ProjectDraft`, für QML `ProjectSettingsDraft`): `load` gibt
  `base` mit, `plan` prüft den ganzen Entwurf und liefert Eingabefehler (alle, je mit Stelle) und Folgen
  als ARTEN UND WERTE; die Sätze stehen in QML. 🔑 Hat sich der Stand seit `base` geändert, gleicht
  `rebase` je Feld ab: Dieselbe Stelle gewinnt der heutige Stand (`dropped` nennt sie), alles Übrige im
  Entwurf bleibt, die Reihenfolge eingeschlossen. `save` lehnt dann ab, bis der Mensch den neuen Stand
  gesehen hat. Die Folgen rechnet `familyrules::settingsImpact` mit
  `Book::reevaluate` auf einer Kopie des Buchs, sagen also voraus, was danach wirklich geschieht. Ändert sich nur die
  Auslieferungsregel, bekommt die neu zuständige Stelle `approved` zu dem, was schon freigegeben ist.
- **Prüfprofil umbenennen** nimmt Schritte und Reviewer mit. Ausnahme: ein Reviewer an der Familie, dessen
  Name auch ein anderes Projekt der Familie führt; er trägt nur einen (`profile-left-behind`). Umgekehrt
  kann der Kreis der Prüfer wachsen, weil jemand den neuen Namen schon trägt. `profile-joined` nennt jeden,
  der über einen bestehenden Schritt neu urteilen darf; verglichen wird vorher gegen nachher, nicht je
  Ursache. Verlangt der Schritt etwas anderes als bisher (dann zählt er als neuer), nur bei offenen
  Aufträgen; `name` ist leer, wenn er danach kein Prüfprofil verlangt.
- **Name am Urteil:** Gespeichert ist der von damals. Angezeigt und Agenten genannt wird für einen Schritt,
  den es noch gibt, der heutige (`taskbook::gateName`); den alten kann inzwischen ein anderer Schritt tragen.
- **Belege:** `test_checks`, `test_projectsettingsdraft`, dazu Fälle in `test_mcptaskbook`,
  `test_taskboard`, `test_roleoverview`.

### Auftragsbuch (QTMUX-169, Stufe 4)

- **Kern** (`core/TaskBook`): Aufträge je Projekt bzw. Familie mit Kennung `A-<n>` (Zähler je
  Knoten, nie wieder vergeben, überlebt den Neustart). Wer was darf, ist eine reine Regel
  (`whoMay`, je Ablehnung ein eigener Grund), in welchem Zustand, eine zweite (`stateAllows`).
  Ein Urteil gilt nur für seine Meldung zur Prüfung (Commit und laufende Nummer `submission`, D6:
  ein nach einer Rückgabe erneut gemeldeter alter Commit belebt keine alten Urteile); eine
  Ausnahme des Menschen gilt über Commits hinweg (E14), für ein bestandenes Tor gibt es keine
  (`gate-done`, D11). Nach jeder Änderung berechnet `recompute` aus den Toren `rework` bzw.
  `approved`; nach einer Rückgabe wartet der Auftrag auf eine neue Meldung
  (`awaitingSubmission`, D11), bis dahin führt kein Handgriff zurück zu „freigegeben“. Die
  Freigabe der Auslieferung nennt den Commit, den sie freigibt (D6). Ändert der Mensch die
  Prüfkette, beurteilt `Book::reevaluate` die offenen Aufträge neu (`TaskBookStore::followHierarchy`,
  verdrahtet in `main.cpp`): ein neues offenes Tor holt einen freigegebenen Auftrag zurück zur
  Prüfung (eine Freigabe der Auslieferung verfällt), ein weggefallenes macht einen geprüften frei;
  Verlaufseintrag `gates-changed`, Benachrichtigung an Empfänger, Auftraggeber und Prüfer.
  Nimmt das Buch gerade nichts an, wird die Neubeurteilung vorgemerkt und nach dem nächsten
  gelungenen Speichern nachgeholt; Freigabe und „ausgeliefert“ prüfen die Tore zudem selbst
  (`gates-open`). Ein Buch ohne `awaitingSubmission` bekommt den Halt beim Laden aus dem Verlauf.
  Benachrichtigungen entstehen im Kern, immer einzeilig. Die Schlüssel unter „Wartet auf Sie“
  sind maskiert (ein `|` in Kennung, Tor oder Profil zerlegt keinen, D6).
- **Zweite Nachbesserung** (E1 bis E10): `reevaluate` hält die Grenzen wie jeder Handgriff (jenseits
  der halben Reserve gibt der Auftrag eigene alte Urteile und Verlaufseinträge ab, zuletzt den neuen
  Eintrag; auf das Byte voll bleibt er stehen, `gates-open` schützt; dasselbe am Achtel über dem
  Anteil des Knotens). Eine Sackgasse gibt es nicht (gemessen, G9, H8):
  Rücknahmen, zurückziehen und ausliefern gehen auch an der Grenze. Reihenfolge beim Platzschaffen:
  `Book::closedInOrder`. Ein Eintrag `gates-changed` trägt in der Auskunft `by: "system"`. Beim Laden fällt
  `release-approved` ohne passende Freigabe auf `approved`. `commitReportedBefore` sagt, wann ein Urteil
  die Vorlage nennen muss. Eine Notiz, die nicht ankommt, zählt `McpServer::noteDroppedNotice` je
  Auftrag und Empfänger. Ereignisse geschlossener Quellen gelten je Ereignis nach seinem Platz.
  Prüfer am Projekt sehen Familien-Aufträge an ihren Coordinator nicht.
- **Familie** (Stufe 5, QTMUX-170): Ein Auftrag des Meta-Coordinators hängt an der Familie und hat
  keine Tore; frei gibt ihn nur der Mensch (über dem Meta-Coordinator steht kein Agent). Prüfer an
  der Familie urteilen über die Aufträge ihrer Projekte (`gateJudges`: jeder passende darf, ein Urteil
  genügt; leer = Tor unbesetzt). `partOf` verbindet den Teil im Projekt mit dem Familien-Auftrag, ohne
  dass ein Recht daran hängt. **Fertig ist er erst, wenn jeder Teil ausgeliefert oder zurückgezogen
  ist** (`Book::openPartsOf`): Bis dahin lehnen Fertigmeldung, Freigabe und „ausgeliefert“ mit
  `parts-open` ab, auch für den Menschen; ohne Teile geht es sofort. Zurückziehen geht immer, die Teile
  laufen dann in ihrem Projekt weiter. Eine Sackgasse gibt es nicht, auch nicht nach Familienwechsel,
  neuem Coordinator oder gelöschtem Projekt (`partsLeaveNoDeadEnd`). `noticeFor` nennt den Knoten, wenn der Empfänger nicht dort sitzt.
  Wem ein Auftrag heute gehört, sagen `holdsRecipientSeat` (Platz und Rolle beim Vergeben,
  `Task::recipientRole`) und `assignersToday` (der ursprüngliche Auftraggeber oder wer seinen Platz
  hält, nie der Empfänger); `releaseApprovers` nimmt beide immer aus.
  `task_assign` prüft zuerst, ob der Aufrufer an den Empfänger vergeben darf, mit derselben Regel für
  eine Sitzung, die es nicht gibt (sonst verriete der Grund, ob eine verborgene existiert).
  Die Regeln für den Aufbau stehen in `core/FamilyRules` (Namen eindeutig, ohne Rücksicht auf Groß-
  und Kleinschreibung); die Anbindung ist `viewmodels/FamilySetup` (`createFamily`, `renameFamily`,
  `planMove`, `moveProject`). `planMove` sagt vor dem Wechsel, was er für offene Aufträge heißt
  (verwaist, andere freigebende Stelle, Tor ohne Prüfer); `moveProject` verlangt dessen Abdruck und
  lehnt ab, wenn sich seither etwas geändert hat, auch nach einem Hin- und Rückwechsel
  (`HierarchyStore::revision`). „Gelungen“ melden `FamilySetup` und `RoleSetup` nur, wenn gespeichert
  ist: `HierarchyStore::commit` schreibt zuerst und übernimmt den Stand erst danach (H5, J4). **Wege:**
  „Familie anlegen …“ (Menü Ansicht, Befehlspalette, Übersicht) · Kontextmenü am Projekt, in Leiste und
  Übersicht dasselbe (`qml/sidebar/NodeContextMenu.qml`, Untermenü `qml/Ui/ProjectFamilyMenu.qml`) ·
  am Kopf und Rahmen der Familie „Projekte zuordnen …“, „Umbenennen …“, „Familie auflösen …“ · Projektkarte
  in den Rahmen ziehen oder heraus auf „Ohne Familie“ (das Ziel steht nur während des Ziehens da).
  `qml/dialogs/FamilyDialog.qml` hat zwei Ansichten: Name und Projekte zum Ankreuzen (`planFamily`/
  `applyFamily`, ein Speichervorgang oder keiner) und ein Projekt in eine andere Familie (`planMove`/
  `moveProject`). Menü und Ziehen laufen durch `window.moveProjectToFamily`: Meldet `planMove`
  `affected` (offene Aufträge betroffen), fragt der Dialog vorher, sonst geschieht es sofort mit einem
  Hinweis. **Auflösen** (`planDissolve`/`dissolveFamily`, Rückfrage in `ProjectDeleteDialog.qml`): Projekte
  bleiben, Sitzungen an der Familie verlieren Rolle und Platz und laufen weiter, offene Aufträge der
  Familie werden zurückgezogen und stehen einzeln in der Rückfrage. ⚠️ Der Rückzug ist nötig:
  `Hierarchy::removeFamily` ließe sie offen im Buch stehen, ohne Knoten und nirgends sichtbar. 🔑 Erst
  das Buch, dann der Aufbau: Bricht es dazwischen ab, steht die Familie noch da, ihre Aufträge sind
  zurückgezogen, und der Handgriff lässt sich wiederholen. Scheitert ein Schritt, bleibt der Dialog offen
  und nennt, was offen, was schon zurückgezogen und was davon noch nicht gespeichert ist. Ohne gelesenes und beschreibbares Buch gibt es
  keine Rückfrage, auch wenn es leer aussieht. Tests:
  `test_taskbookfamily`, `test_familyrules`, `test_familysetup`, `test_mcptaskbook` (`familyWay`,
  `unrelatedFamilyChangesNothing`).
- **Was ausgeliefert wird** (R3-8, `taskbook::Shipment`, `Op::DescribeShipment`): Art aus fester Liste
  und kurzes Ziel, gesetzt mit der Meldung zur Prüfung oder allein. Freigegeben wird genau die Angabe am
  Auftrag (`OpArgs::shipment`, sonst `shipment-unseen`), eine Änderung danach lässt die Freigabe
  verfallen, die Tore gelten weiter. `shipmentText` sagt ohne Angabe „nicht angegeben“; so steht es in
  jeder Auskunft, in der Bitte um Freigabe und in den Dialogen „Auslieferung freigeben“ und „Auftrag
  beenden“. Die Angabe steht in deren Schlüsseln: Ändert sie sich, gilt ein offener Dialog nicht mehr. Regeln und Felder: `docs/MCP.md`.
- **Projekt löschen** (`viewmodels/ProjectSettingsSetup`: `planRemove`,
  `removeProject`, gleiche Bestätigung am Stand): Die offenen Aufträge des Projekts und die der Familie
  an seinen Coordinator werden zurückgezogen, die Beteiligten bekommen Bescheid; Sitzungen laufen ohne
  Rolle weiter. Das Zurückziehen hängt an `TaskBookStore::reevaluate`: Es gilt auf jedem Weg, auf dem ein
  Projekt verschwindet, auch wenn es erst beim nächsten Start fehlt (QTmux endete zwischen den beiden
  Dateien) oder das Buch gerade nichts annahm. Nur wenn der Aufbau nicht gelesen werden konnte (fehlt,
  kaputt, neuere Fassung), bleiben die Aufträge stehen, und `tasksWithoutProject` nennt sie. In der
  Oberfläche gibt es genau einen Weg: „Projekt löschen …“ (Rechtsklick auf den Projektkopf der
  Seitenleiste oder die Karte der Übersicht) öffnet `qml/dialogs/ProjectDeleteDialog.qml` mit dem Text
  aus `planRemove`. Tests: `test_projectsettingssetup`, `test_taskbookstore`.
- **Grenzen** (`taskbook::limits`): Titel 512, Verweis 4096, Befund 8192, Begründung 4096
  Zeichen; je Auftrag höchstens 200 Einträge im Verlauf (ältere fallen weg und werden gezählt);
  höchstens 2000 offene Aufträge und 400 je Projekt bzw. Familie (`node-full`; ein Fünftel, damit
  ein volles Projekt den übrigen Platz lässt), 1000 geschlossene (die ältesten fallen weg, offene
  nie); Datei höchstens 8 MB. Was wächst, endet für die üblichen Handgriffe bei 7,5 MB
  (`book-full`), und ein Projekt bzw. eine Familie belegt höchstens ein Viertel, 2 MB
  (`node-full`). Das letzte Sechzehntel bleibt den Handgriffen, die das Buch leeren (zurückziehen,
  als ausgeliefert melden; ohne Grenze des Knotens). Was einschränkt (zurückgeben, Ausnahme
  ablehnen, beanstanden), sperrt ein volles Projekt nie, legt aber auch keinen Text grenzenlos
  ab: Passt es nicht, geht es ohne den Text des Aufrufers (`textDropped`), innerhalb der halben
  Reserve und eines Achtels über dem Anteil des Knotens. Ist auch das verbraucht (andere können
  es aufbrauchen), gibt der Auftrag Eigenes ab, bis er nicht mehr wächst: Urteile über frühere
  Meldungen, dann die ältesten Verlaufseinträge (gezählt in `historyDropped`); ein Rest bei kurzem
  Verlauf darf bis an die harte Grenze. So gehen sie auch an der Grenze, ohne dass die Datei je
  größer wird als das, was der nächste Start liest. Bevor das Buch ablehnt, fallen die am längsten
  abgeschlossenen Aufträge weg (bei der Grenze eines Knotens zuerst dessen eigene); offene nie.
  Was schrumpft, geht immer. `saveNow` schreibt zur Sicherheit nie mehr als die Lesegrenze (D4,
  Sicherheitsprüfung).
  Ein Auftrag wird beim Abschließen gekürzt: Er behält die letzten 20 Verlaufseinträge (der Rest
  wird gezählt), nur die Urteile über seinen letzten Commit, und Befunde und Begründungen auf 512
  Zeichen. Ein erneutes Urteil derselben Sitzung über dasselbe Tor und denselben Commit ersetzt das
  vorige; an der Grenze von 256 Urteilen fällt nur eines über einen alten Commit weg, sonst wird
  abgelehnt (es verdrängt nie das Urteil einer anderen Sitzung über den gemeldeten Commit).
  Die Größe des Buchs wird je Änderung um den geänderten Auftrag fortgeschrieben (`Book::bytes`,
  einmal beim Laden ganz gerechnet); eine Änderung kopiert und serialisiert das Buch also nicht.
  Geschrieben wird es weiter ganz, gebündelt nach 2 s. Gemessen am vollen Buch (6,7 MB, 2000 offene
  und 1000 abgeschlossene Aufträge, Test `fullBookChangeCost`, Release, macOS, 2026-12-22): eine
  Änderung im Mittel 0,09 ms (höchstens 0,16 ms; vorher rund 110 ms, weil jede Änderung das ganze
  Buch zur Größenprüfung serialisierte), Laden rund 190 ms, Speichern rund 150 ms. Verwaiste Verweise
  (Sitzung ohne Zugehörigkeit, Projekt gelöscht) werden gekennzeichnet (`orphans`), nie gelöscht.
- **Ablage** (`core/TaskBookStore`, `taskbook.json` je Profil): Muster `HierarchyStore`
  (`safefile::read`; atomar, verzögert, beim Beenden). D5: Ein Buch, das sich nicht speichern
  lässt, nimmt keine Änderung an (`book-unavailable`, auch für den Menschen): kaputt, fremd, aus
  einer neueren Fassung, zu groß oder keine reguläre Datei, dann wird die Datei auch nie
  geschrieben. Die Zählung beginnt so nie neu, solange das alte Buch daliegt; abweichend vom
  Bestand legt das Buch darum keine Sicherung an und arbeitet nicht leer weiter. Scheitert ein
  Schreiben, gilt dasselbe, bis ein erneuter Versuch gelingt (alle 5 s oder über „Erteilen“ am
  Eintrag `book` unter „Wartet auf Sie“, der den Grund nennt, `TaskBookStore::problem`).
  Benachrichtigungen gehen erst nach gelungenem Schreiben hinaus. Die Änderung, bei der das
  Schreiben scheitert, bleibt im Speicher angenommen: Das verzögerte Schreiben erfährt erst
  danach davon.
- **MCP:** sechs Werkzeuge, Fehlerform und Zustellung in MCP.md, „Auftragsbuch“.
  Zugestellt wird über das Signal `TaskBookStore::noticesRaised`, gleich ob ein Agent über MCP
  oder der Mensch an der Oberfläche gehandelt hat (`McpServer::watchTasks`).
- **„Wartet auf Sie“ und Kacheln** (`viewmodels/TaskBoard`, ohne Oberfläche): drei Fälle —
  erbetene Ausnahme, Auslieferung, die nur der Mensch freigibt (Regel „nur der Mensch“ oder
  niemand über dem Auftraggeber), unbesetzte Stelle (Projekt mit Beteiligten, ohne Coordinator;
  nur „Später“). Der Mensch handelt als `Caller::human()`, die Regeln prüft das Buch; ein Schlüssel,
  der nicht mehr wartet, handelt nicht. „Später“ gilt bis zum nächsten Start. Kachel je Sitzung:
  der zuletzt geänderte offene Auftrag mit Zustand und Toren, ab fünf Toren die Zählform.

### Übersicht, Dialog „Rolle und Zugehörigkeit“, Rollenfarben (QTMUX-168, Stufe 3, Teil A)

- **Farbrollen** (`Theme.roleMeta/roleCoordinator/roleWorker/roleReviewer/roleTester`,
  `Theme.roleColor(schlüssel)`): je ein fester Hell- und Dunkelwert aus dem Entwurf, nicht aus
  dem Farbschema abgeleitet (wie die Statusrollen, QTMUX-142). Das Rollenzeichen
  (`qml/Ui/RoleGlyph.qml`) ist EINE Komponente mit QtQuick.Shapes, Rolle immer Zeichen **und**
  Farbe, nie Farbe allein. `test_themeroles` friert vorher alle bestehenden Theme-Werte ein
  (`tests/data/theme-values.txt`) und misst den Kontrast der Rollenfarben gegen beide Designs.
- **Viewmodel** (`viewmodels/RoleOverview`): liest den Aufbau (`structure()`: Familien mit
  Projekten, lose Projekte, Sitzungen ohne Projekt, Verwaiste), prüft eine Änderung vorab
  (`dropCheck` → `{allowed, text}` mit „Loslassen: …“ bzw. „Nicht möglich: …“) und schreibt sie
  (`assign`, Projekt umbenennen/entfernen; Familien benennt `FamilySetup` um). Die Regeln kommen
  aus `core/RoleAccess`, `Hierarchy` und `FamilyRules`; das Viewmodel formuliert nur. Was eine
  Rolle darf (`capabilities`), steht im Dialog. Rolle und Platz einer Sitzung liest jede Stelle
  (Übersicht, Seitenleiste, Flyout) über `MembershipInfo.h`; Test `overviewAndSidebarReadTheSame`.
  Kosten (60 Sitzungen, zehn Projekte, 20 Verzeichnisse, Debug): Öffnen rund 15 ms ohne QML,
  Verzeichnisse werden nur nach einer Änderung am Aufbau neu aufgelöst.
- **Dialog** (`qml/dialogs/RoleMembershipDialog.qml`, `openFor(uid, art, knoten, rolle)`):
  vorbelegt aus dem Ziehen oder leer (aktueller Knoten). Gesperrte Rollen bleiben sichtbar und
  nennen den Grund. Fremder Text (Sitzungs- und Projektnamen) nur als `Text.PlainText`. Vor dem
  Übernehmen nennt der Dialog, welche offenen Aufträge zurückbleiben (`consequences`, dieselbe
  Regel wie beim Wechsel der Familie: Ein Auftrag gehört zu Knoten UND Rolle); ändert sich die
  Antwort, während er offen ist, zeigt der erste Klick sie nur. Ändert jemand anderes die
  Zugehörigkeit oder endet die Sitzung, sperrt er sich mit einem Satz („Neu laden“).
  🔑 Ein neuer Titel der vorgesetzten Sitzung beginnt die Sperrzeit nicht (QTMUX-264): Verglichen wird
  `capabilityState`, dieselbe Rechnung wie der Text (`capabilities`), nur mit der Kennung statt dem Namen.
  **Wegweiser:** Beim Reviewer steht unter dem Prüfprofil, wo Profile herkommen. An einem Projekt führt
  „Projekteinstellungen …“ zum GEWÄHLTEN Projekt; der Rollen-Dialog schließt so lange und kommt mit `resume()` auf
  demselben Stand zurück (nicht mit `openFor`, das eine fremde Änderung von unterwegs still übernähme). An einer
  Familie gelten die Profile aller ihrer Projekte; dort steht nur der Satz, kein Knopf. An einem Projekt sagt eine
  Zeile unter den Rollen, wie man zum Meta-Coordinator kommt: Familie wählen oder, gibt es keine, anlegen.
- **Die Übersicht bleibt, wo man hingerollt hat** (QTMUX-220). 🔑 Ein `Repeater` über einem Array baut bei EINER
  Änderung alle Delegates neu: Die Fläche wurde kurz niedriger und sprang nach oben, der Fokus war fort. Listen, deren
  Einträge sich im Betrieb ändern, hängen darum an `KeyedListModel` (`keys` nennt die Kennung, `items` die Liste); ein
  Eintrag behält sein Delegate. Kommt darüber etwas dazu oder fällt weg, rollt `ScrollKeeper` um denselben Betrag mit,
  soweit die Höhe reicht; ganz oben bleibt der Anfang stehen. 🔑 Eine neue Karte liegt bis zum
  nächsten Bild auf (0,0) ihres Layouts; eine zweite Änderung davor sucht darum keinen neuen Halt, sondern nimmt die Lagen
  von vorhin. ⚠️ `Flickable` rundet eine krumme Rollstelle selbst auf ganze Punkte, sobald sich die Höhe des Inhalts ändert;
  das gilt dem Halter nicht als Rollen (sonst ließ er mitten in der Änderung los). Solange gerollt wird, übernimmt die Übersicht nichts und holt
  es danach in einem Schritt nach. Belege: `test_keyedlistmodel`, `test_roleui` (`overviewStaysWhereItIsScrolled` und folgende).
- **Übersicht** (`qml/overview/OverviewView.qml`, Teile daneben): ein `Loader` in `Main.qml`
  über der Terminalfläche, `active` nur solange sie offen ist. Die Terminals bleiben, wo sie
  sind; nach dem Schließen bekommt das aktive Pane den Fokus zurück. Gemessen (E2E mit echten
  Tasten- und Mausereignissen, eigene Testinstanz): Fokus vorher und nachher dasselbe
  `TerminalItem`, Bildschirmtext gleich, Bild der Terminalfläche 0 Pixel Abweichung, auch nach
  einer Rollenzuweisung per Ziehen und Dialog. Öffnen: Ansicht ▸ Übersicht, Befehlspalette,
  ⌘⇧H / Strg+Umschalt+H (`actOverview` in `HotkeyRegistry`, Entscheid 11: nicht Strg+Umschalt+O,
  das teilt). Esc bricht zuerst ein Ziehen ab, leert dann den Filter, schließt dann.
- **Ziehen:** eine Sitzungskarte auf ein Projekt, eine Familie oder „Ohne Projekt“, oder ein
  Rollenzeichen auf eine Karte. Während des Ziehens fragt jedes Ziel `dropCheck`; der Satz
  steht am Ziel **und** unter dem Mauszeiger (verboten in `Theme.danger`). Loslassen auf ein
  erlaubtes Ziel ändert nichts, sondern öffnet den Dialog vorbelegt — geschrieben wird erst
  mit „Übernehmen“. Ohne Ziehen erreichbar: Rechtsklick, Menütaste oder Umschalt+F10 auf einer
  Karte öffnen denselben Dialog; Enter oder Klick öffnet das Terminal der Sitzung
  (`openSessionById`: Fenster und Pane; ein gezoomtes anderes Pane wird entzoomt).
- **Seitenfeld „Wartet auf Sie“** (`qml/overview/WaitingPanel.qml`): Datenquelle als Eigenschaft
  `source` (Schnittstelle von `TaskBoard`), eigener leerer Zustand. Schlüssel kommen nur aus
  `waiting()`; ein veralteter wird vom Buch abgelehnt, das Feld zeigt den Satz und liest neu.
  Über Ausnahme und Auslieferung entscheidet der Mensch in einem Dialog, den „Prüfen …“ öffnet
  (nächster Punkt); „Später“ im Feld räumt nur das Feld auf.
  „Rolle zuweisen …“ einer unbesetzten Stelle setzt nur den Filter auf Projekt oder Familie. Ließ
  sich das Auftragsbuch nicht speichern, steht das hier mit „Erneut speichern“. Einen Auftrag, dessen
  Projekt fehlt und den QTmux nicht selbst zurückziehen konnte, beendet der Mensch hier („Beenden …“,
  derselbe Dialog wie an der Auftragsliste).
- **Dialoge „Auslieferung freigeben“ und „Ausnahme von der Prüfkette“**
  (`qml/dialogs/TaskDecisionDialog.qml`, Daten `TaskBoard::details(key)`): Sie nennen Auftrag, Commit,
  Prüfschritte (`TaskChecks`) mit Stand, Prüfer, Zeit, Befund und aufklappbarer Prüfanweisung bzw. Bittsteller und Begründung. **Kein Standardknopf**, anders als
  in den übrigen Rollen-Dialogen: Der Fokus startet auf „Später“, Enter löst nur den Knopf mit Fokus
  aus, der Hauptknopf ist bis zum Häkchen gesperrt. „Zurückweisen …“ und „Ablehnen …“ führen zu einem
  zweiten Schritt mit freiwilliger Begründung (kurz gesperrt, damit ein Doppelklick ihn nicht trifft).
  🔑 Entschieden wird, was dasteht: Der Schlüssel trägt Commit und Nummer der Meldung. Wartet genau
  dieser Eintrag nicht mehr, sagt der Dialog es, sperrt sich und behält den alten Stand im Bild. Ändert
  sich nur ein Prüfschritt, zeigt er es und verlangt das Häkchen neu. „Später“ im Dialog schließt nur, der
  Eintrag bleibt im Feld. „Was ausgeliefert wird“ gehört zum Schlüssel wie der Commit.
- **Prüfschritte am Auftrag** (QTMUX-187, `qml/overview/TaskChecks.qml`, Daten `TaskBoard::checks`): Stand mit Zeichen und Wort,
  wer und wann, Befund, Prüfanweisung zum Aufklappen (die, nach der geurteilt wurde, sonst die heutige). Unter „Wartende
  Prüfungen“ klappt je Auftrag die Liste auf; dieselbe steht im Dialog darüber, und ohne Aufklapper im Flyout einer
  eingeklappten Kachel (dann 320 px breit): Es schließt, sobald die Maus die Kachel verlässt. 🔑 Was offen ist, merkt sich das
  Seitenfeld, nicht die Zeile: Sie kommt und geht mit ihrem Auftrag.
- **Offene Aufträge** (`qml/overview/TaskList.qml`, `TaskBoard::openTasks`): an Projektkarte und
  Familienrahmen, aus dem Auftragsbuch. Die Liste nennt auch den zweiten Auftrag einer Sitzung und
  den verwaisten („niemand“); eine Kachel zeigt je Sitzung nur einen und nie einen verwaisten.
  „Beenden …“ öffnet `qml/dialogs/TaskCloseDialog.qml`: Der Mensch zieht zurück oder meldet, nach
  freigegebener Auslieferung, „ausgeliefert“. Der Schlüssel trägt Zustand, Commit und Vorlage; ein
  anderer Stand wird abgelehnt.
- **Fokus und Kürzel** (`qml/overview/OverviewFocusGuard.qml`): Solange die Übersicht offen ist,
  gehört die Tastatur ihr, einem Dialog, dem Befehlsfeld oder der Menüleiste; von überall sonst
  holt die Wache sie zurück, und `focusActivePane()` gibt an sie ab. Kürzel, Menüpunkte und Knöpfe,
  die auf das verdeckte Terminal wirkten, sind gesperrt; in der Befehlspalette steht nur, was dafür
  ausdrücklich gekennzeichnet ist. Test `test_overviewmain` am echten `Main.qml`.
- **Schmal** (unter 720 px Fläche; das Hauptfenster hat keine Mindestbreite, die Seitenleiste nimmt
  bis 420 px): „Wartet auf Sie“ liegt ausklappbar über der Fläche (Knopf mit Zahl), die
  Werkzeugleiste hat zwei Zeilen, der Dialog wird schmaler. Geprüft bis 320 px, auch mit sehr
  breiter Schrift (`overviewWideFontStaysInside`).
- **Layout:** Familienrahmen nur bei vorhandener Familie; Linien nur für „steuert“ (Meta-Coordinator
  zu den Projektspalten, Coordinator zu sichtbaren Untergebenen). Zoom 50–150 % skaliert die
  Leinwand, nicht das Seitenfeld. 🔑 **Eine `RowLayout` aus Wiederholungen hat als Mindestbreite
  die Summe ihrer Kinder** und schiebt eine `ColumnLayout` fester Breite über ihren Rand
  (gemessen: Rollenzeile 794 px Mindestbreite in einer 512 px breiten Spalte, die Karten liefen
  unter das Seitenfeld). Umbrechende Zeilen sind darum `Flow`s; Test
  `overviewNarrowStaysInside` misst die rechten Kanten bei 860 px Fensterbreite, auch bei 150 %.
- **Nicht umgesetzt:** der Filter „nur, was wartet“ und „Projekt anlegen“ aus der leeren Übersicht
  (ausgegraut, `createProjectEnabled`; der Weg ist Ansicht ▸ Projekt anlegen …).

### Seitenleiste mit Aufbau (QTMUX-168, Stufe 3, Teil B)

- **Anzeige-Modell** `viewmodels/SidebarModel` zwischen `WindowModel` und der Liste. An
  `WindowModel` ändert es nichts (gespeicherte Reihenfolge, `list_windows`). **Ohne Aufbau ist es die
  Identität**, die Leiste bleibt pixelgleich (`withoutStructureTheSidebarIsUnchanged` zeichnet die
  alten Dateien aus `tests/data/sidebar-ohne-aufbau` daneben), und niemand fragt das Auftragsbuch
  (`hasStructure` ist der eine Schalter; Zähler `TaskBoard::queryCount`). Änderungen gehen als kleinste Zahl Verschiebungen
  hinaus, nie als Zurücksetzen; Eigenschaftsprobe `randomSceneLosesNothing`.
- **Platz eines Fensters:** Die erste Sitzung in Pane-Reihenfolge mit einer Zugehörigkeit
  entscheidet, nicht die aktive (sonst spränge die Kachel beim Pane-Wechsel). 🔑 **Für diese
  eine Sitzung spricht die ganze Kachel** (`speakerSid`, `details`): Rolle, Titel, Nummer,
  Verzeichnis, Branch, Auftrag, Tore, Fortschritt, Projektzeile, Tooltip, Flyout und was das Ziehen
  umhängt. Panes mit anderer Rolle, anderem Knoten oder eigenem Auftrag zählt „+n“, der Tooltip
  nennt sie je Zeile. Aufmerksamkeit, Laufzustand und Warteschlange gelten weiter für alle Panes.
  Ohne Platz im Aufbau spricht wie immer das aktive Pane. Reihenfolge: ohne Projekt wie bisher mit Gruppen · je Familie ihre eigenen Sitzungen, dann
  ihre Projekte · Projekte ohne Familie. Im Projekt steht der Coordinator oben, die übrigen
  eingerückt. Die Gruppe bleibt gespeichert, wirkt im Projekt aber nicht. 🔑 Hinein kommt ein Fenster
  im Projekt oder an einer Familie auf keinem Weg (`SidebarModel::groupLock` als Regel in
  `WindowModel::setWindowGroup`, die den Grund zurückgibt: Menüs gesperrt mit Satz, Palette als Toast,
  MCP als Fehler mit festem Satz); heraus geht es über MCP, in der Oberfläche ruht sie. `groups()` nennt nur sichtbare Gruppen, und beim Umsortieren vererbt eine ruhende Gruppe sich nicht. Familien und
  Projekte ohne Fenster haben einen Kopf an ihrem Platz (`heads`, hinter der letzten Kachel
  `trailingHeads`), sonst wären sie kein Ziel; ein Knoten, den es nicht gibt, zählt als „ohne Projekt“.
- **Ein Name je Sitzung** (`SessionModel::displayName`, Regel aus `SidebarModel::nameOf`): der ihres Fensters
  wie an der Kachel, bei mehreren Panes „Fenster · Titel“. Übersicht, Rollen-, Projekt- und Auftragsdialoge und
  „Wartet auf Sie“ lesen ihn dort. Beim Titel der Sitzung bleiben bewusst die übrigen Panes im Flyout
  (`details().others`), der Wiederherstellungsbericht und MCP (`title`, der Fenstername steht getrennt).
  Der Rollensatz zählt gegen vorhandene Fensternamen hoch (`roleset::nameSessions`).
- **Köpfe** (`SidebarNodeHeader.qml`): Zähler, Einklappen (Einstellung `sidebar/collapsedNodes`),
  „wartet“ (nächster Punkt). Wird ein Fenster darin aktiv, klappt nur sein Weg auf. Umsortieren
  im Knoten merkt sich `sidebar/nodeOrder`. Strg+1…9 und Weiterschalten folgen der Reihenfolge
  der Leiste von oben nach unten. Fenster unter einem eingeklappten Kopf zählen mit (die Ziffer eines
  Fensters ändert sich also nicht durchs Einklappen); wer eins ansteuert, klappt dessen Weg auf.
- **Ohne Maus:** Befehlspalette ▸ „Seitenleiste mit der Tastatur bedienen“ (`enterNavigation`). ↑/↓,
  Pos1/Ende gehen über Köpfe und Kacheln, ← klappt einen Kopf zu bzw. geht zum Kopf darüber, → klappt
  auf bzw. geht hinein, Enter/Leertaste öffnet das Fenster, Menütaste/Umschalt+F10 das Kontextmenü an
  der Zeile, Esc führt zurück ins Terminal. Ein Klick in die Leiste lässt die Tastatur im Terminal.
- **Kürzel in Kontextmenüs (QTMUX-228):** Ein Eintrag nennt das eingestellte Kürzel nur, wenn es in diesem Augenblick dasselbe
  täte. „Fenster schließen“ trägt darum ⌘W / Strg+W nur an der aktiven Kachel, bei einem einzigen Pane und geschlossener
  Übersicht; „Übersicht öffnen“ sein Kürzel, solange sie zu ist. Entschieden wird das in `Main.qml` (`closeShortcut`,
  `overviewShortcut`), die Menüs zeigen es nur.
- **„Verschieben nach“** im Kontextmenü der Kachel ist der zweite Weg neben dem Ziehen: dieselbe
  Vorabprüfung (gesperrte Ziele stehen grau da) und derselbe Dialog, geändert wird erst dort.
- **Gruppe oder Projekt:** Beide dürfen gleich heißen. Sobald die Leiste Projekte zeigt, trägt der
  Gruppenkopf das Wort „Gruppe“ (`named`), der Projektkopf sein Kürzel im Kästchen (`nodeBadge`, dasselbe
  wie in der schmalen Leiste); Tooltip und Vorleser sagen „Projekt …“ bzw. „Familie …“. Ohne Projekte
  bleibt die Leiste, wie sie war. Eine Gruppe zuzuweisen öffnet nie einen Dialog.
- **Dreiecke der Köpfe** (`qml/Ui/FoldTriangle.qml`, QTMUX-257): gezeichnet, lange Seite 10 px (schmale Leiste 8), auf und zu
  auf demselben Platz. Der Aufklapper der Prüfanweisung (`TaskChecks.qml`) bleibt ein Schriftzeichen: Er ist Teil eines
  umbrechenden Knopftextes.
- **Vorschlag zu einem vorhandenen Projekt** (`joinProjectId`, `RoleSetup::joinTarget`): Arbeiten seine
  Sitzungen in genau einem Projekt, sonst: heißt ein Projekt genauso (ohne Groß/klein), dann sagt das Band
  „Passt zu Projekt: …“, und der Dialog fügt Verzeichnisse und Sitzungen dort hinzu. Ohne das Häkchen
  entsteht wie sonst ein neues Projekt. Eine Sitzung mit Zugehörigkeit bleibt, wo sie ist.
- **Band „Projekt erkannt“** (`ProjectHint.qml`): × blendet die genannten Vorschläge bis zum nächsten
  Start aus, im Dialog stehen sie weiter. Mit `suggestMode` „never“ kommt das Band auf keinem Weg,
  auch nicht, nachdem „Projekt anlegen …“ neu gezählt hat. „Nicht mehr vorschlagen“ merkt sich bei
  einer Gruppe deren **Namen**: Umbenannt gilt sie als neue Gruppe und wird wieder vorgeschlagen.
- **„Wartet auf Sie“ ist überall dieselbe Liste** (`TaskBoard::waitingAll`): Ausnahme, Auslieferung,
  unbesetzte Stelle. Die Kachel nennt, was an einer Sitzung ihres Fensters hängt, über alle Panes
  (`details().wait`, fremdes Pane als „#7 A-2“); der Kopf zählt jeden Eintrag seines Knotens und
  seiner Fenster einmal (`waiting`), eingeklappt immer, offen nur, wenn einer an keiner Kachel
  steht (unbesetzte Stelle, Sitzung läuft nicht). „Später“ räumt nur das Seitenfeld auf, das die
  Zahl der zurückgestellten nennt. Ein gesperrtes Auftragsbuch gehört zu keinem Knoten und steht
  nur im Seitenfeld. Getrennt davon: „● n“ am eingeklappten Kopf = Sitzungen, die sich melden.
- **Kachel:** Rollenstreifen und Zeichen, Kennung und Stand des Auftrags mit Toren
  (`TaskBoard::tileFor`, nur Aufträge, die die Sitzung heute führt; ein verwaister bleibt im Buch;
  je Tor ein Zeichen, der Tooltip nennt jedes Tor mit Zustand; Fertiges trägt ✓, fett ist davon nur „darf ausliefern“),
  Fortschritt aus OSC 9;4 (auch ohne Aufbau, für die Sitzung, für die die Kachel spricht). Unter 200 px
  entfallen im Aufbau die Pane-Zahl und das „×“ ohne Zeiger, damit der Name Platz behält. Ohne
  Angabe wird nichts gezeichnet.
- **Ziehen** auf einen anderen Kopf fragt dieselbe Probe wie die Übersicht (`dropCheck`); erlaubt
  öffnet den Dialog vorbelegt, verboten nennt den Grund. Hat das Fenster mehrere Panes, sagt der
  Dialog, welche Sitzung umgehängt wird und welche bleiben (`moveNote`). 🔑 Das Ziel bestimmt der Mauszeiger, nicht
  die (an den Rand geklemmte) Kachel, und der Satz steht an fester Stelle: Ein Satz am Ziel verschöbe
  das Ziel unter der Maus. Das Urteil steht nie nur in der Farbe: „✓“ oder „✕“ vor dem Satz, dazu
  der Zeiger „nicht erlaubt“; in der schmalen Leiste steht der Satz rechts daneben. **Esc bricht das
  Ziehen ab** (auch das einer Gruppe); das Kürzel gilt nur, solange gezogen wird, sonst gehört Esc
  dem Terminal. Rückt das aktive Fenster an einen eingeklappten Knoten, klappt dessen Weg auf.

### Gespeicherte Sicht (QTMUX-210)

Eine Sicht hält Fenster, Bereiche und Rollen unter einem Namen fest. Das Speichern und Wiederherstellen beim Neustart ist
davon unberührt. Als Datei gesichert, geht sie auch auf einen anderen Rechner.

- **Oberfläche:** „Sicht speichern …“ und „Sichten …“ im Menü „Ansicht“ und in der Befehlssuche, ohne Kürzel und bewusst ohne
  MCP-Werkzeug: Das ist Sache des Menschen. Die Entscheidungen trifft `viewmodels/SavedViews`; `Main.qml` liefert die Fenster
  und die Einstellungen, die gerade gelten (`savedState()`; ⚠️ `Settings` schreibt verzögert, darum nicht aus `QSettings`),
  und legt Sitzungen mit derselben Funktion an wie der Neustart (`_createSessionFromCfg`). Ein neuer Schlüssel `window/…`
  der Sicht gehört auch in `savedState()`, sonst wird `test_viewsmain::windowSettingsAreLive` rot.
- **Vorschau und Stempel:** `preview` rechnet, was geschähe, und gibt einen Abdruck davon mit. `restore` rechnet neu und
  handelt nur bei gleichem Abdruck; sonst kommt die neue Vorschau mit einem Satz. Der Abdruck deckt Plan, Gründe,
  Einstellungen, Ansicht und Aufbau, nicht die Zeit.
- **Wiederherstellen ergänzt nur.** Läuft eine Sitzung noch, bleibt ihr Fenster, wie es ist; ihre fehlenden Nachbarn bekommen ein
  eigenes. Die Zugehörigkeit steht vor dem Start fest, damit der Agent mit seinem Rollenbrief beginnt; entsteht die Sitzung
  nicht, geht sie wieder. Ein gescheiterter Schritt steht im Bericht, die übrigen laufen weiter.
- **Einstellungen:** Aussehen und Bedienung kommen mit einem Häkchen (vorab an, Unterschiede stehen darunter). Was den
  Menschen schützt (`isProtection`), steht einzeln da, vorab aus. Gespeichert werden auch die festen Vorgaben
  (`settingsToSave`), sonst käme eine später geänderte nicht zurück. ⚠️ Nie geänderte Tastenkürzel stehen nicht in der Sicht.
  Eigene Farbschemata sind eine Liste und kommen nur dazu: Keines von heute geht verloren. Trägt eines der Sicht einen schon
  vergebenen Namen und andere Farben, kommt es als „Name (2)“, und war es dort gewählt, wird dieses gewählt. Gehört ein Kürzel der
  Sicht hier schon einer anderen Aktion, bleibt das heutige, und die Vorschau sagt es (der Import einer Einstellungsdatei prüft das nicht).
- **Ersetzen:** Die Frage „gibt es schon“ merkt sich den Abdruck der Datei (`ViewInfo::stamp`), `SavedViewStore::save` prüft ihn
  unmittelbar vor dem Schreiben. Hat ein zweites QTmux mit demselben Profil die Sicht inzwischen umbenannt, geändert oder gelöscht,
  wird nichts überschrieben und neu gefragt. Eine Sperre über Prozesse hinweg ist das nicht.
- **Gleiches Gespräch:** Wählt eine Startzeile ihr Gespräch selbst (`codex resume --last`) und hat eine zweite Sitzung mit demselben
  Agenten denselben Ordner, sagen Vorschau und Bericht, dass beide dasselbe bekommen können. Verhindern kann QTmux es nicht. Den Satz „Es läuft ein neues
  Gespräch“ zeigt der Bericht für solche Sitzungen nicht (`ownTalk`).
- **Ordner** fragt die Vorschau je Verzeichnis einmal, von oben nach unten: Ein fehlendes Laufwerk antwortet langsam (gemessen: 256 fehlende Ordner
  unter `/home` auf dem Mac, je einzeln gefragt, 3,8 s). Fehlt ein Ordner, fragt sie nach nichts darunter und
  merkt sich nur ihn: Ein Pfad darf gut 2000 Ordner tief sein, und je Stufe den ganzen Text gemerkt kostete er 8 MB. Bei einer Sicht
  von außen hört sie auf, wenn alles rund um die Ordner (Zerlegen, Fragen, Zusammenfassen) zwei Sekunden gebraucht hat, und lässt sie
  nicht wiederherstellen (`viewtravel::Folders`). `/net/…` gilt dort als Netzpfad (`reachesOut`): autofs hängte den genannten Rechner
  sonst schon bei der Frage ein. Verknüpfungen folgt sie dafür, ohne ihr Ziel zu
  fragen, auch `/proc/self/root`; ein solcher Ordner und jeder mit `..` gilt von außen als fehlend.
- **Datei:** „Als Datei sichern …“ und „Aus Datei einlesen …“ in „Sichten …“; dasselbe Format wie in der Ablage, lesbar nur für
  den Benutzer. Einlesen legt ab und tut sonst nichts; gibt es die Sicht oder den Namen schon, fragt der Dialog.
- **Von außen** ist eine Sicht mit fremder Kennung der Installation und jede eingelesene (`views/fromFile`), denn die
  eigene Kennung kann in jeder Datei stehen. Neu gespeichert ist sie wieder eine eigene. Von außen heißt: Die Vorschau nennt Programme,
  Startzeilen, SSH-Ziele, serielle Anschlüsse und Netzpfade im Wortlaut, und `restore` verlangt den Abdruck ein zweites Mal als Bestätigung
  (`choice.confirmed`). Der Dialog setzt ihn mit einem Häkchen, das erst geht, wenn alle Zeilen gezeigt sind; jede
  Änderung ergibt einen neuen Abdruck und nimmt es weg. Dasselbe Häkchen verlangt eine eigene Sicht nur für weniger Schutz und
  schwere Folgen. Im Abdruck steckt die ganze Datei, auch was niemand gewählt hat.
- **Verlauf von außen** läuft einmal durch ein Terminal ohne Sitzung (`harmlessHistory`): Eine Abfrage darin (`ESC[6n`) beantwortete QTmux
  sonst in die neue Shell. Der Rechnername steht bei `ssh` hinter `--`, sonst wäre `-oProxyCommand=…` eine Option.
- **Fehlende Ordner:** Regel „Anfang → neuer Anfang“ für alle Verzeichnisse, auch die der Projekte; die Datei bleibt, wie sie ist. Programme,
  Startzeilen und Schlüssel ändert QTmux nicht, sondern nennt sie. Macht eine Regel ein gewähltes Projekt zum Konflikt, ist es nicht mehr
  gewählt; ob alles Gewählte ganz dasteht, rechnet der Dialog aus den jetzigen Einträgen.
- **Aufbau und Rechte übernehmen:** je Familie und Projekt mit eigenem Häkchen, vorab aus; Unterschiede und Prüfanweisungen im Wortlaut, die
  Folgen für offene Aufträge mit den Sätzen der Projekteinstellungen. Reihenfolge: `commitSetup`, Stufe der Rechte, Sitzungen. Scheitert das
  Schreiben, geschieht gar nichts. Beim ersten Aufbau gilt „durchsetzen“ (`enforcesFirstSetup`), gleich was die Sicht sagt. Ein nicht
  gelesener Aufbau (`structureUnknown`) lässt nichts übernehmen.
- **Höchstlast** (macOS, Debug, `test_viewstravel::largestFile`): 256 Startzeilen voller `$(` 3,0 s, 1024 verschiedene fehlende Ordner 0,1 s,
  1024 Ordner mit je 4096 Zeichen Pfad 2,5 bis 3,1 s (Release 0,2 s) und 16 MB, 768 solche Verzeichnisse von Projekten 3,0 s (Release 0,2 s),
  300 Projekte 0,4 s je Vorschau. 1024 solche Startzeilen in Release 1,0 s. `splitWords` sucht darum nur dreimal vergeblich nach dem Ende einer Klammer.

- **Format** (`core/SavedView`, eine JSON-Datei je Sicht): Kennung, Name, Zeitpunkt, zufällige Kennung der
  Installation (nie der Rechnername), Fenster mit Teilungsbaum, je Bereich die Angaben aus
  `SessionModel::sessionConfig` als getypte Felder, Knoten und Rolle, dazu Ansicht, Einstellungen, Aufbau, Stufe der
  Rechte und Verlauf. ⚠️ Ein neues Feld in
  `sessionConfig` braucht einen Eintrag in `kTextFields`, sonst fehlt es in jeder Sicht;
  `test_savedview::sessionConfigTranslatesWithoutLoss` wird dann rot.
- **Eine Datei von außen ist eine Eingabe.** Größe und Klammertiefe werden geprüft, bevor `QJsonDocument` zerlegt.
  Falscher Typ, zu tief, zu viele, doppelte Kennung oder neuere Fassung lehnen die ganze Datei ab, das Ziel bleibt
  unverändert. Trägt dagegen ein Text, der wirkt (Pfad, Programm, Startzeile, Rechner), ein Steuer-, Format- oder
  Richtungszeichen, fällt nur diese Sitzung weg, beim Schreiben wie beim Lesen, und `Result::omitted` nennt sie: Ein
  Zeilenumbruch im Ordnernamen ist unter Unix erlaubt. Ebenso fällt ein Projekt weg, wenn eines seiner Verzeichnisse so ein
  Zeichen trägt; den Aufbau selbst lädt `Hierarchy::fromJson` damit weiterhin. Passen die Verläufe zusammen nicht in die Datei, fallen die größten
  weg und werden genannt. Namen und Gruppen werden bereinigt.
- **Nie in der Datei:** Vault, Passwörter, MCP-Token, Proxy. Es gibt keine Felder dafür, unbekannte Felder werden nicht
  zurückgeschrieben, und Einstellungen gehen nur nach der Erlaubnisliste `isSettingKey` hinein und heraus. Verlauf und
  Startzeile können trotzdem Vertrauliches enthalten.
- **Rechnung** (`core/SavedViewPlan`, rein): was bleibt, welche Fenster mit neuen Nummern entstehen, was nicht geht und
  warum. Geschlossen wird nie etwas, der Ausgang hat dafür kein Feld. Dasselbe Gespräch startet nie zweimal: Läuft es
  schon oder steht es doppelt in der Sicht, kommt die Shell ohne Agent, auch nicht vorgemerkt, weil ihn sonst der
  nächste Neustart startete. Die Startzeile trägt danach keine Auswahl mehr; das Gespräch steht nur in
  `agentSessionRef`. Eine Auswahl als Unterkommando (`codex resume …`) oder mit dem Schalter in Anführungszeichen (`"--resume" x`) lässt
  `cleanStartLine` stehen; nennt sie eine Kennung, berücksichtigt die Rechnung sie. Agent ist wie beim Neustart nur, was Startzeile oder Programm ausweisen. Eine gemeldete Kennung ohne Startzeile
  (Agent über einen Alias oder ein Skript) startet nichts, belegt kein Gespräch und wird genannt (`StartLineUnknown`);
  das Programm der Sitzung bleibt.
- **Rollen:** nur, wenn der Knoten besteht und die Rolle frei ist. „Frei“ gilt nur für Rollen, die es je Knoten einmal
  gibt (`RoleTraits::uniquePerNode`: Coordinator, Meta-Coordinator); Reviewer, Tester und Worker kommen alle zurück.
  Besetzt ist eine Rolle auch durch eine Sitzung, die gerade nicht läuft. Gehört dieselbe Sitzung hier schon irgendwohin, gilt das und nicht die Sicht.
- **Netzpfade** (`LinkDetector::isNetworkPath`) prüft die Rechnung nicht, schon die Frage spräche den Server an. Die Sitzung
  wird geplant und genannt (`NetworkPath`), auch wenn Programm, SSH-Schlüssel oder serieller Port dort liegen; wer den Plan ausführt, entscheidet, ob er sie wirklich anlegt.
- **Ablage** (`core/SavedViewStore`): Ordner `views` neben `hierarchy.json`, je Profil. Der Dateiname kommt nur aus der
  Kennung, Verweise werden nicht verfolgt, geschrieben wird atomar und nur für den Benutzer lesbar. Eine unlesbare
  Datei steht mit Grund in der Liste und wird weder überschrieben noch umbenannt; gelöscht nur, wenn genau sie gemeint
  ist. Umbenennen schreibt nur, wenn dabei nichts wegfällt: Würde die Datei mit dem neuen Namen zu groß, bleibt sie
  unverändert, und der Grund wird genannt. Auflisten liest jede Datei ganz.
- **Aufbau** (`core/SavedViewStructure`, rein): `compareStructure` nennt je Familie und Projekt der Sicht über die feste
  Kennung einen Fall: gleich, fehlt hier, weicht ab (jeder Unterschied im Wortlaut) oder Konflikt. Ein Konflikt wird nie
  übernommen: ein anderes Projekt hier hat dasselbe Verzeichnis, eine andere Familie denselben Namen, ein Name ist
  ungültig, die Familie des Projekts ist hier nicht zu haben, oder ein Prüfschritt gleicher Kennung verlangt andere Prüfer
  (alte Urteile gälten sonst für ihn). Projektnamen und Kürzel dürfen doppelt sein. Folgen für offene Aufträge kommen aus
  `projectdraft::consequences` und `familyrules::impactBetween`, dieselben wie in den Projekteinstellungen.
- **Übernehmen** (`adoptStructure`) liefert einen neuen Aufbau oder den alten samt Grund. Es entfernt keine Familie und
  kein Projekt und lässt Zugehörigkeiten stehen; ein Reviewer behält darum ein Prüfprofil, das in der Sicht anders heißt
  (`keepOldProfile`). Der Vergleich trägt einen Abdruck der beiden Aufbauten und der Folgen; passt er nicht mehr, wird
  abgelehnt. Geschrieben wird allein mit `HierarchyStore::commit` bzw. `commitSetup`, wenn `nothingHere` gilt. ⚠️ Zwischen
  `adoptStructure` und dem Schreiben darf nichts anderes laufen, sonst überschriebe der Wert eine Änderung.
- **Stufe der Rechte:** `compareRights` sagt strenger, schwächer oder gemischt. Kein Ausgang trägt eine neue Stufe.
- **Ordner** (`core/SavedViewPaths`): alter Anfang → neuer Anfang, nur an Ordnergrenzen, der längste Anfang gewinnt, eine
  Regel je Pfad. Zerlegt wird nach der Form des Pfads, nicht mit `QDir`: Laufwerk und `\\server` sind Windows (Groß und
  klein gleich), `/` ist Unix, bei `//server` gilt der Wortlaut. Geändert werden nur Arbeitsverzeichnisse von Shells und
  Projektverzeichnisse; Programm, Startzeile und SSH-Schlüssel werden genannt. `missingFolders` fasst fehlende Ordner zum
  gemeinsamen Anfang zusammen und fragt nie nach Netzpfaden oder Pfaden des anderen Systems (`mayAskFor`).
- **Herkunft** (`core/InstallationId`): zufällige Kennung in der Datei `installation-id` neben `hierarchy.json`, je Profil,
  angelegt beim ersten Bedarf. Bewusst keine Einstellung: So geht sie in keinen Export. Steht etwas anderes darin oder
  lässt sie sich nicht anlegen, sagt die Funktion das. Legen mehrere Instanzen sie zugleich an, bekommen alle die, die in der
  Datei steht. Ist sie gerade gesperrt (Windows, gleich nach dem Anlegen; `safefile::Result::busy`), liest die Funktion über
  `safefile::readWaiting` bis etwa eine halbe Sekunde lang erneut; eine neue Kennung legt sie deshalb nie an. ⚠️ `QFile::rename` taugt dafür nicht: Es fragt vorher nach dem Ziel und ersetzt es dann doch (unter macOS in
  58 von 60 Runden verschiedene Kennungen). `publishNew` nimmt `link(2)` bzw. `MoveFileExW` ohne Ersetzen; auf einem Dateisystem
  ohne harte Verweise (etwa FAT) meldet es unter Unix einen Fehler. Eine fremde Sicht (`Plan::foreign`, auch wenn die eigene Kennung
  fehlt) setzt kein Gespräch fort: Der Agent beginnt neu und wird genannt. Bleibt die Auswahl in der Zeile
  (`codex resume …`, `claude attach …`, `"--resume" x`), sagt der Plan auch das (`ConversationInLine`). Ob eine Zeile so etwas enthält, weiß die
  Registry (`AgentRegistry::conversationInLine`): „beginnt neu“ sagt sie nur, wenn jedes Wort
  bekannt ist, also für das Kommando allein oder mit Schaltern aus `plainFlags`/`plainValueFlags`. Alles andere (unbekannter
  Schalter, freier Text, `env` davor, ein Skript) ergibt `ConversationUnknown`, und die Zeile bleibt, wie sie ist. Ein Schalter
  einer späteren Fassung ist damit von selbst „nicht bekannt“.
  `Plan::effects` listet Programme, Startzeilen und Netzpfade.
  Eine DATEI ohne Kennung der Installation lehnt das Format ab.
- **Einstellungen** (`core/SavedViewSettings`): Unterschiede zu den hiesigen, je Schlüssel mit Typ und Wertebereich geprüft;
  was nicht passt, wird genannt. Der Import (`SettingsIo`) prüft beides nicht. `storedSetting` macht aus einem gespeicherten
  Wert den Typ der Sicht, denn `QSettings` liefert aus einer Textdatei Text. ⚠️ Ein neuer exportierter Schlüssel macht
  `test_savedviewsettings::bothListsBelongTogether` rot, bis er bewusst eingeordnet ist; Vorgaben und Bereiche stehen in
  `SavedViewSettings.cpp` und werden gegen `Main.qml` geprüft (nur die Vorgaben).

### Online-Update (gemeinsamer Ablauf seit 1.10.0; QTMUX-125, Vertrag V2)

Seit 1.10.0 entscheidet QTmux im Update-Weg nichts mehr selbst. Der Ablauf
`appupdate::UpdateFlow` kommt **byte-identisch aus MacPCAN** (`third_party/updater/update/`,
Target **`qtmux_updater`** = STATIC + Qt6::Core/Network, auf macOS dazu Security und
CoreFoundation), ebenso Texte (`UpdateTexts`, Hub-Kataloge de/sv), Einstellungen
(`UpdateSettings`), Änderungshinweise (`ReleaseNotes`) und das Selbst-Ersetzen. Dieselben
Zustände, Sätze und Fristen gelten in allen Familien-Apps. Abgleich
`tools/check-updater-sync.sh` (Einbahnstraße: nie lokal editieren, Fehler im Hub beheben und
per `--update` nachziehen), Herkunft und Pin in
[third_party/updater/UPSTREAM.md](../third_party/updater/UPSTREAM.md).
🔑 **Die Kopie liegt in einem Verzeichnis namens `update`**, weil sich der Kern selbst mit dem
Präfix `update/` inkludiert; flach vendiert müsste man jede `#include`-Zeile ändern und gäbe
die Byte-Identität auf.
🔑 **Die Kataloge bettet `appupdate_add_catalogs(qtmux_updater)` ein** (nur lrelease, nie
lupdate über die vendierten `.ts`). Fehlt der Aufruf, gibt es keinen Baufehler, die Texte
bleiben still englisch — Wächter `test_updatercatalogs`.

**QTmux' Anteil ist Verdrahtung und Oberfläche, nichts sonst:**
- [`UpdateBridge`](../src/viewmodels/UpdateBridge.h) (Context-Property `Updates`): Produkt
  `qtmux`, Version und Build-ID aus dem Bau, Sprache, `quitImpact` (Zahl der laufenden
  Sitzungen), Windows-UpgradeCode (gleich `installer/QTmux.wxs`, Wächter in
  `test_updatebridge`), die Werte der Seite „Updates“. Aktionen gehen als Zahl an
  `Updates.perform()`, der Ablauf lehnt ab, was im Zustand nicht erlaubt ist.
- QML: [`UpdateDialog.qml`](../qml/dialogs/UpdateDialog.qml) (alle Zustände, gezeichnet nur
  aus `flow.view`), [`ProxyAuthDialog.qml`](../qml/dialogs/ProxyAuthDialog.qml) (aus
  `flow.proxyAuth`), [`UpdateNotes.qml`](../qml/dialogs/UpdateNotes.qml) (aus `flow.notes`),
  [`UpdateHint.qml`](../qml/Ui/UpdateHint.qml) (aus `flow.hint`), die Seite
  [`CatUpdates.qml`](../qml/prefs/CatUpdates.qml). Icons nur aus der Hub-Liste
  (`UpdateFlow::iconNames()`, Wächter `test_updatebridge` + `tst_icons`).
- Der **Konsumenten-Wächter** `test_update_consumer_guard` schlägt an, sobald App-Code doch
  entscheidet: `UpdateChecker` an der Brücke vorbei, ein eigener `update/`-Schlüssel (auch als
  QML-`Settings`-Kategorie), ein eigener Versionsvergleich, QML an `flow.state`, eine eigene
  Wahl des Installationswegs (Ausnahmen nur Selbsttest-Treiber und Bildziel). Seine
  Gegenprobe `test_update_consumer_guard_bites` belegt jede Regel an absichtlich falschen
  Dateien.

**Regeln, die damit gelten** (Familienregeln): stille Prüfung bei jedem Start
und alle 6 h, keine Tagesdrossel · ein Fund beim Start öffnet kein Fenster, nur den Hinweis ·
Update-Quelle nirgends einstellbar (`update/baseUrl` gibt es nicht mehr) · Download in
„Downloads“, Unterordner `QTmux-Updates` · „Beenden und aktualisieren“ als Knopf, kein
„Beim Beenden installieren“ · die App ersetzt sich selbst und startet neu, wo das gemessen
geht, sonst führt der Ablauf von Hand durch · Änderungshinweise nur der neuesten Version.

**Hinweis-Ort:** Der Entwurf setzt den Hinweis ans rechte Ende einer Tab-Leiste über dem
Terminal; QTmux hat keine. Er steht deshalb als letztes Element am rechten Ende der
**Kopfleiste**, dort verankert: Die übrige Leiste endet davor und wird bei schmalem Fenster
abgeschnitten, der Hinweis bleibt. Per Tab erreichbar, Klickfläche 28 px.

**„Beenden und aktualisieren“** ([`UpdateQuit.cpp`](../src/app/UpdateQuit.cpp)): Der Ablauf
fragt synchron `requestQuit`. QTmux schließt dann das Hauptfenster aus C++ mit gesetztem
`quitConfirmed` — die eigene Rückfrage „Beenden?“ entfällt NUR auf diesem Weg (der Zustand
„Bereit“ nennt schon die Zahl der Sitzungen, der Knopf ist die bewusste Entscheidung). Alles
andere in `onClosing` (Fenster, Layout, Verlauf sichern, Sitzungen beenden) läuft wie immer;
lehnt das Fenster ab, meldet `requestQuit` false und es passiert nichts. Ein ungespeicherter Entwurf der Projekteinstellungen
lehnt vorher ab und zeigt seine Rückfrage. Die Installation
startet der Ablauf erst in `aboutToQuit`.
Wächter am **echten** Programm: `test_updatequit` startet `qtmux --selftest-update <ordner>
--update-base-url file://…/tests/fixtures/update/good --selftest-system-installer` als
Kindprozess (eigenes Profil je Lauf, Rückfrage im Profil eingeschaltet). Gefordert: Main.qml lädt ohne QML-Fehler, „Bereit“ wird
erreicht, `confirmQuit=1` und mindestens eine Sitzung beim Druck, QTmux endet mit Exit 0, die
Installation ist die Trockenlauf-Zeile in `aboutToQuit`, die 15-s-Frist greift nicht. Ohne
umgestellte Quelle bricht `--selftest-update` mit Exit 2 ab (es könnte sonst echt
installieren). Das Fixture ist mit dem **Produktionsschlüssel** signiert: Ein
Schlüsselwechsel macht den Test rot, gewollt.

**Einstellungen** (eigene Kategorie „Updates“, Familien-Schlüssel `update/auto_check`,
`update/skipped_version`, `update/proxy_*`): Schalter und Auswahl speichern bei jeder
Änderung, Felder beim Verlassen oder mit Enter. Die alten QTmux-Schlüssel (`update/autoCheck`,
`update/skippedVersion`, `update/proxyMode` als Zahl, …) übernimmt der Ablauf beim ersten Start
einmal, ein bewusst abgeschalteter Schalter bleibt aus; beim **Import** einer alten
Exportdatei übersetzt `SettingsIo::readFile()` sie über `UpdateSettings::migrateLegacyKeys`.
Manuelle Proxy-Felder werden ausgeblendet, nicht ausgegraut; ein Port außerhalb 0…65535 wird
nicht gespeichert und am Feld markiert. Ein Proxy-Passwort lebt nur im Speicher des Ablaufs
(höchstens für die Sitzung), nie in einer Datei — Wächter
`test_updatebridge::aRememberedProxyPasswordNeverReachesTheSettingsFile` mit Schein-Proxy (407)
auf 127.0.0.1. Nach Import oder Zurücksetzen wird ein Sitzungspasswort verworfen.
`update/last_serial/qtmux` (Replay-Schutz) steht in keiner Exportdatei und überlebt
„Alles zurücksetzen“.

**Sprache:** Der Ablauf bekommt die Sprache beim Bau. Ein Wechsel zur Laufzeit geht über
`UpdateFlow::setLanguage` (Katalog, Texte, Datum und Größen; danach zeichnen Dialog, Hinweis
und Proxy-Anmeldung neu), die Seite „Updates“ folgt dem Revisionszähler der Bridge. Grenze des
Hubs: Ein schon vorbereitetes Selbst-Update behält die Änderungshinweise in der Sprache der
Vorbereitung. Wächter `test_updatebridge::aLanguageSwitchReachesFlowAndSettingsPage`.

**Installationsweg:** Die Bridge übergibt dem Ablauf `makeInstallBackendForThisSystem()`; die
Wahl trifft der Hub, nicht QTmux. macOS: Die App tauscht ihr Bundle selbst und startet neu
(Helfer `Contents/Helpers/update-swap`, Familien-Signatur Pflicht, sonst „von Hand“). Windows:
Der Helfer `update-helper.exe` neben `qtmux.exe` fährt `msiexec` ohne Bedienung, sofern QTmux
aus dem per MSI installierten Ordner läuft (sonst, etwa aus dem portablen ZIP, „von Hand“).
Linux: Das AppImage wird an seinem Ort ersetzt und läuft beim nächsten Start. Die Helfer legt
`appupdate_embed_install_helpers(qtmux)` in jeden Bau; `test_update_helper_embedded` vergleicht
die eingebettete Kopie Byte für Byte mit dem gebauten Helfer.
**Start-Bestätigung:** die Vorgabe des Hubs (erster Lauf der Ereignisschleife nach `start()`).
Hauptfenster, Sitzungen und PTYs entstehen synchron in `engine.loadFromModule()`, `start()`
läuft danach. Wächter `test_updatequit::theNewVersionConfirmsItsStartAfterTheMainWindow`: ein
vorbelegter Merker eines Updates auf diese Version, die Bestätigung trägt Version, Versuchs-
kennung und PID des Kindprozesses und folgt im Log auf „main window loaded“.

**Bau fürs Selbst-Ersetzen:** Das Bundle trägt `CFBundleVersion` und
`CFBundleShortVersionString` = Projektversion (vorher Kurzversion „1.9“), das MSI legt den
Installationsort ab (`ARPINSTALLLOCATION = [INSTALLFOLDER]` nach `CostFinalize`) und trägt
`update-helper.exe`: `installer/build-msi.ps1` bricht ab, wenn er fehlt, und liest ihn in der
File-Tabelle des fertigen MSI nach. Wächter `test_installer_self_update_contract` samt
Gegenprobe `_bites` (auch die Vorgabe-Version von `installer/build-dmg.sh` und die Helfer-Zeilen
des MSI-Skripts). `installer/build-dmg.sh` prüft am eingehängten Image, dass
`Contents/Helpers/update-swap` darin liegt.

**Selbsttest und Installationsweg:** Ohne Schalter nimmt `--selftest-update` die Wahl des
Hubs. Ein ad hoc signierter Entwicklerbau bekommt unter macOS dann „von Hand“ (nicht
familien-signiert), ein Bau aus dem Bauordner unter Windows ebenso (kein installiertes Paket);
der Treiber endet dort mit Exit 3. `test_updatequit::theRealInstallWayFindsItsHelperInTheBuiltApp`
fordert, dass der Ablauf dabei keinen fehlenden Helfer nennt. Den Beenden-Weg fährt
`--selftest-system-installer` (Stufe 1). Der Schalter ist kein Anwender-Schalter und gilt nur
zusammen mit `--selftest-update` UND `--update-base-url`/`--update-channel`; allein oder ohne
umgestellte Quelle endet QTmux sofort mit Exit 6
(`test_updatequit::theInstallerSwitchIsRefusedOutsideTheSelfTest`). Den Weg setzt dann der
Selbsttest-Treiber, und nur bei umgestellter Quelle; im normalen Start setzt ihn allein die
Bridge mit genau einem `setInstallBackend(appupdate::makeInstallBackendForThisSystem())`
(Regel 5 von `test_update_consumer_guard`).
⚠️ **Bewusste Abweichung vom Hub:** Der Hub will die Erlaubnis zum Umstellen der Quelle nie
aus einem Startschalter; QTmux leitet sie aus `--selftest-update` ab, damit der Beenden-Test
das ausgelieferte Programm fährt. Begrenzt durch den Hub (jede Installation ein Trockenlauf,
Schlüssel fest) und durch QTmux: ohne umgestellte Quelle Exit 2, ein Schalter ohne Wert
(oder mit „--…“ als Wert) Exit 2, Einstellungen und Verlauf im Selbsttest-Ordner, der
MCP-Server nie auf 7345 (ohne `QTMUX_MCP_PORT` oder mit 7345 ein freier Port;
`test_updatequit::theSelfTestNeverListensOnTheDefaultMcpPort`).

**Bilder der Update-Oberfläche: `qtmux-bilder`** ([`UpdatePicture.h`](../src/app/UpdatePicture.h),
CMake-Schalter `QTMUX_UPDATE_PICTURES`, Vorgabe an). Ein eigenes Programm mit dem
Szenen-Baustein des Hubs (`appupdate::UpdateShowcase`: echter Ablauf, zur Laufzeit signierter
Baum mit Wegwerf-Schlüssel, Server auf 127.0.0.1, ein Installationsweg, der nie etwas
startet). Szenen: alle des Hubs, jede Hinweis-Szene auch als `…-narrow` (720 px), dazu
`qtmux-other-instance` und `qtmux-settings-port`. Aufruf:
`qtmux-bilder --selftest-update <ordner> --update-picture <szene> --screenshot <png>
[--picture-theme light|dark] [--picture-language de|en]`.
🔑 Der Baustein gehört nicht in die App: Alles außer `main.cpp` steht in der statischen
Bibliothek `qtmux_app` (das QML-Modul ist ein statisches Plugin), `qtmux` und `qtmux-bilder`
linken sie beide, kein Paket nimmt `qtmux-bilder`. Wächter `test_release_has_no_showcase` am
gebauten `qtmux`: 0 Treffer für „UpdateShowcase“ und „--update-picture“, Positivkontrolle
„--selftest-update“; Gegenprobe an einer festen Prüfdatei und am Bildziel. `build-dmg.sh`
fährt dieselbe Prüfung an der App im eingehängten Image. ⚠️ Der Wächter sieht nur, was als
lesbare Zeichenkette im Binary steht (C++-Literale, moc-Klassennamen). QML-Quellen liegen dort
nicht lesbar (gemessen: ein Kommentar aus `CatUpdates.qml` 0-mal); für den Baustein reicht das,
weil er nur über C++ in ein Programm kommt.

**Messfallen, die weiter gelten:**
1. **`--screenshot` startet den Ablauf absichtlich NIE** (`if (shotPath.isEmpty())` in
   `main.cpp`). Ein Beleglauf mit dem Screenshot-Schalter misst also nichts am Update-Weg.
2. **QSettings ersetzt `/` durch `.`, sobald der Wert in der macOS-plist landet** (Code
   `update/auto_check`, `defaults read` zeigt `update.auto_check`). Ein `defaults write` mit
   Schrägstrich schreibt einen Schlüssel, den die App nie liest. Und die native macOS-Datei
   schreibt cfprefsd verzögert: Wer im Test die Einstellungsdatei liest, nimmt INI in einem
   eigenen Ordner (`QSettings::setDefaultFormat`/`setPath`), sonst beweist ein leerer Fund
   nichts.
3. **Signierte Fixtures brauchen `-text` in `.gitattributes`** — unter `core.autocrlf=true`
   wurden aus 935 Byte Manifest 966, und die Signatur fiel.
4. **`file://` prüft den echten Transportweg nicht** (kein Cache-Bust, kein stückweiser
   Fortschritt); die Netzfälle prüft der Hub mit eigenem HTTP-Server.

**Weiter gültige Messungen, deren Mechanik heute im Hub liegt** (Wortlaut der Fassung bis
1.9.15 in [docs/HISTORY.md](HISTORY.md), Abschnitt „Online-Update bis 1.9.15“): Der Download
trägt keine Quarantäne (QTMUX-146) · er ersetzt den Zielnamen, statt hineinzuschreiben
(QTMUX-147) · Reste eines harten Endes räumt der nächste Download ab (QTMUX-148) ·
Produktbindung, Seriennummer und Größengrenze (QTMUX-159) · die Ein-Versuch-Regel beim
Proxy-Passwort (QTMUX-129).

**Nächste Version veröffentlichen — das Rezept:**
1. Bump an den Stellen aus den Konventionen; `qtmux_version.h` danach **gegenlesen**.
2. Alle drei Plattformen bauen + testen, committen, pushen, CI abwarten.
3. Installer: `installer/build-dmg.sh <ver>` lokal · auf dem Windows-Bau-Rechner
   `build_msi.cmd <ver>` (Version ist **Argument**) · AppImage aus dem **Draft-Release des
   Tags** — nach dem Tag-Push hängt der CI-Job `linux-release` es dort an (QTMUX-136):
   `gh release download v<ver> -p 'QTmux-*-x86_64.AppImage' -D dist/`.
4. **Am Artefakt gegenprüfen, nicht am Build-Log:** je Binary Treffer auf die neue Nummer
   **und 0 Reste der alten**. DMG mounten, ZIP entpacken, AppImage mit `--appimage-extract`
   auspacken.
5. DMG/MSI/ZIP per `gh release upload v<ver> …` an **dasselbe** Draft (kein
   `gh release create`), dann mit dem Hub-Werkzeug `publish.py` hochladen (Befehlsform im
   Arbeitsstand der Repo-`CLAUDE.md`).
6. Gegenprobe: `curl` + `openssl pkeyutl -verify` auf die Live-Bytes und ein Check aus der
   App. Erst danach `gh release edit v<ver> --draft=false`.

**Tests:** `test_updater` (Kern; Fixtures zur Laufzeit, RFC-8032-Vektor), `test_updatercatalogs`,
`test_updatebridge`, `test_updatequit`, `test_update_consumer_guard` (+ `_bites`),
`test_installer_self_update_contract` (+ `_bites`), `test_update_helper_embedded` (macOS,
Windows), `test_release_has_no_showcase` (+ `_bites`), `test_updatepictures` (nur mit
`QTMUX_UPDATE_PICTURES`), `tst_settingsio` (Import alter Schlüssel).
Den Ablauf selbst (Zustände, Fristen, Proxy, Härtung, Selbst-Ersetzen) belegen die Suiten des
Hubs; gültig sind sie für QTmux, weil der Abgleich den vendierten Stand byte-gleich hält.

### QML-/Theming-Lektionen
- **Statusfarben (QTMUX-142, 2026-10-10):** `Theme.ok`/`warn`/`danger`/`muted` (Namen nach
  dem Hub-`KitTheme`; `muted` = „geschlossen"; „info" gibt es bewusst nicht — Aufmerksamkeit
  ist `Theme.accent`). Vorher standen die **Dunkel**-Literale `#46d369`/`#f5c451`/`#e5534b`/
  `#e0a040`/`#5a5d6a` an 27 Stellen im QML und galten auch im hellen Design („MCP LAN" in
  `#f5c451` auf der Statusleiste `#F2F2F2`: **1,45 : 1**). Ein fester Hell- und ein
  Dunkel-Wert je Rolle; welcher gilt, entscheidet die **Helligkeit der Hauptfläche**
  (`statusDark()`, Rec.-601-Luma < 0,5), nicht der App-Modus — ein dunkles Schema in der
  Hell-Auswahl bekommt so trotzdem die Dunkel-Werte.
  **Vertrag** (`tests/tst_statuscolors.cpp`, Kommentar in `Theme.h`), Flächen aus dem Theme
  selbst: als Punkt/Rand **≥ 3 : 1** gegen `bgSidebar`, `sidebarHover`, `sidebarSelected`,
  `bgElevated` (Statusleiste, Kacheln, Flyout, Controller-Tab); `warn` als **Text ≥ 4,5 : 1**
  gegen `bgMain` (Einstellungen), `bgSidebar` + `sidebarHover` (MCP-Feld, auch gehovert),
  `bgElevated` (Dialoge); `danger` als Text ≥ 4,5 : 1 gegen `bgElevated`. `ok`/`muted` sind
  nur als Punkt geprüft — wer sie als Text einsetzt, erweitert zuerst den Vertrag.
  **Rechenweg:** CIELAB-Farbton des Dunkel-Literals festhalten; ein Raster über L*
  (0,1er-Schritte) und Buntheit (0–140 % des Originals) liefert den Wert mit **kleinstem
  ΔE2000 zum Literal**, der jede Grenze mit **+0,05 Abstand** hält (exakt auf der Grenze
  kippte `#128839` durch Rundung auf 2,99). Hält das Literal schon, bleibt es.
  | Rolle | Dunkel (alt → neu) | Hell (neu) | ΔE zum Literal dunkel / hell | knappste Fläche dunkel · hell |
  |---|---|---|---|---|
  | ok | `#46D369` (unverändert) | `#078737` | 0 / 22,7 | 5,23 `sidebarSelected` · 3,05 `sidebarSelected` |
  | warn | `#F5C451` (unverändert) | `#765B0D` | 0 / 36,3 | Text 6,41 `sidebarHover` · Text 4,55 `sidebarHover` |
  | danger | `#E5534B` → `#FD6F63` | `#BE3432` | 7,8 / 11,7 | Text 4,55 `bgElevated` · Text 4,55 `bgElevated` |
  | muted | `#5A5D6A` → `#898C9C` | `#5A5D6A` | 18,8 / 0 | 3,05 `sidebarSelected` · 4,31 `sidebarSelected` |
  Farbton gehalten (Lab-h° alt → neu): ok 145,3 → 145,2 · warn 84,8 → 85,4 · danger 32,2 →
  32,3/32,1. Auch **dunkel** verfehlten vorher `danger` als Dialogtext (3,38 : 1) und `muted`
  als Punkt (1,56 : 1 auf `sidebarSelected`). `#e0a040` (Warn-Amber der Einstellungen und
  des Vault-Dialogs) ist in `warn` aufgegangen.
  🔑 **Downgrade-Kasten im UpdateDialog: Schrift `textBright`, Rand + 14-%-Tönung `danger`.**
  Rote Schrift auf der eigenen roten Tönung hätte `danger` dunkel auf `#FD9386` (ΔE 15,
  lachsfarben) und hell auf `#A4312D` gezwungen — für einen selten sichtbaren Kasten
  hätten alle Statuspunkte ihr Rot verloren. Das Signal tragen Rand und Fläche.
  ⚠️ **Gilt für die Standardschemata „QTmux Hell/Dunkel".** Die festen Paare halten auf
  den helleren Dunkel-Schemata nicht alles (gerechnet, knappste Werte: Nord danger 2,73,
  muted 2,24; Dracula danger 2,90, muted 2,38; One Dark danger 2,87, muted 2,36; Gruvbox
  muted 2,83; Solarized Dark muted 2,91) — überall aber **≥ dem alten Literal**, also keine
  Verschlechterung. Abhilfe wäre eine Ableitung je Schema (dieselbe Suche zur Laufzeit) —
  nicht beauftragt. ⚠️ `muted` und `textDim` (Zustand „Start") liegen dunkel nur ΔE 3,3
  auseinander; „Start" ist kurzlebig, darum hingenommen.
  🔒 **Wächter** `noColorLiteralsInQml`: kein Hex-Literal, kein numerisches
  `Qt.rgba/rgb/hsla/hsva/hsl/hsv(…)` und keine benannte Farbe außer `"transparent"` in
  `qml/`; Allowlist nur die Modal-Abdunklung `#88000000` (`AppDialog.qml`), jeder Eintrag
  muss beim Scan GEFUNDEN werden. Gegenproben eingebaut (`oldLiteralsFailContract`: die
  alten Literale fallen im hellen Design durch; `patternPositiveControl`: das Muster trifft
  die alten Formen und lässt `Theme.*` durch) und von Hand gefahren: Hell-`warn` auf
  `#F5C451` → `contract(hell)` rot (8 Verletzungen); `"#f5c451"` zurück in `Main.qml:2352`
  → Wächter rot.
- ⚠️ **`Array.isArray(control.model)` ist im Delegate IMMER `false`** — auch wenn das Model
  ein JS-Array ist (2026-08-07 gemessen, Anwenderbefund). Die `model`-Property reicht den
  Wert als **QVariant** durch; beim Auslesen ist er kein JS-Array mehr. In
  [AppComboBox.qml](../qml/Ui/AppComboBox.qml) verzweigte der Popup-Delegate darüber und lief
  deshalb **immer** in den `model[textRole]`-Zweig, den es bei einem Array-Model gar nicht
  gibt → `undefined` → **leere Einträge in jeder ComboBox mit `textRole`** (Sprach- und
  Shell-Auswahl). Tückisch: Das **geschlossene Feld blieb korrekt**, weil `currentText`
  einen eigenen Weg nimmt — der Fehler sah nach einem Farb-/Theme-Problem aus.
  🔑 **Regel: `modelData` FRAGEN, nicht den Modelltyp raten.** Es ist bei Array-Models
  gesetzt und bei rollenbasierten Models `undefined`:
  `modelData?.[textRole] ?? model?.[textRole] ?? ""`.
- ⚠️ **Eine `AppComboBox` ohne Layout-Breite fiel zur Caret-Pille zusammen** (QTMUX-145,
  Owner-Befund 2026-10-13 an der Proxy-Art HTTP/SOCKS5). Gemessen in der laufenden App:
  `implicitWidth 14` = `implicitContentWidth 0` + `rightPadding 14` (nur der Caret),
  `implicitBackgroundWidth 0`, Caret bei `x = −10` links **außerhalb** der Pille — obwohl die
  Zeile 767 px breit war. Ursache: Der Basic-Stil holt seine Mindestbreite aus dem
  **Hintergrund** (`implicitWidth: 140`); unser eigenes Rectangle hat keine, und die
  Standard-Politik misst den Text über ein `TextField`, das hier `implicitWidth 0` meldet.
  Die übrigen zwölf Verwendungen merkten nichts, weil alle `Layout.fillWidth` in einer Zeile
  fester Breite (`controlWidth`) bzw. in einem Dialog fester Breite stehen.
  🔑 **Behoben in der Komponente, nicht an der Stelle:** `implicitContentWidthPolicy:
  ComboBox.WidestText` (Breite aus dem **längsten** Eintrag, auch wenn der kürzere angezeigt
  wird) + `rightPadding: indicator.width + 16` (Caret samt 10-px-Rand frei — vorher lief der
  Text bis unter den Caret). Fest bemessene Boxen sehen vorher/nachher gleich aus.
  Wächter `test_combowidth`: lädt die **echte** `AppComboBox.qml` in ein Attrappen-Modul
  (Theme-Stub, Caret-SVG als Ressource) und verlangt, dass der längste Eintrag vor dem Caret
  endet und der Caret in der Box liegt; Positivkontrolle „Caret hat Breite“. Mutationen:
  ohne `WidestText` → Breite 30, ohne `rightPadding` → Text endet 8 px unter dem Caret,
  Ausgangsstand → Breite 14 / Caret −10 (= App-Messung), fehlendes SVG → Positivkontrolle rot.
- 🔑 **Die deutsche Oberfläche siezt** (Owner-Entscheid 2026-10-13, familienweit; QTMUX-145).
  Weil Deutsch die **Quellsprache** ist, stehen die Texte als Schlüssel in `qsTr()` — eine
  Umformulierung ändert den Schlüssel. Wer nur die QML ändert, bekommt von lupdate einen
  `vanished`-Eintrag plus einen **unübersetzten** neuen: die englische Übersetzung geht
  verloren. Darum den `<source>` in **beiden** `.ts` mit umbenennen (in `qtmux_de.ts` auch die
  Übersetzung); danach muss lupdate „0 new“ melden und die `.ts` byte-gleich lassen.
  Wächter `I18n.GermanAddressesWithSie` ([tools/i18n/check_address.py](../tools/i18n/check_address.py),
  nach einer Vorlage aus der Produktfamilie) prüft den Katalog **und** jedes Prosa-Literal unter `qml/`,
  `src/`, `plugins/` (ohne `vendor/`) — also auch die MCP-Werkzeugbeschreibungen, die nie
  durch lupdate laufen, und einen neuen `qsTr`-Text vor dem nächsten lupdate. Vertrag
  `I18N-GUARD OK` 0 / `FAIL` 1 / `ERROR` 3, Selbstprüfung + Mindestmengen, je Klasse eine
  Probe `I18n.ProbeDu*TurnsRed`. Formen: „Sie entscheiden je Pane“, „Legen Sie … fest“,
  „Nutzen Sie …“, „von Ihnen“; auch `docs/MCP.md` und `shell-integration/README.md` siezen.
- 🔑 **Ein Sprachwechsel baut die MenuBar NICHT neu auf** (2026-08-07 mit Erzeugungs-/
  Zerstörungs-Hooks gemessen): Es entsteht kein neues `MenuBar`- oder `Menu`-Objekt und
  keines wird zerstört — `applyLanguage()` tauscht die Translator und ruft
  `QQmlApplicationEngine::retranslate()`, das die `qsTr`-Bindings der **bestehenden** Objekte
  neu auswertet. Auch die ins macOS-Programm-Menü promoteten Einträge (Über/Einstellungen/
  Beenden) folgen dabei sofort — die Prefs-Beschreibung behauptete bis dahin das Gegenteil.
  ⚠️ Der **Auslöser** ist Qt-Quick-spezifisch: Bei Widgets gibt es kein `retranslate()`, dort
  müssten alle Texte in `changeEvent(QEvent::LanguageChange)` selbst neu gesetzt werden.
  Ob eine solche Textänderung auch ein bereits promotetes `NSMenuItem` erreicht, ist **nicht
  gemessen** (dafür fehlt hier das Messgerät) — nicht zusagen.
- **Editor-Diagnosen (VSCode/qmlls), 2026-08-04:** Ausgangslage waren **über 2000**
  „Probleme" in den QML-Dateien, geblieben sind **2** (beide echt, s. u.). Drei Ursachen,
  jede mit eigener Abhilfe — die Begründungen stehen in den Dateien selbst
  ([.qmllint.ini](../.qmllint.ini), [.vscode/settings.json](../.vscode/settings.json)), hier nur
  das, was man ohne Messung nicht wiederfindet:
  1. **Ohne Importpfade kennt qmlls weder `QtQuick` noch das eigene Modul `QTmux`** — jede
     Typreferenz wird zur Fehlermeldung (1092 über 28 Dateien, davon 372 echt). Abhilfe ist
     Qts Schalter `QT_QML_GENERATE_QMLLS_INI`; die erzeugte `.qmlls.ini` enthält absolute
     Pfade und ist **git-ignoriert**. ⚠️ Sie entsteht **erst beim Build** (eigenes Target
     `qtmux_generate_qmlls_ini_file`, weil der Schreiber `$<TARGET_FILE:qtpaths>` braucht) —
     nach einem reinen `--preset`-Lauf fehlt sie und man sucht am falschen Ende. Dazu
     `…_NO_CMAKE_CALLS`: qmlls würde sonst **selbst CMake rufen** — ohne die VS-2022-Umgebung
     (QTMUX-79) und in das Verzeichnis, aus dem die produktive Instanz läuft (LNK1168).
  2. 🔑 **`qmllint` von der Kommandozeile ist NICHT das Messmittel.** Die Erweiterung
     `theqtcompany.qt-qml` lädt sich eine **eigene, neuere** `qmlls.exe` nach
     `%APPDATA%\Code\User\globalStorage\theqtcompany.qt-qml\qmlls\files\` und meldet damit
     Kategorien, die das Qt des Projekts gar nicht kennt (`id-shadows-member`,
     `confusing-expression-statement`, var-Hoisting). Wer nur die CLI prüft, hält die Arbeit
     für fertig, während die IDE weiter rot ist. Gegenprobe **gegen jene Datei**, per
     LSP-Handshake skriptbar (`initialize` → `didOpen` → `publishDiagnostics` zählen).
     ⚠️ Die erste Analyse braucht **30–45 s**; nach 18 s kamen 0 Diagnosen — das sah wie
     „alles behoben" aus.
  3. **`build/` muss aus dem Arbeitsbereich heraus** (`files.exclude`/`search.exclude`):
     dort liegen **1501** `.qml` — je Build-Verzeichnis eine Kopie unserer 28 **plus** Qts
     komplette `QtQuick.Controls.Basic`-Quellen, die `windeployqt` neben die EXE legt.
  🔑 **Nicht jede Meldung ist über eine Kategorie abschaltbar.** Die var-Hoisting-Warnung trägt
  keinen `[kategorie]`-Suffix und ließ sich weder über `VarUsedBeforeDeclaration` noch über
  `CompilerWarnings` stummschalten (beides gemessen) — sie ist deshalb **im Code** behoben
  (17× `var` → `let`). Kontrolle, dass keine Variable ihren Block verlässt: die Zahl der
  unqualifizierten Zugriffe in `Main.qml` ist vorher und nachher **0**.
  **Abgeschaltet** sind nur Kategorien, die hier Idiome treffen (Begründung je Eintrag in der
  Datei): `UnqualifiedAccess` — die Gui-freien Registries sind **Context-Properties**
  (s. Konventionen), ein Werkzeug kann sie prinzipiell nicht kennen —, `Comma` und
  `ConfusingExpressionStatement` (Revisions-Anker `(window.xRevision, …)`) sowie
  `IdShadowsMember`. Wer den Abbau von `Main.qml` angeht, schaltet `UnqualifiedAccess` für
  diese Arbeit wieder ein. **Die 2 verbliebenen sind echt** und bleiben sichtbar:
  `Member "title"/"needsAttention" not found on type "QObject"` in
  [SplitNode.qml](../qml/SplitNode.qml) — `TerminalItem::session` ist `QObject*` und `Session`
  bewusst **kein** registrierter QML-Typ; ein Fix wäre ein Signaturwechsel, keine
  Konfigurationszeile.
- Popups/Menüs erben die Window-`palette` NICHT → `ThemedMenu`/`AppPopupBg` mit eigener
  Palette; Menübreite explizit setzen (`window.sizeMenu` → `contentWidth`); Basic-Style-
  Highlight im Hell-Modus braucht eigenen Hintergrund.
- Modale Dialoge: **Enter=OK** braucht In-Dialog-`Shortcut` (fensterweite feuern über
  Modals nicht) UND `TextField.onAccepted` (fokussierte Felder kapern Return via
  ShortcutOverride); Qt-Quick-`Button` im Fokus reagiert nur auf Leertaste. ESC via
  `closePolicy`.
- `header: ToolBar` braucht feste `height` (sonst Kollaps auf 0); verschachtelte
  `RowLayout`-`fillHeight`-Kinder brauchen `maximumHeight`/`fillHeight:false`.
- Icon-Tinting in Delegates: explizite `MultiEffect`-Form (`layer.effect` greift dort
  nicht zuverlässig). Icons: Phosphor-SVGs `qrc:/icons/`, via `icon.source`+`icon.color`.
  🔑 **`brightness: 1.0` VOR `colorization: 1.0` ist Pflicht** — colorize wichtet mit der
  Quell-Luminanz, und die Phosphor-SVGs sind schwarz (≈ 0), also bleibt das Icon sonst dunkel.
  Genau daran hing der Sidebar-Chevron im Dunkel-Design (er benutzte `layer.effect` **ohne**
  brightness). Und: **positive `rotation` dreht im Uhrzeigersinn** (y zeigt nach unten) — aus
  `caret-down` wird „links" bei **+90**, nicht bei −90.
- **Neues Icon = SVG nach `resources/icons/` + Eintrag in `QTMUX_ICON_FILES`** (Haupt-
  `CMakeLists.txt`, QTMUX-141). Quelle ist `@phosphor-icons/core`, Gewicht **regular**
  (die Dateien dort byte-identisch übernehmen; MIT, NOTICE deckt das Set ab), **bold** nur für
  Zeichen bis 14 px (QTMUX-204). Fehlt der
  Eintrag, rendert das Menü/der Knopf **still ohne Icon** — einziges Signal ist eine
  `IconImage: Cannot open`-Warnung beim Start (so bei „Im Finder zeigen" von 1.9.6 bis
  QTMUX-141). Der Pfad wird in `icon(name)`/`iconSrc(name)` **zusammengesetzt**, ein
  wörtliches `grep <name>.svg` findet den Verweis also nicht.
  🔑 **Wächter `test_icons`** bettet dieselbe Variable ein und zieht alle Namen aus dem
  Quelltext: Literale in `icon(…)`/`iconSrc(…)` (auch Ternaries), Datenfelder `icon: "…"`,
  String-Literale in Icon-Namensfunktionen (`function …Icon…(…)`, z. B. `profileIcon`,
  `sidebarIconFor`) und wörtliche `qrc:/icons/…svg`-Pfade in QML und C++. Eine Icon-Quelle,
  die sich darauf nicht zurückführen lässt (`icon(someVar)`), ist **selbst rot** — dann den
  Namen literal machen oder den Test erweitern, nie die Prüfung lockern.
- **Menüs (Design 1a, Stufe 4):** ein Menü enthält **Befehle, keine Zustände**; checkbar sind
  nur die drei Ansichtsumschalter (Seitenleiste, Statusleiste, Broadcast). Was ein Menü
  verlässt, muss in **Einstellungen UND Palette** landen (QTMUX-46) — die Palette bekommt
  dafür je Einstellungs-Kategorie und je Shell einen Eintrag.
  🔑 **`visible: false` an einem `Menu` blendet dessen MenuBar-Eintrag NICHT aus** (am Bild
  belegt: „Fenster" stand auf Windows trotzdem da). Nur ein nicht enthaltenes Menü
  verschwindet → `appMenuBar.removeMenu(macWindowMenu)` in `Component.onCompleted`.
  🔑 **Unter macOS verschiebt Qt Einträge am Text** (QTMUX-225; hier stand vorher das Gegenteil).
  QtQuick.Controls kennt keine Menü-Rollen, aber `QQuickNativeMenuItem` setzt für jeden Eintrag
  `TextHeuristicRole`, und `detectMenuRole` (qcocoamenuitem.mm) vergleicht die Einträge erster Ebene mit
  „About“, „Config“, „Preference“, „Options“, „Setting“, „Setup“, „Quit“, „Exit“ und ihren Übersetzungen.
  „Einstellungen …“, „Beenden“ und „Über QTmux“ stehen darum im Programm-Menü, nicht in ihrem eigenen.
  „About“ heißt in `qtbase_de` nur „Über“: Damit galt auch „Übersicht“ als Info-Eintrag, fehlte unter
  „Ansicht“, und nach Öffnen und Schließen der Übersicht fehlte auch „Über QTmux“ (gemessen am nativen Menü).
  Abhilfe ist ein Übersetzer für dieses eine Wort (`AppLanguage`), das bei uns „Über QTmux“ heißt. Er muss
  obenauf liegen; `QQmlApplicationEngine` installiert beim ersten Laden selbst `qt_<Sprache des Rechners>`.
  Wächter: `test_menuroles` (Texte beider Sprachen, jede Plattform), `test_nativemenu` (liest `NSApp.mainMenu`,
  ohne sichtbares Fenster, nur macOS).
  🔑 **Ein deaktivierter Menüeintrag sah aus wie ein aktiver** (aufgefallen an „Diese Seite
  zurücksetzen", Stufe 6, gilt aber für JEDEN `enabled: false`-Eintrag der App): das
  contentItem des Basic-Styles färbt den Text **unbedingt** mit `palette.windowText`
  (Qt-Quelltext `Basic/MenuItem.qml`, Z. 48/59) — es gibt keinen Disabled-Zustand zu themen,
  und `palette.disabled.*` an `ThemedMenu` bleibt darum wirkungslos (ausprobiert, am Bild
  widerlegt, wieder entfernt). Lösung: `opacity: enabled ? 1.0 : 0.45` in
  [qml/Ui/ShortcutMenuItem.qml](../qml/Ui/ShortcutMenuItem.qml) — dimmt die ganze Zeile inklusive
  Kürzel-Label. A/B am Screenshot belegt.
  🔑 **Standardknöpfe brauchen einen ZWEITEN Translator (QTMUX-117, behoben 2026-07-31).**
  Die Beschriftungen von `standardButtons` kommen nicht aus unseren `.ts`, sondern aus Qts
  eigener Übersetzung im Kontext **`QPlatformTheme`** — vorher hieß der Knopf jedes
  `AppDialog` auch auf Deutsch „Cancel" (per UIA belegt: `Buttons: … | OK | Cancel`).
  `AppLanguage::apply` in [AppLanguage.cpp](../src/app/AppLanguage.cpp) tauscht deshalb über `swapTranslator`
  **zwei** Translator: `qtmux_<lang>` und `qtbase_<lang>`.
  🔑 **Die `.qm` wird EINGEBETTET, nicht mitgeliefert** (CMakeLists, `qt_add_resources` mit
  `BASE ${QT_TRANSLATIONS_DIR}` aus `qmake -query`). Der naheliegende Weg — jedes der drei
  Deployment-Werkzeuge die Datei kopieren lassen — wären drei Konfigurationen für dieselbe
  Datei (macdeployqt kopiert `translations` **nicht**, windeployqt schon, linuxdeploy je nach
  Plugin), und der Fehler träfe **nur die gepackte App**, nie den Entwickler-Build. Als
  Ressource liegt sie überall unter `:/i18n/`. Fehlt sie in einer Qt-Installation, gibt es
  eine CMake-**Warnung** und `test_i18n` wird gar nicht erst angelegt — ein roter Test wäre
  hier ein Umgebungsproblem, keine Regression. Gegengeprüft: die aqt-Installationen auf
  dem Windows-Bau-Rechner und im `qtcache` (Linux) führen `qtbase_de.qm` beide.
  🔑 Messfalle: In einer `.qm` stehen die Texte **UTF-16BE**, ein ASCII-`grep -a` auf das
  Binary findet sie also prinzipiell nicht. Ressourcen*namen* legt Qt dagegen unkomprimiert
  als UTF-16BE ab — `"qtbase_de".encode("utf-16-be")` im Binary zählen ist damit der
  belastbare A/B-Beleg für die Einbettung (vorher 0, nachher 1).
- App-Icon: `resources/appicon/` (SVG → icns/ico/png via `generate.sh` + Qt-`svgrender`-
  Mini-Tool, da kein rsvg/inkscape auf den Maschinen). Seit 2026-09-28 **randlos** in der
  Familiensprache (Squircle `rx 229` auf 1024 wie MacPCAN, Motiv-bbox
  ≈ 76 %); vorher belegte die Kachel nur 82 % der Leinwand und wirkte auf Windows/Linux/
  macOS ≤ 15 echt ~20 % kleiner als die Geschwister.
  ⚠️ **Der `svgrender` (QtSvg) wertet `clip-path` nicht aus** — per Clip begrenzte
  Überlagerungen laufen über die Ecken, die dann nicht transparent sind (gemessen: Alpha 46
  statt 0). Eine reine Alpha-bbox-Prüfung zeigt das **nicht** (100 % stimmt trotzdem);
  Messgerät ist das Alpha in den Ecken. Deshalb Überlagerungen selbst als `rx 229`-Rechteck.
  ⚠️ Kein `setWindowIcon` unter macOS — das Dock-Icon liefe sonst an der
  System-Normalisierung von macOS 26 vorbei und wäre größer als alle anderen.
  🔑 **Windows bezieht das Icon an zwei Stellen, beide mit eigener Falle (QTMUX-137):**
  (1) die EXE-Ressource (`qtmux.rc` → `IDI_ICON1`, daraus auch Taskleiste/Fenster über Qts
  Klassen-Icon) — CMake/Ninja verfolgt die `.ico` hinter der `ICON`-Anweisung **nicht**
  (`ninja -t deps`: `#deps 0`), ein inkrementeller Build bettete ein geändertes Icon nie ein
  (1.9.4/1.9.5 gingen vom Bau-Rechner mit dem alten raus); darum `OBJECT_DEPENDS` am `.rc`.
  (2) das MSI-`<Icon>` für Startmenü-Verknüpfung und „Apps & Features" — Windows Installer
  legt es als `%WINDIR%\Installer\{ProductCode}\<Id>` ab, die Endung der Id entscheidet über
  die Deutung. Stand bis 1.9.5 dort die EXE unter `qtmux.ico` (Magic `MZ`), scheiterten
  strikte ICO-Lader (weißes Blatt), während `ExtractIconEx` den Inhalt schnüffelt und das
  EXE-Icon zeigt — ein Shell-Rendering allein ist darum **kein** Gegenbeweis. Quelle ist jetzt
  die echte `.ico`. Messgerät: Magic der Cache-Datei bzw. Stream `Icon.qtmux.ico` im MSI,
  und das größte `RT_ICON` der EXE gegen die Repo-`.ico`.
  (3) **Die Startmenü-Verknüpfung trägt seit QTMUX-143 KEIN `Icon=` mehr** — das MSI-Icon
  oben gilt nur noch für ARP. Grund (2026-10-10 auf dem Bau-Rechner gemessen, 1.9.6 → 1.9.7): ein
  Tabellen-Icon liegt im `{ProductCode}`-Ordner, den jedes Update löscht; die an die
  Taskleiste **angeheftete** Kopie der Verknüpfung behält den toten Pfad → weißes Blatt nach
  jedem Update. Ohne `Icon=` schreibt Windows Installer `IconLocation ,0`, und die Shell nimmt
  Symbol 0 der `qtmux.exe`. Riegel `installer/msi-shortcut-icon-check.ps1` (aus MacPCAN
  vendiert) liest im gebauten MSI die Shortcut-Tabelle. Wer VOR dem ersten Update mit dem Fix
  angeheftet hat, muss einmal neu anheften. Regel und Messung: MacPCAN `docs/SHARED.md`.

### macOS-Spezifika
- **Sprache:** Translator + `singletonInstance(App)` VOR `loadFromModule` installieren;
  native App-Menü-Standarditems folgen **AppleLanguages** → in `main.cpp` vor
  `QGuiApplication` per `CFPreferencesSetAppValue` aus `ui/language` setzen (argv-Injektion
  wirkt NICHT); Laufzeit-Wechsel greift fürs native App-Menü erst nach Neustart.
- Native Menüs rendern keine QML-Icons (QTMUX-13, deferred).
- **Quake-Modus:** Carbon `RegisterEventHotKey`, ohne Bedienungshilfen-Rechte; Windows/Linux Stub. Die Taste wählt
  `quakeKeyFor` (`src/core/GlobalHotkey.h`, Regeln dort; Test `test_quakekey`) nach den Zeichen der Belegung
  (QTMUX-252). 🔑 Bis dahin stand 0x32 fest da: auf einer deutschen ISO-Tastatur ist das „<“, „^“ hat dort 0x0A. Auf einer
  ANSI-Tastatur gibt es 0x0A nicht. `UCKeyTranslate` liefert für beide Bauarten dieselbe Tabelle (gemessen, macOS 27), darum
  braucht die Wahl zusätzlich `KBGetLayoutType(LMGetKbdType())`. Einen Wechsel der Belegung meldet macOS (Benachrichtigung
  über die Eingabequelle), einen der Tastatur nicht; darum liest `refresh()` auch beim Aktivwerden des Fensters neu.
  Angemeldet wird ohne `kEventHotKeyExclusive`: Laut Header gelingt das auch, wenn ein anderes Programm die Kombination hat;
  ein Fehlschlag (`failed`) sagt darum nichts über andere Programme.
  Tests melden nie eine echte Taste an (`tests/SilentHotkey.h`).
  Session-Nav macOS: `Meta+Tab` (Ctrl+Tab = Cmd+Tab gehört dem OS).
- Einstellungen-Shortcut bewusst String „Ctrl+," statt `StandardKey.Preferences`
  (macOS verschöbe ihn ins App-Menü).

### Verbindungen, Vault, Profile
- **SSH/SFTP über System-Clients im PTY** (Auth/known_hosts „funktionieren einfach";
  SFTP: interaktives `sftp` bis zum `sftp> `-Prompt getrieben). Ein Rechnername wird nie als Option
  gelesen: Vor dem Ziel steht bei beiden `--`.
- **SecretsVault:** Pure-Qt-Krypto (PBKDF2-HMAC-SHA512, 210k Iterationen; HMAC-SHA256-
  CTR-Keystream, Encrypt-then-MAC) — bewusste dependency-free-Abwägung, kein AES.
  **Vault-Verwaltung ist NIE über MCP exponiert** (Sicherheitsgrenze); Profile speichern
  nur den **Geheimnis-Namen** (`passwordSecret`), Auflösung intern.
- SSH-Passwort-Auto-Fill (Regeln unter „Passwort aus dem Tresor“), **genau einmal** senden (kein
  Lockout); Login-Scripts einmal am ersten OSC-133-Prompt bzw. 800 ms nach dem Start, bei ssh nach der Anmeldung —
  beides NICHT beim Restore.
- 🔴 **Startzeilen nie in eine Frage von ssh (QTMUX-254, `Session::watchLogin`):** Die erste Ausgabe von ssh kann die Frage nach
  Hostschlüssel, Passwort oder Code sein, darum gehen Startzeilen erst nach der Anmeldung hinaus. Signal ist der Betrieb des lokalen Terminals (`Pty::mode`): zeilenweise, solange ssh fragt, roh ab der
  Anmeldung, auch bei `-J` und geteilter Verbindung (gemessen, OpenSSH 10.6p1 unter macOS). Es heißt „Anmeldung vorbei“, nicht
  „Shell bereit“. Fällt es zurück, beginnt die Frist neu. **Grenzen:** Fragen, die der Server erst in der Sitzung stellt (Menü,
  `sudo` im Profil), sind so nicht zu erkennen. Windows gibt den Betrieb nicht heraus: Dort schickt sie nur ein gemeldeter
  Prompt oder der Mensch (Knopf am Pane, `loginScriptHeld`). Der Schutz gilt auch, wenn das Programm einer lokalen Sitzung `ssh` ist
  (`PtyBackend::startedSsh`). Tests `test_loginscript`, `test_loginheld`.
- 🔴 **Passwort aus dem Tresor nur vor dem Ende der Anmeldung (QTMUX-254, `Session::scanForPasswordPrompt`, Regeln in `SshQuestion`):** Es geht
  nur hinaus, wenn die letzte, offene Zeile die Passwortfrage von ssh ist, das Terminal die Eingabe verbirgt und die Frage den Rechner aus
  dem Profil meint. Wen ssh meint, sagt `ssh -G` (Benutzer, `HostName`, `HostKeyAlias`); gefragt wird es erst, wenn eine Passwortfrage offen
  steht, höchstens fünf Sekunden lang. Mit dem Rohbetrieb verschwindet das Passwort aus der Sitzung, gesendet oder nicht, ebenso, sobald jemand in die
  verdeckte Frage tippt. Im Zweifel antwortet der Mensch: immer bei Sprungrechner oder `ProxyCommand` (der Text der Frage belegt nicht, wer
  fragt; Hinweis am Pane über `passwordByHand`), bei `ssh -G` ohne Ergebnis, bei einem Hostschlüssel, den die Konfiguration ohne Rückfrage neu angenommen hat (als bestätigt gilt er nur, wenn ssh laut Konfiguration fragt, `Target::asks`, nie allein wegen des Textes einer Frage; ob ein Mensch oder ein Agent „yes“ geschickt hat, unterscheidet QTmux nicht), bei einer
  Konfiguration, die so etwas verschweigen könnte (`Target::silentKeys` aus `StrictHostKeyChecking`, `LogLevel`, `VerifyHostKeyDNS` und
  `NoHostAuthenticationForLocalhost`; als sicher zählen nur bekannte Werte, ein fehlender oder neuer Wert nicht, denn `ssh -G` nennt dasselbe je nach Version anders), bei `LogLevel DEBUG` bis `DEBUG3` und gesetztem `LogVerbose`, auch wenn der Schlüssel bekannt ist (`Target::chatty`: zwischen den Meldungen von ssh kann Text des anderen Rechners stehen; bei `VERBOSE` und darunter nicht, gemessen mit OpenSSH 10.6p1), und bei Fragen mit anderem Wortlaut (`LDAP Password:`). ⚠️ `ssh -G` führt `Match exec` aus der
  Konfiguration ein weiteres Mal aus. **Windows** (Betrieb nicht lesbar): Dort trägt QTmux das
  Passwort nicht ein, der Mensch tippt es (Hinweis am Pane und im Profil). Der Hinweis am Pane erscheint nur, wenn die Frage
  einen Rechner nennt; ein bloßes `Password:` kann auch von einem Programm auf dem Server stammen. **SFTP** (`SftpClient::onLoginQuestion`) folgt denselben Regeln; dort kann niemand tippen, darum
  endet jeder andere Fall mit einem Satz im Dialog, eine unbekannte Frage nach einer Sekunde. Steht im Ziel hinter dem ersten Zeichen ein Doppelpunkt (`rechner:pfad`) oder eine eckige Klammer (`[::1]`), meinen `sftp` und `ssh -G` nicht sicher denselben Rechner, dann geht das Passwort nicht hinaus. Unbekannte
  Hostschlüssel nimmt der SFTP-Browser nicht selbst an: Es gilt die Konfiguration des Menschen, mit derselben `known_hosts` wie in der SSH-Sitzung. Das
  Passwort geht nur an einen Schlüssel, der vor der Verbindung bekannt war, auch bei `StrictHostKeyChecking no` oder `accept-new` (`hostKeys`,
  gelesen aus den Meldungen von ssh, darum `LogLevel=INFO`). Der Satz steht umbrochen in einem Kasten über den Knöpfen (`sftpNote`), die
  Warnung vor einem geänderten Schlüssel rot (`keyAlarm`); den Platz gibt die Dateiliste her, damit kein Knopf wandert. Im Statusfeld stehen nur kurze Zustände.
  Text aus fremder Ausgabe geht vorher durch `SftpClient::foreign` (eine Zeile, ohne Steuerzeichen, begrenzt). Im niedrigen Fenster rollen der Profil-Dialog und im winzigen
  Pane die Hinweise zur Anmeldung. Tests `test_loginscript`, `test_sftplogin`, `test_loginheld`.
- Profile: `ConnectionProfileRegistry` (QSettings); der Editor speichert über `storeProfile`, das ein anderes Profil gleichen Namens nie ersetzt. Die Registry kennt
  keine Sessions — Starten macht QML (`window.connectProfile`).
- Hotkeys: `HotkeyRegistry` (Gui-frei, nur Overrides persistiert, Multi-Chord);
  während des Aufnahme-Dialogs alle App-Shortcuts deaktivieren.
- Color-Schemes: je ein Schema für Hell und Dunkel; `Theme` leitet ALLE Chrome-Farben
  aus dem aktiven Schema ab; Import iTerm/Xresources/Ghostty.

### Plugin-System (QTMUX-8/9)
- SDK `QTmuxPlugin.h` (IID `com.qtmux.PluginInterface/1.0` — bei inkompatiblen Änderungen
  hochzählen); Plugin linkt `qtmux_core` statisch. `PluginHost`-Suchpfade:
  `QTMUX_PLUGIN_DIR` → `<App>/plugins` → macOS `Contents/PlugIns` → `<AppData>/plugins`.
  Restore überspringt fehlende Plugins still. `qt_add_plugin` ohne Namespace-`CLASS_NAME`.
- **MacPCAN** (`plugins/macpcan/`, nur APPLE): CAN-Bus als Terminal-Backend, zwei Typen
  (`pcan` = Hardware, `pcan-mock` = Demo, bewusst ohne stillen Fallback). Aufbau, PCBUSB-
  Einbindung über `QTMUX_PCBUSB_DIR`, Terminal-UX, Fallen und v1-Backlog stehen in
  [plugins/macpcan/README.md](../plugins/macpcan/README.md) — dort pflegen, nicht hier.
- **Quelle von PCBUSB (QTMUX-260):** „Über QTmux“ nennt MacCAN mit Version und Link (`qml/Ui/AboutPcbusb.qml`), nur
  unter macOS, mit geladenem CAN-Plugin oder wenn die Bibliothek im eigenen Bündel liegt (das Plugin kann ausfallen). Einzige Stelle für Version und Adresse ist
  [cmake/Pcbusb.cmake](../cmake/Pcbusb.cmake). Das Paket trägt EULA, Copyright und README
  (`Contents/Resources/PCBUSB-*.txt`) und die Bibliothek unverändert. Bis 1.14.1 nahm
  `macdeployqt` ihr Symbole, weil das Plugin einen festen Suchpfad auf den PCBUSB-Ordner trug; der ist weg
  (`tools/rpaths/check_rpaths.py` am DMG), und `installer/build-dmg.sh` legt zur Sicherheit das Original zurück; `tools/pcbusb/check_pcbusb.py` vergleicht es am eingehängten
  DMG Byte für Byte bis auf die Signatur. Tests `test_aboutpcbusb`, `test_check_pcbusb`.

### Shells (Windows)
- `ShellRegistry`: cmd/PowerShell/pwsh + **„Eingabeaufforderung (Clink)"** wenn Clink
  installiert (GPL — bewusst nicht gebündelt, nur erkannt; `program` = komplette
  Kommandozeile, `PtyBackend` zerlegt via `splitCommand`). AutoRun-Dedup: ist Clink per
  cmd-AutoRun aktiv, wird der redundante Eintrag ausgeblendet.

### MCP-Server (45 Tools, in Fassung 2026-07-28 zusätzlich 2 Task-Werkzeuge)
`src/server/McpServer.{h,cpp}`, HTTP/JSON-RPC, **Vorgabe** `127.0.0.1:7345`; Tool-Referenz in
`docs/MCP.md`. Kernpunkte:
- **Zwei Protokollfassungen, eine Weiche je Anfrage (QTMUX-162).** `mcphttp::classify`
  ([src/server/McpHttp.h](../src/server/McpHttp.h)) entscheidet anhand von `_meta` und der
  Kopfzeile `MCP-Protocol-Version`; `initialize` wählt immer den alten Weg, und dessen Code
  ist unverändert geblieben (Wächter: `legacyInitializeIsByteIdentical`,
  `legacyToolsListOnlyJustifiedChanges` gegen Referenzdateien vom Stand 1.10.1 in
  `tests/data/mcp/`). Die neue Fassung läuft in `McpServer::handleModern`.
  🔑 **Tasks liegen Gui-frei in [src/core/TaskStore.h](../src/core/TaskStore.h)** (Uhr
  austauschbar, Test `test_taskstore`); der Server entscheidet nur, wann einer endet.
  `await_events` endet **träge**: erst die nächste Abfrage sieht nach, ob Ereignisse
  vorliegen (`advanceTask`) — der Hub braucht dafür keinen weiteren Zuhörer.
  🔑 **Besitz wird bei JEDER Abfrage geprüft, nicht nur beim Anlegen:**
  `procinfo::tcpClientBelongsTo` sieht nur die Sockets im Prozessbaum der Besitzer-Session
  an (gemessen 2026-11-26 an 1040 Prozessen: rund 0,7 ms gegen 1,8–1,9 ms für die volle
  Suche über alle Prozesse, Test `test_procowner`). ⚠️ **Unter Linux liest QTmux
  `/proc/<pid>/fd` mit `readdir`/`readlink`, nicht mit `QDir`/`QFile`:** `entryList` ohne
  Typ-Filter liefert nichts, Links ohne existierendes Ziel (`socket:[n]`) fehlen auch mit
  Filter, und `symLinkTarget` macht daraus einen Pfad. Bis 2026-11-27 fand die Suche dort
  darum nie einen Client (der erste CI-Lauf auf Linux zeigte es); lokale Aufrufer blieben
  ohne Session, also abgelehnt statt fremd zugeordnet. Ein neuer Claude-Code-Prozess nach
  `--resume` liegt wieder im Baum, darum gilt die Kennung prozessübergreifend.
  🔑 **Lebendschwelle = 3 Abfragetakte** (6 s in der ersten Minute, danach 15 s), aus der
  Messung abgeleitet: Claude Code fragte auch während eines langen Zugs und während
  `/compact` im Takt nach (größter Abstand 2,04 s bzw. 5,01 s). Ein Posteingang ohne
  Lebenszeichen bekommt keine Nachricht mehr; ein beendeter, den 3 Takte lang niemand
  abholt, gibt seine Nachrichten an den Direktweg und trägt danach nur noch einen Hinweis
  (kein zweites Exemplar nach einem späten `--resume`).
  🔑 **Fristen auf der monotonen Uhr, Zeitstempel von der Wanduhr** (`TaskStore` mit zwei
  Uhren): Ein Zeitabgleich oder Ruhezustand verschiebt keine Frist. In `onTaskTimer` laufen
  die nicht abgeholten Posteingänge vor den abgelaufenen Puffern, damit bei einem Sprung
  die ältere Nachricht zuerst hinausgeht.
  🔑 **Wo kein Programm mehr läuft, wartet niemand:** Steht die Ziel-Session an der nackten
  Shell, puffert `send_message` nicht (der Direktweg lehnt sofort ab, wie bis 1.10.1), und
  ein nicht abgeholter Posteingang behält seine Nachricht für ein späteres `--resume`, statt
  sie an eine Shell-Eingabe zu geben.
  🔑 **Eine Verbindung, eine Anfrage** (`m_requestTaken`): Der Server antwortet mit
  `Connection: close`; was danach auf derselben Verbindung eintrifft, wird verworfen. Vorher
  konnten zwei `wait_for_events` auf einem Socket hängen, und das Aufräumen eines Polls
  verschob die Indizes des anderen.
  🔑 **Nach dem Senden den Puffer nicht mehr anfassen:** `sendHttpJson` trennt, und bei einer
  lokalen Gegenstelle kann `disconnected` sofort feuern; der Handler entfernt den Eintrag
  aus `m_buffers`. Die alten Pfade 401/413 schrieben danach noch in die Referenz (im Test
  mit Client im selben Prozess als Heap-Fehler sichtbar, an der Release-Instanz 1.10.1 in
  fünf Versuchen nicht ausgelöst).
- **GET-Antwort 405 statt 200 am MCP-Pfad (QTMUX-162).** Ein MCP-Client fragt mit GET nach
  einem Ereignisstrom; der alte Status-Abruf beantwortete das mit 200 und JSON, und
  Claude Code 2.1.332 fragte darauf jede Sekunde neu (gemessen an 1.10.1, 90 GETs in 90 s
  je Sitzung; mit 405 bleibt es bei einer Anfrage, mit der neuen Fassung kommt gar keins).
  Der Status bleibt unter `GET /`, weil nur dieser Pfad dokumentiert und benutzt war
  (`docs/MCP.md`, `tools/pf/README.md`, Abnahme-Rezept QTMUX-127).
- **Netzzugang ist eine WAHL, und sie kostet ein Token (QTMUX-127).** Bind-Adresse:
  `QTMUX_MCP_BIND` > Einstellung `mcp/bindAddress` > `127.0.0.1`; Regeln Gui-frei in
  [src/server/McpAccess.h](../src/server/McpAccess.h) (Test `test_mcpaccess`, 13 Fälle),
  bedient über Einstellungen → Agenten & MCP (Schalter „Im Netzwerk erreichbar",
  Adressfeld, Token anzeigen/kopieren/neu erzeugen) und die Palette.
  🔑 **Ungültige Adresse fällt auf Loopback zurück, nie auf `Any`** — ein Tippfehler in
  der Einstellung darf den Server nicht ins Netz stellen; kein DNS (blockierte den Start
  und ein Name kann auf eine fremde Adresse zeigen). Gegentest: mit `Any` als Fallback
  fällt `invalidAddressFallsBackToLoopbackWithReason`.
  🔑 **Nicht-Loopback ⇒ Token-Pflicht für ALLE Anfragen**, auch die lokalen: `send_text`
  ist Befehlsausführung unter unserer UID. Ohne Token **startet der Server nicht**
  (`mcp.lastError` + qWarning) statt „unsicher, aber es läuft". Loopback bleibt
  tokenfrei — bestehende lokale Clients laufen unverändert.
  🔑 **Auto-Erzeugung nur, wenn die Öffnung aus der EINSTELLUNG kommt**: dann gibt es
  eine Oberfläche, die das Token anzeigt. Kommt sie aus `QTMUX_MCP_BIND` (Skript, CI),
  bekäme es niemand zu sehen → Startverweigerung ist die ehrlichere Antwort.
  🔑 Vergleich zeitkonstant, leeres erwartetes Token passt **nie**; 401 antwortet **vor**
  dem Ansehen des Rumpfes, dazu ein Deckel von 4 MiB je Request (vorher wuchs der Puffer
  unbegrenzt). `mcp/token` steht bewusst **nicht** in der Export-Allowlist (`SettingsIo`),
  `mcp/bindAddress` schon. Zweite Schicht auf Netzebene: [tools/pf/](../tools/pf/) (macOS).
- **Controller-Auto-Erkennung** beim `initialize`: TCP-Port → PID → **Prozess-Vorfahren-
  kette** bis zur Session-Shell-PID (macOS gibt Environments fremder Prozesse nicht mehr
  heraus — daher Hierarchie statt `QTMUX_SESSION_ID`-Lesen); Fallback `attach_controller`.
  🔑 **Nur bei Loopback-Peer** (QTMUX-127): Die Heuristik sucht einen Prozess auf DIESER
  Maschine; bei einer Verbindung aus dem Netz gibt es ihn nicht, und ein lokaler Prozess
  mit zufällig gleichem Quellport würde fälschlich zur Controller-Session erklärt. Aus
  dem Netz gilt darum „unbekannt" (-1) → solche Clients müssen `sessionId` mitgeben.
  Positivkontrolle beim Prüfen ist Pflicht (sonst „behebt" man es durch Abschalten):
  LAN-Aufruf → `mcpController:false`, Aufruf **aus** einer Session → `true`.
- **Die Zugriffseinstellungen sind über MCP bewusst NICHT änderbar** — nur lesbar über
  `get_server_info` (ohne Token-Wert). Ein Fernsteuerungs-Endpunkt, der seine eigene
  Zugriffskontrolle umkonfigurieren kann, hat keine; dieselbe Linie wie beim Vault.
- **Long-Poll `wait_for_events`**: vor `callTool` abgezweigt, Socket bleibt offen
  (`PendingPoll` + QTimer, Default 25 s); `disconnected`-Handler räumt Polls ab.
- **Layout/Profile-Tools (QTMUX-29):** Layout und Windows leben in QML → diese Tools laufen
  über `*Requested`-Signale, deren QML-Handler **synchron** (Direct-Connection) läuft und über
  die **`provideResult`-Brücke** (`bridgedCall`) antwortet; ohne UI → „UI nicht verbunden".
  `list_profiles` liefert nur Flags, `connect_profile` löst Vault-Passwörter **intern**.
- **QTMUX-31 (`send_text`):** Das Enter geht **zeitlich abgesetzt** raus
  (`Session::writeWithEnter`, Tool-Parameter `enterDelayMs`). TUI-Apps
  (belegt mit Claude Code) werten einen in EINEM Rutsch ankommenden Block als
  Einfügevorgang → das `\r` wurde zum Zeilenumbruch im Eingabefeld statt zum Absenden,
  und der Aufruf meldete trotzdem `ok`. Regressionstest bricht bei `enterDelayMs: 0`.
- **Paste-Rahmung für Text-Nutzlasten (`Session::writePasted`):** Lange/mehrzeilige
  `send_text`-Nutzlasten wurden von der Ziel-TUI gestückelt gelesen und
  **teil-abgeschickt** (zeitbasierte Einfüge-Heuristik las ein `\n` an einer
  Chunk-Grenze als Tastendruck; QTmux selbst liefert FIFO-sauber — beide PTY-Wege
  gemessen). Fix: `send_text` (beide Zweige), `SessionModel::sendText` und die
  Warteschlangen-Zustellung rahmen über `startPaste()`/`endPaste()` — libvterm
  sendet die Marker **nur bei aktivem DECSET 2004**, derselbe Weg wie der
  GUI-Paste (`doPaste` nutzt seither ebenfalls `writePasted`). 🔑 Zwei Regeln:
  ein eingebettetes `ESC[201~` wird **entfernt** (Rahmen-Ausbruch — sonst liefe
  der Rest wieder als Tastendrücke; Test `tst_pastewrite` mit Mutationsprobe),
  und der `enterDelayMs`-**Default** skaliert mit der Größe
  (`Session::pasteEnterDelayMs`, 60 ms + 1 ms je 8 Byte, Deckel 2000 ms) als Netz
  für Ziele ohne Modus 2004 — explizite Werte gewinnen unverändert.
  ⚠️ `send_keys` bleibt bewusst **ungerahmt**: Tastensequenzen in Paste-Markern
  wären Inhalt statt Tastendrücke.
- **`send_keys` (benannte Tasten im tmux-Stil):** `send_text` transportiert nur Text —
  rohe Steuerbytes überleben den JSON-/MCP-Transport nicht (kamen als leerer String an),
  und Escape-Formen landeten als Literaltext; damit ließ sich ein TUI-Eingabefeld weder
  leeren (`C-u`) noch steuern (Esc, `C-c`, Pfeile). `send_keys` nimmt eine **Liste**
  benannter Ausdrücke (`["C-u","neuer Text","Enter"]`): Chords (`C-`/`M-`/`S-`, auch
  kombiniert), Sondertasten (Enter, Escape, Tab, BTab, Backspace, Space, Pfeile,
  Home/End, PageUp/PageDown, Delete, Insert, F1–F12; Modifier xterm-konform als
  CSI-Form, `C-Right` → `ESC[1;5C`), alles Unerkannte ist Literaltext (tmux-Verhalten).
  Übersetzung Gui-frei in [KeyEncoding](../src/core/KeyEncoding.cpp)
  (`encodeNamedKey`, Tests in `tst_keyencoding`). 🔑 Drei bewusste Regeln: **erst alles
  übersetzen, dann senden** (ein Tippfehler-Chord bricht ab, statt dass die TUI halbe
  Eingaben sieht — als Literal gesendet stünde `C-uu` wortwörtlich im Feld); ein
  **abschließendes Enter** geht wie bei `send_text` zeitlich abgesetzt raus (QTMUX-31,
  `enterDelayMs`); `S-`/`M-Enter` folgen QTMUX-43 (ESC CR = Umbruch einfügen).
- **QTMUX-30/37 (Ereignis-Kanal — die Quelle ist das Problem, nicht der Kanal):** QTmux
  leitet **nichts** aus Bildschirm/Prozesszustand ab; ein Claude-Code-Worker meldet von sich
  aus nichts (auch keine Bell). Deshalb Ehrlichkeit statt erzwungener Ereignisse:
  `subscribe_events` meldet je Quelle `hasPostedEvents`, `wait_for_events` bricht ohne Abo
  **sofort** ab (statt 25 s Stille) und legt bei Leerlauf einen `hinweis` bei. Worker
  ereignisfähig machen: Stop-Hook auf `shell-integration/qtmux-emit.{sh,ps1}` — **als Skript,
  nicht als curl-Einzeiler** (die dreifache Escape-Verschachtelung scheitert still und sieht
  aus wie „gerade passiert nichts"). Und: `wait_for_events` ist ein **Abholen** — es erreicht
  einen **beschäftigten** Agenten nicht; wecken kann nur dessen Umgebung, am Ende eines
  Hintergrundbefehls → `qtmux-wait.{sh,ps1,cmd}`. 🔑 Vier Fallen, jede erzeugt einen stumm
  nichts meldenden Wächter: `timeoutMs` **unter** dem HTTP-Timeout halten; `nextSeq` **immer**
  fortschreiben (sonst Endlos-Poll über dieselben gefilterten Ereignisse); Gesamt-Deckel auch
  **im laufenden Poll** prüfen (sonst überzieht er um eine Poll-Länge); POSIX-`read` verwirft
  das letzte Element ohne `\n` (`printf '%s'` → leeres `kinds`-Array → serverseitig „kein
  Filter" = alles; nur der **Gegentest** mit einem nicht passenden Ereignis zeigt das).
- **`get_layout`:** liefert `{layout, windowId, activePaneId, sessions}` — der Baum allein
  verschweigt, welche Sessions in **keinem** Pane liegen (laufen, aber unsichtbar).

