"""Quarry 04 columnar basalt - reproducible Blender generator.

Run from this folder (Git Bash):
  "D:/blender-5.2.3-candidate+v52.fab76e95306d-windows.amd64-release/blender.exe" \
      --background --factory-startup --python-exit-code 2 --python BuildModels.py [-- --no-preview]

Every input and product path is relative to this file's folder:
  inputs   QuarryBasalt-reference.obj, Core-section-geometry.txt and Tools/CheckQuarrySection.py
  products QuarryBasalt.blend, QuarryBasalt.fbx, QuarryBasalt.obj, QuarryBasalt_AO.png,
           QuarryBasalt_DetailNormal_Rock.png, QuarryBasalt_DetailNormal_Sawn.png,
           QuarryBasalt_BuildReport.json, SectionReadback.json, Preview/*.png

Coordinates: Blender metres, +Z up, forward +X, starboard -Y.  Unreal cm = (100x, -100y, 100z).
"""
import argparse
import json
import math
import random
import re
import runpy
import sys
from pathlib import Path

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector, noise

HERE = Path(__file__).resolve().parent
REFERENCE_OBJ = HERE / "QuarryBasalt-reference.obj"
REPORT = HERE / "Core-section-geometry.txt"
CHECKER = HERE.parents[1] / "Tools" / "CheckQuarrySection.py"
OUT_BLEND = HERE / "QuarryBasalt.blend"
OUT_FBX = HERE / "QuarryBasalt.fbx"
OUT_OBJ = HERE / "QuarryBasalt.obj"
OUT_AO = HERE / "QuarryBasalt_AO.png"
OUT_N_ROCK = HERE / "QuarryBasalt_DetailNormal_Rock.png"
OUT_N_SAWN = HERE / "QuarryBasalt_DetailNormal_Sawn.png"
OUT_REPORT = HERE / "QuarryBasalt_BuildReport.json"
OUT_READBACK = HERE / "SectionReadback.json"
PREVIEW_DIR = HERE / "Preview"

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
parser = argparse.ArgumentParser(description="Quarry 04 basalt generator")
parser.add_argument("--no-preview", action="store_true", help="skip the Cycles preview renders")
parser.add_argument("--no-bake", action="store_true", help="reuse an existing AO map instead of baking")
options = parser.parse_args(argv)

# ---------------------------------------------------------------------------------------------
# Fixed survey data
# ---------------------------------------------------------------------------------------------
BASE_Z = -0.035                       # report section plane / column base rings
CORE_CENTRE = (0.311887, 0.094274)    # junction of columns 20, 21, 29 (brief + registration)
CORE_DIAMETER = 0.18                  # specimen diameter
BORE_DIAMETER = 0.188                 # drilled hole = core + 4 mm kerf each side
BENCH_Z = 1.10                        # sawn coring bench (columns 20, 21, 29)
BORE_BOTTOM_Z = 0.65                  # broken-off core stub at the bottom of the hole
BENCH_COLUMNS = (20, 21, 29)
# Lamp from QuarryBasaltOutcrop.cpp (Unreal cm, Y reflected into Blender metres).
LAMP = Vector((-3.65, 1.92, 1.05))
LAMP_TARGET = Vector((-0.82, -0.48, 1.38))
BEAM = (LAMP_TARGET - LAMP).normalized()
# West working face: one vertical saw plane square to the lamp beam (horizontal component).
FACE_NORMAL = Vector((-BEAM.x, -BEAM.y, 0.0)).normalized()   # outward, towards the lamp
FACE_OFFSET = 1.64                    # plane n.p = FACE_OFFSET (m)
FACE_FLOOR_Z = 0.34                   # sawn extraction floor in front of the face
FACE_MIN_DEPTH = 0.02                 # columns poking less than this past the plane are left natural

MAT_NAMES = ["Basalt_Weathered", "Basalt_Cap", "Basalt_Fracture", "Basalt_Sawn", "Basalt_Talus"]
WALL, CAP, FRACTURE, SAWN, TALUS = range(5)
FINISH = {   # roughness, specular IOR level, detail normal, normal strength, viewport colour
    "Basalt_Weathered": dict(roughness=0.86, specular=0.40, normal="Rock", strength=0.60, colour=(0.060, 0.058, 0.055)),
    "Basalt_Cap":       dict(roughness=0.92, specular=0.35, normal="Rock", strength=0.80, colour=(0.090, 0.077, 0.064)),
    "Basalt_Fracture":  dict(roughness=0.58, specular=0.50, normal="Rock", strength=0.35, colour=(0.040, 0.041, 0.044)),
    "Basalt_Sawn":      dict(roughness=0.40, specular=0.50, normal="Sawn", strength=0.50, colour=(0.165, 0.163, 0.157)),
    "Basalt_Talus":     dict(roughness=0.88, specular=0.38, normal="Rock", strength=0.90, colour=(0.068, 0.062, 0.056)),
}
DETAIL_TILE_M = 0.60                  # one detail-normal tile per 0.6 m on UVDetail


def log(*items):
    print("[QuarryBasalt]", *items, flush=True)


# ---------------------------------------------------------------------------------------------
# Inputs
# ---------------------------------------------------------------------------------------------
def read_report():
    text = REPORT.read_text(encoding="utf-8-sig")
    sides = [int(n) for n in re.search(r"ColumnSides\[\]\s*=\s*\{([^}]+)", text)[1].replace(",", " ").split()]
    values = [float(n) for n in re.findall(r"([-+]?\d+\.\d+)f", re.search(r"ColumnXY\[\]\s*=\s*\{([^}]+)", text)[1])]
    points = list(zip(values[::2], values[1::2]))
    assert len(sides) == 42 and sum(sides) == len(points) == 244, "report column table changed"
    rings, o = [], 0
    for n in sides:
        rings.append(points[o:o + n])
        o += n
    return sides, rings


def read_obj(path):
    verts, faces = [], []
    for line in path.read_text(encoding="utf-8-sig").splitlines():
        f = line.split()
        if not f or f[0].startswith("#"):
            continue
        if f[0] == "v":
            verts.append(tuple(map(float, f[1:4])))
        elif f[0] == "f":
            faces.append(tuple(int(i) - 1 for i in f[1:]))
    return verts, faces


SIDES, PRINTED = read_report()
REF_V, REF_F = read_obj(REFERENCE_OBJ)
TALUS_START = 6 * sum(SIDES)   # 1464: six rings per column in the reference generator
assert len(REF_V) == 2272 and TALUS_START == 1464

COLUMNS = []   # dicts with base ring, centroid, natural top plane
offset = 0
for c, n in enumerate(SIDES):
    rings = [REF_V[offset + t * n: offset + (t + 1) * n] for t in range(6)]
    offset += 6 * n
    base = [(x, y) for x, y, z in rings[0]]
    assert all(abs(z - BASE_Z) < 1e-9 for _, _, z in rings[0])
    for (px, py), (bx, by) in zip(PRINTED[c], base):
        assert abs(px - bx) <= 0.000501 and abs(py - by) <= 0.000501, f"column {c} base differs from report"
    area = sum(base[k - 1][0] * base[k][1] - base[k][0] * base[k - 1][1] for k in range(n)) * 0.5
    assert area > 0, f"column {c} ring is not counter-clockwise"
    cx = sum(p[0] for p in base) / n
    cy = sum(p[1] for p in base) / n
    top = np.array(rings[5])
    A = np.c_[np.ones(n), top[:, 0] - cx, top[:, 1] - cy]
    a, gx, gy = np.linalg.lstsq(A, top[:, 2], rcond=None)[0]
    slope = math.hypot(gx, gy)
    if slope > 0.30:
        gx, gy = gx * 0.30 / slope, gy * 0.30 / slope
    COLUMNS.append(dict(index=c, base=base, centre=(cx, cy), top=(float(a), float(gx), float(gy))))

TALUS_V = REF_V[TALUS_START:]
TALUS_F = [tuple(i - TALUS_START for i in f) for f in REF_F if min(f) >= TALUS_START]
assert len(TALUS_V) == 808 and all(min(f) >= 0 for f in TALUS_F)


def face_depth(base):
    """How far a footprint pokes past the west saw plane."""
    return max(FACE_NORMAL.x * x + FACE_NORMAL.y * y for x, y in base) - FACE_OFFSET


WEST_COLUMNS = tuple(col["index"] for col in COLUMNS if face_depth(col["base"]) > FACE_MIN_DEPTH)
STUMP_COLUMNS = tuple(col["index"] for col in COLUMNS
                      if min(FACE_NORMAL.x * x + FACE_NORMAL.y * y for x, y in col["base"]) > FACE_OFFSET)

# ---------------------------------------------------------------------------------------------
# Scene
# ---------------------------------------------------------------------------------------------
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = "METRIC"
scene.unit_settings.scale_length = 1.0


def collection(name, parent=None):
    col = bpy.data.collections.new(name)
    (parent or scene.collection).children.link(col)
    return col


COL_SOURCE = collection("QB_Source_Editable")
COL_COLUMNS = collection("QB_Columns", COL_SOURCE)
COL_CUTTERS = collection("QB_Extraction_Cutters", COL_SOURCE)
COL_REFERENCE = collection("QB_Reference")
COL_EXPORT = collection("QB_Export_Applied")
COL_PREVIEW = collection("QB_Preview_Only")


# ---------------------------------------------------------------------------------------------
# Detail maps (procedural heights baked to tileable tangent-space normal maps, OpenGL +Y)
# ---------------------------------------------------------------------------------------------
def spectral_noise(size, seed, beta, kmin, kmax):
    rng = np.random.default_rng(seed)
    fx = np.fft.fftfreq(size) * size
    k = np.hypot(*np.meshgrid(fx, fx))
    amp = np.where((k >= kmin) & (k <= kmax), 1.0 / np.maximum(k, 1.0) ** beta, 0.0)
    spectrum = amp * np.exp(2j * np.pi * rng.random((size, size)))
    h = np.real(np.fft.ifft2(spectrum))
    return (h - h.mean()) / (h.std() + 1e-12)


def gaussian_blur_wrap(img, sigma):
    size = img.shape[0]
    fx = np.fft.fftfreq(size)
    g = np.exp(-2 * (np.pi * sigma) ** 2 * (fx[None, :] ** 2 + fx[:, None] ** 2))
    return np.real(np.fft.ifft2(np.fft.fft2(img) * g))


def height_to_normal(h, strength):
    dx = (np.roll(h, -1, axis=1) - np.roll(h, 1, axis=1)) * 0.5 * strength
    dy = (np.roll(h, -1, axis=0) - np.roll(h, 1, axis=0)) * 0.5 * strength
    n = np.dstack([-dx, -dy, np.ones_like(h)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    return n * 0.5 + 0.5


def save_rgb(array, path, name):
    size = array.shape[0]
    img = bpy.data.images.new(name, size, size, alpha=False, float_buffer=False)
    img.colorspace_settings.name = "Non-Color"
    rgba = np.dstack([array, np.ones(array.shape[:2])]).astype(np.float32)
    img.pixels.foreach_set(rgba.ravel())
    img.filepath_raw = str(path)
    img.file_format = "PNG"
    img.save()
    bpy.data.images.remove(img)


def build_detail_maps(size=1024):
    rng = np.random.default_rng(4104)
    # Weathered rock: fine crystalline grain, broad undulation and scattered vesicle pits.
    h = 0.55 * spectral_noise(size, 11, 1.6, 2, 180) + 0.25 * spectral_noise(size, 12, 0.6, 120, 400)
    pits = np.zeros((size, size))
    idx = rng.integers(0, size, (420, 2))
    pits[idx[:, 0], idx[:, 1]] = rng.uniform(0.6, 1.0, 420)
    h -= 9.0 * gaussian_blur_wrap(pits, 2.2)
    rock = height_to_normal(h, 1.6)
    # Sawn face: straight blade striations along U, slight wander, plucked phenocryst pits.
    v = np.arange(size)[:, None] / size
    u = np.arange(size)[None, :] / size
    stri = np.zeros((size, size))
    for k in range(40, 220, 7):
        stri += rng.uniform(0.2, 1.0) / math.sqrt(k) * np.sin(
            2 * np.pi * (k * (v + 0.0025 * np.sin(2 * np.pi * 3 * u)) + rng.random()))
    stri = stri / stri.std()
    plucks = np.zeros((size, size))
    idx = rng.integers(0, size, (140, 2))
    plucks[idx[:, 0], idx[:, 1]] = rng.uniform(0.5, 1.0, 140)
    hs = 0.7 * stri + 0.12 * spectral_noise(size, 13, 0.8, 100, 400) - 6.0 * gaussian_blur_wrap(plucks, 1.6)
    sawn = height_to_normal(hs, 0.9)
    save_rgb(rock, OUT_N_ROCK, "QuarryBasalt_DetailNormal_Rock")
    save_rgb(sawn, OUT_N_SAWN, "QuarryBasalt_DetailNormal_Sawn")


build_detail_maps()
IMG_N = {
    "Rock": bpy.data.images.load(str(OUT_N_ROCK), check_existing=False),
    "Sawn": bpy.data.images.load(str(OUT_N_SAWN), check_existing=False),
}
for image in IMG_N.values():
    image.colorspace_settings.name = "Non-Color"


# ---------------------------------------------------------------------------------------------
# Materials (named slots shared by every part)
# ---------------------------------------------------------------------------------------------
def make_material(name):
    spec = FINISH[name]
    mat = bpy.data.materials.new(name)
    if getattr(mat, "node_tree", None) is None:
        mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    out.location = (700, 0)
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.location = (400, 0)
    bsdf.inputs["Roughness"].default_value = spec["roughness"]
    bsdf.inputs["Specular IOR Level"].default_value = spec["specular"]
    bsdf.inputs["Metallic"].default_value = 0.0
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    colour = nt.nodes.new("ShaderNodeVertexColor")
    colour.name = colour.label = "Weathering (colour attribute)"
    colour.layer_name = "Weathering"
    colour.location = (-400, 200)
    mult = nt.nodes.new("ShaderNodeVectorMath")
    mult.name = mult.label = "Weathering x AO"
    mult.operation = "MULTIPLY"
    mult.inputs[1].default_value = (1.0, 1.0, 1.0)
    mult.location = (100, 200)
    nt.links.new(colour.outputs["Color"], mult.inputs[0])
    nt.links.new(mult.outputs["Vector"], bsdf.inputs["Base Color"])
    uv_atlas = nt.nodes.new("ShaderNodeUVMap")
    uv_atlas.uv_map = "UVAtlas"
    uv_atlas.location = (-700, -50)
    ao = nt.nodes.new("ShaderNodeTexImage")
    ao.name = ao.label = "T_QuarryBasalt_AO"
    ao.location = (-400, -50)
    nt.links.new(uv_atlas.outputs["UV"], ao.inputs["Vector"])
    uv_detail = nt.nodes.new("ShaderNodeUVMap")
    uv_detail.uv_map = "UVDetail"
    uv_detail.location = (-700, -350)
    nimg = nt.nodes.new("ShaderNodeTexImage")
    nimg.name = nimg.label = f"T_QuarryBasalt_DetailNormal_{spec['normal']}"
    nimg.image = IMG_N[spec["normal"]]
    nimg.location = (-400, -350)
    nt.links.new(uv_detail.outputs["UV"], nimg.inputs["Vector"])
    nmap = nt.nodes.new("ShaderNodeNormalMap")
    nmap.uv_map = "UVDetail"
    nmap.inputs["Strength"].default_value = spec["strength"]
    nmap.location = (100, -350)
    nt.links.new(nimg.outputs["Color"], nmap.inputs["Color"])
    nt.links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])
    mat.diffuse_color = (*spec["colour"], 1.0)
    mat.roughness = spec["roughness"]
    return mat


MATERIALS = [make_material(name) for name in MAT_NAMES]


def assign_materials(obj):
    obj.data.materials.clear()
    for mat in MATERIALS:
        obj.data.materials.append(mat)


# ---------------------------------------------------------------------------------------------
# Column authoring
# ---------------------------------------------------------------------------------------------
def plane_z(z0, gx, gy, centre):
    cx, cy = centre
    return lambda x, y: z0 + gx * (x - cx) + gy * (y - cy)


def chamfer_ring(base, centre, scale, chamfer, zf):
    """2n points: each corner k becomes (towards previous corner, towards next corner)."""
    n = len(base)
    cx, cy = centre
    s = scale if isinstance(scale, (list, tuple)) else [scale] * n
    q = [(cx + s[k] * (x - cx), cy + s[k] * (y - cy)) for k, (x, y) in enumerate(base)]
    pts = []
    for k in range(n):
        for other in (q[k - 1], q[(k + 1) % n]):
            dx, dy = other[0] - q[k][0], other[1] - q[k][1]
            length = math.hypot(dx, dy)
            e = min(chamfer[k], 0.3 * length)
            x, y = q[k][0] + e * dx / length, q[k][1] + e * dy / length
            pts.append((x, y, zf(x, y)))
    return pts


def build_column(col, cut_levels):
    c, base, centre = col["index"], col["base"], col["centre"]
    n = len(base)
    rng = random.Random(4400 + c)
    a, tgx, tgy = col["top"]
    top = plane_z(a, tgx, tgy, centre)
    verts, faces, mats = [], [], []
    rings = []          # (indices, z-list)

    def push(points):
        start = len(verts)
        verts.extend(points)
        return list(range(start, start + len(points)))

    def clamp_up(points, previous):
        if previous is None:
            return points
        prev_pts = [verts[i] for i in previous]
        out = []
        for i, (x, y, z) in enumerate(points):
            pz = prev_pts[i if len(prev_pts) == len(points) else i // 2][2]
            out.append((x, y, max(z, pz + 0.004)))
        return out

    def band(lo, hi, material, special=None):
        m = len(hi)
        if len(lo) == m:
            for i in range(m):
                faces.append((lo[i], lo[(i + 1) % m], hi[(i + 1) % m], hi[i]))
                mats.append(special(i) if special else material)
        else:  # n -> 2n chamfer transition
            for k in range(len(lo)):
                faces.append((lo[k], hi[2 * k + 1], hi[2 * k]))
                mats.append(material)
                faces.append((lo[k], lo[(k + 1) % len(lo)], hi[(2 * k + 2) % m], hi[2 * k + 1]))
                mats.append(material)

    flat = lambda z: (lambda x, y: z)
    # Buried footing and plinth: exact report footprint, vertical to Z 0.
    r0 = push([(x, y, BASE_Z) for x, y in base])
    r1 = push([(x, y, 0.0) for x, y in base])
    faces.append(tuple(reversed(r0)))
    mats.append(WALL)
    band(r0, r1, WALL)
    # Chamfer grows in above the soil line.
    chamfer = [rng.uniform(0.006, 0.016) for _ in range(n)]
    s_blk = rng.uniform(0.984, 0.992)
    r2 = push(clamp_up(chamfer_ring(base, centre, s_blk, chamfer, flat(0.05)), r1))
    band(r1, r2, WALL)
    prev = r2

    # Cross joints (colonnade cooling fractures): tilted planes with a fresh notch.
    joints, z = [], rng.uniform(0.28, 0.55)
    while z < a - 0.30:
        if all(abs(z - level) > 0.08 for level in cut_levels):
            joints.append(z)
        z += rng.uniform(0.42, 0.85)

    def block_wall(prev, z_to_fn, s_blk, chamfer):
        """Wall up to a ring at z_to_fn, with an optional spalled edge part-way up."""
        z_lo = max(verts[i][2] for i in prev)
        probe = z_to_fn(*centre)
        if probe - z_lo > 0.38 and rng.random() < 0.65:
            spalled = rng.sample(range(n), k=1 if rng.random() < 0.6 else 2)
            ch_mid = [chamfer[k] + (rng.uniform(0.022, 0.045) if k in spalled else 0.0) for k in range(n)]
            zm = z_lo + rng.uniform(0.35, 0.65) * (probe - z_lo)
            mid = push(clamp_up(chamfer_ring(base, centre, s_blk, ch_mid, flat(zm)), prev))
            sp = lambda i: FRACTURE if (i % 2 == 0 and i // 2 in spalled) else WALL
            band(prev, mid, WALL, sp)
            prev = mid
            nxt = push(clamp_up(chamfer_ring(base, centre, s_blk, chamfer, z_to_fn), prev))
            band(prev, nxt, WALL, sp)
            return nxt
        nxt = push(clamp_up(chamfer_ring(base, centre, s_blk, chamfer, z_to_fn), prev))
        band(prev, nxt, WALL)
        return nxt

    for zj in joints:
        gx, gy = rng.uniform(-0.045, 0.045), rng.uniform(-0.045, 0.045)
        jp = lambda dz: plane_z(zj + dz, gx, gy, centre)
        prev = block_wall(prev, jp(-0.016), s_blk, chamfer)
        s_up = rng.uniform(0.982, 0.993)
        ch_up = [min(0.03, max(0.004, e * rng.uniform(0.6, 1.6))) for e in chamfer]
        notch = 0.028
        rb = push(clamp_up(chamfer_ring(base, centre, s_blk - notch, [e * 1.3 for e in chamfer], jp(-0.003)), prev))
        band(prev, rb, FRACTURE)
        rc = push(clamp_up(chamfer_ring(base, centre, s_up - notch, [e * 1.3 for e in ch_up], jp(0.003)), rb))
        band(rb, rc, FRACTURE)
        rd = push(clamp_up(chamfer_ring(base, centre, s_up, ch_up, jp(0.016)), rc))
        band(rc, rd, FRACTURE)
        prev, s_blk, chamfer = rd, s_up, ch_up

    # Weathered top: rounded arris with spalled corners, tilted and slightly dished cap.
    bevel = rng.uniform(0.018, 0.04)
    prev = block_wall(prev, plane_z(a - bevel, tgx, tgy, centre), s_blk, chamfer)
    chips = {k: (rng.uniform(0.03, 0.08), rng.uniform(0.02, 0.06)) for k in range(n) if rng.random() < 0.34}
    s_top = [s_blk - 0.035 - chips.get(k, (0.0, 0.0))[0] for k in range(n)]
    top_pts = chamfer_ring(base, centre, s_top, [e * 1.2 for e in chamfer], top)
    top_pts = [(x, y, z - chips.get(i // 2, (0.0, 0.0))[1]) for i, (x, y, z) in enumerate(top_pts)]
    rt = push(clamp_up(top_pts, prev))
    chip_face = lambda i: FRACTURE if ((i // 2) in chips or ((i + 1) % (2 * n)) // 2 in chips and i % 2) else CAP
    band(prev, rt, CAP, chip_face)
    apex = push([(centre[0], centre[1], top(*centre) + rng.uniform(-0.012, 0.018))])[0]
    m = len(rt)
    for i in range(m):
        faces.append((apex, rt[i], rt[(i + 1) % m]))
        mats.append(CAP)
    return verts, faces, mats


def new_mesh_object(name, verts, faces, mats, coll):
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    obj = bpy.data.objects.new(name, me)
    coll.objects.link(obj)
    assign_materials(obj)
    me.polygons.foreach_set("material_index", mats)
    if me.validate(verbose=True, clean_customdata=False):
        log("WARNING: mesh validation corrected", name)
    me.update()
    return obj


# ---------------------------------------------------------------------------------------------
# Extraction cutters (editable Boolean operands)
# ---------------------------------------------------------------------------------------------
def cutter_object(name, bm, slot_materials):
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    obj = bpy.data.objects.new(name, me)
    COL_CUTTERS.objects.link(obj)
    for mat in slot_materials:
        obj.data.materials.append(mat)
    obj.display_type = "WIRE"
    obj.hide_render = True
    return obj


def box_cutter(name, matrix):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0, matrix=matrix)
    return cutter_object(name, bm, [MATERIALS[SAWN]])


bench_pts = [p for c in BENCH_COLUMNS for p in COLUMNS[c]["base"]]
bx0, bx1 = min(p[0] for p in bench_pts) - 0.05, max(p[0] for p in bench_pts) + 0.05
by0, by1 = min(p[1] for p in bench_pts) - 0.05, max(p[1] for p in bench_pts) + 0.05
CUT_BENCH = box_cutter("QB_Cut_CoreBench", Matrix.Translation(((bx0 + bx1) / 2, (by0 + by1) / 2, (BENCH_Z + 3.2) / 2))
                       @ Matrix.Diagonal((bx1 - bx0, by1 - by0, 3.2 - BENCH_Z, 1.0)))

bm = bmesh.new()
bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=48, radius1=BORE_DIAMETER / 2,
                      radius2=BORE_DIAMETER / 2, depth=1.30 - BORE_BOTTOM_Z,
                      matrix=Matrix.Translation((*CORE_CENTRE, (1.30 + BORE_BOTTOM_Z) / 2)))
for face in bm.faces:   # drilled wall + top = slot 0 (sawn); hole floor = slot 1 (broken core stub)
    face.material_index = 1 if face.normal.z < -0.9 else 0
CUT_BORE = cutter_object("QB_Cut_CoreBore", bm, [MATERIALS[SAWN], MATERIALS[FRACTURE]])

tangent = Vector((-FACE_NORMAL.y, FACE_NORMAL.x, 0.0))      # FACE_NORMAL x tangent = +Z
frame = Matrix((
    (FACE_NORMAL.x, tangent.x, 0.0, 0.0),
    (FACE_NORMAL.y, tangent.y, 0.0, 0.0),
    (0.0, 0.0, 1.0, 0.0),
    (0.0, 0.0, 0.0, 1.0)))
CUT_WEST = box_cutter("QB_Cut_WestWorkingFace",
                      frame @ Matrix.Translation((FACE_OFFSET + 1.6, 0.0, (FACE_FLOOR_Z + 3.6) / 2))
                      @ Matrix.Diagonal((3.2, 8.0, 3.6 - FACE_FLOOR_Z, 1.0)))


def add_boolean(obj, name, cutter):
    mod = obj.modifiers.new(name, "BOOLEAN")
    mod.operation = "DIFFERENCE"
    mod.operand_type = "OBJECT"
    mod.object = cutter
    mod.solver = "EXACT"
    mod.material_mode = "TRANSFER"
    mod.use_self = False
    mod.use_hole_tolerant = False
    return mod


# ---------------------------------------------------------------------------------------------
# Build the editable source
# ---------------------------------------------------------------------------------------------
column_objects = []
for col in COLUMNS:
    c = col["index"]
    levels = []
    if c in BENCH_COLUMNS:
        levels.append(BENCH_Z)
    if c in WEST_COLUMNS:
        levels.append(FACE_FLOOR_Z)
    v, f, m = build_column(col, levels)
    obj = new_mesh_object(f"QB_Column_{c:02d}", v, f, m, COL_COLUMNS)
    obj["qb_column"] = c
    obj["qb_natural_top_m"] = round(col["top"][0], 4)
    if c in BENCH_COLUMNS:
        add_boolean(obj, "SawnCoreBench", CUT_BENCH)
        add_boolean(obj, "CoreBore", CUT_BORE)
    if c in WEST_COLUMNS:
        add_boolean(obj, "WestWorkingFace", CUT_WEST)
    column_objects.append(obj)

talus_obj = new_mesh_object("QB_Talus", TALUS_V, TALUS_F, [TALUS] * len(TALUS_F), COL_SOURCE)

ref_me = bpy.data.meshes.new("QB_ReferenceExposure")
ref_me.from_pydata(REF_V, [], REF_F)
ref_obj = bpy.data.objects.new("QB_ReferenceExposure", ref_me)
COL_REFERENCE.objects.link(ref_obj)
ref_obj.display_type = "WIRE"
ref_obj.hide_render = True
ref_obj.hide_set(True)

# ---------------------------------------------------------------------------------------------
# Applied export mesh
# ---------------------------------------------------------------------------------------------
bpy.context.view_layer.update()
depsgraph = bpy.context.evaluated_depsgraph_get()
V, F, M, PART = [], [], [], []
parts = column_objects + [talus_obj]
for part_id, obj in enumerate(parts):
    me = bpy.data.meshes.new_from_object(obj.evaluated_get(depsgraph))
    me.transform(obj.matrix_world)
    remap = [MAT_NAMES.index(mat.name) for mat in me.materials]
    base_index = len(V)
    V.extend(tuple(v.co) for v in me.vertices)
    for poly in me.polygons:
        F.append([base_index + i for i in poly.vertices])
        M.append(remap[poly.material_index])
        PART.append(part_id)
    bpy.data.meshes.remove(me)

export_me = bpy.data.meshes.new("QuarryBasalt")
export_me.from_pydata(V, [], F)
for mat in MATERIALS:
    export_me.materials.append(mat)
export_me.polygons.foreach_set("material_index", M)
part_attr = export_me.attributes.new("qb_part", "INT", "FACE")
part_attr.data.foreach_set("value", PART)
bm = bmesh.new()
bm.from_mesh(export_me)
bmesh.ops.triangulate(bm, faces=bm.faces[:], quad_method="BEAUTY", ngon_method="BEAUTY")
degenerate = [f for f in bm.faces if f.calc_area() < 1e-12]
if degenerate:
    log("removing degenerate triangles", len(degenerate))
    bmesh.ops.delete(bm, geom=degenerate, context="FACES_ONLY")
loose = [v for v in bm.verts if not v.link_faces]
if loose:
    bmesh.ops.delete(bm, geom=loose, context="VERTS")
bm.to_mesh(export_me)
bm.free()
export_me.update()
EXPORT = bpy.data.objects.new("QuarryBasalt", export_me)
COL_EXPORT.objects.link(EXPORT)

# Normals: faceted joints, softened only across shallow facets.
try:
    export_me.shade_smooth()
    export_me.set_sharpness_by_angle(angle=math.radians(32.0), keep_sharp_edges=False)
except AttributeError:
    export_me.polygons.foreach_set("use_smooth", [True] * len(export_me.polygons))
    bm = bmesh.new()
    bm.from_mesh(export_me)
    sharp = [(not e.is_manifold) or e.calc_face_angle(0.0) > math.radians(32.0) for e in bm.edges]
    bm.free()
    attr = export_me.attributes.get("sharp_edge") or export_me.attributes.new("sharp_edge", "BOOLEAN", "EDGE")
    attr.data.foreach_set("value", sharp)

# Gap / footprint check: every vertex of a column stays inside its own (convex) base footprint.
part_values = [0] * len(export_me.polygons)
export_me.attributes["qb_part"].data.foreach_get("value", part_values)
vert_part = {}
for poly, pid in zip(export_me.polygons, part_values):
    for vi in poly.vertices:
        vert_part[vi] = pid
for vi, pid in vert_part.items():
    if pid >= len(COLUMNS):
        continue
    x, y, _ = export_me.vertices[vi].co
    base = COLUMNS[pid]["base"]
    for k in range(len(base)):
        (x0, y0), (x1, y1) = base[k - 1], base[k]
        cross = (x1 - x0) * (y - y0) - (y1 - y0) * (x - x0)
        assert cross >= -1e-6, f"column {pid} vertex leaves its footprint (would close a joint)"

# ---------------------------------------------------------------------------------------------
# UVs: UVDetail (metric box projection for the tiling maps), UVAtlas (unique, baked AO)
# ---------------------------------------------------------------------------------------------
uv_detail = export_me.uv_layers.new(name="UVDetail")
uv_atlas = export_me.uv_layers.new(name="UVAtlas")
coords = []
inv = 1.0 / DETAIL_TILE_M
for poly in export_me.polygons:
    nx, ny, nz = (abs(c) for c in poly.normal)
    for li in poly.loop_indices:
        x, y, z = export_me.vertices[export_me.loops[li].vertex_index].co
        if nz >= nx and nz >= ny:
            coords.append((x * inv, y * inv))
        elif nx >= ny:
            coords.append((y * inv, z * inv))
        else:
            coords.append((x * inv, z * inv))
uv_detail.data.foreach_set("uv", [c for uv in coords for c in uv])

for o in bpy.context.view_layer.objects:
    o.select_set(False)
bpy.context.view_layer.objects.active = EXPORT
EXPORT.select_set(True)
export_me.uv_layers.active = uv_atlas
bpy.ops.object.mode_set(mode="EDIT")
bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=0.004, area_weight=0.0,
                         correct_aspect=True, scale_to_bounds=False)
bpy.ops.object.mode_set(mode="OBJECT")
export_me = EXPORT.data            # edit-mode round trip reallocates layer data: re-fetch by name
export_me.uv_layers["UVDetail"].active_render = True
export_me.uv_layers.active_index = export_me.uv_layers.find("UVDetail")
assert export_me.uv_layers.active is not None and len(export_me.uv_layers) == 2

# ---------------------------------------------------------------------------------------------
# Weathering colour attribute (albedo) - follows exposure, soil contact and extraction
# ---------------------------------------------------------------------------------------------
col_rng = random.Random(77)
part_tint = [(col_rng.uniform(0.86, 1.14), col_rng.uniform(-0.06, 0.06)) for _ in parts]
SOIL = Vector((0.115, 0.094, 0.071))
DUST = Vector((0.205, 0.168, 0.122))
OXIDE = Vector((0.098, 0.074, 0.055))
BENCH_SLURRY = Vector((0.215, 0.209, 0.198))


def albedo(material, pid, co, normal):
    broad = noise.noise(co * 2.7)
    fine = noise.noise(co * 19.0)
    bright, warm = part_tint[pid]
    if material == SAWN:
        c = Vector(FINISH["Basalt_Sawn"]["colour"]) * (1.0 + 0.05 * fine + 0.03 * broad)
        if normal.z > 0.95 and abs(co.z - BENCH_Z) < 0.01:
            r = math.hypot(co.x - CORE_CENTRE[0], co.y - CORE_CENTRE[1])
            c = c.lerp(BENCH_SLURRY, max(0.0, 1.0 - (r - 0.094) / 0.12) * 0.8)   # drill slurry ring
        return c
    if material == FRACTURE:
        return Vector(FINISH["Basalt_Fracture"]["colour"]) * (1.0 + 0.08 * fine)
    key = {WALL: "Basalt_Weathered", CAP: "Basalt_Cap", TALUS: "Basalt_Talus"}[material]
    c = Vector(FINISH[key]["colour"]) * bright * (1.0 + 0.14 * broad + 0.05 * fine)
    c = Vector((c.x * (1 + warm), c.y, c.z * (1 - warm)))
    if material == WALL:   # iron staining streaks down from the exposed tops
        c = c.lerp(OXIDE, max(0.0, min(1.0, 0.25 + 0.35 * noise.noise(Vector((co.x * 6, co.y * 6, co.z * 0.8))))) * 0.5)
    soil = max(0.0, 1.0 - (co.z - BASE_Z) / 0.32)
    c = c.lerp(SOIL, 0.5 * soil * soil)
    if normal.z > 0.5:
        c = c.lerp(DUST, 0.45 * (normal.z - 0.5) / 0.5 * (0.6 + 0.4 * broad))
    return c


weather = export_me.color_attributes.new(name="Weathering", type="BYTE_COLOR", domain="CORNER")
colour_values = []
for poly, pid in zip(export_me.polygons, part_values):
    for li in poly.loop_indices:
        co = export_me.vertices[export_me.loops[li].vertex_index].co
        c = albedo(poly.material_index, pid, co, poly.normal)
        colour_values.extend((min(1.0, c.x), min(1.0, c.y), min(1.0, c.z), 1.0))
weather.data.foreach_set("color", colour_values)
export_me.color_attributes.active_color = weather
export_me.color_attributes.render_color_index = 0

# ---------------------------------------------------------------------------------------------
# Sockets (exported as Unreal SOCKET_ empties parented to the mesh)
# ---------------------------------------------------------------------------------------------
def sawn_face_centroid(predicate):
    total, acc = 0.0, Vector()
    for poly in export_me.polygons:
        if poly.material_index == SAWN and predicate(poly):
            total += poly.area
            acc += poly.center * poly.area
    return acc / total, total


west_centre, west_area = sawn_face_centroid(lambda p: p.normal.dot(FACE_NORMAL) > 0.99)
bench_centre, bench_area = sawn_face_centroid(lambda p: p.normal.z > 0.99 and abs(p.center.z - BENCH_Z) < 1e-3)
floor_centre, floor_area = sawn_face_centroid(lambda p: p.normal.z > 0.99 and abs(p.center.z - FACE_FLOOR_Z) < 1e-3)


def socket(name, location, x_axis):
    empty = bpy.data.objects.new(name, None)
    empty.empty_display_type = "ARROWS"
    empty.empty_display_size = 0.25
    COL_EXPORT.objects.link(empty)
    x = Vector(x_axis).normalized()
    z = Vector((0, 0, 1)) if abs(x.z) < 0.9 else Vector((1, 0, 0))
    y = z.cross(x).normalized()
    z = x.cross(y)
    empty.matrix_world = Matrix((
        (x.x, y.x, z.x, location[0]), (x.y, y.y, z.y, location[1]),
        (x.z, y.z, z.z, location[2]), (0, 0, 0, 1)))
    empty.parent = EXPORT
    empty.matrix_parent_inverse = Matrix.Identity(4)
    return empty


SOCKETS = {
    "SOCKET_CoreSite": ((CORE_CENTRE[0], CORE_CENTRE[1], BENCH_Z), (0.0, 0.0, 1.0)),
    "SOCKET_SampleFace_West": (tuple(west_centre), tuple(FACE_NORMAL)),
}
for name, (loc, axis) in SOCKETS.items():
    socket(name, loc, axis)

# ---------------------------------------------------------------------------------------------
# AO bake on UVAtlas (ground plane included so the soil line occludes)
# ---------------------------------------------------------------------------------------------
ground_me = bpy.data.meshes.new("QB_Preview_Ground")
bm = bmesh.new()
bmesh.ops.create_grid(bm, x_segments=1, y_segments=1, size=60.0)
bmesh.ops.translate(bm, verts=bm.verts, vec=(0, 0, -0.036))
bm.to_mesh(ground_me)
bm.free()
ground = bpy.data.objects.new("QB_Preview_Ground", ground_me)
COL_PREVIEW.objects.link(ground)
def ensure_node(tree, node_type, kind, output_type, output_socket, input_socket):
    node = next((n for n in tree.nodes if n.type == kind), None)
    if node is None:
        node = tree.nodes.new(node_type)
        out = next((n for n in tree.nodes if n.type == output_type), None) or tree.nodes.new(
            {"OUTPUT_MATERIAL": "ShaderNodeOutputMaterial", "OUTPUT_WORLD": "ShaderNodeOutputWorld"}[output_type])
        tree.links.new(node.outputs[output_socket], out.inputs[input_socket])
    return node


ground_mat = bpy.data.materials.new("Preview_Substrate")
if getattr(ground_mat, "node_tree", None) is None:
    ground_mat.use_nodes = True
gb = ensure_node(ground_mat.node_tree, "ShaderNodeBsdfPrincipled", "BSDF_PRINCIPLED", "OUTPUT_MATERIAL", "BSDF", "Surface")
gb.inputs["Base Color"].default_value = (0.36, 0.29, 0.19, 1.0)
gb.inputs["Roughness"].default_value = 0.95
ground_me.materials.append(ground_mat)

world = bpy.data.worlds.new("QB_Preview_Sky")
scene.world = world
if getattr(world, "node_tree", None) is None:
    world.use_nodes = True
background = ensure_node(world.node_tree, "ShaderNodeBackground", "BACKGROUND", "OUTPUT_WORLD", "Background", "Surface")
background.inputs["Color"].default_value = (0.55, 0.62, 0.73, 1.0)
background.inputs["Strength"].default_value = 0.6
world.light_settings.distance = 0.5

scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
for o in parts + [CUT_BENCH, CUT_BORE, CUT_WEST, ref_obj]:
    o.hide_render = True

AO_SIZE = 2048
if options.no_bake and OUT_AO.exists():
    ao_image = bpy.data.images.load(str(OUT_AO), check_existing=False)
else:
    bake_image = bpy.data.images.new("QuarryBasalt_AO_bake", AO_SIZE, AO_SIZE, alpha=False, float_buffer=False)
    bake_image.colorspace_settings.name = "Non-Color"
    for mat in MATERIALS:
        node = mat.node_tree.nodes["T_QuarryBasalt_AO"]
        node.image = bake_image
        mat.node_tree.nodes.active = node
    scene.cycles.samples = 48
    scene.render.bake.margin = 8
    for o in bpy.context.view_layer.objects:
        o.select_set(False)
    bpy.context.view_layer.objects.active = EXPORT
    EXPORT.select_set(True)
    log("baking AO", AO_SIZE)
    bpy.ops.object.bake(type="AO", uv_layer="UVAtlas", margin=8, use_clear=True)
    bake_image.filepath_raw = str(OUT_AO)
    bake_image.file_format = "PNG"
    bake_image.save()
    bpy.data.images.remove(bake_image)
    ao_image = bpy.data.images.load(str(OUT_AO), check_existing=False)
ao_image.colorspace_settings.name = "Non-Color"
for mat in MATERIALS:
    nt = mat.node_tree
    node = nt.nodes["T_QuarryBasalt_AO"]
    node.image = ao_image
    nt.links.new(node.outputs["Color"], nt.nodes["Weathering x AO"].inputs[1])

# ---------------------------------------------------------------------------------------------
# Exports
# ---------------------------------------------------------------------------------------------
tri_count = len(export_me.polygons)
assert all(len(p.vertices) == 3 for p in export_me.polygons)
with OUT_OBJ.open("w", encoding="utf-8", newline="\n") as fh:
    fh.write("# QuarryBasalt.obj - Quarry 04 survey surface, generated by BuildModels.py\n")
    fh.write("# Blender metres, +Z up, triangles. Unreal loader reflects Y: cm = (100x, -100y, 100z).\n")
    fh.write(f"# {len(export_me.vertices)} vertices, {tri_count} triangles; same triangles as QuarryBasalt.fbx\n")
    for v in export_me.vertices:
        fh.write(f"v {v.co.x:.6f} {v.co.y:.6f} {v.co.z:.6f}\n")
    for poly in export_me.polygons:
        a, b, c = poly.vertices
        fh.write(f"f {a + 1} {b + 1} {c + 1}\n")
obj_bytes = OUT_OBJ.stat().st_size
assert len(export_me.vertices) <= 16384 and tri_count <= 32768 and obj_bytes <= 4 * 1024 * 1024

for o in bpy.context.view_layer.objects:
    o.select_set(False)
EXPORT.select_set(True)
for child in EXPORT.children:
    child.select_set(True)
bpy.context.view_layer.objects.active = EXPORT
bpy.ops.export_scene.fbx(
    filepath=str(OUT_FBX), check_existing=False, use_selection=True, object_types={"MESH", "EMPTY"},
    axis_forward="-Y", axis_up="Z", global_scale=1.0, apply_unit_scale=True,
    apply_scale_options="FBX_SCALE_NONE", bake_space_transform=False,
    use_mesh_modifiers=True, mesh_smooth_type="FACE", use_triangles=True, use_tspace=True,
    colors_type="SRGB", use_custom_props=False, add_leaf_bones=False, bake_anim=False,
    path_mode="RELATIVE", embed_textures=False)

# ---------------------------------------------------------------------------------------------
# Section readback with the supplied checker
# ---------------------------------------------------------------------------------------------
saved_argv = sys.argv
sys.argv = [str(CHECKER), "--report", str(REPORT), "--obj", str(OUT_OBJ), "--output", str(OUT_READBACK)]
try:
    runpy.run_path(str(CHECKER), run_name="__main__")
finally:
    sys.argv = saved_argv
readback = json.loads(OUT_READBACK.read_text(encoding="utf-8"))

# ---------------------------------------------------------------------------------------------
# Build report
# ---------------------------------------------------------------------------------------------
xs = [v.co.x for v in export_me.vertices]
ys = [v.co.y for v in export_me.vertices]
zs = [v.co.z for v in export_me.vertices]
counts = [0] * len(MAT_NAMES)
for poly in export_me.polygons:
    counts[poly.material_index] += 1
to_ue = lambda p: [round(100 * p[0], 2), round(-100 * p[1], 2), round(100 * p[2], 2)]
west_dir = (west_centre - LAMP).normalized()
report = dict(
    export=dict(object="QuarryBasalt", vertices=len(export_me.vertices), triangles=tri_count, obj_bytes=obj_bytes,
                origin_m=[0.0, 0.0, 0.0], location=list(EXPORT.location), rotation=list(EXPORT.rotation_euler),
                scale=list(EXPORT.scale),
                bounds_min_m=[round(min(xs), 4), round(min(ys), 4), round(min(zs), 4)],
                bounds_max_m=[round(max(xs), 4), round(max(ys), 4), round(max(zs), 4)],
                extent_m=[round(max(xs) - min(xs), 4), round(max(ys) - min(ys), 4), round(max(zs) - min(zs), 4)],
                uv_layers=[uv.name for uv in export_me.uv_layers], colour_attribute="Weathering"),
    materials={name: dict(slot=i, triangles=counts[i], **{k: v for k, v in FINISH[name].items()})
               for i, name in enumerate(MAT_NAMES)},
    bench_columns=list(BENCH_COLUMNS), west_face_columns=list(WEST_COLUMNS), stump_columns=list(STUMP_COLUMNS),
    natural_top_m={c["index"]: round(c["top"][0], 3) for c in COLUMNS},
    sockets={name: dict(blender_m=[round(v, 4) for v in loc], unreal_cm=to_ue(loc),
                        x_axis_blender=[round(v, 4) for v in axis],
                        x_axis_unreal=[round(axis[0], 4), round(-axis[1], 4), round(axis[2], 4)])
             for name, (loc, axis) in SOCKETS.items()},
    west_face=dict(normal_blender=[round(v, 4) for v in FACE_NORMAL], plane_offset_m=FACE_OFFSET,
                   floor_z_m=FACE_FLOOR_Z, sawn_area_m2=round(west_area, 3),
                   floor_area_m2=round(floor_area, 3), floor_centre_m=[round(v, 3) for v in floor_centre],
                   lamp_distance_m=round((west_centre - LAMP).length, 3),
                   angle_from_beam_axis_deg=round(math.degrees(west_dir.angle(BEAM)), 2),
                   incidence_deg=round(math.degrees((-west_dir).angle(FACE_NORMAL)), 2)),
    core_bench=dict(z_m=BENCH_Z, sawn_area_m2=round(bench_area, 3), bore_diameter_m=BORE_DIAMETER,
                    core_diameter_m=CORE_DIAMETER, bore_bottom_z_m=BORE_BOTTOM_Z,
                    centre_unreal_cm=to_ue((*CORE_CENTRE, BENCH_Z))),
    lamp=dict(blender_m=[round(v, 3) for v in LAMP], unreal_cm=to_ue(LAMP), target_unreal_cm=to_ue(LAMP_TARGET)),
    section_readback=readback,
)
OUT_REPORT.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
log(json.dumps(report, indent=2))

# ---------------------------------------------------------------------------------------------
# Previews at the intended viewing distances (not deliverables; for inspection)
# ---------------------------------------------------------------------------------------------
def look_camera(name, location, target, lens_fov_deg=90.0):
    cam_data = bpy.data.cameras.new(name)
    cam_data.sensor_fit = "HORIZONTAL"
    cam_data.angle = math.radians(lens_fov_deg)
    cam_data.clip_start = 0.05
    cam = bpy.data.objects.new(name, cam_data)
    COL_PREVIEW.objects.link(cam)
    cam.location = location
    cam.rotation_euler = (Vector(target) - Vector(location)).to_track_quat("-Z", "Y").to_euler()
    return cam


sun_data = bpy.data.lights.new("QB_Preview_Sun", "SUN")
sun_data.energy = 3.5
sun_data.angle = math.radians(1.0)
sun = bpy.data.objects.new("QB_Preview_Sun", sun_data)
COL_PREVIEW.objects.link(sun)
sun.rotation_euler = (math.radians(52), 0.0, math.radians(-35))

lamp_data = bpy.data.lights.new("QB_SamplingLamp_Preview", "SPOT")
lamp_data.energy = 60.0          # exaggerated for the dusk preview; game value is 44 lm in Unreal
lamp_data.spot_size = math.radians(98.0)
lamp_data.spot_blend = 1.0 - 28.0 / 49.0
lamp_data.shadow_soft_size = 0.03
lamp_data.color = (1.0, 0.97, 0.94)
lamp = bpy.data.objects.new("QB_SamplingLamp_Preview", lamp_data)
COL_PREVIEW.objects.link(lamp)
lamp.location = LAMP + BEAM * 0.10
lamp.rotation_euler = BEAM.to_track_quat("-Z", "Y").to_euler()

cameras = [
    ("QB_Cam_Approach_9m", Vector((0.0, 0.0, 0.0)) + 9.0 * FACE_NORMAL + Vector((0, 0, 1.75)), (0.0, 0.0, 1.0), True),
    ("QB_Cam_South_5m", Vector((0.55, -4.9, 1.75)), (CORE_CENTRE[0], CORE_CENTRE[1], BENCH_Z - 0.1), True),
    ("QB_Cam_CoreBench_Edge", Vector((0.55, -2.15, 1.75)), (CORE_CENTRE[0], CORE_CENTRE[1], BENCH_Z), True),
    ("QB_Cam_WestFace_Lamp", Vector(west_centre) + 2.4 * FACE_NORMAL + Vector((0.5, 0.6, 0.0)) +
     Vector((0, 0, 1.75 - west_centre.z)), tuple(west_centre), False),
]
cam_objects = {name: look_camera(name, loc, tgt) for name, loc, tgt, _ in cameras}
scene.camera = cam_objects["QB_Cam_Approach_9m"]
scene.render.resolution_x, scene.render.resolution_y = 960, 540
scene.render.resolution_percentage = 100
scene.render.film_transparent = False
try:
    scene.view_settings.view_transform = "AgX"
except TypeError:
    pass

if not options.no_preview:
    PREVIEW_DIR.mkdir(exist_ok=True)
    scene.cycles.samples = 32
    scene.cycles.use_denoising = True
    for name, _, _, daylight in cameras:
        sun.hide_render = not daylight
        lamp.hide_render = daylight
        background.inputs["Strength"].default_value = 0.6 if daylight else 0.025
        scene.camera = cam_objects[name]
        scene.render.filepath = str(PREVIEW_DIR / f"{name[7:]}.png")
        bpy.ops.render.render(write_still=True)
        log("rendered", scene.render.filepath)
    sun.hide_render = False
    lamp.hide_render = False
    background.inputs["Strength"].default_value = 0.6
    scene.camera = cam_objects["QB_Cam_Approach_9m"]

# Saved state: the editable source is shown in the viewport (render-hidden so it never doubles the
# export); the applied export mesh renders but is hidden in the viewport until it is regenerated.
for o in parts:
    o.hide_render = True
EXPORT.hide_set(True)
for child in EXPORT.children:
    child.hide_set(True)
bpy.ops.wm.save_as_mainfile(filepath=str(OUT_BLEND), check_existing=False, relative_remap=True, compress=True)
log("saved", OUT_BLEND.name, OUT_FBX.name, OUT_OBJ.name)
