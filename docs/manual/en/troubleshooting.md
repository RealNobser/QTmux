# 11 · When something doesn't work

## Installation and start

**macOS says QTmux can't be verified.** This happens after a download in the browser. The steps are under
[Getting started](getting-started.md#macos).

**Windows shows a blue SmartScreen warning.** Choose “More info › Run anyway”.

**macOS asks for access to the Desktop, Documents or Downloads.** The question is about the program you
started in the terminal; macOS names QTmux. Until you answer, that program stands still. From version 1.9.7
on, your answers should survive an update.

**An agent hangs without doing anything.** Look for a system dialog hidden behind a window. QTmux points this
out itself after a few minutes; see [Stalls](agents.md#stalls).

## Terminal

**Copying does nothing.** The program in the terminal controls the mouse. Hold Shift while you select.

**Strange characters appear when the mouse moves.** A program has crashed and didn't release the mouse:
**View › Reset terminal input**.

**A link doesn't open.** The hint at the bottom of the pane gives the reason; the cases are listed under
[Links and files](terminal.md#links-and-files).

**The mouse wheel doesn't scroll.** A full-screen program draws its own history. Try **Settings › Input &
Clipboard › Mouse wheel in full-screen applications › Always**.

**Characters are missing or shifted.** Turn off **Settings › Appearance & shell › GPU glyph atlas**.

**In PowerShell, the tile shows the wrong directory.** PowerShell doesn't tell the system where you change to.
Set up the [shell integration](terminal.md#shell-integration).

**On Windows, the text of Claude Code appears twice after resizing.** This is caused by the classic display of
Claude Code. Enter `/tui fullscreen` there.

## Agents

**No agents start after the restart.** Turn on **Settings › Agents & MCP › Restore agents on start**. QTmux
only starts agents it has [recognized](agents.md#starting-an-agent).

**An agent came back with a new conversation.** Click “not exact” in the status bar; the list gives the
reason. Usually the [hook](restore.md#the-hook-for-claude-code) is missing.

**A message doesn't arrive.** Something of yours is still in the input line of the session. Send it, discard
it with ⌃C / Ctrl+C, or choose “Release input” in the menu of the tile.

**The controlling agent can't reach QTmux.** If the status bar shows “MCP off”, click it to start the server.
A second QTmux has a different port; it is shown in its status bar.

**The MCP server replies 401.** The server is reachable over the network and requires the
[access token](mcp.md#making-it-reachable-over-the-network).

## Windows

**All windows are gone.** If **Settings › General › Restore sessions on start** is set to “Not at all”, your
last state is still saved. Set it to “Everything” and restart.

**After “New Window”, my sessions and settings are missing.** The command starts a second, independent QTmux.
Your sessions are in the first one. For another terminal, use **New Session**.

**The sidebar has disappeared or is very narrow.** ⌘B / Ctrl+Shift+L expands it again.

## Views

**“Restore” in the preview is grayed out.** Either there is nothing to do because everything is already running, or your check
mark at the very bottom is still missing. You can only set it once all lines are shown (“Show more”).

**A session of the view isn't created.** Its folder is missing here. [Replace it](restore.md#reading-it-in-and-restoring) in the
preview.

**The agents remember nothing on the new computer.** Their conversations stay with the agent on the old computer and
[don't travel along](restore.md#taking-a-view-to-another-computer).

**Sessions come without a role.** The project is still missing here. Check it in the preview.

## Reporting a bug

Report bugs on [GitHub](https://github.com/RealNobser/QTmux/issues). Name your system and the full version from
the window title, for example `1.12.0+453b820`. Check pictures for names, paths and credentials first.

---

[Contents](README.md) · back: [Roles and hierarchy](roles.md)
