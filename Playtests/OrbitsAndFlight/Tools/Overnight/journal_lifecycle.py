"""Exercise clean start, genuine save migration, or an accelerated hour in the Windows client."""
import argparse
import hashlib
import json
import os
import shutil
import struct
import sys
import time
from pathlib import Path

import numpy as np
from scipy.integrate import solve_ivp
from scipy.interpolate import CubicHermiteSpline
from scipy.spatial.transform import Rotation

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT.parent/"Production/Playtest"))
from native_play import Game, checkpoint


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def seed(game, source):
    if game.saves():
        raise FileExistsError(f"Use a new lifecycle profile: {game.data}")
    if source is None:
        return []
    files = list(source.glob("*.sav")) if source.is_dir() else [source]
    pairs = []
    for index, f in enumerate(sorted(files)):
        slot = int(f.stem[-1]) if f.stem[-1].isdigit() else index
        if slot not in (0,1):
            raise ValueError(f"Unrecognized slot {f}")
        target = game.slot_path(slot)
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(f, target)
        pairs.append(dict(source=str(f), sha256=digest(f), slot=slot))
    if not pairs:
        raise FileNotFoundError(source)
    return pairs


def ephemeris():
    data = (ROOT/"Content/SurveyData/PlanetTracks.bin").read_bytes()
    magic, version, count, step = struct.unpack_from("<8sIId", data)
    if (magic,version)!=(b"STARORB1",1):
        raise ValueError("Unexpected ephemeris format")
    star, _, _ = struct.unpack_from("<3d",data,24)
    meta = np.frombuffer(data,dtype="<f8",count=36,offset=48).reshape(4,9)
    rows = np.frombuffer(data,dtype="<f8",offset=48+36*8).reshape(count,4,6)
    return star, meta, CubicHermiteSpline(np.arange(count)*step,rows[:,:,:3],rows[:,:,3:])


def coast_reference(start, end):
    star, meta, planets = ephemeris()
    mu, radius, _, period, *_, = meta[0]
    pole = meta[0,4:7]
    j2 = .3*(2*np.pi/period)**2*radius**3/mu
    a = start["SystemFlight"]
    t0,t1 = start["EpochSeconds"],end["EpochSeconds"]
    c0,cv0 = planets(t0)[0],planets(t0,1)[0]
    y0 = np.r_[np.array(a["InertialM"])-c0,np.array(a["InertialMS"])-cv0]

    def rhs(t, y):
        centres = planets(t)
        r, v = y[:3], y[3:]
        length = np.linalg.norm(r)
        gravity = -mu*r/length**3
        z = r@pole
        gravity += 1.5*j2*mu*radius**2/length**5*(r*(5*z*z/length**2-1)-2*z*pole)
        for mass, relative in [(star,-centres[0]),*zip(meta[1:,0],centres[1:]-centres[0])]:
            delta = relative-r
            gravity += mass*(delta/np.linalg.norm(delta)**3-relative/np.linalg.norm(relative)**3)
        return np.r_[v,gravity]

    sol = solve_ivp(rhs,(t0,t1),y0,rtol=3.e-12,atol=1.e-8,method="DOP853",max_step=25.)
    if not sol.success:
        raise RuntimeError(sol.message)
    truth = sol.y[:,-1]
    f = end["SystemFlight"]
    return dict(position_error_m=float(np.linalg.norm(f["InertialM"]-planets(t1)[0]-truth[:3])),
                velocity_error_ms=float(np.linalg.norm(f["InertialMS"]-planets(t1,1)[0]-truth[3:])),
                radius_m=float(np.linalg.norm(f["InertialM"]-planets(t1)[0])))


def ground_distance(a,b):
    radius = 1_500_000.
    return float(np.linalg.norm(np.array(a.get("Direction",(1,0,0)))*(radius+a.get("Height",0)*.01)-
                                np.array(b.get("Direction",(1,0,0)))*(radius+b.get("Height",0)*.01)))


def check_legacy_marks(old, new):
    old_marks, new_marks = old.get("Marks",[]), new.get("Marks",[])
    if old.get("Version",1)>=12:
        return old_marks==new_marks, []
    _, metadata, positions = ephemeris()
    old_centres = np.array([[0.,0.,0.],[235e6,54e6,22e6],[-370e6,132e6,75e6],[130e6,-192e6,-68e6]])
    weather_age = old.get("Weather",{}).get("Elapsed",0.)
    radius = metadata[0,1]
    station_rate = np.sqrt((4*np.pi/3)*6.67430e-11*5050.*radius**3/(radius+350000.)**3)
    phase = old.get("Station",{}).get("PhaseRad",.18)
    epoch = weather_age + np.arctan2(np.sin(phase-.18-weather_age*station_rate),
                                    np.cos(phase-.18-weather_age*station_rate))/station_rate
    if epoch < -1.e-6: epoch += 2*np.pi/station_rate
    epoch = max(0.,epoch)
    errors=[]
    if len(old_marks)!=len(new_marks): return False, errors
    for i,(a,b) in enumerate(zip(old_marks,new_marks)):
        old_fix,new_fix=dict(a["Fix"]),dict(b["Fix"])
        if old_fix.get("Body","").endswith("DeepSpace"):
            p=np.array(old_fix.pop("SpacePositionM"));actual=np.array(new_fix.pop("SpacePositionM"))
            body=int(np.argmin(np.linalg.norm(p-old_centres,axis=1)))
            pole=metadata[body,4:7]; prime=metadata[body,7]; period=metadata[body,3]
            z=np.array([0.,0.,1.]); axis=np.cross(z,pole)
            tilt=Rotation.identity() if np.linalg.norm(axis)<1.e-14 else Rotation.from_rotvec(axis/np.linalg.norm(axis)*np.arccos(z@pole))
            spin=Rotation.from_rotvec(pole*(prime+2*np.pi*epoch/period))
            expected=positions(epoch)[body]+(spin*tilt).apply(p-old_centres[body])
            errors.append(dict(index=i,anchor=body,epoch=epoch,error_m=float(np.linalg.norm(expected-actual))))
        if old_fix!=new_fix or {k:v for k,v in a.items() if k!="Fix"}!={k:v for k,v in b.items() if k!="Fix"}:
            return False, errors
    return all(x['error_m']<.05 for x in errors),errors


def timer(game, start, role):
    initial = start.get("EpochSeconds",0.)
    target = initial+3600.
    samples = []
    begin = time.monotonic()
    while True:
        state = game.state()
        t = state.get("EpochSeconds",0.)
        samples.append([round(time.monotonic()-begin,2), t])
        if role=="station" and samples[-2:-1] and samples[-2][1]<3454.77<=t:
            game.capture("station-during-predicted-umbra")
        if t>=target:
            return state,samples
        if time.monotonic()-begin>900:
            raise TimeoutError(f"World clock reached {t:.2f}, target {target:.2f}")
        time.sleep(min(3.,max(.15,(target-t)/30)))


def run(args):
    os.environ["STAR_PLAYTEST_ARCHIVE"]=args.archive
    if args.role in ("clean","copied"):
        os.environ["STAR_PLAYTEST_CLEAN_PROFILE"]="1"
    game = Game("CrewDevelopment",args.profile)
    before = seed(game,args.source)
    seed_state = None
    if before:
        seed_state=max((checkpoint(Path(x["source"])) for x in before),key=lambda s:s.get("Generation",0))
    report=dict(role=args.role,archive=args.archive,source=before,checks={})
    def record(name, state):
        (game.data/(name+".json")).write_text(json.dumps(state,indent=2),encoding="utf8")
    try:
        hour=args.role in ("parked","orbit","station")
        game.start(diagnostics="slomo 20" if hour else "")
        start=game.state()
        record("first",start)
        game.capture("after-first-start")
        report["checks"]["journal_version"]=start["Version"]>=12
        if args.role=="copied":
            marks_ok,report["deep_space_mark_residuals"]=check_legacy_marks(seed_state,start)
            report["checks"]["preserved_job_and_sites"]=(start.get("QuarryCommission")==seed_state.get("QuarryCommission") and
                start.get("Investigations",[])==seed_state.get("Investigations",[]) and marks_ok)
            report["checks"]["generation_advanced"]=start["Generation"]>seed_state["Generation"]
        if hour:
            finish,samples=timer(game,start,args.role)
            report["clock_samples_wall_epoch"]=samples
            report["simulated_elapsed_s"]=finish["EpochSeconds"]-start.get("EpochSeconds",0.)
            if args.role=="orbit":
                report["one_hour_reference"]=coast_reference(start,finish)
                report["checks"]["one_hour_orbit"]=report["one_hour_reference"]["position_error_m"]<50.
            elif args.role=="parked":
                report["grounded_displacement_m"]=ground_distance(start["Vessel"],finish["Vessel"])
                report["checks"]["one_hour_parked"]=report["grounded_displacement_m"]<.05
            else:
                a,b=start["Station"],finish["Station"]
                report["station_walker_displacement_m"]=float(np.linalg.norm(np.array(a["WalkerM"])-b["WalkerM"]))
                report["checks"]["one_hour_gallery"]=a["Access"]==b["Access"] and report["station_walker_displacement_m"]<.03
        else:
            finish=start
        record("before-restart",finish)
        game.quit()
        # Closing the window can write another checkpoint. Anchor the restart to the last on disk.
        closed=checkpoint(game.saves()[0]); record("last-on-disk",closed)
        game.start()
        reopened=game.state(); record("reopened",reopened)
        game.capture("after-restart")
        report["checks"]["restart_generation"]=reopened["Generation"]>closed["Generation"]
        report["checks"]["clock_persisted"]=0<=reopened.get("EpochSeconds",0)-closed.get("EpochSeconds",0)<15.
        if args.role=="parked":
            report["restart_displacement_m"]=ground_distance(closed["Vessel"],reopened["Vessel"])
            report["checks"]["restart_parked"]=report["restart_displacement_m"]<.05
        elif args.role=="station":
            report["checks"]["restart_gallery"]=bool(np.linalg.norm(np.array(closed["Station"]["WalkerM"])-reopened["Station"]["WalkerM"])<.03)
        elif args.role=="orbit":
            report["restart_reference"]=coast_reference(closed,reopened)
            report["checks"]["restart_orbit"]=report["restart_reference"]["position_error_m"]<5.
        if args.role=="copied":
            report["checks"]["original_copies_unmodified"]=all(digest(Path(v["source"]))==v["sha256"] for v in before)
        return all(report["checks"].values())
    finally:
        if game.window(): game.quit()
        (game.data/"result.json").write_text(json.dumps(report,indent=2),encoding="utf8")
        print(json.dumps({k:v for k,v in report.items() if k!="clock_samples_wall_epoch"},indent=2),flush=True)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive");parser.add_argument("role",choices=("clean","copied","parked","orbit","station"))
    parser.add_argument("profile")
    parser.add_argument("--source",type=Path)
    sys.exit(0 if run(parser.parse_args()) else 1)
