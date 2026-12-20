# Rollen-Hierarchie — Design-Handoff

Stand 2026-12-20. Antwort auf die Designanfrage vom 2026-12-19. Baut auf Design 1a/2a auf
(Seitenleiste mit Flyout, Statusleiste, Einstellungsfenster) und auf [Zielbild.md](Zielbild.md).

Die Referenz ist der Design-Canvas „QTmux Rollen-Hierarchie“. Die Quelltexte liegen in
[`referenz/`](referenz/) als `.dc.html` (eine Datei je Tafel, `canvas.json` ordnet sie an).
Verbindlich sind Maße, Abstände, Farb- und Schriftrollen, Aufbau, Texte und Verhalten, so wie
sie hier und auf den Tafeln stehen. Alles ist hell (QTmux Hell) und dunkel (QTmux Dunkel)
gezeichnet, mit der Beispielbesetzung und einmal mit dem vollen Fall.

| Tafel | Datei | Inhalt |
|---|---|---|
| 0 | `Main.dc.html` | Grundregel, Rollenfarben mit Kontrast, Entscheidungen zu den offenen Punkten, Vorrang |
| 1 | `Seitenleiste.dc.html` | Seitenleiste ausgeklappt, eingeklappt mit Flyout, Statusleiste |
| 2 | `Kacheln.dc.html` | Kachel in allen Fällen, Worker und Coordinator, Flyouts |
| 4 | `Uebersicht.dc.html` | Übersicht als Organigramm, Ziehen erlaubt (hell) und verboten (dunkel) |
| 5 | `Dialoge.dc.html` | Projekt anlegen · Rolle und Zugehörigkeit · Ausnahme · Auslieferung |
| 6 | `Wiederherstellung.dc.html` | Hinweiszeile, Liste der Gründe, Kennzeichen, Statusleisten-Element |
| 7 | `VollerFall.dc.html` | 2 Familien, 6 Projekte, 40 Sitzungen: Leiste und Übersicht |
| 8 | `Texte.dc.html` | Alle Texte Deutsch und Englisch (gleich wie unten) |
| — | `Kachel`, `Leiste`, `LeisteSchmal`, `Flyout` | Bausteine, von den Tafeln eingebunden |

## Grundregel

**Die Farbe gehört der Rolle, der Punkt gehört dem Zustand, und das Projekt zeigt sich durch
Kopfzeile und Einrückung.** Heute teilen sich drei Bedeutungen die Farbe (Zustandspunkt,
Gruppenstreifen, künftig Rolle). Danach sind es zwei, auf getrennten Plätzen und mit getrennten
Farben: Rot, Grün und Gelb bleiben dem Zustand, die fünf Rollenfarben sind die übrigen
Grundfarben.

## Entscheidungen zu den offenen Punkten

| Punkt | Entscheidung | Begründung |
|---|---|---|
| 1 Einrückung oder Linien | Vorschlag übernommen: 12 px Einrückung (6 + Linie 1 + 6) und eine Führungslinie in `border`, keine Knicke. | Bei 240 px bleiben auf der tiefsten Ebene 17 Zeichen Name sichtbar. |
| 2 Projektfarbe | Vorschlag übernommen: Projekte haben keine Farbe. | Grenzen zeigen Kopfzeile, Einrückung, Führungslinie; in der schmalen Leiste ein Kürzel aus zwei Buchstaben. |
| 3 Auftrag an der Kachel | Abweichend: Kennung und Stufe sichtbar in Zeile 2, Tore als 8-px-Kästchen nur bei „zur Prüfung“. | Zeile 2 gibt es schon (Pfad). Mit Auftrag zeigt sie „A-15 · zur Prüfung ■□“, der Pfad wandert ins Flyout. Kein Platz verloren; die Kennung ist zum Rückfragen nötig. |
| 4 Übersicht | Vorschlag übernommen: eigene Ansicht anstelle der Terminals. | Hin und zurück über ⌘⇧O / Strg+Umschalt+O, Ansicht ▸ Übersicht, Befehlspalette; Esc führt zurück. |
| 5 Rollenzeichen | Vorschlag übernommen: einfache Formen. | Buchstaben sind sprachabhängig und verwechseln sich mit der Nummer; Symbole sind in 10 px nicht lesbar. |

## Farbrollen

Neu in `Theme` (`src/viewmodels/Theme.*`), je ein festes Paar wie `ok`/`warn`, umgeschaltet über
`statusDark()`. Kontrast nach WCAG gegen `bgSidebar` / `bgElevated` / `sidebarSelected` der
Schemata QTmux Hell und QTmux Dunkel. Alle Werte liegen über 3:1 (Grenze für grafische Zeichen),
auch gegen `sidebarHover` (kleinster Wert 3,5:1). Die Rollenfarbe ist nie Schriftfarbe.

| Rolle | Zeichen | Farbrolle | Hell | Kontrast hell | Dunkel | Kontrast dunkel | Claude Code `/color` |
|---|---|---|---|---|---|---|---|
| Meta-Coordinator | zwei Winkel übereinander (Strich 2) | `roleMeta` | `#B5267A` | 5,3 / 4,8 / 3,9 | `#F27BC0` | 5,8 / 5,0 / 4,1 | `pink`, noch zu messen |
| Coordinator | Raute | `roleCoordinator` | `#7A3FD0` | 5,4 / 4,9 / 4,0 | `#B58CFF` | 5,6 / 4,9 / 4,0 | `purple`, noch zu messen |
| Worker | Quadrat | `roleWorker` | `#2A62D8` | 4,9 / 4,4 / 3,6 | `#6E9BFF` | 5,4 / 4,7 / 3,8 | `blue`, gemessen (gedeckt) |
| Reviewer | Dreieck nach unten | `roleReviewer` | `#B4520A` | 4,5 / 4,1 / 3,3 | `#F59A4A` | 6,6 / 5,7 / 4,7 | `orange`, noch zu messen |
| Tester | Dreieck nach rechts | `roleTester` | `#0A7A93` | 4,5 / 4,0 / 3,3 | `#3CCBE6` | 7,5 / 6,5 / 5,3 | `cyan`, noch zu messen |
| ohne Rolle | keines | — | — | — | — | — | QTmux setzt nichts |

Zeichen als Pfade im Raster 12 × 12 (so in den Bausteinen verwendet):

```
roleMeta         M1.5 6.5 L6 2 L10.5 6.5 M1.5 10.5 L6 6 L10.5 10.5   (nur Strich, Breite 2, runde Enden)
roleCoordinator  M6 0.5 L11.5 6 L6 11.5 L0.5 6 Z
roleWorker       M1.5 1.5 H10.5 V10.5 H1.5 Z
roleReviewer     M0.5 1.5 H11.5 L6 11 Z
roleTester       M1.5 0.5 L11.5 6 L1.5 11.5 Z
```

Warum diese fünf: Claude Code kennt acht Namen (red, blue, green, yellow, purple, orange, pink,
cyan). Rot, Grün, Gelb sind Zustand. Es bleiben genau fünf. Orange ist rötlicher gesetzt als
`warn`, Pink blauer als `danger`, Cyan blauer als `ok`. QTmux sendet an den Agenten nur den
Namen; Kachel und Eingabezeile gelten als gleich, wenn der Grundfarbton gleich ist. Kann der
Agent keine Farbe, bleibt die Kachel unverändert und zeigt „Recht fehlt“.

Projekte bekommen keine Farbe. Der heutige Gruppenstreifen wird zum Rollenstreifen.

## Seitenleiste

**Reihenfolge:** Hinweis „Projekt erkannt“ (falls vorhanden) · Sitzungen ohne Projekt wie heute ·
je Familie ein Abschnitt: erst Sitzungen an der Familie, dann Projekte · je Projekt der
Coordinator auf Projektebene, die übrigen eingerückt an der Führungslinie.

**Ausgeklappt (240 px, vom Menschen 200–360 px):** Innenabstand 12 px.

| Teil | Maß |
|---|---|
| Kachel | 52 px hoch, 2 px Abstand oben und unten (4 px zwischen Kacheln), Radius 8, Innenabstand links 4, rechts 8 |
| Rollenstreifen | 3 × 36 px, Radius 2, Rollenfarbe; ohne Rolle unsichtbar (Platz bleibt) |
| Spalte Punkt/Zeichen | 12 px breit, 6 px links, 7 px rechts; Zustandspunkt 8 px oben, Formzeichen 10 px unten |
| Zeile 1 | Name 13 px `textBright`, einzeilig mit „…“; Kennzeichen 12 px `muted`, 5 px Abstand; Nummer 11 px `muted` |
| Zeile 2 | 11 px; Kennung in Festbreitenschrift `textBright`, Stufe `muted`; ohne Auftrag der Pfad in `textDim` (auf ausgewählter Kachel `muted`) |
| Tore | je 8 × 8 px, Radius 2, Rand 1,5 px, 3 px Abstand, höchstens vier |
| Familienkopf | Linie oben in `border`, 10 px Abstand davor, Innenabstand 10/4/6/2; Pfeil 10 px, Name 11 px fett Versalien, Sperrung 0,06 em; Zähler 11 px `textDim` |
| Projektkopf | Innenabstand 8/4/4/2; Name 12 px fett |
| Wartet-Kennzeichen am Kopf | 10 px halbfett `warn`, Rand 1 px `warn`, Radius 8, „{n} wartet“; nur wenn eingeklappt |
| Unterordnung | 6 px Einzug, Führungslinie 1 px `border`, 6 px Abstand |
| Hinweis „Projekt erkannt“ | Rand 1 px gestrichelt `border`, Radius 8, 11 px, „Ansehen …“ halbfett unterstrichen |

**Eingeklappt (52 px):** je Sitzung Streifen 3 × 44 px, 3 px Abstand, Feld 38 × 44 px Radius 8.
Im Feld: Formzeichen 10 px oben links (3/3), Zustandspunkt 6 px oben rechts (4/4),
Agenten-Symbol 14 px in der Mitte, Nummer 10 px unten. Familiengrenze: Linie über die volle
Breite, Kürzel 10 px fett. Projektgrenze: Linie mit 6 px Rand, Kürzel 10 px halbfett `muted`.
Punkt 6 px `warn` neben dem Kürzel, wenn darin etwas auf den Menschen wartet. Die schmale
Leiste klappt nie ein; sie scrollt. Kürzel: die ersten zwei Buchstaben, im Dialog „Projekt
anlegen“ änderbar.

**Flyout (280 px):** `bgElevated`, Rand `border`, Radius 10, Innenabstand 14. Inhalt: Zeichen,
Name, Nummer · Rolle · Projekt · Familie · Zustand, Verzeichnis, Zweig, Agent, Modell · Auftrag
mit Kennung, Stufe, Text, Auftraggeber, Toren mit Urteil und prüfender Sitzung · Wiederherstellung
mit Grund · Recht fehlt mit Grund · Fußzeile.

**Verhalten**

| Auslöser | Wirkung |
|---|---|
| Überfahren Kachel | Fläche `sidebarHover`. Flyout nach 300 ms (eingeklappt) bzw. 700 ms (ausgeklappt), rechts neben der Leiste, oben bündig mit der Kachel. Schließt 200 ms nach Verlassen von Kachel und Flyout. |
| Klick Kachel | Terminal aktivieren. |
| Klick Kopfzeile oder Pfeil | Ein- und ausklappen; gemerkt je Projekt und Familie. |
| Rechtsklick | Kontextmenü mit „Rolle und Zugehörigkeit …“, „Verschieben nach ▸“, „Rolle ▸“, „In der Übersicht zeigen“. |
| Ziehen einer Kachel | Innerhalb des Projekts: Reihenfolge. Auf einen anderen Projekt- oder Familienkopf: öffnet „Rolle und Zugehörigkeit“ vorbelegt. Verbotenes Ziel: Zeiger „nicht erlaubt“. |
| Aktive Sitzung in eingeklapptem Projekt | Nur dieses Projekt klappt auf, die Kachel scrollt in Sicht. |
| Esc | Schließt das Flyout; bricht Ziehen ab. |
| Tastatur | Pfeile bewegen den Fokus, ←/→ klappt Köpfe, Enter öffnet das Terminal, Menütaste oder Umschalt+F10 öffnet das Kontextmenü (zweiter Weg zu jedem Ziehen). |
| Weniger Bewegung | Ein- und Ausklappen ohne Höhenanimation, Flyout ohne Einblenden. |

## Kachel: Fälle und Vorrang

| Fall | Zeile 2 | Zusatz |
|---|---|---|
| ohne Auftrag | Pfad wie heute | — |
| Auftrag in Arbeit | `A-16 · in Arbeit` | — |
| zur Prüfung | `A-15 · zur Prüfung` + Tore | bestanden: gefüllt `ok` · offen: Rand `muted` · beanstandet: gefüllt `danger` |
| Nachbesserung | `A-15 · Nachbesserung` fett `warn` | — |
| freigegeben | `A-14 ✓ freigegeben` (Haken `ok`) | — |
| Auslieferung freigegeben | `A-14 ✓ darf ausliefern` fett | — |
| braucht den Menschen | `A-14 · wartet auf Sie` fett `warn` | Rahmen 1 px `warn` um die Kachel, auch eingeklappt (1,5 px) |
| nicht exakt wiederherstellbar | unverändert | Kreispfeil durchgestrichen 12 px `muted` in Zeile 1 |
| Recht fehlt | unverändert | Schild mit Ausrufezeichen 12 px `muted` in Zeile 1 |

Vorrang: Der Punkt zeigt immer den Zustand. Zeile 2 zeigt eine Stufe in der Reihenfolge braucht
den Menschen · Nachbesserung · zur Prüfung · darf ausliefern · freigegeben · in Arbeit · sonst
Pfad. Die Kennzeichen stehen unabhängig davon, „Recht fehlt“ links von „nicht exakt“. Die
Nummer bleibt immer sichtbar, der Name kürzt mit „…“.

## Übersicht

Eigene Ansicht anstelle der Terminalfläche; Seitenleiste und Statusleiste bleiben.
Werkzeugleiste 48 px auf `bgSidebar`: „Terminals“ (zurück), Titel, Filterfeld 260 px,
„Nur, was wartet“, Zoom (50–150 %, ⌘+ ⌘− ⌘0), „Alles einklappen“. Darunter links die Fläche,
rechts das feste Seitenfeld „Wartet auf Sie“ (300 px) mit wartenden Entscheidungen, wartenden
Prüfungen und wartenden Freigaben anderer.

Auf der Fläche oben „Ohne Projekt“ (ziehbare Chips) und „Rolle zuweisen“ (fünf Rollenzeichen
zum Ziehen). Je Familie ein Rahmen mit dem Meta-Coordinator in der Mitte und rechts der Gruppe
„An der Familie, für alle Projekte“. Linien nur für „steuert“ (1 px `textBright`). Je Projekt:
Kopf mit Kürzel und Anzahl, Prüfkette als Tore, Auslieferungsregel, Coordinator, „Führt aus“,
„Prüft im Projekt“, offene Aufträge mit Stand.

Ziehen: erlaubtes Ziel Rand 1,5 px gestrichelt `accent` und Satz, was beim Loslassen passiert;
verbotenes Ziel Rand `danger`, Zeiger „nicht erlaubt“, Grund in `danger` unter der Karte.
Loslassen öffnet „Rolle und Zugehörigkeit“ vorbelegt. Esc bricht ab. Bei vielen Sitzungen:
Projekte und Familien klappen zu Karten mit Zählern je Rolle und Aufträgen ein, Filter nach
Text, Rolle und „Nur, was wartet“, Zoom. Klick auf eine Karte öffnet das Terminal.

## Dialoge

Breite 440 px, Innenabstand 20, Blockabstand 14, Radius 12, Titel 15 px fett, Beschriftung 12 px
`muted`, Felder und Knöpfe 28 px. Hauptknopf rechts außen.

- **Projekt anlegen** und **Rolle und Zugehörigkeit**: Enter löst den Hauptknopf aus, Esc schließt.
  Nicht erlaubte Rollen sind gesperrt und nennen den Grund.
- **Ausnahme von der Prüfkette** und **Auslieferung freigeben**: kein Standardknopf. Fokus startet
  auf „Später“, Enter löst nur den Knopf mit Fokus aus. Der Hauptknopf ist gesperrt, bis das
  Bestätigungsfeld angehakt ist. „Ausnahme erteilen“ in der Rolle *Warning* von `UpdateButton`.
  „Später“ lässt die Entscheidung unter „Wartet auf Sie“ stehen.

## Wiederherstellungsbericht

Hinweiszeile über der Terminalfläche, 36 px, `bgSidebar`, Linie unten. Kein Fenster, kein
Fokuswechsel. Erscheint nur, wenn mindestens eine Sitzung nicht exakt zurück ist. „Welche?“
klappt die Liste auf (440 px, `bgElevated`), je Sitzung Name, Nummer, Projekt und ein Satz Grund;
Klick öffnet das Terminal. Die Zeile verschwindet mit × oder 15 s nach der ersten Eingabe;
danach bleibt „{n} nicht exakt“ in der Statusleiste, solange eine Sitzung betroffen ist. Das
Kennzeichen an der Kachel bleibt, bis die Sitzung wieder exakt wiederherstellbar wäre.

Neu in der Statusleiste: „Wartet auf Sie: {n}“ in `warn` (Klick öffnet die Übersicht) und
„{n} nicht exakt“.

## Offen nach diesem Entwurf

- Die Claude-Code-Farben pink, purple, orange und cyan messen; die Werte hier bleiben, geprüft
  wird nur, ob der Grundfarbton als derselbe erkannt wird.
- `textDim` hat im hellen Schema nur 3,4:1 auf `bgSidebar` (heute schon so). Der Entwurf
  setzt neue Texte darum in `muted`; der Pfad in Zeile 2 bleibt wie heute.
- Zustandsfarben und Animation von „arbeitet“ sind unverändert aus Design 1a/2a übernommen.

## Texte Deutsch und Englisch

Deutsch siezt. Platzhalter in geschweiften Klammern. „EN länger“ markiert, wo die englische
Fassung mehr Zeichen hat; an den engsten Stellen sind es ein bis zwei.

### Seitenleiste und Kachel

| Stelle | Deutsch | English |
|---|---|---|
| Kopf eingeklappt, wartet · EN länger | {n} wartet | {n} waiting |
| Hinweis Projektvorschlag · EN länger | Projekt erkannt: {Name} | Project detected: {name} |
| Hinweis, Knopf | Ansehen … | View … |
| Zeile 2, Stufe · EN länger | in Arbeit | in progress |
| Zeile 2, Stufe | zur Prüfung | in review |
| Zeile 2, Stufe | Nachbesserung | rework |
| Zeile 2, Stufe | freigegeben | approved |
| Zeile 2, Stufe | darf ausliefern | cleared to ship |
| Zeile 2, Stufe · EN länger | wartet auf Sie | waiting for you |
| Reviewer ohne Auftrag, Zeile 2 · EN länger | Prüfprofil {Profil} · prüft {Kennung} | Review profile {profile} · reviewing {id} |
| Kennzeichen, Tooltip · EN länger | Recht fehlt | Missing capability |
| Kennzeichen, Tooltip | Nicht exakt wiederherstellbar | Can't be restored exactly |
| Kontextmenü | Rolle und Zugehörigkeit … | Role and membership … |
| Kontextmenü | In der Übersicht zeigen | Show in overview |
| Kontextmenü | Verschieben nach | Move to |
| Kontextmenü | Rolle | Role |
| Statusleiste · EN länger | Wartet auf Sie: {n} | Waiting for you: {n} |
| Statusleiste | {n} nicht exakt | {n} not exact |

### Flyout

| Stelle | Deutsch | English |
|---|---|---|
| Beschriftung | Zustand | State |
| Beschriftung | Verzeichnis | Directory |
| Beschriftung · EN länger | Zweig | Branch |
| Beschriftung | Agent | Agent |
| Beschriftung | Modell | Model |
| Auftraggeber · EN länger | Von {Sitzung} (#{nr}), {Projekt} | From {session} (#{nr}), {project} |
| Tor, Urteil | bestanden | passed |
| Tor, Urteil | offen | open |
| Tor, Urteil | beanstandet | flagged |
| Wiederherstellung | Exakt wiederherstellbar | Can be restored exactly |
| Wiederherstellung | Nicht exakt wiederherstellbar | Can't be restored exactly |
| Recht fehlt · EN länger | Recht fehlt: {Grund} | Missing capability: {reason} |
| Grund | Der Agent übernimmt die Rollenfarbe nicht. | The agent can't take on the role color. |
| Grund | Der Agent lässt sich nicht auf Lesen beschränken. | The agent can't be limited to read-only. |
| Fußzeile | Klicken öffnet das Terminal · Rechtsklick: Rolle und Zugehörigkeit … | Click to open the terminal · Right-click: Role and membership … |

### Begriffe und Rollen

| Stelle | Deutsch | English |
|---|---|---|
| Begriff | Familie | Family |
| Begriff | Projekt | Project |
| Begriff | Sitzung | Session |
| Begriff | Auftrag | Task |
| Begriff · EN länger | Prüfkette | Review chain |
| Begriff · EN länger | Prüfprofil | Review profile |
| Begriff | Auslieferung | Release |
| Rolle | Meta-Coordinator | Meta coordinator |
| Rolle | Coordinator | Coordinator |
| Rolle | Worker | Worker |
| Rolle | Reviewer | Reviewer |
| Rolle | Tester | Tester |
| Rolle | ohne Rolle | No role |
| Was darf, Meta-Coordinator | Hält die Projekte der Familie auf gleichem Stand. Sieht und liest alles in der Familie, weist nur Coordinators an und gibt Auslieferungen frei. | Keeps the family's projects in step. Sees and reads everything in the family, instructs only coordinators and approves releases. |
| Was darf, Coordinator | Führt das Projekt. Erschafft, startet, stoppt und löscht Sitzungen des Projekts und vergibt Aufträge. | Leads the project. Creates, starts, stops and deletes the project's sessions and assigns tasks. |
| Was darf, Worker | Setzt einen Auftrag um und steuert nur sich selbst. Meldet an {Coordinator} (#{nr}). Erschafft, startet und stoppt keine Sitzungen. | Works on a task and controls only itself. Reports to {coordinator} (#{nr}). Doesn't create, start or stop sessions. |
| Was darf, Reviewer · EN länger | Prüft gegen das Prüfprofil. Liest Sitzungen und Aufträge, schreibt Befunde und ein Urteil und ändert nichts. | Reviews against the review profile. Reads sessions and tasks, writes findings and a verdict, and changes nothing. |
| Was darf, Tester | Prüft, ob es läuft. Liest Sitzungen und Aufträge, schreibt Befunde und ein Urteil und ändert nichts. | Checks that it runs. Reads sessions and tasks, writes findings and a verdict, and changes nothing. |
| Was darf, ohne Rolle | Eine Sitzung wie bisher. | A session as before. |
| Gesperrt, Grund | nur an einer Familie | only on a family |
| Gesperrt, Grund | Projekt hat schon einen (#{nr}) | Project already has one (#{nr}) |
| Farbe übernommen | {Agent} übernimmt die Rollenfarbe {Farbe} in seine Eingabezeile. | {agent} uses the role color {color} in its prompt line. |

### Übersicht

| Stelle | Deutsch | English |
|---|---|---|
| Menü | Ansicht ▸ Übersicht | View ▸ Overview |
| Befehlspalette | Übersicht | Overview |
| Knopf | Terminals | Terminals |
| Ablage | Ohne Projekt | No project |
| Ablage, Hilfe | zum Zuordnen in ein Projekt ziehen | drag into a project to assign |
| Rollen | Rolle zuweisen | Assign role |
| Rollen, Hilfe | Zeichen auf eine Karte ziehen | drag a symbol onto a card |
| Filter | Filtern: Name, Rolle, Kennung … | Filter: name, role, ID … |
| Filter · EN länger | Nur, was wartet | Only what's waiting |
| Knopf | Alles einklappen | Collapse all |
| Legende | steuert | directs |
| Familienkopf | Familie · {n} Sitzungen · {m} Projekte | Family · {n} sessions · {m} projects |
| Gruppe | An der Familie, für alle Projekte | On the family, for all projects |
| Projekt · EN länger | Prüfkette | Review chain |
| Projekt | Auslieferung: Freigabe durch {Sitzung} | Release: approved by {session} |
| Projekt | Auslieferung: nur durch Sie | Release: only by you |
| Projekt · EN länger | Führt aus | Doing the work |
| Projekt · EN länger | Prüft im Projekt | Reviewing in the project |
| Projekt · EN länger | Kein eigener Prüfer. {Tor} kommt von der Familie (#{nr}). | No reviewer of its own. {gate} comes from the family (#{nr}). |
| Projekt | Offene Aufträge | Open tasks |
| Auftrag, Stand | zur Prüfung · {a} von {b} | in review · {a} of {b} |
| Auftrag, Stand | freigegeben · wartet auf Sie | approved · waiting for you |
| Ziehen, erlaubt | Loslassen: in „{Projekt}“ aufnehmen, Rolle wählen … | Drop: add to “{project}”, choose a role … |
| Ziehen, verboten | Nicht möglich: „{Projekt}“ hat schon einen Coordinator (#{nr}). | Not possible: “{project}” already has a coordinator (#{nr}). |
| Seitenfeld · EN länger | Wartet auf Sie | Waiting for you |
| Seitenfeld | Wartende Prüfungen | Pending reviews |
| Seitenfeld · EN länger | Wartende Freigaben anderer | Approvals pending with others |
| Seitenfeld | Keine. {Sitzung} (#{nr}) hat nichts offen. | None. {session} (#{nr}) has nothing open. |
| Seitenfeld, Knopf | Prüfen … | Review … |
| Projektkarte | {n} Aufträge · {a} zur Prüfung · {b} freigegeben | {n} tasks · {a} in review · {b} approved |

### Dialog Projekt anlegen

| Stelle | Deutsch | English |
|---|---|---|
| Titel | Projekt anlegen | Create project |
| Text | QTmux hat in {Pfad} ein Git-Projekt erkannt. | QTmux found a Git project in {path}. |
| Feld | Name | Name |
| Feld · EN länger | Kürzel | Short name |
| Feld | Familie | Family |
| Feld | Verzeichnisse | Directories |
| Zusatz | Git-Wurzel | Git root |
| Zusatz | Worktree | Worktree |
| Feld | Sitzungen, die dazugehören würden | Sessions that would belong to it |
| Hinweis | Die Sitzungen bekommen noch keine Rolle. Rollen vergeben Sie danach hier im Kontextmenü oder in der Übersicht. | The sessions don't get a role yet. Assign roles afterwards from the context menu or in the overview. |
| Knopf | Nicht mehr vorschlagen | Don't suggest again |
| Knopf | Später | Later |
| Hauptknopf | Projekt anlegen | Create project |

### Dialog Rolle und Zugehörigkeit

| Stelle | Deutsch | English |
|---|---|---|
| Titel | Rolle und Zugehörigkeit · {Sitzung} (#{nr}) | Role and membership · {session} (#{nr}) |
| Feld · EN länger | Gehört zu | Belongs to |
| Feld | Rolle | Role |
| Feld · EN länger | Prüfprofil (nur für Reviewer) | Review profile (reviewers only) |
| Kasten | Was ein {Rolle} darf | What a {role} can do |
| Knopf | Abbrechen | Cancel |
| Hauptknopf | Übernehmen | Apply |

### Dialog Ausnahme von der Prüfkette

| Stelle | Deutsch | English |
|---|---|---|
| Titel · EN länger | Ausnahme von der Prüfkette | Exception to the review chain |
| Warnung | Gilt nur für {Kennung}. Die Prüfkette von „{Projekt}“ bleibt unverändert. | Applies to {id} only. The review chain of “{project}” stays unchanged. |
| Feld | Auftrag | Task |
| Feld | Entfällt | Skipped |
| Feld | Bleibt | Kept |
| Feld · EN länger | Erbeten von | Requested by |
| Feld | Begründung | Reason |
| Bestätigung | Ich habe die Begründung gelesen und erteile die Ausnahme nur für {Kennung}. | I've read the reason and grant the exception for {id} only. |
| Knopf | Später | Later |
| Knopf | Ablehnen … | Decline … |
| Hauptknopf | Ausnahme erteilen | Grant exception |

### Dialog Auslieferung freigeben

| Stelle | Deutsch | English |
|---|---|---|
| Titel | Auslieferung freigeben | Approve release |
| Feld | Auftrag | Task |
| Feld | Geprüfter Stand | Reviewed state |
| Wert · EN länger | Zweig {Zweig} · Commit {Commit}, geprüft {Zeit} | Branch {branch} · commit {commit}, reviewed {time} |
| Feld · EN länger | Urteile | Verdicts |
| Feld | Was ausgeliefert wird | What will be released |
| Hinweis | In „{Projekt}“ geben nur Sie Auslieferungen frei. Ändert sich der Stand nach der Freigabe, verfällt sie. | In “{project}”, only you approve releases. If the state changes after approval, the approval lapses. |
| Bestätigung | Ich gebe genau diesen Stand frei ({Commit}). | I approve exactly this state ({commit}). |
| Knopf | Später | Later |
| Knopf | Zurückweisen … | Send back … |
| Hauptknopf | Auslieferung freigeben | Approve release |

### Wiederherstellungsbericht

| Stelle | Deutsch | English |
|---|---|---|
| Hinweiszeile | {a} von {n} Sitzungen sind exakt zurück. {b} nicht. | {a} of {n} sessions are back exactly. {b} aren't. |
| Hinweiszeile, Link · EN länger | Welche? | Which ones? |
| Hinweiszeile, Knopf | Hinweis schließen | Close notice |
| Liste, Titel | Nicht exakt wiederhergestellt | Not restored exactly |
| Grund · EN länger | Agent meldet seine Kennung nicht. Es läuft ein neues Gespräch. | The agent doesn't report its ID. A new conversation is running. |
| Grund | Gespräch nicht gefunden. Der Agent ist frisch gestartet. | Conversation not found. The agent started fresh. |
| Grund | Frisch gestartet: Beim letzten Speichern hatte die Sitzung noch kein Gespräch. | Started fresh: the session had no conversation when last saved. |
| Liste, Fußzeile · EN länger | Klicken öffnet das Terminal. Alles Übrige ist mit Agent, Gespräch, Modell, Name und Farbe zurück. | Click to open the terminal. Everything else is back with agent, conversation, model, name and color. |
