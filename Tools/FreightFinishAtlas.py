"""Bake the freight kit's shared, padded 4 x 4 PBR trim sheet (Pillow and NumPy)."""
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont

OUT = Path(__file__).resolve().parents[1] / "ArtSource/Freight"
CELL, PAD = 512, 8
N = CELL - 2 * PAD
# Order is shared with the mesh authoring script. RGB is display-referred paint.
FINISHES = [
    ("Shell", (82, 76, 72), .66, .25), ("Clay", (146, 76, 57), .64, .12),
    ("Bone", (164, 159, 144), .68, .25), ("Frame", (53, 51, 53), .57, .45),
    ("Tread", (92, 87, 84), .54, .51), ("Grille", (52, 52, 53), .67, .41),
    ("Glass", (49, 71, 79), .21, .55), ("Stripe", (194, 144, 62), .63, .11),
    ("Refinery", (34, 33, 34), .54, .20), ("Security", (34, 33, 34), .54, .20),
    ("MineID", (96, 59, 49), .64, .22), ("Lamp", (231, 227, 211), .30, .08),
    ("Deck", (45, 49, 53), .79, .14), ("Handling", (77, 82, 86), .71, .27),
    ("Pipe", (105, 103, 101), .50, .68), ("Liner", (76, 73, 73), .84, .04),
]


def font(size):
    for family in ("bahnschrift.ttf", "DejaVuSans-Bold.ttf"):
        try:
            return ImageFont.truetype(family, size)
        except OSError:
            pass
    return ImageFont.load_default(size=size)


def label(index):
    # Draw on a wide sign then store in a square cell; the mesh restores its aspect.
    im = Image.new("RGBA", (1000, 300))
    d = ImageDraw.Draw(im)
    if index in (8, 9):
        d.rounded_rectangle((24, 35, 185, 266), 4, fill="#edbb43")
        d.text((105, 68), "GATE", anchor="mm", font=font(31), fill="#323330")
        d.text((105, 167), "2", anchor="mm", font=font(151), fill="#282a29")
        d.text((214, 49), "REFINERY" if index == 8 else "SECURITY", font=font(104), fill="#ece9d9")
        d.text((218, 179), "ORE RECEIVING" if index == 8 else "ACCESS CONTROL", font=font(32), fill="#d6b979")
        for j in range(8):
            d.rectangle((536+j*16,193,544+j*16,207),fill="#d6ae53")
        if index==8:
            d.line([(941,140),(839,140),(878,98)],fill="#e8deb7",width=16)
            d.line([(839,140),(878,182)],fill="#e8deb7",width=16)
        else:
            d.line([(897,84),(897,188),(852,146)],fill="#e8deb7",width=16)
            d.line([(897,188),(942,146)],fill="#e8deb7",width=16)
    else:
        # Values are in atlas texels. Each stencil has a mip-safe gutter and
        # its own aspect on the servicing blades, pressure locks or cargo bay.
        im = Image.new("RGBA", (N,N))
        d = ImageDraw.Draw(im)
        for i,(title,sub,shade) in enumerate((
            ("FIELD OPS","MERIDIAN   /   SURFACE WORKS","#704238"),
            ("AIRLOCK","PRESSURIZED   •   KEEP CLEAR","#333339"),
            ("SERVICE","HIGH VOLTAGE   /   ISOLATE","#605a51"),
            ("FREIGHT","MERIDIAN   /   TRANSFER","#3b464d"))):
            y=i*124
            d.rectangle((0,y,N,y+123),fill=shade)
            d.rectangle((18,y+17,26,y+106),fill="#e2ad54")
            d.text((42,y+12),title,font=font(58),fill="#efe6cf")
            d.text((43,y+79),sub,font=font(17),fill="#e4d1ac")
            for j in range(12):
                d.rectangle((371+j*8,y+30,373+j*8+(j%3),y+72-(j%3)*5),fill="#e6d9bf")
            d.text((374,y+79),"M  /  07",font=font(16),fill="#ccad82")
    return im.resize((N, N), Image.Resampling.LANCZOS)


def bake(index, name, rgb, rough, metal):
    rng = np.random.default_rng(84127 + index)
    y, x = np.mgrid[:N, :N]
    def noise(nx, ny):
        grid = Image.fromarray(rng.integers(0, 256, (ny, nx), dtype=np.uint8))
        return np.asarray(grid.resize((N, N), Image.Resampling.BICUBIC)).astype(float)/127.5-1
    grain, streak, cloud = noise(N, N), noise(170, 4), noise(12, 12)
    height = .22*grain + .32*streak
    if name in ("Shell","Frame","Handling","Clay"):
        height=.18*grain+.33*streak
    edge = np.minimum.reduce([x, y, N-1-x, N-1-y])
    seam = (edge < 4) | ((edge >= 8) & (edge < 10))
    dirt = np.clip((13-edge)/13, 0, 1)
    wear = (edge < 2.5 + 4.3*streak + 1.8*grain) & (cloud > -.5)
    tone = 4*grain + 2.7*streak + 5*cloud - 14*dirt - 18*seam
    height -= 3.3*seam
    if name in ("Frame", "Clay", "Shell", "Handling", "Deck", "Bone"):
        for xx in (18, N-19):
            for yy in (18, N-19):
                r = np.hypot(x-xx, y-yy)
                tone += 18*(r<5) - 23*((r>5)&(r<8)) - 30*((r<3)&(abs(y-yy)<1.4))
                height += 2*(r<5)
    if name in ("Clay","Shell","Handling"):
        # Stamped service lids, a reveal and a thin chalked edge. Dust settles
        # below the door, fasteners and the lip rather than across whole panels.
        ox,oy=(.49,.54) if name=="Clay" else (.52,.51)
        perimeter=np.maximum(np.abs(x-N*ox)-N*.34,np.abs(y-N*oy)-N*.29)
        reveal=np.abs(perimeter)<2
        shoulder=np.abs(perimeter-4.3)<1.2
        tone-=15*reveal
        tone+=7*shoulder
        height+=1.75*shoulder-2.8*reveal
        for u,v in ((.18,.20),(.81,.20),(.18,.80),(.81,.80)):
            drop=y-v*N
            runoff=np.exp(-((x-u*N+streak*1.4)/3.8)**2)*np.exp(-np.maximum(0,drop)/49)*(drop>0)
            tone-=16*runoff
            r=np.hypot(x-u*N,drop)
            height+=2.1*(r<3)-1.6*((r>3)&(r<5))
            tone+=17*(r<3)-21*((r>=3)&(r<5))
        # Lipped folded seams and a worn, raised press line catch grazing light.
        fold=np.exp(-((perimeter-7)/2.35)**2)
        height+=2.7*fold
        tone+=8*fold-9*np.exp(-((perimeter+3)/3.3)**2)
        wear|=(np.abs(perimeter-6)<1.25)&(noise(80,50)>.31)
        if name=="Clay":
            pigment=3*cloud+3*noise(6,14)
            tone+=pigment-8*np.exp(-((y-N*.79)/11)**2)
    if name == "Deck":
        hatch=np.maximum(np.abs(x-N*.51)-N*.28,np.abs(y-N*.48)-N*.32)
        tone-=14*(np.abs(hatch)<2.3)
        height-=1.8*(np.abs(hatch)<2.3)
        for cx in (47, N-47):
            for cy in (37, N-37):
                port=np.maximum(np.abs(x-cx)-18,np.abs(y-cy)-9)
                tone-=17*(port<0)
                tone+=25*(abs(port)<1.6)
                height-=2.2*(port<0)
    if name == "Tread":
        a, b = (x+y)%43, (x-y)%43
        diamond = ((a<4)&(b<22)) | ((b<4)&(a>=22))
        tone += 22*diamond
        height += 3.5*diamond
    if name == "Grille":
        holes = ((x%21<12)&(y%17<9))
        tone -= 34*holes
        height -= 3*holes
    if name == "Stripe":
        tone -= 96*((x+y)%150<68)
    if name == "Glass":
        tone += 16*np.exp(-((y-.21*N+.13*x)/38)**2)
    if name in ("Deck","Liner"):
        # Tire scrub and a polished transfer path stay on traffic panels.
        tracks = np.maximum(np.exp(-((x-115+.08*y)/22)**2), np.exp(-((x-335+.08*y)/21)**2))
        tone -= (11 if name=="Liner" else 8)*tracks*(.69+.31*cloud)
        if name=="Liner":
            # Fine mineral aggregate on the paved approach and dense rubber at
            # pod seals. Low contrast keeps long-distance mips neutral.
            tone=3.5*grain+3.8*cloud+.37*tone
            height=.28*grain+.12*height
    if name in ("Clay","Bone","Frame","Handling","Deck","Tread"):
        for _ in range(42 if name in ("Tread","Deck") else 13):
            xx, yy = rng.integers(0,N,2)
            length = rng.integers(10,86)
            scar = (abs(y-yy-(x-xx)*.21)<rng.uniform(.48,1.4)) & (x>xx) & (x<xx+length)
            wear |= scar & (grain>-.5)
    color = np.clip(np.array(rgb)[None,None,:]+tone[:,:,None],0,255)
    dust=np.zeros_like(height)
    if name in ("Clay","Shell","Handling","Frame"):
        # Chalky, sun-faded upper paint and ochre dust below folded seams.
        dust=np.clip(.34+.38*noise(7,18)+.21*streak,0,1)*np.exp(-((y-N*.84)/(.18*N))**2)
        chalk=np.clip(.18+.26*cloud+.13*streak,0,.43)*(1-y/N)
        color+=(np.array([153,136,116])-color)*chalk[:,:,None]*.52
        color+=(np.array([128,102,75])-color)*dust[:,:,None]*.48
    if name in ("Tread","Deck","Liner"):
        # Windblown mineral fines collect along joints; rubber and slid cargo
        # cut clean paths through the deposit at the principal wheel tracks.
        dust=np.clip(.53+noise(6,9)*.65,0,1)*np.exp(-edge/(N*.067))
        if name!="Tread":dust*=1-.75*tracks
        deposit=.21 if name=="Liner" else .26 if name=="Deck" else .47
        color+=(np.array([137,117,86])-color)*dust[:,:,None]*deposit
        if name=="Liner":
            color+=((grain>.66)*9-(grain<-.67)*6)[:,:,None]
    steel = np.clip(np.array([144,139,124])+tone[wear,None]*.45,0,255)
    exposure = .34 if name in ("Deck","Liner") else .72 if name=="Tread" else .88
    color[wear] = color[wear]*(1-exposure)+steel*exposure
    if name in ("Refinery","Security","MineID"):
        graphic = np.asarray(label(index)).astype(float)
        a = graphic[:,:,3:4]/255
        color = color*(1-a) + (graphic[:,:,:3]+tone[:,:,None]*.45)*a
    emissive = np.zeros_like(height)
    if name in ("Refinery","Security"):
        emissive = .76 * graphic[:,:,3]/255
    elif name == "Lamp":
        # One draw section for white, red, green, amber and blue surfaces.
        emissive = np.where(y<115,1.72+.14*np.cos(x*.16),0.)
        for a,b,paint,output in ((115,180,(235,53,29),2.25),(180,245,(95,219,147),1.73),
                                 (245,310,(233,149,51),1.58),(310,N,(55,78,97),0.)):
            band=(y>=a)&(y<b)
            color[band]=np.array(paint)+tone[band,None]
            emissive[band]=output
        rough=np.where(y>=310,.70,.31)
        metal=np.where(y>=310,.25,.08)
    dy, dx = np.gradient(height)
    normal = np.stack([-dx*.11, -dy*.11, np.ones_like(dx)], axis=-1)
    normal /= np.linalg.norm(normal,axis=-1,keepdims=True)
    ao = np.clip(.98-.21*seam-.06*dirt,0,1)
    packed = np.stack([ao, np.clip(rough+.05*cloud+.12*dust-.23*wear,0,1),
                       np.clip(metal+.51*wear-.14*dust,0,1), emissive/2.5], axis=-1)
    return [color, (normal*.5+.5)*255, packed*255]


def main():
    OUT.mkdir(exist_ok=True,parents=True)
    sheets = [Image.new(mode,(CELL*4,CELL*4)) for mode in ("RGB","RGB","RGBA")]
    for i, args in enumerate(FINISHES):
        for sheet, tile in zip(sheets,bake(i,*args)):
            # Contrast around pale stencilling can overshoot display white.
            # Saturate before quantization so a bright letter cannot wrap to black.
            pixels = np.clip(tile,0,255).astype(np.uint8)
            padded = np.pad(pixels,((PAD,PAD),(PAD,PAD),(0,0)),mode="edge")
            sheet.paste(Image.fromarray(padded),((i%4)*CELL,(i//4)*CELL))
    for name, sheet in zip(("Color","Normal","Masks"),sheets):
        sheet.save(OUT/f"T_Freight_{name}.png",optimize=True)
    # A repeatable, wrapping 2.8 m material-detail map. The large trim cells
    # carry assembly wear; this layer retains grit at walking distance.
    rng=np.random.default_rng(9247)
    a=rng.normal(0,1,(512,512))
    small=(a+np.roll(a,1,0)+np.roll(a,1,1)) / 3
    buff=sum(np.roll(small,i,0) for i in range(-9,10))/19
    grain=np.clip(128+25*small+49*buff+8*a,0,255).astype(np.uint8)
    Image.fromarray(grain).save(OUT/"T_Freight_Detail.png",optimize=True)
    # Ground contact is projected only at nearby stations. This mask follows
    # the terrain underneath the jacks, independently of the level cabin.
    y,x=np.mgrid[-1:1:512j,-1:1:512j]
    def layer(n):
        field=Image.fromarray(rng.integers(0,256,(n,n),dtype=np.uint8))
        return np.asarray(field.resize((512,512),Image.Resampling.BICUBIC))/255.-.5
    fines,marks=layer(154),layer(19)
    edge=(abs(x)**4+abs(y)**4)**.25
    gradient=np.clip((.94-edge+.116*marks+.072*fines)/.48,0,1)
    pressure=gradient**2*(3.-2.*gradient)
    grime=pressure*(.73+.093*marks+.104*fines+.065*layer(512))
    Image.fromarray(np.round(np.clip(grime,0,1)*255).astype(np.uint8)).save(OUT/"T_Freight_Contact.png")


if __name__ == "__main__":
    main()
