"""Weather only the exposed matrix. Hold the mapped upper and lower iron contacts at their original points."""
import sys
from pathlib import Path
import math
import bpy, bmesh
from mathutils import Vector,noise
from bisect import bisect_right

ROOT=Path(__file__).resolve().parent
sys.dont_write_bytecode=True
sys.path.insert(0,str(ROOT))
from BuildLandforms import DISTRICTS,Family,references,write_json,smooth

kit=Family(ROOT)
layers=references['Ferrum']['layers']
names=['Ferrum_'+s for s in ('FirstSampleFace','SecondSampleFace','MineExposure')]
with bpy.data.libraries.load(str(DISTRICTS/'FieldExposures.blend')) as (source,target):
    target.objects=[name+' • terrain' for name in names]
    target.materials=list(source.materials)
report={}
for name in names:
    kit.group(name+' surfaces')
    surface=bpy.data.objects[name+' • terrain']
    kit.source.objects.link(surface)
    data=surface.data
    baseline=[v.co.copy() for v in data.vertices]
    for vertex in data.vertices:
        p=vertex.co
        x,y,z=p
        n='FirstSampleFace' if x<162. else 'SecondSampleFace'
        lines=layers[n]['evidence_lines_m']
        def interp(key):
            line=lines[key]
            i=max(0,min(len(line)-2,bisect_right([v[0] for v in line],x)-1))
            a,b=map(Vector,line[i:i+2])
            return a.lerp(b,(x-a.x)/(b.x-a.x))
        lower,upper=interp('OreLower'),interp('OreUpper')
        # A shared displacement field across both the cap and the front avoids daylight at the lip.
        mask=smooth(.012,.305,min(abs(z-lower.z),abs(z-upper.z)))
        cap=smooth(1.24,2.10,z-lower.z)
        lateral=smooth(.04,.55,min(abs(x-lines['OreLower'][0][0]),abs(x-lines['OreLower'][-1][0])))
        mask*=lateral
        if mask<=0:continue
        flake=noise.fractal(Vector((x*1.51,y*1.27,z*3.79)),1.,2.,4)
        fault=math.pow(max(0.,math.sin(4.78*x+.54*z+.39*math.sin(x*2.21))),10)
        p.y+=mask*(.114*flake+.032*math.sin(4.6*x+10.*z)-.061*fault)
        p.z+=mask*cap*(.245*flake-.089*fault+.051*math.cos(6.32*x))
    protected=[]
    for layer in ('FirstSampleFace','SecondSampleFace'):
        for line in layers[layer]['evidence_lines_m'].values():
            for site in line:
                ids=[i for i,p in enumerate(baseline) if (Vector(site)-p).length<.001]
                protected.extend(ids)
    assert all((baseline[i]-data.vertices[i].co).length<1.e-6 for i in protected)
    if name!='Ferrum_MineExposure':assert len(protected)>=14
    report[name]={'protected_vertices':len(protected),'moved_vertices':sum((v.co-p).length>.0001 for v,p in zip(data.vertices,baseline))}
    bm=bmesh.new()
    bm.from_mesh(data)
    bmesh.ops.remove_doubles(bm,verts=list(bm.verts),dist=.00002)
    for face in bm.faces:face.smooth=True
    for e in bm.edges:
        if e.is_manifold:e.smooth=e.calc_face_angle()<math.radians(52.)
    bm.to_mesh(data)
    bm.free()
    data.update()
    kit.export(name,[surface])
write_json(ROOT/'OreContacts.json',report)
bpy.ops.wm.save_as_mainfile(filepath=str(ROOT/'RegisteredOre.blend'),compress=True)
print('ORE CONTACTS',report)
