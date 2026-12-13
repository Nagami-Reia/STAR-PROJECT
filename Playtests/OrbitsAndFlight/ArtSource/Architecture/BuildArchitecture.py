"""Survey civil architecture. Coordinates are in local Unreal metres, +X east, +Y north."""
import json
import math
from pathlib import Path
import sys

import bmesh
import bpy
from mathutils import Vector

ROOT = Path(__file__).resolve().parent
SCANS = json.loads((ROOT / "Finishes.json").read_text())
MATERIALS = {
    "Precast": (.42, .37, .28), "Cladding": (.32, .32, .28), "Oxide": (.39, .15, .065),
    "Deck": (.24, .24, .22), "Limestone": (.59, .53, .41), "Grate": (.22, .18, .13),
    "Frost": (.72, .75, .73), "Carbon": (.105, .113, .119), "Glazed": (.069, .135, .149),
    "Stainless": (.46, .49, .49), "Brass": (.50, .32, .12), "WarmLamp": (.93, .73, .43),
}
BASE = {"Frost": "Cladding", "Carbon": "Precast"}
UP = Vector((0, 0, 1))
EXPORT=set(sys.argv[sys.argv.index("--")+1:]) if "--" in sys.argv else set()


class Mesh:
    def __init__(self):
        self.vertices, self.faces, self.names = [], [], []
        self.collision=[]

    def solid(self,p,sx,sy,height):
        hull=Mesh();hull.slab(p,sx,sy,height,"Precast");self.collision.append(hull)

    def slope(self,a,b,width,depth):
        hull=Mesh();hull.beam(a,b,width,depth,"Precast");self.collision.append(hull)

    def skin(self, rows, material, caps=True):
        n = len(rows[0])
        start = len(self.vertices)
        for row in rows:
            self.vertices.extend(row)
        if caps:
            self.faces.append(tuple(start + i for i in reversed(range(n))))
            self.names.append(material)
        for k in range(len(rows) - 1):
            lo, hi = start + k*n, start + (k+1)*n
            for i in range(n):
                j = (i + 1) % n
                self.faces.append((lo+i, lo+j, hi+j, hi+i))
                self.names.append(material)
        if caps:
            self.faces.append(tuple(start + (len(rows)-1)*n + i for i in range(n)))
            self.names.append(material)

    def slab(self, p, sx, sy, h, mat, cut=0.):
        x, y, z = p
        a, b = sx*.5, sy*.5
        c = min(cut, a*.75, b*.75)
        outline = [(-a+c,-b),(a-c,-b),(a,-b+c),(a,b-c),(a-c,b),(-a+c,b),(-a,b-c),(-a,-b+c)] if c else [(-a,-b),(a,-b),(a,b),(-a,b)]
        self.skin([[(x+i,y+j,z+k) for i,j in outline] for k in (0,h)],mat)

    def profile(self, yz, x1, x2, mat):
        self.skin([[(x,y,z) for y,z in yz] for x in (x1,x2)],mat)

    def beam(self, a, b, width, depth, mat):
        a, b = Vector(a), Vector(b)
        axis = (b-a).normalized()
        normal = UP if abs(axis.z)<.90 else Vector((0,1,0))
        u = axis.cross(normal).normalized()*width*.5
        v = axis.cross(u).normalized()*depth*.5
        self.skin([[p-u-v,p+u-v,p+u+v,p-u+v] for p in (a,b)],mat)

    def lathe(self, p, profile, mat, n=20, ratio=1.):
        x,y,z=p
        self.skin([[(x+r*math.cos(i*math.tau/n),y+ratio*r*math.sin(i*math.tau/n),z+h)
                    for i in range(n)] for h,r in profile],mat)

    def tube(self,a,b,r,mat,n=12,end=None):
        a,b=Vector(a),Vector(b); axis=(b-a).normalized()
        ref=UP if abs(axis.z)<.9 else Vector((1,0,0))
        u=axis.cross(ref).normalized();v=axis.cross(u)
        self.skin([[p+radius*(u*math.cos(i*math.tau/n)+v*math.sin(i*math.tau/n)) for i in range(n)]
                   for p,radius in ((a,r),(b,end if end is not None else r))],mat)

    def pipe(self, pts, radius, mat):
        for a,b in zip(pts,pts[1:]):
            self.tube(a,b,radius,mat)

    def asset(self,name,bevel,directory=ROOT,uv_mapper=None):
        mesh=bpy.data.meshes.new(name)
        mesh.from_pydata([(p[0],-p[1],p[2]) for p in self.vertices],[],[tuple(reversed(f)) for f in self.faces])
        mesh.update()
        slots=sorted(set(self.names))
        for slot in slots:
            mesh.materials.append(bpy.data.materials[slot])
        for face,slot in zip(mesh.polygons,self.names):
            face.material_index=slots.index(slot)
        # Each closed component is separately wound, even when a profile/ring runs along -Y.
        bm=bmesh.new();bm.from_mesh(mesh);bmesh.ops.recalc_face_normals(bm,faces=bm.faces[:]);bm.to_mesh(mesh);bm.free()
        mesh.update()
        uv=mesh.uv_layers.new(name="PhysicalMetres")
        for face in mesh.polygons:
            n=face.normal
            tile=SCANS.get(BASE.get(slots[face.material_index],slots[face.material_index]),{}).get("tile_metres",(1.,1.))
            # Building skins share a vertical grain. Roof and deck scans use their plan coordinates.
            if abs(n.z)>.72:
                u,v=Vector((1,0,0)),Vector((0,1,0))
            else:
                # Fixed principal direction keeps successive bays in registration.
                u=Vector((0,1 if n.x>0 else -1,0)) if abs(n.x)>abs(n.y) else Vector((-1 if n.y>0 else 1,0,0))
                v=UP
            for i in face.loop_indices:
                co=mesh.vertices[mesh.loops[i].vertex_index].co
                detail=uv_mapper(slots[face.material_index],co,n) if uv_mapper else None
                uv.data[i].uv=detail if detail is not None else (co.dot(u)/tile[0],co.dot(v)/tile[1])
        obj=bpy.data.objects.new(name,mesh);bpy.context.collection.objects.link(obj)
        bpy.context.view_layer.objects.active=obj;obj.select_set(True)
        if bevel:
            mod=obj.modifiers.new("Fabricated edge radii","BEVEL");mod.width=bevel;mod.segments=2
            mod.limit_method='ANGLE';mod.angle_limit=math.radians(36);mod.harden_normals=True
            bpy.ops.object.modifier_apply(modifier=mod.name)
            mod=obj.modifiers.new("Weighted fabrication normals","WEIGHTED_NORMAL")
            mod.keep_sharp=True;bpy.ops.object.modifier_apply(modifier=mod.name)
        hulls=[]
        for i,shape in enumerate(self.collision):
            label=f"UCX_{name}_{i:02d}";geometry=bpy.data.meshes.new(label)
            geometry.from_pydata([(p[0],-p[1],p[2]) for p in shape.vertices],[],[tuple(reversed(f)) for f in shape.faces])
            geometry.update();collider=bpy.data.objects.new(label,geometry);bpy.context.collection.objects.link(collider)
            collider.select_set(True);hulls.append(collider)
        if not EXPORT or name.removesuffix("_Distant") in EXPORT:
            bpy.ops.export_scene.fbx(filepath=str(directory/(name+".fbx")),use_selection=True,
                                     axis_forward="-Y",axis_up="Z",apply_unit_scale=True,
                                     mesh_smooth_type="FACE",use_custom_props=False,add_leaf_bones=False,
                                     use_tspace=False,object_types={'MESH'},bake_anim=False)
        mesh=obj.data;mesh.calc_loop_triangles()
        metrics={"triangles":len(mesh.loop_triangles),"metres":list(obj.dimensions),"materials":slots,"collision_hulls":len(hulls)}
        for hull in hulls:bpy.data.objects.remove(hull,do_unlink=True)
        obj.select_set(False)
        return metrics


def city(m,style):
    # Four occupied storeys. Set the opaque slab behind the facade so reveals have depth.
    if style=="rotunda":
        m.lathe((0,0,0),[(0,16.4),(.4,17.3),(14.6,17.3),(15.2,16.7)],"Glazed",48,1.25)
        for floor in range(4):
            z=floor*3.8
            m.lathe((0,0,z),[(0,17.55),(.13,18.),(.55,18.),(.65,17.45)],"Limestone",48,1.22)
        m.lathe((0,0,14.42),[(0,17.39),(.23,17.79),(.46,17.79)],"Brass",48,1.22)
        for i in range(24):
            a=i*math.tau/24;x,y=17.15*math.cos(a),21.55*math.sin(a)
            m.beam((x,y,.4),(x,y,15.2),.28,.34,"Brass")
        return
    m.slab((0,0,0),31.7,40.2,15.2,"Glazed",2.3 if style=="gallery" else 5.2)
    for floor in range(4):
        z=floor*3.8
        m.slab((0,0,z),35.4 if style=="gallery" else 33.3,43.6 if style=="gallery" else 41.5,.50,"Limestone",2.6 if style=="gallery" else 5.3)
        for side in (-1,1):
            if style=="gallery":
                for j,x in enumerate((-11.,0.,11.)):
                    opaque=(floor+j)%3!=1
                    m.slab((x,side*21.46,z+.48),7.,.34 if opaque else .14,.96,
                           "Precast" if opaque else "Glazed",.055)
                    m.slab((x,side*21.46,z+1.43),7.05,.37,.11,"Limestone")
            else:
                m.slab((0,side*20.28,z+.62),20.,.18,.24,"Brass")
    for side in (-1,1):
        for x in (-12.,-6.,0.,6.,12.):
            m.slab((x,side*(20.4 if style=="gallery" else 20.62),0),.32 if style=="gallery" else .72,1.33,15.2,"Precast" if style=="gallery" else "Limestone",.14)
        for y in (-14.,-7.,0.,7.,14.):
            m.slab((side*16.22,y,0),1.52,.33 if style=="gallery" else .72,15.2,"Limestone",.13)
    if style=="fin":
        for side in (-1,1):
            m.beam((-11,side*20.65,0),(11,side*20.65,15.2),.62,.54,"Brass")
            for x in (-12.,0.,12.):
                m.beam((x,side*21.,.1),(x,side*21.36,4.1),.9,.97,"Limestone")
                m.slab((x,side*21.,13.),.90,1.29,2.2,"Limestone",.12)
    else:
        for side in (-1,1):
            for x in (-12.,0.,12.):
                m.beam((x,side*20.62,13.0),(x,side*21.56,15.04),.41,.42,"Precast")


def podium(m):
    m.slab((0,0,-.12),35.8,43.8,.66,"Precast",2.0)
    m.slab((0,0,.51),30.3,37.6,4.9,"Glazed",2.2)
    for s in (-1,1):
        for x in (-12,-6,0,6,12):
            m.beam((x,s*20.8,.5),(x,s*19.4,5.55),.68,.92,"Limestone")
            m.slab((x,s*20.7,.54),1.19,1.30,.64,"Precast",.10)
        m.slab((3.,s*20.16,3.64),5.58,3.14,.38,"Limestone",.21)
        for x in (.7,3.,5.3):
            m.slab((x,s*18.99,.53),.24,.63,3.11,"Precast")
        for z in (1.,1.68,2.36,3.04,3.72):
            m.slab((-9.,s*18.9,z),5.25,.24,.21,"Precast")
        for y in (-15,-8,0,8,15):
            m.beam((s*16.5,y,.5),(s*15.5,y,5.55),.68,.92,"Limestone")
    m.slab((0,0,5.15),36,44,.85,"Limestone",2.)


def crown(m):
    m.slab((0,0,0),35.1,43.6,.64,"Limestone",2.8)
    m.slab((0,0,.64),30.5,37.8,1.12,"Deck",2.4)
    for y in (-9.,8.):
        m.profile([(y-4,1.65),(y-3.1,3.05),(y+3.2,3.05),(y+4,1.65)],-9,8.2,"Cladding")
        for x in (-7.2,-3.3,.6,4.5):
            m.slab((x,y,3.02),.19,6.22,.12,"Stainless")
    for x in (-9.8,9.8):
        m.slab((x,0,1.74),.3,32.,.46,"Oxide",.08)
    for x,y,h in ((-9.,11.,2.55),(-5.,11.,1.94),(7.,-10.,1.36)):
        m.slab((x,y,2.62),3.40,4.2,h,"Cladding",.24)
        m.slab((x,y,2.59+h),3.67,4.39,.21,"Stainless",.12)


def conservatory(m):
    m.lathe((0,0,0),[(0,64),(1.1,68),(3.1,68),(5.2,60)],"Limestone",36)
    profile=[(4.5,61),(8.4,59.6),(15.4,51.4),(21.7,41.2),(26.7,27),(29.6,11),(30.2,3)]
    m.lathe((0,0,0),profile,"Glazed",36)
    for z,r in ((6.8,60.8),(10.1,58.52)):
        m.lathe((0,0,z),[(0,r),(1.35,r-.85)],"Precast",48)
        for j in range(48):
            a=math.tau*(j+.25)/48
            m.beam(((r+.04)*math.cos(a),(r+.04)*math.sin(a),z+.19),
                   ((r+.25)*math.cos(a+.10),(r+.25)*math.sin(a+.10),z+.54),.29,.56,"Brass")
    for z,r in profile[1:-1]:
        m.lathe((0,0,z),[(0,r+.28),(.3,r+.40),(.48,r)],"Brass",36)
    for i in range(24):
        a=i*math.tau/24
        for (z,r),(zt,rt) in zip(profile,profile[1:]):
            m.beam(((r+.2)*math.cos(a),(r+.2)*math.sin(a),z),((rt+.2)*math.cos(a),(rt+.2)*math.sin(a),zt),.56,.43,"Precast")


def beacon(m):
    for i in range(5):
        z=80*i; r=37.-i*5.
        m.lathe((0,0,z),[(0,r), (62,r*.90),(76,r*.72),(80,r*.70)],"Glazed",12,.82)
        for j in range(12):
            a=j*math.tau/12
            m.beam((r*math.cos(a),r*.82*math.sin(a),z),(.72*r*math.cos(a),.72*r*.82*math.sin(a),z+78),.90,1.32,"Limestone")
        for f in range(8):
            k=10*f
            v=(1-.12*f/7) if f<7 else .82
            m.lathe((0,0,z+k),[(0,r*v+.3),(1.,r*v+.4)],"Brass",12,.82)
    m.lathe((0,0,400),[(0,8),(9,4),(13,2),(31,1.2),(37,.45)],"Brass",12)
    # A civic observation lantern and four open pylons distinguish the landmark at approach range.
    m.lathe((0,0,296),[(0,16.6),(9,25.2),(17,25.2),(22,17.1)],"Limestone",20,.87)
    m.lathe((0,0,305),[(0,25.65),(7.,25.6)],"Glazed",20,.87)
    for z,r in ((2.,37.9),(7.,37.5),(303.1,26.2),(312.,26.1)):
        m.lathe((0,0,z),[(0,r-.6),(.65,r),(1.66,r)],"Limestone",32,.87 if z>300 else .82)
    for i in range(20):
        a=i*math.tau/20
        m.tube((25.6*math.cos(a),22.3*math.sin(a),304.7),
               (25.6*math.cos(a),22.3*math.sin(a),312.5),.27,"Brass",8)
    for s in (-1.,1.):
        for t in (-1.,1.):
            m.beam((s*12,t*9.6,315),(s*21.8,t*13.,363),1.7,2.5,"Limestone")
            m.beam((s*21.8,t*13.,363),(s*4.2,t*3.8,414),1.7,2.5,"Limestone")
            m.beam((s*3.8,t*3.6,413),(s*.8,t*.8,432),.75,.98,"Brass")


def city_apex(m,mode,distant=False):
    # The bottom of every roof volume seats on the 4-storey module below. Canonical height 28 m.
    m.slab((0,0,0),35.8,43.7,.8,"Limestone",3.1)
    if mode=="gate":
        for s in (-1.,1.):
            m.slab((0,s*13.9,.72),27.,14.95,23.75,"Glazed",2.35)
            m.slab((0,s*13.9,24.45),28.75,16.45,.94,"Limestone",2.35)
            if not distant:
                for x in (-7.8,4.):
                    m.beam((x,s*6.29,.8),(x,s*6.29,17.49),.68,.54,"Brass")
                    m.beam((x,s*6.29,17.49),(x,0.,17.49),.53,.55,"Limestone")
                for f in range(1,7):
                    m.slab((0,s*13.9,f*3.40),27.9,15.5,.44,"Limestone",2.35)
                for x in (-11.,11.):
                    m.beam((x,s*20.,.8),(x,s*19.5,26.4),.64,.85,"Brass")
        m.slab((-2.,0,17.5),15.,18.,3.4,"Glazed",1.0)
        for z in (17.45,20.72):m.slab((-2.,0,z),16.25,18.3,.49,"Limestone",1.)
        for y in (-17.,17.):
            m.profile([(y-1.3,25.35),(y+1.3,25.35),(y+.4,28.1)],-10,9.5,"Oxide")
    elif mode=="terrace":
        for i in range(4):
            z=.75+i*6.4;sx=34.-i*6.;sy=41.-i*7.
            x=-i*2.50+(.78 if i==2 else 0.);y=i*2.65+(.67 if i==1 else 0.)
            m.slab((x,y,z),sx,sy,6.22,"Glazed",2.25)
            m.slab((x,y,z+5.77),sx+1.35,sy+1.35,.68,"Limestone",2.35)
            if not distant:
                m.slab((x,y,z+2.9),sx+.34,sy+.34,.32,"Precast",2.)
                for side in (-1,1):
                    for off in (-.31,0,.31):
                        m.slab((x+off*sx,y+side*sy*.50,z),.34,.53,5.92,"Brass")
                    m.slab((x+side*(sx*.5-.45),y,z+6.44),.37,sy*.73,.83,"Precast")
                    m.slab((x,y+side*(sy*.5-.32),z+6.44),sx*.79,.29,.83,"Precast")
                m.slab((x+sx*.37,y+2.,z+6.42),1.8,5.2,.92,"Cladding",.21)
        m.slab((-6.4,8.1,26.35),10.8,12.4,1.65,"Cladding",1.8)
    else:
        # A long diagonal crown plane and asymmetric saw ridge gives a different skyline from both axes.
        outline=[(-15,-20),(13,-20),(16,-15),(16,16),(12,20),(-12,20),(-16,16),(-16,-14)]
        def z(x,y):return 17.6+.255*x+.29*y
        m.skin([[(x,y,.77) for x,y in outline],[(x,y,z(x,y)) for x,y in outline]],"Glazed")
        m.skin([[(x*1.048,y*1.046,z(x*1.048,y*1.046)+offset) for x,y in outline]
                for offset in (0.,.72)],"Limestone")
        for (x,y),(a,b) in zip(outline,outline[1:]+outline[:1]):
            m.beam((x,y,z(x,y)),(a,b,z(a,b)),.82,.79,"Limestone")
            if not distant:
                for t in (0.,.33,.66):
                    xx=x+(a-x)*t;yy=y+(b-y)*t
                    m.beam((xx,yy,.7),(xx,yy,z(xx,yy)),.49,.55,"Brass")
        m.beam((-14.8,-18.7,z(-14.8,-18.7)),(13.4,17.1,z(13.4,17.1)),.98,1.25,"Oxide")


def terminal(m,satellite=False):
    # Long-span terminal module; the front gallery faces the original concourse.
    half=12.48 if satellite else 38.5
    width,height=(21.9,17.) if satellite else (21.9,13.)
    # Local X crosses the short section; local Y follows the passenger hall.
    m.slab((0,0,-.05),width,2*half,.64,"Precast",.56)
    if satellite:
        m.slab((.26,0,.59),18.4,2*half-.7,height-2.1,"Glazed",.75)
        for side in (-1,1):
            m.slab((0,side*(half-.14),.57),17.31,.16,height-1.64,"Glazed",.05)
            m.slab((0,side*(half-.29),4.18),19.4,.52,.46,"Limestone")
            m.slab((5.,side*(half-.33),.56),4.81,.81,6.84,"Cladding",.18)
    else:
        # A clear double bay on the apron side with a canopy, transom and recessed lobby.
        m.slab((1.68,0,.59),15.56,2*half-.7,height-2.1,"Glazed",.75)
        for s in (-1,1):
            m.slab((-7.43,s*(half+6.63)*.5,.59),3.03,half-7.31,height-2.1,"Glazed",.35)
        m.slab((-9.76,0,4.12),7.72,14.07,.39,"Limestone",.23)
        m.slab((-11.83,0,4.025),.17,13.1,.11,"WarmLamp")
        for y in (-5.84,-3.,0.,3.,5.84):
            m.slab((-6.25,y,.59),.32,.22,3.60,"Brass")
        for z in (4.78,8.19):
            m.slab((-7.55,0,z),3.35,2*half-1.85,.22,"Limestone",.065)
    div=4 if satellite else 11
    for i in range(div+1):
        y=-half+.38+(2*half-.76)*i/div
        for s in (-1,1):
            m.beam((s*10.1,y,.52),(s*9.65,y,height-2.4),.48,.54,"Limestone")
            m.beam((s*9.65,y,height-2.4),(s*13.26,y,height-.1),.62,.72,"Limestone")
        m.beam((-13.6,y,height),(13.6,y,height+.45),.22,.32,"Oxide")
    for s in (-1,1):
        for z in (1.12,4.35,7.3,height-1.9):
            m.slab((s*9.62,0,z),.28,half*2,.35,"Oxide")
        m.slab((s*12.9,0,height-.32),.48,half*2.06,.58,"Brass",.12)
    for j in range(4):
        x=-10.2+j*6.8
        m.beam((x,0,height+.1),(x+5.8,0,height+1.24),half*2+.5,.22,"Cladding")
        m.slab((x+5.8,0,height+.32),.14,half*2,1.04,"Glazed")
        for y in range(-int(half)+3,int(half),6):
            m.beam((x,y,height+.08),(x+5.8,y,height+.13),.15,.19,"Oxide")
            m.beam((x+2.,y,height+.19),(x+5.8,y,height+1.10),.12,.13,"Oxide")
    for end in (-1,1):
        for x in (-7.5,-3.75,0,3.75,7.5):
            m.slab((x,end*(half-.16),.58),.24,.32,height-1.28,"Precast")
    # The angled canopy blades carry their edge loads back to the concourse columns.
    # An open truss bay between blades leaves the cast ribs readable from the street.
    for i in range(div):
        y=-half+(i+.46)*(2*half/div)
        length=5.2 if satellite else 7.2
        lines=[(-10.2,height-4.),(-10.2-length,height+1.08),(-11.6,height+3.12),(-8.18,height-.32)]
        m.skin([[(x,y+dy,z) for x,z in lines] for dy in (-.37,.37)],"Precast")
        m.beam((-9.7,y+.52,height-.66),(-10.2-length,y+.52,height+1.02),.22,.26,"Brass")
        m.beam((-10.2-length,y+.39,height+1.08),(-10.2-length,y+(2*half/div)-.42,height+1.08),.18,.16,"Oxide")
        m.slab((-11.1,y,height-.99),2.08,.24,.085,"WarmLamp",.045)
    for y in (-half*.62,half*.62):
        m.slab((3.6,y,height+1.21),5.8,6.6,.42,"Deck",.22)
        for k in range(8):
            m.slab((3.6,y-2.72+.78*k,height+1.63),5.47,.35,.24,"Grate",.08)


def hangar(m):
    # An unobstructed apron entrance under a triangulated arched roof.
    def arch(y):
        return 25.6+7.2*(1-(y/35.)**2)
    m.slab((0,34.5,-1.),130.,1.7,27.5,"Cladding")
    for s in (-1.,1.):
        m.slab((s*59.,-32.,.15),10.,.54,23.61,"Cladding",.18)
        m.slab((s*53.68,-32.,.15),.52,1.31,23.61,"Oxide",.15)
        for z in (2.25,8.25,14.25,20.25):
            m.slab((s*58.,-32.36,z),7.96,.21,.67,"Glazed",.105)
    for x in (-64.,64.):
        m.profile([(-35,-1),(35,-1),(35,25.6),(24,29.4),(12,31.9),(0,32.8),(-12,31.9),(-24,29.4),(-35,25.6)],x-.72,x+.72,"Cladding")
    for j in range(10):
        y=-35+j*7.;m.beam((0,y,arch(y)),(0,y+7,arch(y+7)),130.2,.42,"Cladding" if j not in (3,7) else "Glazed")
    for x in range(-60,61,15):
        for y in range(-35,35,7):
            m.beam((x,y,arch(y)-.20),(x,y+7,arch(y+7)-.20),.37,.48,"Oxide")
            m.beam((x,y,arch(y)-1.9),(x,y+7,arch(y+7)-1.9),.26,.32,"Oxide")
            m.beam((x,y,arch(y)-1.9),(x,y+7,arch(y+7)-.24),.15,.18,"Oxide")
        m.beam((x,34.,0),(x,34.,24.2),.54,.82,"Precast")
        m.slab((x,-34.82,24.95),9.,.42,.18,"WarmLamp")
    for x in (-56,-40,-24,-8,8,24,40,56):
        m.slab((x,33.28,7.),12.,.35,8.5,"Glazed",.55)
    for s in (-1,1):
        m.beam((s*63.1,-34.65,0),(s*60.4,-34.65,24.15),1.29,1.50,"Precast")
        for i in range(3):
            x=s*(61.-i*1.18)
            m.slab((x,-33.90+i*.41,.22),3.86,.44,23.42,"Cladding",.12)
            for z in (3.2,9.1,15.0,20.9):
                m.slab((x,-34.16+i*.41,z),3.59,.15,.18,"Oxide")
        m.beam((s*61.,-34.,8.5),(s*61.,-25.5,24.4),.75,.82,"Oxide")
        m.beam((s*61.7,-32.,21.2),(s*61.7,32.,21.2),.55,.85,"Cladding")
    for i in range(16):
        x=-62.+i*7.75;xn=x+7.75
        for z in (23.75,25.42):m.beam((x,-35.,z),(xn,-35.,z),.46,.50,"Oxide")
        m.beam((x,-35,23.75),(xn,-35,25.42),.26,.27,"Oxide")
    # Service gantry spans the open middle; its block and reeved cable hang clear of the apron.
    for y in (-.73,.73):
        m.beam((-60.8,y,20.9),(60.8,y,20.9),.77,.99,"Oxide")
    for x in range(-56,57,8):m.beam((x,-.87,20.21),(x,.87,21.42),.22,.26,"Stainless")
    m.slab((12.,0,20.1),3.2,2.1,.69,"Deck",.22)
    for x in (11.62,12.38):m.tube((x,0,20.1),(x,0,16.6),.060,"Stainless",8)
    m.lathe((12.,0,16.08),[(0,.26),(.18,.55),(.48,.57),(.61,.29)],"Brass",12)
    # A level workshop floor with service trenches, a protected clear taxi lane and machine pits.
    m.slab((0,0,-.14),128.1,68.2,.27,"Precast",.19);m.solid((0,0,-.14),128.,68.,.27)
    for x in (-40.,40.):
        m.slab((x,0,.13),.58,64.,.026,"Grate")
        for s in (-1.,1.):m.slab((x+s*.45,0,.13),.10,63.6,.024,"Brass")
    for y in (-19.,-9.,1.,11.,21.):
        m.slab((0,y,.135),.16,5.55,.024,"Brass")
    # A full-width, occupied workshop mezzanine. Gallery front follows the slab; the upper
    # windows remain deep enough to cast reveals above the lower machine bays.
    m.slab((-1.2,25.15,5.52),112.,12.45,.52,"Deck",.33)
    m.solid((-1.2,25.15,5.52),112.,12.45,.52)
    m.slab((-1.2,29.25,6.04),110.,7.75,4.32,"Frost",.37)
    m.slab((-1.2,25.30,7.16),106.5,.23,2.07,"Glazed",.08)
    for x in range(-52,55,4):
        m.slab((x,25.13,7.03),.12,.22,2.34,"Stainless")
        m.tube((x,19.16,6.06),(x,19.16,7.19),.056,"Brass",8)
    for z in (6.55,7.14):m.tube((-56.8,19.16,z),(54.5,19.16,z),.049,"Brass",8)
    for x in (-51.,-33.,-15.,3.,21.,39.,51.):
        m.beam((x,19.30,.13),(x,19.30,5.56),.40,.47,"Precast")
        m.slab((x,20.,5.20),4.3,.38,.13,"WarmLamp")
    # Open stair at each end; continuous collision ramps join the floor and top landing.
    for s in (-1.,1.):
        x=s*56.
        m.slope((x,6.19,.07),(x,19.6,5.93),1.88,.22)
        for j in range(31):
            y=6.33+j*.432;z=.13+(j+1)*.19
            m.slab((x,y,z-.09),1.82,.46,.09,"Grate")
        for dx in (-.87,.87):
            m.beam((x+dx,6.15,1.18),(x+dx,19.7,7.18),.073,.079,"Brass")
            m.beam((x+dx,6.15,.13),(x+dx,19.7,6.04),.11,.17,"Oxide")
    # Opposed inspection cradles, each retaining a flanged spacecraft service bottle
    # on saddle blocks, within the protected side work zone.
    for x in (-42.,39.):
        for y in (-12.,7.4):
            m.slab((x,y,.17),10.8,4.4,.40,"Grate",.25)
            for dx in (-3.3,3.3):m.slab((x+dx,y,.57),.68,2.70,1.48,"Oxide",.15)
            m.tube((x-4.08,y,2.32),(x+4.08,y,2.32),1.40,"Frost",22)
            for dx in (-3.97,-2.28,0.,2.28,3.90):m.tube((x+dx,y,2.32),(x+dx+.12,y,2.32),1.46,"Stainless",22)
            m.tube((x-4.40,y,2.32),(x-4.02,y,2.32),.86,"Stainless",20)
            m.tube((x+4.03,y,2.32),(x+4.42,y,2.32),.83,"Stainless",20)
            m.solid((x,y,.17),9.1,2.80,3.50)
    for x in (-48.,-25.,-2.,21.,44.):
        m.slab((x,27.2,.14),12.35,6.7,3.66,"Cladding",.15);m.solid((x,27.2,.14),12.35,6.7,3.66)
        for z in (1.,1.67,2.34):m.slab((x,23.77,z),11.62,.12,.075,"Stainless")
        m.slab((x,23.74,3.18),11.74,.14,.21,"Oxide")
    for x in (-43.,-15.,15.,43.):
        for y in (-14.,11.):
            z=arch(y)-2.8
            m.pipe([(x,y,z+2.4),(x,y,z+.54)],.07,"Brass")
            m.lathe((x,y,z),[(0,1.07),(.14,1.10),(.48,.40),(.57,.29)],"Stainless",20)
            m.lathe((x,y,z-.04),[(0,.95),(.06,.98)],"WarmLamp",20)


def rail(m):
    m.profile([(-2.88,-.1),(2.88,-.1),(2.88,-.42),(1.65,-.89),(1.1,-2.19),(-1.1,-2.19),(-1.65,-.89),(-2.88,-.42)],-12.50,12.50,"Precast")
    for s in (-1,1):
        m.slab((0,s*2.58,-.17),25.,.36,.22,"Grate")
        # Wheel centres are at +/-1.335 m and their rolling radius is 427 mm.
        # Place the head on the existing rail datum, leaving the path untouched.
        m.slab((0,s*1.335,-.067),24.984,.065,.042,"Deck")
        m.slab((0,s*1.335,-.026),24.984,.108,.029,"Stainless",.009)
        m.slab((0,s*2.74,-.12),24.80,.063,.224,"Grate")
        for x in (-12.0,12.):
            m.slab((x,s*1.32,-.094),.56,.41,.037,"Grate")
            m.slab((x,s*1.02,-2.25),.76,.47,.16,"Deck",.04)
            m.slab((x,s*2.1,-.096),.12,.72,.059,"Deck")
        m.slab((0,s*2.57,-.25),24.88,.42,.08,"Deck")
    for j in range(32):
        m.slab((-12.10+j*.78,0,-.104),.15,3.23,.05,"Deck")


def avenue(m,distant=False):
    # A 32 m civic frontage bay. The near edge borders the reserved raised express.
    m.slab((0,0,-.23),32.,84.,.30,"Precast")
    m.slab((0,-23.80,.065),32.,18.30,.061,"Carbon")
    m.slab((0,10.,.071),32.,18.34,.058,"Carbon")
    for y in (-33.18,-14.52,.72,19.23,39.20):
        m.slab((0,y,.075),32.,.32,.19,"Limestone")
    m.slab((0,32.65,.078),32.,10.78,.17,"Limestone")
    if distant:return
    m.solid((0,0,-.23),32.,84.,.38)
    for i,x in enumerate((-11.7,-3.9,3.9,11.7)):
        for s in (-1,1):
            m.slab((x+s*3.69,37.3,.24),.47,.61,.70,"Precast",.065)
            m.slab((x+s*3.69,37.3,.74),.23,.24,3.61,"Stainless",.045)
        m.slab((x,37.65,4.26),7.79,2.85,.27,"Limestone",.08)
        if i!=1:
            m.slab((x,38.47,.41),6.95,.20,3.86,"Glazed" if i!=3 else "Cladding")
            m.slab((x,38.1,.25),7.04,.86,.48,"Precast")
            for dx in (-2.3,0.,2.3):
                m.slab((x+dx,38.24,.68),.13,.42,3.58,"Stainless")
    for y in (-28.1,-19.6,5.37,14.57):
        for x in (-12.,-4.,4.,12.):m.slab((x,y,.128),3.25,.12,.018,"Precast")
    for x in (-12.,-4.,4.,12.):
        for y in (-35.,-6.5,25.6):
            m.slab((x,y,.079),.90,.41,.031,"Grate")
    # Pairs of shaded waiting benches and precast bicycle/service stands face the street.
    for x in (-7.8,7.8):
        m.slab((x,31.40,.25),3.71,1.04,.37,"Precast",.19)
        for j in range(4):m.slab((x,31.06+j*.228,.62),3.84,.172,.094,"Oxide",.04)
        m.slab((x,32.16,.25),4.57,.41,.96,"Limestone",.14)
        for s in (-1.,1.):
            m.beam((x+s*1.72,32.10,.37),(x+s*1.45,32.07,4.19),.17,.23,"Stainless")
            m.beam((x+s*1.45,32.07,4.19),(x+s*1.7,29.75,4.35),.12,.16,"Oxide")
        m.slab((x,31.21,4.22),4.12,3.03,.14,"Glazed",.15)
        m.solid((x,31.46,.25),3.74,1.24,.45)
    m.lathe((-12.,-7.9,.08),[(0,.39),(.32,.39),(.49,.22),(4.8,.14),(6.55,.093)],"Stainless",10)
    m.beam((-12.,-7.9,6.42),(-12.,-10.78,6.71),.14,.113,"Stainless")
    m.slab((-12.,-10.39,6.58),.34,1.24,.12,"WarmLamp",.055)
    m.slab((7.75,-8.8,.07),1.42,.72,1.69,"Cladding",.11)
    for x in (7.42,8.09):
        m.slab((x,-9.20,.27),.51,.060,1.14,"Frost",.052)
        for z in (.52,.68,.84):m.slab((x,-9.24,z),.36,.05,.041,"Stainless")
    m.solid((7.75,-8.8,.07),1.42,.72,1.69)


def carriage(m):
    # The central vestibule and its side-facing doors stay open. Racks sit above the seats.
    for side in (-1,1):
        for bay in (-1,1):
            mid=bay*4.63; ya=side*1.10;yb=side*.81
            for y in (ya,yb):
                m.tube((mid-2.94,y,3.36),(mid+2.94,y,3.36),.024,"Stainless")
            for i in range(16):
                x=mid-2.85+i*.38
                m.tube((x,ya,3.35),(x,yb,3.35),.013,"Stainless",8)
            for x in (mid-2.85,mid,mid+2.85):
                m.pipe([(x,side*1.19,3.63),(x,side*.80,3.63),(x,yb,3.34),(x,ya,3.34)],.021,"Oxide")
                m.slab((x,yb,3.322),.085,.088,.085,"Carbon",.015)
                m.tube((x-.053,yb,3.36),(x+.053,yb,3.36),.028,"Stainless",16)
                m.slab((x,side*1.19,3.61),.14,.129,.17,"Oxide",.022)
                m.tube((x,yb,3.34),(x,yb,3.09),.017,"Brass")
                m.beam((x-.072,yb,3.08),(x+.072,yb,3.08),.031,.04,"Carbon")
            m.slab((mid,side*1.15,3.63),5.76,.25,.16,"Carbon",.034)
            for i in (-1,0,1):
                m.slab((mid+1.84*i,side*1.15,3.608),1.824,.165,.042,"WarmLamp",.019)
            if side==bay:
                m.slab((mid-.94,side*.96,3.38),.65,.278,.205,"Carbon",.075)
                for x in (mid-1.13,mid-.75):
                    m.slab((x,side*.96,3.372),.035,.287,.224,"Oxide",.012)
                m.tube((mid-1.06,side*.96,3.60),(mid-.82,side*.96,3.60),.015,"Brass")


def mill(m):
    # Upper rail of the sliding loading apron, with a parked split carriage.
    for x in (-4.32,1.72):
        m.beam((x,-6.36,6.77),(x,-7.54,5.71),.15,.12,"Oxide")
        m.slab((x,-6.95,5.51),.24,1.42,.19,"Oxide")
    for z in (5.32,5.47):m.slab((-1.3,-7.46,z),6.72,.24,.07,"Stainless")
    m.slab((-1.3,-7.46,5.38),6.64,.09,.12,"Oxide")
    for x in (.42,1.06):
        m.tube((x,-7.64,5.46),(x,-7.32,5.46),.154,"Stainless",16)
    m.slab((.74,-7.62,5.11),1.04,.19,.32,"Oxide",.05)
    m.slab((0,0,-.4),12.,13.,1.34,"Precast",.42)
    m.slab((0,0,.91),11.64,12.48,6.62,"Oxide",.28)
    # Triple sawtooth clerestory, high north lights, ribbed east and west bearing walls.
    for i in range(3):
        y=-6.36+i*4.24
        m.profile([(y,7.52),(y+4.23,7.52),(y+4.23,9.62),(y,7.82)],-6.,6.,"Cladding")
        m.slab((0,y+4.26,7.76),11.55,.11,1.65,"Glazed")
        for x in (-5.4,-2.7,0,2.7,5.4):
            m.slab((x,y+4.35,7.70),.105,.13,1.84,"Oxide")
    for s in (-1,1):
        for y in (-5.65,-2.8,0,2.8,5.65):
            m.beam((s*5.94,y,.88),(s*5.94,y,7.6),.21,.24,"Oxide")
        m.slab((s*5.89,0,3.0),.16,8.9,2.7,"Glazed")
        m.slab((s*5.97,0,4.2),.16,9.1,.13,"Oxide")
    m.slab((-1.3,-6.31,.96),5.5,.19,4.3,"Cladding",.18)
    for z in (1.4,1.9,2.4,2.9,3.4,3.9,4.4):m.slab((-1.3,-6.45,z),5.28,.13,.085,"Cladding")
    m.slab((1.2,-6.30,6.10),5.8,1.08,.15,"Oxide")
    m.lathe((4.1,3.9,7.56),[(0,.76),(.25,.76),(.31,.57),(3.1,.57),(3.2,.73),(3.4,.7)],"Oxide")
    m.pipe([(5.05,-6.41,.60),(5.05,-6.41,5.52),(4.73,-6.41,5.84),(3.75,-6.41,5.84)],.12,"Stainless")
    for z in (1.35,3.38,5.10):m.slab((5.05,-6.36,z),.46,.19,.12,"Stainless")
    for s in (-1,1):
        for x in (-4.7,-2.35,0,2.35,4.7):
            m.slab((x,s*6.32,5.61),.098,.15,1.47,"Stainless")
    m.slab((-4.46,-6.41,2.8),1.15,.28,1.65,"Cladding",.09)
    for j in range(7):m.slab((-4.46,-6.57,2.94+.19*j),.89,.12,.055,"Grate")


def habitat(m):
    for s in (-1,1):
        for x in (-3.72,0,3.72):
            # Insulated mullions, sloped snow shelves and backset reveal.
            m.beam((x,s*6.05,3.49),(x,s*6.52,3.32),2.91,.096,"Frost")
            m.slab((x,s*6.31,2.13),2.79,.29,.118,"Stainless",.042)
            m.slab((x,s*6.27,2.23),.11,.116,.96,"Frost")
        for x in (-4.69,-2.73,1.1,4.8):
            m.slab((x,s*6.27,1.34),.135,.26,.34,"Carbon")
    m.slab((-6.88,0,1.58),.09,1.18,.97,"Carbon",.104)
    m.slab((-6.95,0,1.66),.07,1.02,.81,"Glazed",.092)
    m.slab((-6.99,0,1.58),.06,.087,.97,"Stainless")
    # Extruded insulated pressure vault on a raised sill, transverse clamp ribs and axial lock sleeve.
    yz=[(-6.1,.82),(6.1,.82),(6.1,2.9),(5.96,3.78),(5.45,4.77),(4.38,5.45),(2.7,5.89),(0,6.03),
        (-2.7,5.89),(-4.38,5.45),(-5.45,4.77),(-5.96,3.78),(-6.1,2.9)]
    m.slab((0,0,-.5),12.1,12.8,1.5,"Precast",.40)
    m.profile(yz,-5.72,5.72,"Frost")
    for x in (-5.62,-3.85,-1.92,0,1.92,3.85,5.62):
        for i in range(2,len(yz)-1):
            a,b=yz[i],yz[i+1]
            m.beam((x,a[0],a[1]),(x,b[0],b[1]),.155,.14,"Stainless")
    for s in (-1,1):
        for x in (-3.72,0,3.72):
            m.slab((x,s*6.10,2.17),2.65,.18,1.13,"Carbon",.16)
            m.slab((x,s*6.20,2.29),2.37,.12,.86,"Glazed",.13)
        m.pipe([(-5.18,s*5.97,1.49),(-4.8,s*6.24,1.49),(4.98,s*6.24,1.49)],.105,"Stainless")
    m.tube((-5.72,0,2.28),(-6.78,0,2.28),1.49,"Carbon",24)
    for x in (-6.68,-6.48,-6.28,-6.08,-5.88):
        m.tube((x,0,2.28),(x+.08,0,2.28),1.53,"Frost",24)
    m.slab((-6.8,0,1.),.10,1.44,2.26,"Frost",.03)


def kiln(m):
    for s in (-1,1):
        for i in range(7):
            x=-4.8+1.6*i
            m.beam((x,s*4.27,8.22),(x,s*5.19,6.92),.142,.145,"Oxide")
        for z in (7.25,7.66,8.06):
            m.slab((-.60,s*4.13,z),7.79,.21,.12,"Carbon")
        for x in (-4.2,-2.1,0.,2.1,4.2):
            m.slab((x,s*6.31,.84),2.03,.51,1.18,"Precast",.092)
    m.slab((0,0,-.55),12.7,13.3,1.27,"Precast",.30)
    m.profile([(-6.25,.72),(6.25,.72),(5.18,6.5),(-5.18,6.5)],-5.76,5.76,"Carbon")
    for s in (-1,1):
        for x in (-4.9,-2.45,0,2.45,4.9):
            m.beam((x,s*6.4,.68),(x,s*5.24,6.68),.40,.43,"Precast")
        m.slab((0,s*5.26,5.1),10.9,.21,.82,"Grate")
    m.slab((0,0,6.5),12.35,11.15,.52,"Deck",.32)
    m.slab((-.6,0,7.01),7.9,8.15,1.22,"Grate",.40)
    m.slab((-.6,0,8.20),8.45,8.7,.43,"Oxide",.45)
    for x in (2.95,4.95):
        m.lathe((x,2.48,6.98),[(0,.60),(.19,.60),(.24,.48),(1.95,.45),(2.05,.63),(2.29,.61)],"Cladding",16)
    m.pipe([(-5.76,-5.3,5.62),(-6.02,-5.51,5.35),(-6.02,-5.51,1.2),(-5.67,-5.51,.87)],.15,"Oxide")
    for x in (-3.95,-1.84,.27,2.38,4.49):
        for z in (2.6,2.92,3.24,3.56):
            m.slab((x,-6.03+(z-2.6)*.14,z),1.52,.25,.16,"Stainless",.04)


def utilities(m,kind):
    # Three service compounds occupy corner lots. Sealed lower machinery rooms carry
    # different upper equipment, each served by a guarded inspection walk.
    ice=kind=="ice";hot=kind=="heat"
    base="Frost" if ice else "Carbon" if hot else "Cladding"
    m.slab((0,0,-.5),12.,13.,1.35,"Precast",.44)
    m.slab((0,0,.84),11.40,12.50,3.49,base,.42)
    m.slab((0,0,4.31),11.85,12.90,.23,"Grate",.37)
    for x in (-4.4,-2.2,0.,2.2,4.4):
        m.slab((x,-6.29,1.60),1.61,.19,1.32,"Grate",.08)
        for z in (1.88,2.21,2.54):m.slab((x,-6.42,z),1.51,.19,.08,"Stainless")
    for y in (-5.94,5.94):
        for x in (-5.32,-2.66,0.,2.66,5.32):
            m.tube((x,y,4.53),(x,y,5.46),.047,"Brass",8)
        for z in (5.04,5.46):m.tube((-5.32,y,z),(5.32,y,z),.043,"Brass",8)
    if ice:
        m.slab((-1.38,-6.76,-1.1),6.22,3.49,1.38,"Deck",.38)
        # Human-height cold lock with a ribbed bellows tunnel and an inclined, snow-shedding hood.
        m.tube((-1.7,-5.95,1.95),(-1.7,-7.88,1.95),1.60,"Carbon",28)
        for y in (-7.88,-7.55,-7.22,-6.89,-6.56,-6.23):
            m.tube((-1.7,y,1.95),(-1.7,y+.092,1.95),1.65,"Frost",28)
        m.slab((-1.7,-7.98,.31),2.1,.16,3.09,"Frost",.07)
        m.slab((-1.7,-8.095,.50),1.58,.09,2.61,"Frost",.12)
        m.slab((-1.7,-8.166,1.55),.98,.095,.68,"Carbon",.14)
        m.slab((-1.7,-8.222,1.62),.83,.073,.52,"Glazed",.12)
        m.pipe([(-1.11,-8.19,1.08),(-1.11,-8.31,1.08),(-1.11,-8.31,1.43),(-1.11,-8.19,1.43)],.035,"Brass")
        m.slab((-1.70,-7.98,3.37),2.7,.43,.16,"Frost",.08)
        m.slab((-1.70,-8.16,3.37),1.84,.08,.077,"WarmLamp",.023)
        m.solid((-1.7,-7.19,.24),2.70,1.78,2.96)
        for i in range(3):
            m.slab((-1.7,-8.48-i*.39,-1.07),2.21,.43,1.42-i*.14,"Grate",.05)
        for x in (-3.01,-.38):
            m.pipe([(x,-9.29,.05),(x,-9.29,.94),(x,-7.98,1.32),(x,-7.98,.36)],.038,"Brass")
        # Vacuum-jacketed ground fill manifold and gas separator, protected by a tubular barrier.
        m.slab((3.52,-7.27,-1.1),2.50,2.36,1.17,"Precast",.23)
        m.lathe((3.52,-6.96,.065),[(0,.68),(.08,.68),(.12,.60),(.19,.65),(.31,.58),(2.76,.58),(2.98,.44),(3.06,.19)],"Frost",22)
        for z in (.40,1.21,2.58):m.lathe((3.52,-6.96,z),[(0,.605),(.084,.605)],"Stainless",22)
        m.solid((3.52,-6.96,0),1.12,1.12,2.99)
        for x in (2.68,4.35):
            m.tube((x,-7.87,-.06),(x,-7.87,1.07),.069,"Brass",12)
            m.lathe((x,-7.87,.070),[(0,.135),(.027,.135)],"Stainless",12)
        m.tube((2.68,-7.87,1.07),(4.35,-7.87,1.07),.062,"Brass")
        m.pipe([(3.52,-6.96,3.1),(3.52,-6.96,3.67),(3.52,-6.57,3.97),(3.52,-5.55,3.97)],.13,"Stainless")
        m.slab((.92,-6.82,.30),.57,.50,1.32,"Frost",.067)
        m.slab((.92,-7.10,.85),.43,.075,.48,"Carbon",.053)
        for x in (.82,1.03):m.tube((x,-7.17,1.15),(x,-7.22,1.15),.059,"Brass",16)
        for y in (-.3,2.6):
            m.slab((-5.72,y,1.62),.17,2.32,1.02,"Carbon",.085)
            m.slab((-5.84,y,1.74),.13,2.05,.78,"Glazed",.08)
        for x in (-2.68,2.68):
            for y in (-3.29,-1.1,1.1,3.29):
                m.slab((x,y,4.92),2.42,.27,.41,"Stainless",.075)
            for r,y,mat in ((1.04,-4.4,"Carbon"),(.95,-4.50,"Frost"),(.29,-4.64,"Stainless")):
                m.tube((x,y,5.45),(x,y-.15,5.45),r,mat,24)
            m.slab((x-.58,-4.70,5.13),.16,.10,.61,"Glazed",.04)
            m.tube((x,-4.4,5.45),(x,4.4,5.45),1.16,"Frost",20)
            for y in (-4.39,-2.2,0,2.2,4.32):
                m.tube((x,y,5.45),(x,y+.12,5.45),1.21,"Stainless",20)
            m.pipe([(x,4.43,5.56),(x,4.86,5.56),(x,5.24,5.19),(x,5.24,4.54)],.14,"Brass")
        return
    for x in (-2.4,2.4):
        if hot:
            for side in (-1.,1.):
                px=x+1.24*side
                m.pipe([(px,-.62,6.83),(px,-1.9,6.83),(px,-2.27,6.49),(px,-2.27,4.52)],.124,"Stainless")
                m.lathe((px,-2.27,4.54),[(0,.23),(.42,.23),(.53,.39),(1.32,.39),(1.41,.23)],"Cladding",16)
                for z in (5.17,5.72):m.lathe((px,-2.27,z),[(0,.42),(.067,.42)],"Oxide",16)
            m.lathe((x,0,4.5),[(0,.65),(.40,.65),(1.85,1.62),(3.6,1.62),(4.,1.24),(4.2,.67)],"Oxide",20)
            m.pipe([(x,.2,8.67),(x,.2,9.20),(x,1.,9.70),(x,3.45,9.70),(x,4.,9.15),(x,4.,6.25)],.52,"Cladding")
            for z in (6.42,7.64):m.lathe((x,0,z),[(0,1.65),(.14,1.65)],"Stainless",20)
        else:
            m.slab((x,.07,4.5),3.25,7.5,.56,"Precast",.23)
            m.tube((x,-2.62,6.12),(x,2.94,6.12),1.02,"Oxide",20)
            for y in (-2.65,-1.82,-1.05,-.28,.49,1.26,2.07,2.85):
                m.tube((x,y,6.12),(x,y+.13,6.12),1.105,"Stainless",20)
            m.tube((x,-3.42,6.12),(x,-2.57,6.12),.76,"Stainless",20)
            m.tube((x,-3.47,6.12),(x,-3.42,6.12),.63,"Carbon",24)
            for j in range(12):
                a=j*math.tau/12
                dx,dz=math.sin(a),math.cos(a)
                m.beam((x+dx*.18,-3.51,6.12+dz*.18),(x+dx*.58,-3.51,6.12+dz*.58),.06,.044,"Stainless")
            m.tube((x,-3.57,6.12),(x,-3.41,6.12),.19,"Oxide",16)
            m.pipe([(x,1.3,7.12),(x,1.3,7.82),(x,1.62,8.14),(x,3.92,8.14),(x,4.5,7.6),(x,4.5,4.56)],.27,"Oxide")
    if not hot:
        # Accessible compressor service frontage: galvanized cabinet doors, red primer repairs,
        # two fan housings and a field-service stair make the lower machinery legible.
        for x in (-3.72,-1.22,1.22,3.72):
            m.slab((x,-6.38,.85),2.33,.24,2.43,"Frost",.092)
            m.slab((x,-6.54,1.18),1.98,.15,1.50,"Cladding",.055)
            for j in range(5):m.slab((x,-6.65,1.33+j*.22),1.79,.13,.075,"Stainless",.022)
            m.slab((x-.83,-6.64,2.78),.21,.06,.25,"Oxide",.018)
        m.slab((-3.30,-7.20,-1.12),3.78,2.19,1.28,"Grate",.21)
        for x in (-4.3,-2.26):
            m.slab((x,-7.18,.16),1.39,1.09,.27,"Precast",.08)
            m.tube((x,-6.78,1.04),(x,-7.72,1.04),.65,"Frost",22)
            m.tube((x,-7.72,1.04),(x,-7.81,1.04),.54,"Carbon",22)
            for j in range(8):
                a=j*math.tau/8;m.beam((x,-7.86,1.04),(x+.49*math.cos(a),-7.86,1.04+.49*math.sin(a)),.037,.031,"Stainless")
            m.tube((x,-7.84,1.04),(x,-7.91,1.04),.105,"Oxide",16)
        m.solid((-3.28,-7.25,.12),3.42,1.14,1.54)
        m.slab((3.46,-7.36,-1.12),2.27,1.47,1.25,"Precast",.14)
        for x in (2.94,4.01):
            m.pipe([(x,-7.55,.10),(x,-7.55,1.12),(x,-7.24,1.40),(x,-6.30,1.40)],.145,"Oxide")
            m.lathe((x,-7.55,.13),[(0,.26),(.062,.26),(.074,.19)],"Stainless",16)
            for a in range(6):
                phase=a*math.tau/6.
                m.lathe((x+.201*math.cos(phase),-7.55+.201*math.sin(phase),.192),[(0,.028),(.027,.028)],"Stainless",6)
            m.tube((x,-7.36,1.54),(x,-7.36,1.97),.028,"Stainless")
            # A standing operator reads the two mechanical dials from the passage to the south.
            m.tube((x,-7.34,1.99),(x,-7.43,1.99),.188,"Brass",36)
            m.tube((x,-7.429,1.99),(x,-7.439,1.99),.161,"Frost",36)
            for tick in range(17):
                angle=math.radians(-130.+tick*16.25)
                xx,zz=math.sin(angle),math.cos(angle)
                reach=.025 if tick%4==0 else .016
                m.beam((x+.143*xx,-7.445,1.99+.143*zz),
                       (x+(.143-reach)*xx,-7.445,1.99+(.143-reach)*zz),.005,.005,"Carbon")
            angle=math.radians(-34. if x<3. else 41.)
            m.beam((x,-7.455,1.99),(x+.118*math.sin(angle),-7.455,1.99+.118*math.cos(angle)),.009,.006,"Oxide")
            m.tube((x,-7.451,1.99),(x,-7.463,1.99),.019,"Brass",16)
        m.slab((0,-6.47,3.78),9.64,1.48,.18,"Oxide",.078)
        for x in (-3.20,0,3.20):m.slab((x,-6.81,3.73),1.23,.19,.069,"WarmLamp",.04)
        for s in (-1.,1.):
            for y in (-4.66,4.66):
                m.beam((s*4.64,y,4.5),(s*4.64,y,8.61),.18,.18,"Oxide")
            m.beam((s*4.64,-4.66,8.64),(s*4.64,4.66,8.64),.20,.21,"Cladding")
        for y in (-4.66,-2.33,0.,2.33,4.66):
            m.beam((-4.64,y,8.74),(4.64,y,9.64),.26,.23,"Oxide")
        m.beam((-.02,0,9.16),(4.91,0,9.68),9.77,.17,"Cladding")


def archive(m):
    # Access panels follow the transverse radius. Each has a dark return below the top sheet.
    for xc in (-3.29,-1.64,0.,1.64,3.29):
        for a in (.82,1.31,1.86,2.34,3.92,5.51):
            def arc(da,r):
                return (xc,r*math.cos(a+da),r*math.sin(a+da))
            m.beam(arc(-.141,4.373),arc(.141,4.373),1.34,.101,"Carbon")
            m.beam(arc(-.129,4.422),arc(.129,4.422),1.207,.064,"Frost")
            for dx in (-.469,.469):
                _,yy,zz=arc(.09,4.47)
                m.slab((xc+dx,yy,zz),.084,.085,.076,"Stainless",.01)
    # Flanged orbital pressure vessel, torispherical endcaps, MLI belts and opposed service towers.
    profile=[(-6.9,.45),(-6.65,2.2),(-5.97,3.5),(-5.08,4.13),(-4.35,4.35),(4.35,4.35),(5.08,4.13),
             (5.97,3.5),(6.65,2.2),(6.9,.45)]
    for (x,r),(xx,rr) in zip(profile,profile[1:]):
        m.tube((x,0,0),(xx,0,0),r,"Frost",32,rr)
        hull=Mesh();hull.tube((x,0,0),(xx,0,0),r,"Frost",12,rr);m.collision.append(hull)
    for x in (-4.4,-3.1,-1.6,0,1.6,3.1,4.4):
        m.tube((x-.08,0,0),(x+.08,0,0),4.44,"Stainless",32)
    for s in (-1,1):
        m.tube((-2.75,s*4.28,0),(2.75,s*4.28,0),.72,"Glazed",20)
        for y in (.53,-.53):
            m.pipe([(-3.45,s*4.04,y),(-2.91,s*4.91,y),(2.87,s*4.91,y),(3.45,s*4.04,y)],.09,"Brass")
    for x in (-2.25,2.25):
        m.lathe((x,0,3.96),[(0,.97),(.26,1.05),(.45,.83),(1.07,.75),(1.25,.94),(1.36,.88)],"Stainless",20)
    m.tube((-7.66,0,0),(-6.46,0,0),1.34,"Oxide",24)
    for x in (-7.65,-7.36,-7.07):
        m.tube((x,0,0),(x+.08,0,0),1.42,"Stainless",24)
    for s in (-1,1):
        for a,b in [((-4.1,-2.,-3.8),(-4.1,-3.8,-5.45)),((-4.1,-3.8,-5.45),(4.1,-3.8,-5.45)),
                    ((4.1,-3.8,-5.45),(4.1,-2.,-3.8))]:
            m.beam((a[0],s*a[1],a[2]),(b[0],s*b[1],b[2]),.26,.32,"Oxide")
    for side in (-1.,1.):
        for x in (-2.35,0.,2.35):
            m.tube((x,side*3.91,1.73),(x,side*4.17,1.88),.50,"Stainless",20)
            m.tube((x,side*4.17,1.88),(x,side*4.22,1.91),.392,"Glazed",20)
        m.pipe([(-4.30,side*3.94,-1.8),(-3.63,side*4.35,-1.55),(2.94,side*4.35,-1.55),
                (3.52,side*4.19,-1.8),(3.71,side*3.89,-2.03)],.125,"Brass")
    for x in (-3.82,-2.26,-.78,.78,2.26,3.82):
        for a in (.72,2.43,3.85,5.56):
            y,z=4.35*math.cos(a),4.35*math.sin(a)
            m.slab((x,y,z),.36,.31,.18,"Stainless",.04)
    # Transverse transfer sleeve links the side laboratory to the station pressure hull.
    m.tube((0,3.57,-.62),(0,6.65,-.62),1.14,"Carbon",24)
    sleeve=Mesh();sleeve.tube((0,3.57,-.62),(0,6.65,-.62),1.14,"Carbon",12);m.collision.append(sleeve)
    for y in (3.93,4.25,4.57,4.89,5.21,5.53,5.85,6.17,6.49):
        m.tube((0,y,-.62),(0,y+.087,-.62),1.19,"Frost",24)
    for x in (-1.22,1.22):
        m.pipe([(x,3.61,-.86),(x,5.63,-1.18),(x,6.62,-1.06)],.097,"Brass")


def return_drawer(m):
    # This equipment sits ON the existing stone return counter. Under-counter drawers belong to the desk.
    m.slab((0,.055,0),3.60,.39,.09,"Stainless",.045)
    m.slab((0,.173,.09),3.54,.13,1.15,"Frost",.06)
    for s in (-1.,1.):
        x=s*1.12
        m.slab((x,.019,.13),1.02,.36,.82,"Carbon",.057)
        for row in range(3):
            z=.18+row*.249
            for dx in (-.23,.23):
                if s<0 and row==2 and dx<0:
                    for dz in (.015,.179):m.slab((x+dx,-.193,z+dz),.404,.071,.013,"Stainless")
                    continue
                reach=.145 if s>0 and row==1 and dx<0 else 0.
                if reach:
                    m.slab((x+dx,-.238,z),.39,.174,.027,"Stainless",.004)
                    for j in (-1,0,1):
                        xx=x+dx+j*.118
                        m.tube((xx,-.294,z+.074),(xx,-.166,z+.074),.046,"Glazed",16)
                m.slab((x+dx,-.178-reach,z),.421,.055,.197,"Frost",.025)
                m.pipe([(x+dx-.068,-.20-reach,z+.085),(x+dx-.068,-.238-reach,z+.085),
                        (x+dx+.068,-.238-reach,z+.085),(x+dx+.068,-.20-reach,z+.085)],.010,"Stainless")
                m.slab((x+dx+.11,-.209-reach,z+.108),.051,.012,.030,"Brass",.004)
        m.slab((x,.013,1.00),1.04,.41,.072,"Stainless",.032)
        m.slab((x,-.117,.966),.89,.078,.032,"WarmLamp",.012)
        for dx in (-.35,-.12,.11,.34):
            m.tube((x+dx,.006,1.07),(x+dx,.006,1.19),.045,"Glazed")
            m.tube((x+dx,.006,1.18),(x+dx,.006,1.21),.05,"Brass")
    # Sealed sample cassette scanner at the middle bay.
    m.slab((0,-.175,.09),.84,.49,.142,"Stainless",.048)
    m.slab((0,.013,.23),.69,.28,.54,"Frost",.052)
    m.slab((0,-.141,.376),.49,.043,.224,"Carbon",.027)
    m.slab((0,-.166,.48),.411,.018,.035,"WarmLamp",.012)
    for x in (-.12,.12):
        m.tube((x,-.288,.246),(x,-.064,.246),.036,"Stainless",12)
    m.pipe([(-1.7,.198,1.20),(-1.7,.198,1.30),(1.70,.198,1.30),(1.70,.198,1.12)],.026,"Oxide")
    m.solid((0,.028,0),3.48,.39,.98)


def press(m):
    for y in (-.035,.038):
        m.slab((-.07,y,.406),.194,.011,.013,"Stainless",.003)
        m.slab((-.145,y,.418),.018,.023,.011,"Brass",.003)
    m.slab((-.073,-.012,.416),.045,.024,.006,"Cladding",.006)
    for x in (-.201,.061):
        m.tube((x-.012,.17,.42),(x+.012,.17,.42),.042,"Brass",24)
        for i in range(12):
            a=math.tau*i/12.
            m.tube((x-.014,.17+.039*math.sin(a),.42+.039*math.cos(a)),
                   (x+.014,.17+.039*math.sin(a),.42+.039*math.cos(a)),.005,"Carbon",6)
    # Digital petrography bench: sample slide stage, column, binocular head, controller.
    m.slab((0,0,0),.72,.59,.055,"Stainless",.05)
    m.slab((-.07,.07,.05),.38,.43,.075,"Frost",.045)
    m.tube((-.07,.19,.12),(-.07,.19,.63),.037,"Stainless",20)
    m.slab((-.07,.035,.36),.25,.32,.045,"Carbon",.025)
    for x in (-.14,.00):m.tube((x,.07,.12),(x,.07,.30),.014,"Stainless")
    m.slab((-.07,-.035,.407),.094,.082,.012,"Glazed",.006)
    m.beam((-.07,.18,.58),(-.07,-.035,.58),.118,.079,"Frost")
    m.tube((-.07,-.043,.55),(-.07,-.043,.506),.049,"Stainless",16)
    for x in (-.102,-.038):
        m.tube((x,-.043,.58),(x,-.125,.663),.024,"Carbon",12)
    m.tube((-.19,.17,.42),(.055,.17,.42),.047,"Carbon",16)
    m.slab((.235,-.04,.06),.17,.26,.054,"Cladding",.022)
    m.slab((.235,-.067,.114),.116,.095,.01,"Glazed")
    for x in (.205,.265):m.tube((x,.034,.114),(x,.034,.126),.014,"Brass")
    m.vertices=[(v[0],v[1],v[2]+.91) for v in m.vertices]
    m.slab((0,0,.84),1.4,.80,.07,"Stainless",.055)
    m.slab((-.33,.03,.38),.52,.57,.45,"Frost",.055)
    for z in (.45,.66):
        m.slab((-.33,-.27,z),.44,.038,.12,"Frost",.015)
        m.tube((-.42,-.31,z+.076),(-.24,-.31,z+.076),.012,"Stainless")
    for x in (-.58,.58):
        for y in (-.29,.29):
            m.slab((x,y,.04),.06,.06,.82,"Stainless",.012)
            m.tube((x,y,0),(x,y,.045),.046,"Carbon")
        m.beam((x,-.29,.31),(x,.29,.31),.04,.05,"Stainless")
    m.pipe([(-.51,.24,.91),(-.51,.24,1.39),(-.43,.17,1.57),(-.25,.04,1.59)],.011,"Stainless")
    m.tube((-.25,.04,1.59),(-.19,-.012,1.55),.053,"Frost")
    for j in range(3):
        x=.45+.067*j
        m.lathe((x,.08,.912),[(0,.023),(.079,.024),(.087,.028),(.10,.025)],"Glazed",12)
        m.lathe((x,.08,1.012),[(0,.025),(.014,.026)],"Stainless",12)
    # Rear work wall: a specimen prep sink, archival trays and a dust-extracted enclosure
    # flank the microscope, leaving its eyepieces and the central visitor sightline clear.
    m.slab((0,.847,.09),5.40,.12,2.71,"Cladding",.065)
    for x in (-2.61,-1.61,.01,1.66,2.61):m.slab((x,.754,.13),.057,.084,2.58,"Stainless",.017)
    for z in (.29,1.55,2.56):m.slab((0,.722,z),5.28,.09,.060,"Stainless",.02)
    for s in (-1.,1.):
        x=s*1.86
        m.slab((x,.29,.07),1.50,.88,.81,"Frost",.052);m.solid((x,.29,.07),1.50,.88,.81)
        m.slab((x,.26,.88),1.64,1.04,.08,"Stainless",.048)
        for dx in (-.38,.38):
            for z in (.20,.48,.70):
                m.slab((x+dx,-.167,z),.66,.049,.14,"Frost",.019)
                m.tube((x+dx-.106,-.204,z+.084),(x+dx+.106,-.204,z+.084),.014,"Stainless",8)
        m.slab((x,.47,1.56),1.62,.61,.085,"Stainless",.041)
        m.slab((x,.47,2.39),1.68,.65,.11,"Frost",.05)
        m.slab((x,.26,2.368),1.35,.107,.027,"WarmLamp",.018)
        for e in (-.76,.76):m.slab((x+e,.46,1.63),.065,.54,.76,"Stainless")
    for i in range(7):
        x=-2.45+i*.195
        m.tube((x,.36,1.66),(x,.36,2.12+(i%3)*.065),.063,"Glazed",16)
        m.tube((x,.36,2.12+(i%3)*.065),(x,.36,2.17+(i%3)*.065),.069,"Brass",16)
    for row in range(3):
        for j in range(3):
            x=1.38+j*.44;z=1.65+.19*row
            m.slab((x,.41,z),.40,.49,.16,"Precast",.021)
            m.slab((x,.147,z+.036),.28,.045,.087,"Oxide",.012)
    m.slab((1.85,.22,.96),.86,.56,.052,"Carbon",.065)
    m.pipe([(2.28,.58,.96),(2.28,.58,1.38),(2.15,.52,1.48),(2.02,.36,1.48),(2.02,.34,1.42)],.022,"Stainless")
    m.slab((-1.86,.31,.96),1.06,.74,.069,"Stainless",.042)
    for b in (-.48,.48):m.slab((-1.86+b,.31,1.025),.042,.69,.46,"Frost",.012)
    m.slab((-1.86,.31,1.48),1.06,.73,.057,"Frost",.024)
    for i in range(4):
        x=-2.19+i*.19;m.tube((x,.03,1.105),(x,.52,1.105),.068,"Precast",12)
    for x in (-2.5,.03,2.50):m.slab((x,.739,2.61),.14,.15,.19,"Oxide",.022)
    m.pipe([(-2.52,.67,2.68),(-2.52,.67,2.86),(2.38,.67,2.86),(2.53,.67,2.72),(2.53,.67,1.08)],.042,"Brass")
    m.solid((0,0,.84),1.4,.80,.07)


def silo(m):
    for j in range(10):
        a=math.tau*j/10.
        x,y=1.69*math.sin(a),1.69*math.cos(a)
        m.tube((x,y,6.19),(x,y,7.05),.037,"Stainless",8)
        for z in (6.66,7.05):m.tube((x,y,z),(1.69*math.sin(a+math.tau/10.),1.69*math.cos(a+math.tau/10.),z),.032,"Oxide",8)
    m.lathe((0,0,.56),[(0,.34),(.1,.34),(.12,.25),(.41,.25),(.48,.38)],"Stainless",16)
    m.slab((0,0,-.45),3.9,3.9,.86,"Precast",.26)
    for x in (-1.13,1.13):
        for y in (-1.13,1.13):
            m.slab((x,y,.39),.26,.24,2.25,"Oxide",.045)
        m.beam((x,-1.14,.48),(x,1.14,2.58),.105,.12,"Oxide")
    m.lathe((0,0,0),[(.92,.28),(1.22,.38),(2.55,1.60),(2.69,1.72),(6.05,1.72),
                      (6.25,1.65),(6.66,.58),(6.70,.39)],"Cladding",28)
    for z in (2.71,3.92,5.12,6.08):m.lathe((0,0,z),[(0,1.735),(.095,1.74)],"Oxide",28)
    m.lathe((0,0,6.65),[(0,.40),(.11,.46),(.16,.42)],"Stainless",16)
    for x in (-.28,.28):m.tube((x,-1.79,.49),(x,-1.79,6.5),.035,"Stainless")
    for i in range(17):
        z=.62+i*.35;m.tube((-.29,-1.79,z),(.29,-1.79,z),.023,"Stainless",8)
    m.pipe([(1.38,1.04,5.72),(1.68,1.24,5.60),(1.78,1.28,5.38),(1.78,1.28,.57)],.105,"Oxide")


def setup_materials():
    for name,color in MATERIALS.items():
        mat=bpy.data.materials.new(name);mat.diffuse_color=(*color,1);mat.use_nodes=True
        bsdf=mat.node_tree.nodes.get("Principled BSDF");bsdf.inputs["Base Color"].default_value=(*color,1)
        bsdf.inputs["Roughness"].default_value=.21 if name=="Glazed" else .65
        base=BASE.get(name,name)
        if base not in SCANS:continue
        maps=SCANS[base]["maps"]; nodes=mat.node_tree.nodes;links=mat.node_tree.links
        source=nodes.new("ShaderNodeTexImage");source.image=bpy.data.images.load(str(ROOT/"Finishes"/maps["Color"]["file"]),check_existing=True)
        if name!=base:
            mix=nodes.new("ShaderNodeMixRGB");mix.blend_type="MULTIPLY";mix.inputs[0].default_value=.88
            pigment=(.80,.89,.92) if name=="Frost" else (.23,.25,.25)
            mix.inputs[2].default_value=(*pigment,1);links.new(source.outputs['Color'],mix.inputs[1])
            if name=="Frost":
                enamel=nodes.new("ShaderNodeMixRGB");enamel.blend_type="ADD";enamel.inputs[0].default_value=1.
                enamel.inputs[2].default_value=(.23,.23,.23,1.);links.new(mix.outputs[0],enamel.inputs[1])
                links.new(enamel.outputs[0],bsdf.inputs["Base Color"])
            else:links.new(mix.outputs[0],bsdf.inputs["Base Color"])
        else:links.new(source.outputs["Color"],bsdf.inputs["Base Color"])
        normal=nodes.new("ShaderNodeTexImage");normal.image=bpy.data.images.load(str(ROOT/"Finishes"/maps["Normal"]["file"]),check_existing=True)
        normal.image.colorspace_settings.name='Non-Color';relief=nodes.new("ShaderNodeNormalMap")
        # DirectX source normals become OpenGL tangent normals in Blender.
        separate=nodes.new('ShaderNodeSeparateColor');invert=nodes.new('ShaderNodeMath');invert.operation='SUBTRACT';invert.inputs[0].default_value=1.
        combine=nodes.new('ShaderNodeCombineColor');links.new(normal.outputs['Color'],separate.inputs[0]);links.new(separate.outputs[1],invert.inputs[1])
        for a,b in [(separate.outputs[0],combine.inputs[0]),(invert.outputs[0],combine.inputs[1]),(separate.outputs[2],combine.inputs[2])]:links.new(a,b)
        links.new(combine.outputs[0],relief.inputs['Color']);links.new(relief.outputs[0],bsdf.inputs['Normal'])
        tex=nodes.new('ShaderNodeTexImage');tex.image=bpy.data.images.load(str(ROOT/"Calibrated"/("T_"+base+"ORM.png")),check_existing=True)
        tex.image.colorspace_settings.name='Non-Color';split=nodes.new('ShaderNodeSeparateColor');links.new(tex.outputs[0],split.inputs[0])
        links.new(split.outputs[1],bsdf.inputs['Roughness'])
        if name not in ("Frost","Carbon"):links.new(split.outputs[2],bsdf.inputs['Metallic'])


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene=bpy.context.scene;scene.unit_settings.system="METRIC";scene.unit_settings.scale_length=1.
    setup_materials()
    assets={"MeridianGallery":(lambda m:city(m,"gallery"),.045),"MeridianFinTower":(lambda m:city(m,"fin"),.045),
            "MeridianRotunda":(lambda m:city(m,"rotunda"),.036),"CityPodium":(podium,.06),"CityCrown":(crown,.045),
            "SkyGateCrown":(lambda m:city_apex(m,"gate"),.048),"TerracedCrown":(lambda m:city_apex(m,"terrace"),.048),
            "DiagonalCrown":(lambda m:city_apex(m,"gable"),.048),"MeridianAvenueBay":(avenue,.027),
            "MeridianConservatory":(conservatory,.05),"CivicBeacon":(beacon,.12),"TerminalHall":(terminal,.046),
            "SatellitePier":(lambda m:terminal(m,True),.043),"MaintenanceHangar":(hangar,.055),"RailGuideway":(rail,.013),
            "CarriageFittings":(carriage,.003),"RedbankMill":(mill,.038),"ColdstepHabitat":(habitat,.034),
            "AshgateKiln":(kiln,.043),"RedbankCompressor":(lambda m:utilities(m,"ore"),.023),
            "ColdstepReservoir":(lambda m:utilities(m,"ice"),.025),"AshgateScrubber":(lambda m:utilities(m,"heat"),.029),
            "ArchivePressureNode":(archive,.025),"ArchiveReturnRack":(return_drawer,.004),
            "ExchangeOpticalBench":(press,.003),"QuarryBatchSilo":(silo,.018)}
    if EXPORT-set(assets):raise ValueError(f"Unknown architecture export {EXPORT-set(assets)}")
    receipt={}
    for name,(fn,bevel) in assets.items():
        m=Mesh();fn(m);receipt[name]=m.asset(name,bevel)
        print(name,receipt[name],flush=True)
    distant=ROOT/"Distant";distant.mkdir(exist_ok=True)
    for name in ("MeridianGallery","MeridianFinTower","MeridianRotunda","CityPodium","CityCrown","RailGuideway",
                 "SkyGateCrown","TerracedCrown","DiagonalCrown","MeridianAvenueBay"):
        shell=Mesh()
        if name=="MeridianRotunda":
            shell.lathe((0,0,0),[(0,17.7),(15.2,17.7)],"Glazed",12,1.22)
            shell.lathe((0,0,0),[(0,18.),(.80,18.)],"Limestone",12,1.22)
        elif name=="CityPodium":
            shell.slab((0,0,0),32.,41.,5.35,"Glazed",2)
            shell.slab((0,0,5.25),36,44,.75,"Limestone",2.)
        elif name=="CityCrown":
            shell.slab((0,0,0),35.,43.,1.2,"Limestone",2.7)
            shell.slab((0,0,1.2),22.,26.,1.72,"Cladding",2.)
        elif name=="RailGuideway":
            shell.profile([(-2.88,-.1),(2.88,-.1),(2.88,-.42),(1.1,-2.19),(-1.1,-2.19),(-2.88,-.42)],-12.5,12.5,"Precast")
        elif name in ("SkyGateCrown","TerracedCrown","DiagonalCrown"):
            city_apex(shell,{"SkyGateCrown":"gate","TerracedCrown":"terrace","DiagonalCrown":"gable"}[name],True)
        elif name=="MeridianAvenueBay":
            avenue(shell,True)
        else:
            shell.slab((0,0,0),32.6,40.9,15.20,"Glazed",2.8 if name=="MeridianGallery" else 5.2)
            for z in (0.,7.6):
                shell.slab((0,0,z),35.,43.5,.86,"Limestone",2.8 if name=="MeridianGallery" else 5.0)
        receipt[name]["distant_triangles"]=shell.asset(name+"_Distant",0,distant)["triangles"]
        bpy.data.objects.remove(bpy.context.view_layer.objects.active,do_unlink=True)
    (ROOT/"ArchitectureMeshes.json").write_text(json.dumps(receipt,indent=2)+"\n")
    # Keep all industrial models in one editable source; individual objects retain their local origin.
    for img in bpy.data.images:
        if img.filepath:img.filepath="//"+Path(img.filepath).relative_to(ROOT).as_posix()
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(ROOT/"CivilArchitecture.blend"),compress=True)


if __name__=="__main__":
    main()
