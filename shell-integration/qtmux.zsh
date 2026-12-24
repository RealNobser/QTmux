# QTmux Shell-Integration für zsh (OSC 133 / FinalTerm-Prompt-Marker).
#
# Damit erkennt QTmux den Befehls-Lebenszyklus: laufend / fertig / Exit-Code,
# und meldet "Aufmerksamkeit", wenn ein Befehl in einer nicht-fokussierten
# Session fertig wird.
#
# Installation: in ~/.zshrc ergänzen:
#     source /pfad/zu/qtmux/shell-integration/qtmux.zsh

# Prozent-Kodierung für die OSC-7-URL. Läuft in einer Subshell, damit LC_ALL=C lokal
# bleibt: nur so werden Nicht-ASCII-Zeichen BYTEWEISE kodiert ("ä" -> %C3%A4). Ohne
# externe Werkzeuge, damit die Integration auch in kargen Umgebungen trägt.
_qtmux_urlencode() (
    LC_ALL=C
    str="$1"
    while [ -n "$str" ]; do
        safe="${str%%[!a-zA-Z0-9/:_.~-]*}"   # längstes unbedenkliches Stück
        builtin printf '%s' "$safe"
        str="${str#"$safe"}"
        if [ -n "$str" ]; then
            # Erstes Byte des Rests kodieren. Die Maske ist Pflicht: manche Shells
            # (bash) liefern für Bytes >= 0x80 eine NEGATIVE Zahl (signed char) und
            # schrieben sonst "%FFFFFFFFFFFFFFC3" statt "%C3" — bei jedem Umlaut.
            byte=$(builtin printf '%d' "'$str")
            builtin printf '%%%02X' "$((byte & 0xFF))"
            str="${str#?}"
        fi
    done
)

# Meldungen gehen ans Terminal, nie an die Standardausgabe: Nach `exec > datei` ist das die Datei des Anwenders. Ohne steuerndes
# Terminal keine Meldung und kein Fehler: Mit `setopt ERR_EXIT` endete die Shell sonst am Prompt. `builtin`, damit keine
# gleichnamige Funktion des Anwenders läuft. Hat er printf abgeschaltet (`disable printf`), gibt es keine Meldungen, still.
_qtmux_tell() {
    { builtin printf "$@" > /dev/tty; } 2> /dev/null || return 0
}

# OSC 7: die Shell meldet ihr Arbeitsverzeichnis selbst (QTMUX-108). Der einzige Weg,
# der auch über ssh und in Containern stimmt — dort kennt QTmux den Ort sonst nicht.
_qtmux_cwd() {
    _qtmux_tell '\e]7;file://%s%s\a' \
        "${HOST:-${HOSTNAME:-$(hostname 2>/dev/null)}}" "$(_qtmux_urlencode "$PWD" 2> /dev/null)"
}

_qtmux_precmd() {
    local exit=$?
    _qtmux_tell '\e]133;D;%s\a' "$exit"   # vorheriger Befehl beendet (mit Exit-Code)
    _qtmux_tell '\e]133;A\a'              # neue Prompt beginnt
    _qtmux_cwd                            # Arbeitsverzeichnis melden (OSC 7)
}
_qtmux_preexec() {
    _qtmux_tell '\e]133;C\a'         # Befehl startet
}

# Einrichten, nur in einer interaktiven Shell: preexec läuft auch in einem Skript, das diese Datei liest. Die Helfer unten gibt es
# überall.
if [[ -o interactive ]]; then
    autoload -Uz add-zsh-hook
    add-zsh-hook precmd  _qtmux_precmd
    add-zsh-hook preexec _qtmux_preexec
fi

# Notification aus Skripten/Agenten senden:  qtmux-notify "Text"
qtmux-notify() { builtin printf '\e]9;%s\a' "$*"; }

# Strukturiertes Agenten-Ereignis für die Inter-Agenten-Benachrichtigung senden:
#     qtmux-event done|question|error|info "Text"
# Für die interaktive Shell. In Agenten-Hooks (z. B. Claude Codes Stop-Hook) kommt es nicht an, weil der Agent deren
# Standardausgabe behält; dafür gibt es qtmux-emit.sh. Ein abonnierender Agent in einer
# anderen Session wird per MCP (wait_for_events) benachrichtigt und erhält diese
# Session-ID, um hier weiterzuarbeiten. ';' im Text wird durch ',' ersetzt (Trenner).
qtmux-event() {
    local kind="$1"; shift
    local text="$*"
    builtin printf '\e]777;qtmux-event;%s;%s\a' "$kind" "${text//;/,}"
}
