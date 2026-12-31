# QTmux MCP-Schnittstelle

QTmux bringt einen eingebetteten **MCP-Server** (Model Context Protocol) mit, über den ein
externer KI-Agent die Anwendung fernsteuern kann — inklusive der einzelnen Sessions.

## Transport & Sicherheit

- **HTTP / JSON-RPC 2.0** (MCP „Streamable HTTP"), Endpoint: `http://127.0.0.1:7345/mcp`
- **Zwei Protokollfassungen nebeneinander** (QTMUX-162): Clients, die mit `initialize`
  verbinden, bekommen das bisherige Verhalten (Fassung 2024-11-05); Anfragen der Revision
  **2026-07-28** werden zustandslos bedient, samt **MCP-Tasks**. Einzelheiten im Abschnitt
  [Zwei Fassungen und MCP-Tasks](#zwei-fassungen-und-mcp-tasks-qtmux-162).
- **POST nur auf `/mcp` und `/`**, jeder andere Pfad antwortet 404 (seit QTMUX-162,
  Owner-Entscheid 2026-11-26; vorher galt jeder Pfad).
- **GET auf `/mcp`** (und jedes GET mit `Accept: text/event-stream`) antwortet **405**
  mit `Allow: POST`. Der Status-Abruf liegt unter **`GET /`** und bleibt dort. Grund: Ein
  MCP-Client fragt mit GET nach einem Ereignisstrom; bekam er 200 und JSON, fragte Claude
  Code jede Sekunde erneut (gemessen an 1.10.1: 90 GETs in 90 s je Sitzung).
- **Origin wird geprüft** (beide Fassungen, Spezifikation 2026-07-28): Fehlt die
  Kopfzeile, ist alles wie bisher. Steht sie da, muss sie auf `localhost`, `127.0.0.1`
  oder `[::1]` zeigen (Schema http/https, Port beliebig), sonst **403**. ⚠️ Für den
  Netzzugang heißt das: Ein Client auf einem **anderen Rechner**, der eine
  `Origin`-Kopfzeile mitschickt (typisch: ein Browser oder ein Web-Werkzeug), bekommt
  403, auch mit gültigem Token. Kommandozeilen-Clients (curl, Claude Code) schicken
  keine.
- **Kopfteil begrenzt:** höchstens 16 KiB und 64 Kopfzeilen (sonst 431), keine
  Steuerzeichen in Kopfzeilen, `Content-Length` genau einmal und nur Ziffern (sonst 400),
  kein `Transfer-Encoding` (501), Rumpf höchstens 4 MiB (413).
- Bindet **standardmäßig an `127.0.0.1`** (nur lokale Prozesse) — dort ist die
  Prozessgrenze die Zugriffskontrolle, und lokale Clients brauchen **kein** Token.
- An/aus über das Menü **Agent → MCP-Server stoppen/starten**. Standard: an, Port 7345.
- Der Vault ist über MCP **nie** erreichbar, und die Zugriffseinstellungen dieses
  Servers lassen sich über MCP **nicht ändern** (nur lesen: `get_server_info`).

### Im Netzwerk erreichbar machen (QTMUX-127)

Einstellungen → **Agenten & MCP** → „Im Netzwerk erreichbar". Der Schalter bindet an
`0.0.0.0`; wer nur eine bestimmte Schnittstelle will, trägt sie darunter als
**Bind-Adresse** ein (`192.168.0.10`). Umgebungsvariable **`QTMUX_MCP_BIND`** hat
Vorrang vor der Einstellung `mcp/bindAddress`, Vorgabe ist `127.0.0.1`.

> ⚠️ **Sobald die Bindung nicht mehr Loopback ist, ist ein Token Pflicht** — für
> **alle** Anfragen, auch die von diesem Rechner. Grund: `send_text` schreibt
> beliebigen Text in laufende Terminals, das ist faktisch Befehlsausführung unter der
> UID des QTmux-Prozesses. Ohne Token **startet der Server nicht** und nennt den Grund
> (Einstellungsseite und Log) — einen „unsicher, aber es läuft"-Zustand gibt es nicht.

- **Token:** `QTMUX_MCP_TOKEN` vor der Einstellung `mcp/token`. Schaltet man den
  Netzzugang in der Oberfläche ein, wird eines erzeugt (32 Byte, base64url) und
  angezeigt. Kommt die Öffnung dagegen aus `QTMUX_MCP_BIND`, wird **nichts** erzeugt —
  ein Token, das niemand zu sehen bekommt, wäre wertlos.
- **Clients** schicken es als Kopfzeile: `Authorization: Bearer <token>`.
  Fehlt oder stimmt es nicht, antwortet der Server **401** und sieht sich den Rumpf
  gar nicht erst an. Der Vergleich läuft zeitkonstant.
- **Das Token wird nie ausgegeben** — weder über `get_server_info` noch über den
  GET-Endpunkt; und es steht bewusst **nicht** im Einstellungs-Export.
- **Zweite Schicht auf Netzebene** (ersetzt das Token nicht, ergänzt es): macOS-`pf`,
  fertig in [tools/pf/](../tools/pf/) — `sudo tools/pf/install-pf-anchor.sh --net
  192.168.0.0/24`.
- **Peer-Erkennung:** Die Zuordnung „welche Session ruft gerade?" (roter
  Controller-Tab, Absender bei `post_event`, `subscribe_events` und den übrigen Werkzeugen
  mit `sessionId?`) läuft über den lokalen Client-Prozess und gilt nur für
  Loopback-Verbindungen. Aus dem Netz verbundene Clients gelten als **unbekannt** — sie
  müssen `sessionId` mitgeben.
- **Die erkannte Session gilt, nicht das Argument (QTMUX-166).** Ordnet QTmux den
  aufrufenden Prozess einer Session zu, ist er diese Session: Ein abweichendes `sessionId`
  wird abgelehnt („passt nicht zum Aufrufer“), statt für die andere Session zu sprechen.
  Vorher gewann das Argument. Weglassen oder die eigene Nummer angeben ist beides richtig.
  Nur ein Aufrufer, den QTmux keiner Session zuordnen kann (aus dem Netz, ein Programm
  außerhalb jeder Session), nennt seine Session wie bisher selbst. Die Regel steht in
  `mcpaccess::resolveCaller`. ⚠️ Grenze: Ein Prozess, der sich von seiner Session löst,
  gilt als außerhalb.

```bash
# Status abfragen (bei Netzzugang mit Token, sonst ohne)
curl -s http://192.168.0.10:7345/ -H "Authorization: Bearer $QTMUX_MCP_TOKEN"
# {"authRequired":true,"bindAddress":"0.0.0.0","listening":true,…}
```

### Port und zweite Instanz

Der Port ist konfigurierbar: **`QTMUX_MCP_PORT`** (Umgebungsvariable) vor der Einstellung
`mcp/port`, sonst 7345. Zusammen mit **`QTMUX_PROFILE`** — das hängt einen Suffix an den
App-Namen und trennt damit die gesamte Einstellungs-Domain (Session-Liste, Profile,
Hotkeys, Vault) — lässt sich eine **zweite Instanz zum Testen** starten, ohne der
produktiven in die Quere zu kommen:

```bash
QTMUX_PROFILE=test QTMUX_MCP_PORT=7346 ./qtmux.app/Contents/MacOS/qtmux
```

> ⚠️ Wer die MCP-Schicht testet, während eine **produktive** Instanz Arbeitssitzungen
> steuert: Deren Terminal-Sessions überleben einen Neustart der Anwendung **nicht**.
> Vor jedem Neustart oder Rebuild prüfen, was auf dem Port hört (`lsof -nP -iTCP:7345
> -sTCP:LISTEN`) — und **nicht in das Build-Verzeichnis bauen, aus dem die laufende
> Instanz gestartet wurde** (das Überschreiben des Binaries reißt sie mit).

## Tools

| Tool | Argumente | Zweck |
|---|---|---|
| `list_sessions` | – | Alle Sessions (id, uid — übersteht den Neustart, id nicht —, restoreOutcome — was aus dem Agenten beim letzten Start von QTmux wurde: `none`, `exact`, `unknown-id`, `unknown-id-several`, `latest-in-dir`, `latest-in-dir-once`, `picked`, `fresh-by-setting`, `cannot-resume`, `resume-failed` —, title, type, activity, agentId, `agentSessionRef`, `agentModel`, `agentModelSource` — s. `set_agent_session` —, needsAttention, lastNotification, workingDir, progress*, stalled — s. „Stillstand"; `ownerTyping`, `queued`, `queuedFrom`, `agentInbox` — s. „Vorrang der Eingabe des Menschen", `role`, `node` — s. „Rollen und Hierarchie") |
| `create_session` | `type` ("shell"/"serial"/"ssh"/"plugin"), `program?`, `cwd?`, `port?`, `baud?`, `host?`, `user?`, `identity?`, `pluginId?`, `typeId?`, `loginScript?`, `focus?` (Standard false), `withoutRole?` (s. „Neue Sitzungen“) | Session in einem **neuen Window** (Tab) anlegen — **im Hintergrund**, der Fokus bleibt, wo er ist (s. „Kein Fokuswechsel") → gibt neue **id** zurück (Pane *im* aktiven Window: `split_pane`) |
| `close_session` | `id` | Session schließen |
| `set_session_group` | `id`, `group?` | Das **Window** dieser Session einer Sidebar-Gruppe zuordnen; leerer/fehlender `group` nimmt es heraus (Window-Modell). Gehört das Window zu einem Projekt oder einer Familie, ist das Hineinlegen ein Fehler mit dem Grund |
| `set_window_group` | `windowId`, `group?` | Ein **Window** (Tab) direkt einer Sidebar-Gruppe zuordnen (leer = ohne Gruppe); im Projekt oder an einer Familie ein Fehler wie bei `set_session_group` |
| `rename_group` | `from`, `to?` | Bestehende **Window-Gruppe** umbenennen (alle Mitglieder) bzw. **auflösen** (leeres `to`) |
| `move_group` | `name`, `direction` | Ganze **Window-Gruppe** als Block in der Sidebar verschieben (`direction`: `up`/`down`) |
| `focus_session` | `id` | **Window** aktivieren, in dem die Session als Pane liegt (Window-Modell) |
| `send_message` | `id`, `text` | **Nachricht an eine andere Session, ohne ihre Eingabezeile** — der Weg für Rückmeldungen und Aufträge zwischen Agenten (s. „Nachrichten zwischen Sessions"). Die Antwort nennt den Weg (`via`: `task`, `task-buffer`, `inbox` oder `queue`) |
| `set_agent_inbox` | `kind`, `address`, `version?`, `sessionId?` | Meldet den **Nachrichten-Eingang** der eigenen Sitzung, damit `send_message` sie ohne Eingabezeile erreicht (für Claude Code per Hook, s. u.). Leere `address` löscht |
| `send_text` | `id`, `text`, `enter?` (Standard true), `enterDelayMs?` (Standard größenabhängig, s. u.), `broadcast?`, `force?` | Text als **Einfügung** in die Session (Bracketed Paste, wenn die App Modus 2004 aktiviert hat); Enter geht **kurz danach** raus (s. u.). Mit `broadcast:true` an **alle** Sessions (`id` entfällt). **Lehnt ab, solange der Mensch dort tippt** (s. „Vorrang") |
| `send_keys` | `id`, `keys` (string[]), `enterDelayMs?` (Standard 60), `force?` | **Benannte Tasten** im tmux-`send-keys`-Stil: Chords (`C-u`, `M-x`, `C-M-p`), Sondertasten (Enter, Escape, Tab, BTab, Backspace, Space, Pfeile, Home/End, PageUp/PageDown, Delete, Insert, F1–F12, auch `C-Right`), Unerkanntes = Literaltext (s. u.). **Lehnt ab, solange der Mensch dort tippt** |
| `queue_text` | `id`, `text?`, `clear?` | Text **einreihen** statt sofort senden: Er geht raus, sobald die Session frei ist **und der Mensch dort nichts Angefangenes stehen hat** (s. u.). Ohne `text` nur abfragen, mit `clear:true` leeren |
| `read_screen` | `id`, `scrollback?` | Sichtbaren Bildschirm als Klartext lesen; mit `scrollback:true` zusätzlich die Historie davor |
| `attach_controller` | `id` | Markiert die Session als steuernde **MCP-Controller**-Session (roter Tab) |
| `set_theme` | `mode` ("system"/"light"/"dark") | App-Design umschalten |
| `list_shells` | – | Verfügbare Shells (`{program, name}`) für `create_session type=shell` |
| `list_serial_ports` | – | Verfügbare serielle Ports für `create_session type=serial` |
| `list_plugins` | – | Backend-Typen geladener Plugins (`{pluginId, typeId, name, description}`) |
| `subscribe_events` | `sessionId?`, `sources?` (int[]), `kinds?` (string[]) | Agenten-Ereignisse abonnieren (leer = alle Quellen/Arten) |
| `unsubscribe_events` | `sessionId?` | Abo dieser Session aufheben |
| `list_subscriptions` | – | Aktive Abos (`subscriberSessionId`, `sources`, `kinds`) |
| `post_event` | `kind`, `text?`, `sessionId?` | Ereignis dieser Session melden (fertig/Frage/Fehler/Info); **question/error** lassen die Kachel pulsen |
| `needs_attention` | `text?`, `sessionId?` | Explizit Aufmerksamkeit anfordern (Kachel pulst) — für „blockiert/brauche Mensch" |
| `clear_attention` | `sessionId?` | Aufmerksamkeits-Markierung wieder löschen |
| `set_activity` | `state`, `sessionId?` | Dauer-Zustand für den Sidebar-Ring: `idle`(dim)/`busy`(grün)/`waiting`(amber)/`error`(rot) |
| `set_agent_session` | `ref`, `model?`, `modelSwitched?`, `sessionId?` | Eigene Unterhaltungs-Kennung melden, damit QTmux Sie beim nächsten Start damit fortsetzen kann (s. u.) |
| `wait_for_events` | `sessionId?`, `afterSeq?`, `timeoutMs?` | **Long-Poll**: blockiert bis ein abonniertes Ereignis vorliegt/Timeout |
| `get_layout` | `windowId?` | `{layout, windowId, activePaneId, sessions}` — Baum des **aktiven** (oder per `windowId` gewählten) Windows plus Pane-Zuordnung (s. u.) |
| `split_pane` | `orientation` ("h"/"v"), `focus?` (Standard false), `withoutRole?` | Aktives Pane **im aktiven Window** teilen (neue Shell im neuen Pane; das **bisherige** Pane bleibt aktiv, mit `focus:true` das neue) → neue **Session-id** |
| `close_pane` | `paneId?` | Pane **mitsamt Session** schließen (GUI-Semantik); ohne `paneId` das aktive Pane |
| `focus_pane` | `paneId` | Bestehendes Pane **aktiv** setzen (reiner Fokuswechsel, ohne die Session zu ändern) |
| `zoom_pane` | `paneId?` | Pane maximieren („zoomen"); ohne/`-1` = Zoom aufheben |
| `list_windows` | – | Alle **Windows** (Tabs): `{windowId, title, group, paneCount, active, sessionIds}` |
| `focus_window` | `windowId` | Window aktivieren (ganzes Layout umschalten) |
| `new_window` | `focus?` (Standard false), `withoutRole?` | Neues Window (Tab) mit einer Shell, im Hintergrund → gibt neue **Session-id** zurück |
| `rename_window` | `windowId`, `name?` | Window umbenennen (leerer `name` = automatischer Titel) |
| `close_window` | `windowId` | Window **samt aller** seiner Sessions/Panes schließen |
| `assign_session` | `id`, `paneId?` | **VERALTET** (Window-Modell): kein „Session in Pane laden" mehr → nutzen Sie `focus_session`/`focus_window` |
| `get_server_info` | – | Wie ist dieser Server erreichbar: `version`, `bindAddress`, `port`, `listening`, `networkAccess`, `authRequired`, `tokenConfigured` — **ohne** das Token; **nur lesend** (s. Sicherheit) |
| `list_profiles` | – | Gespeicherte Verbindungsprofile; **ohne Geheimniswerte** (nur `hasPasswordSecret`/`hasLoginScript`-Flags) |
| `connect_profile` | `name`, `focus?` (Standard false), `withoutRole?` | Profil verbinden (eigenes Window, im Hintergrund) — ein Vault-Passwort wird **intern** aufgelöst (nie über MCP ausgegeben) → neue **Session-id** |
| `whoami` | `sessionId?` | Eigene Rolle, Knoten, vorgesetzte Stelle, Rechte und deren geltende Stufe (s. „Rollen und Hierarchie“); nur lesend, nur über sich selbst |
| `list_team` | `sessionId?` | Die Sitzungen, die die eigene kennt, mit Rolle und Sitzungsnummer (s. „Rollen und Hierarchie“); nur lesend |

`activity` (Sidebar-Ring): 0=untätig (dim), 1=läuft/beschäftigt (grün), 2=wartet (amber),
3=Fehler (rot), 4=geschlossen (grau). Setzbar vom Agenten über `set_activity`; bei Shells
mit OSC-133-Integration automatisch (Prompt=untätig, Kommando=läuft, Exit≠0=Fehler).
`type`: 0=Shell, 1=SSH, 2=Seriell, 3=App.
`list_sessions` liefert zusätzlich `mcpController` (true = roter Controller-Tab), `group`
(Sidebar-Gruppe, leer = ohne) sowie — falls die Session bereits ein Agenten-Ereignis
erzeugt hat — `lastAgentEventKind`, `lastAgentEventText`, `lastAgentEventSeq`.

**Stillstand (QTMUX-139):** `stalled` steht **immer** im Objekt (so muss ein Orchestrator
nicht raten, ob „fehlt" heißt „steht nicht" oder „alte QTmux-Fassung"). `true` heißt: Der
Agent zeigt „arbeitet" (bei Claude Code `esc to interrupt` in der Fußzeile), sein Bildschirm
steht aber seit der eingestellten Schwelle (`window/stallMinutes`, Vorgabe 5 min) still — ein
lebender Agent zählt seine Uhr jede Sekunde hoch, auch bei Befehlen ohne Ausgabe. Dann
zusätzlich `stalledForMs` (Dauer der unveränderten Strecke) und `stallNote` (Anzeigetext,
z. B. „Agent steht seit 12 min still — evtl. verdeckter Systemdialog?"); `needsAttention` wird
gesetzt — auch bei der fokussierten Session. Löst sich selbst auf, sobald sich der Bildschirm
wieder ändert. Es entsteht bewusst **kein** Agenten-Ereignis (`lastAgentEvent*` bleibt das,
was der Agent selbst gemeldet hat). Typische Ursache: ein verdeckter Systemdialog
(macOS-TCC), der den Agenten-Prozess blockiert. Mechanik: Feature-Referenz.

### `set_session_group` — zusammengehörige Worker sichtbar machen (QTMUX-42)

Wer mehrere Worker parallel fahren lässt, sieht in der Sidebar sonst nur eine flache
Liste gleich aussehender Shells. Eine Gruppe fasst die Sessions einer Aufgabe zusammen:
Sie stehen unter einer benannten, einklappbaren Kopfzeile beieinander, sind **eingerückt**
und tragen links eine gemeinsame Farbmarke (QTMUX-45 — der Einzug macht die Zuordnung
unabhängig von der Farbe erkennbar und bleibt auch dann sichtbar, wenn die Session als
MCP-Controller den roten Tab trägt). Der Controller kann seine Worker also beim Anlegen
sofort einsortieren:

```jsonc
{"name": "set_session_group", "arguments": {"id": 7, "group": "Migration Auth"}}
{"name": "set_session_group", "arguments": {"id": 8, "group": "Migration Auth"}}
{"name": "set_session_group", "arguments": {"id": 7, "group": ""}}   // wieder heraus
```

Der Gruppenname ist frei wählbar; er wird mit der Sitzungsliste **persistiert** und
überlebt einen Neustart. Das Zuordnen **sortiert die Sidebar um** (die Mitglieder einer
Gruppe müssen zusammenhängen) — eine Session kann dadurch ihre Zeile wechseln, ihre
`id` bleibt.

### `set_agent_session` — Ihre Unterhaltung über einen Neustart retten (QTMUX-98)

QTmux kann Ihre Sitzungen wiederherstellen: Es merkt sich die getippte Agenten-Kommandozeile
je Pane und setzt sie beim nächsten Start erneut ab. **Welche Unterhaltung** dabei fortgesetzt
wird, hängt an einer Einstellung des Anwenders — und der genaueste Weg braucht Sie:

```jsonc
{"name":"set_agent_session","arguments":{"ref":"<Ihre Unterhaltungs-ID>"}}
```

QTmux legt `ref` an Ihrem Pane ab, persistiert sie und startet Sie beim nächsten Mal mit
genau dieser Unterhaltung (z. B. `claude --resume <ref>`, `opencode --session <ref>`).

Seit QTMUX-166 gilt dazu:

- `ref` darf nur Buchstaben, Ziffern und `. _ : -` tragen, höchstens 128 Zeichen. Die Kennung
  steht beim nächsten Start in einer Startzeile; alles andere lehnt das Werkzeug ab und ändert
  nichts.
- Optional `model`: das Modell der Unterhaltung, als Auskunft am Pane (Zeichen wie bei `ref`,
  zusätzlich `/ @ [ ]`). Fehlt es in einer späteren Meldung, bleibt der letzte Wert.
- Optional `modelSwitched: true`, nur zusammen mit `model`: Sie haben gerade auf dieses Modell
  gewechselt und melden jeden Wechsel so (QTMUX-214).
- `list_sessions` nennt je Sitzung `agentSessionRef`, `agentModel` und `agentModelSource`. QTmux
  sieht einen Modellwechsel im Agenten nicht selbst; die Herkunft sagt, wie weit der Wert trägt:

  | `agentModelSource` | Woher `agentModel` stammt | Wie alt es sein kann |
  |---|---|---|
  | `switched` | Der Agent hat den Wechsel gemeldet. | aktuell, solange er jeden Wechsel meldet |
  | `start` | gemeldet ohne Angabe eines Wechsels, meist beim Beginn des Gesprächs | Ein Wechsel danach fehlt. |
  | `earlier` | früher gemeldet; die letzte Meldung nannte kein Modell (etwa nach `/clear`) | kann überholt sein |
  | `restored` | Stand vor dem letzten Neustart von QTmux | kann überholt sein |
  | `chosen` | beim Anlegen durch einen Rollensatz gewählt, vom Agenten nicht bestätigt | kann überholt sein |
  | `none` | kein Modell bekannt | – |
- **Umstieg von einer älteren Fassung mit laufenden Agenten:** einmalig vor dem Update
  nachmelden, siehe [umstieg-exakte-wiederherstellung.md](umstieg-exakte-wiederherstellung.md).
- **Für Claude Code meldet das ein Hook von selbst.** Das Skript `qtmux-agent-session.sh` liegt
  bei (`qtmux --install-shell-integration`) und gehört als SessionStart-Hook in die
  Einstellungen von Claude Code, neben `qtmux-inbox.sh`:

  ```json
  { "hooks": { "SessionStart": [ { "hooks": [
      { "type": "command", "command": "/pfad/zu/qtmux-agent-session.sh" } ] } ] } }
  ```

  Der Hook läuft bei Start, Fortsetzen, `/clear` und Verdichten. Nach `/clear` trägt die
  Unterhaltung eine neue Kennung; ohne neue Meldung käme nach dem Neustart die alte zurück.
  Gemessen an Claude Code 2.1.353 (macOS). Nur macOS und Linux.

  Soll `agentModel` einem Wechsel folgen, etwa mit `/model`, tragen Sie dasselbe Skript zusätzlich
  als PostModelSwitch-Hook ein (Claude Code ab 2.1.251, gemessen an 2.1.358). Haben Sie das Skript
  mit einer früheren Fassung von QTmux herausgeschrieben, erneuern Sie es vorher mit
  `qtmux --install-shell-integration <Ordner>`: Die ältere Fassung meldet keinen Wechsel.

  ```json
  { "hooks": { "PostModelSwitch": [ { "hooks": [
      { "type": "command", "command": "/pfad/zu/qtmux-agent-session.sh" } ] } ] } }
  ```

  Ohne diesen Eintrag bleibt das Modell vom Beginn stehen, mit `agentModelSource` `start`. Springt
  Claude Code nur für einen einzelnen Zug auf ein Ersatzmodell, meldet es das nicht.
- Kennt QTmux für einen Agenten noch keine Kennung und kann der Agent mit einer vorgegebenen
  starten (Claude Code: `--session-id`), vergibt QTmux sie beim Wiederherstellen selbst. Ohne
  Hook gilt sie, bis Sie die Unterhaltung wechseln.

**Warum Sie das melden müssen und QTmux es nicht selbst herausfindet** — alle vier naheliegenden
Wege wurden gemessen und scheitern: Ein Server kann seinen Client nicht anrufen, und ein
beschäftigter Agent pollt nicht; in die PTY zu tippen landet in Ihrem Eingabefeld und die
Antwort wäre Bildschirm-Raterei; Ihre Verlaufsdatei halten Sie nicht offen (`lsof` findet
nichts); und Ihre Session-Variable setzen Sie erst zur **Laufzeit**, sie ist von außen am
Prozess nicht sichtbar. QTmux leitet deshalb nichts ab — Sie melden, genau wie bei den
Ereignissen.

⚠️ **Nach jedem Wechsel erneut melden.** `/resume` und `/clear` ändern die Kennung mitten im
Betrieb; ohne neue Meldung zeigt QTmux auf die alte Unterhaltung. Am besten beim Start und
nach jedem Wechsel. Ein leerer `ref` löscht die Zuordnung.

Ohne Meldung ist das kein Fehler: Der Anwender kann stattdessen „jüngste Unterhaltung im
Verzeichnis" oder „Auswahl beim Start" wählen — dann starten Sie eben ohne diese Angabe.

## Vorrang der Eingabe des Menschen (QTMUX-157)

Der Befund dahinter (Owner, 2026-11-15): Ein Agent schickte einer Session per `queue_text`
eine Meldung, während der Mensch dort einen Satz angefangen hatte. Der Text hing sich an
den halben Satz, und beides ging zusammen hinaus.

QTmux führt darum je Session einen Merker **„der Mensch hat getippt und noch nicht
abgeschickt“** (`ownerTyping`). Er steht nur nach **echten Tasten und Einfügungen aus der
Oberfläche** — nie nach `send_text`, `send_keys` oder einem Warteschlangen-Eintrag.
Solange er steht:

| Werkzeug | Verhalten |
|---|---|
| `queue_text`, Warteschlange | **wartet**, bis der Mensch abgeschickt oder verworfen hat |
| `send_text`, `send_keys` | **lehnen ab** (`isError`, es wird nichts gesendet); die Meldung nennt die Auswege |
| `send_text` mit `broadcast` | geht an **keine** Session, wenn in einer getippt wird |
| `send_message` | über den Eingang des Agenten unberührt; über die Warteschlange wartet sie |

**Warum ablehnen statt einreihen?** `send_text` und `send_keys` sind die Werkzeuge für
„jetzt“: Der Aufrufer baut auf die Wirkung (ein `/clear` vor dem Auftrag, eine Taste für
den Dialog, der gerade offen ist). Später zugestellt träfe dieselbe Taste einen anderen
Zustand, und ein still eingereihter Text sähe für den Aufrufer wie ein gesendeter aus.
Für „später“ gibt es `queue_text`, für eine Nachricht an einen Agenten `send_message`.

**Wann fällt der Merker?** Enter (abgeschickt), Strg-C (verworfen), wenn alle selbst
getippten Zeichen wieder zurückgelöscht sind, Strg-U bei einer einzelnen, vollständig
selbst getippten Zeile — und wenn der Mensch die Eingabe in der Oberfläche freigibt
(Kontextmenü der Kachel bzw. Dialog „Wartende Nachrichten“). Escape setzt **nicht**
zurück, und einen Zeitablauf gibt es bewusst nicht: Ein halber Satz, den der Mensch
stehen lässt, ist genau der Fall, um den es geht.

> ⚠️ **QTmux sieht die Tasten des Menschen, nicht die Eingabezeile des Programms.**
> Verbraucht das Programm eine einzelne Taste sofort (eine Ziffer in einem Auswahldialog,
> `q` in `less`), sieht das wie ein angefangener Entwurf aus — der Merker bleibt stehen,
> bis der Mensch dort Enter oder Strg-C drückt oder die Eingabe freigibt. Das ist die
> gewollte Richtung des Irrtums (lieber wartet eine Nachricht zu lange). Umgekehrt setzt
> nichts den Merker, was das Programm selbst in die Zeile legt.

**Was ein Aufrufer sieht:** `list_sessions` meldet je Session `ownerTyping` (mit
`ownerTypingForMs`), `queued` und `queuedFrom`. `queue_text` antwortet zusätzlich mit
`ownerTyping` und `items` (`[{text, from}]`, dieselben Einträge wie `entries` mit Absender).
In der Seitenleiste steht an der Kachel „✉ Von … — Nachricht wartet“; ein Klick auf das
Abzeichen ⏱ zeigt die Texte.

**Der Überstimmer `force: true`** (`send_text`, `send_keys`) schreibt trotz des Merkers.
Der Text landet dann **im** Entwurf des Menschen und geht mit einem Enter zusammen mit ihm
hinaus. Nur im Notfall und erst, wenn `read_screen` eine leere Eingabezeile zeigt —
dafür ist er da: für den Merker, der ohne Entwurf steht.

> ⚠️ `read_screen` zeigt auch **Auto-Vorschläge** des Programms in der Eingabezeile (bei
> Claude Code grauer Text hinter `❯`). Sie sehen aus wie getippter Text, sind aber keiner:
> Der Merker steht dann **nicht**.

**Den Absender setzt QTmux selbst**: die Session, in deren Prozessbaum der aufrufende
Client läuft. Es gibt kein Argument dafür — ein Absender, den der Absender wählt, wäre
keiner. Ein Aufruf von außerhalb jeder Session heißt `unbekannt`.

## Nachrichten zwischen Sessions: `send_message` (QTMUX-157)

```json
{"name":"send_message","arguments":{"id":3,"text":"Tests sind grün, Bericht liegt unter …"}}
```

`send_message` ist der Weg, einer anderen Session etwas zu **sagen** — im Unterschied zu
`send_text`/`queue_text`, die etwas **eintippen**. Die Antwort nennt den genommenen Weg
(`via`) und eine `messageId` für `message_status`. Rangfolge seit QTMUX-162:

| `via` | Wann | Was beim Empfänger geschieht |
|---|---|---|
| `task` | die Ziel-Session hält einen **lebenden** Posteingangs-Task offen (`await_message`, zuletzt abgefragt vor höchstens 3 Abfragetakten: 6 s in der ersten Minute, danach 15 s) | die Nachricht beendet den Task; der Client weckt die Sitzung, auch wenn sie untätig ist (Abschnitt [MCP-Tasks](#zwei-fassungen-und-mcp-tasks-qtmux-162)) |
| `task-buffer` | die Ziel-Session hatte in den letzten 60 s einen offenen oder beendeten Posteingangs-Task (ein abgebrochener zählt nicht), stellt ihn aber gerade neu, **und** dort läuft noch ein Programm | die Nachricht wartet bis zu 60 s und kommt mit dem nächsten `await_message`; kommt keiner, geht sie **in Reihenfolge** über die beiden Wege unten (`message_status` sagt dann `fell-back`). Läuft dort nur noch die Shell (Agent beendet), wird nicht gepuffert: Der Direktweg lehnt sofort ab, wie bis 1.10.1 |
| `inbox` | die Ziel-Session hat einen Nachrichten-Eingang gemeldet | die Nachricht erscheint als **eigene Zeile im Verlauf** („Message from @QTmux-…“), die Eingabezeile bleibt unberührt — auch während der Mensch tippt, der Agent arbeitet oder eine Rückfrage offen ist |
| `queue` | kein Eingang gemeldet, oder die Zustellung scheiterte (`reason` sagt, warum) | wie `queue_text`, mit einer Kopfzeile „QTmux-Nachricht von Session …, nicht vom Menschen an diesem Terminal getippt“ — wartet also auf den Menschen |

`status` ist `handed-over` (an den Eingang übergeben), `dispatched` (über die Warteschlange
sofort hinausgegangen) oder `queued` (wartet). **`handed-over` heißt übergeben, nicht
gelesen**: Der Eingang antwortet nicht. Ob der Empfänger die Nachricht annimmt oder für
seinen Menschen zurückhält, erfährt QTmux nicht (s. „Grenzen“).

**Kein Rückfall in eine nackte Shell.** Scheitert der Eingang und läuft in der
Ziel-Session kein Programm mehr (nur die Shell — der typische Fall „Agent beendet“),
stellt `send_message` **gar nicht** zu und meldet einen Fehler: Über die Eingabezeile
würde die Nachricht dort Zeile für Zeile als Befehl ausgeführt. Gemessen wird das am
Prozessbaum der Session (lokale Shells; bei SSH, seriell und Plugin lässt es sich nicht
messen, dort bleibt es beim Einreihen). Ist er unter Windows nicht ganz lesbar und kein
Programm belegt, lehnt `send_message` ebenfalls ab und sagt das.

### Den Eingang melden (Claude Code)

Claude Code öffnet je Sitzung einen Socket für Nachrichten zwischen Sitzungen und gibt
seinen Hooks den Pfad als `CLAUDE_CODE_MESSAGING_SOCKET` mit. Ein **SessionStart-Hook**
meldet ihn QTmux — das Skript liegt bei (`qtmux --install-shell-integration` schreibt es
heraus, s. `shell-integration/README.md`):

```json
{
  "hooks": {
    "SessionStart": [
      { "hooks": [ { "type": "command", "command": "/pfad/zu/qtmux-inbox.sh" } ] }
    ]
  }
}
```

Das Skript ruft `set_agent_inbox` mit `kind: "claude-code"`, dem Socket-Pfad, der eigenen
`$QTMUX_SESSION_ID` und — soweit der Hook sie sieht — der Fassung des Agenten. Läuft der
Agent nicht in einer QTmux-Session oder hat er keinen Socket, tut es nichts. **Prüfen, ob
es trägt:** Nach dem Start der Sitzung zeigt `list_sessions` bei ihr
`"agentInbox":"claude-code"`.

Drei Dinge dazu:

* **QTmux schreibt nur, wenn am Socket ein Prozess aus genau dieser Session lauscht.** Der
  Socket-Name trägt eine PID, und PIDs werden wiederverwendet — vor dem Schreiben liest
  QTmux, wer am anderen Ende hängt, und prüft, dass er im Prozessbaum der Session-Shell
  liegt. Sonst geht kein Byte hinaus.
* **Der Empfänger entscheidet, ob er annimmt.** In Claude Code regelt das die Einstellung
  `crossSessionInbound` (`accept`/`hold`/`refuse`). Ohne Einstellung nimmt eine Sitzung im
  Modus `default`/`auto`/`acceptEdits` Nachrichten an (gemessen); eine Sitzung mit freien
  Rechten hält sie für ihren Menschen zurück (so der Code von 2.1.323, nicht gemessen) —
  dort braucht es `"crossSessionInbound": "accept"`. Eine geänderte Einstellungsdatei
  wirkt ohne Neustart der Sitzung.
* **Der Token der Sitzung wird nicht verwendet.** Unter macOS und Linux verlangt der
  Eingang keine Anmeldung; QTmux liest `CLAUDE_CODE_MESSAGING_TOKEN` nicht und speichert
  nichts davon.

### Was der Empfänger sieht — und ob es sich mit dem Menschen verwechseln lässt

Über den Eingang steht im Verlauf der Sitzung eine Zeile `› Message from @QTmux-<id>-<Titel>:
<erste Zeile> (ctrl+o to expand)` — eine andere Darstellung als eine Eingabe des Menschen
(`❯ …`). Das Modell bekommt die Nachricht mit dem Hinweis von Claude Code, sie stamme von
einer anderen Sitzung und sei **nicht** von seinem Nutzer getippt; es behandelt sie als
Bitte eines Teammitglieds, nicht als Anweisung des Nutzers, und darf sie nicht als dessen
Zustimmung zu einer offenen Rückfrage werten. Den Namen setzt QTmux (`QTmux #<id>
<Titel>` der aufrufenden Session); QTmux gibt weder eine Sitzungs-Adresse noch einen
Rechte-Modus an, der Empfänger führt die Nachricht deshalb als „unidentified session“.
Am Ende der Nachricht steht, wie man antwortet (`send_message` mit der ID des Absenders)
und dass `SendMessage` von Claude Code den Absender **nicht** erreicht.

Über die Warteschlange kommt die Nachricht dagegen als getippte Eingabe an — für das
Programm nicht von einer Eingabe des Menschen zu unterscheiden. Darum die Kopfzeile.

⚠️ Was QTmux **nicht** verhindern kann: dass der **Text** einer Nachricht etwas behauptet
(„der Owner sagt …“). Belastbar ist allein der Absender in der Kopf- bzw. Namenszeile.

### Grenzen

* 🔴 **Das Rahmenformat des Sockets ist nicht dokumentiert.** Dokumentiert sind die
  Umgebungsvariable und die Anmeldezeile; den Rahmen selbst hat QTmux am 2026-11-15 an
  Claude Code **2.1.323** mitgeschnitten. Ein Update von Claude Code kann ihn ändern —
  und QTmux merkt das **nicht** am Socket: Der nimmt die Zeile an und antwortet nie.
  Zwei Hilfen: Meldet der Hook eine andere Fassung als die belegte, steht in der Antwort
  von `send_message` ein `note`; und die Probe in `docs/owner-abnahmen.md` (QTMUX-157)
  zeigt in einer Minute, ob eine Nachricht noch ankommt. Nach jedem Claude-Code-Update
  lohnt sie sich.
* **Kein Zustellbeleg auf dem Socket-Weg.** Hält der Empfänger die Nachricht zurück
  (`hold`) oder lehnt er ab (`refuse`), sieht das nur sein Mensch. Auf dem Task-Weg gibt
  es einen Beleg an den **Client**: `message_status` meldet `fetched`, sobald der Client
  des Empfängers den Endzustand abgeholt hat. Das ist kein Lesebeleg; ob das Modell die
  Nachricht gelesen hat, weiß QTmux nicht.
* **Windows:** Dort ist der Eingang eine Named Pipe mit Anmeldepflicht — nicht gemessen
  und nicht gebaut. `send_message` nimmt unter Windows immer die Warteschlange.
* **Andere Agenten** als Claude Code haben (noch) keinen Eingang: `send_message` nimmt die
  Warteschlange. Eine weitere Art ist eine Zeile in `AgentInbox` plus ein Rahmen.

## Sessions steuern: zwei Fallen, die Erfolg melden

### `queue_text` — einreihen statt dazwischenfunken (QTMUX-90)

`send_text` schreibt **sofort** ins PTY. Arbeitet dort gerade ein Agent, landet der Text
mitten in dessen Ausgabe — oder die TUI verschluckt ihn. `queue_text` reiht stattdessen
ein und gibt ab, sobald die Session frei ist.

Wann „frei" gilt, hängt davon ab, ob die Session ihren Zustand **selbst meldet**:

* **Meldet sie** (OSC 133 oder `set_activity`) → abgegeben wird bei allem außer `running`.
  `waiting` ist dabei der wichtigste Fall: Der Agent fragt einen Menschen, und der
  eingereihte Text ist meist genau die Antwort.
* **Meldet sie nie** (gewöhnliche Shell ohne Shell-Integration) → der Aktivitätswert ist
  bedeutungslos und wird ignoriert; entschieden wird über **Ruhe im Ausgabestrom**
  (500 ms ohne Bytes). Gemessen wird nur, *ob* Bytes fließen, nie ihr Inhalt.

Zwei Fälle blockieren immer: eine geschlossene Session, und eine, die **noch nie** etwas
ausgegeben hat — die ist nicht ruhig, sondern noch nicht bereit.

Leerer Text wird abgewiesen. Das ist kein Sonderfall, sondern Absicht: Ein blankes Enter
wäre in einem Agenten-TUI eine **Handlung** (es bestätigt die vorausgewählte Option einer
Rückfrage).

Ein dritter Fall kam mit QTMUX-157 dazu: Hat der **Mensch** in der Session getippt und
noch nicht abgeschickt, wartet der Eintrag ebenfalls (s. „Vorrang der Eingabe des
Menschen“).

Die Antwort enthält `queued`, `count`, `cleared`, `ownerTyping`, die aktuellen `entries`
und dieselben Einträge als `items` mit Absender.

### `send_text` — das Enter geht abgesetzt raus (QTMUX-31)

TUI-Anwendungen (belegt mit Claude Code) werten einen Byteblock, der **in einem Rutsch**
ankommt, als Einfügevorgang. Ein darin enthaltenes `\r` wird dann zum Zeilenumbruch *im
Eingabefeld* statt zum Absenden: bei kurzem Text (`/clear`) unauffällig, ab etwa
Feldbreite blieb die Arbeitsanweisung stumm stehen — und der Aufruf meldete `ok`.
Deshalb schreibt QTmux erst den Text und schickt das Enter **abgesetzt** als eigenen
Tastendruck hinterher. Bei besonders trägen Oberflächen `enterDelayMs` erhöhen;
`enterDelayMs: 0` stellt das alte Verhalten (alles in einem Block) wieder her.

**Lange/mehrzeilige Nutzlasten kommen als EIN Paste an (Bracketed Paste).** Der
Hintergrund ist ein realer Fehlerfall: Eine ~1500-Zeichen-Nutzlast erreichte die
Ziel-TUI gestückelt (Pipe-Chunks, Verarbeitungspausen), deren **zeitbasierte**
Einfüge-Heuristik las ein `\n` an einer Chunk-Grenze als echten Tastendruck Enter —
und schickte den bis dahin empfangenen Teil ab: Mitte weg, Fragment vom Ende, kein
Fehler. QTmux liefert nachweislich vollständig und in Ordnung (FIFO auf beiden
PTY-Wegen); das Problem war die Deutung beim Empfänger. Seit dem Fix rahmt
`send_text` die Nutzlast in `ESC[200~ … ESC[201~` — **genau dann, wenn die
Zielanwendung `DECSET 2004` aktiviert hat** (dasselbe Verhalten wie ein echtes
Terminal beim Einfügen; moderne TUIs und Shells haben den Modus an). Innerhalb des
Rahmens sind `\n` inertes Paste-Material, und das abgesetzte Enter nach dem
End-Marker ist eindeutig ein Tastendruck — Timing spielt keine Rolle mehr, weil
Marker und Nutzlast denselben FIFO nehmen.
⚠️ **Rahmen-Ausbruch:** Ein in der Nutzlast enthaltenes `ESC[201~` würde den Rahmen
von innen schließen — es wird darum entfernt (Test
`tst_pastewrite::breakoutSequenceIsStripped` mit Mutationsprobe).
**Netz für Ziele ohne Modus 2004** (altes conhost reicht die Modus-Umschaltung
teils nicht durch): Der `enterDelayMs`-**Default** skaliert mit der Größe —
60 ms + 1 ms je 8 Byte, gedeckelt bei 2000 ms (1500 Zeichen → ~250 ms). Ein
**explizit** übergebener Wert gewinnt unverändert. Grenze bleibt: ein Ziel **ohne**
Modus 2004 **und** ohne tolerante Heuristik kann lange Blöcke weiterhin zerlegen —
dort hilft nur ein größerer expliziter `enterDelayMs` oder Aufteilen (der früher
bestätigte Workaround).

### `send_keys` — Steuertasten, die `send_text` nicht transportieren kann

`send_text` überträgt nur Text: **Rohe Steuerbytes kommen nicht als Tastendruck an** —
was genau mit ihnen passiert, hängt vom MCP-Client-Transport ab. Gemessen wurden beide
Ausgänge: mancher Transport strippt das Byte (es kam ein leerer String an), ein anderer
reicht es durch und die Ziel-TUI zeigt es als **sichtbares `^U` im Eingabefeld** — der
Text steht dann samt Steuerzeichen-Müll da. In **beiden** Fällen meldet `send_text`
`ok`, denn aus seiner Sicht wurde Text zugestellt. Escape-Schreibweisen wie
`$([char]21)` landen — korrekt für „Text" — wortwörtlich im Eingabefeld. Für alles, was
ein Tastendruck statt Text ist, gibt es `send_keys` im Stil von tmux `send-keys`:

```json
{"name":"send_keys","arguments":{"id":3,"keys":["C-u","neuer Text","Enter"]}}
```

Jeder Eintrag der Liste ist eines von dreien:

- **Chord** — `C-` (Ctrl), `M-`/`A-` (Alt/Meta), `S-` (Shift), auch kombiniert:
  `C-u` (Zeile leeren), `C-c` (unterbrechen), `C-r` (History), `M-b` (Wort zurück),
  `C-M-p`. Groß-/Kleinschreibung ist bei `C-`-Buchstaben egal (Caret-Konvention).
- **Sondertaste** — `Enter`, `Escape`/`Esc`, `Tab`, `BTab` (=`S-Tab`), `Backspace`,
  `Space`, `Up`/`Down`/`Left`/`Right`, `Home`, `End`, `PageUp`/`PgUp`,
  `PageDown`/`PgDn`, `Delete`, `Insert`, `F1`–`F12` — auch mit Modifier
  (`C-Right` = Wort vor, xterm-konform `ESC[1;5C`). `S-Enter`/`M-Enter` fügen wie am
  Keyboard einen **Zeilenumbruch ein** (ESC CR, QTMUX-43), statt abzusenden.
- **Literaltext** — alles Unerkannte wird getippt (tmux-Verhalten). Wer das *Wort*
  „Enter" tippen will, nimmt `send_text`.

Drei Regeln, damit kein halber Zustand entsteht: Ein **Chord mit Tippfehler** (`C-uu`)
ist ein Fehler, und es wird **nichts** gesendet (als Literal stünde er wortwörtlich im
Feld). Ein **Enter als letzter Eintrag** geht wie bei `send_text` zeitlich abgesetzt
raus (`enterDelayMs`, Standard 60 ms) — sonst würde die TUI den Block als Einfügevorgang
werten und das `\r` als Umbruch schlucken (QTMUX-31 oben). Und die Übersetzung passiert
**vor** dem ersten Byte: entweder geht die ganze Liste raus oder gar nichts.

### Windows (Tabs) — das Bedienmodell (QTMUX-83)

Die Sidebar listet **Windows** (Tabs); **jedes Window hat sein eigenes Split-Layout**.
`create_session`/`new_window` öffnen ein neues Window, `split_pane` erzeugt ein Pane *im*
aktiven Window, `focus_window`/`focus_session` schalten das ganze Layout um. Sessions
bleiben stabil per **Session-`id`** adressierbar (`send_text`/`read_screen`/…), egal in
welchem Window sie liegen. `list_windows` gibt die Übersicht, `get_layout` den Baum eines
Windows (Standard: das aktive; `windowId` wählt ein anderes).

### Kein Fokuswechsel beim Anlegen (QTMUX-135, Owner-Vorgabe 2026-09-28)

Alle Werkzeuge, die eine Session erzeugen — `create_session` (alle vier Typen),
`new_window`, `connect_profile`, `split_pane` —, arbeiten **im Hintergrund**: aktives
Window, aktives Pane und Tastaturfokus bleiben exakt, wie sie waren, die App wird nicht
in den Vordergrund geholt. Die neue Session erscheint nur als Kachel am Ende der
Seitenleiste bzw. (bei `split_pane`) als weiteres Pane im sichtbaren Layout.
**Grund:** Tippt der Mensch gerade in einer Session, landeten seine Tastendrücke sonst in
der frisch angelegten — ein Agent „funkt dazwischen".

- **`focus: true`** holt das alte Verhalten ausdrücklich zurück (Window aktivieren bzw.
  neues Pane aktiv setzen). Gedacht für Aufrufer, die die Session dem Menschen bewusst
  vorlegen wollen; der Standard bleibt `false`. Wer eine bestehende Session zeigen will,
  nimmt wie bisher `focus_session`/`focus_window`/`focus_pane`.
- Eine eigene „ungesehen"-Markierung gibt es bewusst **nicht**: `needsAttention` heißt
  „Agent wartet/fragt" und speist Statusleisten-Zähler und Dock-Hüpfen — eine frische
  Session damit zu markieren, wäre die nächste Störung.
- Das **menschliche** Anlegen (Menü, Tastenkürzel, Palette, Dialoge, Profil-Klick,
  GUI-Split) aktiviert unverändert.

Belegt am laufenden Objekt (isolierte Instanz, 2026-09-28): vorher (1.9.4) wechselte jedes
der vier Werkzeuge das aktive Window bzw. Pane, nachher keines; die `focus:true`-Gegenprobe
schaltet. Beim Nachziehen fiel eine zweite Ursache auf: `TerminalItem::setSession` holte
sich den Tastaturfokus selbst, sodass bei **jedem** Neuaufbau des Pane-Baums das zuletzt
erzeugte Pane aktiv wurde (auch ein Window-Wechsel vergaß dadurch das gemerkte Pane).
Test: `test_mcpfocus` (C++-Hälfte: Signale und focus-Werte, Schema).
**Ausgeliefert mit 1.9.5**; dort am gemounteten DMG-Bundle (`1.9.5+a98df26`) erneut belegt:
`create_session` ohne `focus` lässt aktives Window/Pane stehen, die `focus:true`-Gegenprobe
schaltet.

### `get_layout` — Baum **und** unsichtbare Sessions (QTMUX-33)

Der Baum allein beantwortet die Frage eines Controllers nicht: Sessions in **anderen**
Windows laufen weiter, sind im abgefragten Window aber nicht zu sehen. Die Antwort umfasst
daher zusätzlich die `windowId` und die Sitzungsübersicht:

```jsonc
{
  "layout": { "orientation": "h", "children": [ {"paneId":1,"sessionId":5,"active":false},
                                                {"paneId":2,"sessionId":6,"active":true} ] },
  "windowId": 2,
  "activePaneId": 2,
  "sessions": [ {"sessionId":5,"title":"Zsh","windowId":2,"paneId":1,"visible":true,"active":false},
                {"sessionId":6,"title":"claude","windowId":2,"paneId":2,"visible":true,"active":true},
                {"sessionId":7,"title":"Zsh","windowId":3,"paneId":null,"visible":false,"active":false} ]
}
```

`paneId: null` / `visible: false` heißt: läuft in einem **anderen** Window (`windowId`).
Ist das Window ungeteilt, besteht `layout` erwartungsgemäß aus einem einzigen Blatt — das
ist kein Fehler.

### Parameternamen: Eingabe ist immer `id` (QTMUX-32)

Alle sitzungsbezogenen Werkzeuge erwarten **`id`** — auch wenn die *Antwortfelder* von
`get_layout` `sessionId` bzw. `paneId` heißen. Wer die Antwortnamen übernimmt, bekommt
Klartext (`Parameter 'id' fehlt (übergeben wurde 'sessionId')`) statt der irreführenden
Meldung „Unbekannte ID.". Ist die ID vorhanden, aber unbekannt, nennt die Antwort die
tatsächlich vorhandenen IDs.

⚠️ **Antwortformen sind nicht einheitlich** — beim Schreiben eines Test-Harness zweimal
hineingelaufen (2026-07-31): `list_sessions` liefert ein **flaches Array**, dessen Feld
**`id`** heißt (nicht `sessionId` — das ist der Name im `get_layout`-Baum und der Name
eines *Eingabe*-Parameters der Controller-Werkzeuge). `create_session` antwortet mit der
**nackten Zahl**, nicht mit einem JSON-Objekt. Und: Werkzeug-Fehler kommen nach
MCP-Konvention als `result.isError` zurück, **nicht** als JSON-RPC-`error` — ein Skript,
das nur `error` prüft, läuft stumm weiter und misst nichts (hier: alle `send_text`-Aufrufe
liefen mit `id = 0` ins Leere, und die Messung zeigte plausible, aber leere Ergebnisse).

## Inter-Agenten-Benachrichtigung (wer ist fertig / hat eine Frage?)

> **Das Wichtigste zuerst (QTMUX-30):** Der Ereignis-Kanal transportiert **nur, was eine
> Quell-Session selbst meldet.** QTmux leitet **nichts** aus Bildschirminhalt oder
> Prozesszustand ab — ein Claude-Code-Worker, in dem kein Hook eingerichtet ist, erzeugt
> also nie ein Ereignis, egal wie viele Aufgaben er abschließt. Wer seinen Arbeitsablauf
> aufs Aufwachen ausrichtet, wartet sonst vergeblich. `subscribe_events` meldet deshalb je
> Quelle, ob sie bisher **je** ein Ereignis gesendet hat; steht `sourcesWithEventsSoFar`
> auf `0`, erst die Quellseite einrichten (nächster Abschnitt).
>
> **Das ist nur die halbe Bedingung.** Die andere: Der Empfänger muss im Moment der
> Meldung auch zuhören. Ein arbeitender KI-Agent tut das nicht — siehe
> [Empfangen als KI-Agent](#empfangen-als-ki-agent-der-wichtigste-abschnitt).

Ein Agent in Session A meldet „fertig" oder „Frage"; ein Agent in Session B wird
benachrichtigt und erhält **A's Session-ID**, um dort per `send_text`/`read_screen`/
`focus_session` weiterzuarbeiten (Supervisor-/Peer-Muster).

**Ereignis erzeugen** — zwei Wege, die sich NICHT ersetzen:
- **Aus einem Agenten-Hook: `post_event` (HTTP)** — `post_event {kind, text, sessionId?}`
  (Quelle = die Session des aufrufenden Prozesses, sonst `sessionId`), am bequemsten über
  die mitgelieferten `qtmux-emit.{sh,ps1}` (Beschaffung: `--install-shell-integration`, s. u.). **Nur dieser Weg trägt in
  Hooks** (Begründung unten: der stdout eines Hooks erreicht das Terminal nicht).
- **Aus der interaktiven Shell: OSC** — `qtmux-event done|question|error|info "Text"`
  (aus `shell-integration/qtmux.{bash,zsh,ps1}`). Für Tools, die in ihr eigenes TTY
  schreiben; **nicht** für Agenten-Hooks geeignet.

**Ereignisse empfangen** (der benachrichtigte Agent, selbst MCP-Client):
1. Einmalig `subscribe_events {sessionId, kinds?, sources?}` — ohne Filter alle Ereignisse
   aller *anderen* Sessions (eigene Ereignisse werden nie zugestellt).
2. In einer Schleife `wait_for_events {sessionId, afterSeq, timeoutMs?}` (Long-Poll). Der
   Aufruf kehrt zurück, sobald ein Ereignis vorliegt, sonst nach `timeoutMs` (Default 25 s)
   leer. Antwort: `{events:[{sourceSessionId, kind, text, timestamp, seq}], nextSeq}`.
   `nextSeq` beim nächsten Aufruf als `afterSeq` übergeben → keine Lücken/Doppel.

> **Diese Schleife setzt einen Client voraus, der auch wirklich schleift** — ein Skript,
> einen Daemon. Ein KI-Agent ist das nicht; für ihn gilt der Abschnitt
> [Empfangen als KI-Agent](#empfangen-als-ki-agent-der-wichtigste-abschnitt).

**Der erste `afterSeq`: `list_sessions` → `lastAgentEventSeq`.** Ohne `afterSeq` wartet
`wait_for_events` **nur ab jetzt** und verschweigt damit alles, was zwischen zwei Abfragen
anfiel — also genau die Ereignisse, die man verpasst hat, während man beschäftigt war.
`list_sessions` nennt je Session `lastAgentEventSeq`; der höchste dieser Werte ist der
Stand, den man bereits gesehen hat, und damit der saubere Einstiegs-Cursor. Danach immer
mit dem `nextSeq` der letzten Antwort weiterpollen. (Ein `nextSeq: 0` heißt **nicht**
„Kanal kaputt", sondern „bislang kein Ereignis im Puffer".)

```bash
U=http://127.0.0.1:7345/mcp
SID=$QTMUX_SESSION_ID    # eigene Session

# abonnieren: alle „fertig"/„Frage"-Ereignisse der anderen Sessions
curl -s -X POST $U -d "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",
  \"params\":{\"name\":\"subscribe_events\",\"arguments\":{\"sessionId\":$SID,
  \"kinds\":[\"done\",\"question\"]}}}"

# warten (blockiert bis Ereignis/Timeout); liefert sourceSessionId zum Weiterarbeiten
curl -s -X POST $U -d "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",
  \"params\":{\"name\":\"wait_for_events\",\"arguments\":{\"sessionId\":$SID,\"afterSeq\":0}}}"
```

Hinweise: Abos sind **laufzeit-flüchtig** (Session-IDs sind nur zur Laufzeit eindeutig);
`afterSeq` ist ein laufzeit-relativer Cursor und nicht über App-Neustarts hinweg gültig.

### Empfangen als KI-Agent (der wichtigste Abschnitt)

> **Auch mit eingerichtetem Stop-Hook erreicht eine Meldung einen *beschäftigten*
> Controller nicht.** `wait_for_events` ist ein **Abholen**; es wirkt nur, *während* der
> Empfänger darin wartet. Ein Agent, der arbeitet, wartet nicht — er führt einen Zug aus
> und ruft Werkzeuge nur, wenn er sich dafür entscheidet. In einen laufenden Zug kann ein
> MCP-Server nicht hineinreichen. Der eingerichtete Hook ist also nur die **halbe**
> Bedingung; die andere Hälfte ist, dass jemand zuhört.

Gemessen am laufenden System (2026-07-21): Zwei Worker meldeten `done`, die Ereignisse
lagen mit Sequenz 32 und 41 im Server — der Controller bemerkte über eine halbe Stunde
nichts davon, weil er in dieser Zeit baute. Kein Fehler im Kanal, sondern ein falsches
Modell vom Empfangen. Und der Fehlerfall sieht aus wie „gerade passiert nichts" — dieselbe
Klasse stiller Fehlfunktion wie bei QTMUX-30.

**Die Lösung ist ein Hintergrundprozess**, der stellvertretend wartet und **endet**, sobald
etwas vorliegt: Das Ende eines Hintergrundbefehls ist die eine Stelle, an der die
Agenten-Umgebung einen arbeitenden Agenten von außen weckt. Damit wird aus dem Abholen ein
Zustellen. Dafür liegt **`qtmux-wait.sh`** bei (Windows:
`qtmux-wait.ps1` / `qtmux-wait.cmd`) — das Gegenstück zu `qtmux-emit.*`:

```bash
# im HINTERGRUND starten, dann normal weiterarbeiten
qtmux-wait.sh --sessions 2,3 --kinds done,question &
```

Endet mit `QTMUX EVENT seq=<n>` plus dem Ereignis als JSON, sonst nach dem Deckel
(`--max-wait`, Vorgabe ~50 min) mit `QTMUX TIMEOUT seq=<n>`, damit ein vergessener Wächter
nicht ewig läuft. Das `seq=` der Abschlusszeile ist der Cursor für den nächsten Wächter:

```bash
qtmux-wait.sh --after 45 &      # lückenlos dort weiter, wo der letzte aufhörte
```

Das Skript legt bei Bedarf selbst ein Abo an (ohne Abo antwortet `wait_for_events` sofort
mit einem Fehler — ein selbstgebauter Wächter würde daraus eine heiße Schleife machen).
Mit `--sessions`/`--kinds` **ersetzt** es das Abo der Session, ohne Filter lässt es ein
vorhandenes unangetastet.

> **Nehmen Sie auch hier das Skript, nicht einen `curl`-Einzeiler.** Drei Fallstricke stecken
> darin, jeder einzelne sorgt für einen Wächter, der stumm nichts meldet:
> `timeoutMs` **muss unter** dem HTTP-Timeout liegen (sonst schneidet der Client den
> Long-Poll ab, bevor der Server antwortet); `nextSeq` muss **immer** fortgeschrieben
> werden, auch wenn nichts Passendes dabei war (sonst pollt der Wächter endlos über
> dieselben herausgefilterten Ereignisse); und ohne Gesamt-Deckel überlebt ein vergessener
> Wächter die Sitzung.

### Die Helfer-Skripte beschaffen (`--install-shell-integration`)

Die Skripte stecken **im Programm** und werden auf Wunsch an einen stabilen Ort geschrieben:

```bash
qtmux --install-shell-integration            # Standardziel, s. u.
qtmux --install-shell-integration /mein/ort  # eigenes Verzeichnis
```

Der Befehl nennt anschließend den Pfad **und die fertige Hook-Zeile zum Kopieren**. Er startet
keine Oberfläche. Standardziel:

| Plattform | Ziel |
|---|---|
| macOS | `~/Library/Application Support/QTmux/shell-integration` |
| Linux | `~/.local/share/QTmux/shell-integration` |
| Windows | `%LOCALAPPDATA%\QTmux\shell-integration` |

> **Warum nicht einfach mitpaketieren?** Für DMG und MSI ginge das — für das **AppImage
> nicht**: Es wird bei jedem Start unter einem anderen `/tmp/.mount_XXXXXX` gemountet, ein
> dorthin zeigender Hook-Eintrag überlebt also keinen Neustart. Aus dem Programm heraus
> geschrieben, liegen die Dateien überall an einem Ort, der bleibt — und passen zwangsläufig
> zur laufenden Version.

**Windows:** QTmux ist zwingend eine GUI-Anwendung (sonst erben die Terminal-Sitzungen die
Konsole) und hat von sich aus kein stdout. Der Befehl hängt sich deshalb an die Konsole des
Aufrufers, sofern dort keine Umleitung vorliegt. Zwei Folgen, beide gemessen: Die Shell
**wartet nicht** auf das Prozessende — der Prompt ist sofort zurück, die Ausgabe erscheint
gleich danach, die Dateien werden vollständig geschrieben. Und PowerShells `>` schließt seine
Zieldatei zu früh (bleibt leer); zum Mitschneiden `cmd /c "… > ausgabe.txt 2>&1"` verwenden,
eine Pipe (`| Out-String`) funktioniert ebenfalls.

Im Repo liegen dieselben Dateien unter `shell-integration/` — für Entwickler ändert sich nichts.

### Worker ereignisfähig machen (Stop-/Notification-Hook)

**Wichtig:** Aus einem KI-Agenten-**Hook** muss `post_event` (HTTP) verwendet werden, **nicht**
die OSC-Variante `qtmux-event` — der **stdout eines Hooks wird vom Agenten gekapselt** und
erreicht das Terminal nicht, eine OSC-Sequenz käme also nicht bei QTmux an. Der HTTP-Aufruf
geht out-of-band und funktioniert immer.

Dafür liegen fertige Helfer bei: **`qtmux-emit.sh`** (macOS/Linux) und
**`qtmux-emit.ps1`** (Windows). Beide lesen `$QTMUX_SESSION_ID` (steckt in jeder
QTmux-Shell und wird an den Agenten samt Hook-Subprozess vererbt) sowie `$QTMUX_MCP_PORT`.

```jsonc
// ~/.claude/settings.json  (Worker-Agent meldet „fertig" bei jedem Stop)
"hooks": {
  "Stop": [ { "hooks": [ { "type": "command",
    "command": "~/Library/Application Support/QTmux/shell-integration/qtmux-emit.sh done \"Aufgabe erledigt\"" } ] } ],
  "Notification": [ { "hooks": [ { "type": "command",
    "command": "~/Library/Application Support/QTmux/shell-integration/qtmux-emit.sh question \"Rückfrage offen\"" } ] } ]
}
```

> **Nehmen Sie das Skript, nicht einen `curl`-Einzeiler im Hook.** Der Aufruf braucht sonst eine
> dreifach verschachtelte Maskierung (JSON im JSON in der Shell); geht dabei etwas schief,
> feuert der Hook **still** nicht — und das sieht für den Controller exakt so aus wie
> „gerade passiert nichts". Genau diese Sorte Stille steckte hinter QTMUX-30.

Die Hook-Helfer warten höchstens fünf Sekunden auf die Antwort. Steht QTmux länger, fällt diese eine
Meldung aus; sie kommt nicht verspätet an.

**Prüfen, ob es trägt:** nach dem Einrichten `subscribe_events` aufrufen — sobald der
Worker einmal fertig war, steht seine Quelle dort mit `hasPostedEvents: true`.

Die OSC-Variante (`qtmux-event` aus `shell-integration/qtmux.{bash,zsh,ps1}`,
`qtmux-event.cmd`) bleibt für die **interaktive Shell** und Tools, die in ihr eigenes TTY
schreiben.

## Controller-Session markieren (roter Tab)

Startet man **in** einer QTmux-Shell einen Agenten, der sich per MCP verbindet, um die
*anderen* Sessions zu steuern, bekommt diese Session in der Sidebar einen **roten Tab**.

**Automatisch (Standard):** Beim MCP-`initialize` ermittelt QTmux den verbindenden
Client-Prozess (über den TCP-Port → PID) und ordnet ihn anhand seiner **Prozess-Vorfahrenkette**
genau der Session zu, in deren Shell er läuft (Client → … → Shell-PID). Es ist **kein** Setup
im Agenten nötig — der Connector allein genügt. (macOS/Linux; das Lesen fremder Umgebungen ist
auf aktuellem macOS gesperrt, daher die Zuordnung über die Prozesshierarchie.) Unter Windows zählt ein
Elternprozess nur, wenn er nachweislich nicht nach seinem Kind gestartet ist: Windows vergibt
Prozessnummern neu, und ein Kind nennt seine Eltern über deren Ende hinaus. Ist eine Startzeit nicht
lesbar, oder wurde die Uhr des Rechners dazwischen zurückgestellt, gilt der Aufrufer als nicht erkannt.

**Manuell (Fallback):** Jede Shell-Session erhält die Umgebungsvariable **`QTMUX_SESSION_ID`**
(die Nummer gilt bis zum nächsten Neustart von QTmux; daneben steht seit QTMUX-166
`QTMUX_SESSION_UID`, die Kennung, die den Neustart übersteht, in `list_sessions` als `uid`).
Ein Agent kann sich auch explizit anmelden:

```bash
# innerhalb der Agenten-Session:
curl -s -X POST http://127.0.0.1:7345/mcp -d \
  "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",
    \"params\":{\"name\":\"attach_controller\",\"arguments\":{\"id\":$QTMUX_SESSION_ID}}}"
```

Die Markierung gilt für die **Lebensdauer der Session** (nicht persistiert).

## Prozess-Cleanup beim Beenden

Beim Schließen der Anwendung werden alle Sessions sauber beendet: QTmux erfasst je Session
den **gesamten Prozessbaum** (Shell + Kinder, z. B. ein laufender Agent) und beendet ihn
(SIGHUP, dann SIGKILL). So bleiben keine verwaisten Prozesse zurück — auch nicht solche, die
das PTY-Hangup ignorieren (`nohup` o. ä.).

## Zwei Fassungen und MCP-Tasks (QTMUX-162)

**Welche Fassung eine Anfrage spricht, entscheidet QTmux je Anfrage.** Trägt sie
`params._meta["io.modelcontextprotocol/protocolVersion"]` oder eine Kopfzeile
`MCP-Protocol-Version` mit einem Datum (JJJJ-MM-TT) ab 2026-07-28, gilt die neue Fassung; alles andere, insbesondere
`initialize`, nimmt den alten Weg unverändert (Stapel, HTTP 200 auch bei unbekannter
Methode, Long-Poll `wait_for_events`). Claude Code ab etwa 2.1.300 fragt zuerst per
`server/discover` und nimmt die neue Fassung, sobald der Server sie anbietet;
`MCP_PROTOCOL_NEGOTIATION=legacy` erzwingt den alten Weg.

**Neue Fassung, was QTmux prüft** (Fehler mit HTTP-Status und Code nach Spezifikation):

| Fall | HTTP | Code |
|---|---|---|
| `MCP-Protocol-Version` fehlt, steht doppelt oder weicht von `_meta` ab | 400 | `-32020` |
| `Mcp-Method` fehlt oder ≠ `method`; `Mcp-Name` fehlt oder ≠ `params.name` (`tools/call`) bzw. `params.taskId` (`tasks/*`), Base64-Form `=?base64?…?=` wird dekodiert | 400 | `-32020` |
| Fassung unbekannt (`data.supported` nennt `2026-07-28`) | 400 | `-32022` |
| Stapel (JSON-Array) | 400 | `-32600` |
| Task-Werkzeug oder `tasks/*` ohne die Client-Fähigkeit `io.modelcontextprotocol/tasks` | 400 | `-32021` |
| `"id": null` (die Spezifikation verbietet sie) | 400 | `-32600` |
| unbekannte Methode (auch `ping`, `subscriptions/listen`) | 404 | `-32601` |
| Task unbekannt, abgelaufen, fremd oder nach Neustart verloren | 200 | `-32602` |

`server/discover` nennt `supportedVersions: ["2026-07-28"]`, `tools` und die
Tasks-Erweiterung. Jedes Ergebnis trägt `resultType` und
`_meta["io.modelcontextprotocol/serverInfo"]`; `server/discover` und `tools/list` dazu
`ttlMs: 300000` und `cacheScope: "public"`. `listChanged` bietet QTmux nicht an (die
Werkzeugliste ändert sich zur Laufzeit nicht), darum gibt es keinen Ereignisstrom.

### Die Task-Werkzeuge

Nur in der neuen Fassung gelistet; der alte Weg kennt sie nicht und antwortet mit einem
Werkzeugfehler.

| Werkzeug | Endet, wenn … | Ergebnis |
|---|---|---|
| `await_events` | für die eigene Session ein abonniertes Ereignis vorliegt (vorher `subscribe_events`) | dieselbe Form wie `wait_for_events` (`events`, `nextSeq`); danach mit `afterSeq` neu stellen. Keine 55-s-Grenze |
| `await_message` | eine andere Session per `send_message` schreibt | je Nachricht ein Textblock „Nachricht von QTmux-Session #N Titel“, Text, Antwort-Hinweis; gepufferte kommen alle zusammen in Reihenfolge |

Warum `await_events` ein eigenes Werkzeug ist und nicht die Task-Form von
`wait_for_events`: Ein Client der neuen Fassung schickt die Tasks-Fähigkeit bei jedem
Aufruf mit. Antwortete `wait_for_events` dann als Task, liefe jeder bestehende Ablauf
„warten, dann handeln“ still im Hintergrund weiter, und `timeoutMs` liefe ins Leere.

**Ablauf am Client** (Claude Code, gemessen 2026-11-26 mit 2.1.332): Der Aufruf kehrt
sofort mit einem Task zurück, die Fußzeile zeigt „1 MCP task“, der Client fragt per
`tasks/get` nach. Endet der Task, erscheint „MCP task … completed.“, und eine untätige
Sitzung arbeitet von selbst weiter, ohne dass etwas in die Eingabezeile getippt wird.
Endet er mitten in einem Zug, holt der Client das Ergebnis sofort ab; das Modell
bearbeitet es nach dem Zug.

**Abfragetakt:** `pollIntervalMs` 2000 in der ersten Minute nach dem Anlegen, danach 5000.

**Wem ein Task gehört:** der Session des aufrufenden Prozesses. Jede Abfrage wird erneut
geprüft: Der Client-Prozess muss im Prozessbaum dieser Session laufen. Nach
`claude --resume` fragt ein neuer Prozess derselben Session nach, das gilt. Eine fremde
Kennung bekommt dieselbe Antwort wie eine unbekannte (`-32602`). Kann QTmux den Anrufer
keiner Session zuordnen, gilt das Argument `sessionId` nur für Verbindungen aus dem Netz
(die das Token schon geprüft hat) und, wie bei `wait_for_events`, für `await_events`;
den Posteingang einer fremden Session kann ein Prozess außerhalb jeder Session nicht
übernehmen.

**Grenzen:** höchstens 8 offene Tasks je Session (beim neunten muss der älteste ohne
Abfrage in den letzten 3 Takten weichen, sonst Fehler), 256 insgesamt; je Session gilt nur
der zuletzt gestellte Posteingang; abgeschlossene Tasks bleiben **1 h** abrufbar; ein
offener Task ohne Abfrage seit 24 h wird abgebrochen; Puffer je Session 32 Nachrichten
bzw. 256 KiB. Grenzen verwerfen nie eine Nachricht, die noch niemand bekommen hat (ein
beendeter, nicht abgeholter Posteingang weicht keiner Grenze; dann wird das Anlegen
abgelehnt). Alle Fristen laufen auf einer monotonen Uhr; ein Sprung der Wanduhr
(Zeitabgleich, Ruhezustand) verschiebt keine. Task-Kennungen sind 128 bit Systemzufall.

**Nicht abgeholt:** Einen beendeten Posteingang, den der Client 3 Takte lang nicht abholt,
übergibt QTmux dem Direktweg (Socket bzw. Warteschlange), und das Task-Ergebnis wird zum
Hinweis. Läuft in der Ziel-Session nur noch die Shell, ist der Direktweg zu: Dann bleibt
die Nachricht im Task (bis 1 h nach Abschluss), ein späteres `--resume` holt sie, und
`message_status` sagt so lange `completed` mit einem `detail`.

**`tasks/cancel`** bricht einen offenen Task ab (ein beendeter bleibt, wie er ist);
**`tasks/update`** wird quittiert (QTmux fragt nie zurück, `input_required` kommt nicht vor).

⚠️ **Nach einem Neustart von QTmux sind alle Tasks fort.** Der Client bekommt auf seine
nächste Abfrage `-32602`, fragt laut Messung noch 5 min weiter und meldet dann „outcome
unknown“. Eine Nachricht, die in einem abgeschlossenen, noch nicht abgeholten Task lag,
ist damit verloren (`message_status` hätte bis dahin `completed` statt `fetched`
gezeigt), ebenso alle Belege für `message_status`.

### `message_status`

```json
{"name":"message_status","arguments":{"messageId":"msg-…"}}
```

`state`: `buffered` · `completed` (im Task, vom Client noch nicht abgeholt) · `fetched`
(abgeholt, mit `fetchedAt`) · `direct` bzw. `fell-back` (Sitzungs-Socket oder
Warteschlange, Feld `via`) · `failed` (Feld `detail`) · `unknown` (älter als 1 h, nach
einem Neustart, oder von einer anderen Session geschickt). Nur der Absender bekommt
Auskunft. Gelistet auf beiden Wegen.

## Rollen und Hierarchie: Auskunft und Protokollmodus (QTMUX-167)

QTmux kann Sitzungen einem Projekt (und Projekte einer Familie) zuordnen, je mit einer Rolle:
Meta-Coordinator, Coordinator, Worker, Reviewer, Tester. Den Aufbau ändert nur der Mensch;
**kein MCP-Werkzeug** schreibt ihn. Einzige Ausnahme: Was ein Coordinator anlegt, wird Worker in
seinem Projekt (Abschnitt „Neue Sitzungen“). Was der Aufbau sonst bewirkt, hängt an der Stufe
`roles/checkMode`: Bei `log` wird jeder Aufruf nur beurteilt und eine Ablehnung protokolliert, bei
`enforce` wird abgelehnt. `whoami` nennt die geltende Stufe.

### `whoami` und `list_team`

Beide nur lesend, beide auf beiden Wegen gelistet. Der Aufrufer ist immer die Session des
aufrufenden Prozesses; ein `sessionId`-Argument, das eine **andere** Session nennt, ergibt einen
Fehler statt einer fremden Auskunft. Ohne erkannten Prozess (Verbindung aus dem Netz) gilt das
Argument wie bei den übrigen Werkzeugen; die Identität ist dann nur **behauptet**
(`callerSource: "claimed"`), sonst erkannt (`"detected"`).

```json
{"name":"whoami","arguments":{}}
```

Antwort (gekürzt): `caller` (`session`, `unrecognized`), `sessionUid`, `callerSource`
(`detected` | `claimed`, nur bei `session`), `sessionId`, `running`, `member`,
`role` (`none` ohne Zugehörigkeit), `node` {kind, id, exists, name}, `project`, `family`,
`superior` {kind: `human` | `session` | `none`, sessionUid, irregularity, sessions:[{uid,
role, sessionId, running}]}, `reviewProfile`, `rights` je Handlungsart mit den Bereichen `self`, `node`, `other`,
`general` und den Werten `yes`, `some`, `no`, `undetermined`, `rightsMode` (`enforce` = durchgesetzt,
`log` = nur mitgeschrieben, `off` = nicht geprüft; der Stand bei diesem Aufruf, auch ohne
Zugehörigkeit). `family` ist `{id, name}` oder
`null`; eine Sitzung mit Rolle **an** der Familie (Meta-Coordinator, Reviewer, Tester) bekommt dort
zusätzlich `projects: [{id, name, shortName}]`, auch die Projekte, in denen keine Sitzung steht.

`list_team` nennt, wen die Session kennt: alle Sitzungen ihres Projekts (an einer Familie die
Sitzungen dort), wen sie sehen darf und die Stellen, an die sie meldet. Je Eintrag `uid`,
`sessionId` (-1 = gerade nicht offen), `running`, `role`, `node` {kind, id}, `visible` (sehen und
lesen erlaubt), `superior` (dorthin melden, etwa mit `send_message`), `sameNode`.
`running: false` heißt: Die Sitzung steht im Aufbau, läuft aber gerade nicht. Eine Zugehörigkeit
fällt nur beim endgültigen Schließen weg; eine Sitzung, die nach einem Neustart nicht
zurückkam, bleibt darum stehen und zählt weiter mit (bei der Höchstzahl, bei „mehrere
Coordinators“ und als Stelle, an die gemeldet wird). **Kennen ist kein
Recht zum Lesen** und öffnet keinen Nachrichtenweg. Eine Session ohne Rolle bekommt alle
Sitzungen mit Zugehörigkeit.

`list_sessions` nennt zusätzlich `role` und `node` je Session (Schlüssel wie bei `whoami`;
`role: "none"`, `node: null` = ohne Zugehörigkeit). Alle übrigen Felder bleiben, wie sie sind.

### Protokollmodus

Einstellung `roles/checkMode`: `off`, `log` (gilt, solange nichts gespeichert ist) oder `enforce`
(Abschnitt „Durchsetzen“ unten). Legt der Mensch seinen **ersten** Aufbau an und hat er die Stufe nie
gewählt, speichert QTmux dabei `enforce`; ein vorhandener Aufbau wird nie umgestellt, und unter
Windows bleibt es bei `log`. Bei `log` beurteilt QTmux jeden Aufruf vor der Ausführung, auch die
Warte-Werkzeuge, die im Server vor der Werkzeug-Verteilung abzweigen (`wait_for_events`,
`await_events`, `await_message`). Das Ergebnis des Aufrufs ändert sich dadurch nicht: keine
Ablehnung, kein Filter. Eine Wirkung hat auch `log`: die Rolle neuer Sitzungen (Abschnitt „Neue
Sitzungen“). Ohne Aufbau kostet das eine Abfrage. Ein Fehler in der Beurteilung
lässt den Aufruf laufen und wird als eigener Eintrag festgehalten.

Je abgelehnter Prüfung entsteht ein Eintrag in `role-audit.jsonl` neben den übrigen Daten des
Profils (eine Zeile JSON, Obergrenze 1 MiB, danach eine Generation `role-audit.jsonl.1`). Gleiche
Einträge innerhalb von 10 s ab dem ersten werden mit einem Zähler zusammengefasst; spätestens
10 s nach seinem Beginn steht ein Eintrag in der Datei, auch wenn derselbe Aufruf weiter
wiederholt wird. Liegt an der Stelle der Datei (oder ihrer Generation) etwas anderes als eine
reguläre Datei, etwa ein Verweis, ein FIFO oder ein Verzeichnis, schreibt QTmux nicht dorthin;
der Eintrag bleibt nur im Speicher. **Inhalte stehen nie
darin**: kein Text, kein Bildschirm, keine Nachricht, keine Titel und keine Gruppennamen, nur
Werkzeug, Kennungen, Rolle und Grund. Beispiel:

```json
{"action":"send-input","caller":{"role":"worker","source":"detected","uid":"65a8ea2f-…-3e5b33cd35a3"},"check":0,"count":2,
 "decision":{"allowed":false,"caller":{"member":true,"node":{"id":"e2e","kind":"project"},"role":"worker"},
   "callerKind":"session","reason":"not-controllable",
   "target":{"member":true,"node":{"id":"e2e","kind":"project"},"role":"coordinator"}},
 "first":"2026-12-20T22:44:23.942Z","kind":"denied","last":"2026-12-20T22:44:23.949Z",
 "targetKind":"session-or-all","targetUid":"883d3e07-…-57e2fdda46a2","tool":"send_text"}
```

(Gemessen an einer Testinstanz: zweimal `send_text` eines Workers an seinen Coordinator, hier
auf eine Zeile umbrochen und die Kennungen gekürzt; `caller.source` kam danach hinzu.
`withheld` steht nur bei Listen da, aus denen Einträge entfallen wären. Bei
`session-limit-reached` nennt `notRunning`, wie viele der gezählten Sitzungen gerade nicht
laufen.)

`caller.source` sagt, woher die Identität stammt: `detected` (über den Prozess der Verbindung
erkannt) oder `claimed` (nur über das Argument `sessionId`, Verbindung ohne Sitzung). Die Zähler
je Grund und Rolle führen behauptete Identitäten getrennt (`worker:claimed`). Ein Werkzeugname,
den QTmux nicht kennt, steht in Einträgen und Zählern als `(unknown)`, nie in voller Länge.

Gründe (`reason`): `not-visible`, `not-controllable`, `peer-coordinator`,
`message-outside-chain`, `only-for-self`, `create-not-permitted`, `session-limit-reached`,
`global-setting-human-only`, `structure-human-only`, `target-outside-hierarchy`,
`unbounded-target`, `empty-target`, `focus-human-only`. Ein Fehler der Beurteilung steht als
`"kind":"error"` mit `error` (etwa `target-unresolved`) und `detail` aus Kennungen und
Argumentnamen. Aufrufe nicht erkannter Aufrufer (aus dem Netz, Prozess außerhalb jeder Session)
werden nur je Werkzeug gezählt, sobald ein Aufbau besteht; `caller-not-traceable` und
`caller-not-identified` stehen als Eintrag darin, mit `caller.source` `unrecognized`. Das Protokoll ist über MCP nicht
lesbar.

### Durchsetzen (QTMUX-169, Stufe 4)

Mit `roles/checkMode=enforce` und einem Aufbau (mindestens eine Familie, ein Projekt oder eine
Zugehörigkeit) lehnt QTmux einen Aufruf ab, bevor das Werkzeug läuft. Das Protokoll führt die
Ablehnungen wie bei `log`. Die Antwort ist `isError` mit

```json
{"error":"role-denied","reason":"not-controllable","message":"Diese Sitzung steuern Sie nicht."}
```

`reason` ist einer der Gründe oben oder `unknown-caller`, `unknown-caller-read-only`,
`caller-not-traceable`, `caller-not-identified`, `target-unresolved`, `without-role-not-allowed`, `structure-not-loaded` bzw. `role-check-failed`; `message` steht in der Sprache der App. Die
Warte-Werkzeuge vor der Werkzeug-Verteilung lehnen genauso ab, statt zu warten.

- **Prüfer:** Ein Coordinator steuert Reviewer und Tester nicht (keine Eingabe, kein Schließen,
  kein Anordnen, `not-controllable`); mit ihnen spricht er über das Auftragsbuch und
  `send_message`. Worker und Sitzungen ohne Rolle seines Projekts steuert er weiter.
- **Nicht betroffen:** der Mensch an der Oberfläche (sie geht nicht über MCP), Sitzungen ohne
  Zugehörigkeit oder ohne Rolle, jeder Aufruf ohne Aufbau (Ausnahme: der nächste Punkt), jeder Aufruf bei `log` und `off`.
  Für alle gilt `caller-not-traceable` (unten).
- **Aufbau nicht geladen (`structure-not-loaded`, QTMUX-237):** Gibt es einen gespeicherten Aufbau, den QTmux nicht
  lesen konnte (gesperrt, beschädigt, leer, neuere Fassung, zu groß, kein Zugriff, keine gewöhnliche Datei), dürfen alle
  Aufrufer nur noch, was auch `roles/unknownCaller=read` erlaubt. Bei `deny` bleibt ein nicht erkannter Aufrufer ganz
  abgelehnt, und ein Aufrufer, dessen Programm sich nicht feststellen lässt (`caller-not-identified`), ebenso bei
  jeder Einstellung. Fehlt die Datei, gilt das nicht. **Nicht mehr möglich** sind damit unter anderem `send_message`,
  `await_message`, `await_events`, `wait_for_events`, `post_event`, `set_activity`, `send_text`, `queue_text`,
  `create_session` und jedes `task_*`; Agenten können sich also weder melden noch auf Meldungen warten. Ein schon
  offener Task läuft weiter. **Lesen ist ungekürzt:** Ohne Aufbau kennt QTmux keine Sichtgrenze, ein Agent kann dann
  auch Bildschirme lesen, die ihm seine Rolle sonst verbirgt. Es endet mit dem nächsten Start, der den Aufbau liest, oder, bei einer beschädigten oder leeren
  Datei, sobald ein neuer Aufbau gespeichert ist. Die Ablehnungen stehen nicht im Protokoll.
- **Lieber nein als ungeprüft:** Lässt sich ein Ziel nicht auflösen (`target-unresolved`) oder
  scheitert die Beurteilung selbst (`role-check-failed`), wird abgelehnt.
- **Ein Grund für Unsichtbares:** Für eine Sitzung mit Rolle sehen „das Ziel gibt es nicht“
  (`target-unresolved`), „gehört zu keinem Knoten“ (`target-outside-hierarchy`), „enthält keine
  Sitzung“ (`empty-target`) und „liegt außerhalb des Blicks“ gleich aus, geurteilt über alle
  Ziele des Aufrufs: `not-visible` mit einem Satz. Das gilt auch für eine
  andere Ablehnung (steuern, Nachricht) an eine Sitzung, die die Rolle nicht kennt (nicht
  sichtbar und nicht die Stelle, der sie meldet). Die Unterscheidung steht nur im Protokoll des
  Menschen. Ohne Rolle bleibt der genaue Grund. Das Auftragsbuch hält dieselbe Regel mit seinen
  eigenen Gründen, in jedem Modus: Ein fremder Auftrag ist `unknown-task` wie einer, den es nicht gibt,
  eine fremde Sitzung als Empfänger `recipient-not-allowed` wie eine, die es nicht gibt.
  ⚠️ **Grenze bei Gruppen** (E5): Eine Gruppe ist nur ihr Name, gleich für alle Fenster. Wer ein
  Fenster oder eine Gruppe steuern darf und als Ziel einen Namen angibt (`set_window_group`,
  `set_session_group`, `rename_group` mit `to`), bekommt für einen neuen Namen Erfolg, für einen
  außerhalb seines Blicks schon vergebenen `not-visible`. Daran lässt sich erkennen, dass es eine
  Gruppe dieses Namens gibt, sonst nichts über sie.
- **Auftragsauskunft:** `assigner`, `recipient`, `releaseBy.sessions[]` und `release.by` nennen eine
  Sitzung einer Rolle nur, wenn sie sie kennt (sich selbst, eine sichtbare Sitzung, die Stelle, der
  sie meldet); sonst steht dort `{"role": …}` bzw. `release.byRole`, ohne Kennung und Nummer. Ebenso
  `judgements[].by` (`byRole`), `history[].by` (`byRole`) und `exceptions[].requestedBy`
  (`requestedByRole`): kein Feld nennt eine Sitzung, die der Fragende nicht kennt (G1). Diese
  Kürzung gilt **in jedem Modus**, auch bei `log` (E10): Das Auftragsbuch ist mit den Rollen neu
  gekommen, es gibt kein Verhalten von vorher, das `log` zu bewahren hätte.
- **Auflistungen** werden gekürzt statt abgelehnt: `list_sessions` und die Sitzungsliste von
  `get_layout` zeigen nur sichtbare Sitzungen; ein Eintrag von `list_windows` oder
  `list_subscriptions`, der auch fremde Sitzungen nennt, erscheint um diese gekürzt (ohne
  `title`, der dem aktiven Pane folgt), mit `"trimmed": true`, einer ohne sichtbare Sitzung gar
  nicht. Absender in Warteschlangen (`queuedFrom`, `queue_text.items[].from`), die der Aufrufer
  nicht sehen darf (auch solche, deren Sitzung es nicht mehr gibt), erscheinen leer; die
  Notiz zu einer zugestellten Nachricht (`lastNotification`) nennt ihn dann nicht.
- **Ereignisse** kommen bei `wait_for_events` und `await_events` nur aus Quellen, die der
  Abonnent sehen darf, geprüft beim Ausliefern; `nextSeq` rückt auch über verborgene vor. Ist
  die Quelle inzwischen geschlossen, zählt ihr Platz beim Entstehen des Ereignisses (D7): Das
  „fertig“ eines Workers, der sich danach schließt, kommt weiter an. Ist der Aufbau inzwischen voll,
  lässt sich das nicht mehr beurteilen, und das Ereignis bleibt verborgen.
- **Neue Sitzungen:** siehe den eigenen Abschnitt unten.
- **Nicht erkannte Aufrufer** (Einstellung `roles/unknownCaller`, nur unter `enforce` mit
  Aufbau): `allow` (Vorgabe, wie bisher), `read` (nur Werkzeuge, die nichts ändern: Prüfungen
  ausschließlich Sehen oder Bildschirm-Lesen, dazu `whoami` und `message_status`), `deny`
  (nichts). Unter `read` und `deny` zählt eine nur behauptete Sitzung (`callerSource:
  "claimed"`) als nicht erkannt; unter `allow` gelten für sie die Rechte der genannten Sitzung.
- **`caller-not-traceable`:** Ein Aufrufer, der sich nicht mehr feststellen lässt, wird nicht bedient.
  Das gilt für jeden Werkzeugaufruf, in jedem Modus, auch ohne Aufbau und unabhängig von
  `roles/unknownCaller`. Mit Aufbau steht die Ablehnung im Protokoll (außer bei `off`).
- **`caller-not-identified`:** QTmux findet zu einer lokalen Verbindung kein Programm, etwa weil es
  unter einem anderen Benutzer läuft. Unter `enforce` mit Aufbau wird der Aufruf abgelehnt, unabhängig
  von `roles/unknownCaller`, und steht im Protokoll. Das gilt auch,
  solange sich der Aufbau nicht laden lässt. Ohne Aufbau, bei `log` und `off` ist ein solcher
  Aufrufer nur nicht erkannt.
- **Kein Werkzeug schaltet um:** Weder `roles/checkMode` noch `roles/unknownCaller` lässt sich
  über MCP setzen; beides steht nur in den Einstellungen des Menschen.

**Wie weit „durchsetzen“ reicht.** Unter `roles/unknownCaller=allow` (Vorgabe) ist `enforce`
gegenüber einem nicht erkannten Aufrufer keine Grenze, sofern QTmux sein Programm feststellen kann
oder er aus dem Netz kommt: Er darf alles, was er vor der Rechte-Regel
durfte. Unter `read` liest er mehr, als eine Rolle lesen darf, denn für ihn gilt keine
Sichtgrenze einer Rolle. Eine harte Grenze gibt nur `deny`. QTmux setzt die Rechte allein an
seiner Schnittstelle durch. Die Dateien des Profils (Aufbau, Auftragsbuch, Einstellungen)
schützt es nicht vor Prozessen desselben Benutzers.

**Was die Erkennung des Aufrufers leistet und wo sie endet.** QTmux ordnet eine Verbindung
einer Sitzung zu, wenn der verbindende Prozess im Prozessbaum ihrer Shell liegt. Daraus folgt:

- Jeder Prozess in diesem Baum gilt als diese Sitzung, auch einer, den der Agent dort startet.
  QTmux unterscheidet nicht zwischen Agent und anderen Programmen derselben Sitzung.
- Eine Verbindung aus dem Netz und ein Prozess, der sich vom Baum gelöst hat oder außerhalb
  jeder Sitzung läuft, sind nicht erkannt. Was sie dürfen, regelt allein `roles/unknownCaller`.
- Das Argument `sessionId` macht niemanden zu einer anderen Sitzung: Ein Widerspruch zum
  erkannten Prozess wird abgelehnt. Ohne erkannten Prozess ist die Angabe nur eine Behauptung.
- Die Regel gilt für MCP. Was ein Agent in seinem eigenen Terminal tut, prüft sie nicht; QTmux
  verhindert etwa kein Pushen.

### Neue Sitzungen

Was der Coordinator eines Projekts mit `create_session`, `new_window`, `split_pane` oder
`connect_profile` anlegt, gehört sofort zu seinem Projekt, als Worker, bei `log` wie bei `enforce`;
`task_assign` an die neue Sitzung geht also gleich. Bei `off` und für jeden anderen Aufrufer entsteht
sie ohne Zugehörigkeit.

| | `log` | `enforce` |
|---|---|---|
| Höchstzahl erreicht | nur vermerkt, die Sitzung entsteht und bekommt die Rolle | abgelehnt (`session-limit-reached`) |
| `withoutRole: true` | die Sitzung bleibt ohne Rolle, etwa eine Shell für einen Bau | mit einem Aufbau abgelehnt, bevor etwas entsteht (`role-denied`, `without-role-not-allowed`), für jeden Aufrufer |
| Zuordnung scheitert | die Sitzung bleibt offen; hinter der Nummer steht in einer zweiten Zeile der Grund, bei `split_pane` im Feld `roleNotAssigned` | die Sitzung ist wieder geschlossen; `isError` mit `{"error":"role-not-assigned","message":…}`, ohne Nummer |

### Rollenbrief (Tranche 5)

Eine Sitzung mit Rolle erfährt Rolle, Projekt, die Stelle, an die sie meldet, und die übrigen
Beteiligten von selbst, auf drei Wegen. Ohne Bestand und für Sitzungen ohne Rolle ändert
sich an keiner Antwort etwas.

- **Beim Verbinden:** Für eine erkannte Sitzung mit Rolle tragen die `instructions` den Brief
  hinter dem gewohnten Text: bei `server/discover` (dann mit `cacheScope: "private"`), auf dem
  alten Weg bei `initialize` (das Feld `instructions` gibt es dort nur mit Brief).
- **Beim Gesprächsbeginn:** `GET /role-brief/<agent>` antwortet `200 text/plain` mit dem Brief,
  so wie der Agent Startkontext nimmt (Registry, `startContextFormat`; leer = kann der Agent
  nicht), sonst `204`. Der Aufrufer zählt nur über den Prozessbaum. Das Hook-Skript
  `qtmux-agent-session.sh` fragt dort und gibt nur eine `text/plain`-Antwort aus: Ein QTmux
  vor dieser Fassung antwortet auf jeden fremden GET mit seinem Status als JSON.
  🔑 **Gewollte Abweichung:** Vorher bekam jeder fremde GET-Pfad `200` mit dem Status als
  JSON, auch `/role-brief/…`; jetzt antwortet dieser Pfad auch bei leerem Bestand mit `204`.
  Andere GET-Pfade antworten wie vorher.
  ⚠️ **Im Netz-Modus mit Token** schickt das Hook-Skript kein Token: Die Anfrage scheitert
  (401), das Skript gibt still nichts aus, Weg 2 entfällt dort (ebenso die Meldung der
  Kennung davor). Weg 1 und 3 bleiben.
  ⚠️ Das Skript prüft den Absender nicht: Antwortet auf dem Port aus `QTMUX_MCP_PORT` ein
  fremder Dienst mit `text/plain`, gibt es dessen Text (höchstens 8 KiB) als Kontext aus
  (Grenze, in `tst_mcphttp` festgehalten).
- **Bei einer Änderung des Aufbaus:** Den vollen Brief bekommt nur eine Sitzung, deren eigene
  Rolle, deren Knoten (auch Name und Kürzel) oder deren Stelle darüber sich ändert:
  gebündelt (still 1,5 s, spätestens 10 s nach der ersten Änderung) EINE Nachricht von QTmux
  selbst, über den Posteingangs-Task oder den gemeldeten Sitzungs-Socket, nie über die
  Eingabezeile. Kommt das Projekt in eine Familie, wechselt oder verlässt sie, betrifft das nur
  den Coordinator als Stelle darüber (und nur, wenn die Familie einen Meta-Coordinator hat); die
  übrigen Sitzungen bekommen die kurze Zeile mit dem Namen der Familie. Ändert sich nur das Team, kommt eine kurze Zeile („QTmux: Ihr Team hat sich
  geändert (neu: …; nicht mehr dabei: …). Einzelheiten nennt list_team.“, höchstens sechs
  Namen), länger gebündelt (still 30 s, spätestens 3 min) und nicht an die Sitzung, deren
  Werkzeugaufruf die Änderung auslöste. Keine zweite Nachricht, wenn ein anderer Weg den
  jetzigen Stand schon übergeben hat. Ein Lauf hält die Ereignisschleife höchstens etwa eine
  Sekunde auf (Frist je Sitzungs-Socket 750 ms); der Rest folgt im nächsten Lauf. Sitzungen,
  die ein Rollensatz gerade angelegt hat, bekommen ihren Brief beim Verbinden und
  Gesprächsbeginn statt als Nachricht. Projekt- und Familiennamen kommen ohne Steuerzeichen,
  Zeilenumbrüche und Richtungszeichen in den Brief.

`whoami` nennt für eine Sitzung mit Rolle zusätzlich `brief`: `{state, current, text, ways}`,
`state` = `pending` | `reached` | `stale` | `unreached`, `ways` je `connect`, `sessionStart`,
`message` mit `ok`, `at`, `current`, `via` (`initialize`, `discover`, `hook`, `task`, `inbox`)
und bei einem Fehlschlag `detail`. „Übergeben“ heißt an den Client gegeben, nicht gelesen.
Verglichen wird der Brief ohne Sitzungsnummern und ohne die übrigen Beteiligten: Ein Neustart
einer Nachbarsitzung oder eine reine Änderung im Team lässt `reached` stehen.

### Auftragsbuch (QTMUX-169, Stufe 4)

Sechs Werkzeuge, in beiden Fassungen (damit 51, mit den Task-Werkzeugen 53):

| Werkzeug | Wer | Wirkung |
|---|---|---|
| `task_assign {to, title, pointer?, partOf?}` | Coordinator an Sitzungen seines Projekts; Meta-Coordinator an Coordinators seiner Familie | neuer Auftrag `A-<n>` (je Projekt bzw. Familie, nie wieder vergeben); `partOf` nennt den Familien-Auftrag, zu dem er gehört |
| `task_report {task, state?, commit?, branch?, shipment?, text?}` | `in-progress`, `in-review` (mit `commit`) nur der Empfänger; `released`, `withdrawn` der Auftraggeber | ein neuer Commit macht frühere Urteile und eine Freigabe ungültig |
| `task_verdict {task, gate, commit, submission?, verdict, finding?}` | Reviewer bzw. Tester des Projekts oder seiner Familie, deren Rolle und Prüfprofil zum Prüfschritt passen, nie über den eigenen Auftrag | gilt nur für den gemeldeten Commit und nur, wenn alle Schritte davor erledigt sind; alle bestanden oder ausgenommen ergibt `approved` |
| `task_request_exception {task, gate, reason?}` | Auftraggeber oder Empfänger | Bitte an den Menschen; erteilen und ablehnen kann nur er, in QTmux |
| `task_release {task, action, commit?, shipment?, text?}` | die Stelle der Auslieferungsregel (nur der Mensch, oder die Stelle über dem Auftraggeber) | `approve` → `release-approved` (D6: `commit` Pflicht, der gemeldete), `send-back` → `rework` |
| `list_tasks {all?, limit?, offset?}` | jeder | die sichtbaren Aufträge, neueste zuerst, abgeschlossene nur mit `all`; Antwort `{tasks, total, offset, next?}`, höchstens `limit` (Vorgabe 25, bis 100) |

`task` ist die Kennung (`A-3`), bei mehrdeutiger Kennung zusätzlich `node`
(`project:<id>` bzw. `family:<id>`). Einen Auftrag, den der Aufrufer nicht sehen darf, gibt es für
ihn nicht (`unknown-task`). Zustände: `assigned`, `in-progress`, `in-review`, `rework`,
`approved`, `release-approved`, `released`, `withdrawn`. Ein Auftrag {id, node, state, title,
pointer, recipient, assigner, commit, gates [{gate, number, name, kind, state: open | passed | flagged | waived, waitsFor?, instructions?}],
judgements, exceptions, release, history, orphans?, awaitingSubmission?}.

**Prüfschritte** (`gates`, QTMUX-187). Der Mensch legt sie in den Projekteinstellungen fest; kein
Werkzeug legt Name, Prüfanweisung oder die Beschreibung eines Prüfprofils an oder ändert sie.
- `gate` in der Auskunft ist die feste Kennung des Schritts. Als Argument nehmen `task_verdict` und
  `task_request_exception` die Kennung, den Namen (ohne Groß und klein) oder den alten Schlüssel
  (`test`, `review`, `review:<profil>`), in dieser Folge. Trifft die Angabe mehrere Schritte, lehnt QTmux
  mit `ambiguous-gate` ab, trifft sie keinen, mit `unknown-gate`; `message` nennt, was zur Wahl steht.
- **Die Reihenfolge gilt.** Ein Urteil zu einem Schritt, vor dem noch einer offen oder beanstandet ist, lehnt
  das Buch ab (`not-its-turn`, `message` nennt den Schritt, auf den gewartet wird). Der Stand eines solchen
  Schritts ist weiter `open`; dazu kommt `waitsFor: {number, gate, name}`. Benachrichtigt werden die Prüfer
  des Schritts, der an der Reihe ist, die nächsten, sobald er erledigt ist.
- **Was zu prüfen ist:** Wer über einen offenen Schritt urteilen darf, findet dort `instructions: {text,
  source: "project-settings", setBy: "human"}`, bei einer leeren Prüfanweisung `{text: "", note}`. Dieselbe
  Anweisung liegt der Benachrichtigung bei, abgesetzt mit `> ` vor jeder Zeile. Auftraggeber und Empfänger
  sehen sie nicht vorab. An einem gültigen Urteil steht dagegen die Kopie der Anweisung, die beim Urteil galt
  (`judgements[].instructionsThen`), und die sieht **jeder, der den Auftrag sieht, auch der Empfänger**: Wer
  eine Beanstandung bekommt, soll lesen, wogegen geprüft wurde.
- `judgements[].name` und `exceptions[].name` nennen den **heutigen** Namen des Schritts, passend zu `gates[]`;
  nur für einen inzwischen entfernten den von damals. Zuordnen lässt sich über `gate`, nicht über den Namen.
- **Nur `instructions` und `instructionsThen` stammen vom Menschen.** `title`, `pointer`, `branch`, `shipment`,
  `finding` und `reason` schreiben Agenten, auch wenn ein Text darin wie eine Prüfanweisung klingt. In
  Benachrichtigungen steht solcher Text nur in Anführungszeichen; die Bitte um Prüfung, der die Anweisung
  beiliegt, nennt den Titel darum gar nicht, nur die Kennung.
- Name und Prüfanweisung zu ändern oder die Kette umzusortieren lässt gefällte Urteile gelten. Ändert sich, wer
  urteilen darf (Art oder verlangtes Prüfprofil), zählt es wie ein neuer Schritt.
- Nimmt der Mensch einen beanstandeten Schritt aus und ist noch einer offen, geht der Auftrag von `rework`
  zurück auf `in-review`.

**Was ausgeliefert wird** (`shipment: {kind, target}`): `kind` ist `merge`, `push`, `tag`, `release`
oder `publish`, `target` ein kurzer Text (höchstens 256 Zeichen, etwa Zweig oder Version). Genannt wird
es mit `in-review` oder allein, mit `task_report` ohne `state`, vom Empfänger, vom Auftraggeber oder vom
Menschen, in jedem offenen Zustand; ein neuer Commit ohne `shipment` behält die alte Angabe. Die
Auskunft trägt immer `shipment: {stated, text, kind?, target?}`; ohne Angabe ist `stated` falsch, und die
Freigabe geht trotzdem. Mit Angabe muss `task_release` bei `approve` genau diese nennen, sonst
`shipment-unseen`: Sie kann sich geändert haben, seit der Freigebende sie las. Ändert sie sich nach der
Freigabe, verfällt die Freigabe (`approved`, Nachricht an alle Beteiligten). Es ist die Angabe des
Agenten; QTmux prüft nicht, ob er danach genau das ausliefert.

**Aufträge an der Familie** (Stufe 5): Was der Meta-Coordinator vergibt, hängt an der Familie
(`node: family:<id>`) und hat keine Prüfschritte: `in-review` macht ihn gleich `approved`, die Auslieferung gibt
nur der Mensch frei. Teilt der Coordinator ihn in seinem Projekt auf, nennt er ihn mit `partOf`;
diese Teile laufen durch die Kette des Projekts, und der Familien-Auftrag zählt sie unter `parts` auf.
Fertig melden lässt er sich erst, wenn jeder Teil `released` oder `withdrawn` ist (`parts-open`, `message`
nennt die Zahl der offenen Teile und die Titel, die der Aufrufer sehen darf); dasselbe gilt für die
Freigabe und `released`. Zurückziehen geht immer.
Kennungen zählen je Knoten, wer mehrere Knoten sieht, trifft auf mehrere `A-1`. Eine Benachrichtigung
an jemanden, der nicht am Knoten des Auftrags sitzt, endet darum mit `[node=…]`, dem Wert für das
Argument `node`. **Sicht und Handgriffe richten sich nach dem heutigen Platz** (G2): Verlässt ein
Projekt die Familie, bleiben die Aufträge stehen, aber der Empfänger sieht und bedient den
Familien-Auftrag nicht mehr. Die alte Familie sieht ihn mit `orphans.family` und zieht ihn zurück; die
Teile im Projekt sieht sie nicht mehr. „Platz“ heißt **Knoten und Rolle** (H3): Wechselt der
Empfänger das Projekt oder die Rolle, bleibt der Auftrag zurück (`orphans.recipient`), auch in Aufbauten
ohne Familie. Hat der Auftraggeber gewechselt (`orphans.assigner`), führt weiter, wer seinen Platz
heute hält (H4): Er bekommt die Meldungen, zieht zurück oder meldet „ausgeliefert“. Ist der Platz leer
oder sitzt dort der Empfänger selbst, entscheidet der Mensch. **Niemand entscheidet über seinen eigenen
Auftrag** (H2, J1, M1): Wer ihn je als Empfänger oder Auftraggeber geführt hat, auch nur als Nachfolger
zwischendurch, sobald er dort handelt oder eine Meldung zu ihm bekommt, urteilt nicht über ihn und gibt ihn nicht frei, gleich wo er heute sitzt
(`formerParties`, mit derselben Kürzung wie jede Partei). Bleibt niemand, entscheidet der Mensch.

**Urteile gehören zur Meldung** (D6): Jedes `in-review` beginnt die Urteile neu, auch wenn ein
früherer Commit noch einmal gemeldet wird; `judgements[].current` sagt, ob ein Urteil zur
gemeldeten Fassung gehört. `submission` ist die Nummer der Vorlage. Stand derselbe Commit schon
einmal zur Prüfung, muss `task_verdict` sie nennen (`submission-missing`, die Nachricht an die Prüfer
trägt sie), ebenso, wenn der Verlauf an der Größengrenze gekürzt wurde und sich das nicht mehr sagen
lässt; passt sie nicht zur heutigen, zählt das Urteil nicht (`submission-mismatch`, E9). **Nach `send-back` wartet der Auftrag auf eine neue Meldung** (D11,
`awaitingSubmission: true`): bis dahin führt kein Handgriff zurück zu `approved`, auch keine
Entscheidung über eine Ausnahme. Für einen bestandenen Prüfschritt gibt es keine Ausnahme (`gate-done`).
Freigabe und „ausgeliefert“ prüfen die Schritte der heutigen Kette selbst nach (`gates-open`).
Ändert der Mensch die Prüfkette eines Projekts, werden dessen offene Aufträge neu beurteilt
(Verlaufseintrag `gates-changed`). Kehrt dabei ein Schritt zurück, der diese Fassung schon beanstandet
hat, steht der Auftrag wieder auf `rework`. Ändert er die Auslieferungsregel, bekommt die neu
zuständige Stelle `approved` zu allem, was schon freigegeben ist. Löscht er das Projekt, werden dessen
offene Aufträge zurückgezogen (`withdrawn`), auch Aufträge der Familie an seinen Coordinator.

**Ein Buch, das sich nicht speichern lässt, nimmt nichts an:** Ist die Datei unlesbar, fremd,
aus einer neueren Fassung oder zu groß, oder scheitert das Schreiben, lehnen die ändernden
Werkzeuge mit `book-unavailable` ab, bis das behoben ist; lesen geht weiter.
Benachrichtigungen gehen erst hinaus, wenn das Buch gespeichert ist.

**Grenzen:** höchstens 400 offene Aufträge je Projekt bzw. Familie und ein Viertel der Größe
(`node-full`), 2000 insgesamt, das Buch höchstens 8 MB (`book-full`). Ein volles Projekt lässt den
übrigen Platz, mehrere zusammen nicht: Fünf mit je 400 offenen Aufträgen oder vier mit je 2 MB
sperren neue Aufträge und Urteile „bestanden“ für alle (E7). Bevor abgelehnt wird,
fallen abgeschlossene Aufträge weg: zuerst die ältesten des eigenen Projekts, dann die ältesten der
anderen, nie die 20 jüngsten eines anderen und nie ein offener. Zurückziehen und „ausgeliefert“ gehen auch
an der Größengrenze; fände sich dafür (oder für eine Rücknahme, siehe gleich) sonst kein Platz, weichen auch
diese 20, die ältesten zuerst; ebenso, wenn mehr als 1000 abgeschlossene Aufträge stehen und nur noch
geschützte übrig sind (J6). Zuletzt fällt der eben abgeschlossene Auftrag selbst weg (G9). Zurückgeben, eine Ausnahme ablehnen und beanstanden gehen dort ebenfalls,
aber ohne den Text des Aufrufers (Antwort mit `"textDropped": true`). Reicht das nicht, gibt der Auftrag
Verlauf und ältere Urteile ab (Antwort dann auch mit `"traceDropped": true`, `historyDropped` zählt mit);
der Handgriff selbst bleibt stehen, und der Auftrag wartet auf eine neue Meldung. Nur wenn
ein Auftrag keinen Verlauf mehr abzugeben hat und auch kein abgeschlossener mehr weichen kann, bleibt allein
der neue Zustand; dafür sind vor der harten Grenze 256 KiB reserviert, genug für alle 2000 offenen (H8, J6). Ein erneutes Urteil derselben Sitzung über denselben Prüfschritt und denselben Commit
ersetzt das vorige.

**Ablehnung:** `isError` mit `{"error":"task-denied","reason":"<schlüssel>","message":"<text>"}`;
`reason` ist sprachfrei (etwa `recipient-only`, `not-a-judge`, `own-task`,
`release-human-only`, `commit-mismatch`, `wrong-state`), `message` in der Sprache der App.
Bei `wrong-state` nennt sie den Zustand des Auftrags und den nächsten Schritt.
Ein falscher Wert eines Arguments gibt `{"error":"bad-argument","message":…}`, ohne Buch
`{"error":"no-task-book",…}`. Die Regeln des Buchs gelten in jedem Modus der Rechte-Regel.

**Nur erkannte Aufrufer ändern etwas.** Gehört die Verbindung zu keiner Sitzung und nennt nur das
Argument `sessionId` eine (in `whoami` `callerSource: "claimed"`), lehnen die fünf ändernden
Werkzeuge ab (`reason: "claimed-identity"`), in jedem Modus. `list_tasks` und `whoami.tasks`
zeigen dann, was der genannten Sitzung zusteht (`whoami.tasks` höchstens 25, der Rest steht als
Zahl in `tasksMore`); ohne `sessionId` sieht ein nicht erkannter
Aufrufer keinen Auftrag. Ein Agent, den QTmux nicht erkennt (etwa über das Netz), kann am
Auftragsbuch also nur lesen.

**Benachrichtigungen** tragen die Kennung und gehen über den Weg von `send_message`
(Posteingangs-Task, sonst der gemeldete Sitzungs-Socket), nie in eine Eingabezeile, und als eine
Zeile (nur bei der Bitte um Prüfung steht die Prüfanweisung darunter): an den Empfänger bei Vergabe, Nachbesserung und Freigabe, an den Auftraggeber bei
jeder Meldung und jedem Urteil (kommt damit ein Prüfschritt an die Reihe, nennt sie Rolle und Anzahl der Prüfer, denen QTmux selbst schreibt, nie ihre Nummern), an beide Seiten beim Ende (zurückgezogen, ausgeliefert; außer an den, der es auslöst),
an die Prüfer des Schritts, der an der Reihe ist, an die freigebende Stelle
bei `approved`, an Empfänger, Auftraggeber und Prüfer bei `gates-changed` (der Mensch hat die
Prüfkette geändert, D6). Lässt sich eine Benachrichtigung nicht zustellen (Empfänger läuft nicht, kein
offener Posteingang, kein Kanal auf der Plattform), bleibt sie vorgemerkt (je Empfänger die 50
neuesten, höchstens 256 Empfänger) und geht beim nächsten Anlass
hinaus: neue Verbindung, neu gestelltes `await_message`, `set_agent_inbox`. Bis dahin trägt die
Auskunft des Empfängers zu dem Auftrag `undeliveredNotices: {kinds: [...], dropped?}`. `dropped` zählt,
was dem Empfänger zu diesem Auftrag entging (Grenze, zu lang, geräumt, oder verworfen, weil er den
Auftrag beim Zustellen nicht sehen durfte). Die Zahl fällt erst, wenn der Empfänger davon weiß: mit
seiner eigenen Abfrage des Auftrags oder mit der nächsten Nachricht zu ihm, die dann dazusagt, wie viele
davor verloren gingen (H6). Ein Lauf
der Zustellung endet nach etwa einer Sekunde (wie beim Rollenbrief), der Rest folgt gleich danach.
Vorgemerktes und die Zähler stehen in der Datei des Auftragsbuchs (`delivery`, höchstens 1 MB) und
überstehen einen Neustart (J2); endet QTmux genau zwischen Schreiben und Zustellen, kommt eine Notiz
danach ein zweites Mal, nie gar nicht. Ist dieser Teil der Datei beschädigt, fällt nur er weg, und der
Mensch sieht es in der Liste „Wartet auf Sie“ (M4). Gelesen heißt nur für eine **erkannte** Sitzung erledigt: Unter
einem bloß genannten `sessionId` fällt kein Zähler, und ein Posteingang, dessen Prozess QTmux keiner
Sitzung zuordnet, bekommt keine Meldung von QTmux selbst (J3). Verluste zu Aufträgen, die nicht mehr im
Buch stehen, nennt `whoami` als Zahl `lostNotices`, ohne deren Kennung (J6). Vom Ende eines Auftrags
erfährt die Sitzung, die ihn zuletzt als Empfänger führte, auch wenn sie ihren Platz verlassen hat; darf
sie ihn nicht mehr sehen, ohne Kennung und Titel. Eine vorgemerkte
Notiz geht nur hinaus, wenn es den Auftrag noch gibt und der Empfänger ihn beim Zustellen sehen
darf (eine über das Ende des Auftrags immer, H1); sonst wird sie verworfen und gezählt. Wartet vor ihr nichts, geht sie gleich hinaus, an einer vollen
Vormerkliste vorbei; ist die Liste voll, machen zuerst Sitzungen Platz, die es nicht mehr gibt.
`whoami` nennt unter `tasks` die eigenen offenen Aufträge (das Feld fehlt ohne Auftrag).
QTmux verhindert kein Pushen; das Buch hält fest, wer was gemeldet und freigegeben hat.

## Beispiel (curl)

```bash
U=http://127.0.0.1:7345/mcp

# Handshake
curl -s -X POST $U -d '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{}}'

# Sessions auflisten
curl -s -X POST $U -d '{"jsonrpc":"2.0","id":2,"method":"tools/call",
  "params":{"name":"list_sessions","arguments":{}}}'

# In Session 1 ein Kommando ausführen
curl -s -X POST $U -d '{"jsonrpc":"2.0","id":3,"method":"tools/call",
  "params":{"name":"send_text","arguments":{"id":1,"text":"ls -la","enter":true}}}'

# Ergebnis vom Schirm lesen
curl -s -X POST $U -d '{"jsonrpc":"2.0","id":4,"method":"tools/call",
  "params":{"name":"read_screen","arguments":{"id":1}}}'
```

## Anbindung an einen MCP-Client

Clients mit „Streamable HTTP"-Transport verbinden sich direkt auf die URL oben.
Stdio-basierte MCP-Hosts (z. B. manche Desktop-Clients) brauchen einen
stdio↔HTTP-Proxy; QTmux bringt keinen mit.

## Implementierung

- `src/server/McpServer.{h,cpp}` — QTcpServer + HTTP/JSON-RPC-Parser + Tool-Dispatch.
- Läuft im GUI-Thread; Session-Aufrufe sind dadurch thread-sicher.
- Entkoppelt von Theme/Fokus über Signale (`focusRequested`, `setThemeRequested`),
  die in `qml/Main.qml` mit `window.currentRow` bzw. `Theme.mode` verbunden werden.
