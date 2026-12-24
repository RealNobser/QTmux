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
    _qtmux_ps0                       # hat jemand PS0 neu gesetzt?
    return "$exit"                   # was dahinter in PROMPT_COMMAND steht, sieht den Code des Befehls
}

# Befehlsstart ab bash 4.4: PS0 gibt bash genau dann aus, wenn eine eingegebene Zeile gelesen ist und bevor sie läuft. Unser Stück
# steht vorne, dahinter bleibt, was der Anwender hat.
_qtmux_ps0() {
    ((BASH_VERSINFO[0] * 100 + BASH_VERSINFO[1] >= 404)) || return 0
    case "${PS0-}" in
        *'133;C'*) ;;
        *) PS0='\e]133;C\a'"${PS0-}" ;;
    esac
}

# Befehlsstart davor (macOS: 3.2). Dort gibt es nur den DEBUG-Trap, und der läuft auch vor jedem Befehl in PROMPT_COMMAND. Meldete
# er den, hielte QTmux die wartende Shell für beschäftigt. Er vergleicht darum mit den Stücken von PROMPT_COMMAND zwischen
# Semikolon und Zeilenumbruch, als Text; ausgewertet wird davon nichts.
# Im Zweifel wird gemeldet: Fälschlich beschäftigt ist lästig, aber einer fälschlich wartenden Shell schickt die Warteschlange Text
# in das laufende Programm. Grenzen:
#   - Verwickeltes in PROMPT_COMMAND (Verzweigung, Pipeline, Semikolon in einer Zeichenkette) meldet einen Start, ebenso ein mit
#     `bind -x` an eine Taste gebundener Befehl.
#   - Tippt der Mensch wörtlich ein solches Stück, bleibt die Meldung aus.
_qtmux_preexec() {
    local nl=$'\n' tab=$'\t'
    ((BASH_SUBSHELL == 0)) || return 0      # sonst stünde die Meldung in der Ausgabe von $(…)
    if [ "${PROMPT_COMMAND-}" != "$_qtmux_seen" ]; then
        _qtmux_seen=${PROMPT_COMMAND-}
        _qtmux_own=$nl${_qtmux_seen//;/$nl}$nl
        _qtmux_own=${_qtmux_own//$tab/ }
        while case "$_qtmux_own" in *"$nl "* | *" $nl"*) ;; *) false ;; esac; do
            _qtmux_own=${_qtmux_own//$nl /$nl}
            _qtmux_own=${_qtmux_own// $nl/$nl}
        done
    fi
    case "$_qtmux_own" in *"$nl$BASH_COMMAND$nl"*) return 0 ;; esac
    # Mit `set -T` oder extdebug läuft der Trap auch in Funktionen: nicht für eine, die PROMPT_COMMAND aufrief.
    local outer=${FUNCNAME[${#FUNCNAME[@]} - 1]}
    case "$_qtmux_own" in *"$nl$outer$nl"* | *"$nl$outer "*) return 0 ;; esac
    printf '\e]133;C\a'
    return 0
}

# Einrichten, nur in einer interaktiven Shell. Die Helfer unten gibt es überall.
case $- in
    *i*)
        # precmd-Äquivalent über PROMPT_COMMAND, einmal und davor. Bestehendes bleibt, auch sein Typ (Text oder, ab bash 5.1,
        # Liste), und das Ende bleibt frei: Manche Prompt-Werkzeuge verlangen, dort der Letzte zu sein.
        case "${PROMPT_COMMAND[*]-}" in
            *_qtmux_prompt*) ;;
            *) PROMPT_COMMAND="_qtmux_prompt${PROMPT_COMMAND:+; $PROMPT_COMMAND}" ;;
        esac
        if ((BASH_VERSINFO[0] * 100 + BASH_VERSINFO[1] >= 404)); then
            _qtmux_ps0
        else
            _qtmux_seen= _qtmux_own=
            trap _qtmux_preexec DEBUG
        fi
        ;;
esac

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
