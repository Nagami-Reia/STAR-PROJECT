"""Replay the pressure hatch from one native journal and film the suit at a fixed bearing."""
import argparse
import json
import os
from pathlib import Path
import shutil
import sys
import time

from journal_lifecycle import Game, ROOT, seed

sys.path.insert(0,str(ROOT/"Tools"))
from PlayCrewRoute import CrewRoute, crew, place


class InsideHatch(Exception):
    """Stop the boarding walk after crossing the actual threshold."""


class BoardingWalk(CrewRoute):
    def take(self,name):
        state=super().take(name)
        if name=="08-inside-the-door" and place(state)=="Cabin":
            target=self.game.data/"HatchJournal"
            target.mkdir()
            for f in self.game.saves():
                shutil.copy2(f,target/f.name)
            raise InsideHatch()
        return state


def record(args):
    os.environ.update(STAR_PLAYTEST_ARCHIVE=args.archive,STAR_PLAYTEST_FRAME_TRACE="1",STAR_PLAYTEST_AUDIO="1",
                      STAR_PLAYTEST_RESOLUTION="960x540",STAR_PLAYTEST_MAXFPS="80")
    game=Game("CrewDevelopment",args.profile)
    seed(game,args.source)
    route=CrewRoute(game,False)
    try:
        flags="survey.Film 1,survey.Inspect 1,survey.InspectMeshes Crew,survey.InspectFollow "+str(args.bearing)
        game.start(diagnostics=flags)
        if args.make_seed:
            try:
                BoardingWalk(game).board()
            except InsideHatch:
                return
            raise RuntimeError("Boarding missed the threshold")
        initial=game.state()
        if place(initial)!="Cabin" or crew(initial).get("Hatch",0.)<.99:
            raise ValueError("The journal must start immediately inside the open pressure hatch")
        if not crew(initial).get("bShoulder",False):game.press("F1")
        game.press("F7");time.sleep(.25);game.press("F6");time.sleep(.55)
        route.walk((93.,91.),True)
        game.press("F")
        sealed=route.wait_for(lambda s:crew(s).get("Hatch",0.)<.001,"Hatch seals")
        time.sleep(.6);game.capture("01-closed-from-inside")
        game.press("F")
        opened=route.wait_for(lambda s:crew(s).get("Hatch",0.)>.999,"Hatch reopens")
        time.sleep(.65);game.capture("02-open-from-inside")
        game.press("F6");game.press("F8")
        stop=time.monotonic()+30
        while time.monotonic()<stop:
            takes=list((game.data/"User/Saved/Films").glob("*/closed.txt"))
            if takes:break
            time.sleep(.15)
        if not takes:raise TimeoutError("Recorder remained open")
        result=dict(take=str(takes[0].parent.relative_to(game.data)),bearing=args.bearing,
                    initial=crew(initial),closed=crew(sealed),reopened=crew(opened))
        (game.data/"hatch.json").write_text(json.dumps(result,indent=2))
    finally:
        if game.window():game.quit()


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("archive");p.add_argument("profile");p.add_argument("--source",type=Path)
    p.add_argument("--bearing",type=float,default=0.);p.add_argument("--make-seed",action="store_true")
    record(p.parse_args())
