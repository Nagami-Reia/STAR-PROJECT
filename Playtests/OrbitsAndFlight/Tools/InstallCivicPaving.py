"""Build staggered cast paving with real aggregate, brushed joints and distance filtering."""
from pathlib import Path
import unreal as ue

LIB=ue.EditorAssetLibrary
EDIT=ue.MaterialEditingLibrary
P=ue.MaterialProperty
DEST="/Game/Survey/Architecture/Finishes"
name="M_CivicPaving"
mat=ue.load_asset(DEST+"/"+name) if LIB.does_asset_exist(DEST+"/"+name) else ue.AssetToolsHelpers.get_asset_tools().create_asset(name,DEST,ue.Material,ue.MaterialFactoryNew())
EDIT.delete_all_material_expressions(mat)


def custom(code,inputs,kind,x,y):
    c=EDIT.create_material_expression(mat,ue.MaterialExpressionCustom,x,y)
    pins=[]
    for key,node,output in inputs:
        pin=ue.CustomInput();pin.set_editor_property("input_name",key);pins.append(pin)
    c.set_editor_property("inputs",pins)
    c.set_editor_property("output_type",kind);c.set_editor_property("code",code)
    for key,node,output in inputs:assert EDIT.connect_material_expressions(node,output,c,key)
    return c


uv=EDIT.create_material_expression(mat,ue.MaterialExpressionTextureCoordinate,-1100,0)
params=[("CivicUV",uv,"")]
f2=ue.CustomMaterialOutputType.CMOT_FLOAT2
f3=ue.CustomMaterialOutputType.CMOT_FLOAT3
uvscan=custom("""
float2 metres=CivicUV/.72;
float row=floor(metres.y/.60);
float2 cell=floor(float2(metres.x/1.2+frac(row*.5),row));
float h=frac(sin(dot(cell,float2(15.27,61.19)))*14967.);
return metres/1.59+float2(h,frac(h*7.));
""",params,f2,-870,-260)
relief=custom("""
float2 metres=CivicUV/.72;
float row=floor(metres.y/.60);
float2 grid=float2(metres.x/1.20+frac(row*.5),metres.y/.60);
float2 cell=floor(grid),f=frac(grid);
float2 dist=min(f,1.-f)*float2(1.20,.60);
float e=min(dist.x,dist.y);
float pixel=max(.001,max(length(ddx(metres)),length(ddy(metres))));
float joint=(1.-smoothstep(.0035,.010+pixel*.45,e))*(1.-smoothstep(.022,.16,pixel));
float value=frac(sin(dot(cell,float2(15.27,61.19)))*14967.);
float age=.91+.18*value;
float run=sin(.062*metres.x+.017*metres.y)+.6*sin(.117*metres.x-.078*metres.y);
return float3(joint,age+.055*run, e);
""",params,f3,-650,130)


def sample(label,typ,y):
    s=EDIT.create_material_expression(mat,ue.MaterialExpressionTextureSample,-520,y)
    s.texture=ue.load_asset(DEST+"/T_Precast"+label)
    s.sampler_type=typ
    assert EDIT.connect_material_expressions(uvscan,"",s,"UVs")
    return s


colour=sample("Color",ue.MaterialSamplerType.SAMPLERTYPE_COLOR,-240)
normal=sample("Normal",ue.MaterialSamplerType.SAMPLERTYPE_NORMAL,330)
rough=sample("ORM",ue.MaterialSamplerType.SAMPLERTYPE_MASKS,540)
out=custom("""
float grey=dot(Stone,float3(.25,.58,.17));
float3 pavement=lerp(Stone,float3(grey*.92,grey,grey*1.06),.63);
float3 joint=float3(.039,.035,.029)+Stone*.12;
return lerp(pavement*(Block.y*.71),joint,Block.x);
""",[("Stone",colour,"RGB"),("Block",relief,"")],f3,-135,-150)
n=custom("""
float2 metres=CivicUV/.72;
float row=floor(metres.y/.60);
float2 f=frac(float2(metres.x/1.20+frac(row*.5),metres.y/.60));
float2 dist=min(f,1.-f)*float2(1.20,.60);
float2 axis=dist.x<dist.y?float2(sign(.5-f.x),0.):float2(0.,sign(.5-f.y));
float bevel=(1.-smoothstep(.003,.012,min(dist.x,dist.y)))*(1.-smoothstep(.01,.07,max(length(ddx(metres)),length(ddy(metres)))));
return normalize(float3(N.xy*.49-axis*.31*bevel,max(.55,N.z)));
""",[("CivicUV",uv,""),("N",normal,"RGB")],f3,-135,210)
for node,pin,prop in ((out,"",P.MP_BASE_COLOR),(n,"",P.MP_NORMAL),(rough,"G",P.MP_ROUGHNESS),(rough,"R",P.MP_AMBIENT_OCCLUSION)):
    assert EDIT.connect_material_property(node,pin,prop)
EDIT.recompile_material(mat)
assert LIB.save_loaded_asset(mat,False)
ue.log("CIVIC_PAVING_READY")
