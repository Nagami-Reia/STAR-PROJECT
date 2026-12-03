"""Fit the shoulder yoke and brows to the final posed FBX in metres."""
import math
from pathlib import Path

import bpy
import bmesh
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

ROOT=Path(__file__).resolve().parent

def fit(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(path),use_custom_props=True)
    obj=next(o for o in bpy.context.scene.objects if o.type=='MESH')
    if obj.get('fitted_workwear')==3:return
    mesh=obj.data
    if obj.get('fitted_workwear')==2:
        bm=bmesh.new();bm.from_mesh(mesh)
        remaining=set(bm.faces);removed=[]
        while remaining:
            group=[remaining.pop()]
            for fc in group:
                for edge in fc.edges:
                    for other in edge.link_faces:
                        if other in remaining:remaining.remove(other);group.append(other)
            tags={mesh.materials[g.material_index].name for g in group}
            if (len(group),sorted(tags)) in ((864,['Staff_Twill']),(96,['Staff_Rubber']),(70,['Staff_Hair'])):
                removed.extend(group)
        assert len(removed)==1100
        bmesh.ops.delete(bm,geom=removed,context='FACES')
        bm.to_mesh(mesh);bm.free();mesh.update()
    xyz=np.asarray([obj.matrix_world@v.co for v in mesh.vertices],dtype=float)
    slots=[m.name for m in mesh.materials]
    def surface(*names):
        polygons=[list(p.vertices) for p in mesh.polygons if slots[p.material_index] in names]
        return BVHTree.FromPolygons(xyz,polygons),xyz[np.unique([v for p in polygons for v in p])]
    coat,_=surface('Staff_Twill','Staff_Rubber')
    face,skin=surface('Staff_Skin')
    _,eyes=surface('Staff_Eye')
    cy=(eyes[:,1].min()+eyes[:,1].max())/2
    top=xyz[:,2].max()
    neck=skin[(abs(skin[:,2]-(top-.232))<.009)&(abs(skin[:,1]-cy)<.068)]
    cx=float(np.percentile(neck[:,0],99.5)-.076)
    verts=[];faces=[];mats=[];uvs=[]
    def add_surface(rows,material,repeat=1.,reverse=False,closed=False):
        offset=len(verts)
        count=len(rows[0])
        for row in rows:verts.extend(row)
        for j in range(len(rows)-1):
            for i in range(count if closed else count-1):
                nxt=(i+1)%count
                quad=[offset+j*count+i,offset+j*count+nxt,offset+(j+1)*count+nxt,offset+(j+1)*count+i]
                coords=[(i/count*repeat,j/(len(rows)-1)),((i+1)/count*repeat,j/(len(rows)-1)),((i+1)/count*repeat,(j+1)/(len(rows)-1)),(i/count*repeat,(j+1)/(len(rows)-1))]
                if reverse:quad.reverse();coords.reverse()
                faces.append(quad);mats.append(material);uvs.extend(coords)
    shell=[];liner=[]
    for t in [0.,.023,.07,.28,.54,.77,.90,.94,.985,1.]:
        ring=[]
        for k in range(96):
            a=k*math.tau/96;nx,ny=math.cos(a),math.sin(a)
            bottom=top-.357+.036*ny*ny+.011*nx
            front=max(0.,-nx)
            apex=top-.261+.019*nx-.009*front**6
            start=Vector((cx+.6*nx,cy+.6*ny,bottom))
            p,*_=coat.ray_cast(start,Vector((-nx,-ny,0)),.61)
            if p is None:p=Vector((cx+.14*nx,cy+.211*ny,bottom))
            max_rad=1./math.sqrt((nx/.153)**2+(ny/.245)**2)
            radius=min(max_rad,math.hypot(p.x-cx,p.y-cy))
            top_rad=1./math.sqrt((nx/.078)**2+(ny/.078)**2)
            bulge=.006*math.sin(math.pi*t)+(.0018 if t in (.023,.94) else 0.)
            fitted=(1-t)*radius+t*top_rad+bulge
            ring.append((cx+nx*fitted,cy+ny*fitted,bottom+(apex-bottom)*t**.80))
        shell.append(ring)
    add_surface(shell,'Staff_Twill',.40,closed=True)
    inner=[(x+(cx-x)*.045,y+(cy-y)*.045,z-.004) for x,y,z in shell[-1]]
    add_surface([shell[-1],inner],'Staff_Twill',.45,closed=True)
    for t in (0.,.15,.60,.88,.96,1.):
        ring=[]
        for k,p in enumerate(inner):
            nx,ny=math.cos(k*math.tau/96),math.sin(k*math.tau/96)
            rad=.067+.002*math.sin(k*math.tau/24)
            upper=top-.231+.006*nx
            ring.append(((1-t)*p[0]+t*(cx+nx*rad),(1-t)*p[1]+t*(cy+ny*rad),(1-t)*(p[2]-.006)+t*upper))
        liner.append(ring)
    add_surface(liner,'Staff_Liner',.28,closed=True)
    # Follow both supraorbital ridges with a tapered band at the skin surface.
    for sign in (-1,1):
        e=eyes[(eyes[:,1]-cy)*sign>0]
        lo,hi=np.percentile(abs(e[:,1]-cy),[4,96])
        roots=[]
        for edge in (-1.,0.,1.):
            row=[]
            for i in range(36):
                t=i/35
                lateral=lo-.004+(hi-lo+.013)*t
                arch=.0056*math.sin(math.pi*t)-.003*t
                z=float(np.percentile(e[:,2],92))+.011+arch+edge*.0027*math.sin(math.pi*t)**.55*(1.2-.55*t)
                start=Vector((cx-.45,cy+sign*lateral,z))
                p,normal,_,_=face.ray_cast(start,Vector((1.,0.,0.)),.54)
                if p is None:raise RuntimeError((path.name,'supraorbital fit',i))
                row.append(tuple(p+normal*(.0013+(.0007 if edge==0 else 0.))))
            roots.append(row)
        add_surface(roots,'Staff_Hair',.12,reverse=(sign==1))
    patch=bpy.data.meshes.new('TailoredYoke')
    patch.from_pydata(verts,[],faces);patch.update()
    for n in sorted(set(mats)):patch.materials.append(bpy.data.materials.get(n) or bpy.data.materials.new(n))
    mi={m.name:i for i,m in enumerate(patch.materials)}
    layer=patch.uv_layers.new(name=mesh.uv_layers.active.name)
    colour=patch.color_attributes.new(name=mesh.color_attributes.active_color.name if mesh.color_attributes.active_color else 'Color',type='BYTE_COLOR',domain='CORNER')
    for i,p in enumerate(patch.polygons):
        p.use_smooth=True;p.material_index=mi[mats[i]]
        for li in p.loop_indices:layer.data[li].uv=uvs[li];colour.data[li].color=(.89,.025,.05,1.)
    part=bpy.data.objects.new('FieldYoke',patch)
    bpy.context.collection.objects.link(part)
    bpy.ops.object.select_all(action='DESELECT');part.select_set(True);obj.select_set(True)
    bpy.context.view_layer.objects.active=obj;bpy.ops.object.join()
    obj['fitted_workwear']=3
    output=path.with_name(path.stem+'.fitted.fbx')
    bpy.ops.export_scene.fbx(filepath=str(output),use_selection=True,object_types={'MESH'},apply_unit_scale=True,apply_scale_options='FBX_SCALE_NONE',axis_forward='-Z',axis_up='Y',mesh_smooth_type='FACE',use_custom_props=True,add_leaf_bones=False,bake_anim=False,path_mode='STRIP')
    output.replace(path)
    print('FITTED',path.stem,len(verts),len(faces),cx,cy,top)

for model in ('SurveyDeskClerk','OrbitalArchivist'):fit(ROOT/model/(model+'.fbx'))
