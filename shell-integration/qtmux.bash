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

# Bash führt den DEBUG-Trap auch für jeden Befehl in PROMPT_COMMAND aus. Steht dort noch etwas anderes (`history -a`, ein
# Prompt-Werkzeug), käme nach dem Prompt sofort „Befehl startet“, und QTmux hielte die wartende Shell für beschäftigt. Darum
# rahmen zwei Befehle den Rest ein: Der erste meldet das Ende des vorigen Befehls, der letzte den Prompt; dazwischen
# schweigt der Trap.
_qtmux_prompt() {
    local exit=$?
    _qtmux_armed=
    printf '\e]133;D;%s\a' "$exit"   # vorheriger Befehl beendet (mit Exit-Code)
    _qtmux_cwd                       # Arbeitsverzeichnis melden (OSC 7)
    _qtmux_hook                      # hat sich jemand dahinter eingetragen? (wirkt ab dem nächsten Prompt)
}
_qtmux_ready() {
    printf '\e]133;A\a'              # neue Prompt beginnt
    _qtmux_armed=1                   # der nächste Befehl kommt vom Menschen
}
# _qtmux_ready ans Ende von PROMPT_COMMAND (ab bash 5.1 darf das eine Liste sein), Bestehendes bleibt.
_qtmux_hook() {
    local i last=0
    # Vor bash 5.1 läuft von einer Liste nur der erste Eintrag.
    if ((BASH_VERSINFO[0] * 100 + BASH_VERSINFO[1] >= 501)); then
        for i in "${!PROMPT_COMMAND[@]}"; do last=$i; done
    fi
    case "${PROMPT_COMMAND[last]}" in *_qtmux_ready) return ;; esac
    for i in "${!PROMPT_COMMAND[@]}"; do
        case "${PROMPT_COMMAND[i]}" in
            *_qtmux_ready*) PROMPT_COMMAND[i]="${PROMPT_COMMAND[i]//_qtmux_ready/:}" ;;
        esac
    done
    PROMPT_COMMAND[last]="${PROMPT_COMMAND[last]}"$'\n''_qtmux_ready'
}
# precmd-Äquivalent über PROMPT_COMMAND (bestehendes erhalten):
_qtmux_armed=
case "${PROMPT_COMMAND:-}" in
    _qtmux_prompt*) ;;               # schon eingerichtet, die Datei wurde zweimal gelesen
    *) PROMPT_COMMAND="_qtmux_prompt${PROMPT_COMMAND:+; $PROMPT_COMMAND}" ;;
esac
_qtmux_hook

# Befehlsstart über DEBUG-Trap (feuert vor jedem Kommando). Ein einzelnes Wort, weil Prompt-Werkzeuge einen vorhandenen Trap
# auslesen und weiterreichen.
_qtmux_preexec() {
    if [ -n "$_qtmux_armed" ] && [ "$BASH_COMMAND" != _qtmux_prompt ]; then printf '\e]133;C\a'; fi
    return 0
}
trap _qtmux_preexec DEBUG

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
