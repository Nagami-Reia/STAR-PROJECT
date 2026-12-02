"""Run with UE Editor Python after BakeVesselCover.py."""
from pathlib import Path
import unreal as u

dst = "/Game/Survey/Vessel"
src = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir())) / "ArtSource/Vessel"
assets = u.AssetToolsHelpers.get_asset_tools()
edit = u.MaterialEditingLibrary
prop = u.MaterialProperty
sampler = u.MaterialSamplerType

def material(name):
    path = dst + "/" + name
    m = u.load_asset(path) if u.EditorAssetLibrary.does_asset_exist(path) else assets.create_asset(name,dst,u.Material,u.MaterialFactoryNew())
    edit.delete_all_material_expressions(m)
    m.set_editor_property("two_sided",True)
    return m

def constant(m,kind,value,output,y):
    node = edit.create_material_expression(m,kind,-200,y)
    node.set_editor_property("constant" if isinstance(value,u.LinearColor) else "r",value)
    assert edit.connect_material_property(node,"",output)

def save(m):
    edit.recompile_material(m)
    assert u.EditorAssetLibrary.save_loaded_asset(m,False)

m = material("M_ServiceCover")
for i,(suffix,kind) in enumerate([("",sampler.SAMPLERTYPE_COLOR),("Normal",sampler.SAMPLERTYPE_NORMAL),("Masks",sampler.SAMPLERTYPE_MASKS)]):
    name = "T_ServiceCover" + suffix
    t = u.AssetImportTask()
    for k,v in dict(filename=str(src/(name+".png")),destination_path=dst,automated=True,replace_existing=True,save=True).items():
        t.set_editor_property(k,v)
    assets.import_asset_tasks([t])
    tex = u.load_asset(dst+"/"+name)
    if suffix:
        tex.set_editor_property("compression_settings",u.TextureCompressionSettings.TC_NORMALMAP if suffix=="Normal" else u.TextureCompressionSettings.TC_MASKS)
        tex.set_editor_property("srgb",False)
        u.EditorAssetLibrary.save_loaded_asset(tex,False)
    node = edit.create_material_expression(m,u.MaterialExpressionTextureSample,-450,i*200)
    node.set_editor_property("texture",tex)
    node.set_editor_property("sampler_type",kind)
    if suffix=="Masks":
        assert edit.connect_material_property(node,"R",prop.MP_ROUGHNESS)
        assert edit.connect_material_property(node,"G",prop.MP_METALLIC)
    else:
        assert edit.connect_material_property(node,"RGB",prop.MP_NORMAL if suffix else prop.MP_BASE_COLOR)
save(m)
m = material("M_MouldedRubber")
constant(m,u.MaterialExpressionConstant3Vector,u.LinearColor(.027,.034,.038,1.),prop.MP_BASE_COLOR,0)
constant(m,u.MaterialExpressionConstant,.78,prop.MP_ROUGHNESS,120)
constant(m,u.MaterialExpressionConstant3Vector,u.LinearColor(.012,.015,.017,1.),prop.MP_EMISSIVE_COLOR,320)
constant(m,u.MaterialExpressionConstant,.28,prop.MP_SPECULAR,220)
save(m)
# Neutral enamel on uninterrupted panels; retain the service finish around removable assemblies.
m = material("M_HullEnamel")
constant(m,u.MaterialExpressionConstant3Vector,u.LinearColor(.062,.087,.094,1.),prop.MP_BASE_COLOR,0)
constant(m,u.MaterialExpressionConstant,.42,prop.MP_METALLIC,100)
constant(m,u.MaterialExpressionConstant3Vector,u.LinearColor(.007,.012,.014,1.),prop.MP_EMISSIVE_COLOR,320)
rough = edit.create_material_expression(m,u.MaterialExpressionTextureSample,-450,200)
rough.set_editor_property("texture",u.load_asset(dst+"/T_ServiceRoughness"))
rough.set_editor_property("sampler_type",sampler.SAMPLERTYPE_LINEAR_COLOR)
mix = edit.create_material_expression(m,u.MaterialExpressionLinearInterpolate,-170,220)
mix.set_editor_property("const_a",.38)
mix.set_editor_property("const_b",.60)
assert edit.connect_material_expressions(rough,"R",mix,"Alpha")
assert edit.connect_material_property(mix,"",prop.MP_ROUGHNESS)
save(m)
# One two-sided optical surface keeps the outer coating and inner transmission in a single draw.
m = material("M_PressureGlass")
m.set_editor_property("blend_mode",u.BlendMode.BLEND_TRANSLUCENT)
m.set_editor_property("translucency_lighting_mode",u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
constant(m,u.MaterialExpressionConstant3Vector,u.LinearColor(.036,.109,.132,1.),prop.MP_BASE_COLOR,0)
constant(m,u.MaterialExpressionConstant,.14,prop.MP_ROUGHNESS,120)
constant(m,u.MaterialExpressionConstant,.13,prop.MP_METALLIC,230)
constant(m,u.MaterialExpressionConstant3Vector,u.LinearColor(.012,.037,.049,1.),prop.MP_EMISSIVE_COLOR,330)
side=edit.create_material_expression(m,u.MaterialExpressionTwoSidedSign,-560,480)
outside=edit.create_material_expression(m,u.MaterialExpressionMax,-340,480)
outside.set_editor_property("const_b",0.)
alpha=edit.create_material_expression(m,u.MaterialExpressionLinearInterpolate,-120,480)
alpha.set_editor_property("const_a",.13)
alpha.set_editor_property("const_b",.59)
assert edit.connect_material_expressions(side,"",outside,"A")
assert edit.connect_material_expressions(outside,"",alpha,"Alpha")
assert edit.connect_material_property(alpha,"",prop.MP_OPACITY)
save(m)

