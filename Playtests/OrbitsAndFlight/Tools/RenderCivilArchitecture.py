"""Render close inspection views of the authored metre-scale Blender kit and its assigned scan maps."""
from pathlib import Path
import math
import sys
import bpy
from mathutils import Vector

root=Path(__file__).resolve().parents[1]
bpy.ops.wm.open_mainfile(filepath=str(root/"ArtSource/Architecture/CivilArchitecture.blend"))
out=root/"Build/Evidence/ArchitectureRefit/Materials";out.mkdir(parents=True,exist_ok=True)
scene=bpy.context.scene;scene.render.engine="CYCLES";scene.cycles.samples=10;scene.cycles.use_denoising=True
scene.render.resolution_x=560;scene.render.resolution_y=368;scene.render.resolution_percentage=100
scene.world=bpy.data.worlds.new("Daylight surround")
scene.world.use_nodes=True;bg=scene.world.node_tree.nodes.get("Background");bg.inputs[0].default_value=(.67,.75,.84,1);bg.inputs[1].default_value=.38
for ob in scene.objects:ob.hide_render=True
bpy.ops.object.camera_add();cam=bpy.context.object;cam.name="Survey camera";scene.camera=cam
cam.data.type="ORTHO";cam.data.clip_start=.001;cam.data.clip_end=1800
bpy.ops.mesh.primitive_plane_add(size=1,location=(0,0,0));ground=bpy.context.object;ground.name='Backdrop'
mat=bpy.data.materials.new("Studio clay");mat.diffuse_color=(.31,.318,.30,1);ground.data.materials.append(mat)

def light(name,az,elev,power):
    data=bpy.data.lights.new(name,'SUN');data.energy=power;data.angle=math.radians(12)
    ob=bpy.data.objects.new(name,data);scene.collection.objects.link(ob)
    direction=Vector((math.cos(az)*math.cos(elev), math.sin(az)*math.cos(elev),math.sin(elev)))
    ob.rotation_euler=(-direction).to_track_quat('-Z','Y').to_euler()
light("Key",math.radians(-55),math.radians(48),2.8)
light("Rim",math.radians(115),math.radians(29),1.4)
objects=("MeridianGallery","SkyGateCrown","TerracedCrown","DiagonalCrown","MeridianAvenueBay","TerminalHall","MaintenanceHangar","RedbankMill","ColdstepHabitat","AshgateKiln",
         "ArchivePressureNode","ExchangeOpticalBench","QuarryBatchSilo","ArchiveReturnRack","RedbankCompressor","ColdstepReservoir","AshgateScrubber")
if "--" in sys.argv:
    selected=sys.argv[sys.argv.index("--")+1:]
    if not selected or set(selected)-set(objects):raise ValueError(f"Unknown architecture view: {selected}")
    objects=selected
for name in objects:
    model=scene.objects[name];model.hide_render=False
    lo=Vector(tuple(min(c[i] for c in model.bound_box) for i in range(3)))
    hi=Vector(tuple(max(c[i] for c in model.bound_box) for i in range(3)))
    centre=(hi+lo)*.5;extent=hi-lo
    direction=Vector((-.72,1.22,.65) if name!="TerminalHall" else (-1.6,.52,.57)).normalized()
    cam.location=centre+direction*extent.length*2;cam.rotation_euler=(-direction).to_track_quat('-Z','Y').to_euler()
    quat=cam.rotation_euler.to_quaternion();right=quat@Vector((1,0,0));up=quat@Vector((0,1,0))
    bbox=[Vector(c) for c in model.bound_box]
    w=max(p.dot(right) for p in bbox)-min(p.dot(right) for p in bbox)
    h=max(p.dot(up) for p in bbox)-min(p.dot(up) for p in bbox)
    cam.data.ortho_scale=max(w,h*560/368)*1.085
    ground.scale=Vector((extent.length*7,extent.length*7,1));ground.location.z=lo.z-.002
    scene.render.filepath=str(out/(name+".png"));bpy.ops.render.render(write_still=True);model.hide_render=True
