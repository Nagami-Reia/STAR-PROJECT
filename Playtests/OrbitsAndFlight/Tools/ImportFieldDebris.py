"""Install the field stones with measured mineral surfaces, authored convex collision and three LODs."""
import json
from pathlib import Path
import sys
import unreal as ue

ROOT=Path(__file__).resolve().parents[1]
sys.dont_write_bytecode=True
sys.path.insert(0,str(ROOT/"Tools"))
from ImportSurveyMeshes import import_mesh,reduction_options
from ImportGeologyScans import refresh_provinces

ue.SystemLibrary.execute_console_command(None,"Interchange.FeatureFlags.Import.FBX 0")
source=ROOT/"ArtSource/GeologyForms/FieldDebris"
destination="/Game/Survey/Geology/FieldDebris"
ue.EditorAssetLibrary.make_directory(destination)
editor=ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
receipt={}
for name,spec in json.loads((source/"geometry.json").read_text()).items():
    mesh=import_mesh(source/(name+".fbx"),destination,[{"uv_layers":["PhysicalMetres"]}])
    slots=[str(s.get_editor_property("imported_material_slot_name")) for s in mesh.get_editor_property("static_materials")]
    assert set(slots)==set(spec["materials"]),name
    for i,role in enumerate(slots):
        finish=ue.load_asset("/Game/Survey/Geology/Scans/MI_"+role)
        assert isinstance(finish,ue.MaterialInterface),role
        mesh.set_material(i,finish)
    assert editor.set_lods(mesh,reduction_options())>=0
    assert ue.EditorAssetLibrary.save_loaded_asset(mesh,False)
    size=mesh.get_bounds().box_extent
    dims=[v*.02 for v in (size.x,size.y,size.z)]
    assert all(abs(a-b)<.035 for a,b in zip(dims,spec["metres"])),(name,dims,spec)
    assert editor.get_lod_count(mesh)==3 and editor.get_convex_collision_count(mesh)>0,name
    receipt[name]={"metres":dims,"materials":slots,"lods":3,"convex_hulls":editor.get_convex_collision_count(mesh)}
refresh_provinces()
evidence=ROOT/"Build/Evidence/OvernightFieldDebris"
evidence.mkdir(parents=True,exist_ok=True)
(evidence/"unreal-import.json").write_text(json.dumps(receipt,indent=2))
ue.log("FIELD_DEBRIS_IMPORT_OK")
