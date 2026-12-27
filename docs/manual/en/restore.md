# 5 · Restoring

[After a restart](#what-comes-back) · [Saving and restoring a view](#saving-and-restoring-a-view) ·
[Taking a view to another computer](#taking-a-view-to-another-computer)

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

## Saving and restoring a view

A **view** keeps what is open right now under a name: windows and splits, groups, directories, agents, projects and roles,
plus appearance and controls. It has nothing to do with restarting: QTmux only saves a view when you tell it to, and only
restores it when you tell it to.

### Saving

**View › Save view …**, also in the command search (⌘K / Ctrl+K).

![Saving a view](../images/restore/view-save-en.png)

QTmux only saves the **history** of the terminals if you check “Save the history as well”. It may contain confidential
text, and this copy stays until you delete the view, even after the session is closed.

If the name already exists, QTmux asks: “Replace” or “Create a second one”.

### Restoring

**View › Views …** shows your views. You can also rename and delete them here; open sessions stay as they are.

![The list of views](../images/restore/view-list-en.png)

“Restore …” first shows a preview: what is still running, what will be created, what isn't possible and why. Only the
“Restore” button in it changes anything. If something changes before that, QTmux shows the preview again.

![Preview before restoring](../images/restore/view-preview-en.png)

- **What is running stays as it is.** QTmux closes nothing and starts nothing twice; it only adds what is missing.
- **Agents** come back with their conversation if QTmux knows its ID. Otherwise they begin a new one. If the conversation is
  already running in another session, only the shell comes back. Without the check mark at “Start agents with
  their conversation”, only the shell comes back; an agent that was itself the program of its session begins a new conversation.
- **Appearance and controls** are applied with a check mark; below it you see what changes. The view's own color schemes
  are added, and all of yours stay. If a shortcut of the view already belongs to another command here, yours stays, and
  QTmux says so.
- **Settings that protect you,** such as the question before closing, are listed one by one and stay as they are unless you
  check them.
- **Families and projects** that are missing or different here are listed one by one as well. Without a check mark, what
  applies here stays. What exists only here always stays.

Afterwards a report names what was created and which agent is running without its earlier conversation. QTmux doesn't close
windows that are already open, even if they aren't part of the view.

## Taking a view to another computer

### Saving to a file

In **View › Views …**, select the view and click “Save as a file …”.

**The file is readable text.** It contains paths, host and user names, programs, start lines and check instructions, plus
the history if you saved it. **If a start line contains a password, the file contains it too.** Keep that in mind before you
pass it on.

The Secrets Vault, the access token of the MCP server, your connection profiles, the task book and **the conversations of
the agents** don't travel along. The conversations stay with each agent on the old computer; on the new one, the agents start over.

### Reading it in and restoring

1. On the other computer, click “Read from a file …” in **View › Views …**. The view is then in the list; nothing has been
   started yet. If the view or its name already exists, QTmux asks.
2. Click “Restore …”.

   ![A view from another computer: replacing missing folders](../images/restore/view-import-en.png)

3. **Replace folders.** If your projects are somewhere else here, QTmux names the missing folders. Enter the new beginning of
   the path, for example `/Users/anna/projects` instead of `/Users/demo/projects`, and click “Replace”. That applies to all
   sessions and projects of the view. QTmux doesn't change programs, start lines and SSH keys; if the old folder is still in
   there, it says so. It doesn't create sessions whose folder is missing.
4. **Adopt projects and roles.** Check every family and every project you want to have here. Without the project, its
   sessions come without a role. If a project is different here, QTmux shows every difference; with the check mark, the
   version from the view applies afterwards. Less protection is marked.
   The level of the role permissions has a check mark of its own if it is different here. QTmux does not read a project whose
   directory contains invisible characters or is too long, and it names that project.
5. **Read and confirm.** Under “This happens on restoring” you see the programs, start lines and connections word for word.
   The view can only be restored once you check “I have read what will be started, connected and changed”. If you change
   anything in the selection after that, confirm again.

> **Only restore views if you know where they come from.** A view can start programs, give instructions to agents and connect
> to other computers.

**Permissions:** If there are no projects on the new computer yet, role permissions are
[enforced](roles.md#recording-or-enforcing) once you adopt them, whatever the view says. This doesn't apply if you have already
changed the switch there yourself, nor on Windows.

**Review profiles:** If a review profile has a different name in the view, reviewers already working here keep their old one.
The preview names them; assign the new one to them afterwards.

## Moving from a version before 1.12.0

Older versions don't know the IDs of your conversations. Report them **once before the update**; otherwise
agents that share a folder begin a new conversation. Nothing is lost. The steps are described in
[Moving to exact restore](../../umstieg-exakte-wiederherstellung.md#english).

---

[Contents](README.md) · back: [Agents](agents.md) · next: [Connections](connections.md)
