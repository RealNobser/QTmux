# 1 · Getting started

## Installing

The packages are on the [releases page](https://github.com/RealNobser/QTmux/releases).

| System | Package | Requires |
|---|---|---|
| macOS | `QTmux-<version>-macos.dmg` | macOS 13 or later, Apple silicon |
| Windows | `QTmux-<version>-win64.msi` or `…-win64-portable.zip` | 64-bit (x86) |
| Linux | `QTmux-<version>-x86_64.AppImage` | 64-bit (x86), built on Ubuntu 24.04; older systems have not been tested |

QTmux is not certified by Apple or Microsoft on any of these systems, so the system asks on first start.
Only download QTmux from the releases page.

### macOS

1. Open the DMG and drag QTmux to the Applications folder.
2. Start QTmux. macOS says it could not verify the program. Close the message.
3. Open **System Settings › Privacy & Security** and click **Open Anyway** next to QTmux. Since macOS 15,
   right-click › “Open” is no longer enough.

If you prefer the terminal, remove the mark this way instead:

```sh
xattr -dr com.apple.quarantine /Applications/QTmux.app
```

This is only needed after a download in the browser. Updates from within QTmux don't ask.

### Windows

Run the MSI. If SmartScreen warns you, choose **More info › Run anyway**. After that, QTmux is in the
Start menu.

Unpack the portable ZIP into any folder and start `qtmux.exe`. It can't update itself; see
[Staying up to date](updates.md).

### Linux

```sh
chmod +x QTmux-*-x86_64.AppImage
./QTmux-*-x86_64.AppImage
```

No installation is needed. Put the file into a folder you may write to, so that QTmux can replace it
later.

## The first start

QTmux opens with a shell in your home directory. You can type right away. The interface follows the
language and the light or dark theme of your system; you change both under **Settings › General**.

## The window at a glance

![The main window with numbers](../images/start/overview-en.png)

1. **Menu bar.** All commands. On a Mac it is at the top of the screen.
2. **Toolbar.** From the left: new session and its type, SSH, serial, connections, Secrets Vault, close
   session, split side by side and top and bottom, input to all sessions. On the right: overview, toggle
   theme, MCP server, settings, About QTmux. What doesn't fit into a narrow window is behind ».
3. **Command search.** Type to find any command. ⌘K / Ctrl+K puts the cursor here.
4. **Sidebar.** Your windows, in groups if you like. At the bottom, **+ Shell** creates a new session; the
   arrow next to it picks the type.
5. **Header of a pane.** Appears once a window is split: the grip for moving on the left, the title in the
   middle, close on the right.
6. **The terminal.** A blue frame shows which pane you are typing into.
7. **Status bar.** On the left the active session, the number of sessions and the size of the pane; on the
   right MCP server, vault, broadcast and theme. The fields on the right can be clicked.

## The terms

```mermaid
flowchart LR
  G["Group (optional)"] --> F1["Window = one tile in the sidebar"]
  F1 --> P1["Pane"]
  F1 --> P2["Pane"]
  P1 --> S1["Session: shell, SSH or serial"]
  P2 --> S2["Session, for example with an agent"]
```

- A **session** is a running terminal: a shell, an SSH connection or a serial port. Each one has a number
  such as `#4`.
- A **pane** is the area that shows a session.
- A **window** is one tile in the sidebar. It holds one pane or several.
- A **group** keeps windows together in the sidebar.

## Quitting

**File › Quit** (⌘Q / Ctrl+Q) closes all sessions along with the programs in them. QTmux asks first and
lists what is open.

![Question before quitting](../images/start/quit-en.png)

Your windows are back at the next start. What exactly comes back is described under
[Restoring](restore.md). To keep several arrangements, save them as
[views](restore.md#saving-and-restoring-a-view).

---

[Contents](README.md) · next: [Windows, panes and groups](windows.md)
