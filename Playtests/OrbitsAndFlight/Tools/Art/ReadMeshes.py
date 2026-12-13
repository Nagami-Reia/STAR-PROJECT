"""Run in Unreal Editor with PythonScriptPlugin. Writes a read-only asset and slot survey."""
from pathlib import Path
import json
import os
import unreal as u

root=Path(__file__).resolve().parents[2]
out=root/'Build/ArtReview'/os.getenv('STAR_AUDIT','registry.json')
out.parent.mkdir(parents=True,exist_ok=True)
reg=u.AssetRegistryHelpers.get_asset_registry()
reg.scan_paths_synchronous(['/Game/Survey'],force_rescan=True)
reg.wait_for_completion()
meshes={}
types={}
parents={}
for row in reg.get_assets_by_path('/Game/Survey',recursive=True):
    key=str(row.package_name)
    cls=str(row.asset_class_path.asset_name)
    types[key]=cls
    if cls not in ('StaticMesh','SkeletalMesh'): continue
    mesh=row.get_asset()
    data={'class':cls}
    slots=[]
    if cls=='StaticMesh':
        data['triangles']=[mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())]
        data['uv']=mesh.get_num_tex_coords(0)
        data['radius']=round(mesh.get_bounds().sphere_radius,2)
        mats=mesh.get_editor_property("static_materials")
    else:
        data['skeletal_lods']=u.get_editor_subsystem(u.SkeletalMeshEditorSubsystem).get_lod_count(mesh)
        mats=mesh.get_editor_property('materials')
    for slot in mats:
        mat=slot.get_editor_property('material_interface')
        slots.append([str(slot.get_editor_property('material_slot_name')),mat.get_path_name().split('.')[0] if mat else ''])
        while isinstance(mat,u.MaterialInstanceConstant):
            path=mat.get_path_name().split('.')[0]
            if path in parents: break
            mat=mat.get_editor_property('parent')
            if mat is not None:parents[path]=mat.get_path_name().split('.')[0]
    data['slots']=slots
    meshes[key]=data
out.write_text(json.dumps({'packages':dict(sorted(types.items())),'meshes':dict(sorted(meshes.items())),
                           'parents':dict(sorted(parents.items()))},indent=2),encoding='utf-8')
u.log('Art survey: %d assets, %d meshes' % (len(types),len(meshes)))
