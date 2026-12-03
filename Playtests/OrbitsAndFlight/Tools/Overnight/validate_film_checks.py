"""Exercise the image and contact detectors using isolated, transient changes to one recorded frame."""
import argparse
import csv
import json
from pathlib import Path

import cv2
import numpy as np
from review_film import detect, image_stats

def validate(take,output):
    with (take/"frames.csv").open(encoding="utf8") as f:
        rows=list(csv.DictReader(f))
    row=next(r for r in rows if r["place"]=="0" and r["surface_l"]!="0")
    pic=cv2.imread(str(take/"Frames"/f"{int(row['frame']):06}.jpg"))
    _,normal=image_stats(pic)
    base=dict(row)
    base.update(qpc_s="1.00",stance_l="1",gap_cm_l="0",grip_active_l="0",sun_fraction="1")
    def trial(name,changes,expected,im=None,delta=1/60):
        current=dict(base);current.update(qpc_s=str(1+delta));current.update(changes)
        stats,gray=image_stats(pic if im is None else im)
        result=detect(base,current,normal,gray,stats)
        return dict(fault=name,expected=expected,detected=expected in result,measured=result.get(expected))
    def shift(key,amount):
        return str(float(base[key])+amount)
    cases=[
        trial("boot translates 12 cm on planted metal",{"boot_local_l_y":shift("boot_local_l_y",12)},"foot_slip_cm_l"),
        trial("sole penetrates 10 cm",{"gap_cm_l":"-10"},"planted_gap_cm_l"),
        trial("sole hovers 14 cm",{"gap_cm_l":"14"},"planted_gap_cm_l"),
        trial("glove misses active grip",{"grip_active_l":"1","grip_l_x":str(float(base["glove_l_x"])+38)},"grip_error_cm_l"),
        trial("eye translates 95 cm while the pilot stays in place",{"eye_y":shift("eye_y",95)},"camera_step_cm"),
        trial("pelvis moves 22 cm along local vertical",{f"pelvis_{a}":shift(f"pelvis_{a}",22*float(base[f'up_{a}'])) for a in "xyz"},"hip_step_cm"),
        trial("rendered daylight frame becomes white",{},"clipped_highlights_fraction",np.full_like(pic,255)),
        trial("rendered daylight frame becomes black",{},"crushed_shadows_fraction",np.zeros_like(pic)),
        trial("stationary frame flashes",{},"exposure_step",np.full_like(pic,255)),
        trial("one capture stalls for 0.2 seconds",{},"frame_hitch_ms",delta=.2),
        trial("foot contact ends",{"stance_l":"0"},"footstep_l"),
        trial("camera switches",{"camera_mode":"1" if base["camera_mode"]=="0" else "0"},"camera_mode_change"),
    ]
    for key in ("gun_rounds","radar_stores","ir_stores","chaff","flares","air_warning","air_contact_hp","air_contacts_cleared"):
        if key in base:
            cases.append(trial("aircraft event "+key,{key:str(int(base[key])+1)},key+"_change"))
    control=trial("unchanged neighbouring frame",{},"camera_step_cm")
    result=dict(frame=int(row["frame"]),take=take.name,faults=cases,negative_control=control,
                passed=all(c["detected"] for c in cases) and not control["detected"])
    output.parent.mkdir(parents=True,exist_ok=True)
    output.write_text(json.dumps(result,indent=2),encoding="utf8")
    print(f"{sum(c['detected'] for c in cases)}/{len(cases)} injected faults detected; negative control={control['detected']}")
    return result["passed"]

if __name__=="__main__":
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument("take",type=Path);ap.add_argument("output",type=Path)
    a=ap.parse_args();raise SystemExit(0 if validate(a.take,a.output) else 1)
