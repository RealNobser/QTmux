# QTmux – Handbuch

*[English version](../en/README.md)*

QTmux ist ein Terminal für alle, die mehrere KI-Agenten nebeneinander arbeiten lassen. Sie sehen auf
einen Blick, welcher Agent arbeitet, welcher fertig ist und welcher auf Sie wartet. Als ganz normales
Terminal taugt QTmux genauso. Es läuft auf macOS, Windows und Linux.

![Das Hauptfenster von QTmux](../images/start/overview-de.png)

## Kapitel

| | Kapitel | Darum geht es |
|---|---|---|
| 1 | [Einstieg](getting-started.md) | Installation, erster Start, das Fenster im Überblick |
| 2 | [Fenster, Panes und Gruppen](windows.md) | Seitenleiste, Teilen, Zoom, Befehlspalette, Tastenkürzel |
| 3 | [Das Terminal](terminal.md) | Kopieren und Einfügen, Links, Suche, Shell-Integration |
| 4 | [Agenten](agents.md) | Starten, Zustände, Warteschlange, Eingabe an alle |
| 5 | [Wiederherstellung](restore.md) | Nach einem Neustart, Sichten speichern, auf einen anderen Rechner mitnehmen |
| 6 | [Verbindungen](connections.md) | SSH, seriell, SFTP, Profile, Secrets-Vault |
| 7 | [Einstellungen](settings.md) | Design, Sprache, Farben, Zurücksetzen, Export und Import |
| 8 | [Fernsteuerung für Agenten (MCP)](mcp.md) | Wozu, an und aus, Zugriff aus dem Netz |
| 9 | [Aktuell bleiben](updates.md) | Update-Hinweis, Ablauf, Proxy |
| 10 | [Rollen und Hierarchie](roles.md) | Agenten als Team: Projekte, Rollen, Aufträge |
| 11 | [Wenn etwas nicht geht](troubleshooting.md) | Häufige Fragen |

## Rollen und Hierarchie

Wer viele Agenten hat, kann sie ordnen: Sitzungen gehören zu **Projekten**, Projekte zu **Familien**,
und jede Sitzung hat eine **Rolle**, etwa Coordinator, Worker, Reviewer oder Tester. Die Rolle
bestimmt, was ein Agent über die Fernsteuerung darf und wer eine Arbeit prüft. Sie müssen das nicht
benutzen; ohne Projekte verhält sich QTmux wie in den übrigen Kapiteln beschrieben. Alles dazu steht
in einem [eigenen Kapitel](roles.md).

## Für welche Version gilt das?

Das Handbuch beschreibt Version 1.14.3. Neu seit 1.14.3 sind die **Links auf Sitzungsnummern** wie „#19“ und der Weg zurück zur
zuletzt gezeigten Sitzung. Neu seit 1.14.0 sind die **gespeicherten Sichten** („Sicht speichern …“, „Sichten …“) und die
Rückfrage vor dem Schließen. In Versionen vor 1.13.0 fehlen auch **Rollen und Hierarchie** und mit ihnen die Menüpunkte
„Übersicht“, „Projekt anlegen …“, „Familie anlegen …“, „Rollensatz anlegen …“ und „Rolle und Zugehörigkeit …“, die
Einstellungsseiten „Rollensatz“ und „Rechte der Rollen“ und der Hinweis „Projekt erkannt“.

## Hinweise zu den Bildern

Die Bilder zeigen erfundene Projekte. Sie stammen von macOS, die Menüs sitzen dabei wie unter Windows
und Linux im Fenster; auf einem Mac stehen sie oben am Bildschirmrand. In der Statusleiste sehen Sie
statt `MCP :7368` normalerweise `MCP :7345`.

Tastenkürzel nennt das Handbuch in der Form **⌘T** (macOS) / **Strg+T** (Windows und Linux). Dabei
steht ⇧ für die Umschalttaste, ⌥ für die Wahltaste und ⌃ für die Control-Taste.
