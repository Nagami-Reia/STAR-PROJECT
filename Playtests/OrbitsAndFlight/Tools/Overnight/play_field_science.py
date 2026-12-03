"""Fly the cold-chain and shelf surveys through normal Windows input and copied field journals."""
import argparse
import json
import os
import time
from pathlib import Path

from play_port_flights import Game, ROOT, checkpoint, phase, seed


def run(args):
    os.environ.update(STAR_PLAYTEST_ARCHIVE=args.archive, STAR_PLAYTEST_FRAME_TRACE="1", STAR_PLAYTEST_AUDIO="1")
    game = Game("CrewDevelopment", args.profile)
    name = args.world
    cold = name == "Rime"
    mission = "ColdChain" if cold else "ShelfSurvey"
    bit = 8 if cold else 16
    source = ROOT/f"Build/Evidence/{name}ReturnShipping03/{name}-before-decision-slot0.sav"
    copied = seed(game, source)
    evidence = game.data
    phases = set()
    failed = False
    restored = False
    restart = None
    maximum_k = 125.5
    heat_loss = None

    def sample(tag):
        state = game.state()
        f = state.get("PortFlight", {})
        receipt = dict(event=tag, wall_time=time.time(), generation=state.get("Generation"), flight=f)
        with (evidence/"field-flight.jsonl").open("a", encoding="utf8") as output:
            output.write(json.dumps(receipt)+"\n")
        return f

    def capture(stem):
        game.capture(stem)
        print(stem, flush=True)

    def restart_in_flight():
        game.key("E", False)
        sample("before exiting")
        game.quit()
        stored = max((checkpoint(p) for p in game.saves()), key=lambda s: s["Generation"])["PortFlight"]
        game.start(diagnostics="survey.Film 1")
        fresh = sample("after opening")
        if phase(fresh) != "Flying" or fresh.get("Leg", 0) != stored.get("Leg", 0):
            raise RuntimeError("The field job did not reopen on the saved leg")
        old_s, new_s = stored.get("Samples", {}), fresh.get("Samples", {})
        dt = fresh.get("Seconds", 0.)-stored.get("Seconds", 0.)
        if not 0. <= dt < 6. or old_s.get("bCooler", False) != new_s.get("bCooler", False):
            raise RuntimeError("Clock or cooler state changed on reopening")
        if (old_s.get("SoundingsM", []) != new_s.get("SoundingsM", []) or
                abs(new_s.get("CoreK", 125.5)-old_s.get("CoreK", 125.5)) > .4*dt+.001 or
                not -.001 <= stored["FuelKg"]-fresh["FuelKg"] <= 15.*dt+.01):
            raise RuntimeError("Recorded readings, core or propellant fell outside the elapsed time")
        return dict(seconds_elapsed=dt, stored=stored, reopened=fresh)

    try:
        game.start(diagnostics="survey.Film 1")
        if phase(sample("at the district")) != "Off":
            raise RuntimeError("A dispatch was already active")
        game.press("F2")
        game.press("1")
        f = sample("field desk")
        if phase(f) != "Dispatch" or not f.get("Contract", "").endswith(mission):
            raise RuntimeError("Wrong dispatch desk: "+json.dumps(f))
        capture("00-dispatch")
        if args.film:
            game.press("F7")
            time.sleep(.8)
        game.press("ENTER")
        game.key("E", True)
        start = time.monotonic()
        while time.monotonic()-start < 280.:
            f = sample("flying")
            s = f.get("Samples", {})
            leg = f.get("Leg", 0)
            maximum_k = max(maximum_k, s.get("CoreK", 125.5))
            if phase(f) == "Safe":
                break
            if phase(f) == "Missed":
                if not args.fail or failed:
                    raise RuntimeError("Unexpected failed dispatch: "+json.dumps(f))
                capture("05-missed")
                heat_loss = s
                game.key("E", False)
                game.press("ENTER")
                retry = sample("last field checkpoint")
                if phase(retry) != "Flying" or retry.get("Leg", 0) != leg:
                    raise RuntimeError("The last field checkpoint was lost")
                fresh = retry.get("Samples", {})
                if abs(fresh.get("CoreK", 125.5)-s.get("CheckpointK", 125.5)) > .4 or (not cold and len(fresh.get("SoundingsM", [])) != 2):
                    raise RuntimeError("The field checkpoint did not restore the instrument")
                failed = True
                game.key("E", True)
                continue
            if phase(f) != "Flying":
                raise RuntimeError("Lost field operation: "+json.dumps(f))
            if leg not in phases:
                phases.add(leg)
                capture("0"+str(leg+1)+"-leg")
            if args.reload and not restored and leg == 1 and f.get("LegSeconds", 0.) > 5.:
                restart = restart_in_flight()
                restored = True
                game.key("E", True)
                continue
            if cold and leg > 0:
                if args.fail and not failed:
                    game.key("E", False)
                elif not s.get("bCooler", False):
                    game.press("R")
            if not cold and len(s.get("SoundingsM", [])) == 3:
                capture("04-both-shelves")
                game.press("2" if args.fail and not failed else "1")
            time.sleep(.48)
        else:
            raise TimeoutError("Field dispatch timed out: "+json.dumps(f))
        if set(phases) != {0, 1, 2} or (args.fail and not failed) or (args.reload and not restored):
            raise RuntimeError("The field route did not exercise the requested checkpoints")
        game.key("E", False)
        capture("06-debrief")
        last = sample("scientific debrief")
        if not last.get("Completed", 0) & bit:
            raise RuntimeError("Field dispatch omitted the persistent outcome")
        if args.film:
            time.sleep(2.4)
        game.press("ENTER")
        time.sleep(.85)
        if args.film:
            game.press("F8")
            time.sleep(1.2)
        if phase(sample("back in district")) != "Off":
            raise RuntimeError("Return to the survey failed")
        game.quit()
        game.start()
        reopened = sample("persistent cargo after restart")
        if phase(reopened) != "Off" or not reopened.get("Completed", 0) & bit:
            raise RuntimeError("The permanent district outcome was lost")
        capture("07-reopened")
        summary = dict(world=name, mission=mission, seconds=last["Seconds"], sensor=last.get("Samples", {}),
                       max_temperature_k=maximum_k, fuel_left_kg=last["FuelKg"], failed_and_retried=failed,
                       loss_readings=heat_loss, reopened_in_flight=restored, restart=restart,
                       reopened_after_outcome=True, completed_bits=reopened["Completed"], seed=copied)
        (evidence/"result.json").write_text(json.dumps(summary, indent=2), encoding="utf8")
        print(json.dumps({k:v for k,v in summary.items() if k not in ("restart","seed")}), flush=True)
    finally:
        if game.window():
            game.key("E", False)
            game.quit()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive")
    parser.add_argument("profile")
    parser.add_argument("world", choices=["Rime","Cinder"])
    for flag in ("fail","reload","film"):
        parser.add_argument("--"+flag, action="store_true")
    run(parser.parse_args())
