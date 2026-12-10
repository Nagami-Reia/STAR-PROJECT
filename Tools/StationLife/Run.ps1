param(
    [Parameter(Mandatory)][string]$Game,
    [Parameter(Mandatory)][string]$Case,
    [Parameter(Mandatory)][string]$OutputDir,
    [int]$Width=1920,[int]$Height=1080,[int]$SimFps=60,
    [string[]]$Extra=@(),[switch]$Editor,[switch]$WithAudio,
    [ValidateSet('Orbit','Physics','Flight')][string]$Suite='Orbit'
)
$ErrorActionPreference='Stop'
$out=(New-Item -ItemType Directory -Force -Path $OutputDir).FullName
$exe=(Resolve-Path -LiteralPath $Game).Path
$start=[Diagnostics.ProcessStartInfo]::new($exe)
$start.UseShellExecute=$false
$start.CreateNoWindow=$true
$start.WindowStyle='Hidden'
$captureSound=$WithAudio -or $Case -eq 'StationLifeShifts' -or ($Case -eq 'StationLifeWalk' -and $Extra -contains '-StationLifeFilm')
$quality='r.ScreenPercentage 100,r.DynamicRes.OperationMode 0,r.VSync 0,t.MaxFPS 0,sg.ViewDistanceQuality 3,sg.AntiAliasingQuality 3,sg.ShadowQuality 3,sg.PostProcessQuality 3,sg.TextureQuality 3,sg.EffectsQuality 3,sg.ShadingQuality 3'
if($captureSound){$captureFps=if($SimFps -gt 0){$SimFps}else{24};$quality=$quality.Replace('t.MaxFPS 0',"t.MaxFPS $captureFps")}
if($Editor){$start.ArgumentList.Add((Resolve-Path './StarProject.uproject').Path);$start.ArgumentList.Add('-game')}
elseif($exe -like '*\Binaries\Win64\StarProject.exe'){$start.ArgumentList.Add('StarProject')}
$argsList=@('-d3d12','-RenderOffscreen','-windowed','-unattended','-nosplash','-ForceRes',"-ResX=$Width","-ResY=$Height",
    "-ExecCmds=$quality,Automation RunTests StarProject.$Suite.$Case",'-TestExit=Automation Test Queue Empty',
    "-abslog=$out/run.log","-HabitatOutput=$out","-DockOutput=$out")
if($SimFps -gt 0 -and !$captureSound){$argsList+=@('-benchmark',"-fps=$SimFps")}
if($captureSound){
    # Keep hardware-clock silence in the recording while walking the unpressurized apron.
    $argsList+=@('-enablesound','-ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1','-ini:Engine:[ConsoleVariables]:au.NeverDisableSubmixes=1')
}
foreach($a in ($argsList+$Extra)){$start.ArgumentList.Add($a)}
$p=[Diagnostics.Process]::Start($start)
$p.WaitForExit()
$log=Join-Path $out 'run.log'
Select-String -LiteralPath $log -Pattern 'Test Completed|LogAutomationController: Error|Fatal error' | Select-Object -Last 10 -ExpandProperty Line
if(!(Select-String -LiteralPath $log -SimpleMatch "Result={Success} Name={$Case}" -Quiet)){exit 1}
