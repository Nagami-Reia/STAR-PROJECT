"""Repeat the same Meridian climb and hatch operation from a saved position."""
from pathlib import Path
import json
import os
import argparse
import shutil
import sys
import time

root = Path.cwd()
ev = root / "Build/Evidence"
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("archive", help="Packaged directory name below Build/Overnight")
parser.add_argument("prefix", help="New evidence prefix, for example Air31")
parser.add_argument("view", choices=["Rear","Eyes","Left","Right","Start"])
parser.add_argument("--checkpoint", type=Path)
args = parser.parse_args()
archive, view = args.archive, args.view
label = args.prefix + "Board" + view
if (ev/label).exists():
    raise FileExistsError(ev/label)
os.environ.update(STAR_PLAYTEST_ARCHIVE="Overnight/" + archive, STAR_PLAYTEST_RESOLUTION="960x540",
                  STAR_PLAYTEST_MAXFPS="65", STAR_PLAYTEST_FRAME_TRACE="1",
                  STAR_PLAYTEST_DESKTOP=label, STAR_PLAYTEST_AUDIO="0")
sys.path[:0] = [str(root / "Tools/Overnight"), str(root / "Tools"), str(root.parent / "Production/Playtest")]
from PlayCrewRoute import CrewRoute, crew, ground_xy, place
from journal_lifecycle import seed
from native_play import Game

game = Game("CrewDevelopment", label)
snapshot = args.checkpoint or (game.data/"checkpoint" if view=="Start" else ev/"Air25BoardStart/checkpoint")
if view != "Start":
    seed(game, snapshot)
elif game.saves():
    raise FileExistsError(game.data)
route = CrewRoute(game)
held = False
try:
    game.start(diagnostics="survey.Film 1")
    if view == "Start":
        x, y = ground_xy(game.state())
        if y < 465:
            bypass = -1030 if x < 0 else 1030
            route.walk((bypass, y), tolerance=26)
            route.walk((bypass, 530), tolerance=23)
        route.walk((87.5, 524), tolerance=18)
        route.face(-90)
        state = game.state()
        assert place(state) == "Ground"
        snapshot.mkdir()
        for save in game.saves():
            shutil.copy2(save, snapshot / save.name)
        print(ground_xy(state), flush=True)
    else:
        state = game.state()
        assert place(state) == "Ground"
        route.face(-90)
        if view == "Eyes":
            game.press("F1")
        if view in ("Left", "Right"):
            game.key("C", True)
            held = True
            game.press(view.upper(), .78)
            game.press("DOWN", .20)
        time.sleep(.45)
        game.press("F7")
        time.sleep(.3)
        game.press("W", 4.55)
        top = game.state()
        print(place(top), crew(top).get("Stair", 0), flush=True)
        assert place(top) == "Stairs" and crew(top).get("Stair", 0) > .97
        game.press("F")
        time.sleep(1.75)
        opened = game.state()
        assert crew(opened).get("Hatch", 0) > .99
        game.press("W", .70)
        inside = game.state()
        print("inward", place(inside), flush=True)
        time.sleep(.28)
        game.press("S", 1.42)
        outside = game.state()
        print("outward", place(outside), flush=True)
        time.sleep(.42)
        (game.data/"crossing.json").write_text(json.dumps(dict(inside=place(inside),outside=place(outside),
            inward=crew(inside),outward=crew(outside)),indent=2))
        game.press("F8")
        time.sleep(.7)
        if place(inside)!="Cabin" or place(outside)!="Stairs":
            raise RuntimeError("The replay did not cross the sill in both directions")
        (game.data/"boarding.json").write_text(json.dumps(dict(archive=archive, view=view,
            start=ground_xy(state).tolist(), top=crew(top), opened=crew(opened)), indent=2))
finally:
    if held:
        game.key("C", False)
    game.quit()
