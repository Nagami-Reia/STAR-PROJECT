"""Restore the civil palette after the apron and frontage rebuild."""
from pathlib import Path
import runpy
import unreal as u

tools=Path(__file__).resolve().parents[1]
rebuild=runpy.run_path(str(tools/'Art/ReimportGeometry.py'))['rebuild']
rebuild('Architecture','SettlementArt',['MeridianPortTower','PortLoadingBridge'],tolerance=12.)
rebuild('WorldKits','WorldKits',['TerminalFacade'],tolerance=2.,source_uvs=2)
lib=runpy.run_path(str(tools/'Art/InstallFinishes.py'))
for surface,hue,lo,hi in (
    ('ServiceIvory',(.53,.512,.448),.38,.62),
    ('CastAggregate',(.25,.23,.195),.62,.86),
    ('GalleryTeal',(.031,.087,.08),.39,.56)):
    lib['change']('/Game/Survey/Workshop/Profiles/MeridianPortTower/MI_MeridianPortTower_'+surface,
        dict(Wear=.14,Dirt=.11,RoughMin=lo,RoughMax=hi),dict(PaintColor=hue))
u.log('REFIT apron saved')
