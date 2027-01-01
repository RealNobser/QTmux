# Vendiert: MacPCAN-CAN-Schicht (`vendor/`)

`vendor/` ist eine **byte-identische Auswahl** aus `MacPCAN/src/` — die Qt-freie
CAN-Schicht (Namespace `mac_pcan`), die das QTmux-CAN-Plugin als Backend nutzt.
Kanonische Quelle ist MacPCAN; dasselbe Einbahnstraßen-Muster wie bei
`third_party/updater/` und `third_party/libvterm/`.

## Gepinnter Stand

| | |
|---|---|
| Repository | `MacPCAN` (Hub-Repo; Pfad des Checkouts: siehe lokale Notizen) |
| Commit | `aef67ede01b0534069876fa5158638b1e8f894d8` (MacPCAN 0.8.3, Tag `v0.8.3`) |
| Datum | 2027-01-01 |

Nachzug 2027-01-01 (QTMUX-262): `git log 6a46fff..aef67ed` über die neun Dateien nennt nur
`e8a1bdd`. Geändert ist je ein Kommentar in `core/CanFrame.hpp` und `drivers/PcanReadStatus.hpp`
(neutrale Wörter statt Produktnamen), kein Verhalten. Wächter „byte-identisch“ (9 Dateien).

Nachzug 2026-12-18 (MAC-140, **PCAN-Adapter bei Buszustand „Warning“ nicht
mehr taub**): PCBUSB 0.13 liefert in „Warning“ jeden empfangenen Frame mit
gesetztem Busbit am Rückgabewert von `CAN_Read`/`CAN_ReadFD` (gemessen im Hub:
0x8, auf dem Rückweg einmal 0x4), bei voll beschriebenem Puffer.
`PcanDevice::read()` wertete jeden Wert ungleich 0 als Lesefehler und verwarf
den Frame; ein Adapter an einem Bus in „Warning“ empfing nichts mehr. Ursache
sind die Hub-Commits `9a8e4ea`, `178bc25` und `ed92f28`: Busbits sind kein
Lesefehler mehr, ein Frame geht nur hinaus, wenn der Treiber die vorab
eingetragene Kennung `kUnwrittenId` überschrieben hat, und ein Überlauf der
Empfangsschlange (QOVERRUN) wird als Fehler gezählt, ohne den Frame zu
verwerfen. Geändert ist `drivers/PcanDevice.cpp`; **neu im Kontrakt** ist
`drivers/PcanReadStatus.hpp` (Leseregel ohne PEAK-Header, von
`PcanDevice.cpp` inkludiert). Die Auswahl wächst damit von acht auf **neun**
Dateien. Der Wächter meldete die neue Abhängigkeit als Fremd-Include;
`--update` übernahm `PcanDevice.cpp`, die neue Datei wurde danach bewusst
byte-gleich aus `MacPCAN/src/drivers/` mitvendiert. `git diff --stat 8242342
6a46fff` über die neun Pfade: nur diese zwei Dateien (138 Zeilen hinzu,
10 entfernt). Anders als bei den früheren Nachzügen ist das eine
**Verhaltensänderung** im Lesepfad, den das Plugin über `CanService` nutzt;
belegt ist sie durch die 27 Tests des Hubs (`test_PcanReadStatus`,
`test_PcanDeviceRead`), die QTmux über die Byte-Gleichheit mit abdeckt.

Abgleich 2026-09-28 (Release 1.9.4): Wächter 3/3 „byte-identisch" gegen
`8242342`; `git diff --stat c40742c 8242342` über alle acht vendierten Pfade
**leer**, während der Hub im selben Intervall 25 Dateien änderte (10 Commits,
sämtlich außerhalb des Kontrakts). Kein Nachzug, nur der Pin wandert.

Abgleich 2026-09-04 (Release 1.9.3, Familien-Runde nach MacPCAN 0.5.0):
Wächter 3/3 „byte-identisch" gegen den Hub-Stand `c40742c` (= Tag `v0.5.0`
plus ein Doku-Commit), `git diff --stat 7aa86c0..c40742c` über alle acht
vendierten Pfade **leer** — der Diag/UDS-Zug des Hubs (0.5.0) liegt in
`src/diag`/`src/isotp`, außerhalb des Kontrakts. Kein Nachzug, nur der Pin
wandert.

Mit dem Stand `7aa86c0` (2026-08-28) (Welle 0.1, 2026-08-12) wurden **7 von 8 Dateien** nachgeführt —
das Verzeichnis war seit dem Anlegen auf dem Hub-Stand M9 (`a3448a7`) eingefroren,
weil der Sync-Wächter es nicht kannte. Herübergekommen sind ausschließlich
**additive** Hub-Erweiterungen, in QTmux bewusst **nicht verdrahtet** (enger
Auftrags-Scope, nur der Sync):

- `decodePayloadBytes()` als freie Funktion in `CanFrame.hpp` (CAN-FD-DLC-Tabelle
  an einer Stelle, RAF-137),
- `DeviceInfo::deviceId` (adapter-gespeicherte Kennung, überlebt Umstecken),
- `ICanDevice::BusStatus` + `busStatusLabel()` (Bus-Gesundheit; Definition liegt
  in der mitvendierten `CanService.cpp`),
- Thread-Safety in `PcanDevice` (`std::atomic` für channel/open/isFd,
  Mutex-geschütztes `lastError_`).

Nachzug 2026-08-13: `ICanDevice.hpp` trägt seit Hub-Commit `7356c45` einen
**Threading-Vertrag als Kommentar** (read() und write() laufen auf verschiedenen
Threads; veränderlicher Zustand in Implementierungen muss synchronisiert werden) —
reine Doku, keine API-Änderung.

Nachzug 2026-08-16 (Vorarbeit V2 des OTA-v4-Epics): 5 Dateien nachgeführt
(`core/CanService.{cpp,hpp}`, `core/ICanDevice.hpp`, `drivers/PcanDevice.{cpp,hpp}`),
Ursache Hub-Commits `667c180` und `50c9578`: **Empfangsfehler-Meldeweg**
(`ICanDevice::errorCount()`, `CanService::deviceErrors()/deviceError()` — vorher
verwarf der Worker `read() == false` wortlos) und **RX-Supervisor**
(`receiveStuck()`/`recoveries()` + selbsttätiger Kanal-Neustart, wenn der
Fehlerzähler bei gleichzeitiger Frame-Stille steigt). Wieder rein **additiv**,
in QTmux weiterhin **nicht verdrahtet**.

Nachzug 2026-08-28: alle 8 Dateien nachgeführt, Ursache Hub-Commit `0994c06`
(MAC-44, **Bus-Status und Fehlerzähler durchgängig sichtbar**):
`CanFrame::isErrorFrame()`, `ICanDevice::BusErrorCounters` (TEC/REC/
Error-Frames als `std::optional`, `any()`) + `busErrorCounters()`, dazu die
Mock-Setter `setBusStatus()`/`setBusErrorCounters()` und die PCAN-Seite. Der
Anlass des Syncs war Hub-Commit `7aa86c0` (DiagClient-P2-Fix, MAC-63) — der
berührt nur `src/diag`/`src/isotp`, die QTmux **nicht** vendiert; die Drift
selbst stammt aus MAC-44 und lag seit dem 19.08. unbemerkt. Wieder rein
**additiv**, in QTmux weiterhin **nicht verdrahtet**.

## Umfang des Kontrakts

Vendiert ist **nur die Auswahl unter `vendor/`** (derzeit `core/CanFrame.hpp`,
`core/CanService.{hpp,cpp}`, `core/ICanDevice.hpp`, `drivers/MockDevice.{hpp,cpp}`,
`drivers/PcanDevice.{hpp,cpp}`, `drivers/PcanReadStatus.hpp`) — **nicht** der
ganze Hub-`src/`-Baum (gui/, specs/, TraceBuffer, SocketCanDevice … gehen
QTmux nichts an). Jede vendierte Datei muss byte-identisch zu `MacPCAN/src/<pfad>` sein.

Der Wächter [`tools/check-updater-sync.sh`](../../tools/check-updater-sync.sh)
prüft seit 2026-08-12 **auch dieses Verzeichnis** (SHA-256 je Datei + Fremd-
Include-Prüfung: jeder `#include "…"`-Pfad muss innerhalb von `vendor/` liegen,
sonst ist es eine Kontrakt-Erweiterung, die benannt gehört). `--update` zieht
Hub-Änderungen herüber; danach den Pin oben nachziehen.

## ⚠️ Einbahnstraße

Dateien unter `vendor/` werden **nie lokal editiert**. Änderungen gehören nach
`MacPCAN/src/` und kommen von dort per `tools/check-updater-sync.sh --update`
zurück. QTmux-spezifisches liegt außerhalb: `MacPcanPlugin.cpp` (Qt-Adapter,
`ITerminalBackend`-Anbindung) und `CanText.h`.
