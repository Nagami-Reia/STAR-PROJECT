"""Unreal materials for the field operator's face, eye shield and woven outer suit."""
from pathlib import Path
import unreal as ue

FOLDER = "/Game/Survey/Crew/Finishes"
ART = Path(__file__).resolve().parents[1] / "ArtSource/Crew/Finishes"
E = ue.MaterialEditingLibrary
L = ue.EditorAssetLibrary
A = ue.AssetToolsHelpers.get_asset_tools()
P = ue.MaterialProperty


def create(name, cls, factory):
    path = FOLDER + "/" + name
    return ue.load_asset(path) if L.does_asset_exist(path) else A.create_asset(name, FOLDER, cls, factory)


def texture(name):
    return ue.load_asset(FOLDER + "/" + name)


def node(m, cls, x, y, **properties):
    n = E.create_material_expression(m, cls, x, y)
    for key, value in properties.items():
        n.set_editor_property(key, value)
    return n


def save(m):
    E.recompile_material(m)
    assert L.save_loaded_asset(m, False)
    return m


def skin():
    m = create("M_FieldOperator", ue.Material, ue.MaterialFactoryNew())
    if E.get_material_property_input_node(m, P.MP_BASE_COLOR):
        return m
    m.set_editor_property("used_with_skeletal_mesh", True)
    photo = node(m, ue.MaterialExpressionTextureSample, -390, -50, texture=texture("T_OperatorPortrait"))
    assert E.connect_material_property(photo, "RGB", P.MP_BASE_COLOR)
    for i, (value, prop) in enumerate(((.54, P.MP_ROUGHNESS), (.29, P.MP_SPECULAR))):
        assert E.connect_material_property(node(m, ue.MaterialExpressionConstant, -280, 240+i*85, r=value), "", prop)
    return save(m)


def visor():
    # The pressure bubble and its separate curved sun filter both transmit light.
    m = create("M_AmberEyeShield", ue.Material, ue.MaterialFactoryNew())
    if E.get_material_property_input_node(m, P.MP_OPACITY):
        return m
    m.set_editor_property("used_with_skeletal_mesh", True)
    m.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("translucency_lighting_mode", ue.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    tint = node(m, ue.MaterialExpressionConstant3Vector, -380, -210, constant=ue.LinearColor(.43,.275,.12,1.))
    fresnel = node(m, ue.MaterialExpressionFresnel, -620, 50, exponent=3.6)
    shade = node(m, ue.MaterialExpressionLinearInterpolate, -350, 50, const_a=.095, const_b=.59)
    assert E.connect_material_property(tint, "", P.MP_BASE_COLOR)
    assert E.connect_material_expressions(fresnel, "", shade, "Alpha")
    assert E.connect_material_property(shade, "", P.MP_OPACITY)
    assert E.connect_material_property(node(m, ue.MaterialExpressionConstant,-240,230,r=.085),"",P.MP_ROUGHNESS)
    return save(m)


def textile():
    m = create("M_FieldTextile", ue.Material, ue.MaterialFactoryNew())
    if E.get_material_property_input_node(m, P.MP_BASE_COLOR):
        return m
    m.set_editor_property("used_with_skeletal_mesh", True)
    position = node(m, ue.MaterialExpressionPreSkinnedPosition, -1060,-510)
    local = node(m, ue.MaterialExpressionVertexInterpolator, -805,-510)
    assert E.connect_material_expressions(position, "", local, "VS")
    pigment = node(m, ue.MaterialExpressionVectorParameter, -750,-190, parameter_name="Pigment",
                   default_value=ue.LinearColor(.43,.36,.28,1.))
    cloth = node(m, ue.MaterialExpressionTextureObjectParameter, -780,50, parameter_name="Cloth",
                 texture=texture("T_FieldCoverGrain"),sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    shade = node(m, ue.MaterialExpressionCustom, -260,-290,output_type=ue.CustomMaterialOutputType.CMOT_FLOAT3)
    pins = []
    for name in ("P","Tint","Cloth"):
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    shade.set_editor_property("inputs", pins)
    shade.set_editor_property("code", """
        float3 w = abs(cross(ddx(P),ddy(P)));
        w = pow(w / max(max(w.x,max(w.y,w.z)),0.0001),3.);
        w /= max(dot(w,1.),0.0001);
        float3 q = P / 31.;
        float g = w.x * Texture2DSample(Cloth,ClothSampler,q.yz).r
                + w.y * Texture2DSample(Cloth,ClothSampler,q.xz+float2(.37,.22)).r
                + w.z * Texture2DSample(Cloth,ClothSampler,q.xy+float2(.63,.34)).r;
        float low = 1.-smoothstep(12.,59.,P.z);
        float3 textile = Tint * clamp(.98 + (g-.5)*2.15,.38,1.5);
        return lerp(textile,float3(.235,.151,.080),low*(.18+.35*saturate((.51-g)*2.)));
    """)
    for source, target in ((local,"P"), (pigment,"Tint"), (cloth,"Cloth")):
        assert E.connect_material_expressions(source,"",shade,target)
    rough = node(m,ue.MaterialExpressionScalarParameter,-350,180,parameter_name="Roughness",default_value=.84)
    uv = node(m,ue.MaterialExpressionTextureCoordinate,-865,330,u_tiling=3.,v_tiling=3.)
    relief = node(m,ue.MaterialExpressionTextureSampleParameter2D,-520,340,parameter_name="Relief",
                  texture=texture("T_FieldCoverNormal"),sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    assert E.connect_material_expressions(uv,"",relief,"UVs")
    for n, output, prop in ((shade,"",P.MP_BASE_COLOR),(rough,"",P.MP_ROUGHNESS),(relief,"RGB",P.MP_NORMAL)):
        assert E.connect_material_property(n,output,prop)
    return save(m)


def import_finish(file):
    portrait = file.stem=="T_OperatorPortrait"
    if portrait or not L.does_asset_exist(FOLDER + "/" + file.stem):
        task=ue.AssetImportTask()
        task.filename=str(file)
        task.destination_path=FOLDER
        task.automated=True
        task.replace_existing=portrait
        task.replace_existing_settings=False
        task.save=True
        A.import_asset_tasks([task])
        assert task.imported_object_paths, file.name
    t=texture(file.stem)
    t.set_editor_property("srgb", portrait)
    if portrait:
        t.set_editor_property("lod_group", ue.TextureGroup.TEXTUREGROUP_CHARACTER)
        t.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_BC7)
        t.set_editor_property("mip_gen_settings", ue.TextureMipGenSettings.TMGS_SHARPEN4)
    elif file.stem.endswith("Normal"):
        t.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_NORMALMAP)
    assert L.save_loaded_asset(t, False)


def install():
    L.make_directory(FOLDER)
    for file in sorted(ART.glob("T_*.png")):
        import_finish(file)
    return skin(), visor(), textile()
