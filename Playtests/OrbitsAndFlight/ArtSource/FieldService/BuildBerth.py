"""Berth approach, transfer gallery and pressure leaves in the orbital station frame.
The original drawings use Blender +Y for station -Y. The arriving ship points along +Y.
"""
from pathlib import Path
import sys,ast,math,json
import bpy

out=Path(__file__).resolve().parent/'Station'
out.mkdir(exist_ok=True)
src=out.parents[3]/'Production/Modeling/Station/BuildModels.py'
sys.dont_write_bytecode=True
sys.path.insert(0,str(src.parent.parent/'Shared'))
white,dark,silver='PressureIvory','FrameGraphite','Nickel'
teal,seal,gold='ArchiveTeal','PressureSeal','RailOchre'
cool,warm='RailPhosphor','CouplingOpal'

def dress(name):
    if name=='StationBerth':
        # Outboard of the captured nose at y=7.3543. No part of either upright
        # enters the ship or extends into the walkway under the starboard door.
        mid=-8.45
        for sign in (-1,1):
            x=mid+sign*5.28
            mat=cool if sign<0 else warm
            y=20.1 if sign<0 else 19.48
            end=6.06 if sign<0 else 5.12
            for dx in (-.26,.26):
                beam('Berth outrigger',(x+dx,5.27,-2.42),(x+dx,y,-2.42),.213,.36,silver,.028)
            beam('Keel return',(-8.45,4.98,-2.53),(x,y-1.22,-2.53),.362,.368,dark,.034)
            for i in range(6):
                yy=6.3+i*2.16
                box('Cross tie',(x,yy,-2.22),(.94,.238,.24),dark,.038)
                box('Inlaid edge light',(x,yy,-2.068),(.62,.142,.058),mat,.016)
            box('Pivot saddle',(x,y,-2.18),(1.29,1.13,.73),white,.10)
            tube('Carrier pivot',(x-.83,y,-1.69),(x+.83,y,-1.69),.293,gold,sides=20)
            for dx in (-.254,.254):
                beam('Upright',(x+dx,y,-1.85),(x+dx,y,end),.194,.43,white,.034)
            beam('Rear strut',(x,y-2.46,-2.13),(x,y+.22,2.11),.36,.26,silver,.038)
            for i in range(7):
                z=-1.32+(end+1.32)*i/7
                box('Back rail',(x,y+.118,z+.32),(.464,.149,.97),dark,.021)
                box('Light throat',(x,y-.167,z+.38),(.34,.142,.83),dark,.029)
                box('Recessed lens',(x,y-.249,z+.377),(.219,.065,.657),mat,.021)
                box('Reflector lip',(x,y-.254,z+.721),(.41,.164,.065),silver,.013)
            box('Bridge end stop',(x,y,end),(.91,.64,.481),gold,.057)
            box('Wear plate',(x,y-.35,end),(.653,.066,.28),dark,.02)
            beam('Cantilever',(x,y,end-.091),(x-sign*1.77,y,end-.091),.296,.287,silver,.047)
            beam('Cantilever web',(x,y,end-1.31),(x-sign*1.384,y,end-.11),.179,.17,dark,.026)
            tip=x-sign*1.51
            if sign<0:
                ring('Left round beacon',(tip,y-.24,end),(0,1,0),.407,.085,mat,28)
                ring('Left beacon shade',(tip,y-.132,end),(0,1,0),.482,.082,dark,28)
            else:
                for a,b in [((-.48,-.33),(.48,-.33)),((.48,-.33),(0,.474)),((0,.474),(-.48,-.33))]:
                    beam('Right prism beacon',(tip+a[0],y-.248,end+a[1]),(tip+b[0],y-.248,end+b[1]),.143,.147,mat,.023)
            for bay in range(4):
                v=sign*(16.+6.*bay)
                for edge in (-1.,1.):
                    yy=v+edge*2.757
                    beam('Radiator perimeter',(12.21,yy,-4.741),(25.56,yy,-.153),.112,.158,dark,.018)
                for q in (0,3,6):
                    xx=13.1+q*1.94
                    zz=-2.44+(xx-19)*.344
                    box('Expansion cover',(xx,v,zz+.118),(.078,5.41,.061),silver,.009)
                for yy in (v-2.52,v+2.52):
                    tube('Swivel socket',(18.1,yy-.137,-2.7),(18.1,yy+.137,-2.7),.431,gold,sides=16)
        beam('End girder',(mid-5.38,19.43,-2.24),(mid+5.38,19.43,-2.24),.55,.54,dark,.044)
        for x in (13.9,17.5,20.9,24.28):
            for z in (-2.,2.):
                box('Pressure access lid',(x,7.45,z),(2.63,.173,.788),silver,.068)
                for dx in (-1.,1.):
                    box('Access latch',(x+dx,7.56,z),(.152,.131,.452),dark,.023)
        for x in (12.9,16.2,19.7,23.3):
            ring('Insulated seam',(x,5.,2.),(1,0,0),2.536,.064,silver,36)
        for z in (5.,8.8,12.6):
            box('Mast strengthener',(23.,5.,z),(1.814,1.38,.167),dark,.028)
    elif name=='StationLockGallery':
        # Windows look into the orbital backdrop. Solid glazing beads and recessed
        # lower seals keep the interior readable against bright and dark sky.
        for side,x in ((1,17.94),(-1,23.18)):
            for y in (-3.35,-5.78,-8.21,-10.64):
                for z in (-.704,.729):
                    box('Window return',(x+.131*side,y,z),(.211,2.329,.12),dark,.021)
                    box('Window seal',(x+.241*side,y,z),(.047,2.228,.065),seal,.011)
                for dy in (-1.069,1.069):
                    box('Window reveal',(x+.15*side,y+dy,.017),(.163,.105,1.374),silver,.023)
                box('Grab rail',(x+.281*side,y,-.72),(.11,1.932,.075),gold,.019)
        for j in range(12):
            x=4.99+1.555*j
            for s in (-1,1):
                box('Deck side board',(x,s*1.289,-1.947),(1.533,1.04,.016),dark,.006)
                for y in (.851,1.697):
                    box('Runner trim',(x,s*y,-1.931),(1.488,.038,.014),silver,.004)
                for dx in (-.52,.52):
                    box('Anti-slip tread',(x+dx,s*1.286,-1.936),(.157,.643,.012),'GripDeck',.003)
        for x in (4.45,9.60):
            for s in (-1,1):
                box('Door coaming',(x+.212*s,0,.915),(.104,2.16,.143),silver,.018)
                box('Head gasket',(x+.214*s,0,.803),(.057,2.014,.06),seal,.012)
                for y in (-1.068,1.068):
                    box('Inside return',(x+.212*s,y,-.542),(.072,.078,2.651),seal,.012)
        for x in (6.17,12.38,16.48):
            box('Equipment bay rim',(x,2.108,.122),(1.224,.122,1.044),dark,.046)
            box('Service lid',(x,2.022,.122),(1.112,.089,.912),white,.041)
            for i in range(5):
                box('Air slot',(x+.16,1.966,-.176+i*.054),(.618,.036,.025),teal,.007)
            box('Folding grip',(x-.389,1.934,.134),(.067,.094,.337),gold,.016)
    elif name=='ArchiveCounter':
        for x in (19.05,19.82,20.59,21.36,22.13):
            box('Inset finger recess',(x,-10.92,-1.024),(.377,.031,.118),seal,.009)
            box('Drawer rail',(x,-10.906,-1.419),(.635,.025,.016),silver,.003)
        for x in (19.17,21.92):
            for s in (-1.,1.):
                box('Rest piping',(x+s*.274,-11.31,-.644),(.019,.539,.021),silver,.005)
        box('Transfer well',(20.6,-11.042,-.655),(.781,.271,.022),dark,.008)
        for s in (-1,1):box('Transfer lip',(20.6+.403*s,-11.042,-.629),(.046,.293,.071),silver,.008)
    else:
        x=4.45 if name=='OuterHatch' else 9.60
        for side in (-1,1):
            xx=x+side*.096
            for sy in (-1.,1.):
                box('Bulb seal',(xx,sy*.778,-.565),(.024,.045,2.29),seal,.012)
                box('Shoulder',(xx+.014*side,sy*.706,-.549),(.052,.079,2.14),silver,.013)
                for z in (-1.58,-.68,.22):
                    tube('Lock spindle',(xx,sy*.882,z),(xx+.044*side,sy*.882,z),.042,dark,sides=12)
            for z in (-1.681,.565):
                box('Return gasket',(xx,0,z),(.026,1.58,.056),seal,.012)
            if name=='OuterHatch':
                for z in (-1.54,.54):
                    box('Weather lip',(xx+.023*side,0,z),(.094,1.355,.102),white,.023)
            else:
                for z in (-1.118,.266):
                    box('Leaf insert',(xx,0,z),(.017,.93,.053),dark,.007)

# Add the trim before each original assembly is flattened. Pivots and the two
# UCX bodies remain defined by the production drawings.
tree=ast.parse(src.read_text(encoding='utf-8-sig'))
env={'__file__':str(out/'Station.py'),'dress':dress}
def run(block):
    exec(compile(ast.fix_missing_locations(ast.Module(body=block,type_ignores=[])),str(src),'exec'),env)

first=next(i for i,node in enumerate(tree.body) if isinstance(node,ast.Assign) and getattr(node.targets[0],'id',None)=='ex')
run(tree.body[:first])
k=env['k']
box,beam,tube,ring=k.box,k.beam,k.tube,k.ring
for node in tree.body[first:]:
    if isinstance(node,ast.Expr) and getattr(getattr(node.value,'func',None),'attr',None)=='export':
        dress(node.value.args[0].value)
    if isinstance(node,ast.For) and 'OuterHatch' in ast.unparse(node):
        idx=next(i for i,v in enumerate(node.body) if isinstance(v,ast.Assign) and getattr(v.targets[0],'id',None)=='parts')
        node.body.insert(idx,ast.parse('dress(name)').body[0])
        run([node])
        break
    run([node])
assert len(k.exports)==5
(out/'geometry.json').write_text(json.dumps(k.exports,indent=2)+'\n')
bpy.ops.wm.save_as_mainfile(filepath=str(out/'ServiceBerth.blend'),compress=True)
print('BERTH',list(k.exports))
