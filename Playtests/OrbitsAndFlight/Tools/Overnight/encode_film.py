"""Encode a constant-rate movie from actual timed viewport frames. Preserve the frame-to-telemetry index."""
import argparse
import bisect
import csv
import json
import math
import os
from pathlib import Path
import subprocess

import numpy as np
from PIL import Image


def readback_prefix(frames):
    """UE's initial backbuffer read can have an unwritten black band across the top."""
    if len(frames)<4:return 0
    black=[]
    for path in frames[:4]:
        with Image.open(path) as image:
            band=image.crop((0,0,image.width,max(1,image.height//5))).convert("RGB")
            pixels=np.asarray(band)
            black.append(float(np.mean(np.max(pixels,axis=2)<6)))
    return int(black[0]>.5 and max(black[1:])<.05)


def chapter_marks(rows, elapsed):
    if "air_contacts_cleared" not in rows[0]:return []
    events={}
    def mark(title,i):events.setdefault(title,elapsed[i])
    banks={"gun_rounds":"Cannon fire","radar_stores":"Active radar missile","ir_stores":"Infrared missile",
           "chaff":"Chaff","flares":"Flares"}
    previous=rows[0]
    for i,r in enumerate(rows):
        if r.get("drive")=="1" and previous.get("drive")!="1":mark("Cruise",i)
        if r.get("body")=="1" and previous.get("body")=="254":mark("Ferrum approach",i)
        if r.get("duty_contract")=="5":
            if r.get("duty_phase")=="2":
                mark("Air Cover",i)
                if previous.get("duty_phase")=="2":
                    for key,title in banks.items():
                        if int(r[key])<int(previous[key]):mark(title,i)
            if r.get("duty_phase")=="3" and r.get("air_contacts_cleared")=="3":mark("Carrier home",i)
        previous=r
    if "Air Cover" not in events:return []
    ordered=sorted(events.items(),key=lambda item:item[1])
    if ordered[0][1]>.5:ordered.insert(0,("Departure",0.))
    return [{"title":title,"seconds":round(at,3)} for title,at in ordered]


def encode(take, output, hardware=True):
    with (take/"frames.csv").open(encoding="utf8",newline="") as source:
        fields=("frame","t_s","qpc_s","epoch_s","drive","body","duty_phase","duty_contract","air_contacts_cleared","gun_rounds","radar_stores","ir_stores","chaff","flares")
        rows=[{key:r[key] for key in fields if key in r} for r in csv.DictReader(source)]
    if len(rows)<2 or not (take/"closed.txt").exists():
        raise ValueError("The take must be closed and contain at least two frames.")
    frames=[take/"Frames"/f"{int(r['frame']):06}.jpg" for r in rows]
    missing=[str(f) for f in frames if not f.is_file()]
    if missing: raise FileNotFoundError(missing[0])
    prefix=readback_prefix(frames)
    rows=rows[prefix:];frames=frames[prefix:]
    elapsed=[float(r["t_s"])-float(rows[0]["t_s"]) for r in rows]
    if any(b<=a for a,b in zip(elapsed,elapsed[1:])):raise ValueError("Frame clocks are out of order")
    fps=60
    count=round((elapsed[-1]+float(np.median(np.diff(elapsed))))*fps)
    picks=[max(0,bisect.bisect_right(elapsed,j/fps)-1) for j in range(count)]
    output.parent.mkdir(parents=True,exist_ok=True)
    temporary=output.with_name(output.stem+".encoding.mp4")
    audio=take/"GameAudio.wav"
    args=["ffmpeg","-hide_banner","-loglevel","error","-y","-f","image2pipe","-framerate",str(fps),
          "-vcodec","mjpeg","-i","pipe:0"]
    if audio.exists():
        args+=["-ss",str(max(0.,float(rows[0]["t_s"]))),"-i",str(audio)]
    chapters=chapter_marks(rows,elapsed)
    metadata=output.with_name(output.stem+".chapters.tmp")
    if chapters:
        lines=[";FFMETADATA1"]
        for index,entry in enumerate(chapters):
            finish=chapters[index+1]["seconds"] if index+1<len(chapters) else count/fps
            start_ms=round(entry["seconds"]*1000)
            if round(finish*1000)>start_ms:
                lines.extend(["[CHAPTER]","TIMEBASE=1/1000","START="+str(start_ms),"END="+str(round(finish*1000)),"title="+entry["title"]])
        metadata.write_text("\n".join(lines)+"\n",encoding="utf8")
        args+=["-f","ffmetadata","-i",str(metadata),"-map_chapters",str(2 if audio.exists() else 1)]
    if audio.exists():
        args+=["-map","0:v","-map","1:a","-af","apad","-c:a","aac","-b:a","160k"]
    else:args+=["-an"]
    args+=(["-c:v","h264_nvenc","-preset","p4","-rc","vbr","-cq","20","-b:v","0"] if hardware else
           ["-c:v","libx264","-preset","veryfast","-crf","18"])
    args+=["-pix_fmt","yuv420p","-t",f"{count/fps:.7f}","-movflags","+faststart",str(temporary)]
    try:
        with subprocess.Popen(args,stdin=subprocess.PIPE) as proc:
            previous=-1
            try:
                for item in picks:
                    if item!=previous:
                        jpg=frames[item].read_bytes();previous=item
                    proc.stdin.write(jpg)
            finally:
                proc.stdin.close()
            if proc.wait():raise RuntimeError("Video encoder failed")
    except (BrokenPipeError,RuntimeError):
        if not hardware:raise
        return encode(take,output,False)
    if chapters:metadata.unlink(missing_ok=True)
    os.replace(temporary,output)
    with output.with_suffix(".frames.csv").open("w",newline="",encoding="utf8") as f:
        writer=csv.writer(f);writer.writerow(["output_frame","output_s","source_frame","source_qpc_s","source_epoch_s"])
        for j,i in enumerate(picks):writer.writerow((j,f"{j/fps:.6f}",rows[i]["frame"],rows[i]["qpc_s"],rows[i]["epoch_s"]))
    d=np.diff(elapsed)*1000
    result=dict(rendered=len(rows),chapters=chapters,capture_readback_prefix=prefix,first_source_frame=int(rows[0]["frame"]),encoded=count,encoded_fps=60,repeat_slots=count-len(set(picks)),
                rendered_without_output_slot=len(rows)-len(set(picks)),seconds=count/fps,audio=audio.is_file(),
                capture_p50_ms=float(np.percentile(d,50)),capture_p95_ms=float(np.percentile(d,95)),
                capture_p99_ms=float(np.percentile(d,99)),longest_frame_ms=float(d.max()))
    output.with_suffix(".json").write_text(json.dumps(result,indent=2),encoding="utf8")
    print(json.dumps(result,indent=2))


if __name__=="__main__":
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("take",type=Path);ap.add_argument("output",type=Path);ap.add_argument("--software",action="store_true")
    options=ap.parse_args();encode(options.take,options.output,not options.software)
