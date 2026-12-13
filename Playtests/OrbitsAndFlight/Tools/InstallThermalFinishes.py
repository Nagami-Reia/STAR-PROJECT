"""Build the glass inspection port and original second-surface radiator tile finishes."""
from pathlib import Path
import unreal as ue

PROJECT=Path(__file__).resolve().parents[1]
DEST="/Game/Survey/Architecture/FieldInstruments"
EDIT=ue.MaterialEditingLibrary
LIB=ue.EditorAssetLibrary
ASSETS=ue.AssetToolsHelpers.get_asset_tools()
P=ue.MaterialProperty

FROST_FRONT="""
float2 edge=min(UV,1.-UV);
float distanceToSeal=min(edge.x,edge.y);
float rim=1.-smoothstep(.02,.285,distanceToSeal);
float front=clamp(.09+.62*(1.-rim)+.37*(1.-Grain)+.07*UV.x,.02,1.1);
float crystals=saturate(Grain*1.48+.12);
float film=smoothstep(front-.135,front+.045,Ice)*smoothstep(0.,.07,Ice);
return film*crystals*(.39+.61*rim);
"""
PANE_OPACITY="return saturate(.128+.805*C+.084*W);"
PANE_ROUGHNESS="return clamp(.121+.695*C-.071*W,.052,.86);"


def surface(name):
    LIB.make_directory(DEST)
    m=ue.load_asset(DEST+"/"+name) if LIB.does_asset_exist(DEST+"/"+name) else ASSETS.create_asset(name,DEST,ue.Material,ue.MaterialFactoryNew())
    EDIT.delete_all_material_expressions(m)
    return m


def scalar(mat,name,value,x,y):
    node=EDIT.create_material_expression(mat,ue.MaterialExpressionScalarParameter,x,y)
    node.set_editor_property("parameter_name",name);node.set_editor_property("default_value",value)
    return node


def custom(mat,code,inputs,kind,x,y):
    node=EDIT.create_material_expression(mat,ue.MaterialExpressionCustom,x,y)
    pins=[]
    for name,_,_ in inputs:
        pin=ue.CustomInput();pin.set_editor_property("input_name",name);pins.append(pin)
    node.set_editor_property("inputs",pins);node.set_editor_property("code",code);node.set_editor_property("output_type",kind)
    for name,arg,pin in inputs:assert EDIT.connect_material_expressions(arg,pin,node,name)
    return node


def install():
    one=ue.CustomMaterialOutputType.CMOT_FLOAT1
    three=ue.CustomMaterialOutputType.CMOT_FLOAT3
    m=surface("M_SampleWindow")
    m.set_editor_property("blend_mode",ue.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("two_sided",True)
    m.set_editor_property("translucency_lighting_mode",ue.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    t=ue.AssetImportTask();t.filename=str(PROJECT/"ArtSource/Architecture/FieldInstruments/InspectionFrost.png")
    t.destination_path=DEST;t.destination_name="T_InspectionFrost";t.automated=True;t.replace_existing=True;t.save=False
    ASSETS.import_asset_tasks([t])
    tex=ue.load_asset(DEST+"/T_InspectionFrost")
    tex.set_editor_property("srgb",False);tex.set_editor_property("compression_settings",ue.TextureCompressionSettings.TC_MASKS)
    tex.set_editor_property("address_x",ue.TextureAddress.TA_CLAMP);tex.set_editor_property("address_y",ue.TextureAddress.TA_CLAMP)
    assert LIB.save_loaded_asset(tex,False)
    pic=EDIT.create_material_expression(m,ue.MaterialExpressionTextureSample,-720,-240)
    pic.texture=tex;pic.sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_MASKS
    ice=scalar(m,"FrostFraction",0.,-720,0)
    water=scalar(m,"WaterFraction",0.,-720,220)
    coord=EDIT.create_material_expression(m,ue.MaterialExpressionTextureCoordinate,-720,400)
    covered=custom(m,FROST_FRONT,[("Ice",ice,""),("UV",coord,""),("Grain",pic,"R")],one,-350,0)
    inputs=[("C",covered,""),("W",water,"")]
    for text,prop,output,y in [
        ("return lerp(float3(.07,.135,.144),float3(.69,.80,.82),C);",P.MP_BASE_COLOR,three,-220),
        (PANE_OPACITY,P.MP_OPACITY,one,-30),
        (PANE_ROUGHNESS,P.MP_ROUGHNESS,one,130)]:
        assert EDIT.connect_material_property(custom(m,text,inputs,output,-60,y),"",prop)
    EDIT.recompile_material(m);assert LIB.save_loaded_asset(m,False)
    m=surface("M_SecondSurfaceRadiator")
    vertex=EDIT.create_material_expression(m,ue.MaterialExpressionPreSkinnedPosition,-880,0)
    local=EDIT.create_material_expression(m,ue.MaterialExpressionVertexInterpolator,-650,0)
    assert EDIT.connect_material_expressions(vertex,"",local,"")
    tile=custom(m,"""
float2 p=float2(Local.x/.94544,Local.y); // centimetres on the tilted heat-rejection face
float2 dim=float2(22.0,17.4);
float2 cell=floor(p/dim),f=frac(p/dim);
float2 edge=min(f,1.-f)*dim;
float pixel=max(.015,max(length(ddx(p)),length(ddy(p))));
float seam=(1.-smoothstep(.07,.18+pixel*.38,min(edge.x,edge.y)))*(1.-smoothstep(.9,4.,pixel));
float id=frac(sin(dot(cell,float2(36.91,78.23)))*17393.);
return float3(seam,id,smoothstep(.957,.998,id));
""",[("Local",local,"")],three,-390,0)
    for text,prop,output,y in [
        ("float3 tile=lerp(float3(.62,.66,.64),float3(.48,.43,.31),S.z)*(.93+.08*S.y);return lerp(tile,float3(.075,.084,.085),S.x);",P.MP_BASE_COLOR,three,-260),
        ("return lerp(.36+.095*S.y,.68,S.x);",P.MP_ROUGHNESS,one,0),
        ("return lerp(.62,.24,S.x);",P.MP_METALLIC,one,170)]:
        assert EDIT.connect_material_property(custom(m,text,[("S",tile,"")],output,-95,y),"",prop)
    EDIT.recompile_material(m);assert LIB.save_loaded_asset(m,False)
    ue.log("THERMAL_FINISHES_READY")
    return DEST+"/M_SampleWindow"
