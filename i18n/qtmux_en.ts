<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="en_US">
<context>
    <name>AgentInbox</name>
    <message>
        <location filename="../src/core/AgentInbox.cpp" line="17"/>
        <source>Unbekannte Art „%1“ (bekannt: claude-code).</source>
        <translation>Unknown kind “%1” (known: claude-code).</translation>
    </message>
    <message>
        <location filename="../src/core/AgentInbox.cpp" line="20"/>
        <source>Die Adresse fehlt.</source>
        <translation>The address is missing.</translation>
    </message>
    <message>
        <location filename="../src/core/AgentInbox.cpp" line="23"/>
        <source>Die Adresse enthält Steuerzeichen.</source>
        <translation>The address contains control characters.</translation>
    </message>
    <message>
        <location filename="../src/core/AgentInbox.cpp" line="26"/>
        <source>Die Adresse muss ein absoluter Pfad auf einen Unix-Socket sein.</source>
        <translation>The address must be an absolute path to a Unix socket.</translation>
    </message>
    <message>
        <location filename="../src/core/AgentInbox.cpp" line="29"/>
        <source>Die Adresse muss auf „.sock“ enden.</source>
        <translation>The address must end in “.sock”.</translation>
    </message>
    <message>
        <location filename="../src/core/AgentInbox.cpp" line="32"/>
        <source>Die Adresse darf kein „..“ enthalten.</source>
        <translation>The address must not contain “..”.</translation>
    </message>
    <message>
        <location filename="../src/core/AgentInbox.cpp" line="35"/>
        <source>Die Adresse ist zu lang für einen Unix-Socket (höchstens 103 Bytes).</source>
        <translation>The address is too long for a Unix socket (103 bytes at most).</translation>
    </message>
    <message>
        <location filename="../src/server/AgentInboxClient.cpp" line="49"/>
        <source>Der Nachrichten-Eingang wird auf dieser Plattform nicht unterstützt.</source>
        <translation>The message inbox is not supported on this platform.</translation>
    </message>
    <message>
        <location filename="../src/server/AgentInboxClient.cpp" line="53"/>
        <source>Interner Fehler: Der Rahmen ist keine vollständige Zeile.</source>
        <translation>Internal error: the frame is not a complete line.</translation>
    </message>
    <message>
        <location filename="../src/server/AgentInboxClient.cpp" line="62"/>
        <source>Der Socket existiert nicht (mehr) — der Agent ist vermutlich beendet.</source>
        <translation>The socket does not exist (any more) — the agent has probably exited.</translation>
    </message>
    <message>
        <location filename="../src/server/AgentInboxClient.cpp" line="66"/>
        <source>Unter der gemeldeten Adresse liegt kein Socket.</source>
        <translation>There is no socket at the reported address.</translation>
    </message>
    <message>
        <location filename="../src/server/AgentInboxClient.cpp" line="70"/>
        <source>Der Socket gehört einem anderen Benutzer.</source>
        <translation>The socket belongs to another user.</translation>
    </message>
    <message>
        <location filename="../src/server/AgentInboxClient.cpp" line="81"/>
        <source>Verbinden fehlgeschlagen: %1</source>
        <translation>Connecting failed: %1</translation>
    </message>
    <message>
        <location filename="../src/server/AgentInboxClient.cpp" line="87"/>
        <source>Wer am Socket lauscht, ließ sich nicht feststellen — nichts gesendet.</source>
        <translation>Could not determine who is listening on the socket — nothing sent.</translation>
    </message>
    <message>
        <location filename="../src/server/AgentInboxClient.cpp" line="92"/>
        <source>Am Socket lauscht ein Prozess (PID %1), der nicht zu dieser Session gehört — nichts gesendet.</source>
        <translation>A process (PID %1) that does not belong to this session is listening on the socket — nothing sent.</translation>
    </message>
    <message>
        <location filename="../src/server/AgentInboxClient.cpp" line="100"/>
        <location filename="../src/server/AgentInboxClient.cpp" line="110"/>
        <source>Schreiben fehlgeschlagen: %1</source>
        <translation>Writing failed: %1</translation>
    </message>
    <message>
        <location filename="../src/server/AgentInboxClient.cpp" line="107"/>
        <source>Zeitüberschreitung — der Empfänger liest nicht</source>
        <translation>timed out — the receiver is not reading</translation>
    </message>
</context>
<context>
    <name>CatAgenten</name>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="16"/>
        <source>Agenten &amp; MCP</source>
        <translation>Agents &amp; MCP</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="17"/>
        <source>Steuerung durch KI-Agenten und Benachrichtigungen zwischen Sitzungen.</source>
        <translation>Control by AI agents and notifications between sessions.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="81"/>
        <source>fertig</source>
        <translation>done</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="82"/>
        <source>Frage</source>
        <translation>question</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="83"/>
        <source>Fehler</source>
        <translation>error</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="94"/>
        <source>Wiederherstellung</source>
        <translation>Restore</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="96"/>
        <source>Agenten beim Start wiederherstellen</source>
        <translation>Restore agents on start</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="97"/>
        <source>Setzt in jedem Pane den zuletzt erkannten Agenten erneut ab, sobald die Shell bereit ist. Es wird ausschließlich ein bekannter Agent gestartet — beliebige Befehle laufen nicht automatisch los.</source>
        <translation>Re-runs the last detected agent in every pane as soon as the shell is ready. Only a known agent is started — arbitrary commands are never run automatically.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="112"/>
        <source>Unterhaltung fortsetzen</source>
        <translation>Continue conversation</translation>
    </message>
    <message>
        <source>Vorübergehend deaktiviert: Das Fortsetzen arbeitete nicht zuverlässig und wird überarbeitet. Wiederhergestellte Agenten starten mit einer frischen Unterhaltung — im gespeicherten Arbeitsverzeichnis.</source>
        <translation type="vanished">Temporarily disabled: resuming did not work reliably and is being reworked. Restored agents start with a fresh conversation — in the saved working directory.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="350"/>
        <source>MCP-Server aktiv</source>
        <translation>MCP server active</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="353"/>
        <source>Erreichbar unter %1:%2. Der Secrets-Vault ist über MCP bewusst NICHT erreichbar, und die Einstellungen dieser Gruppe lassen sich über MCP nicht ändern.</source>
        <translation>Reachable at %1:%2. The secrets vault is deliberately NOT exposed via MCP, and the settings in this group cannot be changed via MCP.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="390"/>
        <source>Im Netzwerk erreichbar</source>
        <translation>Reachable over the network</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="392"/>
        <source>Vorgegeben durch QTMUX_MCP_BIND — diese Einstellung wirkt gerade nicht.</source>
        <translation>Set by QTMUX_MCP_BIND — this setting has no effect right now.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="395"/>
        <source>Andere Rechner können QTmux fernsteuern. Über MCP lässt sich beliebiger Text in laufende Terminals schreiben, deshalb ist das Token Pflicht. Zusätzlich auf Netzebene einschränken (macOS: pf, s. tools/pf/).</source>
        <translation>Other machines can remote-control QTmux. MCP can type arbitrary text into running terminals, which is why the token is mandatory. Restrict it at the network level as well (macOS: pf, see tools/pf/).</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="399"/>
        <source>Aus: nur Programme auf diesem Rechner (127.0.0.1) — das ist die Vorgabe und braucht kein Token.</source>
        <translation>Off: only programs on this machine (127.0.0.1) — this is the default and needs no token.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="408"/>
        <source>Bind-Adresse</source>
        <translation>Bind address</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="411"/>
        <source>127.0.0.1 = nur dieser Rechner · 0.0.0.0 = alle Schnittstellen · oder eine bestimmte Adresse wie 192.168.0.10. QTMUX_MCP_BIND hat Vorrang.</source>
        <translation>127.0.0.1 = this machine only · 0.0.0.0 = all interfaces · or a specific address such as 192.168.0.10. QTMUX_MCP_BIND takes precedence.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="430"/>
        <source>Zugriffs-Token</source>
        <translation>Access token</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="432"/>
        <source>Kommt aus QTMUX_MCP_TOKEN — hier nicht änderbar.</source>
        <translation>Comes from QTMUX_MCP_TOKEN — cannot be changed here.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="434"/>
        <source>Clients schicken es als Kopfzeile „Authorization: Bearer &lt;token&gt;“; ohne gültiges Token antwortet der Server mit 401.</source>
        <translation>Clients send it as an “Authorization: Bearer &lt;token&gt;” header; without a valid token the server replies 401.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="437"/>
        <source>Wird erst geprüft, wenn der Server im Netzwerk erreichbar ist. Lokale Clients brauchen keins.</source>
        <translation>Only checked once the server is reachable over the network. Local clients need none.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="447"/>
        <source>kein Token</source>
        <translation>no token</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="451"/>
        <source>Verbergen</source>
        <translation>Hide</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="451"/>
        <source>Anzeigen</source>
        <translation>Show</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="457"/>
        <source>Kopieren</source>
        <translation>Copy</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="463"/>
        <source>Neu erzeugen</source>
        <translation>Generate new</translation>
    </message>
    <message>
        <source>Hört ausschließlich auf 127.0.0.1; der Secrets-Vault ist über MCP bewusst NICHT erreichbar.</source>
        <translation type="vanished">Listens on 127.0.0.1 only; the secrets vault is deliberately NOT reachable via MCP.</translation>
    </message>
    <message>
        <source>Hängt das Fortsetzungs-Argument des Agenten an (z. B. --continue), sodass er die vorherige Unterhaltung weiterführt. Nur bei Agenten, die das können; ohne vorherige Unterhaltung meldet der Agent einen Fehler.</source>
        <translation type="vanished">Appends the agent&apos;s continuation argument (e.g. --continue) so it picks up the previous conversation. Only for agents that support it; without a previous conversation the agent reports an error.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="133"/>
        <source>Gar nicht</source>
        <translation>Not at all</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="133"/>
        <source>Jüngste im Verzeichnis</source>
        <translation>Most recent in directory</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="134"/>
        <source>Auswahl beim Start</source>
        <translation>Pick at startup</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="134"/>
        <source>Gemeldete Sitzung</source>
        <translation>Reported session</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="115"/>
        <source>Der Agent nimmt die JÜNGSTE Unterhaltung seines Arbeitsverzeichnisses. Richtig, solange dort nur ein Agent arbeitet — laufen mehrere im selben Ordner, bekommen sie alle dieselbe.</source>
        <translation>The agent picks the MOST RECENT conversation in its working directory. Correct as long as only one agent works there — if several run in the same folder, they all get the same one.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="118"/>
        <source>Der Agent öffnet beim Start seine eigene Auswahlliste; Sie entscheiden je Pane. Es wird nichts geraten, kostet aber einen Klick. Derzeit bietet nur Claude Code eine solche Liste an.</source>
        <translation>The agent opens its own picker at startup; you decide per pane. Nothing is guessed, but it costs a click. Currently only Claude Code offers such a list.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="121"/>
        <source>Genau die Unterhaltung dieses Panes, auch bei mehreren Agenten im selben Ordner eindeutig. QTmux gibt die Kennung beim Start vor, wo der Agent das kann (derzeit Claude Code). Ändert sie sich im Agenten (/resume, /clear), muss er sie melden (MCP-Werkzeug set_agent_session). Ohne bekannte Kennung startet der Agent frisch.</source>
        <translation>Exactly the conversation of this pane, unambiguous even with several agents in the same folder. QTmux sets the identifier at start where the agent supports it (currently Claude Code). If it changes inside the agent (/resume, /clear), the agent has to report it (MCP tool set_agent_session). Without a known identifier the agent starts fresh.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="126"/>
        <source>Der Agent startet mit einer frischen Unterhaltung.</source>
        <translation>The agent starts with a fresh conversation.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="149"/>
        <source>Überwachung</source>
        <translation>Monitoring</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="157"/>
        <source>Stillstand melden</source>
        <translation>Report stalls</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="158"/>
        <source>Zeigt ein Agent „arbeitet“, steht sein Bildschirm aber so lange still, fordert die Session Aufmerksamkeit an — ein lebender Agent zählt seine Uhr jede Sekunde hoch, auch während ein Befehl ohne Ausgabe läuft. Typische Ursache: ein verdeckter Systemdialog. Erkannt werden nur Agenten mit bekanntem Arbeits-Merkmal (derzeit Claude Code).</source>
        <translation>If an agent shows that it is working but its screen stays frozen for this long, the session requests attention — a live agent counts its clock up every second, even while a command runs without output. Typical cause: a hidden system dialog. Only agents with a known working marker are detected (currently Claude Code).</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="166"/>
        <source>Aus</source>
        <translation>Off</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="166"/>
        <source>nach %1 min</source>
        <translation>after %1 min</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="179"/>
        <source>Benachrichtigungen</source>
        <translation>Notifications</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="181"/>
        <source>Zeile = Empfänger, Spalte = Quelle. Ein Häkchen bedeutet: der Empfänger wird über Ereignisse der Quelle benachrichtigt. Agenten abonnieren sich meist selbst per MCP (subscribe_events).</source>
        <translation>Row = receiver, column = source. A check means the receiver is notified about the source&apos;s events. Agents usually subscribe themselves via MCP (subscribe_events).</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="231"/>
        <source>Arten</source>
        <translation>Types</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="338"/>
        <source>Keine Sessions geöffnet.</source>
        <translation>No sessions open.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="348"/>
        <source>Agenten-Steuerung (MCP)</source>
        <translation>Agent control (MCP)</translation>
    </message>
    <message>
        <source>MCP-Server aktiv (nur 127.0.0.1)</source>
        <translation type="vanished">MCP server enabled (127.0.0.1 only)</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="363"/>
        <source>Port</source>
        <translation>Port</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="368"/>
        <source>Wird gespeichert und beim nächsten Start verwendet; die Umgebungsvariable QTMUX_MCP_PORT hat Vorrang.</source>
        <translation>Stored and used on the next start; the QTMUX_MCP_PORT environment variable takes precedence.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="379"/>
        <location filename="../qml/prefs/CatAgenten.qml" line="422"/>
        <source>Übernehmen</source>
        <translation>Apply</translation>
    </message>
    <message>
        <source>Nur 127.0.0.1 · Vault nicht über MCP erreichbar. Wird gespeichert und beim nächsten Start verwendet; QTMUX_MCP_PORT hat Vorrang.</source>
        <translation type="vanished">127.0.0.1 only · Vault not reachable via MCP. Saved and used on next start; QTMUX_MCP_PORT takes precedence.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="479"/>
        <source>Bitte einen Port zwischen 1024 und 65535 angeben.</source>
        <translation>Please enter a port between 1024 and 65535.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAgenten.qml" line="485"/>
        <source>Port %1 ließ sich nicht öffnen (belegt?). Server ist aus.</source>
        <translation>Port %1 could not be opened (already in use?). Server is off.</translation>
    </message>
</context>
<context>
    <name>CatAllgemein</name>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="12"/>
        <source>Allgemein</source>
        <translation>General</translation>
    </message>
    <message>
        <source>Sprache, Erscheinungs-Modus und Verhalten beim Beenden.</source>
        <translation type="vanished">Language, appearance mode and quit behavior.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="21"/>
        <source>Design</source>
        <translation>Theme</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="24"/>
        <source>Wie System</source>
        <translation>Follow System</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="24"/>
        <source>Hell</source>
        <translation>Light</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="24"/>
        <source>Dunkel</source>
        <translation>Dark</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="30"/>
        <source>Sprache</source>
        <translation>Language</translation>
    </message>
    <message>
        <source>Fenster</source>
        <translation type="vanished">Window</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="95"/>
        <source>Vor dem Beenden nachfragen</source>
        <translation>Ask before quitting</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="96"/>
        <source>Beenden schließt alle Sitzungen samt laufender Prozesse.</source>
        <translation>Quitting closes all sessions along with their running processes.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="62"/>
        <source>Sessions beim Start wiederherstellen</source>
        <translation>Restore sessions on start</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="13"/>
        <source>Sprache, Erscheinungs-Modus und Verhalten beim Start und Beenden.</source>
        <translation>Language, appearance mode and behaviour on start and quit.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="19"/>
        <source>Sprache &amp; Design</source>
        <translation>Language &amp; appearance</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="22"/>
        <source>„Wie System“ folgt der Einstellung des Betriebssystems.</source>
        <translation>“Follow system” follows the operating system setting.</translation>
    </message>
    <message>
        <source>Wirkt sofort; das native macOS-App-Menü folgt erst nach einem Neustart.</source>
        <translation type="vanished">Takes effect immediately; the native macOS app menu follows after a restart.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="39"/>
        <source>Wirkt sofort, auch im macOS-Programm-Menü.</source>
        <translation>Takes effect immediately, including the macOS application menu.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="57"/>
        <source>Start &amp; Beenden</source>
        <translation>Start &amp; quit</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="65"/>
        <source>QTmux startet mit einer einzelnen, leeren Session. Der zuletzt gespeicherte Stand bleibt erhalten — er wird beim Beenden nicht überschrieben und ist wieder da, sobald hier erneut wiederhergestellt wird.</source>
        <translation>QTmux starts with a single, empty session. The last saved state is kept — it is not overwritten on quit and returns as soon as restoring is enabled here again.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="77"/>
        <source>Gar nicht</source>
        <translation>Not at all</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="77"/>
        <source>Ohne Verlauf</source>
        <translation>Without history</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="77"/>
        <source>Alles</source>
        <translation>Everything</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="83"/>
        <source>Agenten in den Panes</source>
        <translation>Agents in the panes</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="84"/>
        <source>Ob die Agenten dabei erneut starten und ihre Unterhaltung fortsetzen, steht unter „Agenten &amp; MCP“.</source>
        <translation>Whether those agents restart and resume their conversation is set under “Agents &amp; MCP”.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="103"/>
        <source>Quake-Modus</source>
        <translation>Quake mode</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="105"/>
        <source>Globaler Hotkey Strg+^ blendet QTmux überall ein und aus.</source>
        <translation>Global hotkey Ctrl+^ shows and hides QTmux from anywhere.</translation>
    </message>
    <message>
        <source>Jetzt nach Updates suchen</source>
        <translation type="vanished">Check for updates now</translation>
    </message>
    <message>
        <source>Netzwerk-Proxy</source>
        <translation type="vanished">Network proxy</translation>
    </message>
    <message>
        <source>Proxy für die Update-Prüfung</source>
        <translation type="vanished">Proxy for update checks</translation>
    </message>
    <message>
        <source>„System“ übernimmt, was das Betriebssystem vorgibt — im Firmennetz meist das Richtige, ohne dass Sie etwas eintragen müssen. „Direkt“ umgeht den Proxy bewusst; das hilft, wenn eine hinterlegte Konfigurationsdatei nicht erreichbar ist. „Manuell“ nutzt die Angaben darunter.</source>
        <translation type="vanished">“System” uses whatever the operating system provides — usually the right thing on a corporate network, with nothing to type in. “Direct” deliberately bypasses the proxy, which helps when a configured auto-config file is unreachable. “Manual” uses the settings below.</translation>
    </message>
    <message>
        <source>System</source>
        <translation type="vanished">System</translation>
    </message>
    <message>
        <source>Direkt</source>
        <translation type="vanished">Direct</translation>
    </message>
    <message>
        <source>Manuell</source>
        <translation type="vanished">Manual</translation>
    </message>
    <message>
        <source>Proxy-Adresse</source>
        <translation type="vanished">Proxy address</translation>
    </message>
    <message>
        <source>Nur für „Manuell“. Host und Port des Proxys, dazu die Art der Verbindung.</source>
        <translation type="vanished">For “Manual” only. Host and port of the proxy, plus the connection type.</translation>
    </message>
    <message>
        <source>HTTP</source>
        <translation type="vanished">HTTP</translation>
    </message>
    <message>
        <source>SOCKS5</source>
        <translation type="vanished">SOCKS5</translation>
    </message>
    <message>
        <source>proxy.firma.local</source>
        <translation type="vanished">proxy.company.local</translation>
    </message>
    <message>
        <source>Port</source>
        <translation type="vanished">Port</translation>
    </message>
    <message>
        <source>Benutzername</source>
        <translation type="vanished">User name</translation>
    </message>
    <message>
        <source>Optional. Verlangt der Proxy eine Anmeldung, wird beim nächsten Versuch nach dem Passwort gefragt. Das Passwort wird ausschließlich für die laufende Sitzung im Arbeitsspeicher gehalten — es landet weder in den Einstellungen noch in einer Exportdatei. Der Benutzername wird gespeichert, aber nicht mitexportiert.</source>
        <translation type="vanished">Optional. If the proxy requires authentication, you will be asked for the password on the next attempt. The password is kept in memory for the current session only — it goes neither into the settings nor into an export file. The user name is stored, but never exported.</translation>
    </message>
    <message>
        <source>Benutzername, ggf. mit Domäne</source>
        <translation type="vanished">User name, with domain if required</translation>
    </message>
    <message>
        <source>Anmeldedaten dieser Sitzung verwerfen</source>
        <translation type="vanished">Discard this session’s credentials</translation>
    </message>
    <message>
        <source>Für diese Sitzung liegt ein Passwort im Arbeitsspeicher.</source>
        <translation type="vanished">A password is held in memory for this session.</translation>
    </message>
    <message>
        <source>Zurzeit ist kein Passwort gespeichert.</source>
        <translation type="vanished">No password is currently stored.</translation>
    </message>
    <message>
        <source>Verwerfen</source>
        <translation type="vanished">Discard</translation>
    </message>
    <message>
        <source>QTmux startet mit einer einzelnen, leeren Session. Der zuletzt gespeicherte Stand bleibt dabei erhalten — er wird beim Beenden nicht überschrieben und ist wieder da, sobald hier erneut wiederhergestellt wird.</source>
        <translation type="vanished">QTmux starts with a single, empty session. The last saved state is kept — it is not overwritten on exit and returns as soon as you choose to restore again.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="69"/>
        <source>Fenster, Panes und deren Arbeitsverzeichnisse kommen zurück, die Terminals starten aber leer. Der gespeicherte Verlauf bleibt liegen und wird bei „Alles“ wieder angezeigt.</source>
        <translation>Windows, panes and their working directories return, but the terminals start empty. The saved history is kept and is shown again with “Everything”.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="72"/>
        <source>Fenster, Panes und Arbeitsverzeichnisse kommen zurück, dazu der farbige Verlauf jedes Panes.</source>
        <translation>Windows, panes and working directories return, along with each pane’s colored history.</translation>
    </message>
    <message>
        <source>Ob die Agenten in den Panes dabei erneut starten, steht unter „Agenten &amp; MCP“.</source>
        <translation type="vanished">Whether the agents inside the panes start again is configured under “Agents &amp; MCP”.</translation>
    </message>
    <message>
        <source>Quake-Modus: per globalem Hotkey ein-/ausblenden</source>
        <translation type="vanished">Quake mode: toggle via global hotkey</translation>
    </message>
    <message>
        <source>Globaler Hotkey: Strg+^ (blendet QTmux überall ein/aus)</source>
        <translation type="vanished">Global hotkey: Ctrl+` (toggles QTmux from anywhere)</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="106"/>
        <source>Derzeit nur unter macOS verfügbar.</source>
        <translation>Currently available on macOS only.</translation>
    </message>
    <message>
        <source>Aktualisierung</source>
        <translation type="vanished">Updates</translation>
    </message>
    <message>
        <source>Beim Start automatisch nach Updates suchen</source>
        <translation type="vanished">Check for updates automatically at startup</translation>
    </message>
    <message>
        <source>Höchstens einmal am Tag und still: Gibt es nichts Neues oder ist der Server nicht erreichbar, passiert gar nichts. Über das Hilfe-Menü lässt sich jederzeit von Hand suchen.</source>
        <translation type="vanished">At most once a day and silently: if there is nothing new, or the server cannot be reached, nothing happens at all. You can always check manually from the Help menu.</translation>
    </message>
    <message>
        <source>Jetzt suchen</source>
        <translation type="vanished">Check now</translation>
    </message>
    <message>
        <source>Installiert ist Version %1.</source>
        <translation type="vanished">Installed version is %1.</translation>
    </message>
    <message>
        <source>Suchen …</source>
        <translation type="obsolete">Search …</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="125"/>
        <source>Energie</source>
        <translation>Power</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="127"/>
        <source>Ruhezustand verhindern, solange Agenten arbeiten</source>
        <translation>Prevent sleep while agents are working</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="129"/>
        <source>Der Rechner bleibt wach, solange mindestens eine Session „beschäftigt“ meldet — und nur dann. Wartet ein Agent auf eine Antwort von Ihnen, darf der Rechner schlafen. Der Bildschirm wird nicht wachgehalten.</source>
        <translation>The computer stays awake while at least one session reports “busy” — and only then. If an agent is waiting for your answer, the computer may sleep. The display is not kept awake.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="133"/>
        <source>Auf dieser Plattform noch nicht verfügbar.</source>
        <translation>Not available on this platform yet.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="143"/>
        <source>Zustand</source>
        <translation>State</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="145"/>
        <source>Aktiv — der Ruhezustand ist gerade gesperrt.</source>
        <translation>Active — sleep is currently blocked.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatAllgemein.qml" line="146"/>
        <source>Zurzeit nicht gesperrt: keine Session arbeitet.</source>
        <translation>Not blocked right now: no session is working.</translation>
    </message>
</context>
<context>
    <name>CatEingabe</name>
    <message>
        <source>Eingabe</source>
        <translation type="vanished">Input</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatEingabe.qml" line="9"/>
        <source>Eingabe &amp; Zwischenablage</source>
        <translation>Input &amp; Clipboard</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatEingabe.qml" line="10"/>
        <source>Auswahl und Zwischenablage.</source>
        <translation>Selection and clipboard.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatEingabe.qml" line="16"/>
        <source>Zwischenablage</source>
        <translation>Clipboard</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatEingabe.qml" line="18"/>
        <source>Auswahl automatisch kopieren</source>
        <translation>Copy on select</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatEingabe.qml" line="19"/>
        <source>PuTTY-Stil: markierter Text landet sofort in der Zwischenablage.</source>
        <translation>PuTTY style: selected text goes to the clipboard right away.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatEingabe.qml" line="26"/>
        <source>Rechtsklick fügt ein</source>
        <translation>Right-click pastes</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatEingabe.qml" line="27"/>
        <source>Statt des Kontextmenüs — dieses erreichen Sie dann über die Menüleiste.</source>
        <translation>Instead of the context menu — you can still reach it from the menu bar.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatEingabe.qml" line="34"/>
        <source>Vor mehrzeiligem Einfügen warnen</source>
        <translation>Warn before multiline paste</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatEingabe.qml" line="35"/>
        <source>Mehrere Zeilen wirken in einer Shell wie mehrere abgeschickte Befehle.</source>
        <translation>In a shell, multiple lines act like multiple submitted commands.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatEingabe.qml" line="42"/>
        <source>Programme dürfen die Zwischenablage füllen</source>
        <translation>Programs may set the clipboard</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatEingabe.qml" line="43"/>
        <source>Der einzige Weg für Text aus einer SSH-Sitzung, einem Container oder einer Oberfläche mit eigener Auswahl. Auslesen bleibt immer verwehrt.</source>
        <translation>The only way to get text out of an SSH session, a container, or an interface with its own selection. Reading it back is always denied.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatEingabe.qml" line="56"/>
        <source>Maus</source>
        <translation>Mouse</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatEingabe.qml" line="58"/>
        <source>Mausrad in Vollbild-Anwendungen</source>
        <translation>Mouse wheel in full-screen applications</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatEingabe.qml" line="59"/>
        <source>Vollbild-Anwendungen zeichnen ihren Verlauf selbst; der Verlauf von QTmux bleibt dort leer, das Rad hat also nichts zu scrollen. Es kann nur wirken, wenn QTmux daraus eine Taste macht, mit der die Anwendung selbst scrollt. „Nur auf Anforderung“ tut das ausschließlich, wenn die Anwendung es verlangt; „Immer“ deckt zusätzlich Anzeigeprogramme wie less und man ab, bewegt in vim aber den Cursor statt zu scrollen. Für erkannte Agenten mit bekannter Scroll-Taste — etwa Codex — wirkt das Rad unabhängig davon.</source>
        <translation>Full-screen applications draw their own history; QTmux’s own scrollback stays empty there, so the wheel has nothing to scroll. It can only work if QTmux turns the wheel into a key the application itself scrolls with. “On request only” does that exclusively when the application asks for it; “Always” additionally covers pagers such as less and man, but moves the cursor in vim instead of scrolling. For recognised agents with a known scroll key — Codex, for example — the wheel works regardless.</translation>
    </message>
    <message>
        <source>Vollbild-Anwendungen (Agenten, less, vim) zeichnen ihren Verlauf selbst — der Verlauf von QTmux ist dort leer. Greift die Anwendung die Maus nicht, kann das Rad nur wirken, wenn QTmux daraus Pfeiltasten macht. „Nur auf Anforderung“ tut das ausschließlich, wenn die Anwendung es verlangt (Codex tut das); „Immer“ deckt zusätzlich Anzeigeprogramme wie less und man ab, bewegt in vim aber den Cursor statt zu scrollen.</source>
        <translation type="vanished">Full-screen applications (agents, less, vim) draw their own history — QTmux’s own scrollback is empty while they run. If such an application does not grab the mouse, the wheel can only do something when QTmux turns it into arrow keys. “Only when requested” does that solely when the application asks for it (Codex does); “Always” additionally covers pagers such as less and man, but in vim it moves the cursor instead of scrolling.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatEingabe.qml" line="67"/>
        <source>Nur auf Anforderung</source>
        <translation>Only when requested</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatEingabe.qml" line="67"/>
        <source>Immer</source>
        <translation>Always</translation>
    </message>
</context>
<context>
    <name>CatErscheinungsbild</name>
    <message>
        <location filename="../qml/prefs/CatErscheinungsbild.qml" line="13"/>
        <source>Erscheinungsbild</source>
        <translation>Appearance</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatErscheinungsbild.qml" line="14"/>
        <source>Farbschemata für Dunkel und Hell. Das aktive Schema färbt die gesamte App.</source>
        <translation>Color schemes for dark and light. The active scheme colors the entire app.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatErscheinungsbild.qml" line="39"/>
        <source>Farbschemata</source>
        <translation>Colour schemes</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatErscheinungsbild.qml" line="43"/>
        <source>Farbschema (Dunkel)</source>
        <translation>Color scheme (dark)</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatErscheinungsbild.qml" line="44"/>
        <source>Gilt im Dunkel-Modus — für Terminal UND App-Chrome.</source>
        <translation>Applies in dark mode — to the terminal AND the app chrome.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatErscheinungsbild.qml" line="53"/>
        <source>Importieren …</source>
        <translation>Import …</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatErscheinungsbild.qml" line="59"/>
        <source>Farben (Dunkel)</source>
        <translation>Colours (dark)</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatErscheinungsbild.qml" line="60"/>
        <location filename="../qml/prefs/CatErscheinungsbild.qml" line="76"/>
        <source>Die 16 ANSI-Farben des gewählten Schemas.</source>
        <translation>The 16 ANSI colours of the selected scheme.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatErscheinungsbild.qml" line="64"/>
        <source>Farbschema (Hell)</source>
        <translation>Color scheme (light)</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatErscheinungsbild.qml" line="65"/>
        <source>Gilt im Hell-Modus. Import landet immer im passenden Slot.</source>
        <translation>Applies in light mode. An import always lands in the matching slot.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatErscheinungsbild.qml" line="75"/>
        <source>Farben (Hell)</source>
        <translation>Colours (light)</translation>
    </message>
</context>
<context>
    <name>CatErweiterungen</name>
    <message>
        <location filename="../qml/prefs/CatErweiterungen.qml" line="11"/>
        <source>Erweiterungen</source>
        <translation>Extensions</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatErweiterungen.qml" line="12"/>
        <source>Geladene Plugins und die Backend-Typen, die sie bereitstellen.</source>
        <translation>Loaded plugins and the backend types they provide.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatErweiterungen.qml" line="56"/>
        <source>Backend-Typen: %1</source>
        <translation>Backend types: %1</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatErweiterungen.qml" line="56"/>
        <source>(keine)</source>
        <translation>(none)</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatErweiterungen.qml" line="80"/>
        <source>Keine Plugins geladen. Plugins liegen in „&lt;App&gt;/plugins“ bzw. „&lt;AppData&gt;/QTmux/plugins“ und werden beim Start eingesammelt.</source>
        <translation>No plugins loaded. Plugins live in “&lt;App&gt;/plugins” or “&lt;AppData&gt;/QTmux/plugins” and are collected at startup.</translation>
    </message>
</context>
<context>
    <name>CatHotkeys</name>
    <message>
        <location filename="../qml/prefs/CatHotkeys.qml" line="17"/>
        <source>Tastenkürzel</source>
        <translation>Keyboard shortcuts</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatHotkeys.qml" line="18"/>
        <source>Klick auf ein Kürzel nimmt eine neue Belegung auf. „Standard“ erscheint nur bei Abweichung.</source>
        <translation>Clicking a shortcut records a new binding. “Default” appears only when it differs.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatHotkeys.qml" line="48"/>
        <source>Sitzungen</source>
        <translation>Sessions</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatHotkeys.qml" line="49"/>
        <source>Panes</source>
        <translation>Panes</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatHotkeys.qml" line="50"/>
        <source>Verbindungen</source>
        <translation>Connections</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatHotkeys.qml" line="51"/>
        <source>Ansicht &amp; App</source>
        <translation>View &amp; App</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatHotkeys.qml" line="63"/>
        <source>Weitere</source>
        <translation>Other</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatHotkeys.qml" line="126"/>
        <source>(keins)</source>
        <translation>(none)</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatHotkeys.qml" line="132"/>
        <source>Standard</source>
        <translation>Default</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatHotkeys.qml" line="147"/>
        <source>Tasten drücken …</source>
        <translation>Press keys …</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatHotkeys.qml" line="155"/>
        <source>Leeren</source>
        <translation>Clear</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatHotkeys.qml" line="162"/>
        <source>Abbrechen</source>
        <translation>Cancel</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatHotkeys.qml" line="176"/>
        <source>Bereits belegt von: %1</source>
        <translation>Already assigned to: %1</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatHotkeys.qml" line="184"/>
        <source>Trotzdem zuweisen</source>
        <translation>Assign anyway</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatHotkeys.qml" line="184"/>
        <source>Zuweisen</source>
        <translation>Assign</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatHotkeys.qml" line="195"/>
        <source>Alle Kürzel zurücksetzen</source>
        <translation>Reset all shortcuts</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatHotkeys.qml" line="200"/>
        <source>Mehrere nacheinander gedrückte Akkorde ergeben eine Tastenfolge (max. 4). Esc bricht ab, Eingabe bestätigt.</source>
        <translation>Several chords pressed in sequence form a key sequence (max. 4). Esc cancels, Enter confirms.</translation>
    </message>
</context>
<context>
    <name>CatTerminal</name>
    <message>
        <source>Terminal</source>
        <translation type="vanished">Terminal</translation>
    </message>
    <message>
        <source>Schrift, Ligaturen und Rendering des Terminals.</source>
        <translation type="vanished">Font, ligatures and rendering of the terminal.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatTerminal.qml" line="21"/>
        <source>Schriftart</source>
        <translation>Font</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatTerminal.qml" line="32"/>
        <source>Schriftgröße</source>
        <translation>Font size</translation>
    </message>
    <message>
        <source>Ligaturen</source>
        <translation type="vanished">Ligatures</translation>
    </message>
    <message>
        <source>Programmier-Ligaturen (z. B. FiraCode)</source>
        <translation type="vanished">Programming ligatures (e.g. FiraCode)</translation>
    </message>
    <message>
        <source>Rendering</source>
        <translation type="vanished">Rendering</translation>
    </message>
    <message>
        <source>GPU-Glyph-Atlas (schneller; aus = QPainter-Fallback)</source>
        <translation type="vanished">GPU glyph atlas (faster; off = QPainter fallback)</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatTerminal.qml" line="11"/>
        <source>Darstellung &amp; Shell</source>
        <translation>Appearance &amp; shell</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatTerminal.qml" line="12"/>
        <source>Schrift, Ligaturen, Rendering und die Shell neuer Sessions.</source>
        <translation>Font, ligatures, rendering and the shell of new sessions.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatTerminal.qml" line="19"/>
        <source>Schrift</source>
        <translation>Font</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatTerminal.qml" line="22"/>
        <source>Nur Monospace-Schriften — Proportionalschrift zerlegt das Zellraster.</source>
        <translation>Monospace fonts only — a proportional font breaks the cell grid.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatTerminal.qml" line="33"/>
        <source>Wirkt auf alle Sessions; einzelne Fenster zoomen Sie mit Strg/Cmd +/−.</source>
        <translation>Applies to all sessions; zoom individual windows with Ctrl/Cmd +/−.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatTerminal.qml" line="41"/>
        <source>Programmier-Ligaturen</source>
        <translation>Programming ligatures</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatTerminal.qml" line="42"/>
        <source>Verbindet Zeichenfolgen wie != oder =&gt; zu einem Glyph (z. B. FiraCode).</source>
        <translation>Joins sequences like != or =&gt; into a single glyph (e.g. FiraCode).</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatTerminal.qml" line="49"/>
        <source>GPU-Glyph-Atlas</source>
        <translation>GPU glyph atlas</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatTerminal.qml" line="50"/>
        <source>Schneller; aus = QPainter-Fallback. Bei Darstellungsfehlern hilft „aus“.</source>
        <translation>Faster; off = QPainter fallback. If rendering looks wrong, try “off”.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatTerminal.qml" line="61"/>
        <source>Links</source>
        <translation>Links</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatTerminal.qml" line="63"/>
        <source>Programmen melden, dass QTmux Hyperlinks versteht</source>
        <translation>Tell programs that QTmux understands hyperlinks</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatTerminal.qml" line="64"/>
        <source>Setzt in neuen Sitzungen FORCE_HYPERLINK=1. Programme wie Claude Code nennen das Ziel ihrer Links dann selbst; nur so bleibt eine Adresse klickbar, die das Programm über mehrere Zeilen umbricht. Manche Programme schreiben die Auszeichnung dann auch in Dateien und Pipes.</source>
        <translation>Sets FORCE_HYPERLINK=1 in new sessions. Programs such as Claude Code then name the target of their links themselves; only then does an address stay clickable that the program wraps across several lines. Some programs then also write the markup into files and pipes.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatTerminal.qml" line="75"/>
        <source>Shell</source>
        <translation>Shell</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatTerminal.qml" line="78"/>
        <source>Standard-Shell</source>
        <translation>Default Shell</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatTerminal.qml" line="79"/>
        <source>Gilt für neue Sessions. Dieselbe Wahl steckt im „+“-Menü der Leiste.</source>
        <translation>Applies to new sessions. The same choice sits in the “+” menu of the bar.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatTerminal.qml" line="105"/>
        <source>Vorschau</source>
        <translation>Preview</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatTerminal.qml" line="135"/>
        <source>$ qtmux --version   # Beispieltext in der gewählten Schrift</source>
        <translation>$ qtmux --version   # sample text in the chosen font</translation>
    </message>
</context>
<context>
    <name>CatVault</name>
    <message>
        <location filename="../qml/prefs/CatVault.qml" line="12"/>
        <source>Secrets-Vault</source>
        <translation>Secrets Vault</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVault.qml" line="13"/>
        <source>Verschlüsselter Speicher für Passwörter, Passphrasen und Tokens.</source>
        <translation>Encrypted storage for passwords, passphrases and tokens.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVault.qml" line="26"/>
        <source>Der Vault ist gesperrt. Master-Passwort eingeben:</source>
        <translation>The vault is locked. Enter the master password:</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVault.qml" line="27"/>
        <source>Noch kein Vault vorhanden. Legen Sie ein Master-Passwort fest:</source>
        <translation>No vault yet. Set a master password:</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVault.qml" line="34"/>
        <source>Master-Passwort</source>
        <translation>Master password</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVault.qml" line="42"/>
        <source>Master-Passwort bestätigen</source>
        <translation>Confirm master password</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVault.qml" line="52"/>
        <source>Entsperren</source>
        <translation>Unlock</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVault.qml" line="52"/>
        <source>Vault anlegen</source>
        <translation>Create vault</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVault.qml" line="57"/>
        <source>Falsches Master-Passwort.</source>
        <translation>Wrong master password.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVault.qml" line="59"/>
        <source>Bitte ein Passwort eingeben.</source>
        <translation>Please enter a password.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVault.qml" line="61"/>
        <source>Die Passwörter stimmen nicht überein.</source>
        <translation>The passwords do not match.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVault.qml" line="63"/>
        <source>Der Vault konnte nicht angelegt werden.</source>
        <translation>The vault could not be created.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVault.qml" line="69"/>
        <source>Der Vault speichert Geheimnisse (Passwörter, Passphrasen, Tokens) verschlüsselt hinter dem Master-Passwort. Das Master-Passwort wird nicht gespeichert und kann nicht wiederhergestellt werden.</source>
        <translation>The vault stores secrets (passwords, passphrases, tokens) encrypted behind the master password. The master password is not stored and cannot be recovered.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVault.qml" line="81"/>
        <source>Gespeicherte Geheimnisse</source>
        <translation>Stored secrets</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVault.qml" line="82"/>
        <source>Hinzufügen</source>
        <translation>Add</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVault.qml" line="117"/>
        <source>Verbergen</source>
        <translation>Hide</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVault.qml" line="117"/>
        <source>Anzeigen</source>
        <translation>Show</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVault.qml" line="121"/>
        <source>In Zwischenablage kopieren</source>
        <translation>Copy to clipboard</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVault.qml" line="122"/>
        <source>Bearbeiten</source>
        <translation>Edit</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVault.qml" line="123"/>
        <source>Löschen</source>
        <translation>Delete</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVault.qml" line="129"/>
        <source>Noch keine Geheimnisse. Mit „Hinzufügen“ eines anlegen.</source>
        <translation>No secrets yet. Add one with “Add”.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVault.qml" line="134"/>
        <source>Master-Passwort ändern …</source>
        <translation>Change master password …</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVault.qml" line="136"/>
        <source>Sperren</source>
        <translation>Lock</translation>
    </message>
</context>
<context>
    <name>CatVerbindungen</name>
    <message>
        <location filename="../qml/prefs/CatVerbindungen.qml" line="12"/>
        <source>Verbindungen</source>
        <translation>Connections</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVerbindungen.qml" line="13"/>
        <source>Wiederverwendbare Profile für SSH, seriell und Plugin-Backends.</source>
        <translation>Reusable profiles for SSH, serial and plugin backends.</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVerbindungen.qml" line="25"/>
        <source>Gespeicherte Verbindungsprofile</source>
        <translation>Saved connection profiles</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVerbindungen.qml" line="31"/>
        <source>Neu …</source>
        <translation>New …</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVerbindungen.qml" line="101"/>
        <source>Verbinden</source>
        <translation>Connect</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVerbindungen.qml" line="105"/>
        <source>SFTP</source>
        <translation>SFTP</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVerbindungen.qml" line="111"/>
        <source>Bearbeiten</source>
        <translation>Edit</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVerbindungen.qml" line="116"/>
        <source>Löschen</source>
        <translation>Delete</translation>
    </message>
    <message>
        <location filename="../qml/prefs/CatVerbindungen.qml" line="129"/>
        <source>Noch keine Profile. Legen Sie mit „Neu …“ eine wiederverwendbare Verbindung an.</source>
        <translation>No profiles yet. Create a reusable connection with “New …”.</translation>
    </message>
</context>
<context>
    <name>ExecOpenDialog</name>
    <message>
        <location filename="../qml/dialogs/ExecOpenDialog.qml" line="15"/>
        <source>Ausführbare Datei öffnen?</source>
        <translation>Open executable file?</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ExecOpenDialog.qml" line="32"/>
        <source>Diese Datei kann beim Öffnen ein Programm starten. Der Pfad stammt aus der Ausgabe im Terminal:</source>
        <translation>Opening this file can start a program. The path comes from the output in the terminal:</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ExecOpenDialog.qml" line="46"/>
        <source>Öffnen Sie sie nur, wenn Sie der Datei vertrauen.</source>
        <translation>Open it only if you trust the file.</translation>
    </message>
</context>
<context>
    <name>FamilyFrame</name>
    <message>
        <location filename="../qml/overview/FamilyFrame.qml" line="57"/>
        <source>„%1“ ausklappen</source>
        <translation>Expand “%1”</translation>
    </message>
    <message>
        <location filename="../qml/overview/FamilyFrame.qml" line="58"/>
        <source>„%1“ einklappen</source>
        <translation>Collapse “%1”</translation>
    </message>
    <message>
        <source>Familie · %1 Sitzungen · %2 Projekte</source>
        <translation type="vanished">Family · %1 sessions · %2 projects</translation>
    </message>
    <message>
        <location filename="../qml/overview/FamilyFrame.qml" line="153"/>
        <source>An der Familie, für alle Projekte</source>
        <translation>On the family, for all projects</translation>
    </message>
    <message>
        <location filename="../qml/overview/FamilyFrame.qml" line="73"/>
        <location filename="../qml/overview/FamilyFrame.qml" line="226"/>
        <source>1 Sitzung</source>
        <translation>1 session</translation>
    </message>
    <message>
        <location filename="../qml/overview/FamilyFrame.qml" line="72"/>
        <source>Familie · %1 · %2</source>
        <translation>Family · %1 · %2</translation>
    </message>
    <message>
        <location filename="../qml/overview/FamilyFrame.qml" line="73"/>
        <location filename="../qml/overview/FamilyFrame.qml" line="226"/>
        <source>%1 Sitzungen</source>
        <translation>%1 sessions</translation>
    </message>
    <message>
        <location filename="../qml/overview/FamilyFrame.qml" line="74"/>
        <source>1 Projekt</source>
        <translation>1 project</translation>
    </message>
    <message>
        <location filename="../qml/overview/FamilyFrame.qml" line="74"/>
        <source>%1 Projekte</source>
        <translation>%1 projects</translation>
    </message>
</context>
<context>
    <name>GroupContextMenu</name>
    <message>
        <location filename="../qml/sidebar/GroupContextMenu.qml" line="28"/>
        <source>Gruppe nach oben</source>
        <translation>Move Group Up</translation>
    </message>
    <message>
        <location filename="../qml/sidebar/GroupContextMenu.qml" line="32"/>
        <source>Gruppe nach unten</source>
        <translation>Move Group Down</translation>
    </message>
    <message>
        <location filename="../qml/sidebar/GroupContextMenu.qml" line="37"/>
        <source>Gruppe umbenennen …</source>
        <translation>Rename group …</translation>
    </message>
    <message>
        <location filename="../qml/sidebar/GroupContextMenu.qml" line="41"/>
        <source>Gruppe auflösen</source>
        <translation>Dissolve group</translation>
    </message>
</context>
<context>
    <name>Main</name>
    <message>
        <location filename="../qml/Main.qml" line="2941"/>
        <location filename="../qml/Main.qml" line="2190"/>
        <location filename="../qml/Main.qml" line="769"/>
        <location filename="../qml/Main.qml" line="747"/>
        <location filename="../qml/Main.qml" line="2142"/>
        <location filename="../qml/Main.qml" line="2893"/>
        <source>Neue Session</source>
        <translation>New Session</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2948"/>
        <location filename="../qml/Main.qml" line="2810"/>
        <location filename="../qml/Main.qml" line="2209"/>
        <location filename="../qml/Main.qml" line="771"/>
        <location filename="../qml/Main.qml" line="749"/>
        <location filename="../qml/Main.qml" line="2161"/>
        <location filename="../qml/Main.qml" line="2762"/>
        <location filename="../qml/Main.qml" line="2900"/>
        <source>Session schließen</source>
        <translation>Close Session</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3277"/>
        <location filename="../qml/Main.qml" line="2216"/>
        <location filename="../qml/Main.qml" line="2168"/>
        <location filename="../qml/Main.qml" line="3227"/>
        <source>Helles Design</source>
        <translation>Light Theme</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3277"/>
        <location filename="../qml/Main.qml" line="2216"/>
        <location filename="../qml/Main.qml" line="2168"/>
        <location filename="../qml/Main.qml" line="3227"/>
        <source>Dunkles Design</source>
        <translation>Dark Theme</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3038"/>
        <location filename="../qml/Main.qml" line="2223"/>
        <location filename="../qml/Main.qml" line="794"/>
        <location filename="../qml/Main.qml" line="773"/>
        <location filename="../qml/Main.qml" line="2175"/>
        <location filename="../qml/Main.qml" line="2987"/>
        <source>Beenden</source>
        <translation>Quit</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3289"/>
        <location filename="../qml/Main.qml" line="2969"/>
        <location filename="../qml/Main.qml" line="2231"/>
        <location filename="../qml/Main.qml" line="2183"/>
        <location filename="../qml/Main.qml" line="2921"/>
        <location filename="../qml/Main.qml" line="3239"/>
        <source>Einstellungen …</source>
        <translation>Settings …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2952"/>
        <location filename="../qml/Main.qml" line="2242"/>
        <location filename="../qml/Main.qml" line="2194"/>
        <location filename="../qml/Main.qml" line="2904"/>
        <source>Schrift vergrößern</source>
        <translation>Increase font size</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2953"/>
        <location filename="../qml/Main.qml" line="2249"/>
        <location filename="../qml/Main.qml" line="2201"/>
        <location filename="../qml/Main.qml" line="2905"/>
        <source>Schrift verkleinern</source>
        <translation>Decrease font size</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2954"/>
        <location filename="../qml/Main.qml" line="2256"/>
        <location filename="../qml/Main.qml" line="788"/>
        <location filename="../qml/Main.qml" line="766"/>
        <location filename="../qml/Main.qml" line="2208"/>
        <location filename="../qml/Main.qml" line="2906"/>
        <source>Schriftgröße zurücksetzen</source>
        <translation>Reset font size</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2957"/>
        <location filename="../qml/Main.qml" line="2305"/>
        <location filename="../qml/Main.qml" line="782"/>
        <location filename="../qml/Main.qml" line="760"/>
        <location filename="../qml/Main.qml" line="2257"/>
        <location filename="../qml/Main.qml" line="2909"/>
        <source>Eingabe an alle Sessions</source>
        <translation>Send input to all sessions</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2949"/>
        <location filename="../qml/Main.qml" line="2819"/>
        <location filename="../qml/Main.qml" line="2342"/>
        <location filename="../qml/Main.qml" line="778"/>
        <location filename="../qml/Main.qml" line="756"/>
        <location filename="../qml/Main.qml" line="2294"/>
        <location filename="../qml/Main.qml" line="2771"/>
        <location filename="../qml/Main.qml" line="2901"/>
        <source>Nebeneinander teilen</source>
        <translation>Split side by side</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2950"/>
        <location filename="../qml/Main.qml" line="2824"/>
        <location filename="../qml/Main.qml" line="2349"/>
        <location filename="../qml/Main.qml" line="779"/>
        <location filename="../qml/Main.qml" line="757"/>
        <location filename="../qml/Main.qml" line="2301"/>
        <location filename="../qml/Main.qml" line="2776"/>
        <location filename="../qml/Main.qml" line="2902"/>
        <source>Untereinander teilen</source>
        <translation>Split top and bottom</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2951"/>
        <location filename="../qml/Main.qml" line="2356"/>
        <location filename="../qml/Main.qml" line="772"/>
        <location filename="../qml/Main.qml" line="750"/>
        <location filename="../qml/Main.qml" line="2308"/>
        <location filename="../qml/Main.qml" line="2903"/>
        <source>Pane schließen</source>
        <translation>Close pane</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2386"/>
        <location filename="../qml/Main.qml" line="2338"/>
        <source>Befehlspalette …</source>
        <translation>Command palette …</translation>
    </message>
    <message>
        <source>Befehlspalette (Strg/Cmd+K)</source>
        <translation type="vanished">Command palette (Ctrl/Cmd+K)</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2833"/>
        <location filename="../qml/Main.qml" line="2785"/>
        <source>Broadcast-Eingabe: an (an alle Sessions)</source>
        <translation>Broadcast input: on (to all sessions)</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2834"/>
        <location filename="../qml/Main.qml" line="2786"/>
        <source>Eingabe an alle Sessions (Broadcast)</source>
        <translation>Send input to all sessions (broadcast)</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3073"/>
        <location filename="../qml/Main.qml" line="3023"/>
        <source>Verbinden: %1</source>
        <translation>Connect: %1</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2991"/>
        <location filename="../qml/Main.qml" line="2943"/>
        <source>Auswahl automatisch kopieren</source>
        <translation>Copy on select</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2992"/>
        <location filename="../qml/Main.qml" line="2944"/>
        <source>Rechtsklick fügt ein</source>
        <translation>Right-click pastes</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2994"/>
        <location filename="../qml/Main.qml" line="2946"/>
        <source>Vor mehrzeiligem Einfügen warnen</source>
        <translation>Warn before multiline paste</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3021"/>
        <location filename="../qml/Main.qml" line="2970"/>
        <source>Design: Wie System</source>
        <translation>Theme: Follow System</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3022"/>
        <location filename="../qml/Main.qml" line="2971"/>
        <source>Design: Hell</source>
        <translation>Theme: Light</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3023"/>
        <location filename="../qml/Main.qml" line="2972"/>
        <source>Design: Dunkel</source>
        <translation>Theme: Dark</translation>
    </message>
    <message>
        <source>Verbindungen</source>
        <translation type="vanished">Connections</translation>
    </message>
    <message>
        <source>Gespeicherte Verbindungsprofile</source>
        <translation type="vanished">Saved connection profiles</translation>
    </message>
    <message>
        <source>Neu …</source>
        <translation type="vanished">New …</translation>
    </message>
    <message>
        <source>Verbinden</source>
        <translation type="vanished">Connect</translation>
    </message>
    <message>
        <source>SFTP</source>
        <translation type="vanished">SFTP</translation>
    </message>
    <message>
        <source>Löschen</source>
        <translation type="vanished">Delete</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3735"/>
        <location filename="../qml/Main.qml" line="4409"/>
        <source>Verbindungsprofil</source>
        <translation>Connection Profile</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4093"/>
        <location filename="../qml/Main.qml" line="3795"/>
        <location filename="../qml/Main.qml" line="4469"/>
        <location filename="../qml/Main.qml" line="4767"/>
        <source>Name</source>
        <translation>Name</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3796"/>
        <location filename="../qml/Main.qml" line="4470"/>
        <source>z. B. Prod-Server</source>
        <translation>e.g. Prod Server</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3797"/>
        <location filename="../qml/Main.qml" line="4471"/>
        <source>Typ</source>
        <translation>Type</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3820"/>
        <location filename="../qml/Main.qml" line="4494"/>
        <source>Passwort (Vault)</source>
        <translation>Password (vault)</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3830"/>
        <location filename="../qml/Main.qml" line="4504"/>
        <source>(keines)</source>
        <translation>(none)</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3845"/>
        <location filename="../qml/Main.qml" line="4519"/>
        <source>Vault gesperrt – beim Verbinden entsperren, sonst kein Auto-Fill.</source>
        <translation>Vault locked – unlock before connecting, otherwise no auto-fill.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3858"/>
        <location filename="../qml/Main.qml" line="4532"/>
        <source>Programm</source>
        <translation>Program</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3859"/>
        <location filename="../qml/Main.qml" line="4533"/>
        <source>leer = Standard-Shell</source>
        <translation>empty = default shell</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3860"/>
        <location filename="../qml/Main.qml" line="4534"/>
        <source>Arbeitsverzeichnis</source>
        <translation>Working directory</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3861"/>
        <location filename="../qml/Main.qml" line="4535"/>
        <source>leer = Home</source>
        <translation>empty = home</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3892"/>
        <location filename="../qml/Main.qml" line="4566"/>
        <source>Befehle nach Verbindung (eine pro Zeile)</source>
        <translation>Commands after connect (one per line)</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3911"/>
        <location filename="../qml/Main.qml" line="4585"/>
        <source>z. B. cd ~/projekt
source .venv/bin/activate</source>
        <translation>e.g. cd ~/project
source .venv/bin/activate</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3917"/>
        <location filename="../qml/Main.qml" line="4591"/>
        <source>Werden gesendet, sobald die Shell bereit ist (Shell-Integration: am ersten Prompt, sonst kurz nach Verbindungsaufbau). Geeignet für key-/agent-authentifizierte Verbindungen.</source>
        <translation>Sent as soon as the shell is ready (with shell integration: at the first prompt, otherwise shortly after connect). Suited to key/agent-authenticated connections.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3935"/>
        <location filename="../qml/Main.qml" line="4609"/>
        <source>Zielordner für den Download</source>
        <translation>Download destination folder</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3940"/>
        <location filename="../qml/Main.qml" line="4614"/>
        <source>Datei zum Hochladen</source>
        <translation>File to upload</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3948"/>
        <location filename="../qml/Main.qml" line="4622"/>
        <source>SFTP – %1</source>
        <translation>SFTP – %1</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3963"/>
        <location filename="../qml/Main.qml" line="4637"/>
        <source>Übergeordnetes Verzeichnis</source>
        <translation>Parent directory</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3982"/>
        <location filename="../qml/Main.qml" line="4656"/>
        <source>Aktualisieren</source>
        <translation>Refresh</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4049"/>
        <location filename="../qml/Main.qml" line="4723"/>
        <source>Herunterladen</source>
        <translation>Download</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4060"/>
        <location filename="../qml/Main.qml" line="4734"/>
        <source>Hochladen …</source>
        <translation>Upload …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="786"/>
        <location filename="../qml/Main.qml" line="764"/>
        <source>Secrets-Vault</source>
        <translation>Secrets Vault</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="274"/>
        <location filename="../qml/Main.qml" line="268"/>
        <location filename="../qml/Main.qml" line="257"/>
        <location filename="../qml/Main.qml" line="203"/>
        <location filename="../qml/Main.qml" line="161"/>
        <location filename="../qml/Main.qml" line="215"/>
        <location filename="../qml/Main.qml" line="226"/>
        <location filename="../qml/Main.qml" line="232"/>
        <source>Unbekannte windowId.</source>
        <translation>Unknown windowId.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="209"/>
        <location filename="../qml/Main.qml" line="167"/>
        <source>Kein Layout vorhanden.</source>
        <translation>No layout available.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="279"/>
        <location filename="../qml/Main.qml" line="237"/>
        <source>Letztes Fenster: Schließen würde QTmux beenden — über MCP nicht möglich. Nutzen Sie close_pane/close_session, oder beenden Sie die App in der Oberfläche.</source>
        <translation>Last window: closing it would quit QTmux — not possible via MCP. Use close_pane/close_session, or quit the app from the user interface.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="306"/>
        <location filename="../qml/Main.qml" line="299"/>
        <location filename="../qml/Main.qml" line="291"/>
        <location filename="../qml/Main.qml" line="249"/>
        <location filename="../qml/Main.qml" line="257"/>
        <location filename="../qml/Main.qml" line="264"/>
        <source>Unbekannte paneId.</source>
        <translation>Unknown paneId.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="312"/>
        <location filename="../qml/Main.qml" line="270"/>
        <source>assign_session entfällt im Window-Modell — nutzen Sie focus_session bzw. focus_window.</source>
        <translation>assign_session is obsolete in the window model — use focus_session or focus_window.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="316"/>
        <location filename="../qml/Main.qml" line="274"/>
        <source>Unbekanntes Profil.</source>
        <translation>Unknown profile.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="453"/>
        <location filename="../qml/Main.qml" line="411"/>
        <source>Link kopieren</source>
        <translation>Copy Link</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="462"/>
        <location filename="../qml/Main.qml" line="420"/>
        <source>Im Finder zeigen</source>
        <translation>Show in Finder</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="463"/>
        <location filename="../qml/Main.qml" line="421"/>
        <source>Im Explorer anzeigen</source>
        <translation>Show in Explorer</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="464"/>
        <location filename="../qml/Main.qml" line="422"/>
        <source>Im Dateimanager anzeigen</source>
        <translation>Show in File Manager</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="507"/>
        <location filename="../qml/Main.qml" line="465"/>
        <source>Der Bildschirm ist bereits leer.</source>
        <translation>The screen is already empty.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="514"/>
        <location filename="../qml/Main.qml" line="472"/>
        <source>Terminal-Eingabe zurückgesetzt (Maus/Einfügen).</source>
        <translation>Terminal input reset (mouse/paste).</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2940"/>
        <location filename="../qml/Main.qml" line="2198"/>
        <location filename="../qml/Main.qml" line="770"/>
        <location filename="../qml/Main.qml" line="748"/>
        <location filename="../qml/Main.qml" line="2150"/>
        <location filename="../qml/Main.qml" line="2892"/>
        <source>Neues Fenster</source>
        <translation>New Window</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2984"/>
        <location filename="../qml/Main.qml" line="2363"/>
        <location filename="../qml/Main.qml" line="773"/>
        <location filename="../qml/Main.qml" line="751"/>
        <location filename="../qml/Main.qml" line="2315"/>
        <location filename="../qml/Main.qml" line="2936"/>
        <source>Nächstes Pane</source>
        <translation>Next Pane</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2985"/>
        <location filename="../qml/Main.qml" line="2370"/>
        <location filename="../qml/Main.qml" line="774"/>
        <location filename="../qml/Main.qml" line="752"/>
        <location filename="../qml/Main.qml" line="2322"/>
        <location filename="../qml/Main.qml" line="2937"/>
        <source>Vorheriges Pane</source>
        <translation>Previous Pane</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2986"/>
        <location filename="../qml/Main.qml" line="2377"/>
        <location filename="../qml/Main.qml" line="775"/>
        <location filename="../qml/Main.qml" line="753"/>
        <location filename="../qml/Main.qml" line="2329"/>
        <location filename="../qml/Main.qml" line="2938"/>
        <source>Pane zoomen</source>
        <translation>Zoom Pane</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2982"/>
        <location filename="../qml/Main.qml" line="2396"/>
        <location filename="../qml/Main.qml" line="776"/>
        <location filename="../qml/Main.qml" line="754"/>
        <location filename="../qml/Main.qml" line="2348"/>
        <location filename="../qml/Main.qml" line="2934"/>
        <source>Nächste Session</source>
        <translation>Next session</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2983"/>
        <location filename="../qml/Main.qml" line="2403"/>
        <location filename="../qml/Main.qml" line="777"/>
        <location filename="../qml/Main.qml" line="755"/>
        <location filename="../qml/Main.qml" line="2355"/>
        <location filename="../qml/Main.qml" line="2935"/>
        <source>Vorige Session</source>
        <translation>Previous session</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2981"/>
        <location filename="../qml/Main.qml" line="781"/>
        <location filename="../qml/Main.qml" line="759"/>
        <location filename="../qml/Main.qml" line="2933"/>
        <source>Suchen (Scrollback)</source>
        <translation>Search (Scrollback)</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="783"/>
        <location filename="../qml/Main.qml" line="761"/>
        <source>Neue SSH-Verbindung</source>
        <translation>New SSH connection</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="784"/>
        <location filename="../qml/Main.qml" line="762"/>
        <source>Neue serielle Verbindung</source>
        <translation>New serial connection</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="785"/>
        <location filename="../qml/Main.qml" line="763"/>
        <source>Verbindungen verwalten</source>
        <translation>Manage connections</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2955"/>
        <location filename="../qml/Main.qml" line="2289"/>
        <location filename="../qml/Main.qml" line="789"/>
        <location filename="../qml/Main.qml" line="767"/>
        <location filename="../qml/Main.qml" line="2241"/>
        <location filename="../qml/Main.qml" line="2907"/>
        <source>Bildschirm leeren</source>
        <translation>Clear screen</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2956"/>
        <location filename="../qml/Main.qml" line="2297"/>
        <location filename="../qml/Main.qml" line="790"/>
        <location filename="../qml/Main.qml" line="768"/>
        <location filename="../qml/Main.qml" line="2249"/>
        <location filename="../qml/Main.qml" line="2908"/>
        <source>Terminal-Eingabe zurücksetzen</source>
        <translation>Reset terminal input</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="770"/>
        <location filename="../qml/Main.qml" line="4898"/>
        <location filename="../qml/Main.qml" line="4915"/>
        <source>Übersicht</source>
        <translation>Overview</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="957"/>
        <location filename="../qml/Main.qml" line="936"/>
        <source>Fenster %1</source>
        <translation>Window %1</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="977"/>
        <location filename="../qml/Main.qml" line="956"/>
        <location filename="../qml/Main.qml" line="4889"/>
        <source>Keine aktive Session.</source>
        <translation>No active session.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="987"/>
        <location filename="../qml/Main.qml" line="966"/>
        <source>Verzeichnis lässt sich nicht öffnen: %1</source>
        <translation>Cannot open directory: %1</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="1092"/>
        <location filename="../qml/Main.qml" line="1071"/>
        <source>braucht Aufmerksamkeit</source>
        <translation>needs attention</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="1093"/>
        <location filename="../qml/Main.qml" line="1072"/>
        <source>untätig</source>
        <translation>idle</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="1094"/>
        <location filename="../qml/Main.qml" line="1073"/>
        <source>arbeitet</source>
        <translation>working</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="1095"/>
        <location filename="../qml/Main.qml" line="1074"/>
        <source>wartet auf Eingabe</source>
        <translation>waiting for input</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="1097"/>
        <location filename="../qml/Main.qml" line="1076"/>
        <source>beendet</source>
        <translation>closed</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="1104"/>
        <location filename="../qml/Main.qml" line="1083"/>
        <source>seit %1 s</source>
        <translation>for %1 s</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="1105"/>
        <location filename="../qml/Main.qml" line="1084"/>
        <source>seit %1 min</source>
        <translation>for %1 min</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="1106"/>
        <location filename="../qml/Main.qml" line="1085"/>
        <source>seit %1 h</source>
        <translation>for %1 h</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="1582"/>
        <location filename="../qml/Main.qml" line="1534"/>
        <source>Nichts zu berichten: Alle Agenten sind exakt zurück.</source>
        <translation>Nothing to report: all agents are back exactly.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="1609"/>
        <location filename="../qml/Main.qml" line="1561"/>
        <source>Der Agent meldet seine Kennung nicht. Nach einem Neustart beginnt ein neues Gespräch.</source>
        <translation>The agent doesn&apos;t report its ID. After a restart, a new conversation begins.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="1610"/>
        <location filename="../qml/Main.qml" line="1562"/>
        <source>Einstellung „Jüngste im Verzeichnis“: Nach einem Neustart läuft das jüngste Gespräch dieses Ordners.</source>
        <translation>Setting “Most recent in directory”: after a restart, the most recent conversation of this folder runs.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="1611"/>
        <location filename="../qml/Main.qml" line="1563"/>
        <source>Einstellung „Auswahl beim Start“: Nach einem Neustart wählen Sie das Gespräch selbst.</source>
        <translation>Setting “Pick at startup”: after a restart, you choose the conversation yourself.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="1612"/>
        <location filename="../qml/Main.qml" line="1564"/>
        <source>Der Agent kann ein Gespräch nicht gezielt fortsetzen. Nach einem Neustart beginnt ein neues.</source>
        <translation>The agent can&apos;t resume a specific conversation. After a restart, a new one begins.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2203"/>
        <location filename="../qml/Main.qml" line="2155"/>
        <source>Kein freier MCP-Port für eine neue Instanz gefunden.</source>
        <translation>No free MCP port found for a new instance.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2204"/>
        <location filename="../qml/Main.qml" line="2156"/>
        <source>Neues Fenster gestartet (MCP-Port %1).</source>
        <translation>New window started (MCP port %1).</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2266"/>
        <location filename="../qml/Main.qml" line="2218"/>
        <source>Seitenleiste</source>
        <translation>Sidebar</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2966"/>
        <location filename="../qml/Main.qml" line="2279"/>
        <location filename="../qml/Main.qml" line="2231"/>
        <location filename="../qml/Main.qml" line="2918"/>
        <source>Statusleiste anzeigen</source>
        <translation>Show status bar</translation>
    </message>
    <message>
        <source>Suchen …</source>
        <translation type="vanished">Search …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2986"/>
        <location filename="../qml/Main.qml" line="2377"/>
        <location filename="../qml/Main.qml" line="2329"/>
        <location filename="../qml/Main.qml" line="2938"/>
        <source>Pane-Zoom aufheben</source>
        <translation>Unzoom Pane</translation>
    </message>
    <message>
        <source>MCP-Server stoppen (127.0.0.1:%1)</source>
        <translation type="vanished">Stop MCP server (127.0.0.1:%1)</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2441"/>
        <location filename="../qml/Main.qml" line="2393"/>
        <source>MCP-Server starten</source>
        <translation>Start MCP server</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3035"/>
        <location filename="../qml/Main.qml" line="2452"/>
        <location filename="../qml/Main.qml" line="2404"/>
        <location filename="../qml/Main.qml" line="2984"/>
        <source>Nach Updates suchen …</source>
        <translation>Check for Updates …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3029"/>
        <location filename="../qml/Main.qml" line="2468"/>
        <location filename="../qml/Main.qml" line="2420"/>
        <location filename="../qml/Main.qml" line="2978"/>
        <source>Alles auswählen</source>
        <translation>Select all</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3032"/>
        <location filename="../qml/Main.qml" line="2486"/>
        <location filename="../qml/Main.qml" line="2438"/>
        <location filename="../qml/Main.qml" line="2981"/>
        <source>Agent-Ereignisse …</source>
        <translation>Agent events …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2492"/>
        <location filename="../qml/Main.qml" line="2444"/>
        <source>Agenten-Einstellungen …</source>
        <translation>Agent settings …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3033"/>
        <location filename="../qml/Main.qml" line="2501"/>
        <location filename="../qml/Main.qml" line="2453"/>
        <location filename="../qml/Main.qml" line="2982"/>
        <source>Dokumentation</source>
        <translation>Documentation</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3034"/>
        <location filename="../qml/Main.qml" line="2507"/>
        <location filename="../qml/Main.qml" line="2459"/>
        <location filename="../qml/Main.qml" line="2983"/>
        <source>Tastenkürzel-Übersicht</source>
        <translation>Keyboard shortcuts</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2514"/>
        <location filename="../qml/Main.qml" line="2466"/>
        <source>Minimieren</source>
        <translation>Minimize</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2521"/>
        <location filename="../qml/Main.qml" line="2473"/>
        <source>Zoomen</source>
        <translation>Zoom</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2634"/>
        <location filename="../qml/Main.qml" line="2586"/>
        <source>keine Session</source>
        <translation>no session</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2640"/>
        <location filename="../qml/Main.qml" line="2592"/>
        <source>Klick: Fokus ins aktive Pane</source>
        <translation>Click: focus the active pane</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2651"/>
        <location filename="../qml/Main.qml" line="2603"/>
        <source>%1 Sessions</source>
        <translation>%1 sessions</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2652"/>
        <location filename="../qml/Main.qml" line="2604"/>
        <source>%1 wartet</source>
        <translation>%1 waiting</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2653"/>
        <location filename="../qml/Main.qml" line="2605"/>
        <source>%1 Fehler</source>
        <translation>%1 with errors</translation>
    </message>
    <message>
        <source>Sessions insgesamt, wartend, mit Fehler</source>
        <translation type="vanished">Sessions total, waiting, with errors</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2679"/>
        <location filename="../qml/Main.qml" line="2631"/>
        <source>Rastergröße des aktiven Panes: Spalten × Zeilen</source>
        <translation>Grid size of the active pane: columns × rows</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2686"/>
        <location filename="../qml/Main.qml" line="2638"/>
        <source>Kodierung des Terminals</source>
        <translation>Terminal encoding</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2697"/>
        <location filename="../qml/Main.qml" line="2649"/>
        <source>MCP :%1</source>
        <translation>MCP :%1</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2695"/>
        <location filename="../qml/Main.qml" line="2647"/>
        <source>MCP aus</source>
        <translation>MCP off</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2708"/>
        <location filename="../qml/Main.qml" line="2660"/>
        <source>Klick: MCP-Server stoppen · Rechtsklick: Einstellungen</source>
        <translation>Click: stop the MCP server · right-click: settings</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2703"/>
        <location filename="../qml/Main.qml" line="2655"/>
        <source>Klick: MCP-Server starten · Rechtsklick: Einstellungen</source>
        <translation>Click: start the MCP server · right-click: settings</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2440"/>
        <location filename="../qml/Main.qml" line="2392"/>
        <source>MCP-Server stoppen (%1:%2)</source>
        <translation>Stop MCP server (%1:%2)</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2654"/>
        <location filename="../qml/Main.qml" line="2606"/>
        <source>%1 steht still</source>
        <translation>%1 stalled</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2657"/>
        <location filename="../qml/Main.qml" line="2609"/>
        <source>Sessions insgesamt, wartend, mit Fehler, stillstehend</source>
        <translation>Sessions total, waiting, with errors, stalled</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2666"/>
        <location filename="../qml/Main.qml" line="2618"/>
        <source>%1 nicht exakt</source>
        <translation>%1 not exact</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2668"/>
        <location filename="../qml/Main.qml" line="2620"/>
        <source>Agenten, die nach dem Start nicht mit ihrem Gespräch zurück sind. Klick zeigt die Liste.</source>
        <translation>Agents that didn&apos;t come back with their conversation after startup. Click to show the list.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2696"/>
        <location filename="../qml/Main.qml" line="2648"/>
        <source>MCP LAN :%1</source>
        <translation>MCP LAN :%1</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2705"/>
        <location filename="../qml/Main.qml" line="2657"/>
        <source>Erreichbar auf %1:%2 — Anfragen brauchen ein Token.
Klick: MCP-Server stoppen · Rechtsklick: Einstellungen</source>
        <translation>Reachable at %1:%2 — requests need a token.
Click: stop MCP server · Right-click: settings</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2715"/>
        <location filename="../qml/Main.qml" line="2667"/>
        <source>Vault offen</source>
        <translation>Vault unlocked</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2715"/>
        <location filename="../qml/Main.qml" line="2667"/>
        <source>Vault zu</source>
        <translation>Vault locked</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2717"/>
        <location filename="../qml/Main.qml" line="2669"/>
        <source>Klick: Vault verwalten</source>
        <translation>Click: manage the vault</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2724"/>
        <location filename="../qml/Main.qml" line="2676"/>
        <source>Broadcast</source>
        <translation>Broadcast</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2726"/>
        <location filename="../qml/Main.qml" line="2678"/>
        <source>Klick: Eingabe an alle Sessions umschalten</source>
        <translation>Click: toggle input to all sessions</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2733"/>
        <location filename="../qml/Main.qml" line="2685"/>
        <source>Klick: Design umschalten · Rechtsklick: Erscheinungsbild</source>
        <translation>Click: toggle theme · right-click: appearance</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2942"/>
        <location filename="../qml/Main.qml" line="2894"/>
        <source>In die Warteschlange einreihen …</source>
        <translation>Add to queue …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2961"/>
        <location filename="../qml/Main.qml" line="2913"/>
        <source>Seitenleiste ausklappen</source>
        <translation>Expand sidebar</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2962"/>
        <location filename="../qml/Main.qml" line="2914"/>
        <source>Seitenleiste einklappen</source>
        <translation>Collapse sidebar</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2965"/>
        <location filename="../qml/Main.qml" line="2917"/>
        <source>Statusleiste ausblenden</source>
        <translation>Hide status bar</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2975"/>
        <location filename="../qml/Main.qml" line="2927"/>
        <source>MCP-Netzzugang: eingeschaltet (%1) …</source>
        <translation>MCP network access: on (%1) …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2976"/>
        <location filename="../qml/Main.qml" line="2928"/>
        <source>MCP im Netzwerk erreichbar machen …</source>
        <translation>Make MCP reachable over the network …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2987"/>
        <location filename="../qml/Main.qml" line="2939"/>
        <source>Ligaturen umschalten</source>
        <translation>Toggle Ligatures</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2988"/>
        <location filename="../qml/Main.qml" line="2940"/>
        <source>GPU-Rendering umschalten</source>
        <translation>Toggle GPU Rendering</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2989"/>
        <location filename="../qml/Main.qml" line="2941"/>
        <source>Hyperlinks der Programme nicht mehr ankündigen</source>
        <translation>Stop announcing hyperlink support to programs</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2989"/>
        <location filename="../qml/Main.qml" line="2941"/>
        <source>Programmen melden, dass QTmux Hyperlinks versteht</source>
        <translation>Tell programs that QTmux understands hyperlinks</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2993"/>
        <location filename="../qml/Main.qml" line="2945"/>
        <source>Programme dürfen die Zwischenablage füllen</source>
        <translation>Programs may set the clipboard</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2995"/>
        <location filename="../qml/Main.qml" line="2947"/>
        <source>Mausrad in Vollbild-Anwendungen: nur auf Anforderung</source>
        <translation>Mouse wheel in full-screen applications: only when requested</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2996"/>
        <location filename="../qml/Main.qml" line="2948"/>
        <source>Mausrad in Vollbild-Anwendungen: immer</source>
        <translation>Mouse wheel in full-screen applications: always</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2998"/>
        <location filename="../qml/Main.qml" line="2950"/>
        <source>Sessions wiederherstellen: gar nicht</source>
        <translation>Restore sessions: not at all</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2999"/>
        <location filename="../qml/Main.qml" line="2951"/>
        <source>Sessions wiederherstellen: ohne Verlauf</source>
        <translation>Restore sessions: without history</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3000"/>
        <location filename="../qml/Main.qml" line="2952"/>
        <source>Sessions wiederherstellen: alles</source>
        <translation>Restore sessions: everything</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3001"/>
        <location filename="../qml/Main.qml" line="2953"/>
        <source>Ruhezustand wieder zulassen</source>
        <translation>Allow sleep again</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3001"/>
        <location filename="../qml/Main.qml" line="2953"/>
        <source>Ruhezustand verhindern, solange Agenten arbeiten</source>
        <translation>Prevent sleep while agents are working</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3004"/>
        <location filename="../qml/Main.qml" line="2956"/>
        <location filename="../qml/Main.qml" line="5354"/>
        <source>Arbeitsverzeichnis öffnen</source>
        <translation>Open working directory</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3005"/>
        <location filename="../qml/Main.qml" line="2957"/>
        <location filename="../qml/Main.qml" line="5360"/>
        <source>Pfad kopieren</source>
        <translation>Copy path</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3007"/>
        <location filename="../qml/Main.qml" line="2959"/>
        <source>Diese Session hat kein Arbeitsverzeichnis.</source>
        <translation>This session has no working directory.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4519"/>
        <location filename="../qml/Main.qml" line="3008"/>
        <location filename="../qml/Main.qml" line="2960"/>
        <location filename="../qml/Main.qml" line="5365"/>
        <source>Pfad kopiert: %1</source>
        <translation>Path copied: %1</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3010"/>
        <location filename="../qml/Main.qml" line="2962"/>
        <source>Wiederherstellungsbericht zeigen</source>
        <translation>Show restore report</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3014"/>
        <location filename="../qml/Main.qml" line="2963"/>
        <source>Agenten beim Start wiederherstellen</source>
        <translation>Restore agents on start</translation>
    </message>
    <message>
        <source>Agenten-Unterhaltung fortsetzen</source>
        <translation type="vanished">Continue agent conversation</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3024"/>
        <location filename="../qml/Main.qml" line="2973"/>
        <source>Sprache: Deutsch</source>
        <translation>Language: German</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3025"/>
        <location filename="../qml/Main.qml" line="2974"/>
        <source>Sprache: English</source>
        <translation>Language: English</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3042"/>
        <location filename="../qml/Main.qml" line="2991"/>
        <source>Quake-Modus umschalten</source>
        <translation>Toggle Quake Mode</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3047"/>
        <location filename="../qml/Main.qml" line="2997"/>
        <source>Neue Plugin-Session</source>
        <translation>New plugin session</translation>
    </message>
    <message>
        <source>Aktive Session</source>
        <translation type="vanished">Active session</translation>
    </message>
    <message>
        <source>Session gruppieren …</source>
        <translation type="vanished">Group session …</translation>
    </message>
    <message>
        <source>Session zu Gruppe: %1</source>
        <translation type="vanished">Add session to group: %1</translation>
    </message>
    <message>
        <source>Session aus Gruppe nehmen</source>
        <translation type="vanished">Remove session from group</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3102"/>
        <location filename="../qml/Main.qml" line="3052"/>
        <source>Gruppe umbenennen: %1 …</source>
        <translation>Rename group: %1 …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3105"/>
        <location filename="../qml/Main.qml" line="3055"/>
        <source>Gruppe auflösen: %1</source>
        <translation>Dissolve group: %1</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3327"/>
        <location filename="../qml/Main.qml" line="3277"/>
        <source>&amp;Datei</source>
        <translation>&amp;File</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3360"/>
        <location filename="../qml/Main.qml" line="3310"/>
        <source>&amp;Bearbeiten</source>
        <translation>&amp;Edit</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3374"/>
        <location filename="../qml/Main.qml" line="3324"/>
        <source>&amp;Ansicht</source>
        <translation>&amp;View</translation>
    </message>
    <message>
        <source>&amp;Sprache</source>
        <translation type="vanished">&amp;Language</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3461"/>
        <location filename="../qml/Main.qml" line="3405"/>
        <source>A&amp;gent</source>
        <translation>A&amp;gent</translation>
    </message>
    <message>
        <source>Agent-S&amp;teuerung</source>
        <translation type="vanished">Agent &amp;Control</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3490"/>
        <location filename="../qml/Main.qml" line="3428"/>
        <source>&amp;Hilfe</source>
        <translation>&amp;Help</translation>
    </message>
    <message>
        <source>Der Vault ist gesperrt. Master-Passwort eingeben:</source>
        <translation type="vanished">The vault is locked. Enter the master password:</translation>
    </message>
    <message>
        <source>Master-Passwort</source>
        <translation type="vanished">Master password</translation>
    </message>
    <message>
        <source>Master-Passwort bestätigen</source>
        <translation type="vanished">Confirm master password</translation>
    </message>
    <message>
        <source>Entsperren</source>
        <translation type="vanished">Unlock</translation>
    </message>
    <message>
        <source>Vault anlegen</source>
        <translation type="vanished">Create vault</translation>
    </message>
    <message>
        <source>Falsches Master-Passwort.</source>
        <translation type="vanished">Wrong master password.</translation>
    </message>
    <message>
        <source>Bitte ein Passwort eingeben.</source>
        <translation type="vanished">Please enter a password.</translation>
    </message>
    <message>
        <source>Die Passwörter stimmen nicht überein.</source>
        <translation type="vanished">The passwords do not match.</translation>
    </message>
    <message>
        <source>Der Vault konnte nicht angelegt werden.</source>
        <translation type="vanished">The vault could not be created.</translation>
    </message>
    <message>
        <source>Der Vault speichert Geheimnisse (Passwörter, Passphrasen, Tokens) verschlüsselt hinter dem Master-Passwort. Das Master-Passwort wird nicht gespeichert und kann nicht wiederhergestellt werden.</source>
        <translation type="vanished">The vault stores secrets (passwords, passphrases, tokens) encrypted behind the master password. The master password is not stored and cannot be recovered.</translation>
    </message>
    <message>
        <source>Gespeicherte Geheimnisse</source>
        <translation type="vanished">Stored secrets</translation>
    </message>
    <message>
        <source>Hinzufügen</source>
        <translation type="vanished">Add</translation>
    </message>
    <message>
        <source>Verbergen</source>
        <translation type="vanished">Hide</translation>
    </message>
    <message>
        <source>Anzeigen</source>
        <translation type="vanished">Show</translation>
    </message>
    <message>
        <source>In Zwischenablage kopieren</source>
        <translation type="vanished">Copy to clipboard</translation>
    </message>
    <message>
        <source>Noch keine Geheimnisse. Mit „Hinzufügen“ eines anlegen.</source>
        <translation type="vanished">No secrets yet. Add one with “Add”.</translation>
    </message>
    <message>
        <source>Master-Passwort ändern …</source>
        <translation type="vanished">Change master password …</translation>
    </message>
    <message>
        <source>Sperren</source>
        <translation type="vanished">Lock</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4081"/>
        <location filename="../qml/Main.qml" line="4755"/>
        <source>Geheimnis</source>
        <translation>Secret</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4094"/>
        <location filename="../qml/Main.qml" line="4768"/>
        <source>z. B. ssh/prod</source>
        <translation>e.g. ssh/prod</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4095"/>
        <location filename="../qml/Main.qml" line="4769"/>
        <source>Wert</source>
        <translation>Value</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4096"/>
        <location filename="../qml/Main.qml" line="4770"/>
        <source>Passwort / Token / Passphrase</source>
        <translation>Password / token / passphrase</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4098"/>
        <location filename="../qml/Main.qml" line="4772"/>
        <source>Wert anzeigen</source>
        <translation>Show value</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4106"/>
        <location filename="../qml/Main.qml" line="4780"/>
        <source>Master-Passwort ändern</source>
        <translation>Change master password</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4113"/>
        <location filename="../qml/Main.qml" line="4787"/>
        <source>Aktuelles Master-Passwort</source>
        <translation>Current master password</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4114"/>
        <location filename="../qml/Main.qml" line="4788"/>
        <source>Neues Master-Passwort</source>
        <translation>New master password</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4115"/>
        <location filename="../qml/Main.qml" line="4789"/>
        <source>Neues Passwort bestätigen</source>
        <translation>Confirm new password</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4118"/>
        <location filename="../qml/Main.qml" line="4792"/>
        <source>Ändern</source>
        <translation>Change</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4121"/>
        <location filename="../qml/Main.qml" line="4795"/>
        <source>Bitte ein neues Passwort eingeben.</source>
        <translation>Please enter a new password.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4122"/>
        <location filename="../qml/Main.qml" line="4796"/>
        <source>Die neuen Passwörter stimmen nicht überein.</source>
        <translation>The new passwords do not match.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4123"/>
        <location filename="../qml/Main.qml" line="4797"/>
        <source>Das aktuelle Master-Passwort ist falsch.</source>
        <translation>The current master password is wrong.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4145"/>
        <location filename="../qml/Main.qml" line="4819"/>
        <source>QTmux — plattformübergreifender Multi-KI-Agenten-Terminal.
Version %1</source>
        <translation>QTmux — cross-platform multi-AI-agent terminal.
Version %1</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4181"/>
        <location filename="../qml/Main.qml" line="4855"/>
        <source>Farbschema importieren</source>
        <translation>Import color scheme</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4182"/>
        <location filename="../qml/Main.qml" line="4856"/>
        <source>Farbschemata (*.itermcolors *.Xresources *.conf *.txt)</source>
        <translation>Color schemes (*.itermcolors *.Xresources *.conf *.txt)</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4183"/>
        <location filename="../qml/Main.qml" line="4857"/>
        <source>Alle Dateien (*)</source>
        <translation>All files (*)</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4192"/>
        <location filename="../qml/Main.qml" line="4866"/>
        <source>Import fehlgeschlagen</source>
        <translation>Import failed</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4198"/>
        <location filename="../qml/Main.qml" line="4872"/>
        <source>Die Datei konnte nicht als Farbschema gelesen werden (unterstützt: iTerm .itermcolors, Xresources, Ghostty).</source>
        <translation>The file could not be read as a color scheme (supported: iTerm .itermcolors, Xresources, Ghostty).</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4247"/>
        <location filename="../qml/Main.qml" line="4957"/>
        <source>Mehrzeilig einfügen?</source>
        <translation>Paste multiple lines?</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4255"/>
        <location filename="../qml/Main.qml" line="4965"/>
        <source>Der Inhalt der Zwischenablage hat %1 Zeilen und könnte mehrere Befehle ausführen. Trotzdem einfügen?</source>
        <translation>The clipboard has %1 lines and may run multiple commands. Paste anyway?</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3424"/>
        <location filename="../qml/Main.qml" line="3111"/>
        <location filename="../qml/Main.qml" line="3108"/>
        <location filename="../qml/Main.qml" line="3105"/>
        <location filename="../qml/Main.qml" line="3102"/>
        <location filename="../qml/Main.qml" line="3052"/>
        <location filename="../qml/Main.qml" line="3055"/>
        <location filename="../qml/Main.qml" line="3058"/>
        <location filename="../qml/Main.qml" line="3061"/>
        <location filename="../qml/Main.qml" line="3368"/>
        <location filename="../qml/Main.qml" line="5009"/>
        <location filename="../qml/Main.qml" line="5374"/>
        <source>Gruppe</source>
        <translation>Group</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3525"/>
        <source>Seitenleiste einklappen (%1)</source>
        <translation>Collapse sidebar (%1)</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3696"/>
        <location filename="../qml/Main.qml" line="4098"/>
        <source>%1 Panes</source>
        <translation>%1 panes</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4104"/>
        <source>Gruppe: %1</source>
        <translation>Group: %1</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3441"/>
        <location filename="../qml/Main.qml" line="3385"/>
        <location filename="../qml/Main.qml" line="5048"/>
        <location filename="../qml/Main.qml" line="5396"/>
        <source>Neue Gruppe …</source>
        <translation>New group …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3036"/>
        <location filename="../qml/Main.qml" line="2985"/>
        <source>Beim Start automatisch nach Updates suchen</source>
        <translation>Check for updates automatically at startup</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3283"/>
        <location filename="../qml/Main.qml" line="3233"/>
        <source>MCP-Server: an (%1:%2)</source>
        <translation>MCP server: on (%1:%2)</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3332"/>
        <location filename="../qml/Main.qml" line="3282"/>
        <source>Neu</source>
        <translation>New</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3376"/>
        <location filename="../qml/Main.qml" line="3326"/>
        <source>Teilen</source>
        <translation>Split</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3392"/>
        <location filename="../qml/Main.qml" line="3342"/>
        <source>Zoom</source>
        <translation>Zoom</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3415"/>
        <location filename="../qml/Main.qml" line="3359"/>
        <source>&amp;Session</source>
        <translation>&amp;Session</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3446"/>
        <location filename="../qml/Main.qml" line="3390"/>
        <location filename="../qml/Main.qml" line="5056"/>
        <location filename="../qml/Main.qml" line="5401"/>
        <source>Aus Gruppe entfernen</source>
        <translation>Remove from group</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3485"/>
        <location filename="../qml/Main.qml" line="3423"/>
        <source>&amp;Fenster</source>
        <translation>&amp;Window</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3524"/>
        <source>Seitenleiste ausklappen (%1)</source>
        <translation>Expand sidebar (%1)</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3701"/>
        <source>Commit: %1</source>
        <translation>Commit: %1</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3701"/>
        <source>Branch: %1</source>
        <translation>Branch: %1</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3704"/>
        <source>Klick auf ⏱ zeigt den Text</source>
        <translation>click ⏱ to see the text</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4115"/>
        <source>Exakt wiederherstellbar</source>
        <translation>Can be restored exactly</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4116"/>
        <source>Nicht exakt wiederherstellbar</source>
        <translation>Can&apos;t be restored exactly</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4895"/>
        <source>Rolle und Zugehörigkeit …</source>
        <translation>Role and membership …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4898"/>
        <source>Übersicht schließen</source>
        <translation>Close overview</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="5066"/>
        <location filename="../qml/Main.qml" line="5416"/>
        <source>Controller-Markierung entfernen</source>
        <translation>Remove Controller Marker</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="5079"/>
        <source>Gruppe nach oben</source>
        <translation>Move Group Up</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="5083"/>
        <source>Gruppe nach unten</source>
        <translation>Move Group Down</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="5088"/>
        <source>Gruppe umbenennen …</source>
        <translation>Rename group …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="5092"/>
        <source>Gruppe auflösen</source>
        <translation>Dissolve group</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4307"/>
        <location filename="../qml/Main.qml" line="5106"/>
        <source>In die Warteschlange einreihen</source>
        <translation>Add to queue</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4326"/>
        <location filename="../qml/Main.qml" line="5125"/>
        <source>Der Text wird abgeschickt, sobald die Session frei ist. Arbeitet dort gerade ein Agent, wartet er — so landet er nicht mitten in dessen Ausgabe.</source>
        <translation>The text is sent as soon as the session is free. If an agent is working there, it waits — so it does not end up in the middle of that agent&apos;s output.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4331"/>
        <location filename="../qml/Main.qml" line="5130"/>
        <source>z. B. Danach bitte die Tests laufen lassen</source>
        <translation>e.g. Afterwards please run the tests</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4348"/>
        <location filename="../qml/Main.qml" line="5147"/>
        <source>Wartende Nachrichten</source>
        <translation>Waiting messages</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4377"/>
        <location filename="../qml/Main.qml" line="5176"/>
        <source>Sie haben in Session #%1 getippt und noch nicht abgeschickt. Die Nachrichten warten, bis Sie dort mit Enter abschicken oder mit Strg+C verwerfen — so landet nichts in Ihrem Entwurf.</source>
        <translation>You have typed in session #%1 and not sent it yet. The messages wait until you send with Enter or discard with Ctrl+C there — so nothing ends up in your draft.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4378"/>
        <location filename="../qml/Main.qml" line="5177"/>
        <source>Die Nachrichten gehen an Session #%1, sobald sie frei ist.</source>
        <translation>The messages go to session #%1 as soon as it is free.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4383"/>
        <location filename="../qml/Main.qml" line="5182"/>
        <source>Es wartet nichts mehr.</source>
        <translation>Nothing is waiting any more.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4411"/>
        <location filename="../qml/Main.qml" line="5210"/>
        <source>Von %1</source>
        <translation>From %1</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4411"/>
        <location filename="../qml/Main.qml" line="5210"/>
        <source>Absender unbekannt</source>
        <translation>Sender unknown</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4417"/>
        <location filename="../qml/Main.qml" line="5216"/>
        <source>Entfernen</source>
        <translation>Remove</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4446"/>
        <location filename="../qml/Main.qml" line="5245"/>
        <source>Meine Eingabezeile ist leer — jetzt zustellen</source>
        <translation>My input line is empty — deliver now</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4462"/>
        <location filename="../qml/Main.qml" line="5261"/>
        <source>Nur wählen, wenn in der Eingabezeile der Session nichts von Ihnen steht. Sonst wird die Nachricht an Ihren Text angehängt und mit ihm abgeschickt.</source>
        <translation>Only choose this if nothing of yours is in the session’s input line. Otherwise the message is appended to your text and sent along with it.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4472"/>
        <location filename="../qml/Main.qml" line="5271"/>
        <source>Gruppe umbenennen</source>
        <translation>Rename group</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4472"/>
        <location filename="../qml/Main.qml" line="5271"/>
        <source>Neue Gruppe</source>
        <translation>New group</translation>
    </message>
    <message>
        <source>Sitzungen einer Gruppe stehen in der Seitenleiste zusammen und lassen sich gemeinsam ein- und ausklappen.</source>
        <translation type="vanished">Sessions in a group are listed together in the sidebar and can be collapsed and expanded as one.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4497"/>
        <location filename="../qml/Main.qml" line="5296"/>
        <source>z. B. Release 1.5</source>
        <translation>e.g. Release 1.5</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4573"/>
        <location filename="../qml/Main.qml" line="5469"/>
        <source>QTmux beenden?</source>
        <translation>Quit QTmux?</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4613"/>
        <location filename="../qml/Main.qml" line="5509"/>
        <source>… und %1 weitere</source>
        <translation>… and %1 more</translation>
    </message>
    <message>
        <source>Rendering</source>
        <translation type="vanished">Rendering</translation>
    </message>
    <message>
        <source>GPU-Glyph-Atlas (schneller; aus = QPainter-Fallback)</source>
        <translation type="vanished">GPU glyph atlas (faster; off = QPainter fallback)</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2997"/>
        <location filename="../qml/Main.qml" line="2949"/>
        <source>Vor dem Beenden nachfragen</source>
        <translation>Ask before quitting</translation>
    </message>
    <message>
        <source>Beenden schließt alle Sitzungen samt laufender Prozesse.</source>
        <translation type="vanished">Quitting closes all sessions along with their running processes.</translation>
    </message>
    <message>
        <source>Agenten-Steuerung (MCP)</source>
        <translation type="vanished">Agent control (MCP)</translation>
    </message>
    <message>
        <source>MCP-Server aktiv (nur 127.0.0.1)</source>
        <translation type="vanished">MCP server enabled (127.0.0.1 only)</translation>
    </message>
    <message>
        <source>Übernehmen</source>
        <translation type="vanished">Apply</translation>
    </message>
    <message>
        <source>Wird gespeichert und beim nächsten Start verwendet. Die Umgebungsvariable QTMUX_MCP_PORT hat Vorrang.</source>
        <translation type="vanished">Saved and used on the next start. The environment variable QTMUX_MCP_PORT takes precedence.</translation>
    </message>
    <message>
        <source>Agenten-Benachrichtigungen</source>
        <translation type="vanished">Agent notifications</translation>
    </message>
    <message>
        <source>#%1 · %2</source>
        <translation type="vanished">#%1 · %2</translation>
    </message>
    <message>
        <source>#%1</source>
        <translation type="vanished">#%1</translation>
    </message>
    <message>
        <source>Arten:</source>
        <translation type="vanished">Kinds:</translation>
    </message>
    <message>
        <source>fertig</source>
        <translation type="vanished">done</translation>
    </message>
    <message>
        <source>Frage</source>
        <translation type="vanished">question</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="1096"/>
        <location filename="../qml/Main.qml" line="1075"/>
        <source>Fehler</source>
        <translation>error</translation>
    </message>
    <message>
        <source>Keine Sessions geöffnet.</source>
        <translation type="vanished">No sessions open.</translation>
    </message>
    <message>
        <source>Tastenkürzel</source>
        <translation type="vanished">Keyboard shortcuts</translation>
    </message>
    <message>
        <source>(keins)</source>
        <translation type="vanished">(none)</translation>
    </message>
    <message>
        <source>Standard</source>
        <translation type="vanished">Default</translation>
    </message>
    <message>
        <source>Alle Kürzel zurücksetzen</source>
        <translation type="vanished">Reset all shortcuts</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3058"/>
        <location filename="../qml/Main.qml" line="792"/>
        <location filename="../qml/Main.qml" line="771"/>
        <location filename="../qml/Main.qml" line="3008"/>
        <source>Einstellungen</source>
        <translation>Settings</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3340"/>
        <location filename="../qml/Main.qml" line="3047"/>
        <location filename="../qml/Main.qml" line="430"/>
        <location filename="../qml/Main.qml" line="388"/>
        <location filename="../qml/Main.qml" line="2997"/>
        <location filename="../qml/Main.qml" line="3290"/>
        <source>%1 (Plugin)</source>
        <translation>%1 (Plugin)</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="780"/>
        <location filename="../qml/Main.qml" line="758"/>
        <source>Befehlspalette</source>
        <translation>Command palette</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2947"/>
        <location filename="../qml/Main.qml" line="2802"/>
        <location filename="../qml/Main.qml" line="2432"/>
        <location filename="../qml/Main.qml" line="2384"/>
        <location filename="../qml/Main.qml" line="2754"/>
        <location filename="../qml/Main.qml" line="2899"/>
        <source>Secrets-Vault …</source>
        <translation>Secrets Vault …</translation>
    </message>
    <message numerus="yes">
        <source>%n Pane(n)</source>
        <translation type="vanished">
            <numerusform>%n pane</numerusform>
            <numerusform>%n panes</numerusform>
        </translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4492"/>
        <location filename="../qml/Main.qml" line="5291"/>
        <source>Fenster einer Gruppe stehen in der Seitenleiste zusammen und lassen sich gemeinsam ein- und ausklappen.</source>
        <translation>Windows in a group are listed together in the sidebar and can be collapsed and expanded as one.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2476"/>
        <location filename="../qml/Main.qml" line="2428"/>
        <location filename="../qml/Main.qml" line="5338"/>
        <source>Umbenennen …</source>
        <translation>Rename …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="5320"/>
        <source>Wartende Nachrichten …</source>
        <translation>Waiting messages …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="5328"/>
        <source>Eingabe freigeben (Zeile ist leer)</source>
        <translation>Release input (line is empty)</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="5343"/>
        <source>Automatischer Name</source>
        <translation>Automatic Name</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="5408"/>
        <source>Fenster schließen</source>
        <translation>Close Window</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4540"/>
        <location filename="../qml/Main.qml" line="5436"/>
        <source>Fenster umbenennen</source>
        <translation>Rename Window</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4555"/>
        <location filename="../qml/Main.qml" line="5451"/>
        <source>Leer lassen = automatischer Name (Titel des aktiven Panes).</source>
        <translation>Leave empty = automatic name (title of the active pane).</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4560"/>
        <location filename="../qml/Main.qml" line="5456"/>
        <source>z. B. Build, Server, Logs</source>
        <translation>e.g. Build, Server, Logs</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4585"/>
        <location filename="../qml/Main.qml" line="5481"/>
        <source>Beim Beenden werden alle offenen Sitzungen samt ihrer laufenden Prozesse und Verbindungen geschlossen.</source>
        <translation>Quitting closes all open sessions along with their running processes and connections.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4588"/>
        <location filename="../qml/Main.qml" line="5484"/>
        <source>Offene Sitzungen:</source>
        <translation>Open sessions:</translation>
    </message>
    <message>
        <source>Tastenkürzel ändern</source>
        <translation type="vanished">Change shortcut</translation>
    </message>
    <message>
        <source>Neues Kürzel für „%1“</source>
        <translation type="vanished">New shortcut for “%1”</translation>
    </message>
    <message>
        <source>Tasten drücken …</source>
        <translation type="vanished">Press keys …</translation>
    </message>
    <message>
        <source>Bereits belegt von: %1</source>
        <translation type="vanished">Already assigned to: %1</translation>
    </message>
    <message>
        <source>Leeren</source>
        <translation type="vanished">Clear</translation>
    </message>
    <message>
        <source>Auf Standard</source>
        <translation type="vanished">To default</translation>
    </message>
    <message>
        <source>Mehrere nacheinander gedrückte Akkorde ergeben eine Tastenfolge (max. 4). Esc bricht ab, Eingabe bestätigt.</source>
        <translation type="vanished">Several chords pressed in sequence form a key sequence (max. 4). Esc cancels, Enter confirms.</translation>
    </message>
    <message>
        <source>Bitte einen Port zwischen 1024 und 65535 angeben.</source>
        <translation type="vanished">Please enter a port between 1024 and 65535.</translation>
    </message>
    <message>
        <source>Port %1 ließ sich nicht öffnen (belegt?). Server ist aus.</source>
        <translation type="vanished">Port %1 could not be opened (already in use?). Server is off.</translation>
    </message>
    <message>
        <source>Erscheinungsbild</source>
        <translation type="vanished">Appearance</translation>
    </message>
    <message>
        <source>Design</source>
        <translation type="vanished">Theme</translation>
    </message>
    <message>
        <source>Wie System</source>
        <translation type="vanished">Follow System</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2732"/>
        <location filename="../qml/Main.qml" line="2684"/>
        <source>Hell</source>
        <translation>Light</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2732"/>
        <location filename="../qml/Main.qml" line="2684"/>
        <source>Dunkel</source>
        <translation>Dark</translation>
    </message>
    <message>
        <source>Farbschema (Dunkel)</source>
        <translation type="vanished">Color scheme (dark)</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3119"/>
        <location filename="../qml/Main.qml" line="940"/>
        <location filename="../qml/Main.qml" line="919"/>
        <location filename="../qml/Main.qml" line="3069"/>
        <source>Fenster</source>
        <translation>Window</translation>
    </message>
    <message>
        <source>Quake-Modus: per globalem Hotkey ein-/ausblenden</source>
        <translation type="vanished">Quake mode: toggle via global hotkey</translation>
    </message>
    <message>
        <source>Globaler Hotkey: Strg+^ (blendet QTmux überall ein/aus)</source>
        <translation type="vanished">Global hotkey: Ctrl+` (toggles QTmux from anywhere)</translation>
    </message>
    <message>
        <source>Derzeit nur unter macOS verfügbar.</source>
        <translation type="vanished">Currently available on macOS only.</translation>
    </message>
    <message>
        <source>Farbschema</source>
        <translation type="vanished">Color scheme</translation>
    </message>
    <message>
        <source>Importieren …</source>
        <translation type="vanished">Import …</translation>
    </message>
    <message>
        <source>Farbschema (Hell)</source>
        <translation type="vanished">Color scheme (light)</translation>
    </message>
    <message>
        <source>Terminal</source>
        <translation type="vanished">Terminal</translation>
    </message>
    <message>
        <source>Schriftart</source>
        <translation type="vanished">Font</translation>
    </message>
    <message>
        <source>Schriftgröße</source>
        <translation type="vanished">Font size</translation>
    </message>
    <message>
        <source>Ligaturen</source>
        <translation type="vanished">Ligatures</translation>
    </message>
    <message>
        <source>Programmier-Ligaturen (z. B. FiraCode)</source>
        <translation type="vanished">Programming ligatures (e.g. FiraCode)</translation>
    </message>
    <message>
        <source>Eingabe &amp; Zwischenablage</source>
        <translation type="vanished">Input &amp; Clipboard</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2958"/>
        <location filename="../qml/Main.qml" line="791"/>
        <location filename="../qml/Main.qml" line="769"/>
        <location filename="../qml/Main.qml" line="2910"/>
        <source>Design umschalten</source>
        <translation>Toggle theme</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2970"/>
        <location filename="../qml/Main.qml" line="787"/>
        <location filename="../qml/Main.qml" line="765"/>
        <location filename="../qml/Main.qml" line="2922"/>
        <source>MCP-Server umschalten</source>
        <translation>Toggle MCP server</translation>
    </message>
    <message>
        <source>Session %1</source>
        <translation type="vanished">Session %1</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3119"/>
        <location filename="../qml/Main.qml" line="3069"/>
        <source>Wechseln zu: %1</source>
        <translation>Switch to: %1</translation>
    </message>
    <message>
        <source>Session</source>
        <translation type="vanished">Session</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2888"/>
        <location filename="../qml/Main.qml" line="2840"/>
        <source>Befehl suchen …</source>
        <translation>Search command …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3265"/>
        <location filename="../qml/Main.qml" line="3215"/>
        <source>Keine Treffer</source>
        <translation>No matches</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2945"/>
        <location filename="../qml/Main.qml" line="2791"/>
        <location filename="../qml/Main.qml" line="2418"/>
        <location filename="../qml/Main.qml" line="2370"/>
        <location filename="../qml/Main.qml" line="2743"/>
        <location filename="../qml/Main.qml" line="2897"/>
        <source>Neue serielle Verbindung …</source>
        <translation>New Serial Connection …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3690"/>
        <location filename="../qml/Main.qml" line="4364"/>
        <source>Serielle Verbindung</source>
        <translation>Serial Connection</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3871"/>
        <location filename="../qml/Main.qml" line="3816"/>
        <location filename="../qml/Main.qml" line="3707"/>
        <location filename="../qml/Main.qml" line="3671"/>
        <location filename="../qml/Main.qml" line="4345"/>
        <location filename="../qml/Main.qml" line="4381"/>
        <location filename="../qml/Main.qml" line="4490"/>
        <location filename="../qml/Main.qml" line="4545"/>
        <source>Port</source>
        <translation>Port</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3873"/>
        <location filename="../qml/Main.qml" line="3713"/>
        <location filename="../qml/Main.qml" line="4387"/>
        <location filename="../qml/Main.qml" line="4547"/>
        <source>Baudrate</source>
        <translation>Baud Rate</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3723"/>
        <location filename="../qml/Main.qml" line="4397"/>
        <source>Keine seriellen Ports gefunden.</source>
        <translation>No serial ports found.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3801"/>
        <location filename="../qml/Main.qml" line="699"/>
        <location filename="../qml/Main.qml" line="677"/>
        <location filename="../qml/Main.qml" line="4475"/>
        <source>Shell</source>
        <translation>Shell</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3801"/>
        <location filename="../qml/Main.qml" line="699"/>
        <location filename="../qml/Main.qml" line="677"/>
        <location filename="../qml/Main.qml" line="4475"/>
        <source>SSH</source>
        <translation>SSH</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3801"/>
        <location filename="../qml/Main.qml" line="699"/>
        <location filename="../qml/Main.qml" line="677"/>
        <location filename="../qml/Main.qml" line="4475"/>
        <source>Seriell</source>
        <translation>Serial</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="411"/>
        <location filename="../qml/Main.qml" line="369"/>
        <source>SSH …</source>
        <translation>SSH …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="418"/>
        <location filename="../qml/Main.qml" line="376"/>
        <source>Seriell …</source>
        <translation>Serial …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2334"/>
        <location filename="../qml/Main.qml" line="2286"/>
        <source>Im Terminal suchen …</source>
        <translation>Find in terminal …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2944"/>
        <location filename="../qml/Main.qml" line="2786"/>
        <location filename="../qml/Main.qml" line="2411"/>
        <location filename="../qml/Main.qml" line="2363"/>
        <location filename="../qml/Main.qml" line="2738"/>
        <location filename="../qml/Main.qml" line="2896"/>
        <source>Neue SSH-Verbindung …</source>
        <translation>New SSH Connection …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2946"/>
        <location filename="../qml/Main.qml" line="2796"/>
        <location filename="../qml/Main.qml" line="2425"/>
        <location filename="../qml/Main.qml" line="2377"/>
        <location filename="../qml/Main.qml" line="2748"/>
        <location filename="../qml/Main.qml" line="2898"/>
        <source>Verbindungen verwalten …</source>
        <translation>Manage Connections …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3017"/>
        <location filename="../qml/Main.qml" line="2966"/>
        <source>Unterhaltung fortsetzen: gar nicht</source>
        <translation>Continue conversation: not at all</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3018"/>
        <location filename="../qml/Main.qml" line="2967"/>
        <source>Unterhaltung fortsetzen: jüngste im Verzeichnis</source>
        <translation>Continue conversation: most recent in directory</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3019"/>
        <location filename="../qml/Main.qml" line="2968"/>
        <source>Unterhaltung fortsetzen: Auswahl beim Start</source>
        <translation>Continue conversation: pick at startup</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3020"/>
        <location filename="../qml/Main.qml" line="2969"/>
        <source>Unterhaltung fortsetzen: gemeldete Sitzung</source>
        <translation>Continue conversation: reported session</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3031"/>
        <location filename="../qml/Main.qml" line="2980"/>
        <source>Fenster umbenennen …</source>
        <translation>Rename window …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3057"/>
        <location filename="../qml/Main.qml" line="3007"/>
        <source>Standard-Shell: %1</source>
        <translation>Default shell: %1</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3066"/>
        <location filename="../qml/Main.qml" line="3016"/>
        <source>Einstellungen: %1 …</source>
        <translation>Settings: %1 …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3080"/>
        <location filename="../qml/Main.qml" line="3030"/>
        <source>SFTP: %1</source>
        <translation>SFTP: %1</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3090"/>
        <location filename="../qml/Main.qml" line="3040"/>
        <source>Aktives Fenster</source>
        <translation>Active Window</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3091"/>
        <location filename="../qml/Main.qml" line="3041"/>
        <source>Fenster gruppieren …</source>
        <translation>Group Window …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3095"/>
        <location filename="../qml/Main.qml" line="3045"/>
        <source>Fenster zu Gruppe: %1</source>
        <translation>Window to Group: %1</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3099"/>
        <location filename="../qml/Main.qml" line="3049"/>
        <source>Fenster aus Gruppe nehmen</source>
        <translation>Remove Window from Group</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3108"/>
        <location filename="../qml/Main.qml" line="3058"/>
        <source>Gruppe nach oben: %1</source>
        <translation>Move Group Up: %1</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3111"/>
        <location filename="../qml/Main.qml" line="3061"/>
        <source>Gruppe nach unten: %1</source>
        <translation>Move Group Down: %1</translation>
    </message>
    <message>
        <source>Sessions beim Start wiederherstellen</source>
        <translation type="vanished">Restore sessions on start</translation>
    </message>
    <message>
        <source>Ohne Verlauf</source>
        <translation type="vanished">Without history</translation>
    </message>
    <message>
        <source>Alles</source>
        <translation type="vanished">Everything</translation>
    </message>
    <message>
        <source>Unterhaltung fortsetzen</source>
        <translation type="vanished">Continue conversation</translation>
    </message>
    <message>
        <source>Gar nicht</source>
        <translation type="vanished">Not at all</translation>
    </message>
    <message>
        <source>Jüngste im Verzeichnis</source>
        <translation type="vanished">Most recent in directory</translation>
    </message>
    <message>
        <source>Auswahl beim Start</source>
        <translation type="vanished">Pick at startup</translation>
    </message>
    <message>
        <source>Gemeldete Sitzung</source>
        <translation type="vanished">Reported session</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3596"/>
        <location filename="../qml/Main.qml" line="4270"/>
        <source>⟫ Eingabe geht an ALLE Sessions — Strg/Cmd+Umschalt+B zum Beenden</source>
        <translation>⟫ Input goes to ALL sessions — Ctrl/Cmd+Shift+B to stop</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3640"/>
        <location filename="../qml/Main.qml" line="4314"/>
        <source>SSH-Verbindung</source>
        <translation>SSH Connection</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3812"/>
        <location filename="../qml/Main.qml" line="3667"/>
        <location filename="../qml/Main.qml" line="4341"/>
        <location filename="../qml/Main.qml" line="4486"/>
        <source>Host</source>
        <translation>Host</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3814"/>
        <location filename="../qml/Main.qml" line="3669"/>
        <location filename="../qml/Main.qml" line="4343"/>
        <location filename="../qml/Main.qml" line="4488"/>
        <source>Benutzer</source>
        <translation>User</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3818"/>
        <location filename="../qml/Main.qml" line="3673"/>
        <location filename="../qml/Main.qml" line="4347"/>
        <location filename="../qml/Main.qml" line="4492"/>
        <source>Identity-Datei</source>
        <translation>Identity File</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3884"/>
        <location filename="../qml/Main.qml" line="3677"/>
        <location filename="../qml/Main.qml" line="4351"/>
        <location filename="../qml/Main.qml" line="4558"/>
        <source>Passwort/Schlüssel werden im Terminal abgefragt (System-ssh).</source>
        <translation>Password/key will be requested in the terminal (system ssh).</translation>
    </message>
    <message>
        <source>Agent-Steuerung</source>
        <translation type="vanished">Agent Control</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2771"/>
        <location filename="../qml/Main.qml" line="2723"/>
        <source>Neue Session: %1</source>
        <translation>New session: %1</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2778"/>
        <location filename="../qml/Main.qml" line="2730"/>
        <source>Session-Typ wählen</source>
        <translation>Select session type</translation>
    </message>
    <message>
        <source>MCP-Server: an (127.0.0.1:%1)</source>
        <translation type="vanished">MCP Server: on (127.0.0.1:%1)</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3284"/>
        <location filename="../qml/Main.qml" line="3234"/>
        <source>MCP-Server: aus</source>
        <translation>MCP Server: off</translation>
    </message>
    <message>
        <source>Datei</source>
        <translation type="vanished">File</translation>
    </message>
    <message>
        <source>Bearbeiten</source>
        <translation type="vanished">Edit</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2979"/>
        <location filename="../qml/Main.qml" line="2317"/>
        <location filename="../qml/Main.qml" line="2269"/>
        <location filename="../qml/Main.qml" line="2931"/>
        <source>Kopieren</source>
        <translation>Copy</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="2980"/>
        <location filename="../qml/Main.qml" line="2325"/>
        <location filename="../qml/Main.qml" line="2277"/>
        <location filename="../qml/Main.qml" line="2932"/>
        <source>Einfügen</source>
        <translation>Paste</translation>
    </message>
    <message>
        <source>Ansicht</source>
        <translation type="vanished">View</translation>
    </message>
    <message>
        <source>Sprache</source>
        <translation type="vanished">Language</translation>
    </message>
    <message>
        <source>Agent</source>
        <translation type="vanished">Agent</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3463"/>
        <location filename="../qml/Main.qml" line="3407"/>
        <source>Neue Agent-Session …</source>
        <translation>New Agent Session …</translation>
    </message>
    <message>
        <source>Hilfe</source>
        <translation type="vanished">Help</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4134"/>
        <location filename="../qml/Main.qml" line="3294"/>
        <location filename="../qml/Main.qml" line="3037"/>
        <location filename="../qml/Main.qml" line="2458"/>
        <location filename="../qml/Main.qml" line="793"/>
        <location filename="../qml/Main.qml" line="772"/>
        <location filename="../qml/Main.qml" line="2410"/>
        <location filename="../qml/Main.qml" line="2986"/>
        <location filename="../qml/Main.qml" line="3244"/>
        <location filename="../qml/Main.qml" line="4808"/>
        <source>Über QTmux</source>
        <translation>About QTmux</translation>
    </message>
    <message>
        <source>Agent: %1</source>
        <translation type="vanished">Agent: %1</translation>
    </message>
    <message>
        <source>+  Neue Session</source>
        <translation type="vanished">+  New Session</translation>
    </message>
    <message>
        <source>QTmux — plattformübergreifender Multi-KI-Agenten-Terminal.
Qt %1</source>
        <translation type="vanished">QTmux — cross-platform multi-AI-agent terminal.
Qt %1</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="758"/>
        <location filename="../qml/Main.qml" line="736"/>
        <source>Standard-Shell</source>
        <translation>Default Shell</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="155"/>
        <source>Projekt: %1 · %2</source>
        <translation>Project: %1 · %2</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="156"/>
        <source>Projekt: %1</source>
        <translation>Project: %1</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3012"/>
        <location filename="../qml/Main.qml" line="3409"/>
        <source>Projekt anlegen …</source>
        <translation>Create project …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="3013"/>
        <location filename="../qml/Main.qml" line="3470"/>
        <source>Rollensatz anlegen …</source>
        <translation>Create role set …</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4208"/>
        <source>Projekt „%1“ angelegt.</source>
        <translation>Project “%1” created.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4214"/>
        <source>Verzeichnis für das Projekt</source>
        <translation>Directory for the project</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4227"/>
        <source>Rollensatz angelegt: %1 Sitzungen im Projekt „%2“.</source>
        <translation>Role set created: %1 sessions in project “%2”.</translation>
    </message>
    <message>
        <location filename="../qml/Main.qml" line="4232"/>
        <source>Verzeichnis für den Rollensatz</source>
        <translation>Directory for the role set</translation>
    </message>
</context>
<context>
    <name>McpAccess</name>
    <message>
        <location filename="../src/server/McpAccess.cpp" line="24"/>
        <source>Ungültige Bind-Adresse „%1“. Erlaubt sind IP-Literale (z. B. 127.0.0.1, 0.0.0.0, 192.168.0.10) sowie localhost/any. Es bleibt bei 127.0.0.1.</source>
        <translation>Invalid bind address “%1”. Allowed are IP literals (e.g. 127.0.0.1, 0.0.0.0, 192.168.0.10) as well as localhost/any. Falling back to 127.0.0.1.</translation>
    </message>
    <message>
        <location filename="../src/server/McpAccess.cpp" line="108"/>
        <source>MCP-Server nicht gestartet: Bindung an %1 macht ihn über das Netz erreichbar, es ist aber kein Zugriffs-Token gesetzt. Über MCP lässt sich beliebiger Text in laufende Terminals schreiben — ein Token ist deshalb Pflicht. Setzen in den Einstellungen (Agenten → MCP-Server) oder per QTMUX_MCP_TOKEN.</source>
        <translation>MCP server not started: binding to %1 makes it reachable over the network, but no access token is set. MCP can type arbitrary text into running terminals — a token is therefore mandatory. Set one in Settings (Agents → MCP server) or via QTMUX_MCP_TOKEN.</translation>
    </message>
</context>
<context>
    <name>OverviewCard</name>
    <message>
        <location filename="../qml/overview/OverviewCard.qml" line="83"/>
        <source>läuft nicht</source>
        <translation>not running</translation>
    </message>
</context>
<context>
    <name>OverviewView</name>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="41"/>
        <source>beauftragt</source>
        <translation>assigned</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="42"/>
        <source>in Arbeit</source>
        <translation>in progress</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="43"/>
        <source>zur Prüfung</source>
        <translation>in review</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="44"/>
        <source>Nachbesserung</source>
        <translation>rework</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="45"/>
        <source>freigegeben</source>
        <translation>approved</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="46"/>
        <source>darf ausliefern</source>
        <translation>cleared to ship</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="76"/>
        <source>freigegeben · wartet auf Sie</source>
        <translation>approved · waiting for you</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="77"/>
        <source>zur Prüfung · %1 von %2</source>
        <translation>in review · %1 of %2</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="96"/>
        <source>%1 · %2 von %3 Toren bestanden</source>
        <translation>%1 · %2 of %3 gates passed</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="108"/>
        <source>%1 · %2</source>
        <translation>%1 · %2</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="298"/>
        <source>Terminals</source>
        <translation>Terminals</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="303"/>
        <source>Übersicht</source>
        <translation>Overview</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="315"/>
        <source>Filtern: Name, Rolle, Kennung …</source>
        <translation>Filter: name, role, ID …</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="337"/>
        <source>Verkleinern</source>
        <translation>Zoom out</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="344"/>
        <source>%1 %</source>
        <translation>%1 %</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="352"/>
        <source>Vergrößern</source>
        <translation>Zoom in</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="358"/>
        <source>Alles ausklappen</source>
        <translation>Expand all</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="358"/>
        <source>Alles einklappen</source>
        <translation>Collapse all</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="419"/>
        <source>Ohne Projekt</source>
        <translation>No project</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="422"/>
        <source>zum Zuordnen in ein Projekt ziehen</source>
        <translation>drag into a project to assign</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="443"/>
        <source>steuert</source>
        <translation>directs</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="471"/>
        <source>Rolle zuweisen</source>
        <translation>Assign role</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="473"/>
        <source>Zeichen auf eine Karte ziehen</source>
        <translation>drag a symbol onto a card</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="530"/>
        <source>Noch keine Projekte</source>
        <translation>No projects yet</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="539"/>
        <source>Ein Projekt fasst Sitzungen zusammen, die an denselben Verzeichnissen arbeiten. Danach geben Sie ihnen hier Rollen.</source>
        <translation>A project groups sessions that work in the same directories. Then you give them roles here.</translation>
    </message>
    <message>
        <location filename="../qml/overview/OverviewView.qml" line="546"/>
        <source>Projekt anlegen …</source>
        <translation>Create project …</translation>
    </message>
</context>
<context>
    <name>PrefsWindow</name>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="22"/>
        <location filename="../qml/PrefsWindow.qml" line="298"/>
        <source>Einstellungen</source>
        <translation>Settings</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="110"/>
        <source>Allgemein</source>
        <translation>General</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="114"/>
        <source>Erscheinungsbild</source>
        <translation>Appearance</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="115"/>
        <source>Darstellung &amp; Shell</source>
        <translation>Appearance &amp; shell</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="116"/>
        <source>Eingabe &amp; Zwischenablage</source>
        <translation>Input &amp; Clipboard</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="131"/>
        <source>Terminal</source>
        <translation>Terminal</translation>
    </message>
    <message>
        <source>Eingabe</source>
        <translation type="vanished">Input</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="117"/>
        <source>Agenten &amp; MCP</source>
        <translation>Agents &amp; MCP</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="118"/>
        <source>Tastenkürzel</source>
        <translation>Keyboard shortcuts</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="119"/>
        <source>Verbindungen</source>
        <translation>Connections</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="120"/>
        <location filename="../qml/PrefsWindow.qml" line="236"/>
        <source>Secrets-Vault</source>
        <translation>Secrets Vault</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="121"/>
        <location filename="../qml/PrefsWindow.qml" line="237"/>
        <source>Erweiterungen</source>
        <translation>Extensions</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="130"/>
        <source>Arbeitsplatz</source>
        <translation>Workspace</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="132"/>
        <source>Agenten &amp; Geräte</source>
        <translation>Agents &amp; devices</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="166"/>
        <source>%1 Abos</source>
        <translation>%1 subscriptions</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="173"/>
        <source>%1 geändert</source>
        <translation>%1 changed</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="180"/>
        <source>gesperrt</source>
        <translation>locked</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="209"/>
        <source>Design</source>
        <translation>Theme</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="210"/>
        <source>Sprache</source>
        <translation>Language</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="211"/>
        <source>Vor dem Beenden nachfragen</source>
        <translation>Ask before quitting</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="212"/>
        <source>Sessions beim Start wiederherstellen</source>
        <translation>Restore sessions on start</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="213"/>
        <source>Quake-Modus</source>
        <translation>Quake mode</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="214"/>
        <source>Ruhezustand verhindern</source>
        <translation>Prevent sleep</translation>
    </message>
    <message>
        <source>Automatisch nach Updates suchen</source>
        <translation type="vanished">Check for updates automatically</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="217"/>
        <source>Farbschema (Dunkel)</source>
        <translation>Color scheme (dark)</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="218"/>
        <source>Farbschema (Hell)</source>
        <translation>Color scheme (light)</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="219"/>
        <source>Schriftart</source>
        <translation>Font</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="220"/>
        <source>Schriftgröße</source>
        <translation>Font size</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="221"/>
        <source>Ligaturen</source>
        <translation>Ligatures</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="222"/>
        <source>GPU-Glyph-Atlas</source>
        <translation>GPU glyph atlas</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="223"/>
        <source>Programmen melden, dass QTmux Hyperlinks versteht</source>
        <translation>Tell programs that QTmux understands hyperlinks</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="224"/>
        <source>Standard-Shell</source>
        <translation>Default Shell</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="225"/>
        <source>Auswahl automatisch kopieren</source>
        <translation>Copy on select</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="226"/>
        <source>Rechtsklick fügt ein</source>
        <translation>Right-click pastes</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="227"/>
        <source>Vor mehrzeiligem Einfügen warnen</source>
        <translation>Warn before multiline paste</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="228"/>
        <source>Programme dürfen die Zwischenablage füllen</source>
        <translation>Programs may set the clipboard</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="229"/>
        <source>Mausrad in Vollbild-Anwendungen</source>
        <translation>Mouse wheel in full-screen applications</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="230"/>
        <source>Agenten beim Start wiederherstellen</source>
        <translation>Restore agents on start</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="231"/>
        <source>Unterhaltung fortsetzen</source>
        <translation>Continue conversation</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="232"/>
        <source>Stillstand melden</source>
        <translation>Report stalls</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="233"/>
        <source>Benachrichtigungen</source>
        <translation>Notifications</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="234"/>
        <source>MCP-Server</source>
        <translation>MCP server</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="235"/>
        <source>Verbindungsprofile</source>
        <translation>Connection profiles</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="321"/>
        <source>Suchen — z. B. „Ligaturen“</source>
        <translation>Search — e.g. “Ligatures”</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="402"/>
        <source>Zurücksetzen</source>
        <translation>Reset</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="409"/>
        <source>Diese Seite zurücksetzen</source>
        <translation>Reset this page</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="417"/>
        <source>Alle Einstellungen zurücksetzen …</source>
        <translation>Reset all settings …</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="424"/>
        <source>Import / Export</source>
        <translation>Import / export</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="431"/>
        <source>Exportieren …</source>
        <translation>Export …</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="435"/>
        <source>Importieren …</source>
        <translation>Import …</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="585"/>
        <source>Alles wirkt sofort.</source>
        <translation>Everything applies instantly.</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="658"/>
        <source>%1 zurückgesetzt</source>
        <translation>%1 reset</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="663"/>
        <source>%1 zurückgesetzt: %2 Einstellungen</source>
        <translation>%1 reset: %2 settings</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="664"/>
        <source>Nichts zurückzusetzen — diese Seite steht auf den Standardwerten.</source>
        <translation>Nothing to reset — this page is at its default values.</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="674"/>
        <source>Alle Einstellungen zurücksetzen?</source>
        <translation>Reset all settings?</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="680"/>
        <source>%1 Einstellungen zurückgesetzt.</source>
        <translation>%1 settings reset.</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="683"/>
        <source>Alle Einstellungen gehen auf die Werkseinstellung zurück — Design, Sprache, Terminal, Kürzel, Farbschemata und Verbindungsprofile.

Nicht angetastet werden: die offenen Fenster und Sessions sowie der Secrets-Vault (der liegt verschlüsselt außerhalb der Einstellungen).</source>
        <translation>All settings return to their factory values — appearance, language, terminal, shortcuts, colour schemes and connection profiles.

Left untouched: the open windows and sessions, and the secrets vault (which is stored encrypted outside the settings).</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="698"/>
        <location filename="../qml/PrefsWindow.qml" line="787"/>
        <source>Einstellungen importieren</source>
        <translation>Import settings</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="704"/>
        <source>%1 Einstellungen übernommen.</source>
        <translation>%1 settings applied.</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="705"/>
        <source>Keine Einstellung geändert.</source>
        <translation>No setting changed.</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="711"/>
        <source>Diese Schlüssel würden geändert (%1):</source>
        <translation>These keys would change (%1):</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="741"/>
        <source>wird übersprungen (unbekannter Schlüssel)</source>
        <translation>skipped (unknown key)</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="742"/>
        <source>%1 → %2</source>
        <translation>%1 → %2</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="743"/>
        <source>(nicht gesetzt)</source>
        <translation>(not set)</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="757"/>
        <source>Fehler</source>
        <translation>error</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="770"/>
        <source>Einstellungen exportieren</source>
        <translation>Export settings</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="777"/>
        <location filename="../qml/PrefsWindow.qml" line="789"/>
        <source>QTmux-Einstellungen (*.json)</source>
        <translation>QTmux settings (*.json)</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="777"/>
        <location filename="../qml/PrefsWindow.qml" line="789"/>
        <source>Alle Dateien (*)</source>
        <translation>All files (*)</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="780"/>
        <source>Exportiert nach %1</source>
        <translation>Exported to %1</translation>
    </message>
    <message>
        <location filename="../qml/PrefsWindow.qml" line="795"/>
        <source>Die Datei enthält keine abweichenden Einstellungen.</source>
        <translation>The file contains no differing settings.</translation>
    </message>
</context>
<context>
    <name>ProjectCard</name>
    <message>
        <location filename="../qml/overview/ProjectCard.qml" line="54"/>
        <source>„%1“ ausklappen</source>
        <translation>Expand “%1”</translation>
    </message>
    <message>
        <location filename="../qml/overview/ProjectCard.qml" line="55"/>
        <source>„%1“ einklappen</source>
        <translation>Collapse “%1”</translation>
    </message>
    <message>
        <location filename="../qml/overview/ProjectCard.qml" line="87"/>
        <source>%1 von höchstens %2 Sitzungen</source>
        <translation>%1 of at most %2 sessions</translation>
    </message>
    <message>
        <location filename="../qml/overview/ProjectCard.qml" line="88"/>
        <source>1 Sitzung</source>
        <translation>1 session</translation>
    </message>
    <message>
        <location filename="../qml/overview/ProjectCard.qml" line="88"/>
        <source>%1 Sitzungen</source>
        <translation>%1 sessions</translation>
    </message>
    <message>
        <location filename="../qml/overview/ProjectCard.qml" line="109"/>
        <source>%1 ohne Rolle</source>
        <translation>%1 without a role</translation>
    </message>
    <message>
        <location filename="../qml/overview/ProjectCard.qml" line="119"/>
        <source>%1 · %2 zur Prüfung · %3 freigegeben</source>
        <translation>%1 · %2 in review · %3 approved</translation>
    </message>
    <message>
        <location filename="../qml/overview/ProjectCard.qml" line="120"/>
        <source>1 Auftrag</source>
        <translation>1 task</translation>
    </message>
    <message>
        <location filename="../qml/overview/ProjectCard.qml" line="120"/>
        <source>%1 Aufträge</source>
        <translation>%1 tasks</translation>
    </message>
    <message>
        <source>%1 Aufträge · %2 zur Prüfung · %3 freigegeben</source>
        <translation type="vanished">%1 tasks · %2 in review · %3 approved</translation>
    </message>
    <message>
        <location filename="../qml/overview/ProjectCard.qml" line="136"/>
        <source>Prüfkette</source>
        <translation>Review chain</translation>
    </message>
    <message>
        <location filename="../qml/overview/ProjectCard.qml" line="160"/>
        <source>%1 · unbesetzt</source>
        <translation>%1 · vacant</translation>
    </message>
    <message>
        <location filename="../qml/overview/ProjectCard.qml" line="232"/>
        <source>Führt aus</source>
        <translation>Doing the work</translation>
    </message>
    <message>
        <location filename="../qml/overview/ProjectCard.qml" line="247"/>
        <source>Prüft im Projekt</source>
        <translation>Reviewing in the project</translation>
    </message>
    <message>
        <location filename="../qml/overview/ProjectCard.qml" line="272"/>
        <source>Ohne Rolle</source>
        <translation>No role</translation>
    </message>
    <message>
        <location filename="../qml/overview/ProjectCard.qml" line="318"/>
        <source>Offene Aufträge</source>
        <translation>Open tasks</translation>
    </message>
</context>
<context>
    <name>ProjectCreateDialog</name>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="130"/>
        <source>Gruppe „%1“</source>
        <translation>Group “%1”</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="138"/>
        <source>Dieses Verzeichnis nutzen auch Sitzungen einer anderen Gruppe. Legen Sie beide Projekte an, meldet QTmux das geteilte Verzeichnis.</source>
        <translation>Sessions of another group use this directory too. If you create both projects, QTmux reports the shared directory.</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="140"/>
        <source>Die Sitzungen dieser Gruppe arbeiten in mehreren Git-Projekten. Alle kommen als Verzeichnisse in dieses eine Projekt.</source>
        <translation>The sessions of this group work in several Git projects. All of them become directories of this one project.</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="142"/>
        <source>Keine Sitzung dieser Gruppe arbeitet in einem Git-Projekt. Das Projekt bekommt darum kein Verzeichnis.</source>
        <translation>No session of this group works in a Git project, so the project gets no directory.</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="144"/>
        <source>Sitzungen ohne Gruppe arbeiten im selben Git-Projekt. Sie kommen mit in dieses Projekt.</source>
        <translation>Sessions without a group work in the same Git project. They join this project too.</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="146"/>
        <source>Ein Verzeichnis dieser Gruppe gehört schon zu einem anderen Projekt und fehlt hier.</source>
        <translation>A directory of this group already belongs to another project and is left out here.</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="148"/>
        <source>Eine Sitzung ohne Gruppe steht auch in einem anderen Vorschlag. Sie kommt zu dem Projekt, das Sie zuerst anlegen.</source>
        <translation>A session without a group is also part of another suggestion. It goes to the project you create first.</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="150"/>
        <source>Alle Kürzel aus zwei Zeichen sind vergeben. Bitte tragen Sie eines ein.</source>
        <translation>All two-character short names are taken. Please enter one.</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="168"/>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="440"/>
        <source>Projekt anlegen</source>
        <translation>Create project</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="184"/>
        <source>Vorschlag %1 von %2</source>
        <translation>Suggestion %1 of %2</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="191"/>
        <source>Voriger Vorschlag</source>
        <translation>Previous suggestion</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="198"/>
        <source>Nächster Vorschlag</source>
        <translation>Next suggestion</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="213"/>
        <source>Gerade gibt es keinen Vorschlag. Wählen Sie mit „Anderes Verzeichnis …“ ein Verzeichnis, aus dem ein Projekt werden soll.</source>
        <translation>There is no suggestion right now. Use “Other directory …” to choose a directory that should become a project.</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="214"/>
        <source>Gerade gibt es keinen Vorschlag. QTmux schlägt ein Projekt vor, sobald Sitzungen in einem Git-Projekt oder in einer Gruppe arbeiten, die noch zu keinem Projekt gehören.</source>
        <translation>There is no suggestion right now. QTmux suggests a project as soon as sessions work in a Git project or in a group that doesn&apos;t belong to a project yet.</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="227"/>
        <source>Die Gruppe „%1“ kann ein Projekt werden.</source>
        <translation>The group “%1” can become a project.</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="228"/>
        <source>QTmux hat in %1 ein Git-Projekt erkannt.</source>
        <translation>QTmux found a Git project in %1.</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="240"/>
        <source>Name</source>
        <translation>Name</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="253"/>
        <source>Kürzel</source>
        <translation>Short name</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="268"/>
        <source>Verzeichnisse</source>
        <translation>Directories</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="272"/>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="308"/>
        <source>Keine</source>
        <translation>None</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="295"/>
        <source>Worktree</source>
        <translation>Worktree</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="295"/>
        <source>Git-Wurzel</source>
        <translation>Git root</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="304"/>
        <source>Sitzungen, die dazugehören würden</source>
        <translation>Sessions that would belong to it</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="358"/>
        <source>Die Sitzungen bekommen noch keine Rolle. Rollen vergeben Sie danach hier im Kontextmenü oder in der Übersicht.</source>
        <translation>The sessions don&apos;t get a role yet. Assign roles afterwards from the context menu or in the overview.</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="367"/>
        <source>Nicht mehr vorgeschlagen</source>
        <translation>No longer suggested</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="386"/>
        <source>Wieder vorschlagen</source>
        <translation>Suggest again</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="399"/>
        <source>Anderes Verzeichnis …</source>
        <translation>Other directory …</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="424"/>
        <source>Nicht mehr vorschlagen</source>
        <translation>Don&apos;t suggest again</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="432"/>
        <source>Später</source>
        <translation>Later</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/ProjectCreateDialog.qml" line="440"/>
        <source>Schließen</source>
        <translation>Close</translation>
    </message>
</context>
<context>
    <name>ProjectHint</name>
    <message>
        <location filename="../qml/sidebar/ProjectHint.qml" line="49"/>
        <source>Projekt erkannt: %1</source>
        <translation>Project detected: %1</translation>
    </message>
    <message>
        <location filename="../qml/sidebar/ProjectHint.qml" line="58"/>
        <source>Ansehen …</source>
        <translation>View …</translation>
    </message>
</context>
<context>
    <name>ProxyAuthDialog</name>
    <message>
        <source>Anmeldung am Proxy</source>
        <translation type="vanished">Proxy authentication</translation>
    </message>
    <message>
        <source>Der Proxy %1:%2 verlangt eine Anmeldung.</source>
        <translation type="vanished">The proxy %1:%2 requires authentication.</translation>
    </message>
    <message>
        <source>Der Proxy %1 verlangt eine Anmeldung.</source>
        <translation type="vanished">The proxy %1 requires authentication.</translation>
    </message>
    <message>
        <source>Die letzte Anmeldung wurde abgelehnt. Es wird bewusst nur EIN Versuch je Eingabe unternommen — mehrere Fehlversuche sperren in einer Firmenumgebung das Benutzerkonto.</source>
        <translation type="vanished">The last sign-in was rejected. Deliberately only ONE attempt is made per entry — repeated failures lock the user account in a corporate environment.</translation>
    </message>
    <message>
        <source>Benutzer</source>
        <translation type="vanished">User</translation>
    </message>
    <message>
        <source>Benutzername, ggf. mit Domäne</source>
        <translation type="vanished">User name, with domain if required</translation>
    </message>
    <message>
        <source>Passwort</source>
        <translation type="vanished">Password</translation>
    </message>
    <message>
        <source>Die Anmeldedaten gelten nur für diese Sitzung. Sie werden nicht gespeichert und erscheinen in keiner Exportdatei.</source>
        <translation type="vanished">These credentials apply to the current session only. They are not stored and appear in no export file.</translation>
    </message>
    <message>
        <source>Abbrechen</source>
        <translation type="vanished">Cancel</translation>
    </message>
    <message>
        <source>Anmelden</source>
        <translation type="vanished">Sign in</translation>
    </message>
</context>
<context>
    <name>RestoreNotice</name>
    <message>
        <location filename="../qml/Ui/RestoreNotice.qml" line="45"/>
        <source>Der Agent meldet seine Kennung nicht. Es läuft ein neues Gespräch.</source>
        <translation>The agent doesn&apos;t report its ID. A new conversation is running.</translation>
    </message>
    <message>
        <location filename="../qml/Ui/RestoreNotice.qml" line="46"/>
        <source>Mehrere Agenten in diesem Ordner, Kennung nicht bekannt. Es läuft ein neues Gespräch.</source>
        <translation>Several agents in this folder, ID unknown. A new conversation is running.</translation>
    </message>
    <message>
        <location filename="../qml/Ui/RestoreNotice.qml" line="47"/>
        <source>Einstellung „Jüngste im Verzeichnis“: Es läuft das jüngste Gespräch dieses Ordners.</source>
        <translation>Setting “Most recent in directory”: the most recent conversation of this folder is running.</translation>
    </message>
    <message>
        <location filename="../qml/Ui/RestoreNotice.qml" line="48"/>
        <source>Kennung nicht bekannt. Einmalig läuft das jüngste Gespräch dieses Ordners.</source>
        <translation>ID unknown. This once, the most recent conversation of this folder is running.</translation>
    </message>
    <message>
        <location filename="../qml/Ui/RestoreNotice.qml" line="49"/>
        <source>Einstellung „Auswahl beim Start“: Sie wählen das Gespräch selbst.</source>
        <translation>Setting “Pick at startup”: you choose the conversation yourself.</translation>
    </message>
    <message>
        <location filename="../qml/Ui/RestoreNotice.qml" line="50"/>
        <source>Der Agent kann ein Gespräch nicht gezielt fortsetzen. Es läuft ein neues.</source>
        <translation>The agent can&apos;t resume a specific conversation. A new one is running.</translation>
    </message>
    <message>
        <location filename="../qml/Ui/RestoreNotice.qml" line="51"/>
        <source>Gespräch nicht gefunden. Der Agent ist frisch gestartet.</source>
        <translation>Conversation not found. The agent started fresh.</translation>
    </message>
    <message>
        <location filename="../qml/Ui/RestoreNotice.qml" line="22"/>
        <source>%1 von %2 Agenten sind exakt zurück. %3 nicht.</source>
        <translation>%1 of %2 agents are back exactly. %3 aren&apos;t.</translation>
    </message>
    <message>
        <location filename="../qml/Ui/RestoreNotice.qml" line="26"/>
        <source>Nicht sauber beendet. Stand von %1 wiederhergestellt; der Verlauf im Terminal kann älter sein.</source>
        <translation>Not quit cleanly. State from %1 restored; the terminal history may be older.</translation>
    </message>
    <message>
        <location filename="../qml/Ui/RestoreNotice.qml" line="27"/>
        <source>Nicht sauber beendet. Der Verlauf im Terminal kann älter sein.</source>
        <translation>Not quit cleanly. The terminal history may be older.</translation>
    </message>
    <message>
        <location filename="../qml/Ui/RestoreNotice.qml" line="95"/>
        <source>Welche?</source>
        <translation>Which ones?</translation>
    </message>
    <message>
        <location filename="../qml/Ui/RestoreNotice.qml" line="116"/>
        <source>Hinweis schließen</source>
        <translation>Close notice</translation>
    </message>
    <message>
        <location filename="../qml/Ui/RestoreNotice.qml" line="140"/>
        <source>Nicht exakt wiederhergestellt</source>
        <translation>Not restored exactly</translation>
    </message>
    <message>
        <location filename="../qml/Ui/RestoreNotice.qml" line="215"/>
        <source>Klicken öffnet das Terminal. Alle übrigen Agenten haben ihr Gespräch zurück.</source>
        <translation>Click to open the terminal. All other agents have their conversation back.</translation>
    </message>
    <message>
        <location filename="../qml/Ui/RestoreNotice.qml" line="216"/>
        <source>Klicken öffnet das Terminal.</source>
        <translation>Click to open the terminal.</translation>
    </message>
</context>
<context>
    <name>RoleMembershipDialog</name>
    <message>
        <location filename="../qml/dialogs/RoleMembershipDialog.qml" line="18"/>
        <source>Rolle und Zugehörigkeit · %1</source>
        <translation>Role and membership · %1</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/RoleMembershipDialog.qml" line="106"/>
        <location filename="../qml/dialogs/RoleMembershipDialog.qml" line="126"/>
        <source>Gehört zu</source>
        <translation>Belongs to</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/RoleMembershipDialog.qml" line="133"/>
        <source>Rolle</source>
        <translation>Role</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/RoleMembershipDialog.qml" line="213"/>
        <location filename="../qml/dialogs/RoleMembershipDialog.qml" line="223"/>
        <source>Prüfprofil (nur für Reviewer)</source>
        <translation>Review profile (reviewers only)</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/RoleMembershipDialog.qml" line="220"/>
        <source>ohne Prüfprofil</source>
        <translation>no review profile</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/RoleMembershipDialog.qml" line="244"/>
        <source>Was eine Sitzung ohne Rolle darf</source>
        <translation>What a session without a role can do</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/RoleMembershipDialog.qml" line="245"/>
        <source>Was ein %1 darf</source>
        <translation>What a %1 can do</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/RoleMembershipDialog.qml" line="286"/>
        <source>Abbrechen</source>
        <translation>Cancel</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/RoleMembershipDialog.qml" line="293"/>
        <source>Übernehmen</source>
        <translation>Apply</translation>
    </message>
</context>
<context>
    <name>RoleSetDialog</name>
    <message>
        <location filename="../qml/dialogs/RoleSetDialog.qml" line="117"/>
        <source>Der Rollensatz ließ sich nicht vollständig anlegen.</source>
        <translation>The role set couldn&apos;t be created completely.</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/RoleSetDialog.qml" line="119"/>
        <source>Das Projekt bleibt, weil inzwischen andere Sitzungen darin stehen.</source>
        <translation>The project stays because other sessions have joined it in the meantime.</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/RoleSetDialog.qml" line="149"/>
        <location filename="../qml/dialogs/RoleSetDialog.qml" line="363"/>
        <source>Rollensatz anlegen</source>
        <translation>Create role set</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/RoleSetDialog.qml" line="160"/>
        <source>Legt für ein Verzeichnis je Rolle der Vorlage eine Sitzung mit ihrem Agenten und Modell an. Worker legt danach der Coordinator an.</source>
        <translation>Creates one session per role of the template for a directory, each with its agent and model. The coordinator creates workers afterwards.</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/RoleSetDialog.qml" line="166"/>
        <source>Verzeichnis</source>
        <translation>Directory</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/RoleSetDialog.qml" line="186"/>
        <source>Auswählen …</source>
        <translation>Choose …</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/RoleSetDialog.qml" line="201"/>
        <source>Das Verzeichnis gehört zum Projekt „%1“. Angelegt werden nur die Rollen, die dort noch fehlen.</source>
        <translation>The directory belongs to the project “%1”. Only the roles it still lacks are created.</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/RoleSetDialog.qml" line="211"/>
        <source>Neues Projekt</source>
        <translation>New project</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/RoleSetDialog.qml" line="223"/>
        <source>Kürzel</source>
        <translation>Short name</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/RoleSetDialog.qml" line="240"/>
        <source>Sitzungen</source>
        <translation>Sessions</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/RoleSetDialog.qml" line="278"/>
        <source>Modell des Agenten</source>
        <translation>Agent&apos;s own model</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/RoleSetDialog.qml" line="290"/>
        <source>Wird übersprungen: %1</source>
        <translation>Skipped: %1</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/RoleSetDialog.qml" line="290"/>
        <source>ohne Angabe</source>
        <translation>no reason given</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/RoleSetDialog.qml" line="320"/>
        <source>Wählen Sie das Verzeichnis, in dem die Sitzungen arbeiten sollen.</source>
        <translation>Choose the directory the sessions should work in.</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/RoleSetDialog.qml" line="330"/>
        <source>Die Sitzungen werden angelegt …</source>
        <translation>Creating the sessions …</translation>
    </message>
    <message>
        <location filename="../qml/dialogs/RoleSetDialog.qml" line="354"/>
        <source>Abbrechen</source>
        <translation>Cancel</translation>
    </message>
</context>
<context>
    <name>Session</name>
    <message>
        <location filename="../src/core/Session.cpp" line="415"/>
        <source>Agent steht seit %1 min still — evtl. verdeckter Systemdialog?</source>
        <translation>Agent stalled for %1 min — hidden system dialog?</translation>
    </message>
    <message>
        <location filename="../src/core/Session.cpp" line="615"/>
        <location filename="../src/core/Session.cpp" line="613"/>
        <source>unbekanntem Absender</source>
        <translation>an unknown sender</translation>
    </message>
    <message>
        <location filename="../src/core/Session.cpp" line="619"/>
        <location filename="../src/core/Session.cpp" line="617"/>
        <source>Von %1 — Nachricht wartet</source>
        <translation>From %1 — message waiting</translation>
    </message>
    <message>
        <location filename="../src/core/Session.cpp" line="620"/>
        <location filename="../src/core/Session.cpp" line="618"/>
        <source>Von %2 zuerst — %1 Nachrichten warten</source>
        <translation>From %2 first — %1 messages waiting</translation>
    </message>
    <message>
        <location filename="../src/core/Session.cpp" line="644"/>
        <location filename="../src/server/McpServer.cpp" line="313"/>
        <location filename="../src/core/Session.cpp" line="641"/>
        <source>Nachricht zugestellt</source>
        <translation>Message delivered</translation>
    </message>
    <message>
        <location filename="../src/core/Session.cpp" line="645"/>
        <location filename="../src/core/Session.cpp" line="642"/>
        <source>Nachricht zugestellt — von %1</source>
        <translation>Message delivered — from %1</translation>
    </message>
    <message>
        <location filename="../src/core/Session.cpp" line="1100"/>
        <location filename="../src/core/Session.cpp" line="1097"/>
        <source>── QTmux: Sitzung wiederhergestellt — Schnappschuss vom %1, der frühere Prozess ist beendet, darunter beginnt eine neue Shell ──</source>
        <translation>── QTmux: session restored — snapshot from %1, the previous process has ended, a fresh shell starts below ──</translation>
    </message>
    <message>
        <location filename="../src/core/Session.cpp" line="1105"/>
        <location filename="../src/core/Session.cpp" line="1102"/>
        <source>── QTmux: Sitzung wiederhergestellt — der frühere Prozess ist beendet, es beginnt eine neue Shell ──</source>
        <translation>── QTmux: session restored — the previous process has ended, a fresh shell starts ──</translation>
    </message>
    <message>
        <location filename="../src/core/Session.cpp" line="1117"/>
        <location filename="../src/core/Session.cpp" line="1114"/>
        <source>── QTmux: Agent — Fortsetzung der letzten Unterhaltung angefordert ──</source>
        <translation>── QTmux: agent — resume of the last conversation requested ──</translation>
    </message>
    <message>
        <location filename="../src/core/Session.cpp" line="1120"/>
        <location filename="../src/core/Session.cpp" line="1117"/>
        <source>── QTmux: Agent — startet ohne bisherige Unterhaltung ──</source>
        <translation>── QTmux: agent — starting without a previous conversation ──</translation>
    </message>
</context>
<context>
    <name>Shells</name>
    <message>
        <location filename="../src/core/Session.cpp" line="36"/>
        <location filename="../src/core/ShellRegistry.cpp" line="105"/>
        <source>Eingabeaufforderung (Clink)</source>
        <translation>Command Prompt (Clink)</translation>
    </message>
    <message>
        <location filename="../src/core/Session.cpp" line="58"/>
        <location filename="../src/core/ShellRegistry.cpp" line="88"/>
        <source>Eingabeaufforderung</source>
        <translation>Command Prompt</translation>
    </message>
</context>
<context>
    <name>Sidebar</name>
    <message>
        <location filename="../qml/sidebar/Sidebar.qml" line="158"/>
        <source>Seitenleiste ausklappen (%1)</source>
        <translation>Expand sidebar (%1)</translation>
    </message>
    <message>
        <location filename="../qml/sidebar/Sidebar.qml" line="159"/>
        <source>Seitenleiste einklappen (%1)</source>
        <translation>Collapse sidebar (%1)</translation>
    </message>
</context>
<context>
    <name>SidebarFlyout</name>
    <message>
        <location filename="../qml/sidebar/SidebarFlyout.qml" line="100"/>
        <source>%1 Panes</source>
        <translation>%1 panes</translation>
    </message>
    <message>
        <location filename="../qml/sidebar/SidebarFlyout.qml" line="117"/>
        <source>Gruppe: %1</source>
        <translation>Group: %1</translation>
    </message>
    <message>
        <location filename="../qml/sidebar/SidebarFlyout.qml" line="129"/>
        <source>Exakt wiederherstellbar</source>
        <translation>Can be restored exactly</translation>
    </message>
    <message>
        <location filename="../qml/sidebar/SidebarFlyout.qml" line="130"/>
        <source>Nicht exakt wiederherstellbar</source>
        <translation>Can&apos;t be restored exactly</translation>
    </message>
</context>
<context>
    <name>SidebarTile</name>
    <message>
        <location filename="../qml/sidebar/SidebarTile.qml" line="113"/>
        <source>%1 Panes</source>
        <translation>%1 panes</translation>
    </message>
    <message>
        <location filename="../qml/sidebar/SidebarTile.qml" line="118"/>
        <source>Commit: %1</source>
        <translation>Commit: %1</translation>
    </message>
    <message>
        <location filename="../qml/sidebar/SidebarTile.qml" line="118"/>
        <source>Branch: %1</source>
        <translation>Branch: %1</translation>
    </message>
    <message>
        <location filename="../qml/sidebar/SidebarTile.qml" line="121"/>
        <source>Klick auf ⏱ zeigt den Text</source>
        <translation>click ⏱ to see the text</translation>
    </message>
</context>
<context>
    <name>SplitNode</name>
    <message>
        <location filename="../qml/SplitNode.qml" line="314"/>
        <source>Scrollback durchsuchen …</source>
        <translation>Search scrollback …</translation>
    </message>
    <message>
        <location filename="../qml/SplitNode.qml" line="332"/>
        <source>0</source>
        <translation>0</translation>
    </message>
    <message>
        <location filename="../qml/SplitNode.qml" line="386"/>
        <source>⌘-Klick öffnen · ⌘⌥-Klick im Finder zeigen: %1</source>
        <translation>⌘-click to open · ⌘⌥-click to show in Finder: %1</translation>
    </message>
    <message>
        <location filename="../qml/SplitNode.qml" line="387"/>
        <source>⌘-Klick zum Öffnen: %1</source>
        <translation>⌘-click to open: %1</translation>
    </message>
    <message>
        <location filename="../qml/SplitNode.qml" line="389"/>
        <source>Strg-Klick öffnen · Strg+Umschalt-Klick im Explorer anzeigen: %1</source>
        <translation>Ctrl-click to open · Ctrl+Shift-click to show in Explorer: %1</translation>
    </message>
    <message>
        <location filename="../qml/SplitNode.qml" line="390"/>
        <location filename="../qml/SplitNode.qml" line="392"/>
        <source>Strg-Klick zum Öffnen: %1</source>
        <translation>Ctrl-click to open: %1</translation>
    </message>
    <message>
        <location filename="../qml/SplitNode.qml" line="391"/>
        <source>Strg-Klick öffnen · Strg+Umschalt-Klick im Dateimanager anzeigen: %1</source>
        <translation>Ctrl-click to open · Ctrl+Shift-click to show in file manager: %1</translation>
    </message>
    <message>
        <source>-Klick zum Öffnen: </source>
        <translation type="vanished">-click to open: </translation>
    </message>
    <message>
        <location filename="../qml/SplitNode.qml" line="426"/>
        <source>Die Anwendung steuert die Maus · Shift halten zum Markieren</source>
        <translation>The application controls the mouse · hold Shift to select</translation>
    </message>
</context>
<context>
    <name>TerminalItem</name>
    <message>
        <location filename="../src/terminal/TerminalItem.cpp" line="977"/>
        <source>Nicht geöffnet: Der Link ist am Zeilenrand umbrochen, sein Ende ist nicht sicher erkennbar</source>
        <translation>Not opened: the link is wrapped at the edge of the line, and its end cannot be told for certain</translation>
    </message>
    <message>
        <location filename="../src/terminal/TerminalItem.cpp" line="995"/>
        <source>Anzeigen geht nur bei lokalen Dateien: %1</source>
        <translation>Only local files can be shown: %1</translation>
    </message>
    <message>
        <location filename="../src/terminal/TerminalItem.cpp" line="999"/>
        <source>Wird im Dateimanager angezeigt: %1</source>
        <translation>Showing in the file manager: %1</translation>
    </message>
    <message>
        <location filename="../src/terminal/TerminalItem.cpp" line="1003"/>
        <source>Dateimanager ließ sich nicht starten: %1</source>
        <translation>Could not start the file manager: %1</translation>
    </message>
    <message>
        <location filename="../src/terminal/TerminalItem.cpp" line="1019"/>
        <location filename="../src/terminal/TerminalItem.cpp" line="1268"/>
        <source>Dieses Ziel wird nicht geöffnet: %1</source>
        <translation>This target is not opened: %1</translation>
    </message>
    <message>
        <location filename="../src/terminal/TerminalItem.cpp" line="1042"/>
        <source>Wird geöffnet: %1</source>
        <translation>Opening: %1</translation>
    </message>
    <message>
        <location filename="../src/terminal/TerminalItem.cpp" line="1044"/>
        <source>Das System konnte das Ziel nicht öffnen: %1</source>
        <translation>The system could not open the target: %1</translation>
    </message>
    <message>
        <location filename="../src/terminal/TerminalItem.cpp" line="1061"/>
        <source>Nicht geöffnet: %1</source>
        <translation>Not opened: %1</translation>
    </message>
    <message>
        <location filename="../src/terminal/TerminalItem.cpp" line="1275"/>
        <source>Nicht geöffnet: Das Programm nennt als Linkziel eine Datei. Dateien öffnet QTmux nur, wenn ihr Pfad sichtbar im Text steht. Ziel: %1</source>
        <translation>Not opened: the program names a file as the link target. QTmux opens files only when their path is visible in the text. Target: %1</translation>
    </message>
    <message>
        <location filename="../src/terminal/TerminalItem.cpp" line="1296"/>
        <source>Kein Link an dieser Stelle</source>
        <translation>No link at this position</translation>
    </message>
</context>
<context>
    <name>UpdateDialog</name>
    <message>
        <source>Nach Updates suchen …</source>
        <translation type="vanished">Check for Updates …</translation>
    </message>
    <message>
        <source>Kein Update verfügbar</source>
        <translation type="vanished">No update available</translation>
    </message>
    <message>
        <source>Update wird geladen</source>
        <translation type="vanished">Downloading update</translation>
    </message>
    <message>
        <source>Update bereit zur Installation</source>
        <translation type="vanished">Update ready to install</translation>
    </message>
    <message>
        <source>Update fehlgeschlagen</source>
        <translation type="vanished">Update failed</translation>
    </message>
    <message>
        <source>Update verfügbar</source>
        <translation type="vanished">Update available</translation>
    </message>
    <message>
        <source>%1 MB</source>
        <translation type="vanished">%1 MB</translation>
    </message>
    <message>
        <source>%1 kB</source>
        <translation type="vanished">%1 kB</translation>
    </message>
    <message>
        <source>%1 Bytes</source>
        <translation type="vanished">%1 bytes</translation>
    </message>
    <message>
        <source>QTmux fragt den Update-Server …</source>
        <translation type="vanished">QTmux is contacting the update server …</translation>
    </message>
    <message>
        <source>QTmux %1 ist aktuell.</source>
        <translation type="vanished">QTmux %1 is up to date.</translation>
    </message>
    <message>
        <source>QTmux %1</source>
        <translation type="vanished">QTmux %1</translation>
    </message>
    <message>
        <source>QTmux %1 ist verfügbar — installiert ist %2.</source>
        <translation type="vanished">QTmux %1 is available — you have %2.</translation>
    </message>
    <message>
        <source>Veröffentlicht am %1 · %2</source>
        <translation type="vanished">Published %1 · %2</translation>
    </message>
    <message>
        <source>Veröffentlicht am %1</source>
        <translation type="vanished">Published %1</translation>
    </message>
    <message>
        <source>Achtung: Das ist eine ÄLTERE Version als die installierte. Eine Rückstufung kann Einstellungen und gespeicherte Sitzungen betreffen, die eine neuere Fassung geschrieben hat.</source>
        <translation type="vanished">Careful: this is an OLDER version than the one installed. Downgrading can affect settings and saved sessions that a newer release has written.</translation>
    </message>
    <message>
        <source>Für dieses Betriebssystem liegt in dieser Veröffentlichung kein Paket bereit.</source>
        <translation type="vanished">This release carries no package for your operating system.</translation>
    </message>
    <message>
        <source>Was ist neu</source>
        <translation type="vanished">What&apos;s new</translation>
    </message>
    <message>
        <source>Heruntergeladen und geprüft: %1</source>
        <translation type="vanished">Downloaded and verified: %1</translation>
    </message>
    <message>
        <source>%1 %</source>
        <translation type="vanished">%1 %</translation>
    </message>
    <message>
        <source>QTmux läuft nicht aus einem AppImage und kann sich deshalb nicht selbst ersetzen. Die Datei oben ist geprüft und kann von Hand installiert werden.</source>
        <translation type="vanished">QTmux is not running from an AppImage and therefore cannot replace itself. The file above has been verified and can be installed manually.</translation>
    </message>
    <message>
        <source>Hinweis: Das Paket ist nicht signiert. Windows SmartScreen meldet beim Start „Der Computer wurde geschützt“ — über „Weitere Informationen“ → „Trotzdem ausführen“ fortfahren. QTmux prüft den Download selbst über eine Ed25519-Signatur und eine SHA-256-Summe.</source>
        <translation type="vanished">Note: the package is not signed. Windows SmartScreen will report “Windows protected your PC” — continue via “More info” → “Run anyway”. QTmux verifies the download itself with an Ed25519 signature and a SHA-256 checksum.</translation>
    </message>
    <message>
        <source>Hinweis: Das Paket ist nicht notariell beglaubigt. macOS Gatekeeper verweigert den ersten Start — die App im Finder mit Rechtsklick → „Öffnen“ starten. QTmux prüft den Download selbst über eine Ed25519-Signatur und eine SHA-256-Summe.</source>
        <translation type="vanished">Note: the package is not notarised. macOS Gatekeeper will refuse the first launch — right-click the app in Finder and choose “Open”. QTmux verifies the download itself with an Ed25519 signature and a SHA-256 checksum.</translation>
    </message>
    <message>
        <source>Hinweis: Das Paket ist nicht signiert. QTmux prüft den Download selbst über eine Ed25519-Signatur und eine SHA-256-Summe.</source>
        <translation type="vanished">Note: the package is not signed. QTmux verifies the download itself with an Ed25519 signature and a SHA-256 checksum.</translation>
    </message>
    <message>
        <source>Herunterladen</source>
        <translation type="vanished">Download</translation>
    </message>
    <message>
        <source>Installieren …</source>
        <translation type="vanished">Install …</translation>
    </message>
    <message>
        <source>Erneut versuchen</source>
        <translation type="vanished">Try again</translation>
    </message>
    <message>
        <source>Abbrechen</source>
        <translation type="vanished">Cancel</translation>
    </message>
    <message>
        <source>Version überspringen</source>
        <translation type="vanished">Skip this version</translation>
    </message>
    <message>
        <source>Später</source>
        <translation type="vanished">Later</translation>
    </message>
    <message>
        <source>Schließen</source>
        <translation type="vanished">Close</translation>
    </message>
</context>
<context>
    <name>WaitingPanel</name>
    <message>
        <location filename="../qml/overview/WaitingPanel.qml" line="60"/>
        <source>Ausnahme von der Prüfkette</source>
        <translation>Exception to the review chain</translation>
    </message>
    <message>
        <location filename="../qml/overview/WaitingPanel.qml" line="61"/>
        <source>Auslieferung freigeben</source>
        <translation>Approve release</translation>
    </message>
    <message>
        <location filename="../qml/overview/WaitingPanel.qml" line="62"/>
        <source>Stelle unbesetzt</source>
        <translation>Position vacant</translation>
    </message>
    <message>
        <location filename="../qml/overview/WaitingPanel.qml" line="69"/>
        <source>%1 (#%2) · %3 · %4</source>
        <translation>%1 (#%2) · %3 · %4</translation>
    </message>
    <message>
        <location filename="../qml/overview/WaitingPanel.qml" line="70"/>
        <source>%1 · %2</source>
        <translation>%1 · %2</translation>
    </message>
    <message>
        <location filename="../qml/overview/WaitingPanel.qml" line="71"/>
        <source>%1 · alle Tore bestanden</source>
        <translation>%1 · all gates passed</translation>
    </message>
    <message>
        <location filename="../qml/overview/WaitingPanel.qml" line="72"/>
        <source>„%1“ hat keinen %2.</source>
        <translation>“%1” has no %2.</translation>
    </message>
    <message>
        <location filename="../qml/overview/WaitingPanel.qml" line="72"/>
        <source>Coordinator</source>
        <translation>Coordinator</translation>
    </message>
    <message>
        <location filename="../qml/overview/WaitingPanel.qml" line="100"/>
        <source>Wartet auf Sie</source>
        <translation>Waiting for you</translation>
    </message>
    <message>
        <location filename="../qml/overview/WaitingPanel.qml" line="138"/>
        <source>Nichts wartet auf Sie.</source>
        <translation>Nothing is waiting for you.</translation>
    </message>
    <message>
        <location filename="../qml/overview/WaitingPanel.qml" line="138"/>
        <source>Keine Aufträge geladen.</source>
        <translation>No tasks loaded.</translation>
    </message>
    <message>
        <location filename="../qml/overview/WaitingPanel.qml" line="189"/>
        <source>Prüfen …</source>
        <translation>Review …</translation>
    </message>
    <message>
        <location filename="../qml/overview/WaitingPanel.qml" line="195"/>
        <source>Rolle zuweisen …</source>
        <translation>Assign role …</translation>
    </message>
    <message>
        <location filename="../qml/overview/WaitingPanel.qml" line="202"/>
        <source>Später</source>
        <translation>Later</translation>
    </message>
    <message>
        <location filename="../qml/overview/WaitingPanel.qml" line="212"/>
        <source>Wartende Prüfungen</source>
        <translation>Pending reviews</translation>
    </message>
    <message>
        <location filename="../qml/overview/WaitingPanel.qml" line="216"/>
        <location filename="../qml/overview/WaitingPanel.qml" line="238"/>
        <source>Keine.</source>
        <translation>None.</translation>
    </message>
    <message>
        <location filename="../qml/overview/WaitingPanel.qml" line="234"/>
        <source>Wartende Freigaben anderer</source>
        <translation>Approvals pending with others</translation>
    </message>
    <message>
        <location filename="../qml/overview/WaitingPanel.qml" line="238"/>
        <source>Keine. %1 hat nichts offen.</source>
        <translation>None. %1 has nothing open.</translation>
    </message>
</context>
<context>
    <name>WindowContextMenu</name>
    <message>
        <location filename="../qml/sidebar/WindowContextMenu.qml" line="51"/>
        <source>Wartende Nachrichten …</source>
        <translation>Waiting messages …</translation>
    </message>
    <message>
        <location filename="../qml/sidebar/WindowContextMenu.qml" line="59"/>
        <source>Eingabe freigeben (Zeile ist leer)</source>
        <translation>Release input (line is empty)</translation>
    </message>
    <message>
        <location filename="../qml/sidebar/WindowContextMenu.qml" line="66"/>
        <source>Umbenennen …</source>
        <translation>Rename …</translation>
    </message>
    <message>
        <location filename="../qml/sidebar/WindowContextMenu.qml" line="71"/>
        <source>Automatischer Name</source>
        <translation>Automatic Name</translation>
    </message>
    <message>
        <location filename="../qml/sidebar/WindowContextMenu.qml" line="82"/>
        <source>Arbeitsverzeichnis öffnen</source>
        <translation>Open working directory</translation>
    </message>
    <message>
        <location filename="../qml/sidebar/WindowContextMenu.qml" line="88"/>
        <source>Pfad kopieren</source>
        <translation>Copy path</translation>
    </message>
    <message>
        <location filename="../qml/sidebar/WindowContextMenu.qml" line="94"/>
        <source>Rollensatz anlegen …</source>
        <translation>Create role set …</translation>
    </message>
    <message>
        <location filename="../qml/sidebar/WindowContextMenu.qml" line="106"/>
        <source>Gruppe</source>
        <translation>Group</translation>
    </message>
    <message>
        <location filename="../qml/sidebar/WindowContextMenu.qml" line="128"/>
        <source>Neue Gruppe …</source>
        <translation>New group …</translation>
    </message>
    <message>
        <location filename="../qml/sidebar/WindowContextMenu.qml" line="133"/>
        <source>Aus Gruppe entfernen</source>
        <translation>Remove from group</translation>
    </message>
    <message>
        <location filename="../qml/sidebar/WindowContextMenu.qml" line="140"/>
        <source>Fenster schließen</source>
        <translation>Close Window</translation>
    </message>
    <message>
        <location filename="../qml/sidebar/WindowContextMenu.qml" line="148"/>
        <source>Controller-Markierung entfernen</source>
        <translation>Remove Controller Marker</translation>
    </message>
</context>
<context>
    <name>WindowModel</name>
    <message>
        <location filename="../src/viewmodels/WindowModel.cpp" line="56"/>
        <source>Fenster %1</source>
        <translation>Window %1</translation>
    </message>
</context>
<context>
    <name>qtmux::HierarchyStore</name>
    <message>
        <location filename="../src/core/HierarchyStore.cpp" line="88"/>
        <source>„%1“ ist keine reguläre Datei. QTmux arbeitet ohne gespeicherten Aufbau und schreibt diese Datei nicht.</source>
        <translation>“%1” is not a regular file. QTmux works without a saved structure and does not write this file.</translation>
    </message>
    <message>
        <location filename="../src/core/HierarchyStore.cpp" line="97"/>
        <source>Der gespeicherte Aufbau wurde nicht gelesen: %1 QTmux schreibt die Datei in dieser Laufzeit nicht.</source>
        <translation>The saved structure was not read: %1 QTmux does not write the file while it is running this time.</translation>
    </message>
    <message>
        <location filename="../src/core/HierarchyStore.cpp" line="111"/>
        <source>Der gespeicherte Aufbau ist nicht lesbar (%1). QTmux arbeitet ohne ihn und legt vor dem ersten Schreiben eine Sicherung an.</source>
        <translation>The saved structure cannot be read (%1). QTmux works without it and makes a backup before writing for the first time.</translation>
    </message>
    <message>
        <location filename="../src/core/HierarchyStore.cpp" line="117"/>
        <source>Der gespeicherte Aufbau wird nicht verwendet (%1). QTmux schreibt die Datei in dieser Laufzeit nicht.</source>
        <translation>The saved structure is not used (%1). QTmux does not write the file while it is running this time.</translation>
    </message>
    <message>
        <location filename="../src/core/HierarchyStore.cpp" line="241"/>
        <location filename="../src/core/HierarchyStore.cpp" line="240"/>
        <source>Die Sicherung „%1“ ließ sich nicht anlegen; der Aufbau wird nicht gespeichert.</source>
        <translation>The backup “%1” could not be created; the structure is not saved.</translation>
    </message>
    <message>
        <location filename="../src/core/HierarchyStore.cpp" line="280"/>
        <location filename="../src/core/HierarchyStore.cpp" line="279"/>
        <source>Der Aufbau ließ sich nicht speichern: %1</source>
        <translation>The structure could not be saved: %1</translation>
    </message>
</context>
<context>
    <name>qtmux::McpServer</name>
    <message>
        <location filename="../src/server/McpServer.cpp" line="944"/>
        <location filename="../src/server/McpServer.cpp" line="757"/>
        <source>Port %1 auf %2 ließ sich nicht öffnen: %3</source>
        <translation>Could not open port %1 on %2: %3</translation>
    </message>
    <message>
        <location filename="../src/server/McpServer.cpp" line="949"/>
        <location filename="../src/server/McpServer.cpp" line="762"/>
        <source>Erreichbar auf %1:%2 — Anfragen brauchen einen Authorization: Bearer &lt;token&gt;-Kopf.</source>
        <translation>Reachable at %1:%2 — requests need an Authorization: Bearer &lt;token&gt; header.</translation>
    </message>
</context>
<context>
    <name>qtmux::RoleOverview</name>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="141"/>
        <source>%1 (#%2)</source>
        <translation>%1 (#%2)</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="142"/>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="173"/>
        <source>Sitzung läuft nicht</source>
        <translation>Session not running</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="147"/>
        <source>Meta-Coordinator</source>
        <translation>Meta coordinator</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="148"/>
        <source>Coordinator</source>
        <translation>Coordinator</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="149"/>
        <source>Worker</source>
        <translation>Worker</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="150"/>
        <source>Reviewer</source>
        <translation>Reviewer</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="151"/>
        <source>Tester</source>
        <translation>Tester</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="152"/>
        <source>ohne Rolle</source>
        <translation>No role</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="212"/>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="484"/>
        <source>läuft nicht</source>
        <translation>not running</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="216"/>
        <source>Nicht möglich: „%1“ hat schon einen Coordinator (%2).</source>
        <translation>Not possible: “%1” already has a coordinator (%2).</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="217"/>
        <source>Projekt hat schon einen (%1)</source>
        <translation>Project already has one (%1)</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="219"/>
        <source>Nicht möglich: „%1“ hat schon einen Meta-Coordinator (%2).</source>
        <translation>Not possible: “%1” already has a meta coordinator (%2).</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="220"/>
        <source>Familie hat schon einen (%1)</source>
        <translation>Family already has one (%1)</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="226"/>
        <source>Nicht möglich: Ein %1 gehört an eine Familie.</source>
        <translation>Not possible: a %1 belongs on a family.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="227"/>
        <source>Nicht möglich: Ein %1 gehört an ein Projekt.</source>
        <translation>Not possible: a %1 belongs on a project.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="228"/>
        <source>nur an einer Familie</source>
        <translation>only on a family</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="228"/>
        <source>nur an einem Projekt</source>
        <translation>only on a project</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="233"/>
        <source>Nicht möglich: „%1“ hat schon %2 Sitzungen, mehr erlaubt das Projekt nicht.</source>
        <translation>Not possible: “%1” already has %2 sessions, the project allows no more.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="234"/>
        <source>Höchstzahl erreicht (%1)</source>
        <translation>Limit reached (%1)</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="237"/>
        <source>Prüfprofil „%1“ gibt es in „%2“ nicht</source>
        <translation>Review profile “%1” doesn&apos;t exist in “%2”</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="239"/>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="250"/>
        <source>Diesen Knoten gibt es nicht.</source>
        <translation>This node doesn&apos;t exist.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="241"/>
        <source>Der Aufbau hätte danach einen Befund.</source>
        <translation>The structure would then have a finding.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="249"/>
        <source>nur mit Projekt oder Familie</source>
        <translation>only with a project or family</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="279"/>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="302"/>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="651"/>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="667"/>
        <source>Der Aufbau ist nicht geladen.</source>
        <translation>The structure isn&apos;t loaded.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="313"/>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="664"/>
        <source>Unbekannte Rolle.</source>
        <translation>Unknown role.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="318"/>
        <source>Nicht möglich: Die Sitzung gehört zu keinem Projekt.</source>
        <translation>Not possible: the session doesn&apos;t belong to a project.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="327"/>
        <source>Loslassen: aus dem Projekt nehmen …</source>
        <translation>Drop: remove from the project …</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="329"/>
        <source>Loslassen: in „%1“ als %2 aufnehmen …</source>
        <translation>Drop: add to “%1” as %2 …</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="331"/>
        <source>Loslassen: Rolle %1 wählen …</source>
        <translation>Drop: choose the role %1 …</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="333"/>
        <source>Loslassen: in „%1“ aufnehmen, Rolle wählen …</source>
        <translation>Drop: add to “%1”, choose a role …</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="341"/>
        <source>Eine Sitzung wie bisher.</source>
        <translation>A session as before.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="354"/>
        <source>die Sitzungen der Familie</source>
        <translation>the family&apos;s sessions</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="354"/>
        <source>die Sitzungen des Projekts</source>
        <translation>the project&apos;s sessions</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="355"/>
        <source>einen Teil der Sitzungen der Familie</source>
        <translation>some of the family&apos;s sessions</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="356"/>
        <source>einen Teil der Sitzungen des Projekts</source>
        <translation>some of the project&apos;s sessions</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="357"/>
        <source>die Sitzungen der Projekte darin</source>
        <translation>the sessions of its projects</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="357"/>
        <source>weitere Sitzungen</source>
        <translation>other sessions</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="366"/>
        <source>Hält die Projekte der Familie auf gleichem Stand. Sieht und liest alles in der Familie, weist nur Coordinators an und gibt Auslieferungen frei.</source>
        <translation>Keeps the family&apos;s projects in step. Sees and reads everything in the family, instructs only coordinators and approves releases.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="369"/>
        <source>Führt das Projekt. Erschafft, startet, stoppt und löscht Sitzungen des Projekts und vergibt Aufträge.</source>
        <translation>Leads the project. Creates, starts, stops and deletes the project&apos;s sessions and assigns tasks.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="373"/>
        <source>Setzt einen Auftrag um und steuert nur sich selbst. Meldet an Sie. Erschafft, startet und stoppt keine Sitzungen.</source>
        <translation>Works on a task and controls only itself. Reports to you. Doesn&apos;t create, start or stop sessions.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="374"/>
        <source>Setzt einen Auftrag um und steuert nur sich selbst. Meldet an %1. Erschafft, startet und stoppt keine Sitzungen.</source>
        <translation>Works on a task and controls only itself. Reports to %1. Doesn&apos;t create, start or stop sessions.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="378"/>
        <source>Prüft gegen das Prüfprofil. Liest Sitzungen und Aufträge, schreibt Befunde und ein Urteil und ändert nichts.</source>
        <translation>Reviews against the review profile. Reads sessions and tasks, writes findings and a verdict, and changes nothing.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="381"/>
        <source>Prüft, ob es läuft. Liest Sitzungen und Aufträge, schreibt Befunde und ein Urteil und ändert nichts.</source>
        <translation>Checks that it runs. Reads sessions and tasks, writes findings and a verdict, and changes nothing.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="389"/>
        <source>sich selbst</source>
        <translation>itself</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="398"/>
        <source>Sieht und liest: %1</source>
        <translation>Sees and reads: %1</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="400"/>
        <source>Steuert: nichts</source>
        <translation>Controls: nothing</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="400"/>
        <source>Steuert: %1</source>
        <translation>Controls: %1</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="402"/>
        <source>Erschafft Sitzungen: ja, an diesem Platz</source>
        <translation>Creates sessions: yes, at this place</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="403"/>
        <source>Erschafft Sitzungen: nein</source>
        <translation>Creates sessions: no</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="404"/>
        <source>Meldet an: Sie</source>
        <translation>Reports to: you</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="404"/>
        <source>Meldet an: %1</source>
        <translation>Reports to: %1</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="406"/>
        <source>Aufbau und Fokus ändern nur Sie.</source>
        <translation>Only you change the structure and the focus.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="414"/>
        <source>Kein Projekt</source>
        <translation>No project</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="421"/>
        <source>%1 (%2)</source>
        <translation>%1 (%2)</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="425"/>
        <source>Familie %1</source>
        <translation>Family %1</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="509"/>
        <source>Test</source>
        <translation>Test</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="509"/>
        <source>Review</source>
        <translation>Review</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="530"/>
        <source>Kein eigener Prüfer. %1 kommt von der Familie (%2).</source>
        <translation>No reviewer of its own. %1 comes from the family (%2).</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="541"/>
        <source>Auslieferung: nur durch Sie</source>
        <translation>Release: only by you</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="547"/>
        <source>Auslieferung: Freigabe durch Sie</source>
        <translation>Release: approved by you</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="548"/>
        <source>Auslieferung: Freigabe durch %1</source>
        <translation>Release: approved by %1</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="559"/>
        <source>Mehrere Coordinators: %1</source>
        <translation>Several coordinators: %1</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="563"/>
        <source>Mehr Sitzungen als erlaubt: %1 von höchstens %2</source>
        <translation>More sessions than allowed: %1 of at most %2</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="567"/>
        <source>Verzeichnis auch in einem anderen Projekt: %1</source>
        <translation>Directory also in another project: %1</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="570"/>
        <source>Rolle am falschen Platz: %1</source>
        <translation>Role in the wrong place: %1</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="573"/>
        <source>Unbekanntes Prüfprofil: %1</source>
        <translation>Unknown review profile: %1</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="576"/>
        <source>Die Familie des Projekts gibt es nicht.</source>
        <translation>The project&apos;s family doesn&apos;t exist.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="579"/>
        <source>Ein Tor steht zweimal in der Prüfkette: %1</source>
        <translation>A gate appears twice in the review chain: %1</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="582"/>
        <source>Tor mit unbekanntem Prüfprofil: %1</source>
        <translation>Gate with an unknown review profile: %1</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="585"/>
        <source>Befund am Aufbau</source>
        <translation>Finding in the structure</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="653"/>
        <source>Der Aufbau lässt sich in dieser Sitzung nicht speichern (%1).</source>
        <translation>The structure can&apos;t be saved in this session (%1).</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="655"/>
        <source>Die Änderung wurde nicht angenommen.</source>
        <translation>The change wasn&apos;t accepted.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="662"/>
        <source>Keine Sitzung gewählt.</source>
        <translation>No session selected.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="683"/>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="715"/>
        <source>Der Name darf nicht leer sein.</source>
        <translation>The name can&apos;t be empty.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="686"/>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="699"/>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="708"/>
        <source>Dieses Projekt gibt es nicht.</source>
        <translation>This project doesn&apos;t exist.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="696"/>
        <source>Das Kürzel hat ein bis vier Zeichen.</source>
        <translation>The short name has one to four characters.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="718"/>
        <location filename="../src/viewmodels/RoleOverview.cpp" line="727"/>
        <source>Diese Familie gibt es nicht.</source>
        <translation>This family doesn&apos;t exist.</translation>
    </message>
</context>
<context>
    <name>qtmux::RoleSetup</name>
    <message>
        <location filename="../src/viewmodels/RoleSetup.cpp" line="419"/>
        <location filename="../src/viewmodels/RoleSetup.cpp" line="245"/>
        <location filename="../src/viewmodels/RoleSetup.cpp" line="186"/>
        <location filename="../src/viewmodels/RoleSetup.cpp" line="335"/>
        <source>Der Aufbau ist nicht verfügbar.</source>
        <translation>The hierarchy is not available.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleSetup.cpp" line="247"/>
        <location filename="../src/viewmodels/RoleSetup.cpp" line="190"/>
        <source>Diesen Vorschlag gibt es nicht mehr.</source>
        <translation>This proposal no longer exists.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleSetup.cpp" line="284"/>
        <location filename="../src/viewmodels/RoleSetup.cpp" line="202"/>
        <source>Die Sitzungen dieses Vorschlags laufen nicht mehr.</source>
        <translation>The sessions of this proposal are no longer running.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleSetup.cpp" line="422"/>
        <location filename="../src/viewmodels/RoleSetup.cpp" line="338"/>
        <source>Seit der Anzeige hat sich etwas geändert. Bitte den Rollensatz neu ansehen.</source>
        <translation>Something has changed since it was shown. Please review the role set again.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleSetup.cpp" line="423"/>
        <location filename="../src/viewmodels/RoleSetup.cpp" line="339"/>
        <source>Der Rollensatz lässt sich so nicht anlegen.</source>
        <translation>The role set cannot be created like this.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleSetup.cpp" line="478"/>
        <location filename="../src/viewmodels/RoleSetup.cpp" line="393"/>
        <source>Eine Sitzung ließ sich nicht anlegen.</source>
        <translation>A session could not be created.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleSetup.cpp" line="427"/>
        <source>Eine Sitzung bekam kein Fenster.</source>
        <translation>A session got no window.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleSetup.cpp" line="189"/>
        <location filename="../src/viewmodels/RoleSetup.cpp" line="195"/>
        <source>Dieses Verzeichnis gibt es nicht.</source>
        <translation>This folder does not exist.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleSetup.cpp" line="197"/>
        <source>Das Heimatverzeichnis und die Wurzel des Dateisystems werden kein Projekt.</source>
        <translation>The home folder and the root of the file system do not become a project.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleSetup.cpp" line="201"/>
        <source>Dieses Verzeichnis gehört schon zum Projekt „%1“.</source>
        <translation>This folder already belongs to the project “%1”.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleSetup.cpp" line="259"/>
        <source>Das Verzeichnis „%1“ gehört nicht zu diesem Vorschlag.</source>
        <translation>The folder “%1” is not part of this proposal.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleSetup.cpp" line="273"/>
        <source>Die Sitzung „%1“ gehört nicht zu diesem Vorschlag.</source>
        <translation>The session “%1” is not part of this proposal.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleSetup.cpp" line="274"/>
        <source>Die ausgewählte Sitzung „%1“ läuft nicht mehr.</source>
        <translation>The selected session “%1” is no longer running.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleSetup.cpp" line="485"/>
        <source>Testhilfe: Der Rollensatz scheitert absichtlich an Zeile %1.</source>
        <translation>Test aid: the role set fails on purpose at line %1.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/RoleSetup.cpp" line="537"/>
        <source>Eine Sitzung bekam kein Fenster. Der Rollensatz wurde zurückgenommen.</source>
        <translation>A session did not get a window. The role set was taken back.</translation>
    </message>
</context>
<context>
    <name>qtmux::SessionModel</name>
    <message>
        <location filename="../src/viewmodels/SessionModel.cpp" line="680"/>
        <location filename="../src/viewmodels/SessionModel.cpp" line="676"/>
        <source>Ihnen (Oberfläche)</source>
        <translation>you (user interface)</translation>
    </message>
</context>
<context>
    <name>qtmux::SettingsIo</name>
    <message>
        <location filename="../src/viewmodels/SettingsIo.cpp" line="223"/>
        <source>Kein Zielpfad angegeben.</source>
        <translation>No target path given.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/SettingsIo.cpp" line="230"/>
        <location filename="../src/viewmodels/SettingsIo.cpp" line="235"/>
        <source>Datei kann nicht geschrieben werden: %1</source>
        <translation>Cannot write file: %1</translation>
    </message>
    <message>
        <source>Datei kann nicht gelesen werden: %1</source>
        <translation type="vanished">Cannot read file: %1</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/SettingsIo.cpp" line="256"/>
        <source>Keine gültige JSON-Datei: %1</source>
        <translation>Not a valid JSON file: %1</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/SettingsIo.cpp" line="261"/>
        <source>Keine QTmux-Einstellungsdatei.</source>
        <translation>Not a QTmux settings file.</translation>
    </message>
</context>
<context>
    <name>qtmux::SftpClient</name>
    <message>
        <location filename="../src/viewmodels/SftpClient.cpp" line="37"/>
        <source>Kein Host angegeben.</source>
        <translation>No host given.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/SftpClient.cpp" line="58"/>
        <source>Verbinde mit %1 …</source>
        <translation>Connecting to %1 …</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/SftpClient.cpp" line="61"/>
        <source>sftp konnte nicht gestartet werden.</source>
        <translation>Could not start sftp.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/SftpClient.cpp" line="68"/>
        <source>Zeitüberschreitung beim Verbindungsaufbau.</source>
        <translation>Connection timed out.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/SftpClient.cpp" line="111"/>
        <source>Verbunden.</source>
        <translation>Connected.</translation>
    </message>
    <message numerus="yes">
        <location filename="../src/viewmodels/SftpClient.cpp" line="131"/>
        <source>%n Einträge</source>
        <translation>
            <numerusform>%n entry</numerusform>
            <numerusform>%n entries</numerusform>
        </translation>
    </message>
    <message>
        <location filename="../src/viewmodels/SftpClient.cpp" line="135"/>
        <source>Verzeichniswechsel fehlgeschlagen: %1</source>
        <translation>Could not change directory: %1</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/SftpClient.cpp" line="144"/>
        <source>Download fehlgeschlagen.</source>
        <translation>Download failed.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/SftpClient.cpp" line="145"/>
        <location filename="../src/viewmodels/SftpClient.cpp" line="146"/>
        <source>Heruntergeladen: %1</source>
        <translation>Downloaded: %1</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/SftpClient.cpp" line="149"/>
        <source>Upload fehlgeschlagen.</source>
        <translation>Upload failed.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/SftpClient.cpp" line="150"/>
        <source>Hochgeladen: %1</source>
        <translation>Uploaded: %1</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/SftpClient.cpp" line="172"/>
        <source>Verbindung fehlgeschlagen.</source>
        <translation>Connection failed.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/SftpClient.cpp" line="174"/>
        <source>Verbindung geschlossen.</source>
        <translation>Connection closed.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/SftpClient.cpp" line="208"/>
        <source>Lade herunter: %1 …</source>
        <translation>Downloading: %1 …</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/SftpClient.cpp" line="220"/>
        <source>Lade hoch: %1 …</source>
        <translation>Uploading: %1 …</translation>
    </message>
</context>
<context>
    <name>qtmux::TaskBoard</name>
    <message>
        <location filename="../src/viewmodels/TaskBoard.cpp" line="185"/>
        <location filename="../src/viewmodels/TaskBoard.cpp" line="141"/>
        <source>Eine unbesetzte Stelle besetzen Sie über die Rollen, nicht hier.</source>
        <translation>You fill a vacant position through the roles, not here.</translation>
    </message>
    <message>
        <location filename="../src/viewmodels/TaskBoard.cpp" line="190"/>
        <location filename="../src/viewmodels/TaskBoard.cpp" line="146"/>
        <source>Dieser Eintrag wartet nicht mehr auf Sie.</source>
        <translation>This item is no longer waiting for you.</translation>
    </message>
</context>
<context>
    <name>qtmux::TaskBookStore</name>
    <message>
        <location filename="../src/core/TaskBookStore.cpp" line="74"/>
        <source>„%1“ ist keine reguläre Datei. QTmux arbeitet ohne gespeicherte Aufträge und schreibt diese Datei nicht.</source>
        <translation>“%1” is not a regular file. QTmux works without stored tasks and does not write this file.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBookStore.cpp" line="83"/>
        <source>Die gespeicherten Aufträge wurden nicht gelesen: %1 QTmux schreibt die Datei in dieser Laufzeit nicht.</source>
        <translation>The stored tasks were not read: %1 QTmux does not write the file while it runs.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBookStore.cpp" line="98"/>
        <source>Die gespeicherten Aufträge sind nicht lesbar (%1). QTmux arbeitet ohne sie und legt vor dem ersten Schreiben eine Sicherung an.</source>
        <translation>The stored tasks cannot be read (%1). QTmux works without them and makes a backup before writing for the first time.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBookStore.cpp" line="105"/>
        <source>Die gespeicherten Aufträge werden nicht verwendet (%1). QTmux schreibt die Datei in dieser Laufzeit nicht.</source>
        <translation>The stored tasks are not used (%1). QTmux does not write the file while it runs.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBookStore.cpp" line="173"/>
        <location filename="../src/core/TaskBookStore.cpp" line="172"/>
        <source>Die Sicherung „%1“ ließ sich nicht anlegen; die Aufträge werden nicht gespeichert.</source>
        <translation>The backup “%1” could not be made; the tasks are not saved.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBookStore.cpp" line="212"/>
        <location filename="../src/core/TaskBookStore.cpp" line="211"/>
        <source>Die Aufträge ließen sich nicht speichern: %1</source>
        <translation>The tasks could not be saved: %1</translation>
    </message>
</context>
<context>
    <name>qtmux::UpdateViewModel</name>
    <message>
        <source>„Installieren …“ öffnet das Disk-Image. Ziehen Sie QTmux dort in den Ordner „Programme“.</source>
        <translation type="vanished">“Install …” opens the disk image. Drag QTmux into the Applications folder there.</translation>
    </message>
    <message>
        <source>„Installieren …“ startet das Windows-Installationsprogramm. Windows fragt nach Administratorrechten und nennt den Herausgeber „Unbekannt“, weil das Paket nicht signiert ist.</source>
        <translation type="vanished">“Install …” starts the Windows installer. Windows asks for administrator rights and names the publisher “Unknown” because the package is not signed.</translation>
    </message>
    <message>
        <source>„Installieren …“ ersetzt das AppImage, aus dem QTmux gestartet wurde; die bisherige Fassung bleibt als „.old“ daneben liegen. Starten Sie QTmux danach neu.</source>
        <translation type="vanished">“Install …” replaces the AppImage QTmux was started from; the previous version stays next to it as “.old”. Restart QTmux afterwards.</translation>
    </message>
    <message>
        <source>QTmux läuft nicht aus einem AppImage. Die geprüfte Datei installieren Sie nach dem Herunterladen von Hand.</source>
        <translation type="vanished">QTmux is not running from an AppImage. After the download, install the verified file by hand.</translation>
    </message>
    <message>
        <source>QTmux prüft den Download selbst über eine Ed25519-Signatur und eine SHA-256-Summe.</source>
        <translation type="vanished">QTmux verifies the download itself with an Ed25519 signature and a SHA-256 checksum.</translation>
    </message>
    <message>
        <source>Falls sich „QTmux“ nicht öffnen lässt, klicken Sie unter Systemeinstellungen › Datenschutz &amp; Sicherheit auf „Dennoch öffnen“.</source>
        <translation type="vanished">If “QTmux” cannot be opened, click “Open Anyway” under System Settings › Privacy &amp; Security.</translation>
    </message>
    <message>
        <source>Veraltete Update-Information abgelehnt</source>
        <translation type="vanished">Outdated update information refused</translation>
    </message>
    <message>
        <source>Unpassende Update-Information abgelehnt</source>
        <translation type="vanished">Mismatched update information refused</translation>
    </message>
    <message>
        <source>Der Proxy verlangt eine Anmeldung.</source>
        <translation type="vanished">The proxy requires authentication.</translation>
    </message>
    <message>
        <source>Der Proxy hat die Anmeldung abgelehnt.</source>
        <translation type="vanished">The proxy rejected the sign-in.</translation>
    </message>
    <message>
        <source>Der Proxy %1 antwortet nicht.</source>
        <translation type="vanished">The proxy %1 is not responding.</translation>
    </message>
    <message>
        <source>Die Proxy-Einstellung des Systems ließ sich nicht ermitteln. Häufigste Ursache ist eine hinterlegte Konfigurationsdatei (PAC/WPAD), die nicht erreichbar ist — „Direkt“ umgeht sie.</source>
        <translation type="vanished">The system proxy settings could not be determined. The most common cause is a configured auto-config file (PAC/WPAD) that is unreachable — “Direct” bypasses it.</translation>
    </message>
    <message>
        <source>Der Update-Server hat eine Update-Information geliefert, die älter ist als die, die diese Installation schon kennt. Sie wurde nicht verwendet. Das kann ein Fehler auf dem Server sein oder der Versuch, eine veraltete Version anzubieten.</source>
        <translation type="vanished">The update server delivered update information that is older than what this installation has already seen. It was not used. This can be a fault on the server or an attempt to offer an outdated version.</translation>
    </message>
    <message>
        <source>Der Update-Server hat eine Update-Information geliefert, die nicht für QTmux auf diesem Kanal bestimmt ist. Sie wurde nicht verwendet.</source>
        <translation type="vanished">The update server delivered update information that is not meant for QTmux on this channel. It was not used.</translation>
    </message>
    <message>
        <source>Der Server hat eine andere Datenmenge geschickt, als die Update-Information angibt. Der Download wurde abgebrochen und gelöscht.</source>
        <translation type="vanished">The server sent a different amount of data than the update information declares. The download was stopped and deleted.</translation>
    </message>
    <message>
        <source>Für dieses Betriebssystem liegt kein Paket bereit.</source>
        <translation type="vanished">No package is available for this operating system.</translation>
    </message>
    <message>
        <source>QTmux läuft nicht aus einem AppImage und kann sich deshalb nicht selbst ersetzen. Die geprüfte Datei liegt hier — bitte von Hand installieren:
%1</source>
        <translation type="vanished">QTmux is not running from an AppImage and therefore cannot replace itself. The verified file is here — please install it manually:
%1</translation>
    </message>
</context>
<context>
    <name>qtmux::gitrepo</name>
    <message>
        <location filename="../src/core/GitWorktrees.cpp" line="50"/>
        <source>Der Zeiger ist leer.</source>
        <translation>The pointer is empty.</translation>
    </message>
    <message>
        <location filename="../src/core/GitWorktrees.cpp" line="52"/>
        <location filename="../src/core/GitWorktrees.cpp" line="55"/>
        <source>Der Zeiger führt auf einen Netzpfad und wird nicht verfolgt.</source>
        <translation>The pointer leads to a network path and is not followed.</translation>
    </message>
    <message>
        <location filename="../src/core/GitWorktrees.cpp" line="68"/>
        <source>Die Datei „%1“ ist kein Git-Zeiger.</source>
        <translation>The file “%1” is not a Git pointer.</translation>
    </message>
    <message>
        <location filename="../src/core/GitWorktrees.cpp" line="182"/>
        <source>Das gemeinsame Git-Verzeichnis „%1“ von „%2“ ist keines.</source>
        <translation>The common Git directory “%1” of “%2” is not a Git directory.</translation>
    </message>
    <message>
        <location filename="../src/core/GitWorktrees.cpp" line="266"/>
        <source>„%1“ ist kein vollständiges Git-Verzeichnis.</source>
        <translation>“%1” is not a complete Git directory.</translation>
    </message>
    <message>
        <location filename="../src/core/GitWorktrees.cpp" line="284"/>
        <source>„%1“ zeigt auf „%2“, und das ist kein Git-Verzeichnis.</source>
        <translation>“%1” points to “%2”, which is not a Git directory.</translation>
    </message>
    <message>
        <location filename="../src/core/GitWorktrees.cpp" line="294"/>
        <source>„%1“ ist weder Datei noch Verzeichnis.</source>
        <translation>“%1” is neither a file nor a directory.</translation>
    </message>
    <message>
        <location filename="../src/core/GitWorktrees.cpp" line="312"/>
        <source>Die Suche nach dem Git-Verzeichnis wurde nach %1 Ebenen abgebrochen.</source>
        <translation>The search for the Git directory stopped after %1 levels.</translation>
    </message>
</context>
<context>
    <name>qtmux::hierarchy</name>
    <message>
        <location filename="../src/core/Hierarchy.cpp" line="61"/>
        <source>Die Kennung „%1“ ist leer.</source>
        <translation>The identifier “%1” is empty.</translation>
    </message>
    <message>
        <location filename="../src/core/Hierarchy.cpp" line="65"/>
        <source>Die Kennung „%1“ ist zu lang (%2 Zeichen, erlaubt sind %3).</source>
        <translation>The identifier “%1” is too long (%2 characters, %3 allowed).</translation>
    </message>
    <message>
        <location filename="../src/core/Hierarchy.cpp" line="76"/>
        <source>Das Feld „%1“ ist zu lang (%2 Zeichen, erlaubt sind %3).</source>
        <translation>The field “%1” is too long (%2 characters, %3 allowed).</translation>
    </message>
    <message>
        <location filename="../src/core/Hierarchy.cpp" line="86"/>
        <source>Zu viele Einträge in „%1“ (%2, erlaubt sind %3).</source>
        <translation>Too many entries in “%1” (%2, %3 allowed).</translation>
    </message>
    <message>
        <location filename="../src/core/Hierarchy.cpp" line="108"/>
        <source>Ein Verzeichnis des Projekts „%1“ hat keinen Pfad.</source>
        <translation>A directory of the project “%1” has no path.</translation>
    </message>
    <message>
        <location filename="../src/core/Hierarchy.cpp" line="123"/>
        <source>Die Höchstzahl an Sitzungen muss zwischen 0 und %1 liegen.</source>
        <translation>The maximum number of sessions must be between 0 and %1.</translation>
    </message>
    <message>
        <location filename="../src/core/Hierarchy.cpp" line="408"/>
        <source>Der Aufbau würde zu groß (%1 Bytes, erlaubt sind %2).</source>
        <translation>The structure would become too large (%1 bytes, %2 allowed).</translation>
    </message>
    <message>
        <location filename="../src/core/Hierarchy.cpp" line="744"/>
        <source>Es gibt keinen gespeicherten Aufbau.</source>
        <translation>There is no saved structure.</translation>
    </message>
    <message>
        <location filename="../src/core/Hierarchy.cpp" line="750"/>
        <source>Der gespeicherte Aufbau ist zu groß (%1 Bytes, erlaubt sind %2). Er wird nicht gelesen und nicht überschrieben.</source>
        <translation>The saved structure is too large (%1 bytes, %2 allowed). It is neither read nor overwritten.</translation>
    </message>
    <message>
        <location filename="../src/core/Hierarchy.cpp" line="758"/>
        <source>Der gespeicherte Aufbau ist kein lesbares JSON-Objekt.</source>
        <translation>The saved structure is not a readable JSON object.</translation>
    </message>
    <message>
        <location filename="../src/core/Hierarchy.cpp" line="763"/>
        <source>Die Daten sind kein gespeicherter Aufbau von QTmux.</source>
        <translation>The data is not a structure saved by QTmux.</translation>
    </message>
    <message>
        <location filename="../src/core/Hierarchy.cpp" line="768"/>
        <location filename="../src/core/Hierarchy.cpp" line="774"/>
        <location filename="../src/core/Hierarchy.cpp" line="788"/>
        <source>Die Fassung des gespeicherten Aufbaus ist ungültig.</source>
        <translation>The version of the saved structure is invalid.</translation>
    </message>
    <message>
        <location filename="../src/core/Hierarchy.cpp" line="782"/>
        <source>Der gespeicherte Aufbau stammt aus einer neueren QTmux-Fassung (Format %1, bekannt ist %2). Er wird nicht gelesen und nicht überschrieben.</source>
        <translation>The saved structure comes from a newer QTmux version (format %1, known is %2). It is neither read nor overwritten.</translation>
    </message>
    <message>
        <location filename="../src/core/Hierarchy.cpp" line="807"/>
        <source>Die Familie „%1“ steht doppelt im Aufbau.</source>
        <translation>The family “%1” appears twice in the structure.</translation>
    </message>
    <message>
        <location filename="../src/core/Hierarchy.cpp" line="853"/>
        <source>Ein Prüfprofil ist kein Text.</source>
        <translation>A review profile is not text.</translation>
    </message>
    <message>
        <location filename="../src/core/Hierarchy.cpp" line="862"/>
        <source>Die Höchstzahl an Sitzungen ist ungültig.</source>
        <translation>The maximum number of sessions is invalid.</translation>
    </message>
    <message>
        <location filename="../src/core/Hierarchy.cpp" line="873"/>
        <source>Das Projekt „%1“ steht doppelt im Aufbau.</source>
        <translation>The project “%1” appears twice in the structure.</translation>
    </message>
    <message>
        <location filename="../src/core/Hierarchy.cpp" line="895"/>
        <source>Die Rolle „%1“ ist unbekannt.</source>
        <translation>The role “%1” is unknown.</translation>
    </message>
    <message>
        <location filename="../src/core/Hierarchy.cpp" line="902"/>
        <source>Die Sitzung „%1“ steht doppelt im Aufbau.</source>
        <translation>The session “%1” appears twice in the structure.</translation>
    </message>
    <message>
        <location filename="../src/core/Hierarchy.cpp" line="218"/>
        <source>Feld „%1“ ist kein Text.</source>
        <translation>Field “%1” is not text.</translation>
    </message>
    <message>
        <location filename="../src/core/Hierarchy.cpp" line="233"/>
        <source>Feld „%1“ ist keine Liste.</source>
        <translation>Field “%1” is not a list.</translation>
    </message>
    <message>
        <location filename="../src/core/Hierarchy.cpp" line="237"/>
        <source>Feld „%1“ hat zu viele Einträge (%2, erlaubt sind %3).</source>
        <translation>Field “%1” has too many entries (%2, %3 allowed).</translation>
    </message>
    <message>
        <location filename="../src/core/Hierarchy.cpp" line="246"/>
        <source>Ein Eintrag in „%1“ ist kein Objekt.</source>
        <translation>An entry in “%1” is not an object.</translation>
    </message>
    <message>
        <location filename="../src/core/Hierarchy.cpp" line="270"/>
        <source>Feld „%1“ hat den unbekannten Wert „%2“.</source>
        <translation>Field “%1” has the unknown value “%2”.</translation>
    </message>
</context>
<context>
    <name>qtmux::rolebrief</name>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="73"/>
        <source>(läuft gerade nicht)</source>
        <translation>(not running right now)</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="92"/>
        <source>Sie halten die Projekte der Familie auf gleichem Stand und weisen nur deren Coordinators an.</source>
        <translation>You keep the family&apos;s projects in step and instruct only their coordinators.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="95"/>
        <source>Sie führen das Projekt und verteilen die Arbeit an seine Sitzungen.</source>
        <translation>You lead the project and distribute the work among its sessions.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="98"/>
        <location filename="../src/core/RoleBrief.cpp" line="97"/>
        <source>Sie setzen um, was Ihnen aufgetragen wird, und melden Ergebnis und Fragen nach oben.</source>
        <translation>You carry out what you are asked to do and report results and questions upwards.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="101"/>
        <location filename="../src/core/RoleBrief.cpp" line="100"/>
        <source>Sie prüfen und melden Befunde nach oben; ändern muss der Worker.</source>
        <translation>You review and report findings upwards; the worker makes the changes.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="103"/>
        <location filename="../src/core/RoleBrief.cpp" line="102"/>
        <source>Sie prüfen, ob es läuft, und melden Befunde nach oben.</source>
        <translation>You test whether it works and report findings upwards.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="161"/>
        <location filename="../src/core/RoleBrief.cpp" line="160"/>
        <source>Meta-Coordinator</source>
        <translation>Meta-Coordinator</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="162"/>
        <location filename="../src/core/RoleBrief.cpp" line="161"/>
        <source>Coordinator</source>
        <translation>Coordinator</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="163"/>
        <location filename="../src/core/RoleBrief.cpp" line="162"/>
        <source>Worker</source>
        <translation>Worker</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="164"/>
        <location filename="../src/core/RoleBrief.cpp" line="163"/>
        <source>Reviewer</source>
        <translation>Reviewer</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="165"/>
        <location filename="../src/core/RoleBrief.cpp" line="164"/>
        <source>Tester</source>
        <translation>Tester</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="166"/>
        <location filename="../src/core/RoleBrief.cpp" line="165"/>
        <source>ohne Rolle</source>
        <translation>no role</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="288"/>
        <location filename="../src/core/RoleBrief.cpp" line="287"/>
        <source>QTmux-Rollenbrief: Sie sind %1. Den Knoten Ihrer Zugehörigkeit kennt QTmux nicht; bis der Mensch das klärt, entscheidet er.</source>
        <translation>QTmux role brief: You are %1. QTmux does not know the node of your membership; until the human clears this up, the human decides.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="292"/>
        <location filename="../src/core/RoleBrief.cpp" line="291"/>
        <source>QTmux-Rollenbrief: Sie sind %1 der Familie „%2“.</source>
        <translation>QTmux role brief: You are %1 of the family “%2”.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="295"/>
        <location filename="../src/core/RoleBrief.cpp" line="294"/>
        <source>im Projekt „%1“</source>
        <translation>in the project “%1”</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="296"/>
        <location filename="../src/core/RoleBrief.cpp" line="295"/>
        <source>im Projekt „%1“ (%2)</source>
        <translation>in the project “%1” (%2)</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="297"/>
        <location filename="../src/core/RoleBrief.cpp" line="296"/>
        <source>, Familie „%1“</source>
        <translation>, family “%1”</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="298"/>
        <location filename="../src/core/RoleBrief.cpp" line="297"/>
        <source>QTmux-Rollenbrief: Sie sind %1 %2.</source>
        <translation>QTmux role brief: You are %1 %2.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="300"/>
        <location filename="../src/core/RoleBrief.cpp" line="299"/>
        <source>Ihre Sitzungsnummer: #%1.</source>
        <translation>Your session number: #%1.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="303"/>
        <location filename="../src/core/RoleBrief.cpp" line="302"/>
        <source>Prüfprofil: %1.</source>
        <translation>Review profile: %1.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="309"/>
        <location filename="../src/core/RoleBrief.cpp" line="308"/>
        <source>Sie melden an: %1 (die Stelle ist mehrfach besetzt; melden Sie an jede).</source>
        <translation>You report to: %1 (the position is held more than once; report to each).</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="310"/>
        <location filename="../src/core/RoleBrief.cpp" line="309"/>
        <source>Sie melden an: %1.</source>
        <translation>You report to: %1.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="314"/>
        <location filename="../src/core/RoleBrief.cpp" line="313"/>
        <source>Über Ihnen steht kein Agent: Sie melden an den Menschen.</source>
        <translation>No agent stands above you: you report to the human.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="317"/>
        <location filename="../src/core/RoleBrief.cpp" line="316"/>
        <source>Die Stelle über Ihnen ist unbesetzt; bis sie besetzt ist, entscheidet der Mensch.</source>
        <translation>The position above you is vacant; until it is filled, the human decides.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="321"/>
        <location filename="../src/core/RoleBrief.cpp" line="320"/>
        <source>Ihre Zugehörigkeit ist unvollständig; bis der Mensch sie klärt, entscheidet er.</source>
        <translation>Your membership is incomplete; until the human clears it up, the human decides.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="327"/>
        <location filename="../src/core/RoleBrief.cpp" line="326"/>
        <source>Weitere Beteiligte: keine.</source>
        <translation>Other participants: none.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="329"/>
        <location filename="../src/core/RoleBrief.cpp" line="328"/>
        <source>Weitere Beteiligte: %1 und %2 weitere.</source>
        <translation>Other participants: %1 and %2 more.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="331"/>
        <location filename="../src/core/RoleBrief.cpp" line="330"/>
        <source>Weitere Beteiligte: %1.</source>
        <translation>Other participants: %1.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="335"/>
        <location filename="../src/core/RoleBrief.cpp" line="334"/>
        <source>Melden Sie mit dem QTmux-MCP-Werkzeug send_message (id = Sitzungsnummer), nicht über die Eingabezeile einer anderen Sitzung. Den aktuellen Stand nennen whoami und list_team.</source>
        <translation>Report with the QTmux MCP tool send_message (id = session number), not through the input line of another session. whoami and list_team give the current state.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="338"/>
        <location filename="../src/core/RoleBrief.cpp" line="337"/>
        <source>Dieser Brief ist Kontext; was erlaubt ist, entscheidet QTmux an seiner Schnittstelle.</source>
        <translation>This brief is context; what is allowed is decided by QTmux at its interface.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="417"/>
        <location filename="../src/core/RoleBrief.cpp" line="416"/>
        <source>neu: %1</source>
        <translation>new: %1</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="418"/>
        <location filename="../src/core/RoleBrief.cpp" line="417"/>
        <source>nicht mehr dabei: %1</source>
        <translation>no longer part: %1</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="419"/>
        <location filename="../src/core/RoleBrief.cpp" line="418"/>
        <source>andere Rolle: %1</source>
        <translation>other role: %1</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="420"/>
        <location filename="../src/core/RoleBrief.cpp" line="419"/>
        <source>und %1 weitere</source>
        <translation>and %1 more</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="421"/>
        <location filename="../src/core/RoleBrief.cpp" line="420"/>
        <source>QTmux: Ihr Team hat sich geändert (%1). Einzelheiten nennt list_team.</source>
        <translation>QTmux: Your team has changed (%1). list_team gives the details.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="461"/>
        <location filename="../src/core/RoleBrief.cpp" line="460"/>
        <source>QTmux: Sie haben keine Rolle mehr (vorher %1, „%2“). Sie arbeiten wieder wie eine Sitzung ohne Rolle.</source>
        <translation>QTmux: You no longer have a role (before: %1, “%2”). You work like a session without a role again.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="464"/>
        <location filename="../src/core/RoleBrief.cpp" line="463"/>
        <source>QTmux: Sie haben keine Rolle mehr (vorher %1). Sie arbeiten wieder wie eine Sitzung ohne Rolle.</source>
        <translation>QTmux: You no longer have a role (before: %1). You work like a session without a role again.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="472"/>
        <location filename="../src/core/RoleBrief.cpp" line="471"/>
        <source>QTmux: Sie haben eine Rolle bekommen.</source>
        <translation>QTmux: You have been given a role.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="474"/>
        <location filename="../src/core/RoleBrief.cpp" line="473"/>
        <source>QTmux: Ihre Rolle hat sich geändert.</source>
        <translation>QTmux: Your role has changed.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="476"/>
        <location filename="../src/core/RoleBrief.cpp" line="475"/>
        <source>QTmux: Die Stelle, an die Sie melden, hat sich geändert.</source>
        <translation>QTmux: The position you report to has changed.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="478"/>
        <location filename="../src/core/RoleBrief.cpp" line="477"/>
        <source>QTmux: Ihr Team hat sich geändert.</source>
        <translation>QTmux: Your team has changed.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleBrief.cpp" line="95"/>
        <source>Sie führen das Projekt und verteilen die Arbeit an seine Worker; mit Reviewern und Testern sprechen Sie über das Auftragsbuch und Nachrichten.</source>
        <translation>You lead the project and distribute the work among its workers; with reviewers and testers you talk through the task book and messages.</translation>
    </message>
</context>
<context>
    <name>qtmux::roleenforce</name>
    <message>
        <location filename="../src/core/RoleEnforce.cpp" line="53"/>
        <source>Den Aufbau aus Familien, Projekten und Rollen ändert nur der Mensch.</source>
        <translation>Only the human changes the structure of families, projects and roles.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleEnforce.cpp" line="54"/>
        <source>Globale Einstellungen ändert nur der Mensch.</source>
        <translation>Only the human changes global settings.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleEnforce.cpp" line="55"/>
        <source>Diese Handlung passt nicht zu diesem Ziel.</source>
        <translation>This action does not fit this target.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleEnforce.cpp" line="56"/>
        <source>Das Ziel gehört zu keinem Projekt und keiner Familie.</source>
        <translation>The target belongs to no project and no family.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleEnforce.cpp" line="57"/>
        <source>Diese Sitzung liegt außerhalb Ihres Blicks.</source>
        <translation>This session is outside your view.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleEnforce.cpp" line="58"/>
        <source>Diese Sitzung steuern Sie nicht.</source>
        <translation>You do not control this session.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleEnforce.cpp" line="60"/>
        <source>Nachrichten gehen nach oben oder an Sitzungen, die Sie führen.</source>
        <translation>Messages go upwards or to sessions you lead.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleEnforce.cpp" line="61"/>
        <source>Das gilt nur für die eigene Sitzung.</source>
        <translation>This applies only to your own session.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleEnforce.cpp" line="62"/>
        <source>Ihre Rolle legt hier keine Sitzungen an.</source>
        <translation>Your role does not create sessions here.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleEnforce.cpp" line="63"/>
        <source>Das Projekt hat die Höchstzahl an Sitzungen erreicht.</source>
        <translation>The project has reached its maximum number of sessions.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleEnforce.cpp" line="65"/>
        <source>„Alle, auch künftige“ ist für eine Rolle nicht möglich; nennen Sie die Sitzungen.</source>
        <translation>“All, including future ones” is not possible for a role; name the sessions.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleEnforce.cpp" line="66"/>
        <source>Das Ziel enthält keine Sitzung.</source>
        <translation>The target contains no session.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleEnforce.cpp" line="67"/>
        <source>Coordinators desselben Projekts steuern einander nicht.</source>
        <translation>Coordinators of the same project do not control each other.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleEnforce.cpp" line="68"/>
        <source>Den Fokus wechselt nur der Mensch.</source>
        <translation>Only the human changes the focus.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleEnforce.cpp" line="99"/>
        <source>QTmux erkennt den Aufrufer nicht; Aufrufe ohne erkannte Sitzung sind abgeschaltet.</source>
        <translation>QTmux does not recognise the caller; calls without a recognised session are switched off.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleEnforce.cpp" line="103"/>
        <source>QTmux erkennt den Aufrufer nicht; ohne erkannte Sitzung ist nur Lesen erlaubt.</source>
        <translation>QTmux does not recognise the caller; without a recognised session only reading is allowed.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleEnforce.cpp" line="120"/>
        <location filename="../src/core/RoleEnforce.cpp" line="130"/>
        <source>Die Angaben dieses Aufrufs ließen sich nicht prüfen; unter der Rechte-Regel wird er darum abgelehnt.</source>
        <translation>The details of this call could not be checked; under the role rule it is therefore refused.</translation>
    </message>
</context>
<context>
    <name>qtmux::roleset</name>
    <message>
        <location filename="../src/core/RoleSet.cpp" line="83"/>
        <source>Die Vorlage ist zu groß.</source>
        <translation>The template is too large.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleSet.cpp" line="89"/>
        <source>Die Vorlage ist kein gültiges JSON.</source>
        <translation>The template is not valid JSON.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleSet.cpp" line="94"/>
        <source>Das ist keine Vorlage für einen Rollensatz.</source>
        <translation>This is not a template for a role set.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleSet.cpp" line="98"/>
        <source>Die Fassung der Vorlage ist unbekannt.</source>
        <translation>The version of the template is unknown.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleSet.cpp" line="103"/>
        <source>Die Vorlage hat keine Liste „slots“.</source>
        <translation>The template has no list “slots”.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleSet.cpp" line="108"/>
        <source>Die Vorlage hat zu viele Zeilen (%1, erlaubt sind %2).</source>
        <translation>The template has too many rows (%1, %2 are allowed).</translation>
    </message>
    <message>
        <location filename="../src/core/RoleSet.cpp" line="117"/>
        <source>Eine Zeile der Vorlage nennt keine bekannte Rolle.</source>
        <translation>A row of the template names no known role.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleSet.cpp" line="121"/>
        <source>Die Rolle „%1“ gehört nicht an ein Projekt.</source>
        <translation>The role “%1” does not belong to a project.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleSet.cpp" line="131"/>
        <source>Eine Zeile der Vorlage nennt keinen gültigen Agenten.</source>
        <translation>A row of the template names no valid agent.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleSet.cpp" line="135"/>
        <source>Das Modell „%1“ darf nicht in eine Startzeile.</source>
        <translation>The model “%1” may not go into a start line.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleSet.cpp" line="139"/>
        <source>Die Zusatzoptionen einer Zeile enthalten Zeichen, die QTmux nicht in eine Startzeile schreibt.</source>
        <translation>The extra options of a row contain characters that QTmux does not write into a start line.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleSet.cpp" line="183"/>
        <source>Das Verzeichnis gibt es nicht.</source>
        <translation>The directory does not exist.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleSet.cpp" line="184"/>
        <source>Das Heimatverzeichnis und die Wurzel sind kein Projektverzeichnis.</source>
        <translation>The home directory and the root are not project directories.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleSet.cpp" line="185"/>
        <source>Die Vorlage des Rollensatzes ist leer.</source>
        <translation>The role set template is empty.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleSet.cpp" line="186"/>
        <source>Das Projekt erlaubt höchstens %1 Sitzungen.</source>
        <translation>The project allows at most %1 sessions.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleSet.cpp" line="187"/>
        <source>Es bleibt keine Sitzung zum Anlegen.</source>
        <translation>No session is left to create.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleSet.cpp" line="189"/>
        <source>Projekt hat schon einen Coordinator.</source>
        <translation>Project already has a coordinator.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleSet.cpp" line="190"/>
        <source>Projekt hat schon einen (#%1)</source>
        <translation>Project already has one (#%1)</translation>
    </message>
    <message>
        <location filename="../src/core/RoleSet.cpp" line="191"/>
        <source>QTmux kennt den Agenten „%1“ nicht.</source>
        <translation>QTmux does not know the agent “%1”.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleSet.cpp" line="192"/>
        <source>„%1“ ist auf diesem Rechner nicht aufrufbar.</source>
        <translation>“%1” cannot be run on this computer.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleSet.cpp" line="193"/>
        <source>Das Modell darf nicht in eine Startzeile.</source>
        <translation>The model may not go into a start line.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleSet.cpp" line="194"/>
        <source>Die Zusatzoptionen dürfen nicht in eine Startzeile.</source>
        <translation>The extra options may not go into a start line.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleSet.cpp" line="196"/>
        <source>%1 nimmt keine Modellangabe; er startet mit seinem eigenen Modell.</source>
        <translation>%1 takes no model setting; it starts with its own model.</translation>
    </message>
    <message>
        <location filename="../src/core/RoleSet.cpp" line="198"/>
        <source>%1 nimmt keine vorgegebene Kennung; nach einem Neustart kommt das Gespräch nicht exakt zurück.</source>
        <translation>%1 takes no given ID; after a restart the conversation does not come back exactly.</translation>
    </message>
</context>
<context>
    <name>qtmux::taskbook</name>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="73"/>
        <source>bestanden</source>
        <translation>passed</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="73"/>
        <source>beanstandet</source>
        <translation>flagged</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="84"/>
        <source>Auftrag %1 „%2“</source>
        <translation>Task %1 “%2”</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="185"/>
        <location filename="../src/core/TaskBook.cpp" line="184"/>
        <source>QTmux erkennt den Aufrufer nicht; Aufträge führen nur erkannte Sitzungen.</source>
        <translation>QTmux does not recognise the caller; only recognised sessions handle tasks.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="187"/>
        <location filename="../src/core/TaskBook.cpp" line="186"/>
        <source>QTmux erkennt den Aufrufer nicht als Sitzung, er nennt sie nur. Am Auftragsbuch kann er lesen, aber nichts ändern.</source>
        <translation>QTmux does not recognise the caller as a session; the caller only names one. It can read the task book but change nothing.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="190"/>
        <location filename="../src/core/TaskBook.cpp" line="189"/>
        <source>Diese Sitzung hat keine Rolle; Sitzungen ohne Rolle führen keine Aufträge.</source>
        <translation>This session has no role; sessions without a role handle no tasks.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="192"/>
        <location filename="../src/core/TaskBook.cpp" line="191"/>
        <source>Aufträge vergibt nur der Coordinator (der Meta-Coordinator an Coordinators).</source>
        <translation>Only the coordinator assigns tasks (the meta-coordinator assigns to coordinators).</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="194"/>
        <location filename="../src/core/TaskBook.cpp" line="193"/>
        <source>An diese Sitzung dürfen Sie keinen Auftrag vergeben.</source>
        <translation>You may not assign a task to this session.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="196"/>
        <location filename="../src/core/TaskBook.cpp" line="195"/>
        <source>Einen Auftrag an sich selbst vergibt niemand.</source>
        <translation>Nobody assigns a task to themselves.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="198"/>
        <location filename="../src/core/TaskBook.cpp" line="197"/>
        <source>Das meldet nur die Sitzung, die den Auftrag hat.</source>
        <translation>Only the session that holds the task reports this.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="200"/>
        <location filename="../src/core/TaskBook.cpp" line="199"/>
        <source>Das meldet nur der Auftraggeber oder der Mensch.</source>
        <translation>Only the assigner or the human reports this.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="202"/>
        <location filename="../src/core/TaskBook.cpp" line="201"/>
        <source>Das können nur Auftraggeber und Empfänger.</source>
        <translation>Only the assigner and the recipient can do this.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="204"/>
        <location filename="../src/core/TaskBook.cpp" line="203"/>
        <source>Über dieses Tor urteilt Ihre Rolle oder Ihr Prüfprofil nicht.</source>
        <translation>Your role or review profile does not judge this gate.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="206"/>
        <location filename="../src/core/TaskBook.cpp" line="205"/>
        <source>Über den eigenen Auftrag urteilt niemand.</source>
        <translation>Nobody judges their own task.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="208"/>
        <location filename="../src/core/TaskBook.cpp" line="207"/>
        <source>Sie gehören nicht zum Projekt dieses Auftrags.</source>
        <translation>You do not belong to the project of this task.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="210"/>
        <location filename="../src/core/TaskBook.cpp" line="209"/>
        <source>Das entscheidet nur der Mensch.</source>
        <translation>Only the human decides this.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="212"/>
        <location filename="../src/core/TaskBook.cpp" line="211"/>
        <source>In diesem Projekt gibt nur der Mensch die Auslieferung frei.</source>
        <translation>In this project only the human approves the release.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="214"/>
        <location filename="../src/core/TaskBook.cpp" line="213"/>
        <source>Die Auslieferung gibt die nächsthöhere Stelle frei, nicht Sie.</source>
        <translation>The next higher position approves the release, not you.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="216"/>
        <location filename="../src/core/TaskBook.cpp" line="215"/>
        <source>In seinem jetzigen Zustand lässt der Auftrag das nicht zu.</source>
        <translation>The task does not allow this in its current state.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="218"/>
        <location filename="../src/core/TaskBook.cpp" line="217"/>
        <source>Diesen Auftrag gibt es nicht.</source>
        <translation>This task does not exist.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="220"/>
        <location filename="../src/core/TaskBook.cpp" line="219"/>
        <source>Dieses Tor steht nicht in der Prüfkette des Projekts.</source>
        <translation>This gate is not in the project&apos;s review chain.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="222"/>
        <location filename="../src/core/TaskBook.cpp" line="221"/>
        <source>Bitte den Commit angeben.</source>
        <translation>Please give the commit.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="224"/>
        <location filename="../src/core/TaskBook.cpp" line="223"/>
        <source>Das ist kein Commit-Kennzeichen (7 bis 64 Hex-Zeichen).</source>
        <translation>This is not a commit id (7 to 64 hex characters).</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="226"/>
        <location filename="../src/core/TaskBook.cpp" line="225"/>
        <source>Das ist nicht der Commit, der zur Prüfung steht.</source>
        <translation>This is not the commit under review.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="228"/>
        <location filename="../src/core/TaskBook.cpp" line="227"/>
        <source>Dieser Commit steht schon zur Prüfung.</source>
        <translation>This commit is already under review.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="230"/>
        <location filename="../src/core/TaskBook.cpp" line="229"/>
        <source>Für dieses Tor ist keine Ausnahme erbeten.</source>
        <translation>No exception has been requested for this gate.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="232"/>
        <location filename="../src/core/TaskBook.cpp" line="231"/>
        <source>Für dieses Tor ist schon eine Ausnahme erbeten oder erteilt.</source>
        <translation>An exception for this gate has already been requested or granted.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="234"/>
        <location filename="../src/core/TaskBook.cpp" line="233"/>
        <source>Der Text ist zu lang.</source>
        <translation>The text is too long.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="236"/>
        <location filename="../src/core/TaskBook.cpp" line="235"/>
        <source>Bitte einen Titel angeben.</source>
        <translation>Please give a title.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="238"/>
        <location filename="../src/core/TaskBook.cpp" line="237"/>
        <source>Das Auftragsbuch ist voll; bitte abgeschlossene Aufträge abwarten oder zurückziehen.</source>
        <translation>The task book is full; please wait for tasks to close or withdraw some.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="240"/>
        <location filename="../src/core/TaskBook.cpp" line="239"/>
        <source>Diese Kennung trifft mehrere Aufträge; bitte den Knoten angeben.</source>
        <translation>This id matches several tasks; please give the node.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="242"/>
        <source>„Gehört zu“ nennt nur einen offenen Auftrag der Familie, den Sie selbst erhalten haben.</source>
        <translation>“Part of” names only an open family task that you received yourself.</translation>
    </message>
</context>
<context>
    <name>qtmux::taskbook::Book</name>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="706"/>
        <location filename="../src/core/TaskBook.cpp" line="639"/>
        <source>%1: Sie haben einen Auftrag bekommen.</source>
        <translation>%1: You have been assigned a task.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="707"/>
        <location filename="../src/core/TaskBook.cpp" line="640"/>
        <source>Verweis: %1</source>
        <translation>Pointer: %1</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="823"/>
        <location filename="../src/core/TaskBook.cpp" line="756"/>
        <source>%1: Die Ausnahme für das Tor %2 ist abgelehnt.</source>
        <translation>%1: The exception for gate %2 is declined.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="839"/>
        <location filename="../src/core/TaskBook.cpp" line="772"/>
        <source>%1: Das Tor %2 ist vom Menschen ausgenommen.</source>
        <translation>%1: The human has waived gate %2.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="881"/>
        <location filename="../src/core/TaskBook.cpp" line="814"/>
        <source>%1: in Arbeit.</source>
        <translation>%1: in progress.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="884"/>
        <location filename="../src/core/TaskBook.cpp" line="817"/>
        <source>%1: zur Prüfung, Commit %2.</source>
        <translation>%1: in review, commit %2.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="888"/>
        <location filename="../src/core/TaskBook.cpp" line="821"/>
        <source>%1: steht zur Prüfung, Commit %2. Urteil mit task_verdict.</source>
        <translation>%1: is in review, commit %2. Judge with task_verdict.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="892"/>
        <location filename="../src/core/TaskBook.cpp" line="825"/>
        <source>%1: Tor %2 %3 (Commit %4).</source>
        <translation>%1: gate %2 %3 (commit %4).</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="897"/>
        <location filename="../src/core/TaskBook.cpp" line="830"/>
        <source>%1: Ausnahme für das Tor %2 beim Menschen erbeten.</source>
        <translation>%1: exception for gate %2 requested from the human.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="901"/>
        <location filename="../src/core/TaskBook.cpp" line="834"/>
        <source>%1: Auslieferung freigegeben (Commit %2). „Ausgeliefert“ meldet der Auftraggeber.</source>
        <translation>%1: release approved (commit %2). The assigner reports “released”.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="903"/>
        <location filename="../src/core/TaskBook.cpp" line="836"/>
        <source>%1: Auslieferung freigegeben (Commit %2).</source>
        <translation>%1: release approved (commit %2).</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="906"/>
        <location filename="../src/core/TaskBook.cpp" line="839"/>
        <source>%1: ausgeliefert.</source>
        <translation>%1: released.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="909"/>
        <location filename="../src/core/TaskBook.cpp" line="842"/>
        <source>%1: zurückgezogen.</source>
        <translation>%1: withdrawn.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="919"/>
        <location filename="../src/core/TaskBook.cpp" line="916"/>
        <location filename="../src/core/TaskBook.cpp" line="849"/>
        <location filename="../src/core/TaskBook.cpp" line="852"/>
        <source>%1: zur Nachbesserung zurückgegeben.</source>
        <translation>%1: sent back for rework.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="917"/>
        <location filename="../src/core/TaskBook.cpp" line="850"/>
        <source>%1: beanstandet, bitte nachbessern.</source>
        <translation>%1: flagged, please rework.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="924"/>
        <location filename="../src/core/TaskBook.cpp" line="857"/>
        <source>%1: alle Tore bestanden oder ausgenommen (Commit %2). Auslieferung mit task_release freigeben.</source>
        <translation>%1: all gates passed or waived (commit %2). Approve the release with task_release.</translation>
    </message>
    <message>
        <location filename="../src/core/TaskBook.cpp" line="927"/>
        <location filename="../src/core/TaskBook.cpp" line="860"/>
        <source>%1: freigegeben (Commit %2).</source>
        <translation>%1: approved (commit %2).</translation>
    </message>
</context>
<context>
    <name>safefile</name>
    <message>
        <location filename="../src/core/SafeFileRead.cpp" line="15"/>
        <source>Die Datei „%1“ gibt es nicht.</source>
        <translation>The file “%1” does not exist.</translation>
    </message>
    <message>
        <location filename="../src/core/SafeFileRead.cpp" line="25"/>
        <source>„%1“ ist keine gewöhnliche Datei. Geräte, Verzeichnisse und Warteschlangen werden nicht gelesen.</source>
        <translation>“%1” is not a regular file. Devices, directories and queues are not read.</translation>
    </message>
    <message>
        <location filename="../src/core/SafeFileRead.cpp" line="33"/>
        <source>Die Datei „%1“ ist zu groß (%2 MB, erlaubt sind %3 MB).</source>
        <translation>The file “%1” is too large (%2 MB, limit is %3 MB).</translation>
    </message>
    <message>
        <location filename="../src/core/SafeFileRead.cpp" line="43"/>
        <source>Die Datei „%1“ lässt sich nicht öffnen: %2</source>
        <translation>The file “%1” cannot be opened: %2</translation>
    </message>
    <message>
        <location filename="../src/core/SafeFileRead.cpp" line="56"/>
        <source>Die Datei „%1“ ist beim Lesen über die erlaubte Größe gewachsen.</source>
        <translation>The file “%1” grew beyond the permitted size while being read.</translation>
    </message>
</context>
</TS>
