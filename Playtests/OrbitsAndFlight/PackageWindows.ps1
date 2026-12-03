param([string]$EngineRoot = (Join-Path (Split-Path -Parent $PSScriptRoot) 'UNREAL ENGINE/UE_5.8'),
      [string]$ArchiveDirectory = (Join-Path $PSScriptRoot 'Build/Native'),
      [ValidateSet('Development','Shipping')][string]$Configuration='Development',
      [string]$StagingProject = (Join-Path $PSScriptRoot 'Build/CookProject/StarProject'))
$ErrorActionPreference = 'Stop'
$gameInputs = @('StarProject.uproject','Source','Config','Content','Plugins')
function Get-ChangedGameInputs([string]$revision) {
    git -C $PSScriptRoot diff --name-only $revision -- @gameInputs
    if ($LASTEXITCODE -ne 0) { throw 'Could not compare the game inputs with the source revision' }
    git -C $PSScriptRoot ls-files --others --exclude-standard -- @gameInputs
    if ($LASTEXITCODE -ne 0) { throw 'Could not list untracked game inputs' }
}
$sourceRevision = $null
if ($Configuration -eq 'Shipping' -and (Get-Command git -ErrorAction SilentlyContinue)) {
    $sourceRevision = git -C $PSScriptRoot rev-parse --verify HEAD 2>$null
    if ($LASTEXITCODE -eq 0) { $changedAtStart = @(Get-ChangedGameInputs $sourceRevision) }
    else { $sourceRevision = $null }
}
# Give the cooker sibling engine and project trees even when UE is installed in the repository.
New-Item -ItemType Directory -Path $stagingProject -Force | Out-Null
foreach ($name in 'Source','Config','Content','Plugins') {
    $original = Join-Path $PSScriptRoot $name
    $link = Join-Path $stagingProject $name
    if ((Test-Path $original) -and !(Test-Path $link)) {
        New-Item -ItemType Junction -Path $link -Target $original | Out-Null
    }
}
$project = Join-Path $stagingProject 'StarProject.uproject'
Copy-Item (Join-Path $PSScriptRoot 'StarProject.uproject') $project -Force
$archive = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($ArchiveDirectory)
$prerequisites = @()
if ($Configuration -eq 'Shipping') { $prerequisites = @('-prereqs') }
& (Join-Path $EngineRoot 'Engine/Build/BatchFiles/RunUAT.bat') -WaitForUATMutex BuildCookRun "-project=$project" '-ubtargs=-WaitMutex -NoHotReloadFromIDE -UBAHost=127.0.0.1' '-AdditionalCookerOptions=-NoTraceServer -TraceAutoStart=0' -noP4 -platform=Win64 "-clientconfig=$Configuration" -build -cook -stage -pak -archive "-archivedirectory=$archive" @prerequisites -unattended -utf8output
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
if ($sourceRevision) {
    $windows = Join-Path $archive 'Windows'
    $engine = Get-Content -LiteralPath (Join-Path $EngineRoot 'Engine/Build/Build.version') -Raw | ConvertFrom-Json
    $stamp = [ordered]@{
        engine = "UE $($engine.MajorVersion).$($engine.MinorVersion).$($engine.PatchVersion) CL $($engine.Changelist)"
        sourceRevision = $sourceRevision
        changedGameInputs = @($changedAtStart + @(Get-ChangedGameInputs $sourceRevision) | Sort-Object -Unique)
        launcherSHA256 = (Get-FileHash -LiteralPath (Join-Path $windows 'StarProject.exe')).Hash
        executableSHA256 = (Get-FileHash -LiteralPath (Join-Path $windows 'StarProject/Binaries/Win64/StarProject-Win64-Shipping.exe')).Hash
        pakSHA256 = (Get-FileHash -LiteralPath (Join-Path $windows 'StarProject/Content/Paks/StarProject-Windows.pak')).Hash
    }
    $temporary = Join-Path $archive ("BuildSource-" + [guid]::NewGuid().ToString('N') + '.tmp')
    try {
        $stamp | ConvertTo-Json | Set-Content -LiteralPath $temporary -Encoding UTF8
        Move-Item -LiteralPath $temporary -Destination (Join-Path $archive 'BuildSource.json') -Force
    } finally {
        if (Test-Path -LiteralPath $temporary) { Remove-Item -LiteralPath $temporary }
    }
}
exit 0
