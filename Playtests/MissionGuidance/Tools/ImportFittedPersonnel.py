"""Update the tailored staff meshes, preserving independently editable production finishes."""
from pathlib import Path
import json, runpy
import unreal as u
here=Path(__file__).resolve().parent
tools=runpy.run_path(str(here/'ImportFieldPersonnel.py'),run_name='staff_import')
report_path=here.parent/'Build/FieldPersonnel/import_report.json'
report=json.loads(report_path.read_text())
for role,key in [('SurveyDeskClerk','Clerk'),('OrbitalArchivist','Archivist')]:
    folder=tools['STAFF'][role]
    folder_m=tools['FOLDER']
    liner_path=folder_m+'/MI_'+key+'_Liner'
    if not u.EditorAssetLibrary.does_asset_exist(liner_path):
        liner=u.EditorAssetLibrary.duplicate_asset(folder_m+'/MI_'+key+'_Twill',liner_path)
        assert liner
        for n,v in [('Tiling',.60),('ReliefStrength',.22),('Dust',.018)]:
            u.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(liner,n,v)
        u.MaterialEditingLibrary.set_material_instance_vector_parameter_value(liner,'Pigment',u.LinearColor(.043,.058,.064,1.))
        assert u.EditorAssetLibrary.save_loaded_asset(liner,False)
    mesh=tools['import_mesh'](tools['ART']/role/(role+'.fbx'),folder,role)
    for i,slot in enumerate(mesh.static_materials):
        part=str(slot.get_editor_property('imported_material_slot_name')).removeprefix('Staff_')
        owner='Staff' if part in ('Teeth','Lash') else key
        mat=u.load_asset(tools['FOLDER']+'/MI_'+owner+'_'+part)
        assert mat,(role,part)
        mesh.set_material(i,mat)
    ed=tools['lods'](mesh)
    assert u.EditorAssetLibrary.save_loaded_asset(mesh,False)
    row=report['meshes'][role]
    row['triangles']=[mesh.get_num_triangles(l) for l in range(ed.get_lod_count(mesh))]
    assert abs(mesh.get_bounds().box_extent.z*2-row['height_cm'])<.1
    row['slots']=[str(s.get_editor_property('imported_material_slot_name'))+'='+s.material_interface.get_path_name() for s in mesh.static_materials]
report_path.write_text(json.dumps(report,indent=2))
cloth=u.load_asset(tools['FOLDER']+'/M_StaffCloth')
editor=u.MaterialEditingLibrary
pigment=editor.get_material_property_input_node(cloth,u.MaterialProperty.MP_BASE_COLOR)
code=pigment.get_editor_property('code')
pigment.set_editor_property('code',code.replace('weave, .85','weave, .28'))
editor.recompile_material(cloth)
assert u.EditorAssetLibrary.save_loaded_asset(cloth,False)
for owner in ('Clerk','Archivist'):
    for part in ('Twill','Rubber','Cap','Web'):
        mi=u.load_asset(tools['FOLDER']+'/MI_'+owner+'_'+part)
        if mi:
            editor.set_material_instance_scalar_parameter_value(mi,'ReliefStrength',.32)
            editor.update_material_instance(mi)
            assert u.EditorAssetLibrary.save_loaded_asset(mi,False)
for part,key,value in [('Cap','Tiling',4.),('Hair','FinishTiling',.5)]:
    mi=u.load_asset(tools['FOLDER']+'/MI_Clerk_'+part)
    editor.set_material_instance_scalar_parameter_value(mi,key,value)
    editor.update_material_instance(mi)
    assert u.EditorAssetLibrary.save_loaded_asset(mi,False)
print('TAILORED_PERSONNEL_PUBLISHED')
