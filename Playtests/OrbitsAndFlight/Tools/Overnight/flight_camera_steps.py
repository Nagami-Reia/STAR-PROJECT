"""Measure changes in eye distance around each logged change of flight frame."""
import argparse
import csv
import json
import math
from pathlib import Path


def distance(row):
    return math.dist(*(tuple(float(row[obj + "_" + k]) for k in "xyz")
                       for obj in ("eye", "ship"))) / 100.


def transitions(rows):
    # World coordinates can change their reference body here. Compare the
    # eye and ship in the same sample before taking a difference across time.
    frame = [int(r["frame"]) for r in rows]
    t = [float(r["t_s"]) for r in rows]
    radius = [distance(r) for r in rows]
    changes = []
    for i in range(1, len(rows)):
        before, after = rows[i-1]["drive"], rows[i]["drive"]
        if before == after:
            continue
        if t[0] > t[i]-.25 or t[-1] < t[i]+.5:
            raise ValueError(f"Incomplete transition at {frame[i]}")
        window = [j for j in range(1, len(rows)) if abs(t[j]-t[i]) <= .5]
        if any(frame[j] != frame[j-1]+1 or t[j] <= t[j-1] or
               not math.isfinite(radius[j]+radius[j-1]) for j in window):
            raise ValueError(f"Invalid samples near {frame[i]}")
        peak = max(window, key=lambda j: abs(radius[j]-radius[j-1]))
        changes.append(dict(drive=[before, after], frame=frame[i], camera=rows[i]["camera_mode"],
                            interval_s=[round(t[window[0]-1]-t[i],4),round(t[window[-1]]-t[i],4)],
                            longest_interval_ms=round(max(t[j]-t[j-1] for j in window)*1000,3),
                            peak_pair=frame[peak-1:peak+1], peak_m=round(abs(radius[peak]-radius[peak-1]),5),
                            pair_m=[round(v,5) for v in radius[peak-1:peak+1]],
                            end_m=round(radius[window[-1]],5)))
    if not changes:
        raise ValueError("No flight frame change in the recording")
    return changes


def controls():
    rows = []
    for i in range(91):
        row = dict(frame=i,t_s=i/60,drive=int(i>=30),camera_mode=1)
        for axis in "xyz":
            row["eye_"+axis] = row["ship_"+axis] = 5e8 if i>=30 else -4e8
        row["eye_x"] += 2500
        rows.append(row)
    if transitions(rows)[0]["peak_m"] != 0:
        raise RuntimeError("A common translation changed camera distance")
    rows[31]["eye_x"] += 360
    jump = transitions(rows)[0]
    if jump["peak_pair"] != [30,31] or jump["peak_m"] != 3.6:
        raise RuntimeError("Missed the planted camera jump")
    rows.pop(31)
    try:
        transitions(rows)
    except ValueError:
        return
    raise RuntimeError("Accepted a missing sample")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("profiles", nargs="+", type=Path)
    controls()
    for profile in p.parse_args().profiles:
        files = list(profile.glob("User/Saved/Films/*/frames.csv"))
        if len(files) != 1 or not (files[0].parent/"closed.txt").is_file():
            raise ValueError(f"Expected one closed take under {profile}")
        with files[0].open(newline="") as stream:
            result = transitions(list(csv.DictReader(stream)))
        out = profile/"Review"/"flight-camera-steps.json"
        out.parent.mkdir(exist_ok=True)
        out.write_text(json.dumps(result,indent=2)+"\n",encoding="utf-8")
        for event in result:
            print(profile.name, event["frame"], event["peak_pair"], event["peak_m"], event["longest_interval_ms"])
