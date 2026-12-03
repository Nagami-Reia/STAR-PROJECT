"""Compare the compact layout with its starting layout and integrate 60 years for orbit crossings."""
from dataclasses import replace
from itertools import combinations
import json
from pathlib import Path

import numpy as np
import system_model as model
from system_model import DAY, YEAR, STAR_MU
from export import DATA


def spacing(bodies):
    pairs = sorted(bodies,key=lambda p:p.sma)
    return {(a.name+"-"+b.name): (b.sma*(1-b.eccentricity)-a.sma*(1+a.eccentricity)) /
            ((a.sma+b.sma)*.5*((a.mu+b.mu)/(3*STAR_MU))**(1/3)) for a,b in zip(pairs,pairs[1:])}


def main():
    catalogue=model.PLANETS
    original=[replace(p,sma=a) for p,a in zip(catalogue,(4.68e6,2.89e6,12.93e6,3.41e6))]
    solution=model.nbody(60.*YEAR,rtol=1.e-11,max_step=14400.,dense=False)
    states=solution.y.T.reshape(-1,5,6)
    mus=np.array([STAR_MU,*(p.mu for p in catalogue)])
    # Measurement is on every accepted RK step. Report maxima, not just the two endpoints.
    initial_energy=None
    maximum_drift=0.
    minimum={p.name:float("inf") for p in catalogue}
    maximum={p.name:0. for p in catalogue}
    min_separation={a.name+"-"+b.name:float("inf") for a,b in combinations(catalogue,2)}
    for start in range(0,len(states),4096):
        state=states[start:start+4096]
        energy=.5*np.einsum("b,tbc,tbc->t",mus,state[:,:,3:],state[:,:,3:])
        for i,j in combinations(range(5),2):
            dist=np.linalg.norm(state[:,i,:3]-state[:,j,:3],axis=1)
            energy-=mus[i]*mus[j]/dist
            if i:
                key=catalogue[i-1].name+"-"+catalogue[j-1].name
                min_separation[key]=min(min_separation[key],float(dist.min()))
            else:
                name=catalogue[j-1].name
                minimum[name]=min(minimum[name],float(dist.min()))
                maximum[name]=max(maximum[name],float(dist.max()))
        if initial_energy is None:
            initial_energy=energy[0]
        maximum_drift=max(maximum_drift,float(max(abs(energy/initial_energy-1))))
    ordered=sorted(catalogue,key=lambda p:p.sma)
    report=dict(years=60,accepted_states=len(states),original_clearance_mutual_hill=spacing(original),
                chosen_clearance_mutual_hill=spacing(catalogue),minimum_radius_km=minimum,
                maximum_radius_km=maximum,minimum_pair_distance_km=min_separation,
                maximum_relative_energy_error=maximum_drift,
                radial_ranges_remain_disjoint=all(maximum[a.name]<minimum[b.name] for a,b in zip(ordered,ordered[1:])))
    (DATA/"Stability.json").write_text(json.dumps(report,indent=2)+"\n")
    print(json.dumps(report,indent=2))


if __name__=="__main__":
    main()
