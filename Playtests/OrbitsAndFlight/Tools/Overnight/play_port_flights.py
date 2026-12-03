"""Drive a complete port operation with Windows keys and mouse in a separate packaged-game profile."""
import argparse,json,os,sys,time,shutil,math
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT.parent/"Production"/"Playtest"))
from native_play import Game,checkpoint
from journal_lifecycle import seed
from fly_air_cover import FlightViews, fly_pass, verify_air
import win32gui

def phase(state):
    return state.get("Phase","Off").split("::")[-1]

def run(args):
    os.environ.update(STAR_PLAYTEST_ARCHIVE=args.archive,STAR_PLAYTEST_FRAME_TRACE="1",STAR_PLAYTEST_AUDIO="1")
    game=Game("CrewDevelopment",args.profile)
    seed(game,args.source)
    out=game.data; route=out/"sortie.jsonl"
    def sample(tag):
        s=game.state();f=s.get("PortFlight",{})
        rec={"event":tag,"time":time.time(),"generation":s.get("Generation"),"body":s.get("Planet","Meridian"),"flight":f}
        with route.open("a",encoding="utf8") as h:h.write(json.dumps(rec)+"\n")
        return f
    try:
        game.start(diagnostics="survey.Film 1")
        home=sample("on apron")
        if phase(home)=="Off":
            game.press("F2",.24)
        time.sleep(1.)
        f=sample("flight desk")
        if phase(f)!="Dispatch":raise RuntimeError("Flight desk did not open: "+json.dumps(f))
        if args.circuit:game.press("2")
        if args.air_cover:game.press("3")
        if args.traffic is not None:
            cur=f.get("Traffic",4)
            for _ in range(5):
                if cur==args.traffic:break
                game.press("T");cur=0 if cur>=16 else cur+4
        game.capture("dispatch")
        if args.film:game.press("F7")
        game.press("ENTER",.21);time.sleep(1.)
        f=sample("launch")
        if phase(f)!="Flying":raise RuntimeError("Duty ship did not leave: "+json.dumps(f))
        game.capture("departure")
        if args.fail:
            if not args.air_cover:game.press("G")
            start=time.monotonic()
            while phase(f)=="Flying" and time.monotonic()-start<150:
                time.sleep(2.);f=sample("missed-window run")
            if phase(f)!="Missed":raise RuntimeError("No failure debrief")
            game.capture("missed-window");f=sample("failed normally")
            game.press("ENTER");time.sleep(.6);f=sample("retry")
            if phase(f)!="Flying":raise RuntimeError("Retry failed")
        start=time.monotonic();seen=set();restarted=False;cam=False;issued=False
        views=FlightViews() if args.air_cover and args.cockpit else None
        if not args.air_cover:game.key("E",True)
        while time.monotonic()-start<195:
            f=sample("flying")
            stage=f.get("Leg",0)
            if phase(f)=="Safe":break
            if phase(f)!="Flying":raise RuntimeError("Unexpected phase: "+json.dumps(f))
            if stage not in seen:
                seen.add(stage);game.capture("block-"+str(stage+1))
            if args.reload and stage==1 and not restarted:
                game.key("E",False);before=sample("pre-restart");game.quit();time.sleep(.4)
                closed_state=max((checkpoint(path) for path in game.saves()),key=lambda state:state.get("Generation",0))
                stored=closed_state["PortFlight"]
                (out/"last-closed-flight.json").write_text(json.dumps(stored,indent=2))
                game.start(diagnostics="survey.Film 1");f=sample("restored flight")
                if phase(f)!="Flying" or f.get("Leg",0)!=before.get("Leg",0):raise RuntimeError("Flight checkpoint mismatch")
                sources,actual=stored.get("NearbyTraffic",[]),f.get("NearbyTraffic",[])
                if sources:
                    if len(sources)!=len(actual):raise RuntimeError("Traffic count changed on opening the journal")
                    dt=f.get("Seconds",0.)-stored.get("Seconds",0.)
                    if not 0.<=dt<4.:raise RuntimeError(f"Unexpected restart interval {dt}")
                    errors=[]
                    for i,(old,new) in enumerate(zip(sources,actual)):
                        pos=old.get("PositionM",[0.]*3);vel=old.get("VelocityMS",[0.]*3)
                        expected=[x+v*dt for x,v in zip(pos,vel)]
                        residual=math.dist(new.get("PositionM",[0.]*3),expected)
                        dv=math.dist(new.get("VelocityMS",[0.]*3),vel)
                        errors.append(dict(craft=i,position_extrapolation_residual_m=residual,velocity_change_ms=dv))
                    report=dict(seconds_elapsed=dt,craft=len(actual),measured=errors,
                                worst_position_residual_m=max(x["position_extrapolation_residual_m"] for x in errors))
                    trace=out/"User/Saved/Inspection/traffic-restore.csv"
                    if trace.is_file():
                        import csv
                        with trace.open(encoding="utf-8-sig",newline="") as source:
                            raw=list(csv.DictReader(source))
                        if len(raw)!=len(sources):raise RuntimeError("Incomplete first-tick traffic receipt")
                        exact=[]
                        for entry,old in zip(raw,sources):
                            p0=old.get("PositionM",[0.]*3);v0=old.get("VelocityMS",[0.]*3)
                            exact.append(dict(craft=int(entry["craft"]),rendered_position_error_m=math.dist(p0,[float(entry["p"+a]) for a in "xyz"]),
                                              saved_velocity_error_ms=math.dist(v0,[float(entry["v"+a]) for a in "xyz"])))
                        report["before_first_integration"]=exact
                        if max(max(e["rendered_position_error_m"],e["saved_velocity_error_ms"]) for e in exact)>.0001:
                            raise RuntimeError("Fleet restoration changed the saved state")
                    (out/"traffic-reload.json").write_text(json.dumps(report,indent=2))
                    # A continuous second observation may differ by its physically permitted acceleration.
                    if report["worst_position_residual_m"]>45.*dt*dt+.25:
                        raise RuntimeError("Restored traffic lies outside its reachable positions")
                if args.air_cover:
                    if stored.get("Air",{}).get("Stores",{})!=f.get("Air",{}).get("Stores",{}):
                        raise RuntimeError("Restart changed the flight magazine")
                else:game.key("E",True)
                restarted=True
            if not args.air_cover and stage==1 and not issued:
                game.press("Z");issued=True
            if views:views.update(game,f)
            if not args.air_cover and args.cockpit and not cam and stage==1:
                game.press("F1");game.capture("crew-eye");cam=True
            if args.air_cover:fly_pass(game,f)
            elif f.get("Contract","Express").endswith("Express") and stage>0 and not f.get("bReleasedClaim",False):
                width,height=win32gui.GetClientRect(game.hwnd)[2:]
                # A real hand press is needed while the aircraft is inside the relay circle.
                # Pulse readiness and approach are recorded by the journal on every F5.
                if f.get("Recharge",1.)>.998:
                    game.click(width//2,height//2)
            if stage==2 and cam:
                game.press("F1");cam=False
            time.sleep(.64)
        game.key("E",False)
        if phase(f)!="Safe":raise RuntimeError("No safe debrief: "+json.dumps(f))
        game.capture("safe-debrief");f=sample("public record")
        if args.film:time.sleep(1.5)
        game.press("ENTER");time.sleep(.7)
        closed=sample("back at the original survey")
        if args.film:time.sleep(.65);game.press("F8");time.sleep(.85)
        if phase(closed)!="Off":raise RuntimeError("Did not return to the survey")
        game.quit();game.start();reopened=sample("consequence after restarting")
        if reopened.get("Completed",0)!=closed.get("Completed",0):raise RuntimeError("Missing persistent consequence")
        result={"archive":args.archive,"mission":f.get("Contract","EPortContract::Express"),"completed":closed.get("Completed",0),
                "phases":sorted(seen),"elapsed_game_s":f.get("Seconds",0),"pulses":f.get("Pulses",0),"signal":f.get("Integrity",1.),
                "failed_then_retried":args.fail,"restarted_in_flight":restarted,"restarted_after_debrief":True}
        if args.air_cover:
            result.update(mission="Air Cover",**verify_air(f))
        (out/"result.json").write_text(json.dumps(result,indent=2))
        print(json.dumps(result),flush=True)
    finally:
        if game.window():game.key("E",False);game.quit()
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("archive");p.add_argument("profile")
    p.add_argument("--air-cover",action="store_true");p.add_argument("--source",type=Path);p.add_argument("--fail",action="store_true");p.add_argument("--reload",action="store_true")
    p.add_argument("--film",action="store_true");p.add_argument("--circuit",action="store_true");p.add_argument("--cockpit",action="store_true")
    p.add_argument("--traffic",type=int,choices=[0,4,8,12,16]);run(p.parse_args())
