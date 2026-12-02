"""Run the same packaged route and still cameras for each surface revision (Windows)."""
import argparse
import subprocess
from pathlib import Path

p = argparse.ArgumentParser()
p.add_argument("package", type=Path, help="Windows/StarProject.exe")
p.add_argument("output", type=Path)
p.add_argument("runs", nargs="+", choices=("views1080","views1440","movie","perf1080","perf1440","checks","samplewalk","finalwalk"))
args = p.parse_args()
out = args.output.resolve()
out.mkdir(parents=True, exist_ok=True)
for name in args.runs:
    height = 1440 if "1440" in name else 1080
    width = height * 16 // 9
    log = out / (name+".log")
    switches = ["-windowed", f"-ResX={width}", f"-ResY={height}", "-ForceRes", "-RenderOffscreen", "-nosound",
                "-NoVSync", "-unattended", "-d3d12", "-NoSplash", "-TestExit=Automation Test Queue Empty", "-abslog="+str(log)]
    commands = ["sg."+group+" 2" for group in ("ViewDistanceQuality","AntiAliasingQuality","ShadowQuality",
                "GlobalIlluminationQuality","ReflectionQuality","PostProcessQuality","TextureQuality","EffectsQuality","FoliageQuality","ShadingQuality")]
    commands.extend(["r.DynamicRes.OperationMode 0","r.ScreenPercentage 100","t.MaxFPS 60"])
    if name.startswith("views"):
        switches.append("-MaterialViews="+str(out/name))
        commands += ["r.EyeAdaptationQuality 0","Automation RunTests StarProject.Settlement.CityMaterialSurvey"]
    elif name.endswith("walk"):
        switches.append("-FinishWalk="+str(out/name))
        if name=="finalwalk":switches.append("-FinalFinishes")
        commands.append("Automation RunTests StarProject.Settlement.CityFinishWalk")
    elif name=="checks":
        commands += ["Automation RunTests StarProject.Settlement"]
    else:
        switches.append("-RouteAudit="+str(out/name))
        if name.startswith("perf"):
            switches.append("-SurfaceMetricsOnly")
            commands.extend(["r.SecondaryScreenPercentage.GameViewport 100","r.AntiAliasingMethod 4","r.VSync 0"])
        commands.append("Automation RunTests StarProject.Settlement.ExpressToExchange")
    # UE reparses the raw Windows command line. Quote the value after the equals.
    def quote(value):
        key, sep, val = value.partition("=")
        return key+sep+'"'+val+'"' if sep and " " in val else value
    cmd = '"'+str(args.package.resolve())+'" '+" ".join(quote(s) for s in switches+["-ExecCmds="+",".join(commands)])
    print(name, flush=True)
    proc=subprocess.run(cmd, timeout=850)
    report=log.read_text(encoding="utf-8-sig", errors="replace")
    if proc.returncode or "Result={Success}" not in report or "Result={Fail" in report:
        raise SystemExit(f"{name} failed. See {log}")
