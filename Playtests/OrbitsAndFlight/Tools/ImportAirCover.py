"""Import the Tern's external stores, exhaust material and recorded cockpit cues."""
from pathlib import Path
import os,sys
import unreal as u
root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/"Tools"))
from ImportSurveyMeshes import import_mesh
folder="/Game/Survey/Fleet/AirCover"
lib=u.EditorAssetLibrary
lib.make_directory(folder)
tools=u.AssetToolsHelpers.get_asset_tools()
art=root/"ArtSource"/"Fleet"/"AirCover"
u.SystemLibrary.execute_console_command(None,"Interchange.FeatureFlags.Import.FBX 0")
materials_only=os.environ.get("AIR_COVER_MATERIALS_ONLY")=="1"
for src in ([] if materials_only else sorted(art.glob("*.fbx"))):
    mesh=import_mesh(src,folder,[])
    for i,slot in enumerate(mesh.get_editor_property("static_materials")):
        label=str(slot.material_slot_name)
        paint=u.load_asset("/Game/Survey/Fleet/Finishes/M_"+label)
        if not paint: raise ValueError(label)
        mesh.set_material(i,paint)
    assert lib.save_loaded_asset(mesh,False)
for src in ([] if materials_only else [*sorted(art.glob("*.wav")),*sorted((root/"ArtSource"/"FlightOps"/"Radio").glob("Air*.wav"))]):
    task=u.AssetImportTask();task.filename=str(src);task.destination_path=folder if src.parent==art else "/Game/Survey/Fleet/Radio"
    task.automated=True;task.replace_existing=True;task.save=True
    tools.import_asset_tasks([task])
    assert lib.does_asset_exist(task.destination_path+"/"+src.stem)
def finish_material(label, glow):
    target=folder+"/"+label
    m=lib.load_asset(target) if lib.does_asset_exist(target) else tools.create_asset(label,folder,u.Material,u.MaterialFactoryNew())
    edit=u.MaterialEditingLibrary;edit.delete_all_material_expressions(m)
    m.set_editor_property("blend_mode",u.BlendMode.BLEND_ADDITIVE if glow else u.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("shading_model",u.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("two_sided",True)
    uv=edit.create_material_expression(m,u.MaterialExpressionTextureCoordinate,-660,140)
    col=edit.create_material_expression(m,u.MaterialExpressionVertexColor,-660,-65)
    mask=edit.create_material_expression(m,u.MaterialExpressionCustom,-220,100)
    pins=[]
    for label in ("UV","Alpha"):
        pin=u.CustomInput();pin.set_editor_property("input_name",label);pins.append(pin)
    mask.set_editor_property("inputs",pins);mask.set_editor_property("output_type",u.CustomMaterialOutputType.CMOT_FLOAT1)
    mask.set_editor_property("code","float2 q=UV*2-1; float a=saturate(1-dot(q,q)); return Alpha*a*a;")
    assert edit.connect_material_expressions(uv,"",mask,"UV") and edit.connect_material_expressions(col,"A",mask,"Alpha")
    emission=col
    if glow:
        emission=edit.create_material_expression(m,u.MaterialExpressionMultiply,-210,-100)
        emission.set_editor_property("const_b",8.0)
        assert edit.connect_material_expressions(col,"",emission,"A")
    assert edit.connect_material_property(emission,"",u.MaterialProperty.MP_EMISSIVE_COLOR)
    assert edit.connect_material_property(mask,"",u.MaterialProperty.MP_OPACITY)
    edit.recompile_material(m);assert lib.save_loaded_asset(m,False)
if not materials_only:finish_material("M_AirWake",False)
finish_material("M_AirGlow",True)
u.log("Air Cover assets saved")
