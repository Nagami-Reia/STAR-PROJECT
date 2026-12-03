param([Parameter(Mandatory)][string]$EngineRoot)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$work = Join-Path $projectRoot 'Build/FieldPersonnel'
$scratch = Join-Path $work 'Scratch'
$project = Join-Path $scratch 'Scratch.uproject'
$editor = Join-Path $EngineRoot 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
if (!(Test-Path -LiteralPath $editor -PathType Leaf)) { throw "Unreal Editor was not found under $EngineRoot" }
if (!(Test-Path -LiteralPath $project -PathType Leaf)) {
    New-Item -ItemType Directory -Path $scratch -Force | Out-Null
    $version = (Get-Content -Raw -LiteralPath (Join-Path $projectRoot 'StarProject.uproject') | ConvertFrom-Json).EngineAssociation
    $plugins = @('MetaHumanCharacter','PythonScriptPlugin','EditorScriptingUtilities') | ForEach-Object { @{ Name = $_; Enabled = $true } }
    @{ FileVersion = 3; EngineAssociation = $version; Plugins = @($plugins) } | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $project -Encoding ascii
}
$engineOptions = @(
    '[/Script/UdpMessaging.UdpMessagingSettings]:EnableTransport=False',
    '[/Script/UdpMessaging.UdpMessagingSettings]:EnableTunnel=False',
    '[/Script/TcpMessaging.TcpMessagingSettings]:EnableTransport=False',
    '[/Script/AppleARKit.AppleARKitSettings]:bEnableLiveLinkForFaceTracking=False',
    '[/Script/AndroidFileServerEditor.AndroidFileServerRuntimeSettings]:bEnablePlugin=False',
    '[Zen.AutoLaunch]:RemoteNetworkService=None'
)
$script = Join-Path $PSScriptRoot 'FieldPersonnelExportMetaHuman.py'
& $editor $project /Engine/Maps/Entry -unattended -nosplash -nop4 -NoSound -NoMessaging -NoTraceServer '-TraceAutoStart=0' "-ini:Engine:$($engineOptions -join ',')" "-ExecutePythonScript=$script" "-abslog=$(Join-Path $work 'export.log')"
exit $LASTEXITCODE
