"""Drive Air Cover through the same viewport controls as a player."""
import time

import win32con
import win32gui


def button(game, right=False, hold=.14):
    width,height=win32gui.GetClientRect(game.hwnd)[2:]
    point=(height//2<<16)|(width//2)
    down,up,flag=(win32con.WM_RBUTTONDOWN,win32con.WM_RBUTTONUP,2) if right else (win32con.WM_LBUTTONDOWN,win32con.WM_LBUTTONUP,1)
    win32gui.PostMessage(game.hwnd,down,flag,point)
    try:
        time.sleep(hold)
    finally:
        win32gui.PostMessage(game.hwnd,up,0,point)
    time.sleep(.10)


class FlightViews:
    """Follow the Tern's external stores, then take the normal pilot seat for the IR shot."""
    def __init__(self):
        self.view="chase"
        self.last_leg=-1

    def update(self,game,flight):
        leg=flight.get("Leg",0);air=flight.get("Air",{})
        stores=air.get("Stores",{})
        checkpoint=air.get("ReserveAtCheckpoint",{})
        if leg!=self.last_leg:
            self.last_leg=leg
            if leg<2 and self.view=="chase":
                game.press("Q");self.view="wing"
            elif leg==2 and self.view=="cockpit":
                game.press("F1");self.view="chase"
        if leg==0 and self.view=="wing" and stores.get("Radar",3)<checkpoint.get("Radar",3):
            time.sleep(.38);game.capture("wing-stores")
            game.press("Q");self.view="chase"
        if leg==1 and self.view=="wing" and stores.get("Flares",6)<checkpoint.get("Flares",6):
            time.sleep(.48);game.capture("wing-flares")
            game.press("F1");self.view="cockpit"
            time.sleep(.25);game.capture("crew-eye")


def fly_pass(game, flight):
    air=flight.get("Air",{})
    leg=flight.get("Leg",0)
    stores=air.get("Stores",{})
    start=air.get("ReserveAtCheckpoint",{})
    warning=air.get("Warning","Clear").split("::")[-1]
    if warning in ("Radar","Infrared"):
        game.press("V" if warning=="Radar" else "H")
        return
    if air.get("Condition",12)<=0 or flight.get("LegSeconds",0)<4.:
        return
    # Stay with the carrier until the first warning on each pass; show the actual dispenser.
    if air.get("IncomingCount",0)==0:
        return
    ir=leg==1
    weapon="Infrared" if ir else "Radar"
    selected=air.get("Selected","ActiveRadar").split("::")[-1]
    if selected!=("Infrared" if ir else "ActiveRadar"):
        game.press("2" if ir else "1")
        return
    ready=air.get("Sighted",False) if ir else air.get("InFrame",False) and air.get("Track",0.)>=.95
    unused=stores.get(weapon,3)==start.get(weapon,3)
    if unused and ready:
        button(game,right=True)
    elif air.get("Sighted",False) and not air.get("Shots",[]) and not unused:
        button(game,hold=.83)
    elif flight.get("LegSeconds",0)>21. and ready and not air.get("Shots",[]) and stores.get(weapon,3)>0:
        button(game,right=True)


def air_record(flight):
    air=flight.get("Air",{})
    stores=air.get("Stores",{})
    return dict(cannon_rounds=150-stores.get("Rounds",150),active_radar_missiles=3-stores.get("Radar",3),
                infrared_missiles=3-stores.get("Infrared",3),chaff_bursts=6-stores.get("Chaff",6),
                flares=6-stores.get("Flares",6),contacts_driven_off=air.get("Defeated",0),
                threats_diverted=air.get("Deflections",0))


def verify_air(flight):
    values=air_record(flight)
    if values["contacts_driven_off"]!=3 or not flight.get("Completed",0)&32 or min(values.values())<1:
        raise RuntimeError("Incomplete Air Cover flight: "+str(values))
    return values
