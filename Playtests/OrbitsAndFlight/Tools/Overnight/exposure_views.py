"""Photograph the opening desk, the sunlit apron and three station-gallery bearings in a packaged client."""
import argparse
import json
import os
from pathlib import Path
import sys
import time

import numpy as np
from PIL import Image

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT.parent/"Production/Playtest"))
from native_play import Game
from journal_lifecycle import seed

def run(archive,prefix):
    os.environ.update(STAR_PLAYTEST_ARCHIVE=archive,STAR_PLAYTEST_RESOLUTION="1920x1080",STAR_PLAYTEST_MAXFPS="50")
    for context in ("meridian","station"):
        game=Game("CrewDevelopment",prefix+"-"+context)
        seed(game,None if context=="meridian" else ROOT/"Build/Evidence/OvernightTransitStation/User/Saved/SaveGames")
        values={}
        def photograph(label,menu=False):
            time.sleep(.8)
            game.capture(label)
            with Image.open(game.data/(label+".png")) as shot:
                a=np.asarray(shot.convert("RGB"))/255.
            h,w=a.shape[:2]
            a=a[int(.08*h):int(.78*h),int((.49 if menu else .06)*w):int(.94*w)]
            luma=a@np.array([.2126,.7152,.0722])
            values[label]={"mean_srgb":float(luma.mean()),"percentile_srgb":np.percentile(luma,[1,5,25,50,75,95,99]).tolist(),
                "shadow_below_8":float((luma<=8/255.).mean()),"highlight_above_247":float((luma>=247/255.).mean()),
                "brightest_channel_above_250":float((a.max(axis=2)>=250/255.).mean())}
        try:
            game.start(auto_enter=False)
            if context=="meridian":photograph("01-opening-desk",True)
            game.press("ENTER");time.sleep(1.2)
            if context=="meridian":
                photograph("02-day-apron")
            else:
                st=game.state()
                if not str(st.get("Station",{}).get("Access","")).endswith("Interior"):raise RuntimeError(st.get("Station"))
                photograph("03-down-the-gallery")
                game.press("RIGHT",.68);photograph("04-starboard-wall")
                game.press("LEFT",1.34);photograph("05-port-wall")
        finally:
            if game.window():game.quit()
        (game.data/"exposure.json").write_text(json.dumps(values,indent=2)+"\n")
        print(context,json.dumps(values),flush=True)

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("archive");p.add_argument("profile")
    args=p.parse_args();run(args.archive,args.profile)
