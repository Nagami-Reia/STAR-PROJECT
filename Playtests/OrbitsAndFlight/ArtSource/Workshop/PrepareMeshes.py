"""Seat the life-size scanned tools on their work surfaces and preserve their photo UVs."""
import bpy
import json
from math import radians
from mathutils import Matrix, Vector
from pathlib import Path
ROOT=Path(__file__).resolve().parent
out=ROOT/'Prepared'
out.mkdir(exist_ok=True)
sizes={}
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
    bpy.ops.export_scene.fbx(filepath=str(out/(name+'.fbx')),use_selection=True,object_types={'MESH'},add_leaf_bones=False,axis_forward='-Y',axis_up='Z',path_mode='STRIP')
    sizes[name]={'size_m':[v*scale for v in span(items)],'triangles':len(parts[0].data.loop_triangles),'pivot':'bottom centre'}
(out/'ToolDimensions.json').write_text(json.dumps(sizes,indent=2))
