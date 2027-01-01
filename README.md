# QTmux

[![CI](https://github.com/RealNobser/QTmux/actions/workflows/ci.yml/badge.svg)](https://github.com/RealNobser/QTmux/actions/workflows/ci.yml)
![Version](https://img.shields.io/badge/version-1.14.3-blue)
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

**Sessions & Layout** — Sidebar mit Status-Ringen, beliebig verschachtelte H/V-Split-Panes,
Drag-Reorder für Sidebar *und* Panes, Command-Palette, Broadcast-Eingabe an alle Sessions,
Quake-Modus (globaler Hotkey, macOS).

**Wiederherstellung** — nach einem Neustart sind Fenster, Panes, Verzeichnisse und Verlauf wieder
da, auf Wunsch auch die Agenten. Kennt QTmux die Kennung eines Gesprächs, kommt der Agent mit
genau diesem zurück, auch wenn mehrere im selben Ordner arbeiten; für Claude Code meldet sie
unter macOS und Linux ein mitgelieferter Hook. Kam ein Agent nicht exakt zurück, sagt
QTmux es und nennt den Grund. Eine ganze Zusammenstellung aus Fenstern, Agenten und Projekten lässt sich
als **Sicht** speichern, später wiederherstellen und als Datei auf einen anderen Rechner mitnehmen *(ab 1.14.0)*
([Handbuch](docs/manual/de/restore.md)).

**KI-Agenten im Blick** — Zustände (arbeitet / wartet / Fehler) aus OSC 133 oder vom Agenten
selbst gemeldet, Benachrichtigungen (OSC 9 / 777), Fortschrittsbalken (OSC 9;4),
Aufmerksamkeits-Puls bei Bell, Hinweis auf stehengebliebene Agenten, Warteschlange für die
nächste Aufgabe. Was Sie gerade tippen, hat Vorrang vor Nachrichten anderer Agenten. Agenten in
verschiedenen Sessions können sich **gegenseitig benachrichtigen** („fertig“, „Frage“,
„Fehler“) — und ein Agent kann QTmux per **MCP fernsteuern**
(siehe [Agenten steuern](#agenten-steuern-mcp)).

**Rollen und Hierarchie** *(ab 1.13.0)* — Sitzungen gehören zu Projekten, Projekte
zu Familien, und jede Sitzung hat eine Rolle wie Coordinator, Worker, Reviewer oder Tester. Eine
Übersicht zeigt, wer woran arbeitet und was auf Sie wartet; Aufträge durchlaufen Prüfungen, bevor
etwas ausgeliefert wird ([Handbuch](docs/manual/de/roles.md)).

**Verbindungen** — SSH und SFTP über die **System-Clients** im PTY (Auth, `known_hosts`
und Agent-Forwarding funktionieren dadurch einfach), serielle Schnittstellen über
QtSerialPort, Verbindungsprofile mit Login-Scripts und einem verschlüsselten
Secrets-Vault, konfigurierbare Tastenkürzel, importierbare Color-Schemes
(iTerm/Xresources/Ghostty).

**Erweiterbar** — Plugin-SDK mit `QPluginLoader`-Host: Ein Plugin kann ein eigenes
Terminal-Backend beisteuern. Im macOS-Paket enthalten: **MacPCAN**, das einen CAN-Bus als Terminal
anbindet (gegen echte PCAN-USB-Hardware verifiziert). `plugins/echo` ist eine Kopiervorlage für
eigene Plugins.

**Bleibt aktuell** — QTmux sucht bei jedem Start und danach alle sechs Stunden still nach
neuen Versionen (abschaltbar), auf Wunsch auch über *Hilfe → Nach Updates suchen …*
Manifest und Paket werden mit **Ed25519** und **SHA-256** geprüft, bevor irgendetwas
startet. Ein Klick auf „Beenden und aktualisieren“ ersetzt QTmux, wo das System es zulässt;
ohne diesen Klick wird nie etwas installiert. Der Update-Server spricht nur TLS 1.3; dafür liegt
jedem Paket eine eigene **OpenSSL 3** bei.

**Kaum Fremdabhängigkeiten** — kein vcpkg, kein libssh2 (SSH/SFTP über die System-Programme).
libvterm liegt im Repo, OpenSSL 3 lädt der Bau als gepinntes Paket (SHA-256), alles andere kommt
von Qt oder dem System.

### Status

Aktuelles Release: **1.14.3** für **macOS** (ab 13, Apple Silicon), **Windows** (x64) und **Linux**
(x86_64), zu laden auf der [Release-Seite](https://github.com/RealNobser/QTmux/releases).

Wer unter macOS noch 1.11.0 oder älter nutzt, installiert das aktuelle DMG einmal von Hand: Diese
Fassungen erreichen den Update-Server nicht mehr.

<a id="agenten-steuern-mcp"></a>
### Agenten steuern (MCP)

QTmux bringt einen eingebetteten **MCP-Server** mit (Model Context Protocol, HTTP/JSON-RPC
auf `127.0.0.1:7345`). Damit kann ein KI-Agent die Anwendung fernsteuern — genau das, was
aus einem Terminal-Manager eine **Arbeitsumgebung für mehrere Agenten** macht: Eine
Steuer-Sitzung verteilt Aufgaben an Worker-Sitzungen, liest deren Bildschirme mit und
schiebt mitten in der Arbeit Präzisierungen nach.

Die Werkzeuge decken ab, was man sonst in der Oberfläche klickt: Sessions auflisten, anlegen,
gruppieren und schließen, Text senden, Bildschirm samt Historie lesen, Fenster und Panes teilen,
Verbindungsprofile starten, Design umschalten. Dazu kommen Nachrichten an andere Agenten, die
deren Eingabezeile nicht berühren.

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
`subscribe_events` und wartet mit `wait_for_events` (Long-Poll) oder, bei Clients mit MCP-Tasks,
mit `await_events`. Wichtig zu wissen: Es kommt nur an, was eine Sitzung **selbst meldet** —
QTmux leitet keine Ereignisse aus Bildschirminhalt oder Prozesszustand ab. Ein Claude-Code-Worker
wird ereignisfähig, indem sein Stop-Hook `qtmux-emit.sh` aufruft. Das Skript und seine Geschwister
stecken **im Programm**: `qtmux --install-shell-integration` schreibt sie an einen stabilen Ort und
nennt die fertige Hook-Zeile (Einzelheiten:
[shell-integration/README.md](shell-integration/README.md)). `subscribe_events` sagt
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
  eigener PTY-Layer ohne Abhängigkeiten (`forkpty` auf Unix, **ConPTY** auf Windows) + eigenes
  Rendering (GPU-Glyph-Atlas).
- **UI:** Qt Quick / QML (Qt 6).
- **Backend-Abstraktion `ITerminalBackend`:** lokale Shell, SSH, Serial und Plugin-Backends
  sind austauschbar — Sidebar, Layout und Rendering funktionieren für alle gleich.
- **Lizenz:** [Apache-2.0](LICENSE) für QTmux selbst; Qt unter LGPLv3 (dynamisch
  gelinkt), libvterm MIT, die mitgelieferte OpenSSL 3 Apache-2.0. Das macOS-Paket enthält für das
  CAN-Plugin die Bibliothek [PCBUSB 0.13 von MacCAN](https://github.com/mac-can/PCBUSB-Library/releases/tag/v0.13)
  (UV Software, eigene EULA). Einzelheiten in [NOTICE](NOTICE).

### Build

Voraussetzungen: CMake ≥ 3.24, Ninja, ein C++20-Compiler und Qt ab 6.6 mit den Modulen
**Serial Port** und **Shader Tools**. CI und Pakete nutzen Qt 6.10.3. libvterm ist im Repo
enthalten. Beim ersten Konfigurieren lädt CMake das OpenSSL-Paket (macOS, Windows x64, Linux x86_64);
ohne Netz oder auf anderen Architekturen schaltet `-DQTMUX_BUNDLE_OPENSSL=OFF` das ab. Das CAN-Plugin
entsteht nur unter macOS und nur, wenn CMake die Bibliothek PCBUSB findet (`QTMUX_PCBUSB_DIR`).

```bash
# macOS (Qt + Ninja via Homebrew)
brew install qt ninja cmake

cmake --preset macos
cmake --build --preset macos
ctest --test-dir build/macos --output-on-failure
open build/macos/qtmux.app
```

Linux (GCC/Clang): dieselben Schritte mit dem Preset `linux`. Ist das Qt des Systems älter als 6.6,
nennen Sie ein anderes mit `-DCMAKE_PREFIX_PATH=<Qt-Verzeichnis>`.

#### Windows (MSVC)

Visual Studio 2022 und Qt (`msvc2022_64`) über den Online-Installer; **„Qt Serial Port“** und
**„Qt Shader Tools“** müssen dort eigens ausgewählt werden. Das Preset sucht Qt unter
`C:\Qt\6.10.3` und `C:\Qt\6.11.1`; einen anderen Ort nennt die Umgebungsvariable
`QTMUX_QT_PREFIX`. Gebaut wird in einer Developer-Shell (`vcvars64`):

```bat
set QTMUX_QT_PREFIX=C:/Qt/6.10.3/msvc2022_64
cmake --preset windows
cmake --build --preset windows
set PATH=C:\Qt\6.10.3\msvc2022_64\bin;%PATH%
ctest --test-dir build\windows --output-on-failure
.\build\windows\qtmux.exe
```

`windeployqt` läuft als Post-Build-Schritt und legt Qt neben `qtmux.exe`; nur die Tests brauchen
die Qt-`bin` im `PATH`.

### Installer

Je Plattform baut ein eigenes Skript das Paket (bewusst kein CPack); alle drei brauchen Python 3 für
die Prüfung am fertigen Paket. Die Pakete sind **nicht beglaubigt**: Das DMG der Releases trägt eine
selbst ausgestellte Signatur ohne Apple-Notarisierung, MSI und AppImage sind unsigniert.
Für Anwender steht die Installation im [Handbuch](docs/manual/de/getting-started.md).

| Plattform | Befehl | Ergebnis |
|---|---|---|
| macOS | [`installer/build-dmg.sh`](installer/build-dmg.sh) `1.14.3` | `dist/QTmux-1.14.3-macos.dmg` |
| Windows | [`installer\build-msi.ps1`](installer/build-msi.ps1) `-Version 1.14.3` | `dist\QTmux-1.14.3-win64.msi` (+ portables ZIP) |
| Linux | [`installer/build-appimage.sh`](installer/build-appimage.sh) `1.14.3` | `dist/QTmux-1.14.3-x86_64.AppImage` |

**macOS (DMG):** braucht das offizielle Qt in der Version der CI (6.10.3), nicht das aus Homebrew:

```bash
QTMUX_QT_MAC=<Qt-Verzeichnis>/6.10.3/macos installer/build-dmg.sh <Version>
```

Ohne eigenen Signaturschlüssel signiert das Skript ad hoc und sagt es. Läuft aus `build/macos-release`
gerade eine Instanz, lenkt `QTMUX_BUILD_DIR` den Bau um.

Wurde das DMG per Browser geladen, lässt sich QTmux beim ersten Mal erst über Systemeinstellungen ›
Datenschutz & Sicherheit › „Dennoch öffnen“ starten, alternativ nach
`xattr -dr com.apple.quarantine /Applications/QTmux.app`. Updates aus QTmux heraus sind davon nicht
betroffen.

**Windows (MSI):** braucht die **freie** WiX-CLI als dotnet-Tool:

```powershell
dotnet tool install --global wix --version 5.0.2   # v6/v7 verlangen die OSMF-Fee
```

WiX-Quelle: [`installer/QTmux.wxs`](installer/QTmux.wxs) (Installation nach
`Programme\QTmux` + Startmenü-Verknüpfung; Deinstallation über „Apps & Features").
Da unsigniert, warnt SmartScreen beim ersten Start („Weitere Informationen → Trotzdem ausführen").

**Linux (AppImage):** Standard-Qt-Toolchain `linuxdeploy` + `linuxdeploy-plugin-qt`.
Die CI baut das AppImage bei jedem Push; Release-Images hängen als Asset am jeweiligen GitHub-Release.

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

**Sessions & layout** — sidebar with status rings, arbitrarily nested H/V split panes,
drag-reorder for both sidebar *and* panes, command palette, broadcast input to all sessions,
Quake mode (global hotkey, macOS).

**Restoring** — after a restart, windows, panes, directories and history are back and, if you
like, so are the agents. If QTmux knows the ID of a conversation, the agent comes back with exactly
that one, even when several work in the same folder; on macOS and Linux, a bundled hook reports it
for Claude Code. If an agent didn't come back exactly, QTmux says so and gives the reason.
You can save a whole set of windows, agents and projects as a **view**, restore it later and take it to another
computer as a file *(from 1.14.0 on)* ([manual](docs/manual/en/restore.md)).

**Agents at a glance** — states (working / waiting / error) from OSC 133 or reported by the
agent itself, notifications (OSC 9 / 777), progress bars (OSC 9;4), attention pulse on bell,
a notice for stalled agents, a queue for the next task. What you are typing takes precedence
over messages from other agents. Agents in different sessions can **notify each other** ("done",
"question", "error") — and an agent can **drive QTmux over MCP**
(see [Driving agents](#driving-agents-mcp)).

**Roles and hierarchy** *(from 1.13.0 on)* — sessions belong to projects, projects to
families, and every session has a role such as Coordinator, Worker, Reviewer or Tester. An overview
shows who is working on what and what is waiting for you; tasks pass through checks before anything
ships ([manual](docs/manual/en/roles.md)).

**Connections** — SSH and SFTP through the **system clients** inside a PTY (so auth,
`known_hosts` and agent forwarding simply work), serial ports via QtSerialPort, connection
profiles with login scripts and an encrypted secrets vault, configurable shortcuts, and
importable color schemes (iTerm/Xresources/Ghostty).

**Extensible** — a plugin SDK with a `QPluginLoader` host: a plugin can contribute its own
terminal backend. Included in the macOS package: **MacPCAN**, which attaches a CAN bus as a terminal
(verified against real PCAN-USB hardware). `plugins/echo` is a template for your own plugins.

**Stays current** — QTmux quietly checks for new versions at every startup and every six hours
after that (can be turned off), and on demand via *Help → Check for Updates …* Manifest and
package are verified with **Ed25519** and **SHA-256** before anything is launched. One click on
“Quit and update” replaces QTmux where the system allows it; without that click, nothing is
ever installed. The update server speaks TLS 1.3 only; every package therefore ships its own
**OpenSSL 3**.

**Few third-party dependencies** — no vcpkg, no libssh2 (SSH/SFTP through the system programs).
libvterm lives in the repo, the build fetches OpenSSL 3 as a pinned package (SHA-256), everything
else comes from Qt or the system.

### Status

Current release: **1.14.3** for **macOS** (13 or later, Apple silicon), **Windows** (x64) and
**Linux** (x86_64), available on the [release page](https://github.com/RealNobser/QTmux/releases).

If you still run 1.11.0 or older on macOS, install the current DMG once by hand: those versions can
no longer reach the update server.

<a id="driving-agents-mcp"></a>
### Driving agents (MCP)

QTmux embeds an **MCP server** (Model Context Protocol, HTTP/JSON-RPC on
`127.0.0.1:7345`), letting an AI agent drive the application. That is what turns a terminal
manager into a **workspace for multiple agents**: one controller session hands out tasks to
worker sessions, reads their screens, and refines instructions mid-flight.

The tools cover what you would otherwise click in the UI: list, create, group and close sessions,
send text, read the screen including history, split windows and panes, launch connection profiles,
switch the theme. There are also messages to other agents that don't touch their input line.

```bash
U=http://127.0.0.1:7345/mcp

# What is running?
curl -s -X POST $U -d '{"jsonrpc":"2.0","id":1,"method":"tools/call",
  "params":{"name":"list_sessions","arguments":{}}}'

# Hand a task to a session
curl -s -X POST $U -d '{"jsonrpc":"2.0","id":2,"method":"tools/call",
  "params":{"name":"send_text","arguments":{"id":8,"text":"Please run the tests"}}}'
```

**Events instead of polling:** rather than polling screens, subscribe via `subscribe_events` and
wait with `wait_for_events` (long poll) or, in clients with MCP tasks, with `await_events`. One
thing to know: only what a session **reports itself** ever arrives — QTmux infers no events from
screen content or process state. A Claude Code worker becomes event-capable by pointing its Stop
hook at `qtmux-emit.sh`. That script and its siblings ship **inside the binary**:
`qtmux --install-shell-integration` writes them to a stable location and prints the ready-made
hook line (details, in German: [shell-integration/README.md](shell-integration/README.md)).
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

Full tool reference (in German): **[`docs/MCP.md`](docs/MCP.md)**.

### Architecture

- **Terminal core:** `libvterm` (VT parser, **vendored** under `third_party/libvterm/`) +
  a custom, dependency-free PTY layer (`forkpty` on Unix, **ConPTY** on Windows) + custom rendering
  (GPU glyph atlas).
- **UI:** Qt Quick / QML (Qt 6).
- **`ITerminalBackend` abstraction:** local shell, SSH, serial and plugin backends are
  interchangeable — sidebar, layout and rendering work the same for all of them.
- **License:** [Apache-2.0](LICENSE) for QTmux itself; Qt under LGPLv3 (dynamically
  linked), libvterm MIT, the bundled OpenSSL 3 Apache-2.0. For the CAN plugin, the macOS package contains the
  [PCBUSB 0.13 library from MacCAN](https://github.com/mac-can/PCBUSB-Library/releases/tag/v0.13)
  (UV Software, own EULA). Details in [NOTICE](NOTICE).

### Building

Requirements: CMake ≥ 3.24, Ninja, a C++20 compiler and Qt 6.6 or later with the **Serial Port** and
**Shader Tools** modules. CI and the packages use Qt 6.10.3. libvterm is bundled in the repo. The
first configure run downloads the OpenSSL package (macOS, Windows x64, Linux x86_64); without a
network connection or on other architectures, `-DQTMUX_BUNDLE_OPENSSL=OFF` turns that off. The
CAN plugin is built on macOS only, and only if CMake finds the PCBUSB library (`QTMUX_PCBUSB_DIR`).

```bash
# macOS (Qt + Ninja via Homebrew)
brew install qt ninja cmake

cmake --preset macos
cmake --build --preset macos
ctest --test-dir build/macos --output-on-failure
open build/macos/qtmux.app
```

Linux (GCC/Clang): the same steps with the `linux` preset. If the system Qt is older than 6.6, point
to another one with `-DCMAKE_PREFIX_PATH=<Qt directory>`.

#### Windows (MSVC)

Visual Studio 2022 and Qt (`msvc2022_64`) from the online installer; **"Qt Serial Port"** and
**"Qt Shader Tools"** have to be selected there explicitly. The preset looks for Qt in
`C:\Qt\6.10.3` and `C:\Qt\6.11.1`; the environment variable `QTMUX_QT_PREFIX` names any other
location. Build from a developer shell (`vcvars64`):

```bat
set QTMUX_QT_PREFIX=C:/Qt/6.10.3/msvc2022_64
cmake --preset windows
cmake --build --preset windows
set PATH=C:\Qt\6.10.3\msvc2022_64\bin;%PATH%
ctest --test-dir build\windows --output-on-failure
.\build\windows\qtmux.exe
```

`windeployqt` runs as a post-build step and places Qt next to `qtmux.exe`; only the tests need Qt's
`bin` on the `PATH`.

### Installers

Each platform has its own packaging script (deliberately no CPack); all three need Python 3 to check
the finished package. The packages are **not certified**: the DMG of the releases carries a
self-issued signature without Apple notarization, the MSI and the AppImage are unsigned.
For users, installation is described in the [manual](docs/manual/en/getting-started.md).

| Platform | Command | Output |
|---|---|---|
| macOS | [`installer/build-dmg.sh`](installer/build-dmg.sh) `1.14.3` | `dist/QTmux-1.14.3-macos.dmg` |
| Windows | [`installer\build-msi.ps1`](installer/build-msi.ps1) `-Version 1.14.3` | `dist\QTmux-1.14.3-win64.msi` (+ portable ZIP) |
| Linux | [`installer/build-appimage.sh`](installer/build-appimage.sh) `1.14.3` | `dist/QTmux-1.14.3-x86_64.AppImage` |

**macOS (DMG):** needs the official Qt in the version used by CI (6.10.3), not the one from Homebrew:

```bash
QTMUX_QT_MAC=<Qt directory>/6.10.3/macos installer/build-dmg.sh <Version>
```

Without a signing key of its own, the script signs ad hoc and says so. If an instance is running from
`build/macos-release`, `QTMUX_BUILD_DIR` redirects the build.

If the DMG was downloaded with a browser, the first launch needs System Settings › Privacy &
Security › "Open Anyway", or `xattr -dr com.apple.quarantine /Applications/QTmux.app`. Updates from
within QTmux are not affected.

**Windows (MSI):** requires the **free** WiX CLI as a dotnet tool:

```powershell
dotnet tool install --global wix --version 5.0.2   # v6/v7 require the OSMF fee
```

WiX source: [`installer/QTmux.wxs`](installer/QTmux.wxs) (installs to `Program Files\QTmux`
+ Start-menu shortcut; uninstall via "Apps & Features"). Being unsigned, SmartScreen warns
on first launch ("More info → Run anyway").

**Linux (AppImage):** the standard Qt toolchain `linuxdeploy` + `linuxdeploy-plugin-qt`.
CI builds the AppImage on every push; release images are attached as assets to the corresponding GitHub release.
