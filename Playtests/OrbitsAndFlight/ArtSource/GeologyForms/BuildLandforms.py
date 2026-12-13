"""Build the eroded quarry margin, glacier contact and clinker apron in their measured metre frames."""
from bisect import bisect_right
from collections import defaultdict
import hashlib
import json
import math
import os
from pathlib import Path
import random
import sys

import bmesh
import bpy
from mathutils import Euler, Vector, noise


ROOT = Path(__file__).resolve().parent
DISTRICTS = ROOT.parents[2] / "Production/Modeling/Geology"
sys.path.insert(0, str(DISTRICTS.parent / "Shared"))
from BlenderKit import Family, write_json

references = json.loads((DISTRICTS / "BlockoutReference/FieldReferences.json").read_text(encoding="utf-8-sig"))
report = {}


def smooth(lo, hi, value):
    t = max(0., min(1., (value-lo)/(hi-lo)))
    return t*t*(3.-2.*t)


def outer(points, index, t):
    a, b = points[index:index+2]
    before = points[max(0, index-1)]
    after = points[min(len(points)-1, index+2)]
    left = (b-before)/(b.x-before.x)
    right = (after-a)/(after.x-a.x)
    span = b.x-a.x
    direction = (6*t*t-6*t)*(a-b)/span+(3*t*t-4*t+1)*left+(3*t*t-2*t)*right
    return direction.normalized()


def coordinate_digest(mesh):
    import struct
    return hashlib.sha256(b"".join(struct.pack("<fff", *v.co) for v in mesh.vertices)).hexdigest()


def soften_ice(surface, lip, face):
    """Keep the measured positions and use one material-independent chart across the flowing ice wall."""
    mesh = surface.data
    original = coordinate_digest(mesh)
    uv = mesh.uv_layers["UVDetail"].uv
    normals = [corner.vector.copy() for corner in mesh.corner_normals]
    keys = [p.x for p in lip]
    neighbours = defaultdict(list)
    for polygon in mesh.polygons:
        for i in polygon.loop_indices:
            p = mesh.vertices[mesh.loops[i].vertex_index].co
            key = tuple(round(axis, 4) for axis in p)
            neighbours[key].append((i, normals[i], polygon.normal.copy(), math.sqrt(polygon.area)))
    largest_jump = 0.
    for polygon in mesh.polygons:
        for i in polygon.loop_indices:
            p = mesh.vertices[mesh.loops[i].vertex_index].co
            if face:
                ix = min(len(lip)-2, max(0, bisect_right(keys, p.x)-1))
                t = (p.x-lip[ix].x)/(lip[ix+1].x-lip[ix].x)
                along = outer(lip, ix, t)
                tangent_normal = Vector((-along.y, along.x, 0.)).normalized()
                if tangent_normal.dot(polygon.normal) < 0.:
                    tangent_normal.negate()
                # Broad, abraded flutes follow the front. The scanned normal supplies its fine ice grain.
                tall = .028*math.sin(3.5*p.x+.65*p.z)+.030*math.sin(1.19*p.z-.74*p.x)
                n = (tangent_normal+Vector((0., 0., tall))).normalized()
                # Continuous orientation avoids a flipped UV/tangent basis as a wall crosses 45 degrees.
                uv[i].vector = (-p.x/.48, p.z/.48)
            else:
                key = tuple(round(axis, 4) for axis in p)
                nearby = neighbours[key]
                n = sum((normal*area for _, normal, geom, area in nearby if geom.dot(polygon.normal)>.83), Vector()).normalized()
                uv[i].vector = (p.x/.48, p.y/.48)
            normals[i] = n
    mesh.normals_split_custom_set(normals)
    if face:
        for loops in neighbours.values():
            if len(loops)>1:
                first = normals[loops[0][0]]
                largest_jump = max(largest_jump, max(math.degrees(first.angle(normals[i], 0.)) for i, *_ in loops))
    assert coordinate_digest(mesh) == original
    evidence=dict(vertices=len(mesh.vertices), unchanged_vertex_coordinate_sha256=original)
    if face:
        evidence["maximum_shared_ice_corner_normal_difference_degrees"]=round(largest_jump,5)
    return evidence


def sphere(detail):
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=detail, radius=1.)
    bm.verts.ensure_lookup_table()
    points = [v.co.copy() for v in bm.verts]
    faces = [tuple(v.index for v in f.verts) for f in bm.faces]
    bm.free()
    return points, faces


SPHERES = {k:sphere(k) for k in (1, 2, 3)}


class Debris:
    def __init__(self, materials):
        self.coordinates, self.faces, self.slots = [], [], []
        self.materials = materials
        self.count = 0
        self.large = 0

    def add(self, rng, center, radii, rotation, kind, detail, dominant=0):
        raw, triangles = SPHERES[detail]
        seed = Vector([rng.uniform(-31.,31.) for _ in range(3)])
        transform = Euler(rotation).to_matrix()
        planes = [(Vector([rng.uniform(-1.,1.) for _ in range(3)]).normalized(), rng.uniform(.66,.94))
                  for _ in range(rng.randint(4,8))]
        pits = [Vector([rng.uniform(-1.,1.) for _ in range(3)]).normalized() for _ in range(4)]
        offset = len(self.coordinates)
        for u in raw:
            radius = min([1.] + [cut/projection for axis,cut in planes if (projection:=axis.dot(u))>cut])
            weather = noise.noise(seed + u*2.7)
            amplitude = .20 if kind=="clinker" else (.08 if kind=="ice" else .10)
            radius *= 1.+amplitude*weather
            if kind=="clinker":
                radius -= sum(.15*smooth(.87, .99, u.dot(pit)) for pit in pits)
            v = u*radius
            v.x += (.24 if kind=="clinker" else .11)*v.z
            v.y += .07*math.sin(v.z*2.1+seed.x)
            self.coordinates.append(tuple(center+transform@Vector([v[i]*radii[i] for i in range(3)])))
        for triangle in triangles:
            self.faces.append(tuple(offset+i for i in triangle))
            v = sum((raw[i] for i in triangle), Vector()).normalized()
            if len(self.materials)>1 and any(axis.dot(v)>.89 and cut<.81 for axis,cut in planes):
                self.slots.append(min(len(self.materials)-1,dominant+1))
            else:
                self.slots.append(dominant)
        self.count += 1
        self.large += max(radii)>.22

    def finish(self, kit, name, smooth_angle):
        return kit.mesh(name, self.coordinates, self.faces, self.materials, self.slots, smooth=smooth_angle)


def align_deposits(surface,body,face,line):
    """Run scan coordinates along the deposit while retaining the registered survey."""
    mesh=surface.data
    atlas=mesh.uv_layers['UVDetail'].uv
    ice=body=='Rime'
    slots={m.name:i for i,m in enumerate(mesh.materials)}
    crest=[Vector(p) for p in line['Lip']]
    foot=[Vector(p) for p in line['Junction']]
    keys=[p.x for p in crest]
    def at(row,x):
        i=max(0,min(len(keys)-2,bisect_right(keys,x)-1))
        return row[i].lerp(row[i+1],(x-keys[i])/(keys[i+1]-keys[i]))
    for poly in mesh.polygons:
        x,y,z=poly.center
        low,high=at(foot,x),at(crest,x)
        if face:
            depth=(z-low.z)/max(.25,high.z-low.z)
            seam=depth+.067*math.sin(x*.93)+.022*math.sin(x*3.11)
            if ice:
                gap=abs(math.sin(1.07*x+.59*z+.51*math.sin(1.8*x)))
                mat='DeepIce' if seam<.12 or gap<.047 else (
                    'AeratedIce' if seam>.81 or abs(seam-.594)<.022 or abs(seam-.349)<.013 else 'ShelfIce')
            else:
                mat='FreshClinker' if seam>.78 else 'ScoriaFracture' if seam<.24 else 'VesicularFlow'
            poly.material_index=slots[mat]
        elif not ice and y<high.y-.35:
            shear=y-high.y+.48*math.sin(.67*x)+.17*math.sin(1.97*x)
            fold=abs(math.sin(.94*shear+.41*math.cos(1.5*shear)))
            if fold<.145:poly.material_index=slots['RopeHighlight']
            elif y>high.y-1.02:poly.material_index=slots['FreshClinker']
        for i in poly.loop_indices:
            p=mesh.vertices[mesh.loops[i].vertex_index].co
            x,y,z=p
            # Continuous, gently meandering charts. Keep tangent handedness at material borders.
            if face:
                drift=.098*math.sin(.83*x)+.018*math.cos(3.45*x+.32*z)
                atlas[i].vector=(-x*.97,(z+drift)*(1.03 if ice else 1.35))
            else:
                drift=.32*math.sin(.59*x+.14*y)+.19*math.cos(.68*y-.35*x)
                cross=.21*math.cos(.52*y+.09*x)+.092*math.sin(.99*x)
                atlas[i].vector=((x+cross)*.74,(y+drift)*(.86 if ice else 1.04))


def polish_contacts(kit):
    names = ("Rime_FirstSampleFace", "Rime_MineExposure", "Cinder_FirstSampleFace", "Cinder_MineExposure")
    with bpy.data.libraries.load(str(DISTRICTS/"FieldExposures.blend")) as (source, target):
        target.objects = [name+" • terrain" for name in names]
        target.materials = list(source.materials)
    palette = {"FreshClinker":(.091,.081,.075), "ScoriaFracture":(.17,.11,.08), "VesicularFlow":(.095,.085,.085),
               "AeratedIce":(.62,.78,.82), "ShelfIce":(.32,.55,.66),"Firn":(.73,.805,.853)}
    for name, color in palette.items():
        kit.finishes[name] = dict(color=color, worn=color)
    for name in names:
        body = name.split("_")[0]
        kit.group(name+" surfaces")
        surface = bpy.data.objects[name+" • terrain"]
        kit.source.objects.link(surface)
        pieces = [surface]
        line = references[body]["layers"]["FirstSampleFace"]["evidence_lines_m"]
        lip = [Vector(p) for p in line["Lip"]]
        if body=="Rime":
            report[name] = soften_ice(surface, lip, name.endswith("FirstSampleFace"))
        else:
            report[name] = dict(vertices=len(surface.data.vertices),
                                unchanged_vertex_coordinate_sha256=coordinate_digest(surface.data))
        align_deposits(surface,body,name.endswith("FirstSampleFace"),line)
        assert coordinate_digest(surface.data)==report[name]['unchanged_vertex_coordinate_sha256']
        if name.endswith("MineExposure"):
            # Partly buried slabs break up the foot of the overhang in short fans.
            ice=body=='Rime'
            icefall=Debris(['Firn','AeratedIce','ShelfIce'] if ice else ['VesicularFlow','FreshClinker','ScoriaFracture'])
            rng=random.Random(668 if ice else 669)
            foot=[Vector(p) for p in line['Junction']]
            for j,(a,b) in enumerate(zip(foot,foot[1:])):
                if j in (2,7,12):continue
                for k in range(7+(j%4)*2):
                    q=a.lerp(b,rng.uniform(.06,.94))
                    r=rng.uniform(.08,.29) if k else rng.uniform(.31,.54)
                    q.y+=rng.uniform(.01,.38)
                    q.z+=.08*r
                    icefall.add(rng,q,(r*1.28,r*.91,r*(.52 if ice else .74)),
                        (rng.uniform(-.34,.42),rng.uniform(-.27,.27),rng.uniform(-2.5,2.5)),
                        'ice' if ice else 'clinker',2 if k<5 else 1,rng.choice((0,0,1)))
            pieces.append(icefall.finish(kit,body+' slope deposits',29 if ice else 41))
            report[name].update(individual_fragments=icefall.count,fragments_over_44cm_wide=icefall.large)
        if name.endswith("FirstSampleFace"):
            is_ice = body=="Rime"
            debris = Debris(["AeratedIce","ShelfIce"] if is_ice else ["FreshClinker","ScoriaFracture","VesicularFlow"])
            rng = random.Random(9532 if is_ice else 12825)
            # Clast fans follow separate spalled patches, with stretches of continuous visible contact in between.
            for _ in range(17 if is_ice else 39):
                along = rng.uniform(lip[0].x+.3, lip[-1].x-.3)
                footprint = rng.uniform(.15,.60) if is_ice else rng.uniform(.22,.84)
                for _ in range(rng.randint(4,13) if is_ice else rng.randint(8,26)):
                    x = max(lip[0].x+.02,min(lip[-1].x-.02,rng.gauss(along,footprint)))
                    ix = max(0,min(len(lip)-2,bisect_right([p.x for p in lip],x)-1))
                    t = (x-lip[ix].x)/(lip[ix+1].x-lip[ix].x)
                    p = lip[ix].lerp(lip[ix+1],t)
                    size = rng.lognormvariate(-2.50 if is_ice else -2.52,.68)
                    size = min(.27 if is_ice else .31,max(.022,size))
                    if is_ice:
                        p.y -= abs(rng.gauss(.12,.18))
                        p.z += rng.uniform(-.022,.017)
                        scale = (size*1.45,size*.83,size*rng.uniform(.13,.29))
                    else:
                        p.y -= abs(rng.gauss(.16,.24))-.055
                        p.z += .035-size*rng.uniform(.20,.54)
                        scale = (size*rng.uniform(.8,1.65),size*rng.uniform(.49,1.),size*rng.uniform(.42,1.10))
                    rotation = (rng.uniform(-.48,.48),rng.uniform(-.6,.6),rng.uniform(0.,math.tau))
                    debris.add(rng,p,scale,rotation,"ice" if is_ice else "clinker", 3 if size>.11 else 2,
                               0 if is_ice or rng.random()<.78 else rng.randrange(1,3))
            pieces.append(debris.finish(kit,body+" spalls", 26 if is_ice else 41))
            report[name].update(individual_fragments=debris.count, fragments_over_44cm_wide=debris.large)
        kit.export(name, pieces)


def quarry(kit):
    """A quarried basalt spur, with projecting joints over talus fans and eroded shoulders beyond the face."""
    kit.group("Eroded basalt quarry")
    mats = ["BasaltStone","OxideStone","GneissStone","QuarryFines"]
    for name,color in zip(mats,[(.14,.13,.12),(.25,.18,.13),(.20,.19,.17),(.63,.50,.37)]):
        kit.material(name,color,.88,tile=None)
    rng = random.Random(843102)

    def surface(x, y):
        # The mapped workbench is at (-3, 13) in the colonnade pivot. Its apron and approaches are kept at grade.
        local = max(0.,1.-abs(x/28.)**2)
        front = 4.8+1.45*math.sin(.21*x)+.81*math.cos(.54*x)
        ridge = (4.20+1.50*math.sin(.19*x+.4)+.75*math.sin(.46*x)-.55*math.cos(.96*x))*local
        wall = ridge*math.exp(-((y-front+3.1)/5.7)**2)
        toe = max(0.,1.-max(0.,y-front+1.)/(6.8+1.3*math.sin(.41*x)))
        wall *= toe*toe
        back = smooth(-1.,16.,-y)
        roll = 8.2+4.4*math.sin(.061*x+.6)+3.1*math.cos(.099*x-.06*y)
        wadi = math.exp(-((x-9.+.24*y)/11.)**2)
        hill = back*(roll+2.0*math.sin(.18*x+.19*y)-6.2*wadi)*math.exp(-((y+37.)/38.)**2)
        coarse = noise.fractal(Vector((x*.095,y*.095,4.2)),1.,2.,4)
        outcrop = (wall+hill)*(.88+.25*coarse)
        bedding=.28*math.sin(2.45*outcrop+.41*math.sin(.19*x))*smooth(.8,2.3,outcrop)
        quarry_east=21.-y
        quarry_north=x-4.5
        apron=smooth(12.5,17.5,quarry_east) + smooth(18.,26.,abs(quarry_north))
        apron=min(1.,apron)*smooth(4.25,6.6,math.hypot(x+3.,y-13.))
        return -1.12+.88*apron+apron*(outcrop+bedding)*min(1.,max(0.,(80.-abs(x))/13.))*smooth(-89.,-73.,y)

    def blender(x,y,z):
        # WorldKits attach in the site frame: across the face is north and increasing depth runs west.
        return (-y,-x,z)

    def jitter_grid(low,high,fine_min,fine_max,dense,coarse):
        grid=[float(low)]
        while grid[-1]<high:
            v=grid[-1]
            inc = dense+(coarse-dense)*smooth(0.,17.,max(fine_min-v,v-fine_max,0.))
            grid.append(min(high,v+inc))
        return grid

    xs=jitter_grid(-82.,82.,-24.,24.,.74,2.25)
    ys=jitter_grid(-91.,16.,-13.,12.,.63,2.30)
    vertices, faces, materials=[],[],[]
    for i,x in enumerate(xs):
        for j,y in enumerate(ys):
            xx=x+rng.uniform(-.17,.17) if 0<i<len(xs)-1 else x
            yy=y+rng.uniform(-.15,.15) if 0<j<len(ys)-1 else y
            h=surface(xx,yy)
            vertices.append(blender(xx,yy,h))
            if i and j:
                k=len(vertices)-1
                a,b,c,d=k-len(ys)-1,k-len(ys),k,k-1
                faces.extend(((a,b,d),(b,c,d)) if (i+j)%2 else ((a,b,c),(a,c,d)))
                pigment=noise.noise(Vector((xx*.12,yy*.18,h*.45)))
                toe_height=.94+.38*math.sin(xx*.52+yy*.19)+.32*pigment
                slot=3 if yy>1. and h<toe_height else (2 if pigment>-.24 else 0)
                materials.extend((slot,slot))
    earth=kit.mesh("Talus fans and recessed quarry shoulders",vertices,faces,mats,materials,smooth=53)
    # Vestigial column bundles project through the face at natural joints. Individual fracture collars are staggered.
    vs,fs,slots=[],[],[]
    seeds=[]
    for j in range(6):
        for i in range(54):
            x=(i-26.5)*.795+(j%2)*.35+rng.uniform(-.15,.15)
            y=3.7-j*.74+.82*math.sin(x*.28)+.34*math.sin(x*.7)+rng.uniform(-.15,.15)
            seeds.append((x,y,j))
    def clip(cell,mid,n):
        out=[]
        for a,b in zip(cell,cell[1:]+cell[:1]):
            da=(a[0]-mid[0])*n[0]+(a[1]-mid[1])*n[1]
            db=(b[0]-mid[0])*n[0]+(b[1]-mid[1])*n[1]
            if da<=0:out.append(a)
            if (da<=0)!=(db<=0):
                f=da/(da-db)
                out.append((a[0]+f*(b[0]-a[0]),a[1]+f*(b[1]-a[1])))
        return out
    for x,y,row in seeds:
        gully=abs(math.sin(x*.32+.8*math.sin(x*.21)))
        if gully<.28 or rng.random()<.09:
            continue
        cell=[(x-1.,y-1.),(x+1.,y-1.),(x+1.,y+1.),(x-1.,y+1.)]
        for xx,yy,_ in seeds:
            dx,dy=xx-x,yy-y
            if .0001<dx*dx+dy*dy<3.:
                cell=clip(cell,((x+xx)/2,(y+yy)/2),(dx,dy))
        heights=[surface(a,b) for a,b in cell]
        base=min(heights)-.75
        high=surface(x,y)+(.26+1.35*gully+.19*row+.56*math.sin(.56*x+.52*row))*rng.uniform(.57,1.28)
        tilt=(.13*math.sin(x*.18)+rng.uniform(-.05,.05),.10*math.sin(x*.24+.95))
        slope=(rng.uniform(-.31,.31),rng.uniform(-.27,.27))
        breaks=[rng.uniform(.01,.13) if rng.random()<.39 else 0. for _ in cell]
        cut=rng.uniform(.23,.66)
        # The exposed ridge, slide apron and partly buried western spur share
        # their original bed. Keep the mapped survey route below free of debris.
        slump=smooth(.23,.86,math.sin(.27*x-.45*y))*(1.-smooth(1.,5.,row))
        burial=smooth(.2,.84,math.cos(.35*x+.31*y))*(1.-slump)
        floor=surface(x,y)
        high=floor+(high-floor)*(1.-.55*slump-.69*burial)
        tilt=(tilt[0]+.28*slump*math.cos(1.2*x),tilt[1]+.32*slump)
        breaks=[b*(1.+1.2*slump) for b in breaks]
        start=len(vs);n=len(cell)
        rings=[(0.,.98),(cut-.022,.98),(cut,.915),(cut+.024,.96),(.89,.97),(.956,.915),(1.,.76)]
        for t,scale in rings:
            for k,(a,b) in enumerate(cell):
                h=base+(high-base)*t
                if t>.88:
                    lift=slope[0]*(a-x)+slope[1]*(b-y)-breaks[k]
                    h+=max(-.081*(high-base),lift)*smooth(.88,1.,t)
                size=scale-(breaks[k]*.69 if t>.95 else 0.)
                if .1<t<.82:
                    h+=.052*math.sin(.71*x+3.7*a-2.9*b)
                    size-=.047*slump
                vs.append(blender(x+(a-x)*size+tilt[0]*(h-base),y+(b-y)*size+tilt[1]*(h-base),h))
        for l in range(len(rings)-1):
            for k in range(n):
                a=start+n*l+k;b=start+n*l+(k+1)%n
                fs.append((a,a+n,b+n,b))
                slots.append(2 if l>=4 and rng.random()<.22 else 0)
        apex=len(vs)
        vs.append(blender(x+tilt[0]*(high-base),y+tilt[1]*(high-base),high+rng.uniform(-.045,.03)))
        for k in range(n):
            a=start+n*(len(rings)-1)+k;b=start+n*(len(rings)-1)+(k+1)%n
            fs.append((a,apex,b));slots.append(2)
    bed=kit.mesh("Jointed basalt spurs",vs,fs,mats,slots,smooth=36)
    fan=Debris(["BasaltStone","GneissStone","QuarryFines"])
    for _ in range(102):
        x=rng.uniform(-29.,30.); y=rng.uniform(1.1,12.5)
        zone=rng.uniform(.65,2.9)
        for _ in range(rng.randint(11,36)):
            xx=rng.gauss(x,zone);yy=rng.gauss(y,zone*.78)
            if (xx+3.)**2+(yy-13.)**2<4.25**2 or yy>13.:continue
            r=min(.75,max(.025,rng.lognormvariate(-2.67+.85*(1.-smooth(3.,12.,yy)),.83)))
            ground=surface(xx,yy)
            if ground<-.06:continue
            scale=(r*rng.uniform(.83,1.53),r*rng.uniform(.53,1.),r*rng.uniform(.36,.94))
            fan.add(rng,Vector(blender(xx,yy,ground+.20*scale[2])),scale,
                    (rng.uniform(-.51,.51),rng.uniform(-.42,.42),rng.uniform(0.,math.tau)),
                    "basalt",3 if r>.30 else (2 if r>.065 else 1),rng.choice((0,0,0,2)))
    for _ in range(100):
        source_x=rng.uniform(-65.,62.)
        source_y=rng.uniform(-64.,-4.5)
        for _ in range(rng.randint(3,11)):
            x=rng.gauss(source_x,2.95);y=rng.gauss(source_y,2.15)
            h=surface(x,y)
            if h<1.4:continue
            r=min(2.45,max(.26,rng.lognormvariate(-.47,.62)))
            fan.add(rng,Vector(blender(x,y,h-r*.18)),(1.4*r,.91*r,.54*r),
                    (rng.uniform(-.22,.22),rng.uniform(-.56,.30),rng.uniform(-.34,.34)),
                    "basalt",2,0)
    # Fine chips spread farther across the original yard grade than full-size fallen columns.
    # Keep the sampled rock, workbench and street clear for boots and instruments.
    for _ in range(64):
        sx=rng.uniform(-28.,24.);sy=rng.uniform(4.8,15.)
        for _ in range(rng.randint(12,28)):
            x=rng.gauss(sx,1.16);y=rng.gauss(sy,.75)
            if math.hypot(x+3.,y-13.)<4.35 or y>15.3:continue
            r=min(.14,max(.023,rng.lognormvariate(-3.11,.61)))
            h=max(-.006,surface(x,y))
            fan.add(rng,Vector(blender(x,y,h-.14*r)),(1.32*r,.82*r,rng.uniform(.40,.77)*r),
                    (rng.uniform(-.3,.3),rng.uniform(-.25,.29),rng.uniform(0.,math.tau)),
                    "basalt",2 if r>.055 else 1,rng.choice((0,0,1,2)))
    debris=fan.finish(kit,"Angular fall blocks, scree and gravel",40)
    kit.export("BasaltColonnade",[earth,bed,debris])
    family=ROOT.parent/"WorldKits"
    origin=kit.root/"BasaltColonnade.fbx"
    alternate=(family if kit.root==ROOT else ROOT)/origin.name
    selection=next((arg.split("=",1)[1].split(",") for arg in sys.argv if arg.startswith("--export-only=")),None)
    wrote_fbx="--previews-only" not in sys.argv and (selection is None or "BasaltColonnade" in selection)
    if wrote_fbx and origin.is_file() and (not alternate.exists() or not alternate.samefile(origin)):
        temporary=alternate.with_suffix(".fbx.link")
        if temporary.exists():temporary.unlink()
        os.link(origin,temporary)
        os.replace(temporary,alternate)
    manifest=family/"Components.json"
    components=json.loads(manifest.read_text())
    components["BasaltColonnade"]=kit.exports["BasaltColonnade"]
    write_json(manifest,components)
    report["BasaltColonnade"]=dict(individual_fragments=fan.count,fragments_over_44cm_wide=fan.large,
        quarry_margin_vertices=len(vertices),bedrock_ridge_vertices=len(vs),protected_core_radius_m=4.25,
        triangles=kit.exports["BasaltColonnade"]["triangles"])


def quarry_crowns(kit):
    """Spall the outside shoulders of natural columns; keep the bore, hewn faces and basal outlines exact."""
    group=kit.group("Natural quarry shoulders")
    with bpy.data.libraries.load(str(ROOT.parent/"Quarry04/QuarryBasalt.blend")) as (_,objects):
        objects.objects=["QuarryBasalt","SOCKET_CoreSite","SOCKET_SampleFace_West"]
    for obj in objects.objects:
        group.objects.link(obj)
    rock=bpy.data.objects["QuarryBasalt"]
    mesh=rock.data
    before=[v.co.copy() for v in mesh.vertices]
    parents=list(range(len(before)))
    def root(i):
        while parents[i]!=i:
            parents[i]=parents[parents[i]]
            i=parents[i]
        return i
    for poly in mesh.polygons:
        indexes=poly.vertices
        first=root(indexes[0])
        for v in indexes[1:]:
            parents[root(v)]=first
    pieces=defaultdict(list)
    for i in range(len(before)):
        pieces[root(i)].append(i)
    by_material=defaultdict(set)
    sawn=set()
    for poly in mesh.polygons:
        idx=poly.vertices[0]
        name=mesh.materials[poly.material_index].name
        by_material[root(idx)].add(name)
        if name=="Basalt_Sawn":
            sawn.update(poly.vertices)
    changed=0
    max_recession=0.
    for number,(key,indices) in enumerate(pieces.items()):
        if "Basalt_Cap" not in by_material[key] or "Basalt_Sawn" in by_material[key]:
            continue
        z_max=max(before[i].z for i in indices)
        z_min=min(before[i].z for i in indices)
        high=[before[i] for i in indices if before[i].z>z_max-.18]
        if len(high)<3 or z_max-z_min<.72:
            continue
        cx=sum(p.x for p in high)/len(high);cy=sum(p.y for p in high)/len(high)
        if math.hypot(cx-.311887,cy-.094274)<.78:
            continue
        rng=random.Random(4731+number)
        angle=rng.uniform(0.,math.tau)
        dx,dy=math.cos(angle),math.sin(angle)
        ext=max((p.x-cx)*dx+(p.y-cy)*dy for p in high)
        if ext<.10:
            continue
        for i in indices:
            p=before[i]
            crown=smooth(z_max-.27,z_max-.035,p.z)
            wedge=smooth(.35,.94,((p.x-cx)*dx+(p.y-cy)*dy)/ext)
            weight=crown*wedge
            if weight<=0.:
                continue
            delta=Vector((-.041*dx,-.041*dy,-.033))*(weight*(.92+.08*math.sin(14*p.x-7*p.y)))
            mesh.vertices[i].co=p+delta
            max_recession=max(max_recession,delta.length)
            changed+=1
    assert changed>0 and all((before[i]-mesh.vertices[i].co).length==0 for i in sawn)
    basal=[i for i,p in enumerate(before) if p.z<0.]
    assert all((before[i]-mesh.vertices[i].co).length==0 for i in basal)
    mesh.update()
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects.objects:obj.select_set(True)
    bpy.context.view_layer.objects.active=rock
    bpy.ops.export_scene.fbx(filepath=str(ROOT/"QuarryBasalt.fbx"), use_selection=True,
       object_types={"MESH","EMPTY"},axis_forward="-Y",axis_up="Z",apply_unit_scale=True,
       mesh_smooth_type="FACE",use_triangles=True,use_tspace=True,colors_type="SRGB",bake_anim=False,
       add_leaf_bones=False,path_mode="RELATIVE")
    report["QuarryBasalt"]=dict(natural_shoulder_vertices_changed=changed,maximum_shoulder_recession_m=max_recession,
         sawn_vertices_unchanged=len(sawn),basal_vertices_unchanged=len(basal),vertices=len(before))


if __name__=="__main__":
    kit=Family(ROOT)
    if "--contacts-only" in sys.argv:
        report.update(json.loads((ROOT/"LandformMeasurements.json").read_text()))
        polish_contacts(kit)
    elif "--crowns-only" in sys.argv:
        report.update(json.loads((ROOT/"LandformMeasurements.json").read_text()))
    elif "--ridge-only" in sys.argv:
        report.update(json.loads((ROOT/"LandformMeasurements.json").read_text()))
        quarry(kit)
    else:
        polish_contacts(kit)
        quarry(kit)
    if "--ridge-only" not in sys.argv and "--contacts-only" not in sys.argv:
        quarry_crowns(kit)
    write_json(ROOT/"LandformMeasurements.json",report)
