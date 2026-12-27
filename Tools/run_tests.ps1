# Plays the in-game tests offscreen and prints the results. Screenshots land in Saved\TestShots and Saved\MissionShots.
#   .\Tools\run_tests.ps1                                  everything, two games at a time
#   .\Tools\run_tests.ps1 -Filter Nightveil.Combat         one group of basic actions (in L_Rooftops)
#   .\Tools\run_tests.ps1 -Filter NightveilMission.Routes  one group of mission checks (in L_HighTide)
param(
    [string[]]$Filter = @("Nightveil.", "NightveilMission.Routes", "NightveilMission.Story", "NightveilMission.EndingsQuiet", "NightveilMission.EndingsDeadly", "NightveilMission.Stealth"),
    [string]$Engine = "C:\Program Files\Epic Games\UE_5.9",
    [int]$AtOnce = 2
)
$root = Split-Path $PSScriptRoot
$failed = $false
$waiting = New-Object System.Collections.Queue (, $Filter)
$running = @()
while ($waiting.Count -or $running) {
    while ($waiting.Count -and $running.Count -lt $AtOnce) {
        $name = $waiting.Dequeue()
        $map = if ($name -like "NightveilMission*") { "L_HighTide" } else { "L_Rooftops" }
        $log = Join-Path $root "Saved\Logs\Tests_$($name.Trim('.')).log"
        $arguments = "`"$(Join-Path $root 'Nightveil.uproject')`" /Game/Nightveil/Maps/$map -game -RenderOffscreen -windowed -ResX=1280 -ResY=720 -unattended -nosplash -nosound `"-ExecCmds=Automation RunTests $name;Quit`" `"-abslog=$log`""
        $process = Start-Process "$Engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" $arguments -WindowStyle Hidden -PassThru
        $running += [pscustomobject]@{ Name = $name; Log = $log; Process = $process }
    }
    Start-Sleep -Milliseconds 500
    $done = @($running | Where-Object { $_.Process.HasExited })
    $running = @($running | Where-Object { -not $_.Process.HasExited })
    foreach ($item in $done) {
        "=== $($item.Name)"
        $lines = Select-String -Path $item.Log -CaseSensitive -Pattern "PASS ", "FAIL ", "Test Completed", "LogNightveil: (Error|Warning)", "Fatal error", "Assertion failed", "Unhandled Exception", "No automation tests"
        $lines | ForEach-Object { $_.Line -replace '^\[[^\]]*\]\[[^\]]*\]', '' }
        if (-not ($lines -match "Result=\{Success\}") -or ($lines -match "FAIL |Result=\{Fail|Fatal|Assertion|Unhandled")) { $failed = $true }
    }
}
if ($failed) { exit 1 }
