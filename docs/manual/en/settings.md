# 7 · Settings

**File › Settings …** (⌘, / Ctrl+,) opens a window of its own. You can keep working next to it.

![Settings, General page](../images/settings/general-en.png)

**Everything applies instantly.** There is no save button. Two exceptions: the port and the bind address of
the MCP server only apply after **Apply**.

## Finding something

Type into the search field at the top (⌘F / Ctrl+F). Click a result to jump to the setting.

![Searching the settings](../images/settings/search-en.png)

## The pages

| Page | Contents |
|---|---|
| General | theme, language, restoring, question before quitting and before closing, Quake mode, sleep |
| Updates | check at startup, installed version, [proxy](updates.md#proxy) |
| Appearance | color schemes for the light and the dark theme |
| Appearance & shell | font, ligatures, rendering, hyperlinks, on Windows the default shell |
| Input & Clipboard | copy, paste, mouse wheel |
| Keyboard shortcuts | see and change the bindings |
| Agents & MCP | [restoring](restore.md), stalls, notifications, [MCP server](mcp.md) |
| Role set, Role permissions | [Roles and hierarchy](roles.md) |
| Connections | [profiles](connections.md#profiles) |
| Secrets Vault | [stored secrets](connections.md#the-secrets-vault) |
| Extensions | loaded plugins |

## Theme and language

Under **General**, choose “Follow System”, “Light” or “Dark”. ⌘D / Ctrl+D or a click on the theme at the
right of the status bar is quicker. The languages are German and English.

## Color schemes

![Color schemes](../images/settings/appearance-en.png)

There is one scheme for the dark theme and one for the light theme. The active one colors the terminal and
the whole interface. **Import …** reads schemes from iTerm2 (`.itermcolors`), Xresources and Ghostty.

## Font

![Appearance and shell](../images/settings/terminal-en.png)

You can choose from fonts with a fixed character width. **Programming ligatures** join characters like `!=`
into one symbol if the font can do it, for example Fira Code. If the display looks wrong, turn off **GPU
glyph atlas**.

## Keyboard shortcuts

![Keyboard shortcuts](../images/settings/shortcuts-en.png)

Click a shortcut and press the new combination. If it is already taken, QTmux tells you by which command.
You can also record up to four combinations in a row, for example ⌘K and then ⌘S. **Default** resets a
single shortcut, **Reset all shortcuts** at the end of the page resets all.

On a Mac, this page writes `Ctrl` for the Command key ⌘ and `Meta` for the Control key ⌃.

## Reset

**Reset** at the top right sets either the current page or everything back to the defaults. Your open windows
and sessions and the Secrets Vault are not touched.

If a reset deletes something you created yourself, QTmux asks first and names it: connection profiles,
imported color schemes, your own shortcuts and your role set template. It always asks before “Reset all
settings …”.

## Export and import

**Import / export** writes your settings to a file, for example for a second computer. Before an import,
QTmux shows what would change. If the file contains connection profiles or imported color schemes, they
replace yours; QTmux names those that would be missing afterwards.

Not in the file: the Secrets Vault, the access token of the MCP server, whether it is active, and your windows. To take windows, projects
and roles along, use a [saved view](restore.md#taking-a-view-to-another-computer). Connection profiles are included, and with them host and user names; keep that in mind before you pass the file on.

---

[Contents](README.md) · back: [Connections](connections.md) · next: [Remote control (MCP)](mcp.md)
