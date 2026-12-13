"""Export the telescoping lower stair modules in metres. Tread origins are on the boot surface."""
import json
import math
import sys
from pathlib import Path

import bpy

out = Path(__file__).resolve().parent
model_library = out.parents[2] / "Production/Modeling"
sys.path.insert(0, str(model_library / "Shared"))
from BlenderKit import Family

kit = Family(out)
kit.finishes = json.loads((model_library / "Ship/SurfaceLibrary.json").read_text())
metal, polished, dark = "M_Metal_Bare", "M_Metal_Polished", "M_Cockpit_FrameMatte"
grip, yellow, rubber = "M_Walkway_Tread", "M_Safety_Yellow", "M_Shoe_Rubber"
for name in (metal, polished, dark, grip, yellow, rubber):
    mat = bpy.data.materials.new(name)
    mat.diffuse_color = (*kit.finishes[name]["color"], 1.)


def pin(group, x, y, z, half_width, radius):
    group.append(kit.tube("Through pin", (x-half_width, y, z), (x+half_width, y, z), radius, polished, sides=18))
    for side in (-1, 1):
        face = x + side*half_width
        group.append(kit.tube("Retaining washer", (face, y, z), (face+side*.004, y, z), radius*1.43, metal, sides=20))
        group.append(kit.tube("Recessed hex head", (face+side*.004, y, z), (face+side*.008, y, z), radius*.78, dark, sides=6))


kit.group("Open grating and side cheeks")
tread = []
for i in range(27):
    x = (i-13)*.033
    tread.append(kit.box("Load bar", (x, 0, -.013), (.006, .238, .024), grip, .0017, .42))
for i in range(7):
    y = (i-3)*.034
    tread.append(kit.box("Swaged crossbar", (0, y, -.011), (.882, .007, .020), metal, .0017, .35))
for side in (-1, 1):
    x = side*.455
    tread.append(kit.box("Folded cheek", (x, 0, -.027), (.020,.252,.052), dark, .007))
    for y in (-.081, .081):
        pin(tread, x, y, -.028, .013, .009)
    tread.append(kit.box("Rolled outer edge", (0, side*.126, -.016), (.904,.024,.032), metal,.004,.47))
    for j in range(22):
        x = -.421+j*.040
        tread.append(kit.beam("Pressed chequer", (x-.007,side*.117,-.001),(x+.007,side*.134,-.001),.004,.0025,polished,.0007,.65))
for sign in (-1,1):
    tread.append(kit.box("Returned safety lip",(0,sign*.132,-.031),(.879,.010,.024),metal,.004,.32))
    for x in (-.226,.205):
        tread.append(kit.box("Boot contact surface",(x,sign*.125,-.0005),(.153,.012,.0016),polished,.0007,.74))
kit.export("CrewExtensionTread", tread)

kit.group("Telescopic load channel")
slide = []
# Each metre-long master points along local Z. The engine fits it between surveyed nodes.
slide.append(kit.box("Outer guide web", (0,0,.41),(.051,.063,.82),dark,.005))
for side in (-1,1):
    slide.append(kit.box("Guide return", (side*.027,.014,.41),(.008,.076,.82),metal,.003))
slide.append(kit.box("Nested extrusion", (0,.012,.67),(.042,.055,.66),polished,.004,.36))
slide.append(kit.box("Travel slot", (0,.042,.69),(.015,.004,.54),dark,.002))
slide.append(kit.box("Lock shoulder", (0,.009,.785),(.070,.088,.060),metal,.004,.38))
pin(slide,0,.008,.77,.035,.009)
pin(slide,0,0,.10,.031,.011)
for z in (.438,.932):
    slide.append(kit.box("Guide stop",(0,.043,z),(.031,.008,.018),metal,.002))
for x in (-.019,.019):
    slide.append(kit.box("Slider runner",(x,.039,.682),(.003,.004,.578),polished,.001,.53))
kit.export("CrewExtensionSlide", slide)

kit.group("Handrail and sleeves")
rail = [kit.tube("Handrail", (0,0,0),(0,0,1),.023,yellow,sides=24,wear=.29),
        kit.tube("Crimped join", (0,0,.02),(0,0,.095),.026,metal,sides=20)]
rail.append(kit.tube("Rail return",(0,0,.978),(0,0,.995),.024,metal,end_radius=.022,sides=32))
rail.append(kit.tube("Spun rail cap",(0,0,.995),(0,0,1.),.022,metal,end_radius=.017,sides=32))
for z in (.025,.089):
    rail.append(kit.ring("Crimp bead",(0,0,z),(0,0,1),.026,.0017,metal,32))
kit.export("CrewExtensionRail", rail)
post = [kit.tube("Lower socket", (0,0,0),(0,0,.23),.023,dark,sides=20),
        kit.tube("Upright", (0,0,.16),(0,0,.975),.0185,yellow,sides=20,wear=.31),
        kit.tube("Swivel clevis", (0,0,.96),(0,0,1),.024,metal,sides=18)]
for z in (.16,.21):
    post.append(kit.ring("Swage band",(0,0,z),(0,0,1),.023,.003,polished))
pin(post,0,0,.075,.025,.007)
post.append(kit.tube("Exposed slider",(0,0,.23),(0,0,.402),.019,polished,sides=32))
post.append(kit.ring("Socket gland",(0,0,.231),(0,0,1),.021,.003,metal,32))
kit.export("CrewExtensionPost", post)

kit.group("Pivoting ground shoe")
shoe = [kit.box("Elastomer sole", (0,0,.021),(.158,.218,.042),rubber,.012,.35),
        kit.box("Pressed shoe plate", (0,0,.044),(.131,.185,.012),metal,.006)]
for side in (-1,1):
    shoe.append(kit.box("Rocker ear", (side*.038,0,.073),(.013,.070,.069),dark,.010))
    for y in (-.065,.065):
        shoe.append(kit.tube("Shoe bolt",(side*.047,y,.050),(side*.047,y,.055),.008,polished,sides=6))
pin(shoe,0,0,.085,.050,.014)
for y in (-.080,-.048,-.016,.016,.048,.080):
    shoe.append(kit.box("Serrated sole pad",(0,y,.008),(.161,.021,.016),rubber,.004,.55))
kit.export("CrewExtensionShoe", shoe)

kit.group("Folded stair cassette")
cassette = []
for side in (-1,1):
    cassette.append(kit.box("Cassette side channel",(side*.414,0,0),(.028,.685,.105),dark,.009))
    for y in (-.28,.28):
        pin(cassette,side*.417,y,.004,.020,.017)
for i in range(4):
    cassette.append(kit.box("Nested slide end",(0,-.31+i*.006,-.041+i*.022),(.796-i*.022,.055,.016),metal,.004,.36))
for y in (-.265,.265):
    cassette.append(kit.box("Cassette cross member",(0,y,.04),(.81,.041,.016),dark,.003))
for side in (-1,1):
    cassette.append(kit.box("Folded cassette flange",(0,-.333,.045*side),(.811,.018,.014),metal,.004))
    cassette.append(kit.box("Recessed slide wall",(side*.391,-.201,0),(.012,.214,.087),dark,.003))
cassette.append(kit.box("Cassette throat",(0,-.222,0),(.775,.018,.082),dark,.002))
kit.export("CrewExtensionCassette",cassette)
print("BOARDING_EXTENSION_EXPORTED", {name: data["triangles"] for name,data in kit.exports.items()})
