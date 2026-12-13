"""Starlight, limb darkening and compressed regolith. Run in the full editor."""
from pathlib import Path
import runpy
import unreal as u

tools=Path(__file__).resolve().parents[1]
api=runpy.run_path(str(tools/'CreateFieldSurfaceMaterials.py'))
E,L,P=u.MaterialEditingLibrary,u.EditorAssetLibrary,u.MaterialProperty
expr,custom,finish=api['expression'],api['custom'],api['finish']
folder='/Game/Survey/Geology'
name='M_CompressedSoil'
if L.does_asset_exist(folder+'/'+name):
    m=u.load_asset(folder+'/'+name)
else:m=u.AssetToolsHelpers.get_asset_tools().create_asset(name,folder,u.Material,u.MaterialFactoryNew())
m.set_editor_property('shading_model',u.MaterialShadingModel.MSM_UNLIT)
m.set_editor_property('blend_mode',u.BlendMode.BLEND_MODULATE)
m.set_editor_property('two_sided',True)
# A modulated print retains the sun, shadow and high frequency detail of the soil itself.
uv=expr(m,u.MaterialExpressionTextureCoordinate,-720,0)
age=expr(m,u.MaterialExpressionTextureCoordinate,-720,152)
age.set_editor_property('coordinate_index',1)
kind=expr(m,u.MaterialExpressionVertexColor,-720,298)
clock=expr(m,u.MaterialExpressionTime,-720,409)
stamp=custom(m,"""
    float2 q=UV*2.-1.;
    float edge=abs(q.y);
    float width=lerp(.72,.944,smoothstep(-.58,.18,q.x));
    float toe=smoothstep(.68,.995,abs(q.x));
    float mask=1.-smoothstep(-.09,.03,edge-width+toe*.43);
    float relief=1.-smoothstep(.27,.51,abs(frac(q.x*5.9+edge*.38)-.5));
    float waist=smoothstep(.025,.16,abs(q.x+.26));
    float tread=mask*(.24+.76*relief*waist)*(1.-smoothstep(.934,1.,abs(q.x)));
    float padR=max(abs(q.x),edge)+.32*max(0.,edge+abs(q.x)-1.35);
    float pad=(1.-smoothstep(.87,.986,padR))*(.54+.46*smoothstep(.65,.77,padR));
    float cut=lerp(tread,pad,Kind.r);
    float decay=1.-smoothstep(.07,1.,saturate((Clock-Timing.x)/max(.01,Timing.y)));
    return 1.-lerp(float3(.38,.37,.34),float3(.29,.24,.17),Kind.g)*cut*decay;
""",[("UV",uv,""),("Timing",age,""),("Kind",kind,""),("Clock",clock,"")])
assert E.connect_material_property(stamp,'',P.MP_EMISSIVE_COLOR)
finish(m)
sun=u.load_asset('/Game/Survey/M_Photosphere')
c=E.get_material_property_input_node(sun,P.MP_EMISSIVE_COLOR)
if isinstance(c,u.MaterialExpressionCustom):
    code=c.get_editor_property('code')
    if 'float limb=' in code and 'float mu=' not in code:
        code=code[:code.index('float limb=')]+"""
float mu=saturate(dot(p,normalize(ViewDir)));
float limb=.27+.73*pow(mu,.63);
float3 hot=lerp(float3(3.1,.93,.23),float3(7.2,4.38,2.14),smoothstep(.18,.83,v));
return hot*limb*lerp(float3(1.,.73,.58),1.,mu);
"""
        c.set_editor_property('code',code)
        finish(sun)
u.log('REFIT star field and soil impressions saved')
