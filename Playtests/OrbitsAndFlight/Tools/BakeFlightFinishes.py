"""Bake tileable albedo variation and DirectX normal maps from the launch material reference."""
import math
from pathlib import Path
import numpy as np
from PIL import Image,ImageFilter

ROOT=Path(__file__).resolve().parents[1]
source=ROOT/"ArtSource/ReferencePlates/Ship/material-atlas.png"
out=ROOT/"ArtSource/SurveyCraft/Finishes"
def bake(source,out,swatches):
    out.mkdir(parents=True,exist_ok=True)
    with Image.open(source) as atlas:
        w,h=atlas.size
        for name,i,j,amount in swatches:
            patch=atlas.crop((i*w//2+12,j*h//2+12,(i+1)*w//2-12,(j+1)*h//2-12))
            patch=patch.convert("RGB").resize((512,512),Image.Resampling.LANCZOS)
            rgb=np.asarray(patch,dtype=float)/255.
            # Periodic continuation: each border shares its mean with the opposite border, locally feathered.
            for axis in (0,1):
                sl=np.swapaxes(rgb,axis,0)
                delta=(sl[0]-sl[-1])*.5
                for t in range(23):
                    weight=.5+.5*math.cos(math.pi*t/23)
                    sl[t]-=delta*weight;sl[-1-t]+=delta*weight
            lum=rgb@np.array([.25,.60,.15])
            variation=np.clip(rgb/np.mean(rgb,axis=(0,1)),.37,1.76)
            diffuse=np.uint8(np.clip(variation*.50,0,1)*255)
            Image.fromarray(diffuse).save(out/("T_"+name+"Grain.png"),optimize=True)
            dx=(np.roll(lum,-1,axis=1)-np.roll(lum,1,axis=1))
            dy=(np.roll(lum,-1,axis=0)-np.roll(lum,1,axis=0))
            n=np.stack((-dx*amount*5,dy*amount*5,np.ones_like(dx)),axis=-1)
            n/=np.linalg.norm(n,axis=2,keepdims=True)
            Image.fromarray(np.uint8(np.clip(n*.5+.5,0,1)*255)).save(out/("T_"+name+"Normal.png"),optimize=True)
if __name__=="__main__":
    bake(source,out,[("Enamel",0,0,.20),("Ceramic",1,0,.32),("Aramid",0,1,.77),("Alloy",1,1,.17)])
    bake(ROOT/"ArtSource/ReferencePlates/Worlds/field-geology-atlas.png",ROOT/"ArtSource/WorldKits/Finishes",
         [("Basalt",0,0,.67),("Ore",1,0,.62),("Glacial",0,1,.28),("Lava",1,1,.78)])

