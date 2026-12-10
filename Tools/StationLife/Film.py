"""Encode every in-game viewport frame against its own hardware-clocked stereo mix."""
import csv
import json
import subprocess
import wave
from pathlib import Path

import numpy as np

root = Path(__file__).resolve().parents[2]
evidence = root / "Build/StationLife/Evidence"
run = evidence / "FinalQA/DockLifeFilm"
frames = sorted((run / "frames").glob("*.jpg"))
assert frames and all(int(p.stem) == n for n, p in enumerate(frames))

def read_rows(path):
    with path.open(encoding="utf-8-sig") as stream:
        return list(csv.DictReader(stream))

timing = read_rows(run / "frame-times.csv")
assert len(timing) == len(frames)
assert all(int(row["frame"]) == i for i, row in enumerate(timing))
instants = [float(r["wall_seconds"]) for r in timing]
assert all(a < b for a, b in zip(instants, instants[1:]))
with wave.open(str(run / "StationMix.wav"), "rb") as wav:
    channels, rate = wav.getnchannels(), wav.getframerate()
    assert wav.getsampwidth() == 2 and channels == 2
    length = wav.getnframes() / rate
    samples = np.frombuffer(wav.readframes(wav.getnframes()), "<i2").reshape(-1, channels)
assert abs(length - instants[-1]) < .4, (length, instants[-1])
levels = []
for second in range(int(length)):
    block = samples[second * rate:(second + 1) * rate].astype(np.float32) / 32768.
    levels.append(float(np.sqrt(np.mean(block * block))))
active = sum(level > .00005 for level in levels)
assert max(levels) > .001 and active > len(levels) * .35, "Missing sustained game audio"

# Timestamp each actual screenshot. Show the first image from time zero and
# hold the final one through the remaining sound buffer on the master device.
instants[0] = 0.
concat = ["ffconcat version 1.0"]
for i, frame in enumerate(frames):
    following = instants[i + 1] if i + 1 < len(frames) else max(length, instants[i] + .001)
    concat.extend([f"file 'frames/{frame.name}'", "option framerate 1000",
                   f"duration {following - instants[i]:.7f}"])
if length - instants[-1] > .002:
    concat.extend([f"file 'frames/{frames[-1].name}'", "option framerate 1000"])
timeline = run / "frames.ffconcat"
timeline.write_text("\n".join(concat) + "\n", encoding="utf-8")
events = [(0., "Dock 01 receiving")]
actions = read_rows(run / "walk.csv")
assert actions[-1]["action"].startswith("8 ") and actions[-1]["zone"] == "0"
for prefix, title in [
        ("0 A22 EAST", "A22E arrivals"), ("0 SHOWER", "Washrooms"),
        ("3 A22E/BED", "Private berths and reading window"),
        ("0 B22 EAST", "B22E shift galley"), ("5 ", "Meal and tray return"),
        ("3 B22E/WINDOW", "Observation gallery"), ("7 0", "Dock 01 return")]:
    match = next((row for row in actions if row["action"].startswith(prefix)), None)
    if match:
        events.append((instants[min(int(match["frame"]), len(frames) - 1)], title))
metadata = [";FFMETADATA1", "title=Meridian Station | Dock 01 residence visit"]
for i, (start, title) in enumerate(events):
    end = events[i + 1][0] if i + 1 < len(events) else length
    metadata.extend(["[CHAPTER]", "TIMEBASE=1/1000", f"START={int(start * 1000)}",
                     f"END={int(end * 1000)}", f"title={title}"])
chapters = run / "chapters.ffmeta"
chapters.write_text("\n".join(metadata) + "\n", encoding="utf-8")
ffmpeg = next((root / "Build/RouteVideoTools/imageio_ffmpeg/binaries").glob("ffmpeg*.exe"))
movie = evidence / "Meridian-Station-Life.mp4"
subprocess.run([str(ffmpeg), "-hide_banner", "-loglevel", "error", "-y", "-safe", "0",
                "-f", "concat", "-i", str(timeline), "-i", str(run / "StationMix.wav"),
                "-f", "ffmetadata", "-i", str(chapters), "-map", "0:v:0", "-map", "1:a:0",
                "-map_metadata", "2", "-map_chapters", "2", "-fps_mode", "vfr", "-enc_time_base", "1:1000",
                "-video_track_timescale", "48000", "-c:v", "libx264", "-threads", "5", "-preset", "fast", "-crf", "18",
                "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "160k",
                "-movflags", "+faststart", str(movie)], check=True)
subprocess.run([str(ffmpeg), "-hide_banner", "-loglevel", "error", "-xerror", "-threads", "3", "-i", str(movie),
                "-map", "0:v:0", "-map", "0:a:0", "-fps_mode:v", "passthrough", "-enc_time_base:v", "demux",
                "-f", "null", "-"], check=True)
(run / "Recording.json").write_text(json.dumps({
    "frames": len(frames), "fps": round(len(frames) / length, 2), "target_fps": 24,
    "timing": "per-frame wall-clock timestamps", "seconds": length, "audio_seconds": length,
    "sample_rate": rate, "channels": channels, "active_audio_seconds": active,
    "peak": max(float(samples.max()), -float(samples.min())) / 32768., "bytes": movie.stat().st_size
}, indent=2), encoding="utf-8")
print(movie, len(frames), length)
