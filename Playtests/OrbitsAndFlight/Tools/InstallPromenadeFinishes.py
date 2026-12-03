"""Install the wired canopy glass and municipal sign on the Meridian frontage."""
from pathlib import Path
import unreal as ue

PROJECT=Path(__file__).resolve().parents[1]
DEST="/Game/Survey/Architecture/PromenadeFrontage"
EDIT=ue.MaterialEditingLibrary
LIB=ue.EditorAssetLibrary
ASSETS=ue.AssetToolsHelpers.get_asset_tools()
P=ue.MaterialProperty


def material(name):
    m=ue.load_asset(DEST+"/"+name) if LIB.does_asset_exist(DEST+"/"+name) else ASSETS.create_asset(name,DEST,ue.Material,ue.MaterialFactoryNew())
    EDIT.delete_all_material_expressions(m)
    return m


def finish():
    LIB.make_directory(DEST)
    market="/Game/Survey/Architecture/ServiceMarket/Finishes/M_"
    result={key:market+key for key in ("MarketBlue","MarketCream")}
    source=PROJECT/"ArtSource/Architecture/PromenadeFrontage/PostFascia.png"
    task=ue.AssetImportTask();task.filename=str(source);task.destination_path=DEST
    task.destination_name="T_PostFascia";task.automated=True;task.replace_existing=True;task.save=False
    ASSETS.import_asset_tasks([task]);tex=ue.load_asset(DEST+"/T_PostFascia")
    for axis in ("address_x","address_y"):tex.set_editor_property(axis,ue.TextureAddress.TA_CLAMP)
    assert LIB.save_loaded_asset(tex,False)
    m=material("M_PostFascia")
    sample=EDIT.create_material_expression(m,ue.MaterialExpressionTextureSample,-265,-30);sample.texture=tex
    assert EDIT.connect_material_property(sample,"RGB",P.MP_BASE_COLOR)
    r=EDIT.create_material_expression(m,ue.MaterialExpressionConstant,-220,85);r.r=.73
    assert EDIT.connect_material_property(r,"",P.MP_ROUGHNESS)
    EDIT.recompile_material(m);assert LIB.save_loaded_asset(m,False)
    result["PostFascia"]=DEST+"/M_PostFascia"
    m=material("M_AmberWiredGlass")
    m.set_editor_property("blend_mode",ue.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("two_sided",True)
    m.set_editor_property("translucency_lighting_mode",ue.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    uv=EDIT.create_material_expression(m,ue.MaterialExpressionTextureCoordinate,-740,0)
    node=EDIT.create_material_expression(m,ue.MaterialExpressionCustom,-460,0)
    pin=ue.CustomInput();pin.set_editor_property("input_name","UV")
    node.set_editor_property("inputs",[pin]);node.set_editor_property("output_type",ue.CustomMaterialOutputType.CMOT_FLOAT3)
    node.set_editor_property("code","""
float2 q=UV*46., e=abs(frac(q+.5)-.5);
float fw=max(.008,max(fwidth(q.x),fwidth(q.y)));
float metal=(1.-smoothstep(.012,.027+fw*.47,min(e.x,e.y)))*(1.-smoothstep(.3,1.6,fw));
float dust=.4+.24*sin(UV.x*12.3+sin(UV.y*3.7))+.20*sin(UV.y*17.8+.97*UV.x);
return float3(metal,metal*.36+dust*.10,.25+.12*dust+.55*metal);
""")
    assert EDIT.connect_material_expressions(uv,"",node,"UV")
    for src,prop,typ,y in [
        ("return lerp(float3(.41,.27,.103),float3(.20,.19,.16),V.x);",P.MP_BASE_COLOR,ue.CustomMaterialOutputType.CMOT_FLOAT3,-100),
        ("return .13+V.y;",P.MP_ROUGHNESS,ue.CustomMaterialOutputType.CMOT_FLOAT1,40),
        ("return V.z;",P.MP_OPACITY,ue.CustomMaterialOutputType.CMOT_FLOAT1,180)]:
        expr=EDIT.create_material_expression(m,ue.MaterialExpressionCustom,-180,y)
        pin=ue.CustomInput();pin.set_editor_property("input_name","V")
        expr.set_editor_property("inputs",[pin]);expr.set_editor_property("code",src);expr.set_editor_property("output_type",typ)
        assert EDIT.connect_material_expressions(node,"",expr,"V")
        assert EDIT.connect_material_property(expr,"",prop)
    EDIT.recompile_material(m);assert LIB.save_loaded_asset(m,False)
    result["AmberWire"]=DEST+"/M_AmberWiredGlass"
    return result
