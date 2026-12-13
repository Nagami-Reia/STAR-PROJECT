"""Fit seams and rolled cuffs on the posed technicians. Preserve the head atlas and body pivot."""
from pathlib import Path
import math,json,bpy,bmesh
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

root=Path(__file__).resolve().parent
dest=root/'Duty'
dest.mkdir(exist_ok=True)
report={}
def fit(name):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.import_scene.fbx(filepath=str(root/name/(name+'.fbx')),use_custom_props=True)
    actor=next(o for o in bpy.context.scene.objects if o.type=='MESH')
    assert actor.get('fitted_workwear')==3
    data=actor.data
    clerk=name=='SurveyDeskClerk'
    slots=[s.name for s in data.materials]
    space=actor.matrix_world.copy()
    inv=space.inverted()
    # Fit the loose yoke back to the torso below the clavicles. Keep its neck edge
    # coincident with the original liner and run the lower hem into the coverall.
    bm=bmesh.new();bm.from_mesh(data)
    remaining=set(bm.faces)
    yoke=[]; panels=[]
    while remaining:
        group=[remaining.pop()]
        for face in group:
            for edge in face.edges:
                for other in edge.link_faces:
                    if other in remaining:
                        remaining.remove(other);group.append(other)
        if len(group)==864 and all(slots[f.material_index]=='Staff_Twill' for f in group):yoke=group
        # The front and back panels are separate shells in the posed source.
        # Exclude arms and pockets from the fitting surface.
        if 6000<=len(group)<7100 and any(slots[f.material_index]=='Staff_Twill' for f in group):
            panels.extend(group)
    assert yoke,name
    vertices={v for f in yoke for v in f.verts}
    positions={v:space@v.co for v in vertices}
    c=Vector((-.120,.532,1.636) if clerk else (-.004,.010,1.733))
    assert panels
    support=BVHTree.FromPolygons([space@v.co for v in data.vertices],[[v.index for v in f.verts] for f in panels])
    for f in bm.faces:
        slot=slots[f.material_index]
        if slot not in ('Staff_Skin','Staff_Web'):continue
        x,y,z=space@f.calc_center_median()-c
        if slot=='Staff_Skin' and -.403<z<-.227 and abs(x)<.18:
            # Finish the scan's shoulder skirt as the undershirt, continuous
            # with the turned lining and below the jaw.
            f.material_index=slots.index('Staff_Liner')
        if slot=='Staff_Web' and x<.04 and -.56<z<-.29 and abs(y)<.18:
            f.material_index=slots.index('Staff_Twill')
    # Seat the entire hem inside the torso. Relax adjacent samples in the
    # circumferential direction to avoid catching individual stitches.
    hem=[]
    for j in range(96):
        a=math.tau*j/96
        d=Vector((math.cos(a),math.sin(a),0.))
        h=c.z-.383+.020*d.y**2+.009*d.x
        o=Vector((c.x,c.y,h))
        hit,*_=support.ray_cast(o+.26*d,-d,.253)
        hem.append((hit-o).length if hit is not None else 1./math.hypot(d.x/.112,d.y/.152))
    for _ in range(3):
        hem=[.25*(hem[i-1]+2.*v+hem[(i+1)%96]) for i,v in enumerate(hem)]
    for v,p in positions.items():
        x,y,_=p-c
        a=math.atan2(y,x);nx,ny=math.cos(a),math.sin(a)
        low=c.z-.357+.036*ny*ny+.011*nx
        high=c.z-.261+.019*nx-.009*max(0.,-nx)**6
        t=min(1.,max(0.,(p.z-low)/(high-low)))
        if t>.977:continue  # shared lip of the liner
        outward=Vector((nx,ny,0.))
        height=p.z-(.026+.016*ny*ny+.002*nx)*(1.-t)
        origin=Vector((c.x,c.y,height))
        base=hem[round(96*a/math.tau)%96]
        u=t*t*(2.-t)
        r=(base-.003)*(1.-u)+.078*u
        r+=(.005+.006*ny*ny+.0017*math.sin(a*8.+t*2.))*math.sin(math.pi*t)
        v.co=inv@(origin+outward*r)
    bm.normal_update();bm.to_mesh(data);bm.free();data.update()
    xyz=np.array([space@v.co for v in data.vertices])
    def surface(*labels):
        polys=[list(p.vertices) for p in data.polygons if slots[p.material_index] in labels]
        ids=np.unique([i for p in polys for i in p])
        return BVHTree.FromPolygons(xyz,polys),xyz[ids]
    cloth,uniform=surface('Staff_Twill','Staff_Web','Staff_Rubber')
    skin,bare=surface('Staff_Skin')
    _,eyes=surface('Staff_Eye')
    body_y=.550 if clerk else 0.
    eye_y=np.mean([eyes[:,1].min(),eyes[:,1].max()])
    # The clerk leans over the handoff tray. Bring both wrists down to its rim,
    # blending at the forearm rather than translating individual fingers.
    moved=0
    for v,(x,y,z) in zip(data.vertices,xyz):
        if not .81<z<1.275:continue
        a=min(1.,max(0.,(-x-(.266 if clerk else .171))/(.217 if clerk else .113)))
        a=a*a*(3.-2.*a)
        if a<.001:continue
        dy=y-body_y
        if clerk:
            delta=Vector((-.008*a,-.049*dy*a,-.066*a))
        else:
            delta=Vector((.006*a,-.035*dy*a,.012*a))
        v.co=inv@(Vector((x,y,z))+delta)
        moved+=1
    xyz=np.array([space@v.co for v in data.vertices])
    cloth,uniform=surface('Staff_Twill','Staff_Web','Staff_Rubber')
    verts=[];faces=[];mats=[];uv=[]
    def strip(rows,slot,reverse=False):
        start=len(verts)
        n=len(rows[0])
        for row in rows:verts.extend(row)
        for i in range(len(rows)-1):
            for j in range(n-1):
                a=start+i*n+j
                f=(a,a+1,a+1+n,a+n)
                faces.append(f[::-1] if reverse else f)
                coords=[(j/(n-1),i*.057),((j+1)/(n-1),i*.057),((j+1)/(n-1),(i+1)*.057),(j/(n-1),(i+1)*.057)]
                uv.extend(coords[::-1] if reverse else coords)
                mats.append(slot)
    def stitch(y0,z0,y1,z1,half,slot,steps=16,rise=.002):
        rows=[]
        for i in range(steps+1):
            f=i/steps
            row=[]
            for v in (-1,0,1):
                y=y0+(y1-y0)*f + v*half
                z=z0+(z1-z0)*f
                p,n,*_=cloth.ray_cast(Vector((-.8,y,z)),Vector((1.,0.,0.)),1.)
                if p is None or p.x<-.36 or abs(n.x)<.13:return
                row.append(tuple(p+Vector((-rise*(1.28-.45*abs(v)),0.,0.))))
            if rows and abs(rows[-1][1][0]-row[1][0])>.032:return
            rows.append(row)
        strip(rows,slot,z1>z0)
    z0=1.084 if clerk else 1.185
    for side in (-1.,1.):
        # Two rows of bound edging, with a narrow folded return along the rear seam.
        stitch(body_y+side*.071,z0+.134,body_y+side*.123,z0+.21,.0033,'Staff_Web',12)
        for k in (0.,.009):
            stitch(body_y+side*(.062+k),z0+.037,body_y+side*(.138+k),z0+.228,.0021,'Staff_Web',28)
        for i in range(6):
            stitch(body_y+side*.032,z0+i*.019,body_y+side*.032,z0+.008+i*.019,.0017,'Staff_Metal',3,.0028)
        # Fit the wrist binding from a cross-section of the actual sleeve.
        section=-.433 if clerk else -.23
        subset=uniform[(abs(uniform[:,0]-section)<.015)&(uniform[:,2]>.92)&(uniform[:,2]<1.23)&((uniform[:,1]-body_y)*side>.047)]
        if len(subset)>=10:
            cy,cz=np.median(subset[:,1:3],axis=0)
            rings=[]
            for dx in (-.015,-.011,.012,.016):
                row=[]
                for j in range(33):
                    d=Vector((0.,math.cos(math.tau*j/32),math.sin(math.tau*j/32)))
                    centre=Vector((section+dx,cy,cz))
                    p,*_=cloth.ray_cast(centre+d*.084,-d,.096)
                    if p is None:break
                    row.append(tuple(p+d*(.0037 if abs(dx)<.013 else .0016)))
                if len(row)==33:rings.append(row)
            if len(rings)==4:strip(rings,'Staff_Web')
        # Tapered lash line fitted to the live scan, anchored in the upper eyelid.
        e=eyes[(eyes[:,1]-eye_y)*side>0]
        mid=e.mean(0)
        brow=[]
        for i in range(25):
            f=i/24
            row=[]
            for q in (-1.,0.,1.):
                zz=mid[2]+.0024+.0044*math.sin(math.pi*f)+.00052*q*math.sin(math.pi*f)**.45
                p,n,*_=skin.ray_cast(Vector((-.61,mid[1]+(.025*f-.0125)*side,zz)),Vector((1.,0.,0.)),.72)
                if p is None or abs(p.x-mid[0])>.028:break
                row.append(tuple(p+n*.00055))
            if len(row)==3:brow.append(row)
            else:break
        if len(brow)==25:strip(brow,'Staff_Hair',side<0)
    stitch(body_y,z0-.085,body_y,z0+.119,.006,'Staff_Web',28)
    if not faces:raise RuntimeError('Missing fitted panels')
    patch=bpy.data.meshes.new('Duty stitching')
    patch.from_pydata(verts,[],faces)
    patch.update()
    table=sorted(set(mats))
    for m in table:patch.materials.append(bpy.data.materials[m])
    layer=patch.uv_layers.new(name=data.uv_layers.active.name)
    vc=data.color_attributes.active_color
    colours=patch.color_attributes.new(name=vc.name,type=vc.data_type,domain='CORNER')
    for i,poly in enumerate(patch.polygons):
        poly.material_index=table.index(mats[i]);poly.use_smooth=True
        for j in poly.loop_indices:
            layer.data[j].uv=uv[j]
            colours.data[j].color=(.875,.03,.04,1.)
    trim=bpy.data.objects.new('Duty trim',patch)
    bpy.context.collection.objects.link(trim)
    bpy.ops.object.select_all(action='DESELECT')
    actor.select_set(True);trim.select_set(True)
    bpy.context.view_layer.objects.active=actor
    bpy.ops.object.join()
    assert [s.name for s in actor.data.materials]==slots
    actor['fitted_workwear']=4
    bpy.ops.wm.save_as_mainfile(filepath=str(dest/(name+'.blend')),compress=True)
    bpy.ops.export_scene.fbx(filepath=str(dest/(name+'.fbx')),use_selection=True,object_types={'MESH'},apply_unit_scale=True,
        apply_scale_options='FBX_SCALE_NONE',axis_forward='-Z',axis_up='Y',mesh_smooth_type='FACE',
        use_custom_props=True,add_leaf_bones=False,bake_anim=False,path_mode='STRIP')
    report[name]={'wrist_blend':moved,'trim_faces':len(faces),'slots':slots,'height':float(np.ptp(xyz[:,2]))}
for name in ('SurveyDeskClerk','OrbitalArchivist'):fit(name)
(dest/'Tailoring.json').write_text(json.dumps(report,indent=2)+'\n')
print('DUTY',report)
