"""Surveyor chest bind coordinates. Folded canvas map sleeves and retaining straps."""
from pathlib import Path
from math import cos,sin,pi
import sys
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).resolve().parent))
from Fabrication import begin,box,loft,tube,export
begin()
cloth='Fabric_PackCover'
tape='Fabric_FieldWeb'
nickel='Hardware_AnodizedAluminum'
pull='Hardware_ServiceOchre'
# Soft pleats flatten at the binding and clamped belt ends. The envelope follows the
# life-support pack cover between its two existing straps.
def pouch(y,w,h,z,material,load):
    sag=(1.-load)*.023
    def binding(u):
        return .003*max(0.,1.-abs(u-.5)*5.5)
    sections=[]
    for i in range(33):
        u=i/32.
        k=sin(pi*u)
        p=y+w*(u-.5)
        crease=(.0026-.001*load)*cos(16.*u)+.0013*sin(38.*u)
        front=-.441-(.015*load+crease)*k**.45+binding(u)
        hem=z-.5*h-.004*k
        top=z+.5*h+.0014*k-sag*k
        sections.append([(-.421,p,hem+.005),(-.428,p,hem),(front+.008,p,hem),
            (front+.002,p,hem+.005),(front,p,hem+.014),
            (front+crease-.003*load,p,z-.027),(front-.002+sag*.25,p,z+.017),
            (front+.001,p,top-.021),(front+.003,p,top-.013),(front+.008,p,top-.006),
            (front+.012,p,top),(-.426,p,top),(-.421,p,top-.006)])
    loft('Pleated body',sections,material)
    flap=[]
    for i in range(25):
        t=i/24
        dy=(w+.006)*(t-.5)
        c=sin(t*pi)
        x=-.446-.016*load*c**.45+binding(t)
        a=z+.5*h+.003+.002*c-sag*c
        b=a-.054-.021*c
        flap.append([(-.421,y+dy,a-.006),(-.425,y+dy,a),(x+.012,y+dy,a),
                     (x+.003,y+dy,a-.005),(x,y+dy,a-.017),(x,y+dy,b),
                     (x+.004,y+dy,b+.001),(x+.009,y+dy,a-.01),(-.421,y+dy,a-.01)])
    loft('Turned flap',flap,material)
    for side in (-1,1):
        box('Side binding',(-.439,y+side*(w*.5-.002),z),(.008,.007,h-.009),tape,.002)
    sx=-.447-.016*load
    levels=[(-.431,z+.5*h-.004-sag),(sx+.010,z+.5*h+.005-sag),
            (sx,z+.5*h-.004-sag),(sx,z+.012-sag),(sx-.002,z-.009-sag),
            (sx+.005,z-.038-sag),(-.437,z-.5*h+.003)]
    loft('Closure web',[[(xx+dx,y+dy,zz) for dx,dy in ((-.002,-.012),(-.002,.012),(.002,.012),(.002,-.012))]
                        for xx,zz in levels],tape)
    z-=sag
    box('Buckle pad',(sx-.003,y,z-.009),(.011,.038,.033),'Hardware_DarkPolymer',.002)
    for side in (-1,1):
        box('Cast retainer',(sx-.010,y+.015*side,z-.009),(.006,.005,.027),nickel,.0012)
        box('Bridge',(sx-.010,y,z-.009+side*.012),(.006,.032,.004),nickel,.0009)
    box('Pull tab',(sx-.009,y,z-.035),(.004,.02,.029),pull,.0012)
pouch(-.086,.187,.189,1.318,cloth,1.)
pouch(.102,.136,.169,1.307,'Fabric_Worn',.51)
for y in (-.185,.18):
    box('Vertical binding',(-.433,y,1.322),(.016,.02,.221),tape,.002)
    for z in (1.228,1.408):
        tube('Rivet',(-.44,y,z),(-.446,y,z),.005,nickel,10,.0005)
export('SurveySatchels')
