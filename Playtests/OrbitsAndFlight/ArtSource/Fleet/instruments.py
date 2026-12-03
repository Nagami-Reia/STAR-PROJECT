"""Draw the painted, legible flight panel used inside the Port Authority Tern."""
from pathlib import Path
from math import radians,cos,sin
from PIL import Image,ImageDraw,ImageFont
out=Path(__file__).resolve().parent/"Tern"
im=Image.new("RGB",(2048,1024),(34,40,41))
d=ImageDraw.Draw(im)
fonts=Path("C:/Windows/Fonts")
def font(n,bold=False):
    f=fonts/("consolab.ttf" if bold else "consola.ttf")
    return ImageFont.truetype(str(f),n) if f.exists() else ImageFont.load_default(size=n)
def word(x,y,v,n,colour=(200,204,185),anchor="mm",bold=False):
    d.text((x,y),v,font=font(n,bold),fill=colour,anchor=anchor)
def dial(x,y,r,caption,units,needle,maximum):
    for i,c in [(0,(13,17,17)),(7,(115,120,110)),(10,(58,66,63)),(17,(20,31,32)),(21,(14,23,24))]:
        d.ellipse((x-r+i,y-r+i,x+r-i,y+r-i),fill=c)
    for i in range(41):
        angle=radians(132.+i*6.9);a,b=r-25,r-36-(10 if i%5==0 else 0)
        d.line((x+a*cos(angle),y+a*sin(angle),x+b*cos(angle),y+b*sin(angle)),fill=(204,215,190),width=3 if i%5 else 5)
        if i%10==0:
            word(x+(r-61)*cos(angle),y+(r-61)*sin(angle),str(round(i*maximum/40)),24)
    word(x,y+r*.34,caption,24,bold=True);word(x,y+r*.5,units,20)
    a=radians(132.+needle*276)
    d.line((x-20*cos(a),y-20*sin(a),x+(r-44)*cos(a),y+(r-44)*sin(a)),fill=(244,182,68),width=8)
    d.ellipse((x-10,y-10,x+10,y+10),fill=(142,148,125))
for x in range(2,2048,5):
    d.line((x,1,x,1021),fill=(35+x%4,40+x%3,39+x%5))
for x in [18,2030]:
    for y in [18,1005]:
        d.ellipse((x-8,y-8,x+8,y+8),fill=(121,128,118));d.line((x-5,y+3,x+5,y-3),fill=(35,38,35),width=3)
word(1024,62,"PORT AUTHORITY    /    FLIGHT OPERATIONS",46,(201,207,190),bold=True)
d.line((70,100,1978,100),fill=(132,141,128),width=4)
dial(318,400,231,"CABIN","kPa",.79,128)
dial(1730,400,231,"RESERVE","percent",.94,100)
d.rounded_rectangle((643,159,1403,668),radius=28,fill=(13,19,21),outline=(103,111,103),width=8)
d.rounded_rectangle((683,198,1363,586),radius=10,fill=(20,39,39))
for x in range(718,1340,43):d.line((x,211,x,571),fill=(30,58,55),width=2)
for y in range(227,572,43):d.line((702,y,1344,y),fill=(30,58,55),width=2)
for r in [50,104,158]:d.ellipse((1023-r,391-r,1023+r,391+r),outline=(64,102,88),width=3)
d.line([(868,511),(968,442),(1047,423),(1144,332),(1213,296)],fill=(192,177,96),width=5)
word(723,223,"LINK",24,(151,228,191),"lt");word(1314,555,"MERIDIAN",22,(134,193,162),"rt")
word(1024,620,"T R A N S P O N D E R",26)
for i,label in enumerate(["BUS A","CIRC","HEAT","AIR","BAY","RADIO"]):
    x=160+i*345
    d.rounded_rectangle((x-113,746,x+113,818),radius=13,fill=(25,32,31),outline=(80,85,77),width=5)
    d.rounded_rectangle((x-94,759,x-66,801),radius=6,fill=(122,181,138) if i!=2 else (194,151,73))
    word(x+17,784,label,28)
word(1024,937,"TERN  /  CREW SHIP No. 27       •       MERIDIAN WORKS",33,(148,153,139),bold=True)
im.save(out/"Tern_Instruments.png")
