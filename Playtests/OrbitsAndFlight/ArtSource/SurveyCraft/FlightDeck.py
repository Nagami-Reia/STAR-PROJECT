"""Assemble the three-bay avionics rack, side consoles and moving pilot controls."""
import math
import json
from pathlib import Path
from mathutils import Vector
from mathutils.geometry import tessellate_polygon
from FlightDeckLayout import SCREENS, GAUGES, KEYS, LEGENDS, at, plane
from PressureShell import sample

REGISTERED="M_Deck_FrontFinish"; PANEL="M_Deck_Graphite"; IVORY="M_Cabin_Enamel"; CASE="M_Cockpit_FrameMatte"
RUBBER="M_Shoe_Rubber"; ALLOY="M_Metal_Bare"; BRONZE="M_Deck_Burnished"; BAKELITE="M_Deck_Key"
LINER="M_Deck_Liner"
LABEL="M_DeckLegend"; DISPLAY="M_DeckDisplay"; COMBINER="M_DeckHud"
AMBER="M_Safety_Yellow"; RED="M_Hull_Accent"; TREAD="M_Walkway_Tread"
Z=Vector((0,0,1)); X=Vector((1,0,0))
def rim(l,t,r,b,rad):
    pts=[]
    for cx,cy,start in ((r-rad,t+rad,-90),(r-rad,b-rad,0),(l+rad,b-rad,90),(l+rad,t+rad,180)):
        for j in range(5):
            a=math.radians(start+j*22.5);pts.append((cx+rad*math.cos(a),cy+rad*math.sin(a)))
    return pts

class Deck:
    def __init__(self,k,parts,pins):
        self.k=k;self.p=parts;self.pins=pins
        glass=json.loads(Path(__file__).with_name("Geometry.json").read_text())["foreGlass"]
        self.roof=sorted(glass[i] for i in (0,1,2,3,4,5))
        self.sill=sorted(glass[i] for i in (0,8,7,6,5))
        for name,color,rough,metal in (
            (REGISTERED,(.054,.052,.045),.57,.22),(PANEL,(.042,.040,.035),.61,.31),(IVORY,(.48,.365,.247),.57,.18),
            (DISPLAY,(.012,.029,.021),.28,.0),(COMBINER,(.14,.42,.26),.13,.0),
            (LABEL,(.06,.06,.047),.66,.14),(BRONZE,(.17,.108,.054),.49,.53),
            (BAKELITE,(.134,.114,.091),.54,.16),(LINER,(.37,.256,.15),.61,.18)):
            k.material(name,color,rough,metal=metal,tile=None)
    def pt(self,u,v,depth=0.):
        return Vector(at(u,v,plane(u,v)+depth))
    def inside_canopy(self,p,allowance=.055):
        eye=Vector((3.98,0.,1.39))
        def fits(q):
            edge,high=sample(self.roof,q.x);wall,low=sample(self.sill,q.x)
            y,edge,wall=abs(q.y),abs(edge),abs(wall)
            if y<=edge:
                height=high+.106*(1.-y/max(.001,edge))
            else:height=high+(low-high)*(y-edge)/max(.01,wall-edge)
            return q.z+allowance<=height
        if fits(p):return p
        lo,hi=0.,1.
        for _ in range(18):
            f=(lo+hi)*.5
            if fits(eye.lerp(p,f)):lo=f
            else:hi=f
        return eye.lerp(p,lo)
    def skin(self,name,profile,material,depth=0.,thick=.030):
        # The chest sweeps back around the knees. Tessellate in the panel plane
        # before forming its depth so the skin cannot cut across recessed instruments.
        coords=[Vector((u,v,0)) for u,v in profile]
        triangles=tessellate_polygon([coords])
        width=max(p.x for p in coords)-min(p.x for p in coords)
        height=max(p.y for p in coords)-min(p.y for p in coords)
        n=max(1,math.ceil(max(width,height)/90.))
        verts=[];faces=[];index={};developed=[]
        def vertex(p,back):
            key=(round(p.x,4),round(p.y,4),back)
            if key not in index:
                index[key]=len(verts);verts.append(self.pt(p.x,p.y,depth)+X*(thick if back else 0.));developed.append((p.x/1672.,1.-p.y/941.))
            return index[key]
        for ia,ib,ic in triangles:
            a,b,c=coords[ia],coords[ib],coords[ic]
            if (b-a).cross(c-a).z<0:b,c=c,b
            for back in (False,True):
                def pt(i,j):return vertex(a+((b-a)*i+(c-a)*j)/n,back)
                for i in range(n):
                    for j in range(n-i):
                        tri=[pt(i,j),pt(i+1,j),pt(i,j+1)]
                        faces.append(tri if back else tri[::-1])
                        if j<n-i-1:
                            tri=[pt(i+1,j),pt(i+1,j+1),pt(i,j+1)]
                            faces.append(tri if back else tri[::-1])
        for a,b in zip(coords,coords[1:]+coords[:1]):
            for i in range(n):
                lo=a.lerp(b,i/n);hi=a.lerp(b,(i+1)/n)
                faces.append((vertex(lo,False),vertex(hi,False),vertex(hi,True),vertex(lo,True)))
        registered=material==PANEL or name=="Rolled anti-glare coaming"
        if registered:
            obj=self.k.mesh(name,verts,faces,[REGISTERED,material],wear=.26,smooth=26)
            for face in obj.data.polygons:face.material_index=0 if face.normal.x<-.55 else 1
            self.k._attributes(obj.data,.26)
            uv=obj.data.uv_layers["UVDetail"].uv
            for face in obj.data.polygons:
                if face.material_index==0:
                    for j in face.loop_indices:uv[j].vector=developed[obj.data.loops[j].vertex_index]
            self.p.append(obj)
        else:self.p.append(self.k.mesh(name,verts,faces,[material],wear=.26,smooth=26))
    def plate(self,name,rect,mat,depth=0.,rad=6.,thick=.013):
        self.skin(name,rim(*rect,rad),mat,depth,thick)
    def face(self,name,rect,material,uvbox,depth):
        l,t,r,b=rect;uvs=[(0,0),(1,0),(1,1),(0,1)]
        self.texture(name,[self.pt(l,t,depth),self.pt(r,t,depth),self.pt(r,b,depth),self.pt(l,b,depth)],uvs,material,uvbox)
    def texture(self,name,points,uvs,material,uvbox):
        order=list(range(len(points)))
        if (points[1]-points[0]).cross(points[2]-points[0]).dot(Vector((3.98,0,1.39))-points[0])<0:order.reverse()
        o=self.k.mesh(name,points,[order],[material])
        self.k._attributes(o.data,.17);uv=o.data.uv_layers["UVDetail"].uv
        x,y,w,h=uvbox
        for i,loop in enumerate(o.data.loops):
            u,v=uvs[loop.vertex_index];uv[i].vector=((x+u*w)/1024.,1.-(y+v*h)/1024.)
        self.p.append(o)
    def legend(self,name,text,rect,depth):
        i=LEGENDS.index(text);self.face(name,rect,LABEL,((i%8)*128+1,(i//8)*128+1,126,126),depth)
    def stencil(self,text,points):
        i=LEGENDS.index(text)
        self.texture("Engraved "+text+" plate",list(map(Vector,points)),[(0,0),(1,0),(1,1),(0,1)],LABEL,
                     ((i%8)*128+1,(i//8)*128+1,126,126))
    def knob(self,u,v,pixels,depth=-.038,safety=False):
        p=self.pt(u,v,depth)
        r=(self.pt(u+pixels,v,depth)-p).length
        self.p.append(self.k.ring("Encoder lock washer",p,X,r*1.16,r*.17,ALLOY,24))
        self.p.append(self.k.tube("Fluted selector knob",p-X*.023,p,r,AMBER if safety else CASE,end_radius=.92*r,sides=24))
        for j in range(10):
            a=j*math.tau/10;h=Vector((0,r*.92*math.sin(a),r*.92*math.cos(a)))
            self.p.append(self.k.beam("Knob knurl",p+h-X*.022,p+h-X*.002,.002,.002,ALLOY,.0003))
    def rivet(self,u,v,depth=-.015):
        a=self.pt(u,v,depth); self.pins.add(a,(-1,0,.05),.0048)
    def screen(self,name,rect,tile):
        l,t,r,b=rect;w=r-l;h=b-t
        self.plate("Shock-isolated "+name+" unit",(l-39,t-25,r+39,b+28),CASE,-.023,10.)
        self.plate("Retaining bezel "+name,(l-16,t-9,r+16,b+10),BRONZE,-.037,7.)
        self.plate("Display seal "+name,(l-7,t-6,r+7,b+6),RUBBER,-.046,5.)
        self.face("Recessed "+name+" phosphor",rect,DISPLAY,tile,-.049)
        for xx in (l-33,r+33):
            for yy in (t-18,b+19):self.rivet(xx,yy,-.029)
        if name in ("NAV","TERR","SYS"):
            for j in range(5):
                for xx in (l-24,r+24):
                    yy=t+13+(h-26)*j/4
                    self.plate("Side function key",(xx-7,yy-6,xx+7,yy+6),BAKELITE,-.050,2.,.007)
                for yy in (t-16,b+17):
                    xx=l+16+(w-32)*j/4
                    self.plate("Lower and upper function keys",(xx-7,yy-5,xx+7,yy+5),BAKELITE,-.050,2.,.007)
    def gauge(self,idx,label,u,v,r):
        center = self.pt(u,v,-.05)
        across = (self.pt(u+r,v,-.05) - self.pt(u-r,v,-.05)) * .5
        above = (self.pt(u,v-r,-.05) - self.pt(u,v+r,-.05)) * .5
        right = across.normalized()
        normal = right.cross(above).normalized()
        up = normal.cross(right)
        radius = math.sqrt(across.length * above.length)
        sides = 64
        circle = [(math.cos(j*math.tau/sides), math.sin(j*math.tau/sides)) for j in range(sides)]
        radial = [(right*c + up*s)*radius for c,s in circle]

        # The pressure case seats in the curved rack. Its machined lip and gasket
        # surround a real aperture, on the same axis as the recessed dial.
        profile = [
            (.91,-.047,CASE), (1.10,-.047,CASE), (1.10,-.006,ALLOY),
            (1.091,-.0005,ALLOY), (1.061,.0028,BRONZE), (1.011,.0028,BRONZE), (.995,.001,ALLOY),
            (.978,.0022,RUBBER), (.943,.0014,RUBBER), (.938,-.006,RUBBER),
            (.91,-.009,CASE),
        ]
        slots = [CASE, ALLOY, BRONZE, RUBBER]
        vertices = [center + d*scale + normal*depth for scale,depth,_ in profile for d in radial]
        faces, materials = [], []
        for row,(_,_,finish) in enumerate(profile):
            here, following = row*sides, ((row+1)%len(profile))*sides
            for j in range(sides):
                k = (j+1)%sides
                faces.append((here+j, here+k, following+k, following+j))
                materials.append(slots.index(finish))
        self.p.append(self.k.mesh("Turned "+label+" instrument case",vertices,faces,slots,materials,wear=.25,smooth=36))
        self.texture(label+" instrument face", [center + d*.965 for d in radial],
                     [(.5+.495*c, .5-.495*s) for c,s in circle], DISPLAY, (idx*128,512,128,128))
        if label!="ATT":
            self.p.append(self.k.tube("Instrument spindle",center,center+normal*.004,.003,ALLOY,sides=14))
        for sign in (-1,1):
            self.rivet(u+sign*r*.85,v+r*.93,-.036)
    def rack(self):
        # Physically closed pressure chests back the entire panel, including the centre pedestal.
        outside=[(83,321),(168,278),(365,224),(647,196),(705,178),(960,178),(1016,194),
                 (1345,222),(1510,263),(1601,305),(1510,528),(1380,562),(1317,656),
                 (1010,665),(959,628),(708,628),(660,608),(384,608),(304,522),(128,491)]
        self.skin("Riveted opaque flight instrument chest",outside,PANEL,.042,.155)
        top=[(75,321),(161,266),(355,213),(639,193),(713,174),(957,174),(1022,191),(1334,207),
             (1515,257),(1608,300),(1590,324),(1489,290),(1323,252),(1000,236),(958,215),
             (709,215),(658,236),(365,256),(163,307),(87,343)]
        self.skin("Rolled anti-glare coaming",top,CASE,-.014,.16)
        for l,t,r,b in ((395,239,693,467),(977,241,1285,466),(704,196,964,446),(699,429,964,614),
                        (412,473,694,600),(986,472,1290,659),(166,284,389,445)):
            self.plate("Removable avionics panel",(l,t,r,b),PANEL,-.007,10.,.035)
        for name,(rect,tile) in SCREENS.items():
            if name in ("DATA","ENGINE","GEAR"):
                l,t,r,b=rect
                self.plate("Isolated readout flange",(l-9,t-7,r+9,b+7),ALLOY,-.023,4.)
                self.plate("Silicone readout bezel",(l-4,t-4,r+4,b+4),RUBBER,-.030,3.)
                self.face(name+" live glass",rect,DISPLAY,tile,-.033)
            else:self.screen(name,rect,tile)
        for col in range(3):
            for row in range(4):
                idx=row*3+col
                x=791+col*35;y=292+row*28
                self.plate("Keypad guide",(x-2,y-2,x+31,y+25),RUBBER,-.047,2.)
                self.plate("Tactile navigation key",(x,y,x+29,y+23),CASE,-.055,2.)
                self.legend("Navigation key legend",KEYS[idx],(x+1,y+1,x+28,y+22),-.0555)
        for u,names in ((736,("NAV","WPT","HDG","DIM")),(930,("TERR","RNG","ENV","SYS"))):
            for j,name in enumerate(names):
                v=293+j*28
                self.plate("Navigation mode key",(u-18,v-1,u+18,v+21),CASE,-.048,2.)
                self.legend("Mode key",name,(u-16,v,u+16,v+21),-.049)
        for j,g in enumerate(GAUGES):self.gauge(j,*g)
        for u,v,r in ((367,329,11),(367,389,10),(741,239,7),(937,238,7),(1349,330,15),(1455,404,13)):
            self.knob(u,v,r)
        self.plate("Radio amplifier casting",(1422,301,1605,424),BRONZE,-.019,10.)
        for j in range(8):
            l=1449+(j%2)*2;v=322+10*j
            self.plate("Radio cooling channel",(l,v,1577,v+4),RUBBER,-.036,1.,.004)
        for xx in (1437,1590):
            for vv in (313,410):self.rivet(xx,vv,-.039)
        self.plate("Pedestal power guard",(318,451,384,548),PANEL,-.017,4.)
        self.plate("Guarded service isolator",(336,464,366,515),RED,-.039,5.,.023)
        self.legend("Service stencil","AUX",(325,521,375,544),-.030)
        for i in range(3):
            u=1322+18*i
            path=[self.pt(u,v,d) for v,d in ((350,-.033),(397,-.040),(457,-.058),(501,-.043))]
            for a,b in zip(path,path[1:]):self.p.append(self.k.tube("Radio loom",a,b,.006,RUBBER,sides=10))
            self.p.append(self.k.ring("Harness ferrule",path[2],path[2]-path[1],.007,.0023,RED,16))
    def surround(self):
        # The seat-side sill meets both the panel return and the outer windscreen post.
        for side in (-1.,1.):
            sections=[(3.49,1.14 if side<0 else .81,1.29),(3.93,1.07 if side<0 else .84,1.26),
                      (4.29,.86,1.25),(4.54,.87,1.252),(4.77,.86,1.28),(5.04,.82,1.335),(5.31,.72,1.25)]
            inward=Vector((0,-side,0))
            rings=[]
            for x,w,z in sections:
                rings.append([(x,side*(w+dy),z+dz) for dy,dz in
                              ((0,0),(.080,.008),(.085,-.80),(-.017,-.80),(-.009,-.30))])
            self.p.append(self.k.loft("Pressed aluminium inner sidewall",rings,[LINER],smooth=31))
            for (x,w,z),(xx,ww,zz) in zip(sections,sections[1:]):
                a,b=Vector((x,side*w,z)),Vector((xx,side*ww,zz))
                self.p.append(self.k.beam("Folded sill lip",a,b,.048,.038,LINER,.008))
                self.p.append(self.k.tube("Sill glazing gasket",a-inward*.020+Z*.020,b-inward*.020+Z*.020,.011,RUBBER,sides=12))
                for dz in (.065,.28,.52):
                    self.pins.add(a.lerp(b,.42)+inward*.011-Z*dz,inward,.0051)
            # Shallow ribs and access panels are attached to the inner face, clear of either console.
            for x,w,z in sections[1:-1]:
                a=Vector((x,side*w,z-.046))+inward*.014
                self.p.append(self.k.beam("Stamped sidewall stiffening rib",a,a-Z*.55,.021,.015,LINER,.005))
            # Port chart pouch hangs from the lining; the starboard wall carries the power loom.
            if side>0:
                a=Vector((4.50,.845,.93));b=Vector((4.86,.816,.96))
                self.p.append(self.k.loft("Chart pocket with gusset",
                    [[p,p+inward*depth,p+inward*(depth*.70)-Z*.18,p-Z*.18] for p,depth in ((a,.028),(a.lerp(b,.22),.063),(a.lerp(b,.76),.066),(b,.026))],
                    ["M_Seat_Fabric"],smooth=26))
                for z in (0.,-.013):
                    self.p.append(self.k.beam("Bound chart pocket hem",a+inward*.029+Z*z,b+inward*.029+Z*z,.011,.012,BRONZE,.002))
            else:
                for i in range(2):
                    w=[Vector((4.52,.829*side,.86+i*.026)),Vector((4.69,.832*side,.94+i*.026)),
                       Vector((4.82,.826*side,1.01+i*.026)),Vector((5.03,.773*side,1.05+i*.026))]
                    for a,b in zip(w,w[1:]):
                        self.p.append(self.k.tube("Braided radio feed",a,b,.010,RUBBER,sides=12))
                        self.p.append(self.k.ring("Loom retaining clip",a.lerp(b,.63),b-a,.0108,.0028,BRONZE,16))
                    for end in (w[0],w[-1]):
                        socket=end-inward*.048
                        self.p.append(self.k.tube("Right angle backshell",end,socket,.013,BRONZE,sides=16))
                        self.p.append(self.k.tube("Feedthrough collar",socket+inward*.007,socket-inward*.011,.019,RUBBER,sides=16))
    def consoles(self):
        for side in (1.,-1.):
            back=3.52 if side>0 else 3.98
            y=side*.62
            rings=[]
            for x,zin,half in ((back,.33,.107),(back+.13,.38,.145),(4.22,.47,.17),(4.48,.55,.15),(4.78,.64,.13)):
                rings.append([(x,y+side*dy,zin+.24+dz) for dy,dz in ((-half,0),(half,.027),(half+.025,-.12),(-half-.010,-.19))])
            self.p.append(self.k.loft("Pilot side console casting",rings,[IVORY],smooth=35))
            for j,x in enumerate((4.10,4.26,4.43,4.61)):
                z=.62+(x-3.94)*.38
                if side>0 and j in (2,3):continue
                self.p.append(self.k.box("Screwed equipment module",(x,y,z+.031),(.137,.230,.029),PANEL,.007))
                module=("PWR","MAIN","LIFT","CAB") if side>0 else ("RADIO","ENV","SURVEY","TEMP")
                desc=module[j];xx=x-.033
                self.stencil(desc,[(xx+.017,y+.045,z+.048),(xx+.017,y-.045,z+.048),
                                  (xx-.017,y-.045,z+.048),(xx-.017,y+.045,z+.048)])
                for xo in (-.058,.058):
                    for yo in (-.099,.099):
                        self.pins.add((x+xo,y+yo,z+.049),(0,0,1),.0043)
                for yy in (-.071,0,.071):
                    loc=Vector((x,y+yy,z+.054))
                    self.p.append(self.k.ring("Toggle escutcheon",loc,Z,.014,.0035,ALLOY,18))
                    self.p.append(self.k.tube("Safety collared selector",loc,loc+Vector((.012,0,.033)),.006,
                                             AMBER if j==3 else ALLOY,end_radius=.008,sides=12))
                    for ox in (-.051,.051):self.pins.add((x+ox,y+yy,z+.049),(0,0,1),.003)
            for yy in (-.124,.124):
                self.p.append(self.k.beam("Console rolled edge",(max(back,3.98),y+yy,.643),(4.75,y+yy,.931),.014,.012,ALLOY,.003))
        # Switch banks on the near-vertical knee returns are separate from the horizontal consoles.
        for side in (1.,-1.):
            yy=.57*side
            for i in range(3):
                p=Vector((4.78,yy+side*.065*i,.65))
                self.p.append(self.k.tube("Panel circuit breaker",p,p-X*.026,.018,CASE,sides=16))
                self.p.append(self.k.ring("Breaker mounting nut",p-X*.006,X,.019,.003,BRONZE,16))
        # Two boxed footwells meet a continuous front pressure bulkhead behind the pedals.
        self.p.append(self.k.box("Front footwell bulkhead",(5.24,0,.62),(.10,1.35,.70),CASE,.042))
        for side in (-1.,1.):
            yy=side*.24
            self.p.append(self.k.box("Heel pan",(4.67,yy,.335),(.85,.323,.065),PANEL,.020))
            for j in range(12):
                x=4.41+j*.048
                self.p.append(self.k.beam("Heel pan traction rib",(x,yy-.141,.372),(x,yy+.141,.372),.009,.008,ALLOY,.002))
            self.p.append(self.k.box("Pilot seat track",(4.03,side*.205,.263),(.82,.045,.102),ALLOY,.012))
            self.p.append(self.k.beam("Seat scissor strut",(3.72,side*.20,.27),(4.10,side*.20,.56),.043,.033,CASE,.006))
    def controls(self):
        moving={}
        stick=Vector((4.48,0,.83))
        self.p.append(self.k.box("Control pedestal",(4.48,0,.55),(.235,.215,.55),PANEL,.022))
        self.p.append(self.k.box("Gimbal mounting plate",stick-Z*.006,(.226,.208,.018),BRONZE,.013))
        for dx in (-.094,.094):
            for dy in (-.082,.082):
                bolt=stick+Vector((dx,dy,.002))
                self.p.append(self.k.tube("Gimbal mounting bolt",bolt,bolt+Z*.006,.0078,ALLOY,sides=6))
        # One closed bellows skin remains seated on the flange as the column tilts inside it.
        pleats=[(-.004,.097),(.004,.099)]
        for j in range(5):
            height=.006+j*.014
            radius=.096-j*.0098
            pleats.extend(((height,radius-.009),(height+.006,radius),(height+.011,radius-.003)))
        pleats.extend(((.083,.046),(.086,.040)))
        def ring_at(height,dx,rx,ry,n=40):
            return [stick+Vector((dx+rx*math.cos(j*math.tau/n),ry*math.sin(j*math.tau/n),height)) for j in range(n)]
        self.p.append(self.k.loft("Moulded concertina boot",[ring_at(z,0.,r,r) for z,r in pleats],[RUBBER],smooth=62))
        # The steel spindle starts inside the bearing. All collars and the palm grip rotate as one piece.
        sections=[(-.023,0.,.027,.027),(.071,-.004,.028,.028),(.094,-.007,.032,.032),
                  (.105,-.008,.038,.036),(.122,-.010,.038,.035),(.131,-.011,.033,.032),
                  (.156,-.014,.031,.030),(.194,-.018,.033,.031),(.230,-.024,.036,.032),
                  (.257,-.029,.038,.032),(.281,-.034,.037,.030),(.294,-.039,.034,.029)]
        grip=[self.k.loft("Continuous gimballed control column",[ring_at(*row) for row in sections],
                          [ALLOY,BRONZE,RUBBER],lambda i,j:0 if i<3 else 1 if i<5 else 2,smooth=54)]
        for j in range(12):
            f=j/11
            z=.141+f*.117
            dx=-.012-f*.017
            r=.031+f*.004
            grip.append(self.k.loft("Moulded finger traction bead",
                [ring_at(z-.0012,dx,r,.0305),ring_at(z,dx,r+.0016,.0329),ring_at(z+.0012,dx,r,.0305)],[RUBBER]))
        crown=[]
        for dz,dx,dy,rx,ry in ((.270,-.034,0,.035,.030),(.295,-.040,.003,.042,.035),
                               (.316,-.041,.002,.049,.043),(.329,-.046,-.002,.047,.044),(.335,-.046,-.002,.040,.039)):
            crown.append([stick+Vector((dx+rx*math.cos(j*math.tau/20),dy+ry*math.sin(j*math.tau/20),dz)) for j in range(20)])
        grip.append(self.k.loft("Sculpted palm saddle and thumb shelf",crown,[PANEL,BAKELITE],lambda i,j:1 if i>1 else 0))
        for off,mat in ((-.025,RED),(.022,ALLOY)):
            h=stick+Vector((-.050,off,.338))
            grip.append(self.k.tube("Recessed thumb switch bezel",h-Z*.009,h+Z*.002,.016,BRONZE,sides=24))
            grip.append(self.k.ring("Switch well return",h+Z*.002,Z,.0158,.002,BAKELITE,32))
            grip.append(self.k.tube("Thumb cap",h,h+Z*.007,.014,mat,end_radius=.0125,sides=32))
            grip.append(self.k.tube("Thumb cap bevel",h+Z*.007,h+Z*.0085,.0125,mat,end_radius=.010,sides=32))
        moving["CrewStick"]=(stick,grip)
        for name,y in (("CrewThrottle",.478),("CrewLiftLever",.570)):
            pivot=Vector((4.55,y,.823))
            self.p.append(self.k.box("Throttle quadrant gate",(4.53,y,.869),(.33,.078,.043),PANEL,.012))
            self.p.append(self.k.box("Throttle guide slot",(4.53,y,.893),(.248,.029,.012),RUBBER,.005))
            a=pivot+Vector((-.002,0,.078));b=pivot+Vector((.008,0,.225))
            lever=[self.k.beam("Stamped power lever",a,b,.020,.019,ALLOY,.004)]
            lift=name=="CrewLiftLever"
            Y=Vector((0.,1.,0.))
            profile=[(-.035,.029),(-.032,.037),(-.027,.039),(-.022,.039),(-.017,.036),
                     (0.,.034),(.017,.036),(.022,.039),(.027,.039),(.032,.037),(.035,.029)]
            rings=[[b+Y*dy+X*(r*math.cos(theta))+Z*(r*math.sin(theta)*(.81 if lift else 1.))
                    for theta in (j*math.tau/32 for j in range(32))] for dy,r in profile]
            lever.append(self.k.loft("Flanged grip",rings,[BRONZE,CASE,ALLOY],
                         lambda i,j:2 if i in (0,9) else (0 if lift else 1),smooth=50))
            for sign in (-1,1):
                disc=b+Y*(sign*.035)
                lever.append(self.k.tube("Recessed grip end",disc,disc+Y*(sign*.002),.020,CASE,sides=32))
                lever.append(self.k.tube("Captive grip screw",disc+Y*(sign*.002),disc+Y*(sign*.004),.0075,ALLOY,sides=6))
            if lift:
                for t in (-.012,0.,.012):
                    lever.append(self.k.beam("Lift grip key",b+X*t-Y*.023+Z*.027,b+X*t+Y*.023+Z*.027,.005,.004,CASE,.001))
            else:
                for k in range(-3,4):
                    h=b+Y*(k*.006)
                    lever.append(self.k.ring("Grip bead",h,Y,.0346+.0005*abs(k),.0016,CASE,32))
            moving[name]=(pivot,lever)
        for side in (-1.,1.):
            name="CrewPedalL" if side>0 else "CrewPedalR"
            pivot=Vector((4.92,.257*side,.405));foot=[]
            a=pivot+Vector((-.024,0,.029));b=pivot+Vector((.067,0,.246))
            foot.append(self.k.beam("Rudder pedal back",a,b,.137,.034,TREAD,.010))
            for j in range(8):
                h=a.lerp(b,(j+.6)/8)-X*.019
                foot.append(self.k.tube("Raised pedal tread",h+Vector((0,-.057,0)),h+Vector((0,.057,0)),.0045,ALLOY,sides=12))
            for dy in (-.058,.058):
                offset=Vector((-.017,dy,0))
                foot.append(self.k.beam("Shoe guide",a+offset,b+offset,.010,.016,TREAD,.003))
                for t in (.085,.92):
                    p=a.lerp(b,t)+offset
                    foot.append(self.k.tube("Tread rivet",p-X*.007,p-X*.012,.004,ALLOY,sides=12))
            self.p.append(self.k.tube("Pedal pivot shaft",pivot+Vector((0,-.085,0)),pivot+Vector((0,.085,0)),.023,ALLOY,sides=24))
            moving[name]=(pivot,foot)
        return moving
    def hud(self):
        # A thin laminated combiner sits above the rack, with a clear forward horizon around it.
        base=4.97
        def h(u,v):return Vector(at(u,v,base+(125-v)*.00040))
        outline=[(655,157),(655,117),(701,44),(709,37),(968,37),(1005,106),(1009,158)]
        self.p.append(self.k.mesh("Laminated flight combiner",[h(*p) for p in outline],[tuple(reversed(range(len(outline))))],["M_Glazing_OpticalClear"]))
        for a,b in zip(outline,outline[1:]+outline[:1]):
            self.p.append(self.k.beam("Combiner polished edge",h(*a),h(*b),.0025,.0025,BRONZE,.0006))
        for u in (655,1007):
            a=h(u,147);b=self.pt(u,209,-.015);self.p.append(self.k.beam("Combiner clamp",a,b,.018,.014,CASE,.004))
            self.p.append(self.k.tube("Combiner pivot pin",a-X*.006,a+X*.009,.011,BRONZE,sides=18))
        pts=[h(688,57),h(982,57),h(982,153),h(688,153)]
        self.texture("Head-up flight readout",[p-X*.002 for p in pts],[(0,0),(1,0),(1,1),(0,1)],COMBINER,(640,241,300,105))
def build(kit,parts,pins):
    station=Deck(kit,parts,pins)
    station.rack();station.surround();station.consoles();station.hud()
    return station.controls()

