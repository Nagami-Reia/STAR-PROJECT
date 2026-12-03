"""Build the two external store silhouettes shown on the Air Cover reference plate."""
import math
from pathlib import Path

import bpy

out = Path(__file__).resolve().parent / "AirCover"
out.mkdir(exist_ok=True)
for label, nose, stripe in [("RadarStore", "Belly", "Amber"), ("InfraredStore", "Instruments", "Primer")]:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    points, faces, slots = [], [], []
    palette = ["Alloy", nose, stripe, "Boot"]
    rings = [(-1.08,.11),(-.99,.155),(-.82,.16),(-.78,.16),(.52,.16),(.57,.16),(.72,.15),(.91,.12),(1.01,.055),(1.03,.012)]
    for x,r in rings:
        for i in range(24):
            a=i*math.tau/24
            points.append((x,r*math.cos(a),r*math.sin(a)))
    for ring, material in enumerate([3,0,2,0,2,0,1,1,1]):
        for i in range(24):
            a=ring*24+i; b=ring*24+(i+1)%24
            faces.append((a,b,b+24,a+24)); slots.append(material)
    for ring in (0,len(rings)-1):
        face=[ring*24+i for i in range(24)]
        faces.append(tuple(reversed(face)) if ring==0 else tuple(face)); slots.append(3 if ring==0 else 1)
    for i in range(4):
        a=(i+.5)*math.pi/2
        for section in (0.,.024):
            for x,r in [(-.97,.11),(-.96,.37),(-.78,.355),(-.50,.13)]:
                points.append((x,r*math.cos(a)-section*math.sin(a),r*math.sin(a)+section*math.cos(a)))
        start=len(points)-8
        for order in [(3,2,1,0),(4,5,6,7),(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7)]:
            faces.append(tuple(start+j for j in order));slots.append(0)
    mesh=bpy.data.meshes.new(label);mesh.from_pydata(points,[],faces);mesh.update()
    craft=bpy.data.objects.new(label,mesh);bpy.context.collection.objects.link(craft)
    for name in palette: mesh.materials.append(bpy.data.materials.new(name))
    for poly,slot in zip(mesh.polygons,slots):
        poly.material_index=slot
        poly.use_smooth=poly.index<24*(len(rings)-1)
    bpy.ops.object.select_all(action="DESELECT");craft.select_set(True);bpy.context.view_layer.objects.active=craft
    bpy.ops.export_scene.fbx(filepath=str(out/(label+".fbx")),use_selection=True,axis_forward="-Y",axis_up="Z",add_leaf_bones=False)
