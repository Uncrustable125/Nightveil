# Copies Epic's mannequins and prototype materials from your own Unreal install into this project.
# They are Epic's files, so they are not in this repository. Run once after cloning, before opening the project.
param([string]$Engine = "C:\Program Files\Epic Games\UE_5.9")
$ErrorActionPreference = "Stop"
$content = Join-Path (Split-Path $PSScriptRoot) "Content"
$templates = Join-Path $Engine "Templates\TemplateResources\High"
foreach ($pair in @(@("Characters\Content\Mannequins", "Characters\Mannequins"), @("LevelPrototyping\Content", "LevelPrototyping"))) {
    $from = Join-Path $templates $pair[0]
    $to = Join-Path $content $pair[1]
    if (-not (Test-Path $from)) { throw "Not found: $from. Pass your Unreal Engine 5.9 folder with -Engine." }
    New-Item -ItemType Directory -Force $to | Out-Null
    Copy-Item "$from\*" $to -Recurse -Force
    "Copied $($pair[1])"
}
