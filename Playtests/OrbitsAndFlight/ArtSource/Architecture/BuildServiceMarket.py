"""Model the Meridian repair counter and freight scale at hand scale from the lock-service drawing."""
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

OUT = ROOT/"ServiceMarket"


def folded_roof(m, half, rear, front, low, high):
    pitch = (high-low)/(rear-front)
    def top(y): return low+(y-front)*pitch
    # Each panel has rolled ridges, a folded edge and an underside visible from the counter.
    n = round(2*half/.12)
    for i in range(n):
        a = -half+2*half*i/n
        b = -half+2*half*(i+1)/n
        cross = [(a,0.),(a+.016,.006),(a+.027,.029),(a+.038,.029),(a+.049,.005),(b,0.)]
        rows = []
        for y in (front,rear):
            row = [(x,y,top(y)+z) for x,z in cross]
            rows.append(row+[(x,yy,z-.011) for x,yy,z in reversed(row)])
        m.skin(rows,"Patina")
    for y in (front+.11,rear-.08):
        m.beam((-half+.07,y,top(y)-.045),(half-.07,y,top(y)-.045),.071,.095,"Oxide")
    m.slope((-half+.10,(rear+front)*.5,(low+high)*.5),(half-.10,(rear+front)*.5,(low+high)*.5),rear-front,.075)


def steel_post(m,x,y,z,brace):
    m.slab((x,y,-.09),.35,.34,.165,"Precast",.035)
    m.slab((x,y,.075),.25,.22,.013,"Stainless",.015)
    m.slab((x,y,.088),.078,.080,z-.088,"Oxide",.007)
    m.solid((x,y,0),.083,.083,z)
    for dx in (-.088,.088):
        for dy in (-.072,.072):m.lathe((x+dx,y+dy,.088),[(0.,.017),(.016,.014)],"Stainless",6)
    if brace:
        m.beam((x,y,z-.49),(x+brace*.40,y,z-.087),.042,.051,"Oxide")
        m.beam((x,y,z-.43),(x,y+.39,z+.03),.043,.052,"Stainless")


def panel(m,x1,x2,y,z,w,h,colour):
    m.slab(((x1+x2)*.5,y,z),x2-x1,w,h,colour,.006)
    for x in (x1+.038,x2-.038):
        for zz in (z+.054,z+h-.053):
            m.tube((x,y-.5*w,zz),(x,y-.5*w-.007,zz),.009,"Stainless",8)


def base_counter(m,half,top):
    m.slab((0.,-.32,.047),2*half,.72,.12,"Carbon",.047)
    m.slab((0.,-.32,.16),half*2-.08,.70,top-.197,"MarketBlue",.015)
    m.slab((0.,-.32,top-.040),2*half+.09,.85,.047,"Carbon",.018)
    m.beam((-half-.027,-.733,top+.004),(half+.027,-.733,top+.004),.016,.017,"Stainless")
    m.solid((0.,-.32,.02),2*half,.72,top-.02)
    for x in (-half*.82,half*.82):
        m.slab((x,-.665,.178),.13,.025,.104,"Stainless",.004)


def tube_light(m,x1,x2,y,z):
    m.slab(((x1+x2)*.5,y,z+.040),x2-x1+.11,.136,.059,"Carbon",.018)
    for x in (x1,x2):m.slab((x,y,z-.014),.067,.093,.084,"Stainless",.010)
    m.tube((x1+.023,y,z),(x2-.023,y,z),.018,"WarmLamp",18)


def trim_awning(m,half,y,z):
    n = round(2*half/.20)
    for i in range(n):
        x0=-half+2*half*i/n
        x1=-half+2*half*(i+1)/n
        drop=.133+.031*math.sin(i*.89)
        m.skin([[(x0,y,z),(x1,y,z),(x1,y-.018,z-.017),(x0,y-.018,z-.017)],
                [(x0+.004,y-.141,z-drop),(x1-.004,y-.141,z-drop),(x1-.004,y-.155,z-drop-.017),(x0+.004,y-.155,z-drop-.017)]],
               "Canvas" if i%2 else "MarketCream")


def enamel_sign(m,half,y,z,height,face):
    m.slab((0.,y,z),2*half,.073,height,"Oxide",.027)
    m.slab((0.,y-.039,z+.018),2*half-.032,.010,height-.036,face,.010)
    for x in (-half+.05,half-.05):
        for zz in (z+.05,z+height-.05):
            m.tube((x,y-.043,zz),(x,y-.052,zz),.011,"Stainless",8)


def coupling_tray(m,x,y,z,number):
    m.slab((x,y,z),.53,.30,.019,"Stainless",.028)
    for s in (-1.,1.):
        m.slab((x+s*.251,y,z+.016),.018,.285,.078,"Stainless",.006)
        m.slab((x,y+s*.138,z+.016),.51,.016,.064,"Stainless",.008)
    for k in range(3):
        xx=x-.156+k*.145
        r=.043+.008*((k+number)%3)
        ring(m,(xx,y-.086,z+.023+r),(xx+.009,y+.069,z+.049+r),r,r-.010,"Brass" if k==number%3 else "Stainless",18)


def lock_counter(m):
    for x in (-2.22,2.22):
        for y,z in ((-.85,2.45),(.88,2.94)):steel_post(m,x,y,z,1. if x<0. else -1.)
    folded_roof(m,2.4,1.02,-1.07,2.44,2.96)
    trim_awning(m,2.29,-1.06,2.44)
    # The back is built in narrow seamed sheets. Outside, a pipe and vent feed the pressure tools.
    for i in range(16):
        x=-2.11+i*.278
        m.slab((x,.86,.073),.274,.068,2.775,"Patina",.004)
        m.slab((x-.126,.906,.11),.016,.024,2.70,"Oxide")
    m.solid((0.,.86,.055),4.47,.095,2.80)
    for x in (-2.19,2.19):
        m.profile([(-.83,.10),(.83,.10),(.83,2.84),(-.83,2.411)],x-.024,x+.024,"Patina")
        m.solid((x,.14,.05),.074,1.5,2.47)
    base_counter(m,1.95,.84)
    for j in range(3):
        x0=-1.89+j*.80
        panel(m,x0,x0+.765,-.689,.198,.032,.57,"MarketBlue")
    for j in range(3):
        low=.193+j*.197
        panel(m,.55,1.89,-.69,low,.04,.183,"MarketCream")
        m.beam((.97,-.729,low+.118),(1.30,-.729,low+.118),.017,.018,"Stainless")
    panel(m,-1.89,-1.58,-.713,.24,.016,.27,"Stainless")
    enamel_sign(m,1.89,-.73,1.93,.36,"LockFascia")
    tube_light(m,-1.05,.98,-.47,1.876)
    for z in (.99,1.32,1.65):
        m.slab((-.23,.53,z),3.66,.45,.035,"Stainless",.01)
        for j in range(8):
            x=-1.78+j*.447+.015*math.sin(4*j+z)
            w=.30+.032*math.sin(3*j+z)
            if (j+round(z*10))%3:
                m.slab((x,.54,z+.038),w,.26,.18+.045*math.sin(j+z),"MarketCream" if j%3 else "MarketBlue",.009)
                m.slab((x,.398,z+.092),.081,.016,.038,"Brass",.004)
            else:
                m.lathe((x,.56,z+.038),[(0.,.11),(.016,.12),(.20,.114),(.211,.12)],"Stainless",20)
    m.slab((-.64,-.32,.845),2.27,.625,.008,"Canvas",.022)
    for j in range(3):coupling_tray(m,-1.41+j*.67,-.34,.853,j)
    # Empty receiving bay and a rear rail for small parts.
    m.slab((1.41,-.32,.847),.82,.54,.008,"Patina",.04)
    for x in (1.02,1.80):m.slab((x,-.32,.855),.024,.54,.036,"Stainless",.005)
    m.slab((1.41,-.063,.855),.80,.023,.046,"Stainless",.005)
    for j in range(5):
        x=.49+.084*j
        m.slab((x,-.012,.847),.072,.119,.068,"Carbon",.009)
        m.tube((x,-.011,.9),(x,-.011,.978+.025*(j%3)),.016,"Stainless",10)
    for j in range(5):
        y=.50-j*.044
        ring(m,(1.73,y,1.52),(1.73,y-.029,1.52),.244,.217,"Ochre",40)
    m.pipe([(1.58,.29,1.35),(1.62,.21,1.13),(1.76,.23,.96),(1.84,.31,1.03)],.018,"Ochre")
    m.pipe([(-1.78,.941,.21),(-1.78,.984,1.88),(-1.65,.984,2.12),(.32,.984,2.12)],.048,"Stainless")
    m.slab((1.56,.936,1.86),.70,.102,.47,"Carbon",.035)
    for i in range(6):m.slab((1.56,1.00,1.9+i*.070),.67,.043,.019,"Stainless")


def weigh_counter(m):
    for x in (-1.59,1.59):
        for y,z in ((-.69,2.35),(.57,2.58)):steel_post(m,x,y,z,1. if x<0 else -1.)
    folded_roof(m,1.72,.75,-.87,2.32,2.61)
    for x in (-1.57,1.57):
        m.beam((x,.56,.12),(x,.56,2.56),.065,.12,"Patina")
    for z in (.25,1.82):m.beam((-1.56,.56,z),(1.56,.56,z),.103,.08,"Stainless")
    base_counter(m,1.41,.79)
    panel(m,-1.34,-.48,-.69,.19,.03,.48,"MarketCream")
    # A mechanical parcel scale and balance weights distinguish the weigh desk.
    m.slab((-.50,-.22,.81),.83,.55,.081,"MarketBlue",.047)
    m.tube((-.55,-.18,.88),(-.55,-.18,1.02),.079,"Stainless",20)
    m.slab((-.55,-.19,1.018),.83,.54,.025,"Stainless",.02)
    for x in (-.85,-.18):
        for y in (-.45,-.01):
            m.tube((x,y,.794),(x,y,.813),.048,"Carbon",12)
    for x in (-.79,-.31):
        m.lathe((x,-.22,.891),[(0.,.059),(.028,.05),(.085,.034),(.127,.045)],"Carbon",12)
    for y in (-.437,.057):m.slab((-.55,y,1.043),.82,.025,.014,"Carbon",.006)
    m.slab((-.485,-.203,1.043),.518,.409,.272,"MarketCream",.014)
    for x in (-.672,-.344):m.slab((x,-.203,1.044),.026,.416,.277,"Oxide")
    m.slab((-.531,-.410,1.127),.133,.009,.071,"Patina",.004)
    for k in range(5):
        m.lathe((.05+k*.19,-.30,.80),[(0,.062),(.02,.070),(.088+.009*k,.046),(.10+.009*k,.030)],"Brass",20)
    m.slab((.91,.21,.81),.07,.08,.55,"Patina")
    m.tube((.91,.22,1.48),(.91,.13,1.48),.192,"Carbon",36)
    m.tube((.91,.127,1.48),(.91,.113,1.48),.168,"MarketCream",36)
    for i in range(13):
        a=math.radians(-30+i*20)
        m.beam((.91+.130*math.cos(a),.110,1.48+.13*math.sin(a)),(.91+.154*math.cos(a),.110,1.48+.154*math.sin(a)),.006,.004,"Carbon")
    m.beam((.91,.102,1.48),(.835,.102,1.58),.013,.005,"Oxide")
    enamel_sign(m,1.38,-.56,1.93,.28,"WeighFascia")
    tube_light(m,-.46,.60,.02,1.84)
    for k in range(10):
        x=-1.48+k*.104
        m.slab((x,.48,.30),.085,.042,1.59,"MarketCream",.006)
    m.solid((-1.01,.49,.16),1.03,.06,1.75)


def uv_sign(slot,co,normal):
    data={"LockFascia":(1.89,1.948,.324),"WeighFascia":(1.38,1.948,.244)}
    if slot not in data:return None
    half,bottom,height=data[slot]
    return (.5-co.x/(2.*half-.032),(co.z-bottom)/height)


def main():
    OUT.mkdir(exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system="METRIC"
    setup_materials()
    for key,colour in {"MarketBlue":(.064,.18,.32),"MarketCream":(.66,.59,.44),"Patina":(.23,.29,.20),
                       "Ochre":(.74,.32,.050),"Canvas":(.55,.44,.29),"LockFascia":(.69,.64,.49),"WeighFascia":(.19,.32,.28)}.items():
        if not bpy.data.materials.get(key):bpy.data.materials.new(key).diffuse_color=(*colour,1.)
    results={}
    for name,build in (("LockService",lock_counter),("FreightWeighDesk",weigh_counter)):
        m=Mesh();build(m)
        results[name]=m.asset(name,.0009,OUT,uv_mapper=uv_sign)
    for img in bpy.data.images:
        if img.filepath:img.filepath="//../"+Path(img.filepath).resolve().relative_to(ROOT).as_posix()
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT/"ServiceMarket.blend"),compress=True)
    (OUT/"geometry.json").write_text(json.dumps(results,indent=2)+"\n")
    print("SERVICE_MARKET_BUILT",results,flush=True)


if __name__=="__main__":main()
