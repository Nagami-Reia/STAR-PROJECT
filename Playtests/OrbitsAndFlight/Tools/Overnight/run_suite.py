"""Run packaged client automation on a private desktop, with a separate user directory and report."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT.parent/"Production/Playtest"))
from native_play import DESKTOP_NAME
import win32api
import win32event
import win32process


def run(archive, evidence, test_filter, resolution):
    evidence.mkdir(parents=True, exist_ok=True)
    exe = (ROOT/"Build"/archive/"Windows/StarProject/Binaries/Win64/StarProject.exe").resolve(strict=True)
    log = evidence/"automation.log"
    report = evidence/"Report"
    if log.exists() or report.exists():
        raise FileExistsError(f"Use a fresh evidence directory: {evidence}")
    width, height = resolution.lower().split("x")
    args = [str(exe), "-unattended", "-nosplash", "-windowed", "-ForceRes", "-NoPause",
            "-NoScreenMessages", "-NoTraceServer", "-Messaging=off", "-ResX="+width, "-ResY="+height,
            "-UserDir="+str(evidence/"User"), "-abslog="+str(log), "-ReportExportPath="+str(report),
            "-ExecCmds=Automation RunTests "+test_filter, "-TestExit=Automation Test Queue Empty"]
    startup = win32process.STARTUPINFO()
    startup.lpDesktop = DESKTOP_NAME
    process, thread, pid, _ = win32process.CreateProcess(str(exe), subprocess.list2cmdline(args), None, None,
                                                       False, 0, None, str(exe.parent), startup)
    (evidence/"launch.json").write_text(json.dumps(dict(pid=pid, args=args), indent=2))
    win32api.CloseHandle(thread)
    try:
        while win32event.WaitForSingleObject(process, 5000) == win32event.WAIT_TIMEOUT:
            pass
        code = win32process.GetExitCodeProcess(process)
    finally:
        win32api.CloseHandle(process)
    index = report/"index.json"
    if not index.is_file():
        raise RuntimeError(f"Client exited {code} without an automation index. See {log}")
    result = json.loads(index.read_text(encoding="utf-8-sig"))
    counts = {k:result.get(k,0) for k in ("succeeded","succeededWithWarnings","failed","notRun","inProcess")}
    print(json.dumps(counts), flush=True)
    for test in result.get("tests", []):
        if test["state"].lower() not in ("success", "succeeded"):
            print(test["state"], test.get("fullTestPath"), flush=True)
    return int(bool(code or counts["failed"] or counts["notRun"] or counts["inProcess"] or
                    not counts["succeeded"]+counts["succeededWithWarnings"]))


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("archive", help="Archive relative to the checkout Build folder")
    ap.add_argument("profile")
    ap.add_argument("--filter", default="StarProject.")
    ap.add_argument("--resolution", default="1280x720")
    args = ap.parse_args()
    evidence = (ROOT/"Build/Evidence"/args.profile).resolve()
    sys.exit(run(args.archive, evidence, args.filter, args.resolution))
