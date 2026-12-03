"""Use a common saved transfer to record two additional camera angles on each package."""
from pathlib import Path
import argparse, json, os, sys, time
root=Path.cwd()
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("archive")
parser.add_argument("prefix")
parser.add_argument("view",choices=["Cockpit","Chase","Right"])
parser.add_argument("stage",choices=["departure","inbound-140"])
parser.add_argument("--checkpoints",type=Path,default=root/"Build/Evidence/Air26Journey/checkpoints")
args=parser.parse_args()
archive,view,stage=args.archive,args.view,args.stage
departure=stage=="departure"
label=args.prefix+("Depart" if departure else "Inbound")+view
if (root/"Build/Evidence"/label).exists():
    raise FileExistsError(label)
os.environ.update(STAR_PLAYTEST_ARCHIVE="Overnight/"+archive,STAR_PLAYTEST_RESOLUTION="800x450",
                  STAR_PLAYTEST_MAXFPS="60",STAR_PLAYTEST_FRAME_TRACE="1",
                  STAR_PLAYTEST_AUDIO="0",STAR_PLAYTEST_DESKTOP=label)
sys.path.insert(0,str(root/"Tools/Overnight"))
from fly_meridian_ferrum import Game,seed,body,drive
game=Game("CrewDevelopment",label)
source=args.checkpoints/stage
receipt=dict(source=stage,files=seed(game,source),view=view,archive=archive)
try:
    game.start(diagnostics="survey.Film 1")
    state=game.state()
    print(body(state),drive(state),flush=True)
    assert drive(state)==("Local" if departure else "Cruise")
    if departure:
        for _ in range(5):
            system=state["SystemFlight"]
            if system.get("bCoursePlotted") and system.get("Course","Ferrum").endswith("Ferrum"):break
            game.press("Y")
            state=game.state()
        else:raise ValueError("Ferrum course was unavailable")
    if view=="Chase":
        game.press("F1")
    if view=="Right":
        game.key("C",True)
        game.press("RIGHT",.46)
    time.sleep(.36)
    game.press("F7")
    time.sleep(.28)
    if departure:
        game.press("J")
        time.sleep(3.4)
        state=game.state()
        assert drive(state)=="Cruise"
    else:
        limit=time.monotonic()+65
        while time.monotonic()<limit:
            time.sleep(2.)
            state=game.state()
            if drive(state)=="Local":break
        assert drive(state)=="Local" and body(state)=="Ferrum"
    time.sleep(.65)
    game.press("F8")
    if view=="Right":game.key("C",False)
    time.sleep(.6)
    receipt["end"]=[body(state),drive(state)]
    (game.data/"approach.json").write_text(json.dumps(receipt,indent=2))
finally:
    if game.window():game.quit()
