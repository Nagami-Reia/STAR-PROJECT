"""The Redbank, Coldstep and Ashgate shifts, modelled in metres from the field-shift-remnants plate."""
import json
import math
from pathlib import Path
import sys

import bpy

ROOT=Path(__file__).resolve().parent
sys.dont_write_bytecode=True
sys.path.insert(0,str(ROOT))
from BuildArchitecture import Mesh,setup_materials

OUT=ROOT/"FieldShift"

def ring(m,a,b,outer,inner,material,steps=32,first=0.,last=math.tau):
    """Annular castings with an open bore, including the cut faces of a broken casting."""
    from mathutils import Vector
    a,b=Vector(a),Vector(b)
    axis=(b-a).normalized()
    u=axis.cross(Vector((0.,0.,1.)) if abs(axis.z)<.9 else Vector((1.,0.,0.))).normalized()
    v=axis.cross(u)
    for i in range(steps):
        angles=[first+(last-first)*j/steps for j in (i,i+1)]
        edges=[u*math.cos(t)+v*math.sin(t) for t in angles]
        m.skin([[pt+edges[0]*inner,pt+edges[0]*outer,pt+edges[1]*outer,pt+edges[1]*inner] for pt in (a,b)],material)

def pallet(m,length,width):
    for y in (-.34*width,0.,.34*width):
        m.slab((0,y,-.035),length,.12,.18,"Oxide",.027)
    for j in range(8):
        x=length*((j+.5)/8.-.5)
        m.slab((x,0,.145),length/8.-.028,width,.063,"Cladding",.019)
        for y in (-.34*width,.34*width):m.lathe((x,y,.207),[(0,.022),(.009,.018)],"Stainless",8)
    m.solid((0,0,-.035),length,width,.25)

def changeout(m):
    pallet(m,2.04,1.38)
    m.slab((-.39,-.04,.209),.86,.94,.019,"Carbon",.048)
    for y in (-.485,.405):m.slab((-.39,y,.223),.854,.021,.059,"Stainless",.01)
    for x in (-.794,.016):m.slab((x,-.04,.221),.021,.904,.059,"Stainless")
    for x,angle in ((-.62,.27),(-.17,-.20)):
        for dx,r,w in ((-.085,.29,.16),(.02,.365,.060)):
            ring(m,(x+dx,-.04,.54),(x+dx+w,-.04,.54),r,.166,"Oxide",24,angle,math.tau+angle-.34)
        for i in range(8):
            t=math.tau*i/8.+.16
            y,z=-.04+.30*math.cos(t),.54+.30*math.sin(t)
            m.tube((x+.071,y,z),(x+.093,y,z),.028,"Stainless",6)
    for z,h,r in ((.211,.072,.354),(.283,.215,.254),(.498,.053,.289)):
        ring(m,(.56,.15,z),(.56,.15,z+h),r,.151,"Stainless",32)
    for i in range(8):
        a=i*math.tau/8;xx=.56+.302*math.cos(a);yy=.15+.302*math.sin(a)
        m.lathe((xx,yy,.278),[(0,.026),(.012,.027)],"Carbon",12)
    m.solid((-.38,-.04,.20),.72,.70,.61)
    m.solid((.56,.15,.21),.64,.64,.34)

def muster(m):
    m.pipe([(-.89+i*.11,.039,1.48-.232*math.sin(i*math.pi/16)) for i in range(17)],.011,"Patina")
    for x in (-1.,1.):
        m.slab((x,0,-.12),.40,.36,.27,"Precast",.04)
        m.slab((x,0,.15),.31,.27,.032,"Stainless",.014)
        m.beam((x,0,.16),(x,0,1.91),.095,.12,"Patina")
        m.solid((x,0,.1),.11,.13,1.8)
    m.slab((0.,.003,1.34),2.22,.13,.52,"Patina",.053)
    m.solid((0.,.003,1.33),2.20,.13,.54)
    for i in range(6):
        x=-.88+i*.353
        m.slab((x,-.071,1.51),.13,.035,.21,"Brass",.024)
        m.pipe([(x,-.095,1.58),(x,-.14,1.43),(x,-.21,1.39),(x,-.25,1.46)],.016,"Brass")
        for dx in (-.042,.042):m.tube((x+dx,-.091,1.68),(x+dx,-.10,1.68),.011,"Stainless",8)
        if i<4:continue
        m.pipe([(x-.083,-.20,1.26),(x-.076,-.20,1.40),(x,-.20,1.46),(x+.077,-.20,1.38),(x+.083,-.20,1.26)],.012,"Brass")
        m.lathe((x,-.20,.99),[(0,.077),(.03,.091),(.21,.089),(.25,.072)],"Glazed",20)
        m.lathe((x,-.20,1.21),[(0,.105),(.05,.104),(.092,.045)],"Brass",18)
        m.lathe((x,-.20,.974),[(0,.049),(.017,.095),(.041,.098)],"Brass",20)
        ring(m,(x,-.20,1.07),(x,-.20,1.082),.097,.089,"Stainless",20)
        for j in range(6):
            t=j*math.tau/6.;xx=x+.095*math.cos(t);yy=-.20+.095*math.sin(t)
            m.pipe([(xx,yy,1.23),(xx,yy,1.03),(x,-.20,.963)],.006,"Stainless")

def ore_skip(m):
    for s in (-1.,1.):
        m.tube((-.92,s*.534,.949),(.92,s*.534,.949),.027,"Stainless",12)
        m.tube((s*.92,-.534,.949),(s*.92,.534,.949),.027,"Stainless",12)
        for x in (-.45,.0,.45):
            m.beam((x,s*.383,.463),(x,s*.535,.941),.05,.04,"Oxide")
    for x in (-.57,.57):
        m.tube((x,-.61,.20),(x,.61,.20),.04,"Oxide")
        for y in (-.53,.53):
            m.tube((x,y-.047,.218),(x,y+.047,.218),.213,"Carbon",24)
            ring(m,(x,y-.055,.218),(x,y+.056,.218),.198,.166,"Stainless",24)
    m.slab((0,0,.34),1.57,.87,.13,"Oxide",.10)
    for y in (-.43,.43):
        m.beam((-.70,y,.41),(-.91,y,.94),.065,.058,"Oxide")
        m.beam((.70,y,.41),(.91,y,.94),.065,.058,"Oxide")
    m.skin([[(-.63,-.36,.42),(.63,-.36,.42),(.63,.36,.42),(-.63,.36,.42)],
            [(-.93,-.55,.95),(.93,-.55,.95),(.93,.55,.95),(-.93,.55,.95)],
            [(-.90,-.52,.95),(.90,-.52,.95),(.90,.52,.95),(-.90,.52,.95)],
            [(-.63,-.34,.46),(.63,-.34,.46),(.63,.34,.46),(-.63,.34,.46)]],"Oxide")
    for j in range(29):
        x=-.53+.175*(j%7);y=-.21+.186*((j//7)%3)+.041*math.sin(j*2.67)
        r=.079+.048*(.5+.5*math.cos(2.2*j))
        m.lathe((x+(j>20)*.18,y,.455+(j>20)*.092),[(0,.061),(.068,r),(.081+r*.75,.031)],"Ore",6+j%3,.72)
    for j in range(5):
        x=1.02+j*.18;y=-.31+.24*math.sin(j*2.3)
        m.lathe((x,y,-.04),[(0,.09),(.07,.126),(.14,.039)],"Ore",7,.78)
    m.solid((0,0,.33),1.64,.86,.60)

def sledge(m):
    for y in (-.45,.45):
        m.pipe([(-1.09,y,.09),(-1.23,y,.114),(-1.31,y,.19),(-1.33,y,.32),(-1.24,y,.406)],.031,"Stainless")
    for y in (-.48,.48):
        shape=[(-1.42,.40),(-1.31,.24),(-1.06,.094),(-.79,.048),(.89,.048),(1.16,.11),(1.34,.24)]
        for (x,h),(xx,hh) in zip(shape,shape[1:]):
            m.beam((x,y,h),(xx,y,hh),.112,.056,"Stainless")
        for x in (-.84,.61):
            m.pipe([(x-.18,y,.10),(x-.03,y,.39),(x+.19,y,.43)],.035,"Oxide")
    m.slab((-.01,0,.42),2.24,1.06,.073,"Cladding",.11)
    for x in (-.61,.42):
        m.lathe((x,0,.49),[(0,.345),(.06,.37),(.46,.37),(.50,.32),(.55,.245)],"Cladding",28,.99)
        for h in (.07,.475):ring(m,(x,0,.49+h),(x,0,.513+h),.381,.353,"Stainless",22)
        m.lathe((x,0,1.02),[(0,.255),(.04,.263),(.06,.234)],"Stainless",24)
        for y in (-.39,.39):
            m.beam((x,y,.48),(x,y*.76,1.045),.076,.022,"Canvas")
        m.beam((x,-.31,1.058),(x,.31,1.058),.080,.017,"Canvas")
        m.solid((x,0,.49),.72,.72,.55)
    m.slab((.40,-.542,.062),.65,.042,.13,"Stainless",.023)
    for x in (.15,.28,.52,.66):
        m.tube((x,-.555,.12),(x,-.573,.12),.020,"Brass",6)
    for x in (.72,.76,.80,.84,.88):m.slab((x,-.49,.044),.025,.15,.13,"Canvas",.012)
    m.solid((0,0,.37),2.28,1.04,.13)

def jacket(m):
    for x in (-.69,.79):
        ring(m,(x,0,.63),(x+.035,0,.63),.276,.252,"Stainless",32)
        m.slab((x+.018,-.275,.59),.073,.053,.098,"Brass",.015)
    for x in (-.96,.83):
        m.slab((x,0.,-.04),.45,1.03,.24,"Precast",.054)
        m.tube((x-.15,0,.55),(x+.15,0,.55),.40,"Patina",22)
    m.tube((-1.16,0,.63),(1.18,0,.63),.19,"Stainless",24)
    for a,b,r,mat in ((-1.16,-.17,.325,"Cladding"),(-.15,.20,.290,"Frost"),(.23,.48,.248,"Canvas"),(.58,1.16,.315,"Cladding")):
        ring(m,(a,0,.63),(b,0,.63),r,r-.030,mat,24)
    for x in (-1.15,-.18,.21,.56,1.12):
        ring(m,(x,0,.63),(x+.044,0,.63),.351,.282,"Stainless",28)
        for j in range(8):
            t=j*math.tau/8.;y=.312*math.cos(t);z=.63+.312*math.sin(t)
            m.tube((x-.012,y,z),(x+.069,y,z),.026,"Brass",6)
    for j in range(7):
        x=-.12+j*.045
        ring(m,(x,0,.63),(x+.017,0,.63),.297-.005*j,.263-.005*j,"Stainless",20)
    m.solid((0,0,.37),2.37,.60,.56)

def cores(m):
    m.slab((0,0,-.08),1.62,.81,.29,"Frost",.084)
    for i,x in enumerate((-.49,0.,.49)):
        m.lathe((x,0,.056),[(0,.213),(.104,.182),(.159,.204)],"Frost",28)
        ring(m,(x,0,.168),(x,0,.203),.211,.176,"Carbon",28)
        for s in (-1.,1.):m.slab((x+s*.207,0,.127),.047,.194,.165,"Stainless",.011)
        m.lathe((x,0,.21),[(0,.174),(.028,.174)],"Carbon",28)
        ring(m,(x,0,.237),(x,0,.284),.207,.169,"Stainless",28)
        if i==1:continue
        h=.43 if i==0 else .23
        m.lathe((x,0,.242),[(0,.144),(h-.05,.146),(h,.139)],"CloudyIce",22)
        m.lathe((x,0,.24+h),[(0,.154),(.045,.154)],"Brass",20)
    m.pipe([(-.76,.26,.21),(-.76,.30,.61),(-.61,.31,.68),(.63,.31,.68),(.76,.30,.61),(.76,.26,.21)],.031,"Stainless")
    m.solid((0,0,-.08),1.62,.81,.32)

def vessel(m,x,y,r,h,cracked,mat):
    n=38
    levels=[(0.,r*.63),(.08*h,r*.68),(.52*h,r*.87),(h,r),(h-.015,r-.045),(.12*h,r*.58)]
    rows=[]
    for k,(z,rad) in enumerate(levels):
        row=[]
        for j in range(n):
            a=j*math.tau/n
            notch=0.
            if cracked and k in (3,4):
                notch=max(0.,.48-abs(j-10)*.14)+max(0.,.18-abs(j-25)*.11)
            lip=.046*max(0,1-abs(j-2)/3.) if not cracked and k in (3,4) else 0.
            row.append((x+(rad+lip)*math.cos(a),y+(rad+lip)*math.sin(a),z-notch))
        rows.append(row)
    m.skin(rows,mat)

def crucibles(m):
    for j in range(7):
        for k in range(2):
            m.slab((-.90+.30*j+.025*(k%2),-.22+k*.44,-.045),.29,.43,.22,"Limestone",.026)
    for x,r,broken,mat in ((-.51,.39,True,"Basalt"),(.53,.368,False,"Brass")):
        ring(m,(x,0,.169),(x,0,.207),r*.89,r*.63,"Basalt",24)
        if not broken:ring(m,(x,0,.745),(x,0,.779),r*1.02,r*.964,"Limestone",24)
        temp=Mesh();vessel(temp,x,0,r,.63,broken,mat)
        start=len(m.vertices);m.vertices.extend([(a,b,c+.178) for a,b,c in temp.vertices])
        m.faces.extend([tuple(start+j for j in f) for f in temp.faces]);m.names.extend(temp.names)
        m.solid((x,0,.16),r*1.5,r*1.5,.58)
    m.solid((0,0,-.045),2.13,.89,.22)

def canopycart(m):
    for s in (-1.,1.):
        m.slab((0,s*.514,.516),2.16,.057,.082,"Stainless",.015)
        for x in (-.625,.625):
            m.slab((x,s*.54,.501),.105,.079,.119,"Brass",.012)
    for i in range(17):
        x=-.73+.087*i
        m.beam((x,-.46,.486),(x,.46,.486),.043,.022,"Carbon")
    for x in (-.86,.86):
        for y in (-.53,.53):
            m.tube((x,y-.047,.223),(x,y+.047,.223),.212,"Carbon",26)
            m.tube((x,y-.057,.223),(x,y+.057,.223),.131,"Brass",18)
    m.slab((0,0,.366),2.24,1.15,.128,"Oxide",.095)
    for x,y,z in ((-.99,-.48,1.43),(-.99,.48,1.06),(.98,-.48,1.15),(.98,.48,1.51)):
        m.tube((x,y,.49),(x,y,z),.039,"Brass",14)
        m.lathe((x,y,z),[(0,.055),(.039,.051),(.055,.028)],"Brass",14)
        m.slab((x,y,.49),.19,.17,.025,"Stainless",.026)
    m.pipe([(-1.04,-.34,.46),(-1.38,-.26,.31),(-1.47,0,.31),(-1.38,.26,.31),(-1.04,.34,.46)],.032,"Stainless")
    m.solid((0,0,.32),2.24,1.08,.22)

def spill(m):
    for j in range(11):
        x=-1.02+j*.20;y=.35*math.sin(j*.63);r=.29-.012*j
        m.lathe((x,y,-.064),[(0,r*.74),(.061,r*1.23),(.079,r*1.04)],"OldFlow",11,.77)
        m.lathe((x,y,-.009),[(0,r*.71),(.028,r*1.11),(.047,r*1.14),(.073,r*.76),(.087+.021*math.sin(j*1.7),r*.31)],"NewFlow",11,.75)
        if j in (3,4,5,7):
            for k in (1,2,3):
                m.lathe((x+k*.071,y-k*.13,-.042),[(0,r*.53),(.061,r*.67),(.105,r*.32)],"OldFlow",8,.61)
    m.slab((-1.19,.23,-.04),.48,.44,.19,"Precast",.047)
    m.beam((-1.19,.23,.13),(-1.08,.31,.61),.066,.062,"Oxide")
    m.beam((-1.07,.32,.60),(-.72,.54,.65),.063,.060,"Oxide")
    m.solid((-1.19,.23,-.04),.46,.43,.19)

def board(m):
    for s in (-1.,1.):
        for z in (2.39,3.7):
            m.slab((.166,s*4.7,z),.09,.227,.17,"Stainless",.023)
            for y in (-.062,.062):m.tube((.207,s*4.7+y,z),(.237,s*4.7+y,z),.026,"Carbon",6)
    for y in (-4.27,4.27):
        m.slab((.02,y,-.16),.86,1.03,.38,"Precast",.085)
        m.slab((.01,y,.22),.62,.70,.052,"Stainless",.036)
        m.slab((.025,y,.272),.19,.23,3.54,"Patina",.026)
        for yy in (-.24,.24):
            for xx in (-.21,.21):m.lathe((xx,y+yy,.267),[(0,.044),(.036,.039)],"Stainless",6)
        for side in (-1,1):m.beam((.026,y,.72),(.16,y+side*.29,.28),.055,.064,"Stainless")
        m.solid((.025,y,.03),.235,.27,3.78)
    m.slab((-.046,0.,2.32),.277,9.82,1.49,"Patina",.033)
    for j in range(4):
        y=-3.675+2.45*j
        m.slab((-.191,y,2.39),.029,2.425,1.34,"Carbon",.020)
        m.slab((.101,y,2.36),.029,2.431,1.41,"Cladding",.021)
    for y in (-4.71,-2.45,0.,2.45,4.71):
        m.beam((.156,y,2.37),(.156,y,3.75),.077,.086,"Stainless")
    for h in (2.40,3.07,3.70):m.beam((.153,-4.74,h),(.153,4.74,h),.065,.062,"Stainless")
    for y,zz in ((-4.48,2.43),(4.48,2.43)):
        m.beam((.190,y,zz),(.190,0,3.69),.075,.058,"Cladding")
    m.slab((.205,-2.54,2.55),.18,.51,.46,"Frost",.035)
    m.pipe([(.27,-2.54,2.56),(.27,-2.54,2.27),(.21,-2.72,2.17),(.15,-4.26,2.17),(.13,-4.26,.29)],.028,"Carbon")
    m.solid((-.035,0.,2.32),.33,9.79,1.50)

def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system="METRIC"
    setup_materials()
    for name,colour,rough,metal in (
        ("Patina",(.035,.116,.111),.57,.42),("Canvas",(.49,.28,.057),.89,0.),
        ("CloudyIce",(.43,.63,.73),.38,0.),("Ore",(.19,.083,.044),.83,.12),
        ("Basalt",(.076,.063,.052),.82,.03),("NewFlow",(.059,.047,.042),.55,.04),
        ("OldFlow",(.096,.081,.068),.84,.07)):
        mat=bpy.data.materials.new(name);mat.diffuse_color=(*colour,1);mat.use_nodes=True
        bs=mat.node_tree.nodes.get("Principled BSDF")
        bs.inputs["Base Color"].default_value=(*colour,1);bs.inputs["Roughness"].default_value=rough;bs.inputs["Metallic"].default_value=metal
    OUT.mkdir(exist_ok=True);stats={}
    for name,build,bevel in (("PumpChangeout",changeout,.004),("MusterLamps",muster,.004),("OreSkip",ore_skip,.006),
        ("SplintedSledge",sledge,.006),("JacketSplice",jacket,.004),("CoreCradle",cores,.004),
        ("CrucibleCradle",crucibles,.004),("ScreenCart",canopycart,.005),("CooledSpill",spill,.003),("DistrictBoard",board,.006)):
        mesh=Mesh();build(mesh);stats[name]=mesh.asset(name,bevel,OUT)
    for img in bpy.data.images:
        if img.filepath:img.filepath="//../"+Path(img.filepath).resolve().relative_to(ROOT).as_posix()
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT/"FieldShift.blend"),compress=True)
    (OUT/"geometry.json").write_text(json.dumps(stats,indent=2)+"\n")
    print("FIELD_SHIFT_BUILT",len(stats),flush=True)

if __name__=="__main__":main()
