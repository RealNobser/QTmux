# MacPCAN — CAN-Bus als QTmux-Terminal-Backend (nur macOS)

Plugin nach dem QTmux-SDK (`src/plugins/QTmuxPlugin.h`, IID `com.qtmux.PluginInterface/1.0`),
entstanden mit QTMUX-8/9. Diese Datei ist die Einzelquelle für die Plugin-Details; die
Projekt-`CLAUDE.md` verweist nur hierher.

## Aufbau

- Zwei Backend-Typen: **`pcan`** (echte Hardware) und **`pcan-mock`** (Demo, ohne Hardware
  vorführbar). Bewusst **getrennt** — es gibt keinen stillen Fallback auf Mock, sonst hält man
  eine funktionierende Demo für eine funktionierende Messung.
- Vendorte, Qt-freie Schicht unter `vendor/` (Namespace `mac_pcan`).
- **PCBUSB liegt nicht im Repo.** CMake findet die Bibliothek über `QTMUX_PCBUSB_DIR`; fehlt
  sie, wird das Plugin **still übersprungen** (der Build bleibt grün). dylib, EULA,
  Copyright und README kommen aus demselben Ordner ins App-Bundle, rpath `@loader_path/../Frameworks`.
- **PCBUSB nur vollständig und unverändert weitergeben** (EULA). Fehlt im PCBUSB-Ordner ein Text oder passt
  die Version nicht, endet das Konfigurieren. Mit einem festen Suchpfad auf den
  PCBUSB-Ordner im Plugin nahm `macdeployqt` der Bibliothek Symbole; der Pfad ist weg, und
  `installer/build-dmg.sh` legt zur Sicherheit danach das Original zurück, und `tools/pcbusb/check_pcbusb.py`
  vergleicht sie am eingehängten DMG mit dem Original (alles außer der Signatur).
- **Neue PCBUSB-Version:** `cmake/Pcbusb.cmake` ist die einzige Stelle; Dateiname, Hinweis und Link in
  „Über QTmux“ folgen daraus. `NOTICE` und die README im Hauptordner nennen sie ausgeschrieben, das
  Konfigurieren prüft beide; `tests/tst_aboutpcbusb.cpp` nennt sie mit Absicht ebenso fest.

## Terminal-UX

Ausgabe im candump-Stil; `<hexid> b0 b1 …` sendet einen Frame; Befehle `baud <rate>`, `help`,
`clear`, `quit`.

## Fallen

- ⚠️ **Nur ein Handle pro PCAN-Kanal.** Eine wiederhergestellte Session belegt den Kanal und
  blockiert damit jede weitere.
- ⚠️ PCBUSB meldet einen Kanal **ohne** angeschlossene Hardware optimistisch als „verbunden";
  auffällig wird das erst daran, dass RX leer bleibt.

## Offen (v1)

CAN-FD · ID-Filter · Konfigurationsdialog · DBC-Decoding.
