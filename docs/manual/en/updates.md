# 9 · Staying up to date

## The notice

QTmux quietly looks for a new version at every start and every six hours after that. If there is one, a
notice appears at the top right. No window opens.

![Notice of an update](../images/updates/hint-en.png)

To check by hand, use **Help › Check for Updates …**

## The steps

```mermaid
flowchart LR
  A["Notice"] --> B["View update"] --> C["Download"] --> D["Verify"] --> E["Quit and update"]
  E --> F["QTmux restarts"]
```

1. **View.** Click the notice to see what is new. “Later” closes the dialog. After “Skip this version”, the
   quiet check no longer announces that version; you still see it when you check by hand.

   ![Update available](../images/updates/available-en.png)

2. **Download.** The package goes to the Downloads folder under `QTmux-Updates`. You can carry on working.
   QTmux then checks where it comes from and that it is intact; if something is wrong, the file is
   discarded.

3. **Quit and update.** All sessions are closed and QTmux replaces itself. There is no further question; the
   dialog names the number of running sessions.

   ![Ready to install](../images/updates/ready-en.png)

The version number and the news in the pictures are examples.

| System | What happens during the update |
|---|---|
| macOS | QTmux replaces itself and restarts |
| Windows (MSI) | The installation runs without further questions; Windows asks for administrator permission |
| Windows (portable ZIP) | Please do it by hand: unpack the new ZIP |
| Linux (AppImage) | The file is replaced; start QTmux again yourself afterwards |

If QTmux can't replace itself, for example because it is in a protected folder, the dialog lists the steps to
do by hand.

**Before the update:** finish whatever must not be interrupted. Windows and agents come back as after every
restart; see [Restoring](restore.md).

## Turning off the automatic check

**Settings › Updates › Check for updates automatically at startup.** There you also see the installed version
and can allow a skipped one again.

![Settings for updates](../images/updates/settings-en.png)

## Proxy

On a company network, “System” is usually right. Otherwise choose “Manual” and enter the type, server and
port. If the proxy requires you to sign in, QTmux asks. The password is never saved, at most remembered until
you quit.

## Very old versions on macOS

On macOS, QTmux 1.11.0 and older can no longer reach the update server. Download the current DMG once from the
[releases page](https://github.com/RealNobser/QTmux/releases); after that it works by itself again. The same
probably applies on Windows 10; this has not been tested.

---

[Contents](README.md) · back: [Remote control (MCP)](mcp.md) · next: [Roles and hierarchy](roles.md)
