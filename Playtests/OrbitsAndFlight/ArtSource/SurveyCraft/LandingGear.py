"""Four articulated landing units built in the airframe drawing's metre frame."""
import json
import math
from pathlib import Path
from mathutils import Vector

DRAWING = json.loads(Path(__file__).with_name("Geometry.json").read_text(encoding="utf8"))
GEAR = DRAWING["landingGear"]
Z = Vector((0., 0., 1.))
PAINT = "M_Gear_Enamel"
STEEL = "M_Cockpit_FrameMatte"
ALLOY = "M_Metal_Bare"
CHROME = "M_Metal_Polished"
RUBBER = "M_Shoe_Rubber"
HEAT = "M_Engine_Heat"

def stations():
    for index, (trunnion_x, shoe_x) in enumerate(zip(DRAWING["gearX"], (GEAR["aftPadX"], GEAR["nosePadX"]))):
        for side, side_name in ((1., "Port"), (-1., "Starboard")):
            name = ("Aft" if index == 0 else "Nose") + side_name
            pivot = Vector((trunnion_x, side*(GEAR["frontPivotY"] if index else DRAWING["gearY"]), GEAR["trunnionZ"]))
            ankle = Vector((shoe_x, side*(GEAR["frontPadY"] if index else GEAR["padY"]), GEAR["ankleZ"]))
            yield name, pivot, ankle

def round_pad(kit, lower, ankle):
    radius = GEAR["padRadius"]
    ground = GEAR["toePlane"]
    axis = Vector((ankle.x, ankle.y, 0.))
    def disc(label, z, rt, h, rb, finish):
        lower.append(kit.tube(label, axis+Z*z, axis+Z*(z+h), rb, finish, end_radius=rt, sides=64))
    disc("Replaceable rubber sole",ground,radius-.005,.037,radius-.013,RUBBER)
    disc("Forged circular landing pad",ground+.036,radius,.042,radius,ALLOY)
    disc("Pad crown",ground+.078,.240,.043,radius-.012,PAINT)
    disc("Ankle pedestal",ground+.119,.170,.060,.235,STEEL)
    lower.append(kit.ring("Sole bead",axis+Z*(ground+.032),Z,radius-.005,.004,STEEL,64))
    lower.append(kit.ring("Swaged shoe edge",axis+Z*(ground+.069),Z,radius-.005,.005,ALLOY,64))
    for n in range(16):
        angle = n*math.tau/16.
        v = Vector((math.cos(angle),math.sin(angle),0.))
        cross = Vector((-v.y,v.x,0.))
        lug = axis+v*(radius-.038)+Z*(ground+.083)
        lower.append(kit.tube("Captive shoe stud",lug,lug+Z*.009,.013,STEEL,sides=6))
        if n%2==0:
            a=axis+v*.167+Z*(ground+.169)
            b=axis+v*(radius-.055)+Z*(ground+.084)
            vertices=[a-cross*.010,a+cross*.010,b+cross*.010,b-cross*.010,
                      Vector((a.x,a.y,ground+.101))-cross*.010,Vector((a.x,a.y,ground+.101))+cross*.010]
            faces=[(0,3,2,1),(0,4,3),(1,2,5),(5,2,3,4),(0,1,5,4)]
            lower.append(kit.mesh("Pressed radial load rib",vertices,faces,[ALLOY],wear=.45))
        else:
            for off in (-.026,0.,.026):
                u=axis+v*(radius-.105)+cross*off+Z*(ground+.102)
                lower.append(kit.beam("Drainage channel",u-v*.031,u+v*.031,.009,.004,STEEL,.002))

def build_leg(kit, pivot, ankle, separate_pad=False):
    upper, lower = [], []
    delta = ankle-pivot
    length = delta.length
    axis = delta.normalized()
    transverse=axis.cross(Z).normalized()
    radial=transverse.cross(axis).normalized()
    def at(t,lat=0.,back=0.):
        return pivot+delta*t+transverse*lat+radial*back
    def ram(parts,label,t0,t1,r0,r1,finish,lat=0.,back=0.):
        parts.append(kit.tube(label,at(t0,lat,back),at(t1,lat,back),r0,finish,end_radius=r1,sides=40))
    def collar(parts,label,t,radius,wall,finish):
        parts.append(kit.ring(label,at(t),axis,radius,wall,finish,48))
    def pin(parts,label,centre,halfwidth,radius):
        parts.append(kit.tube(label,centre-transverse*halfwidth,centre+transverse*halfwidth,radius,ALLOY,sides=32))
        for sign in (-1.,1.):
            a=centre+transverse*(sign*halfwidth)
            parts.append(kit.tube("Hardened trunnion nut",a,a+transverse*(sign*.014),radius*.75,STEEL,sides=6))
    pin(upper,"Upper splay trunnion",pivot,.225,.100)
    ram(upper,"Flared upper forging",.0,.15,.183,.159,PAINT)
    ram(upper,"Stationary polished ram",.135,.755,.113,.111,CHROME)
    collar(upper,"Cylinder base ring",.153,.147,.017,ALLOY)
    for sign in (-1.,1.):
        bush=at(.12,sign*.151)
        upper.append(kit.beam("Trunnion clevis",pivot+transverse*(sign*.158),bush,.095,.067,PAINT,.015))
        p=at(.39,sign*.143,.02);q=at(.19,sign*.145,.14)
        upper.append(kit.beam("Upper torque link",p,q,.060,.031,ALLOY,.010))
        pin(upper,"Scissors fulcrum",q,.033,.031)
        hinge=at(.24,sign*.125,-.11)
        upper.append(kit.tube("Auxiliary cylinder",hinge,at(.55,sign*.125,-.145),.029,HEAT,end_radius=.030,sides=18))
        upper.append(kit.tube("Auxiliary piston",at(.54,sign*.125,-.145),at(.70,sign*.128,-.15),.018,CHROME,sides=20))
    # A pinned drag stay transfers fore-aft loads into the second bulkhead lug.
    # Its offset from the main oleo leaves the fork and sliding gland visible in profile.
    inner=Vector((-math.copysign(.12,delta.x),-math.copysign(.12,pivot.y),-.16))
    stay_root=pivot+inner;stay_end=at(.73,0.,.04)
    stay_axis=(stay_end-stay_root).normalized()
    upper.append(kit.tube("Drag-stay trunnion",stay_root-transverse*.14,stay_root+transverse*.14,.083,STEEL,sides=24))
    upper.append(kit.tube("Drag-stay barrel",stay_root,stay_root.lerp(stay_end,.60),.087,PAINT,end_radius=.074,sides=28))
    upper.append(kit.tube("Drag-stay piston",stay_root.lerp(stay_end,.57),stay_end,.045,CHROME,sides=24))
    for f in (.14,.51,.595):
        upper.append(kit.ring("Drag-stay gland ring",stay_root.lerp(stay_end,f),stay_axis,.083,.013,ALLOY,32))
    upper.append(kit.tube("Drag-stay knuckle",stay_end-transverse*.124,stay_end+transverse*.124,.064,ALLOY,sides=24))
    ram(lower,"Gland sleeve",.49,.535,.151,.16,ALLOY)
    ram(lower,"Main oleo barrel",.535,.865,.160,.145,PAINT)
    ram(lower,"Axle end taper",.865,.968,.144,.080,ALLOY)
    ram(lower,"Barrel wiper",.478,.495,.126,.145,RUBBER)
    collar(lower,"Dust lip",.480,.126,.004,RUBBER)
    for t,r in ((.606,.157),(.785,.149)):
        ram(lower,"Cylinder restraint band",t-.007,t+.007,r+.004,r+.003,STEEL)
        for s in (-1,1):
            p=at(t,s*r)
            lower.append(kit.tube("Split clamp stud",p,p+transverse*(s*.012),.012,ALLOY,sides=6))
    for t,r in ((.528,.16),(.57,.161),(.81,.15),(.865,.145)):
        collar(lower,"Rolled barrel hoop",t,r,.009,ALLOY)
    for sign in (-1.,1.):
        start=at(.915,sign*.093);end=ankle+transverse*(sign*.097)
        lower.append(kit.beam("Ankle fork cheek",start,end,.099,.052,PAINT,.014))
        a=at(.67,sign*.142,-.149);b=at(.84,sign*.142,-.15)
        lower.append(kit.tube("Rebound gaiter core",a,b,.031,RUBBER,sides=20))
        for j in range(11):
            p=a.lerp(b,j/10.)
            lower.append(kit.ring("Rebound gaiter convolution",p,b-a,.032,.0054,RUBBER,20))
        for t in (.585,.788):
            point=at(t,sign*.130,.082)
            lower.append(kit.tube("Guard plate lock screw",point,point+transverse*sign*.016,.012,ALLOY,sides=8))
    pin(lower,"Foot pitch bearing",ankle,.158,.073)
    pad=[]
    round_pad(kit,pad,ankle)
    if separate_pad:return upper,lower,pad
    lower.extend(pad)
    return upper, lower

def stroke_hulls(pivot, ankle):
    axis=(ankle-pivot).normalized()
    cross=axis.cross(Z).normalized()
    normal=axis.cross(cross).normalized()
    strut=[]
    for t,r in ((.12,.173),(.78,.16),(1.,.13)):
        center=pivot.lerp(ankle,t)
        for j in range(12):
            a=math.tau*j/12
            strut.append(center+r*(cross*math.cos(a)+normal*math.sin(a)))
    shoe=[]
    for z,r in ((GEAR["toePlane"],GEAR["padRadius"]-.016),(GEAR["toePlane"]+.081,GEAR["padRadius"]),(GEAR["toePlane"]+.145,.202)):
        for j in range(16):
            a=math.tau*j/16
            shoe.append((ankle.x+r*math.cos(a),ankle.y+r*math.sin(a),z))
    return strut,shoe

