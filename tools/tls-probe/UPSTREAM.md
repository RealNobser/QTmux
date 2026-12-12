# Vendiert: TLS-Sonde und Paket-Nachweis TLS 1.3

`CMakeLists.txt`, `main.cpp` und `check_package.py` sind **byte-identische Kopien** von
`MacPCAN/tools/tls-probe/`. Kanonische Quelle ist MacPCAN; der Abgleich ist Kontrakt 7 von
[`tools/check-updater-sync.sh`](../check-updater-sync.sh) (`--update` zieht nach). Diese Datei
ist QTmux-eigen und gehört nicht zum Kontrakt.

## Gepinnter Stand

| | |
|---|---|
| Repository | `MacPCAN` (privat; abgeglichen gegen einen Checkout neben QTmux bzw. `MACPCAN_DIR`) |
| Commit | `e8605ade5ab846268a2ff1fc67ae300cd7e5374f` (MacPCAN 0.8.2, Tag `v0.8.2`) |
| Datum | 2026-12-12 |

Übernommen 2026-12-12 (QTMUX-163) gegen einen `git archive` von `e8605ad`: vorher Exit 1
(dreimal „TLS FEHLT VENDIERT“), nach `--update` Exit 0 mit 3 verglichenen Dateien;
`git rev-parse e8605ad:tools/tls-probe/<datei>` gegen `git hash-object` blob-gleich (3/3).

## Wozu

Der Update-Server nimmt nur TLS 1.3 an. QTmux trägt dafür OpenSSL 3 im Paket
(`appupdate_bundle_openssl()` aus `third_party/updater/update/openssl-bundle.cmake`). Ob das
fertige Paket damit wirklich TLS 1.3 spricht, misst diese Sonde:

- `tls-probe` (gegen dasselbe Qt gebaut wie QTmux) wird neben das Programm einer Paketkopie
  gelegt und meldet Backend, geladene OpenSSL-Dateien und den Handshake.
- `check_package.py` startet einen lokalen Server, der nur TLS 1.3 annimmt, verlangt vom Paket
  `openssl`, TLS 1.3 und die eigenen Bibliotheken und wiederholt den Lauf ohne sie
  (Negativkontrolle; unter macOS muss er an Secure Transport mit -9836 scheitern).

QTmux baut die Sonde mit (`CMakeLists.txt` der Wurzel), prüft den Bauordner im ctest
`TlsPackage.BuildTreeSpeaksTls13WithItsOwnOpenSsl` und das fertige Paket in
`installer/build-dmg.sh`, `installer/build-msi.ps1` und `installer/build-appimage.sh`.
Vertrag und Fallen: MacPCAN `docs/SHARED.md`, Abschnitt „TLS 1.3: OpenSSL 3 in jeder App“.

## ⚠️ Einbahnstraße

Die drei Dateien werden **nie lokal editiert**. Änderungen gehören nach
`MacPCAN/tools/tls-probe/` und kommen von dort per `tools/check-updater-sync.sh --update`
zurück; danach den Pin oben nachziehen.
