"""Encode the uninterrupted first-person voyage with the game's real stereo mix."""
from pathlib import Path
import csv
import json
import subprocess
import sys
import wave

import numpy as np

root=Path(__file__).resolve().parents[2]
run=Path(sys.argv[1]).resolve()
dest=Path(sys.argv[2]).resolve()
frames=sorted((run/"frames").glob("*.jpg"))
def rows(p):
    with p.open(encoding="utf-8-sig") as stream:return list(csv.DictReader(stream))
timing=rows(run/"frame-times.csv")
assert frames and len(frames)==len(timing)
assert all(int(p.stem)==i==int(timing[i]["frame"]) for i,p in enumerate(frames))
times=[float(r["wall_seconds"]) for r in timing]
assert all(a<b for a,b in zip(times,times[1:]))
assert any(int(r["flying"]) for r in timing) and any(int(r["region"])==3 for r in timing)
origin=float((run/"start-time.txt").read_text(encoding="utf-8-sig"))
actions=rows(run/"walk.csv")
assert actions[-1]["action"].strip()=="8" and actions[-1]["zone"]=="0"
with wave.open(str(run/"StationMix.wav"),"rb") as wav:
    rate=wav.getframerate()
    assert wav.getnchannels()==2 and wav.getsampwidth()==2
    duration=wav.getnframes()/rate
    levels=[]
    while data:=wav.readframes(rate):
        v=np.frombuffer(data,"<i2").astype(np.float32)/32768.
        levels.append(float(np.sqrt(np.mean(v*v))))
assert abs(times[-1]-duration)<.45,(times[-1],duration)
assert max(levels)>.001 and sum(v>.00005 for v in levels)>len(levels)*.25
times[0]=0.
concat=["ffconcat version 1.0"]
for i,p in enumerate(frames):
    end=times[i+1] if i+1<len(frames) else max(duration,times[i]+.001)
    concat.extend([f"file 'frames/{p.name}'","option framerate 1000",f"duration {end-times[i]:.7f}"])
if duration-times[-1]>.002:concat.extend([f"file 'frames/{frames[-1].name}'","option framerate 1000"])
(run/"frames.ffconcat").write_text("\n".join(concat)+"\n",encoding="utf-8")
events=[(0.,"Hangar 01 / Meridian"),(next(float(r["wall_seconds"]) for r in timing if int(r["flying"])),"Departure")]
for prefix,label in [("0 CENTRAL STATION","Central Station"),("0 LANTERN COURT","Lantern Court"),
    ("3 A22E/GARDEN","Glass Garden"),("9 2","Kiln Market"),("3 B22E/TERRACE","Market terrace"),
    ("11 whole-ship","Keel Yard panorama"),("11 section-join","Open midships section"),("9 1","Return to Glass Garden"),
    ("7 0","Dock 01 / return to ship")]:
    a=next(x for x in actions if x["action"].startswith(prefix))
    events.append((float(a["wall_clock"])-origin,label))
for i,r in enumerate(timing[1:],1):
    if int(r["region"])==3 and int(timing[i-1]["region"])!=3:events.append((float(r["wall_seconds"]),"Crossline / board"))
events.sort()
meta=[";FFMETADATA1","title=Meridian Station | City voyage"]
for i,(at,name) in enumerate(events):
    end=events[i+1][0] if i+1<len(events) else duration
    meta.extend(["[CHAPTER]","TIMEBASE=1/1000",f"START={int(at*1000)}",f"END={int(end*1000)}",f"title={name}"])
(run/"chapters.ffmeta").write_text("\n".join(meta)+"\n",encoding="utf-8")
ffmpeg=next((root/"Build/RouteVideoTools/imageio_ffmpeg/binaries").glob("ffmpeg*.exe"))
args=[str(ffmpeg),"-hide_banner","-loglevel","error","-y","-safe","0","-f","concat","-i",str(run/"frames.ffconcat"),
    "-i",str(run/"StationMix.wav"),"-f","ffmetadata","-i",str(run/"chapters.ffmeta"),"-map","0:v:0","-map","1:a:0",
    "-map_metadata","2","-map_chapters","2","-fps_mode","vfr","-enc_time_base","1:1000","-video_track_timescale","48000",
    "-c:v","libx264","-threads","5","-preset","fast","-crf","18","-pix_fmt","yuv420p","-c:a","aac","-b:a","160k",
    "-movflags","+faststart",str(dest)]
subprocess.run(args,check=True)
subprocess.run([str(ffmpeg),"-hide_banner","-loglevel","error","-xerror","-threads","3","-i",str(dest),
    "-map","0:v:0","-map","0:a:0","-fps_mode:v","passthrough","-enc_time_base:v","demux","-f","null","-"],check=True)
(run/"Recording.json").write_text(json.dumps({"frames":len(frames),"duration_s":duration,"mean_fps":len(frames)/duration,
    "audio_hz":rate,"audio_channels":2,"audible_seconds":sum(v>.00005 for v in levels),"chapters":events,"full_decode":"passed"},indent=2),encoding="utf-8")
