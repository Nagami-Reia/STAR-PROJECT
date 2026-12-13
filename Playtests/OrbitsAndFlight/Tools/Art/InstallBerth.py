"""Restore the orbital palette on the new approach, lock, window and archive assemblies."""
from pathlib import Path
import json, runpy
import unreal as u
root=Path(__file__).resolve().parents[2]
tools=root/'Tools'
api=runpy.run_path(str(tools/'Art/ReimportGeometry.py'))
rebuild,ed,lib=api['rebuild'],api['ed'],api['lib']
parts=json.loads((root/'ArtSource/FieldService/Station/geometry.json').read_text())
refs={slot:'/Game/Survey/StationArt/Finishes/MI_'+slot for p in parts.values() for slot in p['materials']}
rebuild('FieldService/Station','StationArt',['StationBerth'],tolerance=115.,source_uvs=2)
rebuild('FieldService/Station','StationArt',[k for k in parts if k!='StationBerth'],tolerance=7.,shipping_finishes=refs,source_uvs=2)
rebuild('FieldService','StationArt',['GalleryRibs'],tolerance=4.,shipping_finishes=refs)
rebuild('FieldService','Ship/Mechanisms',['PressureCollar'])
rebuild('FlightMechanisms','Ship/Mechanisms',['GearWellDoor','StairBayDoor'],source_uvs=2)
rebuild('WorldKits','WorldKits',['ArchiveBay'],source_uvs=2)
rebuild('WorldKits','WorldKits',['BerthServices'],tolerance=33.,source_uvs=2)
# The 476 mm service reel hubs project outwards from rails at ±2.93 m.
berth=u.load_asset('/Game/Survey/WorldKits/BerthServices').get_bounds()
assert abs(berth.origin.y)<.05 and abs(berth.box_extent.y-340.6)<.05
change=runpy.run_path(str(tools/'Art/InstallFinishes.py'))['change']
change('/Game/Survey/Workshop/Profiles/StationLockGallery/MI_StationLockGallery_PolarisedPane',
       dict(Opacity=.29,Glow=.013,Dirt=.046,RoughMin=.065,RoughMax=.19))
change('/Game/Survey/Workshop/Profiles/ArchiveCounter/MI_ArchiveCounter_PressureIvory',
       dict(RoughMin=.51,RoughMax=.72,Wear=.15,Dirt=.085),dict(PaintColor=(.434,.405,.352)))
u.log('REFIT orbital station saved')
