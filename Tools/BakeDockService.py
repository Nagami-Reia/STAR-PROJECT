"""Bake the Dock 01 removable 2160 x 1440 mm enamel cover at 1.406 mm/texel."""
from pathlib import Path
from random import Random
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

out = Path(__file__).resolve().parents[1] / "ArtSource/OrbitalStation"
out.mkdir(parents=True, exist_ok=True)
rng = Random(120801)
size = (1536, 1024)
color = Image.new("RGB", size, (84, 103, 105))
height = Image.new("L", size, 152)
rough = Image.new("L", size, 158)
c, h, r = [ImageDraw.Draw(im) for im in (color, height, rough)]

# Recessed service door, formed return and narrow capture gasket.
edge = [(43, 36), (1433, 36), (1494, 97), (1494, 936), (1444, 986),
        (85, 986), (42, 943), (42, 36)]
for pen, ink, width in [(c,(40,53,54),9),(h,83,9),(r,181,9)]:
    pen.line(edge, fill=ink, width=width, joint="curve")
c.line([(75,462),(75,77),(481,77)],fill=(172,176,153),width=3)
c.rectangle((91,90,108,416), fill=(214,161,78))
font = "C:/Windows/Fonts/arialbd.ttf"
def label(pos, text, size, ink):
    c.text(pos,text,font=ImageFont.truetype(font,size),fill=ink)
bone=(215,220,201)
label((133,83),"MERIDIAN  /  CARGO SYSTEMS",29,bone)
label((126,136),"LIFT DRIVE",87,bone)
label((134,245),"SERVICE ACCESS    /    LD-01",30,(201,172,113))
c.line((134,302,860,302),fill=(161,170,153),width=3)
for i in range(11):
    x=130+i*28
    c.polygon([(x,349),(x+12,349),(x+28,323),(x+16,323)], fill=(189,146,82))
c.rounded_rectangle((1000,122,1400,335),radius=10,fill=(42,60,62),outline=(141,154,147),width=3)
label((1030,142),"CIRCUIT   04",32,bone)
for i in range(3):
    x=1052+i*114
    c.line((x,270,x,240,x+49,240,x+49,272),fill=(170,184,171),width=3)
    c.ellipse((x-5,266,x+5,276),outline=bone,width=2)
    c.ellipse((x+44,267,x+54,277),outline=bone,width=2)
for i in range(9):
    x=1002+i*39
    c.rounded_rectangle((x,808,x+19,874),radius=7,fill=(44,60,61))
    h.rounded_rectangle((x,808,x+19,874),radius=7,fill=99)
    r.rounded_rectangle((x,808,x+19,874),radius=7,fill=175)
for x in (64,485,1038,1470):
    for y in (60,958):
        # 28 mm drawn cup, 15 mm head, recessed six-sided drive.
        c.ellipse((x-10,y-10,x+10,y+10),fill=(42,50,50),outline=(130,140,134),width=2)
        h.ellipse((x-10,y-10,x+10,y+10),fill=91)
        c.ellipse((x-5,y-5,x+5,y+5),fill=(131,139,131))
        h.ellipse((x-5,y-5,x+5,y+5),fill=128)
        c.regular_polygon((x,y,3),6,fill=(53,59,58))
        h.regular_polygon((x,y,3),6,fill=86)
        r.ellipse((x-6,y-6,x+6,y+6),fill=96)
for _ in range(150):
    x = rng.randrange(55,1480)
    y = rng.choice((rng.randrange(35,42),rng.randrange(979,986)))
    dx=rng.randrange(1,9)
    c.line((x,y,x+dx,y+rng.randrange(-1,2)),fill=(146,151,141),width=1)
    r.line((x,y,x+dx,y),fill=97,width=1)
noise=Image.frombytes("L",size,rng.randbytes(size[0]*size[1]))
color=Image.blend(color,noise.convert("RGB"),.024)
rough=Image.blend(rough,noise,.055)
height=height.filter(ImageFilter.GaussianBlur(.8))
xy=[ImageChops.subtract(ImageChops.offset(height,x,y),ImageChops.offset(height,-x,-y),1.1,128)
    for x,y in ((1,0),(0,-1))]
for name,im in (("T_DockService",color),("T_DockServiceRough",rough.convert("RGB")),
                ("T_DockServiceNormal",Image.merge("RGB",(*xy,Image.new("L",size,252))))):
    # A power-of-two import retains the full mip chain. Mesh UVs recover the
    # original 3:2 physical aspect ratio on the face.
    im.resize((2048,1024),Image.Resampling.LANCZOS).save(out/(name+".png"))

# Four sign blanks, each 4:1. Reserve plain margins for mip filtering.
signs=Image.new("RGB",(2048,512))
pen=ImageDraw.Draw(signs)
for i,(number,title,subtitle) in enumerate([
        ("01","DOCK","MERIDIAN  /  ARRIVALS"),("↑","TRANSFER","GALLERY ENTRANCE"),
        ("↑","CREW ACCESS","FOLLOW DECK LINE"),("04","CARGO LIFT","KEEP CLEAR")]):
    x,y=(i%2)*1024,(i//2)*256
    pen.rectangle((x,y,x+1023,y+255),fill=(24,46,54))
    pen.rectangle((x+11,y+12,x+1012,y+243),outline=(134,158,157),width=3)
    pen.rectangle((x+24,y+25,x+252,y+230),fill=(202,151,63) if i in (0,3) else (99,164,170))
    pen.text((x+137,y+120),number,font=ImageFont.truetype(font,137),anchor="mm",fill=(25,41,46))
    pen.text((x+285,y+30),title,font=ImageFont.truetype(font,91),fill=(234,232,209))
    pen.text((x+290,y+157),subtitle,font=ImageFont.truetype(font,35),fill=(178,204,196))
signs.save(out/"T_DockWaymarks.png")
