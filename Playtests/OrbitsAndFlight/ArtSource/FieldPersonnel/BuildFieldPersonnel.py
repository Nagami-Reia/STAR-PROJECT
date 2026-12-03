"""BuildFieldPersonnel.py - posed civilian field staff from the Epic MetaHuman Creator template.

Blender background generator. Inputs (exported by Tools/FieldPersonnelExportMetaHuman.py, not tracked):
  Build/FieldPersonnel/MetaHuman/SKM_Face.fbx, SKM_Body.fbx and Textures/*.png
Outputs next to this script, one folder per role:
  <Role>/<Role>.fbx            single static mesh, feet at origin, facing Unreal -X, centimetres
  <Role>/T_Staff<Key>Skin.png  skin albedo atlas (left half MetaHuman face UV, right half body UV)
  <Role>/T_Staff<Key>SkinDetail.png  R cavity/occlusion, G roughness offset, B lip gloss
  <Role>/T_Staff<Key>Eye.png   eyeball albedo
  <Role>/<Role>_review.png     neutral studio render
  Finishes/T_StaffSkinMicroNormal.png, T_StaffLashCoverage.png (MetaHuman detail maps re-saved)
  Staff.json                   palette + dimensions consumed by Tools/ImportFieldPersonnel.py

Run:
  blender -b --factory-startup -noaudio -P ArtSource/FieldPersonnel/BuildFieldPersonnel.py -- [--role SurveyDeskClerk] [--no-render]

Conventions: work in metres in the FBX import frame (character faces Blender -Y, character left = +X),
rotate to face Blender -X (= Unreal -X) only at export. Nothing here is copied from another game.
"""
import bpy, bmesh, json, math, os, sys, time
import numpy as np
from mathutils import Vector, Matrix, noise
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
MH = os.path.join(ROOT, "Build", "FieldPersonnel", "MetaHuman")
ARGV = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
NO_RENDER = "--no-render" in ARGV
FAST = "--fast" in ARGV
ONLY = ARGV[ARGV.index("--role") + 1] if "--role" in ARGV else None
T0 = time.time()

F = Vector((0, -1, 0))   # character forward in import frame
U = Vector((0, 0, 1))


def log(*a):
    print("[Staff %6.1fs]" % (time.time() - T0), *a, flush=True)


def srgb_to_lin(c):
    c = np.asarray(c, dtype=np.float64)
    return np.where(c <= .04045, c / 12.92, ((c + .055) / 1.055) ** 2.4)


def lin_to_srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= .0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - .055)


# Measured in Unreal by Tools/FieldPersonnelExportMetaHuman.py (existing SurveyDeskClerk) when available.
def existing_height_m(default=1.74):
    try:
        rep = json.load(open(os.path.join(MH, "export_report.json"), encoding="utf-8"))
        box = rep["existing"]["/Game/Survey/SettlementArt/SurveyDeskClerk"]
        return (box["center_cm"][2] + box["half_extent_cm"][2]) / 100.0
    except Exception:
        return default


STAFF = {
    "SurveyDeskClerk": dict(
        key="Clerk", headwear="cap", seed=11,
        complexion_srgb=(0.80, 0.615, 0.515), cheek=(0.86, 0.50, 0.44), lip_srgb=(0.70, 0.41, 0.38),
        brow_srgb=(0.17, 0.11, 0.075), hair_srgb=(0.14, 0.095, 0.07), freckles=0.55, iris_srgb=(0.42, 0.27, 0.15),
        subsurface=(0.70, 0.20, 0.12), skin_roughness=.52, dust=.30,
        palette=dict(twill=(0.50, 0.445, 0.37), rubber=(0.105, 0.098, 0.092), cap=(0.12, 0.112, 0.106),
                     hair=(0.030, 0.019, 0.013), boot=(0.075, 0.062, 0.05), metal=(0.55, 0.53, 0.50),
                     web=(0.16, 0.14, 0.12)),
        pose="counter", face=dict(jaw=0.97, nose=1.0, brow=1.0),
        # Beside FieldDesk's built-in chair, hands on the 1.17 m desk top; clerk origin sits 10 cm above the floor.
        offset_ue=(-0.05, -0.55, -0.10), hands_ue=(-0.45, 1.19)),
    "OrbitalArchivist": dict(
        key="Archivist", headwear="hair", seed=23,
        complexion_srgb=(0.56, 0.385, 0.29), cheek=(0.58, 0.33, 0.27), lip_srgb=(0.42, 0.24, 0.21),
        brow_srgb=(0.06, 0.045, 0.035), hair_srgb=(0.045, 0.034, 0.028), freckles=0.0, iris_srgb=(0.20, 0.12, 0.07),
        subsurface=(0.55, 0.16, 0.09), skin_roughness=.50, dust=.05,
        palette=dict(twill=(0.62, 0.58, 0.50), rubber=(0.20, 0.19, 0.18), cap=(0.12, 0.11, 0.10),
                     hair=(0.018, 0.013, 0.010), boot=(0.05, 0.045, 0.042), metal=(0.62, 0.45, 0.20),
                     web=(0.36, 0.035, 0.03)),
        pose="ledger", face=dict(jaw=1.05, nose=1.06, brow=1.04), offset_ue=(0., 0., 0.)),
}


# --------------------------------------------------------------------------- scene helpers
def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def import_fbx(name):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=os.path.join(MH, name + ".fbx"), use_anim=False)
    new = [o for o in bpy.data.objects if o not in before]
    arm = next(o for o in new if o.type == "ARMATURE")
    mesh = next(o for o in new if o.type == "MESH")
    # Drop the centimetre empty and bake the 0.01 scale into armature and mesh.
    for o in (arm, mesh):
        mw = o.matrix_world.copy()
        o.parent = None
        o.matrix_world = mw
    for o in new:
        if o.type == "EMPTY":
            bpy.data.objects.remove(o)
    bpy.ops.object.select_all(action="DESELECT")
    for o in (arm, mesh):
        o.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    mesh.modifiers.clear()
    mod = mesh.modifiers.new("Armature", "ARMATURE")
    mod.object = arm
    return arm, mesh


def bone_head(arm, name):
    pb = arm.pose.bones[name]
    return arm.matrix_world @ pb.head


def world_rest(arm, name):
    return arm.matrix_world @ arm.data.bones[name].head_local


def apply_delta(arm, name, D):
    pb = arm.pose.bones[name]
    pb.matrix = D @ pb.matrix
    bpy.context.view_layer.update()


def rot_about(pivot, axis, angle):
    return Matrix.Translation(pivot) @ Matrix.Rotation(angle, 4, axis.normalized()) @ Matrix.Translation(-pivot)


def aim_delta(arm, name, child, target_dir):
    """World delta that swings bone `name` so its head->child direction points along target_dir."""
    h = bone_head(arm, name)
    cur = (bone_head(arm, child) - h).normalized()
    q = cur.rotation_difference(target_dir.normalized())
    return Matrix.Translation(h) @ q.to_matrix().to_4x4() @ Matrix.Translation(-h)


def twist_delta(arm, name, child, angle):
    h = bone_head(arm, name)
    axis = bone_head(arm, child) - h
    return rot_about(h, axis, angle)


def realize(obj):
    """Bake modifiers into the mesh data, keeping custom attributes."""
    dg = bpy.context.evaluated_depsgraph_get()
    ev = obj.evaluated_get(dg)
    me = bpy.data.meshes.new_from_object(ev, preserve_all_data_layers=True, depsgraph=dg)
    old = obj.data
    obj.modifiers.clear()
    obj.data = me
    bpy.data.meshes.remove(old)


def duplicate(obj, name):
    o = obj.copy()
    o.data = obj.data.copy()
    o.name = name
    bpy.context.scene.collection.objects.link(o)
    return o


def keep_faces(obj, keep):
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bm.faces.ensure_lookup_table()
    dead = [f for f in bm.faces if not keep(f)]
    bmesh.ops.delete(bm, geom=dead, context="FACES")
    loose = [v for v in bm.verts if not v.link_faces]
    bmesh.ops.delete(bm, geom=loose, context="VERTS")
    bm.to_mesh(obj.data)
    bm.free()


def set_material(obj, slot):
    mat = bpy.data.materials.get(slot) or bpy.data.materials.new(slot)
    obj.data.materials.clear()
    obj.data.materials.append(mat)
    for p in obj.data.polygons:
        p.material_index = 0


def material_index(obj, slot):
    mat = bpy.data.materials.get(slot) or bpy.data.materials.new(slot)
    for i, m in enumerate(obj.data.materials):
        if m == mat:
            return i
    obj.data.materials.append(mat)
    return len(obj.data.materials) - 1


def smooth_verts(bm, verts, iterations, factor=.5, pin_boundary=True):
    vs = [v for v in verts if not (pin_boundary and v.is_boundary)]
    for _ in range(iterations):
        new = {}
        for v in vs:
            if not v.link_edges:
                continue
            avg = sum((e.other_vert(v).co for e in v.link_edges), Vector()) / len(v.link_edges)
            new[v] = v.co.lerp(avg, factor)
        for v, co in new.items():
            v.co = co


def offset_along_normals(obj, amount_fn):
    me = obj.data
    me.update()
    cos = [v.co.copy() for v in me.vertices]
    nos = [v.normal.copy() for v in me.vertices]
    new = [cos[i] + nos[i] * amount_fn(i, cos[i], nos[i]) for i in range(len(cos))]
    for v in me.vertices:
        v.co = new[v.index]
    me.update()


def solidify(obj, thickness, offset=-1.0):
    m = obj.modifiers.new("Solidify", "SOLIDIFY")
    m.thickness = thickness
    m.offset = offset
    m.use_even_offset = False
    m.nonmanifold_thickness_mode = 'FIXED'
    m.use_rim = True
    m.use_quality_normals = True
    realize(obj)


# --------------------------------------------------------------------------- face UV regions
def load_image(path):
    from PIL import Image  # Blender ships numpy; Pillow is read from the user's Python if present
    return Image.open(path)


def read_png(path):
    """Load a PNG through Blender's image API into a float array (top row first)."""
    img = bpy.data.images.load(path, check_existing=False)
    w, h = img.size
    a = np.array(img.pixels[:], dtype=np.float32).reshape(h, w, img.channels)[::-1]
    bpy.data.images.remove(img)
    if a.shape[2] == 1:
        a = np.repeat(a, 4, axis=2)
    return a


def write_png(path, rgb, srgb=True):
    h, w = rgb.shape[:2]
    if rgb.ndim == 2:
        rgb = np.dstack([rgb] * 3)
    if rgb.shape[2] == 3:
        rgb = np.dstack([rgb, np.ones((h, w), np.float32)])
    img = bpy.data.images.new(os.path.basename(path), w, h, alpha=True, float_buffer=False)
    img.colorspace_settings.name = "sRGB" if srgb else "Non-Color"
    img.pixels[:] = np.ascontiguousarray(rgb[::-1], dtype=np.float32).ravel()
    img.filepath_raw = path
    img.file_format = "PNG"
    img.save()
    bpy.data.images.remove(img)


def blur(a, radius):
    """Separable box blur repeated three times (~Gaussian), edge clamped. Works on HxW or HxWxC."""
    r = max(1, int(radius))
    out = a.astype(np.float32)
    for _ in range(3):
        for axis in (0, 1):
            pad = [(0, 0)] * out.ndim
            pad[axis] = (r + 1, r)
            p = np.pad(out, pad, mode="edge")
            c = np.cumsum(p, axis=axis)
            hi = np.take(c, np.arange(2 * r + 1, c.shape[axis]), axis=axis)
            lo = np.take(c, np.arange(0, c.shape[axis] - 2 * r - 1), axis=axis)
            out = (hi - lo) / (2 * r + 1)
    return out


def resize(a, size):
    """Nearest/box resize of HxWxC float arrays by integer factor."""
    h, w = a.shape[:2]
    if h == size:
        return a
    if h > size:
        f = h // size
        return a[:f * size, :f * size].reshape(size, f, size, f, -1).mean((1, 3)).squeeze()
    f = size // h
    return np.repeat(np.repeat(a, f, 0), f, 1)


# Anchor colours sampled from the MetaHuman template guide map (T_Gray_Head_D) at known UV points.
GUIDE_ANCHORS = {
    "scalp": (0.17, 0.22), "forehead": (0.50, 0.22), "temple": (0.22, 0.40), "eye": (0.36, 0.43),
    "bridge": (0.50, 0.36), "nose": (0.51, 0.47), "cheek": (0.27, 0.52), "mouth": (0.47, 0.66),
    "jaw": (0.50, 0.75), "neck": (0.50, 0.86), "ear": (0.135, 0.47), "lip": (0.50, 0.578),
}


def face_regions(size):
    guide = read_png(os.path.join(MH, "Textures", "T_Gray_Head_D.png"))[..., :3]
    guide = resize(guide, size)
    smooth = blur(guide, size / 512)  # remove the wireframe lines
    h, w = smooth.shape[:2]
    anchors = {k: smooth[int(v * h), int(u * w)] for k, (u, v) in GUIDE_ANCHORS.items()}
    names = list(anchors)
    cols = np.stack([anchors[n] for n in names])
    d = ((smooth[:, :, None, :] - cols[None, None]) ** 2).sum(-1)
    label = d.argmin(-1)
    masks = {n: blur((label == i).astype(np.float32), size / (512 if n in ("ear", "lip") else 72)) for i, n in enumerate(names)}
    return masks, label, names


def guide_label_at(uvs, label, names):
    h, w = label.shape
    out = []
    for u, v in uvs:
        x = min(w - 1, max(0, int(u * w)))
        y = min(h - 1, max(0, int((1 - v) * h)))
        out.append(names[label[y, x]])
    return out


# --------------------------------------------------------------------------- skin painting
def value_noise(shape, scale, seed):
    rng = np.random.default_rng(seed)
    gh, gw = int(shape[0] / scale) + 3, int(shape[1] / scale) + 3
    g = rng.random((gh, gw)).astype(np.float32)
    y = np.linspace(0, gh - 3, shape[0])
    x = np.linspace(0, gw - 3, shape[1])
    yi, xi = np.floor(y).astype(int), np.floor(x).astype(int)
    fy, fx = (y - yi)[:, None], (x - xi)[None, :]
    fy, fx = fy * fy * (3 - 2 * fy), fx * fx * (3 - 2 * fx)
    a = g[yi][:, xi]; b = g[yi][:, xi + 1]; c = g[yi + 1][:, xi]; d = g[yi + 1][:, xi + 1]
    return (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy


def fbm(shape, scale, seed, octaves=4):
    out = np.zeros(shape, np.float32)
    amp, tot = 1.0, 0.0
    for o in range(octaves):
        out += amp * value_noise(shape, max(2, scale / 2 ** o), seed + o * 17)
        tot += amp
        amp *= .5
    return out / tot


def brow_mask(size, spec, seed):
    """Hair-stroke eyebrows painted in MetaHuman face UV (image space, v down)."""
    h = w = size
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    u, v = xx / w, yy / h
    rng = np.random.default_rng(seed)
    m = np.zeros((h, w), np.float32)
    k = spec["face"]["brow"]
    for side in (-1, 1):
        # Brow arc from inner (near the bridge) to outer tail, above the eye socket.
        u0, u1 = .5 + side * .045, .5 + side * .175 * k
        t = np.clip((u - u0) / (u1 - u0), -0.2, 1.2)
        inside = (t >= 0) & (t <= 1)
        centre_v = .318 - .022 * np.sin(np.clip(t, 0, 1) * math.pi * .85) + .006 * t
        thick = (.0125 * (1 - t) + .005 * t) * (.9 + .2 * k)
        d = np.abs(v - centre_v) / np.maximum(thick, 1e-4)
        shape = np.clip(1 - d, 0, 1) ** .6 * inside
        shape *= np.clip(t * 6, 0, 1) * np.clip((1 - t) * 4, 0, 1) ** .5
        m = np.maximum(m, shape)
    # Individual hairs: short oriented strokes modulate the soft shape.
    strokes = np.zeros((h, w), np.float32)
    ys, xs = np.nonzero(m > .05)
    if len(ys):
        idx = rng.choice(len(ys), size=min(len(ys), int(size * 3.0)), replace=False)
        for i in idx:
            y0, x0 = ys[i], xs[i]
            side = 1 if x0 > w / 2 else -1
            ang = math.radians(-12 if side > 0 else 192) + rng.normal(0, .25)
            ln = rng.uniform(.006, .012) * size
            for s in np.linspace(0, 1, int(ln) + 1):
                yy_ = int(y0 - math.sin(ang) * ln * s * .45)
                xx_ = int(x0 + math.cos(ang) * ln * s)
                if 0 <= yy_ < h and 0 <= xx_ < w:
                    strokes[yy_, xx_] = 1
    strokes = blur(strokes, max(1, size / 2048))
    return np.clip(m * .30 + strokes * np.sqrt(m) * 1.6, 0, 1) * (.75 + .25 * fbm((h, w), size / 60, seed + 2))


def paint_skin(role, spec, face_size=2048):
    rng_seed = spec["seed"]
    masks, label, names = face_regions(face_size)
    base = srgb_to_lin(spec["complexion_srgb"]).astype(np.float32)
    cheek = srgb_to_lin(spec["cheek"]).astype(np.float32)
    lip = srgb_to_lin(spec["lip_srgb"]).astype(np.float32)
    brow = srgb_to_lin(spec["brow_srgb"]).astype(np.float32)
    hair = srgb_to_lin(spec["hair_srgb"]).astype(np.float32)
    s = (face_size, face_size)
    col = np.ones(s + (3,), np.float32) * base
    mottling = fbm(s, face_size / 18, rng_seed) - .5
    blotch = fbm(s, face_size / 6, rng_seed + 5) - .5
    col *= (1 + .10 * mottling[..., None] + .06 * blotch[..., None])
    redness = (masks["cheek"] * .45 + masks["nose"] * .45 + masks["ear"] * .4 + masks["mouth"] * .10) *         (.75 + .5 * fbm(s, face_size / 40, rng_seed + 9))
    col = col * (1 - redness[..., None] * .35) + cheek * redness[..., None] * .35
    # Eye sockets: slightly darker and cooler; eyelids pinker.
    col *= (1 - masks["eye"][..., None] * np.array([.035, .06, .045], np.float32))
    # Upper face a touch warmer/lighter, jaw and neck slightly darker.
    col *= (1 + masks["forehead"][..., None] * .02 - masks["jaw"][..., None] * .015)
    # Lips: tight mask from the guide lip zone, softened.
    yy, xx = np.mgrid[0:face_size, 0:face_size].astype(np.float32) / face_size
    du = (xx - .5) / .082
    mouth_v = .5845 + .010 * du ** 2
    q = np.clip(1 - du ** 2, 0, 1)
    upper = .0185 * q ** .5 * (1 - .22 * np.exp(-(du / .18) ** 2))  # cupid's bow dip
    lower = .0255 * q ** .6
    dv = yy - mouth_v
    inside = np.where(dv < 0, -dv / np.maximum(upper, 1e-4), dv / np.maximum(lower, 1e-4))
    lipm = np.clip((1 - inside) * 6, 0, 1) * (np.abs(du) < 1)
    lipm = blur(lipm, face_size / 900)
    col = col * (1 - lipm[..., None] * .75) + lip * lipm[..., None] * .75
    # Freckles (clerk), concentrated over nose and cheeks as in the crew reference plate.
    if spec["freckles"] > 0:
        rng = np.random.default_rng(rng_seed + 3)
        fr = np.zeros(s, np.float32)
        zone = blur(masks["cheek"] + masks["nose"] + masks["bridge"] * .8 + masks["forehead"] * .3, face_size / 128)
        n = int(face_size * 1.6)
        ys = rng.integers(0, face_size, n * 6)
        xs = rng.integers(0, face_size, n * 6)
        keep = rng.random(n * 6) < zone[ys, xs] * .45
        for y, x in zip(ys[keep][:n], xs[keep][:n]):
            r = int(rng.uniform(1, 2.6) * face_size / 2048)
            fr[max(0, y - r):y + r + 1, max(0, x - r):x + r + 1] = rng.uniform(.4, 1)
        fr = blur(fr, max(1, face_size / 1500))
        freckle_col = base * np.array([.72, .58, .48], np.float32)
        a = (fr * spec["freckles"])[..., None]
        col = col * (1 - a) + freckle_col * a
    # Scalp: dark hair colour so shell/cap edges never reveal pale skin; soft hairline.
    ear_zone = np.clip(blur((label == names.index("ear")).astype(np.float32), face_size / 64) * 4, 0, 1)
    scalp = np.clip(masks["scalp"] * 1.3, 0, 1) ** 1.5 * (1 - ear_zone)
    grain = fbm(s, face_size / 700, rng_seed + 21, octaves=2)
    hair_col = hair[None, None] * (.8 + .4 * grain[..., None])
    col = col * (1 - scalp[..., None] * .8) + hair_col * scalp[..., None] * .8
    # Eyebrows.
    bm = brow_mask(face_size, spec, rng_seed + 7)
    col = col * (1 - bm[..., None] * .82) + brow * bm[..., None] * .82
    face_lin = np.clip(col, 0, 1)
    # Detail: R = cavity/occlusion from the MetaHuman tiled cavity + region creases, G roughness, B gloss.
    cav = read_png(os.path.join(MH, "Textures", "T_skinMicro3_CAV.png"))[..., 0]
    reps = face_size // cav.shape[0]
    cav_t = np.tile(cav, (max(1, reps * 4), max(1, reps * 4)))[:face_size, :face_size]
    occl = np.clip((1 - cav_t) * .35 + masks["eye"] * .12 + masks["ear"] * .15, 0, 1)
    rough = np.clip(.5 + masks["nose"] * -.18 + masks["forehead"] * -.08 + masks["lip"] * -.2 + masks["scalp"] * .25
                    + (fbm(s, face_size / 64, rng_seed + 31) - .5) * .2, 0, 1)
    gloss = np.clip(lipm * .7 + masks["nose"] * .25, 0, 1)
    face_detail = np.dstack([occl, rough, gloss])
    # Body half: same complexion, knuckle/palm variation is carried by mottling only.
    bs = (face_size, face_size)
    body = np.ones(bs + (3,), np.float32) * base * .97
    body *= (1 + .08 * (fbm(bs, face_size / 20, rng_seed + 41) - .5)[..., None])
    body_detail = np.dstack([np.clip((1 - cav_t) * .3, 0, 1), np.full(bs, .55, np.float32), np.zeros(bs, np.float32)])
    atlas = np.concatenate([face_lin, body], axis=1)
    detail = np.concatenate([face_detail, body_detail], axis=1)
    out = os.path.join(HERE, role)
    os.makedirs(out, exist_ok=True)
    write_png(os.path.join(out, "T_Staff%sSkin.png" % spec["key"]), lin_to_srgb(atlas).astype(np.float32), True)
    write_png(os.path.join(out, "T_Staff%sSkinDetail.png" % spec["key"]), detail.astype(np.float32), False)
    log("painted skin atlas", atlas.shape)
    return label, names


def paint_eye(role, spec, iris_uv_radius, centre_uv=(.5, .5), size=1024):
    sclera = resize(read_png(os.path.join(MH, "Textures", "T_EyeSclera_D.png"))[..., :3], size)
    iris = read_png(os.path.join(MH, "Textures", "T_Iris001_01_D.png"))[..., :3]
    iris = resize(iris, size)
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
    cu, cv = centre_uv[0], 1 - centre_uv[1]  # Blender UV -> image space
    xx -= (cu - .5) * size
    yy -= (cv - .5) * size
    r = np.hypot(xx / size - .5, yy / size - .5)
    ri = iris_uv_radius
    # Iris photo is a full-frame disc; remap radius ri -> .5 of the iris image.
    sx = np.clip(((xx / size - .5) / ri * .5 + .5) * (iris.shape[1] - 1), 0, iris.shape[1] - 1).astype(int)
    sy = np.clip(((yy / size - .5) / ri * .5 + .5) * (iris.shape[0] - 1), 0, iris.shape[0] - 1).astype(int)
    tinted = iris[sy, sx]
    lum = tinted.mean(-1, keepdims=True)
    target = srgb_to_lin(spec["iris_srgb"]).astype(np.float32)
    tinted = np.clip(lum / max(lum.mean(), 1e-3) * target, 0, 1)
    pupil = np.clip((r - ri * .36) / (ri * .04), 0, 1)[..., None]
    tinted = tinted * pupil + .005 * (1 - pupil)
    limbal = np.clip(1 - np.abs(r - ri) / (ri * .12), 0, 1)[..., None]
    a = np.clip((ri - r) / (ri * .05), 0, 1)[..., None]
    col = sclera * (1 - a) + tinted * a
    col *= (1 - limbal * .55)
    write_png(os.path.join(HERE, role, "T_Staff%sEye.png" % spec["key"]), lin_to_srgb(col).astype(np.float32), True)


def save_shared_finishes():
    fin = os.path.join(HERE, "Finishes")
    os.makedirs(fin, exist_ok=True)
    micro = read_png(os.path.join(MH, "Textures", "T_SkinMicroNormal.png"))[..., :3]
    write_png(os.path.join(fin, "T_StaffSkinMicroNormal.png"), micro, False)
    lash = read_png(os.path.join(MH, "Textures", "T_Eyelashes_S_Fine_Coverage.png"))[..., 0]
    write_png(os.path.join(fin, "T_StaffLashCoverage.png"), np.dstack([lash] * 3), False)


# --------------------------------------------------------------------------- character assembly
def fit_body_to_face(body_arm, body, face_arm):
    k = world_rest(face_arm, "neck_01").z / world_rest(body_arm, "neck_01").z
    dy = world_rest(face_arm, "neck_01").y - k * world_rest(body_arm, "neck_01").y
    M = Matrix.Translation((0, dy, 0)) @ Matrix.Scale(k, 4)
    for o in (body_arm, body):
        o.matrix_world = M @ o.matrix_world
    bpy.ops.object.select_all(action="DESELECT")
    for o in (body_arm, body):
        o.select_set(True)
    bpy.context.view_layer.objects.active = body_arm
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    body.modifiers["Armature"].object = body_arm
    log("body fitted to MetaHuman face rig: scale %.4f, dy %.4f" % (k, dy))
    return k


def strip_face(face):
    """Keep skin, teeth, eyes and lashes; drop translucent shells (saliva, eye shell/edge, caruncle)."""
    names = [m.name for m in face.data.materials]
    # UE slot order: 0 head, 1 teeth, 2 saliva, 3/4 eyes, 5 eye shell, 6 eyelashes, 7 eye edge, 8 cartilage.
    drop = {2, 5, 7, 8}
    keep_faces(face, lambda f: f.material_index not in drop)
    return names


def neck_seam(face, body):
    """Cut the body's neck under the face neck ring and snap the new edge onto the ring."""
    fm = face.data
    bmf = bmesh.new(); bmf.from_mesh(fm)
    ring = [v.co.copy() for v in bmf.verts if v.is_boundary and v.co.z < 1.43 and
            all(f.material_index == 0 for f in v.link_faces)]
    bmf.free()
    c = sum(ring, Vector()) / len(ring)
    # Plane through the ring (least squares).
    P = np.array([list(p - c) for p in ring])
    _, _, vt = np.linalg.svd(P)
    n = Vector(vt[2]);
    if n.z < 0:
        n = -n
    bm = bmesh.new(); bm.from_mesh(body.data)
    dead = [v for v in bm.verts if (v.co - c).dot(n) > -0.004 and (Vector((v.co.x - c.x, v.co.y - c.y, 0))).length < .11
            and v.co.z > c.z - .08]
    bmesh.ops.delete(bm, geom=dead, context="VERTS")
    top = [v for v in bm.verts if v.is_boundary and v.co.z > c.z - .08 and (Vector((v.co.x - c.x, v.co.y - c.y, 0))).length < .12]
    ring_np = np.array([list(p) for p in ring])
    moves = {}
    for v in top:
        d = ((ring_np - np.array(v.co)) ** 2).sum(1)
        moves[v] = Vector(ring_np[d.argmin()]) - v.co
    # Blend the snap into the neck below over 4 cm.
    for v in bm.verts:
        if v.co.z < c.z - .10:
            continue
        best, bd = None, 1e9
        for t, mv in moves.items():
            dd = (t.co - v.co).length
            if dd < bd:
                bd, best = dd, mv
        if best is not None and bd < .04:
            v.co += best * (1 - bd / .04) ** 2
    bm.to_mesh(body.data); bm.free()
    log("neck seam: %d ring verts, %d body edge verts" % (len(ring), len(top)))
    return c


def classify_body(body, arm):
    """Per-vertex region from skin weights: 1 hand, 2 foot, 0 other (stored as an int attribute)."""
    groups = {g.index: g.name for g in body.vertex_groups}
    hand_tokens = ("hand_", "thumb", "index", "middle", "ring_", "pinky", "wrist_")
    foot_tokens = ("foot_", "ball_", "toe", "ankle_")
    attr = body.data.attributes.new("region", "INT", "POINT")
    for v in body.data.vertices:
        h = f = tot = 0.0
        for g in v.groups:
            n = groups[g.group]
            tot += g.weight
            if any(n.startswith(t) for t in hand_tokens):
                h += g.weight
            elif any(t in n for t in foot_tokens):
                f += g.weight
        attr.data[v.index].value = 1 if h > .5 * max(tot, 1e-6) else 2 if f > .5 * max(tot, 1e-6) else 0


def store_rest(obj):
    a = obj.data.attributes.new("rest", "FLOAT_VECTOR", "POINT")
    for v in obj.data.vertices:
        a.data[v.index].vector = v.co


def two_bone(S, a, b, T, pole):
    """Elbow position for shoulder S, segment lengths a,b, wrist target T, bending toward pole."""
    d = T - S
    L = min(d.length, a + b - 1e-4)
    dn = d.normalized()
    x = (a * a - b * b + L * L) / (2 * L)
    h = math.sqrt(max(a * a - x * x, 0))
    perp = (pole - dn * pole.dot(dn)).normalized()
    return S + dn * x + perp * h


def pose_character(body_arm, face_arm, spec):
    """Posed with world-space deltas; neck/head deltas are replayed on the face rig so the seam holds."""
    shared = [n for n in ("spine_01", "spine_02", "spine_03", "spine_04", "spine_05", "neck_01", "neck_02", "head")
              if n in face_arm.pose.bones]

    def both(name, D):
        apply_delta(body_arm, name, D)
        if name in shared:
            apply_delta(face_arm, name, D)

    pelvis = bone_head(body_arm, "pelvis")
    if spec["pose"] == "counter":
        # Standing at the desk, leaning slightly onto the hands.
        both("spine_01", rot_about(bone_head(body_arm, "spine_01"), Vector((1, 0, 0)), math.radians(5)))
        both("spine_03", rot_about(bone_head(body_arm, "spine_03"), Vector((1, 0, 0)), math.radians(3)))
        both("neck_02", rot_about(bone_head(body_arm, "neck_02"), Vector((1, 0, 0)), math.radians(-4)))
        both("head", rot_about(bone_head(body_arm, "head"), U, math.radians(12)))
        both("head", rot_about(bone_head(body_arm, "head"), Vector((1, 0, 0)), math.radians(2)))
    else:
        both("neck_02", rot_about(bone_head(body_arm, "neck_02"), Vector((1, 0, 0)), math.radians(7)))
        both("head", rot_about(bone_head(body_arm, "head"), U, math.radians(-8)))
        both("head", rot_about(bone_head(body_arm, "head"), Vector((0, 1, 0)), math.radians(3)))
    height = bone_head(body_arm, "head").z
    for side in ("l", "r"):
        s = 1 if side == "l" else -1
        S = bone_head(body_arm, "upperarm_" + side)
        E0 = bone_head(body_arm, "lowerarm_" + side)
        W0 = bone_head(body_arm, "hand_" + side)
        a, b = (E0 - S).length, (W0 - E0).length
        if spec["pose"] == "counter":
            # Hands on the desk terminal: forward of and below the shoulders (original clerk proportions).
            fwd, z = spec["hands_ue"]
            T = Vector((s * .17, fwd, z))  # import frame: forward is -Y, feet at the origin
            pole = Vector((s * .7, .45, -.55))
        else:
            # Both hands holding a ledger at the waist, palms facing each other.
            T = Vector((s * .135, -.27, height * .66))
            pole = Vector((s * .8, .45, -.5))
        E = two_bone(S, a, b, T, pole)
        log("arm %s S %s E %s T %s a %.3f b %.3f" % (side, tuple(round(x, 3) for x in S), tuple(round(x, 3) for x in E),
                                                     tuple(round(x, 3) for x in T), a, b))
        apply_delta(body_arm, "upperarm_" + side, aim_delta(body_arm, "upperarm_" + side, "lowerarm_" + side, E - S))
        apply_delta(body_arm, "lowerarm_" + side, aim_delta(body_arm, "lowerarm_" + side, "hand_" + side,
                                                            T - bone_head(body_arm, "lowerarm_" + side)))
        hand = "hand_" + side
        log("arm %s wrist now %s" % (side, tuple(round(x, 3) for x in bone_head(body_arm, hand))))
        fore = (bone_head(body_arm, hand) - bone_head(body_arm, "lowerarm_" + side)).normalized()
        if spec["pose"] == "counter":
            hand_dir = (fore + Vector((0, 0, -.12)) + Vector((-s * .12, 0, 0))).normalized()
        else:
            hand_dir = (fore + Vector((-s * .25, 0, .05))).normalized()
        apply_delta(body_arm, hand, aim_delta(body_arm, hand, "middle_01_" + side, hand_dir))
        # Palm normal from the MetaHuman palm helper joints; twist the forearm so it faces the target.
        def palm_normal():
            hh = bone_head(body_arm, hand)
            along = (bone_head(body_arm, "middle_01_" + side) - hh).normalized()
            pts = [bone_head(body_arm, b.name) for b in body_arm.pose.bones
                   if b.name.endswith("_" + side) and "_palm" in b.name]
            c = sum(pts, Vector()) / len(pts)
            line = hh + along * (c - hh).dot(along)
            n = c - line
            return (n - along * n.dot(along)).normalized()
        want = Vector((0, 0, -1)) if spec["pose"] == "counter" else Vector((-s, -.15, .25)).normalized()
        axis = (bone_head(body_arm, hand) - bone_head(body_arm, "lowerarm_" + side)).normalized()
        n0 = palm_normal()
        a0 = (n0 - axis * n0.dot(axis)).normalized()
        w0 = (want - axis * want.dot(axis)).normalized()
        ang = math.atan2(axis.dot(a0.cross(w0)), a0.dot(w0))
        ang = max(-math.radians(95), min(math.radians(95), ang))
        for name, frac in (("lowerarm_twist_01_" + side, .33), ("lowerarm_twist_02_" + side, .66), (hand, 1.)):
            if name in body_arm.pose.bones:
                apply_delta(body_arm, name, twist_delta(body_arm, "lowerarm_" + side, hand, ang * frac))
        log("forearm %s twist %.1f deg" % (side, math.degrees(ang)))
        palm_dir = palm_normal()
        curls = (9, 14, 8) if spec["pose"] == "counter" else (38, 46, 28)
        for finger in ("index", "middle", "ring", "pinky"):
            for j, ang in zip((1, 2, 3), curls):
                n = "%s_%02d_%s" % (finger, j, side)
                child = "%s_%02d_%s" % (finger, j + 1, side) if j < 3 else None
                if n not in body_arm.pose.bones:
                    continue
                h0 = bone_head(body_arm, n)
                tip = bone_head(body_arm, child) if child else h0 + (h0 - bone_head(body_arm, "%s_%02d_%s" % (finger, j - 1, side)))
                d = (tip - h0).normalized()
                axis = d.cross(palm_dir)
                if axis.length < 1e-4:
                    continue
                apply_delta(body_arm, n, rot_about(h0, axis, math.radians(ang + (5 if finger in ("ring", "pinky") else 0))))
        t1 = "thumb_02_" + side
        if t1 in body_arm.pose.bones:
            h0 = bone_head(body_arm, t1)
            d = (bone_head(body_arm, "thumb_03_" + side) - h0).normalized()
            apply_delta(body_arm, t1, rot_about(h0, d.cross(palm_dir), math.radians(15)))
    # Weight on one leg: small pelvis-level hip shift is skipped to keep the soles level.
    return pelvis


def joints(arm):
    names = ("pelvis", "spine_01", "spine_03", "spine_05", "neck_01", "head", "clavicle_l", "clavicle_r",
             "upperarm_l", "upperarm_r", "lowerarm_l", "lowerarm_r", "hand_l", "hand_r", "thigh_l", "thigh_r",
             "calf_l", "calf_r", "foot_l", "foot_r", "ball_l", "ball_r", "middle_01_l", "middle_01_r")
    return {n: bone_head(arm, n).copy() for n in names}


def seg_dist(p, a, b):
    ab = b - a
    t = max(0, min(1, (p - a).dot(ab) / max(ab.length_squared, 1e-9)))
    return (p - (a + ab * t)).length, t


# --------------------------------------------------------------------------- garments
def build_coverall(body, J, spec):
    """Workwear coverall derived from the posed MetaHuman body surface."""
    reg = body.data.attributes["region"]
    rest = body.data.attributes["rest"]
    collar_z = J["clavicle_l"].z + .035
    neck = J["neck_01"]

    def neckline(v):
        d = Vector((v.co.x - neck.x, v.co.y - neck.y, 0)).length
        return v.co.z < collar_z or d > .095

    cov = duplicate(body, "Coverall")
    keep_faces(cov, lambda f: all(reg.data[v.index].value == 0 for v in f.verts)
               and all(neckline(v) for v in f.verts) and min(rest.data[v.index].vector.z for v in f.verts) > .115)
    cov.modifiers.clear()
    # Loosen the fit: remove anatomical detail with a volume-preserving Laplacian pass.
    bm = bmesh.new(); bm.from_mesh(cov.data)
    smooth_verts(bm, bm.verts, 5, .5)
    bm.to_mesh(cov.data); bm.free()
    rng = noise
    knee = {s: J["calf_" + s] for s in "lr"}
    elbow = {s: J["lowerarm_" + s] for s in "lr"}
    waist_z = J["spine_01"].z + .015

    crest = cov.data.attributes["rest"]
    rest_pelvis = J["rest_pelvis"]
    rest_calf = J["rest_calf"]

    def amount(i, co, n):
        base = .011
        for s in "lr":
            d_arm, _ = seg_dist(co, J["upperarm_" + s], J["hand_" + s])
            if d_arm < .09:
                base = .013
        rz = crest.data[i].vector.z
        if rz < rest_pelvis - .05:
            base = .016 + .009 * max(0, (rest_calf - rz) / rest_calf)
        # Bunching folds at elbows, behind knees and above the belt.
        fold = 0.0
        for s in "lr":
            de = (co - elbow[s]).length
            if de < .10:
                fold += .0035 * (1 - de / .10) * math.sin(de * 210)
            dk = (co - knee[s]).length
            if dk < .12:
                fold += .004 * (1 - dk / .12) * math.sin(co.z * 180 + (1.3 if s == 'l' else 0.))
        if abs(co.z - waist_z) < .06:
            fold += .003 * (1 - abs(co.z - waist_z) / .06) * math.sin(co.z * 260 + co.x * 40)
        drape = .0025 * rng.noise(co * 9.0) + .0015 * rng.noise(co * 23.0)
        return base + fold + drape

    offset_along_normals(cov, amount)
    # Standing collar: extrude the neck opening upward and slightly out.
    bm = bmesh.new(); bm.from_mesh(cov.data)
    neck_edges = [e for e in bm.edges if e.is_boundary and min(v.co.z for v in e.verts) > collar_z - .03
                  and all(Vector((v.co.x - neck.x, v.co.y - neck.y, 0)).length < .13 for v in e.verts)]
    ret = bmesh.ops.extrude_edge_only(bm, edges=neck_edges)
    new_verts = [g for g in ret["geom"] if isinstance(g, bmesh.types.BMVert)]
    c = Vector((J["neck_01"].x, J["neck_01"].y, 0))
    for v in new_verts:
        radial = Vector((v.co.x - c.x, v.co.y - c.y, 0)).normalized()
        v.co += U * .034 + radial * .004
    bm.to_mesh(cov.data); bm.free()
    set_material(cov, "Staff_Twill")
    # Reinforced knees, shoulder yokes, a front closure placket and two chest pockets.
    rub = material_index(cov, "Staff_Rubber")
    web = material_index(cov, "Staff_Web")
    chest_z = J["spine_05"].z - .06
    cov.data.update()
    raised = set()
    for p in cov.data.polygons:
        co, n = p.center, p.normal
        for s in "lr":
            if (co - knee[s]).length < .085 and n.dot(F) > .15:
                p.material_index = rub
            if co.z > J["clavicle_l"].z - .03 and n.z > .45 and abs(co.x) > .06:
                p.material_index = rub
        if abs(co.x) < .011 and n.dot(F) > .5 and waist_z < co.z < collar_z:
            p.material_index = web
        if spec["key"] == "Archivist" and abs(co.z - (chest_z + .085)) < .012 and n.dot(F) > .2 and abs(co.x) < .16:
            p.material_index = web
        if p.material_index in (rub, web):
            raised.update(p.vertices)
    offset_along_normals(cov, lambda i, co, n: .003 if i in raised else 0.0)
    solidify(cov, .0035)
    # Pockets: patches lifted off the chest.
    pockets = duplicate(cov, "Pockets")
    keep_faces(pockets, lambda f: f.normal.dot(F) > .55 and abs(abs(f.calc_center_median().x) - .085) < .05
               and chest_z - .075 < f.calc_center_median().z < chest_z + .045)
    if pockets.data.polygons:
        offset_along_normals(pockets, lambda i, co, n: .0035)
        set_material(pockets, "Staff_Twill")
        solidify(pockets, .002)
    # Webbing belt with a buckle.
    belt = duplicate(body, "Belt")
    def torso(p):
        return all(seg_dist(p, J["upperarm_" + s], J["hand_" + s])[0] > .075 for s in "lr")
    keep_faces(belt, lambda f: all(reg.data[v.index].value == 0 for v in f.verts)
               and abs(f.calc_center_median().z - waist_z) < .022 and torso(f.calc_center_median()))
    belt.modifiers.clear()
    offset_along_normals(belt, lambda i, co, n: .019)
    set_material(belt, "Staff_Web")
    solidify(belt, .004)
    bpy.ops.mesh.primitive_cube_add(size=1)
    buckle = bpy.context.active_object
    buckle.name = "Buckle"
    front = max((Vector(v.co) for v in belt.data.vertices if abs(v.co.x) < .02), key=lambda p: -p.y, default=None)
    if front is not None:
        buckle.location = front + F * .003
    buckle.scale = (.05, .008, .036)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    set_material(buckle, "Staff_Metal")
    out = [cov, belt, buckle] + ([pockets] if pockets.data.polygons else [])
    if spec["key"] == "Clerk":
        # Stylus clipped in the left chest pocket.
        bpy.ops.mesh.primitive_cylinder_add(radius=.0045, depth=.13, vertices=12)
        pen = bpy.context.active_object
        pen.name = "Stylus"
        chest = max((Vector(v.co) for v in cov.data.vertices if abs(v.co.x - .10) < .012 and abs(v.co.z - (chest_z + .03)) < .015),
                    key=lambda p: -p.y, default=None)
        if chest is not None:
            pen.location = chest + F * .006
        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
        set_material(pen, "Staff_Metal")
        out.append(pen)
    log("coverall", len(cov.data.vertices), "verts")
    return out


def build_boots(body, J):
    reg = body.data.attributes["region"]
    rest = body.data.attributes["rest"]
    boots = duplicate(body, "Boots")
    keep_faces(boots, lambda f: all(rest.data[v.index].vector.z < .19 for v in f.verts)
               and all(reg.data[v.index].value != 1 for v in f.verts))
    boots.modifiers.clear()
    bm = bmesh.new(); bm.from_mesh(boots.data)
    lay = bm.verts.layers.float_vector.get("rest")
    smooth_verts(bm, [v for v in bm.verts if v[lay].z < .09], 14, .6)
    bm.to_mesh(boots.data); bm.free()
    brest = boots.data.attributes["rest"]
    offset_along_normals(boots, lambda i, co, n: .011 + .006 * max(0, .06 - brest.data[i].vector.z) / .06)
    sole = min(v.co.z for v in boots.data.vertices)
    for v in boots.data.vertices:
        if brest.data[v.index].vector.z < .018:
            v.co.z = sole + max(0.0, v.co.z - sole - .004)
    set_material(boots, "Staff_Boot")
    solidify(boots, .004)
    return boots


def head_frame(face, label, names, spec):
    """Rest-pose head frame from the MetaHuman UV regions; decides cap/hair membership per vertex."""
    uv = face.data.uv_layers.active.data
    me = face.data
    per_vert_uv = {}
    for loop in me.loops:
        per_vert_uv[loop.vertex_index] = uv[loop.index].uv
    vids = list(per_vert_uv)
    labels = dict(zip(vids, guide_label_at([per_vert_uv[i] for i in vids], label, names)))
    head = {i for p in me.polygons if p.material_index == 0 for i in p.vertices}
    ear_l = [i for i in head if labels.get(i) == "ear" and me.vertices[i].co.x > 0]
    ear_r = [i for i in head if labels.get(i) == "ear" and me.vertices[i].co.x < 0]
    el = sum((me.vertices[i].co for i in ear_l), Vector()) / max(1, len(ear_l))
    er = sum((me.vertices[i].co for i in ear_r), Vector()) / max(1, len(ear_r))
    C = (el + er) / 2
    nose_i = min(head, key=lambda i: me.vertices[i].co.y)

    def in_cap(q):
        y, z = -q.y, q.z  # forward, up in the head frame
        hairline = .058 if y > .03 else .058 - (.03 - y) * 1.1
        if z > max(hairline, -.075):
            return True
        return abs(q.x) > .055 and y < .025 and z > -.055  # ear flaps down to the jaw hinge

    def in_hair(q):
        y, z = -q.y, q.z
        line = .062 if y > .03 else .062 - (.03 - y) * .9
        if abs(q.x) > .06 and -.005 < y < .03:
            line = .035  # temples
        return z > max(line, -.07)

    test = in_cap if spec["headwear"] == "cap" else in_hair
    member = {i for i in head if test(me.vertices[i].co - C) and
              (spec["headwear"] == "cap" or labels.get(i) != "ear")}
    return dict(C=C, ear_l=ear_l, ear_r=ear_r, nose=me.vertices[nose_i].co.copy(), nose_i=nose_i,
                labels=labels, head=head, member=member)


def centroid(me, idx):
    return sum((me.vertices[i].co for i in idx), Vector()) / max(1, len(idx))


def build_headwear(face, spec, H):
    me = face.data
    member = H["member"]
    el, er = centroid(me, H["ear_l"]), centroid(me, H["ear_r"])
    C = (el + er) / 2
    if spec["headwear"] == "cap":
        cap = duplicate(face, "Cap")
        cap.modifiers.clear()
        keep_faces(cap, lambda f: f.material_index == 0 and all(v.index in member for v in f.verts))
        bm = bmesh.new(); bm.from_mesh(cap.data)
        smooth_verts(bm, bm.verts, 14, .5)
        bm.to_mesh(cap.data); bm.free()
        offset_along_normals(cap, lambda i, co, n: .0065)
        set_material(cap, "Staff_Cap")
        solidify(cap, .0035)
        parts = [cap]
        # Ear communication pucks.
        bvh = BVHTree.FromObject(cap, bpy.context.evaluated_depsgraph_get())
        lateral = (el - er).normalized()
        for side, ear in (("l", el), ("r", er)):
            out = lateral if side == "l" else -lateral
            hit = bvh.ray_cast(ear + out * .10, -out)
            loc = hit[0] if hit[0] is not None else ear + out * .02
            rot = Vector((0, 0, 1)).rotation_difference(out).to_euler()
            bpy.ops.mesh.primitive_cylinder_add(radius=.029, depth=.016, vertices=32, location=loc + out * .006, rotation=rot)
            puck = bpy.context.active_object
            puck.name = "EarPuck_" + side
            bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
            set_material(puck, "Staff_Cap")
            for k in range(3):  # speaker grille slats
                bpy.ops.mesh.primitive_cube_add(size=1, location=loc + out * .0145 + Vector((0, 0, (k - 1) * .0075)), rotation=rot)
                slat = bpy.context.active_object
                slat.scale = (.022, .0035, .003)
                bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
                set_material(slat, "Staff_Metal")
                parts.append(slat)
            parts.append(puck)
        # Chin strap from puck to puck under the jaw, laid on the skin surface.
        fbvh = BVHTree.FromObject(face, bpy.context.evaluated_depsgraph_get())
        fwd = (me.vertices[H["nose_i"]].co - C)
        fwd = (fwd - lateral * fwd.dot(lateral)).normalized()
        up = lateral.cross(fwd).normalized()
        if up.z < 0:
            up = -up
        pts = []
        for t in np.linspace(-1, 1, 41):
            ang = t * math.radians(84)
            d = (lateral * math.sin(ang) - up * math.cos(ang) + fwd * .55 * math.cos(ang)).normalized()
            src = C + fwd * .012 - up * .005
            hit = fbvh.ray_cast(src + d * .25, -d)
            if hit[0] is not None:
                pts.append((hit[0] + hit[1] * .003, hit[1]))
        if len(pts) > 4:
            bm = bmesh.new()
            rows = []
            for k, (p, n) in enumerate(pts):
                q = pts[min(len(pts) - 1, k + 1)][0] - pts[max(0, k - 1)][0]
                w = q.cross(n).normalized() * .009
                rows.append((bm.verts.new(p + w), bm.verts.new(p - w)))
            for (a, b), (c, d) in zip(rows, rows[1:]):
                bm.faces.new((a, b, d, c))
            strap = bpy.data.objects.new("ChinStrap", bpy.data.meshes.new("ChinStrap"))
            bpy.context.scene.collection.objects.link(strap)
            bm.to_mesh(strap.data); bm.free()
            strap.data.uv_layers.new(name="UVMap")
            set_material(strap, "Staff_Cap")
            solidify(strap, .0025, 0)
            parts.append(strap)
        return parts
    # Close-cropped hair shell, thickest on the crown and feathered at the hairline.
    hair = duplicate(face, "Hair")
    hair.modifiers.clear()
    keep_faces(hair, lambda f: f.material_index == 0 and all(v.index in member for v in f.verts))
    bm = bmesh.new(); bm.from_mesh(hair.data)
    ring = {v: 0 for v in bm.verts if v.is_boundary}
    frontier = list(ring)
    while frontier:
        nxt = []
        for v in frontier:
            for e in v.link_edges:
                o = e.other_vert(v)
                if o not in ring:
                    ring[o] = ring[v] + 1
                    nxt.append(o)
        frontier = nxt
    smooth_verts(bm, bm.verts, 8, .5)
    bm.verts.ensure_lookup_table()
    depth = {v.index: ring.get(v, 0) for v in bm.verts}
    bm.to_mesh(hair.data); bm.free()
    offset_along_normals(hair, lambda i, co, n: .0012 + min(.0075, .0009 * depth.get(i, 0)) *
                         (1 + .25 * noise.noise(co * 60)))
    set_material(hair, "Staff_Hair")
    solidify(hair, .002)
    return [hair]


def build_ledger(J):
    hl, hr = J["hand_l"], J["hand_r"]
    mid = (J["middle_01_l"] + J["middle_01_r"]) / 2
    centre = (hl + hr) / 2 * .5 + mid * .5 + F * .02 + U * .015
    width = (J["middle_01_l"] - J["middle_01_r"]).length + .015
    bpy.ops.mesh.primitive_cube_add(size=1, location=centre)
    slate = bpy.context.active_object
    slate.name = "Ledger"
    slate.scale = (max(.20, width), .016, .27)
    slate.rotation_euler = (math.radians(-62), 0, 0)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bm = bmesh.new(); bm.from_mesh(slate.data)
    bmesh.ops.bevel(bm, geom=[e for e in bm.edges], offset=.004, segments=2, affect="EDGES")
    bm.to_mesh(slate.data); bm.free()
    set_material(slate, "Staff_Rubber")
    return [slate]


# --------------------------------------------------------------------------- finishing
def vertex_ao(obj, dist=.10, samples=48):
    """Cycles ambient-occlusion bake into the point colour attribute: R = occlusion, G = low dust."""
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = samples
    if scene.world is None:
        scene.world = bpy.data.worlds.new("Bake")
    scene.world.light_settings.distance = dist
    me = obj.data
    for m in me.materials:
        if m and not m.use_nodes:
            m.use_nodes = True
    col = me.color_attributes.get("Col") or me.color_attributes.new("Col", "FLOAT_COLOR", "POINT")
    me.color_attributes.active_color = col
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.bake(type="AO", target="VERTEX_COLORS", margin=0)
    me.update()
    for v in me.vertices:
        ao = col.data[v.index].color[0]
        n = v.normal
        dust = max(0.0, min(1.0, (.55 - v.co.z) / .55)) * (.6 + .4 * max(0.0, -n.z + .3))
        col.data[v.index].color = (ao, dust, 0, 1)
    log("baked vertex occlusion on", len(me.vertices), "verts")


def assemble(role, spec):
    reset()
    face_arm, face = import_fbx("SKM_Face")
    body_arm, body = import_fbx("SKM_Body")
    fit_body_to_face(body_arm, body, face_arm)
    strip_face(face)
    label, names = paint_skin(role, spec)
    H = head_frame(face, label, names, spec)
    full = duplicate(body, "BodyFull")  # garments are built from the uncut body surface
    neck_seam(face, body)
    for o in (body, full):
        classify_body(o, body_arm)
        store_rest(o)
    # Mild identity variation on the template face (jaw width, nose scale) about the head frame.
    k = spec["face"]
    C = H["C"]
    for v in face.data.vertices:
        q = v.co - C
        if q.z < -.02:
            w = min(1.0, (-.02 - q.z) / .06) * (1 if v.co.z > 1.40 else max(0, (v.co.z - 1.36) / .04))
            v.co.x = C.x + q.x * (1 + (k["jaw"] - 1) * w)
        dn = (v.co - H["nose"]).length
        if dn < .035:
            w = (1 - dn / .035) ** 2
            v.co = H["nose"] + (v.co - H["nose"]) * (1 + (k["nose"] - 1) * w)
    # Re-project each eyeball's UVs along its gaze axis so the iris is a known disc (radius .25 at uv .5,.5):
    # iris radius = eyeball radius * sin(29.5 deg) (~5.9 mm on a 12 mm eye).
    me = face.data
    uvl = me.uv_layers.active.data
    eye_idx = {i for i, m in enumerate(me.materials) if "Eyes" in m.name}
    for sign in (1, -1):
        loops = [li for p in me.polygons if p.material_index in eye_idx for li in p.loop_indices
                 if me.vertices[me.loops[li].vertex_index].co.x * sign > 0]
        vids = {me.loops[li].vertex_index for li in loops}
        ec = sum((me.vertices[i].co for i in vids), Vector()) / len(vids)
        R = sum((me.vertices[i].co - ec).length for i in vids) / len(vids)
        r_iris = R * math.sin(math.radians(29.5))
        for li in loops:
            d = me.vertices[me.loops[li].vertex_index].co - ec
            uvl[li].uv = (.5 + d.x * sign * .25 / r_iris, .5 + d.z * .25 / r_iris)
        log("eye %+d radius %.4f m" % (sign, R))
    paint_eye(role, spec, .25)
    # Pose.
    pose_character(body_arm, face_arm, spec)
    realize(body)
    realize(full)
    realize(face)
    J = joints(body_arm)
    J["rest_pelvis"] = world_rest(body_arm, "pelvis").z
    J["rest_calf"] = world_rest(body_arm, "calf_l").z
    log("joints", {k: tuple(round(x, 3) for x in v) for k, v in J.items() if k in ("clavicle_l", "neck_01", "spine_05", "spine_01", "hand_l", "pelvis")})
    # Skin material slots and the UV atlas (face left half, body right half).
    for obj, offset in ((face, 0.0), (body, .5)):
        uv = obj.data.uv_layers.active
        for d in uv.data:
            d.uv = Vector((offset + d.uv.x * .5, d.uv.y))
    mats = [m.name for m in face.data.materials]
    slot_for = {}
    for i, n in enumerate(mats):
        slot_for[i] = ("Staff_Skin" if "Head" in n else "Staff_Teeth" if "Teeth" in n else
                       "Staff_Eye" if "Eyes" in n else "Staff_Lash")
    face_polys = [(p.index, slot_for.get(p.material_index, "Staff_Lash")) for p in face.data.polygons]
    face.data.materials.clear()
    for slot in ("Staff_Skin", "Staff_Teeth", "Staff_Eye", "Staff_Lash"):
        face.data.materials.append(bpy.data.materials.get(slot) or bpy.data.materials.new(slot))
    order = {"Staff_Skin": 0, "Staff_Teeth": 1, "Staff_Eye": 2, "Staff_Lash": 3}
    for i, slot in face_polys:
        face.data.polygons[i].material_index = order[slot]
    # Eyelash material names in the template: keep only polys that were eyelashes (index 6 in source).
    garments = build_coverall(full, J, spec)
    boots = build_boots(full, J)
    bpy.data.objects.remove(full)
    log("boots")
    # Visible skin on the body: hands and the neck above the collar.
    reg = body.data.attributes["region"]
    keep_faces(body, lambda f: all(reg.data[v.index].value == 1 for v in f.verts) or
               all(v.co.z > J["clavicle_l"].z + .045 and
                   Vector((v.co.x - J["neck_01"].x, v.co.y - J["neck_01"].y, 0)).length < .09 for v in f.verts))
    set_material(body, "Staff_Skin")
    head = build_headwear(face, spec, H)
    log("headwear", len(head))
    # The template face mesh carries a neck/shoulder skirt for a broader body; hide it under the collar.
    trim = J["clavicle_l"].z + .05
    keep_faces(face, lambda f: f.material_index != 0 or max(v.co.z for v in f.verts) > trim)
    extras = build_ledger(J) if spec["pose"] == "ledger" else []
    for a in (body_arm, face_arm):
        bpy.data.objects.remove(a)
    parts = [face, body] + garments + [boots] + head + extras
    for o in parts:
        cs = np.array([v.co[:] for v in o.data.vertices]) if o.data.vertices else np.zeros((1, 3))
        far = np.abs(cs - np.median(cs, 0)).max(1)
        log("part %-12s verts %6d min %s max %s far>0.6m %d" % (o.name, len(cs), np.round(cs.min(0), 3), np.round(cs.max(0), 3),
                                                              int((far > .6).sum())))
    # Scale to the existing clerk height, recentre on the feet and face Unreal -X.
    bpy.ops.object.select_all(action="DESELECT")
    for o in parts:
        o.modifiers.clear()
        o.select_set(True)
    bpy.context.view_layer.objects.active = face
    bpy.ops.object.join()
    staff = bpy.context.active_object
    staff.name = role
    log("joined", len(staff.data.vertices), "verts")
    if not FAST:
        vertex_ao(staff, samples=16)
    mn = Vector((min(v.co.x for v in staff.data.vertices), min(v.co.y for v in staff.data.vertices),
                 min(v.co.z for v in staff.data.vertices)))
    mx = Vector((max(v.co.x for v in staff.data.vertices), max(v.co.y for v in staff.data.vertices),
                 max(v.co.z for v in staff.data.vertices)))
    # Natural MetaHuman stature. The seated clerk keeps the original clerk's footprint: soles 6.5 cm up
    # (desk footrest), pelvis 8 cm behind the origin; standing staff are centred on the feet.
    s = 1.0
    anchor = Vector(((J["foot_l"].x + J["foot_r"].x) / 2, (J["foot_l"].y + J["foot_r"].y) / 2, mn.z))
    staff.data.transform(Matrix.Translation(-anchor))
    staff.data.transform(Matrix.Rotation(math.radians(-90), 4, "Z"))
    ox, oy, oz = spec["offset_ue"]
    staff.data.transform(Matrix.Translation((ox, -oy, oz)))  # Unreal +Y is Blender -Y
    staff.data.update()
    for p in staff.data.polygons:
        p.use_smooth = True
    out = os.path.join(HERE, role)
    os.makedirs(out, exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    staff.select_set(True)
    bpy.ops.export_scene.fbx(filepath=os.path.join(out, role + ".fbx"), use_selection=True, object_types={"MESH"},
                             apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE", global_scale=1.0,
                             axis_forward="-Z", axis_up="Y", use_mesh_modifiers=False, mesh_smooth_type="FACE",
                             use_tspace=False, colors_type="LINEAR", path_mode="STRIP", embed_textures=False)
    dims = [max(v.co[i] for v in staff.data.vertices) - min(v.co[i] for v in staff.data.vertices) for i in range(3)]
    info = dict(role=role, texture_key=spec["key"], height_m=dims[2], footprint_m=dims[:2], scale_from_template=s,
                triangles=sum(len(p.vertices) - 2 for p in staff.data.polygons),
                slots=[m.name for m in staff.data.materials], subsurface=list(spec["subsurface"]),
                skin_roughness=spec["skin_roughness"], dust=spec["dust"], palette=spec["palette"])
    log(role, "exported", json.dumps({k: info[k] for k in ("height_m", "triangles", "slots")}))
    if not NO_RENDER:
        render_review(staff, role, spec)
    return info


def render_review(staff, role, spec):
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE" if "BLENDER_EEVEE" in [e.identifier for e in bpy.types.RenderSettings.bl_rna.properties["engine"].enum_items] else "BLENDER_WORKBENCH"
    scene.render.resolution_x, scene.render.resolution_y = 1200, 1500
    imgs = {}
    def tex(name, colorspace="sRGB"):
        p = os.path.join(HERE, role, name)
        if name not in imgs and os.path.exists(p):
            imgs[name] = bpy.data.images.load(p)
            imgs[name].colorspace_settings.name = colorspace
        return imgs.get(name)
    pal = spec["palette"]
    flat = {"Staff_Twill": pal["twill"], "Staff_Rubber": pal["rubber"], "Staff_Cap": pal["cap"], "Staff_Hair": pal["hair"],
            "Staff_Boot": pal["boot"], "Staff_Metal": pal["metal"], "Staff_Web": pal["web"], "Staff_Teeth": (.6, .55, .5),
            "Staff_Lash": (.02, .015, .012)}
    for m in staff.data.materials:
        m.use_nodes = True
        nt = m.node_tree
        bsdf = nt.nodes.get("Principled BSDF")
        if m.name in flat:
            bsdf.inputs["Base Color"].default_value = (*flat[m.name], 1)
            bsdf.inputs["Roughness"].default_value = .8
            vc = nt.nodes.new("ShaderNodeVertexColor"); vc.layer_name = "Col"
            sep = nt.nodes.new("ShaderNodeSeparateColor")
            mul = nt.nodes.new("ShaderNodeMix"); mul.data_type = "RGBA"; mul.blend_type = "MULTIPLY"
            mul.inputs[0].default_value = 1.0
            nt.links.new(vc.outputs[0], sep.inputs[0])
            mul.inputs[6].default_value = (*flat[m.name], 1)
            ramp = nt.nodes.new("ShaderNodeMapRange"); ramp.inputs[3].default_value = .55
            nt.links.new(sep.outputs[0], ramp.inputs[0])
            comb = nt.nodes.new("ShaderNodeCombineColor")
            for i in range(3):
                nt.links.new(ramp.outputs[0], comb.inputs[i])
            nt.links.new(comb.outputs[0], mul.inputs[7])
            nt.links.new(mul.outputs[2], bsdf.inputs["Base Color"])
        elif m.name in ("Staff_Skin", "Staff_Eye"):
            t = nt.nodes.new("ShaderNodeTexImage")
            t.image = tex("T_Staff%s%s.png" % (spec["key"], "Skin" if m.name == "Staff_Skin" else "Eye"))
            nt.links.new(t.outputs[0], bsdf.inputs["Base Color"])
            bsdf.inputs["Roughness"].default_value = .5 if m.name == "Staff_Skin" else .1
    cam_data = bpy.data.cameras.new("Cam")
    cam = bpy.data.objects.new("Cam", cam_data)
    scene.collection.objects.link(cam)
    scene.camera = cam
    h = max(v.co.z for v in staff.data.vertices)
    top = max(staff.data.vertices, key=lambda v: v.co.z).co.copy()
    cx = sum(v.co.x for v in staff.data.vertices) / len(staff.data.vertices)
    cy = sum(v.co.y for v in staff.data.vertices) / len(staff.data.vertices)
    cam.location = (cx - 3.2, cy - 1.4, h * .62)
    cam.rotation_euler = (math.radians(88), 0, math.radians(-66))
    cam_data.lens = 70
    for loc, energy in (((-2, -2, 3), 900), ((2, -1, 2.5), 350), ((0, 3, 3), 400)):
        L = bpy.data.objects.new("L", bpy.data.lights.new("L", "AREA"))
        L.data.energy = energy
        L.data.size = 2
        L.location = loc
        L.rotation_euler = (Vector((0, 0, -1)).rotation_difference(Vector((0, 0, h * .6)) - Vector(loc))).to_euler()
        scene.collection.objects.link(L)
    world = bpy.data.worlds.new("W")
    scene.world = world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (.32, .33, .35, 1)
    scene.view_settings.view_transform = "AgX" if "AgX" in [v for v in ("AgX",)] else "Standard"
    scene.render.filepath = os.path.join(HERE, role, role + "_review.png")
    bpy.ops.render.render(write_still=True)
    # Close-up of the head.
    cam.location = (top.x - 0.72, top.y - 0.24, h - .14)
    cam.rotation_euler = (math.radians(90), 0, math.radians(-73))
    cam_data.lens = 85
    scene.render.resolution_x, scene.render.resolution_y = 1000, 1000
    scene.render.filepath = os.path.join(HERE, role, role + "_review_head.png")
    bpy.ops.render.render(write_still=True)


def main():
    os.makedirs(HERE, exist_ok=True)
    save_shared_finishes()
    report = {"source": "Epic MetaHuman Creator plugin template (UE 5.8.4): /MetaHumanCharacter/Face/SKM_Face, "
                        "/MetaHumanCharacter/Body/IdentityTemplate/SKM_Body",
              "staff": {}}
    path = os.path.join(HERE, "Staff.json")
    if os.path.exists(path):
        report["staff"] = json.load(open(path, encoding="utf-8")).get("staff", {})
    for role, spec in STAFF.items():
        if ONLY and role != ONLY:
            continue
        report["staff"][role] = assemble(role, spec)
    json.dump(report, open(path, "w", encoding="utf-8"), indent=2)
    log("done")


main()
