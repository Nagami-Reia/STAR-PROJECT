"""Import the eroded quarry spur and three registered field exposures into their existing native assets."""
import hashlib
import json
import os
from pathlib import Path
import sys

import unreal as ue

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "Tools"))
from ImportSurveyMeshes import reduction_options
from ImportGeologyScans import exposure_instance


def main():
    library = json.loads((ROOT / "ArtSource/GeologyScans/Finishes.json").read_text())
    source = ROOT / "ArtSource/GeologyForms"
    report = {}
    receipt=source/"NativeLandforms.json"
    selected=set(os.environ.get("STAR_GEOLOGY_IMPORT","").split(","))
    if selected!={""} and receipt.exists():
        report=json.loads(receipt.read_text())
    editor = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    ue.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    if selected=={"QuarryFines"} or selected=={""} or ("BasaltColonnade" in selected and
            not ue.EditorAssetLibrary.does_asset_exist("/Game/Survey/Geology/Scans/MI_QuarryFines")):
        master=ue.load_asset("/Game/Survey/Geology/Scans/M_SampledExposure")
        widths=json.loads((ROOT/"ArtSource/GeologyScans/Sources.json").read_text())["scans"]
        finish=exposure_instance("QuarryFines",master,library,widths)
        if selected=={"QuarryFines"}:
            ue.log("QUARRY_FOOTSLOPE_READY "+finish.get_path_name())
            return
    for path in sorted(source.glob("*.fbx")):
        if selected!={""} and path.stem not in selected:
            continue
        ridge = path.stem=="BasaltColonnade"
        folder = {"BasaltColonnade":"/Game/Survey/WorldKits","QuarryBasalt":"/Game/Survey/Geology/Quarry04"}.get(path.stem,"/Game/Survey/FieldArt")
        task = ue.AssetImportTask()
        task.filename, task.destination_path, task.destination_name = str(path), folder, path.stem
        task.automated, task.replace_existing, task.replace_existing_settings = True, True, True
        task.save = False
        ui = ue.FbxImportUI()
        ui.automated_import_should_detect_type = False
        ui.mesh_type_to_import = ue.FBXImportType.FBXIT_STATIC_MESH
        ui.import_mesh, ui.import_as_skeletal, ui.import_materials, ui.import_textures = True, False, False, False
        data = ui.static_mesh_import_data
        data.combine_meshes = True
        data.auto_generate_collision = False
        data.generate_lightmap_u_vs = False
        data.remove_degenerates = False
        data.normal_import_method = ue.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS
        data.vertex_color_import_option = ue.VertexColorImportOption.REPLACE
        task.options = ui
        ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        dest = folder+"/"+path.stem
        assert any(str(ref).split(".")[0]==dest for ref in task.imported_object_paths),task.imported_object_paths
        mesh = ue.load_asset(dest)
        assert isinstance(mesh,ue.StaticMesh),dest
        roles = library["meshes"].get(dest,library["district_slots"])
        materials = {}
        for index,slot in enumerate(mesh.get_editor_property("static_materials")):
            key = str(slot.get_editor_property("imported_material_slot_name"))
            material = ue.load_asset("/Game/Survey/Geology/Scans/MI_"+roles[key])
            assert isinstance(material,ue.MaterialInterface),key
            mesh.set_material(index,material)
            materials[key]=material.get_name()
        assert editor.set_lods(mesh,reduction_options())==3
        for index in range(3):
            settings=editor.get_lod_build_settings(mesh,index)
            settings.set_editor_property("use_full_precision_u_vs",True)
            if index==0:
                settings.set_editor_property("recompute_normals",False)
                settings.set_editor_property("recompute_tangents",False)
            editor.set_lod_build_settings(mesh,index,settings)
        body = mesh.get_editor_property("body_setup")
        if ridge:
            body.set_editor_property("collision_trace_flag", ue.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        assert ue.EditorAssetLibrary.save_loaded_asset(mesh,False),dest
        report[path.stem]=dict(asset=dest,source_fbx_sha256=hashlib.sha256(path.read_bytes()).hexdigest(),
             materials=materials,lod_vertices=[editor.get_number_verts(mesh,level) for level in range(3)],
             collision=str(body.get_editor_property("collision_trace_flag")),full_precision_uvs=True)
        ue.log("GEOLOGICAL_LANDFORM "+str(report[path.stem]))
        receipt.write_text(json.dumps(report,indent=2)+"\n")
    ue.log("GEOLOGICAL_LANDFORMS_READY")


if __name__=="__main__":
    main()
