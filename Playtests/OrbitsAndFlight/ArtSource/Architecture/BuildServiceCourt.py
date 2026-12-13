"""Build the Meridian service court from its original production sheet, in metres about each floor contact."""
import json
import math
from pathlib import Path
import sys

import bpy

ROOT=Path(__file__).resolve().parent
sys.dont_write_bytecode=True
sys.path.insert(0,str(ROOT))
from BuildArchitecture import Mesh,setup_materials
OUT=ROOT/"ServiceCourt"

def shelter(m):
    m.slab((0,0,-.13),7.65,3.20,.30,"Precast",.14)
    m.solid((0,0,-.13),7.65,3.18,.30)
    for dy,h,w in ((-1.71,.105,.30),(-1.96,.05,.23)):
        m.slab((0,dy,0),4.65,w,h,"Limestone",.06)
        m.solid((0,dy,0),4.65,w,h)
    for x in (-3.25,0.,3.25):
        m.slab((x,.96,.17),.52,.53,.28,"Precast",.065)
        m.slab((x,.96,.45),.36,.37,.036,"Stainless",.025)
        m.slab((x,.96,.485),.19,.25,2.28,"Patina",.038)
        m.solid((x,.96,.17),.22,.27,2.65)
        for side in (-1,1):
            m.beam((x,.94,2.35),(x,side*1.42,2.98+side*.11),.085,.12,"Patina")
        for z in (.73,2.43):
            for s in (-1,1):
                m.slab((x+s*.145,.985,z),.148,.13,.078,"Stainless",.011)
                m.tube((x+s*.161,.918,z+.038),(x+s*.161,.901,z+.038),.016,"Patina",8)
        for xb in (-.145,.145):
            for yb in (-.15,.15):m.lathe((x+xb,.96+yb,.484),[(0,.026),(.014,.024)],"Stainless",6)
    m.tube((-3.72,1.49,3.033),(3.72,1.49,3.033),.063,"Stainless",16)
    for x in (-3.25,3.25):
        m.pipe([(x,1.49,3.03),(x,1.49,2.84),(x,1.19,2.61),(x,1.19,.25)],.041,"Patina")
    for x in (-2.44,-.82,.82,2.44):
        m.slab((x,1.055,.63),1.56,.072,1.94,"Glazed",.018)
        m.slab((x,1.052,1.59),1.61,.11,.041,"Patina")
        for side in (-1,1):m.slab((x+.79*side,1.055,.63),.034,.10,1.96,"Stainless")
    m.solid((0,1.06,.22),6.63,.09,2.42)
    for i in range(6):
        x=-3.72+i*1.24
        yz=[(-1.58,2.74),(-1.53,2.88),(-1.24,3.03),(.88,3.23),(1.52,3.13),(1.53,3.025),(.88,3.14),(-1.24,2.94),(-1.5,2.8)]
        m.profile(yz,x,x+1.222,"Porcelain")
        m.profile([(y,z+.014) for y,z in yz],x+.010,x+.037,"Stainless")
        for y in (-1.34,.2,1.23):m.lathe((x+.055,y,3.02+.071*y),[(0,.026),(.011,.024)],"Brass",8)
    m.solid((0,0,2.98),7.48,2.95,.13)
    for x in (-2.52,-.93):
        m.slab((x,.58,.17),.13,.39,.49,"Patina",.018)
        m.beam((x,.73,.67),(x,.88,1.25),.07,.09,"Patina")
    for j in range(6):
        m.slab((-1.72,.30+j*.056,.66),2.77,.047,.054,"Stainless",.015)
    for j in range(5):
        m.slab((-1.72,.90,.82+j*.088),2.77,.06,.059,"Stainless",.017)
    m.solid((-1.72,.48,.17),2.72,.40,.55)
    for i in range(3):
        x=.55+i*.88
        m.slab((x,.66,.19),.842,.55,.90,"Oxide",.035)
        m.slab((x,.368,.24),.775,.039,.77,"Oxide",.022)
        m.slab((x+.26,.333,.80),.031,.048,.145,"Stainless",.009)
        m.slab((x,.665,1.085),.85,.58,.040,"Carbon")
    for x in (-2.,1.4):
        m.tube((x,-.49,2.91),(x,-.49,2.67),.019,"Patina")
        m.lathe((x,-.49,2.52),[(0,.14),(.035,.145),(.105,.103),(.14,.076)],"Brass",20)
        m.lathe((x,-.49,2.51),[(0,.108),(.028,.105)],"WarmLamp",18)
    m.solid((1.40,.66,.18),2.7,.61,.96)
    for x in [i*.10 for i in range(-20,21)]:m.slab((x,-1.43,.171),.053,.16,.009,"Carbon")

def cart(m):
    for y in (-.31,.31):
        pts=[(-1.48,y,.19),(-1.52,y,.30),(-1.05,y,.81),(-.63,y,.90),(.67,y,.82),(.80,y,.55)]
        for a,b in zip(pts,pts[1:]):m.tube(a,b,.029,"Stainless",12)
        m.tube((-1.48,y,.19),(-1.15,y,.52),.035,"Carbon",12)
    m.tube((-1.48,-.31,.19),(-1.48,.31,.19),.036,"Carbon")
    for y in (-.31,.31):
        m.tube((-1.46,y,.197),(-1.30,y,.36),.038,"Carbon",16)
        m.tube((.71,y,.716),(.805,y,.55),.039,"Stainless",12)
    m.tube((0.,-.525,.39),(0.,.525,.39),.040,"Stainless")
    for x in (-.49,.01,.55):m.beam((x,-.39,.58),(x,.39,.58),.07,.06,"Patina")
    m.slab((.04,0.,.585),1.29,.79,.077,"Patina",.048)
    for x,y,w,d,h in ((-.32,-.02,.51,.57,.45),(.26,-.13,.60,.38,.35),(.22,.22,.62,.25,.51)):
        m.slab((x,y,.66),w,d,h,"Cladding",.044)
        m.slab((x,y,.66+h-.036),w+.018,d+.018,.043,"Stainless",.043)
        for side in (-1,1):
            m.slab((x+side*w*.30,y,.664),.036,d+.017,h+.012,"Brass",.012)
            m.slab((x+side*w*.30,y-d*.51,.70+h*.46),.069,.026,.080,"Stainless",.013)
    for j in range(4):
        m.slab((-.13+j*.009,.01,1.11+j*.025),.60,.41,.031,"Canvas",.055)
    for x in (-.31,-.02):m.slab((x,.008,1.103),.047,.43,.116,"Carbon",.021)
    m.solid((.05,0.,.55),1.34,.79,.62)

def wheel(m):
    # Axis is local Y; the runtime spins each wheel around its own axle.
    for y,rad in ((-.025,.354),(.025,.354)):
        for i in range(36):
            a=math.tau*i/36.;b=math.tau*(i+1)/36.
            m.tube((rad*math.cos(a),y,rad*math.sin(a)),(rad*math.cos(b),y,rad*math.sin(b)),.025,"Carbon",8)
    for i in range(14):
        a=i*math.tau/14.;m.tube((0.,0.,0.),(.324*math.cos(a),.013*(-1)**i,.324*math.sin(a)),.010,"Stainless",8)
    m.tube((0,-.066,0),(0,.066,0),.066,"Brass",18)
    for side in (-1,1):
        m.tube((0,.046*side,0),(0,.061*side,0),.083,"Stainless",20)
        m.tube((0,.062*side,0),(0,.070*side,0),.039,"Carbon",8)
    for i in range(24):
        a=i*math.tau/24.;b=(i+1)*math.tau/24.
        m.tube((.325*math.cos(a),0,.325*math.sin(a)),(.325*math.cos(b),0,.325*math.sin(b)),.024,"Stainless",8)

def repair(m):
    for side in (-1,1):
        m.slab((0.,side*.49,0.),2.08,.22,.30,"Precast",.055)
        m.solid((0.,side*.49,0.),2.08,.22,.30)
    for x in (-.96,.96):m.slab((x,0.,0.),.16,1.05,.29,"Precast",.025)
    m.slab((0,0,0),1.94,.86,.035,"Carbon",.03)
    for s in (-1,1):
        m.slab((0,s*.377,.031),1.81,.025,.231,"Carbon",.006)
        m.slab((0,s*.38,.251),1.81,.065,.033,"Stainless",.008)
    for y in (-.18,.18):
        m.tube((-.98,y,.17),(.98,y,.17),.089,"Porcelain",16)
        for x in (-.69,.19,.77):m.tube((x,y,.17),(x+.050,y,.17),.105,"Stainless",16)
    for i in range(2):
        x=-.58+i*.32
        m.slab((x,0,.296),.292,1.09,.046,"Deck",.022)
    for side in (-1,1):
        m.beam((.07+side*.29,.52,.03),(.07+side*.29,.86,.68),.055,.048,"Oxide")
    m.beam((.07,.52,.045),(.07,.86,.67),.61,.05,"Grate")
    m.solid((0.,0.,.02),2.0,1.04,.22)

def remembrance(m):
    m.slab((0.,0.,-.065),1.89,.65,.40,"Carbon",.09)
    m.slab((0.,0.,.332),1.80,.59,.022,"Limestone",.048)
    m.solid((0,0,-.065),1.88,.65,.43)
    for x in (-.58,-.02,.49):
        m.lathe((x,.01,.35),[(0,.14),(.018,.132),(.028,.121)],"Brass",24)
        m.lathe((x,.01,.526),[(0,.089),(.011,.089)],"Patina",24)
        m.slab((x,.01,.355),.234,.234,.053,"Patina",.037)
        m.lathe((x,.01,.40),[(0,.096),(.094,.084),(.135,.104)],"Brass",18)
        m.lathe((x,.01,.528),[(0,.081),(.154,.084),(.188,.065)],"Glazed",22)
        m.lathe((x,.01,.55),[(0,.027),(.115,.029)],"WarmLamp",12)
        m.lathe((x,.01,.692),[(0,.101),(.032,.103),(.079,.074),(.097,.023)],"Patina",22)
        for j in range(4):
            a=j*math.pi/2.;y=.01+.092*math.sin(a);xx=x+.092*math.cos(a)
            m.tube((xx,y,.522),(xx,y,.713),.008,"Brass",8)
    m.slab((.735,-.17,.356),.117,.105,.042,"Canvas",.025)
    for i in range(4):
        x=.686+.028*i
        m.beam((x,-.205,.374),(x-.004,-.296-.018*math.sin(i*.9),.353),.026,.024,"Canvas")
    m.beam((.775,-.17,.37),(.82,-.228,.36),.028,.024,"Canvas")

def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system="METRIC"
    setup_materials()
    for name,c,rough,metal in (("Patina",(.038,.119,.113),.58,.44),("Porcelain",(.67,.63,.52),.44,.12),("Canvas",(.41,.22,.07),.91,0.)):
        mat=bpy.data.materials.new(name);mat.diffuse_color=(*c,1);mat.use_nodes=True
        bs=mat.node_tree.nodes.get("Principled BSDF")
        bs.inputs["Base Color"].default_value=(*c,1);bs.inputs["Roughness"].default_value=rough;bs.inputs["Metallic"].default_value=metal
    OUT.mkdir(exist_ok=True)
    stats={}
    for name,build,bevel in (("WaitingShelter",shelter,.010),("CourierBarrow",cart,.009),("BarrowWheel",wheel,.003),
            ("ServiceCut",repair,.006),("ThreeLamps",remembrance,.007)):
        m=Mesh();build(m);stats[name]=m.asset(name,bevel,OUT)
    for img in bpy.data.images:
        if img.filepath:
            img.filepath="//../"+Path(img.filepath).resolve().relative_to(ROOT).as_posix()
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT/"ServiceCourt.blend"),compress=True)
    (OUT/"geometry.json").write_text(json.dumps(stats,indent=2))
    print("SERVICE_COURT_BUILT",stats,flush=True)

if __name__=="__main__":main()
