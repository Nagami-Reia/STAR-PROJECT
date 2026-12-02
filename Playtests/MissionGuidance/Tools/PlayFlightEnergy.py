"""Fly the Windows release from an isolated copy of a previously flown pilot checkpoint."""
import argparse
import json
import math
import os
from pathlib import Path
import re
import shutil
import sys
import time
from contextlib import contextmanager

import numpy as np
import win32con
import win32gui

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/"Production/Playtest"))
os.environ.setdefault("STAR_PLAYTEST_DESKTOP","StarFlightEnergy"+str(os.getpid()))
from native_play import Game, checkpoint
from RecordCrewMovement import NativeTake


@contextmanager
def held(game,key):
    game.key(key,True)
    try:
        yield
    finally:
        game.key(key,False)


class Flight:
    def __init__(self,game):
        self.game=game
        self.start=time.monotonic()
        self.trace=game.data/"flight-telemetry.jsonl"

    def sample(self,stage):
        state=self.game.state()
        if not state.get("Flying"):
            raise AssertionError("The normal flight controls are not active")
        vessel=state["Vessel"]
        up=np.array(vessel["Direction"])
        log=state.get("PilotLog",{})
        heading=np.array(state["ShipForward"])
        velocity=np.array(state["SystemFlight"].get("VelocityMS",(0.,0.,0.)))
        item=dict(stage=stage,generation=state.get("Generation"),time_s=round(time.monotonic()-self.start,3),
            terrain_height_m=vessel["Height"]*.01,velocity_ms=velocity.tolist(),
            speed_ms=float(np.linalg.norm(velocity)),vertical_ms=float(velocity@up),
            pitch_deg=math.degrees(math.asin(np.clip(heading@up,-1.,1.))),
            forward=heading.tolist(),hull_up=log.get("HullUp",up.tolist()),throttle=log.get("Throttle",0.),
            boost=log.get("bBoost",False),gear=log.get("GearExtension",1.),
            gear_down=log.get("bGearDown",True),chase=log.get("bChase",False),
            drive=state["SystemFlight"].get("Drive","Local").split("::")[-1])
        with self.trace.open("a",encoding="utf-8") as f:
            f.write(json.dumps(item)+"\n")
        return item

    def until(self,stage,condition,timeout):
        deadline=time.monotonic()+timeout
        while True:
            reading=self.sample(stage)
            if condition(reading):
                return reading
            if time.monotonic()>=deadline:
                raise TimeoutError(f"{stage} did not reach its target: {reading}")
            time.sleep(.12)

    def capture(self,stage):
        state=self.sample(stage)
        self.game.capture(stage)
        return state


def body_matrix(state):
    f=np.array(state["forward"])
    u=np.array(state["hull_up"])
    return np.column_stack((f,np.cross(u,f),u))


def roll_step(before,after):
    rotation=body_matrix(before).T@body_matrix(after)
    angle=math.acos(np.clip((np.trace(rotation)-1.)*.5,-1.,1.))
    if angle<1.e-5:
        return 0.
    return -math.degrees((rotation[2,1]-rotation[1,2])*angle/(2.*math.sin(angle)))


def camera_trace(game,views):
    logs=sorted(game.data.glob("game-*.log"),key=lambda p:p.stat().st_mtime,reverse=True)
    if not logs:
        return {}
    pattern=r"CrewView generation=(\d+) chase=(\d+) looking=(\d+) yaw=([-\d.]+) pitch=([-\d.]+) eye=\(([^)]+)\)"
    records={int(m.group(1)):dict(chase=int(m.group(2)),looking=int(m.group(3)),yaw_deg=float(m.group(4)),
        pitch_deg=float(m.group(5)),eye_cm=list(map(float,m.group(6).split(","))))
        for m in re.finditer(pattern,logs[0].read_text(encoding="utf-8",errors="ignore"))}
    return {state["stage"]:records[state["generation"]] for state in views if state["generation"] in records}


def power(flight):
    g=flight.game
    views=[]
    orbit_samples=[]
    with held(g,"ALT"):
        time.sleep(1.)
        if flight.sample("legacy pilot checkpoint")["chase"]:
            g.press("F1")
        assert not flight.capture("01-cockpit")["chase"]
        g.press("F1")
        views.append(flight.capture("02-aft-camera"))
        assert views[-1]["chase"]
        with held(g,"C"):
            w,h=g.view().size
            for offset in range(0,min(260,w//3),8):
                x=w//2+offset
                win32gui.PostMessage(g.hwnd,win32con.WM_MOUSEMOVE,0,(h//2<<16)|x)
                time.sleep(.025)
            views.append(flight.capture("03-mouse-look"))
            with held(g,"RIGHT"):
                # Precision look turns at 15 degrees per second. Sample the signed
                # angle across both sides of its +/-180 degree display boundary.
                started=time.monotonic()
                milestones=iter(((6.,"04a-quarter-turn"),(12.,"04b-half-turn"),(18.,"04c-three-quarter-turn"),(24.,"04d-full-turn")))
                mark=next(milestones,None)
                while time.monotonic()-started<30.:
                    time.sleep(.7)
                    state=flight.sample(f"orbit-{len(orbit_samples)+1:02d}")
                    orbit_samples.append(state)
                    if mark and time.monotonic()-started>=mark[0]:
                        g.capture(mark[1])
                        mark=next(milestones,None)
                views.append(flight.capture("04-orbit"))
        time.sleep(.65)
        views.append(flight.capture("05-aft-return"))
    g.press("SPACE",3.6)
    if not flight.sample("after lift")["gear_down"]:
        g.press("G")
    deployed=flight.until("gear extending",lambda s:s["gear"]>.995,5.)
    g.capture("06-gear-down")
    g.press("G")
    folded=flight.until("gear retracting",lambda s:s["gear"]<.005,5.)
    g.capture("07-gear-up")
    g.press("S",.25)
    with NativeTake(g,"powered-flight.mp4") as take:
        take.capturing.set()
        with held(g,"SHIFT"):
            ignition=flight.until("boost engaged",lambda s:s["boost"],5.)
        supersonic=flight.until("continuous main burn",lambda s:s["speed_ms"]>=355.,36.)
        g.capture("08-powered-exhaust")
        rotation=0.
        before=supersonic
        with held(g,"D"):
            deadline=time.monotonic()+14.
            inverted=False
            while rotation<367.:
                now=flight.sample("continuous right roll")
                rotation+=roll_step(before,now)
                if not inverted and rotation>=145.:
                    g.capture("09-rolling-inverted")
                    inverted=True
                before=now
                if time.monotonic()>deadline:
                    raise AssertionError(f"Roll stopped at {rotation:.1f} degrees")
        g.capture("10-full-roll")
        before_cut=flight.sample("before throttle down")
        with held(g,"CTRL"):
            cut=flight.until("boost cut",lambda s:not s["boost"],3.)
            idle=flight.until("throttle idle",lambda s:s["throttle"]<=.002,4.)
            time.sleep(2.2)
            braking=flight.capture("11-braking")
        assert cut["throttle"]<1. and braking["speed_ms"]<before_cut["speed_ms"]
    camera=camera_trace(g,views+orbit_samples)
    orbit_degrees=None
    if os.environ.get("STAR_PLAYTEST_VIEW_TRACE")=="1":
        samples=[camera[x["stage"]] for x in [views[1],*orbit_samples,views[2]]]
        yaw=np.array([s["yaw_deg"] for s in samples]); steps=np.diff(np.rad2deg(np.unwrap(np.deg2rad(yaw))))
        orbit_degrees=float(steps.sum())
        if not np.all(steps>=-.1) or orbit_degrees<=360. or not all(s["looking"] for s in samples):
            raise AssertionError(f"Exterior orbit did not continuously cross one full turn: {yaw.tolist()}")
        if abs(camera["05-aft-return"]["yaw_deg"])>1. or abs(camera["02-aft-camera"]["eye_cm"][1])>2.:
            raise AssertionError("The exterior camera did not center behind the fuselage")
        (g.data/"camera-orbit.json").write_text(json.dumps(camera,indent=2),encoding="utf-8")
    return dict(gear_down=deployed["gear"],gear_up=folded["gear"],camera={s["stage"]:camera[s["stage"]] for s in views if s["stage"] in camera},
        orbit_degrees=orbit_degrees,boost_throttle=ignition["throttle"],
        powered_speed_ms=supersonic["speed_ms"],roll_degrees=rotation,
        brake_entry_speed_ms=before_cut["speed_ms"],idle_speed_ms=idle["speed_ms"],braked_speed_ms=braking["speed_ms"])


def coast(flight):
    g=flight.game
    initial=flight.sample("legacy pilot checkpoint")
    if not initial["chase"]:
        g.press("F1")
    g.press("SPACE",3.15)
    g.press("S",1.51)
    time.sleep(.45)
    rise_start=flight.capture("01-coasting-nose-up")
    time.sleep(3.)
    rise_end=flight.capture("02-climb-loses-speed")
    if not (rise_start["pitch_deg"]>66. and rise_start["vertical_ms"]>rise_end["vertical_ms"]>1.
            and rise_end["speed_ms"]<rise_start["speed_ms"] and rise_end["terrain_height_m"]>rise_start["terrain_height_m"]):
        raise AssertionError(f"Unpowered climb did not trade speed for height: {rise_start}, {rise_end}")
    flight.until("coasting toward apex",lambda s:s["vertical_ms"]<3.,65.)
    g.press("W",3.01)
    time.sleep(.55)
    dive_start=flight.capture("03-coasting-nose-down")
    time.sleep(3.7)
    dive_end=flight.capture("04-dive-gains-speed")
    if not (dive_start["pitch_deg"]< -60. and dive_end["vertical_ms"]<dive_start["vertical_ms"]<0.
            and dive_end["speed_ms"]>dive_start["speed_ms"] and dive_end["terrain_height_m"]<dive_start["terrain_height_m"]):
        raise AssertionError(f"Unpowered dive did not gain speed: {dive_start}, {dive_end}")
    assert all(x["throttle"]==0. for x in (rise_start,rise_end,dive_start,dive_end))
    return dict(climb_start=rise_start,climb_end=rise_end,dive_start=dive_start,dive_end=dive_end)


def exhaust(flight):
    g=flight.game
    if not flight.sample("legacy pilot checkpoint")["chase"]:
        g.press("F1")
    g.press("SPACE",3.)
    g.press("S",.36)
    g.press("SHIFT",1.8)
    # Above 450 m/s the normal chase lens and boom have both reached their
    # cruising values, allowing a matched view through the full throttle cut.
    flight.until("accelerating under main thrust",lambda s:s["speed_ms"]>=780.,135.)
    hot=flight.capture("01-powered-aft")
    with held(g,"CTRL"):
        flight.until("throttle cut",lambda s:s["throttle"]<.001,5.)
    time.sleep(1.3)
    cold=flight.capture("02-coasting-aft")
    assert hot["boost"] and not cold["boost"] and cold["throttle"]==0.
    assert min(hot["speed_ms"],cold["speed_ms"])>450.
    cameras=camera_trace(g,[hot,cold])
    if os.environ.get("STAR_PLAYTEST_VIEW_TRACE")=="1":
        a,b=cameras[hot["stage"]],cameras[cold["stage"]]
        assert np.linalg.norm(np.array(a["eye_cm"])-b["eye_cm"])<2. and abs(a["yaw_deg"]-b["yaw_deg"])<.1
    return dict(power=hot,coast=cold,camera=cameras)


def ascent(flight):
    g=flight.game
    g.press("SPACE",2.8)
    g.press("S",1.5)
    g.press("SHIFT",2.)
    ignition=flight.capture("01-manual-ascent")
    assert ignition["pitch_deg"]>62. and ignition["boost"]
    crossed=False
    deadline=time.monotonic()+390.
    previous=ignition
    while time.monotonic()<deadline:
        time.sleep(1.)
        state=flight.sample("outbound main burn")
        if not crossed and state["terrain_height_m"]>=100000.:
            g.capture("02-one-hundred-kilometres")
            crossed=True
        if state["drive"]=="Coast":
            break
        previous=state
    else:
        raise TimeoutError("Continuous main thrust did not reach the orbital frame")
    g.capture("03-inertial-handoff")
    assert crossed and previous["drive"]=="Local" and state["boost"] and state["throttle"]==1.
    assert state["speed_ms"]>=previous["speed_ms"]*.99 and np.dot(state["forward"],previous["forward"])>.995
    g.press("CTRL",1.75)
    cut=flight.capture("04-orbital-coast")
    assert cut["drive"]=="Coast" and cut["throttle"]==0. and not cut["boost"]
    g.quit()
    g.start()
    restored=flight.capture("05-reloaded-orbital-coast")
    assert restored["drive"]=="Coast" and abs(restored["speed_ms"]-cut["speed_ms"])<35.
    assert np.dot(restored["forward"],cut["forward"])>.99
    return dict(last_local=previous,first_inertial=state,coast=cut,reloaded=restored)


def run(source,checkout,profile,name,route):
    g=Game(checkout,profile+"-"+name)
    targets=g.data/"User/Saved/SaveGames"
    targets.mkdir(parents=True,exist_ok=True)
    files=sorted(source.glob("MeridianJournal*.sav"),key=lambda p:p.stat().st_mtime,reverse=True)
    if not files or not checkpoint(files[0]).get("Flying"):
        raise ValueError("Supply a pilot checkpoint from a previous game session")
    for f in files:
        shutil.copy2(f,targets/f.name)
    try:
        g.start()
        result=route(Flight(g))
        (g.data/"flight-result.json").write_text(json.dumps(result,indent=2),encoding="utf-8")
        print(name,json.dumps(result),flush=True)
    finally:
        g.quit()


if __name__=="__main__":
    args=argparse.ArgumentParser(description=__doc__)
    args.add_argument("--source",type=Path,required=True)
    args.add_argument("--checkout",default="CrewDevelopment")
    args.add_argument("--profile",default="FlightControls"+str(time.time_ns()))
    args.add_argument("--scenario",choices=("power","coast","ascent","exhaust","all"),default="all")
    opt=args.parse_args()
    os.environ["STAR_PLAYTEST_CLEAN_PROFILE"]="1"
    for name,scenario in (("power",power),("coast",coast),("ascent",ascent),("exhaust",exhaust)):
        if opt.scenario in (name,"all"):
            run(opt.source,opt.checkout,opt.profile,name,scenario)
