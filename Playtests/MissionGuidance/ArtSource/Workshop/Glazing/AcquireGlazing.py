"""Use a photographed smear to calibrate the colour, roughness and relief of laminated building glass."""
from pathlib import Path
import io,hashlib,json,zipfile
import requests
import numpy as np
from PIL import Image
root=Path(__file__).resolve().parent
id='SurfaceImperfections003'
response=requests.get('https://ambientcg.com/api/v2/full_json',params={'category':'Surface Imperfections','include':'downloadData,tagData','limit':50},timeout=45)
response.raise_for_status()
asset=next(d for d in response.json()['foundAssets'] if d['assetId']==id)
downloads=asset['downloadFolders']['default']['downloadFiletypeCategories']['zip']['downloads']
item=next(i for i in downloads if i['attribute']=='1K-PNG')
response=requests.get(item['downloadLink'],timeout=80)
response.raise_for_status()
if len(response.content)!=item['size']:raise IOError('Incomplete source archive')
with zipfile.ZipFile(io.BytesIO(response.content)) as z:
    originals={}
    for ch in ('NormalDX','Color','Opacity'):
        file=next(n for n in z.namelist() if n.endswith('_'+ch+'.png'))
        raw=z.read(file);originals[ch]=hashlib.sha256(raw).hexdigest()
        if ch=='NormalDX':(root/'T_Glazing_Normal.png').write_bytes(raw)
        if ch=='Opacity':mask=np.asarray(Image.open(io.BytesIO(raw)).convert('L'),dtype=np.float32)/255
        if ch=='Color':color=np.asarray(Image.open(io.BytesIO(raw)).convert('RGB'),dtype=np.float32)
low,high=np.percentile(mask,(1,99))
smear=np.clip((mask-low)/max(.02,high-low),0,1)
colour=np.clip(138+(color-color.mean())*.065+smear[:,:,None]*5,0,255).astype('uint8')
rough=np.clip(.20+(smear-smear.mean())*.05/max(smear.std(),.01),.065,.47)
Image.fromarray(colour).save(root/'T_Glazing_Color.png')
Image.fromarray(np.stack([np.full_like(rough,255),rough*255,np.zeros_like(rough)],2).astype('uint8')).save(root/'T_Glazing_ORM.png')
(root/'Source.json').write_text(json.dumps({'asset':id,'method':asset['creationMethodName'],'source':'https://ambientcg.com/view?id='+id,'license':'CC0-1.0','zip_sha256':hashlib.sha256(response.content).hexdigest(),'original_map_sha256':originals,'tile_m':.8,'author':'ambientCG','roughness_sd':float(rough.std()),'linear_luma':float(np.mean(((colour/255+.055)/1.055)**2.4))},indent=2))
