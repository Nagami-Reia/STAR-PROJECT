"""Run under UE Python to document the material inheritance of active mesh slots."""
from pathlib import Path
import json
import unreal as u
root=Path(__file__).resolve().parents[2]/'Build/ArtReview'
meshes=json.loads((root/'registry.json').read_text())['meshes']
M=u.MaterialEditingLibrary
rows={}
for key in sorted({k for v in meshes.values() for _,k in v['slots'] if k}):
    m=u.load_asset(key)
    if not m: continue
    while m and m.get_path_name().split('.')[0] not in rows:
        name=m.get_path_name().split('.')[0]
        row=rows[name]={}
        if isinstance(m,u.MaterialInstanceConstant):
            p=m.get_editor_property('parent')
            row['parent']=p.get_path_name().split('.')[0] if p else None
            for kind in ('scalar','vector','texture'):
                params={}
                for v in m.get_editor_property(kind+'_parameter_values'):
                    k=str(v.get_editor_property('parameter_info').get_editor_property('name'))
                    raw=v.get_editor_property('parameter_value')
                    params[k]=([round(w,4) for w in (raw.r,raw.g,raw.b)] if kind=='vector' else
                               (raw.get_name() if raw else '') if kind=='texture' else round(raw,4))
                row[kind]=params
            m=p
        else:
            for ch in ('BASE_COLOR','NORMAL','ROUGHNESS','METALLIC','AMBIENT_OCCLUSION'):
                n=M.get_material_property_input_node(m,getattr(u.MaterialProperty,'MP_'+ch))
                if n: row[ch]=n.get_class().get_name().replace('MaterialExpression','')
            break
(root/'finishes.json').write_text(json.dumps(rows,indent=2),encoding='utf-8')
u.log(f'Recorded {len(rows)} material configurations')
