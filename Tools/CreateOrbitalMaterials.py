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
if "-HabitatFabric" in u.SystemLibrary.get_command_line():
    textures_to_import = ()
    materials = ("M_HabitatFabric",)
elif "-ReceivingSigns" in u.SystemLibrary.get_command_line():
    textures_to_import = ("T_ReceivingSigns",)
    materials = ("M_ReceivingSigns",)
elif service_only:
    textures_to_import = ("T_DockService", "T_DockServiceRough", "T_DockServiceNormal", "T_DockWaymarks")
    materials = ("M_DockService", "M_DockWayfinding")
else:
    textures_to_import = ("T_Plate", "T_PlateRough", "T_PlateNormal", "T_DockSigns")
    materials = ("M_StationPlate", "M_DockSign")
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

for name in materials:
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
    if name=="M_HabitatFabric":
        # Share a matte woven finish across mattresses, pillows, covers and seats.
        weave=node(u.MaterialExpressionCustom,-410,0)
        pin=u.CustomInput()
        pin.set_editor_property("input_name","UV")
        weave.set_editor_property("inputs",[pin])
        weave.set_editor_property("output_type",u.CustomMaterialOutputType.CMOT_FLOAT1)
        weave.set_editor_property("code","float2 f=UV*float2(440,638); float2 a=saturate(1-2*fwidth(f)); return .92+.04*a.x*cos(6.283*f.x)+.04*a.y*cos(6.283*f.y);")
        assert edit.connect_material_expressions(node(u.MaterialExpressionTextureCoordinate,-680,10),"",weave,"UV")
        tint=node(u.MaterialExpressionMultiply,-160,20)
        assert edit.connect_material_expressions(node(u.MaterialExpressionVertexColor,-425,-180),"",tint,"A")
        assert edit.connect_material_expressions(weave,"",tint,"B")
        assert edit.connect_material_property(tint,"",prop.MP_BASE_COLOR)
        for y,value,output in ((210,.86,prop.MP_ROUGHNESS),(350,.18,prop.MP_SPECULAR)):
            scalar=node(u.MaterialExpressionConstant,-160,y)
            scalar.set_editor_property("r",value)
            assert edit.connect_material_property(scalar,"",output)
        edit.recompile_material(m)
        assert u.EditorAssetLibrary.save_loaded_asset(m,False)
        continue
    def sample(tex,y,kind):
        n=node(u.MaterialExpressionTextureSample,-520,y)
        n.set_editor_property("texture",textures[tex])
        n.set_editor_property("sampler_type",kind)
        return n
    st=u.MaterialSamplerType
    sign=name in ("M_DockSign","M_DockWayfinding","M_ReceivingSigns")
    plate="T_DockService" if name=="M_DockService" else "T_Plate"
    artwork={"M_DockWayfinding":"T_DockWaymarks", "M_ReceivingSigns":"T_ReceivingSigns"}.get(name,"T_DockSigns")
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
