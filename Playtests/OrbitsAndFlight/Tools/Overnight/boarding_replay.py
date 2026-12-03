"""Play four independent stair recordings in time from each take's first stair contact."""
import argparse
import bisect
import csv
import json
import math
import os
from pathlib import Path
import subprocess

import cv2
import numpy as np


class View:
    def __init__(self, profile):
        self.take, = (p.parent for p in (profile/"User/Saved/Films").glob("*/closed.txt"))
        with (self.take/"frames.csv").open(newline="",encoding="utf-8-sig") as f:
            rows = list(csv.DictReader(f))
        self.anchor = next(float(r["qpc_s"]) for r in rows if r["place"] == "1")
        self.clock = [float(r["qpc_s"])-self.anchor for r in rows]
        self.frames = [int(r["frame"]) for r in rows]
        if any(a>=b for a,b in zip(self.clock,self.clock[1:])):
            raise ValueError(f"Non-monotone clock in {profile}")

    def read(self, seconds):
        i = max(0,bisect.bisect_right(self.clock,seconds)-1)
        n = self.frames[i]
        image = cv2.imread(str(self.take/"Frames"/f"{n:06d}.jpg"))
        if image is None:
            raise FileNotFoundError(f"{self.take} frame {n}")
        return n, cv2.resize(image,(800,450),interpolation=cv2.INTER_AREA)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix",type=Path,help="Path prefix of BoardRear, BoardEyes, BoardLeft and BoardRight")
    parser.add_argument("movie",type=Path)
    args = parser.parse_args()
    cv2.setNumThreads(1)
    names = ["Rear","Eyes","Left","Right"]
    views = [View(args.prefix.with_name(args.prefix.name+"Board"+name)) for name in names]
    start = max(v.clock[0] for v in views)
    end = min(v.clock[-1] for v in views)
    frames = math.floor((end-start)*60)+1
    movie = args.movie
    temp = movie.with_suffix(".encoding.mp4")
    index = movie.with_suffix(".frames.csv")
    for p in [movie,temp,index]:
        if p.exists():
            raise FileExistsError(p)
    cmd = ["ffmpeg","-hide_banner","-nostdin","-loglevel","error","-n","-f","rawvideo",
           "-pix_fmt","bgr24","-s","1600x900","-r","60","-i","pipe:0","-an","-filter_threads","1",
           "-c:v","libx264","-preset","veryfast","-threads","2","-crf","18","-pix_fmt","yuv420p",
           "-movflags","+faststart",str(temp)]
    with index.open("x",newline="",encoding="utf-8") as f, subprocess.Popen(cmd,stdin=subprocess.PIPE) as proc:
        writer = csv.writer(f)
        writer.writerow(["output_frame","relative_to_first_step_s",*names])
        for i in range(frames):
            t = start+i/60
            ids, images = zip(*(view.read(t) for view in views))
            row = np.vstack((np.hstack(images[:2]),np.hstack(images[2:])))
            proc.stdin.write(row.tobytes())
            writer.writerow([i,round(t,6),*ids])
        proc.stdin.close()
        if proc.wait():
            raise RuntimeError("Boarding encode failed")
    os.replace(temp,movie)
    metadata = dict(views=names,first_step_output_s=-start,frames=frames,seconds=frames/60,
                    layout="top left, top right, bottom left, bottom right",audio=False)
    movie.with_suffix(".json").write_text(json.dumps(metadata,indent=2)+"\n",encoding="utf-8")
    print(metadata)


if __name__ == "__main__":
    main()
