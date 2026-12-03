"""Bind the photographed smear to the reflective facade and laminated passenger panes."""
import json
from pathlib import Path
import unreal as u
root=Path(__file__).resolve().parents[1]/'ArtSource/Workshop/Glazing'
dest='/Game/Survey/Workshop/Finishes'
meta=json.loads((root/'Source.json').read_text())
E=u.MaterialEditingLibrary
assets=u.EditorAssetLibrary
textures={}
for key in ('Color','Normal','ORM'):
    name='T_Glazing_'+key
    path=dest+'/'+name
    if not assets.does_asset_exist(path):
        t=u.AssetImportTask();t.filename=str(root/(name+'.png'));t.destination_path=dest;t.destination_name=name;t.automated=True
        u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
        tex=u.load_asset(path)
        tex.set_editor_property('srgb',key=='Color')
        tex.set_editor_property('compression_settings',{'Color':u.TextureCompressionSettings.TC_DEFAULT,'ORM':u.TextureCompressionSettings.TC_MASKS,'Normal':u.TextureCompressionSettings.TC_NORMALMAP}[key])
        assert assets.save_loaded_asset(tex,False)
    textures[key]=u.load_asset(path)
for family,name in [('WorldKits','Glazed'),('SettlementArt','EnclosurePane'),('Transit','TransitGlazing'),('StationArt','PolarisedPane')]:
    mi=u.load_asset('/Game/Survey/'+family+'/Finishes/MI_'+name)
    for k,t in textures.items():E.set_material_instance_texture_parameter_value(mi,'Scan'+k,t)
    for k,v in {'UseMetal':0.,'ChipMetal':0.,'Wear':0.,'Dirt':.1,'NormalStrength':.085,'UVScale':.48/meta['tile_m'],'ScanLuma':meta['linear_luma'],'RoughMin':.025,'RoughMax':.94}.items():E.set_material_instance_scalar_parameter_value(mi,k,v)
    E.update_material_instance(mi)
    assert assets.save_loaded_asset(mi,False)
print('PHOTO_GLAZING_INSTALLED',4)
