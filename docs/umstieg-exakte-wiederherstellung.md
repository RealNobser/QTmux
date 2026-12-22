# Umstieg auf die exakte Wiederherstellung · Moving to exact restore

[Deutsch](#deutsch) · [English](#english)

## Deutsch

Ab QTmux 1.12.0 startet nach einem Neustart jeder Agent wieder mit **seinem** Gespräch, auch
wenn mehrere Agenten im selben Verzeichnis arbeiten. Dafür muss QTmux die Kennung der
Unterhaltung kennen. Ältere Fassungen kennen sie nicht. Wer mit laufenden Agenten umsteigt,
meldet die Kennungen deshalb **einmal vor dem Update** nach. Das dauert eine Minute.

### Was ohne diesen Schritt passiert

Beim ersten Start der neuen Fassung gilt einmalig eine Übergangsregel:

- Sitzen **mehrere** Agenten im selben Verzeichnis, beginnt jeder ein neues Gespräch. QTmux
  kann nicht wissen, welches Gespräch zu welchem Fenster gehört, und rät nicht.
- Sitzt ein Agent **allein** in seinem Verzeichnis, bekommt er das jüngste Gespräch dieses
  Verzeichnisses. Das ist meist das richtige, aber nicht sicher.

Verloren geht dabei nichts: Die Gespräche liegen weiter beim Agenten und lassen sich von Hand
fortsetzen. Der Wiederherstellungsbericht nach dem Start nennt jeden Agenten, bei dem es anders
kam.

### Der Weg

Voraussetzungen: macOS, Linux oder Windows, Claude Code, und in QTmux ist „Agenten beim Start
wiederherstellen“ eingeschaltet (sonst startet QTmux nach dem Neustart gar keine Agenten).

1. **Skript holen**, solange die alte Fassung noch läuft:
   - macOS/Linux: `https://raw.githubusercontent.com/RealNobser/QTmux/v1.12.0/shell-integration/qtmux-migrate-sessions.sh`
   - Windows: `https://raw.githubusercontent.com/RealNobser/QTmux/main/shell-integration/qtmux-migrate-sessions.ps1`
2. **Probelauf.** Ohne Schalter zeigt das Skript nur, was es melden würde, und schreibt nichts:

   ```sh
   sh qtmux-migrate-sessions.sh
   ```

   Unter Windows (aus PowerShell oder `cmd`):

   ```bat
   powershell -NoProfile -ExecutionPolicy Bypass -File qtmux-migrate-sessions.ps1
   ```

   Jede Zeile nennt eine Sitzung, die gefundene Kennung und den Titel. „NICHT ZUGEORDNET“ und
   „MEHRDEUTIG“ sind unten erklärt.
3. **Melden:**

   ```sh
   sh qtmux-migrate-sessions.sh --apply
   ```

   Unter Windows dieselbe Zeile wie oben mit `--apply` am Ende.

   Das Skript meldet die Kennungen an QTmux und schreibt ein Protokoll nach
   `~/qtmux-migration-<Zeit>.txt`.
4. **QTmux sauber beenden** (Menü oder Tastenkürzel, nicht den Prozess abschießen). Die alte
   Fassung speichert nur beim Beenden.
5. **Update installieren und starten.** Die neue Fassung stellt „Unterhaltung fortsetzen“
   einmalig auf „gemeldete Sitzung“ und startet jeden Agenten mit seinem Gespräch. Der
   Wiederherstellungsbericht zeigt, ob das bei allen gelungen ist.
6. **Hook einrichten**, damit QTmux die Kennung künftig von selbst erfährt, auch nach `/clear`:
   [MCP.md](MCP.md), Abschnitt zu `set_agent_session`.

### Als Auftrag an einen Agenten

Diesen Text können Sie in eine Agenten-Sitzung einfügen:

```text
Ich aktualisiere gleich QTmux auf eine Fassung mit exakter Wiederherstellung. Bereiten Sie
den Umstieg vor:
1. Laden Sie unter macOS/Linux
   https://raw.githubusercontent.com/RealNobser/QTmux/v1.12.0/shell-integration/qtmux-migrate-sessions.sh
   bzw. unter Windows
   https://raw.githubusercontent.com/RealNobser/QTmux/main/shell-integration/qtmux-migrate-sessions.ps1
   in einen neuen, leeren Ordner und lesen Sie das Skript, bevor Sie es ausführen.
2. Führen Sie es ohne Schalter aus (Probelauf, schreibt nichts) und zeigen Sie mir die
   Ausgabe vollständig.
3. Warten Sie auf mein OK. Führen Sie es dann mit --apply aus und nennen Sie mir den Pfad
   des Protokolls.
Beenden Sie weder QTmux noch eine Sitzung; das mache ich selbst.
```

### Wenn etwas nicht passt

Das Protokoll nennt je Sitzung Verzeichnis und Kennung. Damit kommt jedes Gespräch von Hand
zurück:

```sh
cd <Verzeichnis> && claude --resume <Kennung>
```

Unter Windows in PowerShell: `cd <Verzeichnis>; claude --resume <Kennung>`.

### Was das Skript nicht kann

- **„NICHT ZUGEORDNET“:** Zu dieser Sitzung läuft auf diesem Rechner kein Agenten-Prozess,
  etwa weil der Agent über SSH auf einem anderen Rechner läuft.
- **„MEHRDEUTIG“:** In einer Sitzung laufen zwei Agenten-Prozesse mit verschiedenen Gesprächen.
  Das Skript meldet dann nichts; beide Kennungen stehen im Protokoll.
- **Agenten, die QTmux nicht erkannt hat** (etwa nach `cd … && ./claude`), startet QTmux nach
  dem Neustart nicht. Ihre Kennung steht trotzdem im Protokoll.
- **Andere Agenten als Claude Code** melden ihre Kennung selbst über das MCP-Werkzeug
  `set_agent_session`.
- **Windows:** Die `.ps1` braucht die 64-Bit-PowerShell und den vollen Sprachmodus (sie
  liest die Umgebung der Agenten-Prozesse mit eingebettetem C#); sonst endet sie mit Exit 3
  und prüft nichts.
- Das Skript liest eine Datei, die Claude Code je laufendem Prozess führt. Ihr Format ist nicht
  dokumentiert; belegt ist es an Claude Code 2.1.339 und 2.1.353, unter Windows an 2.1.353.

Wie bei jedem Neustart enden offene Rückfragen, laufende Hintergrundaufgaben und Subagenten
der Agenten. Das Gespräch selbst kommt zurück.

## English

From QTmux 1.12.0 on, every agent comes back with **its own** conversation after a restart,
even when several agents work in the same directory. For that, QTmux has to know the ID of the
conversation. Older versions don't. If you move over with agents running, report the IDs
**once, before the update**. It takes a minute.

### What happens without this step

On the first start of the new version, a one-time transition rule applies:

- If **several** agents sit in the same directory, each one begins a new conversation. QTmux
  cannot know which conversation belongs to which window, and it doesn't guess.
- If an agent sits **alone** in its directory, it gets the most recent conversation of that
  directory. That is usually the right one, but not for certain.

Nothing is lost: the conversations stay with the agent and can be resumed by hand. The restore
report after startup names every agent for which things turned out differently.

### The steps

Requirements: macOS, Linux or Windows, Claude Code, and “Restore agents on start” switched on in
QTmux (otherwise QTmux starts no agents after a restart).

1. **Get the script** while the old version is still running:
   - macOS/Linux: `https://raw.githubusercontent.com/RealNobser/QTmux/v1.12.0/shell-integration/qtmux-migrate-sessions.sh`
   - Windows: `https://raw.githubusercontent.com/RealNobser/QTmux/main/shell-integration/qtmux-migrate-sessions.ps1`
2. **Dry run.** Without options the script only shows what it would report and writes nothing:

   ```sh
   sh qtmux-migrate-sessions.sh
   ```

   On Windows (from PowerShell or `cmd`):

   ```bat
   powershell -NoProfile -ExecutionPolicy Bypass -File qtmux-migrate-sessions.ps1
   ```

   Each line names a session, the ID found and the title. “NOT MATCHED” and “AMBIGUOUS” are
   explained below.
3. **Report:**

   ```sh
   sh qtmux-migrate-sessions.sh --apply
   ```

   On Windows, the same line as above with `--apply` at the end.

   The script reports the IDs to QTmux and writes a protocol to
   `~/qtmux-migration-<time>.txt`.
4. **Quit QTmux cleanly** (menu or shortcut, don't kill the process). The old version saves
   only when it quits.
5. **Install the update and start it.** The new version switches “Continue conversation” to
   “reported session” once and starts every agent with its conversation. The restore report
   shows whether that worked for all of them.
6. **Set up the hook** so QTmux learns the ID by itself from now on, also after `/clear`:
   [MCP.md](MCP.md), section on `set_agent_session`.

### As a task for an agent

You can paste this text into an agent session:

```text
I'm about to update QTmux to a version with exact restore. Prepare the move:
1. Download, on macOS/Linux,
   https://raw.githubusercontent.com/RealNobser/QTmux/v1.12.0/shell-integration/qtmux-migrate-sessions.sh
   or, on Windows,
   https://raw.githubusercontent.com/RealNobser/QTmux/main/shell-integration/qtmux-migrate-sessions.ps1
   into a new, empty folder and read the script before you run it.
2. Run it without options (dry run, writes nothing) and show me the complete output.
3. Wait for my OK. Then run it with --apply and tell me the path of the protocol.
Don't quit QTmux or any session; I'll do that myself.
```

### If something is off

The protocol lists directory and ID per session. With that, every conversation comes back by
hand:

```sh
cd <directory> && claude --resume <ID>
```

On Windows in PowerShell: `cd <directory>; claude --resume <ID>`.

### What the script can't do

- **“NOT MATCHED”:** no agent process for this session runs on this machine, for example
  because the agent runs on another machine over SSH.
- **“AMBIGUOUS”:** two agent processes with different conversations run in one session. The
  script reports nothing then; both IDs are in the protocol.
- **Agents QTmux didn't recognise** (for example after `cd … && ./claude`) are not started by
  QTmux after the restart. Their ID is in the protocol all the same.
- **Agents other than Claude Code** report their ID themselves through the MCP tool
  `set_agent_session`.
- **Windows:** the `.ps1` needs the 64-bit PowerShell and full language mode (it reads the
  environment of the agent processes with embedded C#); otherwise it ends with exit 3 and
  checks nothing.
- The script reads a file Claude Code keeps per running process. Its format is undocumented;
  it is confirmed for Claude Code 2.1.339 and 2.1.353, on Windows for 2.1.353.

As with any restart, open questions, running background tasks and subagents of the agents end.
The conversation itself comes back.
