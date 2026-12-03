"""Find transits, close approaches and station eclipses on the converged GMAT trajectories."""
import csv
import json
from pathlib import Path
from itertools import combinations
import numpy as np
from scipy.interpolate import CubicHermiteSpline
from scipy.optimize import brentq, minimize_scalar
from gmat_orbits import DEFAULT_GMAT, WORK, states_from_spk
from system_model import DAY, YEAR, PLANETS, STAR_RADIUS
from export import DATA, CONTENT


def disc_geometry(observer, foreground, radius):
    sun = -observer
    target = foreground-observer
    ds = np.linalg.norm(sun,axis=-1)
    df = np.linalg.norm(target,axis=-1)
    dot = np.einsum("...j,...j->...", sun, target)
    separation = np.arctan2(np.linalg.norm(np.cross(sun, target),axis=-1),dot)
    a = np.arcsin(np.minimum(1., STAR_RADIUS/ds))
    b = np.arcsin(np.minimum(1., radius/df))
    return separation, a, b, df < ds


def overlap(d, a, b):
    """Fraction of a uniformly bright stellar disc occulted by a second circular disc."""
    if d >= a+b:
        return 0.
    if d <= abs(a-b):
        return min(1., b*b/(a*a))
    x=(d*d+a*a-b*b)/(2*d)
    h=np.sqrt(max(0.,a*a-x*x))
    area=a*a*np.arccos(np.clip(x/a,-1,1))+b*b*np.arccos(np.clip((d-x)/b,-1,1))-d*h
    return float(area/(np.pi*a*a))


def eclipses(geometry, times, observer, foreground):
    def margin(t):
        d,a,b,near=geometry(t)
        return np.where(near,d-a-b,1.)
    sampled = margin(times)
    ingress = times[0] if sampled[0] < 0 else None
    results = []
    for i in np.flatnonzero((sampled[:-1] < 0) != (sampled[1:] < 0)):
        root = brentq(margin,times[i],times[i+1],xtol=.005)
        if sampled[i] >= 0:
            ingress=root
        elif ingress is not None:
            middle=minimize_scalar(lambda t:geometry(t)[0],bounds=(ingress,root),method="bounded",
                                   options={"xatol":.01}).x
            d,a,b,_=geometry(middle)
            results.append(dict(observer=observer, foreground=foreground, ingress_s=round(float(ingress),3),
                                maximum_s=round(float(middle),3), egress_s=round(float(root),3),
                                obscured_fraction=round(overlap(d,a,b),7)))
            ingress=None
    return results


def roots_of_approach(tracks,times,i,j):
    def range_km(t):
        return np.linalg.norm(tracks[i](t)-tracks[j](t),axis=-1)
    distances=range_km(times)
    minima=np.flatnonzero((distances[1:-1]<distances[:-2]) & (distances[1:-1]<distances[2:]))+1
    results=[]
    for n in minima:
        test=minimize_scalar(range_km,bounds=(times[n-1],times[n+1]),method="bounded")
        results.append(dict(first=PLANETS[i].name, second=PLANETS[j].name,
                            epoch_s=round(float(test.x),2), distance_km=round(float(test.fun),2)))
    return results


def write_csv(path, rows):
    if not rows:
        raise ValueError(f"No events found in {path.name}")
    with path.open("w", newline="", encoding="utf-8") as f:
        writer=csv.DictWriter(f,fieldnames=rows[0].keys())
        writer.writeheader()
        writer.writerows(rows)


def generate():
    source=WORK/(WORK/"result.txt").read_text().strip()
    knots=np.arange(0.,YEAR+1.,1800.)
    states=states_from_spk(DEFAULT_GMAT,source,knots)
    tracks=[CubicHermiteSpline(knots,states[:,i,:3],states[:,i,3:]) for i in range(len(PLANETS))]
    # 5 minutes resolves the narrowest possible crossing of these finite stellar discs.
    grid=np.arange(0.,YEAR+1.,300.)
    event_list=[]
    for i, observer in enumerate(PLANETS):
        for j, body in enumerate(PLANETS):
            if body.sma >= observer.sma:
                continue
            geometry=lambda t:disc_geometry(tracks[i](t),tracks[j](t),body.radius)
            event_list.extend(eclipses(geometry,grid,observer.name,body.name))
    data=np.load(WORK/"station/states.npz")
    station=CubicHermiteSpline(data["time"],data["states"][:,:3],data["states"][:,3:])
    def station_geometry(t):
        meridian=tracks[0](t)
        return disc_geometry(meridian+station(t),meridian,PLANETS[0].radius)
    station_events=eclipses(station_geometry,data["time"],"Research Station","Meridian")
    all_events=sorted(event_list+station_events,key=lambda e:e["ingress_s"])
    write_csv(DATA/"Eclipses.csv",all_events)
    import shutil
    shutil.copyfile(DATA/"Eclipses.csv",CONTENT/"Eclipses.csv")
    pairs=[]
    for i,j in combinations(range(4),2):
        pairs.extend(roots_of_approach(tracks,knots,i,j))
    write_csv(DATA/"CloseApproaches.csv",sorted(pairs,key=lambda e:e["epoch_s"]))
    print(json.dumps(dict(station=len(station_events),transits=len(event_list),close_approaches=len(pairs),
                          first_station=station_events[0],first_transit=min(event_list,key=lambda e:e["ingress_s"])),indent=2))


if __name__=="__main__":
    generate()
