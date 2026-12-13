"""Field offices, work floors and weather protection. Keep layout coordinates in the operators' source frame."""
import ast
from pathlib import Path
import sys, json, math
import bpy

OUT=Path(__file__).resolve().parent/'Outposts'
OUT.mkdir(exist_ok=True)
src=OUT.parents[3]/'Production/Modeling/Settlements/BuildModels.py'
sys.path.insert(0,str(src.parent.parent/'Shared'))
sys.dont_write_bytecode=True
# Reuse the production assembly definitions without running their export or presentation code.
tree=ast.parse(src.read_text(encoding='utf-8-sig'))
env={'__file__':str(OUT/'Outposts.py')}
def run(block):
    exec(compile(ast.Module(body=block,type_ignores=[]),str(src),'exec'),env)

def invocation(node):
    return getattr(getattr(getattr(node,'value',None),'func',None),'id',None)
starts=[i for i,node in enumerate(tree.body) if invocation(node)=='start']
run(tree.body[:starts[0]])
k=env['k']
box,tube,beam,ring=k.box,k.tube,k.beam,k.ring
steel='MillSteel'
paint='ServiceIvory'
brass='CraneOchre'
silver='BrushedNickel'
seal='GalleryTeal'
brick='Refractory'
red='OxidePrimer'
pad='ApronGrit'
ice='CeramicLagging'
pane='EnclosurePane'

def details(name):
    if name=='ExchangeArcade':
        for x in (-8,-4.8,-1.6,1.6,4.8,8):
            for z in (.74,3.85,4.29):
                box('Gallery transom',(x,4.46,z),(3.18,.131,.107),seal,.012)
            for end in (-1,1):
                beam('Window corner brace',(x+end*1.53,4.46,3.38),(x+end*.98,4.46,3.89),.084,.088,silver,.011)
            if abs(x)>2.:
                box('Glazed specimen case',(x,4.43,1.57),(2.76,.04,1.5),pane,.012)
                box('Case plinth',(x,4.2,.68),(2.8,.61,.204),steel,.034)
                for j in range(4):
                    px=x-.93+j*.62
                    tube('Cut stone',(px,4.2,.78),(px,4.2,1.08+.24*math.sin(j+x)),.179,'CastAggregate',sides=8)
    elif name=='FieldHallThreshold':
        for s in (-1.,1.):
            for j in range(6):
                y=s*(.36+.52*j)
                box('Tread insert',(-.08,y,.142),(.61,.49,.013),steel,.004)
                for i in range(5):
                    box('Drain slot',(-.30+i*.106,y,.152),(.042,.434,.01),pad,.003)
            box('Threshold strike',(-.389,s*1.69,.15),(.058,3.18,.021),silver,.004)
    elif name=='FieldHallShell':
        for j in range(9):
            x=-6.72+j*1.68
            for s in (-1.,1.):
                box('Heel track',(x,s*3.32,.157),(1.661,.077,.011),silver,.003)
                box('Stone skirt',(x,s*6.65,.156),(1.667,2.62,.01),ice,.003)
                box('Recessed runner',(x,s*5.022,.157),(1.665,.59,.013),steel,.003)
                for q in (-.58,0.,.58):
                    box('Slip strip',(x+q,s*5.022,.165),(.048,.533,.008),silver,.002)
        for i in range(10):
            box('Expansion break',(-7.47+i*1.66,0,.151),(.023,9.43,.004),steel,.001)
    elif name=='FieldDesk':
        for y in (-.76,-.38,0.,.38,.76):
            box('Elbow edge',(-.71,y,1.134),(.105,.374,.061),steel,.018)
        for s in (-1,1):
            y=s*1.46
            for level in (.453,.646,.839):
                box('Instrument drawer',(-.64,y,level),(.037,.8,.17),seal,.012)
                box('Recess',(-.663,y,level+.041),(.014,.24,.042),steel,.006)
                box('Tactile lip',(-.68,y,level+.029),(.027,.237,.019),silver,.005)
            for q in (-.32,.32):
                box('Tray return',(-.025,y+q,1.19),(.498,.031,.042),steel,.005)
    elif name=='RedbankHeadframe':
        for y in (-1.8,1.8):
            for dy in (-.22,.22):
                ring('Rope flange',(.4,y+dy,36.9),(0,1,0),2.45,.096,steel,36)
            for z in (8.,16.,24.,30.):
                box('Lift bearing',(0,y,z),(5.54,.409,.25),red,.055)
            beam('Lift guide',(1.93,y,1.),(1.93,y,31.7),.19,.18,steel,.021)
        for s in (-1,1):
            beam('Lower chord',(3.,-2.+s,21.),(23.,-7.4+s,14.),.195,.23,red,.02)
            for j in range(8):
                x=3.+2.5*j;y=-2.-.675*j+s;z=21.-.875*j
                beam('Raking tie',(x,y,z),(x+2.5,y-.675,z+.79),.131,.139,steel,.016)
    elif name=='GalleryBay':
        for x in (-2.58,2.58):
            for s in (-1.,1.):
                beam('Edge haunch',(x,s*2.,2.44),(x,s*1.28,3.23),.088,.119,steel,.012)
        for x in (-1.78,1.78):
            box('Wired glass',(x,-2.163,2.067),(1.82,.036,.763),pane,.009)
            box('Shelf lip',(x,-2.08,1.655),(1.96,.185,.096),brass,.012)
        box('Lamp housing',(0,.21,3.301),(.98,.282,.134),seal,.012)
        box('Gallery diffuser',(0,.21,3.221),(.91,.214,.04),paint,.004)
    elif name=='ColdstepShelterBay':
        for y in (-6.,7.):
            for dx in (-.27,.27):
                beam('Snow rail',(dx,y,.74),(dx,2.67,10.29),.145,.15,ice,.024)
            for i in (1,2,3,5):
                v=i/9.;w=(i+.91)/9.
                a=y+(2.5-y)*v;c=y+(2.5-y)*w
                k.mesh('Frosted windbreak',[(-.29,a,v*10.1),(.29,a,v*10.1),(.29,c,w*10.1),(-.29,c,w*10.1)],[(0,1,2,3)],[pane])
    elif name=='ColdstepColdTrap':
        for i in range(12):
            a=i*math.tau/12
            x=4.46*math.sin(a);y=4.46*math.cos(a)
            tube('Insulation seam',(x,y,.92),(x,y,12.9),.039,paint,sides=8)
        for s in (-1.,1.):
            x=1.9*s
            for z in (2.48,6.74,10.46):
                tube('Frozen joint',(x,4.31,z-.201),(x,4.31,z+.204),.294,ice,sides=20)
                ring('Flange',(x,4.31,z),(0,0,1),.325,.037,silver,20)
            beam('Riser elbow',(x,4.31,11.71),(x,3.92,12.06),.416,.445,silver,.08)
    elif name=='ColdstepCoreArchive':
        for y,tier in ((-4.6,1),(0.,2),(2.3,1),(4.6,3)):
            z=.64+tier*.58
            box('Extended specimen drawer',(-.704,y,z),(.571,1.903,.055),silver,.01)
            for dy in (-.91,.91):
                box('Drawer liner',(-.71,y+dy,z+.132),(.518,.057,.226),paint,.014)
            for i in range(2):
                x=-.65-.22*i
                tube('Sleeved core',(x,y-.73,z+.118),(x,y+.73,z+.118),.093,ice if tier==2 else pane,sides=16)
                ring('Elastic seal',(x,y+.69,z+.118),(0,1,0),.096,.02,seal,16)
    elif name=='AshgateStack':
        for z in (9.12,20.93):
            r=2.88-.009*z
            ring('Gallery rim',(0,0,z),(0,0,1),r+.52,.15,red,40)
            ring('Rail',(0,0,z+1.09),(0,0,1),r+.52,.055,silver,40)
            for j in range(12):
                a=math.tau*j/12.
                x,y=math.cos(a),math.sin(a)
                tube('Stanchion',(x*(r+.52),y*(r+.52),z),(x*(r+.52),y*(r+.52),z+1.09),.044,silver,sides=8)
                beam('Gallery floor',(x*(r-.16),y*(r-.16),z),(x*(r+.59),y*(r+.59),z),1.57,.132,steel,.028)
        tube('Dark throat',(0,0,28.97),(0,0,29.17),2.64,steel,sides=40)
    elif name=='AshgateWorkshop':
        for x in (-3.65,-1.25,1.15,3.55):
            box('High glazing',(x+.962,0,6.12),(.061,7.02,.664),pane,.011)
            for y in (-3.44,-1.73,0,1.73,3.44):
                box('Heat screen bead',(x+.964,y,6.12),(.093,.091,.759),steel,.01)
        for s in (-1,1):
            for x in (-5.,0.,5.):
                box('Firebrick shoe',(x,s*3.45,.56),(.66,.598,1.1),brick,.065)
    elif name=='AshgateSampleLab':
        for y in (-3.85,3.85):
            ring('Retaining ferrule',(-.859,y,1.42),(1,0,0),.325,.024,silver,32)
            tube('Test glass',(-.863,y,1.42),(-.902,y,1.42),.178,steel,sides=24)
            for dy in (-.57,.57):
                tube('Hinge pin',(-.807,y+dy,1.22),(-.807,y+dy,1.64),.058,brass,sides=12)

for idx in starts:
    name=tree.body[idx].value.args[0].value
    if name in ('MeridianPortTower','PortLoadingBridge','SurveyDeskClerk'):continue
    end=next(i for i in range(idx+1,len(tree.body)) if invocation(tree.body[i])=='finish')
    run(tree.body[idx:end])
    details(name)
    env['finish'](name)

# Operator-specific eaves, beyond the central sign and above the walkable clearance.
for place in ('Redbank','Coldstep','Ashgate'):
    name=place+'Eaves'
    env['start'](name)
    for s in (-1.,1.):
        y=s*5.25
        if place=='Redbank':
            for z in (4.92,5.46):
                beam('Gantry chord',(-9.15,0,z),(-9.15,s*8.07,z),.228,.23,red,.017)
            for i in range(8):
                beam('Riveted web',(-9.15,s*i,4.95),(-9.15,s*(i+1),5.43),.094,.125,brass,.012)
            beam('Parked hoist rail',(-10.15,y,4.16),(-4.57,y,4.16),.184,.204,red,.024)
            for x in (-9.48,-8.86):
                box('Track carrier',(x,y,3.97),(.335,.56,.32),brass,.055)
            tube('Hoist drum',(-9.18,y-.45,3.71),(-9.18,y+.45,3.71),.18,steel,sides=16)
            for offset in (-.34,.34):
                ring('Cable guide',(-9.18,y+offset,3.71),(0,1,0),.196,.043,silver,20)
        elif place=='Coldstep':
            for x in (-9.48,-7.86):
                for y0 in (s*3.85,s*7.1):
                    box('Lock jamb',(x,y0,2.14),(.322,.283,3.91),ice,.056)
                for j in range(3):
                    yy=s*(4.44+1.05*j)
                    box('Wind glass',(x,yy,2.135),(.081,1.036,3.56),pane,.025)
                    box('Wind sill',(x,yy,.458),(.215,1.069,.529),seal,.036)
                    box('Heat rail',(x-.091,yy,1.124),(.061,1.071,.106),silver,.011)
            beam('Snow cheek',(-9.85,y,4.95),(-5.63,y,5.91),4.49,.271,ice,.042)
            for j in range(3):
                beam('Melt channel',(-9.84,s*(3.3+1.88*j),5.089),(-5.64,s*(3.3+1.88*j),6.037),.112,.084,seal,.016)
        else:
            for i in range(6):
                x=-10.23+.58*i
                beam('Vent shade',(x,s*3.52,4.26+i*.154),(x,s*7.913,4.26+i*.154),.525,.135,red,.025)
            for yy in (s*3.61,s*7.71):
                beam('Canopy raker',(-10.46,yy,4.15),(-7.005,yy,4.98),.115,.119,steel,.014)
                beam('Hot air grille',(-9.49,yy,4.267),(-8.12,yy,5.64),.14,.136,brick,.016)
            for j in range(5):
                box('Baffled clerestory',(-8.09,y,5.02+j*.161),(.263,4.03,.08),silver,.014)
    env['finish'](name)
(OUT/'geometry.json').write_text(json.dumps(k.exports,indent=2)+'\n')
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'FieldOffices.blend'),compress=True)
print('OUTPOSTS',list(k.exports))
