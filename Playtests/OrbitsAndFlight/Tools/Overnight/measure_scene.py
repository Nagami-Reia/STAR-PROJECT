"""Measure a moving 1080p scene with Unreal's D3D12 profiler and Windows GPU memory counters."""
import argparse
import csv
import json
import math
import os
from pathlib import Path
import subprocess
import sys
import threading
import time

import win32pdh

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT.parent/"Production/Playtest"))
sys.path.insert(0,str(ROOT/"Tools"))
from native_play import Game
from field_district_trip import FieldTrip
from meridian_trip import MeridianTrip,grid
from measure_routes import wait_for_trace
from ReviewRouteGPU import read_trace
from journal_lifecycle import seed
from fly_air_cover import fly_pass,air_record


class MemorySamples:
    def __init__(self,pid):
        self.pid=pid;self.samples=[];self.adapter=[];self.stop=threading.Event()
        self.query=win32pdh.OpenQuery()
        _,instances=win32pdh.EnumObjectItems(None,None,"GPU Process Memory",win32pdh.PERF_DETAIL_WIZARD)
        self.counters={}
        for inst in instances:
            if inst.startswith("pid_"+str(pid)+"_"):
                path=win32pdh.MakeCounterPath((None,"GPU Process Memory",inst,None,0,"Dedicated Usage"))
                self.counters[inst]=win32pdh.AddCounter(self.query,path)
        if not self.counters:raise RuntimeError("Windows has no dedicated video memory counter for this game process")
        self.proc=subprocess.Popen(["nvidia-smi","--query-gpu=memory.used,memory.total","--format=csv,noheader,nounits","-lms","500"],
            stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,text=True,creationflags=subprocess.CREATE_NO_WINDOW)
        self.thread=threading.Thread(target=self.sample,daemon=True)
        self.reader=threading.Thread(target=self.read_adapter,daemon=True)
        self.thread.start();self.reader.start()

    def read_adapter(self):
        for line in self.proc.stdout:
            numbers=[v.strip() for v in line.split(",")]
            if len(numbers)==2 and all(n.isdigit() for n in numbers):
                self.adapter.append((time.monotonic(),int(numbers[0]),int(numbers[1])))

    def sample(self):
        while not self.stop.is_set():
            win32pdh.CollectQueryData(self.query)
            values={name:win32pdh.GetFormattedCounterValue(counter,win32pdh.PDH_FMT_LARGE)[1]
                    for name,counter in self.counters.items()}
            self.samples.append((time.monotonic(),values))
            self.stop.wait(.50)

    def finish(self):
        self.stop.set();self.thread.join(2.)
        self.proc.terminate();self.proc.wait(3.);self.reader.join(2.)
        win32pdh.CloseQuery(self.query)
        return {"game_process_id":self.pid,"process_samples":self.samples,"adapter_samples":self.adapter,
            "process_dedicated_peak_mib":round(max(sum(v.values()) for _,v in self.samples)/1048576.,2),
            "nvidia_adapter_used_peak_mib":max(row[1] for row in self.adapter),
            "nvidia_adapter_total_mib":max(row[2] for row in self.adapter)}


def measure(args):
    os.environ.update(STAR_PLAYTEST_ARCHIVE=args.archive,STAR_PLAYTEST_RESOLUTION="1920x1080",
        STAR_PLAYTEST_MAXFPS="0",STAR_PLAYTEST_FRAME_TRACE="1")
    game=Game("CrewDevelopment",args.profile)
    ev=ROOT/"Build/Evidence"
    seed_from={"meridian":ev/"OvernightBaselineMeridianB/User/Saved/SaveGames",
        "redbank":ev/"FerrumReturnShipping03/Ferrum-before-decision-slot0.sav","formation":None,"aircover":ev/"Morning22Flight/checkpoints/redbank"}[args.scene]
    slots=seed(game,args.source or seed_from)
    mem=None
    try:
        diagnostics="r.VSync 0,r.DynamicRes.OperationMode 0,r.ScreenPercentage 100,r.SecondaryScreenPercentage.GameViewport 100,csv.CompressionMode 0"
        game.start(diagnostics=diagnostics)
        s=game.state()
        if args.scene=="redbank":
            route=FieldTrip(game,"Ferrum");route.walk(39.,0.);route.face(180.,0.)
        elif args.scene=="meridian":
            route=MeridianTrip(game,True)
            x,y=grid(s["Pilot"])
            route.walk_or_fly(x,18.,.48)
            route.walk_or_fly(x,17.8,.48)
            route.walk_or_fly(15046.,17.8,.75)
            FieldTrip(game,"Meridian").face(0.,2.3)
        elif args.scene=="aircover":
            game.press("F2");time.sleep(.45);game.press("3");game.press("ENTER");time.sleep(1.)
        else:
            game.press("F2");time.sleep(.45);game.press("2")
            for _ in range(3):game.press("T")
            setup=game.state().get("PortFlight",{})
            if setup.get("Traffic")!=16:raise RuntimeError("Practice field did not select sixteen traffic craft")
            game.press("ENTER");time.sleep(1.3)
        before=game.state();game.capture("start");time.sleep(2.)
        old=list((game.data/"User/Saved/Profiling/CSV").glob("*"))
        mem=MemorySamples(int((game.data/"pid").read_text()))
        game.press("F7")
        if args.scene=="aircover":
            start=time.monotonic()
            while time.monotonic()-start<26.:
                flight=game.state()["PortFlight"]
                if not flight.get("Phase","Off").endswith("Flying"):break
                fly_pass(game,flight);time.sleep(.40)
        elif args.scene=="formation":
            game.key("E",True);time.sleep(17.);game.key("E",False)
        else:
            game.press("W",6.15)
            game.press("RIGHT",.72)
            game.press("LEFT",1.36)
            game.press("RIGHT",.64)
            game.press("W",1.2)
            time.sleep(.8)
        game.press("F8")
        memory=mem.finish();mem=None
        trace=wait_for_trace(game,old)
        after=game.state();game.capture("end")
        metrics=read_trace(trace)
        if args.scene=="aircover":
            a,b=before["PortFlight"],after["PortFlight"]
            motion=math.dist(a.get("PositionM",[0.,0.,0.]),b["PositionM"])
            record=air_record(b)
            if motion<20. or not record["cannon_rounds"] or not record["threats_diverted"]:
                raise RuntimeError("Benchmark did not exercise the airborne encounter")
            metrics["stores_used"]=record
        elif args.scene=="formation":
            a=before["PortFlight"];b=after["PortFlight"]
            motion=math.dist(a["PositionM"],b["PositionM"])
            if a["Traffic"]!=16 or b["Traffic"]!=16 or motion<100.:raise RuntimeError("Traffic circuit did not move")
        else:
            radius=1500000. if args.scene=="meridian" else 4900000.
            motion=radius*math.dist(before["Pilot"]["Direction"],after["Pilot"]["Direction"])
            if motion<3.:raise RuntimeError("Measured walker did not cover three metres: "+str(motion))
        result=dict(scene=args.scene,archive=args.archive,trace=str(trace.relative_to(ROOT)),source=slots,game_motion_m=motion,
            video_settings=diagnostics,**metrics,**memory)
        (game.data/"frame-times.json").write_text(json.dumps(result,indent=2),encoding="utf8")
        print(json.dumps({k:v for k,v in result.items() if k in ("scene","frame_time","gpu_time","process_dedicated_peak_mib",
            "nvidia_adapter_used_peak_mib","nvidia_adapter_total_mib","game_motion_m")},indent=2),flush=True)
    finally:
        if mem:mem.finish()
        if game.window():game.quit()


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("archive");p.add_argument("profile")
    p.add_argument("scene",choices=("meridian","redbank","formation","aircover"));p.add_argument("--source",type=Path)
    measure(p.parse_args())
