# Speaks every line in story.json with the voices built into Windows and saves them as WAV files for make_audio.py.
# Works offline. build_content.ps1 runs this for you when its parts include "audio".
param([string]$Out = (Join-Path (Split-Path $PSScriptRoot) "Saved\Voices"))
$ErrorActionPreference = "Stop"
$story = [IO.File]::ReadAllText((Join-Path (Split-Path $PSScriptRoot) "Content\Nightveil\Story\story.json")) | ConvertFrom-Json

Add-Type -AssemblyName System.Runtime.WindowsRuntime
[void][Windows.Media.SpeechSynthesis.SpeechSynthesizer, Windows.Media.SpeechSynthesis, ContentType = WindowsRuntime]
[void][Windows.Storage.Streams.DataReader, Windows.Storage.Streams, ContentType = WindowsRuntime]
$asTask = [System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object {
    $_.Name -eq "AsTask" -and $_.IsGenericMethod -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1' } | Select-Object -First 1
function Wait-Result($operation, [type]$type) {
    $task = $asTask.MakeGenericMethod($type).Invoke($null, @($operation))
    [void]$task.Wait(30000)
    $task.Result
}

$synth = New-Object Windows.Media.SpeechSynthesis.SpeechSynthesizer
$installed = [Windows.Media.SpeechSynthesis.SpeechSynthesizer]::AllVoices
if (Test-Path $Out) { Get-ChildItem $Out -Filter "VO_*.wav" | Remove-Item }
[void](New-Item -ItemType Directory -Force $Out)

function Save-Line([string]$id, [string]$who, [string]$text) {
    $speaker = $story.speakers.$who
    $voice = $installed | Where-Object { $_.DisplayName -match $speaker.voice -and $_.Language -like "en*" } | Select-Object -First 1
    if (-not $voice) { $voice = $installed | Where-Object { $_.Language -like "en*" } | Select-Object -First 1 }
    $synth.Voice = $voice
    $clean = [Security.SecurityElement]::Escape($text)
    $ssml = "<speak version='1.0' xmlns='http://www.w3.org/2001/10/synthesis' xml:lang='$($voice.Language)'><prosody pitch='$($speaker.pitch)' rate='$($speaker.rate)'>$clean</prosody></speak>"
    $stream = Wait-Result ($synth.SynthesizeSsmlToStreamAsync($ssml)) ([Windows.Media.SpeechSynthesis.SpeechSynthesisStream])
    $reader = New-Object Windows.Storage.Streams.DataReader($stream.GetInputStreamAt(0))
    [void](Wait-Result ($reader.LoadAsync([uint32]$stream.Size)) ([uint32]))
    $bytes = New-Object byte[] $stream.Size
    $reader.ReadBytes($bytes)
    [IO.File]::WriteAllBytes((Join-Path $Out "VO_$id.wav"), $bytes)
    $script:count++
}

$count = 0
foreach ($d in $story.dialogues.PSObject.Properties) {
    foreach ($n in $d.Value.nodes.PSObject.Properties) { Save-Line "$($d.Name)_$($n.Name)" $n.Value.who $n.Value.text }
}
foreach ($s in $story.scenes.PSObject.Properties) {
    for ($i = 0; $i -lt $s.Value.lines.Count; $i++) { Save-Line "scene_$($s.Name)_$i" $s.Value.lines[$i].who $s.Value.lines[$i].text }
}
foreach ($b in $story.barks.PSObject.Properties) {
    $voices = if ($b.Name -eq "scream") { $story.screamVoices } elseif ($b.Name -eq "hurt") { $story.barkVoices + $story.screamVoices } else { $story.barkVoices }
    foreach ($v in $voices) { for ($i = 0; $i -lt $b.Value.Count; $i++) { Save-Line "bark_$($b.Name)_${i}_$v" $v $b.Value[$i] } }
}
Write-Output "NIGHTVEIL voices: $count lines"
