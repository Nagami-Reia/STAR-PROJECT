"""Measure motion in ship coordinates around the landing and pressure hatch."""
import argparse
import csv
import json
from pathlib import Path

import numpy as np
from scipy.spatial.transform import Rotation


def vectors(rows, prefix, axes="xyz"):
    return np.asarray([[float(r[prefix + "_" + a]) for a in axes] for r in rows])


def peak(values, frame):
    i = int(np.argmax(values))
    return dict(value=round(float(values[i]), 4), frame=int(frame[i]))


def drift(points, valid, frame, surface):
    start = None
    best = dict(value=0., start=None, frame=None)
    for i, ok in enumerate(valid):
        if not ok:
            start = None
            continue
        if start is None or surface[i] != surface[start] or frame[i] != frame[i-1]+1:
            start = i
        distance = float(np.linalg.norm((points[i]-points[start])[:2]))
        if distance > best["value"]:
            best = dict(value=round(distance,4), start=int(frame[start]), frame=int(frame[i]))
    return best


def held_high(times, frame, speed, gap, supported):
    # Report a raised boot only while the other leg supports an idle pilot.
    high = (speed < 1.) & (gap > 15.) & supported
    edges = np.diff(np.r_[0, high.astype(int), 0])
    return [dict(start=int(frame[a]), end=int(frame[b-1]),
                 seconds=round(float(times[b-1]-times[a]), 3),
                 min_gap_cm=round(float(np.min(gap[a:b])), 2))
            for a, b in zip(np.flatnonzero(edges == 1), np.flatnonzero(edges == -1))
            if times[b-1]-times[a] >= .3]


def measure(profile, round_trip=False):
    take, = (f.parent for f in (profile / "User/Saved/Films").glob("*/closed.txt"))
    rows = []
    remaining = None
    with (take / "frames.csv").open(newline="", encoding="utf-8-sig") as f:
        for r in csv.DictReader(f):
            if not round_trip and remaining is not None and remaining <= 0:
                break
            rows.append(r)
            if r["place"] == "1":
                remaining = 48
            elif remaining is not None:
                remaining -= 1
    stairs = np.flatnonzero([r["place"] == "1" for r in rows])
    rows = rows[max(0,stairs[0]-2):]
    idx = np.asarray([int(r["frame"]) for r in rows])
    inside = np.asarray([r["place"] == "1" for r in rows])
    aperture = np.asarray([float(r["hatch"]) for r in rows])
    inv = Rotation.from_quat(vectors(rows,"ship_q","xyzw")).inv()
    origin = vectors(rows,"ship")
    def local(key):
        return inv.apply(vectors(rows,key)-origin)
    eye = local("eye")
    look = inv * Rotation.from_quat(vectors(rows,"eye_q","xyzw"))
    angular = np.degrees((look[1:]*look[:-1].inv()).magnitude())
    move = np.linalg.norm(np.diff(eye,axis=0),axis=1)
    opening = inside[1:] & (aperture[1:] > 0) & (aperture[:-1] < 1)
    closed = inside & (aperture == 0)
    out = dict(peak_turn_deg=peak(angular,idx[1:]), peak_move_cm=peak(move,idx[1:]),
               opening_turn_deg=peak(angular[opening],idx[1:][opening]),
               closed_eye_min_hull_y_cm=round(float(eye[closed,1].min()),3))
    for key in ["pelvis","glove_l","glove_r"]:
        changes = np.linalg.norm(np.diff(local(key),axis=0),axis=1)
        valid = inside[1:] & inside[:-1]
        out[key+"_step_cm"] = peak(changes[valid],idx[1:][valid])
    for side in "lr":
        mask = inside & np.asarray([r["stance_"+side]=="1" and r["surface_"+side]!="0"
                                   and abs(float(r["gap_cm_"+side]))<=3 for r in rows])
        out[side+"_planted_toe_travel_cm"] = drift(local("toe_"+side), mask, idx,
                                                   [r["surface_"+side] for r in rows])
    # Express the palm sample in the moving door frame. An elbow can still
    # cross the panel even when the palm remains outside. Review the sleeve.
    t = np.clip((aperture-.26)/.74,0.,1.)
    door = Rotation.from_euler("z",(105.*t*t*(3.-2.*t))[:,None],degrees=True)
    palm = door.inv().apply(local("glove_r")-[41.,125.,-29.])
    through = (inside & (aperture>.24) & (aperture<.62) & (palm[:,0]>0) &
               (palm[:,0]<95.6) & (palm[:,1]>.3) & (palm[:,1]<6.) &
               (palm[:,2]>12.) & (palm[:,2]<180.))
    out["palm_inside_leaf_frames"] = idx[through].tolist()
    # A pose change can occur on the first cabin frame, outside both staircase masks.
    positions = {k: local(k) for k in ["pilot", "pelvis", "boot_l", "boot_r",
                                       "toe_l", "toe_r", "glove_l", "glove_r"]}
    positions["eye"] = eye
    changes = {k: np.linalg.norm(np.diff(v,axis=0),axis=1) for k,v in positions.items()}
    crossings = []
    for i in np.flatnonzero(inside[1:] != inside[:-1]):
        if {rows[i]["place"],rows[i+1]["place"]} != {"1","2"}:
            continue
        crossings.append(dict(frame=int(idx[i+1]), direction="in" if inside[i] else "out",
                              turn_deg=round(float(angular[i]),4),
                              step_cm={k:round(float(v[i]),4) for k,v in changes.items()}))
    out["sill_crossings"] = crossings
    out["measured_frames"] = [int(idx[0]),int(idx[-1])]
    if round_trip:
        if not {"in","out"}.issubset({c["direction"] for c in crossings}):
            raise ValueError(f"No return crossing in {profile}")
        times = np.asarray([float(r["qpc_s"]) for r in rows])
        speed = np.r_[np.inf,changes["pilot"]/np.diff(times)]
        out["raised_at_rest"] = {}
        for side,other in [("l","r"),("r","l")]:
            gap = np.asarray([float(r["gap_cm_"+side]) for r in rows])
            supporting = np.asarray([r["stance_"+other]=="1" and r["stance_"+side]=="0"
                                     and r["surface_"+side]!="0" for r in rows])
            out["raised_at_rest"][side] = held_high(times,idx,speed,gap,inside & supporting)
    folder = profile/"Review"
    folder.mkdir(exist_ok=True)
    name = "round-trip-motion.json" if round_trip else "boarding-motion.json"
    (folder/name).write_text(json.dumps(out,indent=2)+"\n",encoding="utf-8")
    print(profile.name, *(out[k]["value"] for k in ("peak_turn_deg","peak_move_cm",
           "l_planted_toe_travel_cm","r_planted_toe_travel_cm","pelvis_step_cm","glove_l_step_cm")),
          len(out["palm_inside_leaf_frames"]))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profiles",nargs="+",type=Path)
    parser.add_argument("--round-trip",action="store_true",help="Read a complete short take including the return to the stairs")
    pts = np.column_stack((np.arange(31),np.zeros(31),np.arange(31)*2.))
    if drift(pts,[True]*31,np.arange(31),[1]*31)["value"] != 30.:
        raise RuntimeError("Missed slow planted drift")
    if drift(pts,np.arange(31)!=15,np.arange(31),[1]*31)["value"] != 14.:
        raise RuntimeError("Joined separate stances")
    times = np.arange(31)/60.
    for speed, gap, expected in [(0.,33.,1),(25.,33.,0),(0.,1.,0)]:
        found = held_high(times,np.arange(31),np.full(31,speed),np.full(31,gap),np.ones(31,dtype=bool))
        if len(found) != expected:
            raise RuntimeError("Raised boot check failed")
    args = parser.parse_args()
    for profile in args.profiles:
        measure(profile,args.round_trip)
