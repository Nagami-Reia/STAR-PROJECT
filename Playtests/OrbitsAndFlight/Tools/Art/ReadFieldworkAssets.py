"""Read back the saved Unreal assets in a fresh full editor. No writes to Content."""
import csv
import hashlib
import json
import os
from pathlib import Path
import unreal as u

root = Path(os.environ['FIELDWORK_PROJECT'])
out = Path(os.environ['FIELDWORK_EVIDENCE']) / os.environ['FIELDWORK_VARIANT']
out.mkdir(exist_ok=True, parents=True)
registry = u.AssetRegistryHelpers.get_asset_registry()
registry.search_all_assets(True)
E = u.MaterialEditingLibrary
P = u.MaterialProperty
sub = u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
packages = {str(a.package_name):str(a.asset_class_path.asset_name) for a in registry.get_assets_by_path('/Game/Survey', recursive=True)}
if len(packages)<500:
    raise RuntimeError('Incomplete registry')
def get(key, name, fallback=None):
    try:
        return key.get_editor_property(name)
    except Exception:
        return fallback
def objname(o):
    return o.get_path_name() if o else ''
graphs = {}
textures = {}
slots = []
for k, kind in sorted(packages.items()):
    if kind == 'Texture2D' and ('T_FS_' in k or 'T_FW_' in k or '/Fieldwork/' in k):
        tex = u.load_asset(k)
        data = get(tex, 'asset_import_data')
        if not tex:
            raise RuntimeError(k)
        source = Path(data.get_first_filename()) if data else None
        replacement = root/'Build/ArtReview/Maps'/(tex.get_name()+'.png')
        if not source or not source.is_file():
            source = replacement
        textures[k] = {'size':[tex.blueprint_get_size_x(),tex.blueprint_get_size_y()],
                       'sRGB':tex.get_editor_property('srgb'),'compression':str(tex.get_editor_property('compression_settings')),
                       'lod_bias':get(tex,'lod_bias'),'stream':not get(tex,'never_stream'),
                       'group':str(get(tex,'lod_group')),'mips':str(get(tex,'mip_gen_settings')),
                       'source':source.name if source.is_file() else 'procedural',
                       'hash':hashlib.sha256(source.read_bytes()).hexdigest() if source.is_file() else None}
    elif kind == 'Material' and any(s in k for s in ('/CrewCabin/Finishes/', '/Port/M_', '/Fieldwork/', '/SettlementArt/Finishes/')):
        m = u.load_asset(k)
        graph = {'blend':str(get(m,'blend_mode'))}
        for name in ('BASE_COLOR','NORMAL','AMBIENT_OCCLUSION','ROUGHNESS','METALLIC','EMISSIVE_COLOR','OPACITY'):
            n = E.get_material_property_input_node(m, getattr(P, 'MP_'+name))
            if not n:
                continue
            details = {'type':n.get_class().get_name()}
            if isinstance(n, u.MaterialExpressionTextureSample):
                details['texture'] = objname(n.get_editor_property('texture'))
                details['sampler'] = str(get(n,'sampler_type'))
            if isinstance(n,u.MaterialExpressionCustom):
                code = n.get_editor_property('code')
                details['hash'] = hashlib.sha256(code.encode()).hexdigest()
                details['diamond'] = 'diamond' in code.lower()
                if k.endswith('/M_Alloy') and name=='BASE_COLOR':
                    details['surface'] = code
            if isinstance(n,(u.MaterialExpressionConstant3Vector,u.MaterialExpressionConstant)):
                details['value']=str(get(n,'constant',get(n,'r')))
            graph[name] = details
        graphs[k] = graph
    elif kind=='StaticMesh' and any(s in k for s in ('/CrewCabin/', '/Fieldwork/', '/Fleet/', '/Architecture/', '/StationArt/', '/SettlementArt/', '/FieldArt/', '/WorldKits/')):
        mesh=u.load_asset(k)
        if not mesh:
            raise RuntimeError(k)
        bounds=mesh.get_bounds()
        lods=mesh.get_num_lods()
        tri='|'.join(str(mesh.get_num_triangles(i)) for i in range(lods))
        extent=[round(getattr(bounds.box_extent,v)*.02,4) for v in 'xyz']
        mats='|'.join(str(x.material_slot_name)+'='+objname(x.material_interface) for x in mesh.get_editor_property('static_materials'))
        slots.append([k,*extent,lods,tri,sub.get_simple_collision_count(mesh),mats])
for suffix, key, width in (('Wing','M_LaunchWingSkin',4096),('Hull','M_Registered_Survey_Skin',4096)):
    mat = '/Game/Survey/CrewCabin/Finishes/'+key
    for prop, channel, srgb in (('BASE_COLOR','Color',True), ('NORMAL','Normal',False), ('ROUGHNESS','ORM',False), ('METALLIC','ORM',False), ('AMBIENT_OCCLUSION','ORM',False)):
        node=graphs[mat][prop]
        path=node.get('texture','').split('.')[0]
        if path:
            info=textures[path]
            assert info['size'][0]==width and info['sRGB']==srgb,(path,info)
            assert path.endswith(suffix+channel),path
with (out/'meshes.csv').open('w',newline='',encoding='utf-8-sig') as f:
    w=csv.writer(f)
    w.writerow(('package','x_m','y_m','z_m','lods','triangles','collision_hulls','slots'))
    w.writerows(slots)
(out/'cooked-inputs.json').write_text(json.dumps(dict(packages=packages,graphs=graphs,textures=textures),indent=1,sort_keys=True),encoding='utf-8')
u.log(f'ReadFieldworkAssets: {len(packages)} assets, {len(slots)} meshes, {len(graphs)} graphs, {len(textures)} textures')
