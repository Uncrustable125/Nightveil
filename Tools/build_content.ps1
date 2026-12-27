# Regenerates generated content. Close the editor first.
#   .\Tools\build_content.ps1                  materials, props, animations and sound (maps are left alone)
#   .\Tools\build_content.ps1 -Parts audio     only sounds and voices, for example after editing story.json
#   .\Tools\build_content.ps1 -Parts mission   REPLACES the L_HighTide map
#   .\Tools\build_content.ps1 -Parts level     REPLACES the L_Rooftops map
param(
    [string]$Parts = "assets,looks,props,animations,audio",
    [string]$Engine = "C:\Program Files\Epic Games\UE_5.9"
)
$root = Split-Path $PSScriptRoot
$script = (Join-Path $PSScriptRoot "build_content.py") -replace '\\', '/'
if ($Parts -match "audio") { & (Join-Path $PSScriptRoot "make_voices.ps1") }
$env:NIGHTVEIL_PARTS = $Parts
$log = Join-Path $root ("Saved\Logs\BuildContent_{0}.log" -f ($Parts -replace ',', '_'))
& "$Engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" (Join-Path $root "Nightveil.uproject") "-ExecutePythonScript=$script" -unattended -nosplash -nosound -RenderOffscreen "-abslog=$log" | Out-Null
Select-String -Path $log -CaseSensitive -Pattern "NIGHTVEIL|LogPython: (Error|Warning)|^\s+File |^\w*Error:|Failed to compile Material|/Generated/Material|error X" | ForEach-Object { $_.Line -replace '^\[[^\]]*\]\[[^\]]*\]', '' }
if (-not (Select-String -Path $log -Pattern "NIGHTVEIL content OK" -Quiet)) { exit 1 }
