"""Check the posed suit against its solid stick and throttle. Run in background Blender.

blender -b -P Tools/CheckCrewGripMesh.py -- <CrewGripBones.csv> <report.json>
The matrices are exported by the native StarProject.Crew.GripSweep test using -CrewGripSkin.
"""
import csv
import json
import sys
from pathlib import Path

import bpy
import numpy as np
from mathutils.bvhtree import BVHTree


ROOT = Path(__file__).resolve().parents[1]
FLIP = np.array((1., -1., 1.))


def load_objects(path, names):
    with bpy.data.libraries.load(str(path)) as (_, incoming):
        incoming.objects = list(names)
    return incoming.objects


def glove(obj, side):
    suffix = "_r" if side else "_l"
    digits = ("index", "middle", "ring", "pinky", "thumb")
    selected = []
    vertex_ids = []
    influences = {}
    owners = []
    for v in obj.data.vertices:
        weights = [(obj.vertex_groups[g.group].name, g.weight) for g in v.groups if g.weight > 0.]
        contact = [(n, w) for n, w in weights if n.endswith(suffix) and
                   (n.startswith("hand_") or n.split("_")[0] in digits)]
        if sum(w for _, w in contact) < .4:
            continue
        i = len(selected)
        vertex_ids.append(v.index)
        selected.append(tuple(obj.matrix_world @ v.co))
        owners.append(max(contact, key=lambda pair: pair[1])[0].split("_")[0])
        total = sum(w for _, w in weights)
        for name, weight in weights:
            ids, values = influences.setdefault(name, ([], []))
            ids.append(i)
            values.append(weight / total)
    obj.data.calc_loop_triangles()
    mapping = np.full(len(obj.data.vertices), -1)
    mapping[vertex_ids] = np.arange(len(vertex_ids))
    faces = mapping[np.asarray([tuple(t.vertices) for t in obj.data.loop_triangles])]
    faces = faces[np.all(faces >= 0, axis=1)]
    return (np.asarray(selected) * 100. * FLIP, np.asarray(owners), faces,
            {k: (np.asarray(ids), np.asarray(weights)[:, None]) for k, (ids, weights) in influences.items()})


def solids(obj):
    mesh = obj.data
    mesh.calc_loop_triangles()
    vertices = np.asarray([tuple(v.co) for v in mesh.vertices]) * 100.
    faces = np.asarray([tuple(t.vertices) for t in mesh.loop_triangles], dtype=int)
    parent = list(range(len(vertices)))

    def root(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    for a, b, c in faces:
        owner = root(a)
        parent[root(b)] = owner
        parent[root(c)] = owner
    islands = {}
    for tri in faces:
        islands.setdefault(root(tri[0]), []).append(tri)
    parts = []
    for triangles in islands.values():
        indices, remap = np.unique(triangles, return_inverse=True)
        points = vertices[indices]
        tri = remap.reshape(-1, 3)
        rel = points - points.mean(axis=0)
        volume = np.einsum("ij,ij->", rel[tri[:, 0]], np.cross(rel[tri[:, 1]], rel[tri[:, 2]]))
        if volume < 0.:
            tri = tri[:, ::-1]
        tree = BVHTree.FromPolygons(points.tolist(), tri.tolist(), all_triangles=True)
        parts.append((points.min(axis=0), points.max(axis=0), tree))
    return parts


def signed_distances(points, parts, margin=1.6):
    # The control has overlapping, individually solid traction beads, body and crown.
    # The union's signed distance is the minimum of the signed part distances.
    gaps = np.full(len(points), margin)
    for low, high, tree in parts:
        close = np.flatnonzero(np.all((points >= low-margin) & (points <= high+margin), axis=1))
        for i in close:
            p = points[i]
            near, normal, _, distance = tree.find_nearest(p)
            if np.all((p >= low) & (p <= high)) and np.dot(p - near, normal) < 0.:
                ray = np.array((.87643, .40572, .2612))
                start = p
                crossings = 0
                for _ in range(20):
                    hit = tree.ray_cast(start, ray)[0]
                    if hit is None:
                        break
                    crossings += 1
                    start = np.asarray(hit) + ray*.001
                if crossings % 2:
                    distance = -distance
            gaps[i] = min(gaps[i], distance)
    return gaps


def main():
    source, path = map(Path, sys.argv[sys.argv.index("--") + 1:])
    poses = {}
    with source.open(encoding="utf-8-sig", newline="") as handle:
        for index, side, joint, *values in csv.reader(handle):
            poses.setdefault((int(index), int(side)), {})[joint] = np.asarray(values, dtype=float).reshape(4, 3)
    suit, = load_objects(ROOT / "ArtSource/Crew/Surveyor.blend", ["Surveyor"])
    controls = load_objects(ROOT / "ArtSource/CrewCabin/CrewCabin.blend", ["CrewThrottle", "CrewStick"])
    hands = [glove(suit, s) for s in range(2)]
    surfaces = [solids(control) for control in controls]
    result = []
    for (index, side), transforms in sorted(poses.items()):
        bind, owners, faces, influences = hands[side]
        current = np.zeros_like(bind)
        for bone, (ids, weights) in influences.items():
            matrix = transforms[bone]
            current[ids] += (bind[ids] @ matrix[1:] + matrix[0]) * weights
        # Flat palm pads have no central vertex. Also sample across the actual rendered triangles.
        triangles = current[faces]
        longest = np.linalg.norm(triangles - np.roll(triangles, 1, axis=1), axis=2).max(axis=1)
        subdivisions = np.clip(np.ceil(longest/.38).astype(int), 1, 32)
        points, labels = [current], [owners]
        for count in np.unique(subdivisions[subdivisions > 1]):
            chosen = subdivisions == count
            tri = triangles[chosen]
            for a in range(count+1):
                for b in range(count+1-a):
                    if a == count or b == count or (a == 0 and b == 0):
                        continue
                    c = count - a - b
                    points.append((tri[:, 0]*a + tri[:, 1]*b + tri[:, 2]*c) / count)
                    labels.append(owners[faces[chosen, np.argmax([a, b, c])]])
        owners = np.concatenate(labels)
        gaps = signed_distances(np.concatenate(points) * FLIP, surfaces[side])
        result.append(dict(pose=index, control=controls[side].name, vertices=len(current), surface_samples=len(gaps),
                           penetration_cm=round(max(0., -gaps.min()), 4),
                           samples_over_1mm=int((gaps < -.1).sum()),
                           nearest_skin_cm={name: round(float(gaps[owners == name].min()), 4)
                                            for name in np.unique(owners)}))
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(result, indent=2), encoding="utf-8")
    print(json.dumps({"poses": len(result), "max_penetration_cm": max(r["penetration_cm"] for r in result),
                      "max_samples_over_1mm": max(r["samples_over_1mm"] for r in result)}))


if __name__ == "__main__":
    main()
