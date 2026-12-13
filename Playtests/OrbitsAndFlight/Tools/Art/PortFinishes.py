"""Port cladding, ancillary airframe finishes and the luminous outer layer of the launch exhaust."""
from pathlib import Path
import runpy
import unreal as u
root=Path(__file__).resolve().parents[2]
lib=runpy.run_path(str(root/'Tools/Art/InstallFinishes.py'))
load,change=lib['load'],lib['change']
E=u.MaterialEditingLibrary
L=u.EditorAssetLibrary
P=u.MaterialProperty
C=u.CustomMaterialOutputType
base='/Game/Survey/'
def save(m):
    E.recompile_material(m)
    assert L.save_loaded_asset(m,False)

def port():
    # Individual layers retain the apron markings, light emissive channels and facade program.
    for name,hue,lo,hi,relief in [
        ('Asphalt',(.063,.065,.066),.63,.891,.42),('Plaza',(.23,.221,.194),.581,.856,.37),
        ('Alloy',(.313,.335,.349),.286,.46,.186),('Bronze',(.416,.206,.082),.313,.55,.256),
        ('Shell',(.559,.538,.476),.266,.494,.124),('Glass',(.026,.054,.052),.115,.225,.021),
        ('Concrete',(.283,.262,.236),.59,.882,.517),('Paint',(.682,.628,.472),.39,.71,.135),
        ('Canopy',(.071,.146,.127),.178,.329,.081)]:
        m=load(base+'Port/M_'+name)
        colour,rough,norm=[E.get_material_property_input_node(m,p) for p in (P.MP_BASE_COLOR,P.MP_ROUGHNESS,P.MP_NORMAL)]
        assert all(isinstance(item,u.MaterialExpressionCustom) for item in (colour,rough,norm)),name
        rgb=E.get_inputs_for_material_expression(m,colour)[0]
        if isinstance(rgb,u.MaterialExpressionConstant3Vector):
            rgb.set_editor_property('constant',u.LinearColor(*hue,1.))
        rough.set_editor_property('code',f'return lerp({lo},{hi},saturate(T.g));')
        norm.set_editor_property('code',f'return normalize(float3(N.xy*{relief},max(.03,N.z)));')
        save(m)
    u.log('Installed port surfaces')

def secondary():
    for key,rough,met,strength in [('Hull_Paint',.393,0.,.157),('Hull_Accent',.36,0.,.151),
        ('Hull_Trim',.398,0.,.217),('Cockpit_FrameMatte',.71,0.,.195),('Console_Matte',.67,0.,.179),
        ('Instrument_Enamel',.436,0.,.146),('Metal_Bare',.338,1.,.28),
        ('Metal_Polished',.248,1.,.114),('Walkway_Tread',.532,.84,.425),('Shoe_Rubber',.819,0.,.286)]:
        change(base+'Ship/Finishes/MI_M_'+key,dict(Metallic=met,Roughness=rough,Relief=strength))
    m=load(base+'Ship/Mechanisms/M_ThrusterStream')
    mask=E.get_material_property_input_node(m,P.MP_EMISSIVE_COLOR)
    jet=E.get_inputs_for_material_expression(m,mask)[0]
    assert isinstance(jet,u.MaterialExpressionCustom)
    jet.set_editor_property('code',(root/'Tools/SurfaceShaders/Exhaust.ush').read_text(encoding='utf-8-sig'))
    save(m)
    u.log('Installed secondary finishes and thermal veil')

def apron():
    for name,col,rough,metal in [
        ('Chrome',(.56,.58,.605),.23,1.),('Alloy',(.408,.434,.426),.34,1.),
        ('Tyre',(.019,.021,.021),.805,0.),('Boot',(.036,.04,.037),.735,0.),
        ('Amber',(.751,.306,.043),.396,0.),('Belly',(.093,.092,.084),.442,0.),
        ('Bronze',(.422,.247,.129),.379,1.),('Webbing',(.246,.208,.14),.84,0.),
        ('Seat',(.092,.125,.112),.784,0.),('Primer',(.326,.097,.061),.564,0.),
        ('Glazing',(.065,.106,.103),.106,0.)]:
        m=load(base+'Fleet/Finishes/M_'+name)
        E.get_material_property_input_node(m,P.MP_BASE_COLOR).set_editor_property('constant',u.LinearColor(*col,1.))
        for key,amount in [(P.MP_ROUGHNESS,rough),(P.MP_METALLIC,metal)]:
            E.get_material_property_input_node(m,key).set_editor_property('r',amount)
        if name=='Glazing': E.get_material_property_input_node(m,P.MP_OPACITY).set_editor_property('r',.278)
        save(m)
    # Preserve the measured registration of each bespoke livery, including its worn edges.
    for name,finish in [('Bale',.452),('Tern',.413),('Wisp',.375)]:
        m=load(base+'Fleet/Finishes/M_'+name+'Paint')
        orm=E.get_material_property_input_node(m,P.MP_AMBIENT_OCCLUSION)
        assert isinstance(orm,u.MaterialExpressionTextureSample)
        rough=E.get_material_property_input_node(m,P.MP_ROUGHNESS)
        if not isinstance(rough,u.MaterialExpressionCustom):
            rough=E.create_material_expression(m,u.MaterialExpressionCustom,-210,420)
            rough.set_editor_property('output_type',C.CMOT_FLOAT1)
            field=u.CustomInput()
            field.set_editor_property('input_name','Packed')
            rough.set_editor_property('inputs',[field])
            assert E.connect_material_expressions(orm,'RGB',rough,'Packed')
            assert E.connect_material_property(rough,'',P.MP_ROUGHNESS)
        rough.set_editor_property('code',f'return clamp({finish}+.67*(Packed.g-.5)+.14*(1.-Packed.r)-.075*Packed.b,.18,.87);')
        save(m)
    u.log('Installed apron fleet finishes')
if __name__=='__main__':
    port()
    secondary()
    apron()
