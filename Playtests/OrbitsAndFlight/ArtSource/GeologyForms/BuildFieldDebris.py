"""Build original talus, glacial and volcanic hand specimens from the three field-setting plates."""
import json
import math
from pathlib import Path
import random
import sys

import bpy

ROOT=Path(__file__).resolve().parent
OUT=ROOT/"FieldDebris"
sys.dont_write_bytecode=True
sys.path.insert(0,str(ROOT.parent/"Architecture"))
from BuildArchitecture import Mesh

# Length, width and height in metres. The seed controls joint azimuths and vesicle positions.
FORMS=[
    ("BandedOreLens","iron",5.6,2.7,1.38,31,"FerricBed","Magnetite","Hematite"),
    ("FerricBreak","iron",2.7,1.9,1.56,49,"OchreRind","Magnetite","FerricBed"),
    ("ShaleFlag","iron",1.55,.94,.37,73,"Mudstone","Hematite","FerricBed"),
    ("PressureRaft","ice",5.8,3.5,1.62,29,"BlueIce","AeratedIce","Firn"),
    ("FractureFin","ice",3.1,1.25,2.47,117,"ClearIce","BlueIce","AeratedIce"),
    ("MoraineErratic","ice",2.45,1.94,1.38,83,"CountryRock","AeratedIce","Firn"),
    ("RopeFold","flow",5.45,3.20,.93,101,"GlassyRope","YoungBasaltFlow","Clinker"),
    ("ClinkerBomb","flow",2.86,2.24,1.67,37,"Scoria","Clinker","GlassyRope"),
    ("FlowCrustPlate","flow",3.36,2.20,.65,59,"OldBasaltFlow","Clinker","YoungBasaltFlow"),
]

def generate(name,kind,length,width,height,seed,main,layer,top_mat):
    rng=random.Random(seed)
    m=Mesh()
    corners=rng.randrange(7,11)
    radii=[rng.uniform(.75,1.12) for _ in range(corners)]
    offsets=[rng.uniform(-.055,.055) for _ in radii]
    angular=[2*math.pi*(i+offsets[i])/corners for i in range(corners)]
    outline=[(length*.5*r*math.cos(a),width*.5*r*math.sin(a)) for r,a in zip(radii,angular)]
    perimeter=[]
    for i,(x,y) in enumerate(outline):
        xx,yy=outline[(i+1)%corners]
        for t in (0,.2,.4,.6,.8):perimeter.append((x+(xx-x)*t,y+(yy-y)*t))
    count=len(perimeter)
    pits=[(rng.uniform(-.36,.36)*length,rng.uniform(-.35,.35)*width,rng.uniform(.055,.21)*height) for _ in range(23)]
    def crown(x,y):
        u=x/length;v=y/width
        value=1.+.19*u-.11*v+.035*math.sin(3.3*x+2.4*y)
        if kind=="flow":
            if name=="RopeFold":
                value+=.22*math.cos(13.2*(v+.95*u*u)+2.5*u)+.083*math.sin(31.*v+24.*u*u)
            else:
                for cx,cy,r in pits:
                    radius=((x-cx)**2+(y-cy)**2)**.5/r
                    if radius<1.:value-=.17*(1.-radius*radius)**2
        if kind=="ice":
            value+=.18*u-.11*max(0.,v-.07)+.035*math.sin(7.*u-14.*v)
            if name=="FractureFin":value-=.47*abs(2.*v+.36*u)
        return value
    def add_face(ids,mat):
        m.faces.append(tuple(ids));m.names.append(mat)
    levels=[(-.20,.70),(-.055,.95),(.09,1.01),(.25,.99),(.30,.95),(.35,1.0),
            (.53,.98),(.58,.95),(.63,.98),(.79,.934),(.90,.865)]
    for k,(z,r) in enumerate(levels):
        for j,(x,y) in enumerate(perimeter):
            tilt=.06*math.sin(.84*x-.6*y+seed*.11)
            ring=r+.028*math.sin(k*1.46+j*.79+seed)
            m.vertices.append((x*ring+.14*length*z,y*ring-.07*width*z,height*(z+tilt*.93*z)))
        if k:
            for j in range(count):
                a=(k-1)*count+j;b=(k-1)*count+(j+1)%count
                mat=layer if k in ((4,7) if kind!="flow" else (3,8)) else main
                if kind=="flow" and math.sin(j*.84+k*2.03)<-.74:mat=top_mat
                add_face((a,b,b+count,a+count),mat)
    add_face(reversed(range(count)),main)
    for r in (.97,.82,.67,.53,.40,.28,.16,.065):
        last=len(m.vertices)-count
        start=len(m.vertices)
        for j,(x,y) in enumerate(perimeter):
            xx=x*r*.84+.14*length;yy=y*r*.84-.07*width
            z=height*(crown(xx,yy)-.075*r*r)
            m.vertices.append((xx,yy,z))
        for j in range(count):
            a=last+j;b=last+(j+1)%count;c=start+(j+1)%count;d=start+j
            mat=top_mat if kind!="flow" or name!="ClinkerBomb" or (j//5)%3==0 else main
            add_face((a,b,c),mat);add_face((a,c,d),mat)
    add_face(range(len(m.vertices)-count,len(m.vertices)),top_mat)
    hull=Mesh()
    hull.skin([[(r*x+.14*length*dz,r*y-.07*width*dz,height*dz) for x,y in outline]
               for r,dz in ((.71,-.19),(.97,.23),(.82,.84),(.54,.94))],main)
    m.collision.append(hull)
    return m

def main():
    OUT.mkdir(exist_ok=True)
    bpy.ops.object.select_all(action="SELECT");bpy.ops.object.delete()
    for role in {s for spec in FORMS for s in spec[-3:]}:
        mat=bpy.data.materials.get(role) or bpy.data.materials.new(role)
        mat.diffuse_color=(.155,.27,.32,1.) if 'Ice' in role or role=='Firn' else (.10,.074,.056,1.)
    result={}
    for spec in FORMS:
        name=spec[0];form=generate(*spec)
        result[name]=form.asset(name,0.,OUT)
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT/"FieldDebris.blend"),compress=True)
    (OUT/"geometry.json").write_text(json.dumps(result,indent=2))
    print("FIELD_DEBRIS_BUILT",sorted(result),flush=True)

if __name__=="__main__":main()
