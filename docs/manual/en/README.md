# QTmux – Manual

*[Deutsche Fassung](../de/README.md)*

QTmux is a terminal for people who run several AI agents side by side. You see at a glance which agent
is working, which one is done and which one is waiting for you. It is just as good as an everyday
terminal. It runs on macOS, Windows and Linux.

![The QTmux main window](../images/start/overview-en.png)

## Chapters

| | Chapter | What it covers |
|---|---|---|
| 1 | [Getting started](getting-started.md) | Installation, first start, the window at a glance |
| 2 | [Windows, panes and groups](windows.md) | Sidebar, splitting, zoom, command palette, keyboard shortcuts |
| 3 | [The terminal](terminal.md) | Copy and paste, links, search, shell integration |
| 4 | [Agents](agents.md) | Starting, states, queue, input to all sessions |
| 5 | [Restoring](restore.md) | After a restart, saving views, taking them to another computer |
| 6 | [Connections](connections.md) | SSH, serial, SFTP, profiles, Secrets Vault |
| 7 | [Settings](settings.md) | Theme, language, colors, reset, export and import |
| 8 | [Remote control for agents (MCP)](mcp.md) | What for, on and off, access over the network |
| 9 | [Staying up to date](updates.md) | Update notice, steps, proxy |
| 10 | [Roles and hierarchy](roles.md) | Agents as a team: projects, roles, tasks |
| 11 | [When something doesn't work](troubleshooting.md) | Common questions |

## Roles and hierarchy

If you have many agents, you can organize them: sessions belong to **projects**, projects belong to
**families**, and every session has a **role** such as Coordinator, Worker, Reviewer or Tester. The role
decides what an agent may do through remote control and who checks a piece of work. You don't have to use
it; without projects, QTmux behaves as described in the other chapters. Everything about it is in a
[chapter of its own](roles.md).

## Which version does this cover?

This manual describes version 1.14.3. New since 1.14.3 are **links on session numbers** such as “#19” and the way back to the
session shown last. New since 1.14.0 are **saved views** (“Save view …”, “Views …”) and the question before
closing. Versions before 1.13.0 also do not have **roles and hierarchy**, so they lack the menu items “Overview”, “Create project …”, “Create family …”,
“Create role set …” and “Role and membership …”, the settings pages “Role set” and “Role permissions”,
and the “Project detected” hint.

## About the pictures

The pictures show made-up projects. They were taken on macOS with the menus inside the window, as on
Windows and Linux; on a Mac the menus are at the top of the screen. Where the status bar shows
`MCP :7368`, you will normally see `MCP :7345`.

Keyboard shortcuts are written as **⌘T** (macOS) / **Ctrl+T** (Windows and Linux). ⇧ is Shift, ⌥ is
Option and ⌃ is Control.
