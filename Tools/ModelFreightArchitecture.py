"""Freight kit in metres. The entrance of each building points along negative X."""
import math
import os
import runpy
from pathlib import Path
import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree

OUT = Path(__file__).resolve().parents[1] / "ArtSource/Freight"
FINISH = ("Shell","Clay","Bone","Frame","Tread","Grille","Glass","Stripe",
          "Refinery","Security","MineID","Lamp","Deck","Handling","Pipe","Liner")
STRIPS = {"MineID":(10,0,124), "Airlock":(10,124,248),
          "Service":(10,248,372), "Shipping":(10,372,496),
          "Lamp":(11,0,115), "Stop":(11,115,180), "Go":(11,180,245),
          "Amber":(11,245,310), "Blue":(11,310,496)}


def contact_shade(mesh):
    """Bake soft, local contact shadows into the kit, independent of the star.

    Keep sky-facing surfaces clean. Cast from slightly inside each polygon so
    that overlapping rivets and the lips of plates do not shade their own edge.
    Nine short rays per corner are sufficient for this low-frequency term.
    """
    tree = BVHTree.FromPolygons([v.co[:] for v in mesh.vertices],
                                [p.vertices[:] for p in mesh.polygons])
    shade=mesh.color_attributes.new(name="FreightContact",type="FLOAT_COLOR",domain="CORNER")
    samples=[(0.,0.,1.)]
    for i in range(8):
        t=math.tau*i/8
        c=.48 if i%2 else .80
        samples.append((math.cos(t)*math.sqrt(1-c*c),math.sin(t)*math.sqrt(1-c*c),c))
    for face in mesh.polygons:
        n,center=face.normal,face.center
        u=n.orthogonal().normalized()
        v=n.cross(u)
        directions=[u*x+v*y+n*z for x,y,z in samples]
        for i in face.loop_indices:
            p=mesh.vertices[mesh.loops[i].vertex_index].co
            at=p+(center-p).normalized()*min(.019,(center-p).length*.35)+n*.005
            occlusion=0.
            for d in directions:
                distance=tree.ray_cast(at,d,1.65)[3]
                if distance is not None:
                    occlusion+=1./(1.+distance*2.25)
            value=max(.31,1.-occlusion*.094)
            shade.data[i].color=(value,value,value,1.)


class Kit:
    def __init__(self):
        self.vertices, self.faces, self.uvs = [], [], []

    def face(self, ids, finish, smooth=False):
        points = [Vector(self.vertices[i]) for i in ids]
        normal = (points[1]-points[0]).cross(points[2]-points[0]).normalized()
        right = Vector((-normal.y, normal.x, 0)).normalized() if abs(normal.z)<.995 else Vector((1,0,0))
        up = normal.cross(right).normalized()
        uv = [(p.dot(right),p.dot(up)) for p in points]
        self.faces.append((ids,smooth))
        self.uvs.append(self.tile(uv,finish))

    def recess(self, low, high):
        """Cut a rectangular opening through overlapping skins, keeping UVs on each fragment.

        The matching room insert supplies the floor, reveals and inside faces.
        Splitting only faces touching the opening preserves the rest of the atlas.
        """
        faces, uvs = self.faces, self.uvs
        self.faces, self.uvs = [], []
        def emit(points, smooth):
            if len(points) < 3:
                return
            self.faces.append(([index for index, uv in points], smooth))
            self.uvs.append([uv for index, uv in points])
        for (indices, smooth), coords in zip(faces, uvs):
            polygon = list(zip(indices, coords))
            if any(max(self.vertices[j][axis] for j in indices) <= low[axis] or
                   min(self.vertices[j][axis] for j in indices) >= high[axis] for axis in range(3)):
                emit(polygon, smooth)
                continue
            for axis in range(3):
                for bound, direction in ((low[axis], 1), (high[axis], -1)):
                    inside, outside = [], []
                    for (a, uv), (b, other) in zip(polygon, polygon[1:] + polygon[:1]):
                        p, q = self.vertices[a], self.vertices[b]
                        da, db = direction*(p[axis]-bound), direction*(q[axis]-bound)
                        if da >= 0:
                            inside.append((a, uv))
                        if da <= 0:
                            outside.append((a, uv))
                        if da*db < 0:
                            t = da/(da-db)
                            edge = (len(self.vertices), tuple(x+t*(y-x) for x, y in zip(uv, other)))
                            self.vertices.append(tuple(x+t*(y-x) for x, y in zip(p, q)))
                            inside.append(edge)
                            outside.append(edge)
                    emit(outside, smooth)
                    polygon = inside

    @staticmethod
    def tile(uv, finish):
        # Cell padding plus a two-texel inset isolates the trim through mip levels.
        strip = STRIPS.get(finish)
        idx = strip[0] if strip else FINISH.index(finish)
        us, vs = zip(*uv)
        def relative(v, values):
            return (v-min(values))/max(.00001,max(values)-min(values))
        bottom,span=((1.-(strip[2]+1)/512.,(strip[2]-strip[1]-15)/512.)
                     if strip else (.02,.96))
        return [((idx%4+.02+.96*relative(u,us))/4,
                 (3-idx//4+bottom+span*relative(v,vs))/4) for u,v in uv]

    def rings(self, rings, finish, smooth=False, caps=True):
        first=len(self.vertices)
        rings=[list(r) for r in rings]
        for ring in rings:
            self.vertices.extend([tuple(p) for p in ring])
        n=len(rings[0])
        if caps:
            self.face(list(reversed(range(first,first+n))),finish)
        for j in range(len(rings)-1):
            lo=first+j*n
            for i in range(n):
                k=(i+1)%n
                self.face([lo+i,lo+k,lo+n+k,lo+n+i],finish,smooth)
        if caps:
            last=first+(len(rings)-1)*n
            self.face(list(range(last,last+n)),finish)

    def box(self, center, size, finish, bevel=.035, axes=None):
        a,b,h=(v*.5 for v in size)
        c=min(bevel,a*.35,b*.35,h*.45)
        # Clipped corners, chamfered shoulders and vertical wall faces.
        def ring(z, inset):
            w,d=a-inset,b-inset
            clip=max(c*.33,c-inset*.65)
            coords=[(-w+clip,-d),(w-clip,-d),(w,-d+clip),(w,d-clip),
                    (w-clip,d),(-w+clip,d),(-w,d-clip),(-w,-d+clip)]
            return [Vector(center)+(axes@Vector((x,y,z)) if axes else Vector((x,y,z))) for x,y in coords]
        self.rings([ring(-h,c),ring(-h+c,0),ring(h-c,0),ring(h,c)],finish)

    def beam(self, a, b, width, depth, finish, bevel=.035):
        a,b=Vector(a),Vector(b)
        orient=(b-a).to_track_quat('Z','Y').to_matrix()
        self.box((a+b)/2,(width,depth,(b-a).length),finish,bevel,orient)

    def cylinder(self, x,y, profile, finish, sides=20):
        rings=[[(x+r*math.cos(i*math.tau/sides),y+r*math.sin(i*math.tau/sides),z)
                for i in range(sides)] for z,r in profile]
        self.rings(rings,finish,True)

    def barrel(self,y,z,profile,finish,sides=16):
        self.rings([[(x,y+r*math.cos(i*math.tau/sides),z+r*math.sin(i*math.tau/sides))
                     for i in range(sides)] for x,r in profile],finish,True)

    def stencil(self,x,y,z,w,h,finish,inward=False):
        """Print on either lateral face of the pressure vessel."""
        first=len(self.vertices)
        sign=1 if (y<0)!=inward else -1
        self.vertices.extend([(x+sign*u*w/2,y,z+v*h/2)
                              for u,v in ((-1,-1),(1,-1),(1,1),(-1,1))])
        self.face(list(range(first,first+4)),finish)

    def hull(self, x0, x1, width, low, high, shoulder, finish, cy=0):
        w=width*.5
        section=[(-w+.28,low),(w-.28,low),(w,low+.28),(w,high-shoulder),
                 (w-shoulder,high),(-w+shoulder,high),(-w,high-shoulder),(-w,low+.28)]
        self.rings([[(x,cy+y,z) for y,z in section] for x in (x0,x1)],finish)

    def side_plate(self, y, thickness, outline, finish):
        # CCW in X/Z has normal -Y; build the solid toward negative Y.
        self.rings([[(x,side,z) for x,z in outline] for side in (y+thickness/2,y-thickness/2)],finish)

    def plaque(self,x,y,z,w,h,finish):
        # Negative X face. Horizontal is -Y when viewed from outside in Blender.
        start=len(self.vertices)
        self.vertices.extend([(x,y+w/2,z-h/2),(x,y-w/2,z-h/2),
                              (x,y-w/2,z+h/2),(x,y+w/2,z+h/2)])
        self.face(list(range(start,start+4)),finish)

    def export(self, label):
        self.compact()
        mesh=bpy.data.meshes.new(label)
        mesh.from_pydata(self.vertices,[],[f for f,_ in self.faces])
        mesh.update()
        uv=mesh.uv_layers.new(name="FreightFinish")
        detail=mesh.uv_layers.new(name="SurfaceMetres")
        for poly,(_,smooth),coords in zip(mesh.polygons,self.faces,self.uvs):
            poly.use_smooth=smooth
            normal=poly.normal
            across=Vector((-normal.y,normal.x,0)).normalized() if abs(normal.z)<.995 else Vector((1,0,0))
            along=normal.cross(across)
            for loop,pair in zip(poly.loop_indices,coords):
                uv.data[loop].uv=pair
                p=mesh.vertices[mesh.loops[loop].vertex_index].co
                detail.data[loop].uv=(p.dot(across)/2.8,p.dot(along)/2.8)
        contact_shade(mesh)
        obj=bpy.data.objects.new(label,mesh)
        bpy.context.collection.objects.link(obj)
        mesh.materials.append(bpy.data.materials.new("FreightFinish"))
        bpy.context.view_layer.objects.active=obj
        obj.select_set(True)
        bpy.ops.export_scene.fbx(filepath=str(OUT/(label+".fbx")),use_selection=True,
                                 bake_anim=False,axis_forward="-Y",axis_up="Z",mesh_smooth_type="FACE",
                                 colors_type="LINEAR")
        print("FREIGHT_ARCHITECTURE",label,len(mesh.polygons),"faces")

    def compact(self):
        used = sorted({index for face, smooth in self.faces for index in face})
        renumber = {old:new for new, old in enumerate(used)}
        self.vertices = [self.vertices[i] for i in used]
        self.faces = [([renumber[i] for i in face], smooth) for face, smooth in self.faces]


def cabin(k):
    # Independent jack shoes leave daylight below the pressure vessel.
    for x in (-4.4,.15,4.4):
        for y in (-2.35,2.35):
            k.box((x,y,.18),(1.23,1.07,.36),"Frame",.13)
            k.cylinder(x,y,[(.33,.46),(.42,.46),(.47,.30),(1.21,.30)],"Pipe",16)
            for z in (.49,.61,.73):
                k.cylinder(x,y,[(z,.34),(z+.066,.34)],"Frame",16)
            k.box((x,y,1.19),(1.02,1.08,.77),"Frame",.09)
            k.box((x,y,.88),(1.07,1.14,.13),"Shell",.02)
            k.box((x,y,.394),(.96,.93,.065),"Handling",.012)
            k.beam((x-.57,y,1.65),(x-.18,y,.87),.19,.24,"Frame")
        k.box((x,0,1.27),(.64,5.85,.44),"Frame",.07)
    k.hull(-5.34,5.49,4.69,1.01,1.71,.16,"Frame")
    for s in (-1,1):
        k.barrel(s*2.88,1.31,[(-4.82,.13),(4.92,.13)],"Pipe",10)
        for x in (-4.4,-2.27,.15,2.29,4.40):
            k.barrel(s*2.88,1.31,[(x-.085,.18),(x+.085,.18)],"Frame",10)
        k.box((-2.29,s*2.70,1.32),(2.14,.79,.58),"Handling",.085)
        k.stencil(-2.29,s*3.099,1.32,1.28,.30,"Service")
    k.hull(-5.45,5.52,5.92,1.42,5.15,.66,"Liner")
    # Discrete pressure bays, sprung orange shoulders and a deep seal at every frame.
    for x in (-4.27,-2.13,.01,2.15,4.29):
        k.hull(x-.99,x+.99,6.08,1.65,5.22,.72,"Shell")
        k.hull(x-.99,x+.99,6.17,4.22,5.32,.73,"Clay")
        k.hull(x-1.115,x-1.00,6.29,1.52,5.41,.78,"Frame")
        for y in (-3.06,3.06):
            s=1 if y>0 else -1
            k.box((x,y,3.03),(1.75,.08,1.86),"Frame",.03)
            k.box((x,y+.056*s,3.09),(1.50,.10,1.53),"Handling" if x>2 else "Shell",.09)
            k.box((x,y+.12*s,3.50),(1.17,.045,.46),"Grille" if x<0 else "Glass",.035)
            k.box((x-.53,y+.11*s,2.55),(.30,.055,.12),"Stripe",.015)
        k.box((x,.2,5.34),(1.67,2.40,.12),"Grille")
        # Removable shoulder cassettes, with separate straps, lock dogs and a
        # recessed duct. Their fastening points follow the bay's real dimensions.
        for sign in (-1,1):
            y=sign*3.16
            k.beam((x-.68,y,2.27),(x-.68,y,3.82),.11,.10,"Frame",.016)
            k.beam((x+.68,y,2.27),(x+.68,y,3.82),.11,.10,"Frame",.016)
            for dx in (-.68,.68):
                k.box((x+dx,y+sign*.062,2.65),(.15,.09,.21),"Pipe",.018)
            k.box((x,y+sign*.045,4.06),(1.34,.12,.12),"Liner",.014)
            k.beam((x-.77,sign*2.99,4.58),(x-.77,sign*2.41,5.17),.13,.09,"Frame",.018)
        if x>1.:
            k.box((x,-1.52,6.45),(1.38,.88,.095),"Grille",.024)
    for y in (-2.73,2.73):
        k.beam((-5.2,y,1.56),(5.22,y,1.56),.24,.24,"Pipe")
    # The asymmetric twin compressor housings keep a cylindrical end casing
    # and a raised intake. The outboard side carries the inspection ladder.
    for x in (1.3,3.52):
        k.hull(x-1.08,x+1.08,2.29,4.96,6.43,.42,"Clay",cy=-1.53)
        for dx in (-.78,.79):
            k.hull(x+dx-.07,x+dx+.07,2.40,5.03,6.51,.43,"Frame",cy=-1.53)
            k.box((x+dx,-2.77,5.64),(.20,.21,.37),"Pipe",.04)
        k.box((x,-2.692,5.71),(1.25,.074,.47),"Shell")
        k.stencil(x,-2.735,5.7,1.07,.31,"Service")
    k.barrel(-1.53,5.72,[(.007,.60),(.06,.72),(.24,.72)],"Frame",20)
    k.barrel(-1.53,5.72,[(-.061,.53),(.012,.54)],"Pipe",20)
    k.barrel(-1.53,5.72,[(-.108,.46),(-.057,.46)],"Grille",20)
    for y in (1.42,1.84):
        k.barrel(y,5.44,[(-4.97,.124),(.04,.124)],"Pipe",10)
        for x in (-4.36,-2.13,-.061):
            k.box((x,y,5.42),(.12,.34,.35),"Frame",.04)
    k.box((-3.04,-1.36,5.42),(2.76,1.52,.21),"Frame",.10)
    for j in range(6):
        k.box((-4.12+j*.43,-1.36,5.55),(.32,1.35,.09),"Blue",.021)
    # Closed loop of overhanging canopy, seals and replaceable cheek plates.
    for side in (-1,1):
        k.side_plate(side*2.17,.88,[(-6.01,4.18),(-5.62,4.07),(-4.67,4.19),
                     (-4.67,4.80),(-5.57,4.98),(-6.29,4.78)],"Shell")
        k.beam((-5.98,side*1.74,4.34),(-6.38,side*1.32,4.69),.24,.18,"Frame")
        k.box((-5.83,side*1.74,3.18),(.36,.38,2.25),"Frame",.085)
        k.box((-6.02,side*1.74,3.43),(.12,.22,.52),"Handling",.035)
        k.box((-6.10,side*1.74,3.42),(.061,.122,.37),"Lamp",.012)
        for z in (2.16,2.39,3.95):
            k.box((-6.038,side*1.74,z),(.12,.44,.106),"Pipe",.02)
    # Walkable boarding ramp, inset door and threshold lamps.
    k.hull(-5.71,-5.38,3.73,1.63,4.92,.45,"Frame")
    k.plaque(-5.722,0,3.26,2.67,2.85,"Bone")
    k.plaque(-5.734,0,3.13,1.99,2.5,"Handling")
    k.plaque(-5.742,0,3.68,1.52,.41,"Glass")
    # Split pressure door, sill, two jambs and the projecting inspection hood.
    k.box((-5.765,0,3.07),(.045,.064,2.14),"Frame",.009)
    for sign in (-1,1):
        k.box((-5.80,sign*1.14,3.10),(.15,.16,2.70),"Bone",.025)
        k.box((-5.89,sign*1.14,2.86),(.06,.11,.35),"Frame",.01)
        k.beam((-5.92,sign*1.15,4.35),(-6.17,sign*.98,4.56),.16,.18,"Frame")
    k.box((-5.99,0,4.61),(.52,2.84,.24),"Frame",.055)
    k.plaque(-6.255,0,4.60,1.19,.22,"Airlock")
    k.box((-6.14,0,4.47),(.15,.81,.065),"Lamp",.012)
    k.box((-6.08,0,1.60),(1.24,3.25,.29),"Tread")
    k.hull(-6.45,-5.20,4.68,4.77,5.17,.34,"Clay")
    k.box((-6.49,0,4.845),(.16,3.59,.22),"Frame",.04)
    for y in (-1.17,1.17):
        k.box((-6.578,y,4.84),(.038,.92,.102),"Handling",.009)
    k.box((-6.59,0,4.84),(.048,.69,.073),"Amber",.012)
    for y in (-1.53,1.53):
        k.beam((-12.,y,.14),(-6.65,y,1.67),.20,.28,"Frame")
        k.beam((-10.85,y,.91),(-6.75,y,2.42),.09,.10,"Pipe")
        for x in (-10.85,-8.8,-6.8):
            z=.19+(x+12)*.274
            k.beam((x,y,z),(x,y,z+.74),.07,.07,"Pipe",.015)
        s=1 if y>0 else -1
        k.side_plate(y+s*.05,.24,[(-11.98,.08),(-6.62,1.52),(-6.42,2.55),
                                    (-7.10,2.60),(-9.5,1.43),(-11.98,.40)],"Frame")
        k.beam((-7.56,y+s*.13,2.26),(-6.67,y+s*.13,2.52),.12,.11,"Clay")
        k.box((-6.68,y,2.38),(.27,.18,.19),"Lamp")
        k.beam((-11.94,y+s*.19,.35),(-7.09,y+s*.19,2.55),.105,.12,"Pipe",.016)
        for j in range(4):
            x=-10.97+j*1.02
            z=.52+(x+10.97)*.33
            k.beam((x-.21,y+s*.182,z-.075),(x+.21,y+s*.182,z+.075),.042,.098,"Handling",.008)
            k.box((x,y-s*.151,z-.076),(.19,.081,.07),"Lamp",.014)
        k.box((-12.05,y,.285),(.18,.25,.39),"Frame",.044)
        k.box((-12.10,y,.50),(.093,.12,.072),"Amber",.013)
    # Where a cabin stands directly on rock the first tread can sit higher
    # than the suit's 32 cm step, especially on the wider workshop variant.
    k.box((-12.255,0,-.095),(.46,2.87,.25),"Handling",.012)
    for i in range(19):
        x=-11.91+i*.286
        k.box((x,0,.07+i*.079),(.315,2.87,.16),"Tread",.018)
        k.box((x-.111,0,.15+i*.079),(.056,2.71,.021),"Pipe",.005)
    # The clipped service blade is deliberately asymmetric, with louvred intercom boxes.
    y=3.52
    k.box((-4.3,y,1.1),(.82,.86,2.20),"Frame")
    k.beam((-4.3,y,1.7),(-4.3,y,6.74),.41,.46,"Clay")
    k.beam((-4.3,y,6.48),(-3.52,y,8.76),.48,.44,"Clay")
    k.beam((-3.52,y,8.76),(-2.66,y,9.57),.26,.42,"Clay")
    k.side_plate(y,.55,[(-4.61,5.71),(-3.97,5.81),(-3.27,7.76),(-2.66,9.55),
                        (-3.76,8.70),(-4.61,7.58)],"Clay")
    for i in range(3):
        x=-4.26+i*.21
        k.box((x,y,6.40+i*.77),(.82,.68,.60),"Frame",.06)
        k.box((x-.415,y,6.40+i*.77),(.114,.82,.49),"Shell",.035)
        k.plaque(x-.481,y,6.405+i*.77,.66,.226,"Service" if i==1 else "MineID")
        k.box((x-.48,y+.24,6.27+i*.77),(.053,.14,.067),"Amber" if i==0 else "Lamp",.01)
        k.beam((x-.53,y-.37,6.65+i*.77),(x-.53,y+.37,6.65+i*.77),.091,.095,"Frame")
        k.plaque(x-.414,y,6.41+i*.77,.55,.22,"Grille")
        k.box((x,y+.354,6.46+i*.77),(.57,.064,.24),"Liner",.022)
        for channel in range(2):
            k.box((x-.11+channel*.20,y+.398,6.44+i*.77),(.13,.035,.062),"Lamp",.006)
    k.beam((-4.43,y+.23,1.65),(-4.43,y+.23,5.85),.09,.09,"Pipe",.015)
    k.beam((-4.71,y-.21,1.05),(-4.71,y-.21,6.09),.14,.14,"Frame",.018)
    k.beam((-4.71,y-.21,6.09),(-3.66,y-.21,8.64),.15,.15,"Frame",.018)
    k.beam((-3.61,y,8.66),(-2.64,y,9.54),.19,.56,"Frame",.024)
    k.box((-2.73,y,9.49),(.145,.33,.086),"Stop")
    k.plaque(-5.724,2.32,3.20,1.01,.54,"MineID")
    # The exposed end frame carries two diagonal crash struts and a recessed sill.
    for side in (-1,1):
        k.beam((-5.89,side*1.54,1.68),(-5.85,side*2.42,2.58),.25,.22,"Shell")
        k.beam((-5.83,side*2.43,2.59),(-5.82,side*2.43,4.02),.28,.19,"Frame")
        k.box((-5.95,side*2.41,3.39),(.08,.22,.70),"Tread")
        k.box((-5.98,side*2.41,3.66),(.07,.24,.09),"Lamp",.01)
    # Skirt armour hangs from the pressure bays. Offset cut-outs reveal the
    # transverse beams, feet and the long return line below the cabin.
    for side in (-1,1):
        for i,x in enumerate((-4.20,-1.72,.76,3.24)):
            z=2.43 if i in (1,2) else 2.14
            outline=[(x-.83,1.51),(x+.24,1.42),(x+1.02,1.95),
                     (x+1.02,z+.28),(x-.66,z+.28),(x-.93,z-.08)]
            k.side_plate(side*3.21,.18,outline,"Shell")
            k.box((x+.12,side*3.32,z+.13),(1.21,.055,.105),"Clay",.016)
        for x in (-4.19,.68,3.17):
            k.beam((x,side*2.66,1.83),(x+.53,side*2.66,.75),.24,.23,"Frame")
        # Offset radiator at the airlock. Keep the two real glazing apertures clear.
        k.side_plate(side*3.41,.48,[(-4.97,2.05),(-4.44,1.73),(-3.76,1.77),
                    (-3.40,2.28),(-3.40,4.35),(-3.94,4.78),(-4.71,4.60),(-4.97,4.21)],"Shell")
        k.box((-4.19,side*3.67,3.20),(1.17,.13,2.01),"Frame",.057)
        for j in range(7):
            k.box((-4.19,side*3.765,2.55+j*.185),(.93,.17,.087),"Handling",.022)
        k.box((-4.19,side*3.73,4.13),(1.05,.12,.18),"Clay",.035)
        k.box((-2.13,side*3.27,3.),(1.71,.15,1.81),"Shell",.13)
        k.stencil(-2.13,side*3.355,3.22,1.29,.42,"MineID")
        for x in (.01,2.15):
            k.box((x,side*3.32,4.085),(1.79,.59,.119),"Frame",.039)
            k.box((x,side*3.58,4.086),(1.52,.09,.121),"Clay",.021)
        for x in (-3.19,-1.06,1.08,3.22):
            k.box((x,side*3.25,3.05),(.19,.36,2.68),"Frame",.058)
            for z in (2.31,3.88):
                k.box((x,side*3.442,z),(.28,.15,.19),"Pipe",.027)
                k.box((x,side*3.538,z),(.09,.076,.105),"Frame",.02)
    # Rear exchanger: an asymmetric package with actual fins and two feed elbows.
    k.hull(4.67,6.24,2.08,2.09,4.26,.34,"Frame",cy=-2.24)
    for j in range(9):
        k.box((4.82+j*.152,-3.32,3.15),(.071,.27,1.50),"Pipe",.012)
    for z in (2.38,3.94):
        k.beam((5.26,-2.98,z),(6.41,-2.98,z),.18,.18,"Pipe")
        k.beam((6.41,-2.98,z),(6.41,-1.48,z),.18,.18,"Pipe")
    k.hull(4.49,6.06,2.38,4.40,5.36,.35,"Clay",cy=1.20)
    for x in (4.68,5.87):
        k.hull(x-.065,x+.065,2.50,4.32,5.42,.37,"Frame",cy=1.20)
    k.recess((-5.69,-2.73,1.71),(4.80,2.73,4.55))
    k.recess((-6.04,-1.01,1.71),(-5.46,1.01,4.08))
    for x in (.01,2.15):
        k.recess((x-.63,-3.6,2.83),(x+.63,3.6,3.98))


def container(k, coat="Handling"):
    k.box((0,0,1.27),(5.93,2.35,2.44),coat,.09)
    for s in (-1,1):
        for i in range(13):
            k.box((-2.76+i*.46,s*1.195,1.28),(.17,.075,2.06),coat,.028)
        for z in (.13,2.43):
            k.box((0,s*1.18,z),(6.01,.16,.16),"Frame")
        for y in (-.59,.59):
            k.box((s*3.001,y,1.29),(.085,1.07,2.16),"Shell")
            k.box((s*3.062,y,1.30),(.075,.07,2.06),"Pipe",.018)
        for y in (-1.1,1.1):
            for z in (.17,2.43):
                k.box((s*2.92,y,z),(.23,.23,.30),"Bone")
    k.plaque(-3.056,.62,1.64,.69,.23,"Shipping")
    for y in (-1.248,1.248):
        k.stencil(1.68,y,1.93,1.74,.45,"Shipping")
    for i in range(6):
        k.box((-2.25+i*.9,0,2.5),(.14,2.14,.09),coat,.013)


def service_pod(k):
    for x in (-2.82,2.82):
        for y in (-1.43,1.43):
            k.box((x,y,.27),(.8,.72,.54),"Frame")
    k.hull(-3.39,3.38,3.51,.43,3.06,.52,"Shell")
    for x in (-2.52,-.84,.84,2.52):
        k.hull(x-.79,x+.79,3.61,2.19,3.19,.48,"Clay")
        k.box((x,-1.78,1.55),(1.42,.10,1.31),"Handling")
        k.box((x,-1.84,1.79),(1.18,.06,.62),"Grille")
        k.box((x,.34,3.24),(1.19,1.73,.15),"Grille")
    for x in (-3.34,-1.68,0,1.68,3.34):
        k.hull(x-.08,x+.08,3.71,.45,3.28,.55,"Frame")
    k.box((-3.49,0,2.98),(.46,2.9,.34),"Frame",.06)
    k.plaque(-3.728,0,2.98,1.34,.27,"Service")
    for s in (-1,1):
        k.box((-3.51,s*1.56,1.65),(.38,.35,2.08),"Frame",.072)
        k.box((-3.71,s*1.56,2.31),(.07,.106,.4),"Lamp",.017)
        k.box((.84,s*1.98,2.63),(1.8,.39,.108),"Shell",.03)
        k.barrel(s*1.83,.81,[(-2.93,.074),(2.93,.074)],"Pipe",10)
        for x in (-2.57,-.84,2.52):
            k.box((x,s*1.82,1.61),(1.26,.18,1.28),"Frame",.07)
            k.box((x,s*1.94,1.68),(1.12,.12,1.03),"Blue" if x<0 else "Grille",.042)
            k.box((x,s*2.025,1.31),(.79,.061,.095),"Pipe",.016)
    k.barrel(-.86,3.37,[(-2.97,.22),(-2.84,.37),(1.89,.37),(2.04,.23)],"Clay")
    for x in (-2.53,-.84,1.64):
        k.barrel(-.86,3.37,[(x-.064,.41),(x+.064,.41)],"Frame")
    for y in (-1.25,1.25):
        k.beam((-3.42,y,.79),(-4.04,y,.79),.28,.28,"Pipe")
    k.recess((-3.38,-1.565,.50),(3.21,1.565,2.86))
    k.recess((-3.64,-.98,.50),(-3.26,.98,2.79))
    k.recess((.09,-2.1,1.39),(1.59,2.1,2.53))
    for i in range(3):
        k.box((-4.36+.345*i,0,.0875+i*.175),(.365,2.03,.175),"Tread",.012)
        k.box((-4.515+.345*i,0,.175+i*.175),(.044,1.96,.012),"Stripe",.004)


def service_road(k):
    for y in (-4.06,4.06):
        k.box((0,y,.035),(11.94,8.08,.07),"Liner",.015)
    for side in (-1,1):
        for edge in (7.32,7.54):
            k.box((0,side*edge,.083),(11.97,.068,.028),"Bone",.005)
        k.box((0,side*7.92,.092),(11.96,.31,.044),"Grille",.008)
        for x in (-4.,0.,4.):
            k.box((x,side*7.88,.127),(.46,.09,.031),"Frame",.005)
            k.box((x,side*7.86,.145),(.14,.062,.018),"Lamp",.004)
        for offset in (3.33,4.91):
            k.box((0,side*offset,.073),(11.92,.19,.005),"Liner",.001)
    k.box((0,0,.083),(11.97,.078,.028),"Bone",.005)
    for x in (-3.,3.):
        k.box((x,0,.105),(.33,.148,.031),"Frame",.006)
        k.box((x,0,.125),(.116,.118,.019),"Lamp",.005)

def ops_pylon(k):
    # Field-readable station ID panel on a narrow folded, free-standing spine.
    k.box((.08,0,.14),(1.18,1.86,.28),"Tread",.09)
    k.box((.10,.64,1.42),(.44,.34,2.57),"Frame",.07)
    k.box((.08,-.64,1.02),(.38,.28,1.95),"Frame",.06)
    k.hull(-.22,.27,2.76,1.36,2.94,.19,"Clay")
    k.box((-.255,0,2.18),(.11,2.56,1.28),"Frame",.045)
    k.plaque(-.32,0,2.19,2.37,1.09,"Liner")
    k.box((-.31,0,2.91),(.36,2.72,.12),"Frame",.025)
    k.plaque(-.494,-.85,2.91,.40,.06,"Lamp")
    k.side_plate(.73,.28,[(0,2.8),(.37,2.78),(.44,3.76),(.08,4.10),(-.16,3.53)],"Clay")
    k.box((-.01,.73,3.41),(.44,.39,.31),"Frame",.052)
    k.plaque(-.239,.73,3.41,.20,.09,"Lamp")
    k.plaque(-.146,.63,.99,.28,.41,"MineID")


def manifold(k):
    k.cylinder(0,0,[(.25,.89),(.55,1.05),(1.25,.90),(1.56,.64)],"Shell",12)
    k.cylinder(0,0,[(1.54,.68),(1.74,.61)],"Clay",12)
    k.cylinder(0,0,[(1.74,.38),(1.92,.36)],"Frame",12)
    k.cylinder(0,0,[(1.89,.19),(2.01,.19)],"Amber",12)
    for i in range(4):
        yaw=i*math.pi/2
        dx,dy=math.cos(yaw),math.sin(yaw)
        def p(rad,z):return (rad*dx,rad*dy,z)
        k.beam(p(.69,1.11),p(2.28,.72),.57,.48,"Clay")
        k.beam(p(2.15,.85),p(2.87,.22),.41,.35,"Frame")
        k.box(p(2.79,.14),(.73,.73,.28),"Tread")
        k.beam(p(.84,1.35),p(2.17,.99),.12,.12,"Pipe")
        k.cylinder(dx*2.79,dy*2.79,[(.17,.31),(.37,.29),(.48,.18)],"Pipe",10)
        k.beam(p(1.81,1.02),p(2.19,.91),.57,.22,"Frame")


def header(k):
    # Orange T-shaped pump distributing lines to the cruciform extraction heads.
    k.hull(-2.34,2.34,2.30,.22,1.89,.43,"Frame")
    for y in (-.57,.57):
        k.barrel(y,1.39,[(-4.43,.34),(-4.21,.49),(4.21,.49),(4.43,.34)],"Clay")
        for x in (-3.98,-2.03,1.92,3.98):
            k.barrel(y,1.39,[(x-.11,.565),(x+.11,.565)],"Frame")
        k.barrel(y,1.39,[(-4.57,.29),(-4.4,.32)],"Pipe")
    for x in (-3.85,3.85):
        k.box((x,0,.52),(.71,2.24,1.04),"Shell",.10)
        k.box((x,0,.12),(1.16,2.58,.21),"Frame")
    for x in (-.56,.56):
        k.beam((x,-.32,1.13),(x,-3.44,.63),.87,.84,"Clay",.14)
        k.beam((x,-3.49,.62),(x,-4.03,.62),1.05,.99,"Frame",.13)
    k.hull(-1.03,1.03,2.42,1.51,2.35,.38,"Clay")
    k.box((0,0,2.38),(1.56,1.37,.09),"Grille")
    k.plaque(-1.045,.14,2.06,1.08,.27,"Service")


def yard_light(k):
    k.box((0,0,.12),(1.18,1.18,.24),"Tread")
    k.cylinder(0,0,[(.21,.38),(.46,.38),(.82,.24),(2.15,.24)],"Shell",12)
    k.cylinder(0,0,[(1.78,.137),(8.57,.082)],"Pipe",12)
    for z in (1.59,4.79,7.82):
        k.cylinder(0,0,[(z,.194),(z+.18,.194)],"Frame",12)
    k.box((0,0,8.61),(.33,.34,.51),"Frame",.04)
    for side in (-1,1):
        k.beam((0,0,8.53),(0,.69*side,9.04),.104,.13,"Pipe")
        k.box((0,.73*side,9.083),(.66,.61,.27),"Frame",.07)
        k.beam((-.35,.73*side,9.06),(-.11,.73*side,8.89),.53,.092,"Lamp")
    k.cylinder(0,0,[(8.82,.094),(9.03,.094)],"Stop",10)


def walk(k):
    k.box((0,0,.07),(3.86,1.78,.14),"Grille",.03)
    for y in (-.87,.87):
        k.box((0,y,.10),(3.96,.10,.13),"Frame",.02)
        for x in (-1.65,1.65):
            k.box((x,y,.174),(.23,.082,.025),"Bone",.006)
    for x in (-1.93,0,1.93):
        k.box((x,0,.14),(.053,1.64,.032),"Shell",.007)


def deck(k):
    # Narrow joints, inset service hatches and the painted touchdown brackets.
    for i in range(6):
        for j in range(4):
            k.box(((i-2.5)*6,(j-1.5)*6.5,.004),(5.985,6.484,.008),"Deck",.002)
    for sx in (-1,1):
        for sy in (-1,1):
            k.box((sx*4.7,sy*3.95,.023),(1.62,.16,.03),"Stripe",.006)
            k.box((sx*5.44,sy*3.29,.023),(.15,1.46,.03),"Stripe",.006)
        for i in range(3):
            k.box((sx*11.4,(i-1)*1.32,.018),(2.12,1.22,.026),"Grille",.006)
        for side in (-1,1):
            k.box((sx*5.40,side*3.72,.048),(.22,1.68,.032),"Bone",.006)
            k.box((sx*4.78,side*4.49,.048),(1.43,.157,.032),"Bone",.006)
        for j in range(-2,3):
            k.box((sx*16.85,j*4.75,.03),(.45,3.55,.064),"Frame",.014)
            k.box((sx*16.85,j*4.75,.072),(.18,1.52,.033),"Grille",.004)
        k.box((sx*18.78,0,-.034),(1.57,6.11,.139),"Frame",.031)
        k.box((sx*18.58,0,.042),(1.09,5.34,.058),"Tread",.012)
    for x in (-2.51,0.,2.51):
        for y in (-1.33,1.33):
            k.box((x,y,.035),(.057,2.51,.03),"Handling",.005)
    for y in (-1.27,0.,1.27):
        k.box((0.,y,.055),(6.82,.057,.025),"Handling",.004)
    # Chamfered landing target and removable tie-down hatches read from the cockpit.
    for cx,rx,ry in ((0,3.83,3.09),(-11.4,1.63,2.57),(11.4,1.63,2.57)):
        c=.62
        ring=[(-rx+c,-ry),(rx-c,-ry),(rx,-ry+c),(rx,ry-c),
              (rx-c,ry),(-rx+c,ry),(-rx,ry-c),(-rx,-ry+c)]
        for a,b in zip(ring,ring[1:]+ring[:1]):
            k.beam((cx+a[0],a[1],.039),(cx+b[0],b[1],.039),.082,.031,"Handling",.008)
    for side in (-1,1):
        for x in (-10.8,0.,10.8):
            k.box((x,side*12.67,.042),(4.63,.49,.066),"Frame",.03)
            k.box((x,side*12.67,.082),(3.66,.31,.047),"Grille",.01)
            for dx in (-1.86,1.86):
                k.box((x+dx,side*12.67,.111),(.24,.19,.033),"Lamp",.006)
        # Tapered docking flanges form the stepped silhouette of the dark pad.
        for x in (-6.5,1.68,7.08):
            end=side*14.33
            k.box((x,side*13.56,-.021),(4.37,1.39,.13),"Frame",.06)
            k.box((x,end,-.040),(3.86,1.01,.12),"Deck",.035)
            for dx in (-.9,.9):
                k.box((x+dx,side*13.57,.052),(.19,1.11,.065),"Handling",.015)


def apron_plates(k):
    # Twelve-metre handling apron. Narrow joints, bolted drain and replaceable
    # wheel plates retain their scale across a wide loading court.
    for i in range(3):
        for j in range(2):
            k.box(((i-1)*4,(j-.5)*6,.006),(3.98,5.98,.012),"Liner",.002)
    for x in (-4.,0.,4.):
        k.box((x,5.50,.022),(3.64,.36,.025),"Grille",.005)
    for y in (-2.2,2.2):
        k.box((-4.93,y,.024),(.62,1.16,.029),"Deck",.004)


def shed(k, x0, y, span, depth, eave, ridge, soffit=0.):
    """Folded shed roof, interlocking panel courses and bolted eave flashing."""
    k.hull(x0,x0+depth,span,soffit,ridge,ridge-eave,"Shell",cy=y)
    n=math.ceil(depth/5.8)
    for i in range(n):
        a=x0+i*depth/n+.045
        b=x0+(i+1)*depth/n-.045
        k.hull(a,b,span+.32,eave-.55,ridge+.18,ridge-eave,"Handling",cy=y)
    for s in (-1,1):
        k.box((x0+depth/2,y+s*span/2,eave-.65),(depth+.23,.37,.40),"Bone")
        for i in range(n+1):
            k.box((x0+i*depth/n,y+s*(span/2+.08),eave*.48),(.28,.29,eave*.96),"Frame")


def transfer_hall(k):
    shed(k,-42,0,74,85,15.,24.)
    for y in (-24,0,24):
        k.box((-42.27,y,6.02),(.66,16.,12.),"Frame")
        k.plaque(-42.62,y,5.76,14.2,10.9,"Grille")
        k.box((-43.5,y,12.36),(3.70,18.2,.65),"Shell")
        for s in (-1,1):
            k.box((-42.75,y+s*8.31,2.15),(.83,.78,4.3),"Stripe")
            k.plaque(-43.07,y+s*6.11,11.22,1.65,.30,"Lamp")
        for j in range(11):
            k.box((-42.69,y,1.17+j*.91),(.23,14.04,.825),"Handling",.052)
        for s in (-1,1):
            k.box((-42.86,y+s*6.74,5.48),(.24,.25,10.71),"Frame",.05)
            k.plaque(-43.03,y+s*5.79,8.98,1.22,.57,"Glass")
        k.box((-45.29,y,12.34),(.19,17.54,.24),"Clay",.044)
        k.box((-43.06,y,11.53),(.57,5.18,.96),"Frame",.037)
        k.plaque(-43.37,y,11.55,3.16,.76,"Shipping")
    k.plaque(-42.04,0,19.38,8.45,2.53,"Shipping")
    for y in (-34,-29,-24,-19,-14,-9,-4,4,9,14,19,24,29,34):
        k.box((-42.19,y,14.15),(.54,4.82,1.51),"Frame",.068)
        k.plaque(-42.49,y,14.2,4.23,.98,"Glass")
    for x in range(-38,40,9):
        for s in (-1,1):
            k.box((x,s*37.24,5.92),(7.76,.48,10.93),"Handling",.21)
            k.box((x,s*37.53,9.45),(6.79,.21,1.97),"Grille")
    # Clear the personnel bay between vehicle shutters, in unscaled FBX metres.
    k.recess((-44.,9.04,-1.4),(-35.,14.96,4.35))


def refinery(k):
    # Two-storey process hall rises behind the much lower vehicle lintel.
    shed(k,11,0,74,29.,13.4,21.7,8.2)
    shed(k,22.5,-1,55,26.,20.6,33.8,9.2)
    # The low pale standing-seam roof reads separately from the upper process
    # block. Fold the ends back following each 45 degree rake.
    for j in range(10):
        z=13.55+j*.83
        w=73.-2*j*.83
        k.box((10.78,0,z),(.53,w,.778),"Handling",.064)
        k.box((10.45,0,z+.31),(.20,w,.082),"Pipe",.018)
    for s in (-1,1):
        k.beam((10.48,s*37.17,13.20),(10.48,s*28.61,21.94),.51,.52,"Frame")
        k.beam((21.95,-1+s*27.51,20.65),(21.95,-1+s*14.41,33.91),.52,.59,"Frame")
    k.box((10.39,0,21.84),(.74,58.02,.25),"Pipe")
    k.box((21.95,-1.,33.87),(.71,29.91,.39),"Shell")
    for j in range(14):
        y=-27.+4.*j
        top=min(33.55,20.45+27.5-abs(y+1.))
        if top<=25.56:continue
        k.box((22.37,y,(25.56+top)/2),(.36,3.95,top-25.56),"Shell",.06)
        k.box((22.14,y+1.81,(25.56+top)/2),(.28,.19,top-25.56),"Frame")
    for y in (7.8,9.1):
        k.box((21.83,y,28.31),(.58,.35,8.89),"Handling")
    for j in range(7):
        k.box((21.49,8.45,25.91+j*.89),(.19,1.83,.096),"Pipe")
    for side in (-1,1):
        k.hull(10.8,40.2,22.5,0.,8.4,.55,"Shell",cy=25.6*side)
        k.hull(26.,48.5,11.8,0.,9.5,.62,"Handling",cy=20.2*side)
        for x in (12.,22.,32.,42.):
            k.box((x,side*13.6,4.21),(1.28,.72,8.42),"Frame")
            k.box((x,side*13.28,6.20),(1.04,.12,.45),"Lamp")
    for x in (15.,29.,39.):
        for y in (-7.1,7.1):
            k.box((x,y,8.05),(2.46,.48,.22),"Lamp")
    for x in (-1.,12.,25.,38.,48.):
        for y in (-13.35,13.35):
            k.box((x,y,.29),(3.40,.43,.58),"Stripe",.06)
    for y in (-24,24):
        k.hull(-16.0,16.,18.,0.,10.4,1.1,"Shell",cy=y)
        for j in range(4):
            k.hull(-15.7+j*7.5,-8.43+j*7.5,18.25,3.2,10.53,1.12,"Frame",cy=y)
        for j in range(3):
            k.plaque(-16.02,y-5.7+j*5.5,6.2,4.95,3.5,"Grille")
        k.box((-.75,y,10.68),(32.3,18.45,.45),"Handling")
        for yy in (y-8.72,y+8.72):
            k.beam((-15.5,yy,11.77),(14.98,yy,11.77),.10,.10,"Pipe")
            for x in (-15.5,-9.,-2.6,3.8,10.2,15.0):
                k.box((x,yy,11.18),(.10,.10,1.17),"Pipe")
    # The paired lanes remain open under the bridge. Side exits lead around the hall.
    for y in (-14.2,0,14.2):
        k.box((-10,y,3.46),(2.22,1.18,6.92),"Frame",.12)
        k.box((-10,y,.60),(3.52,1.65,1.20),"Stripe",.12)
    k.box((-10.,0,8.10),(6.9,29.7,2.89),"Shell",.16)
    for y, sign in ((7.10,"Refinery"),(-7.10,"Security")):
        k.box((-13.56,y,8.10),(.38,13.76,2.68),"Frame")
        k.plaque(-13.764,y,8.11,12.91,2.52,sign)
        for dy in (-5.9,5.9):
            k.box((-11.7,y+dy,6.60),(1.72,.39,.16),"Lamp")
        k.box((-13.58,y,9.57),(1.27,13.89,.21),"Frame",.043)
        k.box((-13.68,y,6.67),(.72,13.72,.18),"Frame",.036)
        for offset,signal in ((-.63,"Stop"),(.63,"Go")):
            k.box((-13.39,y+offset,6.30),(.71,.63,.74),"Frame",.08)
            k.barrel(y+offset,6.26,[(-13.97,.154),(-13.82,.221),(-13.71,.22)],signal)
        for yy in (y-5.36,y+5.36):
            k.beam((-12.91,yy,6.67),(-9.22,yy,5.52),.16,.20,"Frame")
            k.box((-12.95,yy,6.39),(.96,.25,.17),"Lamp")
    k.box((-13.625,0,8.09),(.85,.73,3.44),"Frame",.06)
    for y in (-.34,.34):
        k.beam((-14.10,y,8.11),(-14.10,0.,8.59),.11,.13,"Pipe")
        k.beam((-14.10,y,8.11),(-14.10,0.,7.63),.11,.13,"Pipe")
    # Short cantilever frames break the broad blank face into a gallery,
    # serviced intake fans and an elevated pipe rack above the two entrances.
    for y in (24.,-24.):
        k.box((-16.36,y,10.36),(1.83,18.72,.27),"Frame",.046)
        for offset in (-8.74,-6.,-3.,0.,3.,6.,8.74):
            k.box((-16.71,y+offset,11.08),(.104,.11,1.20),"Pipe")
        for z in (11.09,11.64):
            k.beam((-16.71,y-8.74,z),(-16.71,y+8.74,z),.092,.093,"Frame")
    for y in (18.13,23.95,29.77):
        k.box((-16.24,y,6.96),(.51,5.32,3.88),"Frame",.09)
        k.barrel(y,6.98,[(-16.95,1.49),(-16.72,1.73),(-16.49,1.74)],"Shell",24)
        k.barrel(y,6.98,[(-16.99,1.35),(-16.94,1.38)],"Grille",24)
        for i in range(8):
            a=math.tau*i/8
            k.beam((-17.06,y,6.98),(-17.06,y+1.41*math.sin(a),6.98+1.41*math.cos(a)),.105,.105,"Frame",.018)
        k.barrel(y,6.98,[(-17.29,.29),(-17.11,.47),(-16.92,.47)],"Handling")
    for y in (-34.7,-36.11,-37.52):
        k.barrel(y,9.37,[(-15.75,.52),(-15.04,.73),(-3.17,.73),(-2.65,.56)],"Clay")
        for x in (-14.,-8.,-4.):
            k.barrel(y,9.37,[(x-.14,.81),(x+.14,.81)],"Frame")
    # The image places a dark, raised service room over the right-hand wing.
    k.hull(-12.4,7.8,13.2,10.92,13.28,.65,"Frame",cy=-24.6)
    for j in range(4):
        k.box((-9.9+j*4.65,-25.4,13.35),(4.3,4.9,.23),"Shell",.075)
    k.box((-12.56,-24.6,12.11),(.30,10.5,1.50),"Liner",.08)
    k.plaque(-12.73,-24.6,12.19,8.26,.61,"Glass")
    for y in (-30.6,-26.7,-22.8,-18.9):
        k.box((-12.75,y,12.05),(.29,.20,1.70),"Frame",.035)
    for y in (-29.5,-20.7):
        k.box((-12.81,y,12.91),(.16,.38,.14),"Lamp",.018)
    # An open service tower connects the upper roof and the process stacks.
    for a in (13.4,17.5):
        for b in (22.3,24.8):
            k.beam((a,b,16.2),(a,b,33.65),.33,.33,"Frame")
    for z in (19.8,25.4,31.):
        k.box((15.45,23.55,z),(4.75,3.02,.36),"Grille")
        k.beam((13.4,24.8,z+.25),(17.5,24.8,z+4.55),.16,.18,"Frame")
    for y in (4.2,9.8,15.4):
        k.box((22.32,y,31.55),(.34,1.09,.36),"Lamp",.035)
    # Asymmetrical stacks, service platforms and external feed pipes.
    for x,y,h,r in ((14,32.3,40.0,3.10),(24.8,28.8,34.1,4.18)):
        k.cylinder(x,y,[(0,r+1.),(1.4,r+1.),(2.,r),(h-1,r),(h,r*.88)],"Clay",28)
        for f in (.14,.46,.77,.97):
            z=f*h
            k.cylinder(x,y,[(z,r+.19),(z+.29,r+.19)],"Frame",28)
        k.cylinder(x,y,[(h-.08,r*.90),(h+.17,r*.90)],"Liner",28)
        for side in (-.43,.43):
            k.beam((x-r-.32,y+side,1.2),(x-r-.32,y+side,h-.82),.075,.075,"Pipe")
        for step in range(2,int(h*2)-1):
            k.box((x-r-.32,y,step*.5),(.12,.92,.07),"Pipe",.012)
        for z in (h*.46,h-.70):
            # Perforated maintenance balcony. The centre is buried in the flue,
            # individual supports and an outside guard ring carry the balcony.
            k.cylinder(x,y,[(z-.12,r+.62),(z+.025,r+.62)],"Grille",28)
            outer=r+.54
            for n in range(12):
                t=math.tau*n/12;u=t+math.tau/12
                px,py=x+outer*math.cos(t),y+outer*math.sin(t)
                k.beam((px,py,z+.02),(px,py,z+.86),.065,.065,"Frame",.012)
                k.beam((px,py,z+.86),(x+outer*math.cos(u),y+outer*math.sin(u),z+.86),.075,.075,"Pipe",.012)
    for y in (-17.,16.5):
        for x in (-32.1,4.8):
            side=1 if y<0 else -1
            k.cylinder(x,y,[(0,.47),(.38,.47),(.61,.23),(1.99,.23)],"Shell")
            k.cylinder(x,y,[(1.79,.16),(9.86,.113)],"Frame",12)
            k.beam((x,y,9.69),(x-.36,y+side*1.44,10.53),.23,.29,"Pipe")
            k.beam((x-.36,y+side*1.32,10.46),(x-.67,y+side*2.40,10.86),.59,.35,"Frame")
            k.beam((x-.58,y+side*1.42,10.28),(x-.86,y+side*2.33,10.62),.45,.136,"Lamp")
            k.box((x,y,1.91),(.36,.39,.18),"Stripe")
        k.box((-28.3,y,.32),(16.5,.77,.64),"Frame",.11)
        k.box((-28.3,y,.68),(15.89,.51,.13),"Shell",.045)
        for x in (-34.2,-29.9,-25.6,-21.3):
            k.box((x,y,.80),(.87,.29,.098),"Amber",.022)
    for y in (-11.4,-4.2,4.2,11.4):
        k.box((-3.64,y,.06),(32.3,.18,.12),"Bone",.014)
    # Unequal wings frame the two free lanes. A projecting control block,
    # recessed service shutters and a faded bay number face the approach.
    k.hull(-19.2,-4.7,15.8,3.02,9.42,.62,"Frame",cy=-26.4)
    k.box((-19.29,-26.4,6.16),(.22,14.45,4.76),"Shell",.08)
    for y in (-32.8,-30.2,-23.8,-19.9):
        k.box((-19.45,y,6.26),(.12,.12,4.31),"Frame",.018)
    for z in (4.17,8.25,9.32):
        k.box((-19.53,-26.36,z),(.52,15.6,.24),"Frame",.045)
    for y in (-32.93,-20.05):
        k.box((-19.53,y,6.17),(.39,.34,3.94),"Frame")
        for z in (4.77,7.73):
            k.box((-19.77,y,z),(.23,.44,.37),"Handling")
    k.plaque(-19.52,-22.06,6.19,2.84,.86,"Shipping")
    k.box((-17.07,-40.27,7.59),(.66,14.56,.34),"Frame")
    for y in (-46.4,-43.,-39.6,-36.2):
        k.box((-17.19,y,5.91),(.76,.28,3.34),"Frame")
        k.box((-17.39,y,7.68),(.42,.28,.15),"Stop")
    for a,b in [((-1.28,1.43),(.88,1.43)),((.88,1.43),(1.19,1.12)),
                ((1.19,1.12),(1.19,.36)),((1.19,.36),(-1.12,-.92)),
                ((-1.12,-.92),(-1.12,-1.39)),((-1.12,-1.39),(1.25,-1.39))]:
        u,v=Vector(a),Vector(b)
        direction=(v-u).normalized()
        edge=Vector((-direction.y,direction.x))*.23
        first=len(k.vertices)
        k.vertices.extend([(-19.49,-26.55-p.x,6.30+p.y) for p in (u-edge,v-edge,v+edge,u+edge)])
        k.face(list(range(first,first+4)),"Clay")
    for y in (-31.9,-20.65):
        k.box((-18.7,y,1.67),(1.30,2.31,3.34),"Frame",.13)
        k.plaque(-19.36,y,1.92,1.72,1.55,"Grille")
    for side in (-1,1):
        for dy in (0,.64):
            yy=side*(34.16+dy)
            k.beam((-10,yy,2.74),(18.4,yy,2.74),.30,.30,"Pipe")
            k.beam((18.4,yy,2.74),(18.4,yy,8.38),.30,.30,"Pipe")
        for xx in (-9.,-1.,7.,15.):
            k.box((xx,side*34.46,2.48),(.32,1.32,.35),"Frame")
    # Folded fascia and clerestory separate the two roof silhouettes at distance.
    for y in range(-18,19,4):
        k.box((22.25,y,24.67),(.42,3.74,1.31),"Frame",.035)
        k.plaque(22.02,y,24.73,3.11,.67,"Glass")
    for x,y,z in ((-12.1,35.5,9.3),(-15.8,-34.2,10.1)):
        k.beam((x,y,.25),(x,y,z),.22,.24,"Frame")
        k.beam((x,y,z),(x-1.29,y,z+.62),.24,.25,"Frame")
        k.box((x-1.22,y,z+.58),(1.21,.43,.18),"Lamp")
    # Lower refinery annex on the left and a cantilevered security gallery
    # on the right leave a clear break in the skyline on either side.
    k.hull(-14.4,9.7,17.2,.12,5.87,.61,"Shell",cy=40.5)
    k.box((-1.85,40.5,5.92),(26.10,17.84,.42),"Frame",.10)
    for yy in (35.2,41.1,46.2):
        k.plaque(-14.45,yy,3.12,3.55,2.28,"Grille")
        k.box((-14.77,yy,4.48),(1.22,4.29,.24),"Handling")
    k.hull(-16.8,8.7,15.1,3.08,8.26,.38,"Shell",cy=-40.3)
    k.box((-4.05,-40.3,8.35),(25.88,15.53,.34),"Frame")
    for yy in (-35.2,-40.2,-45.3):
        k.box((-13.8,yy,1.64),(1.72,1.31,3.28),"Frame",.10)
    for yy in (-46.4,-42.1,-37.8):
        k.plaque(-16.84,yy,4.25,3.19,.49,"Grille")
    for xx in (-14.,-5.7,2.6,8.2):
        k.box((xx,-47.35,8.91),(.10,.10,1.06),"Pipe",.02)
    k.beam((-14.,-47.35,9.42),(8.2,-47.35,9.42),.10,.10,"Pipe",.02)
    for cy in (24.,-26.3):
        k.recess((-20.,cy-3.10,-1.6),(-2.9,cy+3.10,4.33))


def build_architecture():
    OUT.mkdir(parents=True,exist_ok=True)
    selected=set(filter(None,os.environ.get("MERIDIAN_FREIGHT_MESHES","").split(",")))
    interiors = runpy.run_path(str(Path(__file__).with_name("ModelFreightRooms.py")))
    for label,build in (("FieldCabin",cabin),("ISOBox",container),("Manifold",manifold),
                        ("ISOBlue",lambda k:container(k,"Blue")),("PumpHeader",header),("YardLight",yard_light),
                        ("GrateRun",walk),("BerthPanels",deck),("RefineryGate",refinery),
                        ("TransferHall",transfer_hall),("ServicePod",service_pod),("ServiceRoad",service_road),
                        ("ApronPlates",apron_plates),("OpsPylon",ops_pylon),
                        *interiors["BUILDERS"].items()):
        if selected and "SM_"+label not in selected:
            continue
        bpy.ops.wm.read_factory_settings(use_empty=True)
        kit=Kit()
        build(kit)
        kit.export("SM_"+label)


if __name__ == "__main__":
    build_architecture()
