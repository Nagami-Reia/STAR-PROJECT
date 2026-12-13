"""Station loft, pressure cupola and forward pilot glazing of the survey launch."""
from bisect import bisect_right
import math
from collections import defaultdict
import bpy

from mathutils import Vector, Matrix
from mathutils.bvhtree import BVHTree


def mix(a, b, f):
    return a + (b-a)*f


def sample(rows, x):
    i = max(0,min(len(rows)-2,bisect_right([r[0] for r in rows],x)-1))
    a,b = rows[i:i+2]
    f = max(0.,min(1.,(x-a[0])/(b[0]-a[0])))
    return [mix(v,w,f) for v,w in zip(a[1:],b[1:])]


def smooth(v):
    v=max(0.,min(1.,v))
    return v*v*(3.-2.*v)


SKIN="M_Registered_Survey_Skin"
DARK="M_Cockpit_FrameMatte"
METAL="M_Metal_Bare"
PAINT="M_Hull_Paint"
GLASS="M_Glazing_ExteriorSmoked"
TRIM="M_Hull_Trim"
ENAMEL="M_Cabin_Enamel"
FRONT_BROW=4.4138
FRONT_SILL=5.9951
# The launch finishes are one-sided in Unreal, so every opaque sheet of the pressure boundary also
# carries an inward-facing skin. Values are the inward offset in metres. The roof lining clears the
# 16.5 mm drop of the centre spine bar and stays inside the 30 mm cockpit frame clearance.
LINED={"Formed pressure hull skin":.016,"Dorsal skin joint":.016,"Keel seam":.016,"Greenhouse end former":.016,
       "Centre roof former":.016,"Pressure vessel end frame":.016,"Formed cockpit roof":.022,
       "Dorsal observer cupola":.016,"Observation enclosure end":.016,"Windscreen sill return":.004}
# These backs face the outside air below the sill lip and keep the exterior finish.
EXTERIOR_BACKS={"Windscreen sill return"}
# Crew cabin box from ArtSource/CrewCabin/BuildCabin.py: the overhead ends at x 3.19 with its underside
# at 1.735, the side linings face |y| 1.148 and the deck underside is 0.065 below the 0.29 m deck.
CABIN_FRONT=3.19
CABIN_HALF_WIDTH=1.15
CABIN_FLOOR=-.35
CABIN_HEAD=1.74
# Door aperture in the skin (make) and the fixed door head from BuildCabin.py.
DOOR_AFT,DOOR_FORE=.355,1.40
SILL_BAND,HEAD_BAND=2,4
# Longitudinal stations and outer half-widths of the rolled cabin shoulder (m).
SHOULDER=[(-.90,1.845),(-.46,1.81),(.32,1.775),(DOOR_FORE,1.739),(2.4,1.71),(2.75,1.69)]
BLEND_STATIONS=(SHOULDER[0][0],SHOULDER[-1][0])


class Shell:
    def __init__(self, kit, parts, fast, design):
        self.k=kit
        self.parts=parts
        self.fast=fast
        self.stations=design["hull"]
        self.plating=[]
        self.shoulder_liners={}
        p=design["foreGlass"]
        self.upper=sorted([p[i] for i in (0,1,2,3,4,5)])
        self.lower=sorted([p[i] for i in (0,8,7,6,5)])
        self.crown=design["pressureCupola"]
        self.glass_x=(self.upper[0][0],self.upper[-1][0])

    def surface(self,x,z,side):
        w,low,high=sample(self.stations,x)
        t=max(0.,min(1.,(z-low)/(high-low)))
        section=[(0.,.025),(.029,.46),(.10,.74),(.21,.90),(.37,.984),(.54,1.),(.69,.975),
                 (.81,.91),(.90,.81),(.957,.65),(.989,.38),(1.,.012)]
        width=w*sample(section,t)[0]
        # Both sides share the same recessed waist. Only the starboard side
        # gets an opening, with the existing leaf, stops and hinges.
        lip=smooth((x+.46)/.70)*(1.-smooth((x-2.05)/.49))
        vertical=smooth((z+.90)/.31)*(1.-smooth((z-1.71)/.10))
        width=mix(width,1.197,lip*vertical)
        return Vector((x,side*width,z))

    def panel(self,label,points,finish,out):
        points=list(map(Vector,points))
        face=list(range(len(points)))
        normal=Vector()
        for p,q in zip(points,points[1:]+points[:1]): normal+=p.cross(q)
        if normal.length<1e-7:return
        x=sum(p.x for p in points)/len(points)
        shoulder=label=="Formed pressure hull skin" and -1.30<x<self.lower[0][0]
        if normal.dot(Vector(out))<0:
            face.reverse()
            if shoulder:
                # Preserve the first corner when mirroring a longitudinal patch.
                face=face[-1:]+face[:-1]
        n=normal.normalized()
        dorsal=finish==SKIN and (x>FRONT_SILL or x< -5.50) and abs(n.z)>.55
        ob=self.k.mesh(label,points,[face],["M_Weathered_DorsalPlate" if dorsal else finish],wear=.18,smooth=38)
        if label in ("Formed pressure hull skin","Dorsal skin joint","Keel seam"):
            self.plating.append(ob)
        if dorsal:
            self.k._attributes(ob.data,.18)
            uv=ob.data.uv_layers["UVDetail"].uv
            for i,loop in enumerate(ob.data.loops):
                p=points[loop.vertex_index]
                uv[i].vector=(p.x/.81,p.y/.81)
        self.parts.append(ob)
        offset=LINED.get(label)
        if offset is not None and finish!=GLASS:
            normal.normalize()
            if normal.dot(Vector(out))<0:normal.negate()
            inner=[p-normal*offset for p in points]
            if label in EXTERIOR_BACKS:mat=finish
            else:mat="M_Cockpit_FrameMatte" if sum(p.z for p in inner)/len(inner)<.35 else ENAMEL
            name="Formed inner cockpit lining" if x>2.99 else "Formed inner pressure lining"
            # Fold the edge of each sheet back to the outer skin. Adjacent panels
            # meet at different angles, especially underneath the quarter lights.
            n=len(points)
            backing=[list(reversed(face))]
            for i,j in zip(face,face[1:]+face[:1]):
                backing.append([j+n,i+n,i,j])
            self.parts.append(self.k.mesh(name,inner+points,backing,[mat],wear=.21,smooth=38))
            if shoulder:
                self.shoulder_liners[ob]=self.parts[-1]

    def fair_plating(self):
        """Fair the pressure panels together, leaving open edges and hard folds fixed.

        Each plate has a separate lining, UV placement and material. The common
        edge curve and corner normals must therefore be computed before export.
        """
        corners=defaultdict(list)
        edges=defaultdict(list)
        patches=[]
        def key(p):
            return tuple(round(x*100000) for x in p)
        def edge(a,b):
            return tuple(sorted((key(a),key(b))))
        for ob in self.plating:
            f=ob.data.polygons[0]
            pts=[ob.data.vertices[i].co.copy() for i in f.vertices]
            if len(pts)!=4:
                continue
            normal=f.normal.copy()
            patches.append((ob,pts,normal))
            for j,p in enumerate(pts):
                before,after=pts[j-1]-p,pts[(j+1)%4]-p
                corners[key(p)].append((normal,before.angle(after,0.)))
                edges[edge(p,pts[j-1])].append(normal)
        def average(p,n):
            return sum((v*w for v,w in corners[key(p)] if v.dot(n)>.55), Vector()).normalized()
        def curve(a,b,t):
            # Cubic Hermite displacement from the straight control edge. Keep
            # frames, hinge seats and inspection hatches on the original datum.
            pair=edges[edge(a,b)]
            if len(pair)!=2 or pair[0].dot(pair[1])<.62:
                return Vector()
            common=(pair[0]+pair[1]).normalized()
            na,nb=average(a,common),average(b,common)
            chord=b-a
            shift=t*(1.-t)*(na*((t-1.)*na.dot(chord))+nb*(t*nb.dot(chord)))
            if shift.length>.018:
                shift.length=.018
            return shift
        count=3
        stride=count+1
        faces=[(a,a+1,a+1+stride,a+stride) for j in range(count)
               for i in range(count) for a in [j*stride+i]]
        # Blender's automatic triangulation can pick opposite diagonals on
        # warped port/starboard quads. Use the same physical corners on both.
        rolled_faces=[tri for a,b,c,d in faces for tri in ((a,b,c),(a,c,d))]
        for ob,pts,n in patches:
            old=ob.data
            mat=old.materials[0]
            a,b,c,d=pts
            na,nb,nc,nd=[average(p,n) for p in pts]
            points,normals=[],[]
            for row in range(stride):
                v=row/count
                for col in range(stride):
                    u=col/count
                    p=a.lerp(b,u).lerp(d.lerp(c,u),v)
                    p+=curve(a,b,u).lerp(curve(d,c,u),v)
                    p+=curve(a,d,v).lerp(curve(b,c,v),u)
                    points.append(p)
                    normals.append(na.lerp(nb,u).lerp(nd.lerp(nc,u),v).normalized())
            me=bpy.data.meshes.new("Rolled pressure plate")
            me.from_pydata(points,[],rolled_faces if ob in self.shoulder_liners else faces)
            me.materials.append(mat)
            for f in me.polygons:f.use_smooth=True
            me.update()
            me.normals_split_custom_set_from_vertices(normals)
            ob.data=me
            if not old.users:bpy.data.meshes.remove(old)
            if ob in self.shoulder_liners:
                # Follow the rolled skin on both sides of the fold. A flat
                # backing spanning a twisted shoulder can cut through it.
                liner=self.shoulder_liners[ob]
                old_liner=liner.data
                depth=LINED["Formed pressure hull skin"]
                inside=[p-depth*normal for p,normal in zip(points,normals)]
                backing=[tuple(reversed(f)) for f in rolled_faces]
                boundary=([i for i in range(count)]+[count+i*stride for i in range(count)]+
                          [len(points)-1-i for i in range(count)]+[stride*(count-i) for i in range(count)])
                for i,j in zip(boundary,boundary[1:]+boundary[:1]):
                    backing.append((i,j,j+len(points),i+len(points)))
                lining=bpy.data.meshes.new("Rolled pressure lining")
                lining.from_pydata(inside+points,[],backing)
                lining.materials.append(old_liner.materials[0])
                lining.update()
                liner.data=lining
                if not old_liner.users:bpy.data.meshes.remove(old_liner)
            if mat.name=="M_Weathered_DorsalPlate":
                self.k._attributes(me,.18)
                uv=me.uv_layers["UVDetail"].uv
                for i,loop in enumerate(me.loops):
                    p=points[loop.vertex_index]
                    uv[i].vector=(p.x/.81,p.y/.81)

    def bar(self,name,a,b,width,depth,mat):
        if (Vector(b)-Vector(a)).length>.004:
            self.parts.append(self.k.beam(name,a,b,width,depth,mat,min(width,depth)*.18))

    def frames(self,label,a,b,side):
        self.bar(label+" formed enamel surround",a,b,.106,.075,PAINT)
        shift=Vector((0.,side*.026,.012))
        self.bar(label+" rubber bedding",a+shift,b+shift,.062,.036,DARK)
        self.bar(label+" titanium keeper",a+shift*1.24,b+shift*1.24,.029,.021,METAL)
        for j in range(max(1,round((b-a).length/.16))):
            self.fast.add(a.lerp(b,(j+.5)/max(1,round((b-a).length/.16)))+shift*1.75,(0,side,.35),.008)

    def glass(self,x,side):
        yu,zu=sample(self.upper,x);yl,zl=sample(self.lower,x)
        if x>=FRONT_BROW:
            t=(x-FRONT_BROW)/(FRONT_SILL-FRONT_BROW)
            lower=Vector((x,side*mix(abs(yl),.970,t),mix(zl,.925,t)))
            return lower,self.front_point(t,side)
        f=smooth((x-4.0558)/(FRONT_BROW-4.0558))
        yu=mix(abs(yu),.668,f);zu=mix(zu,1.91,f)
        return Vector((x,side*abs(yl),zl)),Vector((x,side*abs(yu),zu))

    @staticmethod
    def front_point(t,u):
        width=mix(.668,.970,t)
        bow=(1.-u*u)
        return Vector((mix(FRONT_BROW,FRONT_SILL,t)+.037*bow, u*width,
                       mix(1.91,.925,t)+(.023+.012*(1.-t))*bow))

    def pane(self,name,rows,cols,point,out):
        verts=[];coords=[];faces=[]
        for i in range(rows+1):
            for j in range(cols+1):
                t,u=i/rows,j/cols
                verts.append(point(t,u));coords.append((u,1.-t))
        for i in range(rows):
            for j in range(cols):
                n=i*(cols+1)+j
                face=[n,n+cols+1,n+cols+2,n+1]
                a,b,c=[verts[k] for k in face[:3]]
                if (b-a).cross(c-a).dot(Vector(out))<0:face.reverse()
                faces.append(face)
        obj=self.k.mesh(name,verts,faces,[GLASS],smooth=70)
        self.k._attributes(obj.data,.12)
        uv=obj.data.uv_layers["UVDetail"].uv
        for i,loop in enumerate(obj.data.loops):uv[i].vector=coords[loop.vertex_index]
        self.parts.append(obj)

    def front_frame(self):
        self.pane("One-piece forward pressure laminate",8,14,lambda t,u:self.front_point(t,2.*u-1.),(1,0,1))
        normal=Vector((.53,0,.85)).normalized()
        def flange(name,path,w):
            for offset,width,depth,finish in ((-.027,w+.021,.041,"M_Cabin_ServiceEnamel"),
                    (.003,w,.027,"M_Shoe_Rubber"),(.016,w-.024,.020,"M_Cabin_ServiceEnamel")):
                rows=[]
                for i,point in enumerate(path):
                    tangent=(path[min(i+1,len(path)-1)]-path[max(i-1,0)]).normalized()
                    across=tangent.cross(normal).normalized()
                    c=point+normal*offset
                    rows.append([c+across*(width*a)+normal*(depth*b) for a,b in
                                 ((-.48,-.5),(.48,-.5),(.5,-.32),(.5,.32),(.47,.5),(-.47,.5),(-.5,.32),(-.5,-.32))])
                self.parts.append(self.k.loft(name+" continuous seal surround",rows,[finish],smooth=40))
            for a,b in zip(path,path[1:]):
                self.fast.add(a.lerp(b,.5)+normal*.027,normal,.0067)
        for side in (-1.,1.):
            flange("Raked pilot A pillar",[self.front_point(i/10,side) for i in range(11)],.082)
        for t,name in ((0.,"Windscreen eyebrow"),(1.,"Forward sill")):
            flange(name,[self.front_point(t,-1.+i/8) for i in range(17)],.091)
        # Close the shallow strip between the front edge of the glass and the nose former.
        for i in range(16):
            a=self.front_point(1.,-1.+i/8);b=self.front_point(1.,-1.+(i+1)/8)
            behind=lambda q:Vector((FRONT_SILL+.053,q.y,q.z-.064))
            self.panel("Windscreen sill return",[a,b,behind(b),behind(a)],PAINT,(1,0,1))
        for x in (6.44,7.26,7.96):
            _,lo,hi=sample(self.stations,x)
            for side in (-1.,1.):
                seam=[self.surface(x,lo+(hi-lo)*f,side)+Vector((0,0,.002))
                      for f in (.65,.69,.81,.90,.957,.989,1.)]
                for a,b in zip(seam,seam[1:]):
                    self.parts.append(self.k.tube("Formed nose access joint",a,b,.0018,DARK,sides=8))
                for f in (.80,.954):
                    loc=self.surface(x-.023,lo+(hi-lo)*f,side)
                    self.fast.add(loc,(.22,side*.38,.9),.0052)

    def flank(self,x,side,glazed):
        w,lo,hi=sample(self.stations,x)
        foot=lo
        if glazed:
            low_glass,upper_glass=self.glass(x,side)
            end=low_glass.z
            edge=low_glass
        else:
            end=hi
            edge=self.surface(x,end,side)
        zs=[lo+f*(end-lo) for f in (0.,.029,.10,.21,.37,.54,.69,.81,.90,.957,.989,1.)]
        if not glazed and BLEND_STATIONS[0]<=x<=BLEND_STATIONS[1]:
            # The shoulder rolls out above the hatch swing. Its continuous
            # taper follows the wing root and forward cabin, independent of
            # the width of the landing or the recess for the operator.
            beam=sample(SHOULDER,x)[0]
            # Gradually move the widest band from the cabin shoulder back
            # to the ordinary mid-height longeron at either end of the bay.
            if x in BLEND_STATIONS:
                lower=[self.surface(x,z,side) for z in (lo,lo+.055*(hi-lo),-.53,.04,.52)]
                roll=[(beam,.90),(beam,1.26),(.958*beam,1.54),
                      (.86*beam,mix(1.54,hi,.53)),(.68*beam,mix(1.54,hi,.84)),(.40*beam,mix(1.54,hi,.96)),(.012*w,hi)]
            else:
                lower=[self.surface(x,z,side) for z in (lo,lo+.08*(end-lo),-.44,.61,1.71)]
                roll=[(beam-.052,1.79),(beam,1.87),
                      (beam-.027,mix(1.87,hi,.32)),(.9*beam,mix(1.87,hi,.67)),
                      (.70*beam,mix(1.87,hi,.89)),(.40*beam,mix(1.87,hi,.97)),(.012*w,hi)]
            return lower+[Vector((x,side*y,z)) for y,z in roll]
        ps=[self.surface(x,z,side) for z in zs]
        if glazed:
            for j in range(6,len(ps)):
                f=(j-5)/(len(ps)-6)
                ps[j].y=mix(ps[j].y,edge.y,f*f)
            ps[-1]=edge
        return ps

    def make(self):
        lo,hi=self.glass_x
        xs=sorted({r[0] for r in self.stations+SHOULDER}|{p[0] for p in self.upper+self.lower}|
                  {-.11,.24,DOOR_AFT,DOOR_FORE,2.05,2.29,FRONT_BROW,FRONT_SILL})
        for side in (-1.,1.):
            for a,b in zip(xs,xs[1:]):
                glazed=lo<(a+b)*.5<hi
                pa=self.flank(a,side,glazed);pb=self.flank(b,side,glazed)
                for j in range(len(pa)-1):
                    if DOOR_AFT<=a and b<=DOOR_FORE and side<0 and SILL_BAND<=j<HEAD_BAND:continue
                    self.panel("Formed pressure hull skin",[pa[j],pb[j],pb[j+1],pa[j+1]],SKIN if j>=2 else PAINT,
                               (0.,side,-.8 if j<3 else .6 if j>8 else 0.))
                self.panel("Keel seam",[pa[0],pb[0],Vector((b,0,pb[0].z)),Vector((a,0,pa[0].z))],DARK,(0,0,-1))
                if not glazed:
                    self.panel("Dorsal skin joint",[pa[-1],pb[-1],Vector((b,0,pb[-1].z)),Vector((a,0,pa[-1].z))],PAINT,(0,0,1))
                if glazed:
                    la,ua=self.glass(a,side);lb,ub=self.glass(b,side)
                    if a<FRONT_BROW:
                        self.pane("Pilot quarter light",1,1,lambda t,u:ua.lerp(ub,u).lerp(la.lerp(lb,u),t),(0,side,.3))
                    elif abs(a-FRONT_BROW)<.001:
                        def quarter(t,u):
                            l,h=self.glass(mix(FRONT_BROW,FRONT_SILL,u),side)
                            return h.lerp(l,t)
                        self.pane("Swept front quarter light",4,11,quarter,(0,side,.4))
                    ra=Vector((a,0,ua.z+.106));rb=Vector((b,0,ub.z+.106))
                    if b<=FRONT_BROW:
                        if abs(b-FRONT_BROW)<.001:rb=self.front_point(0.,0.)
                        self.panel("Formed cockpit roof",[ua,ub,rb,ra],PAINT,(.2,0,1))
                    self.frames("Cockpit sill",la,lb,side)
                    if b<=FRONT_BROW:self.frames("Canopy eave",ua,ub,side)
                    if b<3.99:self.bar("Aft canopy spine",ra,rb,.048,.033,PAINT)
                    if any(abs(a-x)<.015 for x in [lo,self.upper[3][0]]):
                        self.frames("Canopy bow",la,ua,side)
                        if a<3.99:self.frames("Aft canopy header",ua,ra,side)
                if a not in BLEND_STATIONS and not glazed and (a<-.46 or a>2.29):
                    for j in range(2,9):
                        v=Vector((0,.004*side,0))
                        self.bar("Pressed transverse lap",pa[j]+v,pa[j+1]+v,.012,.008,METAL)
                        count=max(1,round((pa[j+1]-pa[j]).length/.20))
                        for k in range(count):
                            self.fast.add(pa[j].lerp(pa[j+1],(k+.5)/count)+v+Vector((.017,0,0)),(0,side,0),.007)
            # The tapered cockpit ends meet the closed shell through a fitted former rather than a gap.
            for x in self.glass_x:
                reg=self.flank(x,side,False);sh=self.flank(x,side,True)
                for j in range(len(reg)-1):
                    self.panel("Greenhouse end former",[reg[j],reg[j+1],sh[j+1],sh[j]],PAINT,(1 if x==hi else -1,0,0))
                l,u=self.glass(x,side)
                self.panel("Centre roof former",[reg[-1],l,u,Vector((x,0,u.z+.106)),Vector((x,0,reg[-1].z))],PAINT,(1 if x==hi else -1,0,0))
            self.cupola(side)
        self.fair_plating()
        self.front_frame()
        # The end frame lies behind the paired power modules; the probe cap closes the extreme nose.
        for x in (xs[0],xs[-1]):
            points=self.flank(x,-1,False)+list(reversed(self.flank(x,1,False)))
            self.panel("Pressure vessel end frame",points,PAINT,(-1 if x==xs[0] else 1,0,0))
        self.door_returns()
        # The cabin box stops short of the hull; a fixed frame closes the rest of the section behind the cockpit.
        self.bulkhead("Forward cabin pressure bulkhead",CABIN_FRONT,CABIN_HALF_WIDTH,CABIN_FLOOR,CABIN_HEAD)

    def door_returns(self):
        # The fixed jambs stop at 1.70 m, 10 mm under the skin aperture, and the overhead sits 15 mm above
        # the 1.72 m door head. These returns stay outside the 905 x 1955 mm opening and the leaf's swing
        # (the leaf never comes inboard of y -1.25), and only the 1.70-1.709 m strip shows from outside.
        for label,lo,hi in (("Door head corner return",(DOOR_AFT,-1.234,1.694),(DOOR_FORE,-1.152,1.709)),
                            ("Door head pressure return",(DOOR_AFT,-1.19,1.70),(DOOR_FORE,-1.152,1.775)),
                            ("Door head overhead return",(DOOR_AFT,-1.16,1.742),(DOOR_FORE,-1.13,1.775))):
            lo,hi=Vector(lo),Vector(hi)
            self.parts.append(self.k.box(label,(lo+hi)*.5,tuple(hi-lo),TRIM,.002))
        # The door closes outboard of the sill and fixed jambs. A continuous rebated
        # stop bridges that depth, including the radiused corners of the pressed leaf.
        # The thin wiping lip clears the inner door skin by one millimetre.
        profiles=[
            (.350,1.402,-.421,1.717,-1.152,.056),
            (.350,1.402,-.421,1.717,-1.184,.056),
            (.435,1.340,-.297,1.681,-1.185,.085),
            (.436,1.336,-.295,1.677,-1.249,.084),
            (.439,1.333,-.292,1.674,-1.252,.084),
            (.449,1.320,-.286,1.665,-1.250,.082),
            (.446,1.323,-.287,1.667,-1.236,.082),
            (.428,1.327,-.290,1.669,-1.152,.074)]
        ring=[]
        for left,right,bottom,top,y,r in profiles:
            for cx,cz,start in ((right-r,top-r,0),(left+r,top-r,90),
                                (left+r,bottom+r,180),(right-r,bottom+r,270)):
                for j in range(7):
                    a=math.radians(start+15*j)
                    ring.append((cx+r*math.cos(a),y,cz+r*math.sin(a)))
        n=len(ring)//len(profiles)
        quads=[]
        for row in range(len(profiles)):
            next_row=(row+1)%len(profiles)
            for j in range(n):
                k=(j+1)%n
                quads.append((row*n+j,row*n+k,next_row*n+k,next_row*n+j))
        self.parts.append(self.k.mesh("Molded pressure door stop and wiping lip",ring,quads,["M_Shoe_Rubber"],wear=.14,smooth=38))

    def bulkhead(self,label,x,half_width,floor,ceiling,thick=.016):
        """Two-faced annular frame from the hull section at x to a rectangular walk-through opening."""
        centre=(0.,(floor+ceiling)*.5)
        corners=[(half_width,ceiling),(-half_width,ceiling),(-half_width,floor),(half_width,floor)]
        def outline(xx):
            return [(p.y,p.z) for p in self.flank(xx,-1,False)+list(reversed(self.flank(xx,1,False)))]
        def reach(poly,d):
            # First crossing of the ray centre+t*d with a closed outline that contains the centre.
            best=None
            for (ay,az),(by,bz) in zip(poly,poly[1:]+poly[:1]):
                ey,ez=by-ay,bz-az
                den=d[0]*ez-d[1]*ey
                if abs(den)<1e-12:continue
                qy,qz=ay-centre[0],az-centre[1]
                t=(qy*ez-qz*ey)/den
                u=(qy*d[1]-qz*d[0])/den
                if t>1e-9 and -1e-9<=u<=1.+1e-9 and (best is None or t<best):best=t
            return best
        # Sample every hull vertex and every opening corner so both boundaries are exact between samples.
        dirs=sorted(((py-centre[0],pz-centre[1]) for py,pz in outline(x)+corners),key=lambda d:math.atan2(d[1],d[0]))
        unique=[]
        for d in dirs:
            if not unique or abs(math.atan2(d[1],d[0])-math.atan2(unique[-1][1],unique[-1][0]))>1e-9:unique.append(d)
        verts,index=[],{}
        for k,xx in enumerate((x-thick*.5,x+thick*.5)):
            hull=outline(xx)
            for i,d in enumerate(unique):
                skin=reach(hull,d)
                opening=min(reach(corners,d),skin)
                for r,t in ((0,skin),(1,opening)):
                    index[k,r,i]=len(verts)
                    verts.append(Vector((xx,centre[0]+d[0]*t,centre[1]+d[1]*t)))
        faces,slots=[],[]
        def add(ids,want):
            pts=[verts[j] for j in ids]
            normal=Vector()
            for p,q in zip(pts,pts[1:]+pts[:1]):normal+=p.cross(q)
            if normal.length<1e-9:return
            mid=sum(pts,Vector())/len(pts)
            if normal.dot(want(mid))<0:ids=ids[::-1]
            faces.append(tuple(ids));slots.append(0 if mid.z<.35 else 1)
        n=len(unique)
        for i in range(n):
            j=(i+1)%n
            add([index[0,0,i],index[0,0,j],index[0,1,j],index[0,1,i]],lambda c:Vector((-1.,0.,0.)))
            add([index[1,0,i],index[1,0,j],index[1,1,j],index[1,1,i]],lambda c:Vector((1.,0.,0.)))
            add([index[0,1,i],index[0,1,j],index[1,1,j],index[1,1,i]],lambda c:Vector((0.,centre[0]-c.y,centre[1]-c.z)))
        # The outer rim lies on the skin itself, so it has no face of its own.
        if faces:
            self.parts.append(self.k.mesh(label,verts,faces,[DARK,ENAMEL],slots,wear=.2,smooth=30))

    def cupola(self,side):
        rings=[]
        for x,w,base,top in self.crown:
            rings.append([Vector((x,side*w,base-.025)),Vector((x,side*w*.94,base+.107)),
                          Vector((x+.018,side*w*.58,top-.062)),Vector((x,side*w*.52,top)),Vector((x,0.,top+.018))])
        for i,(a,b) in enumerate(zip(rings,rings[1:])):
            for j in range(4):
                self.panel("Dorsal observer cupola",[a[j],b[j],b[j+1],a[j+1]],
                           GLASS if (j==1 and i>0) or (j>=2 and i>=len(rings)-3) else PAINT,(0,side,.7))
            footing=[p-Vector((0,0,.238)) for p in (a[0],b[0])]
            self.panel("Cupola bolted foundation",[footing[0],footing[1],b[1],a[1]],SKIN,(0,side,0))
            if i>=len(rings)-3:
                self.bar("Forward cupola crown bar",a[4],b[4],.064,.035,PAINT)
                self.bar("Forward cupola header",b[2],b[4],.045,.039,PAINT)
            if i==len(rings)-3:
                # The aft edge of the glazed crown meets the lined roof under the same header.
                self.bar("Forward cupola header",a[2],a[4],.045,.039,PAINT)
            self.frames("Cupola lower rebate",a[1],b[1],side)
            self.frames("Cupola crown rebate",a[2],b[2],side)
            self.frames("Slanted cupola mullion",a[1],a[2],side)
            if i==len(rings)-2:
                # The forward side pane meets the lined end pane under a mullion, as at every other ring.
                self.frames("Slanted cupola mullion",b[1],b[2],side)
        # A black glare baffle surrounds the observing position below the clear panes.
        for a,b in zip(rings,rings[1:]):
            midA=Vector((a[0].x,0.,a[0].z+.11));midB=Vector((b[0].x,0.,b[0].z+.11))
            self.panel("Cupola interior coaming",[a[1],b[1],midB,midA],DARK,(0,0,1))
        # Fitted end panes close the clerestory at both ends.
        for ring in (rings[0],rings[-1]):
            x=ring[0].x;center=Vector((x,0,ring[0].z))
            self.panel("Observation enclosure end",[center,*ring],PAINT,(-1 if ring is rings[0] else 1,0,0))

    def observer_interior(self):
        for side in (-1.,1.):
            y=.36*side
            self.parts.append(self.k.box("Observer sling cushion",(-.55,y,2.43),(.53,.41,.13),"M_Seat_Fabric",.045))
            self.parts.append(self.k.beam("Reclined observer back",(-.79,y,2.47),(-.92,y,2.94),.40,.11,DARK,.035))
            self.parts.append(self.k.box("Observer head restraint",(-.90,y,3.00),(.128,.273,.158),"M_Seat_Fabric",.034))
            self.parts.append(self.k.beam("Observer control shelf",(.17,y,2.48),(.72,y,2.44),.42,.09,DARK,.029))
            for xx in (.33,.51):
                self.parts.append(self.k.box("Observer instrument bezel",(xx,y,2.516),(.135,.19,.029),DARK,.011))
        for y in (-.39,0.,.39):
            self.parts.append(self.k.box("Aft observation panel",(-1.96,y,2.50),(.075,.36,.43),PAINT,.029))
            for j in range(5):
                z=2.36+j*.053
                self.bar("Cupola circulation louvre",(-2.003,y-.122,z),(-2.003,y+.122,z),.025,.017,DARK)
        self.parts.append(self.k.box("Observer equipment bulkhead",(-1.67,0.,2.44),(.12,1.13,.49),DARK,.042))
        for yy in (-.45,-.19,.19,.45):
            self.bar("Cupola rear equipment rail",(-1.59,yy,2.23),(-1.59,yy,2.63),.025,.022,METAL)

    def lift_nozzles(self):
        for x,z in ((-3.10,-1.08),(2.55,-.74)):
            for side in (-1,1):
                y=side*.77
                # Rings, a recessed impeller and a coaxial exhaust exit use the same station as the thrust effect.
                for rad,d,mat in ((.34,.014,PAINT),(.283,.009,METAL),(.221,.012,DARK)):
                    self.parts.append(self.k.ring("Ventral lift nozzle lip",(x,y,z+d),(0,0,1),rad,.024,mat,48))
                self.parts.append(self.k.tube("Ventral lift-jet throat",(x,y,z+.022),(x,y,z+.054),.265,DARK,sides=48))
                for j in range(16):
                    a=j*math.tau/16.
                    pts=[(x+r*math.cos(a+t),y+r*math.sin(a+t),z+h) for r,t,h in
                         ((.065,0,.012),(.212,.15,.008),(.219,.28,.018),(.067,.17,.023))]
                    self.panel("Lift jet stator",pts,METAL,(0,0,-1))
                self.parts.append(self.k.tube("Ventral impeller boss",(x,y,z+.001),(x,y,z+.029),.066,METAL,sides=24))

    def shoulder_hatch(self,chain,side):
        # Seat the continuous seal and its corner fasteners on the actual
        # triangulated skin. Straight chords cut through the cabin flare.
        verts,faces=[],[]
        for plate in self.shoulder_liners:
            start=len(verts)
            verts.extend(v.co.copy() for v in plate.data.vertices)
            faces.extend(tuple(start+i for i in f.vertices) for f in plate.data.polygons)
        skin=BVHTree.FromPolygons(verts,faces,all_triangles=True)
        def seat(x,z):
            p,n,_,_=skin.ray_cast(Vector((x,side*3.,z)),Vector((0.,-side,0.)),2.)
            if p is None or n.y*side<=0.:
                raise ValueError(f"Missing shoulder surface at {x}, {z}")
            return p
        path=[Vector(p) for p in chain]
        centre=sum(path,Vector((0.,0.)))/len(path)
        points,quads=[],[]
        profile=[(.980,-.002),(.989,.006),(1.011,.006),(1.020,-.002)]
        for a,b in zip(path,path[1:]+path[:1]):
            self.fast.add(seat(*a)+Vector((0.,side*.008,0.)),(0.,side,0.),.012)
            steps=math.ceil((b-a).length/.016)
            for i in range(steps):
                p=a.lerp(b,i/steps)
                for scale,depth in profile:
                    points.append(seat(*(centre+(p-centre)*scale))+Vector((0.,side*depth,0.)))
        width=len(profile)
        for i in range(0,len(points),width):
            j=(i+width)%len(points)
            for k in range(width-1):
                f=(i+k+1,j+k+1,j+k,i+k)
                quads.append(f if side<0 else tuple(reversed(f)))
        self.parts.append(self.k.mesh("Flush access hatch edge",points,quads,[DARK],smooth=38))

    def aft_service(self):
        # The paired powerplants share a riveted rear equipment bay with individually accessible trays.
        # The transom steps forward nearer the keel, where the lower longitudinal members meet.
        rings=[]
        for x,w,lo,hi in [(-6.81,.96,-.415,1.10),(-6.65,1.01,-.53,1.15),(-6.19,1.16,-.59,1.25)]:
            rings.append([(x,y,z) for y,z in
                          [(-.72*w,lo),(-w,lo+.32),(-w,hi-.27),(-.81*w,hi),(.81*w,hi),(w,hi-.27),(w,lo+.32),(.72*w,lo)]])
        self.parts.append(self.k.loft("Aft systems fairing",rings,[PAINT],smooth=38))
        for yy in (-.59,0.,.59):
            self.parts.append(self.k.box("Removable aft avionics tray",(-6.823,yy,-.095),(.048,.54,.40),PAINT,.035))
            self.parts.append(self.k.box("Recessed tray latch",(-6.856,yy,.005),(.032,.12,.039),DARK,.008))
            for dz in (-.175,.175):
                for dy in (-.235,.235):
                    self.fast.add((-6.853,yy+dy,-.095+dz),(-1,0,0),.015)
        for yy in (-.89,-.53,.53,.89):
            for j in range(5):
                self.bar("Rear bay ventilation blade",(-6.857,yy-.11,-.17-j*.031),(-6.857,yy+.11,-.17-j*.031),.021,.012,METAL)
        for side in (-1.,1.):
            for x in (-5.61,-4.87,-4.13,-3.39):
                for j in range(8):
                    xa=x+j*.066
                    def roof(xx,f):
                        w,lo,hi=sample(self.stations,xx)
                        return self.surface(xx,lo+(hi-lo)*f,side)+Vector((0,0,.012))
                    a,b=roof(xa,.974),roof(xa+.065,.995)
                    self.bar("Dorsal heat exchanger blade",a,b,.054,.022,DARK)
                    self.bar("Rolled heat exchanger lip",a+Vector((0,0,.013)),b+Vector((0,0,.013)),.012,.009,METAL)
            for x,zc,wx,hz in [(-4.76,.63,.65,.43),(-3.22,.085,.55,.36),(2.44,.03,.70,.51),(6.39,.40,.34,.15)]:
                chain=[(x+u*wx,zc+v*hz) for u,v in [(-.48,-.42),(.38,-.5),(.5,-.32),(.48,.42),(-.38,.50),(-.50,.32)]]
                if BLEND_STATIONS[0]<=x<=BLEND_STATIONS[1]:
                    self.shoulder_hatch(chain,side)
                    continue
                for i,(xa,za) in enumerate(chain):
                    xb,zb=chain[(i+1)%len(chain)]
                    a,b=self.surface(xa,za,side),self.surface(xb,zb,side)
                    d=Vector((0,side*.009,0))
                    self.bar("Flush access hatch edge",a+d,b+d,.012,.011,DARK)
                    self.fast.add(a+d*1.4,(0,side,0),.012)

