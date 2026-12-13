"""Audit the Development game automation logs and capture set. Run after packaged tests."""
from pathlib import Path
import json, re, struct, sys
from collections import Counter
root=Path(__file__).resolve().parents[2]
review=root/'Build/ArtReview'
baseline=json.loads((review/'registry.before.json').read_text(encoding='utf-8'))
final=json.loads((review/'registry.json').read_text(encoding='utf-8'))
errors=[]
def check(ok,msg):
    if not ok:errors.append(msg)
check(not set(baseline['meshes'])-set(final['meshes']),'missing original mesh')
for key,d in final['meshes'].items():
    if not d['slots'] or not all(m for _,m in d['slots']):errors.append('unbound material: '+key)
    if key in baseline['meshes']:
        old=baseline['meshes'][key]
        check(d['class']==old['class'],'mesh class: '+key)
        check(sorted(n for _,n in d['slots'])==sorted(n for _,n in old['slots']),'slot reassignment: '+key)
    else:
        check(len(d['triangles'])==3 and min(d['triangles'])>0 and d['uv']>=1,'new mesh LOD/UV: '+key)
    if key.endswith('/QuarryBasalt'):check(d['uv']>=2 and d['triangles'][0]>40000,'quarry geometry')
stats={'meshes':len(final['meshes']),'assets':dict(Counter(final['packages'].values()))}
def readlog(folder):
    log=(review/folder/'Run.log').read_text(encoding='utf-8-sig',errors='replace')
    results=re.findall(r'Test Completed\. Result=\{(.*?)\} Name=\{.*?\} Path=\{([^}]+)\}',log)
    check(bool(results),folder+' missing test results')
    check('TestExit: Automation Test Queue Empty' in log,folder+' unfinished')
    problems=[row for row in log.splitlines() if re.search(r'Failed to compile Material|Failed to load .*/Game/Survey/|Can.t find file .*/Game/Survey/|Fatal error:|LogAutomationController: Error:',row)]
    for msg in problems:errors.append(folder+' '+msg)
    for status,name in results:
        if status!='Success': errors.append(f'{folder} {name} {status}')
    stats[folder]={'tests':dict((name,status) for status,name in results),
                   'vsm_warnings':sum('LogRenderer: Warning: [VSM]' in row for row in log.splitlines())}
    print(folder,len(results),dict(Counter(s for s,_ in results)),len(problems),'errors',stats[folder]['vsm_warnings'],'VSM warnings')
def compare(folder,source,extra):
    readlog(folder)
    files={p.name for p in (review/folder).glob('*.png')}
    expected={p.name for p in (review/source).glob('*.png')}|set(extra)
    check(bool(expected) and expected==files,folder+' missing/extra frames '+str(expected^files))
    for p in sorted((review/folder).glob('*.png')):
        with p.open('rb') as f:
            hdr=f.read(24)
        check(hdr.startswith(b'\x89PNG') and struct.unpack('>II',hdr[16:24])==(1280,720) and p.stat().st_size>4096,'invalid capture: '+p.name)
    stats[folder]['screens']=sorted(files)
    print(folder,len(files),'captures')
if '--assets' not in sys.argv:
    readlog('Acceptance')
    compare('CraftFinal','Original',[])
    compare('RouteFinal','RouteBase',['Quarry-bore.png','Quarry-joints.png']+
        [city+'-'+site+'.png' for city in ('Redbank','Coldstep','Ashgate') for site in ('bays','service')])
stats['issues']=errors
(review/('AssetCheck.json' if '--assets' in sys.argv else 'Review.json')).write_text(json.dumps(stats,indent=2),encoding='utf-8')
print(stats['meshes'],'meshes,',len(errors),'issues')
for e in errors[:12]: print(e)
if errors:sys.exit(1)
