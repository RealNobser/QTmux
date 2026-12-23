#!/usr/bin/env bash
# Baut einen verteilbaren Linux-Installer (AppImage) für QTmux.
#
# AppImage ist KEIN nativer CPack-Generator; Standard für Qt-Apps ist die
# linuxdeploy-Toolchain (linuxdeploy + linuxdeploy-plugin-qt + appimagetool).
# Analog zu build-dmg.sh (macOS) / build-msi.ps1 (Windows) ist dies ein bewusst
# hand-gerolltes Skript pro Plattform (volle Kontrolle über die Feinheiten).
#
# Ablauf:
#   1. Release bauen (Preset linux-release) — außer QTMUX_BUILD_DIR zeigt bereits
#      auf ein fertiges Build (die CI reicht ihr vorhandenes build/ herein).
#   2. AppDir aufbauen: qtmux-Binary + Echo-Plugin (PluginHost sucht <App>/plugins).
#   3. linuxdeploy mit dem Qt-Plugin laufen lassen (Qt-Frameworks + QML-Module +
#      Plattform-/Image-Plugins), das AppDir prüfen (OpenSSL 3 und Qts Plugin,
#      Paket-Nachweis TLS 1.3, QTMUX-163) und erst dann das AppImage erzeugen;
#      danach derselbe Nachweis am ausgepackten AppImage.
#
# Ergebnis: dist/QTmux-<Version>-x86_64.AppImage  (dist/ ist git-ignoriert).
#
# Signierung: bewusst NICHT (Early-Adopter, wie DMG/MSI). AppImages laufen ohne
# Installation; unter Wayland/X11 genügt `chmod +x QTmux-*.AppImage && ./QTmux-*.AppImage`.
set -euo pipefail

VERSION="${1:-1.12.1}"
REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${QTMUX_BUILD_DIR:-$REPO/build/linux-release}"
OUT="$REPO/dist/QTmux-$VERSION-x86_64.AppImage"

# Gepinnte AppImage-Build-Tools (familienweit, kanonische Quelle: MacPCAN
# platform/linux/build-appimage.sh + docs/SHARED.md „Gepinnte AppImage-Build-Tools",
# Mechanik b74957d). Upstream-`continuous` ist eine rollende URL — der Pin geht über
# einen datierten Mirror-Ordner + SHA256. Anheben (Reihenfolge einhalten):
#   1. MacPCAN tools/updates/mirror-buildtools.sh --fetch-upstream <YYYY-MM-DD>
#   2. ein AppImage mit dem neuen Satz bauen und wirklich starten
#   3. LD_PIN + beide Checksummen ZUERST in MacPCAN anheben, dann 1:1 hierher
#      und in die uebrigen Apps spiegeln (gleiche Mechanik, gleiche Werte)
# Alte Pin-Ordner bleiben auf dem Mirror liegen — ältere Releases bauen weiter.
LD_PIN="2026-08-10"
LD_SHA256="421ca71d5c69ea97c6309276232990d43df1dcece0edfaa26bbf926ff96ed12e"
LD_QT_SHA256="be1b7e166bf9975cfb694ebe6759ba40502ffc6196440d3e64aa90c4dbd67e9f"
LD_MIRROR="${LD_MIRROR:-https://nobser.de/updates/tools/linuxdeploy}"

# Cache PRO Pin: ein angehobener LD_PIN darf nie einen alten Cache-Eintrag treffen.
TOOLS="${XDG_CACHE_HOME:-$HOME/.cache}/qtmux-appimage/$LD_PIN"

echo "==> 1/4  Release bauen (falls nötig)"
if [[ ! -x "$BUILD_DIR/qtmux" ]]; then
    cmake --preset linux-release
    cmake --build --preset linux-release
    BUILD_DIR="$REPO/build/linux-release"
fi
[[ -x "$BUILD_DIR/qtmux" ]] || { echo "FEHLER: $BUILD_DIR/qtmux nicht gefunden." >&2; exit 1; }

# qmake für linuxdeploy-plugin-qt auffinden (es lokalisiert damit Qt-Libs/-Plugins).
QMAKE_BIN="${QMAKE:-}"
[[ -z "$QMAKE_BIN" ]] && QMAKE_BIN="$(command -v qmake6 || command -v qmake || true)"
[[ -z "$QMAKE_BIN" && -n "${QT_ROOT_DIR:-}" && -x "$QT_ROOT_DIR/bin/qmake6" ]] && QMAKE_BIN="$QT_ROOT_DIR/bin/qmake6"
[[ -x "$QMAKE_BIN" ]] || { echo "FEHLER: qmake nicht gefunden (setze QMAKE oder QT_ROOT_DIR)." >&2; exit 1; }
export QMAKE="$QMAKE_BIN"
echo "    qmake: $QMAKE"

echo "==> 2/4  AppDir aufbauen"
APPDIR="$REPO/dist/AppDir"
# Ein AppImage derselben Version aus einem früheren Lauf sofort weg: Scheitert dieser Lauf
# an einer Prüfung (OpenSSL, Paket-Nachweis TLS 1.3), darf kein altes Image in dist/
# liegen bleiben, wo das Release-Rezept sucht.
rm -f "$OUT"
rm -rf "$APPDIR"; mkdir -p "$APPDIR/usr/bin"
cp "$BUILD_DIR/qtmux" "$APPDIR/usr/bin/qtmux"
# Echo-Plugin mitliefern (MacPCAN ist macOS-only → auf Linux nicht vorhanden).
# PluginHost-Suchpfad 2 ist <App>/plugins relativ zum Binary (usr/bin/plugins).
if [[ -f "$BUILD_DIR/plugins/libqtmux_echo_plugin.so" ]]; then
    mkdir -p "$APPDIR/usr/bin/plugins"
    cp "$BUILD_DIR/plugins/libqtmux_echo_plugin.so" "$APPDIR/usr/bin/plugins/"
    echo "    Echo-Plugin übernommen"
fi
# OpenSSL 3 (TLS 1.3, QTMUX-163; Hub docs/SHARED.md „TLS 1.3: OpenSSL 3 in jeder App“):
# appupdate_bundle_openssl() legt beide Bibliotheken und den Lizenztext nach
# <build>/openssl/. In usr/lib findet Qt sie über den RUNPATH der mitgelieferten
# Qt-Bibliotheken, vor der Kopie des Systems. PFLICHT: Ein System ohne libssl.so.3
# ließe die App sonst ohne jedes TLS-Backend, und der Update-Server nimmt nur TLS 1.3.
mkdir -p "$APPDIR/usr/lib" "$APPDIR/usr/share/doc/openssl"
for ossl in libssl.so.3 libcrypto.so.3 LICENSE.txt; do
    [[ -f "$BUILD_DIR/openssl/$ossl" ]] || {
        echo "FEHLER: $BUILD_DIR/openssl/$ossl fehlt — der Bau muss appupdate_bundle_openssl() rufen (QTMUX_BUNDLE_OPENSSL=ON)." >&2
        exit 1
    }
done
cp -f "$BUILD_DIR/openssl/libssl.so.3" "$BUILD_DIR/openssl/libcrypto.so.3" "$APPDIR/usr/lib/"
cp -f "$BUILD_DIR/openssl/LICENSE.txt" "$APPDIR/usr/share/doc/openssl/LICENSE.txt"
echo "    OpenSSL 3 und Lizenztext übernommen"
# Sonde und OpenSSL-Paket für den Paket-Nachweis kommen aus DEMSELBEN Bauordner.
OSSL_INFO="$BUILD_DIR/qtmux-openssl.txt"
[[ -f "$OSSL_INFO" ]] || { echo "FEHLER: $OSSL_INFO fehlt (appupdate_bundle_openssl, QTMUX_BUNDLE_OPENSSL=ON)." >&2; exit 1; }
OSSL_DIR="$(sed -n 's/^dir=//p' "$OSSL_INFO")"
OSSL_VERSION="$(sed -n 's/^version=//p' "$OSSL_INFO")"
[[ -n "$OSSL_DIR" && -n "$OSSL_VERSION" ]] || { echo "FEHLER: $OSSL_INFO ohne dir= oder version=." >&2; exit 1; }
TLS_PROBE="$BUILD_DIR/tools/tls-probe/tls-probe"
[[ -x "$TLS_PROBE" ]] || { echo "FEHLER: $TLS_PROBE fehlt (Ziel tls-probe)." >&2; exit 1; }
PY="${PYTHON:-python3}"

echo "==> 3/4  linuxdeploy + Qt-Plugin holen (gepinnt, SHA256-verifiziert)"
mkdir -p "$TOOLS"

sha256_of() {
    if command -v sha256sum >/dev/null 2>&1; then
        sha256sum "$1" | cut -d' ' -f1
    else
        shasum -a 256 "$1" | cut -d' ' -f1   # macOS hat kein sha256sum
    fi
}

# Prüft auch den CACHE, nicht nur frische Downloads — sonst hebelt eine einzige
# untergeschobene oder veraltete Cache-Datei den ganzen Pin still aus.
fetch_verified() {  # $1=URL $2=Zieldatei $3=Soll-SHA256
    local url="$1" out="$2" want="$3" got
    if [[ -f "$out" ]]; then
        got="$(sha256_of "$out")"
        if [[ "$got" == "$want" ]]; then
            chmod +x "$out"
            return 0
        fi
        echo "Gecachtes $(basename "$out") hat eine unerwartete Checksumme — lade neu." >&2
        rm -f "$out"
    fi
    echo "    lade $(basename "$out") vom gepinnten Mirror …"
    curl -fL --retry 3 -o "$out" "$url"
    got="$(sha256_of "$out")"
    if [[ "$got" != "$want" ]]; then
        rm -f "$out"
        echo "FEHLER: Checksummen-Abweichung bei $(basename "$out")." >&2
        echo "  erwartet $want" >&2
        echo "  erhalten $got" >&2
        echo "Baue nicht mit einem unverifizierten Build-Tool." >&2
        exit 1
    fi
    chmod +x "$out"
}

# Bewusst KEIN Upstream-Fallback: Bei einem Mirror-Ausfall auf `continuous`
# auszuweichen stellte still genau die Angriffsfläche wieder her, die der Pin schließt.
fetch_verified "$LD_MIRROR/$LD_PIN/linuxdeploy-x86_64.AppImage" \
               "$TOOLS/linuxdeploy-x86_64.AppImage" "$LD_SHA256"
fetch_verified "$LD_MIRROR/$LD_PIN/linuxdeploy-plugin-qt-x86_64.AppImage" \
               "$TOOLS/linuxdeploy-plugin-qt-x86_64.AppImage" "$LD_QT_SHA256"

# GitHub-Runner haben kein FUSE → die Tool-AppImages entpacken-und-ausführen lassen.
export APPIMAGE_EXTRACT_AND_RUN=1
# appimagetool braucht die Zielarchitektur explizit.
export ARCH="${ARCH:-x86_64}"
# Das Qt-Plugin scannt diese Verzeichnisse nach QML-Importen und bündelt die Module.
export QML_SOURCES_PATHS="$REPO/qml"
# linuxdeploy findet das Qt-Plugin über den Namen im PATH.
export PATH="$TOOLS:$PATH"
# Endgültiger AppImage-Name (sonst leitet linuxdeploy ihn aus dem .desktop ab).
export OUTPUT="QTmux-$VERSION-x86_64.AppImage"

echo "==> 4/4  AppImage bauen"
mkdir -p "$REPO/dist"; rm -f "$OUT"
# Zwei Schritte, damit das AppDir vor dem Packen geprüft werden kann.
( cd "$REPO/dist" && "$TOOLS/linuxdeploy-x86_64.AppImage" \
    --appdir "$APPDIR" \
    --executable "$APPDIR/usr/bin/qtmux" \
    --desktop-file "$REPO/installer/qtmux.desktop" \
    --icon-file "$REPO/resources/appicon/qtmux.png" \
    --plugin qt )

# Qts OpenSSL-Plugin muss im AppDir liegen, sonst sind die beiden Bibliotheken totes
# Gewicht. Ob linuxdeploy-plugin-qt die tls-Plugins mitnimmt, wird bei jedem Bau
# geprüft statt angenommen; ebenso, dass usr/lib die beiden Bibliotheken behielt.
[[ -f "$APPDIR/usr/plugins/tls/libqopensslbackend.so" ]] || {
    echo "FEHLER: linuxdeploy-plugin-qt hat usr/plugins/tls/libqopensslbackend.so nicht abgelegt." >&2
    ls -la "$APPDIR/usr/plugins" >&2 || true
    exit 1
}
for ossl in libssl.so.3 libcrypto.so.3; do
    [[ -f "$APPDIR/usr/lib/$ossl" ]] || { echo "FEHLER: usr/lib/$ossl ist verschwunden." >&2; exit 1; }
done

# Paket-Nachweis (TLS 1.3, Hub-Checkliste Punkt 11) am AppDir: Es muss mit seiner
# eigenen OpenSSL gegen einen lokalen Server, der nur TLS 1.3 annimmt, TLS 1.3
# sprechen; die Negativkontrolle ohne die beiden Bibliotheken muss ein anderes
# Backend oder die OpenSSL des Systems zeigen. PFLICHT, auch im CI-Weg.
echo "    Paket-Nachweis TLS 1.3 am AppDir …"
"$PY" -I "$REPO/tools/tls-probe/check_package.py" --app "$APPDIR" --probe "$TLS_PROBE" \
    --openssl "$OSSL_DIR" --expect-version "$OSSL_VERSION" \
    || { echo "FEHLER: Paket-Nachweis TLS 1.3 am AppDir gescheitert." >&2; exit 1; }

( cd "$REPO/dist" && "$TOOLS/linuxdeploy-x86_64.AppImage" \
    --appdir "$APPDIR" \
    --output appimage )

# linuxdeploy legt die AppImage im CWD (dist/) unter $OUTPUT ab.
[[ -f "$REPO/dist/$OUTPUT" ]] && mv -f "$REPO/dist/$OUTPUT" "$OUT" 2>/dev/null || true
[[ -f "$OUT" ]] || { echo "FEHLER: AppImage nicht erzeugt." >&2; exit 1; }
chmod +x "$OUT"

# Derselbe Paket-Nachweis noch einmal am ausgelieferten Inhalt: das fertige AppImage
# ausgepackt (--appimage-extract braucht kein FUSE). Fängt einen Fehler zwischen
# geprüftem AppDir und Image; ein rotes Image bleibt nicht in dist/ liegen.
XDIR="$(mktemp -d "${TMPDIR:-/tmp}/qtmux-appimage-check.XXXXXX")"
if ! ( cd "$XDIR" && env -u APPIMAGE_EXTRACT_AND_RUN "$OUT" --appimage-extract >/dev/null ); then
    rm -rf "$XDIR" "$OUT"
    echo "FEHLER: Das fertige AppImage ließ sich nicht auspacken — AppImage gelöscht." >&2
    exit 1
fi
echo "    Paket-Nachweis TLS 1.3 am ausgepackten AppImage …"
if ! "$PY" -I "$REPO/tools/tls-probe/check_package.py" --app "$XDIR/squashfs-root" \
        --probe "$TLS_PROBE" --openssl "$OSSL_DIR" --expect-version "$OSSL_VERSION"; then
    rm -rf "$XDIR" "$OUT"
    echo "FEHLER: Paket-Nachweis TLS 1.3 am ausgepackten AppImage gescheitert — AppImage gelöscht." >&2
    exit 1
fi
rm -rf "$XDIR"
echo "Fertig: $OUT"
du -h "$OUT" | cut -f1 | xargs -I{} echo "  Größe: {}"
