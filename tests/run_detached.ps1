# Startet ein Test-Exe LOSGELÖST von der aufrufenden Konsole und reicht den
# Exit-Code an ctest durch.
#
# Hintergrund (Windows): ctest ist eine Konsolen-App. Ein direkt gestartetes
# Test-Exe würde deren Konsole erben; die per ConPTY gestarteten Kind-Shells
# hängen sich dann an diese Konsole statt an die Pseudo-Konsole, und die
# PTY-E2E-Tests bekommen nie Ausgabe (bzw. hängen). Über Start-Process gestartet,
# hat das (GUI-Subsystem-)Test-Exe keine geerbte Konsole -> ConPTY bindet korrekt.
param(
    [Parameter(Mandatory = $true)][string]$Exe
)
# Eigene Frist unter der von ctest (120 s), und gewartet wird nur auf das Testprogramm:
# "-Wait" wartet auch auf alle seine Nachfahren, eine uebrig gebliebene Shell hielte es auf.
$p = Start-Process -FilePath $Exe -PassThru -WindowStyle Hidden
$null = $p.Handle   # ohne den Griff bleibt ExitCode leer
if (-not $p.WaitForExit(110000)) {
    Write-Output "Frist von 110 s abgelaufen, beende $Exe"
    $p.Kill()
    exit 124
}
exit $p.ExitCode
