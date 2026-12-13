"""Civilian survey architecture and exposed geology in Unreal's local metre frame."""
import json
import math
import random
import runpy
import sys
from pathlib import Path

import bpy
from mathutils import Vector
ROOT=Path(__file__).resolve().parent
sys.path.insert(0,str(ROOT.parents[2]/"Production/Modeling/Shared"))
from BlenderKit import Family
K=Family(ROOT)
M={
    "CastStone":((.53,.482,.405),.74,0.),"Patina":((.31,.113,.049),.57,.52),
    "Brass":((.486,.322,.139),.40,.74),"Stainless":((.43,.464,.458),.35,.78),
    "Graphite":((.073,.075,.069),.67,.32),"Offwhite":((.615,.575,.476),.48,.16),
    "Glazed":((.108,.205,.216),.19,.61),"WarmLamp":((.88,.598,.296),.3,.12),
    "BasaltStone":((.136,.136,.128),.83,.04),"OxideStone":((.31,.119,.065),.72,.12),
    "GneissStone":((.20,.211,.21),.82,.05),"DeepGlacier":((.11,.297,.354),.25,.08),
    "CloudyIce":((.485,.669,.695),.39,.03),"OldFlow":((.088,.084,.077),.81,.09),
    "NewFlow":((.141,.132,.12),.64,.13),"Vesicles":((.160,.091,.054),.82,.04),
}
for name,(rgb,rough,metal) in M.items():
    K.material(name,rgb,rough,metal,tile=None,emission=.65 if name=="WarmLamp" else 0)
def ue(p):return (p[0],-p[1],p[2])
def box(name,p,size,mat,r=.02):
    return K.box(name,ue(p),size,mat,r)
def beam(name,a,b,w,h,mat,r=.015):
    return K.beam(name,ue(a),ue(b),w,h,mat,r)
def tube(name,a,b,rad,mat,rb=None,n=16):
    return K.tube(name,ue(a),ue(b),rad,mat,end_radius=rb,sides=n)
def ring(name,p,axis,r,t,mat,n=32):
    return K.ring(name,ue(p),ue(axis),r,t,mat,n)
def loft(name,rows,mats,bands=None,wear=.13,smooth=42):
    return K.loft(name,[[ue(p) for p in r] for r in rows],mats,bands,wear,smooth)
def shape(name,verts,faces,mats,ids,smooth=38):
    return K.mesh(name,[ue(p) for p in verts],[tuple(reversed(f)) for f in faces],mats,ids,wear=.15,smooth=smooth)
def out(name,fn):
    group=K.group(name+" editable components");fn();K.export(name,list(group.objects))
def bolts(a,b,num,normal,r=.035):
    a,b,n=Vector(a),Vector(b),Vector(normal).normalized()
    for i in range(num):
        p=a.lerp(b,.5 if num==1 else i/(num-1));tube("Captive fastener",p,p+n*r*.49,r,"Stainless",n=8)
def horizontal_pipe(a,b,r,mat="Stainless"):
    a,b=Vector(a),Vector(b);tube("Service main",a,b,r,mat,n=28)
    d=(b-a).normalized()
    for i in range(1,max(2,math.ceil((b-a).length/1.8))):
        p=a.lerp(b,i/max(2,math.ceil((b-a).length/1.8)))
        ring("Pipe union",p,d,r+.013,.019,mat)
def strut(a,b,w,mat="Patina"):
    beam("Rolled structural member",a,b,w,w*.82,mat,.014)
def curved_pipe(points,r,mat):
    for a,b in zip(points,points[1:]):tube("Curved service line",a,b,r,mat,n=18)
def concourse():
    # Cast column/corbel. Broad where it enters the canopy and radiused on the inside of the knee.
    yz=[(2.94,0.),(3.44,0.),(3.48,4.12),(3.57,5.14),(3.64,6.18),(-2.60,6.18),(-2.60,5.98),
        (-.93,5.76),(.63,5.43),(1.66,5.03),(2.24,4.63),(2.62,4.12),(2.85,3.51),(2.94,2.81)]
    loft("Cast transit canopy knee",[[(x,y,z) for y,z in yz] for x in (-.199,.199)],["CastStone"],smooth=34)
    box("Flared pier foot",(0,3.19,.21),(.733,.78,.42),"CastStone",.062)
    box("Bearing plate",(0,3.19,.449),(.643,.74,.072),"Patina",.018)
    box("Compression joint",(0,3.19,.495),(.471,.59,.037),"Graphite",.009)
    for i in (-1,1):
        for j in (-1,1):
            tube("Anchor rod",(i*.264,3.19+j*.294,.474),(i*.264,3.19+j*.294,.538),.031,"Stainless",n=6)
    box("Galvanised column shoe",(0,3.18,.16),(.67,.78,.32),"Stainless",.035)
    for s in (-1,1):
        for off in (-.26,.26):tube("Anchor nut",(s*.265,3.18+off,.32),(s*.265,3.18+off,.37),.039,"Graphite",n=6)
    for x in (-2.9,2.9):
        for y0,y1 in [(-3.75,-1.30),(-1.30,1.40),(1.40,3.70)]:
            a=(x,y0,6.16);b=(x,y1,6.16);upper=(x,(y0+y1)/2,6.78)
            strut(a,b,.11);strut(a,upper,.082);strut(upper,b,.082)
        for y in (-3.68,-1.30,1.4,3.67):
            box("Truss connection gusset",(x,y,6.26),(.16,.28,.25),"Patina",.02)
    for y in (-3.72,-1.3,1.4,3.7):strut((-3,y,6.70),(3,y,6.70),.14)
    # Overlapping sheets and raised folded standing seams cast their own shadows.
    for i in range(9):
        y=-3.34+i*.84;z=6.83-.047*y
        p=box("Standing seam roof sheet",(0,y,z),(6.,.856,.067),"Offwhite",.012);p.rotation_euler.x=.047
        beam("Roof seam cap",(-3,y-.394,z+.056),(3,y-.394,z+.056),.040,.061,"Stainless",.009)
    beam("Hemmed gutter",(-3,3.78,6.63),(3,3.78,6.63),.21,.24,"Patina",.04)
    curved_pipe([(.33,3.78,6.55),(.33,3.78,6.18),(.33,3.53,5.94),(.33,3.53,.44),(.33,3.67,.26)],.072,"Stainless")
    for z in (1.1,3.3,5.4):ring("Downpipe clip",(.33,3.53,z),(0,0,1),.077,.012,"Graphite",20)
    for x in (-1.4,1.4):
        box("Recessed concourse luminaire",(x,-1.65,6.15),(2.06,.146,.13),"Graphite",.02)
        box("Diffused task light",(x,-1.65,6.077),(1.92,.103,.018),"WarmLamp",.008)
    bolts((.199,3.06,.78),(.199,3.06,4.1),6,(1,0,0),.03)

def facade():
    # A facade bay, modelled in section; the dock road runs along the -X face.
    for y in (-2.93,2.93):
        yz=[(-.15,0),(.40,0),(.31,11.95),(-.21,12.67),(-1.98,12.47),(-1.98,12.02),(-.45,11.60)]
        loft("Cast facade mullion",[[(x,yy,z) for x,z in yz] for yy in (y-.12,y+.12)],["CastStone"],smooth=36)
    for s in range(3):
        y=-1.94+s*1.94
        for z,h in [(2.16,3.68),(6.06,3.76),(9.99,3.68)]:
            box("Inset terminal glazing",(.014+.026*(s==1),y,z),(.10,1.87,h),"Glazed",.027)
            for edge in (-1,1):
                box("Folded reveal",(-.095,y+edge*.895,z),(.206,.07,h-.045),"Patina",.007)
            box("Sill return",(-.132,y,z-h*.5+.045),(.39,1.84,.10),"CastStone",.015)
    for floor in (4.06,8.0):
        box("Slab shadow",(-.11,0,floor-.09),(.16,5.78,.41),"Patina",.015)
        box("Horizontal sun hood",(-.43,0,floor+.05),(.87,5.98,.123),"Offwhite",.022)
    for s in range(3):
        y=-1.94+s*1.94
        for e in (-.94,.94):box("Glazing mullion",(-.073,y+e,6.17),(.16,.045,11.9),"Stainless",.009)
    for z in (.27,4.08,8.02,11.9):box("Pressure bar",(-.086,0,z),(.18,5.88,.084),"Stainless",.008)
    for yy in (-1.96,1.96):
        for j in range(13):
            z=4.43+j*.246
            b=box("Bronze sun louvre",(-.32,yy,z),(.37,1.63,.043),"Brass",.012);b.rotation_euler.y=-.29
        for y in (yy-.8,yy+.8):beam("Louvre jamb",(-.30,y,4.21),(-.30,y,7.52),.05,.07,"Patina",.01)
    box("Kick panel",(-.14,0,.30),(.27,6.,.57),"CastStone",.03)
    box("Upper drip",(-.38,0,12.32),(1.28,6.0,.23),"Offwhite",.035)
    for y in (-2.71,2.71):bolts((-.24,y,1.1),(-.24,y,10.9),8,(-1,0,0),.027)

def express():
    for y in (-1.563,1.563):
        for x in (-7.11,-5.29,5.29,7.11):
            tube("Hub boss",(x,y*.947,.43),(x,y,.43),.133,"Graphite",n=28)
            tube("Hub cap",(x,y,.43),(x,y*1.018,.43),.082,"Stainless",n=12)
            ring("Hub seal",(x,y,.43),(0,1,0),.111,.009,"Patina",24)
    for s in (-1,1):
        for end in (-1,1):
            x=5.56*end;y=1.31*s
            beam("Outer axle box cheek",(x-.96,y,.51),(x+.96,y,.51),.16,.22,"Graphite",.037)
            for dx in (-.53,.53):
                xx=x+dx
                for i in range(7):
                    z=.49+i*.055;ring("Secondary suspension coil",(xx,y,z),(0,0,1),.128,.022,"Graphite",24)
                tube("Damper dust cover",(xx+.176,y,.28),(xx+.206,y,.91),.056,"Stainless",n=18)
                box("Spring top pan",(xx,y,.90),(.36,.29,.081),"Patina",.024)
        horizontal_pipe((-5.60,s*1.51,.99),(5.60,s*1.51,.99),.038,"Patina")
    for x in (-.99,.99):
        box("Entrance jamb wear edge",(x,1.63,2.32),(.065,.068,1.98),"Stainless",.015)
        bolts((x,1.673,1.49),(x,1.673,3.15),8,(0,1,0),.014)
    box("Centre door sill",(0,1.67,1.32),(1.98,.22,.045),"Stainless",.012)
    for i in range(24):
        x=-.92+i*.08;beam("Sill grip chevron",(x,1.59,1.349),(x+.045,1.74,1.349),.012,.006,"Graphite",.002)
def drawers():
    for col in range(5):
        x=(col-2)*.83
        for row in range(4):
            z=.56+row*.36
            box("Sealed sample bay",(x,0,z),(.81,.38,.34),"Graphite",.023)
            if (col,row) in ((1,1),(3,2)):
                box("Drawn tray",(x,-.282,z-.085),(.66,.24,.034),"Stainless",.006)
                for j in range(4):
                    a=x-.237+j*.158
                    tube("Reference section",(a,-.374,z-.034),(a,-.21,z-.034),.043,
                         "Offwhite" if j%2 else "Patina",n=12)
                beam("Tray grip",(x-.14,-.405,z-.079),(x+.14,-.405,z-.079),.024,.018,"Brass",.004)
                continue
            box("Glazed drawer",(x,-.212,z+.025),(.644,.039,.207),"Glazed",.017)
            box("Specimen tray lip",(x,-.231,z-.081),(.64,.052,.018),"Offwhite",.003)
            beam("Drawer pull",(x-.113,-.271,z-.104),(x+.113,-.271,z-.104),.022,.021,"Brass",.008)
    for x in (-2.14,2.14):box("Cabinet upright",(x,0,1.04),(.105,.47,1.9),"Stainless",.018)
    box("Cabinet plinth",(0,0,.21),(4.35,.52,.32),"Patina",.025)
    box("Inspection hood",(0,-.05,1.92),(4.36,.63,.15),"Offwhite",.038)
    box("Case light",(0,-.29,1.83),(4.06,.04,.014),"WarmLamp",.003)
def ore_bridge():
    for x in (-6.84,-3.12,.12,3.12,6.84):
        beam("Roller tie",(x,-1.17,7.77),(x,1.17,7.77),.105,.17,"Graphite")
        for s in (-1.,1.):
            ring("Restraining flange",(x,s*.72,7.98),(1,0,0),.212,.029,"Stainless",22)
    for z,sx,sy in ((4.47,.35,.36),(5.91,.78,.70)):
        x=5.14-(z-4.47)*.062
        for side in (-1,1):
            beam("Chute support",(x-sx,side*sy,z),(x+sx,side*sy,z),.083,.086,"Stainless")
            beam("Chute return",(x+side*sx,-sy,z),(x+side*sx,sy,z),.083,.086,"Stainless")
    for x in (-7.2,-.05,7.2):
        for s in (-1,1):
            y=s*1.55
            box("Concrete foundation",(x,y,.20),(.97,1.0,.40),"CastStone",.048)
            beam("Rivet-built bent",(x,y,.39),(x,s*1.23,7.32),.24,.27,"Patina",.022)
            box("Base plate",(x,y,.43),(.60,.64,.078),"Stainless",.014)
            bolts((x-.23,y-.23,.47),(x+.23,y-.23,.47),2,(0,0,1),.049)
        strut((x,-1.40,2.1),(x,1.24,7.08),.14);strut((x,1.40,2.1),(x,-1.24,7.08),.14)
        for y in (-1.23,1.23):
            box("Gusset plate",(x,y,6.87),(.61,.10,.66),"Patina",.025)
            bolts((x-.23,y+.065,6.65),(x+.23,y+.065,6.65),4,(0,1,0),.029)
    for side in (-1,1):
        y=1.24*side
        for z in (6.58,7.49,8.62):strut((-7.85,y,z),(7.86,y,z),.11 if z==8.62 else .18)
        for j in range(10):
            x=-7.8+j*1.56;strut((x,y,6.62),(x+.78,y,7.45),.08);strut((x+.78,y,7.45),(x+1.56,y,6.62),.08)
            tube("Access handrail post",(x,y,7.47),(x,y,8.62),.036,"Stainless")
    for i in range(65):
        x=-7.80+i*.244;beam("Ganway grate",(x,-1.19,7.51),(x,1.19,7.51),.074,.043,"Graphite",.006)
    for y in (-.72,.72):
        horizontal_pipe((-7.7,y,7.98),(7.7,y,7.98),.19,"Patina")
    loft("Transfer chute",[[(x-.93,y-.81,6.56),(x+.93,y-.81,6.56),(x+.93,y+.81,6.56),(x-.93,y+.81,6.56)] for x,y in [(5.,0.)]]+
         [[(4.88,-.31,4.4),(5.40,-.31,4.4),(5.40,.31,4.4),(4.88,.31,4.4)]],["Patina","Graphite"],lambda a,b:b%2)
def cryopipes():
    for y in (-.30,.32):
        for x in (-4.35,1.1,4.52):
            tube("Insulated splice",(x-.18,y,1.15),(x+.18,y,1.15),.287,"Offwhite",n=24)
            for dx in (-.117,.117):
                ring("Saddle clamp",(x+dx,y,1.15),(1,0,0),.286,.016,"Stainless",24)
            box("Clamp lock",(x,y,1.43),(.31,.072,.061),"Graphite",.008)
    for i,x in enumerate((-5.62,-2.81,0,2.81,5.62)):
        box("Thermal anchor footing",(x,0,.22),(.5,1.58,.45),"CastStone",.035)
        for side in (-1,1):
            beam("Thermal saddle cheek",(x,side*.61,.41),(x,side*.61,1.22),.095,.11,"Stainless",.012)
            bolts((x-.14,side*.61,.46),(x+.14,side*.61,.46),2,(0,0,1),.038)
        beam("Sliding saddle",(x,-.68,.84),(x,.68,.84),.16,.14,"Graphite")
    for y in (-.30,.32):
        horizontal_pipe((-6.2,y,1.15),(6.2,y,1.15),.254,"Offwhite")
        for j in range(11):ring("Cladding bead",(-5.80+j*1.15,y,1.15),(1,0,0),.257,.013,"Stainless",28)
        for x in (-3.43,2.48):
            for j in range(9):ring("Bellows convolution",(x+j*.046,y,1.15),(1,0,0),.259+.012*math.sin(j*.36),.020,"Stainless",32)
        curved_pipe([(-5.8,y,1.50),(-5.8,y,1.73),(-5.6,y,1.93),(-5.35,y,1.93)],.045,"Brass")
def stack():
    for s in (-1.,1.):
        for z in (6.11,10.28):
            x=s*(1.49-(z-.48)*.46/12.22)
            tube("Flue port",(x,0,z),(x+.21*s,0,z),.197,"Graphite",n=20)
            ring("Port flange",(x+.19*s,0,z),(1,0,0),.213,.046,"Stainless",24)
            tube("Thermal plug",(x+.21*s,0,z),(x+.24*s,0,z),.143,"Offwhite",n=20)
    for r,z,mat in [(2.1,0.28,"CastStone"),(1.80,.52,"Stainless")]:
        tube("Stack foundation",(0,0,0),(0,0,z),r,mat,n=40)
    tube("Refractory lined stack",(0,0,.48),(0,0,12.7),1.49,"Patina",1.03,48)
    for j in range(10):
        z=.64+j*1.29;r=1.49-(z-.48)*.46/12.22
        ring("Course expansion band",(0,0,z),(0,0,1),r,.045,"Stainless",48)
    tube("Crown insulation",(0,0,12.63),(0,0,12.83),1.085,"Graphite",n=48)
    ring("Crown drip edge",(0,0,12.83),(0,0,1),1.06,.063,"Stainless",48)
    for s in (-1,1):
        tube("Access ladder stile",(s*.29,-1.69,.68),(s*.29,-1.43,12.49),.045,"Stainless")
    for j in range(38):
        z=.77+j*.305;y=-1.69+.26*(z/12.49);tube("Anti-slip ladder rung",(-.29,y,z),(.29,y,z),.023,"Patina",n=12)
    for j in range(10):
        z=2.0+j*.98
        pts=[(.39*math.cos(a),-1.57-.46*math.sin(a),z) for a in [k*math.pi/12 for k in range(13)]]
        curved_pipe(pts,.024,"Stainless")
    for y in (-.52,.52):
        horizontal_pipe((1.42,y,2.24),(3.82,y,2.24),.27,"Graphite")
        for x in (1.74,3.11):ring("Ceramic isolation flange",(x,y,2.24),(1,0,0),.318,.046,"Offwhite",32)
    tube("Inspection boss",(1.41,0,3.94),(1.64,0,3.94),.398,"Stainless",n=40)
    tube("Service port face",(1.63,0,3.94),(1.69,0,3.94),.34,"Graphite",n=40)
    for j in range(12):
        a=j*math.tau/12;tube("Inspection cover nut",(1.69,.31*math.cos(a),3.94+.31*math.sin(a)),(1.72,.31*math.cos(a),3.94+.31*math.sin(a)),.027,"Stainless",n=6)
def icewall():
    rng=random.Random(509);vs=[];fs=[];ids=[];nx=123;nz=36
    for a in range(nx):
        x=(a/(nx-1)-.5)*30
        base=.46*math.sin(.40*x)+.23*math.cos(x*.91)
        h=6.2+2.*math.sin(.16*x+.8)+.56*math.sin(x*.79)
        seam=.33*math.sin(x*.39)+.43*math.sin(x*.12)
        for k in range(nz):
            f=k/(nz-1)
            z=-.8+f*(h+.8)
            y=base+.24*math.sin(z*.63+x*.24)+.12*math.cos(z*2.+x*.22)+f*f*1.4
            y+=.19*math.sin(x*2.16)*(1.-f)+rng.uniform(-.089,.089)
            # Compression folds, flutes and short vertical crevasses.
            split=(.5+.5*math.cos(x*1.83+.35*z+.81*math.cos(x*.7)))**12
            y+=.32*split*(.2+f)+.058*math.sin(x*5+z*.61)
            y-=.18*math.exp(-((f-.15)*11)**2)
            fold=.17*math.sin(x*.53+z*.46)+.10*math.cos(x*.86-z*.32)
            vs.append((x,y,z+seam+fold+.04*math.sin(x*1.51+k*.47)-f**7*split*.34))
    for a in range(nx-1):
        for k in range(nz-1):
            p=a*nz+k;q=(a+1)*nz+k;fs.extend([(p,q,q+1),(p,q+1,p+1)])
            for t in (.3,.7):
                x=vs[p][0]+t*.24
                grade=k+t+1.28*math.cos(x*.48+k*.23)+.76*math.sin(.68*x+.5)
                band=0 if grade<4.4+rng.random()*.7 else 1
                if (8<grade<9+.55*math.cos(x*.76) or 20<grade<21.6 or
                    26.5<grade<27.2 or grade>31.4+rng.random()*1.2):band=2
                ids.append(band)
    for a in range(nx-1):
        p=a*nz+nz-1;q=(a+1)*nz+nz-1
        n=len(vs);vs.extend([(vs[q][0],vs[q][1]+4.4,vs[q][2]-.36),(vs[p][0],vs[p][1]+4.4,vs[p][2]-.36)])
        fs.append((p,q,n,n+1));ids.append(2)
    shape("Sheared and layered glacier margin",vs,fs,["GneissStone","DeepGlacier","CloudyIce"],ids,38)
def lava():
    rng=random.Random(827);v=[];faces=[];ids=[];nx,ny=105,85
    for j in range(ny):
        f=j/(ny-1)
        for i in range(nx):
            x=(i/(nx-1)-.5)*20
            margin=.73*math.sin(x*.46)+.45*math.cos(x*.82)-.96*math.cos(x*.23)
            y=margin+f*10.4
            phase=6.78*y+1.93*math.sin(x*.73+y*.41)+.38*x+.91*math.cos(1.36*x-.43*y)
            crest=.158*(.5+.5*math.sin(phase))**2.3-.063+.033*math.cos(phase*1.91+x*.62)
            z=.54*(1-math.exp(-f*13))+.24+crest*(.42+.58*math.sin(f*1.6))+.13*math.sin(x*.58+y*.36)
            z+=.05*math.sin(2.21*x+y)*math.cos(1.39*y)+rng.uniform(-.012,.012)
            v.append((x,y,z))
    for j in range(ny-1):
        for i in range(nx-1):
            a=j*nx+i
            faces.extend([(a,a+1,a+1+nx),(a,a+1+nx,a+nx)])
            worn=j<4 and math.sin(.51*i+.14*j)+math.cos(i*.37+j*1.5)>1.25
            ids.extend([2 if worn else 1]*2)
    # Roll crust under the leading toe. Share every edge across adjacent spans.
    prev=0
    for retreat,height,band in ((-.16,.75,1),(-.19,.36,2),(-.08,0.,0)):
        n=len(v)
        for i,(x,y,z) in enumerate(v[:nx]):
            v.append((x,y+retreat*(.89+.24*math.sin(x*1.91)),(z+.08)*height-.08))
            if i:
                faces.append((prev+i-1,n+i-1,n+i,prev+i))
                ids.append(band)
        prev=n
    shape("Cooling lobes at the younger flow margin",v,faces,["OldFlow","NewFlow","Vesicles"],ids,39)
def archive():
    for x in (0.,2.55):
        section=[(-2.11,-1.81),(-2.11,.91),(-1.94,1.18),(-1.59,1.39),(1.59,1.39),(1.94,1.18),(2.11,.91),(2.11,-1.81)]
        for (a,b),(d,e) in zip(section,section[1:]):
            beam("Rolled pressure frame",(x,a,b),(x,d,e),.132,.137,"Offwhite",.029)
        for s in (-1,1):
            for z in (-1.34,-.57,.44,.84):
                box("Splice doubler",(x,s*2.032,z),(.233,.031,.28),"Stainless",.013)
                bolts((x-.068,s*2.009,z-.078),(x-.068,s*2.009,z+.078),2,(0,-s,0),.014)
    for s in (-1,1):
        horizontal_pipe((-.19,s*1.87,1.20),(2.74,s*1.87,1.20),.075,"Brass")
        beam("Floor track",(-.19,s*1.76,-1.91),(2.74,s*1.76,-1.91),.06,.017,"WarmLamp",.008)
    for x in (.42,1.16,1.90):
        if x==1.16:
            box("Return cassette recess",(x,2.127,.12),(.658,.046,1.148),"Stainless",.021)
            for z in (-.31,.012,.336):
                box("Transfer slide",(x,2.021,z),(.63,.143,.047),"Offwhite",.009)
                if z<.3:
                    box("Cold box",(x,2.018,z+.135),(.49,.132,.202),"Offwhite",.018)
                    box("Clamp",(x,1.934,z+.154),(.093,.047,.084),"Brass",.01)
        else:
            box("Archive service panel",(x,2.125,.12),(.66,.08,1.15),"Offwhite",.045)
        beam("Service handle",(x-.07,2.054,.11),(x+.07,2.054,.11),.016,.022,"Brass",.006)
        for y in (.78,-.78):
            box("Ceiling task light",(x,y,1.495),(.56,.16,.061),"WarmLamp",.015)
def orbital_hub():
    for x,s in ((.47,-1),(2.82,1)):
        y=s*2.93
        box("Umbilical reel housing",(x,y,-.48),(.92,.41,.91),"Offwhite",.086)
        for j in range(4):
            ring("Coiled service lead",(x,y+s*(.249+j*.049),-.44),(0,1,0),.319,.032,"Brass",24)
        tube("Hub",(x,y,-.44),(x,y+s*.45,-.44),.181,"Stainless",n=24)
        tube("Dust cap",(x,y+s*.45,-.44),(x,y+s*.476,-.44),.149,"Offwhite",n=16)
    for s in (-1,1):
        y=s*2.95
        for start in (-.80,.70,2.20):
            a=(start,y,-1.10);b=(start+.90,y,-.05)
            strut(a,b,.092,"Stainless");strut((start+.90,y,-.05),(start+1.50,y,-1.10),.092,"Stainless")
        for i in range(3):
            yy=s*(2.78+i*.18);horizontal_pipe((-.95,yy,-.78),(3.9,yy,-.78),.059,"Brass" if i==0 else "Stainless")
        for x in (0.,1.85,3.45):
            box("Blanket restraint flange",(x,y,-.82),(.184,.51,.32),"Offwhite",.034)
            bolts((x-.055,y-.12,-.65),(x+.055,y+.12,-.65),3,(0,0,1),.027)
for name,make in [("ConcourseBay",concourse),("TerminalFacade",facade),("ExpressUnderframe",express),("SpecimenCabinet",drawers),
        ("OreTransfer",ore_bridge),("ThermalMain",cryopipes),("StackService",stack),
        ("GlacierScarp",icewall),("YoungFlowLip",lava),("ArchiveBay",archive),("BerthServices",orbital_hub)]:
    out(name,make)
runpy.run_path(str(ROOT.parent/"GeologyForms/BuildLandforms.py"))["quarry"](K)
(ROOT/"Components.json").write_text(json.dumps(K.exports,indent=2)+"\n")
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(ROOT/"SurveySites.blend"),compress=True)

