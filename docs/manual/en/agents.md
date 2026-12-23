# 4 · Agents

## Starting an agent

Open a session, change to your project and start the agent as usual:

```sh
cd ~/projects/weather-app
claude
```

QTmux recognizes it by the command. Among others, it knows Claude Code, Codex, Gemini CLI, Aider, Cursor,
OpenCode, Copilot CLI and Qwen Code. Programs QTmux doesn't know run just the same; they only lack the
extras in this chapter and the next.

> The command has to stand alone at the prompt. QTmux doesn't recognize `cd project && claude` on one line.

## What QTmux shows you

Every session has a state. The status bar keeps count at the bottom left, for example
“5 sessions · 1 waiting”; the card on the [collapsed sidebar](windows.md#collapsed) names the state of a
single session.

| State | Meaning |
|---|---|
| idle | waiting at the prompt |
| working | a command or the agent is running |
| waiting for input | the agent has reported that it needs an answer |
| error | the last command ended with an error, or the agent has reported one |
| stalled | see below |

QTmux doesn't read these states off the screen. It shows what the
[shell integration](terminal.md#shell-integration) or the agent itself reports.

### When someone needs you

If a program rings the bell, sends a message, or an agent asks a question, the tile gets a **blue frame and
a blue dot**. In a split window, the pane concerned is framed too. If QTmux is in the background, its icon
in the Dock or taskbar draws your attention. The mark disappears as soon as you open the terminal.

### So that Claude Code reports in

A hook tells QTmux when the agent is done and when it has a question (macOS and Linux; for Windows,
`qtmux-emit.ps1` is included):

1. Write the helper scripts into a folder without spaces in its name:

   ```sh
   /Applications/QTmux.app/Contents/MacOS/qtmux --install-shell-integration ~/.qtmux
   ```

2. Add this to `~/.claude/settings.json` (extend existing entries there, don't replace them):

   ```json
   {
     "hooks": {
       "Stop": [
         { "hooks": [ { "type": "command", "command": "~/.qtmux/qtmux-emit.sh done \"Done\"" } ] }
       ],
       "Notification": [
         { "hooks": [ { "type": "command", "command": "~/.qtmux/qtmux-emit.sh question \"Question\"" } ] }
       ]
     }
   }
   ```

“Done” goes to other agents that are waiting for it and marks no tile. “Question” and “error” mark it.

### Stalls

If an agent shows that it is working but its screen doesn't change for minutes, something is wrong. Often a
hidden dialog of the operating system is waiting for an answer. QTmux then marks the session and writes
“Agent stalled for 5 min — hidden system dialog?”. When the screen moves again, the notice disappears by
itself.

Set the waiting time under **Settings › Agents & MCP › Report stalls**; the default is 5 minutes. At
present this is only detected for Claude Code.

![Settings for agents](../images/agents/settings-en.png)

## The queue

You want to give an agent its next task while it is still working? Search for “Add to queue …” in the
command palette. QTmux sends the text as soon as the session is free. A counter on the tile shows how much
is waiting.

![Adding text to the queue](../images/agents/queue-en.png)

QTmux only knows for certain that a session is free if the session reports its state. Otherwise, a short
pause in the output counts as free. A long, silent command in a shell without shell integration may
therefore get more text too early.

## Your input comes first

Other agents can send messages to a session. If you have typed something there and not sent it yet, the
message waits. It is never appended to your half-finished sentence. The tile then says who it is from:

![A message is waiting while you type](../images/agents/message-waiting-en.png)

- Send your text with Enter or discard it with ⌃C / Ctrl+C. The message arrives after that.
- Click ⏱ to see the text. You can also remove messages there.

![Waiting messages](../images/agents/waiting-messages-en.png)

If QTmux thinks your input line is in use although it is empty, for example after a single key in a
selection dialog, choose **Release input (line is empty)** in the menu of the tile.

Claude Code can also accept messages without the input line at all. The hook `qtmux-inbox.sh` is included
for that (macOS and Linux); it is added like the [hook for restoring](restore.md#the-hook-for-claude-code).

## Input to all sessions

**Session › Send input to all sessions** (⇧⌘B / Ctrl+Shift+B) sends what you type to **all** sessions in all
windows. A blue bar reminds you while it is on.

![Broadcast is on](../images/agents/broadcast-en.png)

After a restart, this mode is always off.

## Agents among themselves

Agents can notify each other: “done”, “question”, “error”. They mostly subscribe themselves. Under
**Settings › Agents & MCP › Notifications** you see who listens to whom, and you can change it. A row
stands for the receiver, a column for the source.

How an agent operates QTmux is described under [Remote control](mcp.md). How single agents become a team
with roles is described under [Roles and hierarchy](roles.md).

## Keeping the computer awake

**Settings › General › Prevent sleep while agents are working** keeps the computer awake as long as at least
one session reports “working”. The display may still turn off. The default is off; on Linux this isn't
available yet.

---

[Contents](README.md) · back: [The terminal](terminal.md) · next: [Restoring](restore.md)
