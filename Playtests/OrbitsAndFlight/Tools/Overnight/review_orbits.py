"""Match each sampled camera bearing with the actual rendered viewport and preserve a contact sheet per circuit."""
import argparse
import csv
import json
from pathlib import Path

import numpy as np
from scipy.spatial.transform import Rotation
from PIL import Image,ImageDraw

def align_geometry(rows,eyes,clock,carrier=None):
    centre=np.array([[float(r["focus_"+axis]) for axis in "xyz"] for r in rows])
    radii=np.array([float(r["radius_cm"]) for r in rows])[:,None]
    azimuth=np.radians([float(r["azimuth_deg"]) for r in rows])
    elevation=np.radians([[-26.,6.,43.][int(r["height"])] for r in rows])
    directions=np.column_stack((np.cos(azimuth)*np.cos(elevation),np.sin(azimuth)*np.cos(elevation),np.sin(elevation)))
    engine=np.array([int(r["engine_frame"]) for r in rows])
    names=np.array([r["mesh"] for r in rows])
    if len(rows)<24:raise ValueError("This take has too few camera bearings for geometric clock recovery")
    candidates=np.flatnonzero(np.abs(np.linalg.norm(eyes-centre[0],axis=1)-radii[0,0])<.05)
    valid=[]
    if carrier is not None:carrier=Rotation.from_quat(carrier)
    for first in candidates[:24]:
        offset=engine[0]-first;indices=engine-offset
        if indices.min()<0 or indices.max()>=len(clock):continue
        measured=(eyes[indices]-centre)/radii
        if carrier is not None:measured=carrier[indices].inv().apply(measured)
        worst=0.
        for name in set(names):
            keep=names==name
            u,_,v=np.linalg.svd(directions[keep].T@measured[keep])
            rotation=u@v
            if np.linalg.det(rotation)<.999:break
            error=np.linalg.norm((directions[keep]@rotation-measured[keep])*radii[keep],axis=1)
            worst=max(worst,float(error.max()))
            if np.any(error>.045+.000015*radii[keep,0]):break
        else:valid.append((offset,worst))
    if len(valid)!=1:raise ValueError(f"Camera trajectory did not identify a unique clock offset: {valid}")
    offset,worst=valid[0]
    return {i+int(offset):entry for i,entry in enumerate(clock)},{"method":"rigid fit to logged camera path",
        "carrier":"station visitor attitude" if carrier is not None else "static world","engine_minus_capture_frame":int(offset),"max_eye_residual_cm":worst,"verified_bearings":len(rows)}


def run(directory):
    report=json.loads((directory/"inspection.json").read_text())
    take=directory/report["take"];session=directory/report["inspection"]
    with (session/"orbits.csv").open(encoding="utf-8-sig",newline="") as f:rows=list(csv.DictReader(f))
    with (take/"frames.csv").open(encoding="utf-8-sig",newline="") as f:
        reader=csv.DictReader(f)
        if "engine_frame" in reader.fieldnames:
            frames={int(r["engine_frame"]):(int(r["frame"]),float(r["t_s"])) for r in reader}
            alignment={"method":"engine frame"}
        else:
            clock=[];eyes=[];carrier=[]
            for r in reader:
                clock.append((int(r["frame"]),float(r["t_s"])))
                eyes.append([float(r["eye_"+axis]) for axis in "xyz"])
                if report["site"]=="station":carrier.append([float(r["pilot_q_"+q]) for q in "xyzw"])
            frames,alignment=align_geometry(rows,np.asarray(eyes),clock,carrier or None)
    groups={};missing=[];blocked=0
    for rec in rows:
        frame=int(rec["engine_frame"])
        if frame not in frames:
            missing.append(frame);continue
        groups.setdefault((rec["mesh"],int(rec["range"]),int(rec["height"])),{})[int(rec["sector"])]=(frames[frame],rec)
        blocked+=bool(rec["occluder"])
    out=directory/"Bearings";out.mkdir(exist_ok=True)
    counts={}
    for (name,r,h),samples in groups.items():
        counts.setdefault(name,[]).append(len(samples))
        canvas=Image.new("RGB",(1080,4*120),(24,27,28));draw=ImageDraw.Draw(canvas)
        for i,((f,t),rec) in samples.items():
            with Image.open(take/"Frames"/f"{f:06}.jpg") as im:
                im.thumbnail((178,100));x=(i%6)*180;y=i//6*120;canvas.paste(im,(x,y))
            draw.text((x+2,y+101),f"{float(rec['azimuth_deg']):.0f} deg  {t:.1f}s",fill="white")
        canvas.save(out/f"{name}-range{r}-height{h}.jpg",quality=85)
    result={"alignment":alignment,"per_mesh_circuit_view_counts":counts,"matched_views":sum(map(sum,counts.values())),
        "complete_216_view_objects":[name for name,views in counts.items() if len(views)==9 and min(views)==24],
        "unmatched_engine_frames":missing,"sightlines_crossing_other_collision":blocked,"captured_native_frames":len(frames)}
    (out/"coverage.json").write_text(json.dumps(result,indent=2));print(json.dumps(result),flush=True)

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("directory",type=Path);run(p.parse_args().directory)
