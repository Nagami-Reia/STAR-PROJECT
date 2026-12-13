"""Run inside Blender to check source shapes and UVs before import."""
from pathlib import Path
from math import isfinite
import json
import bpy
import bmesh
root=Path(__file__).resolve().parents[2]
src=root/'ArtSource/FieldService'
report={}
problems=[]
for path in sorted(src.glob('*.blend')):
    bpy.ops.wm.open_mainfile(filepath=str(path),load_ui=False,use_scripts=False)
    scene=bpy.context.scene
    record=report[path.stem]=dict(parts=0,triangles=0,degenerate_faces=0,degenerate_uv=0,
        unbound=0,nonmanifold_edges=0,inverted_solids=0)
    for obj in scene.objects:
        if obj.type!='MESH' or obj.hide_render:continue
        data=obj.data
        record['parts']+=1
        temp=bmesh.new()
        temp.from_mesh(data)
        record['nonmanifold_edges']+=sum(not e.is_manifold for e in temp.edges)
        record['inverted_solids']+=temp.calc_volume(signed=True)<0
        temp.free()
        uv=data.uv_layers[0].uv
        if path.stem=='QuarryBasalt':
            assert data.uv_layers[1].name=='UVAtlas'
        for tri in data.loop_triangles:
            record['triangles']+=1
            record['degenerate_faces']+=not isfinite(tri.area) or tri.area<1.e-11
            record['unbound']+=tri.material_index>=len(data.materials)
            a,b,c=[uv[i].vector for i in tri.loops]
            area=abs((a.x-c.x)*(b.y-c.y)-(a.y-c.y)*(b.x-c.x))
            record['degenerate_uv']+=not isfinite(area) or area<1.e-11
    if record['unbound'] or record['degenerate_faces'] or record['inverted_solids']:problems.append(path.stem)
    if record['nonmanifold_edges'] or record['degenerate_uv']:problems.append(path.stem)
    print('SOURCE_CHECK',path.stem,record,flush=True)
(root/'Build/ArtReview/SourceChecks.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
if problems: raise ValueError(problems)
