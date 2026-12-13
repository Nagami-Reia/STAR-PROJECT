"""Keep each fabrication profile and bind the three independent front assemblies."""
from pathlib import Path
import json,os,runpy
import unreal as u
root=Path(__file__).resolve().parents[2]
tools=root/'Tools'
api=runpy.run_path(str(tools/'Art/ReimportGeometry.py'))
rebuild,ed,lib=api['rebuild'],api['ed'],api['lib']
sub='FieldService/Outposts'
src=root/'ArtSource'/sub
parts=json.loads((src/'geometry.json').read_text())
refs={slot:'/Game/Survey/SettlementArt/Finishes/MI_'+slot for record in parts.values() for slot in record['materials']}
for name in parts:
    if os.getenv('STAR_MESH') and name not in os.environ['STAR_MESH'].split(','):continue
    if not name.endswith('Eaves'):continue
    mesh=api['fbx']['import_mesh'](src/(name+'.fbx'),'/Game/Survey/SettlementArt',[{'uv_layers':[0,1]}])
    for idx,slot in enumerate(mesh.get_editor_property('static_materials')):
        finish=u.load_asset(refs[api['key'](slot)])
        assert finish
        mesh.set_material(idx,finish)
    assert ed.set_lods(mesh,api['fbx']['reduction_options']())>=0
    assert ed.get_lod_count(mesh)==3 and not ed.get_convex_collision_count(mesh)
    assert lib.save_loaded_asset(mesh,False)
    u.log('REFIT '+name)
rebuild(sub,'SettlementArt',[k for k in parts if not k.endswith('Eaves')],tolerance=42.,shipping_finishes=refs,source_uvs=2)
rebuild('FieldService','SettlementArt',['FieldHallBays'])
rebuild('WorldKits','WorldKits',['SpecimenCabinet','OreTransfer','ThermalMain','StackService'],tolerance=17.,source_uvs=2)
change=runpy.run_path(str(tools/'Art/InstallFinishes.py'))['change']
for part in ('FieldHallThreshold','FieldHallShell'):
    change('/Game/Survey/Workshop/Profiles/'+part+'/MI_'+part+'_ApronGrit',
           dict(Dirt=.17,Wear=.21,NormalStrength=.43,RoughMin=.55,RoughMax=.81),
           dict(PaintColor=(.216,.208,.183)))
u.log('REFIT field stations saved')
