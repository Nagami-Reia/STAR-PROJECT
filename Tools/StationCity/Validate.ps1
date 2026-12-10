param(
    [Parameter(Mandatory)][string]$Game,
    [Parameter(Mandatory)][string]$OutputDir,
    [ValidateSet('Functional','Perf','Film')][string]$Group='Functional'
)
$ErrorActionPreference='Stop'
$root=(Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$runner=Join-Path $root 'Tools/StationLife/Run.ps1'
$exe=(Resolve-Path -LiteralPath $Game).Path
$dest=(New-Item -ItemType Directory -Force $OutputDir).FullName
$script:failed=@()
function Run([string]$test,[string]$sub,[int]$width,[int]$height,[int]$fps,[string[]]$flags=@(),[bool]$sound=$false){
    $dir=Join-Path $dest $sub
    & $runner -Game $exe -Case $test -OutputDir $dir -Width $width -Height $height -SimFps $fps -Extra $flags -WithAudio:$sound
    if($LASTEXITCODE){$script:failed+=$sub}
}
switch($Group){
    'Functional' {
        Run 'MeridianStation' 'Orbit' 1280 720 30
        Run 'AxialPassages' 'AxialPassages' 1600 900 30
        Run 'StationAirlock' 'Airlock' 1280 720 30
        Run 'StationBerthing' 'AxialPorts' 1600 900 30 @('-SurveyTestProfile=AxialBerthing',"-UserDir=$dest/Profile-Axial")
        Run 'HabitatNearView' 'NearView' 1600 900 30
        Run 'HabitatNearView' 'Near15' 1280 720 15 @('-HabitatTrack')
        Run 'HabitatStability' 'Walk18' 1280 720 18
        Run 'HabitatLighting' 'Lighting' 1600 900 30
        Run 'HabitatGlazing' 'Glazing' 1280 720 30
        Run 'StationCitySystems' 'CitySystems' 1280 720 30
        Run 'StationCityWalk' 'CityWalk' 1280 720 30 @('-SurveyTestProfile=CityWalk',"-UserDir=$dest/Profile-CityWalk")
        Run 'StationLifeWalk' 'LifeWalk' 1280 720 30 @('-SurveyTestProfile=LifeWalk',"-UserDir=$dest/Profile-LifeWalk")
        $legacy=Get-ChildItem (Join-Path $root 'Build/GravityHabitats/Windows/StarProject/Saved/SaveGames') -Filter 'SurveyTest_Hab_*.sav' -ErrorAction SilentlyContinue | Sort-Object Name | Select-Object -First 1
        if($legacy){Run 'StationLifeSystems' 'Legacy' 1280 720 30 @("-ResidenceLegacy=$($legacy.FullName)")}
        foreach($site in @('Garden','Train','Yard')){
            $profile=Join-Path $dest ("Profile-"+$site)
            $state=Join-Path $dest ($site+'.pose')
            $flags=@("-UserDir=$profile","-SurveyTestProfile=City$site","-CityStateFile=$state","-CitySave=$site")
            Run 'StationCitySave' ("Save-"+$site) 1280 720 30 $flags
            Run 'StationCityRestart' ("Restart-"+$site) 1280 720 30 $flags
        }
        Run 'ResidentialLift' 'ResidentialLift' 1280 720 30
        $dockProfile=Join-Path $dest 'Profile-Dock'
        Run 'DockArrival' 'DockArrival' 1280 720 30 @('-HabitatVisit','-HabitatCheckpoints','-SurveyTestProfile=CityDock',"-UserDir=$dockProfile")
        Run 'HabitatStability' 'Stability' 1600 900 30 @('-HabitatCycle','-HabitatTrack')
    }
    'Perf' {
        Run 'StationCitySurvey' 'Perf-1080' 1920 1080 0
        Run 'StationCitySurvey' 'Perf-1440' 2560 1440 0
    }
    'Film' {Run 'StationCityVoyage' 'Voyage' 1600 900 24 @('-CityFilm') $true}
}
if($script:failed.Count){Write-Output ("Failed: "+($script:failed -join ', '));exit 1}
