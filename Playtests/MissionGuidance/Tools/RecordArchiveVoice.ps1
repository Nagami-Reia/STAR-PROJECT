param([string]$VoiceName='Microsoft Zira Desktop')
$ErrorActionPreference='Stop'
$data=(Resolve-Path (Join-Path $PSScriptRoot '../Content/SurveyData')).Path
$rows=Import-Csv -LiteralPath (Join-Path $data 'WeatherAndArchive.csv')
$lines=foreach($key in 'Ending.Archivist1','Ending.Archivist2'){
    $line=@($rows | Where-Object Key -eq $key)
    if($line.Count -ne 1){throw "Missing spoken text $key"}
    $line[0].SourceString
}
$speaker=New-Object -ComObject SAPI.SpVoice
$token=$speaker.GetVoices() | Where-Object {$_.GetDescription().StartsWith($VoiceName)} | Select-Object -First 1
if(-not $token){throw "Voice unavailable: $VoiceName"}
$speaker.Voice=$token
$speaker.Rate=-1
$file=New-Object -ComObject SAPI.SpFileStream
$file.Format.Type=22
$file.Open((Join-Path $data 'Archive-English.wav'),3,$false)
try{
    $speaker.AllowAudioOutputFormatChangesOnNextSet=$false
    $speaker.AudioOutputStream=$file
    $words=($lines | ForEach-Object {[System.Security.SecurityElement]::Escape($_)}) -join '<silence msec="650"/>'
    [void]$speaker.Speak("<sapi>$words</sapi>",8)
} finally {$file.Close()}
