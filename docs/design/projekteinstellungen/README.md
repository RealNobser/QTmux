# Projekteinstellungen: Design-Handoff

Stand 2026-12-23. Antwort auf die Designanfrage „Projekteinstellungen mit Prüfkette, die man versteht“ vom selben Tag. Baut auf `docs/design/rollen-hierarchie/` auf (Rollenzeichen, Farbrollen, Dialogregeln).

Die Quelltexte liegen in [`referenz/`](referenz/). Verbindlich sind Maße, Abstände, Farb- und Schriftrollen, Texte und Verhalten, so wie sie hier und auf den Tafeln stehen. Weichen beide voneinander ab, gilt dieses README.

| Tafel | Datei | Inhalt |
|---|---|---|
| – | `ProjektDialog.dc.html` | Klickbarer Prototyp und zugleich der Baustein aller Tafeln |
| 0 | `Main.dc.html` | Grundregel, Antworten auf die offenen Fragen |
| 1 | `Dialog.dc.html` | Dialog im Ganzen: ohne Prüfkette, übliche und volle Besetzung, kleinstes Fenster, Englisch |
| 2 | `Pruefschritt.dc.html` | Anlegen, bearbeiten, verschieben, entfernen, Namensfehler |
| 3 | `Pruefprofile.dc.html` | Liste, „wird noch gebraucht“, Anlegen aus dem Review |
| 4 | `WerPrueft.dc.html` | Viele Prüfer, keiner, Weg zum Tester |
| 5 | `Folgen.dc.html` | Harmlos, zu bestätigen, schwer, von anderer Stelle geändert, verwerfen |
| 6 | `Auslieferung.dc.html` | Auslieferung und Höchstzahl |
| 7 | `Auftrag.dc.html` | Prüfschritte am Auftrag |
| 8 | `Tastatur.dc.html` | Tab-Reihenfolge, Tasten, Vorleseprogramm |
| 9 | `Texte.dc.html` | Alle Texte, gleich wie unten |

Der Prototyp rechnet die Folgen nur vereinfacht vor. Maßgeblich bleibt `ProjectSettingsSetup::planChange`. Die Auftragsnummern und die zusätzlichen Auftragsnamen auf den Tafeln sind erfunden.

> **Vermerk nach dem Bau:** `ProjectSettingsSetup::planChange` gibt es nicht mehr. Maßgeblich ist `ProjectSettingsDraft::plan`.

Nur als Text festgelegt und nicht gezeichnet sind: Zähler der Prüfanweisung, doppelter Name eines Prüfprofils, fehlendes Prüfprofil an Schritt oder Reviewer, Menü ohne passende Sitzung, „kein Prüfer im Projekt“ am Auftrag und die einspaltige Fassung unter 640 px.

## Grundregel

**Links steht der Weg des Auftrags, rechts die gewählte Stelle.** Die linke Spalte zeigt von oben nach unten, was mit jeder Arbeit geschieht: zur Prüfung gemeldet, Prüfschritte, freigegeben, Auslieferung. Sie ist Ablaufbild und Navigation in einem.

## Bitte vor dem Bau entscheiden

1. **Widerspruch in der Anfrage.** Die Beispieltabelle sagt, „Abnahme am Gerät“ könne heute niemand beurteilen. Nach der festen Regel darf aber jeder Tester jeden Test beurteilen, also auch Tester #5. Gezeichnet ist die feste Regel. Der Fall „kein Prüfer“ steht darum auf Tafel 4 mit einem Projekt ohne Tester. Soll nicht jeder Tester jeden Test beurteilen dürfen, braucht der Test-Schritt ein eigenes Merkmal; das ist hier nicht entworfen.
2. **Die Reihenfolge gilt** (Punkt D) ist angenommen. Fällt sie weg, entfallen Nummern, „Nach vorn“, „Nach hinten“, Alt+↑/↓, Ziehen und der Stand „wartet auf Schritt {n}“. Alles andere bleibt.
3. **Geänderte Prüfanweisung oder geänderter Name:** Angenommen ist, dass gefällte Urteile gültig bleiben und die Änderung ab dem nächsten Urteil gilt. Ebenso behält reines Umsortieren die Urteile.

## Antworten auf die offenen Fragen

| Frage | Entscheidung |
|---|---|
| 1 Ein Dialog oder zwei Ebenen | Ein Dialog mit zwei Spalten, auch im kleinsten Hauptfenster (704 × 604). Unter 640 px Dialogbreite eine Spalte: erst die Liste, nach der Wahl die Einzelheiten mit „Zurück“ oben links. |
| 2 Ort der Prüfprofile | Eigener Eintrag links unten; Anlegen zusätzlich direkt am Review. |
| 3 Länge der Prüfanweisung | Höchstens 2000 Zeichen, reiner Text, keine Vorschau. Das Feld rollt. Zähler ab 1800. |
| 4 Vorlagen | Das Feld beginnt leer. „Vorlage einsetzen“ füllt es auf Wunsch. So geht keine Anweisung hinaus, die niemand gelesen hat. |
| 5 Reihenfolge zeigen | Nummern auf einer senkrechten Linie. |
| 6 Fehlende Prüfer | Knopf „Sitzung zum Tester machen …“ mit den Sitzungen ohne Rolle, öffnet „Rolle und Zugehörigkeit“ vorbelegt und kehrt zurück. |
| 7 Wörter | Prüfschritt / check, Prüfer / checker. Dazu „Prüfanweisung“ statt „Prüfauftrag“, weil „Auftrag“ schon die Arbeit des Workers heißt. |

## Maße

| Teil | Maß |
|---|---|
| Dialog | 760 × 600 px, höchstens Fenster minus 16 px je Richtung; feste Höhe, Radius 12, Rand 1 px `border` |
| Titelzeile | Innenabstand 16/20/12, 15 px fett, auf `bgElevated` |
| Mittelteil | auf `bgMain`, Linien 1 px `border` oben, unten und zwischen den Spalten; beide Spalten rollen je für sich |
| Linke Spalte | 252 px, Innenabstand 12/8; Überschrift 12 px halbfett `muted` |
| Zeile Prüfschritt, Auslieferung | 42 px hoch, Radius 8, Innenabstand 8; gewählt `sidebarSelected`, überfahren `sidebarHover` |
| Zeile „Prüfschritt hinzufügen“ | 30 px; Prüfprofile und Höchstzahl 28 px; Anfang und „Freigegeben“ 26 px |
| Schiene | 20 px breit, Linie 2 px `muted` mit 55 % Deckkraft; Nummer im Kreis 20 px, Rand 1,5 px `muted`, 11 px fett; Anfang Punkt 10 px, Freigegeben Punkt 10 px `ok`, Auslieferung Quadrat 10 px |
| Zeile 1 / Zeile 2 | Rollenzeichen 10 px + Name 13 px halbfett, kürzt mit „…“ / 11 px `muted`, Warnung `warn` mit Zeichen 10 px |
| Rechte Spalte | Innenabstand 16/20, Blockabstand 12; Titel 14 px fett; Beschriftung 12 px `muted`, 4 px über dem Feld |
| Felder, Knöpfe | 28 px, Radius 6, Rand 1 px `border`; Feldfläche `bgMain`, Knopffläche `bgElevated` |
| Prüfanweisung | 112 px bei Test, 76 px bei Review; Innenabstand 5/8, Zeilenhöhe 18 |
| Beschreibung am Profil | 48 px (zwei Zeilen) |
| Marke eines Prüfers | 24 px, Radius 12, Innenabstand 10, Abstand 6 |
| Kasten (Warnung, Folge, Auswahl) | Rand 1 px in der Farbe der Bedeutung, Radius 8, Innenabstand 10/12; Zeichen 14 px |
| Auswahlliste, Menü | `bgElevated`, Rand 1 px, Radius 8, Innenabstand 4; Eintrag Innenabstand 6/8, zweite Zeile 12 px `textBright` |
| Fußzeile | `bgElevated`, Innenabstand 12/20/16, Knopfabstand 8; Hauptknopf ganz rechts |

**Farben.** Nur vorhandene Rollen, keine neuen Werte. Tester `roleTester`, Reviewer `roleReviewer`, nur als Zeichen, nie als Schrift. `muted` steht als Schrift nur auf `bgMain` (hell 6,4:1, dunkel 4,9:1). Auf `bgElevated`, `sidebarHover` und `sidebarSelected` steht stattdessen `textBright`, weil `muted` dort dunkel unter 4,5:1 fällt; auch die Warnung in Zeile 2 wird dort `textBright` und behält ihr Zeichen in `warn`. `warn`, `danger` und `muted` werden hier als Schrift auf `bgMain` verwendet, dafür zuerst den Vertrag in `tst_statuscolors` erweitern (`danger` auf `bgMain`: hell 5,5:1, dunkel 6,0:1).

**Bewegung.** Keine Animation.

## Verhalten

| Auslöser | Wirkung |
|---|---|
| Öffnen | Erster Prüfschritt gewählt; ohne Prüfkette der Vorschlag „Test und Review anlegen“; aus „Rolle und Zugehörigkeit“ kommend die Prüfprofile, danach zurück dorthin. |
| „Prüfschritt hinzufügen“ | Menü mit Test und Review. Der neue Schritt steht am Ende, ist gewählt, der Name ist markiert. Vorgabe „Test“, dann „Test 2“, „Test 3“. |
| Name | 1 bis 120 Zeichen, reiner Text, in der Kette eindeutig. Fehler unter dem Feld, Speichern gesperrt. |
| Art wechseln | Entfernt das Prüfprofil. Zählt für offene Aufträge wie ein neuer Schritt; Prüfanweisung bleibt stehen. |
| Verschieben | „Nach vorn“, „Nach hinten“, Alt+↑/↓ in der Liste oder ziehen. |
| Entfernen | Ohne Rückfrage. Bis zum Speichern bleibt die Zeile durchgestrichen mit „Rückgängig“; das stellt auch Prüfanweisung und Prüfprofil wieder her. |
| Neues Prüfprofil am Review | Kasten unter der Auswahl. „Anlegen und verlangen“ legt es im Entwurf an und setzt es am Schritt ein. |
| Prüfprofil entfernen | Ungenutzt: sofort, mit „Rückgängig“. Von einem Schritt verlangt oder von einem Reviewer getragen: Rückfrage im Kasten, Fokus auf „Behalten“. |
| „Sitzung zum Tester machen …“ | Öffnet „Rolle und Zugehörigkeit“ mit Projekt und Rolle vorbelegt, am Review auch mit dem verlangten Prüfprofil. Der Entwurf bleibt wie bei `resume()`. Die Rolle gilt sofort, unabhängig vom Speichern hier. |
| Prüfer in der Liste | Rolle und bis zu drei Nummern, dann „+{n}“. Am Schritt fünf Marken, dann „{n} weitere“. Im Programm steht in der Marke der Sitzungsname vor der Nummer, gekürzt bei 200 px. |
| Hinweise zum heutigen Stand | Nicht mehr oben im Dialog, sondern an der Stelle, die sie betreffen: kein Prüfer am Schritt, fehlendes Prüfprofil an der Auswahl oder bei den Prüfprofilen, zu viele Sitzungen an der Höchstzahl. |

### Speichern und Folgen

1. Die Folgenzeile in der Fußzeile steht immer da und rechnet nach jeder Eingabe neu.
2. **Harmlos** (kein offener Auftrag betroffen): Der Hauptknopf heißt „Speichern“ und speichert.
3. **Zu bestätigen** (mindestens ein Auftrag betroffen): Der Hauptknopf heißt „Folgen ansehen …“ und zeigt die Folgenseite im selben Dialog. „Speichern“ dort ist die Bestätigung.
4. **Schwer** (etwas gilt ungeprüft als frei, oder ein Agent gibt die Auslieferung frei): wie 3, dazu das Häkchen. „Trotzdem speichern“ ist gesperrt, bis es sitzt.
5. Reihenfolge der Kästen: schwer, zu bestätigen, Auskunft. Bis vier Aufträge stehen alle da, ab fünf die ersten drei und „und {n} weitere zeigen“, das im Kasten aufklappt. Das ersetzt die heutige Regel „ab dem vierten“.
6. In der Folgenzeile steht bei mehreren schweren Folgen die erste. Jeder Auftrag zählt dort einmal, auch wenn er in mehreren Kästen steht.
7. **Von anderer Stelle geändert:** Es wird nicht gespeichert. Die Folgenseite erscheint neu berechnet, oben der Kasten „Nicht gespeichert“, das Häkchen ist gelöscht. Bleibt vom Entwurf nichts übrig, zeigt der Dialog die Bearbeitung mit diesem Kasten.
8. Die Sperrzeit (`settle()`) gilt auch beim Wechsel auf die Folgenseite, sonst träfe ein Doppelklick auf „Folgen ansehen …“ den Knopf „Speichern“.

### Tastatur und Vorleseprogramm

| Taste | Wirkung |
|---|---|
| Tab, Umschalt+Tab | Liste links (eine Station), Felder rechts von oben nach unten, „Nach vorn“, „Nach hinten“, „Entfernen“, „Abbrechen“, Hauptknopf. Tab verlässt auch mehrzeilige Felder. Gesperrte Knöpfe werden übersprungen. |
| ↑ ↓ in der Liste | Wählt; die rechte Seite folgt, der Fokus bleibt links. |
| Alt+↑, Alt+↓, Entf in der Liste | Verschiebt, entfernt. Enter auf einem entfernten Schritt holt ihn zurück. |
| Enter | Knopf mit Fokusring; in einer offenen Liste wählt es; in der Liste links geht es ins erste Feld rechts; sonst der Hauptknopf. |
| Enter im mehrzeiligen Feld | Neue Zeile, nie speichern. ⌘+Enter oder Strg+Enter löst den Hauptknopf aus. |
| Esc | Offene Auswahl schließen, dann „Neues Prüfprofil“, dann von der Folgenseite zurück, zuletzt den Dialog. Mit Änderungen fragt die Fußzeile „Änderungen verwerfen?“, Fokus auf „Weiter bearbeiten“; ein weiteres Esc bearbeitet weiter. |
| Klick neben den Dialog | Schließt nur ohne Änderungen, sonst wie Esc. |
| Folgenseite | Fokus beginnt auf „Zurück“. Enter speichert dort nur mit Fokusring auf dem Hauptknopf. Bild auf und Bild ab rollen. |

Fokusring wie `UpdateButton`: 2 px `accent`, 2 px Abstand, nur bei Tastaturbedienung. Die Liste ist für das Vorleseprogramm eine Liste mit einer Auswahl, die Art eine Gruppe aus zwei Optionsfeldern, die Folgenzeile ein höflich angesagter Bereich. Rollen- und Warnzeichen werden nicht vorgelesen, ihre Bedeutung steht im Namen der Zeile.

## Prüfschritte am Auftrag

Ersetzt im Flyout (dafür 320 statt 280 px breit) und im Seitenfeld der Übersicht die Liste der Prüfungen. Je Schritt ein Kästchen 14 px mit Zeichen (Haken `ok`, Kreuz `danger`, Strich `muted`, leer `muted`), Nummer, Rollenzeichen, Name und Stand als Wort; darunter Prüfer und Uhrzeit; darunter „Prüfanweisung“ zum Aufklappen. Gezeigt wird die Anweisung, die beim Urteil galt, sonst die heutige. Die Kästchen an der Kachel bleiben unverändert, „ausgenommen“ zählt dort als bestanden.

## Was der Kern dafür braucht

- Je Schritt eine feste Kennung, Name und Prüfanweisung. Heute wird ein Schritt an Art und Prüfprofil erkannt; das trägt mehrere Schritte derselben Art nicht.
- Am Urteil: Kennung des Schritts und die Prüfanweisung, die galt.
- Je Prüfprofil eine Beschreibung, die in den Rollenbrief geht.
- Je Schritt die Sitzungen, die urteilen dürfen, statt nur ihrer Zahl.
- `planChange` liefert die Folgen gegliedert: Gewicht, Art der Folge, alle betroffenen Aufträge mit Kennung und Name.
- Vorhandene Ketten: Name „Test“ oder „Review“, mit Prüfprofil „Review {Profil}“; Prüfanweisung leer.

## Wörter, die sich anderswo mitändern

- „Tor“ wird überall zu „Prüfschritt“, auch in Übersicht, Meldungen und für das Vorleseprogramm.
- Englisch: „Review chain“ wird zu „Check chain“, weil „Review“ schon eine Art ist. „Delivery“ wird zu „Release“ wie im Rollen-Entwurf.
- Der Stand „zur Prüfung / in review“ bleibt.

## Texte Deutsch und Englisch

Deutsch siezt. Platzhalter in geschweiften Klammern: {p} Name des Projekts, Schritts oder Profils, {n} {m} {a} {b} Zahlen, {x} Aufzählung. Namen des Menschen immer als reiner Text.

### Begriffe

| Stelle | Deutsch | English |
|---|---|---|
| Begriff (statt „Tor“) | Prüfschritt | Check |
| Begriff | Prüfkette | Check chain |
| Begriff (statt „Prüfauftrag“) | Prüfanweisung | Check instructions |
| Begriff, für Tester wie Reviewer | Prüfer | Checker |
| Begriff | Urteil | Verdict |
| Begriff | Prüfprofil | Review profile |
| Begriff | Auslieferung | Release |
| Art | Test | Test |
| Art | Review | Review |

### Rahmen und linke Spalte

| Stelle | Deutsch | English |
|---|---|---|
| Titel | Projekteinstellungen · {p} | Project settings · {p} |
| Überschrift links | Weg eines Auftrags | Path of a task |
| Anfang der Linie | Zur Prüfung gemeldet | Reported for checking |
| Leere Kette | keine Prüfung | no checks |
| Knopf | Prüfschritt hinzufügen | Add check |
| Ende der Kette | Freigegeben | Approved |
| Zeile Auslieferung | Freigabe nur durch Sie | Approved only by you |
| Zeile Auslieferung, Warnfarbe | Freigabe durch einen Agenten | Approved by an agent |
| Überschrift links | Für das ganze Projekt | For the whole project |
| Eintrag und Titel rechts | Prüfprofile | Review profiles |
| Titel rechts | Höchstzahl der Sitzungen | Maximum number of sessions |
| Eintrag links | Höchstzahl | Session limit |
| Wert | keine Grenze | no limit |
| Wert | {a} von {b} | {a} of {b} |
| Zeile 2 am Schritt, Warnfarbe | kein Prüfer, hält alles an | no checker, blocks every task |
| Zeile 2 am Schritt | ohne Anweisung | no instructions |
| Zeile 2, entfernter Schritt oder entferntes Profil | entfernt | removed |
| Knopf | Rückgängig | Undo |

### Neues Projekt ohne Prüfkette

| Stelle | Deutsch | English |
|---|---|---|
| Titel rechts | Noch wird nichts geprüft | Nothing is checked yet |
| Text | Ohne Prüfschritt gilt jede Arbeit als freigegeben, sobald der Worker sie fertig meldet. Mit Prüfschritten wartet sie, bis andere Agenten sie für gut befunden haben. | Without checks, all work counts as approved as soon as the worker reports it done. With checks, it waits until other agents have passed it. |
| Knopf | Test und Review anlegen | Set up test and review |
| Text unter dem Knopf | Oder fügen Sie links einzelne Prüfschritte hinzu. | Or add single checks on the left. |

### Prüfschritt anlegen

| Stelle | Deutsch | English |
|---|---|---|
| Menüeintrag, Zeile 2 | Prüft, ob es läuft. Das Urteil fällt ein Tester. | Checks that it runs. A tester gives the verdict. |
| Menüeintrag, Zeile 2 | Liest die Änderung und beanstandet. Das Urteil fällt ein Reviewer. | Reads the change and raises issues. A reviewer gives the verdict. |
| Vorgabename beim zweiten Mal | {name} {n} | {name} {n} |

### Prüfschritt bearbeiten

| Stelle | Deutsch | English |
|---|---|---|
| Titel rechts | Prüfschritt {n} von {m} | Check {n} of {m} |
| Feld | Name | Name |
| Feld | Art | Type |
| Feld, nur bei Review | Wer das Review machen darf | Who may do the review |
| Auswahl ohne Prüfprofil | Jeder Reviewer | Any reviewer |
| Auswahl, Zeile 2 | Der Schritt verlangt kein Prüfprofil. | The check requires no review profile. |
| Auswahl mit Prüfprofil | Nur Reviewer mit Prüfprofil „{p}“ | Only reviewers with the “{p}” profile |
| Auswahl, Zeile 2 | Noch ohne Beschreibung. | No description yet. |
| Letzter Eintrag der Auswahl | Neues Prüfprofil … | New review profile … |
| Feld | Prüfanweisung: was zu tun ist und wann der Schritt bestanden ist | Check instructions: what to do and when the check is passed |
| Hilfe unter dem Feld | Geht wörtlich an den Agenten, der prüft. | Sent word for word to the agent that checks. |
| Hilfe bei leerem Feld, Warnfarbe | Ohne Prüfanweisung prüft der Agent nach eigenem Ermessen. | Without instructions, the agent checks at its own discretion. |
| Knopf bei leerem Feld | Vorlage einsetzen | Insert template |
| Zähler ab 1800 Zeichen | {a} von 2000 Zeichen | {a} of 2000 characters |
| Vorlage Test | Alle Tests im Release-Bau ausführen. Bestanden nur, wenn kein Test fehlschlägt und keiner übersprungen wurde. Zahl der Tests im Befund nennen. | Run all tests in the release build. Passed only if no test fails and none was skipped. State the number of tests in the findings. |
| Vorlage Review | Nur die Änderung dieses Commits lesen. Beanstanden: fehlende Fehlerbehandlung, ungeprüfte Eingaben von außen, Texte ohne Übersetzung. | Read only the change in this commit. Raise as issues: missing error handling, unchecked external input, texts without translation. |
| Knopf | Nach vorn | Move up |
| Knopf | Nach hinten | Move down |
| Knopf | Entfernen | Remove |
| Fehler am Namen | Bitte einen Namen eingeben. | Please enter a name. |
| Fehler am Namen | Diesen Namen trägt schon Prüfschritt {n}. | Check {n} already has this name. |
| Hinweis an der Auswahl, Warnfarbe | Verlangt das Prüfprofil „{p}“, das es im Projekt nicht gibt. | Requires the “{p}” review profile, which doesn't exist in this project. |

### Wer prüft

| Stelle | Deutsch | English |
|---|---|---|
| Überschrift | Wer heute prüfen kann | Who can check today |
| Zusatz an der Sitzung | Familie | Family |
| Knopf | {n} weitere | {n} more |
| Knopf | Weniger zeigen | Show less |
| Hilfe | Wer an einem Auftrag selbst beteiligt ist, prüft ihn nicht. | Nobody checks a task they are involved in. |
| Kein Tester, Warnfarbe | Niemand im Projekt oder in der Familie ist Tester. Jeder Auftrag bleibt an diesem Schritt stehen. | Nobody in the project or family is a tester. Every task stops at this check. |
| Kein Reviewer, Warnfarbe | Niemand im Projekt oder in der Familie ist Reviewer. Jeder Auftrag bleibt an diesem Schritt stehen. | Nobody in the project or family is a reviewer. Every task stops at this check. |
| Kein Reviewer mit Profil, Warnfarbe | Kein Reviewer trägt das Prüfprofil „{p}“. Jeder Auftrag bleibt an diesem Schritt stehen. | No reviewer has the “{p}” review profile. Every task stops at this check. |
| Knopf mit Menü | Sitzung zum Tester machen … | Make a session a tester … |
| Knopf mit Menü | Sitzung zum Reviewer machen … | Make a session a reviewer … |
| Fußzeile des Menüs | Öffnet „Rolle und Zugehörigkeit“ und kommt hierher zurück. Ihr Entwurf bleibt erhalten, die Rolle gilt sofort. | Opens “Role and membership” and returns here. Your draft is kept; the role applies at once. |
| Menü ohne passende Sitzung | Keine Sitzung ohne Rolle. Starten Sie eine neue Sitzung im Projekt. | No session without a role. Start a new session in the project. |

### Prüfprofile

| Stelle | Deutsch | English |
|---|---|---|
| Text | Ein Prüfprofil sagt, was ein Reviewer kann oder darf. Ein Review kann es verlangen. Welcher Reviewer es trägt, legen Sie unter „Rolle und Zugehörigkeit“ fest. | A review profile says what a reviewer can or may do. A review can require it. You set which reviewer has it in “Role and membership”. |
| Feld | Beschreibung (steht im Rollenbrief des Reviewers) | Description (part of the reviewer's role brief) |
| Platzhalter | Was kann oder darf ein Reviewer mit diesem Profil? | What can or may a reviewer with this profile do? |
| Zeile am Profil | Verlangt von: {x} | Required by: {x} |
| Zeile am Profil | Von keinem Prüfschritt verlangt | Not required by any check |
| Zeile am Profil | Reviewer: {x} | Reviewers: {x} |
| Zeile am Profil | Noch kein Reviewer | No reviewer yet |
| Knopf | Prüfprofil hinzufügen | Add review profile |
| Leere Liste | Noch keine Prüfprofile. Ohne Prüfprofil darf jeder Reviewer urteilen. | No review profiles yet. Without one, any reviewer may give the verdict. |
| Titel beim Anlegen am Schritt | Neues Prüfprofil | New review profile |
| Knopf beim Anlegen am Schritt | Anlegen und verlangen | Create and require |
| Fehler am Namen | Dieses Prüfprofil gibt es schon. | This review profile already exists. |
| Rückfrage, Warnfarbe | „{p}“ wird noch gebraucht. | “{p}” is still in use. |
| Rückfrage, Satz 1 | {x} nimmt danach jeden Reviewer. | {x} will then accept any reviewer. |
| Rückfrage, Satz 2 | Reviewer, die es noch tragen: {n}. | Reviewers who still have it: {n}. |
| Knopf | Behalten | Keep |
| Knopf, Warnfarbe | Trotzdem entfernen | Remove anyway |
| Hinweis, Warnfarbe | {x} trägt das Prüfprofil „{p}“, das es im Projekt nicht gibt. | {x} has the “{p}” review profile, which doesn't exist in this project. |

### Höchstzahl

| Stelle | Deutsch | English |
|---|---|---|
| Text | So viele Sitzungen darf der Coordinator in diesem Projekt höchstens laufen lassen. | The coordinator may run at most this many sessions in this project. |
| Feld | Höchstzahl (leer oder 0: keine Grenze) | Maximum (empty or 0: no limit) |
| Zeile unter dem Feld | Heute: {n} Sitzungen | Now: {n} sessions |
| Hinweis, Warnfarbe | Das Projekt hat schon {n} Sitzungen. Geschlossen wird keine, neue legt der Coordinator nicht an. | The project already has {n} sessions. None will be closed, but the coordinator won't start new ones. |

### Auslieferung

| Stelle | Deutsch | English |
|---|---|---|
| Titel rechts | Wer die Auslieferung freigibt | Who approves a release |
| Text | Nach der letzten Prüfung ist die Arbeit freigegeben, aber noch nicht draußen. Push, Tag und Release brauchen eine eigene Freigabe. | After the last check, work is approved but not yet out. Push, tag and release need an approval of their own. |
| Auswahl | Nur Sie | Only you |
| Auswahl, Zeile 2 | Jede Auslieferung wartet unter „Wartet auf Sie“ auf Ihre Freigabe. | Every release waits for your approval under “Waiting for you”. |
| Auswahl | Ein Agent: die nächsthöhere Stelle | An agent: the next level up |
| Auswahl, Zeile 2 | Der Coordinator gibt für seine Worker frei, der Meta-Coordinator für den Coordinator. | The coordinator approves for its workers, the meta coordinator for the coordinator. |
| Kasten, Gefahrenfarbe, fett | Dann geht Arbeit hinaus, ohne dass Sie gefragt werden. | Work then goes out without you being asked. |
| Kasten, zweiter Satz | Push, Tag und Release lassen sich danach meist nicht zurücknehmen. | Push, tag and release usually can't be undone. |

### Fußzeile und Knöpfe

| Stelle | Deutsch | English |
|---|---|---|
| Folgenzeile | Keine Änderungen. | No changes. |
| Folgenzeile, harmlos | Offene Aufträge sind nicht betroffen. | Open tasks are not affected. |
| Folgenzeile, ein Auftrag | 1 offener Auftrag ist betroffen. | 1 open task is affected. |
| Folgenzeile, mehrere | {n} offene Aufträge sind betroffen. | {n} open tasks are affected. |
| Folgenzeile, schwer | Schwere Folge: Künftig wird nichts mehr geprüft. | Serious consequence: nothing will be checked anymore. |
| Folgenzeile, schwer | Schwere Folge: Ein Agent gibt künftig die Auslieferung frei. | Serious consequence: an agent will approve releases. |
| Folgenzeile, schwer | Schwere Folge: Aufträge gelten sofort als freigegeben. | Serious consequence: tasks count as approved at once. |
| Folgenzeile, Eingabefehler | Bitte zuerst die markierte Eingabe berichtigen. | Please correct the marked entry first. |
| Knopf | Abbrechen | Cancel |
| Hauptknopf ohne Folgen | Speichern | Save |
| Hauptknopf mit Folgen | Folgen ansehen … | View consequences … |
| Rückfrage bei Esc oder Abbrechen | Änderungen verwerfen? | Discard changes? |
| Knopf, hat den Fokus | Weiter bearbeiten | Keep editing |
| Knopf | Verwerfen | Discard |

### Folgen vor dem Speichern

| Stelle | Deutsch | English |
|---|---|---|
| Titel | Folgen vor dem Speichern | Consequences before saving |
| Text | Noch ist nichts gespeichert. Das ändert sich, wenn Sie speichern: | Nothing is saved yet. This is what changes when you save: |
| schwer | Künftig wird nichts mehr geprüft. Jede Arbeit gilt mit der Fertigmeldung als freigegeben. | Nothing will be checked anymore. All work counts as approved once it is reported done. |
| schwer | Künftig gibt ein Agent die Auslieferung frei, nicht mehr Sie. | From now on an agent approves releases, no longer you. |
| schwer | Sofort freigegeben, weil ein offener Prüfschritt wegfällt | Approved at once because an open check is dropped |
| schwer | Verlieren eine Beanstandung, ohne dass nachgebessert wurde | Lose an issue without any rework |
| zu bestätigen | Gehen zurück zur Prüfung | Go back to checking |
| zu bestätigen | Gehen in die Nachbesserung, weil eine frühere Beanstandung wieder gilt | Go to rework because an earlier issue applies again |
| zu bestätigen | Bleiben an einem Prüfschritt ohne Prüfer stehen | Stop at a check without a checker |
| zu bestätigen | Haben Urteile oder Ausnahmen, die nicht mehr zählen | Have verdicts or exceptions that no longer count |
| zu bestätigen | Über ihre Auslieferung entscheidet jemand anderes | Someone else decides on their release |
| Auskunft | Haben eine erbetene Ausnahme, die sich damit erledigt | Have a requested exception that is no longer needed |
| Auskunft | Die Auslieferung geben künftig nur noch Sie frei. | From now on only you approve releases. |
| Auskunft | Für den Prüfschritt „{p}“ gibt es noch keinen Prüfer. | There is no checker for “{p}” yet. |
| Auskunft | Das Prüfprofil „{p}“ fällt weg. Reviewer, die es noch tragen: {n}. | The “{p}” review profile is removed. Reviewers who still have it: {n}. |
| Auskunft | Neue Namen und Prüfanweisungen gelten ab dem nächsten Urteil. Schon gefällte Urteile bleiben gültig. | New names and instructions apply from the next verdict on. Verdicts already given stay valid. |
| Knopf ab fünf Aufträgen | und {n} weitere zeigen | show {n} more |
| Häkchen, nur bei schweren Folgen | Ich habe die Folgen gelesen | I have read the consequences |
| Knopf | Zurück | Back |
| Hauptknopf, nur bei schweren Folgen | Trotzdem speichern | Save anyway |
| Kasten, Warnfarbe, fett | Nicht gespeichert: Inzwischen hat sich etwas geändert. | Not saved: something has changed in the meantime. |
| Kasten | Unten stehen die Folgen nach neuem Stand. | The consequences below reflect the new state. |
| Kasten, wenn der Entwurf etwas verliert | Von anderer Stelle geändert und darum aus Ihrem Entwurf genommen: {x}. | Changed elsewhere and therefore dropped from your draft: {x}. |

### Prüfschritte am Auftrag

| Stelle | Deutsch | English |
|---|---|---|
| Stand | offen | open |
| Stand, noch nicht an der Reihe | wartet auf Schritt {n} | waits for check {n} |
| Stand | bestanden | passed |
| Stand | beanstandet | flagged |
| Stand | ausgenommen | skipped |
| Zeile 2 | {who} · {time} | {who} · {time} |
| Zeile 2, ausgenommen | von Ihnen, {time} | by you, {time} |
| Aufklapper | Prüfanweisung | Check instructions |
| Statt der Anweisung | Ohne Prüfanweisung, nach eigenem Ermessen geprüft. | No instructions, checked at the agent's own discretion. |
| Zeile 2, Warnfarbe | kein Prüfer im Projekt | no checker in the project |

### Nur für das Vorleseprogramm

| Stelle | Deutsch | English |
|---|---|---|
| Liste links | Weg eines Auftrags, {n} Prüfschritte | Path of a task, {n} checks |
| Zeile links | Prüfschritt {n} von {m}: {name}, {kind}, Prüfer: {who} | Check {n} of {m}: {name}, {kind}, checkers: {who} |
| Zeile links ohne Prüfer | Prüfschritt {n} von {m}: {name}, {kind}, kein Prüfer | Check {n} of {m}: {name}, {kind}, no checker |
| Knopf | {name} nach vorn | Move {name} up |
| Knopf | {name} nach hinten | Move {name} down |
| Knopf | {name} entfernen | Remove {name} |
| Knopf | {name} zurückholen | Restore {name} |
| Ansage nach dem Verschieben | {name} ist jetzt Prüfschritt {n} von {m} | {name} is now check {n} of {m} |
| Ansage der Folgenzeile, höflich, 1 s nach der letzten Eingabe | {Folgenzeile} | {consequence line} |
| Schritt am Auftrag | Prüfschritt {n}: {name}, {Stand}, {Prüfer} | Check {n}: {name}, {state}, {checker} |
