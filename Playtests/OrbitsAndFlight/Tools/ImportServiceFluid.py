"""Amber suspension oil behind the sight glass. Colours are linear, with a dielectric rough surface."""
from pathlib import Path
import unreal as ue

dest="/Game/Survey/Architecture/RailGauge"
lib=ue.EditorAssetLibrary
edit=ue.MaterialEditingLibrary
lib.make_directory(dest)
name="M_SuspensionOil"
mat=ue.load_asset(dest+"/"+name) if lib.does_asset_exist(dest+"/"+name) else ue.AssetToolsHelpers.get_asset_tools().create_asset(name,dest,ue.Material,ue.MaterialFactoryNew())
if not edit.get_material_property_input_node(mat,ue.MaterialProperty.MP_BASE_COLOR):
    mat.set_editor_property("blend_mode",ue.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("translucency_lighting_mode",ue.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    tint=edit.create_material_expression(mat,ue.MaterialExpressionConstant3Vector,-260,-80)
    tint.set_editor_property("constant",ue.LinearColor(.37,.116,.012,1.))
    assert edit.connect_material_property(tint,"",ue.MaterialProperty.MP_BASE_COLOR)
    for row,(prop,value) in enumerate(((ue.MaterialProperty.MP_ROUGHNESS,.105),(ue.MaterialProperty.MP_OPACITY,.86),(ue.MaterialProperty.MP_SPECULAR,.46))):
        pin=edit.create_material_expression(mat,ue.MaterialExpressionConstant,-260,80+row*120)
        pin.set_editor_property("r",value)
        assert edit.connect_material_property(pin,"",prop)
    edit.recompile_material(mat)
assert lib.save_loaded_asset(mat,False)
ue.log("SUSPENSION_OIL_READY")
