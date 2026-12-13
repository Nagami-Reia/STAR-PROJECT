"""Update the dynamic seal frost in place, retaining the inspection window texture."""
from pathlib import Path
import runpy
import unreal as u
thermal=runpy.run_path(str(Path(__file__).resolve().parents[1]/'InstallThermalFinishes.py'))
edit=u.MaterialEditingLibrary
mat=u.load_asset(thermal['DEST']+'/M_SampleWindow')
P=u.MaterialProperty
front=[n for n in edit.get_material_expressions(mat) if isinstance(n,u.MaterialExpressionCustom)
       and 'Grain' in n.get_editor_property('code') and 'Ice' in n.get_editor_property('code')]
assert len(front)==1
front[0].set_editor_property('code',thermal['FROST_FRONT'])
for prop,key in ((P.MP_OPACITY,'PANE_OPACITY'),(P.MP_ROUGHNESS,'PANE_ROUGHNESS')):
    node=edit.get_material_property_input_node(mat,prop)
    assert isinstance(node,u.MaterialExpressionCustom)
    node.set_editor_property('code',thermal[key])
edit.recompile_material(mat)
assert u.EditorAssetLibrary.save_loaded_asset(mat,False)
u.log('REFIT sample inspection window saved')
