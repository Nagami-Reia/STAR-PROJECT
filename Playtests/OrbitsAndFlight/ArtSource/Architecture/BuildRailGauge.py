"""Express suspension oil glass, modelled in metres from the rail-sight-glass design sheet."""
import json
import sys
from pathlib import Path

import bpy

ROOT=Path(__file__).resolve().parent
sys.dont_write_bytecode=True
sys.path.insert(0,str(ROOT))
from BuildArchitecture import Mesh,setup_materials

def build():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system="METRIC"
    setup_materials()
    for name,rgba in (("PressureGlass",(.60,.77,.76,.14)),("Ivory",(.47,.53,.48,1.))):
        m=bpy.data.materials.new(name);m.diffuse_color=rgba
    mesh=Mesh()
    mesh.slab((0,.016,-.015),.337,.020,.149,"Stainless",.012)
    mesh.slab((0,-.001,.000),.274,.012,.116,"Ivory",.003)
    for z in (-.009,.110):
        mesh.slab((0,-.009,z),.323,.052,.014,"Stainless",.008)
        mesh.slab((0,-.016,z+.003),.278,.030,.010,"Carbon",.003)
    for x in (-.147,.147):
        mesh.slab((x,-.009,-.008),.032,.050,.132,"Stainless",.008)
        for z in (.008,.105):
            mesh.tube((x,-.032,z),(x,-.037,z),.006,"Brass",12)
            mesh.tube((x,-.037,z),(x,-.0378,z),.0025,"Carbon",6)
    for j in range(9):
        z=.010+.012*j
        mesh.beam((.127,-.010,z),(.121-(.007 if j%4==0 else 0),-.010,z),.0018,.0015,"Carbon")
    mesh.slab((0.,-.029,.001),.264,.0032,.109,"PressureGlass",.001)
    for x in (-.130,.130):
        mesh.slab((x,-.031,.002),.005,.004,.109,"Carbon",.0007)
        mesh.slab((x,-.033,.004),.0016,.0015,.103,"Brass",.0003)
    for z in (.001,.106):
        mesh.slab((0,-.028,z),.256,.006,.004,"Carbon",.001)
    mesh.tube((-.086,.002,-.013),(-.086,.002,-.029),.011,"Brass",6)
    mesh.pipe([(-.086,.002,-.027),(-.086,.002,-.047),(-.079,.002,-.053),(.009,.002,-.053),(.020,.017,-.053)],.006,"Brass")
    out=ROOT/"RailGauge";out.mkdir(exist_ok=True)
    stats=mesh.asset("CarriageOilGlass",.001,out)
    (out/"geometry.json").write_text(json.dumps({"CarriageOilGlass":stats},indent=2)+"\n")
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(out/"RailGauge.blend"),compress=True)

if __name__=="__main__":build()
