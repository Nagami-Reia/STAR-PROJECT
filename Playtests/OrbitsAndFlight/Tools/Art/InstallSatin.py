"""Give continuously drawn profiles their own surface, leaving patterned checker plate on steps."""
from pathlib import Path
import runpy
import unreal as u
root=Path(__file__).resolve().parents[2]
lib=runpy.run_path(str(root/'Tools/Art/InstallFinishes.py'))
A=u.AssetToolsHelpers.get_asset_tools()
L=u.EditorAssetLibrary
C=u.TextureCompressionSettings
group='/Game/Survey/Workshop/Finishes'
textures={}
for key,compression in [('Color',C.TC_DEFAULT),('Normal',C.TC_NORMALMAP),('ORM',C.TC_MASKS)]:
    task=u.AssetImportTask()
    name='T_Drawn_'+key
    task.filename=str(root/'Build/ArtReview/Drawn'/(name+'.png'))
    task.destination_path=group
    task.destination_name=name
    task.replace_existing=True
    task.automated=True
    task.save=False
    A.import_asset_tasks([task])
    asset=lib['load'](group+'/'+name)
    asset.set_editor_property('srgb',key=='Color')
    asset.set_editor_property('compression_settings',compression)
    assert L.save_loaded_asset(asset,False)
    textures['Scan'+key]=asset
for group,name in [('StationArt','Nickel'),('WorldKits','Stainless'),('WorldKits','Brass'),
                  ('SettlementArt','BrushedNickel'),('Transit','AxlePolish'),('Transit','DoorBrass')]:
    path='/Game/Survey/'+group+'/Finishes/MI_'+name
    lib['change'](path,dict(UVScale=.96,ScanLuma=.403,NormalStrength=.91,UseMetal=1.,ChipMetal=0.),images=textures)
u.log('Installed drawn alloy surfaces')
