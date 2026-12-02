"""Apply last, in the full editor. CIVIC_SAMPLE=1 limits authoring to the test bay."""
from pathlib import Path
import hashlib
import os
import unreal as u

root=Path(__file__).resolve().parent
folder="/Game/Survey/Port"
lib=u.EditorAssetLibrary
editor=u.MaterialEditingLibrary
tools=u.AssetToolsHelpers.get_asset_tools()
prop=u.MaterialProperty
sample=os.getenv("CIVIC_SAMPLE")=="1"
def digest(*parts):
    return hashlib.sha256(b"\0".join(parts)).hexdigest()

def texture(name):
    label="T_Civic"+name
    src=root/"StationSurfaces"/"FinishTiles"/(name+".png")
    sig=digest(src.read_bytes(),b"linear-mask-v1")
    tex=lib.load_asset(folder+"/"+label) if lib.does_asset_exist(folder+"/"+label) else None
    if tex and lib.get_metadata_tag(tex,"CivicTileDigest")==sig:return tex
    task=u.AssetImportTask()
    task.filename=str(src)
    task.destination_path=folder
    task.destination_name=label
    task.automated=True
    task.replace_existing=True
    tools.import_asset_tasks([task])
    tex=lib.load_asset(folder+"/"+label)
    assert tex,label
    tex.set_editor_property("srgb",False)
    tex.set_editor_property("compression_settings",u.TextureCompressionSettings.TC_MASKS)
    lib.set_metadata_tag(tex,"CivicTileDigest",sig)
    assert lib.save_loaded_asset(tex,False)
    return tex

# Family, packed tile, tint (linear), roughness, metal, repeat cm, joint spacing cm.
finishes={
    "Terrazzo":(0,"Aggregate",(.38,.405,.40),.53,.01,64,(180,240)),
    "Plaza":(0,"Mineral",(.27,.30,.31),.73,.01,96,(180,270)),
    "ArcadePaving":(0,"Aggregate",(.46,.50,.51),.49,.02,64,(120,240)),
    "PolarCeramic":(1,"Coating",(.58,.66,.71),.39,.045,32,(120,240)),
    "CastStone":(1,"Mineral",(.28,.32,.33),.76,.015,96,(160,80)),
    "ZincCladding":(1,"Brushed",(.38,.44,.47),.46,.74,36,(60,240)),
    "Steel":(2,"Brushed",(.55,.60,.63),.34,.91,24,(100,100)),
    "Alloy":(3,"Coating",(.18,.235,.265),.48,.08,24,(100,100)),
    "Bronze":(2,"Brushed",(.55,.325,.15),.36,.84,24,(100,100)),
    "Enamel":(3,"Coating",(.095,.235,.255),.34,.035,21,(100,100)),
    "Rubber":(4,"Mineral",(.031,.041,.047),.75,0.,31,(100,100)),
    "SolarRibbon":(5,"Coating",(.035,.095,.15),.24,.40,40,(160,345)),
    "CivicFacade":(5,"Coating",(.055,.135,.18),.28,.34,40,(210,365)),
}
glass={"CurtainGlass":.083,"ArcadeGlass":.095,"Pane":.102}
if sample:
    finishes={k:v for k,v in finishes.items() if k in ("Terrazzo","ArcadePaving","Steel","PolarCeramic","Bronze","Rubber")}
    glass={"CurtainGlass":glass["CurtainGlass"]}
tiles={name:texture(name) for name in sorted({"Rebate","Coating"}|{v[1] for v in finishes.values()})}
def build(name,definition,is_glass):
    asset="M_"+name
    filename="CivicGlass.ush" if is_glass else "CivicFinish.ush"
    code=(root/"SurfaceShaders"/filename).read_text(encoding="utf8")
    path=folder+"/"+asset
    mat=lib.load_asset(path) if lib.does_asset_exist(path) else None
    sig=digest(Path(__file__).read_bytes(),code.encode(),repr(definition).encode(),name.encode())
    if mat and lib.get_metadata_tag(mat,"CivicFinishDigest")==sig:
        bound=editor.get_material_property_input_node(mat,prop.MP_BASE_COLOR)
        if isinstance(bound,u.MaterialExpressionCustom) and bound.get_editor_property("desc")=="Meridian "+name:
            print("CIVIC_UNCHANGED",path,sig)
            return
    mat=mat or tools.create_asset(asset,folder,u.Material,u.MaterialFactoryNew())
    while editor.get_num_material_expressions(mat):
        editor.delete_all_material_expressions(mat)
    mat.set_editor_property("used_with_instanced_static_meshes",True)
    def node(cls,x,y):
        return editor.create_material_expression(mat,cls,x,y)
    def parameter(key,val,y):
        if isinstance(val,tuple):
            expr=node(u.MaterialExpressionVectorParameter,-750,y)
            expr.set_editor_property("default_value",u.LinearColor(*val,1))
        else:
            expr=node(u.MaterialExpressionScalarParameter,-750,y)
            expr.set_editor_property("default_value",val)
        expr.set_editor_property("parameter_name",key)
        return expr
    def object_node(tile,y):
        expr=node(u.MaterialExpressionTextureObject,-750,y)
        expr.set_editor_property("texture",tiles[tile])
        expr.set_editor_property("sampler_type",u.MaterialSamplerType.SAMPLERTYPE_MASKS)
        return expr
    position=node(u.MaterialExpressionWorldPosition,-1260,0)
    origin=node(u.MaterialExpressionConstant3Vector,-1260,150)
    origin.set_editor_property("constant",u.LinearColor(150000000.,1500000.,0.,1))
    local=node(u.MaterialExpressionSubtract,-945,0)
    def connect(src,pin,dst,input_name):
        assert editor.connect_material_expressions(src,pin,dst,input_name),(name,input_name)
    connect(position,"XYZ",local,"A")
    connect(origin,"",local,"B")
    sources={"P":local,"Datums":parameter("StationAndMarketFloorCm",(1837.47,7392.49,0.),230)}
    outputs=[("Rough","CMOT_FLOAT1",prop.MP_ROUGHNESS)]
    if is_glass:
        mat.set_editor_property("blend_mode",u.BlendMode.BLEND_TRANSLUCENT)
        mat.set_editor_property("two_sided",True)
        mat.set_editor_property("translucency_lighting_mode",u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
        sources.update(Tile=object_node("Coating",-220),Tint=parameter("PaneTint",(.14,.29,.34),400),
                       FaceOpacity=parameter("FaceOpacity",definition,530))
        outputs.append(("Alpha","CMOT_FLOAT1",prop.MP_OPACITY))
    else:
        family,tile,tint,rough,metal,cm,panel=definition
        code=code.replace("FAMILY",str(family))
        sources.update(Tile=object_node(tile,-220),Rebate=object_node("Rebate",-370))
        for y,(key,val) in enumerate({"Tint":tint,"BaseRough":rough,"Metalness":metal,"Coverage":cm,
                                      "PanelSize":(*panel,0.),"Variation":.62 if family in (0,1) else .40,
                                      "RoughVariation":.65,"Detail":.55,"UseWear":1.}.items()):
            sources[key]=parameter(key,val,400+y*115)
        if family==2:
            axis=node(u.MaterialExpressionCustom,-1190,1540)
            axis.set_editor_property("output_type",u.CustomMaterialOutputType.CMOT_FLOAT3)
            axis.set_editor_property("code","float3 a=TransformLocalVectorToWorld(Parameters,float3(1,0,0)), b=TransformLocalVectorToWorld(Parameters,float3(0,1,0)), c=TransformLocalVectorToWorld(Parameters,float3(0,0,1)); float3 s=float3(length(a),length(b),length(c)); if(max(s.x,max(s.y,s.z))-min(s.x,min(s.y,s.z))<.001) return Parameters.TangentToWorld[0]; float3 v=s.x>s.y?a:b; return normalize(dot(c,c)>dot(v,v)?c:v);")
            interp=node(u.MaterialExpressionVertexInterpolator,-820,1540)
            connect(axis,"",interp,"")
            sources["Axis"]=interp
        outputs += [("GrainNormal","CMOT_FLOAT3",prop.MP_NORMAL),("Metal","CMOT_FLOAT1",prop.MP_METALLIC),
                    ("Indirect","CMOT_FLOAT3",prop.MP_EMISSIVE_COLOR)]
    surf=node(u.MaterialExpressionCustom,-160,0)
    surf.set_editor_property("desc","Meridian "+name)
    pins=[]
    for key in sources:
        pin=u.CustomInput()
        pin.set_editor_property("input_name",key)
        pins.append(pin)
    surf.set_editor_property("inputs",pins)
    extra=[]
    for key,kind,_ in outputs:
        output=u.CustomOutput()
        output.set_editor_property("output_name",key)
        output.set_editor_property("output_type",getattr(u.CustomMaterialOutputType,kind))
        extra.append(output)
    surf.set_editor_property("additional_outputs",extra)
    surf.set_editor_property("output_type",u.CustomMaterialOutputType.CMOT_FLOAT3)
    surf.set_editor_property("code",code)
    for key,expr in sources.items():connect(expr,"",surf,key)
    for pin,_,slot in outputs:assert editor.connect_material_property(surf,pin,slot)
    assert editor.connect_material_property(surf,"",prop.MP_BASE_COLOR)
    editor.recompile_material(mat)
    assert editor.get_material_property_input_node(mat,prop.MP_BASE_COLOR)==surf
    lib.set_metadata_tag(mat,"CivicFinishDigest",sig)
    assert lib.save_loaded_asset(mat,False)
    print("CIVIC_UPDATED",path,sig)
for name,spec in finishes.items():build(name,spec,False)
for name,spec in glass.items():build(name,spec,True)
print("CIVIC_FINISHES_READY",len(finishes)+len(glass))
