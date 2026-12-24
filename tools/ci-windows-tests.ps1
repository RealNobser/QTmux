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
    [int]$TotalSeconds = 960,     # for all tests (the full step took 631 s on 2026-12-24), below timeout-minutes of the step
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

$list = & ctest --test-dir $build -N
if ($LASTEXITCODE -ne 0) { $list; Say "ctest -N failed with $LASTEXITCODE"; exit 2 }
$names = @($list | ForEach-Object { if ($_ -match '^\s*Test\s+#\d+:\s+(\S+)') { $Matches[1] } } |
    Where-Object { $_ -match $Include -and $_ -notmatch $Exclude })
if ($names.Count -eq 0) { Say "No test matches '$Include' without '$Exclude'"; exit 2 }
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
$failed = @(); $late = @(); $notRun = @(); $leaving = @(); $unknown = @()
foreach ($name in $names) {
    $left = $TotalSeconds - $clock.Elapsed.TotalSeconds
    if ($left -lt 5) { $notRun += $name; continue }
    $log = Join-Path $logs (($name -replace '[^A-Za-z0-9_.-]', '_') + '.txt')
    $pattern = '^' + [Regex]::Escape($name) + '$'
    $command = "ctest --test-dir `"$build`" -V --timeout $TestSeconds --no-tests=error -R `"$pattern`" > `"$log`" 2>&1"
    Say "START $name"
    $one = [Diagnostics.Stopwatch]::StartNew()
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
    if (-not $looked) { $unknown += $name }
    elseif ($rests.Count -gt 0) { $leaving += $name }
    foreach ($rest in $rests) {
        Say "LEFT BEHIND by ${name}: $($rest.Name) $($rest.ProcessId) parent $($rest.ParentProcessId) $($rest.CommandLine)"
        Stop-Process -Id $rest.ProcessId -Force -ErrorAction SilentlyContinue
    }
    if ($code -ne 0 -and $late -notcontains $name) { $failed += $name }
    $why = @()
    if ($late -contains $name) { $why += 'deadline' } elseif ($code -ne 0) { $why += "exit code $code" }
    if ($leaving -contains $name) { $why += 'left a process behind' }
    if ($unknown -contains $name) { $why += 'leftovers unknown' }
    $ok = $why.Count -eq 0
    if ($ok) { $passed++ }
    if (-not $ok -or -not $OutputOnFailure) {
        if (Test-Path $log) { Get-Content -Encoding UTF8 $log } else { Say "NO OUTPUT FILE for $name" }
    }
    elseif (Test-Path $log) {
        # Quiet, but never silent about what a passed test did not check.
        Get-Content -Encoding UTF8 $log | Where-Object { $_ -match '^\d+: (SKIP |Q\w+ .*Ungepr)' }
    }
    Say "$(if ($ok) { 'PASSED' } else { "FAILED ($($why -join ', '))" }) $name $([Math]::Round($one.Elapsed.TotalSeconds, 1)) s"
}
Say "Passed $passed of $($names.Count) in $([int]$clock.Elapsed.TotalSeconds) s"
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
