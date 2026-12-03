"""Toggle F1 through the native packaged controls and verify camera movement in both roles."""
import argparse
import json
import os
from pathlib import Path
import re
import sys
import time

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/"Tools"))
from PlayCrewRoute import CrewRoute, Game

TRACE = re.compile(r"CrewView generation=(\d+) chase=(\d+).*?eye=\(([^)]+)\) direction=\(([^)]+)\)")


def sample(game, label):
    time.sleep(.6)
    state = game.state()
    path = game.data/(game.data/"latest-log.txt").read_text().strip()
    for attempt in range(15):
        trace = [m for m in TRACE.finditer(path.read_text(errors="replace")) if int(m[1]) == state["Generation"]]
        if trace:
            break
        time.sleep(.15)
    if not trace:
        raise ValueError("Missing camera transform for save generation "+str(state["Generation"]))
    match = trace[-1]
    game.capture(label)
    return dict(label=label, generation=state["Generation"], chase=bool(int(match[2])),
                flying=state.get("Flying", False), eye=[float(x) for x in match[3].split(",")],
                direction=[float(x) for x in match[4].split(",")])


def check(game, role, flying):
    a = sample(game, role+"-initial")
    game.press("F1")
    b = sample(game, role+"-toggled")
    game.press("F1")
    c = sample(game, role+"-restored")
    distance = float(np.linalg.norm(np.array(b["eye"])-a["eye"]))
    restore = float(np.linalg.norm(np.array(c["eye"])-a["eye"]))
    measured = dict(role=role, camera_offset_cm=distance, restored_offset_cm=restore, samples=[a,b,c])
    (game.data/(role+"-camera.json")).write_text(json.dumps(measured, indent=2))
    assert all(s["flying"] == flying for s in (a,b,c)), measured
    assert a["chase"] != b["chase"] and a["chase"] == c["chase"], measured
    assert distance > 70 and restore < 10, measured
    print(role, "F1 offset (cm)", round(distance, 2), "return (cm)", round(restore, 2), flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive")
    parser.add_argument("profile")
    args = parser.parse_args()
    os.environ["STAR_PLAYTEST_ARCHIVE"] = args.archive
    os.environ["STAR_PLAYTEST_VIEW_TRACE"] = "1"
    game = Game(ROOT.name, args.profile)
    try:
        game.start()
        check(game, "apron", False)
        CrewRoute(game, True).board()
        check(game, "cockpit", True)
    finally:
        game.quit()
