"""Install Field Service finishes with full UE editor Python after the base family imports."""
from pathlib import Path
import unreal as u

root=Path(__file__).resolve().parents[2]
maps=root/'Build/ArtReview/Maps'
dst='/Game/Survey/CrewCabin/Finishes'
crew='/Game/Survey/Crew'
E=u.MaterialEditingLibrary
L=u.EditorAssetLibrary
A=u.AssetToolsHelpers.get_asset_tools()
P=u.MaterialProperty
S=u.MaterialSamplerType
C=u.TextureCompressionSettings

def load(path):
    obj=u.load_asset(path)
    if not obj: raise FileNotFoundError(path)
    return obj

def textures():
    tasks=[]
    for file in sorted(maps.glob('T_FS_*.png')):
        task=u.AssetImportTask()
        task.filename=str(file)
        task.destination_name=file.stem
        task.destination_path=(crew+'/Finishes' if file.stem.startswith(('T_FS_Twill','T_FS_Webbing')) else dst)
        task.save=False
        task.automated=True
        task.replace_existing=True
        tasks.append(task)
    assert len(tasks)==10
    A.import_asset_tasks(tasks)
    result={}
    for task in tasks:
        name=task.destination_name
        t=load(task.destination_path+'/'+name)
        t.set_editor_property('srgb',name.endswith('Color'))
        t.set_editor_property('compression_settings',C.TC_NORMALMAP if name.endswith('Normal') else C.TC_MASKS if name.endswith('ORM') else C.TC_DEFAULT)
        if name.startswith(('T_FS_Hull','T_FS_Wing')):
            t.set_editor_property('address_x',u.TextureAddress.TA_CLAMP)
            t.set_editor_property('address_y',u.TextureAddress.TA_CLAMP)
        assert L.save_loaded_asset(t,False)
        result[name[5:]]=t
    return result

def skin(name,prefix,assets):
    m=load(dst+'/'+name)
    for i,(channel,sampler,bindings) in enumerate((
            ('Color',S.SAMPLERTYPE_COLOR,[('RGB',P.MP_BASE_COLOR)]),
            ('Normal',S.SAMPLERTYPE_NORMAL,[('RGB',P.MP_NORMAL)]),
            ('ORM',S.SAMPLERTYPE_MASKS,[('R',P.MP_AMBIENT_OCCLUSION),('G',P.MP_ROUGHNESS),('B',P.MP_METALLIC)]))):
        # Retain the authored graph. UE keeps references to loaded expressions during startup.
        n=E.get_material_property_input_node(m,bindings[0][1])
        if not isinstance(n,u.MaterialExpressionTextureSample):
            n=E.create_material_expression(m,u.MaterialExpressionTextureSample,-530,i*295-245)
        n.set_editor_property('texture',assets[prefix+channel])
        n.set_editor_property('sampler_type',sampler)
        for component,prop in bindings:
            assert E.connect_material_property(n,component,prop)
    E.recompile_material(m)
    assert L.save_loaded_asset(m,False)

def change(path,scalars=None,vectors=None,images=None):
    m=load(path)
    for group,kind in ((scalars,'scalar'),(vectors,'vector'),(images,'texture')):
        for key,value in (group or {}).items():
            if kind=='vector':value=u.LinearColor(*value,1.)
            getattr(E,'set_material_instance_'+kind+'_parameter_value')(m,key,value)
            actual=getattr(E,'get_material_instance_'+kind+'_parameter_value')(m,key)
            if kind=='scalar': good=abs(value-actual)<1.e-5
            elif kind=='vector': good=max(abs(getattr(actual,k)-getattr(value,k)) for k in 'rgb')<1.e-5
            else: good=actual==value
            if not good: raise RuntimeError(f'{path} {key}: {actual} vs {value}')
    E.update_material_instance(m)
    assert L.save_loaded_asset(m,False)

def launch():
    assets=textures()
    skin('M_Registered_Survey_Skin','Hull',assets)
    skin('M_LaunchWingSkin','Wing',assets)
    for label,pigment,roughness,metal,grain in (
        ('Hull_Paint',(.682,.649,.552),.395,0,.145),('Hull_Trim',(.082,.093,.091),.388,.02,.28),
        ('Hull_Accent',(.416,.036,.016),.35,0,.155),('Gear_Enamel',(.51,.495,.447),.452,0,.25),
        ('Metal_Bare',(.495,.508,.524),.343,1,.24),('Metal_Polished',(.654,.68,.702),.217,1,.088),
        ('Safety_Yellow',(.78,.319,.033),.39,0,.21),('Shoe_Rubber',(.023,.026,.027),.798,0,.22),
        ('Walkway_Tread',(.283,.294,.275),.459,.84,.41),('Pod_Fairing',(.61,.566,.484),.389,0,.23),
        ('Cabin_Enamel',(.58,.528,.456),.484,0,.216),('Instrument_Enamel',(.447,.47,.434),.465,0,.22),
        ('Seat_Fabric',(.09,.115,.124),.842,0,.38),('Console_Matte',(.072,.078,.077),.693,0,.16)):
        change(dst+'/MI_M_'+label,dict(Roughness=roughness,Metalness=metal,GrainStrength=grain),dict(Pigment=pigment))
    for label,pigment,roughness,style in (
        ('Fabric_SuitOuter',(.600,.576,.498),.743,'Twill'),('Fabric_Convolute',(.137,.139,.128),.81,'Webbing'),
        ('Fabric_PackCover',(.358,.304,.223),.79,'Twill'),('Fabric_FieldWeb',(.118,.115,.103),.82,'Webbing'),
        ('Fabric_Webbing',(.085,.079,.063),.817,'Webbing'),('Fabric_Worn',(.334,.322,.276),.821,'Twill'),
        ('Fabric_OxideCanvas',(.402,.046,.018),.765,'Twill'),('Cord_Shadow',(.047,.055,.053),.83,'Webbing'),
        ('Fabric_GloveShell',(.408,.396,.341),.812,'Twill'),('Hose_BraidedSleeve',(.108,.115,.094),.688,'Webbing')):
        change(crew+'/MI_'+label,dict(Roughness=roughness),dict(Pigment=pigment),
               dict(Cloth=assets[style+'Grain'],Relief=assets[style+'Normal']))
    u.log('Installed pressure skins, hardware and crew suit')

if __name__=='__main__':launch()
