"""Read UE's RHI-backed GPUTime and wall-clock FrameTime from real 1080p playtest captures."""
import argparse
import csv
import gzip
import json
import math
from pathlib import Path

import numpy as np


SCENES = ("approach", "street", "interior", "streaming", "escape", "docking")


def distribution(values):
    p50, p95, p99 = np.percentile(values, [50, 95, 99])
    return {
        "frames": len(values), "median_ms": round(float(p50), 4), "p95_ms": round(float(p95), 4),
        "p99_ms": round(float(p99), 4), "max_ms": round(max(values), 4),
        "frames_over_16_67ms": sum(v > 1000 / 60 for v in values),
        "frames_over_33_33ms": sum(v > 1000 / 30 for v in values),
        "first_peak_frame_1based": 1 + values.index(max(values)),
    }


def read_trace(trace, samples=None):
    opener = gzip.open if trace.suffix.lower() == ".gz" else open
    gpu, wall, metadata = [], [], {}
    with opener(trace, "rt", encoding="utf-8-sig", newline="") as source:
        rows = csv.reader(source)
        header = next(rows)
        gpu_index, frame_index = header.index("GPUTime"), header.index("FrameTime")
        for row in rows:
            if not row:
                continue
            if row[0].startswith("["):
                metadata.update({row[i].strip("[]").casefold(): row[i + 1] for i in range(0, len(row) - 1, 2)})
                continue
            # CSVProfiler writes a second, extended header for counters registered mid-capture.
            if row[frame_index] == "FrameTime" and row[gpu_index] == "GPUTime":
                continue
            frame = float(row[frame_index])
            if not math.isfinite(frame) or frame <= 0:
                continue
            wall.append(frame)
            sample = float(row[gpu_index])
            if math.isfinite(sample) and sample > 0:
                gpu.append(sample)
    if len(gpu) < 50 or len(gpu) / len(wall) < .98:
        raise ValueError(f"GPU hardware timings missing in {trace}: {len(gpu)} of {len(wall)} rows")
    if (metadata.get("systemresolution.resx"), metadata.get("systemresolution.resy")) != ("1920", "1080"):
        raise ValueError(f"Unexpected render resolution in {trace}")
    if metadata.get("config") != "Development" or metadata.get("rhiname", "").upper() != "D3D12":
        raise ValueError(f"Unexpected executable configuration or RHI in {trace}")
    hardware = {k: metadata.get(k) for k in ("gpu", "gpudriver", "cpu", "rhiname", "rhifeaturelevel",
                                               "shaderplatform", "buildversion", "config", "deviceprofile")}
    if samples is not None:
        samples.update(gpu_time=gpu, frame_time=wall)
    return {
        "hardware": hardware, "gpu_time": distribution(gpu), "frame_time": distribution(wall),
        "unavailable_gpu_samples": len(wall) - len(gpu), "duration_s": round(sum(wall) / 1000, 4),
        "end_to_end_fps": round(len(wall) * 1000 / sum(wall), 2),
    }


def route_motion(route):
    scene, before, after = route["scene"], route["before"], route["after"]
    if scene == "interior":
        return {"frame": "station interior", "walk_distance_m": math.dist(before["walker_m"], after["walker_m"])}
    if scene == "docking":
        return {"frame": "station berth", "start_offset_m": math.dist(before["berth_m"], (0, 0, 0)),
                "end_offset_m": math.dist(after["berth_m"], (0, 0, 0)),
                "start_access": before["access"], "end_access": after["access"]}
    if scene == "escape":
        return {"frame": "surface to inertial", "start_height_m": before["height_m"], "end_height_m": after["height_m"],
                "start_drive": before["drive"], "end_drive": after["drive"]}
    motion = {"frame": before["body"], "surface_displacement_m": route["route"]["surface_displacement_m"]}
    if before["flying"]:
        motion.update(start_height_m=before["height_m"], end_height_m=after["height_m"])
    return motion


def collect(profiles, output):
    result, raw = {}, {}
    for profile in profiles:
        for scene in SCENES:
            directory = profile / scene
            receipt = directory / "frame-times.json"
            if not receipt.is_file():
                continue
            route = json.loads(receipt.read_text(encoding="utf-8"))
            if route["scene"] != scene or not route["route"]["valid"]:
                continue
            trace = directory / route["trace"]
            raw[scene] = {}
            data = read_trace(trace, raw[scene])
            data.update({"trace": str(trace.resolve()), "route_evidence": str(receipt.resolve()),
                         "package": route["package"], "before": route["before"], "after": route["after"],
                         "route": {"valid": True, **route_motion(route)}, "controls": route["controls_or_maneuver"]})
            result[scene] = data
    missing = [s for s in SCENES if s not in result]
    if missing:
        raise ValueError(f"No validated native GPU trace for {', '.join(missing)}")
    hardware = result[SCENES[0]]["hardware"]
    if any(scene["hardware"] != hardware for scene in result.values()):
        raise ValueError("Routes used different hardware or render configurations")
    package = Path(result[SCENES[0]]["package"]).resolve()
    if any(Path(scene["package"]).resolve() != package for scene in result.values()):
        raise ValueError("Routes used different executable paths")
    output.parent.mkdir(parents=True, exist_ok=True)
    pooled = {metric: [value for scene in SCENES for value in raw[scene][metric]] for metric in ("gpu_time", "frame_time")}
    elapsed_ms = sum(pooled["frame_time"])
    aggregate = {key: distribution(values) for key, values in pooled.items()}
    aggregate.update(duration_s=round(elapsed_ms / 1000, 4), end_to_end_fps=round(len(pooled["frame_time"]) * 1000 / elapsed_ms, 2))
    data = {"resolution": [1920, 1080], "counter": "GPUTime", "unit": "ms", "hardware": hardware,
            "package": str(package),
            "settings": "VSync off, uncapped, dynamic resolution off, screen percentage 100",
            "all_measured_frames": aggregate,
            "scenes": {key: result[key] for key in SCENES}}
    output.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
    for scene in SCENES:
        g = result[scene]["gpu_time"]
        print(f"{scene:10} {g['frames']:5d} GPU median {g['median_ms']:.3f} ms  p95 {g['p95_ms']:.3f}  p99 {g['p99_ms']:.3f}  max {g['max_ms']:.3f}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("profiles", nargs="+", type=Path, help="Capture directories in ascending retry order")
    args = parser.parse_args()
    collect(args.profiles, args.output)
