"""Production geometry for the Meridian survey launch, in the pilot-eye metre frame."""
import json
import math
from pathlib import Path

import bmesh
import bpy
from mathutils import Matrix, Vector
import PressureShell
import FlightDeck
import LandingGear

ROOT=Path(__file__).resolve().parent
DESIGN=json.loads((ROOT/"Geometry.json").read_text(encoding="utf-8"))
PAINT="M_Hull_Paint"; RED="M_Hull_Accent"; ALLOY="M_Metal_Bare"; CHROME="M_Metal_Polished"
FRAME="M_Cockpit_FrameMatte"; TRIM="M_Hull_Trim"; DARK="M_Engine_Heat"; RUBBER="M_Shoe_Rubber"
GLASS="M_Glazing_ExteriorSmoked"; CLOTH="M_Seat_Fabric"; YELLOW="M_Safety_Yellow"
WING=DESIGN["wing"]; HALF_CIRC=math.pi; TAU=math.tau
SKIN="M_Registered_Survey_Skin"
WING_SKIN="M_LaunchWingSkin"

def station_slopes(i):
    # Monotone tangents preserve the spars, root and tip dimensions exactly.
    widths=[b[0]-a[0] for a,b in zip(WING,WING[1:])]
    s=[(b[i]-a[i])/h for a,b,h in zip(WING,WING[1:],widths)]
    result=[s[0]]
    for a,b,u,v in zip(s,s[1:],widths,widths[1:]):
        result.append(3*(u+v)/((u+2*v)/a+(2*u+v)/b) if a*b>0 else 0.)
    return result+[s[-1]]

SLOPES=[station_slopes(i) for i in range(1,len(WING[0]))]
def section(y):
    y=max(WING[0][0],min(WING[-1][0],y))
    for j,(a,b) in enumerate(zip(WING,WING[1:])):
        if y<=b[0]+1e-8:
            h=b[0]-a[0]
            t=(y-a[0])/h
            return [a[i]+(b[i]-a[i])*t*t*(3.-2.*t)
                    +h*t*(1.-t)*((1.-t)*s[j]-t*s[j+1]) for i,s in enumerate(SLOPES,1)]
    raise ValueError(y)

def foil(y,f,side,upper,offset=0.):
    leading,trailing,front_z,thick,back_z=section(y)
    z=front_z+(back_z-front_z)*f
    profile=max(.008,5*(.2969*math.sqrt(f)-.126*f-.3516*f*f+.2843*f**3-.1036*f**4))
    camber=thick*.16*math.sin(math.pi*f)
    return Vector((leading+(trailing-leading)*f,side*y,z+camber+upper*(thick*profile+offset)))

def surface(kit,name,us,vs,fn,material,out,wear=.15):
    verts=[fn(u,v) for u in us for v in vs]; idx=lambda i,j:i*len(vs)+j
    faces=[]
    for i in range(len(us)-1):
        for j in range(len(vs)-1):
            ids=(idx(i,j),idx(i+1,j),idx(i+1,j+1),idx(i,j+1))
            a,b,d=(Vector(verts[k]) for k in (ids[0],ids[1],ids[3]))
            if (b-a).cross(d-a).dot(out)<0:ids=tuple(reversed(ids))
            faces.append(ids)
    return kit.mesh(name,verts,faces,[material],wear=wear,smooth=47)

def steps(lo,hi,n):return [lo+(hi-lo)*i/n for i in range(n+1)]

class Rivets:
    """Flatten many flush pool fasteners into one mesh, with true recesses and mixed finishes."""
    def __init__(self):self.verts=[];self.faces=[];self.slots=[]
    def add(self,p,normal,r=.0075):
        n=Vector(normal).normalized();p=Vector(p);u=n.orthogonal().normalized();v=n.cross(u)
        start=len(self.verts); sides=8
        for rr,z in [(r,0.),(r*.76,.0015),(r*.29,.00155),(r*.27,-.0003)]:
            for i in range(sides):
                a=i*TAU/sides;self.verts.append(p+(math.cos(a)*u+math.sin(a)*v)*rr+n*z)
        for k in range(3):
            for i in range(sides):
                j=(i+1)%sides;self.faces.append(tuple(start+sides*t+s for t,s in [(k,i),(k,j),(k+1,j),(k+1,i)]));self.slots.append(k==2)
        self.faces.append(tuple(start+3*sides+i for i in range(sides)));self.slots.append(1)
        # The underside is visible along nose and fin silhouettes and lies behind the drive recess.
        underside=len(self.verts)
        self.verts.append(p-n*.002)
        for i in range(sides):
            self.faces.append((underside,start+(i+1)%sides,start+i))
            self.slots.append(0)
    def mesh(self,kit,label):
        if self.verts:return kit.mesh(label,self.verts,self.faces,[ALLOY,FRAME],self.slots,wear=.40)

def sculpt_wing(kit,parts,fast,side):
    # The graphite subskin remains visible in cove gaps. Sections are smoothly sampled at both real spars.
    fractions=[0,.006,.017,.039,.074,.115,.17,.25,.37,.5,.64,.78,.89,.96,1.]
    ys=[r[0] for r in WING]
    def inner(y,f,face):
        lower,upper=foil(y,f,side,-1),foil(y,f,side,1)
        return lower.lerp(upper,.86 if face>0 else .14)
    support=[y for a,b in zip(ys,ys[1:]) for y in steps(a,b,3)[:-1]]+[ys[-1]]
    rings=[[inner(y,f,1) for f in fractions]+[inner(y,f,-1) for f in fractions[::-1][1:-1]] for y in support]
    parts.append(kit.loft("Continuous wing torsion box",rings,[TRIM],smooth=65))
    for a,b in zip(ys,ys[1:]):
        short=b-a<.20
        for top in [1,-1]:
            ranges=[(.001,.15),(.15,.67),(.67,.79),(.79,.998)]
            for which,(f0,f1) in enumerate(ranges):
                inset=.0009 if short else .0026
                us=steps(a+inset,b-inset,3)
                vs=steps(f0+.0011,f1-.0011,10 if which==0 else 4)
                mat=WING_SKIN
                if top<0 and which==2 and 2.11<a<7.56:mat=DARK
                name=("Inboard" if a<2.65 else "Outboard")+(" upper" if top>0 else " lower")+" skinned panel"
                parts.append(surface(kit,name,us,vs,lambda y,f:foil(y,f,side,top,.0032),mat,Vector((0,0,top))))
            if not short:
                for frac in (.17,.65,.80):
                    for y in steps(a+.035,b-.035,max(2,round((b-a)/.14))):
                        fast.add(foil(y,frac,side,top,.0040),(0,0,top),.007)
        if 2.18<b<=7.56 and not short:
            # Retained thermal louvres are flush within the underside's dark access panel.
            for j in range(1,12):
                y=a+(b-a)*j/12
                p=foil(y,.67,side,-1,.008);q=foil(y,.79,side,-1,.008)
                parts.append(kit.beam("Radiator matrix channel",p,q,.014,.010,TRIM,.002))
    for y in (3.75,6.12,9.73):
        p=foil(y,.793,side,-1,.013)
        parts.append(kit.tube("Control hinge barrel",p,p+Vector((-.025,side*.13,-.004)),.028,ALLOY,sides=16))
        for dy in (0.,.13):
            q=p+Vector((-.025,side*dy,-.01))
            parts.append(kit.beam("Hinge strap",q+Vector((.12,0,.01)),q,.043,.012,ALLOY,.003))
    q=foil(WING[-1][0]-.046,.48,side,1,.005)
    parts.append(kit.ring("Tip lamp gasket",q,(0,side,.35),.037,.008,TRIM))
    parts.append(kit.tube("Recessed position lamp",q,q+Vector((0,side*.006,.004)),.033,
        "M_NavLight_Port" if side>0 else "M_NavLight_Stbd",end_radius=.027,sides=24))
    pod=DESIGN["pod"]; cx,cy,z=pod["centerX"],pod["semispan"]*side,pod["centerZ"]
    # The upper collar meets the wing skin. A single pressed bowl below it carries
    # a gimbal window tilted forwards and outwards from the mounting flange.
    levels=[(.215,.29,.10,-.28),(.37,.40,.16,-.19),(.55,.46,.157,-.095),
            (.66,.50,.10,.015),(.69,.50,.045,.109),(.68,.49,-.015,.18),
            (.65,.47,-.072,.227),(.635,.455,-.092,.244),(.59,.432,-.13,.28),
            (.53,.397,-.22,.395),(.45,.345,-.28,.485),(.375,.305,-.40,.535),(.23,.23,-.49,.547)]
    def bowl_point(level,angle,extra=0.):
        rx,ry,xc,zz=level
        return Vector((cx+xc+(rx+extra)*math.cos(angle),cy+(ry+extra)*math.sin(angle),
                       z+zz-.118*math.cos(angle)*(1.-max(0.,zz))))
    rings=[[bowl_point(level,j*TAU/56.) for j in range(56)] for level in levels]
    parts.append(kit.loft("Pressed instrument bowl and wing saddle",rings,["M_Pod_Fairing",TRIM],
                          lambda i,j:1 if i==6 else 0,smooth=62))
    for idx in (4,7):
        for j in range(24):
            a=j*TAU/24.;n=Vector((math.cos(a),math.sin(a),-.08)).normalized()
            fast.add(bowl_point(levels[idx],a,.004),n,.012 if idx==7 else .009)
    for j in (1,5,9,13):
        a=j*TAU/16.
        for idx in (4,5):
            parts.append(kit.beam("Optics access cover joint",bowl_point(levels[idx],a,.004),
                                  bowl_point(levels[idx+1],a,.004),.010,.008,TRIM,.002))
    center=Vector((cx+.20,cy,z-.279))
    start=len(parts)
    lens_pins=Rivets()
    camera(kit,parts,lens_pins,center,.324)
    parts.append(lens_pins.mesh(kit,"Optics cell fasteners"))
    axis=Vector((.49,side*.20,-.85)).normalized()
    rot=Matrix.Translation(center)@Vector((0,0,-1)).rotation_difference(axis).to_matrix().to_4x4()@Matrix.Translation(-center)
    for obj in parts[start:]:
        obj.matrix_world=rot@obj.matrix_world


def camera(kit,parts,fast,center,r):
    x,y,z=center
    for dr,d,mat in [(1.04,.015,TRIM),(.93,.026,ALLOY),(.76,.042,FRAME)]:
        parts.append(kit.tube("Optics isolation mount",(x,y,z-d),(x,y,z+.005),r*dr,mat,sides=48))
    for dr,d,th,mat in [(1.00,.016,.044,ALLOY),(.77,.045,.035,CHROME),(.65,.055,.025,TRIM)]:
        parts.append(kit.ring("Optical cell retaining ring",(x,y,z-d),(0,0,1),r*dr,r*th,mat,48))
    rings=[]
    for i in range(11):
        angle=.035+i/10*(math.pi*.43)
        rings.append([(x+r*.72*math.sin(angle)*math.cos(j*TAU/40),y+r*.72*math.sin(angle)*math.sin(j*TAU/40),z-.036-r*.36*math.cos(angle)) for j in range(40)])
    parts.append(kit.loft("Curved coated nadir window",rings,["M_Optic_Coating"],smooth=75))
    for i in range(10):
        angle=i*TAU/10;fast.add((x+r*.92*math.cos(angle),y+r*.92*math.sin(angle),z-.024),(0,0,-1),r*.042)

def rounded_section(x,width,low,high,expo=.76,count=40):
    mid=(high+low)*.5;half=(high-low)*.5
    def n(v):return math.copysign(abs(v)**expo,v)
    return [(x,width*n(math.cos(i*TAU/count)),mid+half*n(math.sin(i*TAU/count))) for i in range(count)]

def register_skin(kit,objects):
    # UVs are pinned in the assembled eye frame before the hatch is rebased to its hinge.
    for finish_name,filename in [(SKIN,"T_AirframeSkin"),(WING_SKIN,"T_WingSkin")]:
        finish=bpy.data.materials[finish_name]
        nodes=finish.node_tree.nodes
        shader=next(n for n in nodes if n.type=="BSDF_PRINCIPLED")
        for suffix in ("","Normal"):
            image=bpy.data.images.load(str(ROOT/"Finishes"/(filename+suffix+".png")),check_existing=True)
            tex=nodes.new("ShaderNodeTexImage");tex.image=image
            if suffix:
                image.colorspace_settings.name="Non-Color"
                normal=nodes.new("ShaderNodeNormalMap")
                finish.node_tree.links.new(tex.outputs["Color"],normal.inputs["Color"])
                finish.node_tree.links.new(normal.outputs["Normal"],shader.inputs["Normal"])
            else:
                finish.node_tree.links.new(tex.outputs["Color"],shader.inputs["Base Color"])
        for obj in objects:
            if finish_name not in obj.data.materials:continue
            kit._attributes(obj.data,float(obj.get("wear",.12)))
            uv=obj.data.uv_layers["UVDetail"].uv
            for face in obj.data.polygons:
                if obj.data.materials[face.material_index].name!=finish_name:continue
                for i in face.loop_indices:
                    p=obj.matrix_world@obj.data.vertices[obj.data.loops[i].vertex_index].co
                    if finish_name==SKIN:
                        uv[i].vector=((p.x+7.41)/DESIGN["length"],(p.z+1.18)/4.78)
                    else:
                        leading,trailing,*_=section(abs(p.y))
                        chord=max(.001,leading-trailing)
                        uv[i].vector=((abs(p.y)-WING[0][0])/(WING[-1][0]-WING[0][0]),(leading-p.x)/chord)

def propulsion(kit,parts,fast,side):
    cy=.56*side;z=.04
    heat="M_Bell_Oxide";graphite="M_Nozzle_Ceramic";wrap="M_Engine_Braid"
    for name,col,rough,metal in ((heat,(.24,.16,.11),.46,.78),(graphite,(.075,.058,.05),.65,.26),(wrap,(.32,.30,.265),.43,.70)):
        if name not in kit.finishes:kit.material(name,col,rough,metal=metal,tile=None)
    def v(x,r,a):
        return Vector((x,cy+r*math.cos(a),z+r*math.sin(a)))
    def radial(label,x,r,t,mat,n=64):
        parts.append(kit.ring(label,(x,cy,z),(1,0,0),r,t,mat,n))
    def skin(label,profile,mat,sides=80):
        pts=[v(x,r,j*TAU/sides) for x,r in profile for j in range(sides)]
        faces=[];uvs=[]
        for i in range(len(profile)-1):
            for j in range(sides):
                n=i*sides+j;k=i*sides+(j+1)%sides
                # Sweeping towards the tail gives the outward normal, reversing back turns into the throat.
                faces.append((n,n+sides,k+sides,k))
                uvs.extend(((j/sides,i/(len(profile)-1)),(j/sides,(i+1)/(len(profile)-1)),
                            ((j+1)/sides,(i+1)/(len(profile)-1)),((j+1)/sides,i/(len(profile)-1))))
        ob=kit.mesh(label,pts,faces,[mat],smooth=55)
        kit._attributes(ob.data,.34);uv=ob.data.uv_layers["UVDetail"].uv
        for i,p in enumerate(uvs):uv[i].vector=(p[0]*3.,p[1])
        parts.append(ob)
    # The cowl ends ahead of the exposed jacket. The lip returns into a continuous ceramic bell.
    skin("Stepped enamel engine root",[(-2.70,.30),(-2.95,.45),(-3.25,.51),(-3.57,.49),(-3.72,.462),
         (-3.76,.467),(-3.78,.453)],PAINT)
    skin("Split cooling jacket",[(-3.68,.375),(-3.83,.391),(-4.02,.383),(-4.095,.369)],heat)
    outer=[(-3.98,.354),(-4.09,.369),(-4.19,.391),(-4.266,.403),(-4.30,.401),(-4.302,.382)]
    inner=[(-4.302,.382),(-4.268,.372),(-4.202,.335),(-4.130,.279),(-4.067,.215),(-4.019,.157),(-3.995,.099),(-3.973,.079)]
    skin("Expansion bell heat band",outer,heat);skin("Open flared ceramic liner",inner,graphite)
    radial("Rolled heat shield rim",-4.296,.394,.008,heat,80)
    skin("Ceramic return", [inner[-1],(-3.951,.073),(-3.923,.073),(-3.917,.067)],graphite)
    skin("Recessed throat", [(-3.917,.067),(-3.898,.067),(-3.876,.056),(-3.831,.050)],FRAME)
    radial("Throat retainer",-3.918,.068,.002,heat,64)
    parts.append(kit.tube("Throat shadow",(-3.831,cy,z),(-3.825,cy,z),.0505,FRAME,sides=64))
    for x,r in inner[2:-1:2]:radial("Liner expansion joint",x,r-.0004,.00095,DARK,80)
    for j in range(24):
        a=TAU*j/24
        for (x,r),(xx,rr) in zip(inner[1:-2],inner[2:-1]):
            parts.append(kit.tube("Ceramic expansion seam",v(x,r-.00045,a),v(xx,rr-.00045,a),.00085,DARK,sides=6))
    for j in range(72):
        a=TAU*j/72
        nodes=[v(x,r,a+.045*t) for t,(x,r) in enumerate(((-3.72,.383),(-3.82,.402),(-3.93,.397),(-4.079,.377)))]
        for b,c in zip(nodes,nodes[1:]):
            parts.append(kit.tube("Jacket cooling rib",b,c,.0062,wrap,sides=8))
    for x,r in ((-3.739,.409),(-3.875,.412),(-4.032,.393)):
        radial("Jacket retaining hoop",x,r,.008,wrap)
    for j in range(20):
        a=j*TAU/20
        profile=((-4.103,.379),(-4.178,.396),(-4.249,.409))
        plate=[v(x,r,a+.010+.294*h/6) for x,r in profile for h in range(7)]
        quads=[(i*7+h,(i+1)*7+h,(i+1)*7+h+1,i*7+h+1) for i in range(2) for h in range(6)]
        panel=kit.mesh("Curved bell shield segment",plate,quads,[heat],smooth=46)
        kit._attributes(panel.data,.30)
        uv=panel.data.uv_layers["UVDetail"].uv
        for i,loop in enumerate(panel.data.loops):
            row,col=divmod(loop.vertex_index,7)
            uv[i].vector=((j+col/6)*.18,row*.18)
        parts.append(panel)
        fast.add(v(-4.21,.404,a+.055),(0,math.cos(a+.055),math.sin(a+.055)),.005)
    # Raised removable shields cover the crown while leaving the ribbed jacket readable from astern.
    for j in range(9):
        a=.07+j*.34
        ringrows=((-3.48,.501),(-3.67,.494),(-3.81,.468),(-3.85,.449))
        pts=[v(x,r,a+h*.32/4) for x,r in ringrows for h in range(5)]
        faces=[(i*5+h,(i+1)*5+h,(i+1)*5+h+1,i*5+h+1) for i in range(3) for h in range(4)]
        parts.append(kit.mesh("Removable upper heat tile",pts,faces,[heat],smooth=42))
        for xx,rr in ((-3.63,.498),(-3.788,.474)):fast.add(v(xx,rr,a+.071),(0,math.cos(a),math.sin(a)),.007)
    for j in range(9):
        a=j*TAU/9+.17
        prof=((-3.776,.407),(-3.826,.417),(-3.954,.406),(-4.041,.393))
        feet=[v(x,r,a+h) for x,r in prof for h in (-.032,.032)]
        straps=[(i*2,i*2+2,i*2+3,i*2+1) for i in range(3)]
        parts.append(kit.mesh("Cooling jacket saddle",feet,straps,[heat],smooth=38))
        for x,r in (prof[0],prof[-1]):
            fast.add(v(x,r+.003,a),(0,math.cos(a),math.sin(a)),.007)
    def curved_line(points):
        chain=[]
        for i in range(len(points)-1):
            p0,p1=points[max(0,i-1)],points[i]
            p2,p3=points[i+1],points[min(i+2,len(points)-1)]
            for j in range(5):
                t=j/5.
                chain.append(.5*((2.*p1)+(-p0+p2)*t+(2.*p0-5.*p1+4.*p2-p3)*t*t+(-p0+3.*p1-3.*p2+p3)*t*t*t))
        return chain+[points[-1]]
    # A continuous swept hose runs from each jacket to a gland on the central supply chest.
    for row in range(2):
        a=math.pi*.69 if side>0 else math.pi*.31
        rise=.075*row
        points=[v(-3.83+.04*row,.385,a-.20*side),v(-3.90+.04*row,.455,a-.12*side),
                Vector((-3.948+.04*row,side*.303,.505+rise)),Vector((-3.926+.04*row,side*.223,.576+rise)),
                Vector((-3.841+.04*row,side*.176,.589+rise)),Vector((-3.750+.04*row,side*.155,.573+rise)),
                Vector((-3.692+.04*row,side*.145,.544+rise))]
        line=curved_line(points);rings=[];r=.022-row*.004
        for i,c in enumerate(line):
            d=(line[min(i+1,len(line)-1)]-line[max(i-1,0)]).normalized()
            u=d.cross(Vector((0,0,1))).normalized();v_axis=d.cross(u).normalized()
            rings.append([c+r*(u*math.cos(h*TAU/14)+v_axis*math.sin(h*TAU/14)) for h in range(14)])
            if i in (1,3,len(line)-3,len(line)-2):
                parts.append(kit.ring("Line swage",c,d,r+.001,.003,ALLOY,14))
        parts.append(kit.loft("Braided feed with formed elbows",rings,[wrap],smooth=68))
        for c,d in ((line[0],(line[1]-line[0]).normalized()),(line[-1],(line[-2]-line[-1]).normalized())):
            parts.append(kit.tube("Hexagonal bulkhead gland",c-d*.030,c+d*.018,r*1.53,ALLOY,sides=6))
    # Pair of canted stabilisers with contiguous upper and lower skins.
    f=[]
    for h,front,back,chord_t in [(0,-2.38,-3.87,.092),(.31,-2.68,-3.96,.079),(.92,-3.21,-3.91,.054),(1.20,-3.48,-3.86,.037),(1.25,-3.54,-3.81,.022)]:
        yc=side*(.70+.29*h);zs=.44+h
        f.append([(front,yc,zs),(front-.21*(front-back),yc+chord_t,zs),(back,yc+chord_t*.14,zs),(back,yc-chord_t*.14,zs),(front-.24*(front-back),yc-chord_t,zs)])
    parts.append(kit.loft("Canted tail surface",f,[PAINT,RED,ALLOY],lambda i,j:1 if i==2 else 2 if j==0 else 0,smooth=38))
    for j in range(8):
        h=.33+j*.10;yc=side*(.70+.29*h);xx=-3.64-.10*h
        fast.add((xx,yc+side*.052,.44+h),(0,side,0),.0075)

def door_reinforcement(kit,hardware):
    extfast=Rivets()
    for z in (.014,.64,1.37):
        hardware.append(kit.beam("Pressed leaf reinforcement",(.47,-1.261,z),(1.29,-1.261,z+.023),.027,.013,PAINT,.005))
    for x in (.468,1.279):
        for z in steps(-.208,1.54,15):extfast.add((x,-1.277,z),(0,-1,0),.007)
    hardware.append(extfast.mesh(kit,"Door leaf fasteners"))

def build(kit,shell,interior,hatch):
    kit.material("M_Weathered_DorsalPlate",(.51,.445,.349),.57,metal=.14,tile=None)
    kit.material("M_Optic_Coating",(.031,.062,.078),.12,metal=.68,tile=None)
    # Only the fixed jamb, seals and knuckles belong to the new pressure hull.
    kept=("door jamb","door head","threshold","seal flange","frame hinge","pressure sill")
    old=list(shell)
    shell[:]=[o for o in old if any(word in o.name.lower() for word in kept)]
    for obj in old:
        if obj not in shell:
            obj.hide_render=True
            obj.hide_set(True)
    rivets=Rivets()
    pressure=PressureShell.Shell(kit,shell,rivets,DESIGN)
    pressure.make()
    kit.material(WING_SKIN,(.55,.48,.37),.58,metal=.12,tile=None)
    pressure.observer_interior()
    pressure.aft_service()
    pressure.lift_nozzles()
    for side in (-1,1):
        sculpt_wing(kit,shell,rivets,side)
        engine=[]
        pins=Rivets()
        propulsion(kit,engine,pins,side)
        engine.append(pins.mesh(kit,"Engine fasteners"))
        # Primitives carry local mesh coordinates. Evaluate their authored centres and axes before placing the module.
        bpy.context.view_layer.update()
        for obj in engine:
            if obj.name.startswith("Canted tail surface"):
                # The stabiliser's foot is on the shoulder, clear of the nozzle throat.
                T=Matrix.Translation((.09,side*.06,.32)) @ Matrix.Diagonal((1.19,1.16,1.70,1.))
            else:
                T=Matrix.Translation((-.953,side*.054,.61)) @ Matrix.Diagonal((1.50,1.30,1.50,1.))
            obj.matrix_world=T@obj.matrix_world
            shell.append(obj)
    # Both propulsion modules feed one cast manifold seated on the transom.
    rows=[]
    for x,w,h in ((-6.595,.184,1.435),(-6.545,.229,1.533),(-6.485,.257,1.587),
                  (-6.37,.268,1.618),(-6.17,.251,1.611),(-6.015,.231,1.532),(-5.88,.206,1.39)):
        rows.append([(x,y,z) for y,z in ((-w*.72,1.09),(w*.72,1.09),(w,1.20),(w,h-.107),
                     (w*.94,h-.049),(w*.76,h-.013),(w*.49,h),(-w*.49,h),(-w*.76,h-.013),
                     (-w*.94,h-.049),(-w,h-.107),(-w,1.20))])
    shell.append(kit.loft("Cast twin-engine feed manifold",rows,["M_Bell_Oxide"],smooth=55))
    for x in (-6.44,-6.28):
        shell.append(kit.box("Manifold cover strap",(x,0,1.617),(.027,.327,.019),"M_Engine_Braid",.006))
        for side in (-1.,1.):
            rivets.add((x,side*.145,1.628),(0,0,1),.009)
    camera(kit,shell,rivets,(6.19,0.,-.008),.38)
    shell.append(rivets.mesh(kit,"Airframe flush fastener runs"))
    door_reinforcement(kit,hatch)
    cockpit_pins=Rivets()
    moving=FlightDeck.build(kit,interior,cockpit_pins)
    interior.append(cockpit_pins.mesh(kit,"Cockpit captive fasteners"))
    register_skin(kit,shell+hatch)
    return moving


def collision(kit):
    """Keep the tested four landing shoes and make the long wings, nose and afterbody collide at their design stations."""
    results=[]
    def solid(points):
        bm=bmesh.new();cloud=[bm.verts.new(v) for v in points]
        output=bmesh.ops.convex_hull(bm,input=cloud)
        excess=[e for e in output.get("geom_interior",[]) if isinstance(e,bmesh.types.BMVert) and not e.link_faces]
        if excess:bmesh.ops.delete(bm,geom=excess,context="VERTS")
        mesh=bpy.data.meshes.new("Launch collision volume");bm.to_mesh(mesh);bm.free()
        obj=bpy.data.objects.new("UCX_CrewFuselage_%02d"%len(results),mesh)
        kit.output.objects.link(obj);obj.hide_render=True;obj.display_type="WIRE";results.append(obj)
    for _,pivot,ankle in LandingGear.stations():
        for shape in LandingGear.stroke_hulls(pivot,ankle):
            solid(shape)
    stair=DESIGN["stair"]
    for step in range(7):
        cy=stair["firstY"]+(stair["lastY"]-stair["firstY"])*step/6.
        top=stair["firstZ"]+stair["rise"]*step
        solid([(x,y,z) for x in (.405,1.345) for y in (cy-stair["depth"]/2,cy+stair["depth"]/2) for z in (top-.050,top)])
    solid([(x,y,z) for x in (.39,2.04) for y in (-1.948,-1.33) for z in (-.338,-.294)])
    for side in (-1,1):
        for lo,hi in [(0,3),(3,6),(6,9),(9,len(WING)-1)]:
            solid([foil(WING[i][0],f,side,up) for i in range(lo,hi+1) for f in (0,.27,.76,1.) for up in (-1,1)])
        solid([(x,side*.78+y,z) for x in (-7.40,-5.72) for y in (-.46,.46) for z in (.18,1.13)])
    rows=DESIGN["hull"]
    for a,b in zip(rows,rows[1:]):
        if .35<=a[0]<1.4:
            solid([p for x,w,lo,hi in (a,b) for p in rounded_section(x,w,lo,-.37,count=16)])
            solid([(x,y,z) for x in (a[0],b[0]) for y in (-.95,.95) for z in (1.79,2.20)])
            continue
        solid([p for x,w,lo,hi in (a,b) for p in rounded_section(x,w,lo,hi,count=16)])
    for a,b in zip(DESIGN["pressureCupola"],DESIGN["pressureCupola"][1:]):
        solid([(x,y,z) for x,w,lo,hi in (a,b) for y,z in [(-w,lo),(w,lo),(w*.58,hi),(-w*.58,hi)]])
    if len(results)<20: raise RuntimeError("Missing airframe component colliders")
    return results

