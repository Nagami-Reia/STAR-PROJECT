"""Make a route-by-route Windows capture and timing report. Supporting files stay beside their PNG/JPEG or MP4."""
from pathlib import Path
from collections import defaultdict
import argparse
import csv
import hashlib
import json
import os
import re
import subprocess
import statistics
import math

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'Build/Fieldwork'
DATA = OUT / 'Evidence'

def rows(path):
    with path.open(encoding='utf-8-sig', newline='') as f:
        return list(csv.DictReader(f))

def emit(path, names, records):
    with path.open('w',encoding='utf-8-sig',newline='') as f:
        w=csv.writer(f)
        w.writerow(names)
        w.writerows(records)

def sha(path):
    h=hashlib.sha256()
    with path.open('rb') as f:
        for block in iter(lambda:f.read(262144),b''):
            h.update(block)
    return h.hexdigest()

def init(source):
    from openpyxl import load_workbook
    book=load_workbook(source,read_only=True,data_only=True)
    tasks,assets,routes=[[list(r[1:]) for r in list(sheet.values)[5:]] for sheet in book]
    book.close()
    assert (len(tasks),len(assets),len(routes))==(123,176,18)
    assert len(set(t[0] for t in tasks))==123
    route_map=defaultdict(list)
    for ident,name,action,standard,links in routes:
        for t in re.findall('[A-Z][0-9][0-9]',links or ''):
            route_map[t].append(ident)
    emit(OUT/'Routes.csv',('route','name','action','standard','tasks'),routes)
    source_art=rows(ROOT/'Build/Refit/ArtCoverage.csv')
    art={r['原序号']:r for r in source_art if r['原序号'].isdigit()}
    additions={r['引擎路径'].split('/')[-1]:r for r in source_art if not r['原序号'].isdigit()}
    table=[]
    related=defaultdict(list)
    for ident,group,name,path,focus,links,old,verified in assets:
        a=art[ident] if ident.isdigit() else additions[path]
        package=a['引擎路径']
        if package:
            assert path==package.split('/')[-1],(ident,path,package)
        for t in re.findall('[A-Z][0-9][0-9]',focus+' '+(links or '')):
            related[t].append(ident)
        table.append((ident,group,name,package,focus,links,old,verified))
    emit(OUT/'Assets.csv',('number','discipline','name','package','main','related','prior','original_check'),table)
    tfile=OUT/'Tasks.csv'
    previous={r['id']:r for r in rows(tfile)} if tfile.exists() else {}
    columns=('id','priority','area','basis','subject','asset_numbers','routes','evidence_before','action','verification','status')
    table=[]
    for ident,priority,area,basis,name,detail,accept,prior in tasks:
        entry=previous.get(ident,{})
        table.append([ident,priority,area,basis,name,' '.join(related[ident]),entry.get('routes',' '.join(route_map[ident])),
                      entry.get('evidence_before',''),entry.get('action',''),entry.get('verification',''),entry.get('status','待复核')])
    emit(tfile,columns,table)
    print('Tasks',len(table),'assets',len(assets),'routes',len(routes),'linked',len(related))

def quantile(values,q):
    a=sorted(values)
    t=(len(a)-1)*q
    lo,hi=math.floor(t),math.ceil(t)
    return a[lo]+(a[hi]-a[lo])*(t-lo)

def settings(path):
    return dict(s.split('=',1) for s in (path/'settings.txt').read_text().splitlines() if '=' in s)

def metrics(path):
    poses=rows(path/'poses.csv')
    frames=rows(path/'frames.csv')
    grouped=defaultdict(lambda:defaultdict(list))
    for item in frames:
        for k in (item['view'],item['view'][:2],'all'):
            grouped[k][item['phase']].append(item)
    assert len(poses)==len(grouped['all']['move'])
    fields=['route','samples','median_ms','p95_ms','p99_ms','max_ms','vram_peak_mib','budget_low_mib',
            'stream_peak_mib','nonstream_peak_mib','max_pending','median_draw_calls','median_triangles',
            'over_33ms','cut_max_ms','cut_vram_peak_mib','cut_pending','worst_view','worst_frame']
    result=[]
    for label,data in sorted(grouped.items()):
        def values(field,section='move'):
            return [float(a[field]) for a in data[section]]
        t=values('ms')
        assert min(t)>0 and max(values('vram_mib'))>0
        high=max(data['move'],key=lambda a:float(a['ms']))
        result.append([label,len(t),*[round(quantile(t,q),3) for q in (.5,.95,.99,1.)],max(values('vram_mib')),
                  min(values('budget_mib')),max(values('streaming_mib')),max(values('non_streaming_mib')),
                  max(values('wanted')),int(statistics.median(values('draws'))),int(statistics.median(values('triangles'))),
                  sum(a>33.3333 for a in t),max(values('ms','cut')),max(values('vram_mib','cut')),
                  max(values('wanted','cut')),high['view'],high['frame']])
    emit(path/'times.csv',fields,result)
    print(result[-1])

def film(path):
    frames=defaultdict(list)
    for row in rows(path/'poses.csv'):
        frames[row['view']].append(row)
    files={f.stem for f in path.glob('*.mp4')}
    assert files==set(frames)=={f.stem for f in path.glob('*.jpg')}
    items=[]
    for key,poses in sorted(frames.items()):
        movie=path/(key+'.mp4')
        info=json.loads(subprocess.check_output(['ffprobe','-v','error','-select_streams','v:0','-show_entries','stream=width,height,nb_frames,duration,r_frame_rate','-of','json',str(movie)]))['streams'][0]
        assert int(info['nb_frames'])==len(poses) and info['r_frame_rate']=='24/1',key
        assert f"{info['width']}x{info['height']}"==settings(path)['size']
        assert float(poses[len(poses)//2]['t'])==.5
        items.append([key,len(poses),info['duration'],movie.stat().st_size,sha(movie),sha(movie.with_suffix('.jpg'))])
    emit(path/'videos.csv',('view','frames','seconds','bytes','sha256_movie','sha256_still'),items)
    print(len(items),'clips',sum(len(p) for p in frames.values()),'frames')

def compare(source,target):
    a,b=DATA/source,DATA/target
    for group in ('Time','Film'):
        before,after=a/group,b/group
        settings0,settings1=settings(before),settings(after)
        print(group,'settings delta',[(key,v,settings1.get(key)) for key,v in settings0.items() if v!=settings1.get(key)])
        p,q=rows(before/'poses.csv'),rows(after/'poses.csv')
        assert len(p)==len(q)
        deviations=defaultdict(lambda:defaultdict(float))
        for left,right in zip(p,q):
            assert (left['view'],left['t'])==(right['view'],right['t'])
            for key in left:
                if key=='view':continue
                amount=abs(float(left[key])-float(right[key]))
                if key in ('yaw','pitch','roll'):amount=min(amount,abs(360.-amount))
                m=deviations[left['view']]
                m[key]=max(m[key],amount)
        keys=[k for k in p[0] if k not in ('route','view','t')]
        emit(OUT/(group+'-alignment.csv'),['view']+keys,[[name]+[round(delta[k],6) for k in keys] for name,delta in sorted(deviations.items())])
        print(group,'Max deviation',[(k,round(max(v[k] for v in deviations.values()),6)) for k in keys if max(v[k] for v in deviations.values())>1e-4])
    old={r['route']:r for r in rows(a/'Time/times.csv')}
    fresh={r['route']:r for r in rows(b/'Time/times.csv')}
    fields=('median_ms','p95_ms','p99_ms','max_ms','vram_peak_mib','stream_peak_mib','cut_max_ms','cut_vram_peak_mib','max_pending','median_draw_calls','median_triangles')
    result=[]
    for label in old:
        if '-' in label:continue
        line=[label,old[label]['samples'],fresh[label]['samples']]
        for k in fields:
            value=float(old[label][k])
            revised=float(fresh[label][k])
            line.extend((value,revised,round(revised-value,3)))
        result.append(line)
    emit(OUT/'Performance.csv',['route','before_n','after_n']+[step+'_'+k for k in fields for step in ('before','after','delta')],result)

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('--init',type=Path)
    p.add_argument('--time',type=Path)
    p.add_argument('--film',type=Path)
    p.add_argument('--compare',nargs=2)
    a=p.parse_args()
    if a.init:init(a.init)
    if a.time:metrics(a.time)
    if a.film:film(a.film)
    if a.compare:compare(*a.compare)
