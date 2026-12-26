# qml/ — Oberfläche

> Schicht-Datei: Claude Code lädt sie, wenn in `qml/` gearbeitet wird. Die Absätze stammen
> wörtlich aus „Design 1a/2a (GUI-Umbau)“ der Wurzel-`CLAUDE.md` (ausgelagert 2026-11-19); dort
> bleiben Herkunft des Designs und der offene Owner-Durchklick.

**Randbedingungen (dauerhaft):** Qt Quick Controls **Basic**, keine neuen Effekte,
Chrome-Farben nur über `Theme.*` — seit QTMUX-142 auch die Statusfarben (`Theme.ok/warn/danger/muted`;
der Wächter `test_statuscolors` lehnt Farbliterale in `qml/` ab), jede neue Zeichenkette in `qsTr`
+ beiden `.ts`.
**Seitenleiste:** steht seit QTMUX-167 unter `qml/sidebar/` und greift auf nichts aus
`Main.qml` zu; Grenze, Schnittstelle und Fallen in der Feature-Referenz („Seitenleiste in eigenen
Dateien“). Eine neue Datei dort braucht einen `QML_FILES`-Eintrag und gehört in
`test_sidebarqml` (Liste `expected`).
**Status- und Kopfleiste:** `qml/bars/` (QTMUX-204), gleiche Grenze: Sie zeigen nur und melden, `Main.qml` hat je Leiste
EINEN Block mit allen Ein- und Ausgängen. Die Befehlsliste baut `paletteCommands()` in `Main.qml`. Tasten in
`BarStation.qml`, Mehr-Menüs in `BarMenu.qml`; jeder neue Halt reicht Drücken UND Loslassen an die Station, meldet mit `lost()`, wenn er verschwindet und, falls er gesperrt werden kann, auch das (nur die Knöpfe der Kopfleiste; eine gesperrte Anzeige wird Auskunft und bleibt Halt) und trägt selbst Rolle und Namen. Neue Dateien in die Liste
der Leiste in `CMakeLists.txt` (`QTMUX_STATUSBAR_QML`, `QTMUX_HEADERBAR_QML`); Tests `test_statusbarqml`, `test_headerbarqml` (mit `_wide`).
**Texte von außen** (Sitzungstitel, Pfade, Branch, Nachrichten, Namen aus MCP, Dateinamen eines
Servers) sind überall reiner Text, sonst liest Qt sie als Rich Text (`<img src=…>` lädt eine
Adresse). Regel: Jedes `Text`/`Label`, dessen Text nicht nur aus `qsTr`-Literalen besteht, trägt
`textFormat: Text.PlainText`; ein Name in einem Menü steht in `NameMenuItem` (`label:`), weil das
Standard-Label das nicht kann und „&“ verschluckt. `test_plaintext` liest alle QML-Dateien und wird
bei jeder neuen Stelle rot; Ausnahmen nur dort, mit Grund.
**Einzahl und Mehrzahl:** zwei ganze Sätze (`n === 1 ? qsTr("1 Sitzung …") : qsTr("%1 Sitzungen …").arg(n)`),
kein `qsTr(…, n)` mit `%n`: Deutsch ist die Quellsprache, und beim Finalisieren ihrer `.ts` bleiben die
Pluralformen leer.
**Bewusste Abweichungen von der Anweisung** (Begründungen in der Feature-Referenz): keine
macOS-Menü-Rollen (QtQuick.Controls kennt sie nicht) · Umbenennen/Gruppe wirken aufs
**Window** (QTMUX-83) · Export ist eine **Allowlist**, nicht „alles außer dem Vault" ·
listenartige Prefs-Seiten bleiben strukturell wie sie waren.

## Dateikarte Rollen und Übersicht (QTMUX-168)

| Datei | Rolle |
|---|---|
| `Ui/RoleGlyph.qml` | Rollenzeichen, eine Komponente für alle Stellen (QtQuick.Shapes, Farbe aus `Theme.roleColor`) |
| `dialogs/RoleMembershipDialog.qml` | Dialog „Rolle und Zugehörigkeit“, `openFor(uid, art, knoten, rolle)`; fremder Text nur als PlainText |
| `overview/OverviewView.qml` | Übersicht: Werkzeugleiste, Leinwand, Filter, Einklappen, Zoom, Ziehen (Zustand liegt hier, die Teile fragen über `view`) |
| `overview/TaskList.qml` | „Offene Aufträge“ eines Knotens (Projektkarte und Familienrahmen), aus `TaskBoard::openTasks` |
| `overview/TaskChecks.qml` | Prüfschritte eines Auftrags: Seitenfeld, Dialog „Ausnahme/Auslieferung“, Flyout (ohne Aufklapper) |
| `overview/FamilyFrame.qml` | Familienrahmen mit Meta-Coordinator, „An der Familie“ und den Linien „steuert“ |
| `overview/ProjectCard.qml` | Projektkarte: Prüfkette, Auslieferung, Befunde, Mitglieder, Aufträge; Ziel beim Ziehen |
| `overview/OverviewCard.qml` | Sitzungskarte bzw. Chip; Ziehen, Rechtsklick/Menütaste → Dialog, Enter/Klick → Terminal |
| `overview/WaitingPanel.qml` | Seitenfeld „Wartet auf Sie“, Datenquelle als Eigenschaft `source` (TaskBoard) |
| `overview/ScrollKeeper.qml` | hält fest, was in einer rollbaren Fläche zu sehen ist, während sich darüber etwas ändert; Einträge melden sich mit `keepsPlace: true` |
| `overview/OverviewFocusGuard.qml` | hält die Tastatur bei der offenen Übersicht |
| `sidebar/SidebarNodeHeader.qml`, `sidebar/NodeContextMenu.qml` | Kopf von Familie und Projekt in der Leiste, sein Kontextmenü |
| `overview/DashedFrame.qml`, `overview/Caret.qml` | gestrichelter Rahmen, Auf-/Zuklapp-Pfeil (Shapes, keine Bilddatei) |

Eingebunden in `Main.qml` an EINER Stelle (Block nach `roleDialog`): `actOverview`, `TaskBoard`,
`overviewLoader` über der Terminalfläche. Tests: `tests/tst_roleui.cpp` lädt die echten Dateien
in ein Attrappen-Modul. 🔑 In einem Delegate verdeckt `view: view` die id durch die eigene
Eigenschaft (Bindungsschleife, `TypeError … of null`) — die Wurzel heißt darum `ovRoot`.
🔴 `view` ist `var`, NICHT `OverviewView`: OverviewView bindet die Teile ein, und ein Rückbezug auf
ihren Typ ist ein Zyklus, den Qt 6.10 ablehnt („Cyclic dependency detected“, die App startet nicht);
Qt 6.11 (Homebrew) lässt ihn durch, darum war der lokale Bau grün und die CI rot. Wächter
`test_qmltypecycles` über alle Dateien unter `qml/`. Gegen Qt 6.10.3 bauen und testen (Ort in
`CLAUDE.local.md` bzw. im Auftrag), nicht nur gegen Homebrew-Qt.

## Dialoge mit einem Knopf, der sich nicht zurücknehmen lässt (QTMUX-168)

🔑 `AppDialog` trägt Sperrzeit und Enter, kein Dialog baut sie selbst:
- `shownState` an alles binden, was der Dialog zeigt und wovon seine Knöpfe abhängen; jede Änderung beginnt die
  Sperrzeit neu. Nach einer Ablehnung, die beides gleich lässt, `settle()` rufen. Der Knopf bindet `enabled` an
  `!settling`, und seine Funktion prüft `settling` ebenfalls.
- Eigene Eingaben gehören nicht in `shownState`, sonst wirkt das Enter nach dem Tippen nicht. „Von außen“ erkennt
  man an den Daten, nicht am Weg der Meldung: „Rolle und Zugehörigkeit“ vergleicht das Angebot mit dem zuletzt
  gezeigten (`watchOffer`).
- `buttonArea: buttonRow` setzen: Ändern sich Lage oder Breite eines Knopfs IN der Reihe, beginnt die Sperrzeit.
  Wandert die ganze Reihe mit einem wachsenden Dialog, zählt das nicht (Begründung in `AppDialog.qml`).
- 🔑 Verliert ein gedrückter Knopf den Fokus, bricht Qt den Druck ab, auch wenn der Fokus sofort zurückkommt. Rückt nur
  die Knopfreihe, behält ihn darum ein freier Knopf außerhalb der Reihe. Ändert sich der Inhalt, soll der Druck abbrechen.
- `DialogBody` rollt in Sicht, was den Fokus bekommt, aber keinen Knopf, den die Maus drückt.
- Während der Sperrzeit lässt `AppDialog` ein eigenes Enter nur zu einem freien Knopf oder einer Liste mit Fokusring
  durch; führt Enter gerade nichts Unwiderrufliches aus, `enterIsSafe` setzen.
- Einem Feld, in dem der Mensch tippt, nimmt der Dialog den Fokus nicht.
- Eigene Enter-Regel: `ownEnter`, `onEnterPressed`, `enterWaits`; kein eigenes `Shortcut`. Gehalten zählt Enter einmal.
- Ein Knopf, der kommt und geht, steht dort, wo sonst keiner steht, oder bleibt gesperrt stehen.
- Knopftexte brechen um (`wrapText`), statt gekürzt zu werden: „Zurück…“ stünde sonst neben „Zurück“.
- Tests warten mit `dialogsSettled` (`tests/DialogSettled.h`), sonst klicken sie auf einen gesperrten Knopf.

## Bausteine für Dialoge (QTMUX-187)

| Datei | Wofür |
|---|---|
| `dialogs/ProjectSettingsDialog.qml`, `dialogs/settings/` | „Projekteinstellungen“: Rahmen, Fokus, Speichern im Dialog; je Stelle eine Seite, die ihn als `host` fragt; Stellen, die kein Schritt sind, heißen `@…` (`#…` hielte `test_statuscolors` für eine Farbe) |
| `Ui/WarnSign.qml` | kleines Warnzeichen neben einer Zeile; die Bedeutung steht immer auch im Text |
| `Ui/DialogTextArea.qml` | mehrzeiliges Feld: Enter = neue Zeile, ⌘/Strg+Enter meldet `submitted`, Tab verlässt es, Höchstlänge auch beim Einfügen |
| `Ui/KindSwitch.qml` | wenige kurze Werte mit Rollenzeichen; `Ui/OptionList.qml` dasselbe mit erklärendem Satz |
| `Ui/NoticeBox.qml` | Kasten in Warn- oder Gefahrenfarbe, nur auf `bgMain` (Farbvertrag) |
| `Ui/FirstSetupNote.qml` | Hinweis „Rechte werden durchgesetzt“ in jedem Dialog, der einen Aufbau anlegt; ob er steht, sagt der Kern |
| `Ui/AppComboBox.qml` | `subRole`: zweite Zeile je Eintrag, freiwillig |

🔑 Die Auswahlen sind EINE Station für Tab, darin wählen die Pfeiltasten. Sie und das Feld schreiben ihren Wert
(`currentId`, `value`) nie selbst, sie melden ihn; `SegmentedControl` nimmt keinen Fokus. Test: `test_dialogparts`.

🔑 **Jede Zeile in einem Dialog bricht um oder kürzt** (`Layout.fillWidth` mit `wrapMode` oder `elide`; Knöpfe `wrapText`).
Eine einzige zu breite Zeile schiebt den ganzen Inhalt mit, auch Knöpfe in anderen Zeilen. Rollt er, schneidet
`DialogBody` den Rand ab, und ein Klick dort trifft nichts. Test: `test_overviewmain_dialogs_wide`.

## Zähler als Abhängigkeit (QTMUX-83)

🔑 `(window.xRevision, f())` hält eine Bindung nur wach, solange Qt sie nicht übersetzt. Kann der
QML-Compiler den Ausdruck in C++ übersetzen (alle Typen bekannt, etwa `windows.groups()`), streicht er den
ungenutzten linken Teil, und die Bindung rechnet nie neu; gemessen mit Qt 6.10.3 am Modell von „Session ▸ Gruppe“.
Neue Bindungen darum so schreiben, dass der Zähler in den Wert eingeht:
`window.xRevision >= 0 ? f() : []`. Hochzählen nur mit `window.nextRevision(…)`, in C++ mit
`nextRevision` aus `Revision.h`: Der Zähler läuft um. Ein Attrappen-Modul im Test lädt QML unübersetzt und sieht
den Fehler nicht, `test_overviewmain` (echtes `Main.qml`) sieht ihn.
