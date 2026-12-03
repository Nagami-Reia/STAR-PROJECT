"""Record a continuous native viewport test on the apron, with walking, a jump and both camera views."""
import argparse
import os
from pathlib import Path
import sys
import time

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT.parent/"Production/Playtest"))
from native_play import Game

def record(archive,profile,seconds):
    os.environ.update(STAR_PLAYTEST_ARCHIVE=archive,STAR_PLAYTEST_FRAME_TRACE="1",STAR_PLAYTEST_AUDIO="1")
    game=Game("CrewDevelopment",profile)
    try:
        game.start(diagnostics="survey.Film 1")
        game.press("F7")
        time.sleep(.8)
        game.press("W",seconds*.35)
        game.press("SPACE")
        time.sleep(1.8)
        game.press("F1")
        game.press("W",seconds*.40)
        game.press("F1")
        time.sleep(.8)
        game.press("F8")
        deadline=time.monotonic()+45
        while time.monotonic()<deadline:
            takes=list((game.data/"User/Saved/Films").glob("Take-*/closed.txt"))
            if takes:
                take=max(takes,key=lambda f:f.stat().st_mtime).parent
                if (take/"GameAudio.wav").is_file() and list((take/"Frames").glob("*.jpg")):
                    print(take,flush=True)
                    return take
            time.sleep(.5)
        raise TimeoutError("The native footage or its audio mix did not close")
    finally:
        if game.window():game.quit()

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument("archive");parser.add_argument("profile")
    parser.add_argument("--seconds",type=float,default=8.)
    args=parser.parse_args();record(args.archive,args.profile,args.seconds)
