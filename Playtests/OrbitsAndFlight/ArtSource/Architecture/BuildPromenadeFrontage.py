"""Build the Meridian postal office, pump shop and public arcade from the frontage elevation."""
import json
import math
from pathlib import Path
import sys

import bpy

ROOT = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT))
from BuildArchitecture import Mesh, setup_materials
from BuildFieldShift import ring

OUT = ROOT / "PromenadeFrontage"


def wall(m, x, y, z, width, depth, height, finish, cut=.025):
    m.slab((x, y, z), width, depth, height, finish, cut)
    m.solid((x, y, z), width, depth, height)


def framed_light(m, x, y, z):
    m.tube((x, y, z), (x, y, z-.21), .017, "Carbon", 8)
    m.lathe((x, y, z-.35), [(0., .23), (.038, .25), (.143, .087)], "MarketBlue", 14)
    m.lathe((x, y, z-.35), [(-.013, .185), (.018, .19)], "WarmLamp", 14)


def glazing(m, x, y, z, width, height, cols, rows, glass="Glazed",counter=False):
    sill=height/rows if counter else 0.
    m.slab((x, y, z+sill), width, .052, height-sill, glass, .01)
    for i in range(cols+1):
        m.slab((x-width/2+i*width/cols, y-.037, z), .048, .097, height+.035, "Patina", .006)
    for i in range(rows+1):
        m.slab((x, y-.046, z+i*height/rows), width+.09, .109, .037, "Patina", .006)
    m.slab((x, y-.063, z-.062), width+.15, .197, .074, "Limestone", .012)


def crate(m, x, y, z, w, d, h, colour):
    m.slab((x,y,z),w,d,h,colour,.028)
    for dx in (-.31,.29):
        m.slab((x+dx*w,y,z+.009),.032,d+.010,h+.007,"Carbon")
    m.slab((x+w*.19,y-d*.5-.008,z+h*.56),.16,.012,.084,"Porcelain")
    m.solid((x,y,z),w,d,h)


def pallet(m, x, y, z):
    for dx in (-.39,0.,.39):
        m.slab((x+dx,y,z),.13,.94,.105,"Cladding",.007)
    for dy in (-.39,-.20,0.,.21,.4):
        m.slab((x,y+dy,z+.1),1.18,.168,.035,"Cladding",.007)
    m.solid((x,y,z),1.14,.94,.125)


def dispatch_window(m,left,right,x,z,w,h):
    # Keep the original solid sill for gameplay. Model a deep service aperture
    # under the fixed glazing, with sloping pigeonholes throwing real shadows.
    y=-2.87
    m.solid(((left+right)*.5,y,.09),right-left,.24,3.14)
    for a,b,low,high in ((left,x-w*.5,.09,3.23),(x+w*.5,right,.09,3.23),
                         (x-w*.5,x+w*.5,.09,z),(x-w*.5,x+w*.5,z+h,3.23)):
        m.slab(((a+b)*.5,y,low),b-a,.24,high-low,"Limestone",.012)
    m.slab((x,-2.40,z),w+.04,.065,h,"Carbon")
    m.slab((x,-2.68,z-.03),w,.72,.056,"Cladding")
    for edge in (x-w*.5,x+w*.5):
        m.slab((edge,-2.60,z),.04,.34,h,"MarketBlue")
    for i in range(5):
        a=x-w*.5+i*w/5.
        for j in range(2):
            low=z+.046+j*.30
            m.profile([(-2.98,low),(-2.44,low+.085),(-2.44,low+.105),(-2.98,low+.02)],
                      a+.037,a+w/5.-.037,"MarketBlue")
            if (i+j)%4==1:continue
            for k in range(1+(3*i+j)%4):
                m.slab((a+w*.093+.022*math.sin(i+k),-2.79,low+.079+.038*k),
                       .35+.024*k,.32,.038,"Porcelain" if (k+i)%3 else "MarketCream",.009)
        m.slab((a+.03,-2.70,z),.018,.53,.635,"Patina")
    m.slab((x,-2.72,z+h*.5-.068),w,.58,.037,"WarmLamp")
    glazing(m,x,-3.02,z,w,h,5,2,counter=True)


def post_office(m):
    # The loading door is a three metre deep open recess. Its side walls and rear are modelled.
    wall(m,0.,.12,-.27,14.25,6.44,.36,"Precast",.12)
    wall(m,0.,2.92,.09,14.,.27,5.66,"Limestone")
    for x in (-6.86,6.86):wall(m,x,.04,.09,.27,6.15,5.67,"Limestone")
    dispatch_window(m,-6.755,-1.565,-4.72,.92,3.43,1.62)
    dispatch_window(m,-.855,3.275,1.06,1.01,3.52,1.50)
    wall(m,6.31,-2.87,.09,.85,.24,3.14,"Limestone")
    wall(m,0.,-2.87,3.23,13.85,.27,1.03,"Limestone")
    wall(m,3.41,-1.23,.09,.17,3.35,3.18,"Carbon")
    wall(m,4.88,.42,.09,3.05,.23,3.15,"MarketBlue")
    wall(m,-1.21,-2.42,.09,.73,.13,2.49,"Patina")
    glazing(m,-1.21,-2.50,1.1,.57,1.29,1,2)
    m.tube((-1.00,-2.58,.96),(-1.00,-2.58,1.29),.025,"Brass",10)
    # A weathered enamel inscription is legible from the train platform.
    m.slab((-.20,-3.028,3.34),7.80,.035,.64,"PostFascia")
    for x in (-6.74,-3.30,.09,3.45,6.74):
        m.slab((x,-2.98,.07),.15,.26,5.76,"Patina")
        m.beam((x,-3.12,3.32),(x,-4.83,4.38),.088,.108,"Patina")
        m.beam((x,-3.08,4.70),(x,-4.92,4.41),.083,.11,"Patina")
        m.slope((x,-3.10,4.72),(x,-4.89,4.43),.10,.10)
    for j in range(12):
        x=-6.73+j*1.137
        m.profile([(-4.93,4.39),(-3.02,4.71),(-3.02,4.76),(-4.93,4.44)],x,x+1.128,"AmberWire")
        m.profile([(-4.94,4.38),(-3.02,4.70),(-3.02,4.79),(-4.94,4.47)],x,x+.052,"Patina")
    m.beam((-6.80,-4.94,4.39),(6.86,-4.94,4.39),.14,.095,"Patina")
    glazing(m,0.,-2.91,4.49,13.33,1.00,13,2,"AmberWire")
    m.slab((0.,0.,5.55),13.97,6.08,.16,"Patina",.06)
    for i in range(4):
        x=-6.79+i*3.40
        m.skin([[(x,-2.87,5.71),(x+3.12,-2.87,5.71),(x+3.12,-2.87,6.74)],
                [(x,2.89,5.71),(x+3.12,2.89,5.71),(x+3.12,2.89,6.74)]],"AmberWire")
        m.beam((x-0.03,-2.94,5.76),(x+3.21,-2.94,6.84),.14,.10,"Patina")
        m.slope((x,0.,5.77),(x+3.20,0.,6.82),5.83,.085)
        for y in (-2.78,-.92,.92,2.78):
            m.beam((x,y,5.75),(x+3.20,y,6.82),.105,.085,"MarketBlue")
        m.tube((x+3.11,-2.94,5.71),(x+3.11,-2.94,6.74),.046,"Patina",10)
    for x in (-6.51,6.50):
        m.pipe([(x,-2.98,5.49),(x,-3.22,5.22),(x,-3.2,.27),(x,-3.45,.16)],.075,"Stainless")
        for h in (.66,2.08,3.46,4.98):m.tube((x,-3.2,h),(x,-3.2,h+.057),.094,"Patina",12)
    for x in (-3.02,1.75,5.0):framed_light(m,x,-1.70 if x>4. else -3.70,3.17 if x>4. else 4.36)
    for i,(x,y,h) in enumerate(((4.11,-1.39,.69),(5.13,-.85,.62),(5.63,-1.96,.75))):
        pallet(m,x,y,.09);crate(m,x,y,.225,.89,.74,h,"MarketCream" if i!=1 else "MarketBlue")
        if i==0:crate(m,x-.12,y,.225+h,.63,.54,.46,"Cladding")
    # The dispatch bench takes each postal tray at the same height as the balance pan.
    wall(m,4.55,-3.71,.783,1.49,.65,.057,"Stainless",.028)
    for xx in (3.91,5.19):
        for yy in (-3.95,-3.48):wall(m,xx,yy,.09,.055,.056,.704,"MarketBlue",.006)
    m.slab((4.87,-3.75,.839),.49,.45,.015,"Glazed",.022)
    m.slab((3.91,-3.48,.843),.18,.13,.095,"Brass",.014)
    for j in range(4):m.slab((3.858+.033*j,-3.555,.869),.019,.012,.035,"Porcelain",.002)
    for x in (-5.80,-3.55):wall(m,x,-3.50,.08,.12,.39,.41,"Patina")
    for j in range(4):m.slab((-4.68,-3.64+j*.08,.49),2.82,.065,.055,"Cladding",.011)


def pump_shop(m):
    wall(m,-.07,0.,-.20,11.36,5.84,.29,"Precast",.11)
    wall(m,-1.87,.14,.09,7.56,5.35,4.97,"MarketBlue",.09)
    wall(m,1.25,1.10,4.92,1.62,2.26,2.35,"MarketBlue",.06)
    for i in range(12):
        x=-5.39+i*.62
        m.slab((x,-2.56,.13),.043,.102,4.83,"Patina")
    for x in (-4.06,-1.99):
        glazing(m,x,-2.64,.91,1.75,1.70,3,2)
        glazing(m,x,-2.64,3.23,1.75,1.11,3,2)
    wall(m,.36,-2.62,.09,.98,.105,2.43,"Patina")
    glazing(m,.36,-2.68,1.19,.79,1.11,1,2)
    for i in range(9):
        z=5.24+i*.188
        m.beam((.54,-.063,z),(1.96,-.063,z),.18,.074,"Carbon")
        m.beam((2.10,.10,z),(2.10,2.06,z),.15,.064,"Stainless")
    m.slab((-3.01,-2.66,2.88),.94,.052,.49,"MarketCream",.018)
    for x in (-3.40,-2.62):
        for z in (2.94,3.29):m.tube((x,-2.70,z),(x,-2.72,z),.022,"Stainless",8)
    # External horizontal compressor, bolted end cover and guarded service yard.
    m.tube((2.22,.39,1.45),(4.87,.39,1.45),.73,"Stainless",24)
    for x in (2.30,3.52,4.81):
        ring(m,(x,.39,1.45),(x+.073,.39,1.45),.77,.70,"Patina",30)
    for j in range(14):
        a=math.tau*j/14; y=.39+.62*math.cos(a);z=1.45+.62*math.sin(a)
        m.tube((4.88,y,z),(4.94,y,z),.044,"Brass",6)
    for x in (2.46,4.52):wall(m,x,.39,.09,.28,1.16,.78,"Precast",.045)
    m.pipe([(2.33,.39,1.87),(2.33,.39,2.57),(2.06,.39,2.79),(1.65,.39,2.79)],.12,"Stainless")
    for x in (2.01,3.77,5.54):
        wall(m,x,-2.48,.09,.075,.088,2.39,"Patina")
    for h in (.19,1.20,2.42):m.beam((2.,-2.48,h),(5.54,-2.48,h),.055,.06,"Patina")
    # Diamond mesh rod, individually cut at the upper and lower frame.
    for slope in (-.96,.96):
        for i in range(-11,27):
            x0=2.+i*.24
            left=max(2.,min(x0,x0+2.20/slope));right=min(5.54,max(x0,x0+2.20/slope))
            if right-left>.025:m.beam((left,-2.49,.21+(left-x0)*slope),(right,-2.49,.21+(right-x0)*slope),.012,.012,"Stainless")
    m.solid((3.77,-2.48,.1),3.57,.067,2.39)
    # Louvered service cover raised on stays. Keep the working apron behind the fence.
    m.profile([(-1.19,2.24),(-.19,2.03),(-.19,2.07),(-1.19,2.28)],2.53,4.42,"MarketBlue")
    for x in (2.57,4.38):
        m.tube((x,-.35,1.22),(x,-1.10,2.25),.022,"Stainless",10)
        m.tube((x,-.35,1.22),(x,-.78,1.81),.036,"Carbon",10)
    for i in range(8):
        x=2.74+.205*i
        m.pipe([(x,-.32,1.55),(x,-.56,1.34),(x,-.56,.79),(x,-.26,.56)],.034,"Oxide")
        m.tube((x,-.56,.86),(x,-.56,.94),.052,"Brass",8)
    m.slab((3.8,-1.59,.09),3.37,.37,.012,"Carbon")
    for i in range(32):m.slab((2.2+i*.103,-1.59,.102),.034,.38,.012,"Stainless")
    for x in (-3.82,-2.20):
        for y in (.50,1.77):m.slab((x,y,5.00),.12,.12,.68,"Patina")
    m.lathe((-3.,1.10,5.58),[(0.,.90),(.11,1.03),(1.42,1.03),(1.56,.90)],"Oxide",26,.83)
    for h in (5.81,6.54,6.91):
        m.lathe((-3.,1.10,h),[(0.,1.044),(.043,1.044)],"Stainless",26,.83)
    framed_light(m,1.45,-2.71,3.70)


def arcade(m):
    wall(m,0.,0.,-.18,16.20,5.39,.28,"Precast",.13)
    for x in (-7.55,-2.48,2.46,7.54):
        for y in (-2.13,2.13):
            wall(m,x,y,.10,.82,.78,4.63,"Limestone",.065)
            m.slab((x,y,.10),.99,.95,.45,"Precast",.075)
            m.slab((x,y,4.31),1.03,.97,.28,"MarketCream",.062)
            m.slab((x,y,4.86),1.10,1.02,.18,"Limestone",.076)
            for z in (.91,2.22,3.54):m.slab((x,y,z),.84,.80,.022,"Patina")
    for y in (-2.12,2.12):
        wall(m,0.,y,3.61,15.55,.42,.63,"Precast")
        m.slab((0.,y,4.72),15.69,.48,.15,"Limestone")
        for i in range(41):
            x=-7.30+i*.363
            m.slab((x,y,4.23),.115,.18,.51,"Limestone",.016)
        for k in range(3):
            x=-5.03+5.04*k
            for j in range(5):
                z=3.25+j*.075
                m.profile([(y-.15,z),(y+.02,z+.08),(y+.04,z+.063),(y-.13,z-.017)],x-2.08,x+2.08,"Cladding")
    for i,x in enumerate((-5.04,.0,5.04)):
        # Each cloth spans four independently pegged corners, with real catenary-like sag and a sealed underside.
        front=5.63+.20*math.sin(i*1.31)
        rows=[]
        for j in range(9):
            t=j/8.;xx=x-2.48+t*4.96
            ring_top=[]
            for k in range(7):
                v=k/6.;yy=-2.28+v*4.56
                z=front+.37*v-.35*math.sin(math.pi*t)-.24*math.sin(math.pi*v)+.11*math.sin(i+2*t)*v
                ring_top.append((xx,yy,z))
            rows.append(ring_top+[(a,b,h-.023) for a,b,h in reversed(ring_top)])
        m.skin(rows,"Canvas")
        for sign in (-1,1):
            xx=x+sign*2.46
            m.tube((xx,-2.23,4.74),(xx,-2.28,front+.18),.038,"Patina",12)
            m.tube((xx,2.16,4.75),(xx,2.28,front+.60),.038,"Patina",12)
        if i!=1:
            wall(m,x,.91,.53,2.94,.51,.10,"Cladding",.045)
            for dx in (-.92,.92):wall(m,x+dx,.91,.10,.15,.46,.46,"Patina")
            for dx in (-1.37,1.37):
                m.slab((x+dx,.635,.48),.106,.076,.184,"Carbon",.014)
            for j in range(3 if i==0 else 2):
                cx=x-.92+j*.91
                h=(.48,.65,.36)[(i+j)%3]
                m.slab((cx,.91,.63),.82,.48,.065,"Cladding",.009)
                m.slab((cx,.91,.695),.77,.44,h,"MarketBlue" if j==1 else "Canvas",.036)
                for s in (-.22,.22):
                    m.slab((cx+s,.91,.688),.024,.457,h+.022,"Carbon")
                m.slab((cx-.12,.682,.77),.14,.018,.067,"MarketCream")
        framed_light(m,x,1.68,3.65)


def mail_tray(m):
    wall(m,0.,0.,0.,.32,.43,.035,"MarketCream",.014)
    for y in (-.203,.203):wall(m,0.,y,.032,.32,.022,.128,"MarketBlue",.010)
    for x in (-.148,.148):wall(m,x,0.,.032,.022,.39,.128,"MarketBlue",.008)
    for j in range(4):
        x=-.086+(j%2)*.134;y=-.099+(j//2)*.178
        for i in range(4+j):
            m.slab((x+.004*math.sin(i*4.+j),y,.035+.013*i),.103,.142,.012,
                   "Cladding" if (i+2*j)%5==2 else "Porcelain",.004)
        m.slab((x,y-.014,.034),.118,.024,.014*(4+j),"MarketCream",.002)
        m.slab((x+.027,y+.042,.035+.013*(4+j)),.036,.025,.003,"MarketBlue")
    for x in (-.148,.148):
        m.slab((x,0.,.154),.035,.412,.011,"MarketBlue",.005)
        m.slab((x,0.,.117),.027,.388,.009,"MarketCream")
    for y in (-.207,.207):m.beam((-.105,y,.142),(.105,y,.142),.017,.024,"Brass")


def fascia(slot,co,normal):
    if slot=="PostFascia":return (.5-(co.x+.20)/7.80,(co.z-3.34)/.64)
    return None


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system="METRIC"
    setup_materials()
    for name,colour in {"MarketBlue":(.12,.18,.23),"MarketCream":(.55,.53,.42),"Canvas":(.39,.30,.17),
                        "Porcelain":(.68,.62,.52),"Patina":(.16,.19,.14),"AmberWire":(.45,.30,.16),
                        "PostFascia":(.60,.57,.49)}.items():
        if not bpy.data.materials.get(name):bpy.data.materials.new(name).diffuse_color=(*colour,1.)
    OUT.mkdir(exist_ok=True)
    stats={}
    for name,build in (("PostalSortingOffice",post_office),("PumpServiceYard",pump_shop),("FreightArcade",arcade),("PostalTray",mail_tray)):
        mesh=Mesh();build(mesh);stats[name]=mesh.asset(name,.003,OUT,uv_mapper=fascia)
    for pic in bpy.data.images:
        if pic.filepath:pic.filepath="//../"+Path(pic.filepath).resolve().relative_to(ROOT).as_posix()
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT/"PromenadeFrontage.blend"),compress=True)
    (OUT/"geometry.json").write_text(json.dumps(stats,indent=2)+"\n")
    print("PROMENADE_FRONTAGE_BUILT",stats,flush=True)


if __name__=="__main__":main()
