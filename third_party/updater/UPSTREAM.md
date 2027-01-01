# Vendiert: `MacPCANUpdater` — der geteilte Desktop-Update-Kern (`appupdate`)

`update/` ist eine **byte-identische Kopie** von `MacPCAN/src/update/`. Kanonische
Quelle ist MacPCAN; QTmux teilt mit MacPCAN/RAFTNG **keine** Submodule, deshalb der
Vendoring-Weg — dasselbe Muster wie bei `third_party/libvterm`.

## Gepinnter Stand

| | |
|---|---|
| Repository | `MacPCAN` (privat; abgeglichen gegen einen Checkout neben QTmux bzw. `MACPCAN_DIR`) |
| Commit | `aef67ede01b0534069876fa5158638b1e8f894d8` (MacPCAN 0.8.3, Tag `v0.8.3`) |
| Datum | 2027-01-01 |

Pin 2027-01-01 auf MacPCAN 0.8.3 (QTMUX-262). `git log e8605ad..aef67ed -- src/update/` nennt
**3** Commits; keine neue Datei, geändert sind zwölf.

- `b22c75e` (MAC-171), **Verhalten:** Jede Anfrage einer Prüfung (Signatur, dann Manifest)
  endet, wenn 30 s lang keine Daten kommen (`kCheckStallTimeoutMs`), mit Fehlertext „no data
  from the update server for 30 s“. In QTmux endete eine Prüfung schon vorher, nach 60 s an der
  Grenze des Ablaufs (`kCheckDeadlineMs`, unverändert); sie fängt jetzt noch eine Antwort, die
  nur tröpfelt. Der Download nutzt denselben Zeitgeber, seine Frist (60 s) bleibt.
  (`UpdateChecker.{hpp,cpp}`)
- `d48e569` (MAC-158), **Text:** `set.auto` heißt „Automatisch nach Updates suchen“,
  `set.auto.desc` nennt „Beim Start und danach alle sechs Stunden“. (`UpdateTexts.cpp`, beide
  Kataloge)
- `e8a1bdd`, **nur Kommentare:** neutrale Wörter statt Produkt- und Rechnernamen.

Gemessen gegen einen `git archive` von `aef67ed` (`src`, `platform`, `tools/ci`,
`tools/tls-probe`): vorher Exit 1 mit 18 „ABWEICHUNG“ über die Kontrakte 1 bis 4, nach
`--update` Exit 0 mit 49/9/5/1/1/2/3 verglichenen Dateien.

Davor: Pin 2026-12-12 auf den Versions-Commit von MacPCAN 0.8.2 (QTmux 1.11.1). Der Update-Server
nimmt nur noch TLS 1.3 an; Qt nimmt unter macOS ohne ladbares OpenSSL 3 Secure Transport
(höchstens TLS 1.2). `git log 8d060c3..e8605ad -- src/update/` nennt **4** Commits
(`b429b79`, `ea66be4`, `5509de0`, `fbd9907`). Neu sind drei Dateien: `openssl-bundle.cmake`
(`appupdate_bundle_openssl()`: OpenSSL 3.5.10 vom Spiegel, sha256-gepinnt, ohne Rückfall)
und `TlsStatus.{hpp,cpp}` (Backend, Fassung, TLS 1.3 und Herkunft der geladenen `libssl`
für Protokoll und Über-Dialog). Geändert sind `UpdateTexts.cpp` und beide Kataloge
(`x.tls.line`, `x.tls.missing`). Die Kontrakte 2 bis 6 sind unverändert. Gemessen gegen einen
`git archive` von `e8605ad` (`src`, `platform`, `tools/ci`): vorher Exit 1 (drei „FEHLT
VENDIERT“, drei „ABWEICHUNG“), nach `--update` Exit 0 mit 49/8/5/1/1/2 verglichenen Dateien;
`git ls-tree -r e8605ad src/update/` gegen `git hash-object` der vendierten Dateien
blob-gleich (49/49). Die hinzugekommenen Zeilen tragen außer der Spiegel-URL
(`https://nobser.de/updates/tools/openssl`, so öffentlich wie die Update-URL) keine
internen Namen (am Diff gesucht). Die TLS-Sonde des Hubs (`tools/tls-probe/`) liegt außerhalb
von `src/update/` und ist NICHT Teil dieses Kontrakts.

Davor: Pin 2026-11-25 auf den Versions-Commit von MacPCAN 0.8.1 (QTmux 1.10.1). `git log
9533474..8d060c3 -- src/update/` nennt **5** Commits (`faff4a6`, `9172074`, `7831b72`,
`a1d5e1b`, `ee54c66`); keine neue Datei, geändert sind acht: `InstallBackend.hpp` (Aufräumen
alter Reste auch beim normalen Start, `CleanupScope`), `SelfInstallMac.cpp`, `UpdateFlow.cpp`,
`UpdateShowcase.{hpp,cpp}` (Szene 15 nimmt 127.0.0.1), `selfinstall-helpers.cmake`
(`BUILD_ID_HEADER`/`BUILD_ID_MACRO`/`BUILD_ID_DEPENDS`, `LINK_DEPENDS` auf `update-swap`,
`CHECK_TEST` verlangt Testing im aufrufenden Verzeichnis), `swaptool/update_swap.c` und
`winhelper/UpdateHelperMain.cpp` (Build-ID der App im Helfer). Dazu Kontrakt 4:
`sign-bundle.sh` verlangt jetzt `Contents/Helpers/update-swap` (sonst `--no-swap-tool`).
Gemessen gegen einen Export von `8d060c3` (`src`, `platform`): vorher Exit 1 mit 9
Abweichungen, nach `--update` Exit 0 mit 46/8/5/1/1 verglichenen Dateien; `git ls-tree -r
8d060c3 src/update/` gegen `git hash-object` der vendierten Dateien blob-gleich (46/46).

Davor: Pin 2026-11-21 auf den Versions-Commit von MacPCAN 0.8.0 (`9533474`). Er folgt direkt auf `d63de9a` und
ändert nur `CMakeLists.txt` (Versionszeile) und `docs/HISTORY.md`; `git diff --quiet d63de9a
9533474 -- src/update platform/windows platform/macos src/core src/drivers` Exit 0. Abgleich
gegen einen Worktree auf `9533474` ohne `--update`: Exit 0 mit 46/8/5/1/1 verglichenen Dateien,
`ls-tree` gegen `hash-object` 46/46 blob-gleich. Der Absatz darunter beschreibt den Inhalt.

Abgleich 2026-11-21 (K2, Nachzug auf den Code-Stand von MacPCAN 0.8.0): `git log
e463725..d63de9a -- src/update/` nennt **17** Commits; `d63de9a` ist zugleich der letzte, der
`src/update/` berührt. Neu sind vier Dateien: `SelfInstallWin.cpp` (Helfer um `msiexec`),
`UpdateShowcase.{hpp,cpp}` (Szenen-Baustein für Bildläufe) und `selfinstall-helpers.cmake`
(`update-swap`, `update-helper.exe`, `appupdate_embed_install_helpers()`). Geändert sind
`InstallBackend.*` (Naht Revision 3: Versuchskennung, Start-Bestätigung mit PID),
`SelfInstall*`, `UpdateFlow.*` (`setLanguage`, `confirmStartExplicitly`/`confirmStarted`,
Installation erst nach der Beenden-Zusage), `UpdateSettings.*`, `swaptool/update_swap.c` und
`winhelper/*`; dazu Kontrakt 4 (`sign-bundle.sh` prüft den Identifier von `update-swap` am
Bundle). Gemessen gegen einen eigenen Worktree auf `d63de9a`: vorher Exit 1, nach `--update`
Exit 0 mit 46/8/5/1/1 verglichenen Dateien; `git ls-tree -r d63de9a src/update/` gegen
`git hash-object` der vendierten Dateien blob-gleich (46/46). CMake: `UpdateShowcase.*` bleibt
aus `qtmux_updater` heraus (eigene Lib nur für das Bildziel), unter Windows linkt die Lib
`msi`.

Abgleich 2026-11-20 (K2, Vertrag V2 „Online-Update vereinheitlichen“): Zwischenstand gegen
Hub-`main`. Ein zweiter Nachzug auf den Release-Stand des Hubs folgt (Naht, Selbst-Ersetzen
Stufe 2, `UpdateFlow::setLanguage`). `git log 2b560a8..e463725 -- src/update/` nennt
**32** Commits; der letzte, der `src/update/` berührt, ist `c4c1c8a`. Neu sind 22 Dateien:
der gemeinsame Ablauf (`UpdateFlow`, `UpdateSettings`, `UpdateTexts`, `ReleaseNotes`,
`ErrorText.hpp`), die Naht zur Installation (`InstallBackend`), das Selbst-Ersetzen
(`SelfInstall*`), die Kataloge (`i18n/appupdate_{de,sv}.ts`, `UpdaterCatalogs.cmake`) und die
Quellen der zwei Hilfsprogramme (`swaptool/update_swap.c`, `winhelper/`). Geändert sind
`UpdateChecker.{hpp,cpp}` und `UpdateManifest.cpp`. Dazu kommt Kontrakt 4,
`installer/macos/sign-bundle.sh`: Hub-Commit `5423e5f` vergibt dem Tauschprogramm
`Contents/Helpers/update-swap` den festen Identifier `<Bundle-ID>.update-swap`. Gemessen
gegen einen `git archive` von `e463725` (`src`, `platform`): vorher Exit 1, nach `--update`
Exit 0 mit 42/8/5/1 verglichenen Dateien.
CMake: Die Lib nimmt zusätzlich `winhelper/UpdateHelperCore.{hpp,cpp}` (nur diese zwei;
`UpdateHelperMain.cpp` und `swaptool/` sind eigene Programme), linkt unter macOS Security und
CoreFoundation und bettet die Kataloge per `appupdate_add_catalogs(qtmux_updater)` ein.
Wächter dafür ist `test_updatercatalogs`.

Abgleich 2026-11-16 (QTMUX-159, Update-Härtung Vertrag V1): `git log 4a645a4..2b560a8 --
src/update/` nennt genau **einen** Commit, `b5ca76c` (MAC-108, Update-Härtung V1). Er bringt
eine **neue** Datei, `SerialStore.hpp`, und ändert fünf: `UpdateChecker.{hpp,cpp}`,
`UpdateManifest.{hpp,cpp}` und `UpdatePolicy.hpp` (+307/−8). Die beiden Folge-Commits
`5465eb9` und `2b560a8` berühren `src/update/` nicht; gepinnt ist der Hub-`main`-Stand.
**Verhalten:** Nach der Signatur prüft der Kern `product`/`channel` gegen das Erwartete
(`ErrorKind::WrongProduct`) und `serial` gegen das bisher höchste angenommene
(`ErrorKind::Replay`, Speicher über `setSerialStore`); der Download bricht bei mehr als `size`
Bytes ab und lehnt weniger ab (`ErrorKind::Size`). Speicher und Anzeige liefert QTmux
(`UpdateViewModel`, Feature-Referenz „Online-Update“). Der Wächter meldete vorher Exit 1
(„FEHLT VENDIERT (upstream neu)“ für `SerialStore.hpp`, „ABWEICHUNG“ für die fünf), nach
`--update` Exit 0 mit 20/8/5/1 verglichenen Dateien; zusätzlich `git ls-tree -r 2b560a8
src/update/` gegen `git hash-object` der vendierten Dateien blob-gleich (20/20). Kein
CMake-Eingriff: `qtmux_updater` rastert `update/*.cpp`, die neue Datei ist ein Header.

Abgleich 2026-10-16 (QTMUX-148): `git log f2d9ac7..4a645a4 -- src/update/` nennt genau
**einen** Commit, `4a645a4`, und der ändert genau **eine** Datei, `UpdateChecker.cpp` (keine
neue). **Verhalten (MAC-99):** Vor jedem Download räumt `sweepStaleParts` im Zielordner alte
`<Name>.XXXXXX.part` DESSELBEN Namens ab — Reste einer App, die zwischen Anlegen und
Umbenennen hart endete. Riegel: genaues Muster, gewöhnliche Datei (kein Symlink), älter als
10 min, nicht belegt (POSIX: `flock()`, das jeder lebende Download auf seiner Zwischendatei
hält; Windows: Qt öffnet ohne `FILE_SHARE_DELETE`). Jede Löschung per `qWarning`. Die übrigen
Teile des Commits (MAC-98 Claude-Code-Prozessbaum, MAC-100 Workflow) liegen außerhalb von
`src/update/`. Der Hub stand beim Abgleich schon auf dem Folge-Commit `d3d25ef` (nur Doku,
`git diff 4a645a4 d3d25ef -- src/update/` leer); gepinnt ist der Code-Stand mit grüner Hub-CI.
Der Wächter meldete vorher Exit 1 („ABWEICHUNG“ nur für `UpdateChecker.cpp`), nach
`--update` Exit 0 mit 19/8/5/1 verglichenen Dateien; zusätzlich `git ls-tree -r 4a645a4
src/update/` gegen `git hash-object` der vendierten Dateien blob-gleich (19/19). Kein
CMake-Eingriff. Wirkung in QTmux gemessen und als Wächter festgehalten: Feature-Referenz
„Online-Update“ (`tst_updater`, `tst_updateviewmodel`).

Abgleich 2026-10-15 (QTMUX-147): `git log aa73f21..f2d9ac7 -- src/update/` nennt
**zwei** Commits, `7eeb0e8` (MAC-95/96/97) und `f2d9ac7` (MAC-95, Windows-Fix). Geändert
sind drei Dateien, keine neue: `UpdateChecker.cpp`, `UpdateChecker.hpp` (Kopfkommentar)
und `Quarantine.hpp` (nur Kommentar). **Verhalten:** `downloadArtifact` schreibt nicht mehr
mit `WriteOnly|Truncate` in den Zielnamen, sondern in `<Name>.XXXXXX.part` daneben
(`QFile` + `NewOnly`), prüft den SHA-256 von der Platte und ersetzt erst dann den NAMEN
(`rename()` bzw. `MoveFileExW(REPLACE_EXISTING)`). Folgen: Eine Datei gleichen Namens
vererbt weder Inode noch `com.apple.quarantine`, ein Symlink wird ersetzt statt
durchschrieben, ein Fehler lässt die ältere Datei unberührt und keinen `*.part`-Rest; unter
Windows kann das Ersetzen einer offen gehaltenen Datei scheitern — dann mit Grund
(„cannot replace …“), nie still. Der Zwischenstand `7eeb0e8` nutzte `QTemporaryFile` und
scheiterte unter Windows an JEDEM Download (Handle nach `close()` offen) — darum gepinnt
auf `f2d9ac7`, den ersten Hub-Stand mit grüner Windows-CI. Der Wächter meldete vorher Exit 1
(„ABWEICHUNG“ für genau diese drei Dateien), nach `--update` Exit 0 mit 19/8/5/1
verglichenen Dateien; zusätzlich `git ls-tree -r f2d9ac7 src/update/` gegen
`git hash-object` der vendierten Dateien blob-gleich (19/19). Kein CMake-Eingriff.
Wirkung in QTmux gemessen und als Wächter festgehalten: Feature-Referenz „Online-Update“
(`tst_updater`, `tst_updateviewmodel`).

Abgleich 2026-10-14 (QTMUX-146): `git log 8242342..aa73f21 -- src/update/` nennt
genau **einen** Commit, `aa73f21` (MAC-94), und der bringt nur zwei **neue** Dateien:
`Quarantine.hpp` + `Quarantine.cpp` — `appupdate::quarantineState(path, &err)` mit den
Zuständen Absent | Present | Unreadable | NotApplicable. Bestehende Dateien unverändert.
Der Wächter meldete vorher Exit 1 („FEHLT VENDIERT (upstream neu)“ für beide), nach
`--update` Exit 0 mit 19/8/5/1 verglichenen Dateien (vorher 17/8/5/1); beide Dateien
zusätzlich per `cmp` gleich. Kein CMake-Eingriff nötig: `qtmux_updater` rastert
`update/*.cpp` (GLOB), `Quarantine.cpp` ist damit im Target.
QTmux nutzt die Funktion in `qtmux::updatehint` (UpdateViewModel): „Dennoch öffnen“ nur
bei `Present`; `Unreadable` gibt KEINE Abhilfe, wird aber laut protokolliert statt als
„keine Quarantäne“ gelesen (Begründung dort).

Abgleich 2026-09-28 (Release 1.9.4): `git log c40742c..8242342 -- src/update/`
ist **leer**, Wächter „byte-identisch" (Positiv-Gegenprobe: eine angehängte
Zeile in `Ed25519Verify.hpp` meldet er als ABWEICHUNG). Nur der Pin wandert.

Abgleich 2026-09-04 (Release 1.9.3): `git log bdf7eec..c40742c -- src/update/`
ist **leer**, Wächter „byte-identisch" — zwischen dem vorigen Pin `bdf7eec`
und dem Hub-Stand 0.5.0 hat kein Commit den Update-Kern berührt. Nur der Pin
wandert.

Der Pin benennt den **Hub-`main`-Stand, gegen den abgeglichen wurde** — nicht den
Commit, der die letzte inhaltliche Änderung brachte. Mit diesem Stand kam aus
MacPCAN `5507a24` (Synergie-P1.4) der Kommentarblock **„SIGNATURE ASYMMETRY"** in
`UpdateChecker.hpp` herüber (reiner Kommentar, null Code): Desktop verifiziert
`manifest.json.sig` **vor** dem Parsen; die ESP32-Flotte holt die `.sig` gar nicht
und vertraut dem Ed25519-Trailer des Firmware-Images. Für QTmux gilt der
Desktop-Zweig; die ESP32-Feldgrenzen (`url ≤ 223` usw.) bedeuten hier nichts.
Zwischen dem vorigen Pin `796575f` und diesem Stand hat **nur** `5507a24` das
Verzeichnis `src/update/` berührt (per `git log 796575f..bdf7eec -- src/update/`
gemessen) — der alte Pin war also nicht veraltet-vergessen, sondern schlicht der
letzte Stand vor dieser einen Änderung.

Mit dem Stand `796575f` (2026-08-11) kam der **msiexec-Pfadtrenner-Fix** herüber (eine Datei,
`InstallerLauncher.cpp`): Qt liefert auf Windows Vorwärts-Slashes, msiexec'
eigener Parser lehnt so einen Pfad als **Fehler 1619** ab („Dieses
Installationspaket konnte nicht geöffnet werden"), obwohl das MSI intakt ist.
Der msi-Zweig zieht den Download-Pfad jetzt per `QDir::toNativeSeparators()`
auf Backslashes — Argumente **und** description; dmg/appimage unverändert.
Am echten msiexec auf dem Windows-Bau-Rechner bewiesen (Slash→Exit 1619, nativ→Exit 0).
Windows-Selbst-Update war damit seit der ersten Auslieferung tot.

Mit dem vorigen Stand `58df9e4` (2026-08-07) kam die **Fehler-Klassifikation** herüber (MacPCAN `9952202`,
„404 ist kein Signaturfehler"): `UpdateChecker` bildet Transportfehler jetzt über
`classifyFailure()` auf das ab, was der Betreiber tun soll, und `ErrorKind` bekam
dafür **`NotPublished`**. Vorher las sich ein Produkt ohne Release als
„signature fetch failed: … 404" — und schickte den Leser auf die Suche nach einem
Signaturproblem, das es nicht gibt.
⚠️ **`NotPublished` steht MITTEN im Enum** (hinter `None`, vor `Network`) und
verschiebt damit alle folgenden Zahlenwerte. Für QTmux geprüft und **unschädlich**:
Der einzige Zahlen-Umweg ist `proxyErrorText(int)` in `UpdateViewModel` — die Zahl
entsteht und zerfällt zwischen zwei Zeilen desselben Übersetzungsvorgangs, die
Funktion ist **privat** (kein `Q_INVOKABLE`, kein QML-Zugriff), und kein
`ErrorKind` wird je persistiert oder über MCP gereicht. Wäre eines davon anders,
hätte dieser Sync stillschweigend Fehlertexte vertauscht.
📋 Offener Folgepunkt (klein, nicht dringend): `proxyErrorText` kennt
`NotPublished` nicht und fällt auf den Rohtext zurück — der ist englisch
(„no release published for this product yet"). Ein übersetzter eigener Satz wäre
die Kür; ein Rückschritt ist es nicht, vorher stand dort ebenfalls Englisch.

### 🔑 Wogegen ein Vendoring-Konsument misst — die Lektion vom 2026-08-07

Bei der Push-Runde am 2026-08-07 lautete die Ansage aus der Koordination: „Der Guard
liegt in `src/ota/`, die REST-Felder in der Control-Schicht — **keine Betroffenheit**
erwartet." Der Wächter schlug trotzdem an. Beides war richtig, weil beide Seiten gegen
**verschiedene Basen** maßen:

| Basis | `src/update/` | Antwort |
|---|---|---|
| Sprung der Push-Runde (`c487394..58df9e4`, 8 Commits) | unberührt | nicht betroffen |
| **Unser Pin** (`80c19ee..58df9e4`) | 2 Dateien | betroffen |

Der Drift kam aus `9952202` (2026-08-06), einem **Vorfahren von `c487394`** — er lag
längst auf origin. Nicht die Push-Runde hatte den Kontrakt berührt, **unser Pin hing
einen Tag hinterher**.

⚠️ **Daraus folgt die Regel:** Die Betroffenheit eines Konsumenten ergibt sich NIE aus
dem Sprung einer Push-Runde, sondern **ausschließlich aus dem Abstand zum eigenen Pin**.
Eine Ankündigung „diese Commits fassen euren Bereich nicht an" ist deshalb kein Beleg für
„nichts zu tun" — sie beantwortet eine andere Frage. Belastbar ist nur
`git diff --stat <unser-Pin>..<neuer-Stand> -- src/update/` bzw. der Wächter selbst.
🔑 Und der Umkehrschluss: Ein Wächter-Ausschlag ist **kein** Vorwurf an die Push-Runde.
Wer ihn so meldet (wie hier zunächst geschehen), schickt die anderen Konsumenten in den
falschen Commit-Bereich.

Mit dem Stand davor, `80c19ee` (2026-08-06), kam die **Proxy-Unterstützung** herüber (MAC-36, in MacPCAN als
`0934eff` eingeführt): neu `ProxyConfig.{hpp,cpp}`, dazu am `UpdateChecker`
`setProxyConfig()`, `setProxyCredentialProvider()` und das erweiterte
`ErrorKind`-Enum. Die QTmux-Hälfte dazu liegt in `UpdateViewModel` und
`src/core/ProxyCredentials.{h,cpp}` (QTMUX-129).
🔑 `ProxyConfig.cpp` landete **ohne CMake-Pflege** im Target — seit dem
GLOB-Umbau (`3e1af94`) wird `update/` gerastert statt aufgezählt. Genau dafür
war er gedacht.

Enthält den **Produktions-Public-Key** (`update/UpdateKeys.hpp`, Ed25519, 32 Byte,
Owner-Schlüssel vom 2026-08-02) — kein Platzhalter mehr.

## Umfang des Kontrakts — und was AP8 (Profillader in den Hub) daran ändert

QTmux vendiert **ausschließlich `MacPCAN/src/update/`**. Alles andere im Hub ist
nicht Teil der Abmachung.

**Zum Paket „Geräte-Updates zum sauberen Abschluss", AP8** (RAFTNGs `DbcLoader`/
`JsonLoader` werden kanonisch in den Hub gehoben, MacPCANs `DbcDecoder` geht
darin auf): Am 2026-08-06 geprüft — **QTmux ist davon nicht betroffen**.
MacPCANs `DbcDecoder` liegt in `src/specs/`, RAFTNGs Lader in `src/io/`; beide
liegen **außerhalb** von `src/update/`. QTmux flasht keine Geräte und liest keine
DBC-Profile, es braucht den Lader also auch fachlich nicht.

⚠️ **Der eine Weg, auf dem es uns doch träfe:** Wenn der Update-Kern selbst eine
Abhängigkeit auf den Lader bekäme (`#include "specs/…"`). Dann müsste QTmux
Dateien mitvendieren, die nicht im Kontrakt stehen. Genau dafür hat
`tools/check-updater-sync.sh` seit 2026-08-06 einen **Kontrakt-Wächter**: Er
meldet jeden Include, der aus `update/` herausführt, mit klarer Ansage — statt
den Fall dem Compiler und seinem „file not found" zu überlassen.
Heutiger Stand: Der Kern ist **in sich geschlossen**, alle Includes zeigen auf
`update/…` oder auf die mitvendierten Monocypher-Dateien.

🔑 **Reihenfolge beim Nachziehen:** MacPCAN zuerst, dann RAFTNG (Submodul), dann
QTmux (Vendoring). Ein Sync-Lauf hier ist erst sinnvoll, wenn MacPCAN gepusht
hat — und nur nötig, wenn sich `src/update/` überhaupt geändert hat.

## ⚠️ Einbahnstraße

Dateien unter `update/` werden **nie lokal editiert**. Jede Änderung gehört nach
`MacPCAN/src/update/` und kommt von dort zurück:

```bash
tools/check-updater-sync.sh            # SHA-256-Abgleich, Exit 1 bei Drift
tools/check-updater-sync.sh --update   # Änderungen von MacPCAN übernehmen
```

Danach den Commit-Block oben nachziehen. Ohne MacPCAN-Checkout beendet sich das
Skript mit Exit 0 und einer Meldung (Build-Maschinen und CI haben ihn nicht — ein
Test, der dort rot würde, meldete ein Umgebungsproblem als Regression).

QTmux-spezifisches liegt **außerhalb** dieses Verzeichnisses:
[`src/viewmodels/UpdateBridge.{h,cpp}`](../../src/viewmodels/UpdateBridge.h) (Verdrahtung
des Ablaufs, Werte der Seite „Updates“), die QML-Oberfläche unter `qml/dialogs/Update*.qml`,
`qml/dialogs/ProxyAuthDialog.qml`, `qml/Ui/Update*.qml` und `qml/prefs/CatUpdates.qml`.
Bis 1.9.15 war es `src/viewmodels/UpdateViewModel.{h,cpp}` (gelöscht; die Abgleich-Absätze
oben nennen es als damaligen Stand).

## Bewusste Abweichung: Selbsttest per Startschalter

Der Hub schreibt zu `Config::allowSourceOverrideForSelfTest`: „set it in the app's CODE for
the self-test run only – never from settings, the environment or an argument“. QTmux leitet
die Erlaubnis aus dem Startschalter `--selftest-update <ordner>` ab, weil der Test des
Beenden-Wegs das ausgelieferte Programm selbst fahren muss. Begrenzt ist das durch den Hub
(mit umgestellter Quelle ist jede Installation ein Trockenlauf; der Signaturschlüssel ist
nicht umstellbar) und durch QTmux (ohne umgestellte Quelle Exit 2; Einstellungen und Verlauf
im Selbsttest-Ordner; MCP nie auf 7345; `--selftest-system-installer` nur mit beidem, sonst
Exit 6). Stelle: `src/viewmodels/UpdateBridge.cpp`.

## Warum ein `update/`-Unterverzeichnis

Der Kern inkludiert sich selbst mit dem Präfix `update/`
(`#include "update/UpdateChecker.hpp"`) — der Include-Pfad ist bei MacPCAN `src/`.
Byte-identisch heißt: auch diese Zeilen bleiben unangetastet. Deshalb liegt die
Kopie in einem Verzeichnis **namens `update`**, und `qtmux_updater` exportiert
`third_party/updater` als Include-Pfad. Ein flaches Vendieren nach
`third_party/updater/*.hpp` würde jede `#include`-Zeile ändern und die
Byte-Identität — und damit den Sync-Wächter — aufgeben.

## Baustein

CMake-Target **`qtmux_updater`** (STATIC, `Qt6::Core` + `Qt6::Network`), definiert in
der Haupt-`CMakeLists.txt`. Bewusst **nicht** Teil von `qtmux_core`: der Kern bleibt
Qt6::Core-only (Projektregel, `CLAUDE.md`), `UpdateChecker` braucht aber
`QNetworkAccessManager`.

`update/ed25519/` ist **Monocypher 4.0.2** (C, dual BSD-2-Clause/CC0) — Herkunft und
die Falle „`crypto_ed25519_check` statt `crypto_eddsa_check`" stehen in
[`update/ed25519/README.md`](update/ed25519/README.md).
