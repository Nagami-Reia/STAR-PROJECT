"""Import the orbital station plating, normals, roughness and dock signage in UE."""
from pathlib import Path
import unreal as u

folder = "/Game/Survey/OrbitalStation"
source = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir())) / "ArtSource/OrbitalStation"
tools = u.AssetToolsHelpers.get_asset_tools()
edit = u.MaterialEditingLibrary
prop = u.MaterialProperty
textures = {}
service_only = "-DockService" in u.SystemLibrary.get_command_line()
textures_to_import = ("T_DockService", "T_DockServiceRough", "T_DockServiceNormal", "T_DockWaymarks") if service_only else (
    "T_Plate", "T_PlateRough", "T_PlateNormal", "T_DockSigns")
for name in textures_to_import:
    task = u.AssetImportTask()
    for key,value in dict(filename=str(source/(name+".png")), destination_path=folder, automated=True,
                          replace_existing=True, save=True).items():
        task.set_editor_property(key,value)
    tools.import_asset_tasks([task])
    t = u.load_asset(folder+"/"+name)
    if name.endswith("Rough"):
        t.set_editor_property("srgb",False)
    if name.endswith("Normal"):
        t.set_editor_property("compression_settings",u.TextureCompressionSettings.TC_NORMALMAP)
        t.set_editor_property("srgb",False)
    u.EditorAssetLibrary.save_loaded_asset(t,False)
    textures[name]=t

for name in (("M_DockService","M_DockWayfinding") if service_only else ("M_StationPlate","M_DockSign")):
    path=folder+"/"+name
    m=u.load_asset(path) if u.EditorAssetLibrary.does_asset_exist(path) else tools.create_asset(name,folder,u.Material,u.MaterialFactoryNew())
    existing=edit.get_material_property_input_node(m,prop.MP_BASE_COLOR)
    if existing:
        if name=="M_StationPlate":
            # The vertex colour expression exposes its RGB output on the unnamed pin.
            inputs=edit.get_inputs_for_material_expression(m,existing)
            if not any(isinstance(n,u.MaterialExpressionVertexColor) for n in inputs):
                vertex=edit.create_material_expression(m,u.MaterialExpressionVertexColor,-520,-200)
                assert edit.connect_material_expressions(vertex,"",existing,"B")
                edit.recompile_material(m)
                assert u.EditorAssetLibrary.save_loaded_asset(m,False)
        continue
    def node(cls,x,y):
        return edit.create_material_expression(m,cls,x,y)
    def sample(tex,y,kind):
        n=node(u.MaterialExpressionTextureSample,-520,y)
        n.set_editor_property("texture",textures[tex])
        n.set_editor_property("sampler_type",kind)
        return n
    st=u.MaterialSamplerType
    sign=name in ("M_DockSign","M_DockWayfinding")
    plate="T_DockService" if name=="M_DockService" else "T_Plate"
    artwork="T_DockWaymarks" if name=="M_DockWayfinding" else "T_DockSigns"
    base=sample(artwork if sign else plate,0,st.SAMPLERTYPE_COLOR)
    color=base
    if not sign:
        color=node(u.MaterialExpressionMultiply,-240,0)
        assert edit.connect_material_expressions(base,"RGB",color,"A")
        assert edit.connect_material_expressions(node(u.MaterialExpressionVertexColor,-520,-200),"",color,"B")
        assert edit.connect_material_property(sample(plate+"Normal",230,st.SAMPLERTYPE_NORMAL),"RGB",prop.MP_NORMAL)
        assert edit.connect_material_property(sample(plate+"Rough",450,st.SAMPLERTYPE_LINEAR_COLOR),"R",prop.MP_ROUGHNESS)
    output="RGB" if sign else ""
    assert edit.connect_material_property(color,output,prop.MP_BASE_COLOR)
    ambient=node(u.MaterialExpressionMultiply,0,-180)
    ambient.set_editor_property("const_b",.35 if sign else .055)
    assert edit.connect_material_expressions(color,output,ambient,"A")
    assert edit.connect_material_property(ambient,"",prop.MP_EMISSIVE_COLOR)
    metal=node(u.MaterialExpressionConstant,-100,500)
    metal.set_editor_property("r",.25 if sign else .23 if name=="M_DockService" else .47)
    assert edit.connect_material_property(metal,"",prop.MP_METALLIC)
    edit.recompile_material(m)
    assert u.EditorAssetLibrary.save_loaded_asset(m,False)
