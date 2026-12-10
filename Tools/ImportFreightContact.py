"""Project mineral and tyre deposits onto the actual local ground in Unreal."""
from pathlib import Path
import unreal as u

source = Path(__file__).resolve().parents[1]/"ArtSource/Freight"
folder = "/Game/Survey/Freight"
tools = u.AssetToolsHelpers.get_asset_tools()
assets, edit = u.EditorAssetLibrary, u.MaterialEditingLibrary
task = u.AssetImportTask()
task.filename, task.destination_path = str(source/"T_Freight_Contact.png"), folder
task.automated = task.replace_existing = True
tools.import_asset_tasks([task])
mask = u.load_asset(folder+"/T_Freight_Contact")
mask.set_editor_property("compression_settings", u.TextureCompressionSettings.TC_GRAYSCALE)
mask.set_editor_property("srgb", False)
assert assets.save_loaded_asset(mask, False)
name = "M_FreightContact"
material = (u.load_asset(folder+"/"+name) if assets.does_asset_exist(folder+"/"+name)
            else tools.create_asset(name, folder, u.Material, u.MaterialFactoryNew()))
material.set_editor_property("material_domain", u.MaterialDomain.MD_DEFERRED_DECAL)
material.set_editor_property("blend_mode", u.BlendMode.BLEND_TRANSLUCENT)
edit.delete_all_material_expressions(material)
sample = edit.create_material_expression(material, u.MaterialExpressionTextureSample, -490, 270)
sample.set_editor_property("texture", mask)
sample.set_editor_property("sampler_type", u.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
tint = edit.create_material_expression(material, u.MaterialExpressionConstant3Vector, -400, 0)
tint.set_editor_property("constant", u.LinearColor(.023, .017, .014, 1.))
assert edit.connect_material_property(tint, "", u.MaterialProperty.MP_BASE_COLOR)
assert edit.connect_material_property(sample, "R", u.MaterialProperty.MP_OPACITY)
edit.recompile_material(material)
assert assets.save_loaded_asset(material, False)
print("FREIGHT_CONTACT", material.get_path_name())
