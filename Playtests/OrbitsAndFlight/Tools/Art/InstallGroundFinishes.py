"""Install only the edited expressions. Keep all scan assignments and instance overrides."""
from pathlib import Path
import unreal as ue
root=Path(__file__).resolve().parents[1]/'SurfaceShaders'
E,L=ue.MaterialEditingLibrary,ue.EditorAssetLibrary
for name in ('M_PlanetDeposits','M_FieldStone','M_SampledExposure'):
    master=L.load_asset('/Game/Survey/Geology/Scans/'+name)
    rock=name=='M_SampledExposure'
    needle='FaceNormalTS' if rock else 'struct FRegionalStone'
    nodes=[n for n in E.get_material_expressions(master)
           if isinstance(n,ue.MaterialExpressionCustom) and needle in n.get_editor_property('code')]
    assert len(nodes)==1,(name,len(nodes))
    source=['SampledExposure'] if rock else ['GeologicalProvince','ScannedTerrain']
    nodes[0].set_editor_property('code','\n'.join((root/(s+'.ush')).read_text(encoding='utf-8-sig') for s in source))
    E.recompile_material(master)
    assert L.save_loaded_asset(master,False)
    ue.log('REFIT ground '+name)
