# 9 · Aktuell bleiben

## Der Hinweis

QTmux sucht bei jedem Start und danach alle sechs Stunden still nach einer neuen Version. Gibt es eine,
erscheint rechts oben ein Hinweis. Es öffnet sich kein Fenster.

![Hinweis auf ein Update](../images/updates/hint-de.png)

Von Hand suchen Sie mit **Hilfe › Nach Updates suchen …**

## Der Ablauf

```mermaid
flowchart LR
  A["Hinweis"] --> B["Update ansehen"] --> C["Herunterladen"] --> D["Prüfen"] --> E["Beenden und aktualisieren"]
  E --> F["QTmux startet neu"]
```

1. **Ansehen.** Ein Klick auf den Hinweis zeigt, was neu ist. „Später“ schließt den Dialog. Nach „Diese
   Version überspringen“ meldet die stille Suche diese Version nicht mehr; suchen Sie von Hand, sehen
   Sie sie weiterhin.

   ![Update verfügbar](../images/updates/available-de.png)

2. **Herunterladen.** Das Paket landet im Ordner „Downloads“ unter `QTmux-Updates`. Sie können dabei
   weiterarbeiten. QTmux prüft danach Herkunft und Unversehrtheit; stimmt etwas nicht, wird die Datei
   verworfen.

3. **Beenden und aktualisieren.** Alle Sessions werden geschlossen, QTmux ersetzt sich. Eine weitere
   Rückfrage gibt es nicht; der Dialog nennt die Zahl der laufenden Sessions.

   ![Bereit zur Installation](../images/updates/ready-de.png)

Versionsnummer und Neuigkeiten in den Bildern sind Beispiele.

| System | Was beim Aktualisieren geschieht |
|---|---|
| macOS | QTmux tauscht sich aus und startet neu |
| Windows (MSI) | Die Installation läuft ohne weitere Fragen, Windows bittet um das Administrator-Recht |
| Windows (portables ZIP) | Bitte von Hand: neues ZIP entpacken |
| Linux (AppImage) | Die Datei wird ersetzt; starten Sie QTmux danach selbst |

Kann QTmux sich nicht selbst ersetzen, etwa weil es in einem geschützten Ordner liegt, nennt der Dialog
die Schritte von Hand.

**Vor dem Update:** Beenden Sie, was nicht unterbrochen werden darf. Fenster und Agenten kommen wie nach
jedem Neustart zurück; siehe [Wiederherstellung](restore.md).

## Automatische Suche abschalten

**Einstellungen › Updates › Beim Start automatisch nach Updates suchen.** Dort sehen Sie auch die
installierte Version und können eine übersprungene wieder zulassen.

![Einstellungen für Updates](../images/updates/settings-de.png)

## Proxy

Im Firmennetz ist „System“ meist richtig. Sonst wählen Sie „Manuell“ und tragen Art, Server und Port
ein. Verlangt der Proxy eine Anmeldung, fragt QTmux danach. Das Passwort wird nie gespeichert, höchstens
bis zum Beenden gemerkt.

## Sehr alte Versionen unter macOS

QTmux 1.11.0 und älter erreichen den Update-Server unter macOS nicht mehr. Laden Sie das aktuelle DMG
einmal von der [Release-Seite](https://github.com/RealNobser/QTmux/releases); danach geht es wieder von
selbst. Unter Windows 10 dürfte dasselbe gelten; geprüft ist das nicht.

---

[Inhalt](README.md) · zurück: [Fernsteuerung (MCP)](mcp.md) · weiter: [Rollen und Hierarchie](roles.md)
