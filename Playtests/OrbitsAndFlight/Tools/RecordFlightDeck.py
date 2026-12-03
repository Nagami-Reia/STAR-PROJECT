"""Photograph the production flight station from the saved pilot's seat using the Windows launcher."""
import argparse
import json
import os
from pathlib import Path
import shutil
import sys
import time
import numpy as np
import win32con
import win32gui
from PIL import ImageChops,ImageStat

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT.parent/"Production/Playtest"))
from native_play import Game,checkpoint

def inspect_terrain_screen(game, front):
    """Use the normal pilot gaze and the starboard bezel while parked."""
    pos=(front.height//2<<16) | (front.width//2)
    win32gui.PostMessage(game.hwnd,win32con.WM_RBUTTONDOWN,win32con.MK_RBUTTON,pos)
    try:
        time.sleep(.15)
        game.press("RIGHT",.36)
        game.press("UP",.12)
        game.capture("starboard-console")
        win32gui.PostMessage(game.hwnd,win32con.WM_LBUTTONDOWN,win32con.MK_RBUTTON|win32con.MK_LBUTTON,pos)
        time.sleep(.16)
        win32gui.PostMessage(game.hwnd,win32con.WM_LBUTTONUP,win32con.MK_RBUTTON,pos)
        time.sleep(.19)
        game.view().save(game.data/"finger-on-bezel.png")
    finally:
        win32gui.PostMessage(game.hwnd,win32con.WM_RBUTTONUP,0,pos)
    time.sleep(1.6)
    ranged=game.view()
    ranged.save(game.data/"range-selected.png")
    region=(int(front.width*.623),int(front.height*.303),int(front.width*.723),int(front.height*.454))
    return ImageStat.Stat(ImageChops.difference(front.crop(region),ranged.crop(region))).mean

def record(source,profile,checkout="CrewDevelopment",exhaust=False):
    game=Game(checkout,profile)
    targets=game.data/"User/Saved/SaveGames"
    targets.mkdir(parents=True,exist_ok=True)
    original=list(source.glob("MeridianJournal*.sav"))
    if not original:raise ValueError("A checkpoint captured through the normal launcher is required")
    for slot in original:
        shutil.copy2(slot,targets/slot.name)
    try:
        game.start()
        state=checkpoint(game.saves()[0])
        if not state.get("Flying"):
            game.crew_route().board()
            state=game.state()
        if state.get("PilotLog",{}).get("bChase",False):
            game.press("F1",.16)
        state=game.state()
        if not state.get("Flying") or state.get("PilotLog",{}).get("bChase",False):
            raise AssertionError("The native pilot did not take the first-person flight station")
        time.sleep(5.5)
        parked=game.view();parked.save(game.data/"01-pilot-eye.png")
        image=np.asarray(parked.convert("RGB"),dtype=float)
        def lit_green(rect):
            l,t,r,b=rect
            patch=image[int(t*parked.height):int(b*parked.height),int(l*parked.width):int(r*parked.width)]
            return int(np.count_nonzero((patch[:,:,1]-patch[:,:,0]>18) & (patch[:,:,1]-patch[:,:,2]>12) & (patch[:,:,1]>48)))
        nav_ink=lit_green((.277,.292,.388,.455))
        sys_ink=lit_green((.455,.493,.544,.601))
        if nav_ink<60 or sys_ink<45:
            raise AssertionError(f"Seated glass is obscured or blank: NAV={nav_ink}, SYS={sys_ink}")
        map_change=inspect_terrain_screen(game,parked)
        game.key("SPACE",True)
        try:
            time.sleep(3.0)
            game.capture("02-liftoff")
        finally:game.key("SPACE",False)
        game.key("SHIFT",True)
        try:
            time.sleep(1.3)
            game.key("D",True)
            try:time.sleep(1.0);game.capture("03-powered-bank")
            finally:game.key("D",False)
        finally:game.key("SHIFT",False)
        airborne=game.view();after=game.state()
        box=(int(parked.width*.461),int(parked.height*.498),int(parked.width*.542),int(parked.height*.599))
        diff=ImageStat.Stat(ImageChops.difference(parked.crop(box),airborne.crop(box))).mean
        summary={"launched":bool(after.get("Flying")),"throttle":after.get("PilotLog",{}).get("Throttle",0.),
                 "navigation_lit_pixels":nav_ink,"systems_lit_pixels":sys_ink,
                 "parked_map_pixel_change":[round(v,3) for v in map_change],
                 "system_display_pixel_change":[round(v,3) for v in diff],"native_resolution":list(parked.size)}
        (game.data/"readback.json").write_text(json.dumps(summary,indent=2))
        if max(diff)<.65:raise AssertionError("The system display did not change between parking and powered flight")
        if exhaust:
            from RecordCrewMovement import NativeTake
            game.press("F1",.15)
            with NativeTake(game,"ship-thrust.mp4"):
                game.press("CTRL",1.5)
                game.capture("04-idle")
                game.press("SHIFT",.47)
                game.capture("05-ignition")
                game.press("SHIFT",.85)
                game.capture("06-main-thrust")
                game.press("SHIFT",.65)
                game.press("CTRL",1.5)
                game.capture("07-main-cutoff")
            post=game.state()
            assert post.get("Flying") and post.get("PilotLog",{}).get("bChase") and post.get("PilotLog",{}).get("Throttle",0.)<.01
        print(summary)
    finally:game.quit()
if __name__=="__main__":
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--profile",required=True);ap.add_argument("--source",type=Path,required=True)
    ap.add_argument("--checkout",default="CrewDevelopment")
    ap.add_argument("--exhaust",action="store_true")
    a=ap.parse_args();record(a.source,a.profile,a.checkout,a.exhaust)

