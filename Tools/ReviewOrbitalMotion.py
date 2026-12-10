"""Check for brief dark flashes on the sunlit, moving disk of Meridian.

Run the OrbitalMotion game test with -MeridianFrames=<directory>, then pass
that directory here. Pixel positions are reprojected through the mean surface
of Meridian. Requiring both neighbours, including their 3x3 surroundings,
to be brighter suppresses false positives on moving silhouettes.
For cloud-on frames, recheck the rare near-black candidates at cloud height.
Report the original ground-projected counts alongside confirmed dark pulses.
"""
import argparse
import csv
import json
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter


RADIUS_KM = 1500.
VIEWS = ("nadir", "disk", "limb", "arrival")


def luminance(path):
    with Image.open(path) as frame:
        rgb = np.asarray(frame.convert("RGB"), dtype=np.float32)
    return np.rint(rgb @ np.array([.2126, .7152, .0722], np.float32)).astype(np.uint8)


def camera(row):
    def vector(name):
        return [float(row[f"{name}_{axis}"]) for axis in "xyz"]
    basis = [vector(name) for name in ("forward", "right", "up")]
    return np.array(vector("eye"), dtype=np.float32), np.array(basis, dtype=np.float32)


def project(points, camera_frame, focal, width, height):
    eye, axes = camera_frame
    local = (points - eye) @ axes.T
    depth = np.maximum(local[..., 0], .01)
    x = np.rint(width * .5 - .5 + focal * local[..., 1] / depth).astype(int)
    y = np.rint(height * .5 - .5 - focal * local[..., 2] / depth).astype(int)
    inside = (x > 1) & (x < width-2) & (y > 1) & (y < height-2) & (local[..., 0] > 0)
    return np.clip(x, 0, width-1), np.clip(y, 0, height-1), inside


def cloud_parallax(rays, eye, adjacent, cameras, neighbourhoods, focal, width, height, center, ground_reference):
    # A fast approach can move a cloud edge by more than ten pixels relative
    # to its ground. Only dismiss a candidate if BOTH neighbour frames lose the
    # large drop at the SAME physical cloud height and one recovers its dark tone.
    explained = np.zeros(center.shape, dtype=bool)
    b = rays @ eye
    for altitude in (3., 5., 7.):
        radius = RADIUS_KM + altitude
        distance = -b - np.sqrt(np.maximum(0, b*b - (eye @ eye - radius**2)))
        points = eye + distance[:, None]*rays
        valid = distance > 0
        values = []
        for n in adjacent:
            sx, sy, inside = project(points, cameras[n], focal, width, height)
            valid &= inside
            values.append(neighbourhoods[n][sy, sx].astype(np.int16))
        darkest = np.minimum(*values)
        explained |= (valid & (np.maximum(*values) <= center+36) & (darkest <= center+12)
                      & (ground_reference-darkest > 20))
    return explained


def measure(rows, root):
    images = [luminance(root / (row["name"] + ".png")) for row in rows]
    h, w = images[0].shape
    y, x = np.mgrid[3:h-3:3, 3:w-3:3]
    focal = .5*w / np.tan(np.deg2rad(.5*float(rows[0]["fov"])))
    view = np.stack([np.ones_like(x), (x+.5-w*.5)/focal, -(y+.5-h*.5)/focal], axis=-1).astype(np.float32)
    view /= np.linalg.norm(view, axis=-1, keepdims=True)
    cameras = [camera(row) for row in rows]
    darkest_neighbours = [np.asarray(Image.fromarray(a).filter(ImageFilter.MinFilter(3))) for a in images]
    samples = black_samples = two_frame_black_samples = 0
    raw_black = [0, 0]
    clouds_on = rows[0]["name"].startswith("live_")
    pulse_fractions, p99_drops = [], []
    for i in range(1, len(rows)-1):
        eye, basis = cameras[i]
        ray = view @ basis
        b = ray @ eye
        determinant = b*b - (eye @ eye - RADIUS_KM**2)
        distance = -b - np.sqrt(np.maximum(0, determinant))
        point = eye + distance[..., None]*ray
        # At the limb, the true relief can lie several pixels from the reference sphere.
        disk = (determinant > 0) & (distance > 0) & ((-ray*point).sum(axis=-1) > RADIUS_KM*.22)
        for span in (1, 2):
            if i < span or i+span >= len(rows):
                continue
            valid = disk.copy()
            neighbours = []
            for n in (i-span, i+span):
                sx, sy, inside = project(point, cameras[n], focal, w, h)
                valid &= inside
                neighbours.append(darkest_neighbours[n][sy, sx])
            reference = np.minimum(*neighbours).astype(float)
            valid &= reference > 40
            if not valid.any():
                raise ValueError("No illuminated ground for " + rows[i]["name"])
            center = images[i][y, x][valid]
            drop = reference[valid] - center
            suspicious = (center < 28) & (drop > 36)
            black = int(suspicious.sum())
            raw_black[span-1] += black
            if clouds_on and black:
                explained = cloud_parallax(ray[valid][suspicious], eye, (i-span, i+span), cameras,
                                           darkest_neighbours, focal, w, h, center[suspicious].astype(np.int16),
                                           reference[valid][suspicious])
                black -= int(explained.sum())
            if span == 2:
                two_frame_black_samples += black
            else:
                samples += int(valid.sum())
                black_samples += black
                pulse_fractions.append(float((drop > 30).mean()))
                p99_drops.append(float(np.percentile(drop, 99)))
    worst = int(np.argmax(pulse_fractions))
    return {
        "tested_triplets": len(pulse_fractions),
        "samples": samples,
        "ground_projected_black_samples": raw_black[0],
        "ground_projected_two_frame_black_samples": raw_black[1],
        "black_samples": black_samples,
        "two_frame_black_samples": two_frame_black_samples,
        "peak_dark_pulse_fraction": round(pulse_fractions[worst], 6),
        "peak_frame": rows[worst+1]["name"],
        "worst_frame_p99_luma_drop": round(max(p99_drops), 2),
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("frames", type=Path)
    parser.add_argument("--check", action="store_true", help="Fail on near-black impulses or broad one-frame darkening")
    args = parser.parse_args()
    with (args.frames / "track.csv").open(encoding="utf-8-sig") as f:
        track = list(csv.DictReader(f))
    results = {}
    for setting in ("live", "clear"):
        for view in VIEWS:
            key = f"{setting}_{view}"
            rows = [r for r in track if r["name"].startswith(key + "_")]
            if [r["name"] for r in rows] != [f"{key}_{i:02d}" for i in range(48)]:
                raise ValueError("Incomplete or unordered track " + key)
            results[key] = measure(rows, args.frames)
    print(json.dumps(results, indent=2))
    if args.check:
        for key, metrics in results.items():
            if metrics["black_samples"] or metrics["two_frame_black_samples"] or metrics["peak_dark_pulse_fraction"] > .005:
                raise SystemExit(f"Review abrupt darkening in {key} (peak at {metrics['peak_frame']})")
