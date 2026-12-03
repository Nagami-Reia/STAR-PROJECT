"""Decode the local handover and check every mapped frame against its capture clock."""

import argparse
import csv
import json
import re
import subprocess
from fractions import Fraction
from pathlib import Path


def check_map(movie, profile, count, fps):
    meta = json.loads(movie.with_suffix(".json").read_text(encoding="utf-8-sig"))
    take, = (p.parent for p in (profile/"User/Saved/Films").glob("*/closed.txt"))
    with (take/"frames.csv").open(newline="", encoding="utf-8-sig") as stream:
        clock = [(int(r["frame"]),float(r["qpc_s"]),float(r["epoch_s"])) for r in csv.DictReader(stream)]
    if len(clock) != meta["rendered"] + meta.get("capture_readback_prefix",0):
        raise ValueError(f"{movie.name} capture length")
    prev = -1
    repeats = 0
    mapped = 0
    with movie.with_suffix(".frames.csv").open(newline="", encoding="utf-8-sig") as stream:
        for row in csv.DictReader(stream):
            i = int(row["source_frame"])
            if (i < prev or clock[i][0] != i or int(row["output_frame"]) != mapped
                    or abs(float(row["output_s"])-mapped/fps) > 1e-5
                    or abs(float(row["source_qpc_s"])-clock[i][1]) > 1e-5
                    or abs(float(row["source_epoch_s"])-clock[i][2]) > 1e-4):
                raise ValueError(f"{movie.name} clock mismatch at output {mapped}")
            repeats += i == prev
            prev = i
            mapped += 1
    if mapped != count or mapped != meta["encoded"] or repeats != meta["repeat_slots"]:
        raise ValueError(f"{movie.name} frame count or repeats")
    return dict(mapped=mapped, repeats=repeats, native=len(clock))


def check(movie):
    streams = json.loads(subprocess.check_output(
        ["ffprobe","-v","error","-show_streams","-of","json",str(movie)]))["streams"]
    video, = [s for s in streams if s["codec_type"]=="video"]
    audio = [s for s in streams if s["codec_type"]=="audio"]
    fps = float(Fraction(video["avg_frame_rate"]))
    if video["codec_name"]!="h264" or bool(audio)!=(movie.stem!="Boarding"):
        raise ValueError(f"{movie.name} streams")
    if audio and (audio[0]["codec_name"]!="aac" or abs(float(video["duration"])-float(audio[0]["duration"]))>.12):
        raise ValueError(f"{movie.name} audio timing")
    process = subprocess.run(["ffmpeg","-hide_banner","-nostdin","-nostats","-xerror",
        "-progress","pipe:1","-threads","1","-filter_threads","1","-i",str(movie),
        "-map","0:v:0","-map","0:a?","-fps_mode","passthrough",
        *(["-af","volumedetect"] if audio else []),"-f","null","-"],capture_output=True,
        text=True,errors="replace")
    if process.returncode:
        raise RuntimeError(process.stderr[-1200:])
    frames = int(re.findall(r"^frame=(\d+)",process.stdout,re.M)[-1])
    if frames != int(video["nb_frames"]):
        raise ValueError(f"{movie.name} incomplete decode")
    levels = re.findall(r"max_volume: ([-.0-9]+) dB",process.stderr)
    if audio and (not levels or float(levels[-1]) < -80.):
        raise ValueError(f"{movie.name} no audible signal")
    return dict(width=video["width"],height=video["height"],fps=fps,frames=frames,
                seconds=float(video["duration"]),audio_peak_db=float(levels[-1]) if levels else None)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive",type=Path)
    parser.add_argument("profiles",type=Path,help="Common evidence prefix such as Build/Evidence/Air28")
    parser.add_argument("out",type=Path)
    args = parser.parse_args()
    report = {}
    for title, suffix in [("AirCover","Sortie"),("ManualFlight","Manual"),("Boarding",None),
                          ("Countermeasures",None),("MorningFlight","Journey")]:
        movie = args.archive/(title+".mp4")
        info = check(movie)
        if suffix:
            profile = args.profiles.with_name(args.profiles.name+suffix)
            info.update(check_map(movie,profile,info["frames"],info["fps"]))
        report[title] = info
        print(title,info,flush=True)
    args.out.parent.mkdir(parents=True,exist_ok=True)
    args.out.write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")


if __name__ == "__main__":
    main()
