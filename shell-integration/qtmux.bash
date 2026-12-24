# QTmux Shell-Integration für bash (OSC 133 / FinalTerm-Prompt-Marker).
#
# Damit erkennt QTmux den Befehls-Lebenszyklus: laufend / fertig / Exit-Code,
# und meldet "Aufmerksamkeit", wenn ein Befehl in einer nicht-fokussierten
# Session fertig wird.
#
# Installation: in ~/.bashrc ergänzen:
#     source /pfad/zu/qtmux/shell-integration/qtmux.bash

# Prozent-Kodierung für die OSC-7-URL. Läuft in einer Subshell, damit LC_ALL=C lokal
# bleibt: nur so werden Nicht-ASCII-Zeichen BYTEWEISE kodiert ("ä" -> %C3%A4). Ohne
# externe Werkzeuge, damit die Integration auch in kargen Umgebungen trägt.
_qtmux_urlencode() (
    LC_ALL=C
    str="$1"
    while [ -n "$str" ]; do
        safe="${str%%[!a-zA-Z0-9/:_.~-]*}"   # längstes unbedenkliches Stück
        printf '%s' "$safe"
        str="${str#"$safe"}"
        if [ -n "$str" ]; then
            # Erstes Byte des Rests kodieren. Die Maske ist Pflicht: bash liefert für
            # Bytes >= 0x80 eine NEGATIVE Zahl (signed char) und schriebe sonst
            # "%FFFFFFFFFFFFFFC3" statt "%C3" — bei jedem Umlaut im Pfad.
            byte=$(printf '%d' "'$str")
            printf '%%%02X' "$((byte & 0xFF))"
            str="${str#?}"
        fi
    done
)

# OSC 7: die Shell meldet ihr Arbeitsverzeichnis selbst (QTMUX-108). Der einzige Weg,
# der auch über ssh und in Containern stimmt — dort kennt QTmux den Ort sonst nicht.
_qtmux_cwd() {
    printf '\e]7;file://%s%s\a' \
        "${HOSTNAME:-$(hostname 2>/dev/null)}" "$(_qtmux_urlencode "$PWD")"
}

_qtmux_prompt() {
    local exit=$?
    printf '\e]133;D;%s\a' "$exit"   # vorheriger Befehl beendet (mit Exit-Code)
    printf '\e]133;A\a'              # neue Prompt beginnt
    _qtmux_cwd                       # Arbeitsverzeichnis melden (OSC 7)
    return "$exit"                   # was dahinter in PROMPT_COMMAND steht, sieht den Code des Befehls
}
# precmd-Äquivalent über PROMPT_COMMAND, einmal und davor. Bestehendes bleibt, auch sein Typ (Text oder, ab bash 5.1, Liste),
# und das Ende bleibt frei: Manche Prompt-Werkzeuge verlangen, dort der Letzte zu sein.
case "${PROMPT_COMMAND[*]-}" in
    *_qtmux_prompt*) ;;
    *) PROMPT_COMMAND="_qtmux_prompt${PROMPT_COMMAND:+; $PROMPT_COMMAND}" ;;
esac

# Befehlsstart. Er muss vom Menschen kommen: Meldete ihn auch ein Befehl aus PROMPT_COMMAND, hielte QTmux die wartende Shell für
# beschäftigt.
if ((BASH_VERSINFO[0] * 100 + BASH_VERSINFO[1] >= 404)); then
    # PS0 gibt bash genau dann aus, wenn eine eingegebene Zeile gelesen ist und bevor sie läuft. Kein Trap nötig.
    case "${PS0-}" in
        *'133;C'*) ;;
        *) PS0='\e]133;C\a'"${PS0-}" ;;
    esac
else
    # Ältere bash (macOS: 3.2) kennt nur den DEBUG-Trap, und der läuft auch vor jedem Befehl in PROMPT_COMMAND. Darum wird
    # verglichen, gleich wer sich dort wann einträgt. Tippt der Mensch wörtlich denselben Befehl, bleibt die Meldung aus.
    # Grenze: Ein mit `bind -x` an eine Taste gebundener Befehl meldet unter 3.2 weiter einen Start.
    _qtmux_preexec() {
        case $- in *T*) [ -z "${FUNCNAME[1]-}" ] || return 0 ;; esac    # set -T: nicht für jede Zeile einer Funktion
        [ -z "${READLINE_LINE+x}${COMP_LINE+x}" ] || return 0           # bind -x und Tab, ab bash 4
        if [ "${PROMPT_COMMAND-}" != "${_qtmux_seen-}" ]; then
            _qtmux_seen=${PROMPT_COMMAND-}
            _qtmux_split
        fi
        case "$_qtmux_own" in *$'\n'"$BASH_COMMAND"$'\n'*) return 0 ;; esac
        printf '\e]133;C\a'
        return 0
    }
    # PROMPT_COMMAND in einzelne Befehle zerlegen, je eine Zeile, in derselben Schreibweise wie BASH_COMMAND: Als Rumpf einer
    # Funktion gelesen (nicht ausgeführt), gibt `declare -f` sie so aus.
    _qtmux_split() {
        local text nl=$'\n' word
        eval "_qtmux_body() { $_qtmux_seen$nl}" 2>/dev/null
        text=$(declare -f _qtmux_body)
        unset -f _qtmux_body
        for word in ' && ' ' || ' ' | ' '; then' '; do' '; ' ';' 'if ' 'elif ' 'while ' 'until ' '! ' '( ' ' )' '    '; do
            text=${text//"$word"/$nl}
        done
        _qtmux_own=$nl$text$nl
    }
    _qtmux_seen= _qtmux_own=
    trap _qtmux_preexec DEBUG
fi

# Notification aus Skripten/Agenten senden:  qtmux-notify "Text"
qtmux-notify() { printf '\e]9;%s\a' "$*"; }

# Strukturiertes Agenten-Ereignis für die Inter-Agenten-Benachrichtigung senden:
#     qtmux-event done|question|error|info "Text"
# Gedacht für Agenten-Hooks (z. B. Claude Codes Stop-Hook -> 'qtmux-event done "…"',
# Notification-Hook -> 'qtmux-event question "…"'). Ein abonnierender Agent in einer
# anderen Session wird per MCP (wait_for_events) benachrichtigt und erhält diese
# Session-ID, um hier weiterzuarbeiten. ';' im Text wird durch ',' ersetzt (Trenner).
qtmux-event() {
    local kind="$1"; shift
    local text="$*"
    printf '\e]777;qtmux-event;%s;%s\a' "$kind" "${text//;/,}"
}
