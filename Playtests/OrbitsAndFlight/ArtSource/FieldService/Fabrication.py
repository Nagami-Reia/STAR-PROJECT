"""Centred, metre-space component meshes with real edge radii and dimensioned UVs."""
from pathlib import Path
import json
from math import sin,cos,pi
import bpy,bmesh
from mathutils import Vector,Matrix

out=Path(__file__).resolve().parent
def begin():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.preferences.filepaths.save_version=0
    bpy.context.scene.unit_settings.system='METRIC'

def object_from_faces(name,verts,faces,material,radius=0,scale=.48,angle=.46):
    data=bpy.data.meshes.new(name)
    data.from_pydata(verts,[],faces)
    mat=bpy.data.materials.get(material) or bpy.data.materials.new(material)
    data.materials.append(mat)
    bm=bmesh.new()
    bm.from_mesh(data)
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    if radius:
        edges=[e for e in bm.edges if e.calc_face_angle(0)>angle]
        bmesh.ops.bevel(bm,geom=edges,offset=radius,segments=3,profile=.5,affect='EDGES',clamp_overlap=True)
    assert all(e.is_manifold for e in bm.edges),name
    assert bm.calc_volume()>0 and all(f.calc_area()>1.e-11 for f in bm.faces),name
    for f in bm.faces:f.smooth=True
    for e in bm.edges:e.smooth=e.calc_face_angle(0)<.62
    bm.to_mesh(data)
    bm.free()
    data.update()
    uv=data.uv_layers.new(name='Surface')
    for f in data.polygons:
        axis=max(range(3),key=lambda a:abs(f.normal[a]))
        for i in f.loop_indices:
            x,y,z=data.vertices[data.loops[i].vertex_index].co
            s,t=((y,z),(x,z),(x,y))[axis]
            uv.uv[i].vector=(s/scale,t/scale)
    obj=bpy.data.objects.new(name,data)
    bpy.context.collection.objects.link(obj)
    obj.select_set(True)
    return obj

def loft(name,sections,mat,r=0):
    n=len(sections[0])
    end=n*(len(sections)-1)
    faces=[tuple(range(n)),tuple(range(end,end+n))]
    for a in range(0,end,n):
        for j in range(n):
            b=a+(j+1)%n
            faces.append((a+j,b,b+n,a+j+n))
    return object_from_faces(name,sum(sections,[]),faces,mat,r)

def box(name,pos,size,mat,r=.004,rotation=None):
    x,y,z=(v/2 for v in size)
    c=Vector(pos)
    t=rotation if rotation is not None else Matrix.Identity(3)
    return loft(name,[[tuple(c+t@Vector((a,b,d))) for a,b in ((x,y),(-x,y),(-x,-y),(x,-y))] for d in (-z,z)],mat,r)

def tube(name,p,q,r,mat,n=12,edge=.001):
    d=(Vector(q)-Vector(p)).normalized()
    a=d.orthogonal().normalized()
    b=d.cross(a)
    return loft(name,[[tuple(Vector(c)+r*(cos(2*pi*i/n)*a+sin(2*pi*i/n)*b)) for i in range(n)]
        for c in (p,q)],mat,edge)
def export(key):
    scene=bpy.context.scene
    scene.name=key
    verts=[v.co for o in scene.objects for v in o.data.vertices]
    bounds=[[round(op(v[i] for v in verts),6) for i in range(3)] for op in (min,max)]
    info={'min':bounds[0],'max':bounds[1],'solids':len(scene.objects),
          'triangles':sum(len(obj.data.loop_triangles) for obj in scene.objects)}
    (out/(key+'.json')).write_text(json.dumps(info,indent=2)+'\n')
    bpy.ops.wm.save_as_mainfile(filepath=str(out/(key+'.blend')),compress=True)
    bpy.ops.export_scene.fbx(filepath=str(out/(key+'.fbx')),axis_forward='-Y',axis_up='Z',
        apply_unit_scale=True,mesh_smooth_type='FACE',use_triangles=True,add_leaf_bones=False,bake_anim=False)
    print(key,info)
