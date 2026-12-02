"""Replay and collect a packaged Meridian Station observation run."""
import argparse
import json
import shutil
import subprocess
import time
from pathlib import Path

quality = ["ViewDistance", "AntiAliasing", "Shadow", "GlobalIllumination", "Reflection",
           "PostProcess", "Texture", "Effects", "Foliage", "Shading", "Landscape"]
parser = argparse.ArgumentParser()
parser.add_argument("package", type=Path, help="Windows directory containing StarProject.exe")
parser.add_argument("out", type=Path)
parser.add_argument("--height", type=int, choices=(1080,1440), required=True)
parser.add_argument("--ffmpeg", default="ffmpeg")
parser.add_argument("--watch", action="store_true", help="Replay once at up to 60 fps without collection")
args = parser.parse_args()
out = args.out.resolve()
out.mkdir(exist_ok=True, parents=True)
width = args.height*16//9
cmds = [f"sg.{group}Quality 2" for group in quality]
cmds += ["r.ScreenPercentage 100","r.SecondaryScreenPercentage.GameViewport 100",
         "r.DynamicRes.OperationMode 0","r.AntiAliasingMethod 4","r.VSync 0",
         "t.MaxFPS "+("60" if args.watch else "0"),"Automation RunTests StarProject.Orbit.ObservationRoute"]
package = args.package.resolve()
saved = package/"StarProject/Saved/StationRoute"
command = [str(package/"StarProject.exe"), "-d3d12","-windowed","-ForceRes","-nosound",
           f"-ResX={width}",f"-ResY={args.height}",'-ExecCmds='+','.join(cmds),
           "-TestExit=Automation Test Queue Empty", "-abslog="+str(out/"route.log")]
if not args.watch:
    command.extend(["-unattended","-RenderOffscreen","-StationStudy"])
(out/"command.json").write_text(json.dumps(command,ensure_ascii=False,indent=2),encoding="utf-8")
start=time.time()
subprocess.run(command, check=True)
if args.watch:
    raise SystemExit()
log=(out/"route.log").read_text(encoding="utf-8",errors="replace")
if "Result={Success} Name={ObservationRoute}" not in log or f"X={width} Y={args.height}" not in log:
    raise RuntimeError("Check route log for test success and requested viewport")
film=saved/"film"
if (saved/"frames.csv").stat().st_mtime<start-1 or len(list(film.glob("*.jpg")))!=360:
    raise RuntimeError("Missing fresh route output")
shutil.copy2(saved/"frames.csv",out)
for name,frame in [("silhouette",10),("oblique",72),("rim",108),("strafe",126),("joint",180)]:
    shutil.copy2(film/f"{frame:04d}.jpg",out/(name+".jpg"))
subprocess.run([args.ffmpeg,"-loglevel","error","-y","-framerate","30","-i",str(film/"%04d.jpg"),
                "-c:v","libx264","-preset","fast","-crf","15","-pix_fmt","yuv420p","-movflags","+faststart",str(out/"route.mp4")],check=True)
