# 2 · Windows, panes and groups

## New windows

**File › New Session** (⌘T / Ctrl+T) or **+ Shell** at the bottom of the sidebar opens a new window with a
shell. It starts in the directory of the session you are in.

The arrow next to **+ Shell** decides what the button creates: a shell, an SSH connection or a serial
connection. On Windows, this is also where you choose between PowerShell and Command Prompt.

![Choosing the session type](../images/windows/type-menu-en.png)

> **Don't confuse the two:** **File › New Window** (⇧⌘N / Ctrl+Shift+N) starts QTmux a second time, with
> its own settings and its own sessions. For another terminal, use “New Session”.

## The sidebar

Each tile stands for a window and shows:

- **the dot on the left:** green = running, blue = needs your attention, red = connection error,
  gray = closed,
- **the title** set by the program in the terminal, or the name you gave it,
- **Git branch and directory,**
- **the number of the session** and, for split windows, the number of panes.

A blue frame means something is waiting for you there. Hover over a tile to see the full title and path.

**Changing the order:** drag the tile to where you want it. **Changing the width:** drag the right edge of
the sidebar. If you drag it very narrow, the sidebar collapses.

### Collapsed

The arrow at the top of the sidebar or **View › Sidebar** (⌘B / Ctrl+Shift+L) collapses it. What remains
are icons with a number and a state dot. Hover over an icon to see a card with title, directory, state and
group.

![Collapsed sidebar with a card](../images/windows/collapsed-en.png)

### Without a mouse

Search for “Use the sidebar with the keyboard” in the command search. Then ↑/↓ selects, Enter opens, the
menu key or Shift+F10 shows the context menu, and Esc takes you back to the terminal.

## The menu of a tile

Right-click a tile to open its menu.

![Context menu of a tile](../images/windows/tile-menu-en.png)

- **Rename …** gives the window a fixed name, **Automatic Name** takes it back. Even with your own name,
  the sign by which an agent shows whether it is working stays visible.
- **Open working directory** shows the folder in the file manager, **Copy path** puts it on the clipboard.
- **Waiting messages …** and **Release input** belong to the [queue](agents.md).
- **Close Window** ends all sessions in it; QTmux [asks first](#closing).

![Renaming a window](../images/windows/rename-en.png)

## Groups

Groups keep related windows together. In the menu of the tile, choose **New group …** or an existing
group. Click the group header to collapse or expand the group. Right-click it to move it up or down,
rename it or dissolve it; the windows stay.

## Panes: splitting a window

| What | Menu | macOS | Windows, Linux |
|---|---|---|---|
| Split side by side | View › Split | ⇧⌘E | Ctrl+Shift+E |
| Split top and bottom | View › Split | ⇧⌘O | Ctrl+Shift+O |
| Next, previous pane | View | ⇧⌘→, ⇧⌘← | Ctrl+Shift+→, ← |
| Zoom pane, unzoom | View | ⇧⌘Z | Ctrl+Shift+Z |
| Close pane | View | ⇧⌘W | Ctrl+Shift+W |

You can keep splitting as often as you like. Drag the line between two panes to resize them. To swap two
panes, grab one by the six dots on the left of its header and drop it on the other.

**Zoom Pane** shows one pane on its own for a while; the others keep running.

**Session › Close Session** (⌘W / Ctrl+W) closes the active pane, or the whole window if it is the last
pane. Closing the last window quits QTmux.

## Closing

Before a window, a pane or a session closes, QTmux asks and names every session that ends with it: the
agent or program in it, the role and an open task.

![Question before closing](../images/windows/close-ask-en.png)

Enter and Esc cancel. If something changes while the question is open, it shows the new state and asks you
to check the list again.

Choose how often QTmux asks under **Settings › General › Ask before closing**:

- **Always** is the default.
- **Only if something is running** asks for an agent, a running program, an open connection and an open
  task, and when QTmux cannot tell. On Windows that is always the case. A program started in the background
  (`command &`) does not count as running, nor does one suspended with Ctrl+Z or, without
  [shell integration](terminal.md#shell-integration), a loop in the shell itself.
- **Never** closes at once.

If the program has already ended, or an agent closes a session over MCP, QTmux does not ask.

If you will need a set of windows again later, save it as a
[view](restore.md#saving-and-restoring-a-view) first.

## Switching between windows

- Click the tile,
- ⌘1 … ⌘9 / Ctrl+1 … Ctrl+9 for the first nine windows in the sidebar,
- ⌃Tab and ⌃⇧Tab / Ctrl+Tab and Ctrl+Shift+Tab for the next and the previous one.

## The command palette

⌘K / Ctrl+K puts the cursor into the command search at the top. Type part of the name, choose with ↑/↓ and
confirm with Enter.

![The command palette](../images/windows/palette-en.png)

Here you find everything from the menus, plus the individual settings, your
[connection profiles](connections.md), every open window (“Switch to: …”) and the commands a project
brings along for its agents, for example from `.claude/commands`. Type `/` for those.

## Font size

⌘+, ⌘− and ⌘0 / Ctrl+Plus, Ctrl+Minus and Ctrl+0 make the font larger, smaller and reset it. ⌘ / Ctrl with
the mouse wheel works too. The size applies to all terminals.

## Quake mode (macOS only)

Turn it on under **Settings › General**. The Control key together with the ` key (⌃`) then brings QTmux to
the front from any program and hides it again. On German keyboards it is the key to the left of 1 (⌃^). If
neither ` nor ^ has a key of its own in your layout, the key to the left of 1 is used. The switch shows
which combination applies, and also says so if macOS does not accept it.

If another program uses the same combination, normally both react.

If you change the keyboard layout, QTmux follows right away. If you connect another keyboard, it follows
once you have used it and then switched to QTmux.

## All keyboard shortcuts

| Command | macOS | Windows, Linux |
|---|---|---|
| New Session | ⌘T | Ctrl+T |
| Close Session | ⌘W | Ctrl+W |
| New Window (a second QTmux) | ⇧⌘N | Ctrl+Shift+N |
| New SSH Connection | ⇧⌘S | Ctrl+Shift+S |
| New Serial Connection | ⇧⌘R | Ctrl+Shift+R |
| Manage Connections | ⇧⌘M | Ctrl+Shift+M |
| Command palette | ⌘K | Ctrl+K |
| Find in terminal | ⌘F | Ctrl+Shift+F |
| Clear screen | ⇧⌘K | Ctrl+Shift+K |
| Reset terminal input | ⇧⌘I | Ctrl+Shift+I |
| Send input to all sessions | ⇧⌘B | Ctrl+Shift+B |
| Sidebar | ⌘B | Ctrl+Shift+L |
| Overview (roles) | ⇧⌘H | Ctrl+Shift+H |
| Last shown session | ⇧⌘J | Ctrl+Shift+J |
| Light or dark theme | ⌘D | Ctrl+D |
| Start or stop the MCP server | ⇧⌘A | Ctrl+Shift+A |
| Settings | ⌘, | Ctrl+, |
| Quit | ⌘Q | Ctrl+Q |

You can change most shortcuts under [Settings › Keyboard shortcuts](settings.md#keyboard-shortcuts). Copy,
paste, font larger and smaller, and the jump to windows 1 to 9 are fixed.

---

[Contents](README.md) · back: [Getting started](getting-started.md) · next: [The terminal](terminal.md)
