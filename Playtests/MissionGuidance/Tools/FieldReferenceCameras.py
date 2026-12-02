"""Place packaged-game survey cameras in a Blender district scene."""
import argparse
import json
import math
from pathlib import Path
import sys

import bpy
from mathutils import Matrix, Vector


def place(reference, planet):
    data = json.loads(Path(reference).read_text(encoding="utf-8-sig"))
    name = f"{planet} field cameras"
    scene = bpy.context.scene
    collection = bpy.data.collections.get(name)
    if collection is None:
        collection = bpy.data.collections.new(name)
    if collection not in list(scene.collection.children):
        scene.collection.children.link(collection)
    cameras = []
    for label, view in data["planets"][planet].items():
        name = f"{planet} {label}"
        camera = collection.objects.get(name)
        if camera is None:
            camera = bpy.data.objects.new(name, bpy.data.cameras.new(name))
            collection.objects.link(camera)
        if camera.type != "CAMERA":
            raise ValueError(f"Expected a camera at {collection.name}/{name}")
        forward, up = Vector(view["direction"]).normalized(), Vector(view["view_up"]).normalized()
        right = forward.cross(up).normalized()
        camera.rotation_mode = "QUATERNION"
        camera.rotation_quaternion = Matrix((right,right.cross(forward),-forward)).transposed().to_quaternion()
        camera.location = view["eye_m"]
        camera.data.sensor_fit = "HORIZONTAL"
        camera.data.sensor_width = 36.
        camera.data.lens = 18./math.tan(.5*math.radians(data["horizontal_fov_deg"]))
        camera.data.clip_start = data["near_clip_m"]
        cameras.append(camera)
    return cameras


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("planet", choices=("Ferrum","Rime","Cinder"))
    parser.add_argument("output", type=Path, help="Blender library for appending this planet's cameras")
    args = parser.parse_args(sys.argv[sys.argv.index("--")+1:])
    place(args.reference, args.planet)
    collection = bpy.data.collections[f"{args.planet} field cameras"]
    if bpy.data.filepath and args.output.resolve() == Path(bpy.data.filepath).resolve():
        raise ValueError("Choose a separate file for the camera library")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    bpy.data.libraries.write(str(args.output.resolve()), {collection})
