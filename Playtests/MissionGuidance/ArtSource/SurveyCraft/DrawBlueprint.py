"""Plot the survey launch at fixed drawing scales on A2 landscape sheets."""
from pathlib import Path
import io
import json
import math
from reportlab.lib.units import mm
from reportlab.lib.colors import HexColor
from reportlab.pdfgen import canvas
from reportlab.lib.utils import ImageReader
from PIL import Image

HERE=Path(__file__).resolve().parent
S=json.loads((HERE/"Geometry.json").read_text())
OUT=HERE/"Meridian-Survey-Launch.pdf"
c=canvas.Canvas(str(OUT),pagesize=(594*mm,420*mm),pageCompression=1)
c.setTitle("Meridian survey launch | General arrangement and installation")
INK="#233541"; STEEL="#627f8a"; LITE="#c6d4d3"; TINT="#dfe8e5"; PAPER="#faf8f1"; ORANGE="#a0462f"; GLASS="#a7c3c3"; DARK="#40545d"
W,H=1188,840
def col(v): return HexColor(v)
def ln(x1,y1,x2,y2,weight=.75,color=INK,dash=None):
    c.saveState();c.setStrokeColor(col(color));c.setLineWidth(weight)
    if dash: c.setDash(dash)
    c.line(x1,y1,x2,y2);c.restoreState()
def poly(pts,fill=None,line=INK,weight=1,close=True):
    p=c.beginPath();p.moveTo(*pts[0])
    for a,b in pts[1:]:p.lineTo(a,b)
    if close:p.close()
    c.setStrokeColor(col(line));c.setLineWidth(weight)
    if fill:c.setFillColor(col(fill))
    c.drawPath(p,stroke=1,fill=bool(fill))
def rect(x,y,w,h,fill=None,line=INK,weight=.7):
    poly([(x,y),(x+w,y),(x+w,y+h),(x,y+h)],fill,line,weight)
def circle(x,y,r,fill=None,stroke=INK,weight=.75):
    c.setStrokeColor(col(stroke));c.setLineWidth(weight)
    if fill:c.setFillColor(col(fill))
    c.circle(x,y,r,stroke=1,fill=bool(fill))
def txt(x,y,s,size=11,tone=INK,font="Helvetica",align="left"):
    c.setFillColor(col(tone));c.setFont(font,size)
    getattr(c,{"left":"drawString","right":"drawRightString","center":"drawCentredString"}[align])(x,y,s)
def photo(name,x,y,w,h,crop=None):
    with Image.open(HERE/S["references"][name]) as im:
        im=im.convert("RGB")
        if crop: im=im.crop(tuple(round(a*b) for a,b in zip(crop,(im.width,im.height,im.width,im.height))))
        ratio=w/h
        if im.width/im.height>ratio:
            trim=(im.width-im.height*ratio)/2; im=im.crop((int(trim),0,int(im.width-trim),im.height))
        else:
            trim=(im.height-im.width/ratio)/2; im=im.crop((0,int(trim),im.width,int(im.height-trim)))
        stream=io.BytesIO();im.save(stream,format='JPEG',quality=93,subsampling=0);stream.seek(0)
        c.drawImage(ImageReader(stream),x,y,w,h)
    rect(x,y,w,h,None,STEEL,.55)
def begin(title,family,idx):
    c.saveState();c.scale(mm*.5,mm*.5)
    rect(0,0,W,H,PAPER,PAPER)
    rect(23,24,1142,792,None,STEEL,.7)
    for k in range(12):
        x=23+(k+.5)*1142/12
        txt(x,818,chr(65+k),6.8,STEEL,"Courier",align="center")
    txt(43,784,"MERIDIAN  /  GEOSCIENCE FLIGHT SERVICE",10,ORANGE,"Helvetica-Bold")
    txt(43,745,title,33,INK,"Helvetica-Bold")
    txt(1144,786,family,10,STEEL,"Courier-Bold","right")
    txt(1144,756,"MSL-01   /   SHEET %02d / 05"%idx,14,INK,"Courier","right")
    ln(42,725,1146,725,.85)
    ln(42,53,1146,53,.85);txt(43,36,"SURVEY AIRFRAME   /   INSTALLATION DRAWINGS",8,STEEL,"Courier")
    txt(1143,36,"A2 AT 100%    |    DIMENSIONS IN mm UNLESS STATED",8,STEEL,"Courier","right")
def end(): c.restoreState();c.showPage()
def sub(x,y,s):txt(x,y,s,12,ORANGE,"Helvetica-Bold")
def seg(x,y,s):txt(x,y,s,9,STEEL,"Courier-Bold")
def lines(x,y,vals,gap=14):
    for j,s in enumerate(vals):txt(x,y-j*gap,s,10)
def leader(x,y,a,b,label,endx=None):
    x2=a+12 if endx is None else endx
    ln(x,y,a,b,.65,STEEL);ln(a,b,x2,b,.65,STEEL);circle(x,y,1.6,ORANGE,ORANGE)
    txt(x2+(3 if x2>=a else -3),b-2.4,label,8.8,INK,"Helvetica", "left" if x2>=a else "right")
def dim(x1,y1,x2,y2,shift,label):
    dx,dy=x2-x1,y2-y1;length=math.hypot(dx,dy);ax,ay=dx/length,dy/length;nx,ny=-ay,ax
    a=(x1+nx*shift,y1+ny*shift);b=(x2+nx*shift,y2+ny*shift)
    ext=5 if shift>0 else -5
    for x,y in ((x1,y1),(x2,y2)):ln(x+nx*ext*.4,y+ny*ext*.4,x+nx*(shift+ext),y+ny*(shift+ext),.48,STEEL)
    ln(*a,*b,.7,ORANGE)
    for xy,sign in ((a,1),(b,-1)):
        x,y=xy; poly([(x,y),(x+ax*5*sign+nx*1.3,y+ay*5*sign+ny*1.3),(x+ax*5*sign-nx*1.3,y+ay*5*sign-ny*1.3)],ORANGE,ORANGE,.2)
    c.saveState();c.translate((a[0]+b[0])/2,(a[1]+b[1])/2);ang=math.degrees(math.atan2(dy,dx))
    c.rotate(ang if -90<=ang<=90 else ang+180);tw=c.stringWidth(label,"Courier-Bold",8.7);rect(-tw/2-3,-4,tw+6,10,PAPER,PAPER,.1);txt(0,-.9,label,8.7,ORANGE,"Courier-Bold","center");c.restoreState()
def bar(x,y,u,dist=2):
    for i in range(4):rect(x+u*dist/4*i,y,u*dist/4,3.2,INK if i%2==0 else PAPER,INK,.5)
    txt(x,y-12,"0",8,STEEL,"Courier");txt(x+u*dist,y-12,str(dist)+" m",8,STEEL,"Courier","right")
def station(y):
    wing=S["wing"]
    for a,b in zip(wing,wing[1:]):
        if y<=b[0]:
            f=max(0.,(y-a[0])/(b[0]-a[0]));return tuple(a[i]+f*(b[i]-a[i]) for i in range(1,5))
    return tuple(wing[-1][1:])
def panelpt(y,chord): 
    le,te,z,t=station(y);return le+(te-le)*chord
def plan(cx,cy,k):
    def P(x,y):return cx-y*k,cy+x*k
    def line2(a,b,width=.7,tone=STEEL):ln(*P(*a),*P(*b),width,tone)
    def path(co,fill,line=INK,weight=1):poly([P(*v) for v in co],fill,line,weight)
    for side in (-1,1):
        wing=S["wing"]
        path([(w[1],side*w[0]) for w in wing]+[(w[2],side*w[0]) for w in wing[::-1]],TINT)
        for a,b in zip(wing,wing[1:]):
            for f in (.14,.64,.82):
                line2((panelpt(a[0],f),side*a[0]),(panelpt(b[0],f),side*b[0]),.55)
            line2((panelpt(b[0],.02),side*b[0]),(panelpt(b[0],.98),side*b[0]),.45)
        a,b=8.75,9.62
        path([(panelpt(y,f),side*y) for y,f in [(a,.02),(b,.02),(b,.85),(a,.85)]],"#bd755d",ORANGE,.6)
        path([(-7.41,side*.18),(-6.28,side*.22),(-5.66,side*.84),(-6.11,side*1.35),(-7.41,side*1.21)],DARK)
        x,y=S["pod"]["centerX"],side*S["pod"]["semispan"]
        path([(x-.92,y),(x-.54,y-.27),(x+.55,y-.28),(x+.97,y),(x+.55,y+.28),(x-.54,y+.27)],GLASS)
    hull=[(x,w) for x,w,lo,hi in S["hull"]]
    path(hull+[(x,-w) for x,w in hull[::-1]],"#d3d9d5")
    for side in (-1,1):
        c=S["pressureCupola"]
        path([(x,side*w) for x,w,_,_ in c]+[(x,side*w*.35) for x,w,_,_ in c[::-1]],GLASS)
        for x,w,_,_ in c[1:-1]:line2((x,side*w),(x,side*w*.35),1.)
        glass=S["foreGlass"]
        path([(x,side*abs(y)) for x,y,z in glass],GLASS)
        for x in (-5.15,-4.46,-3.75,-3.10):
            for dy in (.16,.38,.61):line2((x,side*dy),(x+.39,side*(dy+.03)),1.3)
    ln(*P(-7.64,0),*P(8.,0),.4,STEEL,[7,3,1,3])
    return P

begin("General arrangement","AIRFRAME   /   EXTERIOR",1)
sub(52,694,"01    Dorsal plan");seg(52,676,"1 : 75")
P=plan(408,426,2000/75)
dim(*P(-.44,S["span"]/2),*P(-.44,-S["span"]/2),-133,f'{S["span"]*1000:,.0f}'.replace(","," "))
dim(*P(-7.41,0),*P(S["hull"][-1][0],0),-331,f'{S["length"]*1000:,.0f}'.replace(","," "))
leader(*P(5.35,.93),517,620,"Pilot greenhouse")
leader(*P(.875,-1.20),536,482,"Pressure hatch")
leader(*P(S["pod"]["centerX"],S["pod"]["semispan"]),158,335,"Nadir camera",115)
leader(*P(-4.7,-1.10),528,246,"Canted stabiliser")
bar(65,100,2000/75)
sub(819,695,"Exterior finish and silhouette");photo(0,819,498,323,177,(0,0,1,.54))
seg(819,478,"STARBOARD QUARTER  /  GROUND")
photo(0,819,298,323,157,(.51,.55,1,.99));seg(819,278,"AFT  /  NOZZLES AND THERMAL PANELS")
sub(819,240,"Envelope")
rows=[("Wingtip span",f'{S["span"]*1000:,.0f}'.replace(","," ")),("Nose to nozzle plane",f'{S["length"]*1000:,.0f}'.replace(","," ")),("Maximum barrel width","3 880"),
      ("Shoes to cupola","5 620"),("Aft / forward foot track","3 260 / 3 020"),("Camera pod centres",f'{S["pod"]["semispan"]*2000:,.0f}'.replace(","," "))]
for j,(a,b) in enumerate(rows):
    y=216-j*23;txt(819,y,a,10.5);txt(1140,y,b,10.5,INK,"Courier-Bold","right");ln(819,y-6,1140,y-6,.35,LITE)
end()
begin("Profiles and sections","AIRFRAME   /   STRUCTURE",2)
sub(48,689,"02    Starboard elevation");seg(48,670,"1 : 45")
k=2000/45;cx=385;cy=469
T=lambda x,z:(cx+x*k,cy+z*k)
ln(*T(-7.65,-2.2),*T(8.1,-2.2),.65,STEEL,[8,4])
h=S["hull"];poly([T(x,hi) for x,w,lo,hi in h]+[T(x,lo) for x,w,lo,hi in reversed(h)],TINT)
cupola=S["pressureCupola"];poly([T(x,hi) for x,w,lo,hi in cupola]+[T(x,lo) for x,w,lo,hi in cupola[::-1]],GLASS)
for x,w,lo,hi in cupola[1:-1]:ln(*T(x-.10,lo+.05),*T(x+.085,hi-.025),1.4)
poly([T(x,z) for x,y,z in S["foreGlass"]],GLASS)
poly([T(x,z) for x,z in [(-6.6,1.14),(-5.57,3.20),(-5.08,3.25),(-4.02,1.61)]],TINT)
gear=S["landingGear"]
for x,pad in zip(S["gearX"],(gear["aftPadX"],gear["nosePadX"])):
    mid=(x+(pad-x)*.55,-1.28)
    for a,b in [((x,gear["trunnionZ"]),mid),(mid,(pad,gear["ankleZ"]))]:
        ln(*T(*a),*T(*b),6,INK);ln(*T(*a),*T(*b),3.,GLASS)
    r=gear["padRadius"];poly([T(pad-r,-2.20),T(pad+r,-2.20),T(pad+r*.85,-2.11),T(pad,-2.05),T(pad-r*.85,-2.11)],STEEL)
hd=S["hatch"];rect(*T(hd["aft"],hd["floor"]),(hd["forward"]-hd["aft"])*k,(hd["head"]-hd["floor"])*k,"#c3cfcd")
circle(*T(1.16,.75),2.4,ORANGE)
poly([T(-7.41,.21),T(-6.52,.15),T(-6.52,1.23),T(-7.41,1.14)],DARK)
dim(*T(gear["aftPadX"],-2.2),*T(gear["nosePadX"],-2.2),-15,"8 660")
leader(*T(3.98,1.39),650,565,"Pilot design eye")
sub(48,309,"03    Forward elevation");seg(48,291,"1 : 75")
cx,cy,k=382,159,2000/75;F=lambda y,z:(cx+y*k,cy+z*k)
for sign in (-1,1):
    poly([F(sign*w[0],w[3]+w[4]*.55) for w in S["wing"]]+[F(sign*w[0],w[3]-w[4]*.45) for w in S["wing"][::-1]],TINT)
    circle(*F(sign*S["pod"]["semispan"],S["pod"]["centerZ"]),8.,GLASS)
    ln(*F(sign*S["gearY"],gear["trunnionZ"]),*F(sign*gear["padY"],gear["ankleZ"]),4.)
    ln(*F(sign*(gear["padY"]-.51),-2.16),*F(sign*(gear["padY"]+.51),-2.16),3.)
poly([F(y,z) for y,z in [(-.7,-1.1),(-1.65,-.70),(-1.94,.5),(-1.78,1.55),(-1.02,2.15),(-.58,3.48),(.58,3.48),(1.02,2.15),(1.78,1.55),(1.94,.5),(1.65,-.70),(.7,-1.1)]],TINT)
poly([F(y,z) for y,z in [(-1.32,.74),(-1.14,1.95),(1.14,1.95),(1.32,.74)]],GLASS)
ln(*F(0,.76),*F(0,1.95),1.2)
sub(813,688,"Wing loft stations");seg(813,667,"Y / LE X / TE X / Z / DEPTH   [mm]")
for j,v in enumerate(S["wing"]):
    y=646-j*14;txt(813,y,"".join(f"{round(a*1000):6d}" for a in v[:5]),10,INK,"Courier");ln(813,y-4,1140,y-4,.28,LITE)
sub(813,428,"A-A   /   Outboard section")
for side in (1,-1):
    pts=[]
    for i in range(39):
        f=i/38;t=5*(.2969*math.sqrt(f)-.126*f-.3516*f*f+.2843*f**3-.1036*f**4)
        pts.append((818+300*f,360+50*(.1*math.sin(math.pi*f)+side*t)))
    poly(pts,None,INK,1.15,False)
for f in (.25,.64):
    x=818+300*f;ln(x,342,x,380,1,STEEL)
leader(893,367,940,396,"Front spar web");leader(1010,359,1041,326,"Rear spar")
photo(0,813,69,327,161,(.09,.55,.48,.99));end()
begin("Flight deck","CREW SYSTEMS   /   PILOT STATION",3)
from FlightDeckLayout import SCREENS,GAUGES,KEYS
sub(49,688,"04    Pilot-facing instrument installation")
seg(49,669,"DESIGN EYE   /   92-DEGREE HORIZONTAL FIELD   /   19 DEGREES DOWN")
def eye_sheet(u,v):
    return 59.+u*.428,655.-v*.428
def eye_panel(box,fill,edge=STEEL):
    l,t,r,b=box
    poly([eye_sheet(l,t),eye_sheet(r,t),eye_sheet(r,b),eye_sheet(l,b)],fill,edge,.65)
eye_panel((91,198,1590,655),TINT)
for name,(r,unused) in SCREENS.items():
    l,t,rr,b=r
    eye_panel((l-13,t-12,rr+13,b+12),DARK)
    eye_panel(r,GLASS)
    xx,yy=eye_sheet((l+rr)/2,(t+b)/2)
    txt(xx,yy-3,name,8,INK,"Helvetica","center")
for name,u,v,r in GAUGES:
    xx,yy=eye_sheet(u,v)
    circle(xx,yy,r*.428,DARK)
    for i in range(9):
        a=math.radians(-120+i*30)
        ln(xx+(r*.428-2)*math.sin(a),yy+(r*.428-2)*math.cos(a),xx+(r*.428-4)*math.sin(a),yy+(r*.428-4)*math.cos(a),.6,PAPER)
    txt(xx,yy-2,name,5.5,PAPER,"Helvetica","center")
for i,key in enumerate(KEYS):
    u=791+(i%3)*35;v=292+(i//3)*28
    eye_panel((u,v,u+29,v+23),PAPER)
    xx,yy=eye_sheet(u+14,v+13);txt(xx,yy-1.5,key,5,INK,"Helvetica","center")
poly([eye_sheet(655,155),eye_sheet(655,117),eye_sheet(702,38),eye_sheet(970,38),eye_sheet(1007,108),eye_sheet(1007,155)],None,STEEL,1.)
sub(49,320,"05    Pilot side view");seg(49,301,"INSTALLATION DATUMS   /   METRES")
cx,cy,k=182,102,165
def seat_side(x,z):return cx+(x-3.65)*k,cy+(z-.2)*k
poly([seat_side(x,z) for x,z in [(3.60,.42),(3.75,.56),(4.17,.56),(4.14,.69),(3.82,.70),(3.76,1.21),(3.62,1.18)]],TINT)
E=seat_side(3.98,1.39);circle(*E,3.2,ORANGE)
for x,z in [(5.06,1.35),(4.97,.70),(4.48,1.16)]:ln(*E,*seat_side(x,z),.8,ORANGE,[3,3])
for x,z,lab,off in [(3.98,1.39,"Eye",9),(4.48,.83,"Stick gimbal",-13),(4.92,.405,"Pedal pivot",-15)]:
    xx,yy=seat_side(x,z);circle(xx,yy,2.6,ORANGE);txt(xx+5,yy+off,lab,9)
poly([seat_side(4.86,.62),seat_side(5.06,1.31),seat_side(5.22,1.31),seat_side(5.20,.55)],DARK)
sub(814,689,"Flight instruments");photo(1,814,493,327,177)
seg(814,475,"PILOT EYE   /   MERIDIAN FLIGHT STATION")
for j,(a,ls) in enumerate([("PORT   /   NAVIGATION",["Heading rose, selected course and waypoint bearing.","Twin levers command main and lift thrust."]),("STARBOARD   /   TERRAIN",["Body-relative contours with a selectable range.","Pressure and attitude instruments flank the displays."]),("CENTRE   /   FLIGHT DATA",["Twelve keys enter a heading reference.","The lower display reports thrust and climb history."]),("STRUCTURE   /   CONTROLS",["Closed, swept instrument rack above two heel pans.","Separate pedal shafts and a gimballed central column."])]):
    y=433-j*80;seg(814,y,a);lines(814,y-19,ls,15)
end()
begin("Boarding and service stations","INSTALLATION   /   MECHANISMS",4)
sub(49,688,"06    Pressure door sweep");seg(49,668,"1 : 10   /   PLAN, STARBOARD")
cx,cy,k=164,607,200;Q=lambda x,y:(cx+x*k,cy+y*k+210)
for y in (-1.15,-1.25): ln(*Q(-.30,y),*Q(1.55,y),1.2)
poly([Q(x,y) for x,y in [(.39,-1.948),(2.04,-1.948),(2.04,-1.33),(.39,-1.33)]],TINT)
for j in range(14):
    xx=.414+j*.115;ln(*Q(xx,-1.88),*Q(xx+.07,-1.49),.5,STEEL)
hinge=(.41,-1.25);width=.905
arc=[Q(hinge[0]+width*math.cos(math.radians(a)),hinge[1]-width*math.sin(math.radians(a))) for a in range(0,106,3)]
poly(arc,None,ORANGE,.9,False)
for a in (0,36,72,105):
    x,y=Q(*hinge);rr=math.radians(a);ln(x,y,*Q(hinge[0]+width*math.cos(rr),hinge[1]-width*math.sin(rr)),2 if a in (0,105) else .5,INK if a in (0,105) else STEEL)
circle(*Q(*hinge),3.8,ORANGE)
dim(*Q(.425,-1.15),*Q(1.33,-1.15),21,"905 CLEAR");leader(*arc[22],523,420,"105-degree outward sweep")
sub(50,365,"07    Service stations");seg(50,343,"X FORWARD / Y PORT / Z UP, AIRFRAME DATUM")
rows=[("Starboard hinge","410","-1 250","-290"),("Manual lever spindle","1 160","-1 310","750"),("Upper stair hinge","875","-1 218","-298"),("Lower stair hinge","875","-2 920","-1 075"),("Port nozzle exit","-7 410","+780","+670"),("Port optical pod","-1 066","+7 253","+1 511"),("Central stick gimbal","4 480","0","+830"),("Port pedal pivot","4 920","+257","+405")]
for x,s in ((53,"FEATURE"),(396,"X"),(489,"Y"),(580,"Z")):seg(x,319,s)
for j,(n,x,y,z) in enumerate(rows):
    a=296-j*24;txt(53,a,n,11);txt(418,a,x,10,INK,"Courier","right");txt(509,a,y,10,INK,"Courier","right");txt(600,a,z,10,INK,"Courier","right");ln(53,a-7,609,a-7,.4,LITE)
sub(691,688,"Service access and working surfaces")
photo(2,691,398,449,268,(0,.02,.69,.97));seg(691,379,"ENTRY  /  OPERATOR ON THE UPPER LANDING")
photo(3,691,202,449,153,(0,0,1,1));seg(691,184,"ENAMEL  /  CERAMIC  /  ARAMID  /  TITANIUM")
lines(691,145,["Pressure door clearance measures 905 by 1 955 mm.","The stair stows in two articulated flights beneath the threshold.","Each research pod has a protected downward-facing optical port."],18)
end()
begin("Systems cutaway","AIRFRAME   /   MECHANICAL ASSEMBLY",5)
with Image.open(HERE.parent/"ReferencePlates/Ship/structure-cutaway.png") as ref:
    stream=io.BytesIO();ref.convert("RGB").save(stream,format="JPEG",quality=95,subsampling=0);stream.seek(0)
    c.drawImage(ImageReader(stream),94,76,1000,642,preserveAspectRatio=True,anchor="c")
end();c.save();print(OUT)

