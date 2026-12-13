"""Standing-height crew cabin, pressure hatch, latch handle and railed stairs for the survey ship.

Run from any directory:
  "D:/blender-5.2.3-candidate+v52.fab76e95306d-windows.amd64-release/blender.exe" --background \
      --factory-startup --python-exit-code 2 --python BuildCabin.py [-- --no-previews]

Blender frame: metres, +X nose, +Y port, +Z up.  Unreal cm = (100x, -100y, 100z).
Reads Production/Modeling/Ship/SurveyShip.blend (never writes it) and the shared BlenderKit.
Writes the production hull, cabin, hinged doors, stairs and flight control meshes (.fbx),
Components.json, Clearance.json, CrewCabin.blend and Previews/ next to this script.
"""
import json
import math
import sys
from pathlib import Path

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

out = Path(__file__).resolve().parent
models = out.parents[2] / "Production" / "Modeling"
sys.path.insert(0,str(out.parent/"SurveyCraft"))
import LaunchModel
sys.path.insert(0, str(models / "Shared"))
from BlenderKit import Family, collection  # noqa: E402

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
ship = models / "Ship"
bpy.ops.wm.open_mainfile(filepath=str(ship / "SurveyShip.blend"))
ext = bpy.data.collections["SRC_Exterior_Editable"]
ckp = bpy.data.collections["SRC_Cockpit_Editable"]
# The cockpit sources are saved viewport-hidden, so their world matrices are stale until evaluated.
for layer in bpy.context.view_layer.layer_collection.children:
    if layer.collection in (ext, ckp):
        layer.exclude = False
        layer.hide_viewport = False
for c in (ext, ckp):
    c.hide_viewport = False
bpy.context.view_layer.update()
kit = Family.__new__(Family)
kit.root, kit.output = out, collection("Crew cabin deliveries")
kit.parts, kit.exports, kit.export_objects, kit.maps = {}, {}, {}, {}
kit.finishes = json.loads((ship / "SurfaceLibrary.json").read_text())
kit.scene = bpy.context.scene
build = collection("Crew cabin build")
kit.source = build

PAINT, ACCENT, TRIM = "M_Hull_Paint", "M_Hull_Accent", "M_Hull_Trim"
kit.material(LaunchModel.SKIN,(.64,.53,.41),.53,metal=.13,tile=None)
kit.material("M_Pod_Fairing",(.47,.392,.295),.56,metal=.27,tile=None)
kit.material("M_Airlock_Insulation",(.072,.039,.017),.86,tile=None)
kit.material("M_Cabin_Enamel",(.48,.37,.253),.59,metal=.18,tile=None)
SMOKED, CLEAR = "M_Glazing_ExteriorSmoked", "M_Glazing_OpticalClear"
alloy, chrome, yellow = "M_Metal_Bare", "M_Metal_Polished", "M_Safety_Yellow"
steel, tread, rubber = "M_Cockpit_FrameMatte", "M_Walkway_Tread", "M_Shoe_Rubber"
lining, console, lens = "M_Cockpit_FrameMatte", "M_Console_Matte", "M_Lamp_Lens"

# ---------------------------------------------------------------------------
# Contract (Unreal cm in comments, Blender metres in code)
# ---------------------------------------------------------------------------
DECK = -0.29
HINGE = Vector((1.34, -1.25, DECK))          # (134,125,-29)
HANDLE = Vector((0.59, -1.31, 0.75))         # (59,131,75)
STAIR_TOP, STAIR_MID = (.875, -1.218, -.298), (.875, -2.92, -1.075)
ROUTE = [Vector((.875, -1.52, DECK)), Vector((.875, -1.218, DECK)), Vector((.875, -.60, DECK)),
         Vector((2.60, -.66, DECK)), Vector((3.57, -.65, DECK))]
OPEN_DEG, LATCH_DEG = 105., 62.               # Unreal -105 about +Z == Blender +105 about +Z
AFT_JAMB, FWD_JAMB, HEAD, SILL = .425, 1.33, 1.665, DECK   # 90.5 cm x 195.5 cm clear
CAB_X = (-.92, 1.46)                          # outer skin; lining at -0.86 / 1.40
WALL_IN, WALL_OUT = 1.15, 1.20
CEIL = 1.72
RAMP_FOOT = -3.57
WIN_Z = (.77, 1.55)
FRONT_WIN = (.86, 1.55, .03, .62)
STBD_PANES = [(-.78, -.33), (-.286, .265)]
PORT_PANES = [(-.78, -.33), (-.286, .265), (.31, .75), (.80, 1.29)]


def base(obj):
    return obj.name.split(".")[0]


def centre(obj):
    return obj.matrix_world @ (sum((Vector(v) for v in obj.bound_box), Vector()) / 8.)


def lerp_poly(pts, y):
    y = abs(y)
    for (ya, za), (yb, zb) in zip(pts, pts[1:]):
        if ya - 1e-9 <= y <= yb + 1e-9:
            return za + (zb - za) * (y - ya) / max(yb - ya, 1e-9)
    return pts[-1][1]


def mesh_faces(label, verts, quads, slots, mats, inside_point=None, outward=None, wear=.12, smooth=None):
    """Orient every face away from inside_point(centroid) or along outward(centroid)."""
    faces = []
    for q in quads:
        p = [Vector(verts[i]) for i in q]
        n = Vector()
        for i in range(len(p)):
            n += p[i].cross(p[(i + 1) % len(p)])
        c = sum(p, Vector()) / len(p)
        ref = outward(c) if outward else c - inside_point(c)
        faces.append(tuple(reversed(q)) if n.dot(ref) < 0 else tuple(q))
    return kit.mesh(label, verts, faces, mats, slots, wear, smooth)


def grid(label, cols, rows, point, material, mats, outward, wear=.1, smooth=None):
    verts, index = [], {}
    nrow = len(rows(cols[0]))
    for i, u in enumerate(cols):
        for k, v in enumerate(rows(u)):
            index[i, k] = len(verts)
            verts.append(tuple(point(u, v)))
    quads, slots = [], []
    for i in range(len(cols) - 1):
        for k in range(nrow - 1):
            q = [index[i, k], index[i + 1, k], index[i + 1, k + 1], index[i, k + 1]]
            p = [Vector(verts[j]) for j in q]
            if ((p[2] - p[0]).cross(p[3] - p[1])).length < 1e-9:
                continue
            m = material(.5 * (cols[i] + cols[i + 1]), k)
            if m is None:
                continue
            quads.append(q)
            slots.append(m)
    return mesh_faces(label, verts, quads, slots, mats, outward=lambda c: Vector(outward), wear=wear, smooth=smooth)


def edited_copy(obj, label, cuts, drop):
    """World-space copy with planar cuts; faces for which drop(centre, face) is true are removed."""
    me = obj.data.copy()
    for name in [a.name for a in me.color_attributes]:
        me.color_attributes.remove(me.color_attributes[name])
    if "UVDetail" in me.uv_layers:
        me.uv_layers.remove(me.uv_layers["UVDetail"])
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.transform(obj.matrix_world)
    for co, no in cuts:
        bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=co, plane_no=no)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if drop(f.calc_center_median(), f)], context="FACES")
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(label, me)
    build.objects.link(ob)
    ob["wear"] = obj.get("wear", .12)
    return ob


def sweep(label, points, radius, mat, bend=.05, sides=14, wear=.8):
    """Gloved rail: a filleted polyline swept by a circle, capped at both ends."""
    pts = [Vector(p) for p in points]
    path = [pts[0]]
    for a, b, c in zip(pts, pts[1:], pts[2:]):
        d0, d1 = (b - a).normalized(), (c - b).normalized()
        turn = d0.angle(d1, 0.)
        if turn < 1e-3:
            path.append(b)
            continue
        cut = min(bend * math.tan(turn / 2), (b - a).length * .45, (c - b).length * .45)
        p0, p1 = b - d0 * cut, b + d1 * cut
        for k in range(9):
            t = k / 8
            path.append((1 - t) ** 2 * p0 + 2 * (1 - t) * t * b + t * t * p1)
    path.append(pts[-1])
    tangents = []
    for i in range(len(path)):
        d = path[min(i + 1, len(path) - 1)] - path[max(i - 1, 0)]
        tangents.append(d.normalized())
    ref = Vector((1, 0, 0))
    verts, quads, slots = [], [], []
    u = ref - tangents[0] * ref.dot(tangents[0])
    for i, (p, t) in enumerate(zip(path, tangents)):
        u = (u - t * u.dot(t)).normalized()
        v = t.cross(u)
        for j in range(sides):
            a = math.tau * j / sides
            verts.append(tuple(p + (u * math.cos(a) + v * math.sin(a)) * radius))
    for i in range(len(path) - 1):
        for j in range(sides):
            k = (j + 1) % sides
            quads.append([i * sides + j, i * sides + k, (i + 1) * sides + k, (i + 1) * sides + j])
            slots.append(0)
    quads.append(list(range(sides)))
    quads.append(list(range(len(verts) - sides, len(verts))))
    slots += [0, 0]

    def outward(c):
        best = min(range(len(path)), key=lambda i: (path[i] - c).length)
        d = c - path[best]
        if d.length < radius * .5:
            return -tangents[0] if best < len(path) / 2 else tangents[-1]
        return d
    return mesh_faces(label, verts, quads, slots, [mat], outward=outward, wear=wear, smooth=40)


def box_span(label, lo, hi, mat, bevel=.004, wear=.12):
    lo, hi = Vector(lo), Vector(hi)
    return kit.box(label, (lo + hi) / 2, tuple(hi - lo), mat, bevel, wear)


# ---------------------------------------------------------------------------
# Classify the editable exterior exactly as ExportFlightRig.py does
# ---------------------------------------------------------------------------
gear_parts = {"Landing shoe heel", "Upswept landing sole", "Trunnion block", "Exposed piston",
              "Oleo cylinder", "Dust wiper collar", "Fork cheek", "Axle pin", "Drag stay",
              "Sole drainage rib", "Oleo torque link", "Scissors pivot", "Brake hose", "Crimp fitting"}
steps = {"Step casting", "Grip tread", "Worn nosing", "Polished tread crown"}
replaced = {"Boarding hatch seal", "Entry pressure door", "Door inset glazing", "Door release pocket",
            "Release grip", "Handrail lower return", "Gloved grip", "Handrail upper return",
            "Canopy perimeter bow"}
upper, lower, shell = [], [], []
hull = canopy = nacelle = None
for obj in list(ext.objects):
    name, p = base(obj), centre(obj)
    if name in gear_parts or name in {"Swept equipment wing", "Wing inspection joint", "Wingtip lamp bezel",
                                     "Navigation lens", "Aft exhaust backing", "Rolled nozzle lip", "Liner",
                                     "Fan stator", "Fairing hub"}:
        continue
    if name in steps:
        (lower if p.z < -1.05 else upper).append(obj)
    elif name in {"Threshold bridge", "Threshold knee"}:
        upper.append(obj)
    elif name == "Boarding stringer" or name in replaced:
        continue
    elif name == "Hull • tapered pressure skin":
        hull = obj
    elif name == "Raised observation canopy":
        canopy = obj
    elif name == "Survey shoulder nacelle" and p.y < 0:
        nacelle = obj
    else:
        if name in {"Optics socket", "Lens retaining ring", "Coated survey optic"} and p.y < 0:
            obj.location += Vector((-.12, -.014, 0))    # stays on the nacelle flank, clear of the hatch arc
        if name in {"Instrument cassette gasket", "Replaceable instrument cassette", "Cassette lock"}:
            # The dorsal cabin covers the hull-top bay; the same cassettes ride on its roof.
            obj.location += Vector((1.50, -.15 if obj.location.y > 0 else .15, 1.3955))
        shell.append(obj)
assert hull and canopy and nacelle, "Survey ship sources were renamed"

# ---------------------------------------------------------------------------
# Fuselage: the original skin with a real aperture and the dorsal cabin fairing
# ---------------------------------------------------------------------------
X, Z = Vector((1, 0, 0)), Vector((0, 0, 1))
shell.append(edited_copy(hull, "Hull • crew aperture skin",
                         [((CAB_X[0], 0, 0), X), ((CAB_X[1], 0, 0), X), ((.355, 0, 0), X), ((1.40, 0, 0), X),
                          ((0, 0, -.44), Z)],
                         lambda c, f: (CAB_X[0] < c.x < CAB_X[1] and c.z > .321) or
                                      (.355 < c.x < 1.40 and c.y < -1.0 and -.44 < c.z < .33)))
shell.append(edited_copy(canopy, "Low forward canopy", [((CAB_X[1], 0, 0), X)], lambda c, f: c.x < CAB_X[1]))
pod = edited_copy(nacelle, "Survey shoulder nacelle • trimmed", [((.33, 0, 0), X)], lambda c, f: c.x > .33)
bm = bmesh.new()
bm.from_mesh(pod.data)
rim = [e for e in bm.edges if e.is_boundary and all(abs(v.co.x - .33) < 1e-4 for v in e.verts)]
for f in bmesh.ops.contextual_create(bm, geom=rim)["faces"]:
    f.material_index = 2
bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
bm.to_mesh(pod.data)
bm.free()
shell.append(pod)


def hump_half(L):
    zw = .32 + 1.38 * L
    rise = .18 - .02 * L
    return [(WALL_OUT, .32), (WALL_OUT, zw), (1.12, zw + rise * .40),
            (.84, zw + rise), (.60, zw + rise + .03 * L), (0., zw + rise + .05 * L)]


def ring(x, L, walls=True):
    half = hump_half(L)[0 if walls else 1:]
    breadth = .70 + .30 * L
    pts = [(x, -y*breadth, z) for y, z in half] + [(x, y*breadth, z) for y, z in reversed(half[:-1])]
    return pts


def ramp_lift(x):
    t = min(1., max(0., (x - RAMP_FOOT) / (CAB_X[0] - RAMP_FOOT)))
    return .105 + .895*t*t*(3.-2.*t)


def loft_open(label, rings, mats, slot):
    n = len(rings[0])
    verts = [p for r in rings for p in r]
    quads, slots = [], []
    for i in range(len(rings) - 1):
        for j in range(n - 1):
            q = [i * n + j, i * n + j + 1, (i + 1) * n + j + 1, (i + 1) * n + j]
            p = [Vector(verts[k]) for k in q]
            if ((p[2] - p[0]).cross(p[3] - p[1])).length < 1e-9:
                continue
            quads.append(q)
            slots.append(slot(i, j))
    return mesh_faces(label, verts, quads, slots, mats, inside_point=lambda c: Vector((c.x, 0, .90)),
                      wear=.10, smooth=34)


xs = [RAMP_FOOT + (CAB_X[0] - RAMP_FOOT) * k / 12 for k in range(13)]
shell.append(loft_open("Dorsal cabin aft fairing", [ring(x, ramp_lift(x)) for x in xs], [PAINT, TRIM],
                       lambda i, j: 1 if j in (0, 9) and i < 8 else 0))
def dorsal(x, y, offset=0.):
    L=ramp_lift(x)
    top=sorted(set((p[1],p[2]) for p in ring(x,L) if p[1]>=0.),key=lambda p:(p[0],-p[1]))
    return Vector((x,y,lerp_poly(top,y)+offset))

for side in (-1,1):
    def point(x,y,z=0.): return dorsal(x,side*y,z)
    # Framed radiator cassettes sit flush on the rising afterdeck. Individual
    # blades expose a dark plenum between raised metal leading edges.
    rows=[(-3.18,-2.62,.16,.56),(-2.55,-1.99,.16,.63),(-1.92,-1.32,.17,.66)]
    for xa,xb,ya,yb in rows:
        for pad,high,finish in [(0.,.009,alloy),(.016,.014,TRIM)]:
            vs=[point(x,y,high) for x,y in [(xa+pad,ya+pad),(xb-pad,ya+pad),(xb-pad,yb-pad),(xa+pad,yb-pad)]]
            shell.append(mesh_faces("Afterdeck heat exchanger surround",vs,[(0,1,2,3)],[0],[finish],outward=lambda p:Z))
        for j in range(9):
            x=xa+.048+(xb-xa-.096)*j/8
            a,b=point(x,ya+.042,.025),point(x+.033,yb-.042,.025)
            shell.append(kit.beam("Swept ceramic radiator vane",a,b,.030,.019,steel,.004))
            shell.append(kit.tube("Radiator vane rolled lip",a+Z*.009,b+Z*.009,.0035,alloy,sides=8))
        for x in (xa+.021,xb-.021):
            for y in (ya+.023,yb-.023):
                a=point(x,y,.011);shell.append(kit.tube("Dorsal captive fastener",a,a+Z*.005,.009,chrome,sides=12))
    for y0,thick in ((.727,.070),(.825,.019)):
        xs_l=[-2.72+i*.13 for i in range(16)]
        verts=[point(x,y0+dy+.028*(x+2.72),.005) for x in xs_l for dy in (0.,thick)]
        quads=[(i,i+1,i+3,i+2) for i in range(0,len(verts)-2,2)]
        shell.append(mesh_faces("Oxide service stripe on afterdeck",verts,quads,[0]*len(quads),[ACCENT],outward=lambda p:Z))
xs = [CAB_X[0] + (CAB_X[1] - CAB_X[0]) * k / 6 for k in range(7)]
shell.append(loft_open("Dorsal cabin roof", [ring(x, 1., False) for x in xs], [PAINT], lambda i, j: 0))
for side in (-1., 1.):
    for x in (-.79, -.29, .30, .81, 1.38):
        ys = (.65, .84, 1.12, 1.19)
        profile = [(p[0], p[1]) for p in reversed(hump_half(1.)[1:])]
        path = [Vector((x + .048 * (y - .65), side * y, lerp_poly(profile, y) + .003)) for y in ys]
        for a, b in zip(path, path[1:]):
            shell.append(kit.beam("Crown skin lap", a, b, .012, .007, alloy, .002))
    shell.append(kit.beam("Cabin rain gutter", (-.84, side*1.208, 1.711), (1.41, side*1.208, 1.711),
                          .028, .021, alloy, .005))


def wall(label, side, panes, door, outward_y):
    y = side * WALL_OUT
    cols = sorted({CAB_X[0], CAB_X[1], *[v for p in panes for v in p], *(door or ())})
    rows = [.32, .40, WIN_Z[0], WIN_Z[1], 1.70]

    def material(u, k):
        if door and door[0] < u < door[1]:
            return None
        if k == 0:
            return 1
        if k == 2 and any(a < u < b for a, b in panes):
            return 2
        return 0
    return grid(label, cols, lambda u: rows, lambda u, v: (u, y, v), material, [LaunchModel.SKIN, ACCENT, SMOKED],
                (0, outward_y, 0))


shell.append(wall("Cabin starboard side", -1, STBD_PANES, (.355, 1.40), -1))
shell.append(wall("Cabin port side", 1, PORT_PANES, None, 1))

L1 = hump_half(1.)
ZHI = [(0., L1[5][1]), (.60, L1[4][1]), (L1[3][0], L1[3][1]), (L1[2][0], L1[2][1]), (WALL_OUT, 1.70)]
ZLO_EXT = [(0., .7535), (.5506, .7535), (.7024, .7112), (.775, .50), (1.02, .50), (1.0727, .4473), (1.20, .32)]
ZLO_INT = [(0., .8146), (.544, .8146), (.692, .768), (.775, .512), (1.02, .50), (1.0727, .4473), (1.15, .370)]


def front(label, x, lo, hi, width, mats, outward_x):
    breaks = sorted({p[0] for p in lo + (hi or []) if p[0] <= width} | {FRONT_WIN[2], FRONT_WIN[3], width})
    cols = sorted({-b for b in breaks} | set(breaks))

    def rows(u):
        return [lerp_poly(lo, u), FRONT_WIN[0], FRONT_WIN[1], lerp_poly(hi, u) if hi else CEIL]

    def material(u, k):
        return 1 if k == 1 and FRONT_WIN[2] < abs(u) < FRONT_WIN[3] else 0
    return grid(label, cols, rows, lambda u, v: (x, u, v), material, mats, (outward_x, 0, 0))


shell.append(front("Cabin forward bulkhead", CAB_X[1], ZLO_EXT, ZHI, WALL_OUT, [PAINT, SMOKED], 1))

# Raked observation glazing rises from the low pilot canopy to the standing cabin.
def windscreen(t,u):
    stations=[(0.,1.46,1.910,.77),(.46,1.855,1.136,.965),
              (.60,2.225,.961,.981),(1.,3.115,.040,.800)]
    for a,b in zip(stations,stations[1:]):
        if t<=b[0]:
            f=(t-a[0])/(b[0]-a[0])
            x,z,w=[a[i]+(b[i]-a[i])*f for i in (1,2,3)]
            return Vector((x-.039*t*u*u,w*u,z-(.041+.042*t)*u*u))
for side in (-1,1):
    for a,b,finish in ((.0,.036,steel),(.036,.76,SMOKED),(.76,.80,TRIM),(.80,1.,PAINT)):
        ts=(0.,.18,.46,.60,.78,1.)
        verts=[windscreen(t,side*u) for t in ts for u in (a,b)]
        qs=[(i,i+1,i+3,i+2) for i in range(0,2*(len(ts)-1),2)]
        shell.append(mesh_faces("Stepped forward windscreen",verts,qs,[0,0,1,0,0],[finish,PAINT],outward=lambda p:Vector((1.,0.,1.))))
    for u in (.034,.78,.995):
        for i in range(8):
            a,b=windscreen(i/8,side*u),windscreen((i+1)/8,side*u)
            shell.append(kit.beam("Canopy glazing keeper",a,b,.016,.012,alloy,.003))
    for a,b in ((0.,.18),(.18,.46),(.46,.60),(.60,.78),(.78,1.)):
        top1,top2=windscreen(a,side),windscreen(b,side)
        cheek_foot=lambda v: Vector((v.x,side*(1.193-.18*(v.x-1.46)),min(v.z-.018,.40-.22*(v.x-1.46))))
        vs=[cheek_foot(top1),cheek_foot(top2),top2,top1]
        shell.append(mesh_faces("Canopy cheek cladding",vs,[(0,1,2,3)],[0],[LaunchModel.SKIN],outward=lambda p:Vector((0.,side,0.))))

# Aperture throat, raised seal flange and the fixed half of the piano hinge.
for label, lo, hi, mat in [
        ("Aft door jamb", (.355, -1.236, -.44), (AFT_JAMB, -1.15, 1.70), TRIM),
        ("Forward door jamb", (FWD_JAMB, -1.25, -.44), (1.40, -1.15, 1.70), TRIM),
        ("Hinge-side seal flange", (.350, -1.25, -.44), (.396, -1.236, 1.70), TRIM),
        ("Door head", (AFT_JAMB, -1.25, HEAD), (FWD_JAMB, -1.15, 1.72), TRIM),
        ("Threshold slot flange", (AFT_JAMB, -1.25, -.44), (FWD_JAMB, -1.185, -.365), TRIM),
        ("Pressure sill", (AFT_JAMB, -1.185, -.44), (FWD_JAMB, -1.15, SILL), tread)]:
    shell.append(box_span(label, lo, hi, mat, .003))
KNUCKLES = [(-.25 + i * (1.90 / 7), -.25 + (i + 1) * (1.90 / 7)) for i in range(7)]
for i, (z0, z1) in enumerate(KNUCKLES):
    if i % 2:
        shell.append(kit.tube("Frame hinge knuckle", (HINGE.x, HINGE.y, z0 + .0015), (HINGE.x, HINGE.y, z1 - .0015),
                              .012, alloy, sides=16))
        shell.append(box_span("Frame hinge leaf", (1.338, -1.244, z0 + .01), (1.356, -1.236, z1 - .01), alloy, .001))
# Window frames on the skin and reveals spanning to the lining.
for side, panes in ((-1, STBD_PANES), (1, PORT_PANES)):
    y_out, y_in = side * WALL_OUT, side * WALL_IN
    for a, b in panes:
        for lo, hi in [((a - .025, 0, WIN_Z[0] - .025), (b + .025, 0, WIN_Z[0])),
                       ((a - .025, 0, WIN_Z[1]), (b + .025, 0, WIN_Z[1] + .025)),
                       ((a - .025, 0, WIN_Z[0]), (a, 0, WIN_Z[1])), ((b, 0, WIN_Z[0]), (b + .025, 0, WIN_Z[1]))]:
            ys = sorted((y_out, y_out + side * .008))
            shell.append(box_span("Window frame", (lo[0], ys[0], lo[2]), (hi[0], ys[1], hi[2]), TRIM, .002))
        for lo, hi in [((a, WIN_Z[0] - .012), (b, WIN_Z[0])), ((a, WIN_Z[1]), (b, WIN_Z[1] + .012)),
                       ((a - .012, WIN_Z[0]), (a, WIN_Z[1])), ((b, WIN_Z[0]), (b + .012, WIN_Z[1]))]:
            ys = sorted((y_out, y_in))
            shell.append(box_span("Window reveal", (lo[0], ys[0], lo[1]), (hi[0], ys[1], hi[1]), TRIM, 0))
for s in (-1, 1):
    a, b = (FRONT_WIN[2], FRONT_WIN[3]) if s > 0 else (-FRONT_WIN[3], -FRONT_WIN[2])
    for lo, hi in [((a, FRONT_WIN[0] - .012), (b, FRONT_WIN[0])), ((a, FRONT_WIN[1]), (b, FRONT_WIN[1] + .012)),
                   ((a - .012, FRONT_WIN[0]), (a, FRONT_WIN[1])), ((b, FRONT_WIN[0]), (b + .012, FRONT_WIN[1]))]:
        shell.append(box_span("Forward window reveal", (1.40, lo[0], lo[1]), (CAB_X[1], hi[0], hi[1]), TRIM, 0))
    shell.append(box_span("Forward window frame", (CAB_X[1], a - .025, FRONT_WIN[1]), (CAB_X[1] + .008, b + .025, FRONT_WIN[1] + .025), TRIM, .002))
    shell.append(box_span("Forward window frame", (CAB_X[1], a - .025, FRONT_WIN[0] - .025), (CAB_X[1] + .008, b + .025, FRONT_WIN[0]), TRIM, .002))
for s in (-1, 1):
    shell.append(kit.beam("Roof drip rail", (CAB_X[0], s * 1.05, 1.862), (CAB_X[1], s * 1.05, 1.862), .022, .018, TRIM, .004))
shell.append(kit.beam("Door rain gutter", (.34, -1.262, 1.735), (1.41, -1.262, 1.735), .026, .016, TRIM, .004))

# Original generated lift nozzles from ExportFlightRig.py.
for x in (-1.92, 1.61):
    for y in (-.83, .83):
        shell.append(kit.tube("Lift nozzle recess", (x, y, -.555), (x, y, -.498), .176, "M_Engine_Heat", sides=32))
        shell.append(kit.ring("Lift nozzle collar", (x, y, -.553), (0, 0, 1), .157, .023, alloy, 32))
        shell.append(kit.ring("Ceramic injector", (x, y, -.566), (0, 0, 1), .105, .011, "M_Engine_Heat", 24))
        for i in range(6):
            a = math.tau * i / 6
            shell.append(kit.beam("Lift nozzle vane", (x + .041 * math.cos(a), y + .041 * math.sin(a), -.559),
                                  (x + .142 * math.cos(a + .16), y + .142 * math.sin(a + .16), -.559), .009, .013, steel, .002))

# ---------------------------------------------------------------------------
# Interior: original instruments and seat, cut lining, standing deck and cabin lining
# ---------------------------------------------------------------------------
SEAT={"Seat pan","Pilot back","Head support","Harness keeper"}
interior,seat_parts=[],[]
offset=Vector(LaunchModel.DESIGN["pilotOffset"])
for obj in list(ckp.objects):
    if base(obj) in SEAT:
        obj.matrix_world=Matrix.Translation(offset)@obj.matrix_world
        interior.append(obj)
        seat_parts.append(obj)

# One continuous pressure deck leads from the side door to the pilot's starboard shoulder.
interior.append(box_span("Pressure cabin deck",(-.86,-1.149,DECK-.065),(3.70,1.06,DECK),tread,.012))
interior.append(box_span("Recessed right seat approach",(3.70,-.95,DECK-.065),(4.51,-.30,DECK),tread,.010))
interior.append(box_span("Pilot footwell",(3.70,-.31,DECK-.065),(5.12,.73,DECK),lining,.012))
interior.append(box_span("Aft pressure bulkhead",(-.91,-1.15,DECK),(-.86,1.14,1.74),lining,.014))
import CabinFitout
CabinFitout.build(kit,interior,DECK)
for side in (-1.,1.):
    strips=[(-.86,.355),(1.40,3.29)] if side<0 else [(-.86,3.29)]
    for xa,xb in strips:
        ys=sorted((side*1.113,side*1.175))
        interior.append(box_span("Crown to wall pressure seal",(xa,ys[0],1.664),(xb,ys[1],1.750),"M_Cabin_ServiceEnamel",.006))
        for z0,z1,finish in [(DECK,.08,lining),(.08,.62,"M_Cabin_ServiceEnamel"),(.62,1.21,"M_Cabin_ServiceEnamel"),(1.21,1.68,"M_Cabin_ServiceEnamel")]:
            ys=sorted((side*1.148,side*1.175))
            interior.append(box_span("Removable pressure lining",(xa,ys[0],z0),(xb,ys[1],z1),finish,.009))
    for x in (-.61,1.72,2.59,3.14):
        interior.append(kit.beam("Roll-frame upright",(x,side*1.135,DECK+.02),(x,side*1.135,1.685),.035,.032,steel,.005))
for x in (-.64,.23,1.50,2.49,3.10):
    interior.append(kit.beam("Cabin crown frame",(x,-1.137,1.702),(x,1.137,1.702),.043,.036,steel,.008))
interior.append(box_span("Aft lining overhead",(-.86,-1.15,1.735),(3.19,1.15,1.762),"M_Cabin_ServiceEnamel",.004))
interior.append(kit.tube("Boarding grab rail",(.33,-1.10,.62),(.33,-1.10,1.42),.016,yellow))
for z in (.62,1.42):interior.append(kit.tube("Rail standoff",(.33,-1.10,z),(.33,-1.15,z),.013,alloy))
for n in range(9):
    x=-.50+n*.439
    interior.append(kit.beam("Deck joint", (x,-1.13,DECK+.001),(x,1.04,DECK+.001),.007,.004,steel,.001))
# ---------------------------------------------------------------------------
# Hatch (pivot at the hinge) and two-faced latch handle (pivot at the spindle)
# ---------------------------------------------------------------------------
kit.source = collection("Crew hatch build")
hatch_parts, handle_parts = [], []
# The lower roll lands into the threshold seal and clears the boarding platform as the leaf swings.
DZ = (-.289, 1.70)

def hx(u):
    return HINGE.x+u

def rounded_seal(x0,x1,z0,z1,y,r):
    points=[]
    for x,z,angle in ((x1-r,z1-r,0),(x0+r,z1-r,90),(x0+r,z0+r,180),(x1-r,z0+r,270)):
        for j in range(6):
            a=math.radians(angle+j*18)
            points.append((x+r*math.cos(a),y,z+r*math.sin(a)))
    return points+[points[0]]

# The inner pressing and exterior skin roll around the door corners. The edge
# retreats at the hinges to clear the fixed aperture when the leaf first moves.
rings=[rounded_seal(hx(-.98),hx(u),*DZ,HINGE.y+v,.084)[:-1]
       for u,v in ((-.024,-.060),(-.016,-.028),(-.016,-.003))]
verts=[p for ring in rings for p in ring]
n=len(rings[0])
faces=[list(reversed(range(n))),list(range(2*n,3*n))]
for j in range(2):
    for i in range(n):
        k=(i+1)%n
        faces.append((j*n+i,j*n+k,(j+1)*n+k,(j+1)*n+i))
hatch_parts.append(mesh_faces("Rolled pressure door leaf",verts,faces,[0,1]+[2]*(2*n),
                    [LaunchModel.SKIN,"M_Pod_Fairing",TRIM],
                    inside_point=lambda c: Vector((hx(-.5),HINGE.y-.03,.70)),wear=.28))
for z in (.25, 1.55):
    hatch_parts.append(box_span("Hatch inner stiffener", (hx(-.89), HINGE.y - .003, z - .03), (hx(-.04), HINGE.y + .012, z + .03), steel, .004))
for i, (z0, z1) in enumerate(KNUCKLES):
    if not i % 2:
        hatch_parts.append(kit.tube("Hatch hinge knuckle", (HINGE.x, HINGE.y, z0 + .0015), (HINGE.x, HINGE.y, z1 - .0015),
                                    .012, alloy, sides=16))
        hatch_parts.append(box_span("Hatch hinge leaf", (hx(-.020), HINGE.y - .011, z0 + .01), (hx(-.006), HINGE.y - .004, z1 - .01), alloy, .001))
hatch_parts.append(kit.tube("Outer latch rosette", (HANDLE.x, HANDLE.y - .008, HANDLE.z), (HANDLE.x, HANDLE.y, HANDLE.z), .034, TRIM, sides=28))
hatch_parts.append(kit.tube("Inner latch rosette", (HANDLE.x, HINGE.y - .003, HANDLE.z), (HANDLE.x, HINGE.y + .007, HANDLE.z), .034, TRIM, sides=28))

handle_parts.append(kit.tube("Latch spindle", (HANDLE.x, -1.348, HANDLE.z), (HANDLE.x, -1.178, HANDLE.z), .009, chrome, sides=16))
for yl, sign in ((-1.335, -1), (-1.19, 1)):
    handle_parts.append(kit.tube("Lever hub", (HANDLE.x, yl - .012, HANDLE.z), (HANDLE.x, yl + .012, HANDLE.z), .021, alloy, sides=20))
    handle_parts.append(kit.beam("Amber latch lever", (HANDLE.x, yl, HANDLE.z), (HANDLE.x + .125, yl + sign * .006, HANDLE.z),
                                 .022, .030, yellow, .008, .8))
    handle_parts.append(kit.tube("Gloved lever grip", (HANDLE.x + .095, yl + sign * .006, HANDLE.z), (HANDLE.x + .158, yl + sign * .012, HANDLE.z),
                                 .019, yellow, end_radius=.022, sides=18, wear=.9))
    for j in range(6):
        handle_parts.append(kit.ring("Latch grip bead",(HANDLE.x+.102+.009*j,yl+sign*(.0067+.00086*j),HANDLE.z),
                                    (1,.095*sign,0),.0195+.00043*j,.00145,yellow,24))
    for i in range(4):
        y=HANDLE.y-.008 if sign<0 else HINGE.y+.007
        p=Vector((HANDLE.x+.026*math.cos(i*math.pi/2),y,HANDLE.z+.026*math.sin(i*math.pi/2)))
        hatch_parts.append(kit.tube("Latch plate stud",p,p+Vector((0,sign*.003,0)),.004,alloy,sides=8))

# ---------------------------------------------------------------------------
# Stairs: original steps and pivots, trimmed stringer heads and one connected gloved rail
# ---------------------------------------------------------------------------
kit.source = collection("Crew stair build")
stair=LaunchModel.DESIGN["stair"]
mid,top=tuple(stair["middle"]),tuple(stair["top"])
# Each flight pivots as one at its hinge. All dimensions refer to finished tread surfaces.
upper,lower=[],[]
RAIL_X=stair["railX"]
going=(stair["lastY"]-stair["firstY"])/6.
def z_rail(y):
    return stair["firstZ"]+.85+(y-stair["firstY"])*stair["rise"]/going
treads=[(.875,stair["firstY"]+i*going,stair["firstZ"]+i*stair["rise"]) for i in range(7)]
for i,(x,y,z) in enumerate(treads):
    flight=lower if i<3 else upper
    half_w=stair["width"]/2.;half_d=stair["depth"]/2.
    for k in range(6):
        yy=y-half_d+.029+k*(2*half_d-.058)/5
        flight.append(box_span("Tread serrated bar",(x-half_w,yy-.022,z-.028),(x+half_w,yy+.022,z),tread,.005))
        flight.append(box_span("Tread traction ridge",(x-half_w+.018,yy-.012,z-.002),(x+half_w-.018,yy-.005,z+.002),alloy,.001))
    for side in (-1.,1.):
        xx=x+side*(half_w-.018)
        flight.append(box_span("Pressed stair side bracket",(xx-.018,y-half_d,z-.052),(xx+.018,y+half_d,z-.001),alloy,.006))
        for yy in (y-half_d+.023,y+half_d-.023):
            flight.append(kit.tube("Riser attachment",(xx+side*.017,yy,z-.023),(xx+side*.024,yy,z-.023),.011,steel,sides=10))
    flight.append(kit.beam("Rolled tread nosing",(x-half_w,y-half_d,z-.027),(x+half_w,y-half_d,z-.027),.038,.042,alloy,.008))
    # The pressed return below each nosing is expanded metal. Its diamond openings
    # transmit light between the stringers and let grit fall through the staircase.
    vv=[];ff=[]
    cells=13
    pitch=(2*half_w-.076)/cells
    for row in range(3):
        for col in range(cells):
            cx=x-half_w+.038+(col+.5)*pitch
            cz=z-.045-(row+.5)*.042
            for rx,rz,dy in ((pitch*.50,.021,.0),(pitch*.36,.012,-.006)):
                vv.extend([(cx+rx,y-half_d+dy,cz),(cx,y-half_d+dy,cz+rz),
                           (cx-rx,y-half_d+dy,cz),(cx,y-half_d+dy,cz-rz)])
            n=len(vv)-8
            for j in range(4):
                k=(j+1)%4
                ff.append((n+j,n+k,n+4+k,n+4+j))
            if col:
                left=n-8
                ff.extend([(left,n+1,left+1),(left+3,n+3,left)])
    flight.append(kit.mesh("Expanded-metal riser",vv,ff,[tread],wear=.36,smooth=28))
    flight.append(kit.beam("Riser lower hem",(x-half_w+.014,y-half_d,z-.172),(x+half_w-.014,y-half_d,z-.172),.020,.022,alloy,.003))
for xx in (.405,1.345):
    a=(xx,-4.24,-2.11);hinge=(xx,mid[1],mid[2]-.062);b=(xx,-1.59,-.393)
    for flight,q,r in [(lower,a,hinge),(upper,hinge,b)]:
        flight.append(kit.beam("Stair stringer",q,r,.065,.096,alloy,.012))
    upper.append(kit.tube("Stair knuckle bush",(xx-.051,mid[1],mid[2]),(xx+.051,mid[1],mid[2]),.070,steel,sides=28))
    lower.append(kit.tube("Stair knuckle spindle",(xx-.060,mid[1],mid[2]),(xx+.060,mid[1],mid[2]),.033,alloy,sides=24))
for xx in (.405,1.345):
    lower.append(kit.box("Stair ground shoe",(xx,-4.24,-2.167),(.145,.255,.066),rubber,.018))
    lower.append(kit.tube("Adjustable shoe stem",(xx,-4.24,-2.141),(xx,-4.24,-2.082),.033,alloy,sides=16))
for yy in (-4.13,-3.38,-2.71,-2.37):
    flight=lower if yy<mid[1] else upper
    z=z_rail(yy)
    flight.append(kit.tube("Boarding stanchion",(RAIL_X,yy,z-.88),(RAIL_X,yy,z-.018),.021,yellow,sides=20))
    flight.append(kit.tube("Rail socket",(RAIL_X,yy,z-.88),(RAIL_X,yy,z-.805),.032,alloy,end_radius=.027,sides=24))
    flight.append(kit.ring("Post seal",(RAIL_X,yy,z-.806),(0,0,1),.024,.003,steel,24))
    flight.append(kit.beam("Handrail foot bracket",(RAIL_X,yy,z-.88),(.405,yy,z-.88),.045,.042,alloy,.006))
for flight,y0,y1 in ((lower,-4.13,mid[1]-.005),(upper,mid[1]+.005,-2.35)):
    flight.append(sweep("Yellow handrail",[(RAIL_X,y0,z_rail(y0)),(RAIL_X,y1,z_rail(y1))],.026,yellow))
# Turn the tube down outside the pressure door's swept volume.
rail_end=z_rail(-2.35)
upper.append(sweep("Handrail top return",[(RAIL_X,-2.35,rail_end),(RAIL_X,-2.326,rail_end+.012),
                                         (RAIL_X,-2.308,rail_end+.008),(RAIL_X,-2.300,rail_end-.012),
                                         (RAIL_X,-2.300,rail_end-.085)],.026,yellow))
upper.append(kit.tube("Splice collar",(RAIL_X,mid[1]+.005,z_rail(mid[1]+.005)),(RAIL_X,mid[1]+.054,z_rail(mid[1]+.054)),.032,alloy,sides=20))
# The forward extension supports the operator throughout the hatch sweep.
upper.append(box_span("Hinged threshold bridge",(.435,-1.329,-.340),(1.315,-1.189,-.300),tread,.006))
upper.append(box_span("Boarding landing plate",(.39,-1.948,-.338),(2.04,-1.33,-.294),tread,.011))
for xx in (.425,.91,1.42,1.98):
    upper.append(kit.beam("Landing underside pressed rib",(xx,-1.91,-.338),(xx,-1.352,-.338),.027,.037,alloy,.005))
for j in range(14):
    xx=.414+j*.115
    upper.append(kit.beam("Landing skid insert",(xx,-1.91,-.295),(xx+.069,-1.48,-.295),.019,.006,steel,.002))
# A fixed threshold seal meets the inner bevel of the closed door; the leaf clears the upper treads.
shell.append(box_span("Threshold compression bulb",(.432,-1.187,-.298),(1.315,-1.156,-.287),rubber,.004))
hatch_parts.append(sweep("Cabin haul strap",[(1.11,HINGE.y+.011,.87),(1.11,HINGE.y+.098,.85),
           (1.18,HINGE.y+.142,.83),(1.255,HINGE.y+.100,.85),(1.255,HINGE.y+.011,.87)],.014,rubber))
for x in (1.11,1.255):
    hatch_parts.append(box_span("Haul strap lug",(x-.025,HINGE.y+.003,.84),(x+.025,HINGE.y+.024,.90),alloy,.004))

# Recessed pressed-metal panels and a continuous rounded gasket show on the inner door face.
hatch_parts.append(sweep("Hatch perimeter rubber bead",rounded_seal(.447,1.257,-.216,1.590,-1.243,.085),.011,rubber))
for z0,z1 in [(-.154,.54),(.96,1.53)]:
    panel=rounded_seal(.48,1.218,z0,z1,-1.230,.076)
    hatch_parts.append(sweep("Door inner pressing bead",panel,.015,alloy))
    for x in (.47,1.238):
        for z in (z0+.074,z1-.074):
            hatch_parts.append(kit.tube("Hatch liner fastener",(x,-1.235,z),(x,-1.224,z),.012,alloy,sides=12))
# Tailored seat bolster covers wrap the real forward seat and its head restraint.
for side in (-1.,1.):
    interior.append(kit.box("Seat side bolster",(3.847,side*.246,.936),(.149,.084,.46),"M_Seat_Fabric",.037))
    interior.append(kit.tube("Seat shoulder web keeper",(3.783,side*.155,1.19),(3.834,side*.155,1.19),.032,steel,sides=24))
for j in range(5):
    interior.append(kit.box("Seat-back cushion rib",(3.888,0.,.746+j*.080),(.041,.368,.061),"M_Seat_Fabric",.019))
# The bulkhead behind the boarding vestibule is visible through the open door.
for y0,y1 in ((-.99,-.51),(-.48,.01),(.045,.53),(.565,1.04)):
    for z0,z1 in ((-.18,.34),(.375,.90),(.935,1.49)):
        # Fitted canvas pockets bulge between their stitched edges and panel pins.
        ny,nz=9,10
        pts=[]
        for iz in range(nz):
            v=iz/(nz-1)
            for iy in range(ny):
                u=iy/(ny-1)
                bulge=(math.sin(math.pi*u)*math.sin(math.pi*v))**.8
                pts.append((-.830+.024*bulge,y0+u*(y1-y0),z0+v*(z1-z0)))
        faces=[(iz*ny+iy,iz*ny+iy+1,(iz+1)*ny+iy+1,(iz+1)*ny+iy)
               for iz in range(nz-1) for iy in range(ny-1)]
        interior.append(kit.mesh("Quilted insulation blanket",pts,faces,["M_Airlock_Insulation"],smooth=48))
        for yy in (y0+.035,y1-.035):
            for zz in (z0+.038,z1-.038):
                interior.append(kit.tube("Blanket lift-the-dot stud",(-.833,yy,zz),(-.820,yy,zz),.0085,steel,sides=10))
        for yy in (y0+.018,y1-.018):
            interior.append(kit.beam("Blanket binding welt",(-.825,yy,z0+.018),(-.825,yy,z1-.018),.009,.009,rubber,.002))
    interior.append(kit.tube("Vertically routed cabin conduit",(-.803,y0,DECK+.13),(-.803,y0,1.62),.016,steel,sides=16))
    for zz in (.16,.71,1.32):
        interior.append(kit.ring("Bonded conduit clamp",(-.803,y0,zz),(0,0,1),.016,.004,alloy,16))
for yy in (.05,.56,1.00):
    interior.append(kit.box("Amber berth step lamp",(-.797,yy,1.52),(.075,.27,.046),lens,.008))
moving_controls=LaunchModel.build(kit,shell,interior,hatch_parts)
# Move the pressure-door hinge to the aft jamb. Reflect mesh winding in its own local
# frame so the exported normals and the two-sided operator controls remain consistent.
reflection=Matrix.Translation((1.75,0.,0.))@Matrix.Diagonal((-1.,1.,1.,1.))
bpy.context.view_layer.update()
for obj in hatch_parts+handle_parts+[o for o in shell if "frame hinge" in o.name.lower()]:
    local=obj.matrix_world.inverted()@reflection@obj.matrix_world
    obj.data=obj.data.copy()
    obj.data.transform(local)
    obj.data.flip_normals()
    obj.data.update()
HINGE=reflection@HINGE
HANDLE=reflection@HANDLE
kit.export("CrewFuselage", shell,LaunchModel.collision(kit))
kit.export("CrewInterior", interior)
for name,(pivot,parts) in moving_controls.items():
    kit.export(name,parts,pivot=tuple(pivot))
kit.export("CrewHatch", hatch_parts, pivot=tuple(HINGE))
kit.export("CrewHandle", handle_parts, pivot=tuple(HANDLE))
rail_parts=("Boarding stanchion","Yellow handrail","Handrail top return","Splice collar","Rail socket","Post seal")
for name,railname,pieces,hinge,y in (("CrewStairHead","CrewUpperRail",upper,top,-2.37),
                                    ("CrewStairFoot","CrewLowerRail",lower,mid,mid[1])):
    rail=[o for o in pieces if base(o) in rail_parts]
    kit.export(name,[o for o in pieces if o not in rail],pivot=hinge)
    kit.export(railname,rail,pivot=(RAIL_X,y,z_rail(y)-.88))
(out / "Components.json").write_text(json.dumps(kit.exports, indent=2) + "\n")

gear_folder=out.parent/"FlightMechanisms"
rig_manifest=json.loads((gear_folder/"Components.json").read_text())
kit.material(LaunchModel.LandingGear.PAINT,(.59,.50,.39),.56,metal=.28,tile=None)
kit.source=collection("Survey launch landing gear")
kit.root=gear_folder
deployed_legs=[]
for name,pivot,ankle in LaunchModel.LandingGear.stations():
    strut,shoe,pad=LaunchModel.LandingGear.build_leg(kit,pivot,ankle,separate_pad=True)
    deployed_legs.extend(strut+shoe+pad)
    for suffix,pieces in (("Leg",strut),("Shoe",shoe),("Pad",pad)):
        kit.export(name+suffix,pieces,pivot=tuple(ankle if suffix=="Pad" else pivot))
        rig_manifest[name+suffix]=kit.exports.pop(name+suffix)
kit.root=out
(gear_folder/"Components.json").write_text(json.dumps(rig_manifest,indent=2)+"\n")

# ---------------------------------------------------------------------------
# Clearance checks in the assembled pose (stairs deployed, hatch open, lever latched open)
# ---------------------------------------------------------------------------
graph = bpy.context.evaluated_depsgraph_get()


def tris(objs, M=Matrix()):
    V, F, owner, mats = [], [], [], []
    base_index = 0
    for o in objs:
        ev = o.evaluated_get(graph)
        me = ev.to_mesh()
        me.calc_loop_triangles()
        co = np.empty(len(me.vertices) * 3)
        me.vertices.foreach_get("co", co)
        A = np.array(M @ o.matrix_world)
        co = co.reshape(-1, 3) @ A[:3, :3].T + A[:3, 3]
        t = np.empty(len(me.loop_triangles) * 3, int)
        me.loop_triangles.foreach_get("vertices", t)
        mi = np.empty(len(me.loop_triangles), int)
        me.loop_triangles.foreach_get("material_index", mi)
        V.append(co)
        F.append(t.reshape(-1, 3) + base_index)
        owner += [o.name] * len(me.loop_triangles)
        mats += [me.materials[i].name if me.materials else "" for i in mi]
        base_index += len(co)
        ev.to_mesh_clear()
    return np.concatenate(V), np.concatenate(F), owner, mats


def door_matrix(deg):
    return Matrix.Translation(HINGE) @ Matrix.Rotation(math.radians(-deg), 4, "Z") @ Matrix.Translation(-HINGE)


def lever_matrix(deg):
    return Matrix.Translation(HANDLE) @ Matrix.Rotation(math.radians(-deg), 4, "Y") @ Matrix.Translation(-HANDLE)


def box_hits(geom, centre, axes, half):
    V, F, owner, _ = geom
    P = (V - centre) @ axes.T
    T = P[F]
    keep = np.all(T.max(1) >= -half, 1) & np.all(T.min(1) <= half, 1)
    idx = np.nonzero(keep)[0]
    T = T[keep]
    if not len(T):
        return set()
    e = [T[:, 1] - T[:, 0], T[:, 2] - T[:, 1], T[:, 0] - T[:, 2]]
    sep = np.zeros(len(T), bool)
    tests = [np.cross(e[0], e[1])]
    for i in range(3):
        unit = np.zeros_like(e[0])
        unit[:, i] = 1
        tests += [np.cross(unit, ej) for ej in e]
    for a in tests:
        p = np.einsum("mij,mj->mi", T, a)
        r = np.abs(a) @ half
        sep |= (p.min(1) > r + 1e-9) | (p.max(1) < -r - 1e-9)
    return {owner[i] for i in idx[~sep]}


def segment_box(a, b, half_width, z0, z1, extend):
    d = (b - a)
    d.z = 0
    length = d.length
    d.normalize()
    side = Z.cross(d)
    c = (a + b) / 2
    c.z = (z0 + z1) / 2
    axes = np.array([tuple(d), tuple(side), (0, 0, 1)])
    half = np.array([length / 2 + extend - .001, half_width - .001, (z1 - z0) / 2 - .001])
    return np.array(tuple(c)), axes, half


fuselage_g = tris(shell)
interior_g = tris([o for o in interior if o not in seat_parts])
seat_g = tris(seat_parts)
stairs_g = tris(upper + lower)
gear_g = tris(deployed_legs)
hatch_open = tris(hatch_parts, door_matrix(OPEN_DEG))
handle_open = tris(handle_parts, door_matrix(OPEN_DEG) @ lever_matrix(LATCH_DEG))
scene_sets = {"fuselage": fuselage_g, "interior": interior_g, "stairs": stairs_g, "gear": gear_g, "hatch": hatch_open, "handle": handle_open}
report = {"route_ue_cm": [[round(p.x * 100, 1), round(-p.y * 100, 1), round(p.z * 100, 1)] for p in ROUTE], "checks": {}}
legs = []
for i, (a, b) in enumerate(zip(ROUTE, ROUTE[1:])):
    hits = {}
    for label, (hw, z0, z1, ext_) in {"body_r30_knee_to_195": (.30, DECK + .30, DECK + 1.95, .30),
                                      "feet_strip_r3": (.03, DECK + .005, DECK + .30, .0)}.items():
        c, ax, half = segment_box(a, b, hw, z0, z1, ext_)
        found = {k: sorted(box_hits(g, c, ax, half)) for k, g in scene_sets.items()}
        if label.startswith("body") and i < len(ROUTE) - 2:
            found["seat"] = sorted(box_hits(seat_g, c, ax, half))
        if label.startswith("feet"):
            found["seat"] = sorted(box_hits(seat_g, c, ax, half))
        hits[label] = {k: v for k, v in found.items() if v}
    legs.append({"from": i, "to": i + 1, "clips": hits})
report["checks"]["route"] = legs
c = np.array(((AFT_JAMB + 1.325) / 2, -1.20, (DECK + .005 + DECK + 1.95) / 2))
half = np.array([(1.325 - AFT_JAMB) / 2 - .001, .10, (1.95 - .005) / 2 - .001])
report["checks"]["aperture_90x195"] = {k: sorted(box_hits(g, c, np.eye(3), half)) for k, g in scene_sets.items()
                                       if box_hits(g, c, np.eye(3), half)}
report["checks"]["aperture_clear_m"] = [round(FWD_JAMB - AFT_JAMB, 3), round(HEAD - SILL, 3)]


def bvh(g):
    V, F = g[0], g[1]
    return BVHTree.FromPolygons([tuple(v) for v in V], [tuple(f) for f in F]), g[2]


static = {k: bvh(g) for k, g in (("fuselage", fuselage_g), ("stairs", stairs_g), ("gear", gear_g))}
sweep_hits = {}
for deg in range(0, int(OPEN_DEG) + 1, 3):
    moving = [bvh(tris(hatch_parts, door_matrix(deg))), bvh(tris(handle_parts, door_matrix(deg) @ lever_matrix(LATCH_DEG if deg else 0.)))]
    for (tree, owners), mname in zip(moving, ("hatch", "handle")):
        for sname, (stree, sowners) in static.items():
            pairs = tree.overlap(stree)
            if pairs:
                names = sorted({(owners[p], sowners[q]) for p, q in pairs})
                sweep_hits.setdefault(f"{deg:03d}", []).extend([f"{mname}:{a}x{b}" for a, b in names[:6]])
report["checks"]["hatch_swing_0_to_105"] = sweep_hits or "clear"
def stance_step(a,b,t):
    f=min(1.,max(0.,(t-a)/(b-a)))
    return f*f*(3.-2.*f)
stance_gap=10.
for i in range(101):
    t=i/100.
    phase=stance_step(0.,.42,t)*(1.-stance_step(.43,.92,t))
    person=Vector((.875+.85*phase,-1.66-.06*phase,0.))
    m=door_matrix(OPEN_DEG*stance_step(.26,1.,t)).inverted()
    local=m@person-HINGE
    # Horizontal separation to the skin, including external edge reinforcement.
    u=min(.98,max(.016,local.x)); v=min(.012,max(-.070,local.y))
    stance_gap=min(stance_gap,math.hypot(local.x-u,local.y-v)-.29)
report["checks"]["minimum_exterior_operator_clearance_cm"]=round(stance_gap*100,2)
latch_hits = {}
for deg in range(0, int(LATCH_DEG) + 1, 4):
    tree, owners = bvh(tris(handle_parts, lever_matrix(deg)))
    for sname, (stree, sowners) in static.items():
        pairs = tree.overlap(stree)
        if pairs:
            latch_hits[f"{deg:02d}"] = sorted({f"{owners[p]}x{sowners[q]}" for p, q in pairs})[:6]
report["checks"]["closed_latch_0_to_62"] = latch_hits or "clear"
tree_rails, rail_owners = bvh(stairs_g)
tree_fus, fus_owners = static["fuselage"]
report["checks"]["deployed_stairs_vs_fuselage"] = sorted({f"{rail_owners[p]}x{fus_owners[q]}" for p, q in tree_rails.overlap(tree_fus)}) or "clear"
ceiling = [tuple(a.lerp(b, k / 10)) for a, b in zip(ROUTE[1:], ROUTE[2:]) for k in range(11)]
ceil_tree = BVHTree.FromPolygons([tuple(v) for v in np.concatenate([fuselage_g[0], interior_g[0]])],
                                 [tuple(f) for f in np.concatenate([fuselage_g[1], interior_g[1] + len(fuselage_g[0])])])
heads = []
for p in ceiling:
    hit = ceil_tree.ray_cast(Vector(p) + Vector((0, 0, .5)), Z, 5.)
    heads.append(round((hit[0].z - DECK) * 100, 1) if hit[0] else None)
report["checks"]["head_room_cm_above_deck_along_aisle"] = {"min": min(h for h in heads if h), "samples": heads}
dial_gap = []
for o in interior:
    if base(o) in {"Turned instrument bezel", "Padded anti-glare brow", "Cast instrument housing", "Removable instrument fascia"} and centre(o).y < 0:
        g = tris([o])
        dial_gap.append((base(o), round(float(np.min(np.abs(g[0][:, 1] + .60))) * 100, 1)))
report["checks"]["starboard_desk_lateral_gap_to_aisle_line_cm"] = dial_gap

railed_treads=[t for t in treads if t[1]<=-2.35]
report["grip_path_ue_cm"] = [[RAIL_X * 100, round(-t[1] * 100, 1), round((t[2] + .85) * 100, 1)] for t in railed_treads]
report["grip_height_above_tread_cm"] = [round((z_rail(t[1]) - t[2]) * 100, 1) for t in railed_treads]
seat_dist = float(np.min(np.linalg.norm(seat_g[0][:, :2] - np.array((ROUTE[-1].x, ROUTE[-1].y)), axis=1)))
report["checks"]["seat_nearest_to_standing_point_cm"] = round(seat_dist * 100, 1)
from PressureShell import sample as section_at
glazing=LaunchModel.DESIGN["foreGlass"]
crown=sorted(glazing[i] for i in (0,1,2,3,4,5))
base_glass=sorted(glazing[i] for i in (0,8,7,6,5))
checked_frames=("Windscreen inner jamb","Outer windscreen post","Windscreen crown header","Inner post extension",
                "Header corner bracket","Header corner fishplate","Formed canopy roof side rail","Combiner polished edge")
roof_gap=10.
for part in interior:
    if not part.name.startswith(checked_frames):continue
    for vert in part.data.vertices:
        point=part.matrix_world@vert.co
        yu,zu=section_at(crown,point.x);yl,zl=section_at(base_glass,point.x)
        y,edge=abs(point.y),abs(yu)
        top=zu+.106*(1.-y/edge) if y<=edge else zu+(zl-zu)*(y-edge)/max(.01,abs(yl)-edge)
        roof_gap=min(roof_gap,top-point.z)
report["checks"]["minimum_frame_clearance_below_outer_canopy_cm"]=round(100*roof_gap,2)
# Sweep the actual exported column through both stops. Include the grip and crown in the height test.
stick_pivot,stick_parts=moving_controls["CrewStick"]
fixed=[o for o in interior if o.name.startswith(("Control pedestal","Gimbal mounting plate","Moulded concertina boot"))]
base_tree,_=bvh(tris(fixed))
travel=[]
for pitch in (-13.,0.,13.):
    for roll in (-16.,0.,16.):
        R=Matrix.Rotation(math.radians(pitch),4,"Y")@Matrix.Rotation(math.radians(roll),4,"X")
        around=Matrix.Translation(stick_pivot)@R@Matrix.Translation(-stick_pivot)
        shape=tris(stick_parts,around)
        assembly,_=bvh(shape)
        spans=np.sort(shape[0][shape[1]][:,:,2],axis=1)[:,[0,2]]
        top=stick_pivot.z
        gap=0.
        for low,high in sorted(spans.tolist()):
            if high<top:continue
            gap=max(gap,low-top)
            top=max(top,high)
        joins=len(base_tree.overlap(assembly))
        travel.append(dict(pitch=pitch,roll=roll,axial_gap_mm=round(gap*1000,2),base_intersections=joins))
        if gap>.0007 or not joins:raise ValueError(f"Disconnected control column: {travel[-1]}")
report["checks"]["control_column_travel"]=travel
def structural_shells(prefix):
    return [bvh(tris([obj]))[0] for obj in interior if base(obj)==prefix]

support_checks={}
for source,support in (("Pilot seat track","Track anchoring flange"),("Track anchoring flange","Seat rail load bearing tunnel"),
                       ("Seat rail load bearing tunnel","Pressure cabin deck"),("Pilot side console casting","Console lower equipment cabinet"),
                       ("Console lower equipment cabinet","Pilot footwell"),("Heel pan","Pedal tray crossmember"),
                       ("Control pedestal","Control pedestal base shoe")):
    beams,mounts=structural_shells(source),structural_shells(support)
    # The starboard cabinet sits on the separate approach section of the pressure deck.
    if support=="Pilot footwell":mounts+=structural_shells("Recessed right seat approach")
    joined=[any(beam.overlap(mount) for mount in mounts) for beam in beams]
    if not joined or not all(joined):raise ValueError(f"Open structural joint: {source} to {support} {joined}")
    support_checks[source+" to "+support]=len(joined)
report["checks"]["pilot_station_structural_contacts"]=support_checks
(out / "Clearance.json").write_text(json.dumps(report, indent=2) + "\n")
if sweep_hits:raise ValueError(f"Pressure hatch sweep intersects fixed geometry: {sweep_hits}")
for leg in legs:
    if any(leg["clips"].values()):raise ValueError(f"Crew walking envelope intersects geometry: {leg}")
if roof_gap<-.001:raise ValueError(f"Forward cockpit frame breaks through the outer canopy by {-roof_gap*100:.2f} cm")

# ---------------------------------------------------------------------------
# Inspection renders: assembled pose, both sides, cut-through sections and the pilot sightline
# ---------------------------------------------------------------------------
review = collection("Assembled review")


def baked(label, objs, M=Matrix(), cut=None):
    V, F, _, mats = tris(objs, M)
    me = bpy.data.meshes.new(label)
    me.from_pydata([tuple(v) for v in V], [], [tuple(f) for f in F])
    names = sorted(set(mats))
    for nme in names:
        me.materials.append(bpy.data.materials[nme])
    me.polygons.foreach_set("material_index", [names.index(m) for m in mats])
    me.update()
    if cut:
        bm = bmesh.new()
        bm.from_mesh(me)
        for co, no in cut:
            bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=co, plane_no=no, clear_outer=True)
        bm.to_mesh(me)
        bm.free()
    ob = bpy.data.objects.new(label, me)
    review.objects.link(ob)
    return ob


if "--no-previews" not in ARGS:
    for c in bpy.data.collections:
        c.hide_render = True
    review.hide_render = False
    legs_src = deployed_legs
    route_mat = bpy.data.materials.new("Review route")
    route_mat.diffuse_color = (.9, .05, .02, 1)
    groups = {"shell": (shell, Matrix()), "interior": (interior+[p for pivot,parts in moving_controls.values() for p in parts], Matrix()), "stairs": (upper + lower, Matrix()),
              "gear": (legs_src, Matrix()), "hatch": (hatch_parts, door_matrix(OPEN_DEG)),
              "handle": (handle_parts, door_matrix(OPEN_DEG) @ lever_matrix(LATCH_DEG))}
    route_objs = []
    for a, b in zip(ROUTE, ROUTE[1:]):
        r = kit.tube("Review route", a + Vector((0, 0, .01)), b + Vector((0, 0, .01)), .012, alloy)
        r.data = r.data.copy()
        r.data.materials[0] = route_mat
        route_objs.append(r)
    for p in ROUTE[1:]:
        hoops = [kit.ring("Review standing envelope", p + Vector((0, 0, h)), (0, 0, 1), .29, .004, alloy, 48)
                 for h in (.02, .30, 1.95)]
        hoops += [kit.tube("Review standing envelope", p + Vector((.29 * math.cos(a), .29 * math.sin(a), .02)),
                           p + Vector((.29 * math.cos(a), .29 * math.sin(a), 1.95)), .004, alloy, sides=6)
                  for a in (0, math.pi / 2, math.pi, 1.5 * math.pi)]
        for man in hoops:
            man.data = man.data.copy()
            man.data.materials[0] = route_mat
            route_objs.append(man)
    for o in route_objs:
        for col in o.users_collection:
            col.objects.unlink(o)
        review.objects.link(o)
    sc = bpy.context.scene
    sc.render.engine = "BLENDER_WORKBENCH"
    sc.display.shading.light = "STUDIO"
    sc.display.shading.color_type = "MATERIAL"
    sc.display.shading.show_shadows = True
    sc.display.shading.show_cavity = True
    sc.display.shading.show_object_outline = True
    sc.render.resolution_x, sc.render.resolution_y = 1400, 820
    sc.render.film_transparent = False
    if sc.world is None:
        sc.world = bpy.data.worlds.new("Review")
    sc.world.color = (.42, .48, .55)
    folder = out / "Previews"
    folder.mkdir(exist_ok=True)
    cam_data = bpy.data.cameras.new("Review camera")
    cam = bpy.data.objects.new("Review camera", cam_data)
    review.objects.link(cam)
    sc.camera = cam

    def shot(label, eye, target, lens, cut=None, show=("shell", "interior", "stairs", "gear", "hatch", "handle"), route=True):
        temp = [baked(label + " " + k, groups[k][0], groups[k][1], cut) for k in show]
        for o in route_objs:
            o.hide_render = not route
        cam.location = eye
        cam.rotation_euler = (Vector(target) - Vector(eye)).to_track_quat("-Z", "Y").to_euler()
        cam_data.lens, cam_data.clip_start = lens, .02
        sc.render.filepath = str(folder / (label + ".png"))
        bpy.ops.render.render(write_still=True)
        for o in temp:
            bpy.data.objects.remove(o, do_unlink=True)

    shot("Starboard_quarter_open", (5.6, -7.4, 1.6), (.4, -.6, -.2), 30)
    shot("Port_quarter", (-5.4, 7.4, 2.4), (0, 0, .1), 30, route=False)
    shot("Section_aisle_from_port", (.25, 4.2, .75), (.25, -.6, .55), 24, cut=[((0, -.30, 0), (0, 1, 0))])
    shot("Section_plan_from_above", (.3, -.4, 6.5), (.3, -.39, 0), 30, cut=[((0, 0, 1.30), (0, 0, 1))])
    shot("Section_door_from_aft", (-3.4, -.9, .7), (.9, -.9, .55), 26, cut=[((-.40, 0, 0), (-1, 0, 0))])
    shot("Inside_from_hatch", (.875, -1.40, 1.46), (.2, -.2, .5), 16)
    shot("Inside_toward_seat", (1.25, -.95, 1.45), (-.40, -.25, .2), 16)
    shot("Outside_from_cabin", (.40, -.55, 1.46), (1.10, -1.9, .5), 18)
    shot("Pilot_forward", (0, 0, 0), (88, 1.6, -.65), 18, show=("shell", "interior"), route=False)
    shot("Pilot_upward_right", (0, 0, 0), (1.0, -.9, .8), 18, show=("shell", "interior"), route=False)
    shot("Stair_rail_climb", (2.2, -3.6, -.4), (.6, -1.8, -.6), 24, show=("shell", "stairs", "gear", "hatch", "handle"))

for c in (build, kit.source, bpy.data.collections["Crew hatch build"], kit.output):
    c.hide_viewport = False
bpy.context.preferences.filepaths.save_version = 0
bpy.ops.wm.save_as_mainfile(filepath=str(out / "CrewCabin.blend"), compress=True)
print("CREW CABIN REPORT", json.dumps(report["checks"], indent=1)[:6000])
