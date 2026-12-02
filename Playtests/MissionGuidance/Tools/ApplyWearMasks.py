"""Apply verified Blender wear masks to the original render geometry in the Unreal editor."""
import json
from pathlib import Path
import unreal as u
ROOT=Path(__file__).resolve().parents[1]
def apply():
    source=ROOT/'ArtSource/Workshop/Masks'
    receipt={}
    ed=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
    for name,item in json.loads((source/'index.json').read_text()).items():
        path='/Game/Survey/'+item['folder']+'/'+name
        mesh=u.load_asset(path)
        before=(mesh.get_num_triangles(0), ed.get_simple_collision_count(mesh),ed.get_convex_collision_count(mesh),[str(s.material_slot_name) for s in mesh.static_materials])
        cmd='survey.ApplyWearBake "'+path+'" "'+str(source/(name+'.bin'))+'"'
        u.SystemLibrary.execute_console_command(u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world(),cmd)
        if mesh.get_num_tex_coords(0)<3:raise RuntimeError('Missing geometry wear channel on '+name)
        after=(mesh.get_num_triangles(0), ed.get_simple_collision_count(mesh),ed.get_convex_collision_count(mesh),[str(s.material_slot_name) for s in mesh.static_materials])
        if after!=before:raise RuntimeError('Rebuilt geometry or collision diverged on '+name)
        assert u.EditorAssetLibrary.save_loaded_asset(mesh,False)
        receipt[name]={'unchanged_geometry_collision_and_slots':True,'triangles':after[0],'uv_channels':mesh.get_num_tex_coords(0)}
    (ROOT/'Build/Evidence/EnvironmentReview/wear.json').write_text(json.dumps(receipt,indent=2))
    print('WORKSHOP_WEAR_COMPLETE',len(receipt))
if __name__=='__main__':apply()
