"""Apply the shared reflectance and lighting pass after the base family imports."""
from pathlib import Path
import runpy
import unreal as u

tools = Path(__file__).resolve().parents[1]
helpers = runpy.run_path(str(tools / 'Art/InstallFinishes.py'))
load, change = helpers['load'], helpers['change']
E, L, P = u.MaterialEditingLibrary, u.EditorAssetLibrary, u.MaterialProperty

def graph(m, prop, kind):
    n = E.get_material_property_input_node(m, prop)
    if not isinstance(n, kind):
        raise TypeError(f'{m.get_name()} {prop} has unexpected input {n}')
    return n

def commit(m):
    E.recompile_material(m)
    if not L.save_loaded_asset(m, False):
        raise RuntimeError('Could not save ' + m.get_name())

def port():
    # Illumination of opaque structures comes from the local key and the radiance
    # captured on the current planet. Only light fittings and rooms emit.
    for label in ('Asphalt','Concrete','Alloy','Bronze','Shell','Paint','Plaza','Canopy','Glass','AmberLight','IceLight'):
        m = load('/Game/Survey/Port/M_' + label)
        if label == 'Glass':
            n = graph(m,P.MP_EMISSIVE_COLOR,u.MaterialExpressionCustom)
            n.set_editor_property('code',(tools/'SurfaceShaders/Facade.ush').read_text(encoding='utf-8-sig'))
        else:
            n = graph(m,P.MP_EMISSIVE_COLOR,u.MaterialExpressionConstant3Vector)
            energy = {'IceLight':(.195,.53,.61), 'AmberLight':(1.12,.405,.081)}.get(label,(0.,0.,0.))
            n.set_editor_property('constant',u.LinearColor(*energy,1.))
        if label not in ('IceLight','AmberLight'):
            color = graph(m,P.MP_BASE_COLOR,u.MaterialExpressionCustom)
            code = color.get_editor_property('code')
            # Limit very bright scan speckle without changing the registered paint masks.
            code = code.replace(',.45,1.9)',',.64,1.43)')
            color.set_editor_property('code',code)
        commit(m)

def workshop():
    # Damped dye variation on rolled panels. Chips follow the baked mask rather
    # than the screen derivative of the scan, so the wear stays put in motion.
    for name in ('M_LayeredGlazing','M_LayeredIndustrial'):
        m=load('/Game/Survey/Workshop/Finishes/'+name)
        color=graph(m,P.MP_BASE_COLOR,u.MaterialExpressionCustom)
        surface=next(x for x in E.get_inputs_for_material_expression(m,color)
                     if isinstance(x,u.MaterialExpressionCustom) and 'Mask.x' in x.get_editor_property('code'))
        surface.set_editor_property('code',"""
float3 lo=GetPrimitiveData(Parameters).LocalObjectBoundsMin;
float3 hi=GetPrimitiveData(Parameters).LocalObjectBoundsMax;
float z=saturate((P.z-lo.z)/max(hi.z-lo.z,1.));
float l=dot(C,float3(.2126,.7152,.0722));
float flecks=smoothstep(.10,.65,abs(l/max(.021,Luma)-1.));
float chips=saturate(Mask.x*Baked*Wear*(.16+.84*flecks));
float shelter=saturate((1.-ORM.r)*.62+Mask.y*Baked*.79);
float foot=(1.-smoothstep(0.,max(.01,Height),z))*(.10+.17*flecks);
return float3(chips,saturate(Dirt*(shelter+foot)),l);
""")
        color.set_editor_property('code',"""
float3 substrate=lerp(Paint,pow(saturate(Vertex),2.2),VC);
float3 stain=lerp(S.z,C,.18)/max(.018,Luma);
float3 painted=substrate*clamp(1.+.32*(stain-1.),.70,1.47);
float3 finish=lerp(painted,C,Photo);
finish=lerp(finish,float3(.30,.276,.24),smoothstep(.045,.46,S.x));
return lerp(finish,finish*.65+float3(.051,.033,.019),S.y);
""")
        graph(m,P.MP_ROUGHNESS,u.MaterialExpressionCustom).set_editor_property('code',"""
float clean=lerp(Lo,Hi,saturate(.5+(T.g-.5)*1.12));
return clamp(clean+.19*S.y-.115*S.x,.052,.98);
""")
        if name=='M_LayeredGlazing':
            graph(m,P.MP_OPACITY,u.MaterialExpressionCustom).set_editor_property('code',"""
float facing=abs(dot(normalize(Parameters.TangentToWorld[2].xyz),Parameters.CameraVector));
float grazing=pow(1.-saturate(facing),4.);
return saturate(Alpha*.77+(.5-T.g)*.02+S.y*.085+grazing*.52);
""")
        commit(m)
    for name,hue,lo,hi in (
        ('PressureIvory',(.365,.349,.312),.38,.59),
        ('ArchiveTeal',(.039,.083,.079),.35,.53),
        ('GripDeck',(.089,.094,.091),.57,.75),
        ('CeramicRadiator',(.36,.35,.295),.49,.72),
        ('PolarisedPane',(.024,.046,.041),.09,.185)):
        change('/Game/Survey/StationArt/Finishes/MI_'+name,
               dict(RoughMin=lo,RoughMax=hi,Glow=0.,VertexPigment=0.,UseMetal=0.),dict(PaintColor=hue))
    for name,tint,lo,hi in (
        ('ServiceIvory',(.47,.442,.387),.36,.61),
        ('GalleryTeal',(.048,.098,.088),.34,.55),
        ('MillSteel',(.24,.252,.242),.34,.565)):
        change('/Game/Survey/SettlementArt/Finishes/MI_'+name,
               dict(RoughMin=lo,RoughMax=hi),dict(PaintColor=tint))

if __name__ == '__main__':
    port()
    workshop()
    runpy.run_path(str(tools/'LaunchFinishes.py'))['pressure_glazing']()
    u.log('REFIT material calibration saved')
