# 5 · Wiederherstellung nach einem Neustart

## Was zurückkommt

Beenden Sie QTmux und starten es neu, sind wieder da:

- alle Fenster, Panes, Gruppen und Namen,
- das Verzeichnis jedes Panes,
- der farbige Verlauf jedes Terminals,
- auf Wunsch die Agenten, jeder mit seinem Gespräch.

**Die Programme selbst laufen nicht weiter.** Beim Beenden endet jeder Prozess. Unter dem alten Verlauf
beginnt eine neue Shell, und eine graue Zeile „── QTmux: Sitzung wiederhergestellt …“ zeigt, wo das
Alte aufhört.

Wie viel zurückkommt, wählen Sie unter **Einstellungen › Allgemein › Sessions beim Start
wiederherstellen**:

| Wahl | Wirkung |
|---|---|
| Alles | Fenster, Panes, Verzeichnisse und Verlauf (Vorgabe) |
| Ohne Verlauf | wie oben, aber leere Terminals; der gespeicherte Verlauf bleibt liegen |
| Gar nicht | eine leere Session; Ihr letzter Stand bleibt gespeichert und kommt wieder, sobald Sie umstellen |

QTmux speichert laufend. Auch nach einem Absturz oder Stromausfall sind Fenster und Agenten auf einem
Stand, der höchstens etwa eine halbe Minute alt ist. Den Verlauf der Terminals sichert QTmux dagegen
nur beim Beenden; er kann danach älter sein. QTmux sagt das beim nächsten Start.

Kann QTmux einen gespeicherten Verlauf nicht lesen, etwa weil ein anderes Programm die Datei gesperrt hält, startet das
Terminal leer, und QTmux sagt es Ihnen. Der alte Verlauf bleibt erhalten und kommt beim nächsten Start zurück. Dafür
speichert QTmux nicht, was bis dahin in diesem Terminal stand.

Dasselbe gilt nach einem Start „Ohne Verlauf“: Was ein Terminal in dieser Zeit zeigt, speichert QTmux nicht, wenn für
dieses Terminal schon ein Verlauf gespeichert ist. Der gespeicherte bleibt, wie er war, und kommt zurück, wenn Sie mit
„Alles“ starten. In Terminals ohne gespeicherten Verlauf, etwa neu geöffneten, wird er beim Beenden gespeichert. Schließen
Sie ein Terminal, entfernt QTmux auch dessen gespeicherten Verlauf.

## Agenten zurückholen

Schalten Sie **Einstellungen › Agenten & MCP › Agenten beim Start wiederherstellen** ein. Vorgabe ist
aus, weil sonst ungefragt Programme starten würden. QTmux startet nur Agenten, die es kennt, nie andere
Befehle.

Darunter legen Sie mit **Unterhaltung fortsetzen** fest, mit welchem Gespräch ein Agent zurückkommt:

| Wahl | Wirkung |
|---|---|
| Gemeldete Sitzung | Genau das Gespräch dieses Panes, auch wenn mehrere Agenten im selben Ordner arbeiten (Vorgabe) |
| Jüngste im Verzeichnis | Das jüngste Gespräch des Ordners. Richtig, solange dort nur ein Agent arbeitet; sonst bekommen alle dasselbe |
| Auswahl beim Start | Der Agent zeigt seine eigene Liste, Sie wählen. Bieten derzeit Claude Code und Codex an |
| Gar nicht | Jeder Agent beginnt ein neues Gespräch |

Kann ein Agent die gewählte Art nicht, startet er mit einem neuen Gespräch.

## Exakt wiederherstellbar?

Ob ein Agent mit genau seinem Gespräch zurückkäme, steht schon vorher auf der Karte an der
[eingeklappten Seitenleiste](windows.md#eingeklappt): **Exakt wiederherstellbar** oder **Nicht exakt
wiederherstellbar** mit dem Grund.

![Die Karte nennt, ob ein Agent exakt wiederherstellbar ist](../images/restore/exact-de.png)

Dafür muss QTmux die Kennung des Gesprächs kennen. Bei Claude Code gibt es zwei Wege: Holt QTmux den
Agenten nach einem Neustart zurück, vergibt es selbst eine. Startet der Agent von Hand oder beginnen
Sie mit `/clear` ein neues Gespräch, meldet sie der Hook.

### Der Hook für Claude Code

Unter macOS und Linux meldet ein mitgeliefertes Skript die Kennung bei jedem Beginn eines Gesprächs.

1. Schreiben Sie die Hilfsskripte in einen Ordner ohne Leerzeichen im Namen, falls noch nicht
   geschehen:

   ```sh
   /Applications/QTmux.app/Contents/MacOS/qtmux --install-shell-integration ~/.qtmux
   ```

   Unter Linux steht vorn der Pfad zu Ihrem AppImage.

2. Tragen Sie in `~/.claude/settings.json` ein (vorhandene Einträge dort ergänzen, nicht ersetzen):

   ```json
   {
     "hooks": {
       "SessionStart": [
         { "hooks": [
           { "type": "command", "command": "~/.qtmux/qtmux-agent-session.sh" },
           { "type": "command", "command": "~/.qtmux/qtmux-inbox.sh" }
         ] }
       ]
     }
   }
   ```

   Die zweite Zeile ist freiwillig. Sie sorgt dafür, dass
   [Nachrichten](agents.md#ihre-eingabe-hat-vorrang) Ihre Eingabezeile nicht berühren.

   Lesen andere Agenten über MCP, mit welchem Modell dieser arbeitet, tragen Sie dasselbe Skript auch unter
   `PostModelSwitch` ein. Sonst kennt QTmux nur das Modell vom Beginn des Gesprächs. Stammt das Skript aus einer
   früheren Fassung von QTmux, wiederholen Sie vorher Schritt 1: Das alte Skript meldet keinen Wechsel.

3. Starten Sie den Agenten neu. Auf der Karte steht nun „Exakt wiederherstellbar“.

Der Hook braucht den laufenden [MCP-Server](mcp.md) von QTmux; der ist in der Vorgabe an.

**Andere Agenten** melden ihre Kennung selbst über das Werkzeug `set_agent_session`; siehe
[MCP-Referenz](../../MCP.md).

## Der Bericht nach dem Start

Kommt ein Agent anders zurück, als vorher angezeigt war, sagt es eine Zeile über dem Terminal. **Welche?**
öffnet die Liste mit dem Grund. Ein Klick auf einen Eintrag springt zum Terminal.

![Der Wiederherstellungsbericht](../images/restore/report-de.png)

Die Zeile verschwindet mit × oder kurz nachdem Sie weiterarbeiten. „1 nicht exakt“ in der Statusleiste
bleibt, solange der Agent läuft; ein Klick darauf zeigt die Liste wieder. Über die Tastatur: „Wiederherstellungsbericht
zeigen“ in der Befehlspalette.

Findet ein Agent sein altes Gespräch nicht mehr, startet QTmux ihn einmal neu, statt eine leere Shell
zu hinterlassen.

## Umstieg von einer Version vor 1.12.0

Ältere Versionen kennen die Kennungen Ihrer Gespräche nicht. Melden Sie sie **einmal vor dem Update**
nach, sonst beginnen Agenten, die sich einen Ordner teilen, ein neues Gespräch. Verloren geht nichts.
Den Weg beschreibt [Umstieg auf die exakte Wiederherstellung](../../umstieg-exakte-wiederherstellung.md).

---

[Inhalt](README.md) · zurück: [Agenten](agents.md) · weiter: [Verbindungen](connections.md)
