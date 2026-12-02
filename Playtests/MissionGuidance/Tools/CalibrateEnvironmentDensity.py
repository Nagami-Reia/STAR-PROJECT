"""Set texture mip limits from real-world scan spans before cooking for Windows."""
from pathlib import Path
import json,math
import unreal as u
ROOT=Path(__file__).resolve().parents[1]
def load(path):return json.loads(path.read_text())
props={'BenchVice':512,'Hammer':256,'Spanner':256}
widths={}
for name,r in load(ROOT/'ArtSource/Workshop/Scans.json').items():
    w=props.get(name,min(2048,2**round(math.log2(max(.01,r['dimensions_mm'][0]/1000)*1024))))
    for suffix in ('Color','Normal','CalibratedORM'):widths['/Game/Survey/Workshop/Finishes/T_'+name+'_'+suffix]=w
for key,r in load(ROOT/'ArtSource/Architecture/Finishes.json').items():
    for m in r['maps'].values():
        stem=Path(m['file']).stem
        for path in u.EditorAssetLibrary.list_assets('/Game/Survey/Architecture',True,False):
            if path.rsplit('.',1)[-1]==stem:widths[path]=min(2048,2**round(math.log2(r['tile_metres'][0]*1024)))
failed=[]
for path,w in widths.items():
    tex=u.load_asset(path)
    if tex and tex.get_editor_property('max_texture_size')!=w and not (tex.blueprint_get_size_x()<=w and tex.get_editor_property('max_texture_size')==0):
        tex.set_editor_property('max_texture_size',w)
        if not u.EditorAssetLibrary.save_loaded_asset(tex,False):failed.append(path)
print('NATIVE_DENSITY_CAPS',len(widths))
for path in u.EditorAssetLibrary.list_assets('/Game/Survey/Crew',True,False):
    if path.rsplit('.',1)[-1]=='MI_Visor_ClearBubble':
        m=u.load_asset(path).get_base_material()
        if not m.get_editor_property('used_with_skeletal_mesh'):
            m.set_editor_property('used_with_skeletal_mesh',True)
            u.MaterialEditingLibrary.recompile_material(m)
            assert u.EditorAssetLibrary.save_loaded_asset(m,False)
if failed:raise RuntimeError("Retry after editor readers have closed: "+", ".join(failed))
