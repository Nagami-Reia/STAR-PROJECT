"""Watch a GMAT station eclipse from a reachably coasting launch outside the docking structure."""
import argparse
import csv
import json
import os
from pathlib import Path
import time

from journal_lifecycle import Game,seed

def run(archive,profile,fixture):
    os.environ.update(STAR_PLAYTEST_ARCHIVE=archive,STAR_PLAYTEST_FRAME_TRACE="1",STAR_PLAYTEST_AUDIO="1")
    game=Game("CrewDevelopment",profile)
    seed(game,fixture)
    captures=[]
    boundaries=[(2260,"star-above-limb"),(2325,"before-ingress"),(2344,"partial-eclipse"),
                (2385,"star-in-umbra"),(3454,"eclipse-maximum"),(4550,"returning-sun"),(4610,"after-egress")]
    recording=False
    try:
        game.start(diagnostics="survey.Film 1,slomo 12")
        start=time.monotonic()
        while boundaries or recording:
            state=game.state();t=state["EpochSeconds"]
            if not recording and not captures and t<2330:
                game.press("F7");recording=True
            if boundaries and t>=boundaries[0][0]:
                target,name=boundaries.pop(0)
                game.capture(name)
                captures.append(dict(label=name,requested_s=target,journal_epoch_s=t))
                print(captures[-1],flush=True)
            if recording and t>=2420:
                game.press("F8");recording=False
            if time.monotonic()-start>640:raise TimeoutError(f"Reached epoch {t}")
            time.sleep(.17 if 2280<t<2390 or 4510<t<4620 else .40)
        take=next((game.data/"User/Saved/Films").glob("Take-*/frames.csv"))
        with take.open(encoding="utf8") as f: frames=list(csv.DictReader(f))
        onset=next(r for r in frames if float(r["epoch_s"])>2330 and float(r["sun_fraction"])<.99)
        dark=next(r for r in frames if float(r["epoch_s"])>2330 and float(r["sun_fraction"])<.001)
        result=dict(captures=captures,first_below_99_percent_s=float(onset["epoch_s"]),
                    first_umbra_s=float(dark["epoch_s"]),dark_lux=float(dark["light_lux"]),
                    brightest_lux=max(float(r["light_lux"]) for r in frames),frames=len(frames))
        print(result,flush=True);(game.data/"eclipse.json").write_text(json.dumps(result,indent=2),encoding="utf8")
    finally:
        if game.window():
            if recording:game.press("F8")
            game.quit()

if __name__=="__main__":
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument("archive");ap.add_argument("profile");ap.add_argument("fixture",type=Path)
    a=ap.parse_args();run(a.archive,a.profile,a.fixture)
