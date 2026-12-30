# 7 · Einstellungen

**Datei › Einstellungen …** (⌘, / Strg+,) öffnet ein eigenes Fenster. Sie können daneben weiterarbeiten.

![Einstellungen, Seite Allgemein](../images/settings/general-de.png)

**Alles wirkt sofort.** Einen Knopf zum Speichern gibt es nicht. Zwei Ausnahmen: Port und Bind-Adresse
des MCP-Servers gelten erst nach **Übernehmen**.

## Etwas finden

Tippen Sie oben ins Suchfeld (⌘F / Strg+F). Ein Klick auf einen Treffer springt zur Einstellung.

![Suche in den Einstellungen](../images/settings/search-de.png)

## Die Seiten

| Seite | Inhalt |
|---|---|
| Allgemein | Design, Sprache, Wiederherstellung, Rückfrage beim Beenden und beim Schließen, Quake-Modus, Ruhezustand |
| Updates | Prüfung beim Start, installierte Version, [Proxy](updates.md#proxy) |
| Erscheinungsbild | Farbschemata für helles und dunkles Design |
| Darstellung & Shell | Schrift, Ligaturen, Rendering, Hyperlinks, unter Windows die Standard-Shell |
| Eingabe & Zwischenablage | Kopieren, Einfügen, Mausrad |
| Tastenkürzel | Belegung ansehen und ändern |
| Agenten & MCP | [Wiederherstellung](restore.md), Stillstand, Benachrichtigungen, [MCP-Server](mcp.md) |
| Rollensatz, Rechte der Rollen | [Rollen und Hierarchie](roles.md) |
| Verbindungen | [Profile](connections.md#profile) |
| Secrets-Vault | [Gespeicherte Geheimnisse](connections.md#der-secrets-vault) |
| Erweiterungen | geladene Plugins |

## Design und Sprache

Unter **Allgemein** wählen Sie „Wie System“, „Hell“ oder „Dunkel“. Schneller geht es mit ⌘D / Strg+D
oder mit einem Klick auf das Design rechts in der Statusleiste. Als Sprache stehen Deutsch und Englisch
zur Wahl.

## Farbschemata

![Farbschemata](../images/settings/appearance-de.png)

Es gibt ein Schema für das dunkle und eines für das helle Design. Das aktive färbt das Terminal und die
ganze Oberfläche. **Importieren …** liest Schemata aus iTerm2 (`.itermcolors`), Xresources und Ghostty.

## Schrift

![Darstellung und Shell](../images/settings/terminal-de.png)

Zur Wahl stehen Schriften mit fester Zeichenbreite. **Programmier-Ligaturen** verbinden Zeichen wie `!=`
zu einem Symbol, wenn die Schrift das kann, zum Beispiel Fira Code. Sieht die Darstellung fehlerhaft
aus, schalten Sie **GPU-Glyph-Atlas** aus.

## Tastenkürzel

![Tastenkürzel](../images/settings/shortcuts-de.png)

Klicken Sie auf ein Kürzel und drücken Sie die neue Kombination. Ist sie schon vergeben, sagt QTmux, an
welchen Befehl. Sie können auch bis zu vier Kombinationen nacheinander aufnehmen, etwa ⌘K und dann ⌘S.
**Standard** stellt ein einzelnes Kürzel zurück, **Alle Kürzel zurücksetzen** am Ende der Seite alle.

Auf einem Mac schreibt diese Seite `Ctrl` für die Befehlstaste ⌘ und `Meta` für die Control-Taste ⌃.

## Zurücksetzen

**Zurücksetzen** oben rechts setzt nach Wahl die aktuelle Seite oder alles auf die Vorgaben. Ihre
offenen Fenster und Sessions und der Secrets-Vault bleiben unberührt.

Löscht das Zurücksetzen etwas, das Sie selbst angelegt haben, fragt QTmux vorher und nennt es:
Verbindungsprofile, eingelesene Farbschemata, eigene Tastenkürzel und Ihre Vorlage des Rollensatzes. Vor
„Alle Einstellungen zurücksetzen …“ fragt es immer.

## Export und Import

**Import / Export** schreibt Ihre Einstellungen in eine Datei, zum Beispiel für einen zweiten Rechner.
Vor einem Import zeigt QTmux, was sich ändern würde. Bringt die Datei Verbindungsprofile oder eingelesene
Farbschemata mit, ersetzt sie Ihre; QTmux nennt die, die danach fehlen.

Nicht in der Datei stehen: der Secrets-Vault, das Zugriffs-Token des MCP-Servers, ob er aktiv ist, und Ihre
Fenster.
Fenster, Projekte und Rollen nehmen Sie mit einer [gespeicherten Sicht](restore.md#auf-einen-anderen-rechner-mitnehmen) mit.
Verbindungsprofile sind enthalten, also auch Rechner- und Benutzernamen; bedenken Sie das, bevor Sie die
Datei weitergeben.

---

[Inhalt](README.md) · zurück: [Verbindungen](connections.md) · weiter: [Fernsteuerung (MCP)](mcp.md)
