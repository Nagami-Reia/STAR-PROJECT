"""Check the sightline to each instrument graduation on the exported cabin mesh in Blender."""
import argparse
import json
import math
import sys
from collections import Counter
from pathlib import Path

import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree


def load_instruments(fbx, names):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.wm.fbx_import(filepath=str(fbx))
    vertices, faces, slots = [], [], []
    artwork = {name: [] for name in names}
    for obj in bpy.context.scene.objects:
        if obj.type != "MESH" or obj.name.startswith("UCX_"):
            continue
        mesh = obj.data
        mesh.calc_loop_triangles()
        offset = len(vertices)
        vertices.extend(obj.matrix_world @ v.co for v in mesh.vertices)
        uv = mesh.uv_layers["UVDetail"].uv
        for tri in mesh.loop_triangles:
            slot = obj.material_slots[tri.material_index].name
            if slot in {"M_Glazing_OpticalClear", "M_DeckHud"}:
                continue
            indices = tuple(offset+i for i in tri.vertices)
            faces.append(indices)
            slots.append(slot)
            if slot != "M_DeckDisplay":
                continue
            coords = [Vector((uv[i].vector.x*1024, (1-uv[i].vector.y)*1024)) for i in tri.loops]
            centre = sum(coords, Vector((0, 0)))/3
            tile = math.floor(centre.x/128)
            if 512 <= centre.y < 640 and 0 <= tile < len(names):
                artwork[names[tile]].append((coords, tuple(vertices[i] for i in indices)))
    return BVHTree.FromPolygons(vertices, faces, all_triangles=True), slots, artwork


def surface_point(triangles, uv):
    for (a, b, c), (p, q, r) in triangles:
        ab, ac, delta = b-a, c-a, uv-a
        determinant = ab.cross(ac)
        if abs(determinant) < 1.e-7:
            continue
        u, v = delta.cross(ac)/determinant, ab.cross(delta)/determinant
        if min(u, v, 1-u-v) >= -1.e-5:
            return p + u*(q-p) + v*(r-p)
    raise ValueError(f"No exported dial artwork under atlas coordinate {tuple(uv)}")


def pilot_screen(point, eye):
    pitch, focal = math.radians(-2.), 480./math.tan(math.radians(46.))
    x, y, z = point-eye
    forward = x*math.cos(pitch) + z*math.sin(pitch)
    height = z*math.cos(pitch) - x*math.sin(pitch)
    return (480.-focal*y/forward, 270.-focal*height/forward)


def inspect(fbx):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"ArtSource/SurveyCraft"))
    from FlightDeckLayout import GAUGES

    names = [entry[0] for entry in GAUGES]
    tree, slots, artwork = load_instruments(fbx, names)
    eyes = {"pilot": (4.05, 0., 1.64), "port": (4.05, .055, 1.61), "starboard": (4.05, -.055, 1.67)}
    results = {}
    for idx, name in enumerate(names):
        centre = Vector((idx*128.+64., 576.))
        targets = [surface_point(artwork[name], centre+Vector((math.cos(a*math.tau/72), math.sin(a*math.tau/72)))*r)
                   for r in (16., 34., 48., 52., 59.) for a in range(72)]
        readings = {}
        for label, eye in eyes.items():
            origin, blocked = Vector(eye), Counter()
            for target in targets:
                direction = target-origin
                hit, _, index, _ = tree.ray_cast(origin, direction.normalized(), direction.length+.002)
                if hit is None:
                    blocked["missing face"] += 1
                elif slots[index] != "M_DeckDisplay" or (hit-target).length > .0005:
                    blocked[slots[index]] += 1
            readings[label] = {"visible": len(targets)-sum(blocked.values()), "sampled": len(targets), "blocked_by": dict(blocked)}
            if label == "pilot" and name == "CAB":
                rim = [surface_point(artwork[name], centre+Vector((math.cos(a*math.tau/72), math.sin(a*math.tau/72)))*63.)
                       for a in range(72)]
                xs, ys = zip(*(pilot_screen(point, origin) for point in rim))
                readings[label]["dial_bounds_960x540"] = [round(v, 1) for v in (min(xs), min(ys), max(xs), max(ys))]
        results[name] = readings
    return results


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fbx", type=Path)
    parser.add_argument("report", type=Path)
    args = parser.parse_args(sys.argv[sys.argv.index("--")+1:])
    result = inspect(args.fbx.resolve(strict=True))
    args.report.write_text(json.dumps(result, indent=2)+"\n", encoding="utf-8")
    for dial, views in result.items():
        print(dial, {eye: (reading["visible"], reading["sampled"], reading["blocked_by"]) for eye, reading in views.items()})
    if any(reading["blocked_by"] for views in result.values() for reading in views.values()):
        raise ValueError("Physical cabin geometry masks part of an instrument face")
    left, top, right, bottom = result["CAB"]["pilot"]["dial_bounds_960x540"]
    if min(left, top, 960-right, 540-bottom) < 4:
        raise ValueError("Port instrument is clipped at the normal forward pilot view")
