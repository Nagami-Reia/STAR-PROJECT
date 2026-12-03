"""Trace the tested approach views from the pilot's eye through an exported cockpit."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import sys

import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree


NEAR_CLIP_M = .10  # UE 5.8 BaseEngine.ini, NearClipPlane=10 cm.


def approach_targets():
    # Blender +Y is port. The ship reaches the berth at UE (-88, 1.6, .65) m.
    targets = {
        "aligned coupling": (88., 0., 0.),
        "coupling at rendezvous": (88., 1.6, -.65),
        "port entry light": (76., 7.1, -2.15),
        "starboard entry light": (76., -3.9, -2.15),
    }
    for name, target in targets.items():
        yield name, Vector(target), Vector((1., 0., 0.))
    # Height and head pitch recorded in the Coldstep approach on the level ship.
    for height, pitch in ((600., -82.), (126.42875877380371, -62.3978567504258),
                          (58.14897636413574, -40.22379712225328)):
        horizontal = height / math.tan(math.radians(-pitch))
        target = Vector((horizontal, 0., -height))
        yield f"Coldstep at {height:.0f} m", target, target.normalized()


def opaque_geometry(clear_materials):
    vertices, triangles, faces = [], [], []
    used_slots = set()
    for obj in bpy.context.scene.objects:
        if obj.type != "MESH" or obj.name.upper().startswith(("UCX_", "UBX_", "USP_", "UCP_")):
            continue
        mesh = obj.data
        start = len(vertices)
        vertices.extend(obj.matrix_world @ vertex.co for vertex in mesh.vertices)
        mesh.calc_loop_triangles()
        for triangle in mesh.loop_triangles:
            slot = obj.material_slots[triangle.material_index].name if triangle.material_index < len(obj.material_slots) else "(unassigned)"
            used_slots.add(slot)
            if slot in clear_materials:
                continue
            triangles.append(tuple(start+i for i in triangle.vertices))
            faces.append((obj.name, slot))
    if not used_slots:
        raise ValueError("The exported cockpit contains no visible mesh faces")
    if clear_materials - used_slots:
        raise ValueError(f"Unused glazing slots: {sorted(clear_materials - used_slots)}")
    tree = BVHTree.FromPolygons(vertices, triangles, all_triangles=True) if triangles else None
    return tree, faces


def inspect(fbx, clear_materials):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.wm.fbx_import(filepath=str(fbx))
    tree, faces = opaque_geometry(clear_materials)
    results = {}
    for name, target, forward in approach_targets():
        direction = target.normalized()
        # The descent camera looks straight at its target. At rendezvous both entry
        # lights and the coupling are in a single view whose camera faces +X.
        start_distance = NEAR_CLIP_M/direction.dot(forward)
        hit = tree.ray_cast(direction*start_distance, direction, target.length-start_distance) if tree else None
        obstruction = None
        if hit and hit[2] is not None:
            point, _, index, distance = hit
            obj, material = faces[index]
            obstruction = {"mesh": obj, "material": material, "distance_m": distance+start_distance, "point_m": list(point)}
        results[name] = {"direction": list(direction), "obstruction": obstruction}
    return {"fbx": fbx.name, "sha256": hashlib.sha256(fbx.read_bytes()).hexdigest(),
            "clear_materials": sorted(clear_materials), "near_clip_m": NEAR_CLIP_M, "rays": results}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fbx", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--clear-material", action="append", default=[], help="A glazing slot verified to transmit the view in-game")
    options = parser.parse_args(sys.argv[sys.argv.index("--")+1:])
    result = inspect(options.fbx.resolve(strict=True), set(options.clear_material))
    options.output.parent.mkdir(parents=True, exist_ok=True)
    options.output.write_text(json.dumps(result, indent=2)+"\n", encoding="utf-8")
    blocked = [name for name, ray in result["rays"].items() if ray["obstruction"]]
    if blocked:
        raise ValueError(f"Pilot view obstructed: {', '.join(blocked)}")
    print(f"All {len(result['rays'])} cockpit sightlines are clear")
