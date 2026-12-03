"""Import photographed PBR deposits and bind the geological sections on all four survey worlds."""
import json
from pathlib import Path

import unreal as ue


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "ArtSource/GeologyScans"
SHADERS = ROOT / "Tools/SurfaceShaders"
DEST = "/Game/Survey/Geology/Scans"
E = ue.MaterialEditingLibrary
L = ue.EditorAssetLibrary
A = ue.AssetToolsHelpers.get_asset_tools()
P = ue.MaterialProperty
OUT = ue.CustomMaterialOutputType
TEX = {}
INSTANCES = {}
GRAPH_NODES = {}


def save(asset):
    assert L.save_loaded_asset(asset, False), asset.get_name()


def asset(name, cls, factory):
    path = DEST + "/" + name
    return L.load_asset(path) if L.does_asset_exist(path) else A.create_asset(name, DEST, cls, factory)


def material(name, tangent):
    m = asset(name, ue.Material, ue.MaterialFactoryNew())
    previous = {}
    for expression in E.get_material_expressions(m):
        x,y = E.get_material_expression_node_position(expression)
        previous.setdefault((expression.get_class().get_name(),x,y),[]).append(expression)
    GRAPH_NODES[m.get_path_name()] = previous
    m.set_editor_property("tangent_space_normal", tangent)
    m.set_editor_property("used_with_instanced_static_meshes", True)
    return m


def texture(name):
    if name in TEX:
        return TEX[name]
    path = next(SOURCE.glob(name + ".*"))
    task = ue.AssetImportTask()
    task.filename = str(path)
    task.destination_path = DEST
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    A.import_asset_tasks([task])
    t = L.load_asset(DEST + "/" + name)
    assert isinstance(t, ue.Texture2D), name
    if name in ('T_BasaltFaceColor','T_IronFaceColor','T_IceFaceColor','T_LavaFaceColor'):
        t.set_editor_property('max_texture_size',512)
    t.set_editor_property("srgb", name.endswith("Color"))
    t.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_NORMALMAP if name.endswith("Normal")
                          else ue.TextureCompressionSettings.TC_DEFAULT if name.endswith("Color") else ue.TextureCompressionSettings.TC_MASKS)
    t.set_editor_property("flip_green_channel", False)
    save(t)
    TEX[name] = t
    return t


def node(m, kind, x, y):
    available = GRAPH_NODES[m.get_path_name()].get((kind.static_class().get_name(),x,y))
    if available:
        return available.pop(0)
    return E.create_material_expression(m, kind, x, y)


def parameter(m, kind, name, default, x, y):
    n = node(m, kind, x, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", default)
    return n


def uv(m, index):
    n = node(m, ue.MaterialExpressionTextureCoordinate, -1250, index*105)
    n.set_editor_property("coordinate_index", index)
    return n


def connect(source, output, dest, inp):
    assert E.connect_material_expressions(source, output, dest, inp), (source.get_name(), dest.get_name(), inp)


def xyz(m, first):
    xy,z = uv(m,first),uv(m,first+1)
    component = node(m,ue.MaterialExpressionComponentMask,-1020,first*105+60)
    for ch in ("r","g","b","a"):component.set_editor_property(ch,ch=="r")
    connect(z,"",component,"")
    out = node(m,ue.MaterialExpressionAppendVector,-760,first*105)
    connect(xy,"",out,"A")
    connect(component,"",out,"B")
    return out


def tex_parameter(m,name,texname,y):
    t = node(m,ue.MaterialExpressionTextureObjectParameter,-1500,y)
    t.set_editor_property("parameter_name",name)
    t.set_editor_property("texture",texture(texname))
    mode=ue.MaterialSamplerType
    t.set_editor_property("sampler_type",mode.SAMPLERTYPE_NORMAL if texname.endswith("Normal")
                          else mode.SAMPLERTYPE_COLOR if texname.endswith("Color") else mode.SAMPLERTYPE_MASKS)
    return t


def shader(m,source,inputs,outputs=()):
    code=node(m,ue.MaterialExpressionCustom,-285,40)
    pins=[]
    for name in inputs:
        pin=ue.CustomInput();pin.set_editor_property("input_name",name);pins.append(pin)
    code.set_editor_property("inputs",pins)
    extra=[]
    for name,kind in outputs:
        pin=ue.CustomOutput();pin.set_editor_property("output_name",name);pin.set_editor_property("output_type",kind);extra.append(pin)
    code.set_editor_property("additional_outputs",extra)
    code.set_editor_property("output_type",OUT.CMOT_FLOAT3)
    code.set_editor_property("code",source)
    for name,n in inputs.items():
        connect(n,"",code,name)
    return code


def finish(m,c,normal):
    for label,prop in (("",P.MP_BASE_COLOR),(normal,P.MP_NORMAL),("Occlusion",P.MP_AMBIENT_OCCLUSION),
                       ("Roughness",P.MP_ROUGHNESS),("Metallic",P.MP_METALLIC)):
        assert E.connect_material_property(c,label,prop), (m.get_name(),label)
    E.recompile_material(m)
    save(m)


def physical_outputs(normal):
    return [(normal,OUT.CMOT_FLOAT3)]+[(k,OUT.CMOT_FLOAT1) for k in ("Occlusion","Roughness","Metallic")]


def setup(master,scalars,vectors):
    inputs={name:parameter(master,ue.MaterialExpressionScalarParameter,name,v,-960,i*92+700) for i,(name,v) in enumerate(scalars.items())}
    for i,(name,v) in enumerate(vectors.items()):
        inputs[name]=parameter(master,ue.MaterialExpressionVectorParameter,name,ue.LinearColor(*v,1.),-1190,i*145+700)
    return inputs


def scan_textures(writer,prefix,default,start):
    return {prefix+suffix:tex_parameter(writer,prefix+suffix,"T_"+default+("FieldARM" if prefix=="Soil" and suffix=="ARM" else suffix),start+i*163)
            for i,suffix in enumerate(("Color","Normal","ARM"))}


def terrain(stone):
    m=material("M_FieldStone" if stone else "M_PlanetDeposits",False)
    inputs=setup(m,dict(Body=0.,SoilFrequency=.47656,FaceFrequency=2.22266,SoilMean=.33,FaceMean=.068,
                        Strength=.68,VertexWeight=0. if stone else 1.),{"Pigment":(.13,.12,.105)})
    inputs["Paint"]=node(m,ue.MaterialExpressionVertexColor,-800,470)
    if stone:
        # Material-space subtraction keeps both LWC operands precise before conversion to metres.
        position=node(m,ue.MaterialExpressionWorldPosition,-1500,-400)
        centre=node(m,ue.MaterialExpressionObjectPositionWS,-1500,-260)
        subtract=node(m,ue.MaterialExpressionSubtract,-1240,-280)
        connect(position,"XYZ",subtract,"A");connect(centre,"",subtract,"B")
        scale=node(m,ue.MaterialExpressionMultiply,-950,-280);scale.set_editor_property("const_b",.01)
        connect(subtract,"",scale,"A");inputs["P"]=scale
        inputs["Direction"]=node(m,ue.MaterialExpressionConstant3Vector,-770,-450)
    else:
        packed=xyz(m,0)
        scale=node(m,ue.MaterialExpressionComponentMask,-1000,-380)
        for ch in ("r","g","b","a"):scale.set_editor_property(ch,ch=="g")
        connect(uv(m,1),"",scale,"")
        decode=node(m,ue.MaterialExpressionMax,-770,-380);decode.set_editor_property("const_b",1.)
        connect(scale,"",decode,"A")
        meters=node(m,ue.MaterialExpressionMultiply,-550,-130)
        connect(packed,"",meters,"A");connect(decode,"",meters,"B")
        inputs["P"]=meters;inputs["Direction"]=xyz(m,2)
    inputs.update(scan_textures(m,"Soil","SandyGravel",-2100))
    inputs.update(scan_textures(m,"Face","BasaltFace",-1480))
    inputs["ProvinceMap"]=tex_parameter(m,"ProvinceMap","T_GeologicalProvinces",-2570)
    inputs["DepthMap"]=tex_parameter(m,"DepthMap","T_DepositDepth",-2390)
    src=(SHADERS/"GeologicalProvince.ush").read_text()+(SHADERS/"ScannedTerrain.ush").read_text()
    finish(m,shader(m,src,inputs,physical_outputs("WorldNormal")),"WorldNormal")
    return m


def exposures():
    m=material("M_SampledExposure",True)
    inputs=setup(m,dict(TileRatio=1.,Cut=0.,Strength=.82,Baked=0.,RoughShift=0.,MetalScale=1.,
                        Weathering=0.,VertexWeight=.35),{"Pigment":(1.,1.,1.)})
    inputs.update(scan_textures(m,"Face","BasaltFace",-1100))
    inputs["Atlas"]=tex_parameter(m,"Atlas","T_BasaltFaceARM",-540)
    inputs["WeatherMap"]=tex_parameter(m,"WeatherMap","T_DepositDepth",-1420)
    inputs["UV"]=uv(m,0);inputs["UVAtlas"]=uv(m,1)
    inputs["Paint"]=node(m,ue.MaterialExpressionVertexColor,-900,440)
    code=shader(m,(SHADERS/"SampledExposure.ush").read_text(),inputs,physical_outputs("FaceNormalTS"))
    finish(m,code,"FaceNormalTS")
    return m


def scree():
    m=material("M_QuarryFootslope",True)
    inputs=setup(m,dict(TileRatio=.48/2.10,Strength=.82,Weathering=.13,RoughShift=.02),
                 {"Pigment":(.93,.79,.61)})
    inputs.update(scan_textures(m,"Rock","BasaltFace",-1300))
    for i,(prop,tex) in enumerate((("Color","T_SandyGravelColor"),("Normal","T_SandyGravelNormal"),("ARM","T_SandyGravelFieldARM"))):
        inputs["Face"+prop]=tex_parameter(m,"Face"+prop,tex,-1940+i*163)
    inputs["WeatherMap"]=tex_parameter(m,"WeatherMap","T_DepositDepth",-2240)
    inputs["UV"]=uv(m,0)
    local=node(m,ue.MaterialExpressionPreSkinnedPosition,-1500,320)
    position=node(m,ue.MaterialExpressionVertexInterpolator,-1180,320)
    connect(local,"",position,"")
    inputs["LocalCm"]=position
    inputs["Paint"]=node(m,ue.MaterialExpressionVertexColor,-830,460)
    code=shader(m,(SHADERS/"QuarryScree.ush").read_text(),inputs,physical_outputs("FaceNormalTS"))
    finish(m,code,"FaceNormalTS")
    return m


def orbital():
    m=material("M_OrbitalGeology",True)
    m.set_editor_property("shading_model",ue.MaterialShadingModel.MSM_UNLIT)
    inputs=setup(m,{"SurfaceFacies":0.},{"DirectionToStar":(1.,0.,0.),"Starlight":(3.8,3.4,3.)})
    inputs["Direction"]=xyz(m,2)
    inputs["Paint"]=node(m,ue.MaterialExpressionVertexColor,-1060,-320)
    inputs["LitNormal"]=node(m,ue.MaterialExpressionPixelNormalWS,-1040,-450)
    inputs["ProvinceMap"]=tex_parameter(m,"ProvinceMap","T_GeologicalProvinces",-790)
    source=(SHADERS/"GeologicalProvince.ush").read_text()+"""
    float3 d=dot(Direction,Direction)>.1?normalize(Direction):normalize(LitNormal);
    float incident=saturate(dot(normalize(LitNormal),normalize(DirectionToStar.rgb)));
    return earth.province(ProvinceMap,ProvinceMapSampler,d,Paint.rgb,SurfaceFacies)*(float3(.025,.031,.042)+Starlight.rgb*incident);
    """
    code=shader(m,source,inputs)
    assert E.connect_material_property(code,"",P.MP_EMISSIVE_COLOR)
    E.recompile_material(m);save(m)


def instance(name,parent,scalars,vectors,images):
    mi=asset("MI_"+name,ue.MaterialInstanceConstant,ue.MaterialInstanceConstantFactoryNew())
    E.set_material_instance_parent(mi,parent)
    for key,val in scalars.items(): E.set_material_instance_scalar_parameter_value(mi,key,val)
    for key,val in vectors.items(): E.set_material_instance_vector_parameter_value(mi,key,ue.LinearColor(*val,1.))
    for key,t in images.items(): E.set_material_instance_texture_parameter_value(mi,key,t)
    E.update_material_instance(mi);save(mi)
    INSTANCES[name]=mi
    return mi


def maps(prefix,scan):
    return {prefix+s:texture("T_"+scan+("FieldARM" if prefix=="Soil" and s=="ARM" else s)) for s in ("Color","Normal","ARM")}


def bind(meshpath,slots,required=True):
    mesh=L.load_asset(meshpath)
    assert isinstance(mesh,ue.StaticMesh),meshpath
    changed=[]
    for i,slot in enumerate(mesh.get_editor_property("static_materials")):
        role=str(slot.get_editor_property("imported_material_slot_name"))
        target=slots.get(role,slots.get("*"))
        if target:
            mesh.set_material(i,INSTANCES[target]);changed.append(str(i)+"="+target)
    if changed:save(mesh)
    if required:assert changed,(meshpath,[str(s.imported_material_slot_name) for s in mesh.static_materials])
    ue.log("FIELD_MINERAL_BIND "+mesh.get_name()+" "+", ".join(changed))


def exposure_instance(name,face,library,measurements):
    facies,tile,color,normal,rough,cut,weather,baked=library["roles"][name]
    deposit=library.get("deposit_faces",{}).get(facies)
    if deposit:
        terrain_mi=L.load_asset(DEST+"/MI_Terrain"+deposit["terrain"])
        tex={"Face"+prop:E.get_material_instance_texture_parameter_value(terrain_mi,"Soil"+prop)
             for prop in ("Color","ARM","Normal")}
        width=measurements[deposit["source"]]["scan_size_m"][0]
        if name=="QuarryFines":
            return instance(name,scree(),dict(TileRatio=tile/width,Strength=normal,Weathering=weather,RoughShift=rough),
                            {"Pigment":tuple(color)},tex)
    else:
        tex=maps("Face",facies)
        width=.45
    if baked: tex["Atlas"]=L.load_asset("/Game/Survey/Geology/Quarry04/QuarryBasalt_AO")
    return instance(name,face,dict(TileRatio=tile/width,Cut=cut,Weathering=weather,Strength=normal,
                    RoughShift=rough,Baked=float(baked)),{"Pigment":tuple(color)},tex)


def main():
    L.make_directory(DEST)
    library=json.loads((SOURCE/"Finishes.json").read_text())
    measurements=json.loads((SOURCE/"Sources.json").read_text())["scans"]
    fields=terrain(False);stones=terrain(True);face=exposures();orbital()
    for row in library["terrain"]:
        body,scan,face_name,scale,mean,face_mean,strength=row
        n=list(r[0] for r in library["terrain"]).index(body)
        soil="".join(s.title() for s in scan.split("_"))
        period=measurements[scan]["scan_size_m"][0]
        settings=dict(Body=float(n),SoilFrequency=round(1024./period)/1024.,
                      FaceFrequency=round(1024./scale)/1024.,SoilMean=mean,FaceMean=face_mean,Strength=strength)
        instance("Terrain"+body,fields,settings,{},maps("Soil",soil)|maps("Face",face_name))
    for material_name in library["roles"]:
        exposure_instance(material_name,face,library,measurements)
    for name,tint in library["field_stones"].items():
        instance(name,stones,dict(SoilMean=.050,FaceMean=.070,SoilFrequency=.50,FaceFrequency=2.22266,VertexWeight=0.,Strength=.89),
                 {"Pigment":tuple(tint)},maps("Soil","DarkRock02")|maps("Face","BasaltFace"))
        bind("/Game/Survey/Geology/"+name,{"*":name})
    for path,slots in library["meshes"].items():
        bind(path,slots)
    for path in L.list_assets("/Game/Survey/FieldArt",False,False):
        if isinstance(L.load_asset(path),ue.StaticMesh):
            bind(path,library["district_slots"])
    ue.log("GEOLOGY_SCANS_READY "+str(len(TEX))+" textures, "+str(len(INSTANCES))+" finishes")


def refresh_provinces():
    text = (SHADERS / "GeologicalProvince.ush").read_text()
    prefix = text[:text.index("};") + 2]
    for name in ("M_PlanetDeposits", "M_FieldStone", "M_OrbitalGeology"):
        master = L.load_asset(DEST + "/" + name)
        nodes = [node for node in E.get_material_expressions(master)
                 if isinstance(node, ue.MaterialExpressionCustom) and "struct FRegionalStone" in node.get_editor_property("code")]
        if len(nodes) != 1:
            raise RuntimeError(f"{name} has {len(nodes)} geological expressions")
        node = nodes[0]
        old = node.get_editor_property("code")
        first = old.index("struct FRegionalStone")
        last = old.index("};", first) + 2
        node.set_editor_property("code", old[:first] + prefix + old[last:])
        E.recompile_material(master)
        save(master)
        ue.log("APPROACH_PIGMENTS_READY " + name)


if __name__=="__main__":
    if "-ApproachPigmentsOnly" in ue.SystemLibrary.get_command_line():
        refresh_provinces()
    else:
        main()
