"""Check the exported undercarriage vertices at the poses recorded by the packaged Unreal game."""
import argparse
import csv
import json
from pathlib import Path
import sys

import bpy
import numpy as np
from mathutils import Quaternion


def inspect(transforms):
    shapes={}
    min_gear=min_stair=float("inf")
    max_gear=max_stair=-float("inf")
    count=0
    with transforms.open(encoding="utf-8-sig",newline="") as stream:
        for row in csv.DictReader(stream):
            name=row["component"]
            if name not in shapes:
                mesh=bpy.data.objects[name].data
                coordinates=np.empty(len(mesh.vertices)*3,dtype=np.float32)
                mesh.vertices.foreach_get("co",coordinates)
                shapes[name]=coordinates.reshape((-1,3))*[100.,-100.,100.]
            q=Quaternion(tuple(float(row[key]) for key in ("qw","qx","qy","qz")))
            shift=[float(row[key]) for key in ("x","y","z")]
            vertices=shapes[name]@np.asarray(q.to_matrix()).T+shift
            x,y,z=vertices.T
            # The main deck, including the narrow passage that continues beside the seat.
            inside=(x>=-86)&(x<=370)&(y>=-106)&(y<=114.9)
            inside|=(x>=370)&(x<=451)&(y>=30)&(y<=95)
            inside|=(x>=370)&(x<=512)&(y>=-73)&(y<=31)
            high=float(z[inside].max()) if inside.any() else -float("inf")
            if name.startswith("Crew"):
                max_stair=max(max_stair,high);min_stair=min(min_stair,float(z.min()))
            else:
                max_gear=max(max_gear,high);min_gear=min(min_gear,float(z.min()))
            count+=1
    expected=201*16
    if count!=expected or len(shapes)!=16:
        raise ValueError(f"Expected {expected} samples across 16 meshes, found {count} for {len(shapes)}")
    results={"poses":201,"moving_meshes":len(shapes),"vertices_per_pose":sum(len(v) for v in shapes.values()),
             "landing_gear_below_cabin_floor_cm":round(-29.-max_gear,2),
             "stairs_below_cabin_floor_cm":round(-29.-max_stair,2),
             "landing_gear_below_ground_cm":round(max(0.,-220.-min_gear),2),
             "stairs_below_ground_cm":round(max(0.,-220.-min_stair),2)}
    if min(results["landing_gear_below_cabin_floor_cm"],results["stairs_below_cabin_floor_cm"])<.4 or max(
        results["landing_gear_below_ground_cm"],results["stairs_below_ground_cm"])>.25:
        raise ValueError(f"Cabin floor or ground interference: {results}")
    return results


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("transforms",type=Path)
    parser.add_argument("result",type=Path)
    args=parser.parse_args(sys.argv[sys.argv.index("--")+1:])
    measured=inspect(args.transforms)
    args.result.write_text(json.dumps(measured,indent=2)+"\n",encoding="utf-8")
    print(measured)
