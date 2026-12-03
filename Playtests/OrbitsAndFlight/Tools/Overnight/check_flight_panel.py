"""Rectify the real cockpit plane, then compare photographed needles and horizon with independent motion telemetry."""
import argparse, csv, math, json
from pathlib import Path
import numpy as np
import cv2
from PIL import Image, ImageDraw
from scipy.spatial.transform import Rotation

cv2.setNumThreads(1)
root=Path(__file__).resolve().parents[2]
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("profile", help="Recorded Tern flight under Build/Evidence")
parser.add_argument("--mark", action="append", default=[], metavar="FRAME,DEGREES,Y")
args=parser.parse_args()
profile=root/"Build/Evidence"/args.profile
take=next(x.parent for x in (profile/"User/Saved/Films").glob("*/closed.txt"))
out=profile/"Review"
out.mkdir(exist_ok=True)
with (root/"Content/SurveyData/PortCraft.csv").open(encoding="utf-8-sig") as f:
    capacity=float(next(csv.DictReader(f))["PropellantKg"])
def vec(row,k,axes="xyz"):
    return np.array([float(row[k+"_"+a]) for a in axes])
def rot(row,k):
    return Rotation.from_quat(vec(row,k+"_q","xyzw"))
def truth(row):
    p=vec(row,"ship")
    up=p/np.linalg.norm(p)
    vel=vec(row,"velocity_ms")
    vs=vel@up
    body=rot(row,"ship").inv().apply(up)
    return dict(frame=int(row["frame"]),time=round(float(row["t_s"]),4),world=row["body"],
        speed=round(float(np.linalg.norm(vel-up*vs)),2),vertical=round(float(vs),2),
        fuel=round(float(row["duty_fuel_kg"])/capacity*100,2),
        agl=round(float((np.linalg.norm(p)-float(row["ground_radius_cm"]))/100),2),
        pitch=round(math.degrees(math.asin(body[0])),2),
        bank=round(math.degrees(math.atan2(-body[1],body[2])),2),
        gear=round(float(row["gear_travel"]),2))
def panel(row):
    image=cv2.imread(str(take/"Frames"/('%06d.jpg'%int(row["frame"]))))
    h,w=image.shape[:2]
    corners=np.array([[238.7,-51.5,67.3],[238.7,51.5,67.3],[227.,51.5,32.1],[227.,-51.5,32.1]])
    rel=rot(row,"ship").apply(corners)+vec(row,"ship")-vec(row,"eye")
    xyz=rot(row,"eye").inv().apply(rel)
    focal=.5*w/math.tan(math.radians(41))
    uv=np.stack([.5*w+focal*xyz[:,1]/xyz[:,0],.5*h-focal*xyz[:,2]/xyz[:,0]],axis=1)
    warp=cv2.getPerspectiveTransform(uv.astype("float32"),np.float32([[0,0],[1408,0],[1408,512],[0,512]]))
    return cv2.warpPerspective(image,warp,(1408,416))
def needle(image,x,limit):
    hsv=cv2.cvtColor(image,cv2.COLOR_BGR2HSV)
    y,z=np.mgrid[0:416,0:1408]
    radius=np.hypot(z-x,y-221)
    mask=(radius>32)&(radius<135)&(hsv[:,:,0]>4)&(hsv[:,:,0]<32)&(hsv[:,:,1]>93)&(hsv[:,:,2]>100)
    if mask.sum()<38:return None
    ang=math.degrees(math.atan2(float(np.median(y[mask]-221)),float(np.median(z[mask]-x))))
    return round(((ang-132+180)%360-180 if 120<ang<132 else (ang-132)%360)*limit/276,2)
def horizon(image):
    # At the painted horizon, blue lies above brown. Ignore the fixed centre mark.
    a=image[99:334,466:940].astype(float)
    diff=a[:,:,0]-a[:,:,2]
    sky=(diff>17)
    land=(diff< -16)
    points=[]
    for x in range(0,474,3):
        above=np.flatnonzero(sky[:,x])
        below=np.flatnonzero(land[:,x])
        if above.size and below.size and 0<below[-1]-above[-1] and below[0]-above[-1]<17 and below[0]-above[-1]>0:
            points.append([x+466,(above[-1]+below[0])/2+99])
    if len(points)<8:return None
    sample=np.array(points)
    slope,y0=np.polyfit(sample[:,0]-704,sample[:,1],1)
    return dict(bank=round(math.degrees(math.atan(-slope)),2),pitch=round((y0-216)/6/math.hypot(1,slope),2))
with (take/"frames.csv").open() as f:
    rows=[r for r in csv.DictReader(f) if r["camera_mode"]=="0" and r["duty_phase"]=="2" and r["flight_rig"]=="0"]
if not rows:raise ValueError("No cockpit frames")
times=np.array([float(r["t_s"]) for r in rows])
picks=np.unique(np.linspace(0,len(rows)-1,7).astype(int))
result=[]
sheet=Image.new("RGB",(930,228*len(picks)),(14,18,22))
draw=ImageDraw.Draw(sheet)
for i,k in enumerate(picks):
    r=rows[k]
    ref=truth(r)
    view=panel(r)
    observed=dict(speed=needle(view,227,200),fuel=needle(view,1181,100),attitude=horizon(view))
    sheet.paste(Image.fromarray(cv2.cvtColor(view,cv2.COLOR_BGR2RGB)).resize((700,207)),(0,i*228))
    draw.multiline_text((711,i*228+13),f'Frame {ref["frame"]}   {ref["time"]:.2f} s\n\nMotion log\n{ref["speed"]:.1f} m/s   {ref["fuel"]:.1f}% fuel\n{ref["agl"]:.1f} m AGL   V/S {ref["vertical"]:+.1f}\nPitch {ref["pitch"]:+.1f}   Bank {ref["bank"]:+.1f}\nGear travel {ref["gear"]:.2f}',fill="white",spacing=6)
    result.append(dict(telemetry=ref,photographed=observed))
sheet.save(out/"instrument-check.jpg",quality=93)
(out/"instrument-check.json").write_text(json.dumps(result,indent=2))

# A gauge can show the previous rendered state. All visible readings must fit
# one pose in the window. Do not combine the best values from different frames.
limits = dict(speed=3.5, fuel=2., bank=2.5, pitch=2.)
window = .08

def compare(reading, reference):
    errors = {}
    for key, value in reading.items():
        if value is None:
            continue
        expected = reference[key]
        if key == "speed":
            expected = min(200., expected)
        diff = value - expected
        if key == "bank":
            diff = (diff + 180.) % 360. - 180.
        errors[key] = abs(diff)
    return errors

def score(errors):
    return max((value / limits[k] for k, value in errors.items()), default=float("inf"))

samples = []
for i in np.unique(np.linspace(0, len(rows)-1, 45).astype(int)):
    view = panel(rows[i])
    reading = dict(speed=needle(view, 227, 200), fuel=needle(view, 1181, 100))
    reading.update(horizon(view) or {})
    start = np.searchsorted(times, times[i] - window)
    recent = [truth(row) for row in rows[start:i+1]]
    best = min(reversed(recent), key=lambda ref: score(compare(reading, ref)))
    errors = compare(reading, best)
    samples.append(dict(actual=recent[-1], matched=best["frame"], read=reading,
                        errors={k:round(v, 3) for k,v in errors.items()},
                        flags=[k for k,v in errors.items() if v > limits[k]],
                        unread=[k for k in limits if k not in errors]))

control = next((s for s in samples if not s["flags"] and not s["unread"]), None)
planted = {}
if control:
    for key, delta in dict(speed=70., fuel=30., bank=25., pitch=20.).items():
        altered = dict(control["read"])
        altered[key] += delta
        ref = next(truth(r) for r in rows if int(r["frame"]) == control["matched"])
        planted[key] = bool(compare(altered, ref)[key] > limits[key])
summary = dict(samples=len(samples), complete=sum(not s["flags"] and not s["unread"] for s in samples),
               compared={k:sum(k in s["errors"] for s in samples) for k in limits},
               flagged={k:sum(k in s["flags"] for s in samples) for k in limits},
               seeded=planted, limits=limits, window_seconds=window)
(out/"instrument-audit.json").write_text(json.dumps(dict(summary=summary, samples=samples), indent=2)
                                        + "\n", encoding="utf-8")
print(json.dumps(summary))
if not all(planted.get(k) for k in limits):
    raise RuntimeError("Could not validate the four instrument controls")

# When the horizon is outside the display, an observer can identify a printed
# pitch mark by frame, label and approximate image row. Fit the photographed
# line without reading the flight state. Keep these results separate.
ladder = []
by_frame = {int(row["frame"]):i for i,row in enumerate(rows)}
for mark in args.mark:
    frame, label, y = map(int, mark.split(","))
    i = by_frame[frame]
    region = panel(rows[i])[y-18:y+19, 649:760].astype(float)
    blue, green, red = np.moveaxis(region, 2, 0)
    yy, xx = np.nonzero((red > 35) & (red > .42*blue) & (blue > red*.86) & (green > 40))
    x = xx - 55
    h = yy + y - 18
    if len(x) < 35 or np.ptp(x) < 55:
        raise ValueError(f"Unreadable pitch mark at {frame}")
    slope, mid = np.polyfit(x,h,1)
    good = np.abs(h-mid-slope*x) < 3.
    if np.count_nonzero(good) < 30 or np.ptp(x[good]) < 55:
        raise ValueError(f"Uncertain line at {frame}")
    slope, mid = np.polyfit(x[good],h[good],1)
    observed = dict(bank=round(math.degrees(math.atan(-slope)), 2),
                    pitch=round(label+(mid-216)/6/math.hypot(1,slope), 2))
    recent = [truth(r) for r in rows[np.searchsorted(times,times[i]-window):i+1]]
    best = min(reversed(recent), key=lambda ref: score(compare(observed,ref)))
    errors = compare(observed,best)
    wrong = dict(observed,pitch=observed["pitch"]+10.)
    if score(compare(wrong,best)) <= 1:
        raise RuntimeError("The mislabelled pitch mark was not detected")
    ladder.append(dict(frame=frame, mark_deg=label, approximate_y=y, observed=observed,
                       matched=best["frame"], errors=errors, passed=bool(score(errors)<=1)))
if ladder:
    (out/"ladder-audit.json").write_text(json.dumps(ladder, indent=2)+"\n", encoding="utf-8")
    print("Manually identified pitch marks", sum(item["passed"] for item in ladder), "/", len(ladder))
