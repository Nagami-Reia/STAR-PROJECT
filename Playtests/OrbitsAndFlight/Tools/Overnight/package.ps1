param(
    [Parameter(Mandatory)][ValidatePattern('^[0-9][0-9]-[A-Za-z0-9-]+$')][string]$Name,
    [string]$EngineRoot='D:\Epic Games\UE_5.8'
)
$ErrorActionPreference='Stop'
$checkout=(Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$work=Join-Path $checkout 'Build\OvernightWork'
$cook=Join-Path $work 'Cook\StarProject'
$archive=Join-Path $checkout ("Build\Overnight\"+$Name)
if (Test-Path (Join-Path $archive 'Windows\StarProject.exe')) {throw "Package already exists at $archive"}
$revision=(git -C $checkout rev-parse HEAD)
if ($LASTEXITCODE -ne 0) {throw 'Cannot read the source revision'}
$clockSeal=Join-Path $work 'stage-clock-v2.txt'
$refreshClock=!(Test-Path -LiteralPath $clockSeal)
foreach ($tree in 'Source','Config') {
    $original=(Resolve-Path (Join-Path $checkout $tree)).Path
    $copy=[IO.Path]::GetFullPath((Join-Path $cook $tree))
    if (!$copy.StartsWith($cook+'\',[StringComparison]::OrdinalIgnoreCase)) {throw 'Invalid cook path'}
    if (Test-Path -LiteralPath $copy) {
        $item=Get-Item -LiteralPath $copy -Force
        if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) {
            if ($item.LinkType -ne 'Junction' -or [IO.Path]::GetFullPath($item.Target) -ne $original) {throw "Unexpected link at $copy"}
            [IO.Directory]::Delete($copy,$false)
        }
    }
    [void](New-Item -ItemType Directory -Force -Path $copy)
    $sourceFiles=@{}
    foreach ($entry in (Get-ChildItem -File -LiteralPath $original -Recurse)) {
        $relative=[IO.Path]::GetRelativePath($original,$entry.FullName)
        $target=Join-Path $copy $relative
        $sourceFiles[$relative]=$true
        $prior=Get-Item -LiteralPath $target -ErrorAction SilentlyContinue
        $changed=!$prior -or $prior.Length -ne $entry.Length
        if (!$changed) {
            $changed=(Get-FileHash -LiteralPath $entry.FullName -Algorithm SHA256).Hash -ne (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash
        }
        if ($changed) {
            [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
            [IO.File]::Copy($entry.FullName,$target,$true)
        }
        # A source edited during the preceding cook can predate its old object file.
        # UBT must see the staging time on a changed input, even if its authored timestamp is older.
        if ($changed -or $refreshClock) {[IO.File]::SetLastWriteTimeUtc($target,[DateTime]::UtcNow)}
    }
    foreach ($prior in (Get-ChildItem -File -LiteralPath $copy -Recurse)) {
        $relative=[IO.Path]::GetRelativePath($copy,$prior.FullName)
        if (!$sourceFiles.ContainsKey($relative) -and $prior.FullName.StartsWith($copy+'\',[StringComparison]::OrdinalIgnoreCase)) {
            Remove-Item -LiteralPath $prior.FullName -Force
        }
    }
}
if ($refreshClock) {[IO.File]::WriteAllText($clockSeal,[DateTime]::UtcNow.ToString('o'))}
$env:UE_SDKS_ROOT='D:\DevTools\PortableUE\AutoSDK'
$env:TEMP=Join-Path $work 'Temp';$env:TMP=$env:TEMP
[Environment]::SetEnvironmentVariable('UE-LocalDataCachePath',(Join-Path $work 'DDC'),'Process')
& (Join-Path $checkout 'PackageWindows.ps1') -EngineRoot $EngineRoot -ArchiveDirectory $archive -StagingProject $cook
if ($LASTEXITCODE -ne 0) {exit $LASTEXITCODE}
$exe=Join-Path $archive 'Windows\StarProject\Binaries\Win64\StarProject.exe'
[ordered]@{revision=$revision.Trim();binary=(Get-FileHash -LiteralPath $exe).Hash} | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $archive 'OvernightSnapshot.json') -Encoding utf8
