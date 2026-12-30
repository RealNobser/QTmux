# 6 · Connections

Connections run in the same windows and panes as a local shell.

## SSH

**File › New › New SSH Connection …** (⇧⌘S / Ctrl+Shift+S)

![SSH connection](../images/connections/ssh-en.png)

QTmux uses the `ssh` of your system. So your `~/.ssh/config`, your keys, the SSH agent and the list of known
hosts apply as usual. `ssh` asks for a password or passphrase in the terminal.

## Serial

**File › New › New Serial Connection …** (⇧⌘R / Ctrl+Shift+R) connects to a serial port, for example of a
router or a development board. Choose the port and the baud rate.

![Serial connection](../images/connections/serial-en.png)

## Profiles

Save connections you need often as a profile: **File › Manage Connections …** (⇧⌘M / Ctrl+Shift+M), then
**New …**. A profile can also be a local shell in a certain directory.

![Saved profiles](../images/connections/profiles-en.png)

![Editing a profile](../images/connections/profile-en.png)

- **Password (vault)** fills in a password from the Secrets Vault by itself. The vault has to be unlocked
  for that. QTmux sends the password exactly once per connection, so a wrong one doesn't lock your account,
  and only during the login to the computer from the profile. If the connection goes through a
  jump host, you enter all passwords yourself; a note in the terminal tells you so. The same goes if
  ssh accepts a new computer without asking. On Windows,
  QTmux doesn't enter the password; you type it in the terminal.
- **Commands after connect** are sent after the login, as soon as the shell is ready, one line after the
  other. They never go into a question from ssh about the host key, the password or a code. On Windows,
  QTmux can only detect the login if the other computer has the shell integration. Without it, click
  “Send start lines now” after you have logged in.

You can also connect from the command palette: type “Connect” and the name.

After a restart, QTmux sets up SSH connections again. It doesn't enter the password or the commands by
itself in that case.

The trash can deletes a profile after QTmux has asked, giving its name. Each name can be used only once; if
it is taken, the profile can only be saved under another one.

## Transferring files (SFTP)

SSH profiles also have an **SFTP** button.

![The SFTP browser](../images/connections/sftp-en.png)

Double-click opens a folder, ↑ goes up one level. **Download** saves the selected file on your computer,
**Upload …** sends a file to the folder shown. It always handles single files, not whole folders.

The rules above also apply to the password here. You can't type it in the SFTP browser: on Windows and
through a jump host, you therefore need to log in with a key.

> Confirm a computer you have never visited first: connect once by SSH and compare the key there. After that,
> the SFTP browser opens it too. If it reports a different key than before, ask whoever looks after the computer
> before you change anything.

## The Secrets Vault

The vault stores passwords, passphrases and tokens in encrypted form: **File › Secrets Vault …**

![The Secrets Vault](../images/connections/vault-en.png)

The first time, you set a master password.

> **The master password can't be recovered.** If you forget it, the stored secrets are lost.

The trash can deletes a secret after QTmux has asked, giving its name. After that, there is no way to get it
back. If the vault can't be saved, for example because the disk is full, QTmux says so, and what was saved
before still applies.

The vault stays open until you click **Lock** or quit QTmux. The status bar shows “Vault unlocked” or “Vault
locked”. Agents never get at its contents through [remote control](mcp.md).

## Other kinds of connections

Extensions can bring their own kinds of connections. For macOS there is one for CAN bus adapters (PCAN-USB).
Which ones are loaded is shown under **Settings › Extensions**; they then appear in the menu **File › New**.

---

[Contents](README.md) · back: [Restoring](restore.md) · next: [Settings](settings.md)
