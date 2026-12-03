"""Photograph an installed flight rig in a packaged game and register its depth masks to the original plate."""
import argparse
import csv
import json
import os
from pathlib import Path
import sys
import time

import cv2
import numpy as np
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT.parent / "Production/Playtest"))
from native_play import Game
from journal_lifecycle import seed

CALIBRATION = json.loads((ROOT / "ArtSource/Fleet/calibration.json").read_text())
REFERENCE = ROOT / "Build/OvernightWork/Fleet"


def flight(args):
    os.environ.update(STAR_PLAYTEST_ARCHIVE=args.archive, STAR_PLAYTEST_FRAME_TRACE="1",
                      STAR_PLAYTEST_RESOLUTION="1280x720", STAR_PLAYTEST_MAXFPS="60")
    game = Game("CrewDevelopment", args.profile)
    seed(game, None)
    folder = game.data / "User/Saved/Inspection/FleetPlates" / args.rig
    try:
        game.start(diagnostics="survey.Inspect 1,survey.InspectPlate 1")
        game.press("F2")
        game.press("2")
        for _ in range(list(CALIBRATION).index(args.rig)):
            game.press("R")
        game.press("ENTER")
        game.press("G")
        time.sleep(1.15)
        log = game.state()["PortFlight"]
        if not log.get("bGearDown", False):
            game.press("B")
        time.sleep(1.9)
        game.press("F2")
        game.capture("held-airframe")
        game.press("F6")
        deadline = time.monotonic() + 45.
        while time.monotonic() < deadline:
            if (folder / "complete.txt").is_file():
                return folder
            if (folder / "failed.txt").is_file():
                raise RuntimeError((folder / "camera.csv").read_text(encoding="utf-8-sig"))
            time.sleep(.20)
        raise TimeoutError(str(folder))
    finally:
        if game.window():
            game.quit()


def compare(rig, folder, out):
    with (folder / "camera.csv").open(encoding="utf-8-sig", newline="") as source:
        rows = list(csv.reader(source))
    meta = {row[0]:row[1] for row in rows if len(row)>=2 and row[0] in ("rig","width_cm","pixels","engine_frame","gear")}
    length, width, height = CALIBRATION[rig]["dimensions_m"]
    image_width = float(meta["width_cm"]) / 100.
    pixels = int(meta["pixels"])
    result = {"rig":rig, "width_m":image_width, "renderer_pixels":pixels,
              "parts":sum(bool(row) and row[0]=="part" for row in rows), "gear_travel":float(meta["gear"]), "views":{}}
    page = Image.new("RGB", (1350, 835), (26,30,32))
    draw = ImageDraw.Draw(page)
    for column, (view, extent) in enumerate([("top",(length,width)), ("side",(length,height)), ("front",(width,height))]):
        plate = np.asarray(Image.open(REFERENCE / f"{rig}_{view}.png").convert("RGBA"))
        ny, nx = plate.shape[:2]
        left, top = max(4,round(nx*.025)), max(4,round(ny*.025))
        reference = np.pad(plate[:,:,3] > 127, ((top,top),(left,left)))
        yy, xx = np.indices(reference.shape, dtype=np.float32)
        origin_x = CALIBRATION[rig]["front_centre"] if view=="front" else .5
        mx = ((xx-left)/(nx-1)-origin_x)*extent[0]
        my = ((yy-top)/(ny-1)-.5)*extent[1]
        mapx, mapy = ((v/image_width+.5)*pixels-.5 for v in (mx,my))
        depth = cv2.imread(str(folder / f"{view}-depth.png"),cv2.IMREAD_GRAYSCALE)
        actual = cv2.remap(depth, mapx, mapy, cv2.INTER_NEAREST)>127
        common = reference & actual
        score = float(common.sum()/(reference|actual).sum())
        result["views"][view]={"iou":score,"shared_pixels":int(common.sum()),"union_pixels":int((reference|actual).sum())}
        swatch = np.full((*reference.shape,3),26,np.uint8)
        swatch[common]=(172,185,177);swatch[reference & ~actual]=(241,167,70);swatch[actual & ~reference]=(76,162,218)
        painted = np.array(Image.open(folder/f"{view}-paint.png").convert("RGB"))
        colour = cv2.remap(painted, mapx, mapy, cv2.INTER_LINEAR)
        raw = Image.fromarray(plate)
        neutral = Image.new("RGB",raw.size,(33,38,40));neutral.paste(raw,mask=raw.getchannel("A"))
        for row, pic in enumerate([neutral,Image.fromarray(colour),Image.fromarray(swatch)]):
            pic.thumbnail((435,230),Image.Resampling.LANCZOS)
            page.paste(pic,(450*column+(450-pic.width)//2,53+row*245+(230-pic.height)//2))
        draw.text((450*column+14,15),f"{rig}    {view}    {score:.4f} IoU",fill=(239,239,226))
    draw.text((13,799),"Top: original plate    Middle: packaged orthographic camera    Bottom: shared outline / orange reference / blue game",fill=(225,226,214))
    out.mkdir(parents=True,exist_ok=True)
    page.save(out/f"{rig}.jpg",quality=94)
    (out/f"{rig}.json").write_text(json.dumps(result,indent=2)+"\n")
    print(json.dumps(result),flush=True)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("archive");p.add_argument("profile");p.add_argument("rig",choices=CALIBRATION)
    p.add_argument("--existing",type=Path)
    args=p.parse_args()
    folder=args.existing or flight(args)
    compare(args.rig,folder,ROOT/"Build/Evidence/OvernightNativeFleet")
