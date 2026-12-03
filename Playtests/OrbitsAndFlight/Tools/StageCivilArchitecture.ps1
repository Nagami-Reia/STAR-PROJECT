param([switch]$Publish,[string[]]$Models)
$ErrorActionPreference='Stop'
$projectRoot=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$stage=Join-Path $projectRoot 'Build/ArchitecturePayload'
$survey=Join-Path $projectRoot 'Content/Survey'
$stageSurvey=Join-Path $stage 'Content/Survey'
$art=Join-Path $survey 'Architecture'
$payload=Join-Path $stageSurvey 'Architecture'
$source=Join-Path $projectRoot 'ArtSource/Architecture/ArchitectureMeshes.json'
if(!$Publish) {
    New-Item -ItemType Directory -Path $payload -Force | Out-Null
    foreach($folder in Get-ChildItem -LiteralPath $survey -Directory) {
        if($folder.Name -eq 'Architecture'){continue}
        $alias=Join-Path $stageSurvey $folder.Name
        if(!(Test-Path -LiteralPath $alias)){New-Item -ItemType Junction -Path $alias -Target $folder.FullName | Out-Null}
    }
    $finish=Join-Path $payload 'Finishes'
    if(!(Test-Path -LiteralPath $finish)){New-Item -ItemType Junction -Path $finish -Target (Join-Path $art 'Finishes') | Out-Null}
    $config=Join-Path $stage 'Config'
    New-Item -ItemType Directory -Path $config -Force | Out-Null
    Set-Content -LiteralPath (Join-Path $config 'DefaultEngine.ini') -Encoding utf8 -Value @(
        '[/Script/EngineSettings.GameMapsSettings]'
        'EditorStartupMap=/Engine/Maps/Entry'
        'GameDefaultMap=/Engine/Maps/Entry'
    )
    Set-Content -LiteralPath (Join-Path $stage 'ArchitecturePayload.uproject') -Encoding utf8 -Value '{"FileVersion":3,"EngineAssociation":"5.8","Plugins":[{"Name":"PythonScriptPlugin","Enabled":true},{"Name":"EditorScriptingUtilities","Enabled":true}]}'
    exit 0
}
$names=(Get-Content -Raw -LiteralPath $source | ConvertFrom-Json).PSObject.Properties.Name
if($Models){
    foreach($requested in $Models){if($requested -notin $names){throw "Unknown architecture model $requested"}}
    $names=$Models
}
$stageVerified=(Resolve-Path -LiteralPath $payload).Path
$artVerified=(Resolve-Path -LiteralPath $art).Path
if($stageVerified -ne (Join-Path $projectRoot 'Build\ArchitecturePayload\Content\Survey\Architecture') -or
    $artVerified -ne (Join-Path $projectRoot 'Content\Survey\Architecture')) {throw 'Unexpected architecture folder'}
$fittings=Join-Path $artVerified 'Fittings'
New-Item -ItemType Directory -Path $fittings -Force | Out-Null
$relative=@()
foreach($name in $names){
    if($name -notmatch '^[A-Za-z0-9]+$'){throw "Unexpected native mesh name $name"}
    $relative+=($name+'.uasset')
}
if(!$Models){foreach($finish in @('Brass','Stainless','Glazed')){$relative+=(Join-Path 'Fittings' ('MI_Civil'+$finish+'.uasset'))}}
$pending=@()
foreach($file in $relative) {
    $from=Join-Path $stageVerified $file;$to=Join-Path $artVerified $file
    if(!(Test-Path -LiteralPath $from)){throw "Missing staged architecture package $file"}
    $digest=(Get-FileHash -LiteralPath $from).Hash
    if((Test-Path -LiteralPath $to) -and (Get-FileHash -LiteralPath $to).Hash -eq $digest){continue}
    if(Test-Path -LiteralPath $to){
        $lock=[IO.File]::Open($to,[IO.FileMode]::Open,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None);$lock.Dispose()
    }
    $pending+=@([PSCustomObject]@{From=$from;To=$to;Digest=$digest})
}
foreach($item in $pending){
    $incoming=$item.To+'.staged'
    Copy-Item -LiteralPath $item.From -Destination $incoming -Force
    if((Get-FileHash -LiteralPath $incoming).Hash -ne $item.Digest){throw "Copy verification failed: $incoming"}
    [IO.File]::Move($incoming,$item.To,$true)
}
Write-Output "Published $($pending.Count) verified architecture packages."
