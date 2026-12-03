"""Build eye and lash optical maps at the same UVs as the authored colour and coverage."""
from pathlib import Path
import json
import numpy as np
from PIL import Image
root=Path(__file__).resolve().parent
out=root/'Optics'
out.mkdir(exist_ok=True)
def pack(label,z,rough):
    gy,gx=np.gradient(z)
    n=np.stack((-gx,gy,np.ones_like(z)),2)
    n/=np.linalg.norm(n,axis=2,keepdims=True)
    Image.fromarray(np.rint((n+1)*127.5).astype('uint8')).save(out/('T_'+label+'_Normal.png'))
    Image.fromarray(np.rint(np.stack([np.ones_like(z),np.clip(rough,0,1),np.zeros_like(z)],2)*255).astype('uint8')).save(out/('T_'+label+'_ORM.png'))
for p in root.glob('*/T_Staff*Eye.png'):
    c=np.asarray(Image.open(p).convert('RGB'),dtype=np.float32)/255
    l=c@np.array([.21,.72,.07],dtype=np.float32)
    p10,p90=np.percentile(l,(10,90))
    v=np.clip((l-p10)/max(.05,p90-p10),0,1)
    pack(p.stem[2:],v*.13,.08+v*.15)
a=np.asarray(Image.open(root/'Finishes/T_StaffLashCoverage.png').convert('L'),dtype=np.float32)/255
Image.fromarray(np.rint(np.stack([36+19*a,31+15*a,28+11*a],2)).astype('uint8')).save(out/'T_StaffLash_Color.png')
pack('StaffLash',.38*a,.53+.31*a)
