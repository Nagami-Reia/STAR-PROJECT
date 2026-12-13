"""Reimport rolling stock, station fittings and the service court."""
from pathlib import Path
import runpy
import unreal as u
tools=Path(__file__).resolve().parents[1]
rebuild=runpy.run_path(str(tools/'Art/ReimportGeometry.py'))['rebuild']
rebuild('FieldService','Transit',['MeridianExpress','ExpressCoachwork'])
# The original auxiliary frame ended at 6.52 m. Its end bearings now
# coincide with the wheel centres at 7.11 m on the complete carriage.
rebuild('WorldKits','WorldKits',['ExpressUnderframe'],tolerance=73.,source_uvs=2)
frame=u.load_asset('/Game/Survey/WorldKits/ExpressUnderframe').get_bounds()
assert abs(frame.origin.x)<.1 and abs(frame.box_extent.x-724.3)<.1
assert abs(frame.box_extent.y-168.56)<.1 and abs(frame.box_extent.z-151.63)<.1
rebuild('WorldKits','WorldKits',['ConcourseBay'],source_uvs=2)
rebuild('Architecture/RailGauge','Architecture/RailGauge',['CarriageOilGlass'])
rebuild('Architecture/ServiceCourt','Architecture/ServiceCourt',['WaitingShelter','CourierBarrow','BarrowWheel','ThreeLamps','ServiceCut'])
u.log('REFIT express saved')
