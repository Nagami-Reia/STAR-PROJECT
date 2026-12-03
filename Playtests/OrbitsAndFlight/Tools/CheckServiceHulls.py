"""Check each public workshop's cooked contact recipe against its Blender collision export."""
import json
from pathlib import Path
import sys
import unreal as ue

ROOT=Path(__file__).resolve().parents[1]
sys.dont_write_bytecode=True
sys.path.insert(0,str(ROOT/"Tools"))
from ImportSurveyMeshes import import_mesh,reduction_options

ue.SystemLibrary.execute_console_command(None,"Interchange.FeatureFlags.Import.FBX 0")
editor=ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
receipt={}
for family in ("ServiceCourt","FieldShift","RailGauge","FieldInstruments","ServiceMarket","PromenadeFrontage"):
    source=ROOT/"ArtSource/Architecture"/family
    dest="/Game/Survey/Architecture/"+family
    for name,spec in json.loads((source/"geometry.json").read_text()).items():
        path=dest+"/"+name
        mesh=ue.EditorAssetLibrary.load_asset(path)
        assert isinstance(mesh,ue.StaticMesh),path
        before=editor.get_convex_collision_count(mesh)
        expected=spec.get("collision_hulls",0)
        if expected and before!=expected:
            # The source and FBX use one named convex object for each physical shell.
            previous={str(slot.get_editor_property("imported_material_slot_name")):slot.material_interface
                      for slot in mesh.get_editor_property("static_materials")}
            mesh=import_mesh(source/(name+".fbx"),dest,[{"uv_layers":["PhysicalMetres"]}])
            for i,slot in enumerate(mesh.get_editor_property("static_materials")):
                role=str(slot.get_editor_property("imported_material_slot_name"))
                assert role in previous and previous[role],(name,role)
                mesh.set_material(i,previous[role])
            assert editor.set_lods(mesh,reduction_options())>=0
            assert ue.EditorAssetLibrary.save_loaded_asset(mesh,False)
        count=editor.get_convex_collision_count(mesh)
        assert not expected or count==expected,(name,before,count,expected)
        receipt[name]={"before":before,"after":count,"authored":expected,"lods":editor.get_lod_count(mesh)}
evidence=ROOT/"Build/Evidence/OvernightInstalledCollision"
evidence.mkdir(parents=True,exist_ok=True)
(evidence/"service-hulls.json").write_text(json.dumps(receipt,indent=2))
ue.log("SERVICE_HULLS_CHECKED "+str(len(receipt)))
