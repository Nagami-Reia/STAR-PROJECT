"""Import formed components in engine metres, keeping existing collisions and pivots."""
from pathlib import Path
import runpy, json, os
import unreal as u
root=Path(__file__).resolve().parents[2]
fbx=runpy.run_path(str(root/'Tools/ImportSurveyMeshes.py'))
E=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
L=u.EditorAssetLibrary
u.SystemLibrary.execute_console_command(None,'Interchange.FeatureFlags.Import.FBX 0')

def install(name,dest,finishes,centre,extent):
    if os.getenv('STAR_MESH') and name not in os.environ['STAR_MESH'].split(','): return
    mesh=fbx['import_mesh'](root/'ArtSource/FieldService'/(name+'.fbx'),'/Game/Survey/'+dest,[{'uv_layers':[0]}])
    for i,slot in enumerate(mesh.get_editor_property('static_materials')):
        mat=u.load_asset('/Game/Survey/'+finishes+'/MI_'+str(slot.material_slot_name))
        assert mat,slot.material_slot_name
        mesh.set_material(i,mat)
    assert E.set_lods(mesh,fbx['reduction_options']())>=0
    bounds=mesh.get_bounds()
    triangles=[mesh.get_num_triangles(n) for n in range(mesh.get_num_lods())]
    pos=bounds.origin
    half=bounds.box_extent
    u.log(f'{name} position {pos}, extent {half}, levels {triangles}')
    assert len(triangles)==3 and min(triangles)>0
    for p,target in ((pos,centre),(half,extent)):
        assert max(abs(a-b) for a,b in zip((p.x,p.y,p.z),target))<.1
    assert E.get_simple_collision_count(mesh)==0
    assert L.save_loaded_asset(mesh,False)

install('PressureCollar','Ship/Mechanisms','CrewCabin/Finishes',(87.6,119.8,64.65),(63.3,3.4,116.75))

def measured(name,dest,finishes):
    bounds=json.loads((root/'ArtSource/FieldService'/(name+'.json')).read_text())
    a,b=bounds['min'],bounds['max']
    centre=[(lo+hi)*sign for lo,hi,sign in zip(a,b,(50,-50,50))]
    extent=[(hi-lo)*50 for lo,hi in zip(a,b)]
    install(name,dest,finishes,centre,extent)

measured('ExpressCoachwork','Transit','Transit/Finishes')
measured('FieldHallBays','SettlementArt','SettlementArt/Finishes')
measured('GalleryRibs','StationArt','StationArt/Finishes')
measured('SurveySatchels','Crew','Crew')
