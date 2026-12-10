"""Import the editable city modules and equipment audio into the cooked project."""
from pathlib import Path
import unreal as u

source=Path(__file__).resolve().parents[2]/"ArtSource/OrbitalStation/City"
folder="/Game/Survey/OrbitalStation/City"
library=u.EditorAssetLibrary
library.make_directory(folder)
asset_tools=u.AssetToolsHelpers.get_asset_tools()
mesh_editor=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
finish=u.load_asset("/Game/Survey/OrbitalStation/Residence/M_ResidenceFinish")
u.SystemLibrary.execute_console_command(None,"Interchange.FeatureFlags.Import.FBX 0")
for p in sorted([*source.glob("SM_*.fbx"),*source.glob("S_*.wav")]):
    task=u.AssetImportTask()
    task.automated=True;task.replace_existing=True;task.save=True
    task.filename=str(p);task.destination_path=folder
    if p.suffix.lower()==".fbx":
        opts=u.FbxImportUI();opts.import_materials=False;opts.import_textures=False;opts.import_as_skeletal=False
        opts.static_mesh_import_data.auto_generate_collision=False
        opts.static_mesh_import_data.generate_lightmap_u_vs=False
        task.options=opts
    asset_tools.import_asset_tasks([task])
    asset=u.load_asset(folder+"/"+p.stem)
    assert asset,p
    if isinstance(asset,u.StaticMesh):
        asset.set_material(0,finish)
        levels=[]
        for fraction,screen in [(1.,1.),(.47,.22),(.13,.075)]:
            level=u.StaticMeshReductionSettings();level.percent_triangles=fraction;level.screen_size=screen;levels.append(level)
        options=u.StaticMeshReductionOptions();options.reduction_settings=levels;options.auto_compute_lod_screen_size=False
        assert mesh_editor.set_lods(asset,options)>=0
        if p.stem!="SM_BasaltSamples":assert mesh_editor.get_convex_collision_count(asset)>0,p.stem
    else:asset.set_editor_property("looping",True)
    assert library.save_loaded_asset(asset,False)
print("CITY_IMPORT_COMPLETE",len(list(source.glob("SM_*.fbx"))),len(list(source.glob("S_*.wav"))))
