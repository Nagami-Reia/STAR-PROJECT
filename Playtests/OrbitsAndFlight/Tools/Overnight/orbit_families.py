"""Drive the packaged inspection camera by Windows input and film named assets in their installed locations."""
import argparse
import json
import os
from pathlib import Path
import sys
import time

ROOT=Path(__file__).resolve().parents[2]
EV=ROOT/"Build/Evidence"
sys.path.insert(0,str(ROOT.parent/"Production/Playtest"))
from native_play import Game
from journal_lifecycle import seed

SITES={
    "apron":(None,"Tern_Hull+Tern_Cockpit+Tern_GearNose+Tern_BayPort+SurveyShipExterior+WaitingShelter+CourierBarrow"),
    "meridian":("OvernightBaselineMeridianB/User/Saved/SaveGames","WaitingShelter+ThreeLamps+ServiceCut+MeridianAvenueBay+ExchangeOpticalBench+MeridianFinTower+MeridianRotunda"),
    "redbank":("FerrumReturnShipping03/Ferrum-before-decision-slot0.sav","DistrictBoard+PumpChangeout+MusterLamps+OreSkip+RedbankCompressor+RedbankHeadframe+Ferrum_FirstSampleFace"),
    "coldstep":("RimeReturnShipping03/Rime-before-decision-slot0.sav","DistrictBoard+SplintedSledge+JacketSplice+CoreCradle+ColdstepReservoir+ColdstepColdTrap+Rime_FirstSampleFace"),
    "ashgate":("CinderReturnShipping03/Cinder-before-decision-slot0.sav","DistrictBoard+CrucibleCradle+ScreenCart+CooledSpill+AshgateScrubber+AshgateStack+Cinder_FirstSampleFace"),
    "station":("OvernightTransitStation/User/Saved/SaveGames","StationBerth+StationLockGallery+ArchiveReturnRack+ArchivePressureNode+InnerHatch+OuterHatch"),
    "traffic":(None,"Tern_Hull+Wisp_Hull+Bale_Hull")}

def run(args):
    source,names=SITES[args.site]
    names=args.meshes or names
    if args.follow is not None:names="Crew"
    os.environ.update(STAR_PLAYTEST_ARCHIVE=args.archive,STAR_PLAYTEST_RESOLUTION=args.resolution,
        STAR_PLAYTEST_MAXFPS="60",STAR_PLAYTEST_FRAME_TRACE="1",STAR_PLAYTEST_AUDIO="1")
    game=Game("CrewDevelopment",args.profile)
    seed(game,args.source or (EV/source if source else None))
    flags=["survey.Film 1","survey.Inspect 1","survey.InspectMeshes "+names,"survey.InspectPeriod "+str(args.period)]
    if args.follow is not None:flags+=["survey.InspectFollow "+str(args.follow)]
    try:
        game.start(diagnostics=",".join(flags))
        if args.site=="traffic":
            game.press("F2");game.press("2")
            for _ in range(3):game.press("T")
            game.press("ENTER");time.sleep(1.)
        if args.follow is not None:game.press("F1")
        game.press("F7");time.sleep(.3);game.press("F6")
        start=time.monotonic();root=game.data/"User/Saved/Inspection"
        while time.monotonic()-start<8. and not list(root.glob("*/inventory.csv")):time.sleep(.15)
        options=list(root.glob("*/inventory.csv"))
        if not options:raise RuntimeError("The packaged camera did not open an inspection")
        session=max(options,key=lambda p:p.stat().st_mtime).parent
        observed=[line.split(",")[0] for line in (session/"inventory.csv").read_text(encoding="utf-8-sig").splitlines()[1:]]
        if not observed:raise RuntimeError("No requested meshes in this live scene")
        if args.follow is None:
            deadline=time.monotonic()+len(observed)*args.period*9.*1.9+35.
            while time.monotonic()<deadline and not (session/"complete.txt").is_file():time.sleep(.25)
            if not (session/"complete.txt").exists():raise TimeoutError(session)
        else:
            time.sleep(.65);game.press("W",2.9);game.press("SPACE");time.sleep(1.85)
            game.press("SHIFT+W",2.25);time.sleep(.55);game.press("F6")
        game.press("F8")
        deadline=time.monotonic()+60.
        while time.monotonic()<deadline:
            closed=list((game.data/"User/Saved/Films").glob("*/closed.txt"))
            if closed:break
            time.sleep(.2)
        else:raise TimeoutError("The native film did not close")
        result={"package":args.archive,"site":args.site,"requested":names.split("+"),"identified":observed,
            "not_in_active_scene":[name for name in names.split("+") if name not in observed and name!="All"],
            "take":str(max(closed,key=lambda p:p.stat().st_mtime).parent.relative_to(game.data)),
            "inspection":str(session.relative_to(game.data)),"fixed_bearing_deg":args.follow}
        (game.data/"inspection.json").write_text(json.dumps(result,indent=2));print(json.dumps(result),flush=True)
    finally:
        if game.window():game.quit()

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("archive");p.add_argument("profile");p.add_argument("site",choices=SITES)
    p.add_argument("--meshes");p.add_argument("--source",type=Path);p.add_argument("--period",type=float,default=3.)
    p.add_argument("--follow",type=float);p.add_argument("--resolution",default="960x540")
    run(p.parse_args())
