"""Generate the finish sheets, wall directories and seamless equipment recordings."""
from pathlib import Path
import math, re, wave
import numpy as np
from PIL import Image, ImageDraw, ImageFont

root=Path(__file__).resolve().parents[2]
out=root/"ArtSource/OrbitalStation/Residence"
out.mkdir(exist_ok=True,parents=True)
rng=np.random.default_rng(19071)
colors=[(148,163,155),(39,83,83),(115,135,131),(48,59,63),(54,96,91),(176,178,154),(170,120,54),(38,45,47),
        (77,97,97),(135,153,144),(59,80,84),(230,168,75),(146,143,121),(129,153,147),(70,126,136),(179,173,144)]
n=256;y,x=np.mgrid[0:n,0:n];u=(x+.5)/n;v=(y+.5)/n
atlases=[Image.new("RGB",(4*n,4*n)) for _ in range(3)]
for i,c in enumerate(colors):
    fine=rng.normal(0,1,(n,n))
    height=.15*fine
    rough=np.full((n,n),[.50,.53,.37,.60,.87,.78,.56,.81,.70,.39,.88,.29,.32,.48,.21,.80][i])
    metal=np.full((n,n),(.75 if i in (2,12) else .25 if i in (3,9) else .02))
    color=np.array(c)[None,None,:]+fine[:,:,None]*1.7
    if i in (4,5):
        height+=.9*np.sin(x*2.3)+.7*np.cos(y*1.92)+.4*np.sin((x+y)*.7)
        color+=(height*3.7)[:,:,None]
    if i==10:
        holes=(x%12-6)**2+(y%12-6)**2<5
        color[holes]*=.36;height-=holes*3.
    if i==8:
        ribs=np.cos((x+y)*.38)*np.cos((x-y)*.38)
        height+=1.75*ribs;color+=ribs[:,:,None]*8.
    if i in (2,9,12):
        brush=rng.normal(0,1,(n,1))+np.sin(y*.69)
        polish=np.exp(-((u-.55)/.34)**2-((v-.52)/.27)**2)
        color+=(brush*2.3+(polish*12 if i==12 else 0))[:,:,None]
        rough+=brush*.018-polish*(.21 if i==12 else .048)
    if i==13:
        seam=(np.minimum(x%64,63-x%64)<1)|(np.minimum(y%64,63-y%64)<1)
        height-=seam*2.;color[seam]*=.76
    if i in (9,13):
        ring=np.abs(np.sqrt(((u-.64)*1.35)**2+((v-.4)*1.9)**2)-.24)<.009
        rough-=ring*.17;color[ring]*=.95
    dy,dx=np.gradient(height)
    normal=np.stack([-dx*.17,dy*.17,np.ones_like(dx)],axis=-1);normal/=np.linalg.norm(normal,axis=2,keepdims=True)
    masks=np.stack([rough,metal,np.full_like(rough,1. if i==11 else .0)],axis=-1)
    for a,data in zip(atlases,(color,(normal+.999)*127.5,masks*255)):
        a.paste(Image.fromarray(np.clip(data,0,255).astype("uint8")),((i%4)*n,(i//4)*n))
for a,name in zip(atlases,("Color","Normal","Finish")):a.save(out/("T_Residence"+name+".png"))

bay_rows=[line.strip().strip(")").split("(")[1].split(", ") for line in (root/"Source/StarProject/StationLifeDeck.inl").read_text().splitlines() if line.startswith("RESIDENCE_BAY")]
roles={"Long":("Q","Long-stay berth","#82bbad"),"Short":("S","Relief berth","#adc5a4"),"Tea":("T","Tea pantry","#d6aa68"),
       "Galley":("G","Shift galley","#e3a053"),"Dining":("D","Mess","#cc985f"),"Lounge":("V","Common room","#88aeca"),
       "Fitness":("F","Exercise","#b89ec3"),"Plant":("P","Water plant","#8c9ea0"),"Clinic":("+","Medical","#c8877b"),"Stores":("R","Stores","#b2a890")}
font_path="C:/Windows/Fonts/arial.ttf";bold="C:/Windows/Fonts/arialbd.ttf"
def font(size,heavy=False):return ImageFont.truetype(bold if heavy else font_path,size)
for side,name in enumerate(("A","B")):
    panel=Image.new("RGB",(2048,1024),"#12292f");d=ImageDraw.Draw(panel)
    d.rectangle((42,48,54,178),fill="#e7ad60")
    d.text((80,42),f"{name}   /   "+("RESIDENTIAL" if side==0 else "COMMONS"),font=font(82,True),fill="#e5e8db")
    d.text((84,151),"MERIDIAN STATION     /     LIFT 01 AT 22 EAST     /     DOCK 01 VIA LIFT",font=font(30),fill="#9fcac2")
    d.text((80,245),"ARC ADDRESS",font=font(25,True),fill="#c6d5cc")
    for i,row in enumerate(bay_rows):
        xx=197+i*41
        if i%3==0 or i==21:d.text((xx+1,272),f"{i+1:02}",font=font(20,True),fill="#c8dacf")
        for face in range(2):
            yy=311+face*81; code,_,ink=roles[row[1+side*2+face]]
            d.rounded_rectangle((xx,yy,xx+37,yy+60),radius=3,fill=ink)
            d.text((xx+8,yy+13),code,font=font(24,True),fill="#14282c")
    for j,label in enumerate(("WEST","EAST")):d.text((75,323+j*81),label,font=font(29,True),fill="#dce6d8")
    d.text((197+21*41-24,465),"LIFT 01",font=font(25,True),fill="#ffc777")
    for i,(code,label,ink) in enumerate(roles.values()):
        xx=82+(i%5)*381;yy=561+(i//5)*77
        d.rounded_rectangle((xx,yy,xx+44,yy+44),radius=4,fill=ink)
        d.text((xx+10,yy+5),code,font=font(24,True),fill="#192729");d.text((xx+58,yy+6),label,font=font(27),fill="#dde4db")
    lines=(["22E   LOCKERS  /  WASH  /  TWIN BERTHS","WINDOW SIDE   QUIET READING SEATS     |     INNER SIDE   MEDICAL"]
           if side==0 else ["22E   COLD STORE  /  WASH  /  TRAYS  /  HOT LINE","EAT AT 22E   /   RETURN TRAYS AT THE BLUE HATCH     |     WINDOW SEATING"])
    for j,line in enumerate(lines):d.text((82,772+j*71),line,font=font(39 if j==0 else 29,True),fill="#efbf81" if j==0 else "#b0c9c2")
    d.text((84,954),"ROOM NUMBERS INCREASE ALONG THE ARC     ·     WATER AND WC BESIDE EACH BERTH     ·     FILTER SUPPLY W-17",font=font(24),fill="#a1b9b2")
    panel.save(out/f"T_Directory{name}.png")

# Every sinusoid and the filtered random spectrum span a whole number of periods at the loop seam.
sr=32000;seconds=8;count=sr*seconds;t=np.arange(count)/sr;hz=np.fft.rfftfreq(count,1/sr)
def noise(low,high):
    envelope=np.minimum(1,hz/max(low,1))**3/(1+(hz/high)**4)
    a=np.fft.irfft(np.fft.rfft(rng.normal(size=count))*envelope,n=count)
    return a/max(np.std(a),.01)
def tone(f):return np.sin(math.tau*round(f*seconds)/seconds*t)
sounds={
 "Vent":(.17*noise(80,520)+.17*tone(87)+.05*tone(174))*(.90+.10*tone(.375)),
 "Heat":.17*noise(180,1420)+.11*tone(100)+.05*tone(201),
 "Wash":(.19*noise(330,2700)+.07*tone(117))*(.73+.26*tone(1.25)),
 "Lift":(.13*noise(55,520)+.18*tone(54)+.08*tone(162))*(.77+.22*tone(.75)),
 "Plant":.18*tone(62)+.085*tone(123)+.13*noise(85,850),
 "Shower":.27*noise(620,5300)*(.86+.14*tone(3.25)),
}
for name,signal in sounds.items():
    signal=np.clip(signal,-.86,.86)
    with wave.open(str(out/("S_"+name+".wav")),"wb") as wav:
        wav.setparams((1,2,sr,count,"NONE","not compressed"));wav.writeframes(np.int16(signal*24000).tobytes())
