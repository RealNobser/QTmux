#!/bin/sh
# QTmux: UMSTIEG auf die exakte Wiederherstellung — die Kennung der Unterhaltung JEDER
# laufenden Claude-Code-Sitzung an QTmux melden, bevor QTmux für das Update beendet wird.
#
# Wozu: Fassungen vor der exakten Wiederherstellung kennen von keiner Sitzung die Kennung
# ihrer Unterhaltung. Nach dem Update gilt dann einmalig eine Übergangsregel — sitzen
# mehrere Agenten im selben Verzeichnis, beginnen sie ein neues Gespräch. Dieses Skript
# holt das nach: Es ordnet jedem laufenden Agenten seine QTmux-Sitzung und seine
# Unterhaltung zu und meldet die Kennung über das MCP-Tool 'set_agent_session'. Die alte
# Fassung speichert sie beim Beenden mit, die neue startet damit genau dieses Gespräch.
#
#   qtmux-migrate-sessions.sh              nur zeigen, was gemeldet würde (schreibt nichts)
#   qtmux-migrate-sessions.sh --apply      melden und ein Protokoll schreiben
#   qtmux-migrate-sessions.sh --out DATEI  Ort des Protokolls (Vorgabe mit --apply:
#                                          ~/qtmux-migration-<Zeit>.txt)
#   qtmux-migrate-sessions.sh --port N     Port des MCP-Servers (Vorgabe $QTMUX_MCP_PORT,
#                                          sonst 7345)
#   qtmux-migrate-sessions.sh --force      auch gegen eine Fassung, die selbst meldet.
#                                          Nur für Tests: Dort zählt aus einer QTmux-Sitzung
#                                          heraus die AUFRUFENDE Sitzung, nicht die genannte.
#
# Danach: QTmux SAUBER beenden (die alte Fassung speichert nur dann), das Update
# installieren, starten. Das Protokoll ist die Rückfallebene — mit
#     cd <Verzeichnis> && claude --resume <Kennung>
# kommt jedes Gespräch auch von Hand zurück.
#
# Woher die Angaben kommen:
#   ${CLAUDE_CONFIG_DIR:-~/.claude}/sessions/<pid>.json
#                        Claude Code führt je laufendem Prozess eine Datei mit "pid",
#                        "sessionId", "cwd" und "procStart". ⚠️ Undokumentiert; belegt an
#                        Claude Code 2.1.339 und 2.1.353.
#   Umgebung des Prozesses   QTMUX_SESSION_ID — QTmux gibt sie jeder seiner Shells mit.
#   MCP list_sessions        welche Sitzungen offen sind und wo QTmux einen Agenten kennt.
#
# Schutz vor falscher Zuordnung: Die Startzeit des Prozesses muss zur Datei passen (eine
# liegengebliebene Datei, deren Prozessnummer inzwischen ein anderes Programm trägt, fällt
# so heraus), und nennen zwei Prozesse einer Sitzung verschiedene Kennungen, wird für diese
# Sitzung nichts gemeldet.
#
# Exit: 0 = alle von QTmux erkannten Agenten zugeordnet (und mit --apply gemeldet)
#       1 = mindestens ein Agent blieb ohne Meldung (steht in der Ausgabe)
#       2 = falscher Aufruf
#       3 = QTmux nicht erreichbar oder Antwort nicht lesbar — NICHTS geprüft
#
# Nur macOS/Linux (unter Windows: qtmux-migrate-sessions.ps1), nur Claude Code. Andere
# Agenten melden ihre Kennung selbst über
# 'set_agent_session'. Bewusst POSIX-sh und ohne jq — wie qtmux-emit.sh.

APPLY=0
FORCE=0
OUT=""
PORT="${QTMUX_MCP_PORT:-7345}"

case "${LC_ALL:-${LC_MESSAGES:-${LANG:-}}}" in de*) DE=1 ;; *) DE=0 ;; esac
say() { if [ "$DE" = 1 ]; then printf '%s\n' "$1"; else printf '%s\n' "$2"; fi; }

while [ $# -gt 0 ]; do
    case "$1" in
        --apply) APPLY=1 ;;
        --force) FORCE=1 ;;
        --out)   [ $# -ge 2 ] || { say "--out braucht einen Dateinamen." "--out needs a file name." >&2; exit 2; }
                 OUT="$2"; shift ;;
        --port)  [ $# -ge 2 ] || { say "--port braucht eine Zahl." "--port needs a number." >&2; exit 2; }
                 PORT="$2"; shift ;;
        -h|--help) sed -n '2,24p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) say "Unbekanntes Argument: $1" "Unknown argument: $1" >&2; exit 2 ;;
    esac
    shift
done
case "$PORT" in *[!0-9]*|"") say "Port ist keine Zahl: $PORT" "Port is not a number: $PORT" >&2; exit 2 ;; esac

CLAUDE_DIR="${CLAUDE_CONFIG_DIR:-$HOME/.claude}"
# Trenner der Zwischenlisten: das ASCII-Zeichen „Unit Separator“. Ein Tabulator ginge
# nicht — als Leerraum-Trenner schluckt 'read' leere Felder, und eine Sitzung ohne Agent
# hat eines.
SEP=$(printf '\037')

umask 077
WORK=$(mktemp -d "${TMPDIR:-/tmp}/qtmux-migrate.XXXXXX") || exit 3
trap 'rm -rf "$WORK"' EXIT
trap 'exit 3' HUP INT TERM

# Ein MCP-Werkzeug aufrufen; die Antwort geht auf die Standardausgabe.
call() {
    curl -s --noproxy '*' --max-time 10 \
         -X POST "http://127.0.0.1:$PORT/mcp" \
         -H 'Content-Type: application/json' \
         -d "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"$1\",\"arguments\":$2}}"
}

# ── 1. Was QTmux kennt ──────────────────────────────────────────────────────────────────
if ! call list_sessions '{}' > "$WORK/reply" 2>/dev/null || [ ! -s "$WORK/reply" ]; then
    say "QTmux antwortet nicht auf Port $PORT. Nichts geprüft." \
        "QTmux does not answer on port $PORT. Nothing checked." >&2
    exit 3
fi
if ! grep -q '"result"' "$WORK/reply" || ! grep -q 'workingDir' "$WORK/reply"; then
    say "Antwort von Port $PORT ist keine Sitzungsliste. Nichts geprüft." \
        "The answer from port $PORT is not a session list. Nothing checked." >&2
    exit 3
fi
if [ "$FORCE" = 0 ] && grep -q 'restoreOutcome' "$WORK/reply"; then
    say "Diese QTmux-Fassung erfährt die Kennungen selbst (Hook qtmux-agent-session.sh). Nichts zu tun." \
        "This QTmux version learns the IDs itself (hook qtmux-agent-session.sh). Nothing to do."
    exit 0
fi

# Die Liste steckt als Zeichenkette in der Antwort: Anführungszeichen entschärfen, je
# Sitzung eine Zeile. Felder: Nummer, Agent, Verzeichnis, Titel.
field() { printf '%s' "$1" | sed -n 's/.*"'"$2"'":"\([^"]*\)".*/\1/p'; }
tr -d '\n\r' < "$WORK/reply" | sed 's/\\"/"/g' | awk '{ gsub(/\},\{/, "}\n{"); print }' > "$WORK/objects"
: > "$WORK/sessions"
while IFS= read -r obj; do
    id=$(printf '%s' "$obj" | sed -n 's/.*"id":\([0-9][0-9]*\).*/\1/p')
    [ -n "$id" ] || continue
    printf '%s\037%s\037%s\037%s\n' "$id" "$(field "$obj" agentId)" "$(field "$obj" workingDir)" \
           "$(field "$obj" title | tr '\t\037' '  ')" >> "$WORK/sessions"
done < "$WORK/objects"

# ── 2. Was läuft ────────────────────────────────────────────────────────────────────────
# Kandidaten: Nummer der QTmux-Sitzung, Kennung, Prozessnummer, Verzeichnis.
: > "$WORK/candidates"
norm() { tr -s ' ' | sed 's/^ //; s/ $//'; }
for f in "$CLAUDE_DIR"/sessions/*.json; do
    [ -f "$f" ] || continue
    c=$(head -c 65536 "$f" | tr -d '\n\r')
    pid=$(printf '%s' "$c" | sed -n 's/.*"pid"[[:space:]]*:[[:space:]]*\([0-9][0-9]*\).*/\1/p')
    ref=$(printf '%s' "$c" | sed -n 's/.*"sessionId"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p')
    cwd=$(printf '%s' "$c" | sed -n 's/.*"cwd"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p')
    started=$(printf '%s' "$c" | sed -n 's/.*"procStart"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p' | norm)
    kind=$(printf '%s' "$c" | sed -n 's/.*"kind"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p')
    case "$pid" in ""|*[!0-9]*) continue ;; esac
    # Nur der Agent, den der Mensch bedient. Hintergrund-Agenten ("kind":"bg", belegt an
    # Claude Code 2.1.353) sind Kindprozesse mit derselben Umgebung und machten die Sitzung
    # sonst MEHRDEUTIG. Ohne Angabe (ältere Fassungen) zählt der Prozess wie bisher.
    case "$kind" in ""|interactive) ;; *) continue ;; esac
    # Nur Zeichen, die in einer Kennung vorkommen: Sie steht später in einer Startzeile.
    case "$ref" in ""|*[!A-Za-z0-9._:-]*) continue ;; esac
    [ "${#ref}" -le 128 ] || continue
    kill -0 "$pid" 2>/dev/null || continue
    # Trägt die Prozessnummer noch DIESEN Prozess?
    if [ -n "$started" ]; then
        now=$(LC_ALL=C TZ=UTC ps -o lstart= -p "$pid" 2>/dev/null | norm)
        [ "$now" = "$started" ] || continue
    else
        case "$(ps -o comm= -p "$pid" 2>/dev/null)" in *claude*) ;; *) continue ;; esac
    fi
    if [ -r "/proc/$pid/environ" ]; then
        sid=$(tr '\0' '\n' < "/proc/$pid/environ" 2>/dev/null | sed -n 's/^QTMUX_SESSION_ID=//p' | head -1)
    else
        sid=$(ps eww -o command= -p "$pid" 2>/dev/null | tr ' ' '\n' | sed -n 's/^QTMUX_SESSION_ID=//p' | head -1)
    fi
    case "$sid" in ""|*[!0-9]*) continue ;; esac      # läuft nicht in einer QTmux-Sitzung
    printf '%s\037%s\037%s\037%s\n' "$sid" "$ref" "$pid" "$cwd" >> "$WORK/candidates"
done

# ── 3. Zuordnen, zeigen, melden ─────────────────────────────────────────────────────────
if [ "$APPLY" = 1 ] && [ -z "$OUT" ]; then OUT="$HOME/qtmux-migration-$(date +%Y%m%d-%H%M%S).txt"; fi
: > "$WORK/protocol"
agents=0; ok=0; open=0

if [ "$APPLY" = 1 ]; then say "Melde an QTmux auf Port $PORT:" "Reporting to QTmux on port $PORT:"
else say "Probelauf gegen QTmux auf Port $PORT (schreibt nichts; melden mit --apply):" \
         "Dry run against QTmux on port $PORT (writes nothing; report with --apply):"; fi

while IFS="$SEP" read -r id agent dir title; do
    [ -n "$agent" ] || continue
    agents=$((agents + 1))
    refs=$(awk -F"$SEP" -v s="$id" '$1 == s { print $2 }' "$WORK/candidates" | sort -u)
    n=$(printf '%s' "$refs" | grep -c .)
    procs=$(awk -F"$SEP" -v s="$id" '$1 == s' "$WORK/candidates" | grep -c .)
    if [ "$n" = 0 ]; then
        open=$((open + 1))
        say "  #$id  NICHT ZUGEORDNET  kein lokaler Agenten-Prozess  $title" \
            "  #$id  NOT MATCHED  no local agent process  $title"
        printf '%s\t%s\t%s\t%s\t%s\n' "$id" "unmatched" "" "$dir" "$title" >> "$WORK/protocol"
        continue
    fi
    if [ "$n" != 1 ]; then
        open=$((open + 1))
        say "  #$id  MEHRDEUTIG  $n verschiedene Unterhaltungen in dieser Sitzung  $title" \
            "  #$id  AMBIGUOUS  $n different conversations in this session  $title"
        for r in $refs; do printf '%s\t%s\t%s\t%s\t%s\n' "$id" "ambiguous" "$r" "$dir" "$title" >> "$WORK/protocol"; done
        continue
    fi
    ref=$refs
    cwd=$(awk -F"$SEP" -v s="$id" '$1 == s { print $4; exit }' "$WORK/candidates")
    note=""
    [ "$procs" -gt 1 ] && note="$note $(say "[$procs Prozesse auf demselben Gespräch]" "[$procs processes on the same conversation]")"
    [ -n "$cwd" ] && [ "$cwd" != "$dir" ] && note="$note $(say "[Agent läuft in $cwd]" "[agent runs in $cwd]")"
    state="found"
    if [ "$APPLY" = 1 ]; then
        answer=$(call set_agent_session "{\"ref\":\"$ref\",\"sessionId\":$id}" 2>/dev/null)
        case "$answer" in
            *'"isError":true'*|"") state="failed" ;;
            *'"text":"ok"'*)       state="reported" ;;
            *)                     state="failed" ;;
        esac
    fi
    if [ "$state" = "failed" ]; then
        open=$((open + 1))
        say "  #$id  FEHLGESCHLAGEN  $ref  $title" "  #$id  FAILED  $ref  $title"
    else
        ok=$((ok + 1))
        if [ "$APPLY" = 1 ]; then say "  #$id  gemeldet  $ref  $title$note" "  #$id  reported  $ref  $title$note"
        else say "  #$id  würde melden  $ref  $title$note" "  #$id  would report  $ref  $title$note"; fi
    fi
    printf '%s\t%s\t%s\t%s\t%s\n' "$id" "$state" "$ref" "${cwd:-$dir}" "$title" >> "$WORK/protocol"
done < "$WORK/sessions"

# Agenten-Prozesse, deren QTmux-Sitzung nicht (mehr) offen ist oder in der QTmux keinen
# Agenten kennt: nichts zu melden, aber fürs Protokoll.
while IFS="$SEP" read -r sid ref pid cwd; do
    known=$(awk -F"$SEP" -v s="$sid" '$1 == s && $2 != "" { print 1; exit }' "$WORK/sessions")
    [ -n "$known" ] && continue
    say "  (Prozess $pid: QTmux-Sitzung #$sid ist nicht offen oder dort ist kein Agent bekannt; Gespräch $ref in $cwd)" \
        "  (process $pid: QTmux session #$sid is not open or has no known agent; conversation $ref in $cwd)"
    printf '%s\t%s\t%s\t%s\t%s\n' "$sid" "orphan" "$ref" "$cwd" "" >> "$WORK/protocol"
done < "$WORK/candidates"

say "$ok von $agents Agenten zugeordnet, $open offen." "$ok of $agents agents matched, $open open."

if [ -n "$OUT" ]; then
    {
        say "# QTmux-Umstieg, $(date '+%Y-%m-%d %H:%M:%S'), Port $PORT" "# QTmux migration, $(date '+%Y-%m-%d %H:%M:%S'), port $PORT"
        say "# Von Hand zurückholen: cd <Verzeichnis> && claude --resume <Kennung>" \
            "# Bring back by hand: cd <directory> && claude --resume <ID>"
        say "# Sitzung	Stand	Kennung	Verzeichnis	Titel" "# session	state	ID	directory	title"
        cat "$WORK/protocol"
    } > "$OUT" || { say "Protokoll nicht geschrieben: $OUT" "Protocol not written: $OUT" >&2; exit 3; }
    say "Protokoll: $OUT" "Protocol: $OUT"
fi
if [ "$APPLY" = 1 ] && [ "$ok" -gt 0 ]; then
    say "Jetzt QTmux sauber beenden (nur dann wird gespeichert), dann das Update installieren." \
        "Now quit QTmux cleanly (only then it saves), then install the update."
fi

[ "$open" = 0 ] || exit 1
exit 0
