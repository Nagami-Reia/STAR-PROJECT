"""Complete optical, dental, workwear and footwear material channels for both field personnel."""
from pathlib import Path
import unreal as u
ROOT=Path(__file__).resolve().parents[1]
F='/Game/Survey/FieldPersonnel'
W='/Game/Survey/Workshop/Finishes'
E=u.MaterialEditingLibrary
L=u.EditorAssetLibrary
A=u.AssetToolsHelpers.get_asset_tools()
P=u.MaterialProperty
C=u.CustomMaterialOutputType

def get(n):return u.load_asset(F+'/'+n)
def save(a):assert L.save_loaded_asset(a,False),a.get_name()
def node(m,kind,x,y,**props):
    n=E.create_material_expression(m,kind,x,y)
    for k,v in props.items():n.set_editor_property(k,v)
    return n
def calc(m,x,y,code,out,**args):
    n=node(m,u.MaterialExpressionCustom,x,y,code=code,output_type=out)
    pins=[]
    for key in args:
        p=u.CustomInput();p.set_editor_property('input_name',key);pins.append(p)
    n.set_editor_property('inputs',pins)
    for key,a in args.items():assert E.connect_material_expressions(a,'',n,key)
    return n
def sample(m,key,t,stype,y):
    return node(m,u.MaterialExpressionTextureSampleParameter2D,-850,y,parameter_name=key,texture=t,sampler_type=stype)
def bind(n,p,channel=''):assert E.connect_material_property(n,channel,p)
def bake(m):E.recompile_material(m);save(m)
def setmaps(mi,values):
    changed=False
    for k,t in values.items():
        assert t,k
        if E.get_material_instance_texture_parameter_value(mi,k)==t:continue
        E.set_material_instance_texture_parameter_value(mi,k,t)
        assert E.get_material_instance_texture_parameter_value(mi,k)==t,(mi.get_name(),k)
        changed=True
    if changed:E.update_material_instance(mi);save(mi)
opt={}
for file in (ROOT/'ArtSource/FieldPersonnel/Optics').glob('*.png'):
    name=file.stem
    if not L.does_asset_exist(F+'/'+name):
        task=u.AssetImportTask();task.filename=str(file);task.destination_path=F;task.destination_name=name;task.automated=True;A.import_asset_tasks([task])
        t=get(name);t.set_editor_property('srgb',name.endswith('_Color'))
        t.set_editor_property('compression_settings',u.TextureCompressionSettings.TC_NORMALMAP if name.endswith('_Normal') else u.TextureCompressionSettings.TC_DEFAULT if name.endswith('_Color') else u.TextureCompressionSettings.TC_MASKS)
        save(t)
    opt[name]=get(name)
color=u.MaterialSamplerType.SAMPLERTYPE_COLOR
normal=u.MaterialSamplerType.SAMPLERTYPE_NORMAL
mask=u.MaterialSamplerType.SAMPLERTYPE_MASKS
roles=('Clerk','Archivist')
# The normal sampler outputs a signed tangent normal. No second unpack operation is necessary.
for material,code in [('M_StaffSkin','return normalize(float3(Micro.xy*Strength,max(.04,Micro.z)));'),('M_StaffCloth','return normalize(float3(R.xy*S,max(.04,R.z)));')]:
    m=get(material)
    if not m:raise ValueError(material)
    n=E.get_material_property_input_node(m,P.MP_NORMAL)
    if n.get_editor_property('code')!=code:n.set_editor_property('code',code);bake(m)
skin=get('M_StaffSkin')
base_skin=E.get_material_property_input_node(skin,P.MP_BASE_COLOR)
skin_base='return Albedo * .74 * lerp(1.0,.72,Detail.r);'
if base_skin.get_editor_property('code')!=skin_base:base_skin.set_editor_property('code',skin_base);bake(skin)
rough_node=E.get_material_property_input_node(skin,P.MP_ROUGHNESS)
skin_rough='return saturate(Rough + (Detail.g - .5) * .52 + Detail.b * .18);'
if rough_node.get_editor_property('code')!=skin_rough:rough_node.set_editor_property('code',skin_rough);bake(skin)
cloth=get('M_StaffCloth')
if 'WorkwearORM' not in [str(k) for k in E.get_texture_parameter_names(cloth)]:
    old=E.get_material_property_input_node(cloth,P.MP_ROUGHNESS)
    t=sample(cloth,'WorkwearORM',u.load_asset(W+'/T_Cloth_CalibratedORM'),mask,540)
    g=E.get_material_property_input_node(cloth,P.MP_BASE_COLOR)
    for src in E.get_inputs_for_material_expression(cloth,g):
        if isinstance(src,u.MaterialExpressionTextureSampleParameter2D):
            inputs=E.get_inputs_for_material_expression(cloth,src)
            if inputs:E.connect_material_expressions(inputs[0],'',t,'UVs')
            break
    rough=calc(cloth,-290,610,'return saturate(R+(M.g-.6)*.85);',C.CMOT_FLOAT1,R=old,M=t)
    bind(rough,P.MP_ROUGHNESS);bake(cloth)
for role in roles:
    for part,scan in [('Twill','Cloth'),('Cap','Cloth'),('Web','Rubber'),('Rubber','Rubber')]:
        mi=get('MI_'+role+'_'+part)
        if mi:setmaps(mi,{'WorkwearORM':u.load_asset(W+'/T_'+scan+'_CalibratedORM')})
eye=get('M_StaffEye')
if 'EyeORM' not in [str(k) for k in E.get_texture_parameter_names(eye)]:
    bind(sample(eye,'EyeNormal',opt['T_StaffClerkEye_Normal'],normal,310),P.MP_NORMAL,'RGB')
    bind(sample(eye,'EyeORM',opt['T_StaffClerkEye_ORM'],mask,520),P.MP_ROUGHNESS,'G')
    bake(eye)
for role in roles:
    setmaps(get('MI_'+role+'_Eye'),{'EyeNormal':opt['T_Staff'+role+'Eye_Normal'],'EyeORM':opt['T_Staff'+role+'Eye_ORM']})
lash=get('M_StaffLash')
coverage=E.get_material_property_input_node(lash,P.MP_OPACITY_MASK)
if coverage.get_editor_property('sampler_type')!=mask:
    coverage.set_editor_property('sampler_type',mask);bake(lash)
if 'LashORM' not in [str(k) for k in E.get_texture_parameter_names(lash)]:
    for key,stype,prop,pin in [('Color',color,P.MP_BASE_COLOR,'RGB'),('Normal',normal,P.MP_NORMAL,'RGB'),('ORM',mask,P.MP_ROUGHNESS,'G')]:
        bind(sample(lash,'Lash'+key,opt['T_StaffLash_'+key],stype,230+150*len(key)),prop,pin)
    bake(lash)
plain=get('MI_Staff_Teeth').get_base_material()
if 'FinishORM' not in [str(k) for k in E.get_texture_parameter_names(plain)]:
    prev=E.get_material_property_input_node(plain,P.MP_BASE_COLOR)
    prev_rough=E.get_material_property_input_node(plain,P.MP_ROUGHNESS)
    prev_metal=E.get_material_property_input_node(plain,P.MP_METALLIC)
    tx=sample(plain,'FinishColor',u.load_asset(W+'/T_Alloy_Color'),color,60)
    nr=sample(plain,'FinishNormal',u.load_asset(W+'/T_Alloy_Normal'),normal,270)
    orm=sample(plain,'FinishORM',u.load_asset(W+'/T_Alloy_CalibratedORM'),mask,490)
    photo=node(plain,u.MaterialExpressionScalarParameter,-800,700,parameter_name='PhotoColour',default_value=0.)
    amount=node(plain,u.MaterialExpressionScalarParameter,-800,820,parameter_name='ReliefStrength',default_value=.32)
    bind(calc(plain,-240,30,'return lerp(Pigment*(.76+.55*dot(C,float3(.2126,.7152,.0722))),C,Photo);',C.CMOT_FLOAT3,Pigment=prev,C=tx,Photo=photo),P.MP_BASE_COLOR)
    bind(calc(plain,-240,230,'return normalize(float3(N.xy*Strength,max(.04,N.z)));',C.CMOT_FLOAT3,N=nr,Strength=amount),P.MP_NORMAL)
    bind(calc(plain,-240,420,'return saturate(R+(T.g-.52)*.43);',C.CMOT_FLOAT1,R=prev_rough,T=orm),P.MP_ROUGHNESS)
    bind(calc(plain,-240,580,'return M*step(.5,T.b);',C.CMOT_FLOAT1,M=prev_metal,T=orm),P.MP_METALLIC)
    bake(plain)
for role in roles:
    for part,scan in [('Hair','Cloth'),('Boot','Rubber'),('Metal','Alloy')]:
        mi=get('MI_'+role+'_'+part)
        if mi:setmaps(mi,{'FinishColor':u.load_asset(W+'/T_'+scan+'_Color'),'FinishNormal':u.load_asset(W+'/T_'+scan+'_Normal'),'FinishORM':u.load_asset(W+'/T_'+scan+'_CalibratedORM')})
dental={}
for key,old in [('FinishColor','T_Teeth_BaseColor'),('FinishNormal','T_Teeth_Normal'),('FinishORM','T_Teeth_Masks_001')]:
    name=F+'/T_StaffDental'+old.replace('T_Teeth_','')
    if not L.does_asset_exist(name):
        assert L.duplicate_asset('/MetaHumanCharacter/Lookdev_UHM/Teeth/Textures/'+old,name)
    dental[key]=u.load_asset(name)
    if key=='FinishORM' and dental[key].get_editor_property('srgb'):
        dental[key].set_editor_property('srgb',False);dental[key].set_editor_property('compression_settings',u.TextureCompressionSettings.TC_MASKS);save(dental[key])
    save(dental[key])
teeth=get('MI_Staff_Teeth')
E.set_material_instance_scalar_parameter_value(teeth,'PhotoColour',1.)
setmaps(teeth,dental)
def cap(t,size):
    if t.get_editor_property('max_texture_size')!=size:
        t.set_editor_property('max_texture_size',size);save(t)
for role in roles:
    for suffix,size in [('Skin',1024),('SkinDetail',1024),('Eye',64)]:
        cap(get('Textures/T_Staff'+role+suffix),size)
    for suffix in ('Normal','ORM'):cap(opt['T_Staff'+role+'Eye_'+suffix],64)
    for part,repeat in [('Twill',4.),('Rubber',4.),('Web',4.5),('Cap',4.),('Liner',.60)]:
        mi=get('MI_'+role+'_'+part)
        if mi:
            E.set_material_instance_scalar_parameter_value(mi,'Tiling',repeat)
            E.update_material_instance(mi);save(mi)
for key in ('Color','Normal','ORM'):cap(opt['T_StaffLash_'+key],128)
cap(get('Textures/T_StaffLashCoverage'),128)
for t in dental.values():cap(t,256)
if 'FinishTiling' not in [str(k) for k in E.get_scalar_parameter_names(plain)]:
    uv=node(plain,u.MaterialExpressionTextureCoordinate,-1560,620)
    pos=node(plain,u.MaterialExpressionWorldPosition,-1560,775)
    repeat=node(plain,u.MaterialExpressionScalarParameter,-1560,935,parameter_name='FinishTiling',default_value=1.)
    mode=node(plain,u.MaterialExpressionScalarParameter,-1560,1100,parameter_name='CastHardware',default_value=0.)
    coord=calc(plain,-1200,600,'float3 n=abs(cross(ddx(Pos),ddy(Pos))); float2 face=n.z>=max(n.x,n.y)?Pos.xy:(n.x>n.y?Pos.yz:Pos.xz); return lerp(UV*Repeat,face/34.,Cast);',C.CMOT_FLOAT2,UV=uv,Pos=pos,Repeat=repeat,Cast=mode)
    def add_coordinates(n,seen):
        if n is None or n in seen:return
        seen.add(n)
        if isinstance(n,u.MaterialExpressionTextureSampleParameter2D) and str(n.get_editor_property('parameter_name')).startswith('Finish'):
            assert E.connect_material_expressions(coord,'',n,'UVs')
            return
        for source in E.get_inputs_for_material_expression(plain,n):add_coordinates(source,seen)
    seen=set()
    for prop in (P.MP_BASE_COLOR,P.MP_NORMAL,P.MP_ROUGHNESS):add_coordinates(E.get_material_property_input_node(plain,prop),seen)
    bake(plain)
for role in roles:
    for part,param,value in [('Hair','FinishTiling',.5 if role=='Clerk' else 7.),('Metal','CastHardware',1.)]:
        mi=get('MI_'+role+'_'+part)
        if mi:
            E.set_material_instance_scalar_parameter_value(mi,param,value)
            E.update_material_instance(mi);save(mi)
print('PERSONNEL_SURFACES_COMPLETE')
