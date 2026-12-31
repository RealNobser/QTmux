# 8 · Fernsteuerung für Agenten (MCP)

## Wozu

QTmux hat einen eingebauten MCP-Server. MCP (Model Context Protocol) ist die Schnittstelle, über die
KI-Agenten Werkzeuge benutzen. Ein Agent kann damit QTmux bedienen wie Sie: Sessions öffnen, Text
schicken, Bildschirme lesen, Fenster teilen und anderen Agenten Nachrichten schreiben.

```mermaid
flowchart LR
  Sie["Sie"] --> C["Steuernder Agent"]
  C -->|MCP| Q["QTmux"]
  Q --> A["Agent A"]
  Q --> B["Agent B"]
  A -.->|fertig, Frage| Q
  B -.->|fertig, Frage| Q
  Q -.-> C
```

So verteilt ein steuernder Agent Aufgaben an andere und erfährt, wann sie fertig sind.

## An und aus

Der Server ist in der Vorgabe an und nur für Programme auf Ihrem Rechner erreichbar. Die Statusleiste
zeigt „MCP :7345“. Ein Klick darauf stoppt oder startet ihn, ebenso **Agent › MCP-Server stoppen**
(⇧⌘A / Strg+Umschalt+A) oder der Schalter **MCP-Server aktiv** unter **Einstellungen › Agenten & MCP**.

Ihre Wahl gilt auch nach dem nächsten Start. Solange der Server aus ist, können sich die Sitzungen nicht
verständigen: keine Nachrichten, keine Aufträge, keine Meldung „fertig“ über MCP.

## Einen Agenten anschließen

Tragen Sie in Ihrem Agenten einen MCP-Server mit der Adresse `http://127.0.0.1:7345/mcp` ein. Für
Claude Code:

```sh
claude mcp add --transport http qtmux http://127.0.0.1:7345/mcp
```

Verbindet sich ein Agent aus einer QTmux-Session, bekommt seine Kachel einen roten Streifen. Daran
erkennen Sie, wer QTmux steuert. Den Streifen entfernt **Controller-Markierung entfernen** im Menü der
Kachel.

## Was ein Agent nicht kann

- den Secrets-Vault lesen,
- die Zugriffseinstellungen des Servers ändern,
- Text in eine Session schicken, in der Sie gerade etwas getippt haben. Er kann sich darüber nur
  ausdrücklich hinwegsetzen,
- QTmux beenden, indem er das letzte Fenster schließt.

Alles andere kann er. Wer Text in ein Terminal schreiben darf, kann dort Befehle ausführen. Schließen
Sie nur Agenten an, denen Sie das zutrauen. Was einzelne Agenten dürfen, lässt sich mit
[Rollen](roles.md) begrenzen, sobald Sie
[Rechte durchsetzen](roles.md#mitschreiben-oder-durchsetzen). Ein Programm, das QTmux keiner Sitzung
zuordnen kann, bleibt davon unberührt, solange dort „Nicht erkannte Programme“ auf „Wie heute“ steht und QTmux
das Programm feststellen kann. Unter
Windows lassen sich Rechte noch nicht durchsetzen.

## Aus dem Netz erreichbar machen

![Einstellungen des MCP-Servers](../images/mcp/settings-de.png)

Unter **Einstellungen › Agenten & MCP › Im Netzwerk erreichbar** öffnen Sie den Server für andere
Rechner. QTmux erzeugt dabei ein **Zugriffs-Token**, das jeder Client mitschicken muss, auch auf Ihrem
eigenen Rechner:

```
Authorization: Bearer <token>
```

Ohne Token startet der Server in dieser Einstellung nicht. Die Statusleiste zeigt „MCP LAN :7345“ in
Gelb. Mit **Bind-Adresse** beschränken Sie den Zugang auf eine Netzwerkschnittstelle.

> Die Verbindung ist nicht verschlüsselt. Benutzen Sie sie nur in einem Netz, dem Sie vertrauen, oder
> durch einen SSH-Tunnel. Für macOS liegt im Repository eine
> [Firewall-Regel](../../../tools/pf/README.md) bei.

## Mehr dazu

Alle Werkzeuge mit Beispielen: [MCP-Referenz](../../MCP.md). Dort steht auch, wie ein Agent auf
Ereignisse wartet, ohne ständig nachzufragen.

---

[Inhalt](README.md) · zurück: [Einstellungen](settings.md) · weiter: [Aktuell bleiben](updates.md)
