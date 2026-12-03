"""Walk to the launch, fly between two moving worlds and bring the Redbank crew home in one session."""
import argparse
import json
import os
import shutil
import sys
import time
from pathlib import Path

import numpy as np

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT.parent/"Production/Playtest"))
sys.path.insert(0,str(ROOT/"Tools"))
from native_play import Game
from meridian_trip import MeridianTrip
from field_district_trip import FieldTrip
from PlayCrewRoute import CrewRoute
from journal_lifecycle import seed
from fly_air_cover import FlightViews, fly_pass, verify_air


def body(state):
    return state.get("Planet","Meridian").split("::")[-1]


def drive(state):
    return state["SystemFlight"].get("Drive","Local").split("::")[-1]


def read(game,label,record=True):
    state=game.state()
    if record:
        pilot=state["Pilot"]
        up=np.asarray(pilot.get("Direction",[1.,0.,0.]))
        vel=np.asarray(state["SystemFlight"].get("VelocityMS",[0.,0.,0.]))
        log=state.get("PilotLog",{})
        flight=state.get("PortFlight",{})
        item=dict(event=label,wall=time.time(),generation=state["Generation"],body=body(state),drive=drive(state),
                  height_m=round(pilot.get("Height",0.)*.01,2),vertical_ms=round(up@vel,3),
                  fuel_kg=round(log.get("PropellantKg",1450.),2),gear=log.get("GearExtension",1.),
                  landed=state.get("PilotLanded",True),duty=flight.get("Phase","Off"),
                  leg=flight.get("Leg",0),link=flight.get("Link",0.))
        with (game.data/"journey.jsonl").open("a",encoding="utf8") as out:out.write(json.dumps(item)+"\n")
        print(json.dumps(item),flush=True)
    return state


def save_stage(game,stage):
    target=game.data/"checkpoints"/stage
    target.mkdir(parents=True,exist_ok=True)
    for file in game.saves():shutil.copy2(file,target/file.name)


def fly(args):
    os.environ.update(STAR_PLAYTEST_ARCHIVE=args.archive,STAR_PLAYTEST_AUDIO="1",STAR_PLAYTEST_FRAME_TRACE="1")
    game=Game("CrewDevelopment",args.profile)
    seed(game,args.source)
    started=time.monotonic()
    held=set()
    def keys(*wanted):
        current=set(wanted)
        for key in held-current:game.key(key,False)
        for key in current-held:game.key(key,True)
        held.clear();held.update(current)
    try:
        game.start(diagnostics="survey.Film 1")
        if args.film:game.press("F7")
        s=read(game,"first view")
        if body(s)=="Meridian" and drive(s)=="Local":
            if not s.get("Flying"):
                if args.walk:
                    route=MeridianTrip(game,True)
                    visitor=FieldTrip(game,"Meridian")
                    game.press("F1")
                    route.walk_or_fly(.5,-11.7,1.22)
                    route.walk_or_fly(18.5,-11.7,1.22)
                    visitor.face(-16.,-3.)
                    time.sleep(2.);game.capture("00-Meridian-courier-court")
                    if args.arcade:
                        visitor.face(0.,0.)
                        route.walk_or_fly(18.5,-7.2,1.2)
                        route.walk_or_fly(45.1,-7.2,1.2)
                        visitor.face(-90.,3.);time.sleep(1.);game.capture("00a-airport-arcade")
                        visitor.face(-90.,0.)
                        route.walk_or_fly(45.1,-16.6,1.15)
                        visitor.face(4.,4.);time.sleep(1.);game.capture("00b-inside-the-freight-arcade")
                        visitor.face(90.,0.)
                        route.walk_or_fly(45.1,-7.2,1.2)
                        visitor.face(0.,0.)
                        route.walk_or_fly(58.6,-7.2,1.2)
                        visitor.face(-47.,2.);time.sleep(.75);game.capture("00c-post-and-parcel")
                        visitor.face(180.,0.)
                        route.walk_or_fly(18.5,-7.2,1.2)
                        route.walk_or_fly(18.5,-11.7,1.2)
                    game.press("F1");visitor.face(180.,0.,tolerance=1.2)
                    route.walk_or_fly(.5,-11.7,1.22)
                    visitor.face(90.,0.,tolerance=1.2)
                    route.walk_or_fly(1.85,-5.25,1.22)
                CrewRoute(game,False).board()
            read(game,"pilot seated");save_stage(game,"seated")
            game.capture("01-Meridian-cockpit")
            if args.walk_only:
                if args.film:game.press("F8");time.sleep(1.)
                return
            keys("SPACE")
            end=time.monotonic()+205
            while time.monotonic()<end:
                s=read(game,"climbing")
                if s["Pilot"].get("Height",0.)*.01>1025.:break
                if s.get("PilotLog",{}).get("bPropulsionDisabled"):raise RuntimeError("Hull damaged on departure")
                time.sleep(3.)
            else:raise RuntimeError("Insufficient clearance for an interplanetary departure")
            keys()
            if not s["SystemFlight"].get("bCoursePlotted") or not s["SystemFlight"].get("Course","Ferrum").endswith("Ferrum"):
                for _ in range(4):
                    game.press("Y");s=read(game,"course wheel")
                    if s["SystemFlight"].get("Course","Ferrum").endswith("Ferrum"):break
            game.press("J");time.sleep(.6)
            s=read(game,"departure acknowledged")
            if drive(s)!="Cruise":raise RuntimeError("Drive did not engage")
        if drive(s)=="Cruise":
            start=time.monotonic()
            map_shown=False;chase=False
            while time.monotonic()-start<255.:
                s=read(game,"transfer")
                if drive(s)=="Local" and body(s)=="Ferrum":break
                if drive(s)!="Cruise":raise RuntimeError("Cruise interrupted")
                t=time.monotonic()-start
                if not map_shown and t>12.:
                    game.press("O");time.sleep(5.);game.capture("02-moving-system-map");game.press("O");map_shown=True
                if not chase and t>40.:
                    game.press("F1");game.capture("03-exterior-cruise");chase=True
                if t>95. and chase:
                    game.press("C+RIGHT",2.);game.press("F1");chase=False;map_shown=True
                    # Keep the latter half of the crossing in the same cockpit view.
                    while time.monotonic()-start<235 and drive(s)=="Cruise":
                        time.sleep(5.);s=read(game,"inbound")
                    if drive(s)=="Local" and body(s)=="Ferrum":break
                time.sleep(3.)
            else:raise RuntimeError("No Ferrum arrival within the published drive envelope")
        if body(s)!="Ferrum":raise RuntimeError("Arrived on another body")
        if s.get("Flying") and not s.get("PilotLanded",True):
            game.capture("04-Ferrum-approach")
            save_stage(game,"arrival")
            if not s.get("PilotLog",{}).get("bGearDown",True):game.press("G")
            keys("ALT","CTRL")
            end=time.monotonic()+310;contacts=0;outside=False;returned=False
            while time.monotonic()<end:
                s=read(game,"gear-down descent")
                height=s["Pilot"].get("Height",0.)*.01
                if args.film and height<485. and not outside:
                    game.press("F1");outside=True
                    time.sleep(.55);game.capture("04a-Ferrum-exterior")
                if args.film and height<165. and outside and not returned:
                    game.press("F1");returned=True
                    time.sleep(.4);game.capture("04b-Ferrum-final")
                v=np.asarray(s["SystemFlight"].get("VelocityMS",[0.,0.,0.]))
                contacts=contacts+1 if s.get("PilotLanded",True) and np.linalg.norm(v)<.65 else 0
                if contacts>=2:break
                if s.get("PilotLog",{}).get("bPropulsionDisabled"):raise RuntimeError("Touchdown damaged the launch")
                time.sleep(1. if s["Pilot"].get("Height",0.)<1800. else 3.)
            else:raise RuntimeError("No stable gear contact at Redbank")
            keys()
        s=read(game,"landed at Redbank");save_stage(game,"redbank");game.capture("05-Ferrum-landed")
        if args.landing_only:
            if args.film:game.press("F8");time.sleep(2.)
            return
        game.press("F2");time.sleep(.7);s=read(game,"Redbank flight desk")
        if not s.get("PortFlight",{}).get("Phase","Off").endswith("Dispatch"):raise RuntimeError("Duty board stayed closed")
        game.press("3" if args.air_cover else "1");game.press("ENTER")
        if not args.air_cover:keys("E")
        start=time.monotonic();seen=set();views=FlightViews() if args.air_cover and args.film else None
        while time.monotonic()-start<160:
            s=read(game,"air cover" if args.air_cover else "evacuation")
            f=s.get("PortFlight",{});phase=f.get("Phase","Off").split("::")[-1]
            if phase=="Safe":break
            if phase!="Flying":raise RuntimeError("Evacuation ended in "+phase)
            leg=f.get("Leg",0)
            if views:views.update(game,f)
            if args.air_cover:fly_pass(game,f)
            if leg not in seen:
                game.capture("06-Redbank-block-"+str(leg+1));seen.add(leg)
                if not args.air_cover and leg==1:game.press("Z")
            time.sleep(.48 if args.air_cover else 1.25)
        else:raise RuntimeError("Evacuation never reached debrief")
        keys();game.capture("07-airspace-secure" if args.air_cover else "07-evacuation-complete")
        if args.air_cover:
            verify_air(f)
        elif f.get("Pulses",0)!=0 or not f.get("Completed",0)&2:raise RuntimeError("Missing peaceful evacuation outcome")
        time.sleep(3.);game.press("ENTER");time.sleep(1.);read(game,"back aboard the survey launch")
        if args.film:game.press("F8");time.sleep(2.)
        result=dict(archive=args.archive,elapsed_wall_s=time.monotonic()-started,body=body(s),contract=f.get("Contract"),completed=f.get("Completed",0),
                    duty_seconds=f.get("Seconds",0.),pulses=f.get("Pulses",0),legs=sorted(seen))
        if args.air_cover:result.update(contract="Air Cover",crew_reported_home=6,**verify_air(f))
        else:result["survivors"]=6
        (game.data/"result.json").write_text(json.dumps(result,indent=2))
        print(json.dumps(result),flush=True)
    finally:
        if game.window():
            keys()
            game.quit()


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("archive");p.add_argument("profile")
    p.add_argument("--source",type=Path);p.add_argument("--walk",action="store_true")
    p.add_argument("--walk-only",action="store_true");p.add_argument("--landing-only",action="store_true");p.add_argument("--film",action="store_true")
    p.add_argument("--arcade",action="store_true");p.add_argument("--air-cover",action="store_true")
    fly(p.parse_args())
