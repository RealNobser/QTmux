# 5 · Restoring after a restart

## What comes back

When you quit QTmux and start it again, these are back:

- all windows, panes, groups and names,
- the directory of every pane,
- the colored history of every terminal,
- if you like, the agents, each with its own conversation.

**The programs themselves don't keep running.** Every process ends when you quit. A new shell starts below
the old history, and a gray line “── QTmux: session restored …” shows where the old part ends.

Choose how much comes back under **Settings › General › Restore sessions on start**:

| Choice | Effect |
|---|---|
| Everything | windows, panes, directories and history (default) |
| Without history | as above, but with empty terminals; the saved history is kept |
| Not at all | one empty session; your last state stays saved and comes back once you change this setting |

QTmux saves continuously. Even after a crash or a power cut, windows and agents are at a state that is at
most about half a minute old. The history of the terminals, however, is only saved when you quit; it may be
older afterwards. QTmux says so at the next start.

If QTmux can't read a saved history, for example because another program has the file locked, the terminal starts empty and
QTmux tells you. The old history is kept and comes back at the next start. In return, QTmux doesn't save what this terminal
showed in the meantime.

The same applies after a start “Without history”: QTmux doesn't save what a terminal shows during that time if a history is
already saved for this terminal. The saved one stays as it was and comes back when you start with “Everything”. In terminals
without a saved history, such as newly opened ones, it is saved when you quit. If you close a terminal, QTmux also removes
its saved history.

## Bringing agents back

Turn on **Settings › Agents & MCP › Restore agents on start**. The default is off, because programs would
otherwise start without being asked for. QTmux only starts agents it knows, never other commands.

Below that, **Continue conversation** decides which conversation an agent comes back with:

| Choice | Effect |
|---|---|
| Reported session | Exactly the conversation of this pane, even if several agents work in the same folder (default) |
| Most recent in directory | The most recent conversation of the folder. Right as long as only one agent works there; otherwise all get the same one |
| Pick at startup | The agent shows its own list and you choose. Currently offered by Claude Code and Codex |
| Not at all | Every agent begins a new conversation |

If an agent can't do what you chose, it starts with a new conversation.

## Can it be restored exactly?

Whether an agent would come back with exactly its own conversation is shown beforehand on the card at the
[collapsed sidebar](windows.md#collapsed): **Can be restored exactly** or **Can't be restored exactly**
with the reason.

![The card says whether an agent can be restored exactly](../images/restore/exact-en.png)

For that, QTmux has to know the ID of the conversation. With Claude Code there are two ways: when QTmux
brings the agent back after a restart, it assigns one itself. When you start the agent by hand or begin a
new conversation with `/clear`, the hook reports it.

### The hook for Claude Code

On macOS and Linux, an included script reports the ID whenever a conversation begins.

1. Write the helper scripts into a folder without spaces in its name, if you haven't yet:

   ```sh
   /Applications/QTmux.app/Contents/MacOS/qtmux --install-shell-integration ~/.qtmux
   ```

   On Linux, use the path to your AppImage at the front.

2. Add this to `~/.claude/settings.json` (extend existing entries there, don't replace them):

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

   The second line is optional. It makes sure that [messages](agents.md#your-input-comes-first) don't touch
   your input line.

   If other agents read over MCP which model this one uses, add the same script under `PostModelSwitch` too.
   Otherwise QTmux only knows the model from the start of the conversation. If the script comes from an earlier
   version of QTmux, repeat step 1 first: the old script doesn't report a switch.

3. Restart the agent. The card now says “Can be restored exactly”.

The hook needs the [MCP server](mcp.md) of QTmux to be running; it is on by default.

**Other agents** report their ID themselves through the tool `set_agent_session`; see the
[MCP reference](../../MCP.md) (in German).

## The report after startup

If an agent comes back differently from what was shown before, a line above the terminal says so. **Which
ones?** opens the list with the reasons. Click an entry to jump to its terminal.

![The restore report](../images/restore/report-en.png)

The line disappears with × or shortly after you carry on working. “1 not exact” in the status bar stays as
long as the agent is running; click it to see the list again. By keyboard: “Show restore report” in the
command palette.

If an agent can't find its old conversation, QTmux starts it once more from scratch instead of leaving an
empty shell.

## Moving from a version before 1.12.0

Older versions don't know the IDs of your conversations. Report them **once before the update**; otherwise
agents that share a folder begin a new conversation. Nothing is lost. The steps are described in
[Moving to exact restore](../../umstieg-exakte-wiederherstellung.md#english).

---

[Contents](README.md) · back: [Agents](agents.md) · next: [Connections](connections.md)
