"""Small upper-body articulations on the two existing posed counter meshes."""
import unreal as ue

ed = ue.MaterialEditingLibrary
prop = ue.MaterialProperty.MP_WORLD_POSITION_OFFSET
folder = "/Game/Survey/FieldPersonnel/"
label = "Desk and archive head, brow and collar motion"
# Local bind positions in centimetres. The counter model is offset from its
# origin, so the centre of the local bounds disambiguates both poses even
# for the shared lash and dental sections. Feet and supported hands stay put.
motion = r"""
float3 centre = (LocalMin+LocalMax)*.5;
bool desk = abs(centre.y)>30.;
float3 neck = desk ? float3(-11.9,-54.,138.) : float3(-.9,-.3,147.6);
float3 nose = desk ? float3(-21.05,-53.19,151.65) : float3(-9.68,-1.02,161.37);
float3 p = LocalCm;
float3 toward = Visitor-nose;
float visitorRange = length(toward);
float nearWeight = (1.-smoothstep(360.,805.,visitorRange))*smoothstep(0.,65.,-toward.x);
float clarity = 1.-smoothstep(1050.,1950.,visitorRange);
float t = Seconds+(desk?1.65:4.17);
float breathe = sin(1.51*t+.18*sin(.88*t));
float pause = smoothstep(.40,.85,sin(1.10*t+.74*sin(.56*t)));
float greeting = nearWeight*(.90-.39*pause);
float yaw = lerp(.080*sin(1.3*t),clamp(-toward.y/max(85.,-toward.x),-.42,.42)+(desk?.16:-.09),greeting);
float pitch = lerp(-.158-.072*pause,clamp(toward.z/max(95.,-toward.x),-.13,.11)+.039,greeting);
pitch += .011*breathe+.021*sin(2.24*t)*pause;
float3 eye = desk ? (p.y < -53.19 ? float3(-21.709,-56.303,151.630) : float3(-20.384,-50.08,151.676))
                  : (p.y < -1.02 ? float3(-9.237,-4.17,161.535) : float3(-10.129,2.124,161.205));
float3 e = p-eye;
float cycle = frac(.238*t+.046*sin(.81*t)+.027*sin(1.68*t));
float blink = smoothstep(.0,.018,cycle)*(1.-smoothstep(.024,.059,cycle));
__EYES__
// Blend the neck rotation into the collar, with the same weights for
// hair, eyelids, eyes and teeth. Avoid a seam across material boundaries.
float neckWeight = smoothstep(-5.8,3.45,p.z-neck.z);
float3 d = p-neck;
float st,ct;
sincos(pitch*neckWeight,st,ct);
d.xz = float2(ct*d.x+st*d.z,-st*d.x+ct*d.z);
sincos(yaw*neckWeight,st,ct);
d.xy = float2(ct*d.x-st*d.y,st*d.x+ct*d.y);
float support = smoothstep(-34.,-6.,p.z-neck.z);
float3 shift = support*float3(.27*breathe-.65*greeting,.52*sin(.67*t),.28*breathe+.26*greeting);
return TransformLocalVectorToWorld(Parameters,clarity*(d+neck+shift-LocalCm));
"""
# Follow the globe as the lids travel, including the thin eyelash cards.
lids = r"""
float mask = (1.-smoothstep(1.04,1.65,abs(e.y)))*(1.-smoothstep(.98,1.82,abs(e.z)));
mask *= 1.-smoothstep(-.90,-.25,e.x);
float seam = -.52;
float z = lerp(e.z,seam,blink*mask);
float shell = sqrt(max(0.,1.45*1.45-e.y*e.y-z*z));
p.x -= blink*mask*max(0.,shell+e.x+.035);
p.z = eye.z+z;
"""
eyes = r"""
float gaze = greeting*.038*sin(t*1.72);
p.xy = eye.xy+float2(e.x*cos(gaze)-e.y*sin(gaze),e.x*sin(gaze)+e.y*cos(gaze));
"""

def make(m, cls, x, y, **args):
    n = ed.create_material_expression(m, cls, x, y)
    for k, v in args.items():
        n.set_editor_property(k, v)
    return n

def install(name):
    m = ue.load_asset(folder+"M_Staff"+name)
    assert isinstance(m,ue.Material),name
    n = ed.get_material_property_input_node(m, prop)
    if n:
        assert isinstance(n,ue.MaterialExpressionCustom) and n.get_editor_property("desc")==label
    else:
        n = make(m,ue.MaterialExpressionCustom,-360,1120,desc=label,
                 output_type=ue.CustomMaterialOutputType.CMOT_FLOAT3)
        local = make(m,ue.MaterialExpressionPreSkinnedPosition,-870,1060)
        bounds = make(m,ue.MaterialExpressionObjectLocalBounds,-870,1160)
        t = make(m,ue.MaterialExpressionTime,-870,1470)
        lens = make(m,ue.MaterialExpressionCameraPositionWS,-1170,1330)
        space = ue.MaterialPositionTransformSource
        cam = make(m,ue.MaterialExpressionTransformPosition,-870,1330,
                   transform_source_type=space.TRANSFORMPOSSOURCE_WORLD,
                   transform_type=space.TRANSFORMPOSSOURCE_LOCAL)
        assert ed.connect_material_expressions(lens,"",cam,"")
        values = [("LocalCm",local,""),("LocalMin",bounds,"Min"),("LocalMax",bounds,"Max"),
                  ("Visitor",cam,""),("Seconds",t,"")]
        pins=[]
        for key,_,_ in values:
            pin=ue.CustomInput()
            pin.set_editor_property("input_name",key)
            pins.append(pin)
        n.set_editor_property("inputs",pins)
        for key,src,out in values:
            assert ed.connect_material_expressions(src,out,n,key),key
        assert ed.connect_material_property(n,"",prop)
    n.set_editor_property("code",motion.replace("__EYES__",lids if name in ("Skin","Lash") else eyes if name=="Eye" else ""))
    ed.recompile_material(m)
    return m

updated = [install(name) for name in ("Skin","Eye","Lash","Plain","Cloth")]
for material in updated:
    assert ue.EditorAssetLibrary.save_loaded_asset(material,False)
    ue.log("REFIT staff motion "+material.get_name())
