"""Render the quarter, dorsal and aft inspections with the same physical assemblies."""
from pathlib import Path
import runpy
import math
import json
from mathutils import Vector, Quaternion
here=Path(__file__).resolve().parent
env=runpy.run_path(str(here/"ReviewQuarter.py"))
scene,cam,eye,out=(env[k] for k in ("scene","cam","eye","OUT"))
env["floor_obj"].hide_render=True
views=json.loads((here/"ReferenceStations.json").read_text())["views"]
for which,w,h in (("plan",757,462),("rear",771,462)):
    a,b,roll,dist,px,cx,cy=views[which]
    a,b=map(math.radians,(a,b))
    ray=Vector((math.cos(a)*math.cos(b),math.sin(a)*math.cos(b),math.sin(b)))
    eye.location=ray*dist
    eye.rotation_quaternion=(-ray).to_track_quat('-Z','Y')@Quaternion((0,0,1),math.radians(roll))
    cam.lens=px*dist*36./w
    cam.shift_x=(w/2.-cx)/w;cam.shift_y=(cy-h/2.)/w
    scene.render.resolution_x=w;scene.render.resolution_y=h
    scene.cycles.samples=16
    scene.render.filepath=str(out/("model-"+which+".png"))
    import bpy
    bpy.ops.render.render(write_still=True)
