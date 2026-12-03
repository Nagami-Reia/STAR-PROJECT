"""Build the short-range volumetric mineral-dust material for Ochre Pit."""
import unreal as ue


edit=ue.MaterialEditingLibrary
assets=ue.EditorAssetLibrary
folder="/Game/Survey"
name="M_MineDustSightline"
material=assets.load_asset(folder+"/"+name) if assets.does_asset_exist(folder+"/"+name) else None
if material:
    edit.delete_all_material_expressions(material)
else:
    material=ue.AssetToolsHelpers.get_asset_tools().create_asset(name,folder,ue.Material,ue.MaterialFactoryNew())
material.set_editor_property("material_domain",ue.MaterialDomain.MD_POST_PROCESS)
material.set_editor_property("blendable_location",ue.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)


def node(cls,index):
    return edit.create_material_expression(material,cls,-820,120*index)


color=node(ue.MaterialExpressionSceneTexture,0)
color.set_editor_property("scene_texture_id",ue.SceneTextureId.PPI_POST_PROCESS_INPUT0)
depth=node(ue.MaterialExpressionSceneDepth,1)
screen=node(ue.MaterialExpressionScreenPosition,2)
inputs=[("Background",color,"Color"),("DepthCm",depth,""),("ScreenUV",screen,"ViewportUV")]
for i,param in enumerate(["Eye","Front","Right","Up","Dust0","Dust1","Dust2","Dust3","Dust4","Dust5","Ground","Haze"]):
    value=node(ue.MaterialExpressionVectorParameter,i+3)
    value.set_editor_property("parameter_name",param)
    value.set_editor_property("default_value",ue.LinearColor(0.,0.,0.,0.))
    inputs.append((param,value,"RGBA"))
shader=edit.create_material_expression(material,ue.MaterialExpressionCustom,-220,0)
pins=[]
for label,_,_ in inputs:
    p=ue.CustomInput();p.set_editor_property("input_name",label);pins.append(p)
shader.set_editor_property("inputs",pins)
shader.set_editor_property("output_type",ue.CustomMaterialOutputType.CMOT_FLOAT3)
shader.set_editor_property("code","""
float2 uv=ScreenUV.xy*2.0-1.0;
float3 ray=normalize(Front.xyz+Right.xyz*uv.x*Right.w-Up.xyz*uv.y*Up.w);
float lengthM=min(190.0, max(0.0,DepthCm*.01)/max(.18,dot(ray,Front.xyz)));
// Intersect the modeled loading ground before sampling. Nearby poles and walls terminate at scene depth.
float2 inv=(step(0.,ray.xy)*2.-1.)/max(abs(ray.xy),.00001);
float2 a=(float2(76.,-8.)-Eye.xy)*inv;
float2 b=(float2(134.,40.)-Eye.xy)*inv;
float2 enters=min(a,b), exits=max(a,b);
float start=max(0.,max(enters.x,enters.y)), end=min(lengthM,min(exits.x,exits.y));
if(end<=start) return Background.rgb;
float4 bands[6]={Dust0,Dust1,Dust2,Dust3,Dust4,Dust5};
float ds=(end-start)/20.,tau=0.;
[unroll] for(int i=0;i<20;++i)
{
    float3 p=Eye.xyz+ray*(start+(i+.5)*ds);
    float row=(40.-p.y)/2.-.5;
    int lower=(int)floor(row), a0=clamp(lower,0,23), a1=clamp(lower+1,0,23);
    float kg0=lower>=0?bands[a0/4][a0%4]:0.;
    float kg1=lower+1<24?bands[a1/4][a1%4]:0.;
    float height=p.z-(Ground.x+(p.x-105.)*Ground.y+(p.y-14.)*Ground.z);
    float grain=lerp(kg0,kg1,frac(row));
    tau+=ds*(430./174.)*grain*saturate(1.-abs(p.x-105.)/29.)*exp(-max(0.,height)/3.);
}
return lerp(Haze.rgb,Background.rgb,exp(-min(18.,tau)));
""")
for label,source,out in inputs:
    assert edit.connect_material_expressions(source,out,shader,label),label
assert edit.connect_material_property(shader,"",ue.MaterialProperty.MP_EMISSIVE_COLOR)
edit.recompile_material(material)
assert assets.save_loaded_asset(material,False)
ue.log("Saved Redbank line-of-sight material")
