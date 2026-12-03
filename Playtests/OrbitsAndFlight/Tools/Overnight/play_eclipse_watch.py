"""Work the station's berth power board using Windows keys and the propagated shadow."""
import argparse
import json
import os
from pathlib import Path
import sys
import time

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT.parent/"Production/Playtest"))
from native_play import Game
from journal_lifecycle import seed


def phase(record):
    return record.get("Phase","Off").split("::")[-1]


def run(args):
    os.environ.update(STAR_PLAYTEST_ARCHIVE=args.archive,STAR_PLAYTEST_AUDIO="1",STAR_PLAYTEST_FRAME_TRACE="1")
    game=Game("CrewDevelopment",args.profile);seed(game,args.source)
    result={"archive":args.archive,"checks":{}}
    samples=game.data/"power.jsonl"
    def state(label):
        journal=game.state();record=journal.get("PowerWatch",{})
        line={"event":label,"epoch":journal.get("EpochSeconds",0.),"generation":journal.get("Generation"),
            "world":journal.get("Planet"),"station":journal.get("Station",{}).get("Access"),
            "radiators":journal.get("Station",{}).get("Thermal",{}),"board":record}
        with samples.open("a",encoding="utf8") as out:out.write(json.dumps(line)+"\n")
        return line
    try:
        game.start(diagnostics="survey.Film 1")
        start=state("at the station")
        if not str(start["station"]).endswith(("Berthed","Interior")):raise RuntimeError(start)
        game.press("F2");time.sleep(.4)
        d=state("berth power dispatch")
        if phase(d["board"])!="Dispatch" or not d["board"].get("Ingress"):raise RuntimeError(d)
        result["ingress_s"]=d["board"]["Ingress"];result["egress_s"]=d["board"]["Egress"]
        game.capture("01-watch-desk")
        if args.film:game.press("F7")
        game.press("ENTER")
        def work(tended,restore):
            t=time.monotonic();selected=False;resumed=False;seen=set();clocked=False
            while time.monotonic()-t<340.:
                st=state("tended" if tended else "unattended")
                f=st["board"];p=phase(f)
                if p in ("Safe","Missed"):
                    game.key("E",False);return st
                if p not in ("Waiting","OnWatch"):raise RuntimeError(st)
                if tended and not selected:
                    game.press("1");game.press("2");game.key("E",True);selected=True
                if p=="OnWatch" and "sun" not in seen:
                    seen.add("sun");game.capture("02-before-ingress")
                if f.get("bUmbra") and "shadow" not in seen:
                    seen.add("shadow");game.capture("03-array-in-umbra")
                    if st["radiators"].get("PanelK"):
                        game.key("V",True);time.sleep(.65);game.capture("03a-radiator-temperatures");game.key("V",False)
                    if not args.film:game.press("F1");game.capture("04-berth-in-shadow");game.press("F1")
                if restore and f.get("bUmbra") and 7.<f.get("TenderWh",0.)<48. and not resumed:
                    game.key("E",False);game.press("F2");time.sleep(.4)
                    a=state("frozen electrical board");time.sleep(1.2);b=state("frozen board second sample")
                    result["checks"]["pause_holds_epoch"]=abs(a["epoch"]-b["epoch"])<.02
                    game.quit();game.start(diagnostics="survey.Film 1")
                    c=state("reloaded frozen board");resumed=True
                    result["checks"]["saved_bus_and_phase"]=(phase(c["board"])=="OnWatch" and c["board"].get("bPaused") and
                        abs(c["board"].get("TenderWh",0.)-b["board"].get("TenderWh",0.))<.001)
                    if b["radiators"].get("PanelK"):
                        result["checks"]["saved_panel_temperatures"]=(c["radiators"]==b["radiators"])
                    game.press("ENTER");game.key("E",True)
                if f.get("TenderWh",0.)>=51.999 and not clocked:
                    game.capture("05-ferry-pack-ready");clocked=True
                time.sleep(.85)
            raise TimeoutError("Orbital watch did not reach handover")
        if args.loss:
            miss=work(False,False);game.capture("loss-held-at-berth")
            result["checks"]["untended_loses"]=phase(miss["board"])=="Missed"
            if not result["checks"]["untended_loses"]:raise RuntimeError(miss)
            game.press("ENTER");time.sleep(.55)
        won=work(True,args.restore);f=won["board"]
        result["checks"]["charged_at_sunrise"]=phase(f)=="Safe" and f.get("bComplete") and f.get("TenderWh",0.)>=51.999
        result["handover"]=won;game.capture("06-ferry-handover")
        if args.film:time.sleep(2.);game.press("F8");time.sleep(1.2)
        game.press("ENTER");time.sleep(.5);state("returned to the station")
        game.quit();game.start();last=state("restart after handover")
        result["checks"]["return_lamp_persists"]=last["board"].get("bComplete",False) and phase(last["board"])=="Off"
        if not all(result["checks"].values()):raise RuntimeError(result)
    finally:
        if game.window():game.key("E",False);game.quit()
        (game.data/"result.json").write_text(json.dumps(result,indent=2),encoding="utf8")
        print(json.dumps(result.get("checks"),indent=2),flush=True)

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("archive");p.add_argument("profile")
    p.add_argument("--source",type=Path,default=ROOT/"Build/Evidence/OvernightTransitStation/User/Saved/SaveGames")
    p.add_argument("--loss",action="store_true");p.add_argument("--restore",action="store_true");p.add_argument("--film",action="store_true")
    run(p.parse_args())
