"""Measure visible changes at flight transitions on consecutive original frames."""
import argparse
import csv
import json
from pathlib import Path

import numpy as np
from PIL import Image

REGIONS = {"sky": (.22, .20, .78, .37), "panel": (.21, .74, .79, .92)}


def sample(take, n):
    with Image.open(take / "Frames" / f"{n:06d}.jpg") as im:
        w, h = im.size
        return {k: np.asarray(im.crop(tuple(round(a*b) for a, b in zip(rect, (w,h,w,h)))),
                              dtype=float) for k, rect in REGIONS.items()}


def difference(a, b):
    # Compare channels independently. A colour change can leave luminance almost constant.
    return float(np.abs(b-a).mean())


def event(take, n):
    previous = sample(take, n-4)
    values = {k: [] for k in REGIONS}
    for i in range(n-3, n+5):
        current = sample(take, i)
        for key in REGIONS:
            values[key].append(difference(previous[key], current[key]))
        previous = current
    return {key: dict(at_frame=round(val[3], 3), peak=round(max(val), 3),
                      peak_frame=n-3+int(np.argmax(val)),
                      adjacent_steps=[round(x, 3) for x in val]) for key,val in values.items()}


def measure(profile):
    take, = (p.parent for p in (profile/"User/Saved/Films").glob("*/closed.txt"))
    previous = None
    result = {}
    with (take/"frames.csv").open(newline="", encoding="utf-8-sig") as f:
        for row in csv.DictReader(f):
            if previous:
                key = None
                if previous["place"] == "2" and row["place"] == "3":
                    key = "seat"
                if previous["drive"] != row["drive"]:
                    key = "exit" if row["drive"] == "0" else "engage"
                if previous["body"] == "254" and row["body"] == "1":
                    key = "arrival"
                if key and key not in result:
                    n = int(row["frame"])
                    result[key] = dict(frame=n, t_s=float(row["t_s"]), frame_ms=float(row["frame_ms"]),
                                       **event(take,n))
            previous = row
    if not {"engage", "arrival", "exit"} <= result.keys():
        raise ValueError("Missing transfer in " + str(profile))
    out = profile/"Review"
    out.mkdir(exist_ok=True)
    (out/"transition-colour.json").write_text(json.dumps(result, indent=2)+"\n", encoding="utf-8")
    print(profile.name, {k:(v["sky"]["peak"],v["panel"]["peak"]) for k,v in result.items()})


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profiles", nargs="+", type=Path)
    test = np.full((8,8,3), 80., dtype=float)
    if difference(test, test) or difference(test, test + [30.,0.,-30.]) != 20.:
        raise RuntimeError("Failed colour step control")
    for profile in parser.parse_args().profiles:
        measure(profile)
