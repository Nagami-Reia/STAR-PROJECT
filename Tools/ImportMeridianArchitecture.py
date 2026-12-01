"""Import the authored Meridian buildings and bind their named facade materials."""
from pathlib import Path
import unreal as u

source = Path(__file__).resolve().parents[1] / "ArtSource" / "Meridian"
folder = "/Game/Survey/Port"
tools = u.AssetToolsHelpers.get_asset_tools()
mesh_editor = u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
u.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
for name in ("SM_MeridianLantern", "SM_MeridianObservatory", "SM_MeridianGallery"):
    task = u.AssetImportTask()
    task.filename = str(source / (name + ".fbx"))
    task.destination_path = folder
    task.automated = True
    task.replace_existing = True
    options = u.FbxImportUI()
    options.import_materials = False
    options.import_textures = False
    options.static_mesh_import_data.auto_generate_collision = False
    task.options = options
    tools.import_asset_tasks([task])
    mesh = u.load_asset(folder + "/" + name)
    assert mesh and mesh_editor.get_convex_collision_count(mesh) > 0, name
    for index, slot in enumerate(mesh.get_editor_property("static_materials")):
        slot_name = str(slot.get_editor_property("imported_material_slot_name"))
        material = u.load_asset(folder + "/M_" + slot_name)
        assert material, slot_name
        mesh.set_material(index,material)
    # Keep the close silhouette and the detailed crown. Distant blocks share
    # simplified meshes, so window ribbons and rooftop lips do not cost full geometry.
    if name != "SM_MeridianGallery":
        levels = []
        for fraction, screen_size in ((1.,1.),(.46,.78),(.18,.40),(.065,.18)):
            lod = u.StaticMeshReductionSettings()
            lod.percent_triangles = fraction
            lod.screen_size = screen_size
            levels.append(lod)
        options = u.StaticMeshReductionOptions()
        options.reduction_settings = levels
        options.auto_compute_lod_screen_size = False
        assert mesh_editor.set_lods(mesh,options) >= 0
        assert mesh_editor.get_lod_count(mesh) == len(levels)
        print("MERIDIAN_LOD_VERTICES", name, [mesh_editor.get_number_verts(mesh,i) for i in range(len(levels))])
    assert u.EditorAssetLibrary.save_loaded_asset(mesh, False)
    print("MERIDIAN_ARCHITECTURE", name, mesh.get_bounds().box_extent)
