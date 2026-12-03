"""Install scanned workshop tools and metered, adjustable finishes in the playable environment."""
from pathlib import Path
import json
import os
import runpy
import sys
import unreal as u

ROOT=Path(__file__).resolve().parents[1]
SOURCE=ROOT/'ArtSource/Workshop'
DEST='/Game/Survey/Workshop'
L=u.EditorAssetLibrary
E=u.MaterialEditingLibrary
A=u.AssetToolsHelpers.get_asset_tools()
prop=u.MaterialProperty
spec=json.loads((SOURCE/'Scans.json').read_text())
sys.path.insert(0,str(ROOT/'Tools'))
from ImportSurveyMeshes import import_mesh,reduction_options

def get(folder,name,cls,factory):
    path=folder+'/'+name
    return u.load_asset(path) if L.does_asset_exist(path) else A.create_asset(name,folder,cls,factory())

def save(obj):
    if not L.save_loaded_asset(obj,False): raise RuntimeError(obj.get_path_name())

def tex(name,channel):
    folder=DEST+'/Finishes'
    path=SOURCE/spec[name]['maps'][channel]['file'] if channel!='ORM' else SOURCE/name/('T_'+name+'_CalibratedORM.png')
    ref=folder+'/'+path.stem
    if not L.does_asset_exist(ref):
        t=u.AssetImportTask()
        t.filename=str(path);t.destination_path=folder;t.destination_name=path.stem;t.automated=True
        A.import_asset_tasks([t])
    result=u.load_asset(ref)
    wanted={'Color':u.TextureCompressionSettings.TC_DEFAULT,'Normal':u.TextureCompressionSettings.TC_NORMALMAP,'ORM':u.TextureCompressionSettings.TC_MASKS}[channel]
    if result.get_editor_property('srgb')!=(channel=='Color') or result.get_editor_property('compression_settings')!=wanted or not (ROOT/'Content/Survey/Workshop/Finishes'/(path.stem+'.uasset')).exists():
        result.set_editor_property('srgb',channel=='Color')
        result.set_editor_property('compression_settings',wanted)
        save(result)
    return result

def master(clear,defaults):
    m=get(DEST+'/Finishes','M_LayeredGlazing' if clear else 'M_LayeredIndustrial',u.Material,u.MaterialFactoryNew)
    if E.get_material_property_input_node(m,prop.MP_BASE_COLOR) and E.get_material_property_input_node(m,prop.MP_NORMAL):
        return m
    m.set_editor_property('two_sided',True)
    m.set_editor_property('used_with_instanced_static_meshes',True)
    if clear:
        m.set_editor_property('blend_mode',u.BlendMode.BLEND_TRANSLUCENT)
        m.set_editor_property('translucency_lighting_mode',u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    serial=0
    def node(cls,**props):
        nonlocal serial
        serial+=1
        obj=E.create_material_expression(m,cls,-1400+(serial//9)*245,(serial%9)*140)
        for k,v in props.items():obj.set_editor_property(k,v)
        return obj
    def connect(src,dst,slot,pin=''):
        assert E.connect_material_expressions(src,pin,dst,slot),(src,dst,slot)
    def scalar(key,default):
        return node(u.MaterialExpressionScalarParameter,parameter_name=key,default_value=default)
    def custom(code, output, **inputs):
        obj=node(u.MaterialExpressionCustom,code=code,output_type=output)
        pins=[]
        for name in inputs:
            item=u.CustomInput();item.set_editor_property('input_name',name);pins.append(item)
        obj.set_editor_property('inputs',pins)
        for k,v in inputs.items():connect(v,obj,k)
        return obj
    f=u.CustomMaterialOutputType
    def bind(src,p,channel=''):assert E.connect_material_property(src,channel,p)
    uv=node(u.MaterialExpressionTextureCoordinate,coordinate_index=0)
    mask=node(u.MaterialExpressionTextureCoordinate,coordinate_index=2)
    scaled=node(u.MaterialExpressionMultiply)
    connect(uv,scaled,'A');connect(scalar('UVScale',1.),scaled,'B')
    sam={}
    for key,stype in [('Color',u.MaterialSamplerType.SAMPLERTYPE_COLOR),('Normal',u.MaterialSamplerType.SAMPLERTYPE_NORMAL),('ORM',u.MaterialSamplerType.SAMPLERTYPE_MASKS)]:
        obj=node(u.MaterialExpressionTextureSampleParameter2D,parameter_name='Scan'+key,texture=defaults[key],sampler_type=stype)
        connect(scaled,obj,'UVs');sam[key]=obj
    pigment=node(u.MaterialExpressionVectorParameter,parameter_name='PaintColor',default_value=u.LinearColor(1,1,1,1))
    p=node(u.MaterialExpressionTransformPosition,transform_source_type=u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD,
           transform_type=u.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
    source=node(u.MaterialExpressionWorldPosition)
    if not E.connect_material_expressions(source,"XYZ",p,"Input"):
        assert E.connect_material_expressions(source,"XYZ",p,"")
    mix=custom("""
float3 lo=GetPrimitiveData(Parameters).LocalObjectBoundsMin;
float3 hi=GetPrimitiveData(Parameters).LocalObjectBoundsMax;
float z=saturate((P.z-lo.z)/max(hi.z-lo.z,1.));
float l=dot(C,float3(.2126,.7152,.0722));
float flecks=smoothstep(.06,.28,abs(ddx(l))+abs(ddy(l))+abs(l-Luma)/max(.1,Luma)*.17);
float chips=saturate(Mask.x*flecks*Wear*Baked);
float seep=.5+.5*sin(P.x*.82+sin(P.y*.06));
float dirt=saturate(Dirt*((1-ORM.r)*.65+Mask.y*Baked*.75+(.12+.18*seep)*(1-smoothstep(0.,max(.01,Height),z))));
return float3(chips,dirt,l);""",f.CMOT_FLOAT3,P=p,C=sam['Color'],ORM=sam['ORM'],Mask=mask,Baked=scalar('GeometryMasks',0.),Wear=scalar('Wear',.37),Dirt=scalar('Dirt',.32),Height=scalar('DustHeight',.36),Luma=scalar('ScanLuma',.22))
    albedo=custom("""
float3 painted=lerp(Paint,pow(saturate(Vertex),2.2),VC);
float3 dyed=painted*clamp(lerp(S.z,C,.16)/max(.018,Luma),.24,2.7);
float3 base=lerp(dyed,C,Photo);
base=lerp(base,float3(.29,.27,.23),S.x*.70);
return lerp(base,base*.69+float3(.035,.021,.012),S.y);""",f.CMOT_FLOAT3,Paint=pigment,Vertex=node(u.MaterialExpressionVertexColor),VC=scalar('VertexPigment',1.),C=sam['Color'],S=mix,Luma=scalar('ScanLuma',.22),Photo=scalar('PhotoColor',0.))
    rough=custom("return saturate(lerp(Lo,Hi,saturate(.5+(T.g-.5)*1.24))+S.y*.13-S.x*.10);",f.CMOT_FLOAT1,T=sam['ORM'],S=mix,Lo=scalar('RoughMin',.09),Hi=scalar('RoughMax',.97))
    metal=custom("return max(Metal*step(.5,T.b),MayChip*step(.21,S.x));",f.CMOT_FLOAT1,T=sam['ORM'],S=mix,Metal=scalar('UseMetal',1.),MayChip=scalar('ChipMetal',0.))
    normal=custom("return normalize(float3(N.xy*Strength,max(.04,N.z)));",f.CMOT_FLOAT3,N=sam['Normal'],Strength=scalar('NormalStrength',.76))
    bind(albedo,prop.MP_BASE_COLOR);bind(rough,prop.MP_ROUGHNESS);bind(metal,prop.MP_METALLIC);bind(normal,prop.MP_NORMAL)
    bind(sam['ORM'],prop.MP_AMBIENT_OCCLUSION,'R')
    glow=node(u.MaterialExpressionMultiply);connect(albedo,glow,'A');connect(scalar('Glow',0.),glow,'B');bind(glow,prop.MP_EMISSIVE_COLOR)
    if clear:
        opacity=custom("return saturate(Alpha+(.5-T.g)*.023+S.y*.032);",f.CMOT_FLOAT1,T=sam['ORM'],S=mix,Alpha=scalar('Opacity',.17))
        bind(opacity,prop.MP_OPACITY)
    E.recompile_material(m);save(m)
    return m

L.make_directory(DEST+'/Finishes')
textures={key:{ch:tex(key,ch) for ch in ('Color','Normal','ORM')} for key in spec}
masters={k:master(k,textures['Alloy']) for k in (False,True)}
lumas=json.loads((SOURCE/'ScanLuminance.json').read_text())
def finish(mi,scan,pigment,*,vertex=False,photo=False,baked=False,glass=False,glow=0.,alpha=1.,metal=1.,wear=.36,dirt=.33,rough=(.12,.96)):
    E.set_material_instance_parent(mi,masters[glass])
    E.set_material_instance_vector_parameter_value(mi,'PaintColor',u.LinearColor(*pigment[:3],1.))
    for ch,obj in textures[scan].items():E.set_material_instance_texture_parameter_value(mi,'Scan'+ch,obj)
    for k,v in {'UVScale':1. if photo else .48/(spec[scan]['dimensions_mm'][0]/1000),'ScanLuma':lumas[scan],'VertexPigment':float(vertex),'PhotoColor':float(photo),'GeometryMasks':float(baked),'Wear':wear,'Dirt':dirt,'DustHeight':.36,'UseMetal':metal,'ChipMetal':float(scan=='Paint'),'RoughMin':rough[0],'RoughMax':rough[1],'NormalStrength':.045 if glass else .37 if scan=='Paint' else .8,'Glow':glow,'Opacity':alpha}.items():E.set_material_instance_scalar_parameter_value(mi,k,v)
    E.update_material_instance(mi);save(mi)

def choose(key):
    for tag,words in [('Concrete',('aggregate','stone','grit','refractory','ceramic','radiator')),('Rubber',('gasket','seal','grip','linoleum')),('Cloth',('saddle','weave')),('Alloy',('nickel','polish','brass','stainless','pane','glaz')),('Oxide',('millsteel','iron','oxide','patina'))]:
        if any(w in key.lower() for w in words):return tag
    return 'Paint'

if os.environ.get('STAR_APPLY_MASKS','1')=='1':
    from ApplyWearMasks import apply
    apply()
for family,folder in [('Train','Transit'),('Station','StationArt'),('Settlements','SettlementArt'),('FieldEquipment','SettlementArt')]:
    source=ROOT.parent/'Production/Modeling'/family/'SurfaceLibrary.json'
    if not source.exists():continue
    for name,item in json.loads(source.read_text()).items():
        ref='/Game/Survey/'+folder+'/Finishes/MI_'+name
        if not L.does_asset_exist(ref):continue
        clear=item['alpha']<1 or name in ('PolarisedPane',)
        luminous='opal' in name.lower() or 'phosphor' in name.lower()
        raw=item['roughness']
        finish(u.load_asset(ref),choose(name),item['color'],vertex=True,baked=True,glass=clear,alpha=item['alpha'],metal=float(item['metallic']>.30),glow=item.get('unreal',{}).get('fill',0.)*(1. if luminous else .07),rough=(.02,.23) if clear else (max(.045,raw-.45),min(1.,raw+.48)),wear=.04 if clear else .36)
for name in ('Brass','CastStone','Glazed','Graphite','Offwhite','Patina','Stainless'):
    mi=u.load_asset('/Game/Survey/WorldKits/Finishes/MI_'+name)
    color=E.get_material_instance_vector_parameter_value(mi,'Pigment') if mi.get_base_material()!=masters[False] else E.get_material_instance_vector_parameter_value(mi,'PaintColor')
    finish(mi,choose(name),[color.r,color.g,color.b])
u.SystemLibrary.execute_console_command(None,'Interchange.FeatureFlags.Import.FBX 0')
ed=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
for name in ('BenchVice','Spanner','Hammer'):
    mi=get(DEST+'/Finishes','MI_'+name,u.MaterialInstanceConstant,u.MaterialInstanceConstantFactoryNew)
    finish(mi,name,[1,1,1],photo=True,rough=(.01,.99),dirt=0.)
    mesh=u.load_asset(DEST+'/'+name) if L.does_asset_exist(DEST+'/'+name) else import_mesh(SOURCE/'Prepared'/(name+'.fbx'),DEST,[{'uv_layers':['Photogrammetry']}])
    for i in range(len(mesh.static_materials)):mesh.set_material(i,mi)
    assert ed.set_lods(mesh,reduction_options())>=0
    save(mesh)
for outdated in ('M_LaminatedGlass','M_WornIndustrial'):
    ref=DEST+'/Finishes/'+outdated
    if L.does_asset_exist(ref) and not L.find_package_referencers_for_asset(ref,True):
        assert L.delete_asset(ref)
if (SOURCE/'Glazing/Source.json').exists():
    runpy.run_path(str(ROOT/'Tools/InstallFacadeGlass.py'),run_name='__main__')
print('INDUSTRIAL_SCAN_IMPORT_COMPLETE')
