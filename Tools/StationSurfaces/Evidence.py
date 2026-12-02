"""Encode a real-time route movie or assemble the measured material comparison."""
import argparse
import csv
import math
import statistics
import subprocess
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

p=argparse.ArgumentParser()
p.add_argument("root",type=Path)
p.add_argument("action",choices=("movie","compare","metrics"))
p.add_argument("--run",default="Final")
p.add_argument("--ffmpeg",default="ffmpeg")
a=p.parse_args()
root=a.root.resolve()
def rows(path):
    with path.open(encoding="utf-8-sig") as f:return list(csv.DictReader(f))
def write(path,data):
    with path.open("w",encoding="utf-8-sig",newline="") as f:
        w=csv.DictWriter(f,fieldnames=data[0])
        w.writeheader()
        w.writerows(data)
if a.action=="movie":
    folder=root/a.run/"movie"
    shots=rows(folder/"frames.csv")
    assert shots[0]["section"]=="01-Ride" and shots[-1]["section"]=="15-Journal"
    manifest=["ffconcat version 1.0"]
    for i,s in enumerate(shots):
        dt=float(shots[min(i+1,len(shots)-1)]["time"])-float(s["time"])
        manifest+=["file "+s["file"],"duration %.6f"%max(.008,dt)]
    manifest+=["file "+shots[-1]["file"]]
    (folder/"capture.ffconcat").write_text("\n".join(manifest)+"\n",encoding="ascii")
    subprocess.run([a.ffmpeg,"-loglevel","error","-y","-f","concat","-i","capture.ffconcat","-c:v","libx264",
                    "-threads","4","-preset","veryfast","-crf","18","-r","30","-pix_fmt","yuv420p",
                    "-movflags","+faststart",str(root/(a.run+".mp4"))],cwd=folder,check=True)
elif a.action=="metrics":
    sections={"整段":None,"总站站台":{"02-Alight","03-Portal","PlatformEdge","Gateway"},
              "玻璃天桥":{"GlassBridge"},"圆顶入口":{"11-DomeEntrance","DomeThreshold"}}
    data=[]
    for run in a.run.split(","):
        for height in (1080,1440):
            for name,stages in sections.items():
                raw=rows(root/run/("perf"+str(height))/"frametimes.csv")
                sample=[r for r in raw if stages is None or r["section"] in stages]
                def values(key):return sorted(float(r[key]) for r in sample if float(r[key])>0)
                gpu,wall,mem=values("gpu_ms"),values("ms"),values("local_mib")
                def pct(x):return round(x[math.ceil(len(x)*.95)-1],3)
                data.append(dict(run=run,height=height,section=name,frames=len(wall),valid_gpu=len(gpu),
                                 gpu_median_ms=round(statistics.median(gpu),3),gpu_p95_ms=pct(gpu),
                                 frame_p95_ms=pct(wall),peak_local_MiB=round(max(mem),2)))
    write(root/"performance.csv",data)
else:
    out=root/"Comparisons"
    out.mkdir(exist_ok=True)
    font=ImageFont.truetype("C:/Windows/Fonts/msyh.ttc",23)
    cams=("01-express","02-platform","03-hub","04-lift","05-bridge","06-exchange")
    names=("快线进城","总站站台","枢纽外墙转角","电梯门框与呼梯柱","玻璃天桥","地质交易柜台")
    for h in (1080,1440):
        directories=[root/r/("views"+str(h)) for r in ("Baseline",a.run)]
        poses=[{r["view"]:r for r in rows(d/"cameras.csv")} for d in directories]
        assert (directories[0]/"settings.txt").read_bytes()==(directories[1]/"settings.txt").read_bytes()
        sheet=Image.new("RGB",(960,6*286),"#14212a")
        for i,(cam,name) in enumerate(zip(cams,names)):
            assert poses[0][cam]==poses[1][cam],cam
            images=[Image.open(d/(cam+".png")).convert("RGB") for d in directories]
            assert images[0].size==images[1].size==(h*16//9,h)
            w=images[0].width
            pair=Image.new("RGB",(2*w,h+46),"#16252c")
            pair.paste(images[0],(0,0));pair.paste(images[1],(w,0))
            d=ImageDraw.Draw(pair)
            for j,t in enumerate(("基线","完成版")):
                d.text((j*w+18,h+7),name+"   ·   "+t,font=font,fill="white")
            dest=out/(str(h)+"p")
            dest.mkdir(exist_ok=True)
            pair.save(dest/(cam+".jpg"),quality=94,subsampling=0)
            small=pair.resize((960,round(pair.height*960/pair.width)),Image.Resampling.LANCZOS)
            sheet.paste(small,(0,i*286))
        sheet.save(out/("Overview"+str(h)+".jpg"),quality=92)
