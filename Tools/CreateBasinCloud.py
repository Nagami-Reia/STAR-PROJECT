"""Author the Meridian cloud volume and the matching orbital terrain illumination."""
import unreal as u
from pathlib import Path

edit = u.MaterialEditingLibrary
prop = u.MaterialProperty
folder = "/Game/Survey/Atmosphere"
source = Path(__file__).with_name("SurfaceShaders")
common = (source/"MeridianWeather.ush").read_text(encoding="utf-8-sig")
noise_path = folder+"/T_CloudBillows"
u.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous([folder], False)
noise = (u.load_asset(noise_path) if u.EditorAssetLibrary.does_asset_exist(noise_path)
         else u.AssetToolsHelpers.get_asset_tools().duplicate_asset("T_CloudBillows",folder,u.load_asset("/Engine/EngineSky/VolumetricClouds/T_VolumeNoiseErosion32")))
if noise.get_editor_property("mip_gen_settings") != u.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE:
    noise.set_editor_property("mip_gen_settings", u.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE)
    assert u.EditorAssetLibrary.save_loaded_asset(noise,False)


def node(m,cls,x,y):
    return edit.create_material_expression(m,cls,x,y)


def pins(n, names):
    items = list(n.get_editor_property("inputs"))
    if len(items)==1 and str(items[0].get_editor_property("input_name")) in ("","None"):
        items=[]
    existing={str(i.get_editor_property("input_name")) for i in items}
    for name in names:
        if name not in existing:
            i=u.CustomInput()
            i.set_editor_property("input_name",name)
            items.append(i)
    n.set_editor_property("inputs",items)


def connect(src,out,dst,pin):
    assert edit.connect_material_expressions(src,out,dst,pin),pin


def volume_texture(m,x,y):
    t=node(m,u.MaterialExpressionTextureObject,x,y)
    t.set_editor_property("texture",noise)
    t.set_editor_property("sampler_type",u.MaterialSamplerType.SAMPLERTYPE_MASKS)
    return t


def actor_parameter(m,name,x,y,color):
    n=node(m,u.MaterialExpressionVectorParameter,x,y)
    n.set_editor_property("parameter_name",name)
    n.set_editor_property("default_value",u.LinearColor(*color))
    return n


def add_weather_offset(m,expression,x,y):
    if "WeatherOffsetKm" not in [str(i.get_editor_property("input_name")) for i in expression.get_editor_property("inputs")]:
        pins(expression,["WeatherOffsetKm"])
        connect(actor_parameter(m,"WeatherOffsetKm",x,y,(0.,0.,0.,0.)),"RGB",expression,"WeatherOffsetKm")


def update_ground(m):
    # Keep the existing regolith node and its normal/emission consumers.
    base=edit.get_material_property_input_node(m,prop.MP_BASE_COLOR)
    if "Q" not in [str(i.get_editor_property("input_name")) for i in base.get_editor_property("inputs")]:
        # Do the landing-area subtraction in LWC before entering the float shader.
        offset=node(m,u.MaterialExpressionConstant3Vector,-1150,530)
        offset.set_editor_property("constant",u.LinearColor(150000000,0,0,0))
        relative=node(m,u.MaterialExpressionSubtract,-900,460)
        connect(node(m,u.MaterialExpressionWorldPosition,-1150,390),"XYZ",relative,"A")
        connect(offset,"",relative,"B")
        pins(base,["Q"])
        connect(relative,"",base,"Q")
    prefix=m.get_path_name()+":"
    shadows=next((n for n in u.ObjectIterator(u.MaterialExpressionCustom)
                  if n.get_path_name().startswith(prefix) and n.get_editor_property("desc")=="Meridian orbital cloud transmission"),None)
    if shadows is None:
        shadows=node(m,u.MaterialExpressionCustom,-550,680)
        shadows.set_editor_property("desc","Meridian orbital cloud transmission")
        shadows.set_editor_property("output_type",u.CustomMaterialOutputType.CMOT_FLOAT1)
        pins(shadows,["P","SunWeight","Seconds","Billows"])
        connect(node(m,u.MaterialExpressionWorldPosition,-850,680),"XYZ",shadows,"P")
        connect(actor_parameter(m,"MeridianShadowSun",-850,800,(1.,0.,0.,0.)),"RGBA",shadows,"SunWeight")
        connect(node(m,u.MaterialExpressionTime,-850,900),"",shadows,"Seconds")
        connect(volume_texture(m,-850,1010),"",shadows,"Billows")
        pins(base,["CloudTransmission"])
        connect(shadows,"",base,"CloudTransmission")
    add_weather_offset(m,shadows,-850,1130)
    shadows.set_editor_property("code",common+"""
if(SunWeight.a<=0.) return 1.;
float3 km=P*.00001, sun=normalize(SunWeight.xyz);
float r=length(km), b=dot(km,sun);
float mu=b/r;
if(mu<=.015 || r>=1507.) return 1.;
// Intersect the shell in planet space. The camera-centred UE shadow map only
// covers the landing area; these taps follow the same cloud at orbital distance.
float nearKm=max(0.,(1503.-r)*(1503.+r)/(sqrt(max(0.,b*b+(1503.-r)*(1503.+r)))+b));
float farKm=(1507.-r)*(1507.+r)/(sqrt(max(0.,b*b+(1507.-r)*(1507.+r)))+b);
float stepKm=max(0.,farKm-nearKm)*.25;
float tau=0.;
float footprint=max(length(ddx(km)),length(ddy(km)));
[unroll] for(int k=0;k<4;++k) {
    float3 q=km+sun*(nearKm+(k+.5)*stepKm);
    float unusedVisibility;
    tau+=field.density(Billows,BillowsSampler,q,wind,saturate((length(q)-1503.)*.25),max(.20,footprint),unusedVisibility);
}
return 1.-SunWeight.a*smoothstep(.015,.13,mu)*(1.-exp(-1000.*stepKm*tau));
""")
    base.set_editor_property("code",(source/"Regolith.ush").read_text(encoding="utf-8-sig"))
    edit.recompile_material(m)
    assert u.EditorAssetLibrary.save_loaded_asset(m,False)


def update_cloud():
    asset=folder+"/M_BasinCloud"
    m=u.load_asset(asset) if u.EditorAssetLibrary.does_asset_exist(asset) else None
    if m is None:
        m=u.AssetToolsHelpers.get_asset_tools().create_asset("M_BasinCloud",folder,u.Material,u.MaterialFactoryNew())
    m.set_editor_property("used_with_volumetric_cloud",True)
    m.set_editor_property("blend_mode",u.BlendMode.BLEND_ADDITIVE)
    m.set_editor_property("material_domain",u.MaterialDomain.MD_VOLUME)
    m.set_editor_property("shading_model",u.MaterialShadingModel.MSM_DEFAULT_LIT)
    density=edit.get_material_property_input_node(m,prop.MP_SUBSURFACE_COLOR)
    if density is None:
        pos=node(m,u.MaterialExpressionWorldPosition,-700,0)
        layer=node(m,u.MaterialExpressionCloudSampleAttribute,-700,230)
        density=node(m,u.MaterialExpressionCustom,-340,0)
        density.set_editor_property("output_type",u.CustomMaterialOutputType.CMOT_FLOAT1)
        pins(density,["P","Seconds","LayerHeight"])
        connect(pos,"XYZ",density,"P")
        connect(node(m,u.MaterialExpressionTime,-700,110),"",density,"Seconds")
        connect(layer,"NormAltitudeInLayer",density,"LayerHeight")
        assert edit.connect_material_property(density,"",prop.MP_SUBSURFACE_COLOR)
        albedo=node(m,u.MaterialExpressionConstant3Vector,-340,-190)
        albedo.set_editor_property("constant",u.LinearColor(.98,.985,.995,1))
        assert edit.connect_material_property(albedo,"",prop.MP_BASE_COLOR)
        bounce=node(m,u.MaterialExpressionCustom,0,320)
        bounce.set_editor_property("output_type",u.CustomMaterialOutputType.CMOT_FLOAT3)
        pins(bounce,["P","Sun","Irradiance","Density","LayerHeight"])
        connect(pos,"XYZ",bounce,"P")
        connect(layer,"NormAltitudeInLayer",bounce,"LayerHeight")
        connect(density,"",bounce,"Density")
        connect(actor_parameter(m,"DirectionToStar",-700,400,(.58,.72,-.38,0)),"RGB",bounce,"Sun")
        connect(actor_parameter(m,"Starlight",-700,550,(2.67,2.29,1.87,1)),"RGB",bounce,"Irradiance")
        assert edit.connect_material_property(bounce,"",prop.MP_EMISSIVE_COLOR)
        advanced=node(m,u.MaterialExpressionVolumetricAdvancedMaterialOutput,0,180)
    else:
        bounce=edit.get_material_property_input_node(m,prop.MP_EMISSIVE_COLOR)
        advanced=next(n for n in u.ObjectIterator(u.MaterialExpressionVolumetricAdvancedMaterialOutput)
                      if n.get_path_name().startswith(m.get_path_name()+":"))
    if "Billows" not in [str(i.get_editor_property("input_name")) for i in density.get_editor_property("inputs")]:
        pins(density,["Billows","CameraKm"])
        connect(volume_texture(m,-700,660),"",density,"Billows")
        connect(node(m,u.MaterialExpressionCameraPositionWS,-700,770),"",density,"CameraKm")
    add_weather_offset(m,density,-700,890)
    outputs=list(density.get_editor_property("additional_outputs"))
    if not any(str(p.get_editor_property("output_name"))=="SkyVisibility" for p in outputs):
        occlusion=u.CustomOutput()
        occlusion.set_editor_property("output_name","SkyVisibility")
        occlusion.set_editor_property("output_type",u.CustomMaterialOutputType.CMOT_FLOAT1)
        density.set_editor_property("additional_outputs",outputs+[occlusion])
    density.set_editor_property("code",common+"""
float3 km=P*.00001;
float footprint=length(km-CameraKm*.00001)*View.ViewSizeAndInvSize.z;
return field.density(Billows,BillowsSampler,km,wind,saturate(LayerHeight),footprint,SkyVisibility);
""")
    assert edit.connect_material_property(density,"SkyVisibility",prop.MP_AMBIENT_OCCLUSION)
    bounce.set_editor_property("code","""
float mu=dot(normalize(P),normalize(Sun));
float h=saturate(LayerHeight);
float horizon=-sqrt(2.*(3.+4.*h)/1500.);
float visible=smoothstep(horizon-.012,horizon+.02,mu);
float3 irradiance=Irradiance*exp(-float3(.045,.093,.190)*rsqrt(max(mu,0.)*max(mu,0.)+.024));
float top=smoothstep(.12,.82,h);
float3 ambient=Irradiance*float3(.012,.023,.041)*smoothstep(-.22,.18,mu);
return Density*(ambient+irradiance*visible*(.008+.042*top));
""")
    advanced.set_editor_property("const_phase_g",-.50)
    advanced.set_editor_property("const_phase_g2",.20)
    advanced.set_editor_property("const_phase_blend",.18)
    advanced.set_editor_property("multi_scattering_approximation_octave_count",1)
    advanced.set_editor_property("ray_march_volume_shadow",True)
    edit.recompile_material(m)
    assert u.EditorAssetLibrary.save_loaded_asset(m,False)


if __name__=="__main__":
    update_cloud()
    update_ground(u.load_asset("/Game/Survey/M_Regolith"))
    u.log("MERIDIAN_CLOUD_SAVED")
