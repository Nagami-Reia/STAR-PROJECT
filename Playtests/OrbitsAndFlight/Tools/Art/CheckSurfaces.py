"""Read-only tests of generated UV-space surface channels before Unreal compression."""
import json
from pathlib import Path
from PIL import Image
import numpy as np
root=Path(__file__).resolve().parents[2]
review=root/'Build/ArtReview'
table={}
def read(name,size):
    with Image.open(name) as im:
        assert im.size==size,(name,im.size)
        return np.asarray(im)
def normal(name,size):
    data=read(name,size)
    error=0.
    for row in range(0,size[1],128):
        values=data[row:row+128,:,:3].astype(np.float32)/127.5-1.
        assert np.all(values[:,:,2]>0.),name
        error=max(error,float(np.max(abs(np.linalg.norm(values,axis=2)-1))))
    assert error<.008,error
    return round(error,6)
for area,size in [('Hull',(4096,2048)),('Wing',(4096,1024)),('Twill',(1024,1024)),
                  ('Webbing',(1024,1024)),('Drawn',(1024,1024))]:
    pattern='Drawn/T_Drawn_' if area=='Drawn' else 'Maps/T_FS_'+area
    def file(key):return review/(pattern+key+'.png')
    info=table[area]={'size':size,'normal_max_error':normal(file('Normal'),size)}
    fabric=area in ('Twill','Webbing')
    pigment=read(file('Grain' if fabric else 'Color'),size)
    assert np.ptp(pigment)>16,area
    if fabric:continue
    packed=read(file('ORM'),size)
    info['roughness_5_50_95']=np.round(np.percentile(packed[:,:,1],[5,50,95])/255.,4).tolist()
    info['mean_metal']=round(float(np.mean(packed[:,:,2]))/255,5)
    assert np.ptp(packed[:,:,1])>32
    if area=='Drawn':assert packed[:,:,2].min()==255 and packed[:,:,0].min()==255
    else:
        assert .0001<info['mean_metal']<.05 and packed[:,:,2].max()>230
        assert np.ptp(packed[:,:,0])>32
ao=read(root/'ArtSource/FieldService/Quarry_FissureAO.png',(2048,2048))
assert np.ptp(ao)>100
table['Quarry_AO']={'range':[int(ao.min()),int(ao.max())]}
(review/'SurfaceChecks.json').write_text(json.dumps(table,indent=2),encoding='utf-8')
print('SURFACES_OK',table)
