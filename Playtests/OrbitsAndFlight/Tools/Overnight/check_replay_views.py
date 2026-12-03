"""Check edited movie clocks and compare each panel to the indicated native image."""
import argparse
import bisect
import csv
import json
from pathlib import Path

import cv2
import numpy as np


def read(path):
    with path.open(encoding="utf-8-sig", newline="") as f:
        return list(csv.DictReader(f))


class Take:
    def __init__(self, path, boarding):
        self.folder, = (p.parent for p in (path/"User/Saved/Films").glob("*/closed.txt"))
        rows = read(self.folder/"frames.csv")
        self.ids = [int(r["frame"]) for r in rows]
        if boarding:
            zero = float(next(r["qpc_s"] for r in rows if r["place"] == "1"))
            self.t = [float(r["qpc_s"])-zero for r in rows]
        else:
            self.t = [float(r["t_s"]) for r in rows]
        if any(a >= b for a, b in zip(self.t, self.t[1:])):
            raise ValueError(f"Invalid native clock in {path}")

    def sample(self, t, n):
        i = bisect.bisect_right(self.t, t)-1
        if i < 0 or self.ids[i] != n:
            raise ValueError(f"Source time {t} does not select frame {n}")
        image = cv2.imread(str(self.folder/"Frames"/f"{n:06d}.jpg"))
        if image is None:
            raise ValueError(f"Missing original {n}")
        return self.t[i], image


def difference(panel, original):
    def small(image):
        return cv2.resize(image, (160,90), interpolation=cv2.INTER_AREA)
    error = float(np.mean(cv2.absdiff(small(panel), small(original))))
    if error > 6:
        raise ValueError(f"Panel differs from source by {error:.2f} channel levels")
    return error


def verify(movie, prefix, boarding):
    views = ["Rear","Eyes","Left","Right"] if boarding else ["Sortie"]
    takes = {v:Take(prefix.with_name(prefix.name+("Board" if boarding else "")+v), boarding) for v in views}
    start = max(t.t[0] for t in takes.values())
    rows = read(movie.with_suffix(".frames.csv"))
    if boarding:
        expected = int((min(t.t[-1] for t in takes.values())-start)*60)+1
        if len(rows) != expected:
            raise ValueError("Incomplete shared interval")
    video = cv2.VideoCapture(str(movie))
    errors = []
    cut = -1
    prev = None
    try:
        if abs(video.get(cv2.CAP_PROP_FPS)-(60 if boarding else 24)) > .001:
            raise ValueError("Unexpected rate")
        for i, row in enumerate(rows):
            ok, image = video.read()
            if not ok or int(row["output_frame"]) != i:
                raise ValueError(f"Missing frame {i}")
            if boarding:
                t = start+i/60
                if image.shape[:2] != (900,1600) or abs(t-float(row["relative_to_first_step_s"])) > 1e-6:
                    raise ValueError(f"Boarding layout or time at {i}")
                for j, view in enumerate(views):
                    _, original = takes[view].sample(t, int(row[view]))
                    x, y = j%2*800, j//2*450
                    errors.append(difference(image[y:y+450,x:x+800], original))
            else:
                t = float(row["requested_s"])
                if int(row["cut"]) == cut+1:
                    cut += 1
                    prev = None
                if (int(row["cut"]) != cut or abs(float(row["output_s"])-i/24) > 1e-6
                        or (prev is not None and abs(t-prev-1/72) > 1e-6)):
                    raise ValueError(f"Replay time at {i}")
                at, original = takes["Sortie"].sample(t, int(row["source_frame"]))
                if abs(at-float(row["source_s"])) > 1e-6:
                    raise ValueError(f"Original time at {i}")
                errors.append(difference(image, original))
                prev = t
        if video.read()[0] or not errors:
            raise ValueError("Movie and index lengths differ")
    finally:
        video.release()
    return dict(frames=len(rows), panels=len(errors), max_mean_rgb_difference=round(max(errors),3))


def controls():
    black = np.zeros((90,160,3), dtype=np.uint8)
    try:
        difference(black, 255-black)
    except ValueError:
        pass
    else:
        raise AssertionError("Replaced panel missed")
    take = Take.__new__(Take)
    take.t, take.ids = [0.,1.], [3,4]
    try:
        take.sample(.25,4)
    except ValueError:
        return
    raise AssertionError("Shifted frame missed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    cv2.setNumThreads(1)
    controls()
    results = {"controls":["replaced panel","shifted frame"]}
    for name, boarding in [("Boarding",True),("Countermeasures",False)]:
        results[name] = verify(args.archive/(name+".mp4"),args.prefix,boarding)
    args.out.parent.mkdir(exist_ok=True,parents=True)
    args.out.write_text(json.dumps(results,indent=2)+"\n",encoding="utf-8")
    print(results)
