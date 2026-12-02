param([Parameter(Mandatory)][string]$EvidenceRoot)
$ErrorActionPreference='Stop'
$base=(Resolve-Path $EvidenceRoot).Path
$runner=Join-Path $PSScriptRoot 'SurveyRun.py'
$order=@(
    @{Run='BaselineClean';Pkg='BasePackage';Size='perf1080'},
    @{Run='FinalClean';Pkg='Release';Size='perf1080'},
    @{Run='FinalClean';Pkg='Release';Size='perf1440'},
    @{Run='BaselineClean';Pkg='BasePackage';Size='perf1440'}
)
foreach($leg in $order){
    $folder=Join-Path $base $leg.Run
    $pack=Join-Path $base $leg.Pkg
    if(!(Test-Path (Join-Path $pack 'StarProject.exe'))){$pack=Join-Path $pack 'Windows'}
    $exe=Join-Path $pack 'StarProject.exe'
    $size=$leg.Size
    New-Item -ItemType Directory -Force $folder | Out-Null
    $guard=Join-Path $folder "$size-isolation.txt"
    do{
        while(Get-Process -Name StarProject -ErrorAction SilentlyContinue){Start-Sleep 4}
        $launch=Start-Process -FilePath (Get-Command python).Source -ArgumentList @(
            ('"'+$runner+'"'),('"'+$exe+'"'),('"'+$folder+'"'),$size) -WindowStyle Hidden -PassThru
        $contended=$false
        Add-Content $guard "$(Get-Date -Format o) started"
        do{
            foreach($game in Get-Process -Name StarProject -ErrorAction SilentlyContinue){
                if($game.Path -and !$game.Path.StartsWith($pack,[StringComparison]::OrdinalIgnoreCase)){
                    if(!$contended){Add-Content $guard "$(Get-Date -Format o) concurrent $($game.Path)"}
                    $contended=$true
                }
            }
            Start-Sleep 2
            $launch.Refresh()
        }while(!$launch.HasExited)
        $launch.WaitForExit()
        if($launch.ExitCode -ne 0){throw "$size failed in $folder"}
        if($contended){
            $retry=Join-Path $folder ("overlap-"+$size+"-"+(Get-Date -Format HHmmss))
            New-Item -ItemType Directory -Force $retry | Out-Null
            Copy-Item -LiteralPath (Join-Path $folder $size) -Destination $retry -Recurse
            Copy-Item -LiteralPath (Join-Path $folder "$size.log") -Destination $retry
        }
    }while($contended)
    Add-Content $guard "$(Get-Date -Format o) finished with no other StarProject process observed"
}
