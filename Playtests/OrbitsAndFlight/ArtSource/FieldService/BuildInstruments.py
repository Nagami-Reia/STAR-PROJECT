"""Retain the field team's dimensions and attachment frames in the survey assembly."""
import ast
import math
from pathlib import Path
import sys

out=Path(__file__).resolve().parent/'Instruments'
out.mkdir(exist_ok=True)
source=out.parents[3]/'Production/Modeling/FieldEquipment/BuildModels.py'
sys.dont_write_bytecode=True
tree=ast.parse(source.read_text(encoding='utf-8-sig'))
env={'__file__':str(source)}
# Load only the production assembly into a local Blender family. All exported
# FBX, reports and native scenes belong to this project.
init=next(i for i,s in enumerate(tree.body) if isinstance(s,ast.Assign) and getattr(s.targets[0],'id','')=='kit')
def run(stmts):
    exec(compile(ast.Module(body=stmts,type_ignores=[]),str(source),'exec'),env)
run(tree.body[:init])
kit=env['kit']=env['Family'](out)
ring,tube,box,beam=kit.ring,kit.tube,kit.box,kit.beam
steel,silver,grip,ochre,teal='MillSteel','BrushedNickel','ApronGrit','CraneOchre','GalleryTeal'

def trolley():
    for x in (-.64,.64):
        for side in (-1,1):
            y=.43*side
            # Curved formed guards outside the wheel keep the tray clear.
            q=[(x+.228*math.cos(a),y,.22+.228*math.sin(a)) for a in [.53+i*.208 for i in range(11)]]
            for a,b in zip(q,q[1:]):beam('Wheel shroud',a,b,.118,.009,teal)
            for px in (x-.19,x+.19):
                box('Mud flap hanger',(px,y,.333),(.023,.105,.036),steel,.004)
    for y in (-.23,0.,.23):
        for x in (.254,.657):
            box('Rubber cradle',(x,y,.527),(.068,.173,.075),grip,.014)
            ring('Spring retaining clip',(x,y,.65),(1,0,0),.096,.007,silver,24)
        ring('Sleeve identification band',(.54,y,.65),(1,0,0),.092,.005,ochre,24)
    for y in (-.256,.256):
        tube('Padded grip',(-1.01,y-.081,1.),(-1.01,y+.081,1.),.038,grip,sides=16)
        for j in range(7):ring('Rib',(-1.01,y-.066+.022*j,1.),(0,1,0),.038,.0026,teal,16)

def tripod():
    for j in range(3):
        a=math.tau*j/3
        x,y=.112*math.cos(a),.112*math.sin(a)
        for z in (1.315,1.329,1.343):ring('Adjustment knurl',(x,y,z),(0,0,1),.035,.003,silver,24)
        a+=.30
        x,y=.65*math.cos(a),.65*math.sin(a)
        foot=box('Compression pad',(x,y,.007),(.164,.094,.014),grip,.006)
        foot.rotation_euler.z=a
        for d in (-.054,0.,.054):
            px,py=x+d*math.cos(a),y+d*math.sin(a)
            tube('Recess bolt',(px,py,.06),(px,py,.067),.012,silver,sides=8)
    for z in (1.375,1.403,1.421):ring('Turntable seal',(0,0,z),(0,0,1),.092,.004,grip,32)
    for i in range(5):
        ring('Focus knurl',(-.148+i*.014,0.,1.57),(1,0,0),.081,.005,teal,32)
    ring('Objective gasket',(.232,0.,1.57),(1,0,0),.068,.006,grip,36)
    tube('Coated front element',(.232,0.,1.57),(.235,0.,1.57),.064,'EnclosurePane',sides=36)

def probe():
    for z in (-.025,.014):ring('Reinforcing band',(0,0,z),(0,0,1),.098,.0035,steel,36)
    for i in range(8):
        a=(i+.5)*math.tau/8
        p=(.097*math.cos(a),.097*math.sin(a),-.007)
        rib=box('Isolator',p,(.012,.024,.028),grip,.004)
        rib.rotation_euler.z=a
    ring('Lens seat',(0,0,.061),(0,0,1),.051,.003,silver,32)
    for r in (.029,.051,.067):ring('Contact sole',(0,0,-.080),(0,0,1),r,.0035,grip,28)

for node in tree.body[init+1:]:
    call=getattr(node,'value',None)
    if isinstance(call,ast.Call) and getattr(call.func,'attr',None)=='export':
        {'SoundingTransducer':probe,'CoreTrolley':trolley,'FieldTransit':tripod}[call.args[0].value]()
    run([node])
