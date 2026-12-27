# 1 · Einstieg

## Installieren

Die Pakete liegen auf der [Release-Seite](https://github.com/RealNobser/QTmux/releases).

| System | Paket | Voraussetzung |
|---|---|---|
| macOS | `QTmux-<Version>-macos.dmg` | macOS 13 oder neuer, Apple Silicon |
| Windows | `QTmux-<Version>-win64.msi` oder `…-win64-portable.zip` | 64 Bit (x86) |
| Linux | `QTmux-<Version>-x86_64.AppImage` | 64 Bit (x86), gebaut unter Ubuntu 24.04; ältere Systeme sind nicht geprüft |

QTmux ist auf keinem der Systeme bei Apple oder Microsoft beglaubigt. Beim ersten Start fragt das
System deshalb nach. Laden Sie QTmux nur von der Release-Seite.

### macOS

1. Öffnen Sie das DMG und ziehen Sie QTmux in den Ordner „Programme“.
2. Starten Sie QTmux. macOS meldet, dass es das Programm nicht überprüfen konnte. Schließen Sie die
   Meldung.
3. Öffnen Sie **Systemeinstellungen › Datenschutz & Sicherheit** und klicken Sie bei QTmux auf
   **Dennoch öffnen**. Rechtsklick › „Öffnen“ genügt seit macOS 15 nicht mehr.

Wer lieber das Terminal nimmt, entfernt die Markierung stattdessen so:

```sh
xattr -dr com.apple.quarantine /Applications/QTmux.app
```

Das ist nur nach einem Download im Browser nötig. Updates aus QTmux heraus fragen nicht.

### Windows

Starten Sie das MSI. Warnt SmartScreen, wählen Sie **Weitere Informationen › Trotzdem ausführen**.
Danach steht QTmux im Startmenü.

Das portable ZIP entpacken Sie in einen beliebigen Ordner und starten `qtmux.exe`. Es kann sich nicht
selbst aktualisieren; siehe [Aktuell bleiben](updates.md).

### Linux

```sh
chmod +x QTmux-*-x86_64.AppImage
./QTmux-*-x86_64.AppImage
```

Eine Installation ist nicht nötig. Legen Sie die Datei in einen Ordner, in den Sie schreiben dürfen,
dann kann QTmux sie später selbst ersetzen.

## Der erste Start

QTmux öffnet sich mit einer Shell in Ihrem Home-Verzeichnis. Sie können sofort tippen. Die
Oberfläche folgt der Sprache und dem hellen oder dunklen Design Ihres Systems; beides ändern Sie unter
**Einstellungen › Allgemein**.

## Das Fenster im Überblick

![Das Hauptfenster mit Nummern](../images/start/overview-de.png)

1. **Menüleiste.** Alle Befehle. Auf einem Mac steht sie oben am Bildschirmrand.
2. **Werkzeugleiste.** Von links: neue Session und ihr Typ, SSH, seriell, Verbindungen, Secrets-Vault,
   Session schließen, nebeneinander und untereinander teilen, Eingabe an alle Sessions. Rechts:
   Übersicht, Design umschalten, MCP-Server, Einstellungen, Über QTmux. Was in ein schmales Fenster nicht
   passt, steht hinter ».
3. **Befehlssuche.** Hier finden Sie jeden Befehl, indem Sie tippen. ⌘K / Strg+K setzt den Cursor
   hinein.
4. **Seitenleiste.** Ihre Fenster, auf Wunsch in Gruppen. Unten legt **+ Shell** eine neue Session an,
   der Pfeil daneben wählt den Typ.
5. **Kopf eines Panes.** Erscheint, sobald ein Fenster geteilt ist: links der Greifpunkt zum
   Verschieben, in der Mitte der Titel, rechts das Schließen.
6. **Das Terminal.** Ein blauer Rahmen zeigt, in welches Pane Sie tippen.
7. **Statusleiste.** Links die aktive Session, die Zahl aller Sessions und die Größe des Panes; rechts
   MCP-Server, Vault, Broadcast und Design. Die Felder rechts lassen sich anklicken.

## Die Begriffe

```mermaid
flowchart LR
  G["Gruppe (freiwillig)"] --> F1["Fenster = eine Kachel in der Seitenleiste"]
  F1 --> P1["Pane"]
  F1 --> P2["Pane"]
  P1 --> S1["Session: Shell, SSH oder seriell"]
  P2 --> S2["Session, etwa mit einem Agenten"]
```

- Eine **Session** ist ein laufendes Terminal: eine Shell, eine SSH-Verbindung oder ein serieller
  Anschluss. Jede hat eine Nummer wie `#4`.
- Ein **Pane** ist die Fläche, die eine Session zeigt.
- Ein **Fenster** ist eine Kachel in der Seitenleiste. Es enthält ein Pane oder mehrere.
- Eine **Gruppe** fasst Fenster in der Seitenleiste zusammen.

## Beenden

**Datei › Beenden** (⌘Q / Strg+Q) schließt alle Sessions samt den Programmen darin. Vorher fragt
QTmux und zählt auf, was offen ist.

![Rückfrage vor dem Beenden](../images/start/quit-de.png)

Beim nächsten Start sind Ihre Fenster wieder da. Was dabei genau zurückkommt, steht unter
[Wiederherstellung](restore.md). Mehrere Zusammenstellungen halten Sie als
[Sichten](restore.md#eine-sicht-speichern-und-wiederherstellen) fest.

---

[Inhalt](README.md) · weiter: [Fenster, Panes und Gruppen](windows.md)
