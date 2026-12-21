#!/bin/sh
# QTmux: die KENNUNG DER UNTERHALTUNG dieser Agenten-Sitzung melden — über das MCP-Tool
# 'set_agent_session' (HTTP/JSON-RPC an 127.0.0.1). QTmux legt sie am Pane ab und startet
# den Agenten nach einem Neustart mit genau dieser Unterhaltung wieder (Einstellung
# „Unterhaltung fortsetzen: gemeldete Sitzung“), auch wenn mehrere Agenten im selben
# Verzeichnis arbeiten.
#
# Gedacht als SessionStart-Hook von Claude Code:
#     "SessionStart": [{"hooks": [{"type": "command", "command": "/pfad/zu/qtmux-agent-session.sh"}]}]
# Der Hook läuft bei jedem Beginn einer Unterhaltung: Start, Fortsetzen, /clear und
# Verdichten. Genau das braucht es — nach /clear trägt die Unterhaltung eine NEUE Kennung
# (gemessen an Claude Code 2.1.353), und ohne neue Meldung käme nach dem Neustart die alte
# zurück.
#
# Woher die Angaben kommen:
#   Standardeingabe      ein JSON-Objekt von Claude Code; gelesen werden "session_id" und,
#                        wenn vorhanden, "model" (steht nur beim Start darin)
#   $QTMUX_SESSION_ID    eigene Session-ID — QTmux gibt sie jeder seiner Shells mit
#   $QTMUX_MCP_PORT      Port des MCP-Servers (Vorgabe 7345), wie bei qtmux-emit.sh
#
# Läuft der Agent NICHT in einer QTmux-Session oder fehlt die Kennung, tut das Skript
# nichts und endet mit 0: Ein Hook darf den Agenten nie blockieren oder scheitern lassen.
# Auf die Standardausgabe (die Claude Code als Zusatzkontext liest) schreibt es nur den
# Rollenbrief: Hat diese Sitzung in QTmux eine Rolle, holt es ihn mit GET /role-brief/<agent>
# und gibt ihn unverändert weiter. Ohne Rolle antwortet QTmux mit 204 ohne Rumpf. Ein älteres
# QTmux kennt den Pfad nicht und antwortet mit seinem Status als JSON: Angenommen wird darum
# nur eine Antwort mit Content-Type text/plain, alles andere ergibt keine Ausgabe, wie vorher.
#
# Nur macOS/Linux. Bewusst POSIX-sh und ohne jq — wie qtmux-emit.sh.
PORT="${QTMUX_MCP_PORT:-7345}"

[ -n "$QTMUX_SESSION_ID" ] || exit 0
case "$QTMUX_SESSION_ID" in *[!0-9]*) exit 0 ;; esac
case "$PORT" in *[!0-9]*|"") exit 0 ;; esac
# Ohne Eingabe (von Hand am Terminal aufgerufen) gibt es nichts zu melden.
[ -t 0 ] && exit 0

# Höchstens 64 KiB lesen: die Eingabe kommt von außen.
INPUT=$(head -c 65536 | tr -d '\n\r')

# Wert eines Zeichenketten-Feldes der obersten Ebene. Die Felder, um die es geht, tragen
# keine Anführungszeichen im Wert; was nicht passt, fällt unten an der Zeichenprüfung.
field() {
    printf '%s' "$INPUT" | sed -n 's/.*"'"$1"'"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p'
}

REF=$(field session_id)
MODEL=$(field model)

# Nur Zeichen, die in einer Kennung vorkommen. Alles andere wird nicht gemeldet — die
# Kennung steht später in einer Startzeile.
case "$REF" in ""|*[!A-Za-z0-9._:-]*) exit 0 ;; esac
[ "${#REF}" -le 128 ] || exit 0
case "$MODEL" in *[!A-Za-z0-9._:/@\[\]-]*) MODEL="" ;; esac
[ "${#MODEL}" -le 128 ] || MODEL=""

ARGS="{\"ref\":\"$REF\",\"model\":\"$MODEL\",\"sessionId\":$QTMUX_SESSION_ID}"

curl -s --noproxy '*' --max-time 5 \
     -X POST "http://127.0.0.1:$PORT/mcp" \
     -H 'Content-Type: application/json' \
     -d "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"set_agent_session\",\"arguments\":$ARGS}}" \
     >/dev/null 2>&1

# Rollenbrief (QTMUX-167): kurze Frist, Fehler still, höchstens 8 KiB. QTmux erkennt die
# Sitzung am Prozessbaum; behauptet wird hier nichts.
AGENT="${QTMUX_AGENT_ID:-claude}"
case "$AGENT" in ""|*[!a-z0-9._-]*) AGENT=claude ;; esac
# Die letzte Zeile der Ausgabe ist der Content-Type (-w), davor steht der Rumpf.
OUT=$(curl -s -f --noproxy '*' --max-time 2 --max-filesize 8192 -w '\n%{content_type}' \
           "http://127.0.0.1:$PORT/role-brief/$AGENT" 2>/dev/null) || exit 0
CT=${OUT##*"
"}
BODY=${OUT%"
"*}
case "$CT" in text/plain*) ;; *) exit 0 ;; esac
[ "$BODY" = "$OUT" ] && exit 0
[ -n "$BODY" ] && printf '%s\n' "$BODY" | head -c 8192

exit 0
