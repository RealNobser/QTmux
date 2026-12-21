# QTmux: die KENNUNG DER UNTERHALTUNG dieser Agenten-Sitzung melden — über das MCP-Tool
# 'set_agent_session' (HTTP/JSON-RPC an 127.0.0.1). Windows-Pendant zu qtmux-agent-session.sh:
# gleiche Eingabe, gleiche Prüfungen, gleiche Meldung. QTmux legt die Kennung am Pane ab und
# startet den Agenten nach einem Neustart mit genau dieser Unterhaltung wieder (Einstellung
# „Unterhaltung fortsetzen: gemeldete Sitzung“), auch wenn mehrere Agenten im selben
# Verzeichnis arbeiten.
#
# Gedacht als SessionStart-Hook von Claude Code (~/.claude/settings.json):
#     "SessionStart": [{"hooks": [{"type": "command", "command":
#         "powershell -NoProfile -ExecutionPolicy Bypass -File C:/pfad/zu/qtmux-agent-session.ps1"}]}]
# Der Hook läuft bei jedem Beginn einer Unterhaltung: Start, Fortsetzen, /clear und
# Verdichten. Genau das braucht es — nach /clear trägt die Unterhaltung eine NEUE Kennung
# (gemessen an Claude Code 2.1.353), und ohne neue Meldung käme nach dem Neustart die alte
# zurück.
#
# Woher die Angaben kommen:
#   Standardeingabe          ein JSON-Objekt von Claude Code; gelesen werden "session_id" und,
#                            wenn vorhanden, "model" (steht nur beim Start darin)
#   $env:QTMUX_SESSION_ID    eigene Session-ID — QTmux gibt sie jeder seiner Shells mit
#   $env:QTMUX_MCP_PORT      Port des MCP-Servers (Vorgabe 7345), wie bei qtmux-wait.ps1
#
# Läuft der Agent NICHT in einer QTmux-Session oder fehlt die Kennung, tut das Skript
# nichts und endet mit 0: Ein Hook darf den Agenten nie blockieren oder scheitern lassen.
# Es schreibt nichts auf die Standardausgabe (die läse Claude Code als Zusatzkontext).
# Läuft unter Windows PowerShell 5.1 und pwsh 7; die Zeichenketten sind reines ASCII, die
# Datei braucht darum kein BOM.

try {
    $sid  = [string]$env:QTMUX_SESSION_ID
    $port = if ($env:QTMUX_MCP_PORT) { [string]$env:QTMUX_MCP_PORT } else { '7345' }
    if ($sid -notmatch '^[0-9]+$' -or $sid.Length -gt 9) { exit 0 }
    if ($port -notmatch '^[0-9]+$' -or $port.Length -gt 5) { exit 0 }
    # Ohne Eingabe (von Hand am Terminal aufgerufen) gibt es nichts zu melden.
    if (-not [Console]::IsInputRedirected) { exit 0 }

    # Höchstens 64 KiB lesen: die Eingabe kommt von außen. Roh vom Handle, als UTF-8 —
    # unabhängig von der Konsolen-Codepage und von $input.
    $stdin = [Console]::OpenStandardInput()
    $buf = New-Object byte[] 65536
    $total = 0
    while ($total -lt $buf.Length) {
        $n = $stdin.Read($buf, $total, $buf.Length - $total)
        if ($n -le 0) { break }
        $total += $n
    }
    if ($total -eq 0) { exit 0 }
    $text = [System.Text.Encoding]::UTF8.GetString($buf, 0, $total)

    $j = ConvertFrom-Json -InputObject $text
    if ($null -eq $j -or $j -is [array]) { exit 0 }
    $ref   = $j.session_id
    $model = $j.model
    if ($ref -isnot [string]) { exit 0 }
    if ($model -isnot [string]) { $model = '' }

    # Nur Zeichen, die in einer Kennung vorkommen. Alles andere wird nicht gemeldet — die
    # Kennung steht später in einer Startzeile.
    if ($ref -cnotmatch '^[A-Za-z0-9._:-]{1,128}$') { exit 0 }
    if ($model -cnotmatch '^[A-Za-z0-9._:/@\[\]-]{0,128}$') { $model = '' }

    $body = @{ jsonrpc = '2.0'; id = 1; method = 'tools/call';
               params = @{ name = 'set_agent_session';
                           arguments = @{ ref = $ref; model = $model; sessionId = [int]$sid } } } |
            ConvertTo-Json -Depth 8 -Compress

    # HttpClient mit UseProxy=$false — wie qtmux-emit.ps1, damit ein System-/Konzern-Proxy
    # 127.0.0.1 nicht abfängt.
    Add-Type -AssemblyName System.Net.Http -ErrorAction SilentlyContinue
    $handler = New-Object System.Net.Http.HttpClientHandler
    $handler.UseProxy = $false
    $client = New-Object System.Net.Http.HttpClient($handler)
    $client.Timeout = [TimeSpan]::FromSeconds(5)
    $content = New-Object System.Net.Http.StringContent($body, [System.Text.Encoding]::UTF8, 'application/json')
    $null = $client.PostAsync("http://127.0.0.1:$port/mcp", $content).GetAwaiter().GetResult()
    $client.Dispose()
} catch {
    # Hook soll den Agenten nie blockieren/fehlschlagen lassen.
}
exit 0
