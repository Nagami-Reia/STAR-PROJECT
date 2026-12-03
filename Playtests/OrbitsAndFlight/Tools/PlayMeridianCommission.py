"""Fly the Meridian commission in the Windows package with native controls and an isolated player profile."""
import argparse
import json
import math
import sys
import time
from pathlib import Path

import numpy as np

from PlayCrewRoute import CrewRoute, place, unit

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "Production" / "Playtest"))
from meridian_trip import MeridianTrip, grid
from native_play import Game, checkpoint


def axes(state):
    up = unit(np.array(state["Pilot"].get("Direction", (1., 0., 0.))))
    east = unit(np.cross((0., 0., 1.), up))
    return east, np.cross(up, east), up


def flight_reading(state):
    east, north, up = axes(state)
    system = state["SystemFlight"]
    pilot = state.get("PilotLog", {})
    ship = unit(np.array(state.get("ShipForward", (0., 1., 0.))))
    hull_up = unit(np.array(pilot.get("HullUp", system.get("CabinUp", up))))
    right = unit(np.cross(hull_up, ship))
    body_axes = np.stack((ship, right, unit(np.cross(ship, right))))
    velocity = np.array(system.get("VelocityMS", (0., 0., 0.)))
    return dict(
        course=math.degrees(math.atan2(ship @ north, ship @ east)),
        pitch=math.degrees(math.asin(np.clip(ship @ up, -1., 1.))),
        bank=math.degrees(math.atan2(right @ up, hull_up @ up)),
        horizontal=np.array((velocity @ east, velocity @ north)), up=float(velocity @ up),
        planet_to_ship=body_axes @ np.stack((east, north, up)).T,
        height=state["Pilot"].get("Height", 0.) * .01, throttle=pilot.get("Throttle", 0.),
        gear=pilot.get("GearExtension", 1.), speed=float(np.linalg.norm(velocity)),
    )


def angle_error(target, current):
    return (target - current + 180.) % 360. - 180.


class MeridianCommission(MeridianTrip):
    def __init__(self, game):
        super().__init__(game, True)
        self.crew = CrewRoute(game, True)
        self.held = set()
        self.flight_log = game.data / "commission-flight.jsonl"

    def keys(self, *keys):
        wanted = set(keys)
        for key in self.held - wanted:
            self.g.key(key, False)
        for key in wanted - self.held:
            self.g.key(key, True)
        self.held = wanted

    def first_person(self, state):
        if not state.get("Flying") and state.get("Crew", {}).get("bShoulder", True):
            self.g.press("F1")

    def walk_or_fly(self, east, north, tolerance=.55):
        goal = np.array((east, north))
        previous = None
        stalled = 0
        for _ in range(135):
            state = self.g.state()
            if state.get("Flying"):
                raise RuntimeError("The field route expected a surveyor on foot")
            position = np.array(grid(state["Pilot"]))
            delta = goal - position
            gap = float(np.linalg.norm(delta))
            if gap < tolerance:
                return state
            if previous is not None and np.linalg.norm(position - previous) < min(.065, .20*tolerance):
                stalled += 1
            else:
                stalled = 0
            if stalled >= 5:
                self.photo("field-walk-obstruction")
                raise RuntimeError(f"Foot route stopped at {position} on the way to {goal}")
            previous = position
            f = np.array(state.get("Forward", (0., 1., 0.)))
            e, n, _ = axes(state)
            front = unit(np.array((f @ e, f @ n)))
            side = np.array((-front[1], front[0]))
            longitudinal, lateral = float(delta @ front), float(delta @ side)
            forward_axis = abs(longitudinal) >= abs(lateral)
            error = longitudinal if forward_axis else lateral
            key = ("W" if error > 0 else "S") if forward_axis else ("D" if error > 0 else "A")
            train = state.get("bPassenger", False)
            run = abs(error) > 8. and not train
            speed = 1.75 if train else (3.50 if run else 1.45)
            command = ("SHIFT+" if run else "") + key
            if stalled == 2 and not train:
                self.g.press("SPACE+" + key, .65)
                continue
            self.g.press(command, min(5.5, max(.06, .91*abs(error)/speed)))
        raise RuntimeError(f"Foot route did not reach {goal}")

    def wait_state(self, predicate, label, seconds=8.):
        return self.crew.wait_for(predicate, label, seconds)

    def train(self, to_city):
        stop, destination = (74., 15000.) if to_city else (15000., 74.)
        self.note("approaching express", origin=stop, destination=destination)
        player_east, _ = grid(self.g.state()["Pilot"])
        self.walk_or_fly(player_east, 7.7, .28)
        self.walk_or_fly(stop, 7.7, .16)
        self.walk_or_fly(stop, 5.62, .24)
        self.walk_or_fly(stop, 1.94, .23)
        self.photo("02a-visible-spaceport-car-door" if to_city else "06a-visible-city-car-door")
        self.g.press("F")
        time.sleep(.8)
        state = self.g.state()
        if not state.get("bPassenger"):
            self.wait_state(lambda s: s.get("TrainProgress", 1.) >= .9999, "Called express reaches platform", 125.)
            self.g.press("F")
        self.wait_state(lambda s: s.get("bPassenger", False), "Single tap boards the express")
        self.photo("03-express-east" if to_city else "07-express-west")
        self.g.press("ENTER")
        time.sleep(.4)
        self.walk_or_fly(destination, 5.62, .32)
        state = self.g.state()
        assert not state.get("bPassenger") and abs(grid(state["Pilot"])[0]-destination) < 1.
        self.note("left the express by its door", east=destination)

    def start_assignment(self):
        state = self.g.state()
        self.first_person(state)
        if state.get("PilotLog", {}).get("Assignment", -1) != 0:
            self.g.press("TAB")
            self.g.press("ENTER")
            self.wait_state(lambda s: s.get("PilotLog", {}).get("Assignment", -1) == 0, "Quarry 04 tracked in field log")
        self.photo("01-spaceport")
        state = self.g.state()
        if grid(state["Pilot"])[0] < 7500.:
            if grid(state["Pilot"])[0] < 64.:
                self.walk_or_fly(68., 7.7, 1.)
            self.train(True)
        self.approach_exchange(15038.,25.)
        self.photo("04-exchange")
        self.g.press("F")
        state = self.wait_state(lambda s: s.get("QuarryCommission", {}).get("bAccepted", False), "Exchange issued the commission")
        self.photo("05-dispatched")
        mark = next(m for m in state["Marks"] if m.get("Source") == "Exchange dispatch")
        self.note("accepted Quarry 04 from the Exchange", target=mark["Name"])

    def approach_exchange(self,east,north):
        px,py=grid(self.g.state()["Pilot"])
        if py>north-5.4:
            self.walk_or_fly(px,north-5.7,.25)
        # The arcade has separate bays; approach the reader through a clear bay.
        for offset in (2.8,-2.2,5.4,-5.4):
            try:
                current_e,current_n=grid(self.g.state()["Pilot"])
                if current_n>north-5.2:
                    self.walk_or_fly(current_e,north-5.7,.25)
                self.walk_or_fly(east+offset,north-5.7,.25)
                self.walk_or_fly(east+offset,north-.15,.25)
                self.walk_or_fly(east+1.25,north-.15,.24)
                return
            except RuntimeError as error:
                if "Foot route stopped" not in str(error):
                    raise
                self.note("arcade entry obstructed", bay_east_m=offset, detail=str(error))
        raise RuntimeError("No clear pedestrian entrance to the Geological Exchange")

    def enter_exchange(self,east,north):
        from field_district_trip import FieldTrip
        self.approach_exchange(east,north)
        FieldTrip(self.g,"Meridian").face(90.,0.,1.)
        self.g.press("F")
        time.sleep(.65)
        self.photo("15-report")
        self.note("report opened from counter")

    def board_vessel(self):
        state = self.g.state()
        if state.get("Flying"):
            return
        if place(state) == "Ground":
            pos = np.array(grid(state["Pilot"]))
            ship = np.array(grid(state["Vessel"]))
            delta = pos-ship
            distance = np.linalg.norm(delta)
            if distance > 7.:
                self.walk_or_fly(*(ship+delta/distance*6.9), tolerance=.72)
        self.crew.board()
        assert self.g.state().get("Flying")

    def return_to_ship(self):
        state = self.g.state()
        if not state.get("Flying") and place(state) == "Ground" and grid(state["Pilot"])[0] > 7500.:
            self.walk_or_fly(15040.8, grid(state["Pilot"])[1], .3)
            self.walk_or_fly(15040.8, 7.7)
            self.walk_or_fly(15002., 7.7)
            self.train(False)
        self.board_vessel()
        self.g.state()
        from shutil import copy2
        archive=self.g.data/"before-quarry-flight"
        archive.mkdir(exist_ok=True)
        for journal in self.g.saves():
            copy2(journal,archive/journal.name)

    def guide(self, east, north, label):
        goal = np.array((east, north))
        started = time.monotonic()
        last_log = -1.
        phase = "takeoff"
        landed_samples = 0
        state = self.g.state()
        if not state.get("Flying"): raise RuntimeError("Pilot must be seated before flight")
        self.note("flying to landing site", leg=label, east=east, north=north)
        if np.linalg.norm(goal-np.array(grid(state["Pilot"])))<8.: phase = "approach"
        elif not state.get("PilotLanded", True): phase = "cruise"
        try:
            while time.monotonic()-started < 1050.:
                state = self.g.state()
                if not state.get("Flying"): raise RuntimeError("Pilot left the controls during flight")
                if state.get("PilotLog",{}).get("bPropulsionDisabled"):
                    self.photo(label+"-disabled")
                    raise RuntimeError("Propulsion disabled by a collision")
                r = flight_reading(state)
                pos = np.array(grid(state["Pilot"]))
                delta = goal-pos
                gap = float(np.linalg.norm(delta))
                along = delta / max(gap, .001)
                velocity = r["horizontal"]
                speed = float(np.linalg.norm(velocity))
                elapsed = time.monotonic()-started
                if last_log < 0 or elapsed-last_log > 2.:
                    data = dict(t=round(elapsed,2), leg=label, phase=phase, east=round(pos[0],2), north=round(pos[1],2),
                        range=round(gap,2), speed=round(r["speed"],2), vertical=round(r["up"],2), height=round(r["height"],2),
                        pitch=round(r["pitch"],2), bank=round(r["bank"],2), heading=round(r["course"],2), gear=round(r["gear"],2),
                        throttle=round(r["throttle"],2), keys=sorted(self.held))
                    with self.flight_log.open("a", encoding="utf8") as f:f.write(json.dumps(data)+"\n")
                    last_log = elapsed
                if phase == "takeoff":
                    if r["height"] < 15.:
                        lift_axis=r["planet_to_ship"][:,2]
                        if lift_axis[2]>.70:
                            self.keys("SPACE")
                        else:
                            keys={"ALT"}
                            for force,positive,negative in zip(lift_axis,("W","D","SPACE"),("S","A","CTRL")):
                                if abs(force)>.37: keys.add(positive if force>0. else negative)
                            self.keys(*keys)
                        continue
                    self.keys()
                    if r["gear"] > .99: self.g.press("G")
                    phase = "cruise"
                if phase == "cruise" and gap < 120. and speed < 19.:
                    if r["gear"] < .01: self.g.press("G")
                    phase = "align"
                if phase == "align":
                    keys={"CTRL", "X"}
                    if abs(r["bank"])>12.:
                        keys.add("D" if r["bank"]>0. else "A")
                    elif abs(r["pitch"])>9.:
                        keys.add("W" if r["pitch"]>0. else "S")
                    else:
                        phase="approach"
                    if r["up"] < -.8 and r["planet_to_ship"][2,2]>.48:
                        keys.add("SPACE")
                    self.keys(*keys)
                    continue
                if phase == "approach" and (abs(r["bank"])>35. or (abs(r["pitch"])>27. and r["height"]<75.)):
                    phase = "align"
                    continue
                if phase == "approach":
                    if r["gear"] < .01 and not state.get("PilotLog", {}).get("bGearDown", True):
                        self.g.press("G")
                    desired_height = max(5., min(22., 4.+gap*.32)) if gap>1.6 else 0.
                    approach_velocity = np.array([*np.clip(delta-velocity*.40, -2.8, 2.8),
                        np.clip(desired_height-r["height"]-.40*r["up"], -2.8, 2.8)])
                    if gap<1.5 and state.get("PilotLanded",True): approach_velocity *= 0.
                    forward,side,lift=r["planet_to_ship"] @ approach_velocity
                    keys = {"ALT"}
                    if abs(forward)>.48: keys.add("W" if forward>0 else "S")
                    if abs(side)>.48: keys.add("D" if side>0 else "A")
                    if abs(lift)>.48: keys.add("SPACE" if lift>0 else "CTRL")
                    resting=gap<=4. and state.get("PilotLanded", True) and r["speed"]<.45 and r["gear"]>.97
                    landed_samples=landed_samples+1 if resting else 0
                    if landed_samples>=3:
                        self.keys()
                        self.photo(label+"-landed")
                        self.note("manual gear-down landing", leg=label, gap=gap, ground_speed=speed, height=r["height"])
                        return
                    self.keys(*({"CTRL","X"} if resting else keys))
                    continue

                desired_speed = min(210., math.sqrt(max(5.,2.*7.*max(0.,gap-55.))))
                course_vector = along*desired_speed + .5*(along*desired_speed-velocity)
                course = math.degrees(math.atan2(course_vector[1],course_vector[0]))
                steer = angle_error(course,r["course"])
                height = max(34.,min(190.,36.+gap*.085))
                if label == "14-exchange" or (label == "09-quarry" and pos[0] < 17700.):
                    height = 580.  # Both legs cross the Exchange towers before entering the approach.
                vz = np.clip(.13*(height-r["height"]),-9.,14.)
                keys=set()
                if abs(steer)>3.8: keys.add("E" if steer>0 else "Q")
                wanted_pitch = float(np.clip(.13*(vz-r["up"]),-6.,7.))
                if abs(wanted_pitch-r["pitch"])>5.5: keys.add("S" if wanted_pitch>r["pitch"] else "W")
                if abs(r["bank"])>14.:keys.add("D" if r["bank"]>0 else "A")
                if r["up"]<vz-2.:keys.add("SPACE")
                if speed>desired_speed+3. or (abs(steer)>48. and speed>14.):
                    keys.update(("X","CTRL"))
                elif abs(steer)<34.:
                    throttle_goal=float(np.clip((desired_speed-speed)*.075+.20,0.,1.))
                    if r["throttle"]<throttle_goal-.09:keys.add("SHIFT")
                    elif r["throttle"]>throttle_goal+.09:keys.add("CTRL")
                elif r["throttle"]>.02:keys.add("CTRL")
                self.keys(*keys)
            self.photo(label+"-approach-timeout")
            raise RuntimeError(f"Flight to {label} timed out, range {gap:.1f} m, phase {phase}")
        finally:self.keys()

    def fly_to_quarry(self):
        state=self.g.state()
        mark=next(m for m in state["Marks"] if m.get("Source")=="Exchange dispatch")
        east,north=grid(mark["Fix"])
        self.guide(east-10.,north-18.,"09-quarry")
        self.crew.leave()
        self.first_person(self.g.state())
        return east,north

    def return_report(self):
        state=self.g.state()
        qe,qn=grid(next(m for m in state["Marks"] if m.get("Source")=="Exchange dispatch")["Fix"])
        east,north=grid(next(m for m in state["Marks"] if m.get("Source")=="Quarry return")["Fix"])
        on_foot=not state.get("Flying") and place(state)=="Ground"
        near_exchange=np.linalg.norm(np.array(grid(state["Pilot"]))-(east,north))<150.
        if not (on_foot and near_exchange):
            if on_foot:
                self.walk_or_fly(qe-1.1,qn-5.05,.38)
                self.walk_or_fly(qe+1.6,qn-8.)
            self.board_vessel()
            self.g.state()
            from shutil import copy2
            archive=self.g.data/"before-exchange-flight"
            archive.mkdir(exist_ok=True)
            for journal in self.g.saves():
                copy2(journal,archive/journal.name)
            self.guide(east+18.,north-18.,"14-exchange")
            self.crew.leave()
        self.walk_or_fly(east+1.55,north-15.)
        self.enter_exchange(east,north)

    def file_and_verify(self):
        self.g.press("1");self.g.press("TAB");self.g.press("ENTER")
        self.photo("16-finding-mismatch")
        assert not checkpoint(self.g.saves()[0])["QuarryCommission"].get("Finding","").endswith("ColumnarBasalt")
        self.g.press("2");self.g.press("TAB");self.g.press("ENTER")
        self.photo("17-filed-report")
        before=checkpoint(self.g.saves()[0])
        assert before["QuarryCommission"].get("Finding","").endswith("ColumnarBasalt"),before["QuarryCommission"]
        # Close from the receipt without F5 so the native filing transaction is what gets restored.
        self.g.quit()
        self.g.start()
        after=self.g.state()
        assert before["QuarryCommission"]==after["QuarryCommission"] and before["Marks"]==after["Marks"]
        assert after["PilotLog"]["Assignment"]==1 and after["SystemFlight"].get("bCoursePlotted")
        assert after["SystemFlight"].get("Course","Ferrum").endswith("Ferrum")
        self.photo("18-reloaded-after-filing")
        self.g.press("TAB");self.photo("19-next-Ferrum-assignment");self.g.press("ESC")
        self.note("filed report and tracked Ferrum persisted after restart", finding=after["QuarryCommission"]["Finding"],
                  assignment=after["PilotLog"]["Assignment"], generation=after["Generation"])


if __name__=="__main__":
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("checkout");ap.add_argument("profile")
    ap.add_argument("--stage",choices=("start","ship","flight","quarry","return","filing"),default="start")
    ap.add_argument("--resume",action="store_true")
    args=ap.parse_args()
    game=Game(args.checkout,args.profile)
    if args.stage=="start" and not args.resume and game.saves():raise RuntimeError("Use a fresh isolated player profile")
    if not game.window():game.start()
    trip=MeridianCommission(game)
    try:
        if args.stage=="start":trip.start_assignment()
        if args.stage in ("start","ship"):trip.return_to_ship()
        if args.stage in ("start","ship","flight"):where=trip.fly_to_quarry()
        if args.stage in ("start","ship","flight","quarry"):
            state=game.state()
            where=grid(next(m for m in state["Marks"] if m.get("Source")=="Exchange dispatch")["Fix"])
            trip.at_quarry(*where)
        if args.stage=="filing":
            game.press("F")
            time.sleep(.65)
        else:
            trip.return_report()
        trip.file_and_verify()
    finally:
        trip.keys()
        game.quit()
