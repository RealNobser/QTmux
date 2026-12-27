# 5 · Wiederherstellung

[Nach einem Neustart](#was-zurückkommt) · [Eine Sicht speichern und wiederherstellen](#eine-sicht-speichern-und-wiederherstellen) ·
[Auf einen anderen Rechner mitnehmen](#auf-einen-anderen-rechner-mitnehmen)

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

## Eine Sicht speichern und wiederherstellen

Eine **Sicht** hält unter einem Namen fest, was gerade offen ist: Fenster und Teilungen, Gruppen, Verzeichnisse, Agenten,
Projekte und Rollen, dazu Aussehen und Bedienung. Das hat mit dem Neustart nichts zu tun: QTmux speichert eine Sicht nur,
wenn Sie es sagen, und stellt sie nur wieder her, wenn Sie es sagen.

### Speichern

**Ansicht › Sicht speichern …**, auch in der Befehlssuche (⌘K / Strg+K).

![Eine Sicht speichern](../images/restore/view-save-de.png)

Den **Verlauf** der Terminals speichert QTmux nur mit, wenn Sie „Verlauf mitspeichern“ ankreuzen. Er kann Vertrauliches
enthalten, und diese Kopie bleibt, bis Sie die Sicht löschen, auch wenn die Sitzung längst geschlossen ist.

Gibt es den Namen schon, fragt QTmux: „Ersetzen“ oder „Zweite anlegen“.

### Wiederherstellen

**Ansicht › Sichten …** zeigt Ihre Sichten. Hier können Sie sie auch umbenennen und löschen; offene Sitzungen bleiben
dabei, wie sie sind.

![Die Liste der Sichten](../images/restore/view-list-de.png)

„Wiederherstellen …“ zeigt zuerst eine Vorschau: was noch läuft, was angelegt wird, was nicht geht und warum. Erst der
Knopf „Wiederherstellen“ darin ändert etwas. Ändert sich bis dahin etwas, zeigt QTmux die Vorschau neu.

![Vorschau vor dem Wiederherstellen](../images/restore/view-preview-de.png)

- **Was läuft, bleibt, wie es ist.** QTmux schließt nichts und startet nichts doppelt; es ergänzt nur, was fehlt.
- **Agenten** kommen mit ihrem Gespräch zurück, wenn QTmux dessen Kennung kennt. Sonst beginnen sie ein neues. Läuft das
  Gespräch schon in einer anderen Sitzung, kommt nur die Shell. Ohne das Häkchen bei „Agenten mit ihrem
  Gespräch starten“ kommt nur die Shell; war ein Agent selbst das Programm seiner Sitzung, beginnt er ein neues Gespräch.
- **Aussehen und Bedienung** übernehmen Sie mit einem Häkchen; darunter steht, was sich ändert. Eigene Farbschemata der
  Sicht kommen dazu, Ihre heutigen bleiben alle. Gehört ein Tastenkürzel der Sicht hier schon zu einem anderen Befehl,
  bleibt Ihres, und QTmux sagt es.
- **Einstellungen, die Sie schützen,** etwa die Rückfrage vor dem Schließen, stehen einzeln da und bleiben ohne Ihr Häkchen, wie
  sie sind.
- **Familien und Projekte,** die hier fehlen oder anders sind, stehen ebenfalls einzeln da. Ohne Häkchen gilt, was hier
  gilt. Was es nur hier gibt, bleibt immer.

Danach nennt ein Bericht, was angelegt wurde und welcher Agent ohne sein früheres Gespräch läuft. Schon offene Fenster
schließt QTmux auch dann nicht, wenn sie nicht zur Sicht gehören.

## Auf einen anderen Rechner mitnehmen

### Sichern

Wählen Sie in **Ansicht › Sichten …** die Sicht und klicken Sie auf „Als Datei sichern …“.

**Die Datei ist lesbarer Text.** Darin stehen Pfade, Rechner- und Benutzernamen, Programme, Startzeilen und
Prüfanweisungen, dazu der Verlauf, wenn Sie ihn mitgespeichert haben. **Steht in einer Startzeile ein Passwort, steht es
auch in der Datei.** Bedenken Sie das, bevor Sie sie weitergeben.

Nicht dabei sind der Secrets-Vault, das Zugriffs-Token des MCP-Servers, Ihre Verbindungsprofile, das Auftragsbuch und **die
Gespräche der Agenten**. Die Gespräche liegen beim jeweiligen Agenten auf dem alten Rechner; auf dem neuen beginnen die Agenten neu.

### Einlesen und wiederherstellen

1. Klicken Sie auf dem anderen Rechner in **Ansicht › Sichten …** auf „Aus Datei einlesen …“. Die Sicht steht dann in der
   Liste; gestartet ist noch nichts. Gibt es sie oder ihren Namen schon, fragt QTmux.
2. Klicken Sie auf „Wiederherstellen …“.

   ![Eine Sicht von einem anderen Rechner: fehlende Ordner ersetzen](../images/restore/view-import-de.png)

3. **Ordner ersetzen.** Liegen Ihre Projekte hier woanders, nennt QTmux die fehlenden Ordner. Geben Sie den neuen Anfang des
   Pfads ein, etwa `/Users/anna/projects` statt `/Users/demo/projects`, und klicken Sie auf „Ersetzen“. Das gilt für alle
   Sitzungen und Projekte der Sicht. Programme, Startzeilen und SSH-Schlüssel ändert QTmux nicht; steht darin noch der alte
   Ordner, sagt es das. Sitzungen, deren Ordner fehlt, legt es nicht an.
4. **Projekte und Rollen übernehmen.** Setzen Sie bei jeder Familie und jedem Projekt, das Sie hier haben möchten, das
   Häkchen. Ohne das Projekt kommen seine Sitzungen ohne Rolle. Ist ein Projekt hier anders, zeigt QTmux jeden Unterschied; mit
   dem Häkchen gilt danach die Fassung der Sicht. Weniger Schutz ist eigens gekennzeichnet.
   Die Stufe der Rechte hat ein eigenes Häkchen, wenn sie hier anders ist. Ein Projekt, dessen Verzeichnis unsichtbare
   Zeichen enthält oder zu lang ist, liest QTmux nicht mit ein und nennt es.
5. **Lesen und bestätigen.** Unter „Das geschieht beim Wiederherstellen“ stehen die Programme, Startzeilen und
   Verbindungen im Wortlaut. Erst mit dem Häkchen „Ich habe gelesen, was gestartet, verbunden und geändert wird“ lässt sich die
   Sicht wiederherstellen. Ändern Sie danach noch etwas an der Auswahl, bestätigen Sie erneut.

> **Stellen Sie nur Sichten wieder her, deren Herkunft Sie kennen.** Eine Sicht kann Programme starten, Agenten Anweisungen
> geben und sich mit anderen Rechnern verbinden.

**Rechte:** Gibt es auf dem neuen Rechner noch keine Projekte, werden die Rechte der Rollen mit dem Übernehmen
[durchgesetzt](roles.md#mitschreiben-oder-durchsetzen), gleich was die Sicht sagt. Das gilt nicht, wenn Sie den Schalter dort
schon selbst umgelegt haben, und nicht unter Windows.

**Prüfprofile:** Heißt ein Prüfprofil in der Sicht anders als hier, behalten Reviewer, die hier schon arbeiten, ihr altes. Die
Vorschau nennt sie; weisen Sie ihnen danach das neue zu.

## Umstieg von einer Version vor 1.12.0

Ältere Versionen kennen die Kennungen Ihrer Gespräche nicht. Melden Sie sie **einmal vor dem Update**
nach, sonst beginnen Agenten, die sich einen Ordner teilen, ein neues Gespräch. Verloren geht nichts.
Den Weg beschreibt [Umstieg auf die exakte Wiederherstellung](../../umstieg-exakte-wiederherstellung.md).

---

[Inhalt](README.md) · zurück: [Agenten](agents.md) · weiter: [Verbindungen](connections.md)
