"""Register curves on the owner's quarter view to physical stations in the pilot's metre frame."""
import json
import math
from pathlib import Path

import numpy as np
from MatchReference import draw

HERE = Path(__file__).resolve().parent
FIT = json.loads((HERE/"ReferenceStations.json").read_text())
CAM = FIT["views"]["quarter"]


def on_side(u, v, y):
    # Intersection of the calibrated image ray with the longitudinal plane Y=y.
    az, el, roll, distance, scale, cx, cy = CAM
    a,b,r = np.radians([az,el,roll])
    d = np.array([np.cos(a)*np.cos(b),np.sin(a)*np.cos(b),np.sin(b)])
    right = np.array([-np.sin(a),np.cos(a),0.])
    up = np.cross(d,right)
    horizontal = np.cos(r)*right + np.sin(r)*up
    vertical = -np.sin(r)*right + np.cos(r)*up
    ray = -d + horizontal*((u-cx)/(scale*distance)) - vertical*((v-cy)/(scale*distance))
    pos = d*distance + ray*((y-d[1]*distance)/ray[1])
    return np.round(pos,4).tolist()


def main():
    # Upper and lower contours share each section's longitudinal station. The narrow
    # nose and afterbody use the centre-plane outline. The near shoulder is picked on its flank.
    top = [(-6.78,.81,.98),(-6.34,1.15,1.41),(-5.65,1.56,1.65),(-4.65,1.76,1.82),
           (-3.55,1.88,1.95),(-2.35,1.94,2.03),(-1.3,1.88,2.12),(-.4,1.80,2.21),
           (.32,1.71,2.26),(.355,1.70,2.26),(1.40,1.67,2.27),(1.87,1.76,2.23),
           (2.40,1.73,2.14),(3.20,1.65,1.91),(3.90,1.49,1.65),
           (4.70,1.35,1.39),(5.55,1.13,1.04),(6.35,.89,.78),(7.06,.58,.55),(7.70,.18,.34),(7.87,.025,.30)]
    low = [-.42,-.76,-.92,-1.02,-1.08,-1.11,-1.15,-1.11,-1.06,-1.06,-1.01,-.91,-.80,-.73,-.69,-.65,-.47,-.035,.12,.23,.258]
    stations=[[x,w,z0,z] for (x,w,z),z0 in zip(top,low)]
    # The marked corners lie on the visible skin, so projecting the actual built flange and glass
    # reproduces the corner even where the side and plan reference disagree.
    side_glazing = [(385.5,55.,-1.39),(390.5,47.2,-1.22),(399.5,45.3,-1.13),
                    (410.3,47.1,-1.13),(424.,52.1,-.87),(467.2,80.5,-.53),
                    (460.,87.6,-.75),(425.7,86.5,-1.20),(384.8,73.3,-1.30)]
    upper = [(283.,49.,-1.13),(296.4,22.7,-.81),(304.2,13.4,-.65),
             (333.,8.6,-.48),(353.,12.3,-.56),(373.,35.9,-.80)]
    design=json.loads((HERE/"Geometry.json").read_text())
    design["hull"]=stations
    design["lowerEnvelope"]=stations
    design["foreGlass"]=[on_side(*p) for p in side_glazing]
    design["crownTrace"]=[on_side(*p) for p in upper]
    design["pressureCupola"]=[[-2.39,.92,1.90,2.19],[-2.05,1.05,2.01,2.66],[-1.54,1.06,2.05,3.14],
        [-.86,1.02,2.13,3.44],[-.32,.93,2.17,3.42],[.32,.89,2.19,3.36],[.87,.78,2.21,3.12],[1.49,.64,2.22,2.46]]
    # Choose plan stations from the swept overhead outline. At each station the
    # elevation of each edge is constrained by the owner's primary silhouette.
    from scipy.optimize import brentq
    leading_profile=np.array([(18,10.5),(30,8.5),(53,12.),(86,19),(119,28),(151,37),
                               (181,45),(214,54),(242,61),(269,65),(282,63),(303,59),(318,60)])
    trailing_profile=np.array([(18,11.7),(30,19),(60,31),(86,42),(111,53),(138,62),
                                (170,70),(190,77),(209,82),(221,84),(244,80),(265,73)])
    def ordinate(x,y,profile):
        def gap(z):
            u,v=draw(CAM,np.array([[x,-y,z]]))[0]
            return v-np.interp(u,profile[:,0],profile[:,1])
        return round(brentq(gap,-1.,5.),4)
    shape=[(1.38,-.32,-2.67,.63),(1.73,-.33,-2.71,.62),(2.18,-.35,-2.80,.57),
           (2.85,-.38,-2.96,.54),(3.70,-.45,-3.16,.50),(4.81,-.58,-3.34,.45),
           (5.98,-.76,-3.46,.37),(7.25,-1.00,-3.54,.31),(8.52,-1.28,-3.51,.23),
           (9.69,-1.56,-3.32,.17),(10.64,-1.82,-3.06,.12),(11.34,-2.03,-2.80,.082),
           (11.75,-2.23,-2.55,.053),(11.92,-2.279,-2.318,.028)]
    design["wing"]=[[y,l,t,ordinate(l,y,leading_profile),h,ordinate(t,y,trailing_profile)]
                     for y,l,t,h in shape]
    design["span"]=round(2.*shape[-1][0],3)
    # The nose cap and observer roof also share the registered film gate.
    nose=on_side(531.,101.,0.)
    for row in stations:
        row[0]=round(row[0]+max(0.,(row[0]-5.55)/(7.87-5.55))*(nose[0]-7.87),4)
    design["length"]=round(stations[-1][0]+7.41,4)
    design["pod"].update(centerX=-1.066,semispan=7.253,centerZ=1.511)
    design["stair"]={"top":[.875,-1.218,-.298],"middle":[.875,-2.92,-1.075],
                     "firstY":-4.10,"lastY":-1.74,"firstZ":-1.9475,"rise":.275,
                     "width":.94,"depth":.365,"railX":.385,"operatorY":-1.66}
    design["gearX"]=[-4.61,1.03]
    design["gearY"]=1.08
    design["landingGear"].update(aftPadX=-6.13,nosePadX=2.53,padY=1.63,frontPadY=1.51,frontPivotY=.88,trunnionZ=-.44,ankleZ=-1.99,padRadius=.595)
    design["hatch"].update(hinge=[.41,-1.25,-.29],handle=[1.16,-1.31,.75])
    design["pilotOffset"]=[4.25,0.,1.12]
    design["jetX"]=-7.41
    design["jetZ"]=.67
    (HERE/"Geometry.json").write_text(json.dumps(design,indent=2)+"\n")
    print("Forebody glazing",design["foreGlass"])
    print("Cupola stations",design["crownTrace"])


if __name__=="__main__": main()
