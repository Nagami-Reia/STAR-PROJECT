"""Rework natural cooling joints from the surveyed mesh. Preserve sockets, core and saw geometry."""
from pathlib import Path
import json, math
import bpy, bmesh
from mathutils import Vector, noise
out=Path(__file__).resolve().parent
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version=0
bpy.ops.import_scene.fbx(filepath=str(out.parent/'GeologyForms/QuarryBasalt.fbx'),use_custom_normals=False)
scene=bpy.context.scene
rock=scene.objects['QuarryBasalt']
mesh=rock.data
assert mesh.uv_layers[1].name=='UVAtlas'
mat=[m.name for m in mesh.materials]
saw=mat.index('Basalt_Sawn')
talus=mat.index('Basalt_Talus')
cap=mat.index('Basalt_Cap')
bm=bmesh.new()
bm.from_mesh(mesh)
# A two-sided flap in the survey export collapses to one loose triangle in Blender.
# Remove only the zero-thickness flange, leaving the sawn edge and both shell faces intact.
flaps=[f for f in bm.faces if f.material_index!=saw and
       sorted(len(e.link_faces) for e in f.edges)==[1,1,3] and f.calc_area()<.00012]
if flaps:bmesh.ops.delete(bm,geom=flaps,context='FACES')
assert all(e.is_manifold for e in bm.edges)
def locked(v):
    x,y,z=v.co
    return z<.042 or math.hypot(x-.311887,y-.094274)<.299 or any(f.material_index==saw for f in v.link_faces)
def preserved():
    return {tuple(v.co) for v in bm.verts if locked(v)}
protected=preserved()
def refine(limit):
    edges=[e for e in bm.edges if e.calc_length()>limit and all(f.material_index!=saw for f in e.link_faces)
        and not all(locked(v) for v in e.verts)]
    bmesh.ops.subdivide_edges(bm,edges=edges,cuts=1,use_grid_fill=True)
    bmesh.ops.triangulate(bm,faces=[f for f in bm.faces if len(f.verts)>3])
    bm.normal_update()
def erode(strength,freq):
    delta=[]
    for v in bm.verts:
        if locked(v):continue
        p=v.co
        block=any(f.material_index==talus for f in v.link_faces)
        size=min((e.calc_length() for e in v.link_edges),default=0.)
        if size<.006: continue
        # Fine fractures die out as they cross intact columns.
        q=Vector((p.x*freq,p.y*freq,p.z*freq*1.35))
        broad=noise.noise(q,noise_basis='PERLIN_ORIGINAL')
        field=noise.noise(Vector((1.42*p.x,1.65*p.y,.91*p.z)),noise_basis='PERLIN_ORIGINAL')
        layer=p.z+.107*p.y-.054*p.x+.038*broad+.092*field
        lamina=max(0.,1.-abs((layer+.115)%.329-.1645)/.042)*max(0.,min(1.,.45+1.8*field))
        chisel=abs(noise.noise(q*2.4,noise_basis='VORONOI_F2F1'))
        upper=any(f.material_index==cap for f in v.link_faces)
        weight=min(strength,.22*size)
        damage=.92*lamina+.63*chisel-.34*broad+(.38 if upper else 0.)
        if block:damage=1.36*chisel-.44*broad
        delta.append((v,v.normal.copy()*(-weight*damage)))
    for v,d in delta:v.co+=d
    bm.normal_update()
    return len(delta)
refine(.129)
refine(.156)
moved=erode(.021,4.1)
assert moved>800 and protected.issubset(preserved())
assert all(len(f.verts)==3 for f in bm.faces)
assert all(e.is_manifold for e in bm.edges)
# Correct flattened and overstretched projections in physical metres.
# The independent bake atlas stays registered.
detail=bm.loops.layers.uv['UVDetail']
remapped=0
for f in bm.faces:
    a,b,c=[loop[detail].uv for loop in f.loops]
    area=abs((a.x-c.x)*(b.y-c.y)-(a.y-c.y)*(b.x-c.x))
    ratio=area/max(1.e-12,2.*f.calc_area())
    if area<1.e-11 or (f.material_index!=saw and not .49<ratio<1.63):
        remapped+=1
        axis=max(range(3),key=lambda k:abs(f.normal[k]))
        for loop in f.loops:
            x,y,z=loop.vert.co
            loop[detail].uv=((y,z),(x,z),(x,y))[axis]
bm.to_mesh(mesh)
mesh.update()
bpy.ops.object.select_all(action='DESELECT')
for obj in scene.objects: obj.select_set(True)
bpy.context.view_layer.objects.active=rock
bpy.ops.export_scene.fbx(filepath=str(out/'QuarryBasalt.fbx'),use_selection=True,object_types={'MESH','EMPTY'},
    axis_forward='-Y',axis_up='Z',apply_unit_scale=True,mesh_smooth_type='FACE',use_triangles=True,
    use_tspace=True,colors_type='SRGB',bake_anim=False,add_leaf_bones=False,path_mode='RELATIVE')

# Refine a separate copy for the source bake. Both meshes use the authored unique atlas.
count=len(mesh.polygons)
high=rock.copy()
high.data=mesh.copy()
high.name='Source - joint cleavages'
scene.collection.objects.link(high)
refine(.092)
erode(.0053,13.)
bm.to_mesh(high.data)
bm.free()
high.data.update()
bpy.ops.mesh.primitive_plane_add(size=22,location=(0,0,-.014))
floor=bpy.context.object
floor.name='Bake ground'
rock.hide_render=True
bpy.ops.object.select_all(action='DESELECT')
high.select_set(True)
bpy.context.view_layer.objects.active=high
scene.render.engine='CYCLES'
scene.render.threads_mode='FIXED'
scene.render.threads=8
scene.cycles.device='CPU'
scene.cycles.samples=16
scene.world=bpy.data.worlds.new('Outcrop')
scene.world.light_settings.distance=.56
image=bpy.data.images.new('Quarry_FissureAO',width=2048,height=2048,alpha=False)
image.colorspace_settings.name='Non-Color'
for m in high.data.materials:
    if not m.node_tree:m.use_nodes=True
    nt=m.node_tree
    node=nt.nodes.new('ShaderNodeTexImage')
    node.image=image
    nt.nodes.active=node
print('Atlas bake',count,len(high.data.polygons),len(protected),moved,flush=True)
bpy.ops.object.bake(type='AO',uv_layer='UVAtlas',margin=8,use_clear=True)
image.filepath_raw=str(out/'Quarry_FissureAO.png')
image.file_format='PNG'
image.save()
high.hide_render=True
high.hide_set(True)
floor.hide_render=True
floor.hide_set(True)
rock.hide_render=False
rock.select_set(True)
bpy.context.view_layer.objects.active=rock
for item in bpy.data.images:
    if item!=image and item.source=='FILE' and not item.has_data:item.filepath='//'+Path(item.filepath).name
bpy.ops.wm.save_as_mainfile(filepath=str(out/'QuarryBasalt.blend'),compress=True)
report=dict(protected_vertices=len(protected),sculpted_vertices=moved,reprojected=remapped,low=count,high=len(high.data.polygons),
            sockets={o.name:list(o.location) for o in scene.objects if o.type=='EMPTY'})
(out/'QuarryBasalt.json').write_text(json.dumps(report,indent=2)+'\n')
print(report)
