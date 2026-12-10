"""Build the symmetric freight interchange in metres from the surveyed overhead plan."""
from pathlib import Path
import math
import runpy
import sys
import bpy
from mathutils import Vector

ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/"ArtSource/LogisticsCenter"
Kit=runpy.run_path(str(ROOT/"Tools/ModelFreightArchitecture.py"))["Kit"]
FINISH=("Armor","Rib","Edge","Recess","Deck","Runway","Vents","Pipe",
        "Insignia","Caution","Conduit","Seal","Amber","Worklight","Ice","Machinery")
METRES=.275


class Center(Kit):
    @staticmethod
    def tile(uv,finish):
        idx=FINISH.index(finish)
        us,vs=zip(*uv)
        return [((idx%4+.025+.95*(u-min(us))/max(.00001,max(us)-min(us)))/4,
                 (3-idx//4+.025+.95*(v-min(vs))/max(.00001,max(vs)-min(vs)))/4) for u,v in uv]

    def platform(self,plan,bottom,top,finish="Armor",lip=.55):
        points=[xy(u,v) for u,v in plan]
        if sum(a.x*b.y-b.x*a.y for a,b in zip(points,points[1:]+points[:1]))<0:
            points.reverse()
        center=sum(points,Vector((0,0)))/len(points)
        def ring(z,shrink):
            return [(p.x+(center.x-p.x)*shrink,p.y+(center.y-p.y)*shrink,z) for p in points]
        rings=[ring(bottom,.046),ring(bottom+lip,.015),ring(top-lip,0.),ring(top,.009)]
        self.rings(rings,finish)

    def export(self):
        self.compact()
        mesh=bpy.data.meshes.new("SM_LogisticsCenter")
        mesh.from_pydata(self.vertices,[],[a for a,b in self.faces]);mesh.update()
        uv=mesh.uv_layers.new(name="PBR atlas")
        metric=mesh.uv_layers.new(name="Three metre grain")
        for poly,(_,smooth),coords in zip(mesh.polygons,self.faces,self.uvs):
            poly.use_smooth=smooth
            n=poly.normal
            right=Vector((-n.y,n.x,0)).normalized() if abs(n.z)<.995 else Vector((1,0,0))
            up=n.cross(right).normalized()
            for loop,pair in zip(poly.loop_indices,coords):
                uv.data[loop].uv=pair
                p=mesh.vertices[mesh.loops[loop].vertex_index].co
                metric.data[loop].uv=(p.dot(right)/3.2,p.dot(up)/3.2)
        obj=bpy.data.objects.new(mesh.name,mesh)
        bpy.context.collection.objects.link(obj)
        mat=bpy.data.materials.new("CenterAlloy")
        mesh.materials.append(mat)
        bpy.context.view_layer.objects.active=obj;obj.select_set(True)
        bpy.ops.export_scene.fbx(filepath=str(OUT/"SM_LogisticsCenter.fbx"),use_selection=True,
                                 axis_forward="-Y",axis_up="Z",bake_anim=False,mesh_smooth_type="FACE")
        # Portable, textured artist copy.
        mat.use_nodes=True
        tree=mat.node_tree
        bsdf=tree.nodes.get("Principled BSDF")
        def texture(name,pos):
            image=bpy.data.images.load(str(OUT/f"T_Center_{name}.png"))
            if name!="Color":image.colorspace_settings.name="Non-Color"
            if name=="Masks":image.alpha_mode="CHANNEL_PACKED"
            image.pack()
            sample=tree.nodes.new("ShaderNodeTexImage");sample.image=image;sample.location=pos
            return sample
        color=texture("Color",(-870,330));normal=texture("Normal",(-870,-80))
        masks=texture("Masks",(-870,-370));grain=texture("Grain",(-870,80))
        coords=tree.nodes.new("ShaderNodeUVMap");coords.uv_map=metric.name
        tree.links.new(coords.outputs[0],grain.inputs["Vector"])
        mix=tree.nodes.new("ShaderNodeMixRGB");mix.blend_type="SOFT_LIGHT";mix.inputs[0].default_value=.34
        tree.links.new(color.outputs[0],mix.inputs[1]);tree.links.new(grain.outputs[0],mix.inputs[2])
        tree.links.new(mix.outputs[0],bsdf.inputs["Base Color"])
        tree.links.new(color.outputs[0],bsdf.inputs["Emission Color"])
        tree.links.new(masks.outputs["Alpha"],bsdf.inputs["Emission Strength"])
        sep=tree.nodes.new("ShaderNodeSeparateColor");tree.links.new(masks.outputs[0],sep.inputs[0])
        tree.links.new(sep.outputs[1],bsdf.inputs["Roughness"]);tree.links.new(sep.outputs[2],bsdf.inputs["Metallic"])
        n=tree.nodes.new("ShaderNodeNormalMap");tree.links.new(normal.outputs[0],n.inputs["Color"]);tree.links.new(n.outputs[0],bsdf.inputs["Normal"])
        obj.asset_mark()
        for area in bpy.context.screen.areas:
            if area.type=="VIEW_3D":
                view=area.spaces.active
                view.region_3d.view_location=(-30,0,12);view.region_3d.view_distance=340
                view.region_3d.view_rotation=Vector((.66,.9,-.62)).to_track_quat("-Z","Y")
                view.shading.type="MATERIAL";view.overlay.show_overlays=False
        if "--" in sys.argv:
            target=Path(sys.argv[sys.argv.index("--")+1])
            bpy.context.preferences.filepaths.save_version=0
            bpy.ops.wm.save_as_mainfile(filepath=str(target),compress=True)
        print("MERIDIAN_CENTER",len(mesh.vertices),"vertices",len(mesh.polygons),"faces")


def xy(u,v):return Vector(((u-870)*METRES,(500-v)*METRES))
def world(u,v,z):return (*xy(u,v),z)


def strip(k,a,b,width,z,h,mat):
    p=Vector((*a,z));q=Vector((*b,z))
    # Local X is transverse and Y vertical for this horizontal member.
    k.beam(p,q,width,h,mat,min(.075,h*.17))


def beacon(k,p,z,color="Amber"):
    k.box((*p,z+.12),(.52,.44,.24),"Rib")
    k.box((*p,z+.34),(.35,.30,.20),color)


def conveyor(k,start,end,width,height,mid=False):
    a,b=xy(*start),xy(*end)
    axis=(b-a).normalized();side=Vector((-axis.y,axis.x));length=(b-a).length
    strip(k,a,b,width,height,1.45,"Rib")
    for sign in (-1,1):
        d=side*sign
        strip(k,a+d*width*.38,b+d*width*.38,.36,height+.84,.42,"Edge")
        strip(k,a+d*width*.19,b+d*width*.19,.32,height+.87,.24,"Conduit")
    for i in range(1,max(2,int(length/12))):
        p=a+axis*(i*12.)
        if (p-a).length>length-1:break
        k.box((*p,height*.48),(2.1,2.1,height+1.1),"Rib")
        beacon(k,p+side*(width*.39),height+1.05)
    if mid:
        for t in (.30,.68):
            p=a+(b-a)*t
            for sign in (-1,1):
                q=p+side*sign*5.2
                k.cylinder(*q,[(0,2.3),(.55,2.55),(3.8,2.2),(4.1,1.9)],"Machinery",14)
        p=a+(b-a)*.59
        for j in range(-3,4):
            q=p+axis*j*2.1
            for sign in (-1,1):
                k.cylinder(*(q+side*sign*2.8),[(height+.1,.8),(height+2.,.78),(height+2.2,.65)],"Pipe",12)
                beacon(k,q+side*sign*3.9,height+.72)


def wing(k,south):
    if south:
        apron=[(789,602),(890,622),(965,694),(832,794),(748,820),(696,814),(647,771),(639,752)]
        outfeed=[(1021,695),(1080,724),(1070,767),(981,795),(810,901),(769,915),
                 (724,903),(695,916),(681,903),(751,826),(770,814),(808,786),(922,685)]
        bays=[[(793,844),(838,836),(870,850),(927,855),(913,884),(896,898),(816,892),(789,911)],
              [(879,765),(932,751),(971,770),(995,784),(1006,804),(981,825),(900,817),(868,838)],
              [(961,704),(1019,689),(1078,727),(1074,752),(1045,763),(992,749),(960,773)]]
        pad=[(764,719),(839,641),(883,680),(809,758)]
        join=[(787,604),(854,580),(1008,594),(1068,628),(1050,707),(982,753),(912,716),(859,665)]
    else:
        apron=[(637,247),(687,212),(702,209),(758,210),(808,242),(942,326),(902,383),(822,415),(799,413),(630,262)]
        outfeed=[(692,122),(708,119),(726,130),(782,126),(811,144),(859,184),(988,298),
                 (1009,320),(969,358),(900,332),(756,210),(735,190)]
        bays=[[(792,149),(813,143),(886,140),(907,159),(908,177),(865,177),(841,196),(814,180)],
              [(865,218),(891,212),(965,210),(986,228),(986,246),(944,247),(919,270),(895,254)],
              [(939,288),(965,280),(1003,297),(1021,315),(1014,333),(977,338),(955,349),(931,328)]]
        pad=[(750,306),(782,265),(869,335),(837,373)]
        join=[(793,412),(846,369),(920,305),(979,294),(1031,329),(1039,387),(967,421),(891,432),(841,435)]
    k.platform(join,-2.3,7.38,"Armor")
    k.platform(apron,-2.2,7.75,"Rib")
    k.platform(apron,7.81,9.03,"Armor",.34)
    k.platform(outfeed,-2.1,5.1,"Deck")
    for j,bay in enumerate(bays):
        z=5.43+j*.21
        k.platform(bay,-1.7,z,"Machinery")
        pp=[xy(*v) for v in bay];c=sum(pp,Vector((0,0)))/len(pp)
        a,b=pp[1],pp[2];axis=(b-a).normalized();side=Vector((-axis.y,axis.x))
        for i in (-1,0,1):
            q=c+axis*(i*2.2)
            k.box((*q,z+1.18),(1.4,2.1,2.3),"Vents")
            strip(k,q+side*1.2,q+side*4.1,.5,z+.37,.52,"Pipe")
        for p in (a,b):beacon(k,c+(p-c)*.86,z+.06,"Amber")
        strip(k,c+(a-c)*.75,c+(b-c)*.75,.52,z+.41,.63,"Edge")
        # Folded loading shelter, overhead hoist track and three illuminated work cells.
        for i in (-1,0,1):
            foot=c+axis*(i*3.15)+side*1.8
            head=foot+side*2.75
            k.beam((*foot,z+.16),(*head,z+3.68),.60,.70,"Edge")
            k.beam((*head,z+3.69),(*(head+side*2.2),z+3.32),.52,.51,"Machinery")
            k.box((*(head+side*1.6),z+3.06),(.73,.44,.24),"Worklight")
        strip(k,c-axis*6.8+side*4.4,c+axis*6.8+side*4.4,2.42,z+3.71,.49,"Armor")
        for lane in (-1,1):
            mid=c-axis*4.7+side*(lane*2.4)
            k.box((*mid,z+.76),(2.7,2.1,1.53),"Machinery",.13)
            k.box((*mid,z+1.60),(1.92,1.50,.15),"Vents")
    # The recessed, striped apron is indexed to the four visible runway corners.
    k.platform(pad,9.10,9.50,"Runway",.12)
    v=[xy(*p) for p in pad]
    for t in (.13,.50,.86):
        a=v[0].lerp(v[1],t);b=v[3].lerp(v[2],t)
        for i in range(12):strip(k,a.lerp(b,(i+.12)/12),a.lerp(b,(i+.66)/12),.30,9.60,.13,"Caution")
    # A single low, matte coaming is embedded in the apron edge. The former
    # narrow bright extrusion broke into a flashing line in oblique dusk views.
    for a,b in ((v[0],v[3]),(v[1],v[2])):
        axis=(b-a).normalized()
        cross=Vector((-axis.y,axis.x))
        def section(p):
            return [(*(p+cross*offset),z) for offset,z in
                    ((-.66,9.34),(.66,9.34),(.66,9.62),(.44,9.86),(-.44,9.86),(-.66,9.62))]
        # rings() expects the transverse winding to face the extrusion axis.
        first=section(a)
        direction=(Vector(first[1])-Vector(first[0])).cross(Vector(first[2])-Vector(first[0]))
        rings=[section(a),section(b)]
        if direction.dot(Vector((*axis,0.)))<0:rings=[list(reversed(s)) for s in rings]
        k.rings(rings,"Seal")
        for i in range(6):
            p=a.lerp(b,(i+.3)/6)
            strip(k,p-axis*.43,p+axis*.43,.60,9.89,.12,"Rib")
            strip(k,p-axis*.25,p+axis*.25,.32,9.96,.085,"Ice" if i%3==0 else "Amber")
    # External buttresses and catwalk landings follow the apron shoulders.
    points=[xy(*p) for p in apron];c=sum(points,Vector((0,0)))/len(points)
    for a,b in zip(points,points[1:]+points[:1]):
        length=(b-a).length
        for i in range(max(1,int(length/6.5))):
            p=a.lerp(b,(i+.4)/max(1,int(length/6.5)))
            k.beam((*p,1.05),(*(c+(p-c)*.96),8.84),.85,1.08,"Edge")
            beacon(k,c+(p-c)*.956,9.1)
    # Hoists, local switchgear and low amber work lamps on the outer apron.
    for i in range(6):
        q=xy(*(outfeed[i]))
        q=q.lerp(sum((xy(*p) for p in outfeed),Vector((0,0)))/len(outfeed),.22)
        k.box((*q,5.91),(1.85,2.32,1.47),"Vents")
        beacon(k,q,6.71,"Worklight")


def process(k,center,flip):
    u,v=center
    def pt(dx,dy):return (u+dx,v+dy*flip)
    k.platform([pt(-63,-51),pt(29,-54),pt(72,-15),pt(73,33),pt(41,62),pt(-43,57),pt(-70,27)],-2.,5.6,"Machinery")
    for dx,dy,r,h in ((26,4,2.05,22.5),(43,15,1.22,13.),(-32,8,1.71,10.8)):
        p=xy(*pt(dx,dy))
        k.cylinder(*p,[(5.45,r*1.28),(6.5,r*1.28),(7.1,r),(h+5.5,r*.88)],"Pipe",22)
        for frac in (.24,.65,.91):
            z=5.7+h*frac
            k.cylinder(*p,[(z,r*1.03),(z+.32,r*1.03)],"Rib",22)
        k.cylinder(*p,[(h+5.57,r*.84),(h+5.77,r*.80)],"Recess",22)
        beacon(k,p,h+5.83)
    for j in range(4):
        p=xy(*pt(-32+j*14,-25))
        k.cylinder(*p,[(5.66,1.31),(5.9,1.55),(8.,1.47),(8.43,1.22)],"Machinery",14)
    for j in range(3):
        strip(k,xy(*pt(-46,-36+j*7)),xy(*pt(39,-36+j*7)),.64,6.48,.64,"Conduit")


def main(k):
    k.platform([(646,483),(726,461),(777,416),(823,396),(879,378),(1042,374),(1103,413),
                (1141,424),(1176,445),(1172,497),(1141,520),(1104,527),(1110,579),(1090,605),
                (933,627),(803,607),(741,591),(708,552),(650,546)],-2.6,10.1,"Rib")
    # Chamfered stepped podiums and the broad seam running down the central spine.
    k.platform([(650,486),(736,469),(807,425),(1067,416),(1149,433),(1173,450),(1168,491),
                (1138,511),(846,559),(746,550),(651,537)],10.19,15.8,"Armor")
    k.platform([(729,481),(807,445),(1030,431),(1135,437),(1161,452),(1153,483),
                (1115,504),(838,540),(744,531)],16.02,22.3,"Rib")
    k.platform([(776,474),(850,448),(1080,435),(1131,449),(1131,486),(1088,508),
                (868,524),(778,511)],22.43,26.1,"Armor")
    # Eaves and open slanted buttresses carry the upper command gallery.
    for side,v in ((-1,431),(1,550)):
        for j in range(11):
            p=xy(775+j*28,v)
            k.box((*p,11.25),(4.48,2.22,2.01),"Rib",.20)
            k.box((p.x,p.y-side*1.21,11.31),(3.69,.31,1.34),"Vents")
            if j%2==0:beacon(k,p,12.34,"Worklight")
    for v in (447,530):
        for u in (815,917,1063):
            k.beam(world(u-43,v,13.1),world(u+8,v,32.1),2.,2.95,"Edge",.14)
    k.platform([(797,462),(843,447),(1109,440),(1147,452),(1145,487),(1111,501),
                (850,514),(802,505)],29.5,32.6,"Edge",.64)
    k.platform([(804,463),(850,450),(1104,445),(1138,455),(1136,481),(1107,495),
                (851,508),(807,501)],32.68,33.45,"Deck",.19)
    # Solid chamfered sail, with the badge painted onto its inset side panel.
    left,right=-13.92,55.4
    base,cap=33.53,65.2
    outline=[(left,base),(right,base),(right,cap),(left+22.05,cap)]
    k.side_plate(1.45,4.10,outline,"Armor")
    for side in (-1,1):
        y=1.45+side*2.23
        k.beam((left-.05,y,base+.16),(left+22.08,y,cap+.06),1.03,.86,"Edge",.09)
        k.beam((left+22.08,y,cap+.08),(right+.14,y,cap+.08),.85,.71,"Rib")
        k.beam((right,y,base+.25),(right,y,cap+.30),.95,.87,"Edge")
        k.beam((left+.55,y,base+.30),(right,y,base+.30),.60,.76,"Rib")
        # A single geometric facade with no decal plane flush with the wall.
        for j in range(4):
            x=left+25.+j*4.95
            k.box((x,y,50.2),(4.68,.26,24.7),"Armor",.10)
        # Recessed service accesses and ventilation at the gallery plinth.
        # Stand proud of the sill and leave a shaded reveal around each inset.
        for j in range(4):
            px=left+24.+j*5.1
            k.box((px,y+side*.18,36.38),(4.49,.56,3.83),"Rib",.14)
            k.box((px,y+side*.52,36.66),(3.75,.14,2.64),"Vents",.07)
            k.box((px+1.20,y+side*.68,35.50),(.64,.19,.30),"Conduit",.032)
        x=right-11.9
        k.box((x,y,49.7),(20.6,.51,21.9),"Insignia",.095)
        for dx in (-6.6,0,6.6):
            k.box((x+dx,y+side*.55,62.48),(1.45,.85,.55),"Worklight")
        # Side access ladder and the exposed utility raceway on the tall post.
        for dx in (-1.35,-.10):
            k.beam((right+dx,y+side*.40,base+.65),(right+dx,y+side*.40,cap-.65),.13,.13,"Conduit")
        for j in range(19):
            k.box((right-.72,y+side*.47,base+1.38+j*1.51),(1.33,.20,.12),"Edge")
    for x,h in ((right+1.27,74.),(left+17.1,45.2)):
        k.box((x,1.52,(h+32.9)*.5),(1.28,1.22,h-32.9),"Rib")
        beacon(k,Vector((x,1.52)),h+.05)
    for i in range(11):
        p=xy(831+i*24,505)
        beacon(k,p,32.9,"Ice" if i%3==0 else "Amber")
    # The two aprons lie to each side of the axial transfer line.
    wing(k,False);wing(k,True)
    conveyor(k,(801,409),(481,104),4.25,6.05)
    conveyor(k,(945,353),(616,70),4.62,4.52)
    conveyor(k,(801,606),(400,978),4.25,6.16)
    conveyor(k,(934,674),(601,977),4.60,4.64)
    conveyor(k,(745,512),(24,533),5.95,4.9,True)
    process(k,(1059,344),1);process(k,(1071,664),-1)
    # Mid-height collectors connect the process pods to both wing roots.
    for v in (346,661):
        for i in range(5):
            p=xy(928+i*15,v)
            k.box((*p,7.72),(2.71,3.45,2.37),"Armor",.21)
            k.box((*p,8.99),(2.33,2.74,.22),"Vents")
            if i%2==0:beacon(k,p,9.18,"Ice")
    # Equipment along the service side, short projecting spill chutes, roof hatches.
    for v in (319,695):
        for j in range(4):
            p=xy(963+j*13,v)
            k.box((*p,3.3),(2.7,3.,6.9),"Machinery",.14)
            beacon(k,p,6.88,"Worklight")
    for v,far in ((313,256),(714,766)):
        strip(k,xy(1047,v),xy(1047,far),4.6,3.6,1.53,"Rib")
    for j in range(12):
        u=737+j*31
        p=xy(u,484)
        k.box((*p,16.18),(4.1,2.2,.52),"Vents")
    for j in range(10):
        p=xy(754+j*33,561)
        k.box((*p,10.55),(3.0,1.6,.72),"Machinery")
        beacon(k,p,10.99,"Worklight" if j%3==0 else "Amber")
    # The dispatch suite faces the service yard at the eastern end of the podium.
    k.recess((70.,4.9,-1.8),(86.,11.1,4.85))


if __name__=="__main__":
    OUT.mkdir(exist_ok=True,parents=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    kit=Center();main(kit);kit.export()
