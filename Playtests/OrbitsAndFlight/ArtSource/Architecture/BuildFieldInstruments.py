"""Build the two field instruments from the field-instruments drawing, in metres."""
import json
import math
from pathlib import Path
import sys
import bpy

ROOT=Path(__file__).resolve().parent
sys.dont_write_bytecode=True
sys.path.insert(0,str(ROOT))
from BuildArchitecture import Mesh,setup_materials
from BuildFieldShift import ring

OUT=ROOT/"FieldInstruments"


def sample_case(m):
    z=.176
    for x in (-.221,.221):
        for y in (-.106,.106):
            m.slab((x,y,0),.081,.066,.014,"Carbon",.008)
            m.slab((x,y,.014),.073,.059,.015,"Stainless",.005)
        m.slab((x,0,.029),.028,.243,.021,"Stainless",.004)
        for side in (-1,1):
            m.beam((x,side*.104,.040),(x,side*.094,.124),.027,.018,"Stainless")
    for y in (-.086,.086):
        m.slab((0,y,.034),.470,.014,.013,"Stainless",.002)
    m.tube((-.265,0,z),(.265,0,z),.118,"Stainless",64)
    for side in (-1,1):
        # A protective hoop has four open handholds around the end closure.
        for a in range(4):
            first=math.pi*.5*a
            ring(m,(side*.307,0,z),(side*.336,0,z),.137,.113,"Indigo",10,first+.020,first+math.pi/2-.020)
            ring(m,(side*.273,0,z),(side*.307,0,z),.133,.116,"Indigo",6,first+.43,first+1.05)
        m.tube((side*.253,0,z),(side*.282,0,z),.118,"Stainless",48,end=.106)
        ring(m,(side*.258,0,z),(side*.267,0,z),.126,.116,"Frost" if side>0 else "Carbon",48)
        for i in range(12):
            a=math.tau*i/12
            y,zz=.116*math.cos(a),z+.116*math.sin(a)
            m.tube((side*.267,y,zz),(side*.272,y,zz),.0038,"Stainless",6)
    for x in (-.151,.151):
        # Four front-facing over-centre catches and two lifting handles.
        for angle in (-.56,.59):
            y=-.118*math.cos(angle);zz=z+.118*math.sin(angle)
            m.slab((x,y-.004,zz-.013),.038,.013,.027,"Brass",.003)
            m.tube((x-.021,y-.008,zz),(x+.021,y-.008,zz),.0062,"Brass",12)
            m.beam((x-.011,y-.011,zz+.013),(x+.009,y-.019,zz-.017),.012,.006,"Brass")
        handles=[(x-.027,0,z+.117),(x-.026,0,z+.142),(x-.019,0,z+.154),
                 (x+.018,0,z+.154),(x+.026,0,z+.143),(x+.027,0,z+.117)]
        m.pipe(handles,.0052,"Stainless")
    m.slab((0,-.117,z-.017),.128,.014,.043,"Stainless",.004)
    m.slab((0,-.125,z-.013),.110,.003,.034,"Glazed",.003)
    for x in (-.058,.058):
        for zz in (z-.010,z+.018):
            m.tube((x,-.124,zz),(x,-.128,zz),.0029,"Brass",6)
    # The 75 mm clear port looks into the sealed transport cavity through the starboard closure.
    m.tube((.282,0,z),(.284,0,z),.044,"Carbon",48)
    ring(m,(.282,0,z),(.293,0,z),.055,.039,"Stainless",48)
    ring(m,(.285,0,z),(.292,0,z),.041,.0373,"Carbon",48)
    m.tube((.286,0,z),(.2886,0,z),.03745,"InspectionWindow",64)
    ring(m,(.289,0,z),(.294,0,z),.0386,.0364,"Brass",40)
    for s in (-1.,1.):
        m.slab((.104*s,-.11,z-.035),.032,.018,.079,"Indigo",.005)
        m.slab((.104*s,-.121,z-.032),.023,.007,.026,"Brass",.003)
        m.tube((s*.038,-.116,z-.018),(s*.038,-.116,z+.02),.007,"Carbon",10)
    for i in range(6):
        a=math.tau*i/6.+.24
        y,zz=.047*math.cos(a),z+.047*math.sin(a)
        m.tube((.292,y,zz),(.295,y,zz),.0033,"Stainless",6)
    m.solid((0,0,.080),.65,.240,.203)


def stand(m):
    m.slab((0,0,.337),.078,.066,.461,"Cladding",.007)
    m.slab((0,0,.787),.087,.078,.050,"Ochre",.010)
    m.tube((0,0,.144),(0,0,.553),.027,"Stainless",32)
    for z in (.299,.424,.627):
        m.slab((0,0,z),.091,.083,.032,"Stainless",.005)
        for x in (-.031,.031):
            m.tube((x,-.042,z+.016),(x,-.046,z+.016),.005,"Carbon",6)
    for a in (math.radians(25),math.radians(142),math.radians(267)):
        u,v=math.cos(a),math.sin(a)
        p=(.219*u,.219*v)
        knee=(.168*u,.168*v,.167)
        for r,h,size in ((.168,.167,.018),(.052,.363,.016)):
            m.tube((r*u-.023*v,r*v+.023*u,h),(r*u+.023*v,r*v-.023*u,h),size,"Stainless",16)
            m.tube((r*u-.024*v,r*v+.024*u,h),(r*u-.027*v,r*v+.027*u,h),size*.61,"Carbon",6)
        ring(m,(*p,.001),(*p,.009),.048,.037,"Carbon",20)
        m.lathe((*p,0.),[(0.,.046),(.010,.048),(.017,.043)],"Ivory",28)
        m.lathe((*p,.017),[(0.,.027),(.013,.019),(.023,.021)],"Stainless",20)
        m.beam((.035*u,.035*v,.386),knee,.025,.018,"Cladding")
        m.beam(knee,(*p,.033),.026,.017,"Cladding")
        m.beam((.045*u,.045*v,.253),(.167*u,.167*v,.168),.012,.011,"Stainless")
        m.tube((.16*u-.008*v,.16*v+.008*u,.167),(.16*u+.010*v,.16*v-.010*u,.167),.014,"Stainless",12)
    m.tube((-.10,0,.510),(.101,0,.510),.010,"Stainless",16)
    for side in (-1,1):
        m.tube((side*.073,0,.510),(side*.132,0,.510),.013,"Carbon",16)
    # Mechanical gauge, bezel, engraved scale and a separate pointer.
    x,y,z=.062,-.066,.607
    m.tube((x,.005,z),(x,y,z),.035,"Stainless",32)
    m.tube((x,y,z),(x,y-.003,z),.029,"Ivory",32)
    ring(m,(x,y-.004,z),(x,y-.008,z),.035,.0295,"Stainless",32)
    for i in range(13):
        a=math.radians(-38+i*21.5)
        d=.023 if i%3 else .019
        m.beam((x+d*math.cos(a),y-.006,z+d*math.sin(a)),(x+.027*math.cos(a),y-.006,z+.027*math.sin(a)),.0013,.001,"Carbon")
    m.beam((x,y-.008,z),(x+.017,y-.008,z+.013),.0025,.0016,"Oxide")
    m.pipe([(.068,-.021,.577),(.097,-.028,.532),(.105,-.024,.458),(.091,-.019,.399),(.065,-.012,.364),(.046,0,.349)],.0055,"Carbon")
    m.solid((0,0,.295),.081,.079,.545)


def probe(m):
    m.tube((0,0,0),(0,0,.032),.0020,"Stainless",18,end=.007)
    m.tube((0,0,.032),(0,0,.322),.007,"Stainless",20)
    for z in (.078,.123,.168):
        m.tube((0,0,z),(0,0,z+.003),.0075,"Oxide",18)
    m.tube((0,0,.271),(0,0,.312),.012,"Brass",16)
    for i in range(24):
        z=.041+i*.0088
        if min(abs(z-h) for h in (.078,.123,.168))<.004:continue
        ring(m,(0,0,z),(0,0,z+.0014),.00737,.0068,"Brass" if i%5 else "Oxide",16,0,1.90 if i%5 else 4.85)
    for z in (.274,.282,.290,.298,.306):
        ring(m,(0,0,z),(0,0,z+.002),.0124,.012,"Stainless",16)


def main():
    OUT.mkdir(exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system="METRIC";setup_materials()
    for name,colour in (("Indigo",(.045,.060,.167)),("Ivory",(.74,.692,.55)),("Ochre",(.74,.375,.062)),("InspectionWindow",(.14,.22,.25))):
        mat=bpy.data.materials.new(name);mat.diffuse_color=(*colour,1)
    stats={}
    for name,build,bevel in (("CoreCarrier",sample_case,.0009),("SoundingStand",stand,.00065),("SoundingRod",probe,0)):
        part=Mesh();build(part)
        def window_uv(slot,co,normal):
            if slot=="InspectionWindow":return (.5+co.y/.075,.5+(co.z-.176)/.075)
            return None
        stats[name]=part.asset(name,bevel,OUT,uv_mapper=window_uv)
    for img in bpy.data.images:
        if img.filepath:img.filepath="//../"+Path(img.filepath).resolve().relative_to(ROOT).as_posix()
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT/"FieldInstruments.blend"),compress=True)
    (OUT/"geometry.json").write_text(json.dumps(stats,indent=2)+"\n")
    print("FIELD_INSTRUMENTS_BUILT",stats,flush=True)

if __name__=="__main__":main()
