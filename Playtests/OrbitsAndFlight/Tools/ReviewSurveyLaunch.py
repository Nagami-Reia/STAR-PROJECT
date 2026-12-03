"""Photograph the landed launch in a packaged Development build, through the reference film gate."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import time

from PIL import Image


ROOT = Path(__file__).resolve().parents[1]


def photograph(archive, output, profile, inspection=False):
    import win32event
    import win32process

    os.environ["STAR_PLAYTEST_DESKTOP"] = "MeridianReference" + profile
    sys.path.insert(0, str(ROOT.parent / "Production" / "Playtest"))
    from native_play import DESKTOP_NAME

    binary = archive / "Windows/StarProject/Binaries/Win64/StarProject.exe"
    output.mkdir(parents=True, exist_ok=True)
    scratch = ROOT / "Build/CrewReview/Profiles" / profile
    scratch.mkdir(parents=True, exist_ok=True)
    log = scratch / "portrait.log"
    startup = win32process.STARTUPINFO()
    startup.lpDesktop = DESKTOP_NAME
    args = [
        str(binary), "-windowed", "-ForceRes", "-ResX=1440", "-ResY=800", "-unattended",
        "-nosplash", "-NoScreenMessages", "-NoPause", "-nosound", "-ReviewShip", "-ReferencePortrait",
        "-ModelReviewDir=" + str(output), "-UserDir=" + str(scratch), "-SurveyTestProfile=" + profile,
        "-abslog=" + str(log),
        "-ExecCmds=t.MaxFPS 60,t.IdleWhenNotForeground 0,Automation RunTests StarProject.Art.PlayerRoute",
        "-TestExit=Automation Test Queue Empty",
    ]
    started = time.time()
    if inspection:
        args.append("-CraftInspection")
    process, thread, _, _ = win32process.CreateProcess(
        str(binary), subprocess.list2cmdline(args), None, None, False, 0, None, str(binary.parent), startup
    )
    try:
        if win32event.WaitForSingleObject(process, 160_000) != win32event.WAIT_OBJECT_0:
            win32process.TerminateProcess(process, 2)
            raise RuntimeError(f"Timed out during portrait capture. See {log}")
        if win32process.GetExitCodeProcess(process) != 0 or "Result={Success}" not in log.read_text(errors="replace"):
            raise RuntimeError(f"Native capture failed. See {log}")
    finally:
        thread.Close()
        process.Close()
    path = output / "Meridian-native.png"
    if inspection:
        for shot in ("01-nose","02-tail","03-port","04-entry-side","05-plan","06-belly","07-seat","08-footwell",
                     "09-aisle","10-threshold","11-front-windscreen","12-engine-hardware","13-engine-axial",
                     "14-pressure-cabin","15-specimen-carriers","16-control-column","17-column-on-stops",
                     "18-idle","19-low-thrust","20-full-thrust","21-vacuum-stream","22-cutoff"):
            if (output / (shot+".png")).stat().st_mtime < started-1.:
                raise RuntimeError("Missing fresh inspection view: "+shot)
    if path.stat().st_mtime < started - 1.:
        raise RuntimeError(f"The run did not write a fresh frame to {path}")
    calibration = json.loads((ROOT / "ArtSource/SurveyCraft/ReferenceStations.json").read_text())
    cx, cy = calibration["views"]["quarter"][-2:]
    with Image.open(path) as raw:
        w, h = raw.size
        scale = min(w / 720., h / 400.)
        x, y = round(w / 2 - scale * cx), round(h / 2 - scale * cy)
        result = output / "Meridian-native-quarter.png"
        raw.crop((x, y, x + round(555 * scale), y + round(195 * scale))).save(result)
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", type=Path, default=ROOT / "Build/CrewPlay")
    parser.add_argument("--output", type=Path, default=ROOT / "Build/Evidence/ReferenceQuarter")
    parser.add_argument("--profile", default="MeridianFieldPhoto")
    parser.add_argument("--inspection",action="store_true")
    args = parser.parse_args()
    print(photograph(args.archive.resolve(), args.output.resolve(), args.profile,args.inspection))
