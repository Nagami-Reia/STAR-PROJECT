"""Material setup in the full Unreal Editor for the field launch's measured PBR finishes."""
from pathlib import Path
import unreal as ue

ROOT=Path(__file__).resolve().parents[1]
DEST="/Game/Survey/CrewCabin/Finishes"
L=ue.EditorAssetLibrary; E=ue.MaterialEditingLibrary; A=ue.AssetToolsHelpers.get_asset_tools()

# Linear reflectances, metal fraction, and perceptual roughness. Colour variation and
# surface normals are separate texture data so that daylight, the cabin lamp and exhaust illuminate them.
SWATCHES={
    "M_Hull_Paint":("Enamel",(.69,.605,.461),.12,.51),
    "M_Gear_Enamel":("Oleo",(.565,.483,.371),.33,.53),
    "M_Hull_Accent":("Enamel",(.375,.056,.029),.13,.53),
    "M_Hull_Trim":("Ceramic",(.073,.071,.067),.36,.47),
    "M_Metal_Bare":("Alloy",(.45,.442,.415),.81,.37),
    "M_Metal_Polished":("Alloy",(.71,.72,.74),.94,.21),
    "M_Shoe_Rubber":("Ceramic",(.047,.040,.032),.0,.86),
    "M_Walkway_Tread":("Alloy",(.205,.19,.157),.58,.56),
    "M_Safety_Yellow":("Enamel",(.86,.46,.052),.14,.53),
    "M_Engine_Heat":("Ceramic",(.092,.085,.08),.69,.48),
    "M_Instrument_Enamel":("Enamel",(.50,.43,.323),.25,.55),
    "M_Cockpit_FrameMatte":("Ceramic",(.073,.069,.065),.18,.82),
    "M_Console_Matte":("Ceramic",(.100,.094,.076),.17,.72),
    "M_Seat_Fabric":("Aramid",(.205,.135,.083),0.,.88),
    "M_Airlock_Insulation":("Aramid",(.072,.039,.017),0.,.86),
    "M_Pod_Fairing":("Oleo",(.47,.392,.295),.27,.56),
    "M_Deck_Graphite":("Graphite",(.040,.038,.032),.32,.59),
    "M_Deck_Burnished":("Graphite",(.157,.089,.041),.64,.47),
    "M_Deck_Key":("Graphite",(.135,.107,.080),.14,.55),
    "M_Cabin_Enamel":("Cabin",(.48,.37,.253),.18,.59),
    "M_Optic_Coating":("Alloy",(.031,.062,.078),.68,.12),
}
def asset(name,kind,factory):
    path=DEST+"/"+name
    return ue.load_asset(path) if L.does_asset_exist(path) else A.create_asset(name,DEST,kind,factory)
def import_tiles():
    L.make_directory(DEST)
    for path in sorted((ROOT/"ArtSource/SurveyCraft/Finishes").glob("T_*.png")):
        name=path.stem
        if name.startswith(("T_AirframeSkin","T_WingSkin","T_FlightPanel","T_PressureLiner","T_Cabin","T_Graphite","T_DeckLabels","T_Refit")) or not L.does_asset_exist(DEST+"/"+name):
            task=ue.AssetImportTask();task.filename=str(path);task.destination_path=DEST;task.destination_name=name
            task.automated=True;task.save=True;task.replace_existing=True;A.import_asset_tasks([task])
        t=ue.load_asset(DEST+"/"+name)
        t.set_editor_property("srgb",name in ("T_AirframeSkin","T_WingSkin","T_DeckLabels","T_FlightPanel","T_PressureLiner","T_RefitCanvas","T_RefitEnamel","T_RefitThermal","T_RefitTread"))
        t.set_editor_property("compression_settings",ue.TextureCompressionSettings.TC_NORMALMAP if name.endswith("Normal") else ue.TextureCompressionSettings.TC_DEFAULT)
        assert L.save_loaded_asset(t,False)
def master():
    m=asset("M_LaunchSurface",ue.Material,ue.MaterialFactoryNew())
    existing=E.get_material_property_input_node(m,ue.MaterialProperty.MP_BASE_COLOR)
    if existing:
        if isinstance(existing,ue.MaterialExpressionCustom) and "Strength" not in existing.get_editor_property("code"):
            inputs=list(existing.get_editor_property("inputs"))
            inp=ue.CustomInput();inp.set_editor_property("input_name","Strength");inputs.append(inp)
            existing.set_editor_property("inputs",inputs)
            strength=E.create_material_expression(m,ue.MaterialExpressionScalarParameter,-560,-580)
            strength.set_editor_property("parameter_name","GrainStrength");strength.set_editor_property("default_value",.5)
            assert E.connect_material_expressions(strength,"",existing,"Strength")
            existing.set_editor_property("code","return Tint * clamp((G*2.0-1.0)*Strength+1.0,0.43,1.62);")
            E.recompile_material(m);assert L.save_loaded_asset(m,False)
        return m
    def node(k,x,y):return E.create_material_expression(m,k,x,y)
    def param(k,name,val,x,y):
        n=node(k,x,y);n.set_editor_property("parameter_name",name);n.set_editor_property("default_value",val);return n
    def tex(name,kind,initial,x,y):
        t=node(ue.MaterialExpressionTextureSampleParameter2D,x,y);t.set_editor_property("parameter_name",name)
        t.set_editor_property("texture",ue.load_asset(DEST+"/"+initial));t.set_editor_property("sampler_type",kind);return t
    def link(a,b,pin,out=""):assert E.connect_material_expressions(a,out,b,pin)
    pigment=param(ue.MaterialExpressionVectorParameter,"Pigment",ue.LinearColor(.62,.56,.46,1),-550,-435)
    rough=param(ue.MaterialExpressionScalarParameter,"Roughness",.55,-520,390)
    metal=param(ue.MaterialExpressionScalarParameter,"Metalness",.1,-510,500)
    uv=node(ue.MaterialExpressionTextureCoordinate,-1080,20)
    g=tex("Grain",ue.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR,"T_EnamelGrain",-735,-140)
    n=tex("Relief",ue.MaterialSamplerType.SAMPLERTYPE_NORMAL,"T_EnamelNormal",-670,160)
    link(uv,g,"UVs");link(uv,n,"UVs")
    shade=node(ue.MaterialExpressionCustom,-240,-200)
    shade.set_editor_property("output_type",ue.CustomMaterialOutputType.CMOT_FLOAT3)
    shade.set_editor_property("code","return Tint * clamp((G*2.0-1.0)*Strength+1.0,0.43,1.62);")
    pins=[]
    for s in ("Tint","G","Strength"):
        i=ue.CustomInput();i.set_editor_property("input_name",s);pins.append(i)
    shade.set_editor_property("inputs",pins);link(pigment,shade,"Tint");link(g,shade,"G","RGB")
    strength=param(ue.MaterialExpressionScalarParameter,"GrainStrength",.5,-560,-580)
    link(strength,shade,"Strength")
    for n,channel,prop in [(shade,"",ue.MaterialProperty.MP_BASE_COLOR),(n,"RGB",ue.MaterialProperty.MP_NORMAL),
            (rough,"",ue.MaterialProperty.MP_ROUGHNESS),(metal,"",ue.MaterialProperty.MP_METALLIC)]:
        assert E.connect_material_property(n,channel,prop)
    E.recompile_material(m);assert L.save_loaded_asset(m,False);return m
def registered_skin(name,texture_name):
    m=asset(name,ue.Material,ue.MaterialFactoryNew())
    if not E.get_material_property_input_node(m,ue.MaterialProperty.MP_BASE_COLOR):
        for idx,(texture,prop,mode) in enumerate([
                (texture_name,ue.MaterialProperty.MP_BASE_COLOR,ue.MaterialSamplerType.SAMPLERTYPE_COLOR),
                (texture_name+"Normal",ue.MaterialProperty.MP_NORMAL,ue.MaterialSamplerType.SAMPLERTYPE_NORMAL)]):
            sampler=E.create_material_expression(m,ue.MaterialExpressionTextureSample,-400,-150+idx*260)
            sampler.set_editor_property("texture",ue.load_asset(DEST+"/"+texture))
            sampler.set_editor_property("sampler_type",mode)
            assert E.connect_material_property(sampler,"RGB",prop)
        for idx,(value,prop) in enumerate([(.16,ue.MaterialProperty.MP_METALLIC),(.54,ue.MaterialProperty.MP_ROUGHNESS)]):
            n=E.create_material_expression(m,ue.MaterialExpressionConstant,-180,380+idx*95)
            n.set_editor_property("r",value)
            assert E.connect_material_property(n,"",prop)
        E.recompile_material(m);assert L.save_loaded_asset(m,False)
    return m

def refit_finishes():
    m=asset("M_ServiceSurface",ue.Material,ue.MaterialFactoryNew())
    def node(kind,x,y):return E.create_material_expression(m,kind,x,y)
    if not E.get_material_property_input_node(m,ue.MaterialProperty.MP_BASE_COLOR):
        maps=[]
        for i,(label,suffix,mode) in enumerate((("Colour","",ue.MaterialSamplerType.SAMPLERTYPE_COLOR),
                    ("Relief","Normal",ue.MaterialSamplerType.SAMPLERTYPE_NORMAL),("Microroughness","Rough",ue.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR))):
            n=node(ue.MaterialExpressionTextureSampleParameter2D,-580,i*240)
            n.set_editor_property("parameter_name",label);n.set_editor_property("texture",ue.load_asset(DEST+"/T_RefitCanvas"+suffix))
            n.set_editor_property("sampler_type",mode);maps.append(n)
        tint=node(ue.MaterialExpressionVectorParameter,-580,-170)
        tint.set_editor_property("parameter_name","Tint");tint.set_editor_property("default_value",ue.LinearColor(1,1,1,1))
        mult=node(ue.MaterialExpressionMultiply,-170,-30)
        assert E.connect_material_expressions(maps[0],"RGB",mult,"A") and E.connect_material_expressions(tint,"RGB",mult,"B")
        metallic=node(ue.MaterialExpressionScalarParameter,-250,560)
        metallic.set_editor_property("parameter_name","Metallic")
        for n,pin,prop in ((mult,"",ue.MaterialProperty.MP_BASE_COLOR),(maps[1],"RGB",ue.MaterialProperty.MP_NORMAL),
                           (maps[2],"R",ue.MaterialProperty.MP_ROUGHNESS),(metallic,"",ue.MaterialProperty.MP_METALLIC)):
            assert E.connect_material_property(n,pin,prop)
        E.recompile_material(m);assert L.save_loaded_asset(m,False)
    result={}
    for name,tile,tint,met in (("M_Cabin_ServiceEnamel","Enamel",(.81,.81,.79),.16),
             ("M_Weathered_DorsalPlate","Enamel",(.79,.76,.69),.16),("M_Cabin_Structure","Enamel",(.101,.112,.106),.31),
             ("M_FieldBag_Canvas","Canvas",(.32,.40,.31),0.),("M_Cabin_Quilting","Canvas",(1.25,1.37,1.52),.015),
             ("M_Cabin_DeckTread","Tread",(.56,.62,.68),.12),("M_Cabin_FloorPlate","Tread",(1.34,1.42,1.54),.41),
             ("M_Bell_Oxide","Thermal",(.58,.63,.71),.79),("M_Nozzle_Ceramic","Thermal",(.18,.19,.20),.29),
             ("M_Engine_Braid","Thermal",(1.14,1.04,.97),.78)):
        mi=asset("MI_"+name,ue.MaterialInstanceConstant,ue.MaterialInstanceConstantFactoryNew())
        E.set_material_instance_parent(mi,m)
        E.set_material_instance_vector_parameter_value(mi,"Tint",ue.LinearColor(*tint,1))
        E.set_material_instance_scalar_parameter_value(mi,"Metallic",met)
        for key,suffix in (("Colour",""),("Relief","Normal"),("Microroughness","Rough")):
            E.set_material_instance_texture_parameter_value(mi,key,ue.load_asset(DEST+"/T_Refit"+tile+suffix))
        E.update_material_instance(mi);assert L.save_loaded_asset(mi,False);result[name]=mi
    return result


def pressure_glazing():
    m=asset("M_LaminatedPressureGlass",ue.Material,ue.MaterialFactoryNew())
    current=E.get_material_property_input_node(m,ue.MaterialProperty.MP_OPACITY)
    m.set_editor_property("blend_mode",ue.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("translucency_lighting_mode",ue.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    m.set_editor_property("two_sided",True)
    m.set_editor_property("screen_space_reflections",True)
    def node(kind,x,y):return E.create_material_expression(m,kind,x,y)
    if current:
        uv,dust,facing,fresnel=E.get_inputs_for_material_expression(m,current)[:4]
    else:
        uv=node(ue.MaterialExpressionTextureCoordinate,-1140,-260)
        dust=node(ue.MaterialExpressionTextureSample,-860,-280)
        dust.set_editor_property("texture",ue.load_asset(DEST+"/T_RefitGlassWear"))
        dust.set_editor_property("sampler_type",ue.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        assert E.connect_material_expressions(uv,"",dust,"UVs")
        facing=node(ue.MaterialExpressionTwoSidedSign,-860,-30)
        fresnel=node(ue.MaterialExpressionFresnel,-860,80)
    def primitive(name,slot,default,y):
        n=node(ue.MaterialExpressionVectorParameter,-860,y)
        n.set_editor_property("parameter_name",name);n.set_editor_property("default_value",ue.LinearColor(*default))
        n.set_editor_property("use_custom_primitive_data",True);n.set_editor_property("primitive_data_index",slot)
        return n
    previous=E.get_inputs_for_material_expression(m,current) if current else []
    if len(previous)==9:
        sky,forward,camera,refl=previous[4],previous[6],previous[7],previous[8]
    else:
        sky=primitive("PlanetUpAndDaylight",0,(0.,0.,1.,1.),215)
        forward=primitive("ShipForward",4,(1.,0.,0.,0.),355)
        camera=node(ue.MaterialExpressionCameraVectorWS,-860,500)
        refl=node(ue.MaterialExpressionReflectionVectorWS,-860,595)
    inputs=(("P",uv,""),("Wear",dust,"R"),("Face",facing,""),("F",fresnel,""),("Up",sky,"RGB"),
            ("Daylight",sky,"A"),("Forward",forward,"RGB"),("ToEye",camera,""),("Reflected",refl,""))
    def optical(desc,code,mode,prop,y):
        n=E.get_material_property_input_node(m,prop) or node(ue.MaterialExpressionCustom,-240,y)
        n.set_editor_property("output_type",mode);n.set_editor_property("code",code)
        n.set_editor_property("desc",desc);pins=[]
        for key,src,out in inputs:
            pin=ue.CustomInput();pin.set_editor_property("input_name",key);pins.append(pin)
        n.set_editor_property("inputs",pins)
        for key,src,out in inputs:assert E.connect_material_expressions(src,out,n,key)
        assert E.connect_material_property(n,"",prop)
    one=ue.CustomMaterialOutputType.CMOT_FLOAT1;three=ue.CustomMaterialOutputType.CMOT_FLOAT3
    edge="float e=1.-smoothstep(.008,.105,min(min(P.x,1.-P.x),min(P.y,1.-P.y))); "
    coating=("float angle=dot(ToEye,Forward); float outside=max(smoothstep(-.22,.47,angle),"
             "saturate(Face)*.64*(1.-smoothstep(.14,.80,abs(angle)))); ")
    # Neutral transmission when viewed head on. Keep the thicker edge and the
    # anti-glare treatment on the outside, with the flight instruments behind it.
    optical("Angle dependent pressure laminate",edge+coating+
            "float rim=saturate((F-.04)*1.04);"
            "return clamp(lerp(.032,.40,outside)+rim*(.13+.47*outside)+e*(.036+.11*outside)+Wear*(.085+.22*e),.025,.91);",
            one,ue.MaterialProperty.MP_OPACITY,0)
    optical("Tinted outer laminate",edge+
            "return lerp(float3(.021,.028,.024),float3(.24,.21,.17),saturate(Wear*(.48+.48*e)));",
            three,ue.MaterialProperty.MP_BASE_COLOR,-260)
    optical("Pressure pane sky reflection",edge+coating+
            "float h=dot(Reflected,Up)+.014*(.5-Wear);"
            "float3 env=lerp(float3(.084,.060,.038),float3(.107,.163,.178),smoothstep(-.11,.28,h));"
            "env+=float3(.115,.102,.070)*(1.-smoothstep(.025,.275,abs(h-.055)));"
            "return Daylight*outside*(env*(.158+.46*F)+float3(.028,.023,.018)*Wear*(.27+e));",three,ue.MaterialProperty.MP_EMISSIVE_COLOR,325)
    optical("Polish and rubbed perimeter",edge+"return .097+e*.086+saturate(Wear)*.31;",one,ue.MaterialProperty.MP_ROUGHNESS,180)
    spec=E.get_material_property_input_node(m,ue.MaterialProperty.MP_SPECULAR) or node(ue.MaterialExpressionConstant,-190,475)
    spec.set_editor_property("r",.49)
    assert E.connect_material_property(spec,"",ue.MaterialProperty.MP_SPECULAR)
    E.recompile_material(m);assert L.save_loaded_asset(m,False)
    return m

def deck_surface(name,live=False,combiner=False):
    m=asset(name,ue.Material,ue.MaterialFactoryNew())
    prop=ue.MaterialProperty.MP_EMISSIVE_COLOR if live else ue.MaterialProperty.MP_BASE_COLOR
    existing=E.get_material_property_input_node(m,prop)
    if live and not combiner and not m.get_editor_property("has_pixel_animation"):
        m.set_editor_property("has_pixel_animation",True)
        if existing:
            E.recompile_material(m)
            ue.EditorAssetLibrary.save_loaded_asset(m)
    if existing:return m
    if live:
        m.set_editor_property("shading_model",ue.MaterialShadingModel.MSM_UNLIT)
    if combiner:
        m.set_editor_property("blend_mode",ue.BlendMode.BLEND_ADDITIVE)
        m.set_editor_property("two_sided",True)
    tex=E.create_material_expression(m,ue.MaterialExpressionTextureSampleParameter2D,-550,0)
    tex.set_editor_property("parameter_name","DisplayAtlas")
    tex.set_editor_property("texture",ue.load_asset(DEST+"/T_DeckLabels"))
    if live:
        tex.set_editor_property("sampler_type",ue.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        # A linear render target will replace this placeholder on the flight deck.
        tex.set_editor_property("texture",ue.load_asset(DEST+"/T_GraphiteGrain"))
    if live:
        value=E.create_material_expression(m,ue.MaterialExpressionScalarParameter,-480,160)
        value.set_editor_property("parameter_name","Luminance");value.set_editor_property("default_value",1.4)
        mul=E.create_material_expression(m,ue.MaterialExpressionMultiply,-210,20)
        assert E.connect_material_expressions(tex,"RGB",mul,"A") and E.connect_material_expressions(value,"",mul,"B")
        assert E.connect_material_property(mul,"",prop)
        if combiner:
            assert E.connect_material_property(tex,"G",ue.MaterialProperty.MP_OPACITY)
    else:
        assert E.connect_material_property(tex,"RGB",prop)
        rough=E.create_material_expression(m,ue.MaterialExpressionConstant,-450,140)
        rough.set_editor_property("r",.68)
        assert E.connect_material_property(rough,"",ue.MaterialProperty.MP_ROUGHNESS)
    E.recompile_material(m);assert L.save_loaded_asset(m,False)
    return m

def make():
    import_tiles();m=master();result={"M_Registered_Survey_Skin":registered_skin("M_Registered_Survey_Skin","T_AirframeSkin"),
        "M_LaunchWingSkin":registered_skin("M_LaunchWingSkin","T_WingSkin"), "M_Glazing_ExteriorSmoked":pressure_glazing(),
        "M_DeckDisplay":deck_surface("M_DeckDisplay",True),"M_DeckHud":deck_surface("M_DeckHud",True,True),
        "M_DeckLegend":deck_surface("M_DeckLegend"),"M_Deck_FrontFinish":registered_skin("M_Deck_FrontFinish","T_FlightPanel"),
        "M_Deck_Liner":registered_skin("M_Deck_Liner","T_PressureLiner")}
    result.update(refit_finishes())
    for name,(tile,color,metal,rough) in SWATCHES.items():
        mi=asset("MI_"+name,ue.MaterialInstanceConstant,ue.MaterialInstanceConstantFactoryNew())
        E.set_material_instance_parent(mi,m)
        E.set_material_instance_vector_parameter_value(mi,"Pigment",ue.LinearColor(*color,1))
        for key,v in (("Roughness",rough),("Metalness",metal),("GrainStrength",.18 if name in ("M_Cockpit_FrameMatte","M_Console_Matte","M_Shoe_Rubber","M_Instrument_Enamel") else .64 if tile=="Aramid" else .48)):E.set_material_instance_scalar_parameter_value(mi,key,v)
        for key,suf in (("Grain","Grain"),("Relief","Normal")):
            E.set_material_instance_texture_parameter_value(mi,key,ue.load_asset(DEST+"/T_"+tile+suf))
        E.update_material_instance(mi);assert L.save_loaded_asset(mi,False);result[name]=mi
    return result

