"""Drive the astronaut's surface, stair, cabin and pilot controls in the Windows executable."""
import argparse
import json
import math
import sys
import time
from pathlib import Path
import numpy as np

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/"Production/Playtest"))
from native_play import Game, checkpoint

RADIUS={"Meridian":150000000.,"Ferrum":490000000.,"Rime":220000000.,"Cinder":340000000.}

def unit(v):
    return v/max(1.e-9,np.linalg.norm(v))

def crew(state):
    return state.get("Crew",{})

def place(state):
    return crew(state).get("Place","Ground").split("::")[-1]

def basis(state):
    vessel=state["Vessel"]
    up=unit(np.array(vessel.get("Direction",(1.,0.,0.))))
    forward=np.array(state.get("ShipForward",(0.,1.,0.)))
    forward=unit(forward-up*np.dot(forward,up))
    return np.stack((forward,np.cross(up,forward),up))

def ground_xy(state):
    v,p=state["Vessel"],state["Pilot"]
    rad=RADIUS[v.get("Body","Meridian").split("::")[-1]]
    diff=(np.array(p.get("Direction",(1,0,0)))-np.array(v.get("Direction",(1,0,0))))*rad
    return (basis(state)@diff)[:2]

def deck_xy(state):
    return np.array(crew(state).get("DeckFeet",(87.5,149.,-29.)))[:2]

def yaw(state):
    station=state.get("Station",{})
    if station.get("Access","").split("::")[-1]=="Berthed":
        return station.get("ViewYaw",0.)
    frame=basis(state)
    if place(state) in ("Cabin","Stairs","Gangway","Pilot"):
        forward=unit(np.array(state.get("ShipForward",frame[0])))
        hull_up=unit(np.array(state.get("PilotLog",{}).get("HullUp",frame[2])))
        right=unit(np.cross(hull_up,forward))
        frame=np.stack((forward,right,np.cross(forward,right)))
    local=frame@np.array(state.get("Forward",(0,1,0)))
    return math.degrees(math.atan2(local[1],local[0]))

class CrewRoute:
    def __init__(self,game,record=False):
        self.game=game
        self.record=record
    def take(self,name):
        snap=self.game.state()
        if self.record:
            self.game.capture(name)
            with (self.game.data/"crew-route.jsonl").open("a",encoding="utf8") as f:
                f.write(json.dumps(dict(stage=name,place=place(snap),crew=crew(snap),
                    flying=snap.get("Flying",False),speed=snap["SystemFlight"].get("VelocityMS",(0,0,0)),
                    eye_height=snap["Pilot"].get("Height",0.),heading=yaw(snap)))+"\n")
        print(name,place(snap),crew(snap).get("Stair",0.),crew(snap).get("Hatch",0.),deck_xy(snap),flush=True)
        return snap
    def wait_for(self,predicate,description,timeout=8.):
        deadline=time.monotonic()+timeout
        while True:
            state=self.game.state()
            if predicate(state):return state
            if time.monotonic()>=deadline:
                raise RuntimeError(f"{description}: {place(state)} {crew(state)}")
            time.sleep(.10)
    def face(self,wanted):
        for _ in range(18):
            s=self.game.state()
            err=(wanted-yaw(s)+180.)%360.-180.
            if abs(err)<3.:return
            fine=abs(err)<12.
            self.game.press(("ALT+" if fine else "")+("RIGHT" if err>0 else "LEFT"),max(.06,min(2.4,.97*abs(err)/(15. if fine else 65.))))
        raise RuntimeError("Could not face the pressure hatch")
    def walk(self,goal,inside=False,tolerance=14.,exit_deck=False,deck="Cabin",arrival=None):
        start=time.monotonic()
        while time.monotonic()-start<65.:
            s=self.game.state()
            if exit_deck and place(s) in ("Stairs","Gangway"):return
            if arrival and arrival(s):return
            if inside and place(s)!=deck:raise RuntimeError("Left "+deck+" while walking to "+str(goal)+": "+str(crew(s)))
            pos=deck_xy(s) if inside else ground_xy(s)
            delta=np.array(goal)-pos
            if np.linalg.norm(delta)<tolerance:return
            a=math.radians(yaw(s));f=np.array([math.cos(a),math.sin(a)]);r=np.array([-f[1],f[0]])
            dx,dy=np.dot(delta,f),np.dot(delta,r)
            key=("W" if dx>0 else "S") if abs(dx)>abs(dy) else ("D" if dy>0 else "A")
            speed=125. if inside else 145.
            dist=max(abs(dx),abs(dy))
            if not inside and dist>1400.:key="SHIFT+"+key;speed=350.
            self.game.press(key,max(.07,min(2.7,(dist-2.)/speed*.93)))
        raise RuntimeError(f"Blocked at {pos.tolist()} walking to {goal}; current phase {place(s)}")
    def board(self,restart=False):
        g=self.game;s=g.state()
        if s.get("Flying"):return
        if place(s)=="Ground":
            x,y=ground_xy(s)
            if y<465.:
                bypass=-1030. if x<0. else 1030.
                self.walk((bypass,y),tolerance=26.)
                self.walk((bypass,530.),tolerance=23.)
            self.walk((87.5,524.),tolerance=18.)
            self.face(-90.)
            self.take("02-at-the-foot-of-the-steps")
            g.press("W",1.7)
            s=self.take("03-on-the-steps")
            if not (place(s)=="Stairs" and .08<crew(s).get("Stair",0.)<.96):raise RuntimeError("Did not climb individual treads")
            if restart:
                fraction=crew(s)["Stair"];g.quit();g.start()
                s=self.take("04-reloaded-on-the-same-tread")
                assert abs(crew(s)["Stair"]-fraction)<.025
        if place(s)=="Stairs":
            closed=crew(s).get("Hatch",0.)<.995
            remaining=(1.-crew(s).get("Stair",0.))*3.5
            g.press("W",max(.08,remaining+(.30 if closed else .05)))
            s=self.take("05-upper-landing")
            assert crew(s)["Stair"]>.97 and not s.get("Flying")
            if crew(s).get("Hatch",0.)<.001:
                g.press("F")
                time.sleep(.22)
                s=self.take("06-turning-the-handle")
                assert .02<crew(s).get("Hatch",0.)<.94
                if restart:
                    g.quit();g.start()
            self.wait_for(lambda st:crew(st).get("Hatch",0.)>.99,"One tap opens the entire pressure hatch after release")
            s=self.take("07-open-hatch")
            assert crew(s).get("Hatch",0.)>.99
            if place(s)=="Stairs":
                self.face(-90.)
                for _ in range(8):
                    g.press("W",.35)
                    if place(g.state())=="Cabin":break
            s=self.take("08-inside-the-door")
        assert place(s)=="Cabin"
        self.walk((93.,91.),True)
        if crew(g.state()).get("Hatch",0.)>.001:g.press("F")
        self.wait_for(lambda st:crew(st).get("Hatch",0.)<.001,"One tap seals the pressure hatch")
        s=self.take("09-pressure-hatch-secured")
        assert crew(s).get("Hatch",0.)<.001
        self.walk((357.,65.),True,tolerance=16.)
        self.face(0.)
        g.press("F")
        s=self.take("10-lowering-into-the-seat")
        assert 0.<crew(s).get("Seat",0.)<1. and not s.get("Flying",False)
        if restart:
            g.quit();g.start()
            resumed=self.take("10a-reloaded-while-taking-the-seat")
            assert resumed.get("Flying") or (place(resumed)=="Cabin" and crew(resumed).get("Seat",0.)>0.)
        self.wait_for(lambda st:st.get("Flying",False),"One tap seats the pilot")
        s=self.take("11-flight-controls-live")
        assert s.get("Flying") and place(s)=="Pilot"
    def leave(self,audit_handoff=False):
        g=self.game
        if g.state().get("Flying"):g.press("F")
        self.wait_for(lambda st:place(st)=="Cabin" and crew(st).get("Seat",0.)<=0.,"One tap leaves the seat")
        s=self.take("14-out-of-the-seat")
        assert place(s)=="Cabin" and not s.get("Flying")
        if crew(s).get("Hatch",0.)<.995:
            self.walk((92.,90.),True)
            if crew(s).get("Hatch",0.)<=.001:
                g.press("F")
            elif not crew(s).get("bOpening",True):
                self.wait_for(lambda st:crew(st).get("Hatch",0.)<=.001,"Finish closing the saved hatch")
                g.press("F")
        self.wait_for(lambda st:crew(st).get("Hatch",0.)>.99,"One tap opens the inside latch")
        s=self.take("15-open-from-inside")
        assert crew(s).get("Hatch",0.)>.99
        self.face(90.)
        self.walk((87.5,179.),True,tolerance=7.,exit_deck=True)
        if place(g.state())=="Gangway":
            self.cross_gangway(True)
            return
        self.face(90.)
        g.press("W",1.35)
        downhill=self.take("16a-facing-outward-on-descent")
        assert place(downhill)=="Stairs" and .06<crew(downhill).get("Stair",0.)<.94
        assert abs((yaw(downhill)-90.+180.)%360.-180.)<8.
        if audit_handoff:
            started=time.monotonic()
            arrived=None
            lowest=1.
            g.key("W",True)
            try:
                with (g.data/"stair-ground-handoff.jsonl").open("a",encoding="utf8") as trace:
                    while time.monotonic()-started<15.:
                        step=g.state()
                        now=time.monotonic()
                        if place(step)=="Stairs":lowest=min(lowest,crew(step).get("Stair",0.))
                        elif place(step)=="Ground":
                            if arrived is None:arrived=now
                            if now-arrived>.6:break
                        radial=unit(np.array(step["Pilot"]["Direction"]))
                        velocity=np.array(step["SystemFlight"].get("VelocityMS",(0.,0.,0.)))
                        trace.write(json.dumps(dict(t=time.monotonic()-started,place=place(step),tread=crew(step).get("Stair",0.),
                            height_cm=step["Pilot"]["Height"],radial_m_s=float(radial @ velocity),speed_m_s=float(np.linalg.norm(velocity))))+"\n")
            finally:g.key("W",False)
            assert arrived and lowest<-.9, ("No deployed lower flight in the 24.6-degree landing",lowest)
        else:
            g.key("W",True)
            try:self.wait_for(lambda st:place(st)=="Ground","Walk down to the physical landing",13.)
            finally:g.key("W",False)
        s=self.take("16-back-on-the-ground")
        assert place(s)=="Ground"
        if audit_handoff:
            radial=unit(np.array(s["Pilot"]["Direction"]))
            normal_speed=radial @ np.array(s["SystemFlight"].get("VelocityMS",(0.,0.,0.)))
            assert normal_speed<1.15 and s["Pilot"]["Height"]<downhill["Pilot"]["Height"]+40., (normal_speed,s["Pilot"],downhill["Pilot"])
    def cross_gangway(self,outbound):
        points=[(87.5,176.),(87.5,249.),(228.,251.),(339.,143.),(445.,0.),(508.,0.)]
        for point in (points if outbound else reversed(points)):
            self.walk(point,True,tolerance=14.,deck="Gangway")
        if outbound:
            self.walk((553.,0.),True,tolerance=7.,deck="Gangway",
                arrival=lambda s:s.get("Station",{}).get("Access","").endswith("OuterLock"))
        else:
            if crew(self.game.state()).get("Hatch",0.)<.99:
                self.game.press("F")
                self.wait_for(lambda st:crew(st).get("Hatch",0.)>.99,"Gangway latch opens after release")
            self.walk((87.5,125.),True,tolerance=7.,deck="Gangway",arrival=lambda s:place(s)=="Cabin")
            self.board()
    def route(self):
        g=self.game
        s=self.take("01-astronaut-on-the-apron")
        assert s["Version"]>=10 and "Crew" in s
        g.press("F")
        assert not g.state().get("Flying",False)
        self.board(restart=True)
        g.press("F")
        rising=self.take("11a-rising-from-the-seat")
        assert place(rising)=="Cabin" and .001<crew(rising).get("Seat",0.)<.999 and crew(rising).get("bLeaving")
        g.quit();g.start()
        self.wait_for(lambda st:place(st)=="Cabin" and crew(st).get("Seat",0.)<=0.,"Stand for second seat approach")
        self.walk((319.,65.),True,tolerance=7.)
        self.walk((331.,-5.),True,tolerance=10.)
        self.face(178.)
        self.take("11a-approach-from-behind-left")
        g.press("F")
        self.wait_for(lambda st:st.get("Flying",False),"Second tap boards from behind either shoulder")
        self.take("11b-second-approach-seated")
        g.press("F1");g.press("SPACE",2.)
        g.press("G")
        self.wait_for(lambda st:st.get("PilotLog",{}).get("GearExtension",1.)<.01,"Manual gear retraction")
        s=self.take("12-gear-up-in-flight")
        assert s.get("Flying") and s["Pilot"].get("Height",0.)>650.
        g.press("F")
        assert g.state().get("Flying",False)
        g.press("G")
        self.wait_for(lambda st:st.get("PilotLog",{}).get("GearExtension",1.)>.99,"Manual gear deployment")
        for _ in range(22):
            g.press("ALT+CTRL",1.8)
            landing=g.state()
            if landing.get("PilotLanded",True) and np.linalg.norm(landing["SystemFlight"].get("VelocityMS",(0.,0.,0.)))<.75:break
        else:raise RuntimeError("Precision descent did not settle on the landing pad")
        s=self.take("13-landed-before-standing")
        self.leave()
        g.press("F1");g.press("W",.8);g.press("SPACE",.1);g.capture("17-first-person-on-foot")

    def rolled_deck(self,before):
        g=self.game
        old_up=unit(np.array(before["PilotLog"]["HullUp"]))
        radial=unit(np.array(before["Vessel"]["Direction"]))
        assert old_up @ radial < math.cos(math.radians(20.)), "Expected a tilted landed vessel"
        restored=self.take("01-rolled-deck-restored")
        assert place(restored)=="Cabin" and crew(restored).get("Hatch",0.)>.99
        assert old_up @ unit(np.array(restored["PilotLog"]["HullUp"]))>.999
        displacement=np.linalg.norm(np.array(before["Pilot"]["Direction"])-restored["Pilot"]["Direction"])*RADIUS["Meridian"]
        assert displacement<8. and abs(before["Pilot"]["Height"]-restored["Pilot"]["Height"])<8., (displacement,restored["Pilot"])
        self.face(90.)
        time.sleep(.9)
        turned=self.take("02-looking-outward-on-rolled-deck")
        assert abs(yaw(turned)-90.)<4. and abs(old_up @ unit(np.array(turned["Forward"])))<.025
        g.quit();g.start()
        facing=self.take("03-outward-look-preserved-on-restart")
        assert abs(yaw(facing)-90.)<4. and old_up @ unit(np.array(facing["PilotLog"]["HullUp"]))>.999
        self.leave(audit_handoff=True)
        time.sleep(.7)
        settled=self.wait_for(lambda s:place(s)=="Ground" and np.linalg.norm(s["SystemFlight"].get("VelocityMS",(0.,0.,0.)))<.30,
            "Boots settle on the surface after walking out",8.)
        assert settled["Pilot"].get("Height",0.)>=166.
        ground=self.take("04-boots-settled-after-rolled-stairs")
        g.quit();g.start()
        again=self.take("05-ground-position-after-restart")
        assert place(again)=="Ground" and unit(np.array(ground["Forward"])) @ unit(np.array(again["Forward"]))>.99
        offset=np.linalg.norm(np.array(ground["Pilot"]["Direction"])-again["Pilot"]["Direction"])*RADIUS["Meridian"]
        assert offset<12. and abs(ground["Pilot"]["Height"]-again["Pilot"]["Height"])<12.
        self.extended_reboard(False)

    def extended_reboard(self,approach_from_legacy_ground=True):
        g=self.game
        start=self.take("20-real-exterior-position")
        assert place(start)=="Ground"
        if approach_from_legacy_ground:
            # Walk around the side of the flight and sight its lower end from the apron.
            flat=basis(start)
            ship=unit(np.array(start["ShipForward"]));up=unit(np.array(start["PilotLog"]["HullUp"]))
            right=unit(np.cross(up,ship));vessel=np.stack((ship,right,up))
            top=flat @ (np.array((87.5,449.,-220.)) @ vessel)
            outward=unit((flat@right)[:2]);across=np.array((outward[1],-outward[0]))
            gap=start["Vessel"]["Height"]+top[2]
            toe=top[:2]+outward*min(16,math.ceil(gap/23.5))*27.5
            now=ground_xy(start)
            if (now-top[:2]) @ across<0.:across=-across
            self.walk(now+across*425.,tolerance=18.)
            self.walk(toe+outward*95.+across*425.,tolerance=16.)
            sight=(.5*(top[:2]+toe))-ground_xy(g.state())
            self.face(math.degrees(math.atan2(sight[1],sight[0])))
            self.take("20a-ground-surveyor-three-quarter-view-of-stairs")
            self.walk(toe+outward*78.,tolerance=12.)
        self.face(-90.)
        self.take("21-sighted-lower-boarding-flight")
        g.key("W",True)
        try:
            self.wait_for(lambda st:place(st)=="Stairs" and crew(st).get("Stair",0.)<-.25,"Enter the extended stairs from the ground",6.)
        finally:g.key("W",False)
        step=self.take("22-exterior-boarding-lower-steps")
        progress=crew(step)["Stair"]
        g.quit();g.start()
        again=self.take("23-restored-lower-step")
        assert abs(crew(again)["Stair"]-progress)<.025 and place(again)=="Stairs"
        g.key("W",True)
        try:
            self.wait_for(lambda st:place(st)=="Cabin","Walk across the joint and open threshold",17.)
        finally:g.key("W",False)
        self.take("24-crossed-the-open-door-on-foot")
        self.board()
        self.wait_for(lambda st:st.get("Flying") and st.get("PilotLog",{}).get("StairExtension",1.)<.006,"External stair stows after taking the seat",8.)
        self.take("25-pilot-recovered-stair-stowed")

if __name__=="__main__":
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--film",action="store_true");ap.add_argument("profile");ap.add_argument("--checkout",default="CrewDevelopment")
    ap.add_argument("--rolled-deck",action="store_true",help="Turn and descend from a real tilted-vessel save in the isolated profile")
    ap.add_argument("--exterior-access",action="store_true",help="Walk back aboard from a real on-foot save at the tilted vessel")
    args=ap.parse_args()
    g=Game(args.checkout,args.profile)
    original=max((checkpoint(s) for s in g.saves()),key=lambda s:s["Generation"]) if args.rolled_deck else None
    try:
        g.start()
        route=CrewRoute(g,True)
        run=(lambda:route.rolled_deck(original)) if original is not None else (route.extended_reboard if args.exterior_access else route.route)
        if args.film:
            from RecordCrewMovement import NativeTake
            with NativeTake(g):
                run()
        else:
            run()
    finally:g.quit()

