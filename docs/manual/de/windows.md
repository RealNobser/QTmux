# 2 · Fenster, Panes und Gruppen

## Neue Fenster

**Datei › Neue Session** (⌘T / Strg+T) oder **+ Shell** unten in der Seitenleiste öffnet ein neues
Fenster mit einer Shell. Sie startet im Verzeichnis der Session, in der Sie gerade sind.

Der Pfeil neben **+ Shell** legt fest, was der Knopf anlegt: eine Shell, eine SSH- oder eine serielle
Verbindung. Unter Windows wählen Sie hier auch zwischen PowerShell und Eingabeaufforderung.

![Auswahl des Session-Typs](../images/windows/type-menu-de.png)

> **Nicht verwechseln:** **Datei › Neues Fenster** (⇧⌘N / Strg+Umschalt+N) startet QTmux ein zweites
> Mal, mit eigenen Einstellungen und eigenen Sessions. Ein weiteres Terminal bekommen Sie mit
> „Neue Session“.

## Die Seitenleiste

Jede Kachel steht für ein Fenster und zeigt:

- **den Punkt links:** grün = läuft, blau = braucht Ihre Aufmerksamkeit, rot = Fehler der Verbindung,
  grau = beendet,
- **den Titel,** den das Programm im Terminal setzt, oder den Namen, den Sie vergeben haben,
- **Git-Zweig und Verzeichnis,**
- **die Nummer der Session** und bei geteilten Fenstern die Zahl der Panes.

Ein blauer Rahmen heißt: Hier wartet etwas auf Sie. Fahren Sie mit der Maus über eine Kachel, sehen
Sie den vollen Titel und Pfad.

**Reihenfolge ändern:** Ziehen Sie die Kachel an die gewünschte Stelle. **Breite ändern:** Ziehen Sie
die rechte Kante der Leiste. Ziehen Sie sie sehr schmal, klappt die Leiste ein.

### Eingeklappt

Der Pfeil oben in der Leiste oder **Ansicht › Seitenleiste** (⌘B / Strg+Umschalt+L) klappt sie ein. Es
bleiben Symbole mit Nummer und Zustandspunkt. Fahren Sie über ein Symbol, erscheint eine Karte mit
Titel, Verzeichnis, Zustand und Gruppe.

![Eingeklappte Seitenleiste mit Karte](../images/windows/collapsed-de.png)

### Ohne Maus

Suchen Sie in der Befehlssuche „Seitenleiste mit der Tastatur bedienen“. Dann gilt: ↑/↓ wählt,
Eingabe öffnet, die Menütaste oder Umschalt+F10 zeigt das Kontextmenü, Esc führt zurück ins Terminal.

## Das Menü einer Kachel

Ein Rechtsklick auf eine Kachel öffnet ihr Menü.

![Kontextmenü einer Kachel](../images/windows/tile-menu-de.png)

- **Umbenennen …** gibt dem Fenster einen festen Namen, **Automatischer Name** nimmt ihn zurück. Auch
  mit eigenem Namen bleibt das Zeichen sichtbar, mit dem ein Agent zeigt, ob er arbeitet.
- **Arbeitsverzeichnis öffnen** zeigt den Ordner im Dateimanager, **Pfad kopieren** legt ihn in die
  Zwischenablage.
- **Wartende Nachrichten …** und **Eingabe freigeben** gehören zur [Warteschlange](agents.md).
- **Fenster schließen** beendet alle Sessions darin; vorher [fragt QTmux nach](#schließen).

![Fenster umbenennen](../images/windows/rename-de.png)

## Gruppen

Gruppen ordnen zusammengehörige Fenster. Wählen Sie im Menü der Kachel **Neue Gruppe …** oder eine
vorhandene Gruppe. Ein Klick auf den Gruppenkopf klappt die Gruppe ein oder aus. Ein Rechtsklick
darauf verschiebt sie nach oben oder unten, benennt sie um oder löst sie auf; die Fenster bleiben
dabei erhalten.

## Panes: ein Fenster teilen

| Was | Menü | macOS | Windows, Linux |
|---|---|---|---|
| Nebeneinander teilen | Ansicht › Teilen | ⇧⌘E | Strg+Umschalt+E |
| Untereinander teilen | Ansicht › Teilen | ⇧⌘O | Strg+Umschalt+O |
| Nächstes, vorheriges Pane | Ansicht | ⇧⌘→, ⇧⌘← | Strg+Umschalt+→, ← |
| Pane zoomen, Zoom aufheben | Ansicht | ⇧⌘Z | Strg+Umschalt+Z |
| Pane schließen | Ansicht | ⇧⌘W | Strg+Umschalt+W |

Sie können beliebig oft weiterteilen. Die Trennlinie zwischen zwei Panes lässt sich ziehen. Um zwei
Panes zu tauschen, fassen Sie eines an den sechs Punkten links im Kopf und lassen es über dem anderen
los.

**Pane zoomen** zeigt ein Pane vorübergehend allein; die übrigen laufen weiter.

**Session › Session schließen** (⌘W / Strg+W) schließt das aktive Pane, beim letzten Pane das ganze
Fenster. Schließen Sie das letzte Fenster, beendet sich QTmux.

## Schließen

Bevor ein Fenster, ein Pane oder eine Session schließt, fragt QTmux nach und nennt jede Session, die
dabei endet: den Agenten oder das Programm darin, die Rolle und einen offenen Auftrag.

![Rückfrage vor dem Schließen](../images/windows/close-ask-de.png)

Die Eingabetaste und Esc brechen ab. Ändert sich etwas, während die Rückfrage offen ist, zeigt sie den
neuen Stand und bittet Sie, die Liste noch einmal zu prüfen.

Wie oft QTmux fragt, wählen Sie unter **Einstellungen › Allgemein › Vor dem Schließen nachfragen**:

- **Immer** ist die Vorgabe.
- **Nur wenn etwas läuft** fragt bei einem Agenten, einem laufenden Programm, einer offenen Verbindung und
  einem offenen Auftrag, und wenn QTmux es nicht feststellen kann. Unter Windows ist das immer so. Ein im
  Hintergrund gestartetes Programm (`befehl &`) zählt nicht als laufend, ebenso wenig ein mit Strg+Z
  angehaltenes und, ohne [Shell-Integration](terminal.md#shell-integration), eine Schleife in der Shell selbst.
- **Nie** schließt sofort.

Ist das Programm schon beendet oder schließt ein Agent über MCP eine Session, fragt QTmux nicht.

Wollen Sie eine Zusammenstellung von Fenstern später noch einmal brauchen, speichern Sie sie vorher als
[Sicht](restore.md#eine-sicht-speichern-und-wiederherstellen).

## Zwischen Fenstern wechseln

- Klick auf die Kachel,
- ⌘1 … ⌘9 / Strg+1 … Strg+9 für die ersten neun Fenster in der Seitenleiste,
- ⌃Tab und ⌃⇧Tab / Strg+Tab und Strg+Umschalt+Tab für das nächste und das vorige.

## Die Befehlspalette

⌘K / Strg+K setzt den Cursor in die Befehlssuche oben. Tippen Sie einen Teil des Namens, wählen Sie
mit ↑/↓ und bestätigen Sie mit der Eingabetaste.

![Die Befehlspalette](../images/windows/palette-de.png)

Hier finden Sie alles aus den Menüs, dazu die Einstellungen einzeln, Ihre
[Verbindungsprofile](connections.md), jedes offene Fenster („Wechseln zu: …“) und die Befehle, die ein
Projekt für seine Agenten mitbringt, etwa aus `.claude/commands`. Tippen Sie dafür `/`.

## Schriftgröße

⌘+, ⌘− und ⌘0 / Strg+Plus, Strg+Minus und Strg+0 vergrößern, verkleinern und setzen zurück, ebenso
⌘ / Strg mit dem Mausrad. Die Größe gilt für alle Terminals.

## Quake-Modus (nur macOS)

Unter **Einstellungen › Allgemein** einschaltbar: Dann holt die Control-Taste zusammen mit der Taste
links neben der 1 (⌃^ auf deutschen Tastaturen) QTmux aus jedem Programm nach vorn und blendet es wieder
aus. Bei US-Belegung ist es ⌃`. Trägt bei Ihrer Belegung eine andere Taste das Zeichen ` oder ^, gilt
diese. Welche Kombination es ist, steht beim Schalter; dort steht auch, wenn macOS sie nicht annimmt.

Verwendet ein anderes Programm dieselbe Kombination, reagieren in der Regel beide.

Wechseln Sie die Tastaturbelegung, zieht QTmux sofort nach. Schließen Sie eine andere Tastatur an, zieht
es nach, sobald Sie sie benutzt und danach zu QTmux gewechselt haben.

## Alle Tastenkürzel

| Befehl | macOS | Windows, Linux |
|---|---|---|
| Neue Session | ⌘T | Strg+T |
| Session schließen | ⌘W | Strg+W |
| Neues Fenster (zweites QTmux) | ⇧⌘N | Strg+Umschalt+N |
| Neue SSH-Verbindung | ⇧⌘S | Strg+Umschalt+S |
| Neue serielle Verbindung | ⇧⌘R | Strg+Umschalt+R |
| Verbindungen verwalten | ⇧⌘M | Strg+Umschalt+M |
| Befehlspalette | ⌘K | Strg+K |
| Im Terminal suchen | ⌘F | Strg+Umschalt+F |
| Bildschirm leeren | ⇧⌘K | Strg+Umschalt+K |
| Terminal-Eingabe zurücksetzen | ⇧⌘I | Strg+Umschalt+I |
| Eingabe an alle Sessions | ⇧⌘B | Strg+Umschalt+B |
| Seitenleiste | ⌘B | Strg+Umschalt+L |
| Übersicht (Rollen) | ⇧⌘H | Strg+Umschalt+H |
| Zuletzt gezeigte Sitzung | ⇧⌘J | Strg+Umschalt+J |
| Helles oder dunkles Design | ⌘D | Strg+D |
| MCP-Server starten oder stoppen | ⇧⌘A | Strg+Umschalt+A |
| Einstellungen | ⌘, | Strg+, |
| Beenden | ⌘Q | Strg+Q |

Die meisten Kürzel ändern Sie unter [Einstellungen › Tastenkürzel](settings.md#tastenkürzel). Fest
sind Kopieren, Einfügen, Schrift größer und kleiner sowie der Sprung zu Fenster 1 bis 9.

---

[Inhalt](README.md) · zurück: [Einstieg](getting-started.md) · weiter: [Das Terminal](terminal.md)
