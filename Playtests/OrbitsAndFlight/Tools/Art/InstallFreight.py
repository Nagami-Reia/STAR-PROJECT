"""Install the finished civilian fleet and staff. Retain material slots, LOD budgets and collision."""
import json,os,runpy
from pathlib import Path
import unreal as u
root=Path(__file__).resolve().parents[2]
tools=root/'Tools'
api=runpy.run_path(str(tools/'Art/ReimportGeometry.py'))
rebuild,lib=api['rebuild'],api['lib']
gear_limits={
    'Tern_GearNose':(19.381,0.,-72.21,44.619,18.9,84.81),
    # FBX converts Blender's left-facing Y to the right-facing UE axis.
    'Tern_GearStarboard':(-26.25,6.026,-63.167,38.85,23.026,75.767),
    'Tern_GearPort':(-26.25,-6.026,-63.167,38.85,23.026,75.767),
}
for name in ('Tern','Wisp','Bale'):
    path='Fleet/'+name
    manifest=json.loads((root/'ArtSource'/path/(name+'_Parts.json')).read_text())
    rebuild(path,path,[v['mesh'] for v in manifest.values()],tolerance=4.,source_uvs=2,local_bounds=gear_limits)
staff=runpy.run_path(str(tools/'ImportFieldPersonnel.py'))
duty=root/'ArtSource/FieldPersonnel/Duty'
spec=json.loads((duty/'Tailoring.json').read_text())
for role in spec:
    if os.getenv('STAR_MESH') and role not in os.environ['STAR_MESH'].split(','):continue
    folder=staff['STAFF'][role]
    old=u.load_asset(folder+'/'+role)
    before=api['ed'].get_convex_collision_count(old)
    original={api['key'](s):s.get_editor_property('material_interface') for s in old.get_editor_property('static_materials')}
    assert sorted(original)==sorted(spec[role]['slots']),(role,original.keys())
    mesh=staff['import_mesh'](duty/(role+'.fbx'),folder,role)
    current=mesh.get_editor_property('static_materials')
    assert len(current)==len(original)
    for i,s in enumerate(current):mesh.set_material(i,original[api['key'](s)])
    editor=staff['lods'](mesh)
    mesh.set_editor_property('light_map_resolution',64)
    assert abs(mesh.get_bounds().box_extent.z*.02-spec[role]['height'])<.003
    if not before and editor.get_convex_collision_count(mesh):
        editor.remove_collisions(mesh)
    after=editor.get_convex_collision_count(mesh)
    assert editor.get_lod_count(mesh)==4 and after==before,(role,after,before)
    assert lib.save_loaded_asset(mesh,False)
    u.log(f'REFIT {role} {len(original)} finishes, 4 LODs, retained {before} hulls')
change=runpy.run_path(str(tools/'Art/InstallFinishes.py'))['change']
edit=u.MaterialEditingLibrary
skin=u.load_asset('/Game/Survey/FieldPersonnel/M_StaffSkin')
base=edit.get_material_property_input_node(skin,u.MaterialProperty.MP_BASE_COLOR)
assert isinstance(base,u.MaterialExpressionCustom)
base.set_editor_property('code','''
    float3 reflectance=Albedo*float3(.665,.621,.589);
    float cavity=lerp(1.,.62,Detail.r);
    return reflectance*cavity/(1.+.22*reflectance);
''')
edit.recompile_material(skin)
assert lib.save_loaded_asset(skin,False)
for role in ('Clerk','Archivist'):
    path='/Game/Survey/FieldPersonnel/MI_'+role+'_'
    change(path+'Skin',dict(SubsurfaceOpacity=.935,Roughness=.555,Specular=.283,MicroStrength=.43),
           dict(Subsurface=(.416,.142,.09) if role=='Clerk' else (.37,.126,.081)))
    change(path+'Twill',dict(Dust=.098,ReliefStrength=.243,Roughness=.805))
    change(path+'Web',dict(ReliefStrength=.19,Roughness=.76))
    change(path+'Hair',dict(Roughness=.68))
u.log('REFIT staff and fleet saved')
