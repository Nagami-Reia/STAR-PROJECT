"""Export successive 1/3 speed cuts from a completed take, including audio and source times."""
import argparse
import bisect
import csv
import os
from pathlib import Path
import subprocess


def encode(take, movie, starts, frames=92):
    if not (take / "closed.txt").is_file():
        raise ValueError("Wait for the capture to close")
    with (take / "frames.csv").open(encoding="utf-8-sig", newline="") as stream:
        rows = [(float(r["t_s"]), int(r["frame"])) for r in csv.DictReader(stream)]
    times = [r[0] for r in rows]
    if any(a >= b for a, b in zip(times, times[1:])):
        raise ValueError("Non-monotone capture clock")
    if not starts or frames < 1 or any(not (times[0] <= t <= times[-1] - frames/72) for t in starts):
        raise ValueError("Cut outside the capture")
    index = movie.with_suffix(".frames.csv")
    temp = movie.with_suffix(".encoding.mp4")
    pending = index.with_suffix(".partial")
    for name in [movie, temp, index, pending]:
        if name.exists():
            raise FileExistsError(name)
    split = "".join(f"[a{i}]" for i in range(len(starts)))
    parts = [f"[1:a]asplit={len(starts)}{split}"]
    for i, t in enumerate(starts):
        parts.append(f"[a{i}]atrim=start={t:.9f}:duration={frames/72:.9f},asetpts=PTS-STARTPTS,"
                     f"atempo=0.5,atempo=0.6666667,apad,atrim=duration={frames/24:.9f}[s{i}]")
    parts.append("".join(f"[s{i}]" for i in range(len(starts))) + f"concat=n={len(starts)}:v=0:a=1[a]")
    cmd = ["ffmpeg", "-hide_banner", "-nostdin", "-loglevel", "error", "-n", "-f", "image2pipe",
           "-framerate", "24", "-vcodec", "mjpeg", "-i", "pipe:0", "-i", str(take/"GameAudio.wav"),
           "-filter_complex", ";".join(parts), "-map", "0:v", "-map", "[a]", "-threads", "2",
           "-c:v", "libx264", "-preset", "veryfast", "-crf", "17", "-pix_fmt", "yuv420p",
           "-fps_mode", "cfr", "-r", "24", "-c:a", "aac", "-b:a", "128k",
           "-movflags", "+faststart", str(temp)]
    with pending.open("x", newline="", encoding="utf-8") as dst, subprocess.Popen(cmd, stdin=subprocess.PIPE) as proc:
        writer = csv.writer(dst)
        writer.writerow(["output_frame", "output_s", "cut", "requested_s", "source_frame", "source_s"])
        for cut, start in enumerate(starts):
            for k in range(frames):
                t = start + k/72
                at, number = rows[bisect.bisect_right(times, t)-1]
                proc.stdin.write((take/"Frames"/f"{number:06}.jpg").read_bytes())
                n = cut*frames + k
                writer.writerow([n, n/24, cut, t, number, at])
        proc.stdin.close()
        if proc.wait():
            raise RuntimeError("Replay encode failed")
    os.replace(pending, index)
    os.replace(temp, movie)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("take", type=Path)
    parser.add_argument("movie", type=Path)
    parser.add_argument("starts", type=float, nargs="+", help="Start times in capture seconds")
    parser.add_argument("--frames", type=int, default=92, help="Output frames per cut at 24 fps")
    args = parser.parse_args()
    encode(args.take, args.movie, args.starts, args.frames)
