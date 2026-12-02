"""Import the survey vessel's authored paint, service stencil and roughness."""
import unreal as u
from pathlib import Path
folder = "/Game/Survey/Vessel"
source = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir())) / "ArtSource/Vessel"
edit = u.MaterialEditingLibrary
for name, color in [("ServicePaint","T_ServiceAlloy"),("ServiceStencil","T_AccessStencil")]:
    path = folder + "/M_" + name
    m = u.load_asset(path) if u.EditorAssetLibrary.does_asset_exist(path) else u.AssetToolsHelpers.get_asset_tools().create_asset("M_"+name,folder,u.Material,u.MaterialFactoryNew())
    edit.delete_all_material_expressions(m)
    for i,(tex_name,prop) in enumerate([(color,u.MaterialProperty.MP_BASE_COLOR),("T_ServiceRoughness",u.MaterialProperty.MP_ROUGHNESS)]):
        tex_path = folder+"/"+tex_name
        if not u.EditorAssetLibrary.does_asset_exist(tex_path):
            t=u.AssetImportTask()
            for key,val in [("filename",str(source/(tex_name+".png"))),("automated",True),("save",True),("destination_path",folder)]:
                t.set_editor_property(key,val)
            u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
        tex=u.load_asset(tex_path)
        if i:
            tex.set_editor_property("srgb",False)
            u.EditorAssetLibrary.save_loaded_asset(tex)
        node=edit.create_material_expression(m,u.MaterialExpressionTextureSample,-300,i*180)
        node.set_editor_property("texture",tex)
        if i: node.set_editor_property("sampler_type",u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        edit.connect_material_property(node,"R" if i else "RGB",prop)
    metal=edit.create_material_expression(m,u.MaterialExpressionConstant,-300,380)
    metal.set_editor_property("r",.54)
    edit.connect_material_property(metal,"",u.MaterialProperty.MP_METALLIC)
    m.set_editor_property("two_sided",True)
    edit.recompile_material(m)
    assert u.EditorAssetLibrary.save_loaded_asset(m)

# Exterior optical coating; the cabin-facing laminate remains clear.
name = "M_CanopyCoat"
path = folder + "/" + name
coat = u.load_asset(path) if u.EditorAssetLibrary.does_asset_exist(path) else u.AssetToolsHelpers.get_asset_tools().create_asset(name,folder,u.Material,u.MaterialFactoryNew())
edit.delete_all_material_expressions(coat)
coat.set_editor_property("two_sided",False)
coat.set_editor_property("blend_mode",u.BlendMode.BLEND_TRANSLUCENT)
coat.set_editor_property("translucency_lighting_mode",u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
tint=edit.create_material_expression(coat,u.MaterialExpressionConstant3Vector,-200,0)
tint.set_editor_property("constant",u.LinearColor(.012,.033,.042,1.))
edit.connect_material_property(tint,"",u.MaterialProperty.MP_BASE_COLOR)
for i,(prop,value) in enumerate([(u.MaterialProperty.MP_OPACITY,.76),(u.MaterialProperty.MP_ROUGHNESS,.14),(u.MaterialProperty.MP_METALLIC,.35)]):
    v=edit.create_material_expression(coat,u.MaterialExpressionConstant,-200,100+i*80)
    v.set_editor_property("r",value)
    edit.connect_material_property(v,"",prop)
edit.recompile_material(coat)
assert u.EditorAssetLibrary.save_loaded_asset(coat)
