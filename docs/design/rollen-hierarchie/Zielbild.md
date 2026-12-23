# Rollen, Hierarchie und exakte Wiederherstellung — Zielbild

Stand 2026-12-19. Abschnitt „Entscheide“ ist mit dem Anwender abgestimmt und verbindlich; der
Rest leitet sich daraus ab. Umgesetzt ist davon noch nichts. Der Befund zur Wiederherstellung
ist gemessen: [messrunde-wiederherstellung.md](messrunde-wiederherstellung.md).

## Anlass

QTmux behandelt alle Sitzungen gleich. Wer mit vielen Agenten arbeitet, arbeitet aber in einer
Hierarchie: Einer koordiniert, mehrere führen aus, einer prüft, und über mehreren Projekten
steht jemand, der sie auf gleichem Stand hält. Heute lebt das nur als Konvention in
Auftragstexten. QTmux soll Familien, Projekte, Rollen und Aufträge kennen, sie deutlich und
sparsam zeigen, sie grafisch festlegen lassen und jeder Rolle über MCP genau die Auskunft und
die Handgriffe geben, die ihr zustehen.

Voraussetzung ist ein Fundament, das heute fehlt: Nach einem Neustart kommt nicht jede Sitzung
genau so zurück, wie sie verlassen wurde, vor allem nicht bei mehreren Agenten im selben
Verzeichnis. In einer Hierarchie wäre das ein Durcheinander. Deshalb kommt zuerst die exakte
Wiederherstellung.

Nicht Ziel: Funktionen einer Entwicklungsumgebung (Editor, Symbole, Diff-Ansicht).

## Entscheide

| Thema | Entscheid |
|---|---|
| Hierarchie | Baum durch Zugehörigkeit: Familie ⊃ Projekt ⊃ Sitzung. Jede Sitzung hängt an genau einem Knoten; der Knoten darf auch die Familie sein (gemeinsame Reviewer, Tester, Server-Sitzungen). |
| Rollen | Meta-Coordinator, Coordinator, Worker, Reviewer (mit Prüfprofilen, z. B. je Geheimhaltungsstufe oder Betriebsumgebung), Tester. Dazu „ohne Rolle“. Ein rein lesender Beobachter kommt später; Rollen sind intern Rechtebündel. |
| Befehlskette | Strikt mit Einblick: Der Meta-Coordinator weist nur Projekt-Coordinatoren an, darf aber alles in seiner Familie sehen und lesen. |
| Reviewer | Nur beanstanden: liest, schreibt Befunde, urteilt. Ändern muss der Worker. |
| Rechte | Gestuft: erst protokollieren („wäre abgelehnt worden“), dann durchsetzen. Sitzungen außerhalb eines Projekts verhalten sich wie bisher. |
| Erschaffen | Der Coordinator entscheidet frei über Agent, Modell, Verzeichnis und Optionen; begrenzt ist nur die Höchstzahl je Projekt. |
| Aufträge | Kleines, dauerhaftes Auftragsbuch in QTmux; an der Kachel sichtbar, über MCP abfragbar. |
| Prüfkette | Das Projekt legt die Tore fest (Test, Review je Prüfprofil). Der Coordinator kann sie nicht umgehen; Ausnahmen je Auftrag erteilt nur der Mensch in QTmux. |
| Auslieferung | Eigener Schritt nach „freigegeben“; die Freigabe für Push, Tag, Release und Veröffentlichung gibt die nächsthöhere Stelle, je Projekt einstellbar „nur der Mensch“. |
| Projekt | QTmux schlägt es aus Git-Wurzel und Worktrees vor, der Mensch bestätigt. Gruppen werden beim Umstieg zu Projekten. |
| Farbe | Die Rolle gibt die Farbe vor, in allen Projekten gleich; QTmux setzt sie an der Kachel und, wo der Agent es kann, in dessen Prompt-Leiste. |
| Bedienort | Seitenleiste für den Alltag plus eigene Übersicht (Organigramm) für Aufbau und Gesamtblick. |
| Agenten | Technik agenten-neutral über Vorlagen in der Registry. Erstes Release: Claude Code voll belegt, andere soweit messbar; Lücken zeigt die Kachel an. |
| Komfort | Als letzter Block: Bildvorschau für Pfade und Links, Bild aus der Zwischenablage einfügen, Dateien per Ziehen, Inline-Grafik (Kitty, iTerm2, Sixel). |
| Zuschnitt | Fundament zuerst, Design parallel, Rollen in zwei weiteren Releases. |

Vergleichbare Werkzeuge wurden angesehen (eine Aufgabenschlange als Agenten-Plugin, eine
Agenten-Umgebung mit Coordinator und Postfächern). Keines hat eine Ebene über den Projekten oder
ein grafisch festlegbares Rollenmodell. Übernommen sind drei Ideen: Der Prüfer prüft den
gelieferten Commit und nicht den Bericht des Agenten, jede Meldung trägt die Kennung ihres
Auftrags, und Koordinatoren werden geweckt statt zu pollen.

## Entscheide zum Entwurf (2026-12-20)

Der Entwurf des Designers liegt in [README.md](README.md). Der Abgleich mit diesem Zielbild
ergab Abweichungen und Lücken; der Anwender hat dazu entschieden. Wo der Entwurf und diese
Tabelle sich widersprechen, gilt die Tabelle.

| Nr. | Thema | Entscheid |
|---|---|---|
| 3 | Einstellung beim Update | Ein gespeichertes „jüngste im Verzeichnis“ wird einmalig auf „gemeldete Sitzung“ umgestellt. Übergangsregel für Agenten ohne bekannte Kennung: Steht genau ein Agent im Verzeichnis, gilt für ihn einmalig noch „jüngste im Verzeichnis“; bei mehreren startet jeder frisch, und der Bericht nennt es. |
| 4 | Hook beim Anwender | Der Hook `qtmux-agent-session.sh` kommt erst mit dem Release in dessen Einstellungen. |
| 5 | Bericht, Ort je Sitzung | Solange es keine Projekte gibt: der Gruppenname, sonst nichts. |
| 6 | Fortsetzen scheitert | Fehlt das Gespräch, startet QTmux den Agenten einmal frisch und nennt es im Bericht. Ein zweiter Versuch findet nicht statt. Vorher messen, was der Agent bei unbekannter Kennung tut. |
| 7 | Bericht, Fußzeile | Nur das Belegte: „Alle übrigen Agenten haben ihr Gespräch zurück.“ |
| 8 | Bericht, Zählweise | Gezählt werden Agenten, nicht Sitzungen ohne Agent. |
| 9 | Bericht, weitere Gründe | Texte für „Einstellung jüngste im Verzeichnis“ und „hartes Ende“ werden im Stil des Entwurfs vorgeschlagen und vom Anwender abgenommen. Ist das Wiederherstellen abgeschaltet, erscheint nichts. |
| 10 | Bericht, Hinweiszeile | Sie erscheint nur, wenn etwas anders kam, als vor dem Beenden angezeigt war. Kennzeichen an der Kachel und Zähler in der Statusleiste stehen unabhängig davon. |
| 11 | Kürzel der Übersicht | ⌘⇧H bzw. Strg+Umschalt+H (das Kürzel des Entwurfs ist „senkrecht teilen“). |
| 12 | Projekt ohne Familie | Die Familie ist freiwillig. Projekte ohne Familie stehen auf oberster Ebene; das Feld „Familie“ kommt mit Stufe 5 in den Dialog. |
| 13 | Projekteinstellungen | Oberfläche für Prüfkette, Prüfprofile, Auslieferungsregel und Höchstzahl: Nachtrag beim Designer vor Stufe 4. |
| 14 | Auftrag an der Kachel | Wie im Entwurf: Kennung und Stufe in Zeile 2, der Pfad steht dann im Flyout. |
| 15 | Linien | Die Führungslinie der Seitenleiste zeigt Zugehörigkeit. Verbindungslinien („steuert“) gibt es nur in der Übersicht. |
| 16 | Tore | Die Prüfkette ist nicht begrenzt. Die Kachel zeigt bis zu vier Kästchen, ab fünf Toren die Zahl („3 von 5“). |
| 17 | Auftragszustände | „beauftragt“ ist eine Stufe in Zeile 2. „ausgeliefert“ steht nur im Auftragsbuch. |
| 18 | Begriff | „Fähigkeit fehlt“ statt „Recht fehlt“ (englisch unverändert „Missing capability“). |
| 19 | Leistenbreite | Bleibt 180 bis 420 px. |
| 20 | Zeichenweg | Gestrichelte Ränder und Linien mit `QtQuick.Shapes`; einmal messen, dass das Modul in allen drei Paketen liegt. |
| 21 | Rollenfarben | Der Kontrast wird gegen alle mitgelieferten Farbschemata als Test gerechnet. |

Zuordnung des Entwurfs zu den Stufen: Tafel 6 (Wiederherstellungsbericht) gehört zu Stufe 1;
Hinweis „Projekt erkannt“ und Dialog „Projekt anlegen“ zu Stufe 2; Farbrollen, Seitenleiste,
Übersicht und Dialog „Rolle und Zugehörigkeit“ zu Stufe 3; Auftragszeile, Tore, „Wartet auf Sie“
und die Dialoge „Ausnahme“ und „Auslieferung“ zu Stufe 4; Familienkopf, Meta-Coordinator und der
volle Fall zu Stufe 5.

Im Entwurf offen und nicht entschieden: Der Flyout-Satz „Nach einem Neustart beginnt ein neues
Gespräch.“ fehlt in der Texttabelle. Von den fünf Farbnamen für die Eingabezeile des Agenten ist
nur `blue` gemessen; nach einem neuen Gespräch (`/clear`) muss die Rollenfarbe neu gesetzt
werden.

## Entscheide zur Rechte-Regel (2026-12-20)

Der Anwender hat die offenen Fragen zur Rechte-Regel entschieden. Vier Punkte ändern die
Regel, die übrigen bestätigen sie. Im Code tragen die Stellen „ENTSCHIEDEN (Owner 2026-12-20,
Fn)“. F1 ist seit dem 2026-12-21 entschieden (E18, Abschnitt „Entscheide vom 2026-12-21 (mittags)“).

| Nr. | Thema | Entscheid |
|---|---|---|
| F1 | Nicht erkannter Aufrufer (aus dem Netz, Prozess außerhalb jeder Sitzung) | **Entschieden 2026-12-21 (E18):** Einstellung mit drei Stufen (wie heute, nur lesen, ablehnen), Vorgabe „wie heute“. Bis zum Durchsetzen darf er alles wie heute. Das Protokoll zählt seine Aufrufe je Werkzeug, sobald der Aufbau nicht leer ist, damit die Entscheidung Zahlen hat. |
| F2 | Globale Einstellungen (Design) | Nur der Mensch und Sitzungen ohne Rolle. |
| F3 | Über sich selbst | Jede Sitzung verfügt über sich selbst (sehen, lesen, Eingabe, schließen, umbenennen), auch Reviewer und Tester. Ausgenommen ist der Fokus (F12). |
| F4 | Ziel ohne Zugehörigkeit | Für jede Rolle fremd, auch für Nachrichten. |
| F5 | Nachrichten zwischen Gleichgestellten | Keine; Befunde und Fragen gehen nach oben. |
| F6 | Meta-Coordinator und Sitzungen an der Familie | Er schickt ihnen Nachrichten, steuert sie aber nicht. |
| F7 | Reviewer und Tester an einer Familie | **Geändert:** Sie sehen und lesen die Sitzungen an der Familie und die der Projekte darin. Steuern weiterhin nichts. |
| F8 | Mehrfach besetzte Stelle darüber | Meldung an jeden Inhaber. |
| F9 | „Ohne Rolle“ an einem Projekt | Wie ohne Zugehörigkeit: alles erlaubt. |
| F10 | Aufbau ändern | Nur der Mensch, auch gegenüber Sitzungen ohne Zugehörigkeit. |
| F11 | Erschaffen | Nur der Coordinator, an seinem Projekt. |
| F12 | Fokuswechsel | **Geändert:** Für Rollen ganz gesperrt, auch zur eigenen Sitzung: Fokus auf Window, Pane oder Sitzung, Zoom und „mit Fokus“ beim Erschaffen. Erschaffen ohne Fokus bleibt, Teilen bleibt bei der Regel für das aktive Window. Eigener Grund „der Fokus gehört dem Menschen“. |
| F13 | Warteschlange abfragen | Zählt zum Eingabeweg. |
| F14 | Zwei Coordinators eines Projekts | **Geändert:** Sie steuern einander nicht (Eingabe, schließen, umordnen), solange der Befund besteht. Sehen, lesen und Nachrichten bleiben; über die übrigen Sitzungen des Projekts verfügen beide. Eigener Grund. |
| F15 | Wen eine Sitzung kennt | **Geändert und erweitert:** Jede Sitzung mit Rolle kennt Kennung und Rolle aller Sitzungen ihres Projekts (an einer Familie: der Sitzungen an der Familie, und über F7 die der Projekte), dazu die Stellen, an die sie meldet. Die Team-Liste nennt die laufende Sitzungsnummer. Kennen ist kein Recht zum Lesen und öffnet keinen Nachrichtenweg. |
| F16 | Auflistungen | Ein Eintrag erscheint ganz, wenn alle genannten Sitzungen sichtbar sind, sonst gekürzt, ohne sichtbare gar nicht. |
| F17 | Gruppe eines Windows ändern | Geprüft werden das Window und die Zielgruppe. |

### F18, Zugehörigkeiten ohne laufende Sitzung (entschieden 2026-12-21)

Befund (Stufe 2, gelesen am Code, nicht geändert): Eine Zugehörigkeit fällt nur weg, wenn eine
Sitzung endgültig geschlossen wird (`SessionModel::closeSession` ruft
`HierarchyStore::sessionClosed`). Auf vier Wegen bleibt sie für immer stehen, obwohl die Sitzung
nicht mehr läuft:

1. Die Wiederherstellung ist abgeschaltet: Beim Beenden wird nichts geschlossen, beim Start
   kommt nichts zurück.
2. Eine Sitzung entfällt beim Wiederherstellen (etwa ein Verzeichnis, das es nicht mehr gibt,
   oder ein Backend, das nicht startet).
3. QTmux stürzt kurz nach dem Schließen ab, vor dem verzögerten Speichern (2 s).
4. Die Datei war beim Schließen gesperrt oder nicht schreibbar (Zustand „nie schreiben“ oder ein
   gescheitertes Schreiben); die Änderung bleibt nur im Speicher.

Solche Einträge zählen bei der Höchstzahl eines Projekts, beim Befund „mehrere Coordinators“
und als Stelle, an die gemeldet wird. Seit der Nachbesserung zu Stufe 2 ist das sichtbar, aber
nicht behoben: `list_team` und `whoami` nennen je Sitzung `running`, die Ablehnung
`session-limit-reached` im Protokoll nennt `notRunning`, und `Hierarchy::check()` trägt bei
beiden Befunden `notRunning`, wenn die Anbindung mitteilt, welche Sitzungen laufen. Gelöscht
wird nichts von selbst.

**Entscheid des Anwenders (2026-12-21):** Kein Abgleich beim Start. Eine Sitzung, die nicht
zurückkommt, behält ihre Zugehörigkeit und wird nur als „läuft nicht“ gekennzeichnet. Ein
Abgleich würde auch Sitzungen treffen, die nur dieses eine Mal fehlen (Wiederherstellung kurz
abgeschaltet, Verzeichnis vorübergehend nicht eingehängt). Wegnehmen kann sie, wer die Sitzung
schließt, und mit der Oberfläche der Mensch in der Übersicht.

### Weitere Entscheide zur Stufe 2 (2026-12-21)

| Nr. | Thema | Entscheid |
|---|---|---|
| F19 | Protokoll der Rechte-Regel über MCP lesen | Nein, nur als Datei. Ein Lesewerkzeug bräuchte selbst eine Regel, wer fremde Versuche sehen darf. |
| F20 | Nicht erkannter Aufrufer gibt bei `whoami` und `list_team` eine Sitzung an | Bis zum Durchsetzen zulässig, in Antwort und Protokoll als behauptet gekennzeichnet. F1 ist entschieden (E18); unter „ablehnen“ und „nur lesen“ gilt die Stufe auch hier. |
| F21 | Ereignisse (`await_events`, `wait_for_events`) | Bis zum Durchsetzen wird nur der Aufruf beurteilt, nicht jedes ausgelieferte Ereignis. |
| F22 | Worker und sein Coordinator in `list_sessions` | Bleibt: Der Worker sieht ihn dort nicht und kennt ihn über `list_team`, das die Sitzungsnummer nennt. |
| F23 | Meldung über einen unlesbaren Aufbau nach einem Sprachwechsel | Bleibt in der Sprache des Starts; der Zustand ist sprachfrei abfragbar. |
| F24 | Befunde am Aufbau (mehrere Coordinators, Höchstzahl) über MCP | Erst mit der Oberfläche in Stufe 3. |

## Befund am heutigen Stand

Aus dem Code gelesen und in Stufe 0 nachgemessen (Nummern M… und C… im Messbericht).

Wiederherstellung:

1. Die Vorgabe „jüngste im Verzeichnis“ (`resumeAgentMode` in `qml/Main.qml`, Vorlage
   `resumeLastArgs` in `src/core/AgentRegistry.cpp`) lässt alle Agenten eines Ordners dasselbe
   Gespräch öffnen, samt dessen Farbe und Name.
2. Die Unterhaltungs-Kennung meldet niemand. Der einzige Weg ist MCP `set_agent_session`; kein
   Skript in `shell-integration/` ruft es auf.
3. Ein Agent wird nur an einer getippten Zeile erkannt (`Session::observeInput`):
   - Start über `program` oder über `create_session` mit Startskript wird nicht erkannt; so
     gestartete Agenten kämen als nackte Shell zurück.
   - Die Erkennung läuft auch, während der Agent schon läuft, und auf Text aus `send_text`: Eine
     Promptzeile, die mit einem Agentennamen beginnt, überschreibt die gespeicherte Startzeile.
   - Getippte Fortsetzungsargumente bleiben in der Startzeile stehen und werden beim Neustart
     mit der Vorlage kombiniert.
   - Ein beendeter Agent bleibt gespeichert und wird wieder gestartet.
4. Gespeichert wird nur beim sauberen Beenden (`persistWindows` in `qml/Main.qml`).
5. Das Modell kommt nur zurück, wenn es in der getippten Startzeile stand. Wechsel von Modell,
   Farbe oder Name innerhalb des Agenten sieht QTmux nicht.
6. Platz, Reihenfolge, Splits und Scrollback sind stabil (sie hängen an `windowId` und
   `paneId`). Eine Gruppe ist nur ein Name am Window und wird über Nachbarschaft dargestellt;
   liegen ihre Windows nicht beieinander, erscheint der Kopf doppelt.

Fundament für Rollen:

- Die Sitzungsnummer ist ein Laufzeitzähler und nach dem Neustart neu.
- MCP erkennt den Aufrufer über den Prozessbaum (`McpServer::sessionIdForClient`), ein
  `sessionId`-Argument überstimmt das aber bei mehreren Werkzeugen. Eine Rechteprüfung je
  Aufrufer gibt es nicht. Die rote Markierung bedeutet „nutzt MCP“, nicht „koordiniert“.
- Es gibt keinen Projektbegriff; `GitInfo::forDirectory` liefert die Repo-Wurzel nicht.
- Die Seitenleiste steckt in `qml/Main.qml` und kann nicht verschachteln
  (`docs/architektur-landkarte.md` empfiehlt, sie zuerst herauszulösen).

## Zielbild

### Datenmodell (Gui-frei in `src/core`)

- **Familie:** Menge von Projekten; an ihr hängen der Meta-Coordinator und gemeinsame Sitzungen.
- **Projekt:** Kennung, Name, Verzeichnisse (Git-Wurzel samt Worktrees), Prüfkette, Prüfprofile,
  Höchstzahl an Sitzungen, Auslieferungsregel.
- **Sitzung:** dauerhafte Kennung (übersteht den Neustart), Rolle, Steckbrief.
- **Auftrag:** Kennung, Auftraggeber, Empfänger, Zustand, Prüfurteile, Bezug auf den geprüften
  Commit.

### Steckbrief je Sitzung

Der Steckbrief ist der Soll-Zustand: Agent, bereinigte Startzeile, Unterhaltungs-Kennung, Modell,
Optionen, Name, Farbe. Wiederherstellen heißt, den Steckbrief nachzufahren. Er speist sich aus
drei Quellen:

1. QTmux startet den Agenten selbst und gibt die Unterhaltungs-Kennung vor.
2. Der Agent meldet per Hook (Start, Fortsetzen, neues Gespräch, Abzweig) Kennung und Modell.
3. Getippte Startzeilen werden mitgelesen, aber nur am Shell-Prompt.

Was ein Agent kann, steht als Vorlage in der `AgentRegistry`; eine leere Vorlage heißt „kann der
Agent nicht“, und die Kachel zeigt das an. Vor dem Beenden ist je Sitzung sichtbar, ob sie exakt
wiederherstellbar ist; nach dem Neustart nennt ein Bericht, was exakt zurückkam und was nicht.

### Rechte je Rolle

Eine zentrale, Gui-freie Regel nach dem Muster von `src/server/McpAccess`:

| Rolle | kennt | sieht und liest | steuert |
|---|---|---|---|
| Worker | alle Sitzungen seines Projekts und die Stelle darüber | sich selbst, den eigenen Auftrag | nur sich; meldet nach oben |
| Reviewer, Tester | alle Sitzungen des eigenen Knotens | Sitzungen und Aufträge des eigenen Knotens; an einer Familie auch die der Projekte darin | nichts; schreibt Befunde und Urteil |
| Coordinator | sein Projekt und die Stelle darüber | sein Projekt | erschafft, startet, stoppt, löscht und beschreibt Worker und Sitzungen ohne Rolle seines Projekts; vergibt Aufträge; Reviewer und Tester nicht (D1, Annahme), einen zweiten Coordinator desselben Projekts nicht |
| Meta-Coordinator | seine Familie | seine Familie | nur Projekt-Coordinatoren; gibt Auslieferung frei |
| Mensch | alles | alles | alles; der Vorrang der Eingabe bleibt |

Den Fokus (aktives Window, Pane, Zoom) wechselt nur der Mensch; keine Rolle, auch nicht zur
eigenen Sitzung. „Kennt“ heißt Kennung, Rolle und Sitzungsnummer, kein Recht zum Lesen.
Einzelheiten: Abschnitt „Entscheide zur Rechte-Regel“.

Grenze: QTmux setzt Rechte nur an seiner MCP-Schnittstelle durch. Dass ein Reviewer keine
Dateien ändert, lässt sich nur über die Startoptionen des Agenten erreichen. Wo ein Agent das
nicht kann, bleibt es Konvention, und die Kachel zeigt es an. Ebenso kann QTmux einen Push nicht
verhindern; es kann die Freigabe nur verlangen, festhalten und anzeigen.

### Auftragsbuch

Zustände: beauftragt → in Arbeit → zur Prüfung (Tore der Prüfkette) → Nachbesserung oder
freigegeben → Auslieferung freigegeben → ausgeliefert. Jede Meldung trägt die Kennung des
Auftrags. Das Buch übersteht den Neustart.

### MCP

- `whoami`: eigene Rolle, Knoten, vorgesetzte Stelle, Rechte.
- Steckbrief-Meldung der Sitzung nach oben; Team- und Familien-Liste für Koordinatoren.
- Auftrag vergeben, melden, urteilen, freigeben.
- Die Identität des Aufrufers ist nicht mehr per Argument überstimmbar.

### Oberfläche

Der Entwurf kommt vom Designer; fest steht der Rahmen:

- Seitenleiste: Familie, darunter Projekte, im Projekt der Coordinator oben und die übrigen
  eingerückt. Die Rolle zeigt sich als Farbe und ein Zeichen, der Auftragsstand mit Kennung und
  Stufe in der zweiten Zeile der Kachel. Verbindungslinien gibt es nur in der Übersicht.
- Übersicht als Organigramm: Sitzungen per Ziehen zuordnen, Rolle vergeben, offene Aufträge,
  Prüfungen und Freigaben sehen.
- Randbedingungen aus `qml/CLAUDE.md`: Qt Quick Controls Basic, Farben nur über `Theme.*`
  (Rollenfarben als eigene Rollen mit Hell-/Dunkel-Paar, nicht verwechselbar mit den
  Statusfarben), jede Zeichenkette in `qsTr`.

### Rollensatz für ein neues Projektverzeichnis (Wunsch vom 2026-12-20, QTMUX-172)

Für ein neues Projektverzeichnis soll ein Handgriff (Menü, Kontextmenü oder Ähnliches) den
ganzen Satz passender Sitzungen mit ihren Modellen anlegen: Coordinator, Reviewer und Tester,
je mit dem Modell, das zur Rolle gehört. Worker legt der Coordinator selbst an. Der Satz
(welche Rollen, welcher Agent, welches Modell) ist eine Vorlage und nicht fest verdrahtet.
Einplanung (Entscheid des Anwenders vom 2026-12-20): eigenes Ticket, Umsetzung mit Stufe 2,
wenn es Projekt und Rolle im Datenmodell gibt. Eine Vorstufe über Gruppen ist nicht verlangt.

### Rollenbrief: Die Agenten erfahren ihren Platz von selbst (Entscheid vom 2026-12-20)

Wer ein neues oder bestehendes Projekt mit Rollen besetzt, soll nicht jede Rolle einzeln
anprompten müssen. QTmux teilt jeder Sitzung mit, welche Rolle sie hat, zu welchem Projekt sie
gehört, wer ihr Vorgesetzter und wer die übrigen Beteiligten sind und wie sie meldet. Der
Mensch gibt nur noch die eigentliche Aufgabe ein, in der Regel beim Coordinator.

Der Brief ist kurz; Einzelheiten holt sich der Agent über `whoami` und die Team-Liste. Vier
Wege, die sich ergänzen:

1. **Beim Verbinden mit dem MCP-Server:** Der Anweisungstext, den der Server jedem Client beim
   Verbindungsaufbau mitgibt, wird je Rolle zugeschnitten. QTmux kennt die aufrufende Sitzung.
   Agenten-neutral, wirkt bei jedem Agenten, der diesen Text liest.
2. **Beim Beginn eines Gesprächs:** Wo der Agent einen Hook dafür hat, liefert der denselben
   Brief als Zusatzkontext, auch nach Fortsetzen, geleertem Gespräch und Verdichten. Vorlage in
   der Registry; leer heißt: kann der Agent nicht.
3. **Bei Änderungen im Betrieb:** Kommt eine Sitzung dazu, fällt eine weg oder ändert der
   Mensch eine Rolle, bekommen die Betroffenen eine Nachricht über den Nachrichten-Eingang,
   ohne dass etwas in ihre Eingabezeile getippt wird.
4. **Auf Abruf:** `whoami` und die Team-Liste nennen jederzeit den aktuellen Stand.

Neues Projekt: Der Rollensatz (QTMUX-172) legt die Sitzungen an, jede startet mit ihrem Brief.
Bestehendes Projekt: Laufende Sitzungen bekommen den Brief als Nachricht, sobald sie eine Rolle
erhalten, und beim nächsten Start von selbst.

Grenzen: Der Brief ist Kontext, keine Sperre; durchgesetzt werden die Rechte erst in Stufe 4 an
der MCP-Schnittstelle. Erreicht keiner der Wege einen Agenten, zeigt die Kachel das an. Zu
messen vor dem Bau: ob der Agent den Anweisungstext des Servers nach einem Fortsetzen neu
liest. Deshalb werden Weg 1 und Weg 2 zusammen gebaut. Einplanung: Stufe 2, zusammen mit
`whoami` und dem Rollensatz.

## Stufen

| Stufe | Inhalt |
|---|---|
| 0 | Messrunde in einer isolierten Instanz: Abweichungen beim Neustart nachstellen, offene Fakten der Agenten messen. |
| 1 | Fundament „exakte Wiederherstellung“ als eigenes Release: dauerhafte Sitzungskennung, Steckbrief (Agent, Startzeile, Kennung, Modell), Vorlagen der Registry, reparierte Erkennung, Meldeweg per Hook, Identität im MCP-Server, laufendes Speichern, Wiederherstellungsbericht. |
| 2 | Datenmodell Familie, Projekt, Rolle; Projektvorschlag aus Git; Umstieg der Gruppen; `whoami` und Listen; Rechte im Protokollmodus. Steckbrief um Name und Farbe ergänzen (Entscheid vom 2026-12-20, aus Stufe 1 hierher verschoben: Mit der Kennung bringt der Agent beides selbst zurück, führen muss QTmux es erst, wenn die Rolle die Farbe vorgibt). Rollensatz für ein neues Projektverzeichnis (QTMUX-172). Rollenbrief: Jede Sitzung erfährt Rolle, Projekt und Beteiligte von selbst. Vorarbeit: Seitenleiste aus `qml/Main.qml` herauslösen. |
| 3 | Oberfläche nach Entwurf: Seitenleiste, Übersicht, Rollenfarben. |
| 4 | Rechte durchsetzen, Handgriffe des Coordinators, Auftragsbuch, Prüfkette, Auslieferungsfreigabe. |
| 5 | Familien-Ebene mit Meta-Coordinator und gemeinsamen Sitzungen. |
| 6 | Komfort: Vorschau, Einfügen, Ziehen, Inline-Grafik. |

## Schutz laufender Sitzungen

- Jede Messung läuft in einer isolierten Instanz (`QTMUX_PROFILE`, `QTMUX_MCP_PORT`), nie gegen
  eine produktive.
- Das Speicherformat bleibt rückwärts lesbar. Ein Update darf vorhandene Sitzungen nie
  schlechter wiederherstellen als zuvor; das wird mit einer Kopie echter Einstellungen in einem
  Testprofil gegengeprüft.

## Verifikation

- Gui-freie Kerne mit ctest in neuen Testdateien, je mit Gegentest (die alte Logik muss
  nachweislich das falsche Ergebnis liefern).
- Stufe 1 Ende-zu-Ende: drei Agenten im selben Ordner auf allen drei Startwegen (getippt,
  `program`, Startskript über MCP), beenden und neu starten; je Sitzung Unterhaltungs-Kennung,
  Modell, Name, Farbe und Platz mit dem Stand vor dem Beenden vergleichen; zusätzlich ein
  hartes Ende statt eines sauberen.
- MCP: Der Versuch, sich per Argument als fremde Sitzung auszugeben, muss scheitern; ab Stufe 2
  das Protokoll der Rechteprüfung lesen, ab Stufe 4 die Ablehnung je Rolle messen.
- Oberfläche: Bildbeleg in beiden Designs; Abnahme-Rezepte in `docs/owner-abnahmen.md`.

## Entscheide vom 2026-12-21 (mittags)

Der Anwender hat die Fragen der Nacht nach Empfehlung entschieden („Alle Empfehlungen passen so.
Umsetzen.“). Damit sind die Annahmen A1 bis A16 unten entschieden.

| Nr. | Thema | Entscheid |
|---|---|---|
| E4 | Modelle in der Vorlage des Rollensatzes | Volle Kennungen. |
| E5 | Team ändert sich | Kurze, gebündelte Zeile mit Verweis auf `list_team`; voller Brief nur bei eigener Rolle oder eigener vorgesetzter Stelle. |
| E6 | Sitzung verliert ihre Rolle | Sie bekommt einen Satz dazu. |
| E7 | „Nicht mehr vorschlagen“ | Gilt auch für Vorschläge aus Gruppen, je Profil, zurückholbar. |
| E8 | Rollensatz, einer Zeile fehlt etwas | Zeile überspringen, im Plan deutlich zeigen. |
| E9 | Rollensatz ohne Git | Erlaubt (nicht Heimatverzeichnis, nicht Wurzel). |
| E10 | `QTMUX_AGENT_ID` im Hook | Entfernen. |
| E11 | Totes Kontextmenü `sessionMenu` in `Main.qml` | Löschen, eigener kleiner Commit. |
| E12 | Zwei Puls-Animationen der Kachel | Wortgleich übernehmen; Behebung ist QTMUX-174. |
| E13 | Kachel zeigt keinen Fortschritt | Kleine Aufgabe zur Kachel in Stufe 3. |
| E14 | Ausnahme von der Prüfkette nach Nachbesserung | Gilt über den neuen Commit hinweg. |
| E15 | Urteilt der Mensch selbst über ein Tor | Nein, er erteilt nur Ausnahmen. |
| E16 | Projekt ohne Tore | Auftrag nach der Fertigmeldung sofort „freigegeben“. |
| E17 | Pushen verhindern | Nicht Sache von QTmux; das Auftragsbuch hält fest, wer freigegeben und gemeldet hat. |
| E18 | Nicht erkannter Aufrufer beim Durchsetzen (bisher offene Frage F1) | Einstellung mit drei Stufen (wie heute, nur lesen, ablehnen), Vorgabe „wie heute“. |

## Entscheide vom 2026-12-22

Der Anwender ist den Empfehlungen zweimal gefolgt („Ich folge deinen Empfehlungen … Umsetzen.“).
Alles, was hier nicht steht, bleibt wie gebaut.

| Thema | Entscheid |
|---|---|
| Projekteinstellungen (P1) | An der Oberfläche änderbar, mit Rückfrage zu den Folgen für offene Aufträge. |
| Neues Projekt (P2) | Beginnt ohne Prüfkette; der Dialog bietet „Test und Review“ mit einem Klick an. |
| Ein Tor fällt weg, das beanstandet hat | Der Auftrag wird frei, nur nach ausdrücklicher Bestätigung, die ihn nennt. |
| Familien-Auftrag (K5-4) | Erst fertig, wenn alle Teile ausgeliefert oder zurückgezogen sind; ganz ohne Teile sofort. |
| Prüfprofil umbenannt | Gilt als neues Tor; die Urteile gehen nicht mit. (Überholt am 2026-12-23, siehe „Prüfschritte“.) |
| „Rechte durchsetzen“ (P4) | Schalter in den Einstellungen, wirkt sofort; daneben, was in den letzten Tagen abgelehnt worden wäre. Unter Windows erst, wenn die Zuordnung der Aufrufer dort belegt ist. |
| Rollensatz für die Familie (K5-8) | Meta-Coordinator mit einem Handgriff; Verzeichnis wählbar, Vorgabe das gemeinsame Elternverzeichnis der Projekte (nie Heimatverzeichnis oder Wurzel). |
| Was ausgeliefert wird | Wer die Freigabe erbittet, nennt Art und Ziel am Auftrag; der Dialog zeigt sie, ohne Angabe „nicht angegeben“. Eine Änderung nach der Freigabe lässt sie verfallen. |
| Projekt löschen (P5) | Rückfrage mit den offenen Aufträgen; mit dem Löschen werden sie zurückgezogen, auch Aufträge der Familie an den Coordinator dieses Projekts. |

## Prüfschritte (2026-12-23, QTMUX-187)

Die Prüfkette besteht aus Prüfschritten (vorher „Tore“) mit Name, Art, Prüfprofil und Prüfanweisung.
Entwurf und Texte: [docs/design/projekteinstellungen/](../projekteinstellungen/README.md).

| Thema | Stand |
|---|---|
| Wer prüft einen Test | Jeder Tester jeden Test. **Annahme**, beim Anwender gemeldet. |
| Reihenfolge | Ein Schritt ist erst an der Reihe, wenn alle davor bestanden oder ausgenommen sind. **Annahme**, beim Anwender gemeldet; an einer Stelle im Kern, ließe sich also mit wenig Umbau zurücknehmen. |
| Name oder Prüfanweisung geändert, Kette umsortiert | Gefällte Urteile gelten weiter, die Änderung ab dem nächsten Urteil. Ein Wechsel der Art zählt wie ein neuer Schritt. **Annahme**, beim Anwender gemeldet. |
| Anderes verlangtes Prüfprofil am Schritt | Zählt wie ein neuer Schritt, auch von „jeder Reviewer“ auf eines und zurück: Ein Urteil von vorher sagt nichts darüber, ob der jetzt Verlangte zustimmt. Beim Anwender gemeldet. |
| Wer die Anweisung am Urteil sieht | Jeder, der den Auftrag sieht, auch der Worker. **Annahme**, beim Anwender gemeldet. |
| Ausnahme für einen beanstandeten Schritt | Ist noch ein Schritt offen, geht der Auftrag zurück „zur Prüfung“. |
| Prüfprofil umbenannt | Schritte und Reviewer gehen mit. Ein Reviewer an der Familie behält den alten Namen, solange ein anderes Projekt der Familie ihn auch führt. |
| Wer die Texte setzt | Nur der Mensch, im Dialog. Sie ändern keine Rechte. |

## Annahmen der Tranche 5 und der Stufe 4 (ENTSCHIEDEN am 2026-12-21, siehe oben)

Bei der Umsetzung getroffen, damit die Arbeit weiterlaufen konnte; mit den Entscheiden vom
2026-12-21 (mittags) bestätigt. Jede ist im Code an einer Stelle umstellbar.

- **A1** Ein Verzeichnis ohne Repository wird beim Rollensatz als Projekt mit genau diesem
  Verzeichnis vorgeschlagen (Name = Ordnername).
- **A2** Hat das Projekt schon einen Coordinator, entfällt nur diese Zeile des Rollensatzes;
  ebenso eine Zeile mit unbekanntem oder nicht aufrufbarem Agenten. Blockierend ist nur, was
  den ganzen Satz unmöglich macht.
- **A3** „Nicht mehr vorschlagen“ gilt für Gruppen genauso wie für Git-Wurzeln.
- **A4** Ändert sich das Team (eine Sitzung kommt dazu oder geht), bekommen alle übrigen
  Sitzungen am Knoten eine Nachricht mit dem neuen Brief, gebündelt. **Geändert mit der
  Nachbesserung (2026-12-21), entschieden (E5):** Den vollen Brief bekommt nur, wessen eigene
  Rolle, Knoten oder Stelle darüber sich ändert; eine reine Team-Änderung ergibt eine kurze
  Zeile mit Verweis auf `list_team`, gebündelt 30 s still, spätestens 3 min, nicht an den
  Auslöser.
- **A5** Fällt die Rolle weg, bekommt die Sitzung einen kurzen Satz („keine Rolle mehr“).
- **A6** In der Vorlage stehen die vollen Modellkennungen der Familie, keine Kurznamen.
- **A7** Mit Brief antwortet `server/discover` mit `cacheScope: "private"`.
- **A8** (Nachbesserung) `GET /role-brief/<agent>` antwortet auch bei leerem Bestand mit `204`;
  vorher bekam jeder fremde GET-Pfad `200` mit dem Status als JSON. Gewollte Abweichung, nur
  für diesen Pfad.
- **A9** (Nachbesserung) Im Netz-Modus mit Token entfällt Weg 2 still: Das Hook-Skript schickt
  kein Token.
- **A10** (Stufe 4, Auftragsbuch) Der Mensch darf vergeben, Ausnahmen gewähren und ablehnen,
  freigeben, zurückgeben, „ausgeliefert“ melden und zurückziehen; er urteilt nicht über Tore
  (E15) und meldet nicht „in Arbeit“ oder „zur Prüfung“.
- **A11** Neben „ausgeliefert“ gibt es den Endzustand „zurückgezogen“ (Auftraggeber oder Mensch).
- **A12** Die Regeln des Auftragsbuchs gelten in jedem Modus, auch im Protokollmodus (das Buch ist
  neu, kein heutiges Verhalten ändert sich). Ohne Rolle hält niemand Aufträge.
- **A13** Eine gewährte Ausnahme gilt für das Tor über Commits hinweg (E14); ein Urteil nur für
  seinen Commit.
- **A14** Unter „nächsthöhere Stelle“ gibt frei, wer über dem Auftraggeber steht; gibt es dort
  niemanden, nur der Mensch.
- **A15** Ein Coordinator vergibt nicht an sich selbst und nicht an einen anderen Coordinator; der
  Meta-Coordinator nur an Coordinators der Projekte seiner Familie.
- **A16** Ein Projekt ohne Tore ist mit der Meldung „zur Prüfung“ sofort „freigegeben“ (E16).

## Annahme nach dem 2026-12-21 (offen, Frage an den Owner)

- **A17** Am Auftragsbuch ändert nur ein ERKANNTER Aufrufer etwas. Wer seine Sitzung nur nennt
  (`sessionId`), ohne dass QTmux die Verbindung einer Sitzung zuordnet (Herkunft „claimed“), wird
  bei `task_assign`, `task_report`, `task_verdict`, `task_request_exception` und `task_release`
  abgelehnt (Grund `claimed-identity`), in jedem Modus der Rechte-Regel und unabhängig von
  `roles/unknownCaller`. Lesen darf er wie bei `whoami` und `list_team` (F20): `list_tasks` und
  `whoami.tasks` zeigen, was der genannten Sitzung zusteht, nicht mehr; wer nichts nennt, sieht
  keinen Auftrag. Grund: Für neue Werkzeuge gibt es kein heutiges Verhalten zu schützen, und ein
  Urteil oder eine Freigabe darf nicht an einer Selbstauskunft hängen.
  **Frage an den Owner:** Agenten, die QTmux nicht erkennt (etwa über das Netz verbunden), können
  am Auftragsbuch damit nur lesen. Passt das so?
- **D1** (Annahme des Koordinators vom 2026-12-22, umgesetzt) Der Coordinator steuert Prüfer nicht:
  keine Eingabe, kein Schließen, kein Anordnen bei Reviewern und Testern seines Projekts (die an
  der Familie stehen ohnehin nicht an seinem Knoten). Worker und Sitzungen ohne Rolle seines
  Projekts steuert er weiter; was er anlegt, wird Worker. Sehen, lesen und Nachrichten bleiben.
  Der Meta-Coordinator steuert schon bisher nur Coordinators. Grund: Wer Prüfer steuern kann,
  kann die Tore umgehen. Ein Coordinator, der einen Auftrag von oben erhält, urteilt nicht
  darüber: Ein Auftrag an der Familie hat keine Tore, und über den eigenen Auftrag urteilt
  niemand (`own-task`).
  **Frage an den Owner:** Passt das so, auch dass Sitzungen ohne Rolle am Projekt steuerbar
  bleiben?
- **D2** (Annahme des Koordinators vom 2026-12-22, umgesetzt) Für eine Rolle sieht ein Ziel, das
  es nicht gibt, das zu keinem Knoten gehört oder das sie nicht sehen darf, in der Ablehnung
  gleich aus (`not-visible`, ein Satz); das Protokoll unterscheidet weiter. Die Auftragsauskunft
  nennt die freigebende Stelle nur dem, der sie kennt, sonst nur die Rolle; seit G1 gilt das für
  jedes Feld, auch für Urteile, Verlauf und Ausnahmen. **Frage an den Owner:** Genügt einem Worker,
  dass „ein Tester“ geurteilt hat, oder soll er wissen, welcher?
- **D3** (Annahme des Koordinators vom 2026-12-22, umgesetzt) Eine Benachrichtigung, die sich
  nicht zustellen lässt, bleibt bis zum nächsten Anlass vorgemerkt (begrenzt; was herausfällt,
  wird gezählt und in der Auftragsauskunft genannt) und geht nur hinaus, wenn der Empfänger den
  Auftrag dann noch sehen darf.
- **D4** (Annahme des Koordinators vom 2026-12-22, umgesetzt) Grenzen je Projekt: höchstens 400
  offene Aufträge je Projekt bzw. Familie und höchstens ein Viertel der Größe des Buchs, 2000
  insgesamt; bevor abgelehnt wird, fallen die am längsten abgeschlossenen Aufträge weg. Ein wiederholtes Urteil derselben
  Sitzung über dasselbe Tor und denselben Commit ersetzt das vorige. Zurückziehen und
  „ausgeliefert“ gehen auch an der Größengrenze. Abgeschlossene Aufträge werden gekürzt (20
  Verlaufseinträge, nur Urteile über den letzten Commit, Texte 512 Zeichen). `list_tasks` blättert
  (Vorgabe 25, höchstens 100), `whoami.tasks` nennt höchstens 25. **Frage an den Owner:** Passen die
  Zahlen, und genügt ein Kürzen statt eines eigenen Archivs?
- **D6** (Annahme des Koordinators vom 2026-12-22, umgesetzt) Urteile gehören zur Meldung zur
  Prüfung, nicht nur zum Commit: Wird nach einer Rückgabe ein früherer Commit noch einmal
  gemeldet, beginnen die Urteile neu. Die Freigabe der Auslieferung nennt den Commit, den sie
  freigibt (MCP: Pflicht; der Mensch gibt den frei, den „Wartet auf Sie“ zeigt). Ändert der
  Mensch die Prüfkette, werden die offenen Aufträge des Projekts neu beurteilt: Ein neues
  offenes Tor holt einen freigegebenen Auftrag zur Prüfung zurück, eine schon erteilte Freigabe
  der Auslieferung verfällt; ein weggefallenes Tor kann einen Auftrag freigeben. **Frage an den
  Owner:** Soll eine schon erteilte Freigabe der Auslieferung beim Hinzufügen eines Tors
  verfallen (so umgesetzt) oder stehen bleiben?
- **D11** (Annahme des Koordinators vom 2026-12-22, umgesetzt) Nach einer Rückgabe wartet der
  Auftrag auf eine neue Meldung; bis dahin führt kein Handgriff zurück zu „freigegeben“ (auch
  keine Entscheidung über eine Ausnahme, keine Neubeurteilung). Für ein schon bestandenes Tor gibt
  es keine Ausnahme. Eine erteilte Ausnahme bleibt über die Rückgabe hinweg erteilt (E14). **Frage
  an den Owner:** Soll eine Rückgabe auch die erteilten Ausnahmen aufheben?
- **D5** (Annahme des Koordinators vom 2026-12-22, umgesetzt) Ein Auftragsbuch, das sich nicht
  speichern lässt (unlesbar, fremd, neuere Fassung, zu groß, Schreiben gescheitert), nimmt keine
  Änderung an, auch vom Menschen nicht; „Wartet auf Sie“ nennt den Grund, ein gescheitertes
  Schreiben lässt sich dort erneut versuchen. Ein unlesbares Buch wird nicht mehr durch ein
  leeres ersetzt (vorher: Sicherung, dann neu beginnen). Benachrichtigungen erst nach dem
  Speichern. **Frage an den Owner:** Soll es einen Handgriff geben, ein unlesbares Buch
  beiseitezulegen und neu zu beginnen? Die Nummern begännen dann wieder bei 1.
- **Z3** (Annahme des Koordinators vom 2026-12-22, umgesetzt) Bekommt beim Rollensatz eine
  Sitzung binnen 10 s kein Fenster, nimmt QTmux den ganzen Lauf zurück wie bei einem
  Fehlschlag in der Mitte (Sitzungen, Zugehörigkeiten, neu angelegtes Projekt; ein Projekt, in
  das inzwischen jemand anderes gekommen ist, bleibt). Vorher blieben die Sitzungen stehen.
  **Frage an den Owner:** Lieber zurücknehmen (so) oder stehen lassen und nur melden? Die
  Agenten laufen da schon und haben sich womöglich verbunden.
- **E4** (Annahme vom 2026-12-22, umgesetzt) Reviewer und Tester eines Projekts sehen einen Auftrag
  nicht, den ihr Coordinator vom Meta-Coordinator bekommen hat: Er hat keine Tore, zu prüfen gibt es
  dort nichts. Auftraggeber und Empfänger stehen in jeder Auskunft nur dann mit Nummer, wenn der
  Fragende sie sehen darf oder an sie meldet, sonst nur mit der Rolle. **Frage an den Owner:** Sollen
  Prüfer den übergeordneten Auftrag gekürzt sehen, um den Zusammenhang zu kennen?
- **E5** (Annahme vom 2026-12-22, dokumentiert statt umgebaut) Eine Gruppe ist nur ihr Name. Gibt eine
  Rolle ihrem Fenster einen Gruppennamen, der außerhalb ihres Blicks schon vergeben ist, lehnt QTmux
  ab; bei einem neuen Namen nicht. Daran erkennt sie, dass es den Namen gibt. Schließen ließe sich das
  nur mit Gruppen, die eine eigene Kennung haben (zwei gleichnamige nebeneinander). **Frage an den
  Owner:** So hinnehmen, oder Gruppen eine Kennung geben?
- **E9** (Annahme vom 2026-12-22, umgesetzt) Kommt derselbe Commit nach einem anderen noch einmal zur
  Prüfung, muss ein Urteil die Nummer der Vorlage nennen; ein spätes Urteil über die frühere zählt
  nicht.
- **B2** (Annahme zu Stufe 5 vom 2026-12-22, umgesetzt) Ein Tor gilt als besetzt, wenn im Projekt
  oder an seiner Familie eine Sitzung mit passender Rolle und passendem Prüfprofil eingetragen ist.
  Jede passende darf urteilen, ein Urteil je Tor genügt. **Frage an den Owner:** Soll bei einem Prüfer
  im Projekt der an der Familie zurücktreten?
- **B3** (Annahme, umgesetzt) Ein Auftrag des Meta-Coordinators an einen Coordinator hängt an der
  Familie und hat keine Tore. Die Aufträge, die der Coordinator daraus vergibt, laufen durch die Kette
  seines Projekts und nennen ihn unter „gehört zu“. ENTSCHIEDEN am 2026-12-22: Er ist erst fertig,
  wenn alle Teile ausgeliefert oder zurückgezogen sind.
- **B4** (Annahme, umgesetzt) Die Auslieferung eines Familien-Auftrags gibt nur der Mensch frei; über
  dem Meta-Coordinator steht kein Agent. **Frage an den Owner:** Braucht ein Familien-Auftrag die
  Freigabe überhaupt, oder genügt die Meldung des Coordinators?
- **B5** (Annahme, umgesetzt) Ist der Meta-Coordinator eingetragen, läuft aber nicht, erscheint die
  Freigabe zusätzlich unter „Wartet auf Sie“; der Mensch darf sie dann erteilen. **Frage an den
  Owner:** Soll sie dort auch stehen, wenn der Meta-Coordinator läuft?
- **B6** (Annahme, umgesetzt) Wechselt ein Projekt die Familie, bleiben alle offenen Aufträge stehen.
  Für die Aufträge im Projekt prüfen und geben ab dann die Stellen der neuen Familie frei, erteilte
  Urteile bleiben gültig. Ein Familien-Auftrag bleibt an der alten Familie und ist als verwaist
  gekennzeichnet; nur sie sieht ihn und zieht ihn zurück, auch der Empfänger nicht mehr (G2). Dasselbe
  gilt im Kleinen, wenn eine Sitzung das Projekt wechselt. Geschlossen wird nichts still. **Frage an
  den Owner:** So (Empfehlung), oder soll der Wechsel bei offenen Familien-Aufträgen abgelehnt werden?
- **H3** (Annahme vom 2026-12-22, umgesetzt) Ein Auftrag gehört seinem Empfänger, solange er an dem
  Platz und in der Rolle sitzt, in der er ihn bekam. Änderung gegenüber vorher, auch ohne Familie: Wer
  das Projekt oder die Rolle wechselt, verliert seine Aufträge; sie gelten als verwaist und leben
  wieder auf, wenn er zurückkehrt. **Frage an den Owner:** Passt das, oder soll ein Auftrag bei einem
  Rollenwechsel im selben Projekt mitgehen?
- **H4** (Annahme vom 2026-12-22, umgesetzt) Wer den Platz des Auftraggebers übernimmt, führt dessen
  Aufträge weiter (zurückziehen, „ausgeliefert“, Meldungen empfangen). **Frage an den Owner:** So, oder
  soll nach einem Wechsel jeder Auftrag erst durch den Menschen gehen?
- **J1** (Annahme vom 2026-12-22, umgesetzt) Wer einen Auftrag je geführt hat, auch nur als Nachfolger
  zwischendurch, urteilt nicht über ihn und gibt ihn nicht frei, gleich in welcher Rolle er später sitzt.
  Bleibt niemand Unbefangenes, entscheidet der Mensch. **Frage an den Owner:** So, oder soll die
  Befangenheit eines Nachfolgers mit seinem Platz enden?
- **J3** (Annahme vom 2026-12-22, umgesetzt) Ein Agent, den QTmux keiner Sitzung zuordnen kann (etwa über
  das Netz), bekommt keine Meldungen des Auftragsbuchs und keinen geänderten Rollenbrief in seinen
  Posteingang; er liest den Stand mit `list_tasks`. **Frage an den Owner:** Reicht das für Agenten auf
  anderen Rechnern?
- **B7** (Annahme, umgesetzt) Kommt ein Projekt in eine Familie, bekommt den vollen Rollenbrief nur,
  wessen vorgesetzte Stelle sich ändert (E5), also der Coordinator, und nur, wenn die Familie einen
  Meta-Coordinator hat. Alle übrigen bekommen eine kurze Zeile. Vorher ging der volle Brief mit der
  Zeile „Ihre Rolle hat sich geändert“ an alle Sitzungen des Projekts.
- **B8** (Annahme, umgesetzt) Familiennamen sind eindeutig (ohne Groß- und Kleinschreibung), weil die
  Dialoge eine Familie über ihren Namen wählen. Ein Projektvorschlag schlägt keine Familie vor; das
  Feld bleibt leer. Der Rollensatz ändert die Familie eines vorhandenen Projekts nicht.
- **B9** (ENTSCHIEDEN am 2026-12-22, umgesetzt) Rollensatz für die Familie: Tabelle „Entscheide vom
  2026-12-22“.
- **A18** „Nur lesen“ bei `roles/unknownCaller=read` (E18) heißt: Das Werkzeug ändert nichts.
  Gemeint sind alle Werkzeuge, deren Prüfungen ausschließlich „sehen“ oder „Bildschirm lesen“
  sind, dazu `whoami` und `message_status`. Alles Übrige wird abgelehnt (`unknown-caller-read-only`),
  auch `post_event` und `send_message`. Unter `read` und `deny` zählt eine nur behauptete Sitzung
  wie eine nicht erkannte; unter `allow` gelten für sie die Rechte der genannten Sitzung, wie
  bisher. Grund: Die Stufe soll einen nicht erkannten Prozess vom Steuern abhalten, und eine
  Selbstauskunft ist keine Erkennung.
- **A19** Was ein Coordinator unter `enforce` anlegt (`create_session`, `new_window`,
  `split_pane`, `connect_profile`: jedes Werkzeug mit der Prüfung „Sitzung anlegen“), gehört sofort als Worker zu seinem Projekt (F11). Unter `log` bekommt eine neue
  Sitzung keine Zugehörigkeit, denn das änderte heutiges Verhalten: Die Sitzung wäre danach
  eingeschränkt und zählte für die Höchstzahl. Der Rollensatz legt Zugehörigkeiten wie bisher
  selbst an.
- **A20** Ereignisse filtert QTmux unter `enforce` beim Ausliefern je Quelle, auch für Abos, die
  vor dem Umschalten bestanden. `nextSeq` rückt über verborgene Ereignisse vor; ein Abonnent
  erkennt daran nur, dass irgendwo etwas geschah, nicht wo und was. Ohne das Vorrücken
  hinge er an einem verborgenen Ereignis fest.
