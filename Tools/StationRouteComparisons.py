"""Compose matched route photographs and a synchronized native centre-crop flyby."""
from pathlib import Path
import csv
import sys
import subprocess
from PIL import Image,ImageDraw
root=Path(sys.argv[1]); ffmpeg=sys.argv[2]
for height in (1080,1440):
    dest=root/f"compare-{height}";dest.mkdir(exist_ok=True)
    for name in ["silhouette","oblique","rim","strafe","joint"]:
        sheet=Image.new("RGB",(1440,434),(24,28,32))
        draw=ImageDraw.Draw(sheet)
        for col,stage in enumerate(["before","after"]):
            im=Image.open(root/stage/str(height)/(name+".jpg"))
            assert im.size==(height*16//9,height)
            im.thumbnail((720,405),Image.Resampling.LANCZOS)
            sheet.paste(im,(col*720,29))
            draw.text((col*720+12,7),stage.upper()+"    /    "+name+"    /    "+str(height)+"p",fill="white")
        sheet.save(dest/(name+".jpg"),quality=94)
    cmd=[ffmpeg,"-loglevel","error","-y"]
    for stage in ["before","after"]:
        cmd+=["-i",str(root/stage/str(height)/"route.mp4")]
    # Source-pixel crops at the same coordinates, forward then return (30 fps).
    each="crop=iw/2:ih/2,select='between(n,108,143)+between(n,216,251)',setpts=N/(30*TB)"
    cmd+=["-filter_complex",f"[0:v]{each}[a];[1:v]{each}[b];[a][b]hstack",
          "-c:v","libx264","-preset","fast","-crf","14","-pix_fmt","yuv420p","-movflags","+faststart",str(dest/"strafe.mp4")]
    subprocess.run(cmd,check=True)
    # The inner row of bright webs passes the left edge during the rim strafe.
    # Follow that side at source resolution through the joint and back.
    flank = "crop=iw/2:ih/2:0:ih/4,select='between(n,108,251)',setpts=N/(30*TB)"
    flank_cmd = [ffmpeg, "-loglevel", "error", "-y"]
    for stage in ["before", "after"]:
        flank_cmd += ["-i", str(root/stage/str(height)/"route.mp4")]
    flank_cmd += ["-filter_complex", f"[0:v]{flank}[a];[1:v]{flank}[b];[a][b]hstack",
                  "-c:v", "libx264", "-preset", "fast", "-crf", "14", "-pix_fmt", "yuv420p",
                  "-movflags", "+faststart", str(dest/"webbing.mp4")]
    subprocess.run(flank_cmd, check=True)
    # Check the frames immediately around every actual section visibility change.
    import cv2
    cap=cv2.VideoCapture(str(root/"after"/str(height)/"route.mp4"))
    rows=[r for r in csv.DictReader((root/"after"/str(height)/"frames.csv").open()) if r["pass"]=="1"]
    switches=[(i,int(rows[i]["visible_detail_mask"])^int(rows[i-1]["visible_detail_mask"])) for i in range(1,len(rows)) if rows[i]["visible_detail_mask"]!=rows[i-1]["visible_detail_mask"]]
    sheet=Image.new("RGB",(960,154*len(switches)),(24,28,32))
    draw=ImageDraw.Draw(sheet)
    for j,(frame,bits) in enumerate(switches):
        for k,idx in enumerate([frame//2-1,frame//2,frame//2+1]):
            cap.set(cv2.CAP_PROP_POS_FRAMES,idx);ok,im=cap.read();assert ok
            thumb=Image.fromarray(cv2.cvtColor(im,cv2.COLOR_BGR2RGB))
            thumb.thumbnail((240,135))
            sheet.paste(thumb,(230+k*240,j*154))
        draw.text((8,j*154+48),f"step {frame:03}   mask {bits:03x}",fill="white")
    cap.release()
    sheet.save(dest/"transitions.jpg",quality=91)
