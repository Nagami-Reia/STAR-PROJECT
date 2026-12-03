"""Walk the Civic Commons service frontage in both directions using the live keyboard controls."""
import argparse
import json
import math
import os
import time

from journal_lifecycle import Game, ROOT, seed
from meridian_trip import MeridianTrip, grid
from field_district_trip import FieldTrip


def run(args):
    os.environ.update(STAR_PLAYTEST_ARCHIVE=args.archive,STAR_PLAYTEST_FRAME_TRACE="1",STAR_PLAYTEST_AUDIO="1")
    os.environ.setdefault("STAR_PLAYTEST_RESOLUTION","1280x720")
    os.environ.setdefault("STAR_PLAYTEST_MAXFPS","65")
    g=Game("CrewDevelopment",args.profile)
    seed(g,ROOT/"Build/Evidence/OvernightBaselineMeridianB/User/Saved/SaveGames")
    trip=MeridianTrip(g, True)
    guide=FieldTrip(g,"Meridian")
    locations=[]
    try:
        g.start(diagnostics="survey.Film 1")
        s=g.state()
        if s.get("Crew",{}).get("bShoulder",False):g.press("F1")
        x,y=grid(s["Pilot"])
        trip.walk_or_fly(x,17.8,.64)
        trip.walk_or_fly(15046.,17.8,.66)
        guide.face(0.,1.)
        g.press("F7");time.sleep(.70)
        g.capture("00-approaching-lock-service")
        for x,y,tx,ty,name in [(15051.0,17.5,15053.7,22.4,"01-lock-counter"),
                (15055.,18.6,15053.7,22.4,"02-couplings-and-clerk"),
                (15065.,17.8,15078.4,25.7,"03-freight-court"),(15076.,21.3,15078.4,25.7,"04-freight-scale")]:
            trip.walk_or_fly(x,y,.63)
            guide.face(math.degrees(math.atan2(ty-y,tx-x)),1.)
            time.sleep(.68);g.capture(name)
            st=g.state();locations.append(dict(photo=name,world_metres=grid(st["Pilot"]),epoch=st.get("EpochSeconds",0.)))
        if args.frontage:
            trip.walk_or_fly(15069.9,20.8,.63)
            for x,y,tx,ty,name in [(15069.9,34.8,15054.,42.5,"04a-postal-frontage"),
                    (15070.2,38.4,15070.2,46.9,"04b-approaching-arcade"),
                    (15070.2,42.0,15079.,41.7,"04c-under-the-cloth"),
                    (15070.3,46.5,15085.,41.2,"04d-north-side-pump-yard"),
                    (15070.2,37.1,15054.,41.3,"04e-return-through-the-arcade")]:
                trip.walk_or_fly(x,y,.60)
                guide.face(math.degrees(math.atan2(ty-y,tx-x)),3.)
                time.sleep(.65);g.capture(name)
                st=g.state();locations.append(dict(photo=name,world_metres=grid(st["Pilot"]),epoch=st.get("EpochSeconds",0.)))
            trip.walk_or_fly(15070.2,20.0,.64)
        g.press("F1");guide.face(180.,-3.)
        trip.walk_or_fly(15076.,17.8,.93)
        trip.walk_or_fly(15050.,17.8,.93)
        guide.face(28.,2.);time.sleep(.75);g.capture("05-return-with-the-porter")
        g.press("F8");time.sleep(1.5)
        (g.data/"market.json").write_text(json.dumps(locations,indent=2))
    finally:
        if g.window():g.quit()


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("archive");p.add_argument("profile");p.add_argument("--frontage",action="store_true");run(p.parse_args())
