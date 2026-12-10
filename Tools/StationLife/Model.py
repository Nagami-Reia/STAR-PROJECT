"""Blender --background --python Model.py. Coordinates are deck metres, +X faces the aisle."""
from pathlib import Path
import math
import sys
import bpy
from mathutils import Vector

tools = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(tools))
from ModelFreightArchitecture import Kit

out = tools.parent / "ArtSource/OrbitalStation/Residence"
out.mkdir(parents=True, exist_ok=True)
finishes = ("enamel","teal","steel","graphite","fabric","cream","amber","rubber",
            "wet","counter","acoustic","lamp","handle","tile","glass","paper")

class Furniture(Kit):
    def __init__(self):
        super().__init__()
        self.colliders=[]

    @staticmethod
    def tile(uv, finish):
        n=finishes.index(finish)
        us,vs=zip(*uv)
        return [((n%4+.04+.92*(u-min(us))/max(.00001,max(us)-min(us)))/4,
                 (3-n//4+.04+.92*(v-min(vs))/max(.00001,max(vs)-min(vs)))/4) for u,v in uv]

    def block(self,p,size,mat,solid=False):
        self.box(p,size,mat,min(.045,min(size)*.17))
        if solid: self.colliders.append((p,size))

    def quilt(self,center,length,width,height,mat):
        cx,cy,cz=center
        nx,ny=18,12
        start=len(self.vertices)
        for j in range(ny+1):
            for i in range(nx+1):
                u,v=i/nx,j/ny
                crown=math.sin(math.pi*u)*math.sin(math.pi*v)
                ripple=.014*math.cos(26*u+7*v)*math.sin(math.pi*v)
                depression=.038*math.exp(-((u-.60)**2/.027+(v-.52)**2/.052))
                self.vertices.append((cx+(u-.5)*length,cy+(v-.5)*width,cz+height*crown+ripple-depression))
        for j in range(ny):
            for i in range(nx):
                k=start+j*(nx+1)+i
                self.face([k,k+1,k+nx+2,k+nx+1],mat,True)
        # Stitch the draped surface to the padded base, including the rippled
        # edges at the head and foot. Keep the underside inside the padding.
        stride=nx+1
        hem=([start+i for i in range(nx)] +
             [start+j*stride+nx for j in range(ny)] +
             [start+ny*stride+i for i in range(nx,0,-1)] +
             [start+j*stride for j in range(ny,0,-1)])
        lower=len(self.vertices)
        for k in hem:
            x,y,_=self.vertices[k]
            self.vertices.append((x,y,cz-.042))
        for i,k in enumerate(hem):
            next_i=(i+1)%len(hem)
            self.face([k,lower+i,lower+next_i,hem[next_i]],mat,True)

    def publish(self,name):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        mesh=bpy.data.meshes.new(name)
        mesh.from_pydata([(x,-y,z) for x,y,z in self.vertices],[],[list(reversed(ids)) for ids,_ in self.faces])
        mesh.update()
        uv=mesh.uv_layers.new(name="ResidenceFinish")
        for p,(_,smooth),tex in zip(mesh.polygons,self.faces,self.uvs):
            p.use_smooth=smooth
            for loop,xy in zip(p.loop_indices,reversed(tex)): uv.data[loop].uv=xy
        model=bpy.data.objects.new(name,mesh);bpy.context.collection.objects.link(model)
        mesh.materials.append(bpy.data.materials.new("ResidenceFinish"))
        for i,((x,y,z),(w,d,h)) in enumerate(self.colliders):
            bpy.ops.mesh.primitive_cube_add(size=1,location=(x,-y,z))
            hull=bpy.context.object;hull.name=f"UCX_{name}_{i:02}"
            hull.dimensions=(w,d,h)
            bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
        bpy.ops.export_scene.fbx(filepath=str(out/(name+".fbx")),bake_anim=False,axis_forward="-Y",axis_up="Z",mesh_smooth_type="FACE")

def model(name):
    m=Furniture(); b=m.block
    def bench(y=0):
        for v in (-.67,.67): b((0,y+v,.23),(.52,.12,.45),"steel",True)
        b((0,y,.51),(.64,1.6,.13),"amber",True)
    def grille(x,y,z,w):
        for i in range(5): b((x,y,z+i*.055),(.015,w,.022),"graphite")
    def faucet(x,y,z):
        m.beam((x,y,z),(x,y,z+.34),.055,.055,"handle")
        m.beam((x,y,z+.34),(x+.23,y,z+.31),.052,.052,"steel")
    def panel(x,y,z,w,h):
        b((x,y,z),(.045,w,h),"teal")
        b((x+.03,y,z+.07),(.023,w*.63,.075),"glass")
        b((x+.047,y+w*.31,z-.08),(.014,.055,.055),"lamp")
    if name in ("Locker","Linen","ColdStore","Supplies","Parcel"):
        rows=3 if name=="Parcel" else 2
        b((-.26,0,1.14),(.66,1.96,2.24),"teal",True)
        for col in (-.48,.48):
            for row in range(rows):
                z=.14+(row+.5)*2.04/rows
                b((.085,col,z),(.09,.92,1.98/rows),"steel" if name=="ColdStore" else "enamel")
                b((.14,col+.31,z),(.022,.13,.29),"steel")
                b((.17,col+.31,z),(.065,.055,.19),"handle")
                b((.14,col-.19,z+.19),(.018,.32,.095),"paper")
                grille(.143,col-.05,z-.25,.38)
        b((.17,-.69,2.06),(.035,.12,.07),"lamp")
    elif name in ("Sink","HotCounter","Return","TrayStack","Water","Cleaner"):
        b((0,0,.47),(.84,1.75,.89),"teal",True)
        b((.02,0,.945),(1.03,1.89,.105),"counter",True)
        b((-.43,0,1.18),(.09,1.88,.48),"tile")
        grille(.425,-.34,.23,.58);panel(.44,.52,.65,.46,.34)
        if name in ("Sink","Cleaner"):
            m.cylinder(.035,-.12,[(.996,.33),(1.015,.35),(1.043,.32),(1.044,.26),(1.008,.12)],"steel",32)
            faucet(-.32,-.13,1.02)
            m.cylinder(.24,.62,[(1.,.066),(1.23,.07),(1.26,.041)],"teal")
            for k in range(3): b((.34,.36+k*.074,1.003),(.16,.014,.005),"glass")
        elif name=="TrayStack":
            for i in range(9): b((.13,0,1.02+i*.032),(.49,.69,.038),"cream")
            b((-.24,-.68,1.2),(.18,.16,.39),"steel")
        elif name=="HotCounter":
            for y in (-.44,.36):
                b((.08,y,1.017),(.66,.67,.06),"steel")
                b((.08,y,1.052),(.50,.54,.025),"amber")
                for v in (-.15,0,.15): m.cylinder(.08,y+v,[(1.065,.07),(1.085,.08),(1.10,.052)],"cream",12)
            for y in (-.84,.84): m.beam((-.32,y,1.),(-.32,y,1.64),.04,.04,"steel")
            b((-.08,0,1.67),(.62,1.83,.08),"steel");b((-.03,0,1.62),(.17,1.56,.018),"lamp")
        elif name=="Water":
            b((-.16,0,1.43),(.39,.78,.88),"enamel");panel(.05,0,1.62,.47,.24)
            faucet(.02,0,1.17);m.cylinder(.26,0,[(1.01,.07),(1.15,.078)],"cream")
        else:
            b((-.18,0,1.36),(.46,1.62,.66),"steel");b((.07,0,1.35),(.035,1.30,.34),"graphite")
            for y in (-.55,0,.55): b((.18,y,1.03),(.49,.12,.09),"rubber")
    elif name=="WetBay":
        b((0,0,.035),(2.4,2.18,.07),"wet",True)
        b((-1.16,0,1.25),(.09,2.2,2.5),"tile",True)
        for y in (-1.06,1.06): b((0,y,1.25),(2.4,.09,2.50),"enamel",True)
        for y in (-1.04,1.04): b((.94,y,1.24),(.15,.12,2.49),"steel")
        b((1.14,0,2.43),(.12,2.20,.17),"teal")
        for k in range(10): b((-.68,-.67+k*.14,.075),(.12,.088,.012),"graphite")
        b((-1.104,.53,.66),(.023,.60,.43),"steel")
        for v in (-.25,.25): b((-1.08,.53+v,.68),(.02,.035,.035),"graphite")
    elif name=="Shower":
        m.beam((0,0,.90),(0,0,2.13),.05,.05,"steel")
        m.beam((0,0,2.13),(.34,0,2.17),.07,.07,"handle")
        m.cylinder(.33,0,[(2.10,.12),(2.13,.13),(2.16,.074)],"steel")
        panel(.065,0,1.13,.41,.31)
    elif name=="Toilet":
        b((-.26,0,.65),(.26,.66,.97),"enamel",True)
        m.cylinder(.04,0,[(.05,.21),(.28,.21),(.43,.31),(.50,.32),(.51,.21),(.455,.16)],"cream",32)
        b((.05,0,.24),(.50,.52,.47),"enamel",True);panel(-.10,.01,.94,.34,.21)
    elif name=="Door":
        b((0,0,1.14),(.085,1.99,2.25),"teal",True)
        b((.05,.0,1.19),(.014,1.73,1.91),"enamel");b((.075,-.70,1.08),(.058,.09,.34),"handle")
        b((.065,.56,1.61),(.021,.24,.12),"amber")
    elif name=="Bench": bench()
    elif name=="Laundry":
        b((0,0,.64),(.86,1.24,1.28),"enamel",True);b((.44,0,.86),(.08,1.,.35),"graphite")
        b((.50,0,.74),(.16,.95,.13),"steel");panel(.43,.24,1.12,.42,.18)
    elif name=="Curtain":
        for j in range(24):
            y=-.84+j*.073
            m.box((.028*math.cos(j*.94),y,1.28),(.045,.085,1.76-.023*math.cos(j*.84)),"fabric",.009)
        b((0,0,2.19),(.08,1.79,.067),"steel")
    elif name=="Desk":
        b((-.16,0,1.07),(.1,1.38,1.58),"acoustic",True)
        for y in (-.53,.53): m.beam((-.13,y,.42),(.38,y,.81),.043,.043,"steel")
        b((-.09,.42,1.16),(.04,.27,.17),"graphite")
        for y in (.36,.47): b((-.06,y,1.16),(.014,.044,.023),"lamp")
    elif name=="Desktop":
        b((0,0,0),(.69,1.32,.055),"counter",True)
        for i in range(2): b((.04,-.34,.051+.038*i),(.26,.37,.032),("teal","paper")[i])
    elif name=="Drawer":
        b((0,0,0),(.09,.85,.30),"teal");b((.075,0,.058),(.095,.34,.038),"handle")
        b((-.19,0,-.10),(.38,.81,.055),"steel")
    elif name in ("BeddingLong","BeddingShort","BeddingClean"):
        cloth="fabric" if name!="BeddingClean" else "cream"
        b((.04,0,-.065),(1.38,1.20,.078),cloth)
        m.quilt((.04,0,0),1.37,1.18,.039,cloth)
        b((.53,0,.008),(.045,1.17,.026),"amber" if name=="BeddingLong" else "teal")
        if name=="BeddingLong": b((.35,.37,.06),(.26,.19,.038),"paper")
        if name=="BeddingClean": b((-.34,.22,.067),(.38,.51,.075),"cream")
    elif name in ("SeatOne","SeatPair"):
        count=1 if name=="SeatOne" else 2
        for i in range(count):
            y=(i-(count-1)*.5)*.91
            b((0,y,.29),(.65,.72,.50),"teal",True)
            b((0,y,.56),(.77,.86,.15),"fabric",True);m.quilt((.0,y,.635),.73,.81,.055,"fabric")
            b((-.37,y,.98),(.17,.86,.87),"acoustic",True)
        for y in (-count*.47,count*.47):
            b((0,y,.65),(.52,.075,.39),"steel");b((.02,y,.865),(.56,.105,.074),"handle")
    elif name in ("Bike","Exam","Stretcher","Cart"):
        if name=="Bike":
            b((0,0,.19),(1.55,.72,.21),"rubber",True)
            for a,c in [((-.53,0,.31),(.12,0,.84)),((.12,0,.84),(.51,0,.31)),((.38,0,.41),(.56,0,1.29))]: m.beam(a,c,.09,.09,"steel")
            b((-.16,0,.89),(.40,.35,.12),"fabric");b((.55,0,1.36),(.15,.59,.09),"handle")
            m.cylinder(.39,0,[(.26,.25),(.42,.28)],"graphite");panel(.5,0,1.19,.31,.18)
        else:
            w,l=(.77,1.82) if name!="Cart" else (.69,1.15)
            for x in (-w*.38,w*.38):
                for y in (-l*.39,l*.39): m.cylinder(x,y,[(.025,.08),(.16,.08)],"rubber",12)
            b((0,0,.31),(w,l,.19),"steel",True);b((0,0,.59),(w*.61,l*.62,.51),"teal",True)
            b((0,0,.89),(w,l,.13),"counter",True)
            if name!="Cart": m.quilt((0,0,.955),w,l,.065,"cream");b((0,l*.34,.99),(w*.86,.34,.12),"fabric")
            m.beam((-.3,-l*.43,.75),(-.3,-l*.43,1.04),.045,.045,"handle")
            m.beam((-.3,-l*.43,1.04),(.3,-l*.43,1.04),.045,.045,"handle")
    elif name in ("Filter","Recycle"):
        b((0,0,.16),(1.09,1.85,.30),"graphite",True)
        for i,y in enumerate((-.54,0,.54)):
            m.cylinder(0,y,[(.24,.18),(.35,.23),(1.35,.23),(1.46,.17)],("teal","steel","amber")[i])
            b((.21,y,.75),(.09,.41,1.16),"steel",True)
            b((.26,y,.94),(.02,.25,.17),"paper")
        if name=="Filter":
            m.beam((0,-.7,1.55),(0,.7,1.55),.10,.10,"steel");panel(.13,.0,1.76,.49,.26)
    elif name=="Screen":
        b((0,0,1.08),(.12,1.41,2.12),"acoustic",True)
        for y in (-.72,.72): b((0,y,1.08),(.16,.055,2.19),"steel")
        b((0,0,.16),(.26,1.5,.16),"teal")
    elif name=="Tray":
        b((0,0,0),(.39,.57,.035),"amber")
        m.cylinder(0,-.08,[(.015,.128),(.041,.15),(.048,.12)],"cream")
        m.cylinder(.04,.14,[(.018,.046),(.12,.049)],"teal")
    elif name=="SignBoard":
        b((0,0,0),(.055,1.,1.),"graphite")
        b((.030,.478,0),(.012,.022,.82),"amber")
    elif name=="Indicator": b((0,0,0),(.026,.86,.050),"lamp")
    elif name=="WaterJets":
        for i in range(9):
            a=i*2.4
            m.beam((.06*math.cos(a),.06*math.sin(a),2.08),(.17*math.cos(a),.17*math.sin(a),.30+i*.03),.008,.008,"glass",.002)
    else: raise KeyError(name)
    m.publish("SM_"+name)

names="Locker Linen ColdStore Supplies Parcel Sink HotCounter Return TrayStack Water Cleaner WetBay Shower Toilet Door Bench Laundry Curtain Desk Desktop Drawer BeddingLong BeddingShort BeddingClean SeatOne SeatPair Bike Exam Stretcher Cart Filter Recycle Screen Tray SignBoard Indicator WaterJets".split()
if __name__ == "__main__":
    for name in (sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else names):
        model(name)
