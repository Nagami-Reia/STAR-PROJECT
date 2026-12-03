"""Photograph the survey launch with the packaged game's player controls."""
import argparse
import math
import time

from PlayCrewRoute import CrewRoute, Game, crew, ground_xy

def pitch(game, target):
    for _ in range(14):
        error = target - game.state().get("Pitch", 0.)
        if abs(error) < 2.2:
            return
        fine = abs(error) < 12.
        key = ("ALT+" if fine else "") + ("UP" if error > 0. else "DOWN")
        game.press(key, max(.06, min(1.7, abs(error) * .94 / (15. if fine else 65.))))
    raise RuntimeError("Camera did not reach its requested elevation")

def walkaround(game, route, x, y, name):
    route.walk((x, y), tolerance=24.)
    feet = ground_xy(game.state())
    route.face(math.degrees(math.atan2(-feet[1], -feet[0])))
    time.sleep(.5)
    game.capture(name)

def photograph(game):
    route = CrewRoute(game)
    if crew(game.state()).get("bShoulder", True):
        game.press("F1")
    x,y=ground_xy(game.state())
    aft=-960. if x<0. else 960.
    route.walk((aft,y),tolerance=26.)
    route.walk((aft,820.),tolerance=26.)
    walkaround(game, route, 1490., 1550., "01-boarding-quarter")
    walkaround(game, route, 840., 1790., "01b-door-side")
    route.walk((585., 510.), tolerance=15.)
    feet = ground_xy(game.state())
    route.face(math.degrees(math.atan2(151.-feet[1], 253.-feet[0])))
    pitch(game, -19.)
    game.capture("01c-landing-unit")
    pitch(game, 0.)
    route.walk((590., 430.), tolerance=20.)
    walkaround(game, route, 1695., 450., "02-nose-and-wings")
    walkaround(game, route, 940., 1550., "03-starboard-wing")
    walkaround(game, route, -1450., 1450., "04-afterdeck")
    route.board()
    game.capture("05-surface-flight-deck")
    game.press("F1")
    game.key("SPACE", True)
    try:
        time.sleep(.35)
        game.capture("06a-departure-gear-down")
        time.sleep(1.25)
        game.press("G")
        time.sleep(.6)
        game.capture("06b-departure-gear-travel")
        time.sleep(.85)
        game.capture("06-lift-jets")
    finally:
        game.key("SPACE", False)
    game.key("SHIFT", True)
    try:
        time.sleep(.8)
        game.capture("07-ignition")
        time.sleep(1.4)
        game.capture("08-powered-flight")
    finally:
        game.key("SHIFT", False)
    game.press("CTRL",1.6)
    game.press("G")
    game.key("ALT",True)
    game.key("CTRL",True)
    try:
        deadline=time.monotonic()+95.
        while not game.state().get("PilotLanded",False):
            if time.monotonic()>deadline:
                raise RuntimeError("Precision descent did not reach the landing surface")
            time.sleep(.3)
    finally:
        game.key("CTRL",False)
        game.key("ALT",False)
    game.capture("09-landing")
    time.sleep(.3)

if __name__ == "__main__":
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("profile")
    args.add_argument("--checkout", default="CrewDevelopment")
    options = args.parse_args()
    game = Game(options.checkout, options.profile)
    try:
        game.start()
        photograph(game)
    finally:
        game.quit()

