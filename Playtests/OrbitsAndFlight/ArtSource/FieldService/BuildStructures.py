"""Blender: field-office cladding and orbital pressure ribs, in each parent building's frame."""
from pathlib import Path
import sys
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).resolve().parent))
from Fabrication import begin,box,tube,loft,export,Matrix

begin()
concrete='CastAggregate'
oxide='OxidePrimer'
frame='MillSteel'
ivory='ServiceIvory'
shut='GalleryTeal'
metal='BrushedNickel'
# Four fluted returns on each wing, set back from the open central approach.
for s in (-1,1):
    for n,x in enumerate((-6.91,-4.18,-1.45,1.28)):
        y=s*7.71
        box('Footing',(x,y,.407),(.767,.691,.54),concrete,.049)
        box('Plinth reveal',(x,y,.705),(.684,.592,.077),frame,.014)
        box('Pier return',(x,y,2.632),(.566,.505,3.837),concrete,.028)
        box('Capital',(x,y,4.478),(.919,.74,.229),concrete,.044)
        for i in range(-2,3):
            box('Half-round shutter',(x-.284,y+i*.094,2.54),(.069,.064,3.546),ivory,.029)
        box('Spandrel',(x,y,4.235),(.437,1.946,.177),ivory,.024)
        tube('Leader',(x+.35,y-.243*s,.243),(x+.35,y-.243*s,4.41),.046,metal,12,0)
        for z in (.884,2.638,4.036):
            box('Strap',(x+.333,y-.246*s,z),(.145,.135,.041),frame,.009)
    # Brise-soleil and recess panels above the portal, no overlap with the sign face.
    for i in range(9):
        y=s*(3.118+i*.536)
        box('Canopy liner',(-7.66,y,4.082),(.178,.528,.904),shut,.027)
        box('Sun fin',(-7.833,y,4.08),(.232,.062,.972),ivory,.015)
    for y in (s*4.1,s*6.68):
        box('Underside cable tray',(-.12,y,4.352),(14.514,.289,.155),frame,.016)
        box('Tray return',(-.12,y,4.272),(14.5,.185,.036),oxide,.009)
    for x in (-6.76,-4.21,-1.62,1.06,3.71,6.362):
        box('Overhead truss',(x,s*3.805,4.315),(.147,7.536,.232),ivory,.016)
        box('Tension flange',(x,s*3.805,4.195),(.274,7.535,.045),metal,.008)
        box('Truss cleat',(x,s*7.13,4.069),(.36,.42,.237),frame,.014)
        for dx in (-.098,.098):
            tube('Gusset bolt',(x+dx,s*7.12,3.939),(x+dx,s*7.12,4.024),.032,metal,6,0)
    for x in (-4.21,1.06):
        box('Light well',(x,s*2.64,4.118),(.36,1.94,.091),frame,.025)
        box('Prismatic diffuser',(x,s*2.64,4.057),(.259,1.76,.053),ivory,.018)
    # Pigeonholes sit along the rear wall, leaving the desk, equipment and service road clear.
    for i in range(3):
        y=s*(1.195+2.15*i)
        box('Clerestory head',(6.852,y,3.007),(.362,2.13,.105),frame,.019)
        box('Clerestory footing',(6.852,y,.318),(.359,2.13,.212),frame,.022)
        box('Return module',(6.872,y,1.65),(.215,2.105,2.583),shut,.024)
        for j in range(-1,2):
            box('Folded locker door',(6.75,y+.683*j,1.583),(.048,.639,2.241),ivory,.019)
            box('Inset pull',(6.71,y+.683*j+.202,1.457),(.038,.056,.307),frame,.016)
            for k in range(3):
                box('Vent leaf',(6.718,y+.683*j,2.341+k*.065),(.042,.38,.032),frame,.009)
export('FieldHallBays')

begin()
alloy='Nickel'
white='PressureIvory'
dark='FrameGraphite'
rubber='PressureSeal'
ochre='RailOchre'
# Pressure frames have a projecting flanged foot, paired service conduits and a rolled top knee.
for x in (5.19,7.08,11.3,13.4,15.5,17.6,19.7,21.8):
    for s in (-1,1):
        if s<0 and x>17.7: continue
        y=s*2.051
        box('Frame bed',(x,y,-.279),(.231,.193,3.24),dark,.029)
        box('Shell rib',(x,y-s*.114,-.281),(.154,.118,3.196),white,.031)
        box('Base shoe',(x,y-s*.137,-1.728),(.333,.21,.384),alloy,.028)
        box('Buttress',(x,s*1.775,1.123),(.144,.142,.853),white,.018,Matrix.Rotation(s*.763,3,'X'))
        for z in (-1.42,-.954,.483,.827):
            box('Joint pad',(x,s*1.868,z),(.205,.058,.112),dark,.012)
            for dx in (-.062,.062):
                tube('Cap screw',(x+dx,s*1.849,z),(x+dx,s*1.818,z),.024,alloy,6,0.)
        box('Routing collar',(x,s*1.808,-.486),(.138,.201,.112),ochre,.018)
        if x in (7.08,13.4,17.6):
            box('Junction cover',(x,s*1.82,.088),(.229,.141,.43),dark,.036)
            box('Relay frame',(x,s*1.724,.088),(.189,.078,.304),alloy,.018)
            box('Service catch',(x,s*1.662,.083),(.129,.062,.084),ochre,.014)
        if x in (11.3,15.5,19.7):
            for z in (-.643,-.338):
                box('Rail shadow pad',(x,s*1.827,z),(.17,.128,.081),rubber,.014)
    box('Insulated batten',(x,-.914,1.41),(.193,1.099,.125),white,.018)
    box('Collector',(x,1.221,1.41),(.193,1.412,.125),white,.018)
for s,start,end in ((-1,10.08,17.74),(1,10.08,22.673),(-1,4.83,9.26),(1,4.83,9.26)):
    tube('Wrapped rail',(start,s*1.748,-.486),(end,s*1.748,-.486),.037,alloy,16,.003)
    for n in range(2):
        y=s*(1.138+n*.187)
        tube('Overhead return',(start,y,1.318),(end,y,1.318),.041 if n else .058,dark,12,.003)
        for i in range(1,int(end-start)):
            tube('Retaining band',(start+i,y,1.318),(start+i+.059,y,1.318),.071 if not n else .057,alloy,12,0)
export('GalleryRibs')
