"""Blender 5.2, metres, X forward. Fixed pressure bulkhead detail, separate from the animated leaf."""
from pathlib import Path
from math import cos, sin, pi
import bpy, bmesh
from mathutils import Vector

out=Path(__file__).resolve().parent
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
scene.unit_settings.system='METRIC'
bpy.context.preferences.filepaths.save_version=0
kinds={'M_Metal_Bare':((.47,.48,.48),1.,.35),
       'M_Hull_Paint':((.74,.70,.61),0.,.36),
       'M_Shoe_Rubber':((.022,.025,.025),0.,.82),
       'M_Metal_Polished':((.64,.65,.68),1.,.25),
       'M_Safety_Yellow':((.90,.38,.03),0.,.44)}
for name,(pigment,metal,rough) in kinds.items():
    mat=bpy.data.materials.new(name)
    mat.diffuse_color=(*pigment,1.)
    mat.metallic=metal
    mat.roughness=rough

def surface(name,verts,faces,kind):
    data=bpy.data.meshes.new(name)
    data.from_pydata(verts,[],faces)
    data.materials.append(bpy.data.materials[kind])
    bm=bmesh.new()
    bm.from_mesh(data)
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    assert all(e.is_manifold for e in bm.edges)
    assert min(f.calc_area() for f in bm.faces)>1.e-10 and bm.calc_volume()>0
    for f in bm.faces: f.smooth=True
    for e in bm.edges: e.smooth=e.calc_face_angle(0)<.70
    bm.to_mesh(data)
    bm.free()
    data.update()
    tex=data.uv_layers.new(name='Machining')
    for f in data.polygons:
        axis=max(range(3),key=lambda a:abs(f.normal[a]))
        for i in f.loop_indices:
            x,y,z=data.vertices[data.loops[i].vertex_index].co
            u,v=((y,z),(x,z),(x,y))[axis]
            tex.uv[i].vector=(u*2.,v*2.)
    obj=bpy.data.objects.new(name,data)
    bpy.context.collection.objects.link(obj)
    obj.select_set(True)

def loft(name,profiles,kind):
    count=len(profiles[0])
    verts=sum(profiles,[])
    faces=[]
    for i in range(len(profiles)):
        for j in range(count):
            a=i*count
            b=(a+count)%len(verts)
            k=(j+1)%count
            faces.append((a+j,a+k,b+k,b+j))
    surface(name,verts,faces,kind)

def collar(name,kind,stations):
    rows=[]
    for offset,depth in stations:
        radius=.082+offset
        rows.append([(cx+cos(theta)*radius,-depth,cz+sin(theta)*radius)
            for corner,(cx,cz) in enumerate(((1.341,1.646),(.411,1.646),(.411,-.353),(1.341,-.353)))
            for theta in ((corner+j/10.)*pi/2 for j in range(11))])
    loft(name,rows,kind)

# All fixed parts sit inboard of the 1.250 m rolling plane. The original flexible lip remains exposed.
collar('Die-formed doubler','M_Hull_Paint',[(.081,1.164),(.081,1.196),(.080,1.201),(.077,1.205),
    (.072,1.207),(.017,1.207),(.009,1.213),(.001,1.213),(-.007,1.209),(-.009,1.164)])
collar('Outside bedding seal','M_Shoe_Rubber',[(.086,1.168),(.086,1.197),(.084,1.200),(.080,1.200),(.078,1.168)])
collar('Drawn-steel channel','M_Metal_Bare',[(.014,1.200),(.014,1.217),(.012,1.223),(.008,1.226),
    (-.010,1.226),(-.014,1.223),(-.015,1.218),(-.015,1.200)])
collar('Secondary weather bead','M_Shoe_Rubber',[(.005,1.224),(.005,1.228),(.003,1.231),(-.002,1.232),(-.006,1.229),(-.006,1.224)])
collar('Bright rolled return','M_Metal_Polished',[(.027,1.203),(.027,1.209),(.024,1.211),(.021,1.210),(.021,1.203)])
collar('Inner compression groove','M_Shoe_Rubber',[(-.009,1.218),(-.009,1.227),(-.012,1.229),(-.014,1.226),(-.014,1.218)])

def retainer(x,z):
    def spin(name,material,profile,n):
        loft(name,[[(x+r*cos(j*2*pi/n),-d,z+r*sin(j*2*pi/n)) for j in range(n)] for r,d in profile],material)
    spin('Recess gasket','M_Shoe_Rubber',[(.014,1.206),(.014,1.208),(.012,1.209),(.001,1.209),(.001,1.206)],16)
    spin('Captive head','M_Metal_Bare',[(.0115,1.208),(.0115,1.210),(.010,1.212),(.005,1.212),(.004,1.211),(.004,1.208)],18)
    spin('Hex recess','M_Shoe_Rubber',[(.005,1.208),(.005,1.210),(.0008,1.210),(.0008,1.208)],6)
for x in (.278,1.474):
    for i in range(10): retainer(x,-.314+i*.213)
for z in (-.486,1.779):
    for i in range(5): retainer(.439+.218*i,z)
for x in (.411,1.341):
    for z in (-.353,1.646):retainer(x+(.094 if x>1 else -.094),z+(.094 if z>0 else -.094))

# Two recessed access catches above and below the middle of the latch side.
def plate(name,x,z,width,height,base,front,mat):
    profiles=[]
    for d,w,h in ((base,width,height),(front-.003,width,height),(front,width-.005,height-.005)):
        profiles.append([(x+a*w/2,-d,z+b*h/2) for a,b in ((1,1),(-1,1),(-1,-1),(1,-1))])
    faces=[(0,1,2,3),(8,9,10,11)]
    for i in range(8):faces.append((i,i+4,(i//4)*4+(i+1)%4+4,(i//4)*4+(i+1)%4))
    surface(name,sum(profiles,[]),faces,mat)
for z in (.219,1.282):
    plate('Keeper base',1.473,z,.045,.121,1.205,1.214,'M_Shoe_Rubber')
    plate('Latch keeper',1.473,z,.039,.106,1.213,1.226,'M_Metal_Bare')
    plate('Release index',1.473,z,.031,.048,1.224,1.232,'M_Safety_Yellow')
    for dz in (-.041,.041):plate('Slot',1.473,z+dz,.026,.009,1.223,1.228,'M_Shoe_Rubber')

# Save each forming operation as a separate named object. Import as a single static mesh.
for i in range(5):
    plate('Sill wear strip',.511+i*.182,-.477,.145,.026,1.205,1.214,'M_Metal_Polished')
bpy.ops.wm.save_as_mainfile(filepath=str(out/'PressureCollar.blend'),compress=True)
bpy.ops.export_scene.fbx(filepath=str(out/'PressureCollar.fbx'),use_selection=True,axis_forward='-Y',
    axis_up='Z',apply_unit_scale=True,mesh_smooth_type='FACE',use_triangles=True,add_leaf_bones=False,bake_anim=False)
print('BUILT',len(scene.objects),'solids',sum(len(obj.data.loop_triangles) for obj in scene.objects),'triangles')
