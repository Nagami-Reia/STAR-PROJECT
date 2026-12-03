"""Measure exported static meshes with Blender in background mode."""
import argparse
from collections import Counter
import hashlib
import json
import math
from pathlib import Path
import sys
from statistics import median

import bpy


def bounds(points):
    return {"min_m": [min(p[i] for p in points) for i in range(3)],
            "max_m": [max(p[i] for p in points) for i in range(3)]}


def inspect_file(path):
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for block in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(block)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.wm.fbx_import(filepath=str(path))
    surfaces, collision, visual_extents = [], [], []
    for obj in sorted(bpy.context.scene.objects, key=lambda entry: entry.name):
        if obj.type != "MESH":
            continue
        mesh = obj.data
        points = [tuple(obj.matrix_world @ vertex.co) for vertex in mesh.vertices]
        if not points or not all(math.isfinite(v) for point in points for v in point):
            raise ValueError(f"{path.name}: {obj.name} has empty or invalid geometry")
        extent = bounds(points)
        shape = {"name": obj.name, "origin_m": list(obj.matrix_world.translation), **extent}
        if obj.name.upper().startswith(("UCX_", "UBX_", "USP_", "UCP_")):
            collision.append(shape)
            continue
        visual_extents.extend((extent["min_m"], extent["max_m"]))
        mesh.calc_loop_triangles()
        uv_layer = mesh.uv_layers.active
        slots = [slot.name for slot in obj.material_slots]
        usage = Counter()
        mapped = 0
        densities = []
        slot_densities = {}
        edge_normals = {}
        position_keys = [tuple(round(x,5) for x in p) for p in points]
        for triangle in mesh.loop_triangles:
            index = triangle.material_index
            usage[slots[index] if index < len(slots) else "(unassigned)"] += 1
            if uv_layer:
                a, b, c = (uv_layer.uv[i].vector for i in triangle.loops)
                area_twice = (b.x-a.x)*(c.y-a.y) - (b.y-a.y)*(c.x-a.x)
                if abs(area_twice) > 1.e-12:
                    mapped += 1
                    pa,pb,pc=(obj.matrix_world @ mesh.vertices[i].co for i in triangle.vertices)
                    double_area=(pb-pa).cross(pc-pa).length
                    if double_area>1.e-12:
                        density=math.sqrt(abs(area_twice)/double_area)
                        densities.append(density)
                        slot_densities.setdefault(slots[index] if index<len(slots) else "(unassigned)",[]).append(density)
            for i in range(3):
                a,b=(position_keys[triangle.vertices[j%3]] for j in (i,i+1))
                edge_normals.setdefault(tuple(sorted((a,b))),[]).append(triangle.normal.copy())
        if not mesh.loop_triangles:
            raise ValueError(f"{path.name}: {obj.name} has no renderable triangles")
        shared=[normals for normals in edge_normals.values() if len(normals)==2]
        hard=sum(abs(a.dot(b))<math.sin(math.radians(2)) for a,b in shared)
        surfaces.append({**shape, "vertices": len(points), "triangles": len(mesh.loop_triangles),
                         "welded_manifold_edges":len(shared),"unbevelled_88_to_92_degree_edges":hard,
                         "right_angle_fraction":round(hard/max(1,len(shared)),5),
                         "median_uv_tiles_per_metre":round(median(densities),5) if densities else 0,
                         "uv_tiles_per_metre_by_material":{k:round(median(v),5) for k,v in slot_densities.items()},
                         "material_slots": slots, "triangles_by_material": dict(usage),
                         "uv_layers": [layer.name for layer in mesh.uv_layers],
                         "triangles_with_uv_area": mapped})
    if not surfaces:
        raise ValueError(f"{path.name} contains no visual mesh")
    return {"sha256": digest.hexdigest(), **bounds(visual_extents), "surfaces": surfaces, "collision": collision}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path, help="An exported FBX or a directory of FBX files")
    parser.add_argument("output", type=Path, help="Destination for the JSON measurements")
    args = parser.parse_args(sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else [])
    supplied = args.input.resolve(strict=True)
    root = supplied if supplied.is_dir() else supplied.parent
    paths = sorted(root.rglob("*.fbx")) if supplied.is_dir() else [supplied]
    if not paths or any(path.suffix.lower() != ".fbx" for path in paths):
        raise ValueError(f"Expected exported FBX geometry at {supplied}")
    result = {path.relative_to(root).as_posix(): inspect_file(path) for path in paths}
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps({"blender": bpy.app.version_string, "files": result}, indent=2)+"\n",
                           encoding="utf-8")
    print(f"Measured {len(result)} FBX files in {root}")
