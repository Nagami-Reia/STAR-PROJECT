"""Render the installed solid assemblies from the reference camera, with the pressure door open."""
import bpy
import json
import math
from pathlib import Path
from mathutils import Vector,Quaternion,Matrix

HERE=Path(__file__).resolve().parent
OUT=HERE.parents[1]/"Build/Evidence/ReferenceQuarter"
OUT.mkdir(parents=True,exist_ok=True)
bpy.ops.wm.open_mainfile(filepath=str(HERE.parent/"CrewCabin/CrewCabin.blend"))
source=bpy.context.scene
scene=bpy.data.scenes.new("Survey launch inspection")
bpy.context.window.scene=scene
root=scene.collection
manifest=json.loads((HERE.parent/"CrewCabin/Components.json").read_text())
mechanisms=json.loads((HERE.parent/"FlightMechanisms/Components.json").read_text())
def include(name,transform=None):
    obj=bpy.data.objects[name].copy()
    root.objects.link(obj)
    obj.hide_set(False);obj.hide_render=False;obj.hide_viewport=False
    obj.matrix_world=Matrix.Identity(4) if transform is None else transform
    return obj
for name in ("CrewFuselage","CrewInterior"):
    include(name)
for name in ("CrewStairHead","CrewStairFoot","CrewStick","CrewThrottle","CrewLiftLever","CrewPedalL","CrewPedalR"):
    row=manifest[name]
    include(name,Matrix.Translation(Vector(row["pivot_m"])))
hinge=Vector(manifest["CrewHatch"]["pivot_m"])
knob=Vector(manifest["CrewHandle"]["pivot_m"])
swing=Matrix.Rotation(math.radians(-105 if hinge.x<.85 else 105),4,"Z")
include("CrewHatch",Matrix.Translation(hinge)@swing)
include("CrewHandle",Matrix.Translation(hinge)@swing@Matrix.Translation(knob-hinge)@Matrix.Rotation(math.radians(-62 if hinge.x<.85 else 62),4,"Y"))
for name,row in mechanisms.items():
    if name.endswith(("Shoe","Leg")):include(name,Matrix.Translation(Vector(row["pivot_m"])))
for matname in ("M_Glazing_ExteriorSmoked","M_Glazing_OpticalClear"):
    m=bpy.data.materials.get(matname)
    if m and m.node_tree:
        shader=next((n for n in m.node_tree.nodes if n.type=='BSDF_PRINCIPLED'),None)
        if shader:
            shader.inputs["Base Color"].default_value=(.025,.032,.037,1.)
            shader.inputs["Roughness"].default_value=.10
            shader.inputs["Metallic"].default_value=.0
            shader.inputs["Transmission Weight"].default_value=.45
            shader.inputs["Alpha"].default_value=.71
# Use the same measured paint parameters as the real-time materials.
import ast
material_source=ast.parse((HERE.parents[1]/"Tools/LaunchFinishes.py").read_text())
swatches=ast.literal_eval(next(n.value for n in material_source.body if isinstance(n,ast.Assign)
                        and any(getattr(t,"id","")=="SWATCHES" for t in n.targets)))
for name,(tile,pigment,metal,rough) in swatches.items():
    material=bpy.data.materials.get(name)
    if not material or not material.node_tree:continue
    nodes=material.node_tree.nodes
    shader=next((n for n in nodes if n.type=="BSDF_PRINCIPLED"),None)
    if not shader:continue
    shader.inputs["Metallic"].default_value=metal;shader.inputs["Roughness"].default_value=rough
    shader.inputs["Base Color"].default_value=(*pigment,1.)
    grain=nodes.new("ShaderNodeTexImage");grain.image=bpy.data.images.load(str(HERE/"Finishes"/("T_"+tile+"Grain.png")),check_existing=True)
    grain.image.colorspace_settings.name="Non-Color"
    mul=nodes.new("ShaderNodeMixRGB");mul.blend_type="MULTIPLY";mul.inputs[0].default_value=.64;mul.inputs[1].default_value=(*pigment,1.)
    material.node_tree.links.new(grain.outputs["Color"],mul.inputs[2]);material.node_tree.links.new(mul.outputs[0],shader.inputs["Base Color"])
world=bpy.data.worlds.new("Neutral inspection room")
scene.world=world
world.use_nodes=True
world.node_tree.nodes.get("Background").inputs[0].default_value=(.78,.80,.83,1.)
world.node_tree.nodes.get("Background").inputs[1].default_value=.27
def light(label,xyz,size,power):
    d=bpy.data.lights.new(label,"AREA");d.energy=power;d.shape="DISK";d.size=size
    o=bpy.data.objects.new(label,d);root.objects.link(o);o.location=xyz;o.rotation_euler=(-o.location).to_track_quat('-Z','Y').to_euler()
light("Broad key",(2.,-8.,13.),10.,4800)
light("Canopy return",(1.,10.,6.),10.,1600)
light("Soft front reflection",(11.,-7.,2.7),5.,530)
for name,xyz,watts in (("Boarding lamp",(.19,-.25,1.58),40),("Pedestal flood",(4.78,.39,1.53),14)):
    bulb=bpy.data.lights.new(name,"POINT");bulb.energy=watts;bulb.color=(1.,.79,.56);bulb.shadow_soft_size=.095
    fixture=bpy.data.objects.new(name,bulb);root.objects.link(fixture);fixture.location=xyz
camera_values=json.loads((HERE/"ReferenceStations.json").read_text())["views"]["quarter"]
az,el,roll,distance,px,cx,cy=camera_values
a,b=map(math.radians,(az,el))
d=Vector((math.cos(a)*math.cos(b),math.sin(a)*math.cos(b),math.sin(b)))
cam=bpy.data.cameras.new("Reference camera");eye=bpy.data.objects.new("Reference camera",cam);root.objects.link(eye)
eye.location=d*distance;eye.rotation_mode='QUATERNION'
eye.rotation_quaternion=(-d).to_track_quat('-Z','Y')@Quaternion((0,0,1),math.radians(roll))
cam.lens=px*distance*36./555;cam.sensor_width=36;cam.sensor_fit="HORIZONTAL"
cam.shift_x=(555./2-cx)/555.;cam.shift_y=(cy-195./2)/555.
scene.camera=eye
scene.render.engine="CYCLES";scene.cycles.samples=12
scene.cycles.use_denoising=True
scene.render.film_transparent=True
scene.render.resolution_x,scene.render.resolution_y=1110,390
scene.render.resolution_percentage=100
scene.render.image_settings.file_format="PNG";scene.render.image_settings.color_mode="RGBA"
scene.render.filepath=str(OUT/"model-quarter.png")
bpy.ops.render.render(write_still=True)
floor=bpy.data.meshes.new("Studio floor")
floor.from_pydata([(-150,-150,-2.204),(150,-150,-2.204),(150,150,-2.204),(-150,150,-2.204)],[],[(0,1,2,3)])
floor_obj=bpy.data.objects.new("Inspection floor",floor);root.objects.link(floor_obj)
floor_obj.is_shadow_catcher=True
scene.cycles.samples=32
scene.render.filepath=str(OUT/"model-quarter-ground.png")
bpy.ops.render.render(write_still=True)
