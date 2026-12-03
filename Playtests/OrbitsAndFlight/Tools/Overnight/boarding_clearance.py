"""Check measured tread clearance separately from the animation's stance flag."""

import argparse
import csv
import json
from math import dist, isfinite
from pathlib import Path


def clearance(row, side):
    gap = float(row["gap_cm_" + side])
    if row["surface_" + side] == "0" or gap == 999 or not isfinite(gap):
        return None
    return gap


def boot(row, side):
    return tuple(float(row[f"boot_local_{side}_{a}"]) for a in "xyz")


def inspect(rows):
    total = missing = airborne = unplanted = bad_stance = without_contact = 0
    marker_changes = 0
    worst = slip = None
    previous = None
    intervals = []
    for row in rows:
        if row["place"] != "1":
            previous = None
            continue
        total += 1
        frame = int(row["frame"])
        gaps = {s: clearance(row, s) for s in "lr"}
        measured = [g for g in gaps.values() if g is not None]
        planted = [s for s in "lr" if row["stance_" + s] == "1"]
        unplanted += not planted
        missing += not measured
        bad_stance += any(gaps[s] is None or abs(gaps[s]) > 3 for s in planted)
        airborne += len(measured) == 2 and min(measured) > 3
        nearest = min(map(abs, measured), default=None)
        if nearest is not None and (worst is None or nearest > worst["cm"]):
            worst = dict(frame=frame, cm=nearest, gaps=gaps)
        if nearest is None or nearest > 3:
            without_contact += 1
            if intervals and intervals[-1][1] == frame - 1:
                intervals[-1][1] = frame
            else:
                intervals.append([frame, frame])
        for side in planted:
            if (previous is None or previous["stance_" + side] != "1"
                    or int(previous["frame"]) + 1 != frame
                    or previous["surface_" + side] != row["surface_" + side]
                    or gaps[side] is None or clearance(previous, side) is None):
                continue
            # A heel-to-toe transfer changes the sampled point even with a stationary boot.
            if previous["anchor_" + side] != row["anchor_" + side]:
                marker_changes += 1
                continue
            step = dist(boot(previous, side), boot(row, side))
            if slip is None or step > slip["cm"]:
                slip = dict(frame=frame, side=side, cm=round(step, 4))
        previous = row
    if not total:
        raise ValueError("No boarding frames")
    return dict(frames=total, neither_probe_hit=missing, no_stance_flag=unplanted,
                planted_missing_or_outside_3cm=bad_stance, both_measured_above_3cm=airborne,
                neither_measured_within_3cm=without_contact, affected_frames=intervals,
                worst_nearest=worst, heel_toe_switches=marker_changes, max_same_marker_planted_step=slip)


def check_detector():
    first = dict(place="1", frame="0", surface_l="1", surface_r="1", anchor_l="0", anchor_r="0",
                 gap_cm_l="0", gap_cm_r="8", stance_l="1", stance_r="0")
    first.update({f"boot_local_{s}_{a}": "0" for s in "lr" for a in "xyz"})
    test = inspect([first, dict(first, frame="1", gap_cm_l="6", boot_local_l_x="11"),
                    dict(first, frame="2", gap_cm_l="-7", stance_l="0"),
                    dict(first, frame="3", gap_cm_l="999", surface_r="0"),
                    dict(first, frame="4"), dict(first, frame="5", anchor_l="1", boot_local_l_x="15")])
    if not (test["neither_probe_hit"] == test["both_measured_above_3cm"] == test["no_stance_flag"] == 1
            and test["affected_frames"] == [[1, 3]] and test["planted_missing_or_outside_3cm"] == 2
            and test["heel_toe_switches"] == 1 and test["max_same_marker_planted_step"]["cm"] == 11):
        raise RuntimeError("Failed clearance controls")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("take", type=Path)
    parser.add_argument("report", type=Path)
    args = parser.parse_args()
    check_detector()
    with (args.take / "frames.csv").open(encoding="utf-8-sig", newline="") as f:
        result = inspect(csv.DictReader(f))
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(args.report, result["neither_measured_within_3cm"], "/", result["frames"])


if __name__ == "__main__":
    main()
