"""Pressure-compartment fittings in metres, laid out on the port equipment wall and its two overhead rails."""
import math
from mathutils import Vector

IVORY="M_Cabin_ServiceEnamel"
CLOTH="M_FieldBag_Canvas"
QUILT="M_Cabin_Quilting"
METAL="M_Metal_Bare"
DARK="M_Cockpit_FrameMatte"
WEB="M_Shoe_Rubber"
LENS="M_Lamp_Lens"
BRONZE="M_Deck_Burnished"
TREAD="M_Cabin_DeckTread"
DECK_SKIN="M_Cabin_FloorPlate"
CAST="M_Cabin_Structure"


def build(k,parts,deck):
    for name,color,rough,metal in ((IVORY,(.46,.37,.27),.55,.17),(CLOTH,(.17,.135,.075),.88,0.),
                                    (QUILT,(.39,.32,.24),.86,0.),(BRONZE,(.17,.108,.054),.49,.53),
                                    (TREAD,(.038,.035,.029),.73,.12),(DECK_SKIN,(.11,.099,.078),.58,.42),(CAST,(.085,.077,.062),.58,.29),
                                    ("M_Cabin_Enamel",(.48,.365,.247),.57,.18)):
        k.material(name,color,rough,metal=metal,tile=None)
    add=parts.append
    def box(label,center,size,mat,bevel=.007):
        add(k.box(label,center,size,mat,bevel))
    def tube(label,a,b,r,mat,sides=12):
        add(k.tube(label,a,b,r,mat,sides=sides))
    def pipe(label,points,r,mat,sides=12):
        for a,b in zip(points,points[1:]):tube(label,a,b,r,mat,sides)
    def buckle(x,y,z,w,h,mat=METAL):
        path=[(x-w/2,y,z-h/2),(x+w/2,y,z-h/2),(x+w/2,y,z+h/2),(x-w/2,y,z+h/2),(x-w/2,y,z-h/2)]
        pipe("Buckle frame",path,.005,mat,10)
        tube("Buckle roller",path[2],path[3],.008,mat)
    def fixture(x,y,z):
        tube("Flush captive fastener",(x,y,z),(x,y-.004,z),.010,BRONZE,12)
        box("Fastener slot",(x,y-.006,z),(.012,.002,.0019),DARK,.0004)
    # The port service plinth carries the weight of all three specimen bags.
    box("Specimen cradle plinth",(.707,1.034,.237),(2.58,.245,.70),IVORY,.032)
    box("Locker recessed seal",(.29,.905,.228),(1.40,.020,.43),DARK,.018)
    box("Rounded locker door",(.29,.890,.228),(1.37,.021,.404),IVORY,.016)
    for x in (-.16,.74):
        box("Overcentre catch base",(x,.871,.33),(.053,.027,.09),METAL)
        tube("Catch hinge",(x-.029,.85,.35),(x+.029,.85,.35),.008,BRONZE)
        box("Sprung catch lever",(x,.842,.294),(.023,.016,.087),METAL,.005)
    box("Vent gasket",(1.55,.904,.235),(.65,.025,.445),WEB,.020)
    box("Vent recess",(1.55,.888,.235),(.605,.026,.405),DARK,.020)
    for j in range(7):
        blade=k.box("Pressed ventilation louvre",(1.55,.865,.083+j*.049),(.54,.040,.019),BRONZE,.006)
        blade.rotation_euler.x=-.34;add(blade)
    for x in (-.335,.913,1.267,1.833):
        for z in (.057,.407):fixture(x,.875,z)
    box("Aft service panel perimeter seal",(-.795,.30,.67),(.044,.78,1.17),WEB,.025)
    box("Removable aft service cover",(-.765,.30,.67),(.036,.745,1.126),IVORY,.025)
    for y in (-.015,.615):
        for z in (.25,1.08):
            tube("Service cover dog pivot",(-.752,y,z),(-.724,y,z),.020,BRONZE)
            box("Cast service cover dog",(-.716,y,z-.025),(.024,.017,.068),METAL,.006)
    # Soft bags bulge between real boundaries; the closure flap and webbing follow that bulge.
    for index,cx in enumerate((-.126,.688,1.502)):
        w=(.336,.321,.342)[index]
        fullness=(.068,.039,.084)[index]
        fall=(.005,.083,.026)[index]
        skew=(-.022,.031,-.013)[index]
        cxstrap=cx+(.012,-.038,.043)[index]
        def settle(x,y,z):
            u=(x-cx)/w
            t=min(1.,max(0.,(z-.611)/.67))
            return x+skew*t*t,y,z-t*(fall+u*skew*.57+.018*t*(1.-u*u))
        def front(x,z):
            u=(x-cx)/w;v=(z-.61)/.66
            bulge=max(0.,1.-u*u)*max(0.,math.sin(math.pi*v))
            fold=.013*math.sin(11.*u+5.*v+index)*math.exp(-((v-.18-.11*u)/.21)**2)
            indent=.012*math.exp(-((x-cxstrap)/.063)**2)
            return .821-fullness*bulge+.006*math.sin(u*9.+v*15.+index)+fold+indent
        def row(z,ww,inflate):
            profile=[(-1.,.12),(-.96,.51),(-.82,.86),(-.51,1.0),(0.,1.0),(.52,1.),(.82,.86),(.96,.51),(1.,.12),
                     (.98,-.78),(.83,-1.),(-.85,-1.),(-.98,-.75)]
            return [settle(cx+u*ww,.92+(.92-front(cx+u*ww,z))*-v*inflate,z) for u,v in profile]
        bag=[row(z,ww,bulge) for z,ww,bulge in ((.603,w*.84,.69),(.628,w*.98,.91),(.70,w,1.),
                   (.794,w,1.),(.866,w*.987,1.),(.96,w,1.),(1.075,w*.995,1.),
                   (1.19,w*.97,1.),(1.26,w*.91,.94),(1.286,w*.78,.79))]
        add(k.loft("Soft specimen carrier",bag,[CLOTH],smooth=56))
        # Folded front and narrow stitched edge, with straps through a separate metal roller.
        flap=[]
        for z,ww in ((1.29,w*.79),(1.258,w*.94),(1.205,w*.97),(1.085,w*.91),(1.066,w*.84)):
            flap.append([settle(cx+u*ww,front(cx+u*ww,z)-.014,z+.011*u*u) for u in (-1.,-.66,-.33,0.,.33,.66,1.)])
        verts=[v for line in flap for v in line]
        faces=[(j*7+i,(j+1)*7+i,(j+1)*7+i+1,j*7+i+1) for j in range(4) for i in range(6)]
        add(k.mesh("Canvas turnback closure flap",verts,faces,[CLOTH],smooth=55))
        pipe("Bound flap hem",flap[-1],.005,QUILT)
        for sgn in (-1.,1.):
            # Both welts follow the actual loft through the rolled corners.
            side_seam=[r[2 if sgn<0 else 6] for r in bag]
            pipe("Raised side welt",side_seam,.0042,CLOTH,8)
            for i in range(8):
                z=.665+i*.048
                x=cx+sgn*w*.745
                tube("Carrier seam bar tack",settle(x,front(x,z)+.010,z),settle(x,front(x,z+.015)+.010,z+.015),.0017,QUILT,6)
        # A return under the top flap makes the carry handle lie against the bag at both ends.
        pipe("Canvas carry loop",[settle(cx+x,y,z) for x,y,z in (
            (-.095,.889,1.271),(-.075,.902,1.313),(-.035,.915,1.325),
            (.043,.915,1.322),(.078,.904,1.310),(.092,.891,1.273))],.009,WEB,12)
        box("Carrier cradle base",(cx,.968,.595),(.759,.323,.040),METAL,.013)
        for side in (-1.,1.):
            box("Folded cradle ear",(cx+side*.365,.871,.685),(.025,.173,.182),METAL,.010)
        rows=[]
        for z in (.610,.69,.76,.823,.89,.96,1.03,1.10,1.19,1.265,1.287):
            a,b=[Vector(settle(x,front(x,z)-.029,z)) for x in (cxstrap-.027,cxstrap+.027)]
            thickness=Vector((0.,.004,0.))
            rows.append([a,b,b+thickness,a+thickness])
        add(k.loft("Carrier restraining web",rows,[WEB],smooth=45))
        bx,by,bz=settle(cxstrap,front(cxstrap,1.034)-.037,1.034)
        buckle(bx,by,bz,.072,.055)
        tube("Cam spindle",(bx-.036,by-.002,bz),(bx+.036,by-.002,bz),.005,BRONZE)
        box("Cam release tang",(bx,by-.007,bz+.001),(.030,.008,.027),BRONZE,.003)
    for x in (-.78,.22,1.40,2.30,3.05):
        for side in (-1,1):
            if side<0 and .30<x<1.40:continue
            path=[(x,side*1.129,deck+.03),(x,side*1.129,1.38),(x,side*1.111,1.54),
                  (x,side*1.045,1.65),(x,side*.90,1.703),(x,side*.72,1.707)]
            for a,b in zip(path,path[1:]):add(k.beam("Formed pressure ring",a,b,.053,.030,IVORY,.007))
    for side in (-1.,1.):
        bays=[(-.74,.20),(1.45,2.25),(2.34,3.03)] if side<0 else [(-.74,.20),(.25,1.36),(1.45,2.25),(2.34,3.03)]
        for a,b in bays:
            # Padded insulation has actual convex diamonds, with a stitched valley between each.
            nx,nz=20,12;verts=[];faces=[]
            for iz in range(nz+1):
                v=iz/nz
                for ix in range(nx+1):
                    u=ix/nx
                    s=math.sin(math.pi*(u*2.65+v));d=math.sin(math.pi*(u*2.65-v))
                    relief=.034*abs(s*d)**.56*math.sin(math.pi*u)**.3*math.sin(math.pi*v)**.3
                    verts.append((a+(b-a)*u,side*(1.136-relief),1.29+v*.310))
                    if ix<nx and iz<nz:
                        q=iz*(nx+1)+ix;face=(q,q+1,q+nx+2,q+nx+1);faces.append(face if side>0 else face[::-1])
            add(k.mesh("Diamond stitched pressure blanket",verts,faces,[QUILT],smooth=56))
        for j in range(3):
            y=side*(.986-j*.044);z=1.703+j*.004
            tube("Overhead sleeved service line",(-.80,y,z),(3.09,y,z),.020-j*.002,WEB,16)
            for x in (-.70,-.06,.62,1.31,2.0,2.67,3.02):
                add(k.ring("Insulated loom saddle",(x,y,z),(1,0,0),.021-j*.002,.0045,BRONZE,14))
        x=1.61 if side<0 else 2.42
        for j in range(2):
            y=side*(1.082-j*.022)
            pipe("Curved wall loom",[(x,y,.37),(x,y,1.30),(x-.02,y,1.46),(x-.10,y,1.58),(x-.25,y,1.64)],.012,WEB)
        box("Electrical junction housing",(x,side*1.103,.66),(.15,.075,.20),IVORY,.017)
    # The pressed crown ribs turn through the shoulder to meet the wall frames.
    for x in (-.58,.24,1.50,2.44,3.08):
        cross=[(-1.125,1.42),(-1.107,1.51),(-1.066,1.624),(-.993,1.685),(-.909,1.706),
               (-.746,1.715),(0.,1.718),(.746,1.715),(.909,1.706),(.993,1.685),
               (1.066,1.624),(1.107,1.51),(1.125,1.42)]
        rows=[]
        for i,(y,z) in enumerate(cross):
            y0,z0=cross[max(i-1,0)];y1,z1=cross[min(i+1,len(cross)-1)]
            length=math.hypot(y1-y0,z1-z0);ny,nz=-(z1-z0)/length,(y1-y0)/length
            rows.append([(x+dx,y+ny*d,z+nz*d) for dx,d in
                         ((-.035,.005),(.035,.005),(.035,-.003),(.020,-.003),
                          (.017,-.022),(-.017,-.022),(-.020,-.003),(-.035,-.003))])
        add(k.loft("Pressed crown channel with rolled flange",rows,[IVORY],smooth=43))
        for sign in (-1.,1.):
            for yy,zz in ((.93,1.679),(.69,1.697),(.34,1.704)):
                tube("Crown flush attachment",(x,sign*yy,zz-.008),(x,sign*yy,zz+.001),.009,BRONZE,10)
    # Two separate conduit unions drop down into the forward starboard service panel.
    for i in range(2):
        y=-1.077+i*.021;end=2.13+.097*i
        path=[(end-.58,y,1.58+i*.031),(end-.12,y,1.58+i*.031),(end-.047,y,1.561+i*.031),
              (end-.013,y,1.526+i*.031),(end,y,1.474),(end,y,.74)]
        pipe("Hardline with formed return",path,.0105,METAL,16)
        for zz in (.82,1.39):
            tube("Service line compression union",(end,y,zz-.017),(end,y,zz+.017),.018,BRONZE,6)
    box("Recessed service junction",(2.17,-1.092,.683),(.29,.071,.159),DARK,.014)
    box("Service junction removable lid",(2.17,-1.048,.683),(.27,.018,.139),IVORY,.010)
    # Lamps sit between the rings, above the centre runner, outside the starboard walking envelope.
    for x in (-.04,1.85):
        tube("Dome lamp mounting collar",(x,0,1.706),(x,0,1.730),.112,BRONZE,32)
        heights=((1.706,.094),(1.683,.091),(1.648,.075),(1.634,.041))
        rings=[[(x+r*math.cos(j*math.tau/28),r*math.sin(j*math.tau/28),z) for j in range(28)] for z,r in heights]
        add(k.loft("Frosted cabin lamp dome",rings,[LENS],smooth=65))
        for z,r in heights[1:3]:add(k.ring("Lamp guard hoop",(x,0,z),(0,0,1),r+.005,.004,BRONZE,28))
        for i in range(6):
            ang=i*math.tau/6
            pipe("Lamp cage wire",[(x+(r+.005)*math.cos(ang),(r+.005)*math.sin(ang),z) for z,r in heights],.0035,BRONZE,8)
    box("Recessed aisle tread runner",(1.29,0,deck+.001),(4.21,.568,.004),TREAD,.002)
    for i in range(8):
        for side in (-1.,1.):
            box("Removable floor plate",(-.548+i*.523,side*.685,deck+.0009),(.518,.733,.005),DECK_SKIN,.0018)
    for y in (-.302,.302):
        box("Aisle edge extrusion",(1.29,y,deck+.002),(4.22,.023,.004),BRONZE,.001)
    # Hidden closers sit 2 mm under the finished deck and behind the aft bulkhead face. They fill the
    # bevelled deck, lining, bulkhead and crown junctions of the cabin box and the 88 mm port gap between
    # the deck edge and the lining, so no sightline from the cabin reaches the back of the outer skin.
    seal,base=deck-.002,deck-.065
    for ya,yb in ((1.03,1.172),(-1.172,-1.13)):
        box("Deck edge pressure closer",(1.215,(ya+yb)/2,(seal+base)/2),(4.15,yb-ya,seal-base),CAST,.002)
    box("Aft bulkhead foot closer",(-.88,0.,(seal+base)/2),(.10,2.344,seal-base),CAST,.002)
    box("Aft crown closer",(-.88,0.,1.771),(.10,2.36,.058),CAST,.002)
    for side in (-1.,1.):
        box("Aft wall corner closer",(-.896,side*1.16,(base+1.80)/2),(.068,.06,1.80-base),CAST,.002)
    for i in range(11):
        x=-.67+i*.385
        for y in (-.81,-.34,.34,.81):
            tube("Recessed deck fastener",(x,y,deck+.002),(x,y,deck+.0047),.012,BRONZE)
            box("Captive deck screw slot",(x,y,deck+.00475),(.014,.0028,.00035),DARK,.00015)
    # Flush access cover on the equipment side of the aisle. The handle folds into its dish.
    x,y=.94,.446
    tube("Inspection cover bedding",(x,y,deck+.002),(x,y,deck+.005),.254,WEB,72)
    tube("Machined deck access rim",(x,y,deck+.0047),(x,y,deck+.007),.248,BRONZE,72)
    tube("Circular access seal",(x,y,deck+.0068),(x,y,deck+.0076),.235,WEB,72)
    tube("Recessed service access cover",(x,y,deck+.0074),(x,y,deck+.0085),.226,DECK_SKIN,72)
    box("Recess for folding service handle",(x,y,deck+.0090),(.122,.072,.0016),DARK,.0007)
    for yy in (-.023,.023):
        box("Handle knuckle",(x-.040,y+yy,deck+.012),(.020,.020,.008),BRONZE,.002)
        tube("Folding service handle side",(x-.040,y+yy,deck+.013),(x+.042,y+yy,deck+.013),.005,METAL)
    tube("Folding service handle grip",(x+.042,y-.024,deck+.013),(x+.042,y+.024,deck+.013),.006,METAL)
    for j in range(10):
        ang=j*math.tau/10
        xx=x+.241*math.cos(ang);yy=y+.241*math.sin(ang)
        tube("Access cover captive screw",(xx,yy,deck+.0065),(xx,yy,deck+.0086),.0055,METAL,10)
    rear_x=3.704
    # The slide is carried by a bolted tunnel over the pressure keel.
    # Its upper flange meets the .212 m underside of the two existing rails.
    profile=((3.48,.182,-.085),(3.62,.277,.213),(4.25,.273,.213),
             (4.43,.235,.217),(4.55,.168,.257))
    rows=[[(x,-w,deck-.015),(x,w,deck-.015),(x,w,top-.040),(x,w-.029,top),
           (x,-w+.029,top),(x,-w,top-.040)] for x,w,top in profile]
    add(k.loft("Seat rail load bearing tunnel",rows,[CAST],smooth=31))
    for side in (-1.,1.):
        box("Track anchoring flange",(4.022,side*.203,.211),(.847,.095,.017),BRONZE,.003)
        for xx in (3.69,3.95,4.27,4.385):
            tube("Track anchoring bolt",(xx,side*.239,.216),(xx,side*.239,.225),.010,METAL,6)
        box("Tunnel mounting foot",(3.98,side*.285,deck+.009),(.88,.066,.023),DECK_SKIN,.005)
        for xx in (3.66,4.26):
            tube("Keel attachment bolt",(xx,side*.304,deck+.017),(xx,side*.304,deck+.027),.012,BRONZE,6)
        # Each console foot and the pedal tray transfer their load into the deck.
        start=3.55 if side>0 else 4.01
        st=[(start,.48),(start+.20,.55),(4.35,.65),(4.70,.75)]
        walls=[[(xx,side*yy,zz) for yy,zz in ((.52,deck-.010),(.78,deck-.010),
               (.78,top-.048),(.752,top),(.507,top),(.49,top-.035))] for xx,top in st]
        add(k.loft("Console lower equipment cabinet",walls,[CAST],smooth=32))
        yy=.49*side
        box("Service cover dust seal",(4.39,yy, .115),(.50,.012,.48),WEB,.005)
        box("Console service cover",(4.39,yy-side*.008,.115),(.472,.010,.451),IVORY,.004)
        for xx in (4.19,4.59):
            for zz in (-.064,.292):
                tube("Console cover captive bolt",(xx,yy-side*.010,zz),(xx,yy-side*.019,zz),.009,BRONZE)
        for xx in (4.37,4.96):
            box("Pedal tray side bracket",(xx,side*.258,.018),(.092,.078,.583),DECK_SKIN,.012)
        box("Pedal tray crossmember",(4.69,side*.254,.278),(.83,.311,.058),DARK,.011)
    box("Control pedestal base shoe",(4.48,0.,.252),(.256,.252,.060),BRONZE,.015)
    box("Pedestal rising foot",(4.48,0.,.008),(.229,.211,.461),DECK_SKIN,.015)
    box("Rear tunnel inspection inset",(3.507,0.,-.070),(.020,.231,.159),DARK,.008)
    # Back panels wrap the existing load frame. The inset holds the harness
    # returns clear of the pilot and the step to the cabin floor.
    cloth="M_Seat_Fabric"
    for name,outline in (("Lumbar bolster",[(.758,.165,.013),(.778,.202,.029),(.84,.214,.040),(.88,.201,.033),(.898,.183,.017)]),
                         ("Seat back bolster",[(.906,.181,.014),(.926,.202,.030),(1.06,.208,.038),(1.136,.199,.033),(1.17,.159,.016)]),
                         ("Headrest cover",[(1.178,.111,.008),(1.201,.158,.031),(1.271,.169,.045),(1.326,.158,.033),(1.344,.125,.014)])):
        profile=[]
        for z,width,depth in outline:
            profile.append([(3.73-depth*f,width*u,z) for u,f in
                            ((-.9,-.15),(-1,.11),(-.96,.60),(-.78,.93),(-.42,.986),(0,1.),
                             (.42,.986),(.78,.93),(.96,.60),(1,.11),(.9,-.15))])
        add(k.loft(name,profile,[cloth],smooth=64))
        for idx in (3,7):
            pipe("Bound upholstery seam",[r[idx] for r in profile],.0028,QUILT,8)
    for side in (-1,1):
        y=side*.243
        pipe("Seat back tubular frame",[(rear_x+.04,y,.548),(rear_x-.014,y,.747),(rear_x-.024,y,1.095),(rear_x-.003,y,1.207)],.016,BRONZE,16)
        strap=[(3.710,.107,.727),(3.682,.110,.754),(3.667,.115,.823),(3.665,.125,.948),
               (3.669,.141,1.107),(3.672,.142,1.156),(3.683,.142,1.165),(3.700,.142,1.145)]
        ribbon=[[(x+dx,side*yy+dy,z) for dx,dy in ((0,-.022),(0,.022),(.006,.022),(.006,-.022))] for x,yy,z in strap]
        add(k.loft("Seat harness return",ribbon,[WEB],smooth=40))
        for i in (0,1):pipe("Woven harness selvedge",[r[i] for r in ribbon],.0016,cloth,6)
        box("Harness adjuster",(3.661,side*.127,.96),(.015,.064,.047),BRONZE,.005)
        box("Adjuster web return",(3.652,side*.127,.96),(.009,.044,.029),WEB,.003)
        for zz in (.944,.976):
            tube("Locking roller",(3.649,side*.127-.030,zz),(3.649,side*.127+.030,zz),.004,METAL)
        add(k.ring("Seat harness D ring",(rear_x-.028,side*.142,1.14),(1,0,0),.028,.0046,BRONZE,24))
    for z in (.727,.794):
        box("Backrest mounting channel",(rear_x,0,z),(.038,.481,.030),BRONZE,.006)

