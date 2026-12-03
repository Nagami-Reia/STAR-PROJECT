"""Measure the exported FBX meshes independently and render inspection cameras in Blender."""
from pathlib import Path
import sys,json,math
import bpy,numpy as np
from mathutils import Vector,Matrix
ROOT=Path(__file__).resolve().parents[2]
ART=ROOT/"ArtSource"/"Fleet"; OUT=ROOT/"Build"/"Evidence"/"OvernightFleet"
CAL=json.loads((ART/"calibration.json").read_text())
OUT.mkdir(exist_ok=True,parents=True)

def measure(name):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    folder=ART/name
    manifest=json.loads((folder/(name+"_Parts.json")).read_text())
    positions=[];triangles=[];part_ids=[];part_names=list(manifest);offset=0
    for part_index,item in enumerate(manifest.values()):
        before=set(bpy.data.objects)
        bpy.ops.import_scene.fbx(filepath=str(folder/(item["mesh"]+".fbx")),use_custom_normals=True)
        for obj in set(bpy.data.objects)-before:
            if obj.type!="MESH":continue
            mesh=obj.data;v=np.empty(len(mesh.vertices)*3,dtype=np.float32);mesh.vertices.foreach_get("co",v)
            m=np.array(obj.matrix_world)
            v=v.reshape(-1,3)@m[:3,:3].T+m[:3,3]+np.array(item["pivot_m"])
            mesh.calc_loop_triangles()
            f=np.empty(len(mesh.loop_triangles)*3,np.int32);mesh.loop_triangles.foreach_get("vertices",f)
            positions.append(v.astype(np.float32));triangles.append(f.reshape(-1,3)+offset);part_ids.append(np.full(len(f)//3,part_index,np.uint8));offset+=len(v)
    np.savez_compressed(OUT/(name+"_export.npz"),vertices=np.vstack(positions),faces=np.vstack(triangles),part=np.concatenate(part_ids),names=part_names)

def render(name):
    bpy.ops.wm.open_mainfile(filepath=str(ART/name/(name+".blend")))
    scene=bpy.context.scene;d=CAL[name]["dimensions_m"]
    scene.render.engine="CYCLES";scene.cycles.samples=9;scene.cycles.use_denoising=True
    scene.render.resolution_x=760;scene.render.resolution_y=486;scene.render.resolution_percentage=100
    scene.world=bpy.data.worlds.new("Studio")
    scene.world.color=(.39,.39,.39)
    scene.view_settings.view_transform="AgX";scene.view_settings.look="AgX - Medium High Contrast"
    def light(label,pos,power,size):
        dat=bpy.data.lights.new(label,"AREA");dat.energy=power;dat.shape="DISK";dat.size=size
        o=bpy.data.objects.new(label,dat);scene.collection.objects.link(o);o.location=pos
        o.rotation_euler=(-Vector(pos)).to_track_quat("-Z","Y").to_euler()
    light("North softbox",(d[0]*.52,-d[0]*.66,d[0]*1.04),d[0]**2*76.,d[0]*.85)
    light("Rim",(-d[0]*.75,d[0]*.48,d[0]*.55),d[0]**2*48.,d[0]*.67)
    light("Fill",(d[0]*.3,d[0]*.93,d[0]*.12),d[0]**2*20.,d[0]*.61)
    camdat=bpy.data.cameras.new("Inspector");cam=bpy.data.objects.new("Inspector",camdat);scene.collection.objects.link(cam);scene.camera=cam
    def shot(label,position,target,scale,ortho=True):
        cam.location=Vector(position);cam.rotation_euler=(Vector(target)-cam.location).to_track_quat("-Z","Y").to_euler()
        camdat.type="ORTHO" if ortho else "PERSP";camdat.ortho_scale=scale;camdat.lens=22 if not ortho else 46;camdat.clip_start=.02
        scene.render.filepath=str(OUT/(name+"_"+label+".jpg"));scene.render.image_settings.file_format="JPEG";scene.render.image_settings.quality=92
        bpy.ops.render.render(write_still=True)
    shot("hero",(d[0]*.82,-d[0]*.91,d[0]*.51),(0,0,0),d[0]*1.16)
    shot("underside",(-d[0]*.76,-d[0]*.72,-d[0]*.41),(0,0,-.15),d[0]*1.16)
    if name=="Tern":shot("cockpit",(1.44,0,.96),(3.7,0,.64),1.0,False)
args=sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else list(CAL)
for craft in (name for name in args if name in CAL):
    measure(craft)
    if "--measure" not in args:render(craft)
