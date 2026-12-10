param([string]$Game = (Join-Path $PSScriptRoot '../Build/Native/Windows/StarProject.exe'), [switch]$Film,
      [string]$EvidenceDirectory=(Join-Path $PSScriptRoot "../Build/BasinReview"))
$ErrorActionPreference='Stop'
$Game=(Resolve-Path $Game).Path
$EvidenceDirectory=[IO.Path]::GetFullPath($EvidenceDirectory)
New-Item -ItemType Directory -Path $EvidenceDirectory -Force | Out-Null
$log=Join-Path $EvidenceDirectory 'Acceptance.log'
$argsList=@('-RenderOffscreen','-unattended','-nosound','-windowed','-ForceRes','-ResX=1280','-ResY=720','-NoVSync','-NoScreenMessages',
    '"-ExecCmds=r.ScreenPercentage 100,r.DynamicRes.OperationMode 0,t.MaxFPS 0,Automation RunTests StarProject.Atmosphere"',
    '"-TestExit=Automation Test Queue Empty"', ('"-abslog='+$log+'"'))
$argsList+=('"-UserDir='+(Join-Path $EvidenceDirectory 'User')+'"')
if($Film){
    $argsList+=@('-CloudFilm','-StellarSurvey',
        ('"-MeridianFrames='+(Join-Path $EvidenceDirectory 'Motion')+'"'),
        ('"-StellarEvidence='+(Join-Path $EvidenceDirectory 'Lighting')+'"'))
}
$proc=Start-Process -FilePath $Game -ArgumentList $argsList -WindowStyle Hidden -Wait -PassThru
if($proc.ExitCode -ne 0){throw "Game exited with $($proc.ExitCode); see $log"}
foreach($test in 'BasinLaunch','BasinShadow','BasinTraverse','SkyViews','HydrostaticColumn','StellarAppearance','OrbitalMotion','OrbitalShadow'){
    if (!(Select-String -LiteralPath $log -Pattern ("Result=\{Success\}.*Name=\{"+$test+"\}"))){throw "Missing success for $test in $log"}
}
Write-Output "Basin flight and atmosphere tests passed. See $log"
