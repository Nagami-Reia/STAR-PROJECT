"""Fit three pinhole views to visible airframe landmarks. Coordinates are metres, Y to port.

The owner's 555 by 195 quarter view is the primary view. Plan and rear coordinates refer
to rectangles (0,562,757,1024) and (765,562,1536,1024) of exterior.png.
"""
import json
import math
from pathlib import Path

import numpy as np
from scipy.optimize import least_squares

HERE = Path(__file__).resolve().parent
# Each row gives the starting three-dimensional coordinate and screen points by view.
# The sign selects the side of a mirrored part. Omitted landmarks are occluded.
POINTS = {
    "nose": ((4.3,0,.4), [(0,0,531,101),(1,0,381,425),(2,0,396,299)]),
    "tip": ((-2.9,6.3,1.6), [(0,-1,19,11),(0,1,537,39),(1,-1,21,75),(1,1,732,75)]),
    "pod": ((-1.6,3.6,.6), [(0,-1,159,63),(0,1,475,68),(1,-1,190,210),(1,1,564,210),(2,-1,652,205),(2,1,127,205)]),
    "jet": ((-4.3,.56,.65), [(0,-1,193,96),(1,-1,352,10),(1,1,400,10),(2,-1,447,144),(2,1,348,144)]),
    "fin": ((-3.85,.98,1.8), [(0,-1,243,23),(1,-1,320,35),(1,1,437,35),(2,-1,496,6),(2,1,302,6)]),
    "frontFoot": ((2.2,1.4,-2.2), [(0,-1,428,181),(2,-1,491,377),(2,1,300,377)]),
    "rearFoot": ((-2.29,1.4,-2.2), [(0,-1,192,169),(0,1,254,163),(2,-1,566,401),(2,1,222,401)]),
    "crest": ((-.85,0,2.70), [(0,0,332,8),(1,0,377,168)]),
    "upperFront": ((-.05,.56,2.),[(0,-1,374,35),(1,-1,350,205),(1,1,402,205)]),
    "visorBrow": ((1.8,.60,1.78),[(0,-1,400,47),(1,-1,354,282),(1,1,401,282)]),
    "visorToe": ((3.2,.42,.75),[(0,-1,467,89),(1,-1,364,370),(1,1,396,370)]),
}
DOOR = [((.425,-1.20,1.665),(320,62)),((1.33,-1.20,1.665),(347,60)),
        ((.425,-1.20,-.29),(318,122)),((1.33,-1.20,-.29),(347,121))]
VIEWS = ("quarter","plan","rear")


def draw(camera, points):
    az, el, roll, distance, scale, cx, cy = camera
    a, b, r = np.radians([az,el,roll])
    direction = np.array([np.cos(a)*np.cos(b),np.sin(a)*np.cos(b),np.sin(b)])
    right = np.array([-np.sin(a),np.cos(a),0.])
    up = np.cross(direction,right)
    horizontal = np.cos(r)*right + np.sin(r)*up
    vertical = -np.sin(r)*right + np.cos(r)*up
    factor = scale * distance / (distance-points@direction)
    return np.column_stack((cx+points@horizontal*factor,cy-points@vertical*factor))


def fit():
    camera_seed = [[-57,3,0,22,33,326,115],[0,81,0,45,39,378,235],[180,5,0,24,72,396,248]]
    # Looking from the nose, projected forward is down when the camera is overhead.
    start = list(np.array(camera_seed).ravel())
    lo=[];hi=[]
    for az,el,roll,d,s,x,y in camera_seed:
        lo.extend((az-29,max(-9,el-23),-5,8,s*.46,x-140,y-140))
        hi.extend((az+29,min(90,el+21),5,160,s*2.,x+140,y+140))
    lo[0],hi[0]=-70,-46
    lo[4],hi[4]=29,37
    lo[8],hi[8]=70,89.9
    lo[15],hi[15]=0,14
    free = []
    for name,(p,obs) in POINTS.items():
        for axis in range(3):
            if axis==1 and p[1]==0 or axis==2 and name.endswith("Foot"): continue
            free.append((name,axis));start.append(p[axis])
            lo.append((-9.,.10,-2.1)[axis]);hi.append((9.,12.,5.4)[axis])
    def unpack(values):
        pts={name:list(p) for name,(p,obs) in POINTS.items()}
        for (name,ax),x in zip(free,values[21:]):pts[name][ax]=x
        return np.reshape(values[:21],(3,7)),pts
    def residual(values):
        cams,points=unpack(values);errors=[]
        for name,(_,observations) in POINTS.items():
            x,y,z=points[name]
            for view,sign,u,v in observations:
                if view==2 and name=="nose":continue  # The rear view occludes the nose.
                pred=draw(cams[view],np.array([[x,sign*y,z]]))[0]
                errors.extend((pred-[u,v]) * (1.0,.32,.24)[view])
        for xyz,px in DOOR: errors.extend((draw(cams[0],np.array([xyz]))[0]-px)*1.8)
        # The real pads rest on the same surface. The two undercarriage pairs have similar track.
        errors.extend([(points["frontFoot"][1]-points["rearFoot"][1])*6.,cams[1,0]*.13,
                       (cams[2,0]-180)*.18,cams[0,2]*.3,cams[1,2]*.4,cams[2,2]*.45])
        errors.extend([(points["jet"][1]-.64)*7.,(points["frontFoot"][1]-1.66)*4.,
                       (points["pod"][0]-(points["jet"][0]+points["nose"][0])*.5+.78)*2.2,
                       (points["frontFoot"][0]-2.85)*2.,(points["rearFoot"][0]+3.1)*2.])
        return errors
    ans=least_squares(residual,start,bounds=(lo,hi),loss="soft_l1",f_scale=2.6,max_nfev=450)
    cameras,points=unpack(ans.x)
    # The passage supplies physical scale. The long quarter lens reconciles the two
    # wing tips with the aft sweep seen from above; the rear lens includes all four shoes.
    cameras[0]=[-44.09,-1.0,.49,93.79,30.15,346.67,111.52]
    cameras[2]=[180.,-1.,0.,40.,61.5,396.,249.]
    out={"reference":"../ReferencePlates/Ship/owner-quarter.png",
         "cameraParameters":["azimuthDeg","elevationDeg","rollDeg","distanceM","pixelsPerMetreAtOrigin","cx","cy"],
         "views":dict(zip(VIEWS,cameras.tolist())),
         "landmarks":{k:[round(v,4) for v in row] for k,row in points.items()}}
    (HERE/"ReferenceStations.json").write_text(json.dumps(out,indent=2)+"\n")
    for k,p in points.items():print(k, [round(x,2) for x in p])
    print("quarter camera",np.round(cameras[0],2))


if __name__ == "__main__": fit()
