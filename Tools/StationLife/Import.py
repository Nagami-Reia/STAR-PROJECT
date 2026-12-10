"""Import the authored station assets with the matching Unreal Editor Python runtime."""
from pathlib import Path
import unreal as u

source=Path(__file__).resolve().parents[2]/"ArtSource/OrbitalStation/Residence"
folder="/Game/Survey/OrbitalStation/Residence"
library=u.EditorAssetLibrary; library.make_directory(folder)
tools=u.AssetToolsHelpers.get_asset_tools();edit=u.MaterialEditingLibrary; prop=u.MaterialProperty
u.SystemLibrary.execute_console_command(None,"Interchange.FeatureFlags.Import.FBX 0")
def asset(p,options=None):
    task=u.AssetImportTask();task.automated=True;task.replace_existing=True;task.save=True
    task.filename=str(p);task.destination_path=folder
    if options:task.options=options
    tools.import_asset_tasks([task])
    result=u.load_asset(folder+"/"+p.stem)
    assert result,p
    return result
def material(name):
    path=folder+"/"+name
    m=u.load_asset(path) if library.does_asset_exist(path) else tools.create_asset(name,folder,u.Material,u.MaterialFactoryNew())
    edit.delete_all_material_expressions(m)
    return m
def sample(m,texture,kind,y):
    node=edit.create_material_expression(m,u.MaterialExpressionTextureSample,-510,y)
    node.texture=texture;node.sampler_type=kind
    return node
def save(m):
    edit.recompile_material(m);assert library.save_loaded_asset(m,False)
textures={}
for p in sorted(source.glob("T_*.png")):
    tex=asset(p)
    if p.stem.endswith("Normal"): tex.compression_settings=u.TextureCompressionSettings.TC_NORMALMAP;tex.srgb=False
    elif p.stem.endswith("Finish"): tex.compression_settings=u.TextureCompressionSettings.TC_MASKS;tex.srgb=False
    textures[p.stem]=tex;library.save_loaded_asset(tex,False)
finish=material("M_ResidenceFinish")
edit.set_material_usage(finish,u.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
c=sample(finish,textures["T_ResidenceColor"],u.MaterialSamplerType.SAMPLERTYPE_COLOR,0)
n=sample(finish,textures["T_ResidenceNormal"],u.MaterialSamplerType.SAMPLERTYPE_NORMAL,200)
p=sample(finish,textures["T_ResidenceFinish"],u.MaterialSamplerType.SAMPLERTYPE_MASKS,400)
for node,pin,target in [(c,"RGB",prop.MP_BASE_COLOR),(n,"RGB",prop.MP_NORMAL),(p,"R",prop.MP_ROUGHNESS),(p,"G",prop.MP_METALLIC)]:
    assert edit.connect_material_property(node,pin,target)
ambient=edit.create_material_expression(finish,u.MaterialExpressionAdd,-230,510);ambient.set_editor_property("const_b",.055)
assert edit.connect_material_expressions(p,"B",ambient,"A")
em=edit.create_material_expression(finish,u.MaterialExpressionMultiply,0,260)
assert edit.connect_material_expressions(c,"RGB",em,"A") and edit.connect_material_expressions(ambient,"",em,"B")
assert edit.connect_material_property(em,"",prop.MP_EMISSIVE_COLOR)
save(finish)
sign=material("M_WayfindingPlate")
sign.set_editor_property("shading_model",u.MaterialShadingModel.MSM_UNLIT)
edit.set_material_usage(sign,u.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
sign_color=sample(sign,textures["T_ResidenceColor"],u.MaterialSamplerType.SAMPLERTYPE_COLOR,0)
assert edit.connect_material_property(sign_color,"RGB",prop.MP_EMISSIVE_COLOR)
save(sign)
water=material("M_ShowerStream")
water.set_editor_property("blend_mode",u.BlendMode.BLEND_TRANSLUCENT)
water.set_editor_property("shading_model",u.MaterialShadingModel.MSM_UNLIT)
edit.set_material_usage(water,u.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
tint=edit.create_material_expression(water,u.MaterialExpressionConstant3Vector,-260,0)
tint.set_editor_property("constant",u.LinearColor(.21,.54,.58,1))
alpha=edit.create_material_expression(water,u.MaterialExpressionConstant,-260,160);alpha.set_editor_property("r",.34)
assert edit.connect_material_property(tint,"",prop.MP_EMISSIVE_COLOR) and edit.connect_material_property(alpha,"",prop.MP_OPACITY)
save(water)
for stop in ("A","B"):
    m=material("M_Directory"+stop);m.set_editor_property("two_sided",True)
    p=sample(m,textures["T_Directory"+stop],u.MaterialSamplerType.SAMPLERTYPE_COLOR,0)
    assert edit.connect_material_property(p,"RGB",prop.MP_BASE_COLOR)
    a=edit.create_material_expression(m,u.MaterialExpressionMultiply,-90,200);a.set_editor_property("const_b",.64)
    assert edit.connect_material_expressions(p,"RGB",a,"A") and edit.connect_material_property(a,"",prop.MP_EMISSIVE_COLOR)
    save(m)
mesh_editor=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
for path in sorted(source.glob("SM_*.fbx")):
    opts=u.FbxImportUI();opts.import_materials=False;opts.import_textures=False;opts.import_as_skeletal=False
    opts.static_mesh_import_data.auto_generate_collision=False
    opts.static_mesh_import_data.generate_lightmap_u_vs=False
    mesh=asset(path,opts);mesh.set_material(0,sign if path.stem=="SM_SignBoard" else water if path.stem=="SM_WaterJets" else finish)
    # Each moveable hatch and each solid appliance uses the author's simple UCX hulls.
    if path.stem in ("SM_WetBay","SM_Door","SM_ColdStore","SM_Exam","SM_SeatOne"):
        assert mesh_editor.get_convex_collision_count(mesh)>0,path.stem
    if mesh_editor.get_number_verts(mesh,0)>650:
        levels=[]
        for fraction,screen in ((1.,1.),(.47,.15),(.17,.044)):
            level=u.StaticMeshReductionSettings();level.percent_triangles=fraction;level.screen_size=screen;levels.append(level)
        opts=u.StaticMeshReductionOptions();opts.reduction_settings=levels;opts.auto_compute_lod_screen_size=False
        assert mesh_editor.set_lods(mesh,opts)>=0
    assert library.save_loaded_asset(mesh,False)
for path in sorted(source.glob("S_*.wav")):
    sound=asset(path);sound.set_editor_property("looping",True);assert library.save_loaded_asset(sound,False)
print("RESIDENCE_IMPORT_COMPLETE",len(list(source.glob("SM_*.fbx"))))
