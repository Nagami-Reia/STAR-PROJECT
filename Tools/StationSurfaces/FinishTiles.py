"""One linear RGBA tile per fabrication process. Coverage is in centimetres."""
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw

OUT = Path(__file__).with_name("FinishTiles")
OUT.mkdir(exist_ok=True)
N = 512

def field(rng, cells):
    grid = rng.standard_normal((cells, cells))
    t = np.arange(N)*cells/N
    i = t.astype(int)
    f = t-i
    f = f*f*(3-2*f)
    rows = grid[:,i]*(1-f)+grid[:,(i+1)%cells]*f
    return rows[i]*(1-f[:,None])+rows[(i+1)%cells]*f[:,None]

def packed(name, gain, height, rough):
    dx = (np.roll(height,1,axis=1)-np.roll(height,-1,axis=1))*.5
    dy = (np.roll(height,1,axis=0)-np.roll(height,-1,axis=0))*.5
    length = np.sqrt(1+dx*dx+dy*dy)
    rgba = np.stack((gain,.5+.5*dx/length,.5+.5*dy/length,rough),axis=-1)
    Image.fromarray(np.uint8(np.clip(rgba,0,1)*255+.5)).save(OUT/(name+".png"))

# 64 cm per tile. Irregular fractured aggregate 2–8 mm across. Wrap whole
# polygons at tile boundaries before generating normals and mipmaps.
rng = np.random.default_rng(23951)
chips = Image.new("L",(N,N),143)
d = ImageDraw.Draw(chips)
for _ in range(13500):
    centre = rng.uniform(0,N,2)
    r = rng.uniform(.9,3.4)
    a = np.sort(rng.uniform(0,2*np.pi,5))
    poly = np.stack((np.cos(a)*r,np.sin(a)*r*rng.uniform(.62,1.1)),axis=1)+centre
    tone = int(rng.choice([85,115,158,181,210],p=[.11,.17,.24,.31,.17]))
    offsets = [(0,0)]
    if poly.min()<0 or poly.max()>=N:
        offsets=[(x,y) for x in (-N,0,N) for y in (-N,0,N)]
    for shift in offsets:
        d.polygon([tuple(p) for p in (poly+shift).astype(int)],fill=tone)
chip = np.asarray(chips)/255
fine = field(rng,198)
cloud = field(rng,7)
packed("Aggregate",chip+.013*cloud,.14*chip+.022*fine,.63-.12*chip+.018*cloud)
# A brushed strip runs along U. This tile covers 24 cm and is mip-filtered.
brush = .55*rng.normal(size=(N,1))+.22*field(rng,155)+.15*field(rng,17)
packed("Brushed",.69+.070*brush,.24*brush,.385+.085*brush)
orange = field(rng,124)*.65+field(rng,226)*.35
packed("Coating",.78+.012*orange+.012*cloud,.125*orange,.47+.046*orange)
stone = .5*field(rng,58)+.32*field(rng,157)+.18*cloud
packed("Mineral",.71+.105*stone,.38*stone,.73+.058*stone)
# Shared 32 cm construction strip. Horizontal coordinate is distance from a
# folded/jointed edge; vertical variation describes trapped dirt along it.
y,x=np.mgrid[0:N,0:N]
dist=np.minimum(x,N-x)/N*32.
dust=np.exp(-dist/1.10)*(.64+.12*field(rng,9)+.07*field(rng,41))
lip=np.exp(-((dist-.67)/.23)**2)
joint=np.exp(-(dist/.32)**2)
packed("Rebate",.82-.52*joint-.13*dust+.08*lip,1.3*lip-1.9*joint,.42+.34*dust)
