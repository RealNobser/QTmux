# CI, Windows: runs the ctest tests one by one so that a step can never hang silently (QTMUX-168).
#
# Why: a process that outlives its test keeps the output pipe of the step open. The runner then waits for the
# pipe, past "timeout-minutes", and the log is lost. Here every test is its own ctest process with its own
# deadline. It is started through the shell (Start-Process without redirection), so nothing below it inherits
# the pipe of the step; the output goes to a file, line by line, and the step prints that file.
#
# ASCII only: Windows PowerShell 5.1 reads a script without BOM in the ANSI code page.
# Exit codes: 0 all passed, 1 a test failed, 2 nothing to run or the list failed, 3 a deadline was hit or time ran
# out, 4 a test left a process behind, 5 it is unknown whether one did. The first that applies: 3, 1, 4, 5. The
# summary lists every kind.
#
# A test that leaves a process behind does not pass: such a process can hold a step open. Neither does a test after
# which the process list could not be read twice: a check that could not look must not say "passed".
#
# A program that Windows did not even start (0xc0000142, the state of the runner and not of the test) gets one more
# try. If that one passes, the test counts as passed, and "RETRIED AFTER 0xc0000142" and the line
# "Passed ..." say so; a second such end stays red. The first time it is seen, also in the output of a test whose children did
# not start, the script prints which processes there are. A test with such children is not repeated.
# To try this out: QTMUX_CI_PROBE_START_FAILURE='<regex>=1' lets the first try of the matching tests end with that
# code without running them, '=2' both.
#
# Known limit: only programs from the build folder are found. A program from elsewhere (say, a shell a test started
# in a pseudo console) is ended with the tree when a deadline is hit, as long as its chain of parents is intact;
# otherwise it survives and is not reported. Nothing is ever ended by its name.
param(
    [Parameter(Mandatory = $true)][string]$BuildDir,
    [Parameter(Mandatory = $true)][string]$LogDir,
    [string]$Include = '.',
    [string]$Exclude = '^$',
    [int]$TestSeconds = 120,      # deadline of ctest, it names the test
    [int]$GraceSeconds = 15,      # after that this script ends the whole tree
    [int]$TotalSeconds = 960,     # for all tests of this call, below timeout-minutes of the step
    [int]$Part = 0,               # with -Parts: only this part of the tests, see tools/ci/windows_test_parts.py
    [int]$Parts = 0,
    [switch]$OutputOnFailure
)
$ErrorActionPreference = 'Stop'
try { [Console]::OutputEncoding = [Text.Encoding]::UTF8 } catch { Write-Output "Console encoding unchanged: $_" }

$build = (Resolve-Path $BuildDir).Path
New-Item -ItemType Directory -Force $LogDir | Out-Null
$logs = (Resolve-Path $LogDir).Path
$summary = Join-Path $logs '_summary.txt'
function Say([string]$text) {
    $line = "$([DateTime]::UtcNow.ToString('HH:mm:ss')) $text"
    Write-Output $line
    [IO.File]::AppendAllText($summary, "$line`r`n")
}
# With a separator at the end, so that a folder beside it ("build2") does not count.
$inside = $build.TrimEnd('\', '/') + '\'
# Programs from the build folder that are still there. Their names say which test left them behind.
function Leftovers {
    @(Get-CimInstance Win32_Process -OperationTimeoutSec 20 |
        Where-Object { $_.ExecutablePath -and $_.ExecutablePath.StartsWith($inside, [StringComparison]::OrdinalIgnoreCase) })
}

# STATUS_DLL_INIT_FAILED: Windows gave up before the first line of the program ran.
$notStarted = -1073741502
$probe = $null; $probeTries = 0
if ($env:QTMUX_CI_PROBE_START_FAILURE) {
    if ($env:QTMUX_CI_PROBE_START_FAILURE -notmatch '^(.+)=([12])$') { Say 'QTMUX_CI_PROBE_START_FAILURE must be <regex>=1 or <regex>=2'; exit 2 }
    $probe = $Matches[1]; $probeTries = [int]$Matches[2]
    Say "PROBE: tests matching '$probe' do not run in their first $probeTries tries, the exit code is artificial"
}
# Who holds what when Windows starts nothing any more? Names and numbers only, no command lines. Never throws.
function ShowProcesses {
    try {
        $os = Get-CimInstance Win32_OperatingSystem -OperationTimeoutSec 20
        Say "  free memory $([int]($os.FreePhysicalMemory / 1024)) MB, free commit $([int]($os.FreeVirtualMemory / 1024)) MB"
    } catch { Say "  free memory not readable: $_" }
    try {
        $all = @(Get-CimInstance Win32_Process -OperationTimeoutSec 20)
        $session = (Get-Process -Id $PID).SessionId
        $mine = @($all | Where-Object { $_.SessionId -eq $session })
        $alive = @{}; foreach ($q in $all) { $alive[[int]$q.ProcessId] = $true }
        $titles = @{}; foreach ($q in Get-Process) { if ($q.MainWindowTitle) { $titles[$q.Id] = $q.MainWindowTitle } }
        Say "  $($all.Count) processes, $($mine.Count) of them in this session ($session):"
        foreach ($g in ($mine | Group-Object Name | Sort-Object Count -Descending)) { Say "  $($g.Count) x $($g.Name)" }
        foreach ($q in ($mine | Sort-Object CreationDate)) {
            $since = $(if ($q.CreationDate) { ([DateTime]$q.CreationDate).ToUniversalTime().ToString('HH:mm:ss') } else { '?' })
            $parent = "parent $($q.ParentProcessId)$(if (-not $alive[[int]$q.ParentProcessId]) { ' (gone)' })"
            $title = $titles[[int]$q.ProcessId]
            Say "  $($q.Name) $($q.ProcessId) $parent since $since handles $($q.HandleCount)$(if ($title) { " title '$title'" })"
        }
    } catch { Say "  process list not readable: $_" }
}

$list = & ctest --test-dir $build -N
if ($LASTEXITCODE -ne 0) { $list; Say "ctest -N failed with $LASTEXITCODE"; exit 2 }
$names = @($list | ForEach-Object { if ($_ -match '^\s*Test\s+#\d+:\s+(\S+)') { $Matches[1] } } |
    Where-Object { $_ -match $Include -and $_ -notmatch $Exclude })
if ($names.Count -eq 0) { Say "No test matches '$Include' without '$Exclude'"; exit 2 }
if ($Part -ne 0 -or $Parts -ne 0) {
    # The split lives in Python, where it can be checked on every system. $env:PYTHON is set by the workflow.
    $python = $(if ($env:PYTHON) { $env:PYTHON } else { 'python' })
    $total = $names.Count
    try {
        $names = @(& $python (Join-Path $PSScriptRoot 'ci/windows_test_parts.py') pick $Part $Parts $names)
        $code = $LASTEXITCODE
    } catch { Say "The split into parts did not run: $_"; exit 2 }
    if ($code -ne 0) { Say "The split into parts failed with $code"; exit 2 }
    if ($names.Count -eq 0) { Say "Part $Part of $Parts has no test"; exit 2 }
    Say "Part $Part of ${Parts}: $($names.Count) of $total tests"
}
# A test may have its own TIMEOUT property; ctest prefers it to --timeout, so the deadline here follows it.
$own = @{}
$json = (& ctest --test-dir $build --show-only=json-v1) -join "`n"
if ($LASTEXITCODE -ne 0) { Say "ctest --show-only failed with $LASTEXITCODE"; exit 2 }
foreach ($t in ($json | ConvertFrom-Json).tests) {
    foreach ($q in $t.properties) { if ($q.name -eq 'TIMEOUT') { $own[$t.name] = [int]$q.value } }
}
Say "$($names.Count) tests"

$clock = [Diagnostics.Stopwatch]::StartNew()
$passed = 0
$shown = $false; $retried = @()
$failed = @(); $late = @(); $notRun = @(); $leaving = @(); $unknown = @()
foreach ($name in $names) {
    $left = $TotalSeconds - $clock.Elapsed.TotalSeconds
    if ($left -lt 5) { $notRun += $name; continue }
    $pattern = '^' + [Regex]::Escape($name) + '$'
    Say "START $name"
    $one = [Diagnostics.Stopwatch]::StartNew()
    foreach ($try in 1, 2) {
        # The second try has its own file, the first one stays for the report of the step.
        $log = Join-Path $logs (($name -replace '[^A-Za-z0-9_.-]', '_') + $(if ($try -eq 2) { '_again' }) + '.txt')
        if (Test-Path $log) { Remove-Item $log }
        $command = "ctest --test-dir `"$build`" -V --timeout $TestSeconds --no-tests=error -R `"$pattern`" > `"$log`" 2>&1"
        if ($probe -and $name -match $probe -and $try -le $probeTries) { $command = "exit $notStarted" }
        $p = Start-Process -FilePath $env:ComSpec -ArgumentList "/d /s /c `"$command`"" -WindowStyle Hidden -PassThru
        $null = $p.Handle    # without it ExitCode stays empty
        $allowed = $(if ($own.ContainsKey($name)) { $own[$name] } else { $TestSeconds })
        $limit = [Math]::Min($allowed + $GraceSeconds, $left)
        $code = $null
        if ($p.WaitForExit([int]($limit * 1000))) { $code = $p.ExitCode }
        else {
            $late += $name
            Say "DEADLINE $name after $([int]$one.Elapsed.TotalSeconds) s, ending its process tree"
            # Without 2>&1: with 'Stop', 5.1 turns a line on stderr into an exception.
            & "$env:SystemRoot\System32\taskkill.exe" /T /F /PID $p.Id | ForEach-Object { Say "  $_" }
            $null = $p.WaitForExit(5000)
        }
        # Two looks: what is only just ending is gone at the second one, and a query that failed once gets another try.
        $rests = @(); $looked = $false
        foreach ($look in 1, 2) {
            try { $rests = @(Leftovers); $looked = $true }
            catch { $looked = $false; Say "Process list after $name not readable (try $look): $_" }
            if ($looked -and $rests.Count -eq 0) { break }
            if ($look -eq 1) { Start-Sleep -Seconds 2 }
        }
        if (-not $looked) { if ($unknown -notcontains $name) { $unknown += $name } }
        elseif ($rests.Count -gt 0 -and $leaving -notcontains $name) { $leaving += $name }
        foreach ($rest in $rests) {
            Say "LEFT BEHIND by ${name}: $($rest.Name) $($rest.ProcessId) parent $($rest.ParentProcessId) $($rest.CommandLine)"
            Stop-Process -Id $rest.ProcessId -Force -ErrorAction SilentlyContinue
        }
        # Not even started: the shell, or according to ctest (or RunAndReport.cmake) the test program itself.
        $said = ''
        if ($code -ne 0 -and $late -notcontains $name -and (Test-Path $log)) { $said = "$(Get-Content -Raw -Encoding UTF8 $log)" }
        $dead = $code -eq $notStarted -or $said -cmatch '(\*\*\*Exception: |RunAndReport: .* endete mit: )Exit code 0xc0000142'
        if (($dead -or $said -match '0xc0000142') -and -not $shown) {
            $shown = $true
            Say "0xc0000142 seen first with ${name}, processes now:"
            ShowProcesses
        }
        if (-not $dead -or $try -eq 2) { break }
        Start-Sleep -Seconds 5
        $left = $TotalSeconds - $clock.Elapsed.TotalSeconds
        if ($left -lt 5) { Say "No time left to try $name again"; break }
        Say "AGAIN $name, it did not start (0xc0000142)"
    }
    if ($code -ne 0 -and $late -notcontains $name) { $failed += $name }
    $why = @()
    if ($late -contains $name) { $why += 'deadline' } elseif ($code -ne 0) { $why += "exit code $code" }
    if ($leaving -contains $name) { $why += 'left a process behind' }
    if ($unknown -contains $name) { $why += 'leftovers unknown' }
    $ok = $why.Count -eq 0
    if ($ok) { $passed++ }
    if ($ok -and $try -eq 2) { $retried += $name; Say "RETRIED AFTER 0xc0000142 $name, the second try passed" }
    if (-not $ok -or -not $OutputOnFailure) {
        if (Test-Path $log) { Get-Content -Encoding UTF8 $log } else { Say "NO OUTPUT FILE for $name" }
    }
    elseif (Test-Path $log) {
        # Quiet, but never silent about what a passed test did not check.
        Get-Content -Encoding UTF8 $log | Where-Object { $_ -match '^\d+: (SKIP |Q\w+ .*Ungepr)' }
    }
    Say "$(if ($ok) { 'PASSED' } else { "FAILED ($($why -join ', '))" }) $name $([Math]::Round($one.Elapsed.TotalSeconds, 1)) s"
}
Say "Passed $passed of $($names.Count) in $([int]$clock.Elapsed.TotalSeconds) s, $($retried.Count) of them RETRIED AFTER 0xc0000142"
if ($retried) { Say "Retried: $($retried -join ', ')" }
if ($failed) { Say "Failed: $($failed -join ', ')" }
if ($late) { Say "Deadline: $($late -join ', ')" }
if ($leaving) { Say "Left behind: $($leaving -join ', ')" }
if ($unknown) { Say "Leftovers unknown: $($unknown -join ', ')" }
if ($notRun) { Say "NOT RUN, no time left: $($notRun -join ', ')" }
if ($late -or $notRun) { exit 3 }
if ($failed) { exit 1 }
if ($leaving) { exit 4 }
if ($unknown) { exit 5 }
exit 0
