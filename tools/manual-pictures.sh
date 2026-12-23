#!/bin/sh
# Erzeugt die Bilder des Handbuch-Kapitels „Rollen und Hierarchie“ neu, deutsch und englisch:
#   tools/manual-pictures.sh <bauverzeichnis> [zielordner]
# Bedient das Hauptfenster aus dem Bau mit der Maus (tests/manualpictures.inc). Alles darin ist
# erfunden: eigenes Heimatverzeichnis, eigene Projekte, ein Platzhalter statt eines Agenten.
# Nur macOS und Linux (braucht /bin/zsh). Danach jedes Bild ansehen, bevor es eingecheckt wird.
set -eu
[ $# -ge 1 ] || { echo "Aufruf: $0 <bauverzeichnis> [zielordner]" >&2; exit 2; }
here=$(cd "$(dirname "$0")/.." && pwd)
build=$(cd "$1" && pwd)
out=${2:-$here/docs/manual/images/roles}
test_bin=$build/tests/test_overviewmain
[ -x "$test_bin" ] || { echo "Fehlt: $test_bin (Ziel test_overviewmain bauen)" >&2; exit 2; }
[ -x /bin/zsh ] || { echo "Braucht /bin/zsh." >&2; exit 2; }
mkdir -p "$out"
out=$(cd "$out" && pwd)
# Fester, kurzer Name: Ein Feld im Rollensatz-Dialog zeigt den ganzen Pfad.
tmp=/tmp/demo
mkdir "$tmp" || { echo "$tmp gibt es schon; bitte erst nachsehen, was es ist." >&2; exit 2; }
trap 'rm -rf "$tmp"' EXIT
trap 'exit 1' HUP INT TERM
home=$(cd "$tmp" && pwd -P)
for l in de en; do
    if [ $l = de ]; then dirs="Projekte/Wetterstation Projekte/Kiosk Projekte/Handbuch"; else dirs="Projects/Weather Projects/Kiosk Projects/Manual"; fi
    rm -rf "$home/bin" "$home/Projekte" "$home/Projects"; mkdir -p "$home/bin"; : > "$home/.qtmux-manual"
    for d in $dirs; do
        mkdir -p "$home/$d/.git/objects" "$home/$d/.git/refs/heads"
        echo "ref: refs/heads/main" > "$home/$d/.git/HEAD"
    done
    printf '#!/bin/sh\nstty -echo 2>/dev/null\nprintf "\\n  Demo agent\\n\\n  > "\nexec cat >/dev/null\n' > "$home/bin/claude"
    chmod +x "$home/bin/claude"
    # Ein langer Durchgang, der vor jedem Bild das Ende der letzten Meldung abwartet: rund eine Minute,
    # also mehr als die 60 s, nach denen ein Testfall sonst als Hänger gilt (tests/TestSpeaks.h).
    env -i HOME="$home" ZDOTDIR="$home" TMPDIR="$tmp" PATH="$home/bin:/usr/bin:/bin" LANG=en_US.UTF-8 PROMPT='%1~ %% ' \
        QTEST_FUNCTION_TIMEOUT=180000 QT_QPA_PLATFORM=offscreen QT_SCALE_FACTOR="${QTMUX_MANUAL_SCALE:-2}" \
        QTMUX_MANUAL_SHOT_DIR="$out" QTMUX_MANUAL_LANG=$l \
        "$test_bin" manualPictures
done
