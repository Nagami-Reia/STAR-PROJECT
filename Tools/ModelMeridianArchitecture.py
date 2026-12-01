"""Blender background script. Profiles are in metres, with the origin at the finished floor."""
from math import cos, sin, pi
from pathlib import Path
import bpy

out = Path(__file__).resolve().parents[1] / "ArtSource" / "Meridian"
out.mkdir(parents=True, exist_ok=True)


def begin(name):
    global asset, vertices, faces, face_materials, hulls
    bpy.ops.wm.read_factory_settings(use_empty=True)
    asset, vertices, faces, face_materials, hulls = name, [], [], [], []


def perimeter(x, y, width, depth, z, radius):
    r = min(radius, width * .48, depth * .48)
    ring = []
    for corner, (sx, sy) in enumerate(((1, 1), (-1, 1), (-1, -1), (1, -1))):
        for step in range(5):
            angle = (corner + step / 4) * pi / 2
            ring.append((x + sx*(width/2-r) + r*cos(angle),
                         y + sy*(depth/2-r) + r*sin(angle), z))
    return ring


def loft(rows, finish, collision=False):
    # Each row describes a closed rounded rectangle. Vary its centre for raked faces.
    base = len(vertices)
    loops = [perimeter(*row) for row in rows]
    count = len(loops[0])
    for ring in loops:
        vertices.extend(ring)
    def face(indices):
        faces.append(tuple(indices))
        face_materials.append(finish)
    face(range(base+count-1, base-1, -1))
    for j in range(len(loops)-1):
        start = base+j*count
        for i in range(count):
            other = (i+1) % count
            face((start+i, start+other, start+count+other, start+count+i))
    face(range(len(vertices)-count, len(vertices)))
    if collision:
        # UCX segments only span adjacent profiles; openings survive convex cooking.
        hulls.extend((a, b) for a, b in zip(loops, loops[1:]))


def slab(x, y, w, d, z, h, r, mat, collision=False):
    loft([(x, y, w, d, z, r), (x, y, w, d, z+h, r)], mat, collision)


def obj(name, verts, polygons):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], polygons)
    mesh.update()
    item = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(item)
    return item


def export():
    shell = obj(asset, vertices, faces)
    mats = list(dict.fromkeys(face_materials))
    for name in mats:
        shell.data.materials.append(bpy.data.materials.new(name))
    for p, m in zip(shell.data.polygons, face_materials):
        p.material_index = mats.index(m)
    for i, (a, b) in enumerate(hulls):
        n = len(a)
        sides = [(j, (j+1)%n, n+(j+1)%n, n+j) for j in range(n)]
        obj(f"UCX_{asset}_{i:02}", a+b, [tuple(reversed(range(n))), *sides, tuple(range(n,2*n))])
    bpy.ops.export_scene.fbx(filepath=str(out/(asset+".fbx")), bake_anim=False,
                             axis_forward="-Y", axis_up="Z", mesh_smooth_type="FACE")


# An open lantern at the crown ties together two load-bearing, inward-raked blades.
begin("SM_MeridianLantern")
slab(0,0,40,44,0,5,7,"PolarCeramic",True)
for side in (-1,1):
    loft([(side*13,0,13,43,5,3), (side*12.5,0,12,39,16,3),
          (side*9.7,0,9,30,125,2.8), (side*8,0,10,31,155,3)],
         "PolarCeramic",True)
    for face in (-1,1):
        loft([(side*13,face*20.4,6.8,2.8,6,1),
              (side*9.7,face*14.6,4.8,2.6,125,1),
              (side*8,face*15,5.8,2.6,155,1)], "SolarRibbon")
slab(0,0,25,29,20,5,4,"Steel",True)
loft([(0,0,24,26,125,3), (0,0,27,30,137,4), (0,0,25,32,158,5)],"SolarRibbon",True)
for z in (139,147,154):
    slab(0,0,26.8,32.5,z,1.2,4.5,"Steel")
loft([(0,0,26,33,158,5),(0,0,29,34,161,5),(0,0,25,29,165,4)],"PolarCeramic",True)
slab(0,0,20,24,165,2,4,"SolarRibbon")
for side in (-1,1):
    slab(side*8,3,1.1,1.1,164,16 if side==1 else 9,.4,"Steel")
export()

# A terraced observatory. The offset crown, deep reveals and varying sill bands
# remain visible against the sky and through the transparent public arcades.
begin("SM_MeridianObservatory")
loft([(0,0,39,43,0,12),(0,0,37,42,7,12),(0,0,33,37,10,10)],"PolarCeramic",True)
loft([(0,0,33,37,9,10),(-1,0,35,40,100,11),(-2,0,32,37,137,11)],"SolarRibbon",True)
for z in (29,58,88,118):
    slab(-1,0,36,41,z,1.2,11,"Steel")
for side in (-1,1):
    loft([(side*14,0,5,22,8,2),(side*16-1,0,3.6,18,100,1.5),
          (side*14-2,0,4,15,135,1.7)],"PolarCeramic")
loft([(-2,0,34,39,136,10),(-2,0,39,43,140,12),(-2,0,38,43,143,12)],"PolarCeramic",True)
slab(-2,0,35,40,143,6,11,"SolarRibbon",True)
loft([(-2,0,39,43,149,12),(-2,0,38,42,151,12),(-3,0,23,33,156,9)],"PolarCeramic",True)
slab(-3,0,18,27,156,2,7,"Steel")
slab(-6,0,1.1,1.1,157,17,.45,"Steel")
export()

# A public island: a split foot, recessed display and cantilevered oval canopy.
begin("SM_MeridianGallery")
slab(0,0,12,5.6,0,.22,1.6,"Steel",True)
loft([(0,.1,10,4,.22,1.6),(0,.1,11.7,4.4,.9,1.6),
      (0,.1,11.7,4.4,1.03,1.6)],"PolarCeramic",True)
slab(0,.1,11.9,4.55,1.03,.12,1.6,"SolarRibbon")
for side in (-1,1):
    loft([(side*4.3,.7,.58,.65,1.15,.2),(side*3.6,1,.64,.8,3.85,.2)],"Steel",True)
loft([(0,.3,12.6,5,3.72,1.9),(0,.3,13.2,5.5,3.85,2)],"IceLight")
loft([(0,.3,13.35,5.6,3.85,2),(0,.3,13.7,5.8,4.05,2),
      (0,.3,12.9,5.4,4.35,1.9)],"PolarCeramic",True)
slab(0,.4,10.8,4.1,4.35,.09,1.4,"SolarRibbon")
export()
