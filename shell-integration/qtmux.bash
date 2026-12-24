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
        builtin printf '%s' "$safe"
        str="${str#"$safe"}"
        if [ -n "$str" ]; then
            # Erstes Byte des Rests kodieren. Die Maske ist Pflicht: bash liefert für
            # Bytes >= 0x80 eine NEGATIVE Zahl (signed char) und schriebe sonst
            # "%FFFFFFFFFFFFFFC3" statt "%C3" — bei jedem Umlaut im Pfad.
            byte=$(builtin printf '%d' "'$str")
            builtin printf '%%%02X' "$((byte & 0xFF))"
            str="${str#?}"
        fi
    done
)

# Meldungen gehen ans Terminal, nie an die Standardausgabe: In `for …; done > datei` und nach `exec > datei` ist das die Datei des
# Anwenders. Ohne steuerndes Terminal (etwa `ssh host bash -i` ohne `-t`) keine Meldung und kein Fehler: Mit `set -e` endete die Shell
# sonst am Prompt. `builtin`, damit nie eine gleichnamige Funktion des Anwenders läuft.
_qtmux_tell() {
    { builtin printf "$@" > /dev/tty; } 2> /dev/null || return 0
}

# OSC 7: die Shell meldet ihr Arbeitsverzeichnis selbst (QTMUX-108). Der einzige Weg,
# der auch über ssh und in Containern stimmt — dort kennt QTmux den Ort sonst nicht.
_qtmux_cwd() {
    _qtmux_tell '\e]7;file://%s%s\a' \
        "${HOSTNAME:-$(hostname 2>/dev/null)}" "$(_qtmux_urlencode "$PWD")"
}

_qtmux_prompt() {
    local exit=$?
    _qtmux_tell '\e]133;D;%s\a' "$exit"  # vorheriger Befehl beendet (mit Exit-Code)
    _qtmux_tell '\e]133;A\a'              # neue Prompt beginnt
    _qtmux_cwd                            # Arbeitsverzeichnis melden (OSC 7)
    _qtmux_ps0                            # hat jemand PS0 neu gesetzt?
    _qtmux_armed=1                        # der nächste Befehl des Menschen meldet einen Start
    case $- in *e*) return 0 ;; esac      # mit `set -e` beendete ein Code ungleich 0 hier die Shell
    return "$exit"                        # was dahinter in PROMPT_COMMAND steht, sieht den Code des Befehls
}

# Befehlsstart ab bash 4.4: PS0 gibt bash genau dann aus, wenn eine eingegebene Zeile gelesen ist und bevor sie läuft. Unser Stück
# steht vorne, dahinter bleibt, was der Anwender hat.
# Setzt ein Werkzeug hinter uns PS0 bei jedem Prompt neu, ist unser Stück jedes Mal wieder fort. Beim zweiten Mal in Folge kommt
# darum der Trap der alten bash dazu und bleibt. Hat der Anwender selbst einen DEBUG-Trap, stellt bash ihn wieder her, sobald
# diese Funktion endet: Seiner gilt, und es kommt weiter kein Start.
_qtmux_ps0() {
    ((BASH_VERSINFO[0] * 100 + BASH_VERSINFO[1] >= 404)) || return 0
    case "${PS0-}" in
        *'133;C'*) _qtmux_healed=0; return 0 ;;
    esac
    PS0='\e]133;C\a'"${PS0-}"
    _qtmux_healed=$((_qtmux_healed + 1))
    if ((_qtmux_healed == 2)); then builtin trap _qtmux_preexec DEBUG; fi
}

# Befehlsstart davor (macOS: 3.2), und wo PS0 nicht hält. Dort gibt es nur den DEBUG-Trap, und der läuft auch vor jedem Befehl in PROMPT_COMMAND. Meldete
# er den, hielte QTmux die wartende Shell für beschäftigt. Er vergleicht darum mit den Stücken von PROMPT_COMMAND zwischen
# Semikolon und Zeilenumbruch, als Text; ausgewertet wird davon nichts.
# Im Zweifel wird gemeldet: Fälschlich beschäftigt ist lästig, aber einer fälschlich wartenden Shell schickt die Warteschlange Text
# in das laufende Programm. Grenzen:
#   - Einen Start meldet weiter: Verwickeltes in PROMPT_COMMAND (Verzweigung, Pipeline, Umleitung, Semikolon in einer Zeichenkette),
#     ein mit `bind -x` an eine Taste gebundener Befehl und, mit `set -T`, die Vervollständigung mit Tab.
#   - Tippt der Mensch wörtlich ein solches Stück, bleibt die Meldung aus.
#   - Hat der Anwender schon einen DEBUG-Trap, stellt bash ihn nach dem Lesen dieser Datei wieder her, und es kommt nie eine
#     Meldung. Ebenso nicht für eine getippte Unter-Shell `( … )` und eine Pipeline nur aus zusammengesetzten Gliedern: Solange
#     sie laufen, gilt die Shell als wartend.
_qtmux_preexec() {
    local nl=$'\n' blank=$' \t' entry piece
    local IFS=$nl                           # so trennt "${PROMPT_COMMAND[*]}" die Einträge einer Liste
    [ -n "$_qtmux_armed" ] || return 0      # eine Meldung je Prompt genügt
    ((BASH_SUBSHELL == 0)) || return 0      # $(…) im Prompt ist kein Befehl, und abschalten könnte die Unter-Shell hier nichts
    if [ "${PROMPT_COMMAND[*]-}" != "$_qtmux_seen" ]; then
        _qtmux_seen=${PROMPT_COMMAND[*]-}
        _qtmux_own=$nl
        for entry in ${PROMPT_COMMAND[@]+"${PROMPT_COMMAND[@]}"}; do
            entry=${entry//;/$nl}$nl
            while [ -n "$entry" ]; do
                piece=${entry%%"$nl"*}
                entry=${entry#*"$nl"}
                piece=${piece#"${piece%%[!$blank]*}"}       # Leerraum vorne und hinten weg
                piece=${piece%"${piece##*[!$blank]}"}
                _qtmux_own+=$piece$nl
            done
        done
    fi
    case "$_qtmux_own" in *"$nl$BASH_COMMAND$nl"*) return 0 ;; esac
    # Mit `set -T` oder extdebug läuft der Trap auch in Funktionen: nicht für eine, die PROMPT_COMMAND aufrief.
    local outer=${FUNCNAME[${#FUNCNAME[@]} - 1]-}
    if [ -n "$outer" ]; then
        case "$_qtmux_own" in *"$nl$outer$nl"* | *"$nl$outer "*) return 0 ;; esac
    fi
    _qtmux_armed=
    _qtmux_tell '\e]133;C\a'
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
        _qtmux_seen= _qtmux_own= _qtmux_armed= _qtmux_healed=0
        if ((BASH_VERSINFO[0] * 100 + BASH_VERSINFO[1] >= 404)); then
            _qtmux_ps0
            _qtmux_healed=0
        else
            builtin trap _qtmux_preexec DEBUG
        fi
        ;;
esac

# Notification aus Skripten/Agenten senden:  qtmux-notify "Text"
qtmux-notify() { builtin printf '\e]9;%s\a' "$*"; }

# Strukturiertes Agenten-Ereignis für die Inter-Agenten-Benachrichtigung senden:
#     qtmux-event done|question|error|info "Text"
# Gedacht für Agenten-Hooks (z. B. Claude Codes Stop-Hook -> 'qtmux-event done "…"',
# Notification-Hook -> 'qtmux-event question "…"'). Ein abonnierender Agent in einer
# anderen Session wird per MCP (wait_for_events) benachrichtigt und erhält diese
# Session-ID, um hier weiterzuarbeiten. ';' im Text wird durch ',' ersetzt (Trenner).
qtmux-event() {
    local kind="$1"; shift
    local text="$*"
    builtin printf '\e]777;qtmux-event;%s;%s\a' "$kind" "${text//;/,}"
}
