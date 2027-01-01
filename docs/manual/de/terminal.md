# 3 · Das Terminal

## Auswählen und kopieren

Ziehen Sie mit gedrückter Maustaste über den Text. Lange Zeilen, die nur am Rand umbrochen sind,
kopiert QTmux als eine Zeile.

| | macOS | Windows, Linux |
|---|---|---|
| Kopieren | ⌘C | Strg+Umschalt+C, oder Strg+C, solange etwas ausgewählt ist |
| Einfügen | ⌘V | Strg+V oder Strg+Umschalt+V |
| Alles auswählen | ⌘A | Bearbeiten › Alles auswählen |

Ohne Auswahl bricht Strg+C unter Windows und Linux wie gewohnt das laufende Programm ab, auf dem Mac
tut das ⌃C.

**Wenn ein Programm die Maus übernimmt.** Vollbildprogramme, auch manche Agenten, werten Mausklicks
selbst aus. QTmux blendet dann „Die Anwendung steuert die Maus · Shift halten zum Markieren“ ein:
Halten Sie die Umschalttaste gedrückt, während Sie ziehen.

Unter **Einstellungen › Eingabe & Zwischenablage** können Sie einschalten, dass eine Auswahl sofort
kopiert wird und dass ein Rechtsklick einfügt.

### Mehrere Zeilen einfügen

In einer Shell wirken mehrere Zeilen wie mehrere abgeschickte Befehle. QTmux fragt deshalb vorher. Ist
[Eingabe an alle Sessions](agents.md#eingabe-an-alle-sessions) eingeschaltet, nennt die Frage auch, an
wie viele Terminals der Text geht.

![Rückfrage vor mehrzeiligem Einfügen](../images/terminal/paste-de.png)

### Programme und die Zwischenablage

Programme im Terminal dürfen Text in Ihre Zwischenablage legen, auch über SSH. Lesen dürfen sie sie
nie. Das Schreiben schalten Sie mit „Programme dürfen die Zwischenablage füllen“ ab.

## Das Kontextmenü

Ein Rechtsklick bietet Kopieren, Einfügen, Teilen und Schließen an. Liegt unter der Maus ein Link,
kommen **Link kopieren** und bei Dateien **Im Finder zeigen**, **Im Explorer anzeigen** oder **Im
Dateimanager anzeigen** dazu.

![Kontextmenü über einem Datei-Link](../images/terminal/context-menu-de.png)

## Links und Dateien

QTmux erkennt Web- und Mailadressen und Pfade zu Dateien, die es auf Ihrem Rechner gibt. Fahren Sie
darüber, wird der Link unterstrichen, und unten im Pane steht, wohin er führt.

![Hinweis auf einen Link](../images/terminal/link-de.png)

| | macOS | Windows, Linux |
|---|---|---|
| Öffnen | ⌘-Klick | Strg-Klick |
| Im Dateimanager zeigen (nur Dateien) | ⌘⌥-Klick | Strg+Umschalt-Klick |

Jeder Klick sagt, was geschah, zum Beispiel „Wird geöffnet“ oder „Kein Link an dieser Stelle“. Manche
Ziele öffnet QTmux mit Absicht nicht:

- **Abgeschnittene Adressen.** Hat ein Programm eine Adresse selbst über mehrere Zeilen verteilt, ist
  ihr Ende nicht sicher zu erkennen. Abhilfe für Programme wie Claude Code: Schalten Sie
  **Einstellungen › Darstellung & Shell › Programmen melden, dass QTmux Hyperlinks versteht** ein. Das
  gilt für neue Sessions; manche Programme schreiben die Link-Auszeichnung dann auch in Dateien.
- **Netzwerkpfade** wie `\\server\freigabe`. Schon das Nachsehen würde eine Verbindung zu diesem
  Rechner aufbauen.
- **Dateien hinter einem anderen Linktext.** Zeigt ein Programm einen Text und nennt dahinter eine Datei,
  die der Text nicht nennt, öffnet QTmux sie nicht. Der Hinweis unten nennt die Datei; Sie können sie im
  Dateimanager zeigen oder den Link kopieren. Steht der Pfad selbst da, öffnet er wie jeder andere.

### Sitzungsnummern

Steht im Text die Nummer einer offenen Sitzung, zum Beispiel „#19“, führt ein ⌘-Klick (macOS) oder Strg-Klick
(Windows, Linux) dorthin. Es wechselt nur die Ansicht; an keine Sitzung wird etwas gesendet. Der Hinweis unten nennt
vorher Name, Projekt, Rolle und Stand der Sitzung.

**Zurück** zur zuletzt gezeigten Sitzung kommen Sie mit ⌘⇧J (macOS) oder Strg+Umschalt+J, über das Menü **Session** oder die
Befehlspalette. Nochmals gedrückt, geht es wieder hin. Das Kürzel ändern Sie unter **Einstellungen › Tastenkürzel**.

- **Andere Nummern** sind keine Links, etwa „PR #12“, „Issue #12“, „QTMUX-219“ oder Farbwerte wie „#112233“.
- **Jeder Start von QTmux zählt neu.** Im wiederhergestellten Verlauf sind Nummern darum keine Links. Älteren Text, den ein
  Programm selbst noch einmal ausgibt, erkennt QTmux nicht, etwa eine fortgesetzte Unterhaltung. Der Hinweis nennt deshalb,
  seit wann die Nummer gilt.

### Rückfrage vor ausführbaren Dateien

Was im Terminal steht, kann von überall stammen. Würde ein Klick ein Programm starten, fragt QTmux
deshalb zuerst und zeigt den vollen Pfad. Die Eingabetaste bricht ab.

![Rückfrage vor einer ausführbaren Datei](../images/terminal/open-executable-de.png)

Welche Dateien das sind, hängt vom System ab: unter Windows vor allem die Endung (`.exe`, `.bat`,
`.lnk` und viele weitere), unter macOS und Linux das Ausführungsrecht und bestimmte Endungen. Die
Liste kann nicht vollständig sein. Öffnen Sie nur, was Sie kennen.

## Im Verlauf blättern und suchen

QTmux merkt sich je Session bis zu 10 000 Zeilen. Blättern Sie mit dem Mausrad oder mit Umschalt+Bild↑
und Umschalt+Bild↓; Umschalt+Pos1 und Umschalt+Ende springen an den Anfang und ans Ende.

**Bearbeiten › Im Terminal suchen …** (⌘F / Strg+Umschalt+F) öffnet das Suchfeld im aktiven Pane.
Eingabe springt zum nächsten Treffer, Umschalt+Eingabe zum vorigen, Esc schließt.

![Suche im Verlauf](../images/terminal/search-de.png)

Vollbildprogramme zeichnen ihren Verlauf selbst; dort hat QTmux nichts zu blättern. Bei Bedarf hilft
**Einstellungen › Eingabe & Zwischenablage › Mausrad in Vollbild-Anwendungen**.

**Ansicht › Bildschirm leeren** (⇧⌘K / Strg+Umschalt+K) räumt die Anzeige auf. Der Verlauf bleibt
erhalten.

## Ein Terminal, das sich seltsam verhält

Stürzt ein Vollbildprogramm ab, schreiben Mausbewegungen danach manchmal Zeichen wie `35;63;49M` ins
Terminal. **Ansicht › Terminal-Eingabe zurücksetzen** (⇧⌘I / Strg+Umschalt+I) behebt das.

## Shell-Integration

Ohne Zutun weiß QTmux nicht, wann ein Befehl in Ihrer Shell anfängt und endet. Mit der
Shell-Integration meldet die Shell das selbst. Sie bekommen dafür

- eine Markierung, wenn in einem anderen Fenster ein Befehl fertig wird,
- den richtigen Zustand der Session: untätig, arbeitet oder Fehler,
- das richtige Verzeichnis auf der Kachel, auch in PowerShell und über SSH.

**Einrichten:**

1. Lassen Sie QTmux die Skripte schreiben. Das Programm nennt danach den Ordner.

   ```sh
   # macOS
   /Applications/QTmux.app/Contents/MacOS/qtmux --install-shell-integration
   # Linux
   ./QTmux-<Version>-x86_64.AppImage --install-shell-integration
   ```

   Unter Windows rufen Sie `qtmux.exe --install-shell-integration` aus dem Programmordner auf. Die
   Ausgabe erscheint dort einen Moment später, der Prompt ist sofort zurück.

2. Laden Sie die passende Datei in Ihrer Shell:

   | Shell | Datei | Eintragen in |
   |---|---|---|
   | zsh | `qtmux.zsh` | `~/.zshrc` |
   | bash | `qtmux.bash` | `~/.bashrc` |
   | PowerShell | `qtmux.ps1` | `$PROFILE` |

   ```sh
   # Beispiel für zsh unter macOS
   source "$HOME/Library/Application Support/QTmux/shell-integration/qtmux.zsh"
   ```

   Der Ordner ist unter Linux `~/.local/share/QTmux/shell-integration`, unter Windows
   `%LOCALAPPDATA%\QTmux\shell-integration`.

3. Öffnen Sie eine neue Session.

Für die Eingabeaufforderung (`cmd`) gibt es keine solche Datei. Wiederholen Sie Schritt 1 nach einem
Update, damit die Skripte zur Version passen.

Mit `qtmux-notify "Text"` schicken Sie sich aus einem Skript eine Meldung: Die Kachel wird markiert,
wenn Sie gerade woanders sind.

---

[Inhalt](README.md) · zurück: [Fenster, Panes und Gruppen](windows.md) · weiter: [Agenten](agents.md)
