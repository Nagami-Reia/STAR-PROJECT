param(
    [Parameter(Mandatory)][ValidateSet('before','after')][string]$Phase,
    [Parameter(Mandatory)][string]$EngineRoot
)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$editor=Join-Path $EngineRoot 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
$project=Join-Path $root 'StarProject.uproject'
$script=Join-Path $PSScriptRoot 'ReviewEnvironment.py'
$proof=Join-Path $root 'Build/Evidence/EnvironmentReview'
New-Item -ItemType Directory -Path $proof -Force |Out-Null
$log=Join-Path $proof ("Studio-"+$Phase+".log")
$oldPhase=$env:STAR_LOOKDEV_PHASE
$oldSDK=$env:UE_SKIP_UBT_SDK_SETUP
$oldFilter=$env:STAR_LOOKDEV_FILTER
try {
    $env:STAR_LOOKDEV_PHASE=$Phase
    $env:UE_SKIP_UBT_SDK_SETUP='1'
    $env:STAR_LOOKDEV_FILTER=''
    & $editor $project '/Engine/Maps/Entry' '-EnablePlugins=PythonScriptPlugin,EditorScriptingUtilities' "-ExecutePythonScript=$script" -NoMessaging -NoTraceServer '-TraceAutoStart=0' -NoSound -unattended -nop4 -NoLiveCoding -RenderOffscreen -AllowCommandletRendering -NoTextureStreaming -dx12 "-abslog=$log"
    if($LASTEXITCODE -or (Select-String -Path $log -Pattern 'LogPython: Error:|Failed to compile Material|Critical error:')){throw "Unreal capture failed. See $log"}
    $gate=if($Phase -eq 'after'){@('--gate')}else{@()}
    & python (Join-Path $PSScriptRoot 'ValidateEnvironmentArt.py') $Phase @gate
    if($LASTEXITCODE){throw "Correct the flagged assets in $proof/$Phase/audit.json"}
    if($Phase -eq 'after'){
        & python (Join-Path $PSScriptRoot 'BuildEnvironmentReview.py')
        if($LASTEXITCODE){throw 'Could not assemble environment comparisons'}
    }
} finally {
    $env:STAR_LOOKDEV_PHASE=$oldPhase
    $env:UE_SKIP_UBT_SDK_SETUP=$oldSDK
    $env:STAR_LOOKDEV_FILTER=$oldFilter
}
