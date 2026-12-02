"""Read a static mesh's render data, material bindings and collision in Unreal Editor."""
import argparse
import json
from pathlib import Path
import unreal


def measure(mesh):
    if not isinstance(mesh, unreal.StaticMesh):
        raise ValueError("Expected an imported Unreal static mesh")
    editor = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    if not editor:
        raise RuntimeError("Open the full Unreal Editor to inspect static mesh LODs and collision")
    box = mesh.get_bounds()
    slots = []
    for slot in mesh.get_editor_property('static_materials'):
        material = slot.get_editor_property('material_interface')
        slots.append(dict(slot=str(slot.get_editor_property('material_slot_name')),
                          imported_slot=str(slot.get_editor_property('imported_material_slot_name')),
                          material=material.get_path_name() if material else None))
    levels = []
    for lod in range(editor.get_lod_count(mesh)):
        levels.append(dict(lod=lod, vertices=editor.get_number_verts(mesh, lod),
                           triangles=mesh.get_num_triangles(lod), sections=mesh.get_num_sections(lod),
                           uv_channels=mesh.get_num_tex_coords(lod)))
    return dict(asset=mesh.get_path_name(), center_cm=[box.origin.x, box.origin.y, box.origin.z],
                half_extent_cm=[box.box_extent.x, box.box_extent.y, box.box_extent.z], materials=slots, levels=levels,
                simple_collision_shapes=editor.get_simple_collision_count(mesh),
                convex_collision_shapes=editor.get_convex_collision_count(mesh))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('asset', help='Unreal asset path, for example /Game/Survey/Geology/BasaltBlock')
    parser.add_argument('output', type=Path)
    options = parser.parse_args()
    result = measure(unreal.load_asset(options.asset))
    options.output.parent.mkdir(parents=True, exist_ok=True)
    options.output.write_text(json.dumps(result, indent=2)+'\n', encoding='utf-8')
    unreal.log(f"Measured {result['asset']} at {len(result['levels'])} levels of detail")
