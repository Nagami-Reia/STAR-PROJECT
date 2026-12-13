"""Measure the actual source in metres and render orthographic design checks in Blender.

Run from CrewCabin.blend using --python-exit-code 2 -P Tools/Art/SurveyLaunchSections.py
-- --out <directory> [--trim <blend>]. Never writes to the source file.
"""
import argparse
import csv
import json
import sys
from pathlib import Path
import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree

parser = argparse.ArgumentParser()
parser.add_argument('--out', type=Path, required=True)
parser.add_argument('--trim', type=Path)
args = parser.parse_args(sys.argv[sys.argv.index('--')+1:])
args.out.mkdir(parents=True, exist_ok=True)
manifest = json.loads(Path(bpy.data.filepath).with_name('Components.json').read_text())
scene = bpy.context.scene
for obj in list(scene.objects):
    obj.hide_render = True
parts = bpy.data.collections.new('Measured assembly')
scene.collection.children.link(parts)
for key in ('CrewFuselage', 'CrewHatch', 'CrewHandle'):
    obj = bpy.data.objects.new(key + 'Survey', bpy.data.objects[key].data)
    obj.location = manifest[key]['pivot_m']
    parts.objects.link(obj)
if args.trim:
    with bpy.data.libraries.load(str(args.trim)) as (library, imported):
        imported.objects = [k for k in library.objects if not k.startswith('UCX_')]
    for obj in imported.objects:
        if obj and obj.type == 'MESH':
            parts.objects.link(obj)
            obj.hide_render = False
bpy.context.view_layer.update()
hull = bpy.data.objects['CrewFuselageSurvey']
tree = BVHTree.FromObject(hull, bpy.context.evaluated_depsgraph_get())
with (args.out / 'Surface.csv').open('w', newline='') as f:
    w = csv.writer(f)
    w.writerow(('x_m','y_m','height_m','nx','ny','nz','slot'))
    for i in range(-74,83):
        for j in range(0,120):
            p,n,index,d = tree.ray_cast((i*.1,j*.1,7.),(0.,0.,-1.))
            if p is None:
                continue
            slot = hull.data.polygons[index].material_index
            w.writerow([round(v,5) for v in (*p,*n)]+[hull.material_slots[slot].name])
camera = bpy.data.objects.new('Parallel', bpy.data.cameras.new('Parallel'))
parts.objects.link(camera)
camera.data.type = 'ORTHO'
camera.data.clip_end = 100.
scene.camera = camera
scene.render.engine = 'BLENDER_WORKBENCH'
scene.render.image_settings.file_format = 'JPEG'
scene.render.image_settings.quality = 96
scene.render.resolution_percentage=100
scene.render.use_compositing=False
scene.render.use_sequencer=False
scene.display.shading.light='STUDIO'
scene.display.shading.color_type='MATERIAL'
scene.display.shading.show_cavity=True
scene.display.shading.cavity_type='WORLD'
scene.display.shading.show_shadows=True
scene.display.shading.show_object_outline=False
scene.view_settings.view_transform='Standard'
scene.view_settings.look='None'
for key, eye, up, width, height, span in (
    ('Plan', (.25,0.,32.), 'Y', 1600, 1080, 25.5),
    ('Tail', (-30.,0.,.7), 'Y', 1600, 416, 25.5),
    ('Side', (0.,-30.,.7), 'Y', 1440, 492, 17.4)):
    camera.location=eye
    direction=Vector((0.,0.,-1.)) if key=='Plan' else Vector((0.,0.,.7))-camera.location
    camera.rotation_euler=direction.to_track_quat('-Z',up).to_euler()
    if key=='Plan':
        camera.rotation_euler.z=-1.57079632679
    camera.data.ortho_scale=span
    scene.render.resolution_x=width
    scene.render.resolution_y=height
    scene.render.filepath=str(args.out/(key+'.jpg'))
    bpy.ops.render.render(write_still=True)
