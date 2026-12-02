"""Check the closed pressure shell, transparent panels and boarding aperture in the exported Blender assembly."""
import argparse
import json
import math
import sys
from pathlib import Path

import bpy
from mathutils import Vector


def assembled_parts(names, manifest):
    parts=[]
    for name in names:
        mesh=bpy.data.objects[name]
        slots=[material.name if material else "" for material in mesh.data.materials]
        parts.append((mesh,Vector(manifest[name]["pivot_m"]),slots))
    return parts


def surface(eye, direction, parts, front_faces_only=False):
    origin=eye
    for _ in range(64):
        nearest=None
        for mesh,pivot,materials in parts:
            hit,local,normal,index=mesh.ray_cast(origin-pivot,direction,distance=24.)
            if not hit:
                continue
            point=local+pivot
            distance=(point-origin).dot(direction)
            if nearest is None or distance<nearest[0]:
                material=materials[mesh.data.polygons[index].material_index]
                glass="Glaz" in material or "Glass" in material
                nearest=(distance,point,normal,glass)
        if nearest is None:
            return None
        _,point,normal,glass=nearest
        if not front_faces_only or glass or normal.dot(direction)<=.001:
            return "glass" if glass else "structure"
        origin=point+direction*.00025
    raise RuntimeError("Could not resolve the front surface of the pressure hull")


def directions(count):
    angle=math.pi*(3.-math.sqrt(5.))
    for i in range(count):
        z=1.-2.*(i+.5)/count
        radius=math.sqrt(1.-z*z)
        yield Vector((radius*math.cos(angle*i),radius*math.sin(angle*i),z))


opts=argparse.ArgumentParser(description=__doc__)
opts.add_argument("--report",type=Path)
args=opts.parse_args(sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else [])
model=Path(bpy.data.filepath)
manifest=json.loads((model.parent/"Components.json").read_text())
hull,door,interior=assembled_parts(("CrewFuselage","CrewHatch","CrewInterior"),manifest)
samples=list(directions(12000))
witnesses={"pilot":(3.98,0.,1.39),"forward_aisle":(2.64,-.34,1.44),
           "door_handle":(.91,-.62,1.41),"aft_cabin":(-.43,-.30,1.36)}
measurements={}
for name,point in witnesses.items():
    eye=Vector(point)
    gaps=culled=windows=open_door=0
    for ray in samples:
        closed=surface(eye,ray,(hull,door))
        gaps+=closed is None
        windows+=closed=="glass"
        culled+=surface(eye,ray,(hull,door,interior),True) is None
        open_door+=surface(eye,ray,(hull,)) is None
    measurements[name]=dict(directions=len(samples),closed_gaps=gaps,visible_gaps=culled,
                            glass_hits=windows,open_door_directions=open_door)
    print(name,measurements[name])
if args.report:
    args.report.write_text(json.dumps(measurements,indent=2)+"\n")
if any(row["closed_gaps"] or row["visible_gaps"] or not row["glass_hits"] or not row["open_door_directions"]
       for row in measurements.values()):
    raise RuntimeError("Pressure shell, glazing or boarding aperture did not pass the geometric check")
