"""Compare two UnrealPak -List logs against pre- and post-production Unreal asset registries."""
from pathlib import Path
import re,json,sys
review=Path(__file__).resolve().parents[2]/'Build/ArtReview'
def audit(label,registry):
    packages=json.loads((review/registry).read_text(encoding='utf-8'))['packages']
    text=(review/(label+'Pak.log')).read_text(encoding='utf-8-sig',errors='replace')
    files={}
    for key,ext,sha in re.findall(r'"StarProject/Content/(Survey/[^"]+?)\.(umap|uasset|uexp|ubulk)"[^\n]+?sha1: ([0-9a-fA-F]+)',text):
        files.setdefault('/Game/'+key,{})[ext]=sha
    assert len(files)>500,len(files)
    missing=sorted(set(packages)-set(files))
    meshes=[k for k,t in packages.items() if t in ('StaticMesh','SkeletalMesh')]
    result={'total':len(packages),'stored':len(set(packages)&set(files)),'missing':missing,'meshes':len(meshes),
        'missing_meshes':[k for k in meshes if k not in files]}
    print(label,len(meshes),'mesh assets,',len(result['missing_meshes']),'missing,',len(missing),'total packages omitted')
    return result,files
original,old=audit('Original','registry.before.json')
if '--baseline' in sys.argv:sys.exit(0)
final,new=audit('Delivery','registry.json')
lost=sorted(set(old)-set(new))
added=sorted(set(new)-set(old))
different=sorted(k for k in set(old)&set(new) if old[k]!=new[k])
summary=dict(before=original,after=final,lost=lost,added=added,cooked_hash_changes=different)
(review/'CookAudit.json').write_text(json.dumps(summary,indent=2),encoding='utf-8')
print('New cooked packages',len(added),'lost',len(lost),'differing hashes',len(different))
reserved=set(original['missing'])
retired={'/Game/Survey/Geology/Quarry04/QuarryBasalt_AO':'/Game/Survey/Geology/Quarry04/Quarry_FissureAO'}
required=set(final['missing'])-reserved-{k for k,v in retired.items() if v in new}
if required or set(final['missing_meshes'])-set(original['missing_meshes']):
    print('Check missing packages:',sorted(required))
    sys.exit(1)
