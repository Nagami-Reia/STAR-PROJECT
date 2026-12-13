"""Export articulated components from the editable survey ship, in metres at their hinges."""
import json
import math
import sys
from pathlib import Path

import bpy
from mathutils import Vector

out = Path(__file__).resolve().parent
models = out.parents[2] / "Production" / "Modeling"
sys.path.insert(0, str(models / "Shared"))
sys.path.insert(0, str(out.parent / "SurveyCraft"))
import LandingGear
from BlenderKit import Family, collection

ship = models / "Ship"
bpy.ops.wm.open_mainfile(filepath=str(ship / "SurveyShip.blend"))
ext = bpy.data.collections["SRC_Exterior_Editable"]
kit = Family.__new__(Family)
kit.root, kit.source, kit.output = out, ext, collection("Flight mechanism deliveries")
kit.parts, kit.exports, kit.export_objects = {}, {}, {}
kit.finishes = json.loads((ship / "SurfaceLibrary.json").read_text())
kit.maps={}
original = list(ext.objects)
exhaust_only = "--exhaust-only" in sys.argv

def centre(obj):
    return obj.matrix_world @ (sum((Vector(v) for v in obj.bound_box), Vector()) / 8.)

gear_parts = {"Landing shoe heel", "Upswept landing sole", "Trunnion block", "Exposed piston",
              "Oleo cylinder", "Dust wiper collar", "Fork cheek", "Axle pin", "Drag stay",
              "Sole drainage rib", "Oleo torque link", "Scissors pivot", "Brake hose", "Crimp fitting"}
steps = {"Step casting", "Grip tread", "Worn nosing", "Polished tread crown"}
gear = [[] for _ in range(4)]
upper, lower, shell = [], [], []
for obj in original:
    name = obj.name.split(".")[0]
    p = centre(obj)
    if name in gear_parts:
        gear[int(p.x > 0) * 2 + int(p.y < 0)].append(obj)
    elif name in steps:
        (lower if p.z < -1.05 else upper).append(obj)
    elif name in {"Threshold bridge", "Threshold knee"}:
        upper.append(obj)
    elif name != "Boarding stringer":
        shell.append(obj)

steel, alloy, yellow = "M_Cockpit_FrameMatte", "M_Metal_Bare", "M_Safety_Yellow"
mid = (.875, -1.852, -1.075)
top = (.875, -1.218, -.298)
for x in (.52, 1.23):
    lower.append(kit.beam("Lower stair rail", (x,-2.19,-2.), (x,mid[1],mid[2]), .072,.072,steel,.013))
    upper.append(kit.beam("Upper stair rail", (x,mid[1],mid[2]), (x,-1.515,-.14), .072,.072,steel,.013))
    upper.append(kit.tube("Knuckle barrel", (x-.045,mid[1],mid[2]),(x+.045,mid[1],mid[2]),.058,alloy,sides=20))
    lower.append(kit.tube("Knuckle pin", (x-.051,mid[1],mid[2]),(x+.051,mid[1],mid[2]),.027,yellow,sides=16))

for x in (-1.92,1.61):
    for y in (-.83,.83):
        shell.append(kit.tube("Lift nozzle recess",(x,y,-.555),(x,y,-.498),.176,"M_Engine_Heat",sides=32))
        shell.append(kit.ring("Lift nozzle collar",(x,y,-.553),(0,0,1),.157,.023,alloy,32))
        shell.append(kit.ring("Ceramic injector",(x,y,-.566),(0,0,1),.105,.011,"M_Engine_Heat",24))
        for i in range(6):
            a=math.tau*i/6
            shell.append(kit.beam("Lift nozzle vane",(x+.041*math.cos(a),y+.041*math.sin(a),-.559),
                         (x+.142*math.cos(a+.16),y+.142*math.sin(a+.16),-.559),.009,.013,steel,.002))

def deliver(name, objects, pivot=(0.,0.,0.)):
    if exhaust_only:
        return
    if not objects:
        raise RuntimeError("No geometry for " + name)
    kit.export(name, objects, pivot=pivot)

deliver("FlightFuselage", shell)
if not exhaust_only:
    kit.material(LandingGear.PAINT,(.59,.50,.39),.56,metal=.28,tile=None)
    for name,pivot,ankle in LandingGear.stations():
        strut,shoe,pad=LandingGear.build_leg(kit,pivot,ankle,separate_pad=True)
        deliver(name+"Leg",strut,pivot)
        deliver(name+"Shoe",shoe,pivot)
        deliver(name+"Pad",pad,ankle)
deliver("StairHead",upper,top)
deliver("StairFoot",lower,mid)

pieces=[kit.box("Bay door skin",(0,.23,0),(1.53,.46,.040),"M_Hull_Trim",.024),
        kit.box("Door stiffening pan",(0,.23,.028),(1.38,.39,.028),steel,.016)]
for x in (-.60,-.2,.2,.60):
    pieces.append(kit.box("Bay door rib",(x,.23,.048),(.032,.32,.027),alloy,.009))
for x in (-.54,.54):
    pieces.append(kit.tube("Door hinge",(x-.07,.014,.014),(x+.07,.014,.014),.027,alloy,sides=16))
for s in (-1.,1.):
    pieces.append(kit.box("Door edge return",(s*.723,.23,.03),(.033,.37,.032),steel,.006))
    pieces.append(kit.box("Lower rebate",(s*.697,.23,-.019),(.013,.353,.005),steel,.002))
    for y in (.09,.368):
        pieces.append(kit.tube("Setting stud",(s*.724,y,.046),(s*.724,y,.053),.011,alloy,sides=8))
for y in (.043,.421):
    pieces.append(kit.box("Door hem",(0,y,.034),(1.455,.024,.027),alloy,.006))
deliver("GearWellDoor",pieces)
stair_lid=[kit.box("Stair cassette lid",(0,-.365,0),(.91,.73,.048),"M_Hull_Paint",.019),
           kit.box("Recessed step latch",(0,-.64,-.033),(.18,.043,.024),steel,.009)]
for s in (-1.,1.):
    stair_lid.append(kit.box("Lid fold",(s*.417,-.362,.028),(.029,.646,.037),steel,.006))
    stair_lid.append(kit.box("Weather seam",(s*.395,-.366,-.024),(.009,.669,.006),steel,.002))
    for y in (-.65,-.13):
        stair_lid.append(kit.tube("Seating screw",(s*.381,y,-.028),(s*.381,y,-.021),.012,steel,sides=8))
for y in (-.064,-.32,-.618):
    stair_lid.append(kit.box("Lid stiffener",(0,y,.033),(.81,.04,.038),steel,.006))
deliver("StairBayDoor",stair_lid)

# The shader uses longitudinal UVs and the per-corner red channel to distinguish the hot core.
verts,faces,uvs,cores=[],[],[],[]
sections=[(0.,.68),(.035,.79),(.12,.91),(.22,1.),(.34,1.03),(.46,1.02),(.60,.95),
          (.72,.835),(.83,.66),(.91,.46),(.97,.25),(1.,.05)]
sides=48
for core,length,width in ((0,1.,1.),(.45,.87,.72),(1,.65,.43)):
    first=len(verts)
    for t,r in sections:
        for j in range(sides):
            angle=math.tau*j/sides
            verts.append((t*length,math.cos(angle)*r*width,math.sin(angle)*r*width))
    for i in range(len(sections)-1):
        for j in range(sides):
            k=(j+1)%sides
            faces.append((first+i*sides+j,first+i*sides+k,first+(i+1)*sides+k,first+(i+1)*sides+j))
            uvs.extend(((sections[i][0],j/sides),(sections[i][0],(j+1)/sides),
                        (sections[i+1][0],(j+1)/sides),(sections[i+1][0],j/sides)))
            cores.extend([(core,0,0,1)]*4)
# Keep the luminous throat visible when a pilot looks straight into the exit.
# Vertex colour blends the hot axial region into the dimmer edges of the flow.
# A small recessed luminous aperture is visible end-on. The radial UV fades it to the dark throat.
start=len(verts)
verts.append((.001,0.,0.))
for j in range(sides):
    ang=math.tau*j/sides
    verts.append((.001,.37*math.cos(ang),.37*math.sin(ang)))
for j in range(sides):
    faces.append((start,start+1+j,start+1+(j+1)%sides))
    uvs.extend(((-1.,.5),(-.001,j/sides),(-.001,(j+1)/sides)))
    cores.extend([(1.,0.,0.,1.)]*3)
mesh=bpy.data.meshes.new("Exhaust flow surfaces")
mesh.from_pydata(verts,[],faces)
mesh.update()
for polygon in mesh.polygons:
    polygon.use_smooth=len(polygon.vertices)==4
mesh.uv_layers.new(name="Flow").uv.foreach_set("vector",[v for uv in uvs for v in uv])
colors=mesh.color_attributes.new(name="Core",type="BYTE_COLOR",domain="CORNER")
colors.data.foreach_set("color",[v for color in cores for v in color])
mesh.color_attributes.active_color=colors
mesh.materials.append(bpy.data.materials[alloy])
plume=bpy.data.objects.new("ExhaustStream",mesh)
kit.output.objects.link(plume)
bpy.ops.object.select_all(action="DESELECT")
plume.select_set(True)
bpy.context.view_layer.objects.active=plume
bpy.ops.export_scene.fbx(filepath=str(out/"ExhaustStream.fbx"),use_selection=True,axis_forward="-Y",axis_up="Z",
                         apply_unit_scale=True,use_triangles=True,colors_type="SRGB",bake_anim=False)
if not exhaust_only:
    (out/"Components.json").write_text(json.dumps(kit.exports,indent=2)+"\n")
