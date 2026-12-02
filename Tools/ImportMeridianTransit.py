"""Import the Meridian transit kit into UE and bind its hard-surface finishes."""
from pathlib import Path
import unreal as u

source = Path(__file__).resolve().parents[1] / "ArtSource" / "MeridianTransit"
folder = "/Game/Survey/Port/Transit"
assets = u.AssetToolsHelpers.get_asset_tools()
lib = u.EditorAssetLibrary
edit = u.MaterialEditingLibrary
lib.make_directory(folder)
u.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")

# Linear reflectances. A faint fill keeps instrumentation and seat forms legible
# while travelling between the widely spaced maintenance lamps.
palette = {
    "Porcelain": ((.32,.41,.45),.22,.43,.14), "Graphite": ((.009,.016,.023),.015,.76,.31),
    "Titanium": ((.12,.16,.19),.55,.43,.19), "Upholstery": ((.021,.132,.215),.015,.68,.32),
    "SafetyGrip": ((.50,.67,.041),.12,.51,.26), "Clear": ((.14,.39,.51),.02,.15,.03),
    "Azure": ((.075,.51,.95),.08,.27,3.3), "Diffuser": ((.77,.93,.97),.05,.26,2.9),
    "Courtesy": ((1.,.77,.47),.03,.31,3.1), "LineLight": ((.015,.74,.59),.04,.32,2.6),
    "Iris": ((.40,.20,.95),.04,.32,2.6), "Foliage": ((.055,.23,.12),.04,.46,.22)
}


def bind(mat, node, slot):
    assert edit.connect_material_property(node,"",getattr(u.MaterialProperty,"MP_"+slot))


def constant(mat,value,slot,y):
    rgb=isinstance(value,tuple)
    node=edit.create_material_expression(mat,u.MaterialExpressionConstant3Vector if rgb else
                                         u.MaterialExpressionConstant,-230,y)
    node.set_editor_property("constant" if rgb else "r",u.LinearColor(*value,1.) if rgb else value)
    bind(mat,node,slot)


materials={}
for name,(rgb,metal,rough,glow) in palette.items():
    path=folder+"/M_"+name
    mat=lib.load_asset(path) if lib.does_asset_exist(path) else assets.create_asset(
        "M_"+name,folder,u.Material,u.MaterialFactoryNew())
    edit.delete_all_material_expressions(mat)
    mat.set_editor_property("used_with_instanced_static_meshes",True)
    if name not in ("Graphite","Upholstery","Titanium","Porcelain"):
        constant(mat,rgb,"BASE_COLOR",0)
    constant(mat,metal,"METALLIC",110)
    constant(mat,{"Graphite":.035,"Upholstery":.15,"Porcelain":.28}.get(name,.45),"SPECULAR",170)
    if name in ("Graphite","Upholstery","Titanium","Porcelain"):
        uv=edit.create_material_expression(mat,u.MaterialExpressionTextureCoordinate,-660,240)
        detail=edit.create_material_expression(mat,u.MaterialExpressionCustom,-320,240)
        pin=u.CustomInput()
        pin.set_editor_property("input_name","UV")
        detail.set_editor_property("inputs",[pin])
        detail.set_editor_property("output_type",u.CustomMaterialOutputType.CMOT_FLOAT1)
        # Analytically fade the fine grain when it becomes sub-pixel.
        detail.set_editor_property("code",f"""
float2 f=UV*float2(83,137);
float2 fade=saturate(1-fwidth(f)*2);
return {rough}+.065*sin(6.283*f.x)*fade.x+.035*cos(6.283*f.y)*fade.y;
""")
        assert edit.connect_material_expressions(uv,"",detail,"UV")
        bind(mat,detail,"ROUGHNESS")
        # Albedo and relief of the panel joins survive the fixed exposure used
        # in the game. UVs are metre-scaled on each fabrication face.
        panel=edit.create_material_expression(mat,u.MaterialExpressionCustom,-310,-100)
        uv_pin=u.CustomInput()
        uv_pin.set_editor_property("input_name","UV")
        panel.set_editor_property("inputs",[uv_pin])
        panel.set_editor_property("output_type",u.CustomMaterialOutputType.CMOT_FLOAT3)
        if name=="Upholstery":
            pattern="""
float2 f=UV*float2(80,116);
float2 fade=saturate(1-fwidth(f)*2);
float gain=.89+.09*sin(6.283*f.x)*fade.x+.07*cos(6.283*f.y)*fade.y;
"""
        else:
            pattern="""
float2 q=UV/float2(1.84,.72);
q.x+=.33*fmod(abs(floor(q.y)),3);
float2 m=(.5-abs(frac(q)-.5))*float2(1.84,.72);
float d=min(m.x,m.y);
float aa=max(.0007,fwidth(d));
float seam=smoothstep(.002-aa,.004+aa,d);
float lip=1-smoothstep(.0005,.003+aa,abs(d-.007));
float batch=frac(sin(dot(floor(q),float2(45.9,17.7)))*4375.1);
float bolt=1-smoothstep(.002,.007+aa,length(m-float2(.028,.026)));
float gain=(.89+.09*batch)*(.52+.48*seam)+.09*lip-.37*bolt;
"""
        panel.set_editor_property("code",pattern+f"return gain*float3({rgb[0]},{rgb[1]},{rgb[2]});")
        assert edit.connect_material_expressions(uv,"",panel,"UV")
        bind(mat,panel,"BASE_COLOR")
    else:
        constant(mat,rough,"ROUGHNESS",240)
    if name=="Clear":
        mat.set_editor_property("blend_mode",u.BlendMode.BLEND_TRANSLUCENT)
        # Both sides of a solid pane contribute; keep the view through car and platform clear.
        mat.set_editor_property("two_sided",False)
        mat.set_editor_property("translucency_lighting_mode",u.TranslucencyLightingMode.TLM_SURFACE)
        fresnel=edit.create_material_expression(mat,u.MaterialExpressionFresnel,-550,420)
        tint=edit.create_material_expression(mat,u.MaterialExpressionLinearInterpolate,-230,420)
        tint.set_editor_property("const_a",.12)
        tint.set_editor_property("const_b",.48)
        assert edit.connect_material_expressions(fresnel,"",tint,"Alpha")
        bind(mat,tint,"OPACITY")
    constant(mat,tuple(c*glow for c in rgb),"EMISSIVE_COLOR",550)
    edit.recompile_material(mat)
    assert lib.save_loaded_asset(mat,False)
    materials[name]=mat

for file in sorted(source.glob("SM_*.fbx")):
    task=u.AssetImportTask()
    task.filename=str(file)
    task.destination_path=folder
    task.automated=True
    task.replace_existing=True
    options=u.FbxImportUI()
    options.import_materials=False
    options.import_textures=False
    options.static_mesh_import_data.auto_generate_collision=False
    options.static_mesh_import_data.generate_lightmap_u_vs=False
    task.options=options
    assets.import_asset_tasks([task])
    mesh=lib.load_asset(folder+"/"+file.stem)
    assert mesh,file
    if file.stem in ("SM_SlidingLeaf","SM_TransitPlatform"):
        count=u.get_editor_subsystem(u.StaticMeshEditorSubsystem).get_convex_collision_count(mesh)
        assert count >= (1 if file.stem=="SM_SlidingLeaf" else 10),(file,count)
        mesh.get_editor_property("body_setup").set_editor_property(
            "collision_trace_flag",u.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    for i,slot in enumerate(mesh.get_editor_property("static_materials")):
        mesh.set_material(i,materials[str(slot.get_editor_property("imported_material_slot_name"))])
    if file.stem=="SM_BoardingSill":
        mesh.get_editor_property("body_setup").set_editor_property(
            "collision_trace_flag",u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    assert lib.save_loaded_asset(mesh,False)
    bounds=mesh.get_bounds()
    print("TRANSIT_IMPORT",file.stem,bounds.origin,bounds.box_extent)
print("TRANSIT_ASSETS_READY")
