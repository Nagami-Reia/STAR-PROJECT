param(
    [Parameter(Mandatory)][string]$EngineRoot,
    [Parameter(Mandatory)][string]$ArchiveDirectory,
    [string]$SourceRevision,
    [Parameter(Mandatory)][string]$ZipFile
)
$ErrorActionPreference = 'Stop'
$engine = (Resolve-Path -LiteralPath $EngineRoot).Path
$build = Get-Content -LiteralPath (Join-Path $engine 'Engine/Build/Build.version') -Raw | ConvertFrom-Json
$engineVersion = "UE $($build.MajorVersion).$($build.MinorVersion).$($build.PatchVersion) CL $($build.Changelist)"
$archive = (Resolve-Path -LiteralPath $ArchiveDirectory).Path
$windows = Join-Path $archive 'Windows'
$launcher = Join-Path $windows 'StarProject.exe'
$game = Join-Path $windows 'StarProject/Binaries/Win64/StarProject-Win64-Shipping.exe'
$pak = Join-Path $windows 'StarProject/Content/Paks/StarProject-Windows.pak'
$pakHash = (Get-FileHash -LiteralPath $pak -Algorithm SHA256).Hash
$launcherHash = (Get-FileHash -LiteralPath $launcher).Hash
$gameHash = (Get-FileHash -LiteralPath $game).Hash
$details = Join-Path $archive "ReleaseMetadata/$pakHash"
$receipt = Join-Path $details 'Identity.json'
$sourceFile = Join-Path $archive 'BuildSource.json'
if (!(Test-Path -LiteralPath $sourceFile)) { $sourceFile = $receipt }
$recorded = $null
if (Test-Path -LiteralPath $sourceFile) {
    $recorded = Get-Content -LiteralPath $sourceFile -Raw | ConvertFrom-Json
    if ($recorded.engine -ne $engineVersion -or $recorded.launcherSHA256 -ne $launcherHash -or
        $recorded.executableSHA256 -ne $gameHash -or $recorded.pakSHA256 -ne $pakHash) {
        throw 'The staged executable, content or engine differs from the recorded build'
    }
    if (!$SourceRevision) { $SourceRevision = $recorded.sourceRevision }
}
if (!$SourceRevision) { throw 'This older archive needs the source revision used for its build' }
$commit = git -C $PSScriptRoot rev-parse --verify "$SourceRevision^{commit}"
if ($LASTEXITCODE -ne 0) { throw "Unknown build revision $SourceRevision" }
if ($recorded -and $recorded.sourceRevision -ne $commit) { throw 'The requested source revision differs from the one recorded for these game files' }
New-Item -Path $details -ItemType Directory -Force | Out-Null
& (Join-Path $engine 'Engine/Binaries/Win64/UnrealPak.exe') $pak -Extract $details '-Filter=*Release.csv' *> (Join-Path $details 'Extract.log')
if ($LASTEXITCODE -ne 0) { throw "Could not extract Release.csv from $pak" }
$table = Join-Path $details 'StarProject/Content/SurveyData/Release.csv'
$rows = @(Import-Csv -LiteralPath $table -Encoding UTF8)
$committedTable = @(git -C $PSScriptRoot show "${commit}:Content/SurveyData/Release.csv")
if ($LASTEXITCODE -ne 0) { throw "The revision has no release string table" }
$expected = @($committedTable | ConvertFrom-Csv)
if (Compare-Object $expected $rows -Property Key,SourceString -SyncWindow 0) {
    throw 'The staged English differs from the specified build revision'
}
$identity = [ordered]@{
    configuration = 'Windows Shipping'
    engine = $engineVersion
    sourceRevision = $commit
    launcherSHA256 = $launcherHash
    gameBinary = [IO.Path]::GetFileName($game)
    executableSHA256 = $gameHash
    pakSHA256 = $pakHash
    cookedTable = 'Release.csv'
    tableSHA256 = (Get-FileHash -LiteralPath $table).Hash
    stringCount = $rows.Count
}
if ($recorded.changedGameInputs) { $identity['changedGameInputs'] = @($recorded.changedGameInputs) }
$identity | ConvertTo-Json | Set-Content -LiteralPath $receipt -Encoding UTF8
& python (Join-Path $PSScriptRoot 'ArchiveWindows.py') $windows $receipt $table $ZipFile
exit $LASTEXITCODE
