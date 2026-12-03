param([Parameter(Mandatory)][ValidatePattern('^[0-9][0-9]-[A-Za-z0-9-]+$')][string]$Name)
$ErrorActionPreference='Stop'
$project=(Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$archive=(Resolve-Path (Join-Path $project 'Build/Overnight')).Path
$holding=(Resolve-Path (Join-Path $project 'Build/OvernightWork/Retired')).Path
$original=(Resolve-Path -LiteralPath (Join-Path $archive $Name)).Path
$target=[IO.Path]::GetFullPath([IO.Path]::Combine($holding,$Name))
if ([IO.Path]::GetDirectoryName($original) -ne $archive -or [IO.Path]::GetDirectoryName($target) -ne $holding) {throw 'Unexpected package path'}
$number=[int]($Name.Substring(0,2))
$newer=@(Get-ChildItem -Directory -LiteralPath $archive | Where-Object {
    $_.Name -match '^\d\d-' -and [int]$_.Name.Substring(0,2) -gt $number -and
    (Test-Path -LiteralPath (Join-Path $_.FullName 'OvernightSnapshot.json')) -and
    (Test-Path -LiteralPath (Join-Path $_.FullName 'Windows/StarProject.exe'))
})
if ($newer.Count -lt 2) {throw 'Two verified successors are required'}
if (Get-Process -Name StarProject -ErrorAction SilentlyContinue | Where-Object {$_.Path -and $_.Path.StartsWith($original+'\',[StringComparison]::OrdinalIgnoreCase)}) {throw 'The old build is running'}
if (Test-Path -LiteralPath $target) {throw 'Retired destination already exists'}
Move-Item -LiteralPath $original -Destination $target
