"""Blender authoring source for the modular streets of Meridian Station. All dimensions are metres."""
from pathlib import Path
import importlib.util
import math
import random
import sys

import bpy

tools = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("residence_models", tools / "StationLife/Model.py")
kit = importlib.util.module_from_spec(spec)
spec.loader.exec_module(kit)
kit.out = tools.parent / "ArtSource/OrbitalStation/City"
kit.out.mkdir(parents=True, exist_ok=True)

def block(name):
    mesh = kit.Furniture()
    b = mesh.block
    porch = name == "WindowLoggia"
    market = name == "StoreHall"
    w, length = (22 if porch else 36), 46
    h = 15.88 if porch else 9.3 if market else 10.7
    # Full, walkable covered plot. The inter-block alleys remain at grade.
    b((0, 0, h), (w, length, .33), "steel", True)
    for y in (-21.7, 0, 21.7):
        for sign in (-1, 1):
            x = sign * (w / 2 - .65)
            b((x, y, h/2), (.40, .68, h), "enamel", True)
            b((x, y, 1.0), (.49, .80, .27), "amber")
            mesh.beam((x, y, h-2.3), (x-sign*1.9, y, h-.19), .25, .30, "steel")
        b((0, y, h-.31), (w-.48, .46, .38), "graphite")
    for x in (-w/2+.24, w/2-.24):
        b((x, 0, h-.09), (.49, length, .69), "teal")
    if porch:
        for y in (-14, 12):
            # Inboard reading refuge leaves the long glass-side walk continuous.
            for x in (-8.7, -6.1):
                b((x, y, .32), (.31, 3.4, .64), "teal", True)
            b((-7.4, y, .60), (2.8, 3.45, .22), "fabric", True)
            b((-7.4, y-1.63, .94), (2.78, .18, .53), "enamel")
            for end in (-2., 2.):
                b((-9.78, y+end, 1.07), (.105, .13, 2.14), "graphite")
            b((-9.69, y, 2.14), (.23, 4.25, .09), "teal")
            b((-9.69, y, 2.03), (.15, 4.1, .13), "lamp")
    else:
        finish = "teal" if market else "enamel"
        # Through passages are lined with workshops/apartments. Real open
        # doors and windows on both side streets reach the building interior.
        for x in (-w/2+2, w/2-2):
            for y in (-16.2, -5.4, 5.4, 16.2):
                b((x, y, 1.10), (.20, 6.5, 2.20), finish, True)
                b((x, y, 3.79), (.24, 8.1, .64), "steel", True)
                for offset in (-3.12, 3.12):
                    b((x, y+offset, 2.87), (.21,.19,1.38), "graphite")
                b((x, y, 5.96), (.27, 10.76, 3.62), finish, True)
                b((x, y, 6.6), (.32, 6.35, .70), "glass")
                b((x, y, 6.05), (.38, 6.64, .09), "amber" if market else "cream")
            for y in (-10.8, 10.8):
                b((x*.91, y, 1.81), (.24,.76,3.62), "graphite", True)
                # A projecting head and a narrow return bracket carry the doorway diffuser.
                b((x*.966, y, 2.82), (abs(x)*.112+.12,.18,.14), "steel")
                b((x*1.022, y, 2.716), (.24,1.00,.08), "teal")
                b((x*1.022, y, 2.63), (.14,.84,.10), "lamp")
        for y in (-17, 0, 17):
            b((0,y,2.02), (.24,8.9,4.04), "acoustic", True)
            if market:
                b((3.3,y,1.04),(2.7,6.2,.22),"counter",True)
                for d in (-2.4,2.4):
                    b((3.3,y+d,.49),(1.4,.35,.98),"teal",True)
                    b((3.4,y+d,1.53),(.85,1.06,.76),"amber")
            else:
                for side in (-1,1):
                    b((side*1.45,y,.45),(1.05,4.3,.85),"teal",True)
                    b((side*1.45,y,.93),(1.19,4.38,.15),"fabric")
        for y in (-13,13):
            b((0,y,h-.40),(9.5,.27,.16),"lamp")
            for x in (-3.95,3.95):
                b((x,y,h-.24),(.09,.13,.17),"graphite")
        if name == "CourtHouse":
            for y in (-11,11):
                b((0,y,4.73),(w-5.5,5.2,.29),"enamel",True)
                b((0,y-2.45,5.23),(w-5.4,.13,.98),"teal")
    mesh.publish("SM_"+name)

def planting():
    m=kit.Furniture()
    # Rosettes, low spreading grasses and the raised ballast edging of each planted bed.
    m.block((0,0,.18),(2.75,3.15,.36),"teal",True)
    m.block((0,0,.37),(2.56,2.96,.05),"graphite")
    rng=random.Random(4436)
    for i in range(33):
        x,y=rng.uniform(-1.1,1.1),rng.uniform(-1.29,1.29)
        height=rng.uniform(.20,.78)
        for j in range(9):
            a=j*2.4+i*.54
            dx,dy=math.cos(a),math.sin(a)
            length=height*rng.uniform(.4,.82);w=height*.135
            tip=(x+dx*length,y+dy*length,.39+height*rng.uniform(.54,1))
            start=len(m.vertices)
            m.vertices.extend([(x,y,.39),(x+dx*length*.45+dy*w,y+dy*length*.45-dx*w,.39+.72*height),
                               tip,(x+dx*length*.45-dy*w,y+dy*length*.45+dx*w,.39+.72*height)])
            for ids in ([0,1,2,3],[3,2,1,0]):
                m.face([start+n for n in ids], "teal" if (i+j)%4 else "enamel")
    m.publish("SM_PlantBed")

def minerals():
    m=kit.Furniture()
    m.block((0,0,.055),(1.23,2.23,.11),"graphite")
    rng=random.Random(1517)
    for i in range(9):
        x,y=(i%3-1)*.33,(i//3-1)*.61
        radial=rng.uniform(.14,.21);top=rng.uniform(.22,.55)
        m.cylinder(x,y,[(.105,radial),(.15,radial*1.23),(top,radial*.76),(top+.055,radial*.22)],
                   "graphite" if i%3 else "steel",5+i%3)
        m.block((x+.13,y,.12),(.08,.16,.026),"paper")
    m.publish("SM_BasaltSamples")

if __name__ == "__main__":
    for name in ("CourtHouse","StoreHall","WindowLoggia"):
        block(name)
    planting()
    minerals()
