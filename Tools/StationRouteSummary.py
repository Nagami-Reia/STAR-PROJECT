"""Reduce route CSVs without mixing cold, warm, diagnostic and film passes."""
import csv
import math
import statistics as st
import sys
from pathlib import Path

root=Path(sys.argv[1])
header=["stage","height","pass","leg","n","median_ms","p95_ms","gpu_p50","gpu_p95","game_p50","render_p50","draws_p50","primitives_p50","peak_local_mib"]
def distribution(rows):
    def values(key): return sorted(float(r[key]) for r in rows)
    def p95(key):
        v=values(key)
        return v[math.ceil(len(v)*.95)-1]
    return [len(rows),st.median(values("wall_ms")),p95("wall_ms"),st.median(values("gpu_ms")),p95("gpu_ms"),
            st.median(values("game_ms")),st.median(values("render_ms")),st.median(values("draws")),
            st.median(values("primitives")),max(values("local_mib"))]
with (root/"summary.csv").open("w",newline="") as out:
    writer=csv.writer(out);writer.writerow(header)
    for path in sorted(root.glob("*/*/frames.csv")):
        rows=list(csv.DictReader(path.open()))
        for label,index in [("cold",{0}),("warm-1",{1}),("warm-2",{2}),("warm-3",{3}),("warm",{1,2,3}),("hidden",{4}),("flat",{5})]:
            subset=[r for r in rows if int(r["pass"]) in index]
            for leg in ["all","backlight","oblique","rim","strafe","joint"]:
                data=subset if leg=="all" else [r for r in subset if r["leg"]==leg]
                writer.writerow([path.parents[1].name,path.parent.name,label,leg,*distribution(data)])
