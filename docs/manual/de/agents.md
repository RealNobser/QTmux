# 4 · Agenten

## Einen Agenten starten

Öffnen Sie eine Session, wechseln Sie in Ihr Projekt und starten Sie den Agenten wie gewohnt:

```sh
cd ~/projects/weather-app
claude
```

QTmux erkennt ihn am Befehl. Bekannt sind unter anderem Claude Code, Codex, Gemini CLI, Aider, Cursor,
OpenCode, Copilot CLI und Qwen Code. Programme, die QTmux nicht kennt, laufen genauso; ihnen fehlen nur
die Extras in diesem und im nächsten Kapitel.

> Der Befehl muss allein am Prompt stehen. `cd projekt && claude` in einer Zeile erkennt QTmux nicht.

## Was QTmux Ihnen zeigt

Jede Session hat einen Zustand. Die Statusleiste zählt unten links mit, zum Beispiel
„5 Sessions · 1 wartet“; den Zustand einer einzelnen Session nennt die Karte an der
[eingeklappten Seitenleiste](windows.md#eingeklappt).

| Zustand | Bedeutung |
|---|---|
| untätig | wartet am Prompt |
| arbeitet | ein Befehl oder der Agent läuft |
| wartet auf Eingabe | der Agent hat gemeldet, dass er eine Antwort braucht |
| Fehler | der letzte Befehl endete mit einem Fehler, oder der Agent hat einen gemeldet |
| steht still | siehe unten |

QTmux liest diese Zustände nicht vom Bildschirm ab. Es kommt an, was die
[Shell-Integration](terminal.md#shell-integration) oder der Agent selbst meldet.

### Wenn jemand Sie braucht

Klingelt ein Programm, schickt es eine Meldung oder stellt ein Agent eine Frage, bekommt die Kachel
einen **blauen Rahmen und einen blauen Punkt**. In einem geteilten Fenster ist auch das betroffene Pane
umrahmt. Ist QTmux im Hintergrund, meldet sich sein Symbol im Dock oder in der Taskleiste. Die
Markierung verschwindet, sobald Sie das Terminal öffnen.

### Damit Claude Code sich meldet

Ein Hook sagt QTmux, wann der Agent fertig ist und wann er eine Frage hat (macOS und Linux; für Windows
liegt `qtmux-emit.ps1` bei):

1. Schreiben Sie die Hilfsskripte in einen Ordner ohne Leerzeichen im Namen:

   ```sh
   /Applications/QTmux.app/Contents/MacOS/qtmux --install-shell-integration ~/.qtmux
   ```

2. Tragen Sie in `~/.claude/settings.json` ein (vorhandene Einträge dort ergänzen, nicht ersetzen):

   ```json
   {
     "hooks": {
       "Stop": [
         { "hooks": [ { "type": "command", "command": "~/.qtmux/qtmux-emit.sh done \"Fertig\"" } ] }
       ],
       "Notification": [
         { "hooks": [ { "type": "command", "command": "~/.qtmux/qtmux-emit.sh question \"Rückfrage\"" } ] }
       ]
     }
   }
   ```

„Fertig“ geht an andere Agenten, die darauf warten, und markiert keine Kachel. „Frage“ und „Fehler“
markieren sie.

### Stillstand

Zeigt ein Agent „arbeitet“, während sich sein Bildschirm minutenlang nicht ändert, stimmt etwas nicht.
Oft wartet ein verdeckter Dialog des Betriebssystems auf eine Antwort. QTmux markiert die Session dann
und schreibt „Agent steht seit 5 min still — evtl. verdeckter Systemdialog?“. Bewegt sich der
Bildschirm wieder, verschwindet der Hinweis von selbst.

Die Wartezeit stellen Sie unter **Einstellungen › Agenten & MCP › Stillstand melden** ein; die Vorgabe
sind 5 Minuten. Erkannt wird das derzeit nur bei Claude Code.

![Einstellungen für Agenten](../images/agents/settings-de.png)

## Die Warteschlange

Sie wollen einem Agenten schon die nächste Aufgabe geben, während er noch arbeitet? Suchen Sie in der
Befehlspalette „In die Warteschlange einreihen …“. QTmux schickt den Text ab, sobald die Session frei
ist. Ein Zähler auf der Kachel zeigt, wie viel wartet.

![Text in die Warteschlange einreihen](../images/agents/queue-de.png)

Ob eine Session frei ist, weiß QTmux sicher nur, wenn sie ihren Zustand meldet. Sonst gilt eine kurze
Pause in der Ausgabe als frei. Ein stiller, langer Befehl in einer Shell ohne Shell-Integration kann
deshalb zu früh weiteren Text bekommen.

## Ihre Eingabe hat Vorrang

Andere Agenten können einer Session Nachrichten schicken. Haben Sie dort etwas getippt und noch nicht
abgeschickt, wartet die Nachricht. Sie wird nie an Ihren halben Satz gehängt. Auf der Kachel steht
dann, von wem sie kommt:

![Eine Nachricht wartet, während Sie tippen](../images/agents/message-waiting-de.png)

- Schicken Sie Ihren Text mit der Eingabetaste ab oder verwerfen Sie ihn mit ⌃C / Strg+C. Danach kommt
  die Nachricht an.
- Ein Klick auf ⏱ zeigt den Text. Dort können Sie Nachrichten auch entfernen.

![Wartende Nachrichten](../images/agents/waiting-messages-de.png)

Hält QTmux Ihre Eingabezeile für belegt, obwohl sie leer ist, etwa nach einer einzelnen Taste in einem
Auswahldialog, wählen Sie **Eingabe freigeben (Zeile ist leer)** im Menü der Kachel.

Claude Code kann Nachrichten auch ganz ohne die Eingabezeile annehmen. Dafür liegt der Hook
`qtmux-inbox.sh` bei (macOS und Linux); er wird wie der
[Hook zur Wiederherstellung](restore.md#der-hook-für-claude-code) eingetragen.

## Eingabe an alle Sessions

**Session › Eingabe an alle Sessions** (⇧⌘B / Strg+Umschalt+B) schickt, was Sie tippen, an **alle**
Sessions in allen Fenstern. Ein blauer Balken erinnert daran, solange das an ist.

![Broadcast ist eingeschaltet](../images/agents/broadcast-de.png)

Nach einem Neustart ist der Modus immer aus.

## Agenten untereinander

Agenten können sich gegenseitig benachrichtigen: „fertig“, „Frage“, „Fehler“. Meist abonnieren sie das
selbst. Unter **Einstellungen › Agenten & MCP › Benachrichtigungen** sehen Sie, wer auf wen hört, und
können es ändern. Eine Zeile steht für den Empfänger, eine Spalte für die Quelle.

Wie ein Agent QTmux bedient, steht unter [Fernsteuerung](mcp.md). Wie aus einzelnen Agenten ein Team
mit Rollen wird, steht unter [Rollen und Hierarchie](roles.md).

## Den Rechner wach halten

**Einstellungen › Allgemein › Ruhezustand verhindern, solange Agenten arbeiten** hält den Rechner wach,
solange mindestens eine Session „arbeitet“ meldet. Der Bildschirm darf trotzdem ausgehen. Vorgabe ist
aus; unter Linux gibt es die Funktion noch nicht.

---

[Inhalt](README.md) · zurück: [Das Terminal](terminal.md) · weiter: [Wiederherstellung](restore.md)
