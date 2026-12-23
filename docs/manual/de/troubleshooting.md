# 11 · Wenn etwas nicht geht

## Installation und Start

**macOS sagt, QTmux könne nicht überprüft werden.** Das kommt nach einem Download im Browser. Der Weg
steht unter [Einstieg](getting-started.md#macos).

**Windows zeigt eine blaue SmartScreen-Warnung.** Wählen Sie „Weitere Informationen › Trotzdem
ausführen“.

**macOS fragt nach Zugriff auf Schreibtisch, Dokumente oder Downloads.** Die Frage gilt dem Programm, das
Sie im Terminal gestartet haben; macOS nennt dabei QTmux. Bis Sie antworten, steht das Programm still.
Ab Version 1.9.7 sollten Ihre Antworten ein Update überdauern.

**Ein Agent hängt, ohne etwas zu tun.** Suchen Sie nach einem Dialog des Systems, der hinter einem
Fenster liegt. QTmux weist nach einigen Minuten selbst darauf hin; siehe
[Stillstand](agents.md#stillstand).

## Terminal

**Kopieren tut nichts.** Das Programm im Terminal steuert die Maus. Halten Sie beim Markieren die
Umschalttaste gedrückt.

**Beim Bewegen der Maus erscheinen seltsame Zeichen.** Ein Programm ist abgestürzt und hat die Maus nicht
freigegeben: **Ansicht › Terminal-Eingabe zurücksetzen**.

**Ein Link lässt sich nicht öffnen.** Der Hinweis unten im Pane nennt den Grund; die Fälle stehen unter
[Links und Dateien](terminal.md#links-und-dateien).

**Das Mausrad blättert nicht.** Ein Vollbildprogramm zeichnet seinen Verlauf selbst. Versuchen Sie
**Einstellungen › Eingabe & Zwischenablage › Mausrad in Vollbild-Anwendungen › Immer**.

**Zeichen fehlen oder sind verschoben.** Schalten Sie **Einstellungen › Darstellung & Shell ›
GPU-Glyph-Atlas** aus.

**In PowerShell zeigt die Kachel das falsche Verzeichnis.** PowerShell teilt dem System nicht mit, wohin
Sie wechseln. Richten Sie die [Shell-Integration](terminal.md#shell-integration) ein.

**Unter Windows steht der Text von Claude Code nach einer Größenänderung doppelt da.** Das verursacht die
klassische Darstellung von Claude Code. Geben Sie dort `/tui fullscreen` ein.

## Agenten

**Nach dem Neustart starten keine Agenten.** Schalten Sie **Einstellungen › Agenten & MCP › Agenten beim
Start wiederherstellen** ein. QTmux startet nur Agenten, die es [erkannt](agents.md#einen-agenten-starten)
hat.

**Ein Agent kam mit einem neuen Gespräch zurück.** Klicken Sie in der Statusleiste auf „nicht exakt“; die
Liste nennt den Grund. Meist fehlt der [Hook](restore.md#der-hook-für-claude-code).

**Eine Nachricht kommt nicht an.** In der Eingabezeile der Session steht noch etwas von Ihnen. Schicken
Sie es ab, verwerfen Sie es mit ⌃C / Strg+C, oder wählen Sie im Menü der Kachel „Eingabe freigeben“.

**Der steuernde Agent erreicht QTmux nicht.** Steht in der Statusleiste „MCP aus“, starten Sie den Server
mit einem Klick darauf. Läuft ein zweites QTmux, hat es einen anderen Port; er steht in dessen
Statusleiste.

**Antwort 401 vom MCP-Server.** Der Server ist im Netz erreichbar und verlangt das
[Zugriffs-Token](mcp.md#aus-dem-netz-erreichbar-machen).

## Fenster

**Alle Fenster sind weg.** Steht **Einstellungen › Allgemein › Sessions beim Start wiederherstellen** auf
„Gar nicht“, ist Ihr letzter Stand noch gespeichert. Stellen Sie auf „Alles“ und starten Sie neu.

**Nach „Neues Fenster“ fehlen meine Sessions und Einstellungen.** Der Befehl startet ein zweites,
unabhängiges QTmux. Ihre Sessions sind im ersten. Ein weiteres Terminal öffnet **Neue Session**.

**Die Seitenleiste ist verschwunden oder ganz schmal.** ⌘B / Strg+Umschalt+L klappt sie wieder aus.

## Einen Fehler melden

Melden Sie Fehler bei [GitHub](https://github.com/RealNobser/QTmux/issues). Nennen Sie Ihr System und die
vollständige Version aus dem Fenstertitel, zum Beispiel `1.12.0+453b820`. Prüfen Sie Bilder vorher auf
Namen, Pfade und Zugangsdaten.

---

[Inhalt](README.md) · zurück: [Rollen und Hierarchie](roles.md)
