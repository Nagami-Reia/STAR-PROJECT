"""Bake convex-edge exposure and short-range accessibility from the original Blender geometry."""
from collections import defaultdict
from math import cos, pi, sin
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from pathlib import Path
import bpy
import json
import struct
ROOT=Path(__file__).resolve().parents[2]
OUT=ROOT/'ArtSource/Workshop/Masks'
OUT.mkdir(exist_ok=True)
files={}
for family,dest in [('Settlements','SettlementArt'),('Station','StationArt'),('Train','Transit'),('FieldEquipment','SettlementArt')]:
    for path in (ROOT.parent/'Production/Modeling'/family).glob('*.fbx'):
        if (ROOT/'Content/Survey'/dest/(path.stem+'.uasset')).exists():files[path]=dest
metrics={}
for path,dest in files.items():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.wm.fbx_import(filepath=str(path))
    indices={};points=[];faces=[]
    for o in bpy.context.scene.objects:
        if o.type!='MESH' or o.name.startswith(('UBX_','UCX_','USP_','UCP_')):continue
        local=[]
        for vert in o.data.vertices:
            p=o.matrix_world@vert.co
            key=tuple(round(10000*x) for x in p)
            if key not in indices:indices[key]=len(points);points.append(p)
            local.append(indices[key])
        for poly in o.data.polygons:
            f=tuple(local[j] for j in poly.vertices)
            if len(set(f))>=3:faces.append(f)
    bvh=BVHTree.FromPolygons(points,faces)
    edges={};normals=[Vector() for _ in points];curve=[0.]*len(points)
    for f in faces:
        n=(points[f[1]]-points[f[0]]).cross(points[f[2]]-points[f[0]])
        if n.length_squared<1e-16:continue
        n.normalize()
        mid=sum((points[j] for j in f),Vector())/len(f)
        for i,j in enumerate(f):
            normals[j]+=n
            edge=tuple(sorted((j,f[(i+1)%len(f)])))
            if edge in edges:
                prev,pc=edges[edge]
                # Adjacent face centres are below the tangent plane at a convex ridge.
                bend=1-max(-1.,min(1.,n.dot(prev)))
                if (pc-mid).dot(n)<-1e-6:
                    for v in edge:curve[v]=max(curve[v],min(1.,(bend/.28)**.5))
            else: edges[edge]=(n,mid)
    data=bytearray();occluded=0;has_edge=0
    for p,n,edge in zip(points,normals,curve):
        n.normalize()
        if n.length_squared<.5:n=Vector((0,0,1))
        t=n.orthogonal().normalized();b=n.cross(t)
        shade=0.
        for i in range(7):
            z=(i+.5)/7;rad=(1-z*z)**.5;phi=i*2.39996323
            ray=n*z+(t*cos(phi)+b*sin(phi))*rad
            hit,_,_,length=bvh.ray_cast(p+n*.0025,ray,.32)
            if hit is not None:shade+=(1-length/.32)/7
        data+=struct.pack('<iiiBB',round(p.x*1000),round(-p.y*1000),round(p.z*1000),round(edge*255),round(shade*255))
        occluded+=shade>.02;has_edge+=edge>.05
    (OUT/(path.stem+'.bin')).write_bytes(data)
    metrics[path.stem]={'folder':dest,'samples':len(points),'concave_samples':occluded,'convex_samples':has_edge}
(OUT/'index.json').write_text(json.dumps(metrics,indent=2))
