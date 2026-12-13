"""Install the surveyed outcrop, dual UV set, baked occlusion and survey sockets."""
from pathlib import Path
import json,runpy
import unreal as u
root=Path(__file__).resolve().parents[2]
src=root/'ArtSource/FieldService'
dest='/Game/Survey/Geology/Quarry04'
fbx=runpy.run_path(str(root/'Tools/ImportSurveyMeshes.py'))
roles=json.loads((root/'ArtSource/GeologyForms/NativeLandforms.json').read_text())['QuarryBasalt']['materials']
lib=runpy.run_path(str(root/'Tools/Art/InstallFinishes.py'))
E=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
L=u.EditorAssetLibrary
u.SystemLibrary.execute_console_command(None,'Interchange.FeatureFlags.Import.FBX 0')
task=u.AssetImportTask()
task.filename=str(src/'Quarry_FissureAO.png')
task.destination_path=dest
task.replace_existing=True
task.automated=True
task.save=False
u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
ao=lib['load'](dest+'/Quarry_FissureAO')
ao.set_editor_property('srgb',False)
ao.set_editor_property('compression_settings',u.TextureCompressionSettings.TC_MASKS)
assert L.save_loaded_asset(ao,False)
mesh=fbx['import_mesh'](src/'QuarryBasalt.fbx',dest,[{'uv_layers':[0,1]}])
for i,slot in enumerate(mesh.get_editor_property('static_materials')):
    key=str(slot.get_editor_property('imported_material_slot_name'))
    path='/Game/Survey/Geology/Scans/'+roles[key]
    mesh.set_material(i,lib['load'](path))
assert E.set_lods(mesh,fbx['reduction_options']())==3
for i in range(3):
    settings=E.get_lod_build_settings(mesh,i)
    settings.set_editor_property('use_full_precision_u_vs',True)
    if i==0:
        settings.set_editor_property('recompute_normals',False)
        settings.set_editor_property('recompute_tangents',True)
    E.set_lod_build_settings(mesh,i,settings)
    assert mesh.get_num_tex_coords(i)>=2
counts=[mesh.get_num_triangles(i) for i in range(3)]
u.log(f'Quarry LOD {counts}')
assert counts[0]>40000 and all(counts)
for name,position in json.loads((src/'QuarryBasalt.json').read_text())['sockets'].items():
    socket=mesh.find_socket(name.removeprefix('SOCKET_'))
    assert socket,name
    point=socket.get_editor_property('relative_location')
    assert max(abs(a-b*s) for a,b,s in zip((point.x,point.y,point.z),position,(100,-100,100)))<.1
assert L.save_loaded_asset(mesh,False)
for role in roles.values():
    lib['change']('/Game/Survey/Geology/Scans/'+role,images=dict(Atlas=ao))
u.log('Installed quarry, UVs and sockets')
