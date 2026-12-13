"""Keep the full crew scan for close-ups. Reduce the same skeleton on the concourse."""
from pathlib import Path
import json
import unreal as u

root=Path(__file__).resolve().parents[2]
asset=u.load_asset('/Game/Survey/Crew/Surveyor')
ed=u.get_editor_subsystem(u.SkeletalMeshEditorSubsystem)
def section(i):
    return dict(vertices=ed.get_num_verts(asset,i),sections=ed.get_num_sections(asset,i))
def bindings():
    return [s.get_editor_property('material_interface').get_path_name() for s in asset.get_editor_property('materials')]
initial=section(0)
surfaces=bindings()
bones=asset.get_editor_property('skeleton').get_path_name()
assert len(surfaces)==24
if ed.get_lod_count(asset)<4:
    assert ed.regenerate_lod(asset,4,False,False)
levels=[section(i) for i in range(ed.get_lod_count(asset))]
u.log('REFIT suit detail levels '+str(levels))
assert initial==levels[0] and len(levels)==4 and surfaces==bindings()
assert all(0<b['vertices']<a['vertices'] and b['sections'] for a,b in zip(levels,levels[1:]))
assert bones==asset.get_editor_property('skeleton').get_path_name()
assert u.EditorAssetLibrary.save_loaded_asset(asset,False)
(root/'Build/Refit/CrewLevels.json').write_text(json.dumps(dict(levels=levels,skeleton=bones,materials=surfaces),indent=2))
