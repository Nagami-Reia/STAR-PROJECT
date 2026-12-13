"""Small hardware, shop tools, natural ice and the quarry apron."""
from pathlib import Path
import runpy
import unreal as u

tools=Path(__file__).resolve().parents[1]
api=runpy.run_path(str(tools/'Art/ReimportGeometry.py'))
change=runpy.run_path(str(tools/'Art/InstallFinishes.py'))['change']
lib,edit=api['lib'],u.MaterialEditingLibrary
devices=['CoreTrolley','FieldTransit','SoundingTransducer']
api['rebuild']('FieldService/Instruments','SettlementArt',devices,tolerance=1.,source_uvs=2)
for name in devices[:2]:
    mesh=u.load_asset('/Game/Survey/SettlementArt/'+name)
    mesh.get_editor_property('body_setup').set_editor_property(
        'collision_trace_flag',u.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    assert lib.save_loaded_asset(mesh,False)

profiles='/Game/Survey/Workshop/Profiles/'
for name in devices:
    prefix=profiles+name+'/MI_'+name+'_'
    for suffix,wear,dirt,low,high,grain in [
        ('MillSteel',.23,.17,.33,.65,.395),
        ('ApronGrit',.13,.32,.62,.90,.42),
        ('BrushedNickel',.16,.08,.245,.483,.21),
        ('CraneOchre',.32,.15,.39,.675,.29),
        ('GalleryTeal',.24,.22,.46,.715,.33)]:
        change(prefix+suffix,dict(Wear=wear,Dirt=dirt,DustHeight=.039 if name==devices[2] else .29,
               RoughMin=low,RoughMax=high,NormalStrength=grain))
change(profiles+'SoundingTransducer/MI_SoundingTransducer_OpalStrip',
       dict(Wear=.019,Dirt=.045,NormalStrength=.072,Glow=.42,RoughMin=.19,RoughMax=.38))
for name,low,high,relief in [('BenchVice',.215,.795,.514),('Hammer',.24,.82,.463),('Spanner',.186,.64,.365)]:
    change(profiles+name+'/MI_'+name+'_'+name,dict(RoughMin=low,RoughMax=high,NormalStrength=relief))
scans='/Game/Survey/Geology/Scans/'
for name,col,rough,grain,weather in [
    ('BlueIce',(.679,.847,.947),-.113,.525,.029),
    ('ClearIce',(.428,.669,.815),-.184,.328,.012),
    ('AeratedIce',(.958,1.012,1.032),.014,.641,.035),
    ('ColumnWall',(.66,.693,.719),.024,.639,.14),
    ('ColumnCap',(.87,.806,.762),.071,.772,.41),
    ('JointFace',(.521,.562,.605),.064,.866,.156),
    ('SawCut',(1.244,1.268,1.249),-.083,.34,.018),
    ('ColumnTalus',(.791,.769,.732),.061,.818,.292),
    ('QuarryFines',(.804,.747,.673),.055,.714,.176)]:
    change(scans+'MI_'+name,dict(RoughShift=rough,Strength=grain,Weathering=weather),dict(Pigment=col))
soil=u.load_asset(scans+'M_QuarryFootslope')
nodes=[n for n in edit.get_material_expressions(soil) if isinstance(n,u.MaterialExpressionCustom)
       and 'FQuarrySurface' in n.get_editor_property('code')]
assert len(nodes)==1
nodes[0].set_editor_property('code',(tools/'SurfaceShaders/QuarryScree.ush').read_text(encoding='utf-8-sig'))
edit.recompile_material(soil)
assert lib.save_loaded_asset(soil,False)
u.log('REFIT instruments and fine surfaces saved')
