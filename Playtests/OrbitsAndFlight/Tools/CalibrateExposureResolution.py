"""Set playable exposure albedo resolution against the physical 0.45 m stone sampling period."""
import unreal as u

for body in ('Basalt','Iron','Ice','Lava'):
    path='/Game/Survey/Geology/Scans/T_'+body+'FaceColor'
    colour=u.load_asset(path)
    assert colour and colour.get_editor_property('srgb'),path
    colour.set_editor_property('max_texture_size',512)
    assert u.EditorAssetLibrary.save_loaded_asset(colour,False)
print('FIELD_EXPOSURE_DENSITY_READY',512/.45)
