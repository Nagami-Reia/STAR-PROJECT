"""Project measured scans on the native port geometry while retaining its pavement markings and signal lights."""
import json
from pathlib import Path
import unreal as u
ROOT=Path(__file__).resolve().parents[1]
src=ROOT/'ArtSource/Workshop'
catalog=json.loads((src/'Scans.json').read_text())
luma=json.loads((src/'ScanLuminance.json').read_text())
E=u.MaterialEditingLibrary
P=u.MaterialProperty
C=u.CustomMaterialOutputType

def attach(name,scan,strength,rough,metal):
    m=u.load_asset('/Game/Survey/Port/M_'+name)
    base=E.get_material_property_input_node(m,P.MP_BASE_COLOR)
    if base.get_editor_property('desc')=='Metered surface pigment':return
    def node(kind,x,y,**props):
        n=E.create_material_expression(m,kind,x,y)
        for k,v in props.items():n.set_editor_property(k,v)
        return n
    def link(a,b,key,pin=''):assert E.connect_material_expressions(a,pin,b,key)
    def calc(code,out,x,y,**inputs):
        n=node(u.MaterialExpressionCustom,x,y,output_type=out,code=code)
        pins=[]
        for key in inputs:
            p=u.CustomInput();p.set_editor_property('input_name',key);pins.append(p)
        n.set_editor_property('inputs',pins)
        for key,a in inputs.items():link(a,n,key)
        return n
    world=node(u.MaterialExpressionWorldPosition,-1400,690)
    anchor=node(u.MaterialExpressionActorPositionWS,-1400,850)
    rel=node(u.MaterialExpressionSubtract,-1120,690)
    link(world,rel,'A','XYZ');link(anchor,rel,'B')
    uv=calc('float3 n=abs(Parameters.TangentToWorld[2].xyz); float2 uv=n.x>n.y && n.x>n.z?Pos.yz:n.y>n.z?Pos.xz:Pos.xy;return uv/'+str(catalog[scan]['dimensions_mm'][0]/10)+';',C.CMOT_FLOAT2,-920,660,Pos=rel)
    sam={}
    for i,(key,stype) in enumerate([('Color',u.MaterialSamplerType.SAMPLERTYPE_COLOR),('Normal',u.MaterialSamplerType.SAMPLERTYPE_NORMAL),('CalibratedORM',u.MaterialSamplerType.SAMPLERTYPE_MASKS)]):
        texture=u.load_asset('/Game/Survey/Workshop/Finishes/T_'+scan+'_'+key)
        sam[key]=node(u.MaterialExpressionTextureSample,-550,550+i*170,texture=texture,sampler_type=stype)
        link(uv,sam[key],'UVs')
    pigment=calc('float l=dot(C,float3(.2126,.7152,.0722));return Tint*clamp(lerp(l.xxx,C,.12)/'+str(max(.018,luma[scan]))+',.45,1.9);',C.CMOT_FLOAT3,-160,580,Tint=base,C=sam['Color'])
    pigment.set_editor_property('desc','Metered surface pigment')
    gloss=calc('return saturate('+str(rough[0])+'+T.g*'+str(rough[1]-rough[0])+');',C.CMOT_FLOAT1,-160,745,T=sam['CalibratedORM'])
    relief=calc('return normalize(float3(N.xy*'+str(strength)+',max(.03,N.z)));',C.CMOT_FLOAT3,-160,920,N=sam['Normal'])
    spec=calc('return step(.5,T.b)*'+str(metal)+';',C.CMOT_FLOAT1,-160,1070,T=sam['CalibratedORM'])
    for expr,p in [(pigment,P.MP_BASE_COLOR),(gloss,P.MP_ROUGHNESS),(relief,P.MP_NORMAL),(spec,P.MP_METALLIC)]:assert E.connect_material_property(expr,'',p)
    E.recompile_material(m)
    assert u.EditorAssetLibrary.save_loaded_asset(m,False)
for name,scan,strength,rough,metal in [
    ('Alloy','Alloy',.35,(.11,.68),1.),('Bronze','Alloy',.29,(.08,.68),1.),('Asphalt','Concrete',.70,(.48,.98),0.),
    ('Canopy','Paint',.24,(.06,.80),0.),('Concrete','Concrete',.76,(.29,1.),0.),('Paint','Paint',.29,(.14,.9),0.),
    ('Plaza','Concrete',.59,(.30,.99),0.),('Shell','Paint',.23,(.1,.87),0.),('Glass','Paint',.018,(.018,.20),0.),
    ('AmberLight','Paint',.024,(.05,.45),0.),('IceLight','Paint',.024,(.05,.45),0.)]:
    attach(name,scan,strength,rough,metal)
print('PORT_SCANS_READY',11)
