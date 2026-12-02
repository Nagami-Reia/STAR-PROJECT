"""Build the Meridian rolling stock, platform and guideway in Blender (metres).

Model coordinates follow the port: +X along the track, +Y toward the platform.
"""
from math import cos, sin, pi
from pathlib import Path
import bmesh
import bpy
from mathutils import Vector

OUT = Path(__file__).resolve().parents[1] / "ArtSource" / "MeridianTransit"
OUT.mkdir(exist_ok=True, parents=True)
verts, faces, finishes = [], [], []
PEARL, DARK, STEEL = "Porcelain", "Graphite", "Titanium"
SEAT, POLE, WINDOW = "Upholstery", "SafetyGrip", "Clear"
BLUE, WHITE, WARM, TRIM = "Azure", "Diffuser", "Courtesy", "LineLight"


def solid(rings, mat):
    start, n = len(verts), len(rings[0])
    for ring in rings:
        verts.extend(ring)
    polygons = [tuple(range(start+n-1, start-1, -1))]
    for j in range(len(rings)-1):
        a = start+j*n
        polygons.extend((a+i, a+(i+1)%n, a+n+(i+1)%n, a+n+i) for i in range(n))
    polygons.append(tuple(range(len(verts)-n, len(verts))))
    faces.extend(polygons)
    finishes.extend([mat]*len(polygons))


def section(x1, x2, yz, mat):
    solid([[(x,y,z) for y,z in yz] for x in (x1,x2)],mat)


def rounded(w, h, r):
    r = min(r,w*.48,h*.48)
    return [(sx*(w/2-r)+r*cos((i+j/3)*pi/2),sy*(h/2-r)+r*sin((i+j/3)*pi/2))
            for i,(sx,sy) in enumerate(((1,1),(-1,1),(-1,-1),(1,-1))) for j in range(4)]


def plate(x,y,z,w,d,h,mat,r=.04):
    rim = rounded(w,d,r)
    solid([[(x+u,y+v,k) for u,v in rim] for k in (z-h/2,z+h/2)],mat)


def bar(a,b,r,mat,n=8):
    a,b=Vector(a),Vector(b)
    axis=(b-a).normalized()
    side=axis.cross(Vector((1,0,0)) if abs(axis.z)>.94 else Vector((0,0,1))).normalized()
    up=side.cross(axis)
    solid([[tuple(p+r*(side*cos(2*pi*k/n)+up*sin(2*pi*k/n))) for k in range(n)] for p in (a,b)],mat)


def export(name, hulls=()):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    mesh=bpy.data.meshes.new(name)
    # FBX import into UE reflects the Blender Y axis.
    mesh.from_pydata([(x,-y,z) for x,y,z in verts],[],faces)
    mats=list(dict.fromkeys(finishes))
    for m in mats:
        mesh.materials.append(bpy.data.materials.new(m))
    for p,m in zip(mesh.polygons,finishes):
        p.material_index=mats.index(m)
    bm=bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()
    uv=mesh.uv_layers.new(name="Metres")
    for p in mesh.polygons:
        axis=max(range(3),key=lambda k:abs(p.normal[k]))
        for i in p.loop_indices:
            v=mesh.vertices[mesh.loops[i].vertex_index].co
            uv.data[i].uv=(v[(axis+1)%3],v[(axis+2)%3])
    obj=bpy.data.objects.new(name,mesh)
    bpy.context.collection.objects.link(obj)
    for i,(lo,hi) in enumerate(hulls):
        hull=bpy.data.meshes.new("Convex")
        points=[(x,-y,z) for z in (lo[2],hi[2]) for x,y in
                ((lo[0],lo[1]),(hi[0],lo[1]),(hi[0],hi[1]),(lo[0],hi[1]))]
        hull.from_pydata(points,[],[(0,1,2,3),(7,6,5,4),(0,4,5,1),(1,5,6,2),(2,6,7,3),(3,7,4,0)])
        collider=bpy.data.objects.new(f"UCX_{name}_{i:02}",hull)
        bpy.context.collection.objects.link(collider)
    bpy.ops.export_scene.fbx(filepath=str(OUT/(name+".fbx")),bake_anim=False,
                             axis_forward="-Y",axis_up="Z",mesh_smooth_type="FACE")
    verts.clear()
    faces.clear()
    finishes.clear()


def coach(half, name):
    # Raised perimeter sill, inset anti-slip aisle and tapered panoramic end caps.
    for z,w,d,h,mat in ((.01,half*2,3.89,.15,DARK),(.095,half*2-.12,3.86,.055,STEEL),
                         (.138,half*2-.27,3.76,.045,DARK)):
        plate(0,0,z,w,d,h,mat,.48)
    for s in (-1,1):
        plate(0,s*.77,.164,2*half-1.0,.028,.009,STEEL)
        plate(0,s*1.90,.105,2*half-1,.037,.028,BLUE)
    # Windscreens wrap continuously round the end with a set-back brow.
    for hand in (-1,1):
        def endloop(dist,width,z):
            return [(hand*(dist+shift),t*width,z) for shift,t in
                    ((-.48,-1),(-.16,-.92),(0,-.58),(.045,0),(0,.58),(-.16,.92),(-.48,1))]
        profile=[(half,1.82,.16,PEARL),(half,1.85,.60,PEARL),
                 (half-.04,1.88,.71,DARK),(half-.67,1.65,2.58,WINDOW),
                 (half-.72,1.61,2.69,DARK),(half-.85,1.54,2.83,PEARL)]
        for (d1,w1,z1,_),(d2,w2,z2,mat) in zip(profile,profile[1:]):
            a,b=endloop(d1,w1,z1),endloop(d2,w2,z2)
            for i in range(len(a)-1):
                outer=[a[i],a[i+1],b[i+1],b[i]]
                solid([outer,[(x-hand*.028,y,z) for x,y,z in outer]],mat)
        for s in (-1,1):
            plate(hand*(half+.055),s*.79,.50,.10,.68,.21,DARK,.055)
            plate(hand*(half+.11),s*.79,.53,.024,.48,.040,WHITE)
            plate(hand*(half+.11),s*.95,.455,.024,.16,.027,TRIM)
            # Windscreen pillars run directly between corresponding loft corners.
            bar((hand*(half-.52),s*1.87,.67),(hand*(half-1.25),s*1.60,2.72),.062,STEEL)
            bar((hand*(half-.51),s*1.86,.69),(hand*(half-1.23),s*1.58,2.73),.034,PEARL)
            for j in range(4):
                plate(hand*(half+.047),s*(.13+j*.102),.27,.034,.073,.044,DARK)
        plate(hand*(half-.43),0,.445,.40,2.31,.20,DARK,.10)
        plate(hand*(half-.41),0,.614,.45,2.28,.09,STEEL,.13)
        for j in range(4):
            plate(hand*(half-.44),-.67+j*.45,.666,.12,.29,.018,DARK,.022)
        plate(hand*(half-1.03),0,2.76,.48,2.98,.16,PEARL,.21)
        plate(hand*(half-1.04),0,2.657,.27,2.42,.052,DARK,.12)
    for s in (-1,1):
        # Continuous narrow roof longerons leave the panoramic ceiling open.
        section(-half+1.15,half-1.15,[(s*1.94,2.28),(s*1.93,2.48),(s*1.59,2.84),
                (s*1.33,2.85),(s*1.31,2.75),(s*1.70,2.44)],PEARL)
        plate(0,s*1.88,2.52,2.56,.085,.24,DARK)
        for hand in (-1,1):
            lo,hi=1.09,half-.44
            def sidepanel(points,mat):
                section(hand*lo,hand*hi,[(s*y,z) for y,z in points],mat)
            sidepanel([(1.90,.15),(1.94,.23),(1.94,.79),(1.86,.89),(1.80,.73),(1.80,.16)],PEARL)
            sidepanel([(1.87,.84),(1.90,.84),(1.91,2.41),(1.88,2.41)],WINDOW)
            sidepanel([(1.80,.76),(1.94,.76),(1.94,.85),(1.80,.85)],DARK)
            # Individually moulded cushions, cantilevered feet and armrest returns.
            length=half-2.52
            count=max(3,round(length/.64))
            step=length/count
            for j in range(count):
                x=hand*(1.33+(j+.5)*step)
                shape=[(.97,.47),(.95,.53),(.99,.59),(1.47,.60),(1.52,.55),(1.50,.46)]
                section(x-step*.478,x+step*.478,[(s*y,z) for y,z in shape],SEAT)
                back=[(1.48,.58),(1.49,.67),(1.60,.95),(1.65,.98),(1.72,.94),(1.64,.58)]
                section(x-step*.478,x+step*.478,[(s*y,z) for y,z in back],SEAT)
                bar((x-step*.45,s*.98,.555),(x+step*.45,s*.98,.555),.009,STEEL,6)
                if j in (0,count-1):
                    plate(x,s*1.38,.32,.14,.62,.30,STEEL)
                    xend=x+hand*(-.43 if j==0 else .43)*step
                    bar((xend,s*1.54,.77),(xend,s*1.03,.70),.028,STEEL)
                    bar((xend,s*1.03,.70),(xend,s*.99,.54),.028,STEEL)
            bar((hand*1.2,s*1.38,.64),(hand*1.2,s*1.38,2.40),.028,POLE)
            bar((hand*1.2,s*1.38,2.40),(hand*1.2,s*1.16,2.62),.028,STEEL)
            section(hand*1.04,hand*1.24,[(s*1.77,.16),(s*1.93,.16),(s*1.93,2.63),
                    (s*1.61,2.79),(s*1.60,2.56),(s*1.78,2.39)],PEARL)
            plate(hand*1.15,s*1.75,1.12,.125,.055,.24,DARK)
            plate(hand*1.15,s*1.71,1.14,.080,.018,.09,TRIM)
            for k in range(4):
                plate(hand*(1.47+.10*k),s*1.799,.36,.048,.025,.14,DARK)
        for z,width,mat in ((2.58,.12,DARK),(2.55,.070,BLUE)):
            plate(0,s*1.18,z,2*half-2.42,width,.055,mat)
    # A warm vestibule light is set between the two observation saloons.
    plate(0,0,2.82,2.65,3.25,.17,PEARL,.20)
    plate(0,0,2.71,2.21,1.51,.095,DARK,.18)
    plate(0,0,2.65,1.93,1.23,.032,WARM,.16)
    for h in (-1,1):
        for k in range(13):
            plate(-.91+k*.15,h*.99,2.716,.088,.16,.032,DARK,.014)
        plate(h*1.28,0,.169,.048,2.68,.010,STEEL)
        for j in range(7):
            plate(h*(half-1.10),-.42+j*.14,.168,.29,.050,.012,STEEL)
    for hand in (-1,1):
        for k in range(8):
            a,b=pi*k/8,pi*(k+1)/8
            yz=[(1.66*cos(t),2.42+.45*sin(t)+h) for t,h in ((a,0),(b,0),(b,.025),(a,.025))]
            section(hand*1.31,hand*(half-.84),yz,WINDOW)
    export(name)


coach(8.2,"SM_ExpressCoach")
coach(4.8,"SM_DistrictCoach")
# Door leaf origin is at its midline, on the side of the train. Both faces are finished.
for x in (-.495,.495):
    plate(x,0,1.28,.071,.079,2.27,PEARL)
plate(0,0,.32,1.05,.085,.35,PEARL)
plate(0,0,2.35,1.05,.085,.21,PEARL)
plate(0,0,1.38,.93,.026,1.78,WINDOW)
plate(0,0,1.03,.95,.054,.052,STEEL)
export("SM_SlidingLeaf",[((-.525,-.04,.15),(.525,.04,2.45))])


def platform():
    # Y=2.09 is the boarding edge. The central two metres line up with the doors.
    for i in range(-6,6):
        x=(i+.5)*2
        plate(x,5.77,.016,1.989,7.34,.030,DARK,.025)
        for y,w in ((2.32,.12),(6.92,.075),(7.13,.035)):
            plate(x,y,.041,1.97,w,.018,TRIM)
        for j in range(6):
            plate(x-.72+j*.27,2.58,.041,.135,.21,.018,STEEL,.02)
    for x in (-10,-5,5,10):
        # The columns rake away from the track. Colour breaks follow the actual joints.
        section(x-.20,x+.20,[(2.36,.08),(2.83,.08),(2.95,1.39),(3.85,2.91),
                (4.38,3.26),(8.67,3.26),(9.20,2.93),(9.39,2.15),(9.39,.08),
                (9.80,.08),(9.80,2.55),(9.53,3.42),(8.77,3.78),(4.13,3.78),
                (3.46,3.43),(2.46,1.68)],PEARL)
        for y in (2.62,9.59):
            plate(x,y,.15,.62,.54,.24,STEEL)
            plate(x,y,.30,.48,.40,.08,WARM)
        for y,z in ((2.67,.88),(9.59,1.48)):
            plate(x,y,z,.47,.49,.14,DARK)
        for side in (-1,1):
            # Recessed inspection plate, slot vents and fasteners on the jamb skin.
            plate(x+side*.211,2.67,.59,.030,.28,.30,STEEL)
            for j in range(4):
                plate(x+side*.231,2.67,.51+.047*j,.009,.18,.018,DARK)
            for y in (2.55,2.79):
                plate(x+side*.236,y,.71,.009,.027,.027,DARK)
        plate(x,6.11,3.25,.27,2.86,.075,WHITE)
    for hand in (-1,1):
        # The flared tube passes through a finished bulkhead. A separate
        # pedestrian portal beside it connects to the surrounding concourse.
        for i in range(20):
            a,b=pi*i/20,pi*(i+1)/20
            p,q=(3.54*cos(a),.12+3.54*sin(a)),(3.54*cos(b),.12+3.54*sin(b))
            section(hand*11.78,hand*12.,[p,q,(q[0],3.85),(p[0],3.85)],PEARL)
        for y,w in ((7.99,2.38),(9.48,.54)):
            plate(hand*11.87,y,1.82,.25,w,3.61,PEARL,.06)
            plate(hand*11.72,y,1.67,.063,w-.12,1.39,DARK,.07)
        plate(hand*11.87,5.13,3.45,.29,3.50,.76,PEARL,.08)
        plate(hand*11.69,5.14,3.14,.052,3.15,.06,WHITE)
        # The asymmetric station liner follows the bore on the far side; it
        # terminates overhead on the boarding side, exposing the whole car.
        for i in range(16):
            a,b=[pi*(.30+.70*j/16) for j in (i,i+1)]
            def arc(r,t):
                return (r*cos(t),.12+r*sin(t))
            profile=[arc(r,t) for t,r in ((a,3.54),(b,3.54),(b,3.67),(a,3.67))]
            section(hand*.001,hand*12.,profile,DARK if i in (12,13) else PEARL)
            for x in (3.9,8.1,11.8):
                lip=[arc(r,t) for t,r in ((a,3.41),(b,3.41),(b,3.56),(a,3.56))]
                section(hand*x,hand*(x+.16),lip,STEEL)
                if i in (3,4,8,9,14):
                    lip=[arc(r,t) for t,r in ((a,3.39),(b,3.39),(b,3.43),(a,3.43))]
                    section(hand*(x+.045),hand*(x+.108),lip,TRIM)
        for x in (2.1,6.3,10.45):
            plate(hand*x,-3.40,1.03,.83,.04,.22,DARK)
            plate(hand*x,-3.36,1.03,.56,.03,.09,TRIM)
        # Low waiting benches and a planted pocket occupy the sides of the concourse.
        for j in range(4):
            x=hand*(6.45+j*.57)
            plate(x,8.69,.48,.55,.58,.14,SEAT,.075)
            plate(x,8.98,.76,.55,.13,.47,SEAT,.065)
        plate(hand*7.31,8.74,.32,2.35,.47,.13,STEEL,.08)
        for x in (6.55,8.02):
            plate(hand*x,8.74,.17,.18,.38,.34,DARK)
        for j in range(3):
            x=hand*(3.95+j*2.98)
            plate(x,9.69,.54,2.94,.18,1.07,PEARL,.06)
            plate(x,9.69,1.79,2.94,.064,1.45,WINDOW)
            plate(x,9.69,2.78,2.94,.21,.53,PEARL,.06)
            plate(x,9.56,2.53,2.64,.045,.04,WARM)
        plate(hand*7.35,9.52,1.93,2.76,.12,.86,DARK,.09)
        plate(hand*7.35,9.447,1.88,1.97,.018,.027,TRIM)
        for j in range(6):
            plate(hand*(6.44+.365*j),9.43,1.88,.067,.025,.067,WHITE,.015)
        px,py=hand*7.5,3.00
        for z,r,mat in ((.19,.265,STEEL),(.38,.315,PEARL),(.62,.32,PEARL),(.65,.295,DARK)):
            plate(px,py,z,r*2,r*2,.08 if z>.6 else .35,mat,r)
        for j in range(12):
            t=j*2.39996
            reach=.29+.13*cos(j*1.37)
            height=.46+.16*sin(j*2.08)
            apex=(px+reach*cos(t),py+reach*sin(t),.66+height)
            mid=Vector((px+.6*reach*cos(t),py+.6*reach*sin(t),.67+.80*height))
            wing=Vector((-.052*sin(t),.052*cos(t),0))
            ridge=mid+Vector((0,0,.036))
            for edge in (mid+wing,mid-wing):
                solid([[(px,py,.66),tuple(edge),apex,tuple(ridge)],
                       [(px,py,.65),tuple(edge-Vector((0,0,.006))),(apex[0],apex[1],apex[2]-.006),
                        tuple(ridge-Vector((0,0,.006)))]],"Foliage")
        # Full-height station glazing stops at the central sliding-door aperture.
        start,end=1.11,11.86
        for j in range(5):
            x=hand*(start+(end-start)*(j+.5)/5)
            plate(x,2.16,1.46,(end-start)/5-.03,.035,2.80,WINDOW)
            plate(x,2.16,.26,(end-start)/5-.015,.15,.35,PEARL)
        for y,z,w,h,mat in ((2.16,2.94,.24,.17,STEEL),(2.17,3.12,.39,.21,PEARL),
                             (2.15,.56,.12,.06,STEEL),(5.87,3.92,7.8,.18,PEARL),
                             (6.2,3.79,1.17,.16,DARK),(6.79,3.71,.055,.025,WARM)):
            plate(hand*6.0,y,z,11.99,w,h,mat)
        plate(hand*1.15,2.17,1.49,.17,.25,2.93,PEARL)
        plate(hand*1.15,2.315,1.62,.065,.025,.75,TRIM)
        for j in range(7):
            plate(hand*(1.48+j*.145),2.39,.052,.07,.24,.02,POLE)
        for j in range(6):
            x=hand*(1.8+j*1.7)
            plate(x,7.61,.042,.87,.24,.015,STEEL,.045)
            for k in range(7):
                plate(x-.30+k*.10,7.61,.053,.055,.16,.009,DARK)
            for y in (4.56,7.95):
                plate(x,y,3.813,1.60,.55,.045,STEEL,.05)
                plate(x,y,3.781,1.43,.38,.026,DARK,.04)
        # Suspended two-sided route flag; finished faces receive live Meridian text.
        plate(hand*5.0,6.1,2.93,.265,2.77,.53,DARK,.065)
        plate(hand*5.0,6.1,2.65,.23,2.53,.035,TRIM)
    plate(0,2.17,3.07,2.62,.39,.45,PEARL)
    plate(0,2.38,3.07,2.38,.025,.29,DARK)
    fixed=[((a,2.1,.05),(b,2.24,2.94)) for a,b in ((-11.86,-1.07),(1.07,11.86))]
    for lo,hi in ((-8.43,-6.17),(6.17,8.43)):
        fixed.append(((lo,8.41,.20),(hi,9.04,.95)))
    for x in (-7.5,7.5):
        fixed.append(((x-.25,2.74,.03),(x+.25,3.26,.65)))
    for x in (-11.87,11.87):
        fixed.append(((x-.12,6.80,.03),(x+.12,9.74,3.6)))
    for x in (-10,-5,5,10):
        for y in (2.63,9.6):
            fixed.append(((x-.20,y-.19,.05),(x+.20,y+.19,2.4)))
    export("SM_TransitPlatform",fixed)


platform()

# Fit to the separate rail and platform datums at each station. The render
# mesh doubles as the convex walkable surface (six vertices).
section(-1.07,1.07,[(2.015,-.025),(4.15,-.025),(4.15,.025),(2.37,.42),(2.015,.42)],STEEL)
for x in (-.88,-.62,-.36,-.10,.16,.42,.68,.94):
    plate(x,2.25,.425,.085,.20,.009,POLE)
export("SM_BoardingSill")


def bore(enclosed):
    # A twelve metre bay. Repeated joints are at one end only.
    def lining(x1,x2,r,thickness,a,b,mat,steps):
        for i in range(steps):
            ang=[a+(b-a)*j/steps for j in (i,i+1)]
            yz=[(rad*cos(t),rad*sin(t)) for t,rad in
                ((ang[0],r),(ang[1],r),(ang[1],r+thickness),(ang[0],r+thickness))]
            section(x1,x2,yz,mat)
    if enclosed:
        lining(-6.03,6.03,4.82,.10,0,pi,PEARL,20)
    for start,w,r,mat in ((-6,.56,4.62,DARK),(-5.87,.08,4.57,TRIM),(-5.28,.12,4.71,STEEL)):
        lining(start,start+w,r,.23,0,pi,mat,20)
    for s in (-1,1):
        plate(0,s*3.63,.22,12,.39,.25,DARK)
        if enclosed:
            section(-6,6,[(s*4.65,1.0),(s*4.44,1.69),(s*4.34,1.67),(s*4.54,.98)],DARK)
        for j in (-3.8,2.2):
            section(j,j+1.1,[(s*4.53,1.08),(s*4.48,1.25),(s*4.43,1.24),(s*4.49,1.07)],WHITE)
    # The central bed is recessed relative to both guide rails.
    plate(0,0,.028,12.02,9.79,.047,DARK)
    export("SM_TransitBore" if enclosed else "SM_TransitViaduct")


bore(True)
bore(False)

# From the narrow station liner to the wider running tunnel, form one continuous
# tapered shell. Transform every longitudinal slice, including the gasket rings.
def throat(radius,name):
    def radius_at(x):
        return 3.54+(radius-3.54)*(x+6)/12
    for i in range(24):
        a,b=pi*i/24,pi*(i+1)/24
        def rim(x,lip):
            r=radius_at(x)
            return [(x,(r+d)*cos(t),(r+d)*sin(t)+.12*(6-x)/12)
                    for t,d in ((a,-lip),(b,-lip),(b,.12),(a,.12))]
        solid([rim(-6,0),rim(6,0)],DARK if i in (2,3,20,21) else PEARL)
        for x in (-5.9,-1.,4.2):
            solid([rim(x,.095),rim(x+.18,.095)],STEEL)
            if i in (3,4,7,8,15,16,19,20):
                solid([rim(x+.06,.11),rim(x+.10,.11)],TRIM)
    plate(0,0,.015,12.01,6.9,.055,DARK)
    export(name)


throat(6.1,"SM_ExpressThroat")
throat(5.,"SM_DistrictThroat")

# The rail gauge is independent of enclosure radius and station type.
for s in (-1,1):
    section(-6.007,6.007,[(s*1.12,.055),(s*1.32,.055),(s*1.32,.085),(s*1.25,.085),
            (s*1.25,.105),(s*1.29,.105),(s*1.29,.14),(s*1.15,.14),(s*1.15,.105),
            (s*1.19,.105),(s*1.19,.085),(s*1.12,.085)],STEEL)
for x in (-4.5,-1.5,1.5,4.5):
    plate(x,0,.062,.19,3.59,.034,STEEL)
    for s in (-1,1):
        plate(x,s*1.39,.088,.13,.11,.045,DARK)
export("SM_TransitGuideRail")
for s in (-1,1):
    plate(0,s*1.22,.31,1.68,.59,.58,DARK,.13)
    plate(.28,s*1.22,.75,.56,.55,.46,PEARL,.07)
    bar((-.80,s*1.22,.77),(.31,s*1.22,.77),.105,STEEL)
    plate(-.79,s*1.22,.77,.20,.60,.38,DARK,.07)
    plate(-.91,s*1.22,.78,.029,.37,.044,WARM)
export("SM_TransitBuffer")
