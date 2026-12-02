import bpy
from pathlib import Path
bpy.ops.wm.open_mainfile(filepath=str(Path(__file__).resolve().parent / "CrewCabin.blend"))
for o in bpy.data.objects:
    if o.name.startswith(("Floor pan", "Padded anti", "Removable instrument fascia", "Aisle deck")):
        bb = [o.matrix_world @ __import__("mathutils").Vector(v) for v in o.bound_box]
        print("DBG", o.name, o.data.name, [round(min(p[i] for p in bb), 3) for i in range(3)],
              [round(max(p[i] for p in bb), 3) for i in range(3)], [c.name for c in o.users_collection])
