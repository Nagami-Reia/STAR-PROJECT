"""Reimport the operator on its animation skeleton and rebuild the two carriers."""
from pathlib import Path
import runpy
import sys
import unreal as u

tools=Path(__file__).resolve().parents[1]
art=runpy.run_path(str(tools/'Art/CalibrateSurfaces.py'))
base='/Game/Survey/Crew/'
with_crew=['reskin']
previous=sys.argv
try:
    sys.argv=[str(tools/'ImportSurveyCrew.py')]+with_crew
    runpy.run_path(sys.argv[0])
finally:
    sys.argv=previous
runpy.run_path(str(tools/'Art/ReimportGeometry.py'))['rebuild']('FieldService','Crew',['SurveySatchels'])
material=art['load'](base+'Finishes/M_FieldTextile')
shade=art['graph'](material,u.MaterialProperty.MP_BASE_COLOR,u.MaterialExpressionCustom)
shade.set_editor_property('code',(tools/'SurfaceShaders/FieldCover.ush').read_text(encoding='utf-8-sig'))
art['commit'](material)
for name,albedo,roughness in (
    ('Fabric_SuitOuter',(.490,.456,.384),.795),
    ('Fabric_Convolute',(.114,.113,.098),.805),
    ('Fabric_OxideCanvas',(.294,.058,.025),.748),
    ('Fabric_PackCover',(.311,.27,.204),.82),
    ('Fabric_GloveShell',(.361,.326,.279),.80),
    ('Hard_ShellWhite',(.511,.505,.463),.375),
    ('Hardware_AnodizedAluminum',(.46,.49,.494),.384),
    ('Instrument_Ivory',(.46,.453,.401),.406),
    ('Rubber_BootSole',(.024,.022,.019),.807),
    ('Rubber_GripPad',(.054,.049,.04),.721)):
    art['change'](base+'MI_'+name,dict(Roughness=roughness),dict(Pigment=albedo))
u.log('REFIT suit saved')
