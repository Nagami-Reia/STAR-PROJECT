"""Rebuild existing UE mesh families without replacing their painted finishes."""
import json
import os
from pathlib import Path
import runpy

import unreal as u

root=Path(__file__).resolve().parents[2]
tools=root/'Tools'
fbx=runpy.run_path(str(tools/'ImportSurveyMeshes.py'))
ed=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
lib=u.EditorAssetLibrary
measure=fbx['measure_mesh']
u.SystemLibrary.execute_console_command(None,'Interchange.FeatureFlags.Import.FBX 0')


def key(slot):
    name=str(slot.get_editor_property('imported_material_slot_name'))
    return str(slot.material_slot_name) if name in ('None','') else name


def rebuild(folder,dest,names,tolerance=3.,shipping_finishes=None,source_uvs=1,local_bounds=None):
    folder=root/'ArtSource'/folder
    package='/Game/Survey/'+dest
    targets=[]
    fallback=dict(shipping_finishes or {})
    for name in names:
        old=u.load_asset(package+'/'+name)
        if not old:raise ValueError(name)
        refs={}
        for slot in old.get_editor_property('static_materials'):
            material=slot.get_editor_property('material_interface')
            if material:
                refs[key(slot)]=material.get_path_name()
                fallback.setdefault(key(slot),refs[key(slot)])
        targets.append((name,refs,measure(old)))
    for name,refs,previous in targets:
        if os.getenv('STAR_MESH') and name not in os.environ['STAR_MESH'].split(','):continue
        source=folder/(name+'.fbx')
        if not source.is_file():raise FileNotFoundError(source)
        mesh=fbx['import_mesh'](source,package,[{'uv_layers':list(range(source_uvs))}])
        # Decorative pieces such as the cabin window must stay pass-through
        # even when the source contains a proxy hull.
        if not previous['simple_collision_shapes'] and not previous['convex_collision_shapes']:
            if ed.get_convex_collision_count(mesh) or ed.get_simple_collision_count(mesh):
                ed.remove_collisions(mesh)
        for idx,slot in enumerate(mesh.get_editor_property('static_materials')):
            label=key(slot)
            path=refs.get(label) or fallback.get(label)
            if not path:raise ValueError(f'{name} unmapped slot {label}')
            mat=u.load_asset(path)
            if not mat:raise ValueError(path)
            mesh.set_material(idx,mat)
        assert ed.set_lods(mesh,fbx['reduction_options']())>=0
        current=measure(mesh)
        delta=max(abs(a-b) for k in ('center_cm','half_extent_cm')
                  for a,b in zip(previous[k],current[k]))
        triangles=[level['triangles'] for level in current['levels']]
        u.log(f'REFIT {name} LODs {triangles} bounds delta {delta:.3f}cm')
        if local_bounds and name in local_bounds:
            # Replacement parts can shrink when a baked-in proxy is removed.
            # Check the intended bounds relative to the hinge in the new drawing.
            actual=current['center_cm']+current['half_extent_cm']
            assert len(actual)==len(local_bounds[name])==6
            assert max(abs(a-b) for a,b in zip(actual,local_bounds[name]))<.1,(name,actual)
        else:
            assert delta<tolerance,(name,current['center_cm'],current['half_extent_cm'])
        for prop in ('simple_collision_shapes','convex_collision_shapes'):
            assert current[prop]==previous[prop],(name,prop,current[prop],previous[prop])
        assert len(triangles)==3 and min(triangles)>0
        assert all(s['material'] for s in current['materials'])
        if name=='CrewFuselage':
            drawing=json.loads((root/'ArtSource/SurveyCraft/Geometry.json').read_text())
            x,y,_=current['half_extent_cm']
            assert abs(y*2.-drawing['span']*100.)<1. and abs(x*2.-drawing['length']*100.)<3.
            assert current['convex_collision_shapes']>=20
            u.log(f'REFIT main hull span {2*y:.2f} cm, length {2*x:.2f} cm, contacts {current["convex_collision_shapes"]}')
        assert lib.save_loaded_asset(mesh,False)


def launch():
    runpy.run_path(str(tools/'LaunchFinishes.py'))['pressure_glazing']()
    e=u.MaterialEditingLibrary
    m=u.load_asset('/Game/Survey/Ship/Mechanisms/M_ThrusterStream')
    mask=e.get_material_property_input_node(m,u.MaterialProperty.MP_EMISSIVE_COLOR)
    jet=e.get_inputs_for_material_expression(m,mask)[0]
    assert isinstance(jet,u.MaterialExpressionCustom)
    jet.set_editor_property('code',(tools/'SurfaceShaders/Exhaust.ush').read_text(encoding='utf-8-sig'))
    e.recompile_material(m)
    assert lib.save_loaded_asset(m,False)
    parts=list(json.loads((root/'ArtSource/CrewCabin/Components.json').read_text()))
    parts+=['CrewExtension'+part for part in ('Cassette','Post','Rail','Shoe','Slide','Tread')]
    rebuild('CrewCabin','CrewCabin',parts,source_uvs=2)
    gear=[a+b for a in ('AftPort','AftStarboard','NosePort','NoseStarboard') for b in ('Leg','Shoe','Pad')]
    rebuild('FlightMechanisms','Ship/Mechanisms',gear,source_uvs=2)
    u.log('REFIT launch complete')


if __name__=='__main__':
    launch()
