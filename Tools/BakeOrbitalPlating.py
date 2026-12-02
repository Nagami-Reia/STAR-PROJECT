"""Bake tileable service plating and loading-bay stencil artwork (Pillow)."""
from pathlib import Path
from random import Random
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

out = Path(__file__).resolve().parents[1] / "ArtSource/OrbitalStation"
out.mkdir(parents=True, exist_ok=True)
rng = Random(1208)
size = 1024
height = Image.new("L", (size, size), 126)
albedo = Image.new("L", height.size, 176)
rough = Image.new("L", height.size, 140)
hd, ad, rd = (ImageDraw.Draw(im) for im in (height, albedo, rough))
for row, (top, bottom) in enumerate([(0, 310), (310, 485), (485, 840), (840, 1024)]):
    edges = [0, 362, 760, 1024] if row % 2 == 0 else [0, 196, 648, 1024]
    for col, (left, right) in enumerate(zip(edges, edges[1:])):
        x, y, u, v = left+2, top+2, right-3, bottom-3
        plate = [(x+11,y),(u-6,y),(u,y+6),(u,v-9),(u-9,v),(x+6,v),(x,v-6),(x,y+11)]
        tone = rng.randint(194, 219)
        ad.polygon(plate, fill=tone, outline=99, width=2)
        hd.polygon(plate, fill=156, outline=70, width=2)
        rd.polygon(plate, fill=rng.randint(122,163))
        for px in [x+12,u-12]:
            for py in [y+12,v-12]:
                ad.ellipse((px-2,py-2,px+2,py+2),fill=106)
                hd.point((px,py),78)
        if (row+col)%3 == 1:
            for k in range(7):
                ad.line((x+21+k*6,v-34,x+26+k*6,v-19),fill=110,width=3)
                hd.line((x+21+k*6,v-34,x+26+k*6,v-19),fill=95,width=3)
        for _ in range(90):
            sx, sy = rng.choice((x+3,u-3)), rng.randint(y+5,v-5)
            ad.line((sx,sy,sx+rng.randint(-3,3),sy+rng.randint(1,9)),fill=rng.randint(125,205))
        for _ in range(18):
            sx,sy=rng.randint(x+4,u-15),rng.randint(y+4,v-18)
            ad.line((sx,sy,sx+rng.randint(1,12),sy+rng.randint(1,3)),fill=tone-16)
grain = Image.frombytes("L", height.size, rng.randbytes(size*size))
albedo = Image.blend(albedo,grain,.055)
albedo.convert("RGB").save(out/"T_Plate.png")
rough = Image.blend(rough,grain,.13)
rough.convert("RGB").save(out/"T_PlateRough.png")
h = height.filter(ImageFilter.GaussianBlur(.8))
channels = [ImageChops.subtract(ImageChops.offset(h,dx,dy),ImageChops.offset(h,-dx,-dy),1,128) for dx,dy in [(1,0),(0,-1)]]
Image.merge("RGB",(*channels,Image.new("L",h.size,250))).save(out/"T_PlateNormal.png")

sign=Image.new("RGB",(1024,512))
d=ImageDraw.Draw(sign)
bold="C:/Windows/Fonts/arialbd.ttf"
small=ImageFont.truetype(bold,25)
for index,(headline,sub,bg,fg) in enumerate([
    ("KEEP CLEAR","LOADING  ZONE", (161,95,29), (246,215,153)),
    ("01   ARRIVALS","MERIDIAN  /  TRANSFER", (29,46,52), (223,229,210)),
    ("HUB ACCESS","PRESSURE  BULKHEAD", (38,49,50), (234,192,100)),
    ("DOCK  01","ORBITAL  SERVICES", (36,61,73), (225,235,230))]):
    x,y=(index%2)*512,(index//2)*256
    d.rectangle((x,y,x+511,y+255), fill=bg)
    d.rounded_rectangle((x+11,y+12,x+500,y+244),radius=11,outline=fg,width=3)
    for k in range(11):
        ax=x+26+k*42
        d.polygon([(ax,y+26),(ax+15,y+26),(ax+2,y+42),(ax-12,y+42)],fill=fg)
    d.text((x+27,y+73),headline,font=ImageFont.truetype(bold,53),fill=fg)
    d.text((x+30,y+151),sub,font=small,fill=fg)
    d.line((x+30,y+207,x+475,y+207),fill=fg,width=2)
sign.save(out/"T_DockSigns.png")
