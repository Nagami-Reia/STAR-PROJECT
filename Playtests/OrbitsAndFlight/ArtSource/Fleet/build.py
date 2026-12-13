"""Build the editable fleet, its cockpit and moving fittings from the calibrated studio sheets.
Run with Blender in background after prepare.py and instruments.py.
"""
import json,math,sys
from collections import defaultdict
from pathlib import Path
import bpy
import numpy as np
from mathutils import Matrix,Vector

ROOT=Path(__file__).resolve().parents[2]
SOURCE=ROOT/"ArtSource"/"Fleet"
WORK=ROOT/"Build"/"OvernightWork"/"Fleet"
CALS=json.loads((SOURCE/"calibration.json").read_text())
GROUPS=defaultdict(list)
PIVOTS={}
MATERIALS={}
NAME=""
OUT=None
def mat(name,colour,metal=0.,rough=.48,alpha=1.):
    m=bpy.data.materials.new(name)
    m.diffuse_color=(*colour,alpha);m.use_nodes=True
    p=m.node_tree.nodes.get("Principled BSDF")
    p.inputs["Base Color"].default_value=(*colour,1.)
    p.inputs["Metallic"].default_value=metal;p.inputs["Roughness"].default_value=rough
    p.inputs["Alpha"].default_value=alpha
    if alpha<1:
        p.inputs["Transmission Weight"].default_value=.12
        m.surface_render_method="DITHERED"
    MATERIALS[name]=m
    return m

def image_material(label,diffuse,finish=None,normal=None):
    m=mat(label,(.55,.52,.48),.25)
    nt=m.node_tree;p=nt.nodes.get("Principled BSDF")
    def texture(file,usage,x,y):
        n=nt.nodes.new("ShaderNodeTexImage");n.image=bpy.data.images.load(str(OUT/file),check_existing=True)
        n.image.colorspace_settings.name=usage;n.location=(x,y);n.extension="EXTEND"
        return n
    colour=texture(diffuse,"sRGB",-650,250)
    nt.links.new(colour.outputs["Color"],p.inputs["Base Color"])
    if finish:
        orm=texture(finish,"Non-Color",-900,0);split=nt.nodes.new("ShaderNodeSeparateColor");split.location=(-600,-10)
        nt.links.new(orm.outputs["Color"],split.inputs["Color"])
        nt.links.new(split.outputs["Green"],p.inputs["Roughness"]);nt.links.new(split.outputs["Blue"],p.inputs["Metallic"])
    if normal:
        norm=texture(normal,"Non-Color",-900,-300);conv=nt.nodes.new("ShaderNodeNormalMap");conv.location=(-550,-250)
        conv.inputs["Strength"].default_value=.5
        nt.links.new(norm.outputs["Color"],conv.inputs["Color"]);nt.links.new(conv.outputs["Normal"],p.inputs["Normal"])
    return m

def register(obj,label,group,finish):
    obj.name=label
    if finish: obj.data.materials.append(MATERIALS[finish])
    GROUPS[group].append(obj)
    return obj

def mesh(label,verts,faces,finish,group="Hull"):
    data=bpy.data.meshes.new(label);data.from_pydata(verts,[],faces);data.update()
    obj=bpy.data.objects.new(label,data);bpy.context.collection.objects.link(obj)
    return register(obj,label,group,finish)

def bevel(obj,size=.018,segments=2):
    mod=obj.modifiers.new("Radiused edges","BEVEL");mod.width=size;mod.segments=segments
    mod.affect="EDGES"
    return obj

def box(label,where,size,finish,group="Hull",fillet=.016,rot=None):
    bpy.ops.mesh.primitive_cube_add(size=1,location=where)
    o=bpy.context.object
    o.data.transform(Matrix.Diagonal(Vector((*size,1.))))
    if rot:o.rotation_euler=rot
    register(o,label,group,finish)
    if fillet:bevel(o,min(fillet,min(size)*.3))
    return o

def cylinder(label,a,b,r,finish,group="Hull",vertices=16,r2=None):
    a,b=Vector(a),Vector(b);d=b-a
    bpy.ops.mesh.primitive_cone_add(vertices=vertices,radius1=r,radius2=r if r2 is None else r2,depth=d.length,location=(a+b)*.5)
    obj=bpy.context.object;obj.rotation_euler=d.to_track_quat("Z","Y").to_euler()
    for poly in obj.data.polygons:poly.use_smooth=len(poly.vertices)==4
    return register(obj,label,group,finish)

def torus(label,centre,normal,major,minor,finish,group="Hull"):
    bpy.ops.mesh.primitive_torus_add(major_segments=32,minor_segments=10,location=centre,major_radius=major,minor_radius=minor)
    obj=bpy.context.object;obj.rotation_euler=Vector(normal).to_track_quat("Z","Y").to_euler()
    for p in obj.data.polygons:p.use_smooth=True
    return register(obj,label,group,finish)

def beam(label,a,b,width,depth,finish,group="Hull"):
    a,b=Vector(a),Vector(b);d=b-a
    obj=box(label,(a+b)*.5,(width,depth,d.length),finish,group,fillet=.012)
    obj.rotation_euler=d.to_track_quat("Z","Y").to_euler()
    return obj

def sheet(label,points,finish,group="Hull",uv=None):
    obj=mesh(label,points,[tuple(range(len(points)))],finish,group)
    if uv:
        layer=obj.data.uv_layers.new(name="Panel")
        for i,loop in enumerate(obj.data.loops):layer.data[i].uv=uv[loop.vertex_index]
    return obj

def mapped_hull(group="Hull",piece="Hull"):
    src=np.load(WORK/(NAME+"_"+piece+".npz"))
    vertices=src["vertices"].copy()
    if NAME=="Tern" and piece=="Hull":
        outer=vertices[:,1]<-3.6
        vertices[outer,1]-=.157*np.clip((-vertices[outer,1]-3.6)/.93,0.,1.)
    o=mesh(NAME+" "+piece,vertices.tolist(),src["faces"].tolist(),NAME+"Paint",group)
    data=o.data;dims=CALS[NAME]["dimensions_m"];l,w,h=dims
    layer=data.uv_layers.new(name="Registered paint")
    atlas=CALS[NAME]["atlas"]
    data.materials.append(MATERIALS["Belly"])
    for face in data.polygons:
        n=face.normal
        # Registration is fixed to actual metre coordinates before decimation.
        view="top" if abs(n.z)*1.12>=max(abs(n.x)*.8,abs(n.y)) else ("front" if n.x>.75 and abs(n.x)>abs(n.y)*1.18 else "side")
        if NAME=="Tern" and .18<.5-face.center.x/l<.53 and abs(face.center.y)>.60 and face.center.z>.25: view="top"
        if piece.startswith("Strut"): view="front" if abs(n.x)>abs(n.y) else "side"
        belly=piece=="Hull" and n.z<-.50 and face.center.z<-.22*h
        if belly:face.material_index=1
        t=atlas[view]
        for li in face.loop_indices:
            x,y,z=data.vertices[data.loops[li].vertex_index].co
            u=.5-x/l if view!="front" else CALS[NAME]["front_centre"]+y/w
            v=.5+y/w if view=="top" else .5-z/h
            layer.data[li].uv=((t[0]+(t[2]-t[0])*min(1.,max(0.,u)))/2048.,1.-(t[1]+(t[3]-t[1])*min(1.,max(0.,v)))/2048.)
        face.use_smooth=True
    # Relax voxel stair steps before reducing the skin. Do not shrink the
    # aperture or fittings. The atlas coordinates remain attached to the vertices.
    soft=o.modifiers.new("Fair the skin","SMOOTH")
    soft.factor=.36;soft.iterations=3 if piece=="Hull" else 1
    mod=o.modifiers.new("Production skin topology","DECIMATE");mod.ratio=.53
    return o

def service_panels(hull):
    # Cast onto the evaluated enamel surface so neither edge of a trim strip floats.
    bpy.context.view_layer.update()
    shell=hull.evaluated_get(bpy.context.evaluated_depsgraph_get())
    def line(a,b,finish,width,n):
        prev=None
        for i in range(n+1):
            x,y=Vector(a).lerp(Vector(b),i/n)
            hit,p,normal,_=shell.ray_cast((x,y,6.),(0.,0.,-1.))
            if not hit or abs(normal.z)<.25:
                prev=None
                continue
            q=Vector((p.x,p.y,p.z+.003))
            if prev is not None and abs(prev.z-q.z)<.16:
                beam("Flush service trim",prev,q,width,min(.037,width*.54),finish)
            prev=q
    for s in (-1.,1.):
        if NAME=="Tern":
            line((-.98,s*1.62),(-2.05,s*3.63),"Boot",.052,14)
            line((-.88,s*1.65),(-1.94,s*3.62),"Amber",.106,14)
            line((-.03,s*.77),(1.97,s*.735),"Boot",.061,13)
        elif NAME=="Wisp":
            line((-.29,s*.86),(-1.26,s*1.81),"Alloy",.107,13)
            line((-.36,s*.82),(-1.33,s*1.79),"Boot",.032,13)
            line((.35,s*.39),(1.91,s*.259),"Chrome",.048,12)
        else:
            for x in (3.46,-3.41):
                for dx,w,mat in ((0.,.18,"Amber"),(.184,.056,"Boot")):
                    line((x+dx,0.),(x+dx,s*2.34),mat,w,15)
            line((-5.01,s*1.78),(4.1,s*1.78),"Boot",.091,44)

def gear(label,x,y,z,main=True):
    group="Gear"+label
    bottom=-1.64 if main else -1.78
    radius=.381 if main else .350
    axle=Vector((x-.05,y*.981 if main else y,bottom+radius))
    pivot=Vector((x+.22 if main else x-.34,y*.933 if main else y,z))
    PIVOTS[group]=tuple(pivot)
    cylinder(label+" trunnion",pivot+Vector((0.,-.17,0.)),pivot+Vector((0.,.17,0.)),.126,"Alloy",group,20)
    sleeve=pivot.lerp(axle,.58)
    cylinder(label+" sliding sleeve",sleeve,sleeve.lerp(axle,.31),.104,"Alloy",group,20,.093)
    torus(label+" gland seal",sleeve.lerp(axle,.31),axle-sleeve,.084,.015,"Boot",group)
    cylinder(label+" torque tube",pivot,axle+Vector((.055,0,.30)),.093,"Alloy",group)
    cylinder(label+" piston",axle+Vector((.055,0,.33)),axle,.060,"Chrome",group)
    for step in range(6):
        q=pivot.lerp(axle,.13+step*.063)
        torus(label+" gaiter "+str(step),q,axle-pivot,.088,.023,"Boot",group)
    brace_start=pivot+Vector((-.21,0,-.06))
    middle=axle+Vector((-.09,.045,.28))
    cylinder(label+" drag link",brace_start,middle,.047,"Alloy",group)
    cylinder(label+" fork link",middle,axle,.043,"Chrome",group)
    cylinder(label+" spindle",axle+Vector((0,-.143,0)),axle+Vector((0,.143,0)),.11,"Alloy",group)
    tyre=torus(label+" tyre",axle,(0,1,0),radius*.69,radius*.31,"Tyre",group)
    tyre.scale.z=1.42 if main else 1.35
    # Wheel local XY is radial. Cut a short contact patch into the bottom arc
    # and let the sidewall bulge just outside the bead.
    rot=tyre.rotation_euler.to_matrix()
    for v in tyre.data.vertices:
        direction=rot@v.co
        if direction.z<-radius*.83:
            direction.z=max(direction.z,-radius*.972)
            direction.y*=1.043
            v.co=rot.transposed()@direction
    for side in (-1,1):
        c=axle+Vector((0,side*.143,0))
        cylinder(label+" rim",c,c+Vector((0,side*.022,0)),radius*.43,"Alloy",group,24)
        torus(label+" rim bead",c,(0,1,0),radius*.49,.021,"Chrome",group)
        torus(label+" rolled sidewall",c-Vector((0,side*.012,0)),(0,1,0),radius*.786,.006,"Tyre",group)
        torus(label+" inset rim",c+Vector((0,side*.024,0)),(0,1,0),radius*.34,.012,"Boot",group)
        cylinder(label+" rim well",c+Vector((0,side*.022,0)),c+Vector((0,side*.025,0)),radius*.299,"Boot",group,28)
        cylinder(label+" hub",c+Vector((0,side*.019,0)),c+Vector((0,side*.046,0)),radius*.146,"Chrome",group,20)
        for i in range(6):
            ph=2.*math.pi*i/6
            pos=c+Vector((radius*.31*math.cos(ph),side*.026,radius*.31*math.sin(ph)))
            cylinder(label+" lug",pos,pos+Vector((0,side*.014,0)),.021,"Boot",group,6)

def cockpit():
    name="Cockpit"
    # Bulkheads surround an open pilot well. Frames follow the space between the side and plan silhouettes.
    box("Seat pan",(1.42,0.,.02),(.76,.74,.16),"Seat",name,.075)
    box("Suspended headrest",(.82,0.,.75),(.20,.46,.28),"Seat",name,.065,rot=(0.,-.14,0.))
    box("Seat back",(.95,0.,.36),(.18,.72,.83),"Seat",name,.075,rot=(0.,-.14,0.))
    for side in (-1,1):
        box("Shoulder webbing",(.998,side*.18,.43),(.052,.081,.67),"Webbing",name,.015,rot=(0.,-.15,side*.055))
        box("Side bolster",(1.32,side*.303,.125),(.566,.109,.139),"Seat",name,.038)
        box("Belt slide",(1.037,side*.18,.414),(.022,.109,.078),"Bronze",name,.006)
        beam("Lap web",(1.18,side*.329,.196),(1.54,side*.112,.133),.069,.019,"Webbing",name)
        for i in range(3):
            beam("Seat piping",(1.184+i*.16,side*.082,.10),(1.184+i*.16,side*.28,.10),.013,.013,"Boot",name)
        box("Lap clasp",(1.51,side*.19,.131),(.18,.081,.026),"Bronze",name,.005)
        box("Side console",(1.86,side*.55,.16),(1.57,.20,.40),"Belly",name,.047)
        for i in range(6):
            xx=1.25+i*.205
            box("Guarded toggle",(xx,side*.55,.388),(.066,.087,.067),"Amber" if i==3 else "Alloy",name,.009)
        beam("Canopy sill",(3.48,side*.28,.60),(.30,side*.75,.69),.055,.067,"Boot",name)
        cylinder("Cabin seal",(3.36,side*.37,.65),(.42,side*.76,.71),.022,"Bronze",name)
    front=[(2.28,.55,.30),(2.28,-.55,.30),(2.41,-.55,.695),(2.41,.55,.695)]
    back=[(x+.17,y,z) for x,y,z in front]
    mesh("Instrument binnacle",front+back,[(0,1,2,3),(7,6,5,4),(0,4,5,1),(1,5,6,2),(2,6,7,3),(3,7,4,0)],"Boot",name)
    sheet("Etched flight instruments",[(2.270,.515,.321),(2.270,-.515,.321),(2.387,-.515,.673),(2.387,.515,.673)],
          "Instruments",name,[(0.,0.),(1.,0.),(1.,1.),(0.,1.)])
    cylinder("Control column",(1.92,0.,.02),(2.04,0.,.36),.050,"Boot",name)
    beam("Yoke crossbar",(2.04,-.22,.35),(2.04,.22,.35),.041,.047,"Alloy",name)
    for side in (-1,1):
        beam("Yoke grip",(2.035,side*.22,.34),(2.01,side*.24,.48),.067,.065,"Boot",name)
        box("Foot pedal",(2.63,side*.22,-.105),(.20,.23,.06),"Alloy",name,.014)
    box("Footwell floor",(1.87,0.,-.25),(2.85,1.21,.08),"Belly",name,.02)
    rows=[(3.48,.19,.57,.64),(3.24,.39,.61,.74),(2.05,.705,.66,1.23),(.76,.704,.68,1.29),(.25,.63,.66,1.237)]
    ribs=[]
    for x,w,low,top in rows:
        ribs.append([(x,-w*math.cos(math.pi*j/16),low+(top-low)*math.sin(math.pi*j/16)**.76) for j in range(17)])
    group="Canopy";PIVOTS[group]=(.25,0.,.70)
    verts=[p for rib in ribs for p in rib]
    faces=[]
    for i in range(4):
        for j in range(16):
            a=i*17+j
            faces.append((a,a+1,a+18,a+17))
        for j in (0,16):
            beam("Glazing gasket",ribs[i][j],ribs[i+1][j],.053,.045,"Boot",group)
    glass=mesh("Formed pressure canopy",verts,faces,"Glazing",group)
    for face in glass.data.polygons:face.use_smooth=True
    for i in (0,2,3,4):
        for j in range(16):
            beam("Canopy bow",ribs[i][j],ribs[i][j+1],.040 if i==2 else .054,.049,"Alloy",group)
    for i in range(4):
        for j in (4,12):
            cylinder("Glazing edge",ribs[i][j],ribs[i+1][j],.012,"Bronze",group,8)

def tail_fin(side):
    # Each section matches measured side-view chord and front-view cant at the same height.
    levels=[(.78,-4.35,-5.61,1.70,.105),(1.13,-4.67,-5.76,1.825,.087),
            (1.35,-4.88,-5.85,1.925,.081),(1.55,-5.08,-5.93,2.013,.073),
            (1.75,-5.30,-5.99,2.107,.064),(1.792,-5.39,-5.985,2.128,.042)]
    vertices=[]
    for z,lead,back,y,width in levels:
        vertices.extend([(lead,side*(y-width*.40),z),(back,side*(y-width),z),
                         (back,side*(y+width),z),(lead,side*(y+width*.40),z)])
    faces=[(3,2,1,0)]
    for j in range(len(levels)-1):
        for i in range(4):
            a=j*4+i;b=j*4+(i+1)%4;faces.append((a,b,b+4,a+4))
    faces.append(tuple(range(len(vertices)-4,len(vertices))))
    # Section order points aft in X and outboard in Y.
    if side>0:faces=[tuple(reversed(f)) for f in faces]
    obj=mesh("Canted tail fin",vertices,faces,NAME+"Paint")
    uv=obj.data.uv_layers.new(name="Registered paint");a=CALS[NAME]["atlas"]["side"]
    for loop in obj.data.loops:
        x,y,z=vertices[loop.vertex_index]
        uv.data[loop.index].uv=((a[0]+(a[2]-a[0])*(.5-x/12.))/2048.,1.-(a[1]+(a[3]-a[1])*(.5-z/3.60))/2048.)

def tern():
    cockpit();gear("Nose",5.20,0.,-.20,False)
    for side in (-1,1):
        letter="Port" if side>0 else "Starboard"
        tail_fin(side)
        gear(letter,-2.23,side*2.115,-.24)
        y=side*1.19
        box("Intake throat",(-2.79,y,.62),(.09,.78,.36),"Boot",fillet=.035)
        for i in range(5):
            box("Inlet vane",(-2.73,y,.49+.062*i),(.044,.68,.023),"Alloy",fillet=.004)
        box("Stern recess",(-5.39,y,.32),(.16,.81,.35),"Boot",fillet=.029)
        for i in range(4):
            box("Heat exchanger",(-5.49,y,.195+i*.086),(.045,.75,.022),"Bronze",fillet=.004)
        group="Elevon"+letter;PIVOTS[group]=(-2.38,side*3.15,.14)
        pts=[(-1.92,side*3.91,.20),(-2.22,side*3.06,.24),(-3.63,side*2.61,.23),(-3.17,side*3.27,.18)]
        top=[Vector(p) for p in pts]
        bottom=[v-Vector((0.,0.,.046 if j<2 else .016)) for j,v in enumerate(top)]
        faces=[(0,1,2,3),(7,6,5,4)]+[(j,(j+4),(j+1)%4+4,(j+1)%4) for j in range(4)]
        if (top[1]-top[0]).cross(top[2]-top[0]).z<0:faces=[f[::-1] for f in faces]
        bevel(mesh("Tapered trailing panel",top+bottom,faces,"Primer",group),.005)
        cylinder("Recessed hinge barrel",top[0],top[1],.024,"Alloy",group,12)
        for frac in (.19,.78):
            q=Vector(pts[0]).lerp(Vector(pts[2]),frac)
            cylinder("Elevon hinge",q-Vector((0,.060,0)),q+Vector((0,.060,0)),.035,"Alloy",group)
        bay="Bay"+letter;PIVOTS[bay]=(-.21,side*.77,-.39)
        box("Signal bay gasket",(-.22,side*.88,-.476),(1.15,.45,.09),"Boot",fillet=.038)
        box("Relay spool door",(-.22,side*.89,-.532),(1.09,.39,.035),"Primer",bay,.012)
        for x in (-.697,-.22,.257):
            box("Inside fold",(x,side*.89,-.509),(.029,.331,.027),"Primer",bay,.006)
        for y0 in (.726,1.05):
            box("Rolled door hem",(-.22,side*y0,-.549),(.967,.017,.012),"Bronze",bay,.004)
        for xx in (-.61,.17):
            box("Door latch",(xx,side*.90,-.553),(.07,.068,.022),"Bronze",bay,.004)
        # Isolated physical modules for service and emergency-return display.
        box("Radio power cartridge",(-.12,side*.86,-.376),(.67,.30,.20),"Amber",fillet=.04)
    box("Aft tow bumper",(-5.40,0.,.04),(.20,.53,.24),"Boot",fillet=.05)

def other():
    if NAME=="Wisp":
        aft=-4.18
        torus("Trimmed exhaust lip",(aft,0.,.02),(1,0,0),.40,.045,"Chrome")
        cylinder("Exhaust interior",(aft-.085,0.,.02),(aft-.02,0.,.02),.351,"Boot",vertices=32)
        for k in range(10):
            a=2*math.pi*k/10
            cylinder("Duct stator",(aft-.09,math.sin(a)*.13,.02+math.cos(a)*.13),
                     (aft-.09,math.sin(a+.2)*.33,.02+math.cos(a+.2)*.33),.015,"Alloy",vertices=7)
        for s in (-1,1):
            y=s*.82
            box("Courier jack socket",(-.52,y,.49),(.22,.16,.045),"Chrome")
            box("Socket recess",(-.52,y,.519),(.152,.104,.022),"Boot",fillet=.006)
            for xx in (-.581,-.459):
                cylinder("Socket pin",(xx,y,.51),(xx,y,.536),.018,"Alloy",vertices=8)
            for k in range(4):
                box("Air exchange fin",(-1.47-k*.11,s*1.03,.34),(.045,.30,.035),"Alloy",fillet=.007)
    else:
        for s in (-1,1):
            y=s*2.28
            for x in (2.24,-2.57):
                for z in (.494,1.31):
                    beam("Freight sill",(x-.85,y,z),(x+.85,y,z),.082,.084,"Belly")
                beam("Tiedown bar",(x-.71,y*1.014,1.19),(x+.71,y*1.014,1.19),.047,.046,"Amber")
                for dx in (-.625,.625):
                    box("Wear block",(x+dx,y*1.012,.47),(.23,.11,.171),"Boot",fillet=.032)
                for xx in (x-.85,x+.85):
                    beam("Freight latch guard",(xx,y,.45),(xx,y,1.35),.072,.085,"Amber")
                    box("Latch barrel",(xx,y*1.015,.70),(.22,.14,.18),"Chrome")
            for x in (5.63,-6.01):
                yy=s*3.37
                for k in range(5):
                    box("Lift radiator blade",(x+.02,yy,.13+k*.098),(.62,.78,.042),"Boot",fillet=.01)
        for x in (4.31,2.78,-1.23,-5.60):
            beam("Service rail",(x,-.70,1.71),(x,.70,1.71),.046,.046,"Amber")

def references():
    dims=CALS[NAME]["dimensions_m"];l,w,h=dims
    refs=bpy.data.collections.new("Orthographic references");bpy.context.scene.collection.children.link(refs)
    for view,(size,rot,loc) in {"top":((l,w),(0,0,math.pi),(0,0,-h*.6)),
                   "side":((l,h),(math.pi/2,0,math.pi),(0,w*.60,0)),
                   "front":((w,h),(math.pi/2,0,math.pi/2),(-l*.60,0,0))}.items():
        ref=bpy.data.objects.new(view.title()+" • reference",None)
        ref.empty_display_type="IMAGE";pic=bpy.data.images.load(str(WORK/(NAME+"_"+view+".png")));ref.data=pic
        ref.empty_display_size=size[0];ref.scale.y=size[1]/(size[0]*pic.size[1]/pic.size[0])
        ref.rotation_euler=rot;ref.location=loc;ref.color=(1.,1.,1.,.50)
        ref.show_empty_image_perspective=False;refs.objects.link(ref)
        ref.hide_set(True)

def export_parts():
    manifest={}
    for group,objs in GROUPS.items():
        pivot=Vector(PIVOTS.get(group,(0.,0.,0.)))
        duplicates=[]
        deps=bpy.context.evaluated_depsgraph_get()
        for obj in objs:
            evaluated=obj.evaluated_get(deps)
            data=bpy.data.meshes.new_from_object(evaluated,preserve_all_data_layers=True,depsgraph=deps)
            dupe=bpy.data.objects.new("Export "+obj.name,data);bpy.context.collection.objects.link(dupe)
            data.transform(Matrix.Translation(-pivot)@obj.matrix_world)
            if data.uv_layers: data.uv_layers[0].name='SurfaceUV'
            duplicates.append(dupe)
        bpy.ops.object.select_all(action="DESELECT")
        for d in duplicates:d.select_set(True)
        bpy.context.view_layer.objects.active=duplicates[0]
        if len(duplicates)>1:bpy.ops.object.join()
        d=bpy.context.object
        d.name=NAME+"_"+group
        file=OUT/(d.name+".fbx")
        bpy.ops.export_scene.fbx(filepath=str(file),use_selection=True,object_types={"MESH"},axis_forward="-Y",axis_up="Z",
            use_mesh_modifiers=True,apply_unit_scale=True,apply_scale_options="FBX_SCALE_NONE",add_leaf_bones=False,
            bake_anim=False,mesh_smooth_type="FACE",path_mode="STRIP",use_triangles=True)
        manifest[group]={"pivot_m":[round(n,4) for n in pivot],"mesh":file.stem,"faces":len(d.data.polygons)}
        bpy.data.objects.remove(d,do_unlink=True)
    (OUT/(NAME+"_Parts.json")).write_text(json.dumps(manifest,indent=2)+"\n")
    for group,objs in GROUPS.items():
        collection=bpy.data.collections.new(group);bpy.context.scene.collection.children.link(collection)
        for obj in objs:
            for old in list(obj.users_collection):old.objects.unlink(obj)
            collection.objects.link(obj)
    references()
    for camera in bpy.context.screen.areas:
        if camera.type=="VIEW_3D":
            camera.spaces.active.region_3d.view_distance=CALS[NAME]["dimensions_m"][0]*1.4
    bpy.ops.file.pack_all()
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT/(NAME+".blend")),compress=True)

def main():
    global NAME,OUT
    args=sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else list(CALS)
    for NAME in args:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.context.preferences.filepaths.save_version=0
        bpy.context.scene.unit_settings.system="METRIC"
        GROUPS.clear();PIVOTS.clear();MATERIALS.clear();OUT=SOURCE/NAME
        for name,colour,metal,rough in [
          ("Alloy",(.27,.30,.29),.73,.34),("Chrome",(.49,.53,.52),.88,.24),
          ("Boot",(.028,.034,.036),.14,.53),("Tyre",(.030,.033,.032),.02,.79),
          ("Belly",(.083,.095,.093),.44,.54),("Bronze",(.31,.21,.115),.70,.45),
          ("Amber",(.75,.36,.045),.32,.45),("Seat",(.15,.18,.16),.04,.87),
          ("Webbing",(.32,.26,.14),.01,.92),("Primer",(.29,.105,.099),.22,.57)]:
            mat(name,colour,metal,rough)
        mat("Glazing",(.60,.37,.13),.18,.17,.17)
        image_material(NAME+"Paint",NAME+"_Enamel.png",NAME+"_Finish.png",NAME+"_Panels.png")
        if NAME=="Tern":image_material("Instruments","Tern_Instruments.png")
        hull=mapped_hull()
        service_panels(hull)
        if NAME=="Tern":tern()
        else:other()
        bpy.context.view_layer.update()
        export_parts()
if __name__=="__main__":
    main()
