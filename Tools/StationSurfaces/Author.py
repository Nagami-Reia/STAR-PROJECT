"""Rebuild finishes without loading the game's rooted class-default materials."""
import argparse
import filecmp
import json
import os
import shutil
import subprocess
from pathlib import Path

p=argparse.ArgumentParser()
p.add_argument("--engine",required=True,type=Path)
p.add_argument("--project",type=Path,default=Path(__file__).resolve().parents[2])
p.add_argument("--work",required=True,type=Path)
p.add_argument("--sample",action="store_true")
a=p.parse_args()
target=a.project.resolve()/"Content/Survey/Port"
work=a.work.resolve()
assets=work/"Content/Survey/Port"
assets.mkdir(parents=True,exist_ok=True)
for source in target.glob("*.uasset"):
    dest=assets/source.name
    if not dest.exists() or not filecmp.cmp(source,dest,shallow=False):shutil.copy2(source,dest)
studio=work/"FinishStudio.uproject"
studio.write_text(json.dumps({"FileVersion":3,"EngineAssociation":"5.8","Plugins":[
    {"Name":"PythonScriptPlugin","Enabled":True},{"Name":"EditorScriptingUtilities","Enabled":True}]}),encoding="utf8")
editor=a.engine/"Engine/Binaries/Win64/UnrealEditor-Cmd.exe"
script=Path(__file__).resolve().parents[1]/"BuildCivicFinishes.py"
log=work/"author.log"
env=dict(os.environ,CIVIC_SAMPLE=str(int(a.sample)))
with (work/"console.txt").open("wb") as console:
    proc=subprocess.run([str(editor),str(studio),"-ExecutePythonScript="+str(script),"-NoSplash","-nosound",
                         "-unattended","-nullrhi","-abslog="+str(log)],env=env,stdout=console,stderr=subprocess.STDOUT)
report=log.read_text(encoding="utf8",errors="replace")
if proc.returncode or "CIVIC_FINISHES_READY" not in report or "LogPython: Error:" in report:
    raise SystemExit(f"Authoring failed; see {log}")
saved=[]
for source in assets.glob("*.uasset"):
    dest=target/source.name
    if not dest.exists() or not filecmp.cmp(source,dest,shallow=False):
        assert source.name.startswith(("M_","T_Civic")),source
        shutil.copy2(source,dest)
        saved.append(dest.name)
print("Updated:",saved,flush=True)
