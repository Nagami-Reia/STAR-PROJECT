"""Seat the life-size scanned tools on their work surfaces and preserve their photo UVs."""
import bpy
import json
from math import radians
from mathutils import Matrix, Vector
import math
from pathlib import Path
ROOT=Path(__file__).resolve().parent
out=ROOT/'Prepared'
out.mkdir(exist_ok=True)
sizes={}
def refine_reflections(mesh,tool):
    # Preserve the scan topology, including the separate parts of the sliding
    # jaw. Favour broad faces near a ground edge and retain the small bevels.
    before=[tuple(v.co) for v in mesh.vertices]
    uv=[tuple(c.vector) for c in mesh.uv_layers[0].uv]
    src=[n.vector.copy() for n in mesh.corner_normals]
    neighbours=[[] for _ in mesh.vertices]
    for f in mesh.polygons:
        for i in f.loop_indices:
            neighbours[mesh.loops[i].vertex_index].append(f)
    weighted=src[:]
    cut=math.cos(radians(52 if tool=='Spanner' else 63))
    strength={'BenchVice':.62,'Hammer':.43,'Spanner':.51}[tool]
    for f in mesh.polygons:
        for i in f.loop_indices:
            normal=Vector()
            for other in neighbours[mesh.loops[i].vertex_index]:
                if f.normal.dot(other.normal)>cut:
                    normal+=other.normal*math.sqrt(other.area)
            if normal.length>1.e-9:
                weighted[i]=src[i].lerp(normal.normalized(),strength).normalized()
    mesh.normals_split_custom_set(weighted)
    mesh.update()
    assert before==[tuple(v.co) for v in mesh.vertices]
    assert uv==[tuple(c.vector) for c in mesh.uv_layers[0].uv]
    return sum(a.dot(b)<.9999 for a,b in zip(src,weighted))

for name in ('BenchVice','Hammer','Spanner'):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.wm.fbx_import(filepath=str(ROOT/name/(name+'.fbx')))
    parts=[o for o in bpy.context.scene.objects if o.type=='MESH']
    points=[o.matrix_world @ v.co for o in parts for v in o.data.vertices]
    def span(points):
        return [max(p[i] for p in points)-min(p[i] for p in points) for i in range(3)]
    dims=span(points)
    # Place the two hand tools on their broad faces. Vice stands on its cast base.
    thin=dims.index(min(dims))
    turn=Matrix.Identity(4)
    if name!='BenchVice' and thin!=2: turn=Matrix.Rotation(radians(90),4,'Y' if thin==0 else 'X')
    items=[turn@p for p in points]
    center=Vector(tuple((max(p[i] for p in items)+min(p[i] for p in items))*.5 for i in range(3)))
    center.z=min(p.z for p in items)
    recorded=json.loads((ROOT/'Scans.json').read_text())[name]['dimensions_mm']
    scale=max(recorded)/1000/max(span(items))
    for obj in parts:
        obj.data.transform(Matrix.Scale(scale,4)@Matrix.Translation(-center)@turn@obj.matrix_world)
        obj.parent=None
        obj.matrix_world=Matrix.Identity(4)
        obj.select_set(True)
    bpy.context.view_layer.objects.active=parts[0]
    if len(parts)>1:bpy.ops.object.join()
    parts[0].name=name
    changed=refine_reflections(parts[0].data,name)
    assert changed>0,name
    bpy.ops.export_scene.fbx(filepath=str(out/(name+'.fbx')),use_selection=True,object_types={'MESH'},add_leaf_bones=False,axis_forward='-Y',axis_up='Z',path_mode='STRIP')
    sizes[name]={'size_m':[v*scale for v in span(items)],'triangles':len(parts[0].data.loop_triangles),'pivot':'bottom centre',
                 'refined_corner_normals':changed}
(out/'ToolDimensions.json').write_text(json.dumps(sizes,indent=2))
