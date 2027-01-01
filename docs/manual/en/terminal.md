# 3 · The terminal

## Selecting and copying

Drag over the text with the mouse button held down. Long lines that merely wrap at the edge are copied as
one line.

| | macOS | Windows, Linux |
|---|---|---|
| Copy | ⌘C | Ctrl+Shift+C, or Ctrl+C while something is selected |
| Paste | ⌘V | Ctrl+V or Ctrl+Shift+V |
| Select all | ⌘A | Edit › Select all |

Without a selection, Ctrl+C on Windows and Linux interrupts the running program as usual; on a Mac, ⌃C
does.

**When a program takes over the mouse.** Full-screen programs, including some agents, handle mouse clicks
themselves. QTmux then shows “The application controls the mouse · hold Shift to select”: hold Shift while
you drag.

Under **Settings › Input & Clipboard** you can have every selection copied right away and make right-click
paste.

### Pasting several lines

In a shell, several lines act like several submitted commands. So QTmux asks first. If
[input to all sessions](agents.md#input-to-all-sessions) is on, the question also says how many terminals
the text goes to.

![Question before pasting several lines](../images/terminal/paste-en.png)

### Programs and the clipboard

Programs in the terminal may put text on your clipboard, also over SSH. They may never read it. Turn off
writing with “Programs may set the clipboard”.

## The context menu

Right-click offers copy, paste, split and close. If there is a link under the mouse, **Copy Link** is added
and, for files, **Show in Finder**, **Show in Explorer** or **Show in File Manager**.

![Context menu over a file link](../images/terminal/context-menu-en.png)

## Links and files

QTmux recognizes web and mail addresses and paths to files that exist on your computer. Hover over one and
the link is underlined; the bottom of the pane shows where it leads.

![Hint for a link](../images/terminal/link-en.png)

| | macOS | Windows, Linux |
|---|---|---|
| Open | ⌘-click | Ctrl-click |
| Show in the file manager (files only) | ⌘⌥-click | Ctrl+Shift-click |

Every click tells you what happened, for example “Opening” or “No link at this position”. Some targets
QTmux deliberately doesn't open:

- **Cut-off addresses.** If a program has spread an address over several lines itself, its end can't be
  told for certain. The remedy for programs such as Claude Code: turn on **Settings › Appearance & shell ›
  Tell programs that QTmux understands hyperlinks**. It applies to new sessions; some programs then also
  write the link markup into files.
- **Network paths** such as `\\server\share`. Merely checking them would open a connection to that
  computer.
- **Files behind a different link text.** If a program shows a text and names a file behind it that the
  text does not name, QTmux doesn't open it. The hint at the bottom names the file; you can show it in the
  file manager or copy the link. If the path itself is shown, it opens like any other.

### Session numbers

If the text contains the number of an open session, for example “#19”, a ⌘-click (macOS) or Ctrl-click (Windows,
Linux) takes you there. Only the view changes; nothing is sent to any session. The hint at the bottom tells you the
session's name, project, role and state beforehand.

**To go back** to the last shown session, press ⌘⇧J (macOS) or Ctrl+Shift+J, or use the **Session** menu or the command
palette. Press it again to return. You can change the shortcut under **Settings › Keyboard shortcuts**.

- **Other numbers** are not links, such as “PR #12”, “Issue #12”, “QTMUX-219” or color values like “#112233”.
- **Numbers start anew each time QTmux starts.** In restored history they are therefore not links. QTmux cannot recognize
  older text that a program prints again itself, such as a resumed conversation. That is why the hint says since when the
  number has been in use.

### Question before executable files

What you see in the terminal can come from anywhere. If a click would start a program, QTmux therefore asks
first and shows the full path. Enter cancels.

![Question before an executable file](../images/terminal/open-executable-en.png)

Which files these are depends on the system: on Windows mainly the extension (`.exe`, `.bat`, `.lnk` and
many more), on macOS and Linux the execute permission and certain extensions. The list can't be complete.
Only open what you know.

## Scrolling and searching the history

QTmux remembers up to 10,000 lines per session. Scroll with the mouse wheel or with Shift+PageUp and
Shift+PageDown; Shift+Home and Shift+End jump to the beginning and the end.

**Edit › Find in terminal …** (⌘F / Ctrl+Shift+F) opens the search field in the active pane. Enter jumps to
the next match, Shift+Enter to the previous one, Esc closes it.

![Searching the history](../images/terminal/search-en.png)

Full-screen programs draw their own history; there is nothing for QTmux to scroll there. If needed, try
**Settings › Input & Clipboard › Mouse wheel in full-screen applications**.

**View › Clear screen** (⇧⌘K / Ctrl+Shift+K) tidies up the display. The history is kept.

## A terminal that behaves strangely

After a full-screen program crashes, moving the mouse sometimes writes characters like `35;63;49M` into the
terminal. **View › Reset terminal input** (⇧⌘I / Ctrl+Shift+I) fixes that.

## Shell integration

By itself, QTmux doesn't know when a command in your shell starts and ends. With shell integration, the
shell reports it. This gives you

- a mark when a command finishes in another window,
- the correct state of the session: idle, working or error,
- the correct directory on the tile, also in PowerShell and over SSH.

**Setting it up:**

1. Have QTmux write the scripts. It then names the folder.

   ```sh
   # macOS
   /Applications/QTmux.app/Contents/MacOS/qtmux --install-shell-integration
   # Linux
   ./QTmux-<version>-x86_64.AppImage --install-shell-integration
   ```

   On Windows, run `qtmux.exe --install-shell-integration` from the program folder. There the output
   appears a moment later; the prompt is back immediately.

2. Load the matching file in your shell:

   | Shell | File | Add it to |
   |---|---|---|
   | zsh | `qtmux.zsh` | `~/.zshrc` |
   | bash | `qtmux.bash` | `~/.bashrc` |
   | PowerShell | `qtmux.ps1` | `$PROFILE` |

   ```sh
   # Example for zsh on macOS
   source "$HOME/Library/Application Support/QTmux/shell-integration/qtmux.zsh"
   ```

   The folder is `~/.local/share/QTmux/shell-integration` on Linux and
   `%LOCALAPPDATA%\QTmux\shell-integration` on Windows.

3. Open a new session.

There is no such file for Command Prompt (`cmd`). Repeat step 1 after an update so that the scripts match
the version.

With `qtmux-notify "text"` you send yourself a message from a script: the tile is marked if you are
somewhere else at the time.

---

[Contents](README.md) · back: [Windows, panes and groups](windows.md) · next: [Agents](agents.md)
