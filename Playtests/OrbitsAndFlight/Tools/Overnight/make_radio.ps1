param([string]$KeyPattern="*")
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Speech
$root=(Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$out=Join-Path $root 'ArtSource/FlightOps/Radio'
[void][IO.Directory]::CreateDirectory($out)
$scratch=Join-Path $root 'Build/OvernightWork/Radio'
[void][IO.Directory]::CreateDirectory($scratch)
$format=New-Object System.Speech.AudioFormat.SpeechAudioFormatInfo(22050,[System.Speech.AudioFormat.AudioBitsPerSample]::Sixteen,[System.Speech.AudioFormat.AudioChannel]::Mono)
foreach ($entry in Import-Csv -LiteralPath (Join-Path $root 'Content/SurveyData/FlightRadio.csv')) {
    if ($entry.Key -notlike $KeyPattern) {continue}
    $voice=New-Object System.Speech.Synthesis.SpeechSynthesizer
    $voice.SelectVoice("Microsoft "+$entry.Voice+" Desktop")
    $voice.Rate=if ($entry.Speaker -eq 'SABLE CHARTER') { -1 } else { 0 }
    $raw=Join-Path $scratch ($entry.Key+'.wav')
    $voice.SetOutputToWaveFile($raw,$format)
    $voice.Speak($entry.Line)
    $voice.Dispose()
    $destination=Join-Path $out ($entry.Key+'.wav')
    & ffmpeg -hide_banner -loglevel error -y -i $raw -af 'highpass=f=230,lowpass=f=3700,acompressor=threshold=0.13:ratio=2:attack=10:release=90,volume=1.6' -ar 24000 -ac 1 $destination
    if ($LASTEXITCODE -ne 0) {throw "Voice rendering failed for $($entry.Key)"}
}
