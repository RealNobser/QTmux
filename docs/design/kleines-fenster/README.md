# Kleines Fenster ohne Informationsverlust: Design-Handoff

Stand 2026-12-23. Antwort auf die Designanfrage „QTmux — kleines Fenster ohne Informationsverlust“ vom 2026-12-22. Baut auf „Design 1a/2a“ und „Rollen-Hierarchie“ auf.

Die Vorlage ist ein Design-Canvas, der nicht öffentlich ist. Die Quelltexte liegen in [`referenz/`](referenz/). Verbindlich sind Maße, Abstände, Farb- und Schriftrollen, Umschaltregeln, Texte und Verhalten, so wie sie hier und auf den Tafeln stehen. Weichen beide voneinander ab, gilt dieses README.

| Tafel | Datei | Inhalt |
|---|---|---|
| – | `Main.dc.html` | Grundregel, heute und Entwurf, Antworten auf die offenen Fragen |
| – | `Prototyp.dc.html` | Fensterbreite ziehen, Zustände an- und ausschalten, beide Menüs öffnen |
| 1 | `Mindest.dc.html` | 720 × 620: ruhig, voll, Leiste von Hand ausgeklappt, Englisch, Windows und Linux |
| 2 | `Normal.dc.html` | 1100 × 720: ruhig und voll |
| 3 | `Breit.dc.html` | 1400 × 720: ruhig und voll |
| 4 | `StatusleisteStufen.dc.html` | Jede Stufe mit ihrer kleinsten Breite, Rangfolge je Anzeige |
| 5 | `KopfleisteStufen.dc.html` | Jede Stufe mit und ohne Update-Hinweis |
| 6 | `MehrMenue.dc.html` | Beide Menüs, Punkt am oberen Knopf, Liste der Zeichen |
| 7 | `SeitenleisteTafel.dc.html` | Drei Breiten, Vorrang in der Kachel, Ein- und Ausklappen |
| 8 | `Tastatur.dc.html` | Fokusring, Tasten, Vorleseprogramm |
| 9 | `Texte.dc.html` | Alle Texte, gleich wie unten |

`Statusleiste`, `Kopfleiste`, `Mehr`, `Seitenleiste` und `Fenster` (je `.dc.html`) sind die Bausteine der Tafeln. Die Umschaltregeln stehen dort als lesbarer Code (`status`, `kopf`). Alle Tafeln gibt es hell und dunkel.

Die Breiten sind gerechnet, mit 6,62 Punkten je Zeichen (Menlo 11 px) und der Systemschrift 12 px, halbfett, im Update-Hinweis. Am laufenden QTmux sind sie nicht geprüft. Beim Bau zählt die gemessene Breite, nicht die Zahl aus der Tabelle.

Nur als Text festgelegt und nicht gezeichnet sind: das aufgeklappte Suchfeld am Suchknopf, die Tooltips, „Bereit“ und „Fertig“ am Update-Hinweis und die Statusleiste ohne Sitzung.

## Entscheide zum Entwurf (2026-12-23)

Sie gehen diesem README und den Tafeln vor:

- Klick auf „wartet“, „Fehler“ und „steht still“ wechselt zur nächsten solchen Sitzung.
- Die Seitenleiste klappt von selbst ein, **sofort** beim Unterschreiten der Breite und ohne Animation, nicht erst nach 250 ms.
  Sonst übernimmt das Terminal vorher eine Zwischenbreite und schneidet unter macOS und Linux Zeilen ab.
- `UTF-8` verlässt die Statusleiste.
- Der Kontrast ruhiger Texte bleibt im dunklen Design wie im Entwurf (`muted`).
- An der Kachel geht das Zeichen für Fehler, wartet, steht still dem blauen Punkt vor und pulsiert.
- „Fehler“ zählt auch eine fehlgeschlagene Verbindung, an der Kachel und in der Zahl.
- Bei ausgeblendeter Statusleiste steht „nicht exakt“ nirgends dauerhaft.
- Die Zähler heißen weiter „Sessions“.

## Grundregel

1. **Das Wort geht, das Zeichen bleibt.** Jeder wichtige Zustand trägt sein Zeichen schon in der breiten Fassung neben dem Wort. Wird es eng, verschwindet nur das Wort.
2. **Was ruht, weicht zuerst.** Der Rang hängt am Zustand: „Vault zu“ darf ins Menü, „Vault offen“ nie.
3. **Nur die Sitzung ist dehnbar.** Links die aktive Sitzung, rechtsbündig alles andere in fester Reihenfolge. Ein neuer Titel verschiebt keine Anzeige.

## Bitte vor dem Bau entscheiden

1. **Klick auf „wartet“, „Fehler“ und „steht still“ ist neu.** Heute tun diese Zahlen nichts. Im Entwurf wechselt der Klick zur nächsten solchen Sitzung. Soll das nicht sein, bleiben sie reine Auskunft; am Aussehen ändert sich nichts.
2. **Die Seitenleiste klappt sich unter 845 Punkten Fensterbreite selbst ein** (bei 240 Punkten Leiste). Dabei ändert das Terminal einmal seine Größe. Ohne diese Regel bleiben dem Terminal bei 720 Punkten 58 statt 81 Spalten; alles andere funktioniert auch so.
3. **`UTF-8` verlässt die Statusleiste** und steht nur noch im Mehr-Menü und im Tooltip von „Spalten × Zeilen“.
4. **Ruhige Texte in der dunklen Statusleiste bleiben unter 4,5:1.** Der Entwurf nutzt dafür `muted` statt `textDim`. Hell steigt der Kontrast von 3,43 auf 5,85; dunkel sind es 4,33 statt heute 4,37. Wer auch dunkel 4,5 will, muss die Rolle `muted` dort etwas aufhellen, und das wirkt überall. Warnfarbe und Gefahr liegen auf der Leiste über 4,5.

## Antworten auf die offenen Fragen

| Frage | Entscheidung |
|---|---|
| 1 Feste Breiten oder nach Platz? | Nach Platz, in fester Reihenfolge. Für die aktive Sitzung sind dabei immer 246 Punkte zurückgelegt, unabhängig vom Titel. Ein wechselnder Titel verschiebt also keine Anzeige. |
| 2 Weicht der lange Titel zuerst? | Zuerst weicht das Verzeichnis, von vorn gekürzt. Der Titel behält in jedem Fenster ab 720 Punkten 33 Zeichen samt Nummer und kürzt sich erst darunter. Der heutige Deckel von 440 Punkten entfällt. |
| 3 Braucht UTF-8 einen Platz? | Nicht in der Leiste. Es steht im Mehr-Menü und im Tooltip von Spalten × Zeilen. |
| 4 Ein Mehr-Menü oder zwei? | Zwei, je am rechten Rand. Das untere ist immer da und zeigt immer alle Anzeigen. Das obere erscheint erst, wenn ein Knopf weicht. Den Punkt trägt nur das obere, denn unten steht nie etwas Wichtiges allein im Menü. |
| 5 Doppelte Anzeigen? | Unten steht der Zustand, oben die Handlung. Solange Vault, Broadcast oder MCP im Netz aktiv sind, bleiben sie unten sichtbar. Im Ruhezustand dürfen sie unten weichen. Hell/Dunkel und Über weichen oben zuerst. |
| 6 Was weicht dem Update-Hinweis? | Hell/Dunkel, Über, die drei Verbindungsknöpfe, das Suchfeld, das zum Knopf wird, und Teilen. Der Hinweis bleibt ab 720 Punkten immer ganz stehen und kürzt sich erst darunter. |
| 7 Klappt sich die Seitenleiste ein? | Ja, wenn dem Terminal sonst weniger als 600 Punkte blieben. Sie kommt von selbst zurück. Hat der Mensch sie im breiten Fenster eingeklappt, bleibt sie zu. |
| 8 „wartet“ und „Fehler“ an der Kachel? | Ja. Dort, wo sonst der grüne Punkt sitzt, steht dann dasselbe Zeichen wie in der Statusleiste. |
| 9 „Projekt erkannt“, eingeklappt? | Als Knopf mit Ordner und gestricheltem Rand oben in der schmalen Leiste, an derselben Stelle wie das Band. |

## Die drei Zustände

| | Mindest, 720 × 620 | Normal, 1100 × 720 | Breit, 1400 × 720 |
|---|---|---|---|
| Seitenleiste | eingeklappt, 52 | 240 | 240 |
| Statusleiste, ruhig | nur der Name des Farbschemas fehlt | alles | alles |
| Statusleiste, voll | Zeichen und Zahl; ausgeschrieben bleiben „wartet“ und „Fehler“ | Meldungen, Vault und Broadcast ausgeschrieben, „LAN“ kurz; Zahl der Sitzungen, Spalten × Zeilen und Design im Menü | nur der Name des Farbschemas fehlt |
| Kopfleiste, ruhig | SSH, Seriell, Verbindungen, Hell/Dunkel und Über im Menü | alles | alles |
| Kopfleiste, voll | Suche als Knopf; dazu SSH, Seriell, Verbindungen und Teilen im Menü; Update-Hinweis ganz | alles | alles |

Das sind Beispiele. Umgeschaltet wird nach Platz, nicht nach diesen Breiten.

## Statusleiste

### Regel

1. Bedarf ausrechnen: Breite aller Felder rechts, Mehr-Knopf 28, Abstände, Ränder und 246 Punkte für die aktive Sitzung. Die 246 gelten immer, auch bei kurzem Titel.
2. Ist der Bedarf größer als die Leiste, die nächste Stufe der Tabelle nehmen, bis es passt. Stufen ohne Inhalt überspringen.
3. Zurück geht es stufenweise erst, wenn 24 Punkte mehr frei sind, als die größere Stufe braucht.
4. Neu rechnen bei Breite, Zustand, Sprache und Schrift. Nicht beim Titel.
5. Den Rest bekommt die Sitzung: erst kürzt sich das Verzeichnis von vorn („…/kalibrierung“), unter 10 Zeichen entfällt es, dann kürzt sich der Titel hinten. Der Deckel von 440 Punkten entfällt.
6. Ab der Stufe „Titel kürzt sich“ sind nur noch 126 Punkte für die Sitzung reserviert.

Reihenfolge von links nach rechts: Sitzung, freier Platz, Zahl der Sitzungen, Wartet auf Sie, wartet, Fehler, steht still, nicht exakt, Spalten × Zeilen, MCP, Vault, Broadcast, Design, Mehr. Zähler mit dem Wert 0 stehen nicht da.

### Kleinste Fensterbreite je Stufe

| Stufe | Voll DE hell | Voll DE dunkel | Voll EN dunkel | Ruhig DE hell | Ruhig EN hell |
|---|---|---|---|---|---|
| alles ausgeschrieben | 1431 | 1458 | 1471 | 771 | 805 |
| Farbschema ins Menü | 1345 | 1358 | 1372 | 685 | 719 |
| Design ins Menü | 1302 | 1302 | 1329 | 642 | 669 |
| Broadcast aus ins Menü | – | – | – | 566 | 593 |
| Vault zu ins Menü | – | – | – | 497 | 497 |
| Spalten × Zeilen ins Menü | 1246 | 1246 | 1273 | 447 | 447 |
| MCP nur lokal ins Menü | – | – | – | 371 | 371 |
| Zahl der Sitzungen ins Menü | 1157 | 1157 | 1184 | 288 | 288 |
| MCP LAN wird LAN | 1090 | 1090 | 1117 | – | – |
| Vault offen wird Zeichen | 1015 | 1015 | 1022 | – | – |
| Broadcast wird Zeichen | 953 | 953 | 960 | – | – |
| nicht exakt wird Zeichen | 873 | 873 | 894 | – | – |
| steht still wird Zeichen | 793 | 793 | 841 | – | – |
| Wartet auf Sie wird Zeichen | 687 | 687 | 728 | – | – |
| wartet wird Zeichen | 641 | 641 | 675 | – | – |
| Fehler wird Zeichen | 595 | 595 | 595 | – | – |
| Titel kürzt sich | 475 | 475 | 475 | 168 | 168 |
| Meldungen in einer Zahl | 319 | 319 | 319 | – | – |

Bei 720 Punkten steht im vollen Fall also die Stufe „Wartet auf Sie wird Zeichen“, auf Englisch eine weiter. Die Stufen darunter sind für Bildschirme, die weniger als 720 hergeben. Die letzte Stufe zählt alle Meldungen in einem Warndreieck zusammen, in `danger`, sobald ein Fehler dabei ist; der Klick öffnet das Mehr-Menü.

### Rang und Klick je Anzeige

| Anzeige | Rang | Zeichen | Klick | Rechtsklick |
|---|---|---|---|---|
| Aktive Sitzung | 1 | Zustandspunkt | Tastatur ins Terminal | – |
| Wartet auf Sie | 1 | Glocke | Übersicht öffnen | – |
| wartet | 1 | Sprechblase | nächste wartende Sitzung (neu) | – |
| Fehler | 1 | Kreuz im Kreis | nächste Sitzung mit Fehler (neu) | – |
| steht still | 1 | Pause im Kreis | nächste stillstehende Sitzung (neu) | – |
| nicht exakt | 1 | durchgestrichener Kreispfeil | Liste zeigen | – |
| MCP aus dem Netz erreichbar | 1 | Funkwellen | an/aus | Einstellungen |
| Vault offen | 1 | offenes Schloss | Tresor verwalten | ebenso |
| Broadcast an | 1 | drei Winkel | an/aus | – |
| Zahl der Sitzungen, Spalten × Zeilen | 2 | – | – | – |
| MCP nur lokal oder aus, Vault zu, Broadcast aus | 2 | – | wie oben | wie oben |
| Design und Farbschema | 3 | – | hell/dunkel | Einstellungen |

Rang 1 ist in jeder Breite ohne Klick zu sehen. Rang 2 und 3 stehen verdrängt im Mehr-Menü.

## Kopfleiste

Gleiche Regel, auch mit 24 Punkten Spielraum beim Zurückkehren. Das Suchfeld schrumpft zuerst fließend von 340 auf 180. Ein Knopf weicht mit seiner Gruppe und deren Trennlinie. Neue Sitzung mit Pfeil, Suche, Einstellungen und der Mehr-Knopf bleiben immer.

### Kleinste Fensterbreite je Stufe, voll besetzt

| Stufe | „verfügbar“ DE | „available“ EN | „wird geladen“ DE | „fehlgeschlagen“ DE | ohne Hinweis |
|---|---|---|---|---|---|
| alle Knöpfe, Suchfeld ab 180 | 1039 | 1033 | 1038 | 1059 | 834 |
| Hell/Dunkel und Über ins Menü | 1000 | 994 | 999 | 1020 | 795 |
| Suchfeld kurz, 130 bis 180 | 950 | 944 | 949 | 970 | 745 |
| Verbindungsknöpfe ins Menü | 833 | 827 | 832 | 853 | 628 |
| Suchfeld wird Knopf | 739 | 733 | 738 | 759 | 534 |
| Teilen ins Menü | 645 | 639 | 644 | 665 | 440 |
| Update-Hinweis kurz | 553 | 553 | 526 | 553 | – |
| Ruhendes ins Menü | – | – | – | – | – |
| Update-Hinweis wird Zeichen | 476 | 476 | 476 | 476 | – |
| Schließen ins Menü | 421 | 421 | 421 | 421 | 385 |
| Aktives ins Menü, mit Punkt | 233 | 233 | 233 | 233 | 197 |

- „Ruhendes“ sind Vault zu, Broadcast aus, Übersicht geschlossen und MCP nur lokal oder aus. Aktives weicht als Letztes, und dann trägt der Mehr-Knopf einen Punkt.
- Ein Strich heißt: Die Stufe spart in diesem Fall nichts.
- **Nachtrag QTMUX-226:** Der Knopf „Übersicht“ kam nach dem Entwurf dazu, rechts neben der Suche. „Voll besetzt“ heißt: Die Übersicht ist offen. Er macht jede Stufe, in der er steht, 39 Punkte breiter (36 und 3 Abstand); die Zahlen oben sind nachgerechnet.
- Bis 720 Punkte bleibt der Update-Hinweis ganz stehen. Sein Schließkreuz entfällt erst, wenn er zum Zeichen wird.
- Der Suchknopf öffnet auf Klick, Enter oder das Suchkürzel ein Feld von 340 Punkten an derselben Stelle über den Nachbarn. Es schließt mit Esc, Auswahl oder verlorenem Fokus.
- Eingeschaltete Knöpfe (Vault, Broadcast, Übersicht, MCP) tragen einen Strich 14 × 2 unter dem Zeichen, damit der Zustand nicht nur an der Farbe hängt.
- **Statusleiste ausgeblendet:** Ist MCP aus dem Netz erreichbar, steht „LAN“ am MCP-Knopf. Wartet, Fehler und Stillstand stehen dann an der Kachel. In dieser Lage weicht der MCP-Knopf wie jeder aktive erst zuletzt.

## Mehr-Menüs

| | Unten | Oben |
|---|---|---|
| Wann da | immer | sobald ein Knopf gewichen ist |
| Inhalt | **alle** Anzeigen, auch die gerade sichtbaren, dazu ganzer Pfad und Kodierung | nur gewichene Knöpfe, mit Zeichen, Namen und Kürzel |
| Punkt am Knopf | nie; Wichtiges verlässt die Leiste nicht | wenn ein aktiver Knopf darin liegt: `warn` bei MCP aus dem Netz, sonst `accent` |
| Ort | rechter Rand der Statusleiste, öffnet nach oben | rechts neben Einstellungen, vor dem Update-Hinweis, öffnet nach unten |

Zeilen im unteren Menü tun dasselbe wie der Klick auf die Anzeige. Zeilen ohne Klick sind Auskunft und nicht hervorgehoben. „MCP-Server“ hat rechts ein Zahnrad für die Einstellungen, „Farbschema …“ öffnet das Erscheinungsbild. Bei zu wenig Höhe rollt das Menü.

## Seitenleiste

### Ein- und Ausklappen

| Auslöser | Wirkung |
|---|---|
| Fenster wird schmaler, dem Terminal blieben unter 600 Punkte, Leiste ist offen | Klappt ein, bei 240 Punkten Leiste unter 845 Fensterbreite |
| Danach wird das Fenster breiter, 640 Punkte blieben übrig | Klappt mit der alten Breite wieder aus, bei 240 ab 885 |
| Der Mensch klappt sie im schmalen Fenster aus | Bleibt offen, bis das Fenster einmal wieder breit war. Danach gilt die Regel neu |
| … und dort wieder ein | Zählt wie von selbst eingeklappt: Im breiten Fenster kommt sie zurück |
| Der Mensch klappt sie im breiten Fenster ein | Bleibt eingeklappt, in jeder Breite |
| Der Mensch zieht sie im schmalen Fenster auf eine neue Breite | Gilt wie ausklappen; die neue Breite wird gespeichert |
| Neustart im schmalen Fenster | Startet eingeklappt, wenn die Regel greift. Die gespeicherte Wahl bleibt unberührt |

Geprüft wird 250 ms nach der letzten Größenänderung, ohne Animation, damit laufende Programme sich nur einmal neu zeichnen. Gespeichert wird nur, was der Mensch gewählt hat.

### Vorrang in der Kachel

| Angabe | 240 | 180 bis 209 | 52 | Wo sonst |
|---|---|---|---|---|
| 1 Zustand | Punkt, sonst Zeichen 12 | ebenso | Punkt 8, sonst Zeichen 12, oben rechts | Tooltip, Flyout |
| 2 Nummer | `#3` | `#3` | `3`, unten | – |
| 3 Rolle | Streifen und Zeichen | ebenso | Streifen und Zeichen, oben links | Flyout |
| 4 „wartet auf Sie“ | Rahmen, zweite Zeile | ebenso | Rahmen | Projektkopf, Statusleiste |
| 5 Name | gekürzt ab etwa 20 Zeichen | bekommt den Platz von Schließkreuz und Teilfenster-Zahl | entfällt | Tooltip, Flyout |
| 6 Zweig oder Verzeichnis | beide | nur der Zweig; ohne Zweig das Verzeichnis | entfällt | Tooltip, Flyout |
| 7 nicht exakt, Warteschlange, Teilfenster | Kennzeichen | nicht exakt und Warteschlange | entfallen | Flyout |
| 8 Schließkreuz | gewählt oder überfahren | nur überfahren | entfällt | Kontextmenü |

- **Zustand:** Wartet, Fehler und steht still ersetzen den grünen Punkt durch dasselbe Zeichen wie in der Statusleiste. Treffen mehrere zu, gilt Fehler vor wartet vor steht still.
- **Projektkopf unter 210 Punkten:** Glocke und Zahl statt „1 wartet“, damit der Name Platz hat. Eingeklappt steht die Glocke statt „!“.
- **„Projekt erkannt“ eingeklappt:** gestrichelter Knopf 40 × 36 mit Ordner und Plus, ganz oben, an der Stelle des Bands. Der Klick tut dasselbe wie „Ansehen …“.
- **Broadcast-Band:** unter 480 Punkten Breite der kurze Text.

## Maße

| Teil | Maß |
|---|---|
| Statusleiste | 26 hoch, Innenabstand 6 links und rechts, eine Zeile |
| Feld der Statusleiste | sichtbar 20 hoch, Klickfläche die ganzen 26; mindestens 28 breit, Innenabstand 7 links und rechts, Abstand 2, Radius 4 |
| Zeichen im Feld | 12 px, 4 vor dem Text |
| Mehr-Knopf unten | 28 breit, Zeichen 14 |
| Reserve für die Sitzung | 246, ab der Stufe „Titel kürzt sich“ 126 |
| Kopfleiste | 44 hoch, Rand 8, Abstand 3 |
| Knopf / Pfeil / Trennlinie | 36 × 30, Zeichen 18 / 22 breit / 13 breit samt Abstand |
| MCP-Knopf mit „LAN“ | 62 breit |
| Suchfeld | 28 hoch, 180 bis 340 breit; kurz 130 bis 180; als Knopf 36 × 30 |
| Update-Hinweis | 22 hoch, Radius 11, Breite nach Text; als Zeichen 30 breit |
| Strich am eingeschalteten Knopf | 14 × 2, Radius 1 |
| Punkt am Mehr-Knopf | 7 samt Rand 1,5 in `bgElevated`, 5 von rechts, 4 von oben |
| Mehr-Menü unten / oben | 320 breit; Zeile 30 / 34 hoch, Innenabstand 10; Menü Innenabstand 4, Radius 8, Rand 1; Zeichen 16 |
| Fokusring | 2, innen, Radius wie das Feld |
| Kachel eingeklappt | 36 × 44, Zustand und Rolle in den oberen Ecken, Agenten-Zeichen 16, Nummer unten |
| Seitenleiste | 52 eingeklappt, 180 bis 420 gezogen, Vorgabe 240 |

## Farben und Schrift

| Teil | Rolle |
|---|---|
| Statusleiste, Fläche | `bgSidebar`, überfahren `sidebarHover` |
| Wichtige Anzeige | Text `textBright`, Zeichen `warn` (Wartet auf Sie, wartet, steht still, nicht exakt, MCP LAN), `danger` (Fehler), `accent` (Vault offen, Broadcast an) |
| Ruhige Anzeige | `muted`, ohne Zeichen |
| Sitzung | Nummer und Titel `textBright`, Verzeichnis `muted` |
| Kopfleiste, Mehr-Menü | Fläche `bgElevated`, Rand `border` |
| Schrift Statusleiste | Terminalschrift 11 px |
| Schrift Mehr-Menü | Oberflächenschrift 13 px, Werte rechtsbündig, wichtige halbfett; Pfad in Terminalschrift 11 px |

Neue Farbrollen gibt es nicht. Kontrast des Zeichens `warn` auf `bgSidebar`: hell 5,73, dunkel 8,86; `danger`: 5,03 und 5,24; `accent`: 4,05 und 4,56 (nur Zeichen, dafür genügen 3).

## Neue Zeichen

Aus Phosphor 2.1.1: `bell-bold`, `chat-circle-bold`, `x-circle-bold`, `pause-circle-bold`, `broadcast-bold`, `lock-open-bold`, `warning-bold`, `dots-three-bold`, `folder-plus`. Dazu zwei eigene:

| Zeichen | Raster | Strich | Pfad |
|---|---|---|---|
| `restore-inexact` (aus „Rollen-Hierarchie“) | 12 | 1,3 | `M10.2 7 A4.3 4.3 0 1 1 8.6 2.4 M8.9 0.6 V2.8 H6.8 M1.2 11 L10.8 1.2` |
| `broadcast-input-bold` (vorhandenes Zeichen, dicker) | 256 | 26 | `M56 72 L100 128 L56 184 M112 72 L156 128 L112 184 M168 72 L212 128 L168 184` |

## Bewegung

Umschalten geschieht ohne Übergang, in den Leisten und beim Einklappen von selbst. Mit und ohne „Weniger Bewegung“ sieht es also gleich aus. Neue Bewegungen gibt es nicht.

## Tastatur und Vorleseprogramm

Ein Klick auf eine Leiste nimmt dem Terminal nie den Fokus, und Tab gehört dort weiter dem Programm. Jede Leiste ist eine Station, die man über die Befehlssuche betritt. Ein Kürzel ist frei belegbar und ab Werk leer, weil die F-Tasten dem Terminal gehören.

| Taste | Wirkung |
|---|---|
| Suchkürzel, dann „Statusleiste mit der Tastatur bedienen“ | Fokus auf die erste Meldung, ohne Meldung auf die aktive Sitzung. „Kopfleiste mit der Tastatur bedienen“ beginnt bei Neue Sitzung |
| ← → | Nächste Anzeige in der Reihenfolge der Leiste. Auch reine Auskünfte sind Stationen |
| Pos1, Ende | Erste Anzeige, Mehr-Knopf; oben ist das Ende der letzte Knopf samt Update-Hinweis |
| Enter, Leertaste | Wie Klick. Der Fokus bleibt, außer der Klick führt woandershin |
| Menütaste, Umschalt+F10 | Wie Rechtsklick |
| Tab, Umschalt+Tab | Kopfleiste, Seitenleiste, Statusleiste, dann Terminal |
| Esc | Zurück ins Terminal |
| Mehr-Menü: ↑ ↓, Pos1, Ende | Nächste Zeile; Auskunftszeilen werden vorgelesen. → springt auf das Zahnrad der Zeile, ← zurück |
| Mehr-Menü: Enter, Esc | Auslösen und schließen; nur schließen. Mit der Maus geöffnet kehrt der Fokus ins Terminal zurück, mit der Tastatur geöffnet auf den Mehr-Knopf |

| Element | Vorgelesen als |
|---|---|
| Kopfleiste, Statusleiste | Werkzeugleiste mit Namen |
| Anzeige mit Klick | Knopf; MCP und Broadcast mit Zustand ein oder aus |
| Anzeige ohne Klick | Text |
| Zeichen | schweigt; die Bedeutung steht im Namen der Anzeige, der in jeder Breite gleich ist |
| Mehr-Knopf | Knopf mit Menü, offen oder zu; oben nennt der Name aktive Knöpfe darin |
| Eine Meldung steigt | höfliche Ansage, höchstens alle 5 Sekunden, nicht beim Sinken |
| Fokus auf einer Anzeige, die ins Menü wandert | geht auf den Mehr-Knopf derselben Leiste |

## Was der Kern braucht

- Je Sitzung, ob sie wartet, einen Fehler meldet oder stillsteht, auch für die Kachel. Heute steht nur die Summe dauerhaft in der Leiste.
- Die Zahl für „Wartet auf Sie“ aus dem Entwurf „Rollen-Hierarchie“. Solange sie fehlt, entfällt das Feld ohne Lücke.
- Den ganzen Pfad der aktiven Sitzung für Tooltip und Mehr-Menü.
- Einen Merker „von selbst eingeklappt“, getrennt von der gespeicherten Wahl des Menschen.

## Texte

Deutsch siezt. Platzhalter in geschweiften Klammern. Zeichen sind in Worten beschrieben.

### Anzeigen in der Statusleiste

Was heute schon dort steht, behält seinen Wortlaut. „Kurz“ ist die kleinste Form; ein Zeichen steht in jeder Form davor.

| Anzeige | Deutsch voll | Deutsch kurz | English full | English short |
|---|---|---|---|---|
| Aktive Sitzung | #{nr}  {Titel}  {Verzeichnis} | #{nr}  {Titel, gekürzt} | #{nr}  {title}  {directory} | #{nr}  {title, shortened} |
| Keine Sitzung | keine Session | keine Session | no session | no session |
| Zahl der Sitzungen | {n} Sessions | im Mehr-Menü | {n} sessions | in the menu |
| Wartet auf Sie | Glocke, Wartet auf Sie: {n} | Glocke, {n} | bell, Waiting for you: {n} | bell, {n} |
| Wartet | Sprechblase, {n} wartet | Sprechblase, {n} | speech bubble, {n} waiting | speech bubble, {n} |
| Fehler | Kreuz im Kreis, {n} Fehler | Kreuz im Kreis, {n} | cross in circle, {n} with errors | cross in circle, {n} |
| Steht still | Pause im Kreis, {n} steht still | Pause im Kreis, {n} | pause in circle, {n} stalled | pause in circle, {n} |
| Nicht exakt | Kreispfeil durchgestrichen, {n} nicht exakt | Kreispfeil durchgestrichen, {n} | struck-out circular arrow, {n} not exact | struck-out circular arrow, {n} |
| Meldungen, zusammengefasst | Warndreieck, {n} | Warndreieck, {n} | warning triangle, {n} | warning triangle, {n} |
| Spalten × Zeilen | {s}×{z} | im Mehr-Menü | {c}×{r} | in the menu |
| MCP aus dem Netz erreichbar | Funkwellen, MCP LAN :{port} | Funkwellen, LAN | radio waves, MCP LAN :{port} | radio waves, LAN |
| MCP nur dieser Rechner | MCP :{port} | im Mehr-Menü | MCP :{port} | in the menu |
| MCP aus | MCP aus | im Mehr-Menü | MCP off | in the menu |
| Vault offen | offenes Schloss, Vault offen | offenes Schloss | open lock, Vault unlocked | open lock |
| Vault zu | Vault zu | im Mehr-Menü | Vault locked | in the menu |
| Broadcast an | drei Winkel, Broadcast | drei Winkel | three chevrons, Broadcast | three chevrons |
| Broadcast aus | Broadcast | im Mehr-Menü | Broadcast | in the menu |
| Design | Hell · {Schema} | Hell | Light · {scheme} | Light |
| Design | Dunkel · {Schema} | Dunkel | Dark · {scheme} | Dark |

### Vorgelesene Namen der Statusleiste

Gleich in jeder Breite. Der Tooltip beginnt mit demselben Satz.

| Anzeige | Deutsch | English |
|---|---|---|
| Leiste | Statusleiste | Status bar |
| Aktive Sitzung | Aktive Sitzung {nr}, {Titel}, {Zustand}, Verzeichnis {Pfad} | Active session {nr}, {title}, {state}, directory {path} |
| Zahl der Sitzungen | 1 Sitzung insgesamt / {n} Sitzungen insgesamt | 1 session in total / {n} sessions in total |
| Wartet auf Sie | 1 Entscheidung wartet auf Sie / {n} Entscheidungen warten auf Sie | 1 decision is waiting for you / {n} decisions are waiting for you |
| Wartet | 1 Sitzung wartet auf Eingabe / {n} Sitzungen warten auf Eingabe | 1 session is waiting for input / {n} sessions are waiting for input |
| Fehler | 1 Sitzung meldet einen Fehler / {n} Sitzungen melden einen Fehler | 1 session reports an error / {n} sessions report an error |
| Steht still | 1 Sitzung steht still / {n} Sitzungen stehen still | 1 session is stalled / {n} sessions are stalled |
| Nicht exakt | 1 Agent ist nicht mit seinem Gespräch zurück / {n} Agenten sind nicht mit ihrem Gespräch zurück | 1 agent isn’t back with its conversation / {n} agents aren’t back with their conversation |
| Meldungen, zusammengefasst | {n} Meldungen | {n} messages |
| Spalten × Zeilen | Terminal {s} Spalten, {z} Zeilen, UTF-8 | Terminal {c} columns, {r} rows, UTF-8 |
| MCP aus dem Netz erreichbar | MCP-Server aus dem Netz erreichbar, Port {port} | MCP server reachable from the network, port {port} |
| MCP nur dieser Rechner | MCP-Server an, nur dieser Rechner, Port {port} | MCP server on, this computer only, port {port} |
| MCP aus | MCP-Server aus | MCP server off |
| Vault | Vault offen / Vault zu | Vault unlocked / Vault locked |
| Broadcast an | Broadcast an, Eingabe geht an alle Sitzungen | Broadcast on, input goes to all sessions |
| Broadcast aus | Broadcast aus | Broadcast off |
| Design | Design {Hell/Dunkel}, Farbschema {Schema} | Theme {light/dark}, color scheme {scheme} |
| Mehr-Knopf | Alle Anzeigen | All indicators |

### Zweite Zeile im Tooltip der Statusleiste

| Anzeige | Deutsch | English |
|---|---|---|
| Aktive Sitzung (Zeile 1: Titel, Nummer; Zeile 2: ganzer Pfad) | Klick: Tastatur ins Terminal | Click: keyboard to the terminal |
| Wartet auf Sie | Klick: Übersicht öffnen | Click: open the overview |
| Wartet, Fehler, Steht still | Klick: zur nächsten wechseln | Click: go to the next one |
| Nicht exakt | Klick: Liste zeigen | Click: show the list |
| Meldungen, zusammengefasst | Klick: alle zeigen | Click: show them all |
| MCP aus dem Netz erreichbar | Anfragen an {Adresse}:{port} brauchen ein Token. | Requests to {address}:{port} need a token. |
| MCP | Klick: ein- oder ausschalten · Rechtsklick: Einstellungen | Click: turn on or off · Right-click: settings |
| Vault | Klick: Vault verwalten | Click: manage the vault |
| Broadcast | Klick: ein- oder ausschalten | Click: turn on or off |
| Design | Klick: Design umschalten · Rechtsklick: Erscheinungsbild | Click: toggle theme · Right-click: appearance |

### Mehr-Menü der Statusleiste

Werte rechtsbündig. Zeilen mit dem Wert 0 entfallen.

| Zeile | Deutsch | English |
|---|---|---|
| Wartet auf Sie | Wartet auf Sie | Waiting for you |
| Wartet | Warten auf Eingabe | Waiting for input |
| Fehler | Mit Fehler | With errors |
| Steht still | Stehen still | Stalled |
| Nicht exakt | Nicht exakt zurück | Not back exactly |
| Zahl der Sitzungen | Sitzungen insgesamt | Sessions in total |
| Größe | Spalten × Zeilen | Columns × rows |
| Kodierung | Kodierung | Encoding |
| MCP | MCP-Server | MCP server |
| MCP, Wert | im Netz, :{port} / an, :{port} / aus | network, :{port} / on, :{port} / off |
| MCP, Zahnrad | Einstellungen zum MCP-Server … | MCP server settings … |
| Vault | Vault | Vault |
| Vault, Wert | offen / zu | unlocked / locked |
| Broadcast | Broadcast | Broadcast |
| Broadcast, Wert | an / aus | on / off |
| Design | Design | Theme |
| Design, Wert | Hell / Dunkel | Light / Dark |
| Farbschema | Farbschema … | Color scheme … |

### Kopfleiste

Die Namen der vorhandenen Knöpfe und Tooltips bleiben. Neu oder geändert:

| Stelle | Deutsch | English |
|---|---|---|
| Leiste, vorgelesen | Kopfleiste | Toolbar |
| Suchfeld ab 180 Punkten | Befehl suchen … | Search command … |
| Suchfeld unter 180 Punkten | Suchen … | Search … |
| Suchknopf, vorgelesen und Tooltip | Befehl suchen … ({Kürzel}) | Search command … ({shortcut}) |
| Mehr-Knopf | Weitere Knöpfe | More buttons |
| Mehr-Knopf mit Punkt | Weitere Knöpfe, darin aktiv: {Namen} | More buttons, active inside: {names} |
| Eintrag, eingeschaltet | an / offen / LAN | on / unlocked / LAN |
| MCP-Knopf bei ausgeblendeter Statusleiste | LAN | LAN |
| Update verfügbar | Update {version} verfügbar | Update {version} available |
| Update verfügbar, kurz | Update | Update |
| Update wird geladen | Update wird geladen · {n} % | Downloading update · {n}% |
| Update wird geladen, kurz | {n} % | {n}% |
| Update fehlgeschlagen | Installation fehlgeschlagen | Installation failed |
| Update fehlgeschlagen, kurz | Fehler | Error |
| Update bereit, kurz | Bereit | Ready |
| Update fertig, kurz | Fertig | Done |
| Kurzer Hinweis, Tooltip und vorgelesen | immer der volle Text | always the full text |

### Seitenleiste und Broadcast-Band

| Stelle | Deutsch | English |
|---|---|---|
| Kachel, vorgelesen | #{nr} {Titel}, {Zustand} | #{nr} {title}, {state} |
| Zustand am Zeichen | wartet auf Eingabe / Fehler / steht still | waiting for input / error / stalled |
| Projektkopf unter 210 Punkten | Glocke, {n} (Tooltip: {n} wartet) | bell, {n} (tooltip: {n} waiting) |
| Projekt erkannt, eingeklappt (Tooltip, vorgelesen) | Projekt erkannt: {Name}. Klick: ansehen | Project detected: {name}. Click: view |
| Pfeil, von selbst eingeklappt | Seitenleiste ausklappen ({Kürzel}). Im breiten Fenster klappt sie von selbst wieder auf. | Expand sidebar ({shortcut}). It expands by itself when the window is wide again. |
| Broadcast-Band ab 480 Punkten | ⟫ Eingabe geht an ALLE Sessions — Strg/Cmd+Umschalt+B zum Beenden | ⟫ Input goes to ALL sessions — Ctrl/Cmd+Shift+B to stop |
| Broadcast-Band unter 480 Punkten | ⟫ Eingabe an ALLE Sessions · {Kürzel} beendet | ⟫ Input to ALL sessions · {shortcut} to stop |

### Befehlssuche

Neben dem vorhandenen „Seitenleiste mit der Tastatur bedienen“.

| Stelle | Deutsch | English |
|---|---|---|
| Befehl | Statusleiste mit der Tastatur bedienen | Use the status bar with the keyboard |
| Befehl | Kopfleiste mit der Tastatur bedienen | Use the toolbar with the keyboard |
| Ansage, höchstens alle 5 Sekunden | {vorgelesener Name der Anzeige, die gestiegen ist} | {spoken name of the indicator that went up} |
