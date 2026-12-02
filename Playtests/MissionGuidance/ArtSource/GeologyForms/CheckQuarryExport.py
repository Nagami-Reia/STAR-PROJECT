"""Read the two FBXs and verify the surveyed quarry foot, hewn faces, artwork UVs and tool sockets."""
import json
from pathlib import Path
import sys

import bpy
from mathutils import Vector
from mathutils.kdtree import KDTree

ROOT=Path(__file__).resolve().parent


def inspect(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.wm.fbx_import(filepath=str(path))
    obj=next(o for o in bpy.context.scene.objects if o.type=="MESH")
    m=obj.data
    xyz=[obj.matrix_world@v.co for v in m.vertices]
    sawn=set()
    faces={}
    for poly in m.polygons:
        if m.materials[poly.material_index].name!="Basalt_Sawn":
            continue
        key=tuple(sorted(tuple(round(float(v),6) for v in xyz[i]) for i in poly.vertices))
        corners={}
        for corner in poly.loop_indices:
            point=tuple(round(v,6) for v in xyz[m.loops[corner].vertex_index])
            corners[point]=[tuple(layer.uv[corner].vector) for layer in m.uv_layers]
        faces[key]=corners
        sawn.update(poly.vertices)
    sockets={o.name:[tuple(row) for row in o.matrix_world] for o in bpy.context.scene.objects if o.name.startswith("SOCKET_")}
    return dict(sawn=[xyz[i] for i in sawn],beds=[v for v in xyz if v.z<0.],faces=faces,sockets=sockets)


def difference(a,b):
    assert len(a)==len(b),(len(a),len(b))
    tree=KDTree(len(b))
    for i,p in enumerate(b):tree.insert(p,i)
    tree.balance()
    return max(tree.find(p)[2] for p in a)


source=inspect(ROOT.parent/"Quarry04/QuarryBasalt.fbx")
final=inspect(ROOT/"QuarryBasalt.fbx")
assert set(final["faces"])==set(source["faces"])
uv_delta=max(abs(s-t) for face,corners in source["faces"].items() for point,UV in corners.items()
             for ref,new in zip(UV,final["faces"][face][point]) for s,t in zip(ref,new))
assert set(final["sockets"])==set(source["sockets"])=={"SOCKET_CoreSite","SOCKET_SampleFace_West"}
socket_delta=max(abs(a-b) for key,rows in source["sockets"].items() for old,new in zip(rows,final["sockets"][key])
                 for a,b in zip(old,new))
result=dict(sawn_triangles=len(final["faces"]),sawn_position_error_m=difference(source["sawn"],final["sawn"]),
            basal_position_error_m=difference(source["beds"],final["beds"]),sawn_uv_error=uv_delta,
            socket_transform_error=socket_delta)
assert all(value<.00001 for key,value in result.items() if key.endswith(("error","error_m"))),result
output=Path(sys.argv[sys.argv.index("--")+1]) if "--" in sys.argv else ROOT/"QuarryExportRegistration.json"
output.write_text(json.dumps(result,indent=2)+"\n")
print(result)
