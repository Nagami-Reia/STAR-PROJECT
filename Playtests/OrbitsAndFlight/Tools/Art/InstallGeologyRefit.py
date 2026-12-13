"""Update the quarried, glacial and basaltic forms without recreating painted materials."""
from pathlib import Path
import json, os, runpy
import unreal as u
root=Path(__file__).resolve().parents[2]
api=runpy.run_path(str(root/'Tools/Art/ReimportGeometry.py'))
ed,lib,rebuild=api['ed'],api['lib'],api['rebuild']
folder='/Game/Survey/Geology'
for name in ('BasaltBlock','BeddedLedge','Blade','BrokenSlab','Chip','Talus'):
    if os.getenv('STAR_MESH') and name not in os.environ['STAR_MESH'].split(','):continue
    old=u.load_asset(folder+'/'+name)
    finish=old.get_material(0)
    task=u.AssetImportTask()
    task.filename=str(root/'ArtSource/Landforms'/(name+'.fbx'))
    task.destination_path=folder
    task.automated=True
    task.replace_existing=True
    opts=u.FbxImportUI()
    opts.import_materials=False
    opts.import_textures=False
    opts.static_mesh_import_data.auto_generate_collision=True
    task.options=opts
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh=u.load_asset(folder+'/'+name)
    assert mesh and finish and task.imported_object_paths,name
    mesh.set_material(0,finish)
    assert ed.set_lods(mesh,api['fbx']['reduction_options']())>=0
    mesh.set_editor_property('lod_for_collision',1)
    mesh.get_editor_property('body_setup').set_editor_property('collision_trace_flag',u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    assert ed.get_lod_count(mesh)==3 and mesh.get_material(0)==finish
    assert lib.save_loaded_asset(mesh,False)
    u.log(f'REFIT {name} {mesh.get_bounds().box_extent}')
spec=json.loads((root/'ArtSource/GeologyForms/FieldDebris/geometry.json').read_text())
rebuild('GeologyForms/FieldDebris','Geology/FieldDebris',list(spec),tolerance=90.)
for name,record in spec.items():
    if os.getenv('STAR_MESH') and name not in os.environ['STAR_MESH'].split(','):continue
    mesh=u.load_asset(folder+'/FieldDebris/'+name)
    v=mesh.get_bounds().box_extent
    assert all(abs(.02*a-b)<.035 for a,b in zip([v.x,v.y,v.z],record['metres'])),name
    assert ed.get_convex_collision_count(mesh)==record['collision_hulls']
rebuild('WorldKits','WorldKits',['GlacierScarp','YoungFlowLip'],tolerance=38.,source_uvs=2)
u.log('REFIT geology saved')
