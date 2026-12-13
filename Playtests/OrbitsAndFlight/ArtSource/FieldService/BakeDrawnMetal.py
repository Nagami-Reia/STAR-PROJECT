"""Physical brushed stock. The longitudinal grooves tile every 0.48 m on both axes."""
from pathlib import Path
import numpy as np
from scipy.ndimage import gaussian_filter
from PIL import Image
out=Path(__file__).resolve().parents[2]/'Build/ArtReview/Drawn'
out.mkdir(parents=True,exist_ok=True)
rng=np.random.default_rng(19281)
size=1024
def field(radius):
    a=gaussian_filter(rng.normal(size=(size,size)).astype(np.float32),radius,mode='wrap')
    return a/max(1.e-6,a.std())
def encode(suffix,layers):
    data=np.stack(np.broadcast_arrays(*layers),axis=-1)
    pixels=np.rint(np.clip(data,0,1)*255).astype(np.uint8)
    Image.fromarray(pixels).save(out/('T_Drawn_'+suffix+'.png'),compress_level=3)
streak=field((.56,28.))
swage=field((4.,74.))
abrasive=field((.44,4.))
brush=field((.36,136.))
cloud=field((35.,35.))
# Tool paths are visible primarily in grazing gloss, not dark stains.
grain=streak*.009+swage*.005+abrasive*.004+cloud*.006
val=.665+grain
encode('Color',[val,val+.003,val+.009])
depth=.0000045*streak+.0000037*brush+.0000025*abrasive+.0000034*swage
x,y=[(np.roll(depth,1,k)-np.roll(depth,-1,k))*(size/.96) for k in (1,0)]
norm=np.sqrt(x*x+y*y+1.)
encode('Normal',[.5+.5*x/norm,.5+.5*y/norm,.5+.5/norm])
rough=.493+.046*streak+.029*swage+.035*abrasive+.019*brush+.034*cloud
encode('ORM',[1.,rough,1.])
print('Drawn alloy',size,rough.min(),rough.max(),np.mean(val))
