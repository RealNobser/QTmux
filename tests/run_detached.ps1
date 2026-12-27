# Startet ein Test-Exe LOSGELÖST von der aufrufenden Konsole und reicht den
# Exit-Code an ctest durch.
#
# Hintergrund (Windows): ctest ist eine Konsolen-App. Ein direkt gestartetes
# Test-Exe würde deren Konsole erben; die per ConPTY gestarteten Kind-Shells
# hängen sich dann an diese Konsole statt an die Pseudo-Konsole, und die
# PTY-E2E-Tests bekommen nie Ausgabe (bzw. hängen). Über Start-Process gestartet,
# hat das (GUI-Subsystem-)Test-Exe keine geerbte Konsole -> ConPTY bindet korrekt.
#
# Ohne Konsole hat das Test-Exe auch keine Ausgabe. Es schreibt darum in Dateien (QTest mit -o, stderr ueber
# QTMUX_TEST_STDERR, siehe TestSpeaks.h), und die gibt dieses Skript danach aus, auch nach Absturz und Zeitablauf
# (QTMUX-200). Umgeleitet wird bewusst nicht: Dafuer muessten Griffe vererbt werden.
param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [string]$Function = ''
)
try { [Console]::OutputEncoding = [Text.Encoding]::UTF8 } catch { Write-Output "Ausgabe nicht auf UTF-8 gestellt: $_" }
$base = Join-Path ([IO.Path]::GetTempPath()) "qtmux-$([IO.Path]::GetFileNameWithoutExtension($Exe))-$PID"
$report = "$base.txt"
$errors = "$base-stderr.txt"
$env:QTMUX_TEST_STDERR = $errors
$list = @("-o", "`"$report,txt`"")
if ($Function) { $list += $Function }
function ShowOutput {
    foreach ($file in $report, $errors) {
        if (Test-Path $file) {
            Get-Content -Encoding UTF8 $file
            Remove-Item $file -ErrorAction SilentlyContinue
        }
        elseif ($file -eq $report) { Write-Output "Keine Ausgabe von $Exe" }
    }
}
# Eigene Frist unter der von ctest (120 s), und gewartet wird nur auf das Testprogramm:
# "-Wait" wartet auch auf alle seine Nachfahren, eine uebrig gebliebene Shell hielte es auf.
$p = Start-Process -FilePath $Exe -ArgumentList $list -PassThru -WindowStyle Hidden
$null = $p.Handle   # ohne den Griff bleibt ExitCode leer
if (-not $p.WaitForExit(110000)) {
    Write-Output "Frist von 110 s abgelaufen, beende $Exe"
    $p.Kill()
    $null = $p.WaitForExit(5000)
    ShowOutput
    exit 124
}
ShowOutput
exit $p.ExitCode
