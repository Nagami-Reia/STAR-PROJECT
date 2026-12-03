"""Equalize the lowest-resolution painted surfaces with adjoining walkable assets."""
import unreal as u
E=u.MaterialEditingLibrary
L=u.EditorAssetLibrary
master=u.load_asset('/Game/Survey/Architecture/Finishes/M_CivilScan')
if 'UVScale' not in [str(n) for n in E.get_scalar_parameter_names(master)]:
    uv=E.create_material_expression(master,u.MaterialExpressionTextureCoordinate,-1280,-40)
    rate=E.create_material_expression(master,u.MaterialExpressionScalarParameter,-1280,140)
    rate.set_editor_property('parameter_name','UVScale')
    rate.set_editor_property('default_value',1.)
    scaled=E.create_material_expression(master,u.MaterialExpressionMultiply,-1000,70)
    assert E.connect_material_expressions(uv,'',scaled,'A') and E.connect_material_expressions(rate,'',scaled,'B')
    for expr in E.get_material_expressions(master):
        if isinstance(expr,u.MaterialExpressionTextureSampleParameter2D):
            assert E.connect_material_expressions(scaled,'',expr,'UVs')
    E.recompile_material(master)
    assert L.save_loaded_asset(master,False)
root='/Game/Survey/Workshop/Profiles/'
for name,slot,scale in [('QuarryBatchSilo','Cladding',1.08),('AshgateScrubber','Cladding',1.05),('AshgateKiln','Cladding',1.05),('SoundingTransducer','CraneOchre',.216)]:
    mi=u.load_asset(root+name+'/MI_'+name+'_'+slot)
    assert mi,(name,slot)
    E.set_material_instance_scalar_parameter_value(mi,'UVScale',scale)
    E.update_material_instance(mi)
    assert L.save_loaded_asset(mi,False)
print('WORLD_SCENE_TEXEL_LIMITS_READY')
