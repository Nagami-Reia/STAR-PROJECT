"""Calibrate engine-facing mask channels while preserving the original scans."""
from pathlib import Path
import json
import numpy as np
from PIL import Image
root=Path(__file__).resolve().parent
means={}
for name,spec in json.loads((root/'Scans.json').read_text()).items():
    rgb=np.array(Image.open(root/spec['maps']['ORM']['file']).convert('RGB'))
    rough=rgb[:,:,1].astype('float32')
    gain=max(1.,12./max(rough.std(),1.))
    rgb[:,:,1]=np.clip(np.rint((rough-rough.mean())*gain+rough.mean()),0,255).astype('uint8')
    threshold=67 if name=='Alloy' else 127
    rgb[:,:,2]=np.where(rgb[:,:,2]>threshold,255,0)
    Image.fromarray(rgb).save(root/name/('T_'+name+'_CalibratedORM.png'),optimize=True)
    colour=np.asarray(Image.open(root/spec['maps']['Color']['file']).convert('RGB').resize((256,256)),dtype=np.float32)/255
    linear=np.where(colour<=.04045,colour/12.92,((colour+.055)/1.055)**2.4)
    means[name]=float((linear@np.array([.2126,.7152,.0722])).mean())
(root/'ScanLuminance.json').write_text(json.dumps(means,indent=2))
