# QTmux: UMSTIEG auf die exakte Wiederherstellung — die Kennung der Unterhaltung JEDER
# laufenden Claude-Code-Sitzung an QTmux melden, bevor QTmux für das Update beendet wird.
# Windows-Pendant zu qtmux-migrate-sessions.sh: gleicher Ablauf, gleiche Ausgabe, gleiche
# Exit-Codes. Läuft unter Windows PowerShell 5.1 (64 Bit) und pwsh 7.
#
#   qtmux-migrate-sessions.ps1              nur zeigen, was gemeldet würde (schreibt nichts)
#   qtmux-migrate-sessions.ps1 --apply      melden und ein Protokoll schreiben
#   qtmux-migrate-sessions.ps1 --out DATEI  Ort des Protokolls (Vorgabe mit --apply:
#                                           ~\qtmux-migration-<Zeit>.txt)
#   qtmux-migrate-sessions.ps1 --port N     Port des MCP-Servers (Vorgabe $env:QTMUX_MCP_PORT,
#                                           sonst 7345)
#   qtmux-migrate-sessions.ps1 --force      auch gegen eine Fassung, die selbst meldet.
#                                           Nur für Tests: Dort zählt aus einer QTmux-Sitzung
#                                           heraus die AUFRUFENDE Sitzung, nicht die genannte.
#   Die Schalter gibt es auch in PowerShell-Schreibweise: -Apply, -Out, -Port, -Force.
#
#   Aufruf aus cmd oder einer anderen Shell:
#       powershell -NoProfile -ExecutionPolicy Bypass -File qtmux-migrate-sessions.ps1
#
# Danach: QTmux SAUBER beenden (die alte Fassung speichert nur dann), das Update
# installieren, starten. Das Protokoll ist die Rückfallebene — mit
#     cd <Verzeichnis>; claude --resume <Kennung>
# kommt jedes Gespräch auch von Hand zurück.
#
# Woher die Angaben kommen:
#   ${CLAUDE_CONFIG_DIR:-~\.claude}\sessions\<pid>.json
#                        Claude Code führt je laufendem Prozess eine Datei mit "pid",
#                        "sessionId", "cwd" und "procStart" (unter Windows die Startzeit des
#                        Prozesses als FILETIME). ⚠️ Undokumentiert; belegt an Claude Code
#                        2.1.353 unter Windows 11.
#   Umgebung des Prozesses   QTMUX_SESSION_ID — QTmux gibt sie jeder seiner Shells mit.
#                        Windows bietet keine Abfrage für die Umgebung eines ANDEREN
#                        Prozesses; das Skript liest sie deshalb lesend aus dessen Speicher
#                        (Prozessparameter im PEB). Das geht ohne Adminrechte bei Prozessen
#                        desselben Benutzers und ändert am Prozess nichts.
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
#       3 = QTmux nicht erreichbar, Antwort nicht lesbar oder Umgebung ungeeignet
#           (32-Bit-PowerShell, eingeschränkter Sprachmodus) — NICHTS geprüft
#
# Nur Claude Code. Andere Agenten melden ihre Kennung selbst über 'set_agent_session'.
# Die Datei ist UTF-8 MIT BOM: Ohne liest Windows PowerShell 5.1 sie als ANSI, und jeder
# Umlaut der Ausgabe käme verstümmelt an.

$ErrorActionPreference = 'Stop'

$Apply = $false
$Force = $false
$Out   = ''
$Port  = if ($env:QTMUX_MCP_PORT) { $env:QTMUX_MCP_PORT } else { '7345' }

$loc = if ($env:LC_ALL) { $env:LC_ALL } elseif ($env:LC_MESSAGES) { $env:LC_MESSAGES }
       elseif ($env:LANG) { $env:LANG } else { (Get-UICulture).Name }
# ⚠️ Nicht „$DE“ nennen: PowerShell unterscheidet bei Variablen keine Groß-/Kleinschreibung,
# der Parameter $De von Say verdeckte sie, und die Ausgabe wäre immer deutsch.
$UseGerman = $loc -like 'de*'
function Say([string]$De, [string]$En) { if ($UseGerman) { $De } else { $En } }

# Ausgabe über eine Pipe (etwa an einen Agenten) ginge sonst in der OEM-Codepage hinaus.
$prevOutEnc = [Console]::OutputEncoding
try { [Console]::OutputEncoding = New-Object System.Text.UTF8Encoding($false) } catch { }
function Leave([int]$Code) {
    try { [Console]::OutputEncoding = $prevOutEnc } catch { }
    exit $Code
}

# Schalter wie in der sh-Fassung (--apply) und in PowerShell-Schreibweise (-Apply).
$i = 0
while ($i -lt $args.Count) {
    $a = [string]$args[$i]
    switch -Regex ($a.ToLowerInvariant()) {
        '^--?apply$' { $Apply = $true }
        '^--?force$' { $Force = $true }
        '^--?out$' {
            if ($i + 1 -ge $args.Count) { [Console]::Error.WriteLine((Say '--out braucht einen Dateinamen.' '--out needs a file name.')); Leave 2 }
            $i++; $Out = [string]$args[$i]
        }
        '^--?port$' {
            if ($i + 1 -ge $args.Count) { [Console]::Error.WriteLine((Say '--port braucht eine Zahl.' '--port needs a number.')); Leave 2 }
            $i++; $Port = [string]$args[$i]
        }
        '^(-h|--?help|-\?|/\?)$' {
            foreach ($line in (Get-Content -LiteralPath $PSCommandPath -Encoding UTF8)) {
                if ($line -notmatch '^\uFEFF?#') { break }
                $line -replace '^\uFEFF?# ?', ''
            }
            Leave 0
        }
        default { [Console]::Error.WriteLine((Say "Unbekanntes Argument: $a" "Unknown argument: $a")); Leave 2 }
    }
    $i++
}
if ($Port -notmatch '^[0-9]+$') { [Console]::Error.WriteLine((Say "Port ist keine Zahl: $Port" "Port is not a number: $Port")); Leave 2 }

$ClaudeDir = if ($env:CLAUDE_CONFIG_DIR) { $env:CLAUDE_CONFIG_DIR } else { Join-Path $HOME '.claude' }

# ── Umgebung eines fremden Prozesses lesen ──────────────────────────────────────────────
# Offsets für 64-Bit-Prozesse (x64, ARM64): PEB+0x20 → RTL_USER_PROCESS_PARAMETERS,
# dort +0x80 → Umgebungsblock (UTF-16, Einträge mit \0 getrennt, Ende \0\0). Gelesen wird
# seitenweise bis zum Ende des Blocks, höchstens 1 MB.
if ([IntPtr]::Size -ne 8) {
    [Console]::Error.WriteLine((Say 'Bitte die 64-Bit-PowerShell nehmen (diese ist 32 Bit). Nichts geprüft.' `
                                    'Please use the 64-bit PowerShell (this one is 32-bit). Nothing checked.'))
    Leave 3
}
if (-not ('QtmuxMigrate.ProcEnv' -as [type])) {
    try {
        Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;
namespace QtmuxMigrate {
public static class ProcEnv {
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern IntPtr OpenProcess(uint access, bool inherit, int pid);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool CloseHandle(IntPtr h);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool ReadProcessMemory(IntPtr h, IntPtr addr, byte[] buf, IntPtr size, out IntPtr read);
    [DllImport("ntdll.dll")]
    static extern int NtQueryInformationProcess(IntPtr h, int cls, ref Pbi pbi, int len, out int retLen);
    [StructLayout(LayoutKind.Sequential)]
    struct Pbi { public IntPtr ExitStatus, PebBaseAddress, AffinityMask, BasePriority, UniqueProcessId, InheritedFrom; }

    const uint QueryLimited = 0x1000, VmRead = 0x0010;
    const int Page = 4096, MaxBytes = 1 << 20;

    static bool Read(IntPtr h, IntPtr addr, byte[] buf) {
        IntPtr n;
        return ReadProcessMemory(h, addr, buf, (IntPtr)buf.Length, out n) && n.ToInt64() == buf.Length;
    }
    static IntPtr ReadPtr(IntPtr h, IntPtr addr) {
        var b = new byte[8];
        return Read(h, addr, b) ? (IntPtr)BitConverter.ToInt64(b, 0) : IntPtr.Zero;
    }

    // Wert der Variablen 'name' oder null (Prozess weg, kein Zugriff, Variable fehlt).
    public static string Get(int pid, string name) {
        if (IntPtr.Size != 8) return null;
        IntPtr h = OpenProcess(QueryLimited | VmRead, false, pid);
        if (h == IntPtr.Zero) return null;
        try {
            var pbi = new Pbi(); int rl;
            if (NtQueryInformationProcess(h, 0, ref pbi, Marshal.SizeOf(typeof(Pbi)), out rl) != 0) return null;
            if (pbi.PebBaseAddress == IntPtr.Zero) return null;
            IntPtr pp = ReadPtr(h, IntPtr.Add(pbi.PebBaseAddress, 0x20));
            if (pp == IntPtr.Zero) return null;
            IntPtr env = ReadPtr(h, IntPtr.Add(pp, 0x80));
            if (env == IntPtr.Zero) return null;

            var all = new System.IO.MemoryStream();
            long addr = env.ToInt64();
            int first = Page - (int)(addr % Page);          // erst bis zur Seitengrenze
            var chunk = new byte[first];
            while (all.Length < MaxBytes) {
                if (!Read(h, (IntPtr)addr, chunk)) break;
                all.Write(chunk, 0, chunk.Length);
                addr += chunk.Length;
                byte[] sofar = all.GetBuffer();
                bool end = false;
                for (long i = 0; i + 3 < all.Length; i += 2)
                    if (sofar[i] == 0 && sofar[i + 1] == 0 && sofar[i + 2] == 0 && sofar[i + 3] == 0) { end = true; break; }
                if (end) break;
                if (chunk.Length != Page) chunk = new byte[Page];
            }
            string block = Encoding.Unicode.GetString(all.ToArray(), 0, (int)(all.Length & ~1L));
            string prefix = name + "=";
            foreach (string entry in block.Split('\0')) {
                if (entry.Length == 0) break;
                if (entry.StartsWith(prefix, StringComparison.OrdinalIgnoreCase))
                    return entry.Substring(prefix.Length);
            }
            return null;
        } catch {
            return null;
        } finally {
            CloseHandle(h);
        }
    }
}
}
'@
    } catch {
        [Console]::Error.WriteLine((Say "Hilfscode lässt sich nicht laden ($($_.Exception.Message)). Nichts geprüft." `
                                        "Helper code cannot be loaded ($($_.Exception.Message)). Nothing checked."))
        Leave 3
    }
}

# ── MCP ─────────────────────────────────────────────────────────────────────────────────
# HttpClient mit UseProxy=$false — wie qtmux-emit.ps1, damit ein System-/Konzern-Proxy
# 127.0.0.1 nicht abfängt.
Add-Type -AssemblyName System.Net.Http -ErrorAction SilentlyContinue
$handler = New-Object System.Net.Http.HttpClientHandler
$handler.UseProxy = $false
$client = New-Object System.Net.Http.HttpClient($handler)
$client.Timeout = [TimeSpan]::FromSeconds(10)
$url = "http://127.0.0.1:$Port/mcp"

# Ein MCP-Werkzeug aufrufen; Rückgabe: die geparste JSON-RPC-Antwort oder $null.
function Invoke-QtmuxTool([string]$Name, [hashtable]$Arguments) {
    $body = @{ jsonrpc = '2.0'; id = 1; method = 'tools/call';
               params = @{ name = $Name; arguments = $Arguments } } | ConvertTo-Json -Depth 8 -Compress
    try {
        $content = New-Object System.Net.Http.StringContent($body, [System.Text.Encoding]::UTF8, 'application/json')
        $resp = $client.PostAsync($url, $content).GetAwaiter().GetResult()
        $bytes = $resp.Content.ReadAsByteArrayAsync().GetAwaiter().GetResult()
        $raw = [System.Text.Encoding]::UTF8.GetString($bytes)
        if (-not $raw) { return $null }
        return (ConvertFrom-Json -InputObject $raw)
    } catch {
        return $null
    }
}

# ── 1. Was QTmux kennt ──────────────────────────────────────────────────────────────────
$reply = Invoke-QtmuxTool 'list_sessions' @{}
if ($null -eq $reply) {
    [Console]::Error.WriteLine((Say "QTmux antwortet nicht auf Port $Port. Nichts geprüft." `
                                    "QTmux does not answer on port $Port. Nothing checked."))
    Leave 3
}
$list = $null
try {
    $text = [string]$reply.result.content[0].text
    if ($reply.result.isError -or -not $text) { throw 'no list' }
    $list = ConvertFrom-Json -InputObject $text
} catch { $list = $null }
$sessions = @($list | Where-Object { $null -ne $_ -and $null -ne $_.PSObject.Properties['id'] })
if ($null -eq $list -or $sessions.Count -eq 0 -or
    @($sessions | Where-Object { $null -ne $_.PSObject.Properties['workingDir'] }).Count -eq 0) {
    [Console]::Error.WriteLine((Say "Antwort von Port $Port ist keine Sitzungsliste. Nichts geprüft." `
                                    "The answer from port $Port is not a session list. Nothing checked."))
    Leave 3
}
if (-not $Force -and @($sessions | Where-Object { $null -ne $_.PSObject.Properties['restoreOutcome'] }).Count -gt 0) {
    Say 'Diese QTmux-Fassung erfährt die Kennungen selbst (Hook qtmux-agent-session.sh). Nichts zu tun.' `
        'This QTmux version learns the IDs itself (hook qtmux-agent-session.sh). Nothing to do.'
    Leave 0
}

function Clean([object]$v) { if ($null -eq $v) { '' } else { ([string]$v) -replace "[`t`r`n]", ' ' } }

# ── 2. Was läuft ────────────────────────────────────────────────────────────────────────
# Kandidaten: Nummer der QTmux-Sitzung, Kennung, Prozessnummer, Verzeichnis.
$candidates = New-Object System.Collections.Generic.List[object]
$sessionDir = Join-Path $ClaudeDir 'sessions'
$files = @()
if (Test-Path -LiteralPath $sessionDir -PathType Container) {
    $files = @(Get-ChildItem -LiteralPath $sessionDir -Filter '*.json' -File -ErrorAction SilentlyContinue)
}
foreach ($f in $files) {
    try {
        if ($f.Length -gt 65536) { continue }
        $j = ConvertFrom-Json -InputObject ([System.IO.File]::ReadAllText($f.FullName, [System.Text.Encoding]::UTF8))
    } catch { continue }
    $procId  = [string]$j.pid
    $ref     = [string]$j.sessionId
    $cwd     = Clean $j.cwd
    $started = ([string]$j.procStart).Trim()
    $kind    = [string]$j.kind
    if ($procId -notmatch '^[0-9]+$') { continue }
    # Nur der Agent, den der Mensch bedient. Hintergrund-Agenten ("kind":"bg", belegt an
    # Claude Code 2.1.353) sind Kindprozesse mit derselben Umgebung und machten die Sitzung
    # sonst MEHRDEUTIG. Ohne Angabe (ältere Fassungen) zählt der Prozess wie bisher.
    if ($kind -and $kind -ne 'interactive') { continue }
    # Nur Zeichen, die in einer Kennung vorkommen: Sie steht später in einer Startzeile.
    if ($ref -notmatch '^[A-Za-z0-9._:-]{1,128}$') { continue }
    try { $proc = [System.Diagnostics.Process]::GetProcessById([int]$procId) } catch { continue }
    # Trägt die Prozessnummer noch DIESEN Prozess?
    if ($started) {
        try { $now = [string]$proc.StartTime.ToFileTimeUtc() } catch { continue }
        if ($now -ne $started) { continue }
    } else {
        if ($proc.ProcessName -notlike '*claude*') { continue }
    }
    $sid = [QtmuxMigrate.ProcEnv]::Get([int]$procId, 'QTMUX_SESSION_ID')
    if ($null -eq $sid -or $sid -notmatch '^[0-9]+$') { continue }    # läuft nicht in einer QTmux-Sitzung
    $candidates.Add([pscustomobject]@{ Sid = $sid; Ref = $ref; ProcId = $procId; Cwd = $cwd })
}

# ── 3. Zuordnen, zeigen, melden ─────────────────────────────────────────────────────────
if ($Apply -and -not $Out) {
    $Out = Join-Path $HOME ('qtmux-migration-{0}.txt' -f (Get-Date -Format 'yyyyMMdd-HHmmss'))
}
$protocol = New-Object System.Collections.Generic.List[string]
$agents = 0; $ok = 0; $open = 0
function Same-Dir([string]$A, [string]$B) {
    $A.TrimEnd('\', '/').Replace('/', '\') -ieq $B.TrimEnd('\', '/').Replace('/', '\')
}

if ($Apply) { Say "Melde an QTmux auf Port ${Port}:" "Reporting to QTmux on port ${Port}:" }
else { Say "Probelauf gegen QTmux auf Port $Port (schreibt nichts; melden mit --apply):" `
           "Dry run against QTmux on port $Port (writes nothing; report with --apply):" }

foreach ($s in $sessions) {
    $id    = [string]$s.id
    $agent = Clean $s.agentId
    $dir   = Clean $s.workingDir
    $title = Clean $s.title
    if (-not $agent) { continue }
    $agents++
    $mine  = @($candidates | Where-Object { $_.Sid -eq $id })
    $refs  = @($mine | ForEach-Object { $_.Ref } | Sort-Object -Unique)
    if ($refs.Count -eq 0) {
        $open++
        Say "  #$id  NICHT ZUGEORDNET  kein lokaler Agenten-Prozess  $title" `
            "  #$id  NOT MATCHED  no local agent process  $title"
        $protocol.Add("$id`tunmatched`t`t$dir`t$title")
        continue
    }
    if ($refs.Count -ne 1) {
        $open++
        Say "  #$id  MEHRDEUTIG  $($refs.Count) verschiedene Unterhaltungen in dieser Sitzung  $title" `
            "  #$id  AMBIGUOUS  $($refs.Count) different conversations in this session  $title"
        foreach ($r in $refs) { $protocol.Add("$id`tambiguous`t$r`t$dir`t$title") }
        continue
    }
    $ref = $refs[0]
    $cwd = $mine[0].Cwd
    $note = ''
    if ($mine.Count -gt 1) { $note += ' ' + (Say "[$($mine.Count) Prozesse auf demselben Gespräch]" "[$($mine.Count) processes on the same conversation]") }
    if ($cwd -and -not (Same-Dir $cwd $dir)) { $note += ' ' + (Say "[Agent läuft in $cwd]" "[agent runs in $cwd]") }
    $state = 'found'
    if ($Apply) {
        $answer = Invoke-QtmuxTool 'set_agent_session' @{ ref = $ref; sessionId = [int]$id }
        $state = 'failed'
        try {
            if ($null -ne $answer -and -not $answer.result.isError -and
                [string]$answer.result.content[0].text -eq 'ok') { $state = 'reported' }
        } catch { $state = 'failed' }
    }
    if ($state -eq 'failed') {
        $open++
        Say "  #$id  FEHLGESCHLAGEN  $ref  $title" "  #$id  FAILED  $ref  $title"
    } else {
        $ok++
        if ($Apply) { Say "  #$id  gemeldet  $ref  $title$note" "  #$id  reported  $ref  $title$note" }
        else { Say "  #$id  würde melden  $ref  $title$note" "  #$id  would report  $ref  $title$note" }
    }
    $protocol.Add("$id`t$state`t$ref`t$(if ($cwd) { $cwd } else { $dir })`t$title")
}

# Agenten-Prozesse, deren QTmux-Sitzung nicht (mehr) offen ist oder in der QTmux keinen
# Agenten kennt: nichts zu melden, aber fürs Protokoll.
foreach ($c in $candidates) {
    $known = @($sessions | Where-Object { [string]$_.id -eq $c.Sid -and (Clean $_.agentId) }).Count -gt 0
    if ($known) { continue }
    Say "  (Prozess $($c.ProcId): QTmux-Sitzung #$($c.Sid) ist nicht offen oder dort ist kein Agent bekannt; Gespräch $($c.Ref) in $($c.Cwd))" `
        "  (process $($c.ProcId): QTmux session #$($c.Sid) is not open or has no known agent; conversation $($c.Ref) in $($c.Cwd))"
    $protocol.Add("$($c.Sid)`torphan`t$($c.Ref)`t$($c.Cwd)`t")
}

Say "$ok von $agents Agenten zugeordnet, $open offen." "$ok of $agents agents matched, $open open."

if ($Out) {
    $stamp = Get-Date -Format 'yyyy-MM-dd HH:mm:ss'
    $lines = @(
        (Say "# QTmux-Umstieg, $stamp, Port $Port" "# QTmux migration, $stamp, port $Port"),
        (Say '# Von Hand zurückholen: cd <Verzeichnis>; claude --resume <Kennung>' `
             '# Bring back by hand: cd <directory>; claude --resume <ID>'),
        (Say "# Sitzung`tStand`tKennung`tVerzeichnis`tTitel" "# session`tstate`tID`tdirectory`ttitle")
    ) + $protocol
    try {
        $full = [System.IO.Path]::GetFullPath($Out)
        [System.IO.File]::WriteAllText($full, (($lines -join "`r`n") + "`r`n"), (New-Object System.Text.UTF8Encoding($false)))
    } catch {
        [Console]::Error.WriteLine((Say "Protokoll nicht geschrieben: $Out" "Protocol not written: $Out"))
        Leave 3
    }
    Say "Protokoll: $full" "Protocol: $full"
}
if ($Apply -and $ok -gt 0) {
    Say 'Jetzt QTmux sauber beenden (nur dann wird gespeichert), dann das Update installieren.' `
        'Now quit QTmux cleanly (only then it saves), then install the update.'
}

if ($open -ne 0) { Leave 1 }
Leave 0
