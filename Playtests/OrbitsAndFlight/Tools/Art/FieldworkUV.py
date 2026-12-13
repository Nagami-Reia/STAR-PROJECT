"""Checker preview plus area-weighted mesh registration measurements. Opens a Blender delivery read-only."""
import argparse
import csv
import json
import sys
from pathlib import Path
import bpy
import numpy as np
from mathutils import Vector

def measure(mesh, names, table):
    data=mesh.data
    data.calc_loop_triangles()
    top=data.uv_layers.active
    if not top:
        raise RuntimeError(mesh.name+' needs a UV map')
    pos=np.empty(len(data.vertices)*3,'f')
    indices=np.empty(len(data.loop_triangles)*3,'i')
    loop=np.empty_like(indices)
    mat=np.empty(len(indices)//3,'i')
    uv=np.empty(len(data.loops)*2,'f')
    data.vertices.foreach_get('co',pos)
    data.loop_triangles.foreach_get('vertices',indices)
    data.loop_triangles.foreach_get('loops',loop)
    data.loop_triangles.foreach_get('material_index',mat)
    top.uv.foreach_get('vector',uv)
    pt=pos.reshape(-1,3)[indices.reshape(-1,3)].astype('d')
    tx=uv.reshape(-1,2)[loop.reshape(-1,3)].astype('d')
    a,b=pt[:,1]-pt[:,0],pt[:,2]-pt[:,0]
    real_area=np.linalg.norm(np.cross(a,b),axis=1)*.5
    for slot,label in enumerate(names):
        width,height=resolution(label)
        use=(mat==slot)&(real_area>1e-9)
        if not use.any():
            continue
        surface=real_area[use]
        coords=tx[use]*[width,height]
        d,e=coords[:,1]-coords[:,0],coords[:,2]-coords[:,0]
        uv_area=(d[:,0]*e[:,1]-e[:,0]*d[:,1])*.5
        tex=np.sqrt(np.abs(uv_area)/surface)
        # The two singular values of the 3D triangle to pixel Jacobian reveal skew
        # that an area ratio alone cannot detect.
        edge0,edge1=a[use],b[use]
        length=np.linalg.norm(edge0,axis=1)
        du=d/length[:,None]
        perp=2.*surface/length
        dv=(e-du*(np.sum(edge0*edge1,axis=1)/length)[:,None])/perp[:,None]
        metrics=np.linalg.svd(np.stack((du,dv),axis=1),compute_uv=False)
        skew=metrics[:,0]/np.maximum(1e-7,metrics[:,1])
        def quant(v,q):
            order=np.argsort(v)
            integrated=np.cumsum(surface[order])
            return round(float(v[order[np.searchsorted(integrated,q*integrated[-1])]]),3)
        table.append([mesh.name,label,width,height,len(surface),round(float(sum(surface)),4),
                      *[quant(tex,q) for q in (.05,.5,.95)],quant(skew,.95),
                      round(float(surface[np.abs(uv_area)<1e-8].sum()/surface.sum()),6),
                      round(float(surface[uv_area<0].sum()/surface.sum()),5)])

def resolution(name):
    if 'LaunchWingSkin' in name:return 4096,1024
    if 'Registered_Survey_Skin' in name:return 4096,2048
    return 1024,1024

parser=argparse.ArgumentParser()
parser.add_argument('--out',type=Path,required=True)
parser.add_argument('--trim',type=Path)
args=parser.parse_args(sys.argv[sys.argv.index('--')+1:])
args.out.mkdir(parents=True,exist_ok=True)
manifest=json.loads(Path(bpy.data.filepath).with_name('Components.json').read_text())
scene=bpy.context.scene
for obj in list(scene.objects):
    obj.hide_render=True
parts=bpy.data.collections.new('Surface measurements')
scene.collection.children.link(parts)
table=[]
subjects=[]
for key in ('CrewFuselage','CrewHatch','CrewHandle','CrewInterior'):
    original=bpy.data.objects[key]
    obj=bpy.data.objects.new(key+'Survey',original.data)
    obj.location=manifest[key]['pivot_m']
    parts.objects.link(obj)
    subjects.append(obj)
if args.trim:
    with bpy.data.libraries.load(str(args.trim)) as (bl,loaded):
        loaded.objects=[k for k in bl.objects if not k.startswith('UCX_')]
    for obj in loaded.objects:
        if obj and obj.type=='MESH':
            parts.objects.link(obj)
            obj.hide_render=False
            subjects.append(obj)
grids={}
for obj in subjects:
    names=[k.name for k in obj.material_slots]
    measure(obj,names,table)
    for i,name in enumerate(names):
        dims=resolution(name)
        if dims not in grids:
            m=bpy.data.materials.new('Registration_'+str(dims[0])+'x'+str(dims[1]))
            m.use_nodes=True
            grid=bpy.data.images.new(name='Square tiles',width=dims[0],height=dims[1])
            grid.generated_type='UV_GRID'
            tex=m.node_tree.nodes.new('ShaderNodeTexImage')
            tex.image=grid
            m.node_tree.nodes.active=tex
            m.node_tree.links.new(tex.outputs[0],m.node_tree.nodes.get('Principled BSDF').inputs[0])
            grids[dims]=m
        obj.material_slots[i].link='OBJECT'
        obj.material_slots[i].material=grids[dims]
with (args.out/'registration.csv').open('w',newline='') as f:
    w=csv.writer(f)
    w.writerow(('mesh','slot','w','h','valid_triangles','area_m2','p05_px_m','p50_px_m','p95_px_m','skew_p95','collapsed_fraction','reversed_fraction'))
    w.writerows(table)
print('Registration',len(table))
camera=bpy.data.objects.new('Survey',bpy.data.cameras.new('Survey'))
parts.objects.link(camera)
scene.camera=camera
scene.render.engine='BLENDER_WORKBENCH'
scene.render.image_settings.file_format='JPEG'
scene.render.image_settings.quality=94
scene.render.resolution_percentage=100
scene.display.shading.light='STUDIO'
scene.display.shading.color_type='TEXTURE'
scene.display.shading.show_object_outline=False
scene.render.resolution_x=1280
scene.render.resolution_y=720
camera.data.angle=.977
for key,eye,aim in (('saddle',(-4.1,-6.8,5.84),(-1.6,-2.6,1.52)),('screen',(8.74,-4.2,3.95),(4.7,-.4,1.2)),('door',(1.71,-5.,1.24),(.86,-1.15,.67))):
    camera.location=eye
    camera.rotation_euler=(Vector(aim)-Vector(eye)).to_track_quat('-Z','Y').to_euler()
    scene.render.filepath=str(args.out/('Checker-'+key+'.jpg'))
    bpy.ops.render.render(write_still=True)
