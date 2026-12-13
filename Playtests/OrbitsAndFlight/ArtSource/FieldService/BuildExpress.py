"""Blender. Outer fairings fitted around the 21 m through-car, clear of the boarding zone."""
from pathlib import Path
from math import cos,sin,pi
import sys
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).resolve().parent))
from Fabrication import begin,box,tube,loft,export,Matrix

begin()
ivory='EnamelCream'
oxide='TransitTeal'
seal='WindowGasket'
steel='AxlePolish'
dark='TractionIron'
for side in (-1,1):
    def panel(name,x,y,z,w,t,h,mat,r=.007):
        box(name,(x,side*y,z),(w,t,h),mat,r)
    bays=[(-7.54,-2.5),(-2.5,-1.04),(1.04,2.5),(2.5,7.54)]
    if side==1:bays[1:3]=[(-2.5,2.5)]
    for a,b in bays:
        w=b-a-.015
        x=(a+b)*.5
        panel('Waist pressing',x,1.639,1.812,w,.175,.738,ivory,.033)
        panel('Enamel stripe',x,1.724,1.757,w,.024,.271,oxide,.008)
        panel('Weather strip',x,1.691,2.206,w,.104,.068,seal,.022)
        panel('Extruded drip rail',x,1.756,2.18,w,.028,.039,steel,.007)
        panel('Upper return',x,1.607,3.703,w,.224,.238,ivory,.046)
        panel('Upper rebate',x,1.596,3.576,w,.191,.061,seal,.014)
        for k in range(1 if w<2.0 else 3):
            span=(b-a)/(1 if w<2.0 else 3)
            station=a+span*(k+.5)
            panel('Pressed access panel',station,1.804,1.029,span-.025,.052,.47,ivory,.013)
            panel('Grip recess',station,1.832,1.151,.136,.014,.039,seal,.004)
            panel('Grip',station,1.841,1.157,.11,.013,.012,steel,.004)
            for dx in (-.39,.39):
                panel('Keeper',station+span*dx,1.832,.905,.054,.015,.024,dark,.004)
            if k:
                panel('Intermediate rubber',station-.5*span,1.527,2.893,.091,.084,1.382,seal,.017)
                panel('Pillar cover',station-.5*span,1.605,2.893,.051,.093,1.382,dark,.012)
    for x in (-7.49,-2.5,2.5,7.49):
        panel('Window boot',x,1.536,2.907,.266,.125,1.46,seal,.038)
        panel('Window pier',x,1.625,2.906,.181,.177,1.46,ivory,.042)
        panel('Drain',x,1.702,2.322,.07,.027,.053,dark,.008)
    for x in (-5.04,0,5.04):
        panel('Roof coaming',x,1.845,4.064,5.022,.051,.311,ivory,.018)
        panel('Drip moulding',x,1.823,3.871,5.025,.127,.062,dark,.016)
    if side==-1:
        for s in (-1,1):
            panel('Entry reveal',s*1.068,1.593,2.637,.153,.207,2.325,seal,.027)
            panel('Entry pier',s*1.117,1.693,2.637,.154,.128,2.325,ivory,.032)
            panel('Weather lip',s*1.024,1.718,2.58,.027,.046,2.16,seal,.008)
            panel('Stripe return',s*1.115,1.759,1.757,.158,.013,.27,oxide,.006)
            panel('Strike',s*1.026,1.695,2.532,.041,.074,.464,steel,.013)
        panel('Threshold light return',0,1.67,3.754,2.216,.208,.107,ivory,.027)
        panel('Threshold diffuser',0,1.692,3.694,1.842,.059,.023,'LampOpal',.008)

# The wraparound cowl rises to meet the sill of each cab. Its section narrows toward the nose.
for end in (-1,1):
    def section(x,w,z,h,c):
        points=[]
        for yc,zc,start in ((w-c,z+c,-1),(w-c,z+h-c,0),(-w+c,z+h-c,1),(-w+c,z+c,2)):
            for i in range(6):
                a=(start+i/5)*pi*.5
                points.append((end*x,yc+c*cos(a),zc+c*sin(a)))
        return points
    sections=[(7.525,1.706,1.406,.839,.095),(8.5,1.659,1.337,.862,.108),
              (9.44,1.507,1.245,.833,.149),(9.978,1.258,1.103,.852,.175),
              (10.351,1.074,.993,.751,.193),(10.542,.914,.974,.626,.143)]
    def blend(a,b,c,d,t):
        return tuple((1-t)*b[i]+t*c[i]+t*(1-t)*((1-t)*(2*b[i]-a[i]-c[i])+
                    t*(2*c[i]-b[i]-d[i]))*.5 for i in range(5))
    rings=[blend(sections[max(0,i-1)],a,b,sections[min(len(sections)-1,i+2)],t)
           for i,(a,b) in enumerate(zip(sections,sections[1:])) for t in (0.,.3333,.6667)]+[sections[-1]]
    loft('Formed driving end',[section(*ring) for ring in rings],ivory,.012)
    for s in (-1,1):
        def wrap(x,w,z,h,c):
            mid=1.758-(x-7.525)**2*.052
            return [(end*x,s*(w+y),mid+dz) for y,dz in [(-.031,-.115),(.014,-.115),(.014,.115),(-.031,.115)]]
        loft('Painted sweep',[wrap(*ring) for ring in rings[:-3]],oxide,.005)
        box('Lamp sill',(end*10.533,s*.49,1.251),(.116,.58,.234),seal,.053)
        for i in (-1,1):
            y=s*(.49+.121*i)
            tube('Lamp rim',(end*10.575,y,1.254),(end*10.627,y,1.254),.096,steel,32,.005)
            tube('Deep gasket',(end*10.618,y,1.254),(end*10.629,y,1.254),.085,seal,32,.002)
            tube('Opal lens',(end*10.625,y,1.254),(end*10.636,y,1.254),.069,'LampOpal',32,.005)
        box('Cab screen pillar',(end*9.372,s*1.34,2.783),(.199,.138,1.98),ivory,.043,
            Matrix.Rotation(-end*.386,3,'Y')@Matrix.Rotation(-s*.22,3,'X'))
    box('Centre glass joint',(end*9.337,0,2.84),(.105,.052,1.876),seal,.012,Matrix.Rotation(-end*.392,3,'Y'))
    box('Buffer return',(end*10.413,0,.823),(.238,1.687,.217),dark,.052)
export('ExpressCoachwork')
