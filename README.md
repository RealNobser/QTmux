# QTmux

[![CI](https://github.com/RealNobser/QTmux/actions/workflows/ci.yml/badge.svg)](https://github.com/RealNobser/QTmux/actions/workflows/ci.yml)
![Version](https://img.shields.io/badge/version-1.12.0-blue)
![Plattformen](https://img.shields.io/badge/macOS%20%C2%B7%20Windows%20%C2%B7%20Linux-supported-success)
[![Lizenz](https://img.shields.io/badge/license-Apache--2.0-green)](LICENSE)

**🇩🇪 [Deutsch](#-deutsch)  ·  🇬🇧 [English](#-english)**

A cross-platform multi-AI-agent terminal manager built on Qt · Ein plattformübergreifender
Multi-KI-Agenten-Terminal-Manager auf Qt-Basis.

<p align="center">
  <img src="docs/images/screenshot-dark.png"  width="49%" alt="QTmux — dunkles Design / dark theme">
  <img src="docs/images/screenshot-light.png" width="49%" alt="QTmux — helles Design / light theme">
</p>
<p align="center">
  <img src="docs/images/settings-dark.png" width="72%" alt="Einstellungsfenster / settings window">
</p>

---

<a id="-deutsch"></a>
## 🇩🇪 Deutsch

Ein Terminal-Manager für alle, die **mehrere KI-Agenten gleichzeitig** laufen lassen —
mit einem Terminal-Kern, der auch als ganz normales Terminal taugt. Inspiriert von
[cmux](https://cmux.com/de) (Agenten-Handling, vertikale Tabs, Status-Ringe) und
[Tabby](https://tabby.sh/) (SSH/Serial/Telnet, Split-Panes, Plugins).

Läuft auf **macOS, Windows und Linux**.

### Handbuch

Das **[Handbuch](docs/manual/de/README.md)** erklärt Installation und Bedienung mit Bildern.
Schnelleinstieg: [Einstieg](docs/manual/de/getting-started.md) ·
[Agenten](docs/manual/de/agents.md) · [Wiederherstellung](docs/manual/de/restore.md) ·
[Rollen und Hierarchie](docs/manual/de/roles.md) ·
[Wenn etwas nicht geht](docs/manual/de/troubleshooting.md)

### Was es kann

**Terminal-Kern** — `libvterm` als VT-Parser, eigenes GPU-Rendering über einen
Glyph-Atlas (Scene-Graph/RHI) mit QPainter-Fallback: Programmier-Ligaturen, True-Color,
Faint/Dim, Farb-Emojis, Scrollback mit Soft-Wrap-fähigem Kopieren, Maus- und
Scrollrad-Reporting an Anwendungen, stufenloser Zoom.

**Sessions & Layout** — datengetriebene Sidebar mit Status-Ringen, beliebig
verschachtelte H/V-Split-Panes, Drag-Reorder für Sidebar *und* Panes,
Command-Palette, Broadcast-Eingabe an alle Sessions, Quake-Modus (globaler Hotkey, macOS).

**Exakte Wiederherstellung** *(ab 1.12)* — nach einem Neustart sind Fenster, Panes,
Verzeichnisse und Verlauf wieder da, auf Wunsch auch die Agenten, **jeder mit seinem eigenen
Gespräch**, selbst wenn mehrere im selben Ordner arbeiten. Kam einer nicht exakt zurück, sagt
QTmux es und nennt den Grund ([Handbuch](docs/manual/de/restore.md)).

**KI-Agenten im Blick** — Zustände (arbeitet / wartet / Fehler) aus OSC 133 oder vom Agenten
selbst gemeldet, Benachrichtigungen (OSC 9 / 777), Fortschrittsbalken (OSC 9;4),
Aufmerksamkeits-Puls bei Bell, Hinweis auf stehengebliebene Agenten, Warteschlange für die
nächste Aufgabe. Was Sie gerade tippen, hat Vorrang vor Nachrichten anderer Agenten. Agenten in verschiedenen Sessions können sich **gegenseitig benachrichtigen**
(„fertig", „Frage", „Fehler") — und ein Agent kann QTmux per **MCP fernsteuern**
(siehe [Agenten steuern](#agenten-steuern-mcp)).

**Rollen und Hierarchie** *(in Entwicklung, in keinem Release enthalten)* — Sitzungen gehören
zu Projekten, Projekte zu Familien, und jede Sitzung hat eine Rolle wie Coordinator, Worker,
Reviewer oder Tester. Eine Übersicht zeigt, wer woran arbeitet und was auf Sie wartet; Aufträge
durchlaufen Prüfungen, bevor etwas ausgeliefert wird
([Handbuch](docs/manual/de/roles.md)).

**Verbindungen** — SSH und SFTP über die **System-Clients** im PTY (Auth, `known_hosts`
und Agent-Forwarding funktionieren dadurch einfach), serielle Schnittstellen über
QtSerialPort, Verbindungsprofile mit Login-Scripts und einem verschlüsselten
Secrets-Vault, konfigurierbare Tastenkürzel, importierbare Color-Schemes
(iTerm/Xresources/Ghostty).

**Erweiterbar** — Plugin-SDK mit `QPluginLoader`-Host: Ein Plugin kann ein eigenes
Terminal-Backend beisteuern. Mitgeliefert: **MacPCAN**, das einen CAN-Bus als Terminal
anbindet (gegen echte PCAN-USB-Hardware verifiziert).

**Bleibt aktuell** — QTmux sucht bei jedem Start und danach alle sechs Stunden still nach
neuen Versionen (abschaltbar), auf Wunsch auch über *Hilfe → Nach Updates suchen …*
Manifest und Paket werden mit **Ed25519** und **SHA-256** geprüft, bevor irgendetwas
startet. Ein Klick auf „Beenden und aktualisieren“ ersetzt QTmux, wo das System es zulässt;
ohne diesen Klick wird nie etwas installiert.

Der Update-Server spricht nur TLS 1.3; dafür liegt jedem Paket eine eigene **OpenSSL 3**
bei (ab 1.11.1). *Hilfe → Über QTmux* zeigt, welche Verschlüsselung Qt tatsächlich geladen hat.
Unter macOS erreichen QTmux 1.11.0 und älter den Server nicht mehr: 1.11.1 dort einmal von Hand
aus dem [GitHub-Release](https://github.com/RealNobser/QTmux/releases) installieren. Unter
Windows 10 dürfte dasselbe gelten (nicht geprüft).

**Ohne Fremdabhängigkeiten** — kein vcpkg, kein libssh2 (SSH/SFTP über die System-Programme).
libvterm liegt im Repo, OpenSSL 3 lädt der Bau als gepinntes Paket (SHA-256) und legt es
nur ins App-Paket, alles andere kommt von Qt oder dem System.

### Status

**Funktionsreich und in aktiver Entwicklung.** Die Kernphasen (Terminal-Kern, Sessions &
Layout, Agent-Awareness, SSH/Serial, Plugin-System) sind abgeschlossen; aktuelle Version
**1.12.0** mit Early-Adopter-Installern für **macOS, Windows und Linux**. Siehe [Roadmap](#roadmap).

Der Quelltext hier ist weiter als das letzte Release: **Rollen und Hierarchie** sind im Code, aber
noch nicht ausgeliefert. Alles übrige unter „Was es kann“ steckt im aktuellen Release.

<a id="agenten-steuern-mcp"></a>
### Agenten steuern (MCP)

QTmux bringt einen eingebetteten **MCP-Server** mit (Model Context Protocol, HTTP/JSON-RPC
auf `127.0.0.1:7345`). Damit kann ein KI-Agent die Anwendung fernsteuern — genau das, was
aus einem Terminal-Manager eine **Arbeitsumgebung für mehrere Agenten** macht: Eine
Steuer-Sitzung verteilt Aufgaben an Worker-Sitzungen, liest deren Bildschirme mit und
schiebt mitten in der Arbeit Präzisierungen nach.

Über 40 Werkzeuge decken ab, was man sonst in der Oberfläche klickt: Sessions auflisten,
anlegen, gruppieren und schließen, Text senden, Bildschirm samt Historie lesen, Fenster und
Panes teilen, Verbindungsprofile starten, Design umschalten. Dazu kommen Nachrichten an andere
Agenten, die deren Eingabezeile nicht berühren.

```bash
U=http://127.0.0.1:7345/mcp

# Was läuft gerade?
curl -s -X POST $U -d '{"jsonrpc":"2.0","id":1,"method":"tools/call",
  "params":{"name":"list_sessions","arguments":{}}}'

# Einer Session eine Aufgabe geben
curl -s -X POST $U -d '{"jsonrpc":"2.0","id":2,"method":"tools/call",
  "params":{"name":"send_text","arguments":{"id":8,"text":"Bitte die Tests ausführen"}}}'
```

**Ereignisse statt Abfragen:** Wer nicht dauernd Bildschirme pollen will, abonniert mit
`subscribe_events` und wartet per Long-Poll auf `wait_for_events`. Wichtig zu wissen:
Es kommt nur an, was eine Sitzung **selbst meldet** — QTmux leitet keine Ereignisse aus
Bildschirminhalt oder Prozesszustand ab. Ein Claude-Code-Worker wird ereignisfähig, indem
sein Stop-Hook `qtmux-emit.sh` aufruft. Das Skript und seine Geschwister stecken **im
Programm**: `qtmux --install-shell-integration` schreibt sie an einen stabilen Ort und nennt
die fertige Hook-Zeile (Einzelheiten:
[shell-integration/README.md](shell-integration/README.md)). `subscribe_events` sagt einem
direkt, ob die beobachteten Quellen überhaupt schon je etwas gemeldet haben.

**Zweite Instanz zum Testen:** `QTMUX_MCP_PORT` wählt den Port, `QTMUX_PROFILE` trennt die
komplette Einstellungs-Domain — so probiert man etwas aus, ohne einer produktiv
arbeitenden Instanz in die Quere zu kommen:

```bash
QTMUX_PROFILE=test QTMUX_MCP_PORT=7346 ./build/macos/qtmux.app/Contents/MacOS/qtmux
```

**Sicherheitsgrenze:** Der Server lauscht standardmäßig ausschließlich auf `127.0.0.1`.
Wer ihn im Netzwerk erreichbar machen will (Einstellungen → Agenten & MCP), bekommt
zwingend eine **Token-Pflicht** dazu: Ohne `Authorization: Bearer <token>` antwortet er
mit 401, und ohne gesetztes Token startet er gar nicht erst. Die Verwaltung
des Secrets-Vaults ist bewusst **nicht** über MCP erreichbar; `connect_profile` löst ein
hinterlegtes Passwort intern auf, ohne es je herauszugeben.

Vollständige Werkzeug-Referenz: **[`docs/MCP.md`](docs/MCP.md)**.

### Architektur

- **Terminal-Kern:** `libvterm` (VT-Parser, **mitgeliefert** unter `third_party/libvterm/`) +
  eigener, dependency-freier PTY-Layer (`forkpty` auf Unix, **ConPTY** auf Windows) + eigenes Rendering.
- **UI:** Qt Quick / QML (Qt 6).
- **Backend-Abstraktion `ITerminalBackend`:** lokale Shell, SSH, Serial und Plugin-Backends
  sind austauschbar — Sidebar, Layout und Rendering funktionieren für alle gleich.
- **Lizenz:** [Apache-2.0](LICENSE) für QTmux selbst; Qt unter LGPLv3 (dynamisch
  gelinkt), libvterm MIT, die mitgelieferte OpenSSL 3 Apache-2.0 — Einzelheiten in
  [NOTICE](NOTICE).

### Build

Voraussetzungen: CMake ≥ 3.24, Qt 6.6+ (inkl. **SerialPort**-Modul), ein C++20-Compiler, Ninja.
libvterm ist im Repo enthalten — **kein vcpkg/brew für libvterm nötig**.

```bash
# macOS (Qt + Ninja via Homebrew)
brew install qt ninja cmake

cmake --preset macos
cmake --build --preset macos
ctest --test-dir build/macos --output-on-failure
open build/macos/qtmux.app
```

Linux (GCC/Clang) nutzt denselben Preset-Mechanismus mit System-Qt.

#### Windows (MSVC)

Qt über den offiziellen Online-Installer; das Add-on **„Qt Serial Port"** muss mit
ausgewählt sein (der Installer macht es opt-in). Den Preset-Pfad ggf. an die eigene
Qt-Version anpassen (`CMakePresets.json` → `CMAKE_PREFIX_PATH`). Build in einer
Developer-Shell (`vcvars64`), damit MSVC/Ninja im `PATH` sind:

```bat
cmake --preset windows
cmake --build --preset windows
ctest --test-dir build\windows --output-on-failure
.\build\windows\qtmux.exe
```

`windeployqt` läuft automatisch als Post-Build-Schritt und legt die Qt-DLLs,
QML-Module und Plugins neben `qtmux.exe` — die App startet also ohne manuell
gesetzten `PATH`. (Die Test-Exes brauchen die Qt-`bin` im `PATH`.)

### Installer

Alle drei Installer sind hand-gerollt (bewusst kein CPack) und **nicht beglaubigt**: das DMG
trägt eine eigene Signatur ohne Apple-Notarisierung, MSI und AppImage sind unsigniert.
Early-Adopter-Stand. Für Anwender steht die Installation im
[Handbuch](docs/manual/de/getting-started.md).

| Plattform | Befehl | Ergebnis |
|---|---|---|
| macOS | [`installer/build-dmg.sh`](installer/build-dmg.sh) `1.12.0` | `dist/QTmux-1.12.0-macos.dmg` |
| Windows | [`installer\build-msi.ps1`](installer/build-msi.ps1) `-Version 1.12.0` | `dist\QTmux-1.12.0-win64.msi` (+ portables ZIP) |
| Linux | [`installer/build-appimage.sh`](installer/build-appimage.sh) `1.12.0` | `dist/QTmux-1.12.0-x86_64.AppImage` |

**macOS (DMG):** Release-Build → `macdeployqt` → Signatur mit eigener Identität → `diskutil image`.
Nicht notarisiert: Wurde das DMG per Browser geladen, lässt sich QTmux beim ersten Start erst
über Systemeinstellungen › Datenschutz & Sicherheit › „Dennoch öffnen" starten (seit macOS 15
hilft Rechtsklick → „Öffnen" nicht mehr), alternativ
`xattr -dr com.apple.quarantine /Applications/QTmux.app`. Updates über den eingebauten
Update-Dialog sind davon nicht betroffen — sie tragen keine Quarantäne. Läuft aus dem Zielverzeichnis
bereits eine Instanz, lenkt `QTMUX_BUILD_DIR` den Build um.

**Windows (MSI):** braucht die **freie** WiX-CLI als dotnet-Tool:

```powershell
dotnet tool install --global wix --version 5.0.2   # v6/v7 verlangen die OSMF-Fee
wix extension add -g WixToolset.UI.wixext/5.0.2     # optional (Assistent-UI)
```

WiX-Quelle: [`installer/QTmux.wxs`](installer/QTmux.wxs) (Installation nach
`Programme\QTmux` + Startmenü-Verknüpfung; Deinstallation über „Apps & Features").
Da unsigniert, warnt SmartScreen beim ersten Start („Weitere Informationen → Trotzdem ausführen").

**Linux (AppImage):** Standard-Qt-Toolchain `linuxdeploy` + `linuxdeploy-plugin-qt`.
Die CI baut das AppImage bei jedem Push; Release-Images hängen als Asset am jeweiligen GitHub-Release.

### Roadmap

Die Kernphasen (0–5) und die exakte Wiederherstellung sind abgeschlossen; Phase 6 (Distribution)
ist weit fortgeschritten, Rollen und Hierarchie sind in Arbeit.

- [x] **Phase 0 — Gerüst** — CMake/Presets, Qt-Quick-Shell; libvterm mitgeliefert
- [x] **Phase 1 — Terminal-Kern** — libvterm + **eigener, dependency-freier PTY-Layer**
  (`forkpty` / **ConPTY**) + **GPU-Glyph-Atlas** (Scene-Graph/RHI, mit QPainter-Fallback).
  Scrollback, Programmier-Ligaturen, True-Color/Faint, Zoom, Copy/Paste, Maus-/Scrollrad-Reporting
- [x] **Phase 2 — Sessions & Layout** — datengetriebene Sidebar, verschachtelte H/V-Split-Panes,
  Drag-Reorder (Sidebar + Panes), Command-Palette, Einstellungen, Broadcast-Input, Quake-Modus
- [x] **Phase 3 — Agent-Awareness** — OSC 133 / 9 / 9;4 (Status-Ringe, Notifications,
  Fortschrittsanzeige), Inter-Agenten-Benachrichtigung + eingebettete **MCP**-Steuerschnittstelle
- [x] **Phase 4 — SSH & Serial** — System-`ssh`/`sftp` im PTY, QtSerialPort, Connection-Manager
  (Profile), Login-Scripts, verschlüsselter Secrets-Vault, konfigurierbare Hotkeys, Color-Schemes
- [x] **Phase 5 — Plugin-System** — SDK + `QPluginLoader`-Host; **MacPCAN** als erstes echtes
  Plugin (CAN-Bus als Terminal-Backend, gegen echte PCAN-USB-Hardware verifiziert)
- [ ] **Phase 6 — Politur & Distribution** *(in Arbeit)* — Installer für **alle drei Plattformen**
  (DMG / MSI / AppImage), CI-Matrix (macOS/Windows/Linux) und Online-Update ✅; **offen:**
  Notarisierung (macOS) und Signierung (Windows)
- [x] **Exakte Wiederherstellung** — jeder Agent kommt nach einem Neustart mit seinem Gespräch
  zurück, mit Bericht und laufendem Speichern (1.12)
- [ ] **Rollen und Hierarchie** *(in Arbeit)* — Projekte, Familien, Rollen, Rechte, Aufträge und
  Übersicht sind im Code; **offen:** erstes Release

---

<a id="-english"></a>
## 🇬🇧 English

A terminal manager for anyone running **several AI agents at once** — with a terminal core
solid enough to be your everyday terminal. Inspired by [cmux](https://cmux.com/de) (agent
handling, vertical tabs, status rings) and [Tabby](https://tabby.sh/) (SSH/serial/telnet,
split panes, plugins).

Runs on **macOS, Windows and Linux**.

### Manual

The **[manual](docs/manual/en/README.md)** explains installation and use with pictures.
Quick links: [Getting started](docs/manual/en/getting-started.md) ·
[Agents](docs/manual/en/agents.md) · [Restoring](docs/manual/en/restore.md) ·
[Roles and hierarchy](docs/manual/en/roles.md) ·
[When something doesn't work](docs/manual/en/troubleshooting.md)

### What it does

**Terminal core** — `libvterm` as the VT parser plus custom GPU rendering via a glyph atlas
(scene graph / RHI) with a QPainter fallback: programming ligatures, true color, faint/dim,
color emoji, scrollback with soft-wrap-aware copying, mouse and wheel reporting to
applications, smooth zoom.

**Sessions & layout** — data-driven sidebar with status rings, arbitrarily nested H/V split
panes, drag-reorder for both sidebar *and* panes, command palette, broadcast input to all
sessions, and Quake mode (global hotkey, macOS).

**Exact restore** *(since 1.12)* — after a restart, windows, panes, directories and history
are back and, if you like, so are the agents, **each with its own conversation**, even when
several work in the same folder. If one didn't come back exactly, QTmux says so and gives the
reason ([manual](docs/manual/en/restore.md)).

**Agents at a glance** — states (working / waiting / error) from OSC 133 or reported by the
agent itself, notifications (OSC 9 / 777), progress bars (OSC 9;4), attention pulse on bell,
a notice for stalled agents, a queue for the next task. What you are typing takes precedence
over messages from other agents. Agents in
different sessions can **notify each other** ("done", "question", "error") — and an agent
can **drive QTmux over MCP** (see [Driving agents](#driving-agents-mcp)).

**Roles and hierarchy** *(in development, not part of any release)* — sessions belong to
projects, projects to families, and every session has a role such as Coordinator, Worker,
Reviewer or Tester. An overview shows who is working on what and what is waiting for you; tasks
pass through checks before anything ships ([manual](docs/manual/en/roles.md)).

**Connections** — SSH and SFTP through the **system clients** inside a PTY (so auth,
`known_hosts` and agent forwarding simply work), serial ports via QtSerialPort, connection
profiles with login scripts and an encrypted secrets vault, configurable shortcuts, and
importable color schemes (iTerm/Xresources/Ghostty).

**Extensible** — a plugin SDK with a `QPluginLoader` host: a plugin can contribute its own
terminal backend. Shipped example: **MacPCAN**, which attaches a CAN bus as a terminal
(verified against real PCAN-USB hardware).

**Stays current** — QTmux quietly checks for new versions at every startup and every six hours
after that (can be turned off), and on demand via *Help → Check for Updates …* Manifest and
package are verified with **Ed25519** and **SHA-256** before anything is launched. One click on
“Quit and update” replaces QTmux where the system allows it; without that click, nothing is
ever installed.

The update server speaks TLS 1.3 only; every package therefore ships its own **OpenSSL 3**
(since 1.11.1). *Help → About QTmux* shows which encryption Qt actually loaded.
On macOS, QTmux 1.11.0 and older can no longer reach the server: install 1.11.1 there once by
hand from the [GitHub release](https://github.com/RealNobser/QTmux/releases). The same
probably applies on Windows 10 (not tested).

**No third-party dependencies** — no vcpkg, no libssh2 (SSH/SFTP through the system programs).
libvterm lives in the repo, the build fetches OpenSSL 3 as a pinned package (SHA-256) and puts
it into the app package only, everything else comes from Qt or the system.

### Status

**Feature-rich and under active development.** The core phases (terminal core, sessions &
layout, agent awareness, SSH/serial, plugin system) are complete; the current version is
**1.12.0** with early-adopter installers for **macOS, Windows and Linux**. See the [Roadmap](#roadmap-1).

The source here is ahead of the latest release: **roles and hierarchy** are in the code but have not
been released yet. Everything else under “What it does” is in the current release.

<a id="driving-agents-mcp"></a>
### Driving agents (MCP)

QTmux embeds an **MCP server** (Model Context Protocol, HTTP/JSON-RPC on
`127.0.0.1:7345`), letting an AI agent drive the application. That is what turns a terminal
manager into a **workspace for multiple agents**: one controller session hands out tasks to
worker sessions, reads their screens, and refines instructions mid-flight.

More than 40 tools cover what you would otherwise click in the UI: list, create, group and
close sessions, send text, read the screen including history, split windows and panes, launch
connection profiles, switch the theme. There are also messages to other agents that don't touch
their input line.

```bash
U=http://127.0.0.1:7345/mcp

# What is running?
curl -s -X POST $U -d '{"jsonrpc":"2.0","id":1,"method":"tools/call",
  "params":{"name":"list_sessions","arguments":{}}}'

# Hand a task to a session
curl -s -X POST $U -d '{"jsonrpc":"2.0","id":2,"method":"tools/call",
  "params":{"name":"send_text","arguments":{"id":8,"text":"Please run the tests"}}}'
```

**Events instead of polling:** rather than polling screens, subscribe via
`subscribe_events` and wait with the `wait_for_events` long poll. One thing to know: only
what a session **reports itself** ever arrives — QTmux infers no events from screen content
or process state. A Claude Code worker becomes event-capable by pointing its Stop hook at
`qtmux-emit.sh`. That script and its siblings ship **inside the binary**:
`qtmux --install-shell-integration` writes them to a stable location and prints the ready-made
hook line (details: [shell-integration/README.md](shell-integration/README.md)).
`subscribe_events` tells you upfront whether the sources you are watching have ever reported
anything.

**A second instance for testing:** `QTMUX_MCP_PORT` picks the port and `QTMUX_PROFILE`
separates the entire settings domain, so you can experiment without disturbing an instance
someone is working in:

```bash
QTMUX_PROFILE=test QTMUX_MCP_PORT=7346 ./build/macos/qtmux.app/Contents/MacOS/qtmux
```

**Security boundary:** by default the server binds to `127.0.0.1` only. Making it
reachable over the network (Settings → Agents & MCP) always comes with a **mandatory
token**: without `Authorization: Bearer <token>` it replies 401, and with no token set it
refuses to start at all. Managing the secrets vault is
deliberately **not** exposed over MCP; `connect_profile` resolves a stored password
internally and never hands it out.

Full tool reference: **[`docs/MCP.md`](docs/MCP.md)**.

### Architecture

- **Terminal core:** `libvterm` (VT parser, **vendored** under `third_party/libvterm/`) +
  a custom, dependency-free PTY layer (`forkpty` on Unix, **ConPTY** on Windows) + custom rendering.
- **UI:** Qt Quick / QML (Qt 6).
- **`ITerminalBackend` abstraction:** local shell, SSH, serial and plugin backends are
  interchangeable — sidebar, layout and rendering work the same for all of them.
- **License:** [Apache-2.0](LICENSE) for QTmux itself; Qt under LGPLv3 (dynamically
  linked), libvterm MIT, the bundled OpenSSL 3 Apache-2.0 — details in [NOTICE](NOTICE).

### Building

Requirements: CMake ≥ 3.24, Qt 6.6+ (incl. the **SerialPort** module), a C++20 compiler, Ninja.
libvterm is bundled in the repo — **no vcpkg/brew needed for libvterm**.

```bash
# macOS (Qt + Ninja via Homebrew)
brew install qt ninja cmake

cmake --preset macos
cmake --build --preset macos
ctest --test-dir build/macos --output-on-failure
open build/macos/qtmux.app
```

Linux (GCC/Clang) uses the same preset mechanism with the system Qt.

#### Windows (MSVC)

Install Qt via the official online installer; the **"Qt Serial Port"** add-on must be
selected (the installer makes it opt-in). Adjust the preset path to your Qt version if
needed (`CMakePresets.json` → `CMAKE_PREFIX_PATH`). Build from a developer shell
(`vcvars64`) so MSVC/Ninja are on the `PATH`:

```bat
cmake --preset windows
cmake --build --preset windows
ctest --test-dir build\windows --output-on-failure
.\build\windows\qtmux.exe
```

`windeployqt` runs automatically as a post-build step and places the Qt DLLs, QML modules
and plugins next to `qtmux.exe` — so the app starts without a manually set `PATH`. (The test
executables do need Qt's `bin` on the `PATH`.)

### Installers

All three installers are hand-rolled (deliberately no CPack) and **not certified**: the DMG
carries a self-issued signature without Apple notarization, the MSI and the AppImage are
unsigned. Early-adopter state. For users, installation is described in the
[manual](docs/manual/en/getting-started.md).

| Platform | Command | Output |
|---|---|---|
| macOS | [`installer/build-dmg.sh`](installer/build-dmg.sh) `1.12.0` | `dist/QTmux-1.12.0-macos.dmg` |
| Windows | [`installer\build-msi.ps1`](installer/build-msi.ps1) `-Version 1.12.0` | `dist\QTmux-1.12.0-win64.msi` (+ portable ZIP) |
| Linux | [`installer/build-appimage.sh`](installer/build-appimage.sh) `1.12.0` | `dist/QTmux-1.12.0-x86_64.AppImage` |

**macOS (DMG):** release build → `macdeployqt` → signing with a self-issued identity →
`diskutil image`. Not notarized: if the DMG was downloaded with a browser, the first launch needs
System Settings › Privacy & Security › "Open Anyway" (since macOS 15, right-click → "Open"
no longer helps), or `xattr -dr com.apple.quarantine /Applications/QTmux.app`. Updates
through the built-in update dialog are not affected — they carry no quarantine. If an instance is already running
from the target build directory, `QTMUX_BUILD_DIR` redirects the build.

**Windows (MSI):** requires the **free** WiX CLI as a dotnet tool:

```powershell
dotnet tool install --global wix --version 5.0.2   # v6/v7 require the OSMF fee
wix extension add -g WixToolset.UI.wixext/5.0.2     # optional (wizard UI)
```

WiX source: [`installer/QTmux.wxs`](installer/QTmux.wxs) (installs to `Program Files\QTmux`
+ Start-menu shortcut; uninstall via "Apps & Features"). Being unsigned, SmartScreen warns
on first launch ("More info → Run anyway").

**Linux (AppImage):** the standard Qt toolchain `linuxdeploy` + `linuxdeploy-plugin-qt`.
CI builds the AppImage on every push; release images are attached as assets to the corresponding GitHub release.

### Roadmap

The core phases (0–5) and exact restore are complete; phase 6 (distribution) is well advanced,
and roles and hierarchy are in progress.

- [x] **Phase 0 — Scaffold** — CMake/presets, Qt Quick shell; libvterm vendored
- [x] **Phase 1 — Terminal core** — libvterm + **custom, dependency-free PTY layer**
  (`forkpty` / **ConPTY**) + **GPU glyph atlas** (scene graph / RHI, with a QPainter fallback).
  Scrollback, programming ligatures, true-color/faint, zoom, copy/paste, mouse/wheel reporting
- [x] **Phase 2 — Sessions & layout** — data-driven sidebar, nested H/V split panes,
  drag-reorder (sidebar + panes), command palette, settings, broadcast input, Quake mode
- [x] **Phase 3 — Agent awareness** — OSC 133 / 9 / 9;4 (status rings, notifications,
  progress display), inter-agent notification + an embedded **MCP** control interface
- [x] **Phase 4 — SSH & serial** — system `ssh`/`sftp` in a PTY, QtSerialPort, connection manager
  (profiles), login scripts, encrypted secrets vault, configurable hotkeys, color schemes
- [x] **Phase 5 — Plugin system** — SDK + `QPluginLoader` host; **MacPCAN** as the first real
  plugin (CAN bus as a terminal backend, verified against real PCAN-USB hardware)
- [ ] **Phase 6 — Polish & distribution** *(in progress)* — installers for **all three platforms**
  (DMG / MSI / AppImage), CI matrix (macOS/Windows/Linux) and online update ✅; **open:**
  notarization (macOS) and signing (Windows)
- [x] **Exact restore** — after a restart every agent comes back with its own conversation, with a
  report and continuous saving (1.12)
- [ ] **Roles and hierarchy** *(in progress)* — projects, families, roles, permissions, tasks and the
  overview are in the code; **open:** first release
