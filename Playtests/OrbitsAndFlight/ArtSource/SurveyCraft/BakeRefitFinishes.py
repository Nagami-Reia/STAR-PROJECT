"""Bake the ship's photographic material swatches into colour, tangent normals and roughness."""
from pathlib import Path
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter

source=Path(__file__).resolve().parents[1]/"ReferencePlates/Ship/refit-material-swatches.png"
out=Path(__file__).resolve().parent/"Finishes"
image=Image.open(source).convert("RGB")
w,h=image.size
def tile(ix,iy):
    return image.crop((ix*w//2+3,iy*h//2+3,(ix+1)*w//2-3,(iy+1)*h//2-3)).resize((512,512),Image.Resampling.LANCZOS)
def save(name,x):
    Image.fromarray(np.uint8(np.clip(x*255.,0,255))).save(out/("T_Refit"+name+".png"),optimize=True)
for name,ix,iy,rough,relief in (("Canvas",0,0,.84,1.9),("Enamel",1,0,.53,.46),("Thermal",0,1,.44,1.05)):
    a=np.asarray(tile(ix,iy),dtype=float)/255.
    y=a@np.array([.22,.70,.08]);detail=y-gaussian_filter(y,3.,mode="wrap")
    if name=="Thermal":
        a=(.48*a+.52*y[:,:,None])*.82
    gx=(np.roll(y,-1,axis=1)-np.roll(y,1,axis=1))*.5
    gy=(np.roll(y,-1,axis=0)-np.roll(y,1,axis=0))*.5
    normals=np.stack((-gx*relief,gy*relief,np.ones_like(y)),axis=-1)
    normals/=np.linalg.norm(normals,axis=-1,keepdims=True)
    save(name,a);save(name+"Normal",.5+.5*normals)
    wear=np.maximum(0.,np.median(y)-y)
    save(name+"Rough",np.clip(rough+.26*wear-detail*.70,.18,.96))
wear=np.asarray(tile(1,1).convert("L"),dtype=float)/255.
save("GlassWear",np.clip((wear-.023)*6.5,0.,1.))

aisle=Image.open(source.with_name("crew-compartment-refit.png")).convert("L")
quad=(744,455,773,644,939,644,822,455)
cast=aisle.transform((512,512),Image.Transform.QUAD,quad,Image.Resampling.BICUBIC)
height=np.asarray(cast,dtype=float)/255.
height-=gaussian_filter(height,15.,mode="wrap")
gx=(np.roll(height,-1,axis=1)-np.roll(height,1,axis=1))*.5
gy=(np.roll(height,-1,axis=0)-np.roll(height,1,axis=0))*.5
normal=np.stack((-gx*1.6,gy*1.6,np.ones_like(gx)),axis=-1)
normal/=np.linalg.norm(normal,axis=-1,keepdims=True)
save("Tread",np.array([.235,.224,.199])*(1.+np.clip(height*3.6,-.48,.42)[:,:,None]))
save("TreadNormal",normal*.5+.5)
save("TreadRough",np.clip(.68-height*.58,.42,.86))

