"""Flag synchronized visual and motion discontinuities. Build quarterly and frame-by-frame review sheets."""
import argparse
import bisect
import csv
import json
import math
from pathlib import Path

import cv2
import numpy as np
from PIL import Image, ImageDraw


def vec(row,name):
    return np.array([float(row[f"{name}_{axis}"]) for axis in "xyz"])


def quaternion_angle(a,b,name):
    qa=np.array([float(a[f"{name}_{v}"]) for v in "xyzw"])
    qb=np.array([float(b[f"{name}_{v}"]) for v in "xyzw"])
    return math.degrees(2*math.acos(min(1.,abs(float(qa@qb)))))


def image_stats(image):
    gray=cv2.cvtColor(cv2.resize(image,(256,144),interpolation=cv2.INTER_AREA),cv2.COLOR_BGR2GRAY)
    centre=gray[12:-12,16:-16]
    return dict(luma=float(centre.mean()),white=float(np.mean(centre>=249)),black=float(np.mean(centre<=5)),
                detail=float(cv2.Laplacian(centre,cv2.CV_32F).var())),gray


def detect(a,b,previous_gray,gray,stats):
    flags={}
    dt=float(b["qpc_s"])-float(a["qpc_s"])
    if dt<=0:return {"frame_clock":dt}
    if dt>.08:flags["frame_hitch_ms"]=round(dt*1000,1)
    surface=b["body"]!="254" and b["station"]=="0" and b["drive"]=="0"
    if stats["white"]>.25:flags["clipped_highlights_fraction"]=round(stats["white"],3)
    if surface and float(b["sun_fraction"])>.8 and stats["black"]>.40:flags["crushed_shadows_fraction"]=round(stats["black"],3)
    if max(float(a["hatch"]),float(b["hatch"]))>.001 and a["hatch"] in ("0.00000","1.00000") and a["hatch"]!=b["hatch"]:
        flags["hatch_moves"]=b["hatch"]
    for key in ("place","drive","station","camera_mode","gear_down","body","duty_phase","relay","pulses","watch_phase","gun_rounds","radar_stores","ir_stores","chaff","flares","air_warning","air_contact_hp","air_contacts_cleared"):
        if a.get(key)!=b.get(key):flags[key+"_change"]=f"{a[key]} to {b[key]}"
    suit=b.get("suit_active","1")=="1"
    on_body=suit and b["place"] in ("0","1","2","4","5")
    for side in "lr":
        if on_body and a["stance_"+side]!=b["stance_"+side]:flags["footstep_"+side]=b["stance_"+side]
        gap=float(b["gap_cm_"+side])
        if on_body and b["stance_"+side]=="1" and b["surface_"+side]!="0" and (b["place"] in ("0","1") or b.get("cabin_deck_"+side)=="1"):
            if gap<-4 or gap>5:flags["planted_gap_cm_"+side]=round(gap,2)
        if suit and b["grip_active_"+side]=="1":
            error=np.linalg.norm(vec(b,"glove_"+side)-vec(b,"grip_"+side))
            if error>11:flags["grip_error_cm_"+side]=round(error,2)
    same_frame=all(a.get(k)==b.get(k) for k in ("place","station","camera_mode","body","drive","duty_phase"))
    if not same_frame or dt>.15:return flags
    for side in "lr":
        if (on_body and a["stance_"+side]==b["stance_"+side]=="1" and a["surface_"+side]==b["surface_"+side]!="0"
                and a.get("anchor_"+side)==b.get("anchor_"+side)):
            slip=np.linalg.norm(vec(b,"boot_local_"+side)-vec(a,"boot_local_"+side))
            if slip>1.75 and slip/dt>25:flags["foot_slip_cm_"+side]=round(slip,2)
    relative_eye=(vec(b,"eye")-vec(b,"pilot"))-(vec(a,"eye")-vec(a,"pilot"))
    camera_step=float(np.linalg.norm(relative_eye))
    if camera_step>68 and camera_step/dt>4000:flags["camera_step_cm"]=round(camera_step,2)
    angle=quaternion_angle(a,b,"eye_q")
    if angle>25 and angle/dt>300:flags["camera_turn_deg"]=round(angle,2)
    local_hip=(vec(b,"pelvis")-vec(b,"pilot"))-(vec(a,"pelvis")-vec(a,"pilot"))
    vertical=float(local_hip@vec(b,"up"))
    if suit and b["place"]=="0" and abs(vertical)>9 and abs(vertical)/dt>170:flags["hip_step_cm"]=round(vertical,2)
    stationary=(np.linalg.norm(vec(b,"eye")-vec(a,"eye"))<.5 and angle<.12 and b["place"]=="0")
    if stationary:
        difference=cv2.absdiff(gray,previous_gray)
        fraction=float(np.mean(difference>40))
        if fraction>.13:flags["static_pixel_change_fraction"]=round(fraction,3)
        if abs(float(gray.mean()-previous_gray.mean()))>10:flags["exposure_step"]=round(float(gray.mean()-previous_gray.mean()),2)
    # The older contact counter also increments for each quiet suspension callback.
    # Current traces expose a separate counter for impulses above 1 m/s.
    impulse=(a["impact_count"]!=b["impact_count"] if "impact_count" in b
             else a["contact_count"]!=b["contact_count"] and a["impact_ms"]!=b["impact_ms"])
    if impulse and float(b["impact_ms"])>3:
        flags["contact_ms"]=b["impact_ms"]
    return flags


def sheet(take, rows, indices, path, cell=(240,157)):
    cw,ch=cell
    columns=5
    canvas=Image.new("RGB",(cw*columns,ch*math.ceil(len(indices)/columns)),(20,24,28))
    pen=ImageDraw.Draw(canvas)
    for j,i in enumerate(indices):
        row=rows[i]; f=int(row["frame"])
        with Image.open(take/"Frames"/f"{f:06}.jpg") as source:
            source.thumbnail((cw-4,ch-21))
            x=(j%columns)*cw; y=(j//columns)*ch
            canvas.paste(source, (x+(cw-source.width)//2,y))
        pen.text((x+5,y+ch-18),f"{float(row['t_s']):8.3f} s     f {f}",fill=(233,237,239))
    canvas.save(path,quality=83)


def review(take,out):
    out.mkdir(exist_ok=True,parents=True)
    rows=[];events=[];previous=None;previous_gray=None
    with (take/"frames.csv").open(encoding="utf8",newline="") as source, (out/"measurements.csv").open("w",newline="",encoding="utf8") as target:
        measurements=csv.writer(target);measurements.writerow(("frame","t_s","mean_luma","black_fraction","white_fraction","laplace_variance"))
        for row in csv.DictReader(source):
            number=int(row["frame"]);at=float(row["t_s"])
            image=cv2.imread(str(take/"Frames"/f"{number:06}.jpg"),cv2.IMREAD_REDUCED_COLOR_4)
            if image is None:raise ValueError(f"Missing viewport frame {number}")
            stats,gray=image_stats(image)
            measurements.writerow((number,at,stats["luma"],stats["black"],stats["white"],stats["detail"]))
            if previous is not None:
                for label,value in detect(previous,row,previous_gray,gray,stats).items():
                    events.append((number,at,label,value))
            rows.append({"frame":number,"t_s":at});previous=row;previous_gray=gray
    if not rows:raise ValueError("No frame telemetry")
    times=np.array([r["t_s"] for r in rows])
    with (out/"flags.csv").open("w",newline="",encoding="utf8") as f:
        writer=csv.writer(f);writer.writerow(("source_frame","t_s","flag","measurement"));writer.writerows(events)
    ranges=[]
    for _,t,_,_ in events:
        first=bisect.bisect_left(times,t-.5);last=bisect.bisect_right(times,t+.5)
        if ranges and first<=ranges[-1][1]:
            ranges[-1][1]=max(last,ranges[-1][1])
        else:ranges.append([first,last])
    quarter=[min(len(rows)-1,bisect.bisect_left(times,t)) for t in np.arange(times[0],times[-1]+.001,.25)]
    for directory,selected in (("QuarterSeconds",quarter),("FlagWindows",[i for a,b in ranges for i in range(a,b)])):
        folder=out/directory;folder.mkdir(exist_ok=True)
        for k in range(0,len(selected),40):
            sheet(take,rows,selected[k:k+40],folder/f"sheet-{k//40+1:04}.jpg")
    counts={}
    for _,_,flag,_ in events:counts[flag]=counts.get(flag,0)+1
    info=dict(frames=len(rows),seconds=float(times[-1]-times[0]),quarter_second_images=len(quarter),
              inspected_window_frames=sum(b-a for a,b in ranges),flag_counts=counts,
              raw_wall_frame_ms_percentiles=np.percentile(np.diff(times)*1000,[50,95,99]).tolist())
    (out/"review.json").write_text(json.dumps(info,indent=2),encoding="utf8");print(json.dumps(info,indent=2))


if __name__=="__main__":
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument("take",type=Path);ap.add_argument("out",type=Path)
    arg=ap.parse_args();review(arg.take,arg.out)
