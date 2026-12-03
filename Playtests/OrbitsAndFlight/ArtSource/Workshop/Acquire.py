"""Fetch the licensed survey workshop scans in native scale and record their fingerprints."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import hashlib
import json
import requests

ROOT=Path(__file__).resolve().parent
SETS={'Paint':'blue_metal_plate','Alloy':'metal_plate','Concrete':'hangar_concrete_floor','Rubber':'rubber_tiles','Cloth':'denim_fabric','Oxide':'rusty_metal_02','BenchVice':'bench_vice_01','Spanner':'adjustable_wrench','Hammer':'cross_pein_hammer'}
PROPS={'BenchVice','Spanner','Hammer'}
HEAD={'User-Agent':'STARPROJECT local art authoring/1.0'}
def fetch(key, slug):
    def get(url):
        for attempt in range(3):
            try:
                r=requests.get(url, headers=HEAD, timeout=90)
                r.raise_for_status()
                return r
            except requests.RequestException:
                if attempt==2: raise
    files=get('https://api.polyhaven.com/files/'+slug).json()
    info=get('https://api.polyhaven.com/info/'+slug).json()
    dest=ROOT/key
    dest.mkdir(exist_ok=True)
    result={'source':'https://polyhaven.com/a/'+slug,'license':'CC0-1.0','authors':info.get('authors'),'dimensions_mm':info['dimensions'],'maps':{}}
    def save(channel, item):
        ext=Path(item['url']).suffix
        path=dest/((key if channel=='FBX' else 'T_'+key+'_'+channel)+ext)
        if not path.exists() or hashlib.md5(path.read_bytes()).hexdigest()!=item['md5']:
            data=get(item['url']).content
            if hashlib.md5(data).hexdigest()!=item['md5']: raise RuntimeError('Checksum '+str(path))
            path.write_bytes(data)
        result['maps'][channel]={'file':str(path.relative_to(ROOT).as_posix()),'md5':item['md5'],'url':item['url']}
    for channel, kind,fmt in [('Color','Diffuse','jpg'),('Normal','nor_dx','png'),('ORM','arm','png')]:
        save(channel,files[kind]['1k' if key in PROPS else '2k'][fmt])
    if key in PROPS:
        save('FBX',files['fbx']['1k']['fbx'])
    return key,result
with ThreadPoolExecutor(max_workers=5) as pool:
    results=dict(pool.map(lambda p:fetch(*p),SETS.items()))
(ROOT/'Scans.json').write_text(json.dumps(results,indent=2)+'\n',encoding='utf-8')
