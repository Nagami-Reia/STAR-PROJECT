"""Revisit the same recorded player sight lines for the four field investigations."""
import argparse
import json
import os
import shutil
import sys
import time
from pathlib import Path


ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT.parent/"Production/Playtest"))
from native_play import Game, checkpoint


def sources():
    expedition=ROOT.parent/"ReleaseDevelopment/Build/Evidence/FirstUnpackedShipping03"
    quarry=ROOT/"Build/Evidence/NewControlsMeridian01"
    return {
        "Meridian": max(quarry.glob("11-before-sampling-slot*.sav"),key=lambda p:checkpoint(p)["Generation"]),
        "Ferrum": expedition/"Ferrum-east-bench-view.sav",
        "Rime": expedition/"Rime-first-contact-view.sav",
        "Cinder": expedition/"Cinder-flow-overlap-view.sav",
    }


def capture(body,seed,label,match):
    game=Game("CrewDevelopment",label+body)
    saves=game.data/"User/Saved/SaveGames"
    saves.mkdir(parents=True,exist_ok=True)
    if list(saves.glob("*.sav")):raise FileExistsError("Choose a fresh capture label for this run: "+str(saves))
    generation=checkpoint(seed)["Generation"]
    target=-62.
    if match:
        reference=ROOT/"Build/Evidence"/(match+body)/"sightline.json"
        baseline=json.loads(reference.read_text())
        if baseline["generation"]!=generation:raise ValueError("Different checkpoint: "+str(seed))
        target=baseline["ground_pitch"]
    shutil.copyfile(seed,saves/("MeridianJournal"+str(generation%2)+".sav"))
    try:
        game.start()
        state=game.state()
        if state.get("Crew",{}).get("bShoulder",True):
            game.press("F1")
            time.sleep(.4)
        time.sleep(2.8)
        game.capture("01-exposure")
        pitch=state.get("Pitch",0.)
        if pitch>target:game.press("DOWN",min(1.15,(pitch-target)/65.))
        time.sleep(.55)
        pose=game.state()
        if match:
            for _ in range(3):
                difference=target-pose.get("Pitch",0.)
                if abs(difference)<1.45:break
                game.press("UP" if difference>0. else "DOWN",min(.6,abs(difference)/65.))
                time.sleep(.18)
                pose=game.state()
        time.sleep(2.8)
        game.capture("02-bootside")
        (game.data/"sightline.json").write_text(json.dumps(dict(source=str(seed),generation=generation,
            body=body,facing=state["Forward"],eye=state["Pilot"],pitch=pitch,ground_pitch=pose.get("Pitch",0.),
            source_archive=os.environ.get("STAR_PLAYTEST_ARCHIVE","CrewPlay")),indent=2),encoding="utf-8")
        print(body,game.data,generation,flush=True)
    finally:game.quit()


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("label")
    parser.add_argument("sites",nargs="*")
    parser.add_argument("--match",help="Repeat the measured bootside pitch of this capture")
    args=parser.parse_args()
    for body,save in sources().items():
        if not args.sites or body in args.sites:capture(body,save,args.label,args.match)
