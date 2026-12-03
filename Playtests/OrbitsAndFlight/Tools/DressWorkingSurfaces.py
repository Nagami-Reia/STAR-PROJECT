"""Apply metre-scale slab seams, coated markings and aggregate to working sites."""
from pathlib import Path
import unreal as ue

library=ue.MaterialEditingLibrary
source=(Path(__file__).with_name("SurfaceShaders")/"WorkingSurface.ush").read_text()
base,rough,normal=(ue.MaterialProperty.MP_BASE_COLOR,ue.MaterialProperty.MP_ROUGHNESS,ue.MaterialProperty.MP_NORMAL)


def connect(left,right,name,output=""):
    assert library.connect_material_expressions(left,output,right,name)


def custom(material,output,code,inputs,x,y):
    node=library.create_material_expression(material,ue.MaterialExpressionCustom,x,y)
    pins=[]
    for key,_ in inputs:
        pin=ue.CustomInput()
        pin.set_editor_property("input_name",key)
        pins.append(pin)
    node.set_editor_property("inputs",pins)
    node.set_editor_property("output_type",output)
    node.set_editor_property("code",code)
    for key,value in inputs:
        connect(value,node,key)
    return node


for index,name,tile in ((0,"Asphalt","DeckGrit"),(1,"Concrete","Aggregate"),(2,"Paint","DeckGrit")):
    m=ue.load_asset("/Game/Survey/Port/M_"+name)
    tint=library.get_material_property_input_node(m,base)
    if isinstance(tint,ue.MaterialExpressionComponentMask) and tint.get_editor_property("desc")=="Working surface pigment":
        result=library.get_inputs_for_material_expression(m,tint)[0]
        result.set_editor_property("code",source)
    else:
        def node(cls,x,y):
            return library.create_material_expression(m,cls,x,y)
        position=node(ue.MaterialExpressionWorldPosition,-1150,250)
        anchor=node(ue.MaterialExpressionActorPositionWS,-1150,400)
        relative=node(ue.MaterialExpressionSubtract,-900,250)
        connect(position,relative,"A","XYZ"); connect(anchor,relative,"B")
        uv=custom(m,ue.CustomMaterialOutputType.CMOT_FLOAT2,
                  "float3 n=abs(Parameters.TangentToWorld[2].xyz); return n.x>n.y && n.x>n.z ? P.yz : n.y>n.z ? P.xz : P.xy;",
                  [("P",relative)],-670,260)
        kind=node(ue.MaterialExpressionConstant,-670,430)
        kind.set_editor_property("r",index)
        result=custom(m,ue.CustomMaterialOutputType.CMOT_FLOAT4,source,[("UV",uv),("Tint",tint),("Kind",kind)],-390,50)
        for prop,channels,label in ((base,"rgb","Working surface pigment"),(rough,"a","Working surface roughness")):
            mask=node(ue.MaterialExpressionComponentMask,-130,100 if prop==base else 225)
            for ch in "rgba":
                mask.set_editor_property(ch,ch in channels)
            mask.set_editor_property("desc",label)
            connect(result,mask,"")
            assert library.connect_material_property(mask,"",prop)
        local_uv=custom(m,ue.CustomMaterialOutputType.CMOT_FLOAT2,"return UV/42.;",[("UV",uv)],-380,520)
        tex=node(ue.MaterialExpressionTextureSample,-150,510)
        tex.set_editor_property("texture",ue.load_asset("/Game/Survey/SettlementArt/Finishes/T_"+tile+"_Normal"))
        tex.set_editor_property("sampler_type",ue.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        connect(local_uv,tex,"UVs")
        relief=custom(m,ue.CustomMaterialOutputType.CMOT_FLOAT3,"return normalize(float3(N.xy*.42,N.z));",
                      [("N",tex)],90,475)
        assert library.connect_material_property(relief,"",normal)
    library.recompile_material(m)
    assert ue.EditorAssetLibrary.save_loaded_asset(m,False)
    ue.log("Working surface saved: "+name)
