"""Build the field-scale rock, starlight and night-horizon materials in Unreal."""
import unreal as ue

edit = ue.MaterialEditingLibrary
assets = ue.EditorAssetLibrary


def expression(mat, cls, x, y):
    return edit.create_material_expression(mat, cls, x, y)


def custom(mat, source, inputs):
    shader = expression(mat, ue.MaterialExpressionCustom, -240, 0)
    pins = []
    for name, _, _ in inputs:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    shader.set_editor_property("inputs", pins)
    shader.set_editor_property("output_type", ue.CustomMaterialOutputType.CMOT_FLOAT3)
    shader.set_editor_property("code", source)
    for name, node, output in inputs:
        assert edit.connect_material_expressions(node, output, shader, name), name
    return shader


def finish(mat):
    edit.recompile_material(mat)
    assert assets.save_loaded_asset(mat, False)


FIELD_RELIEF = """
        const float turn = 6.28318530718 / 1024.;
        float3 p = float3(XY,Z.x);
        float a = turn*dot(p,float3(240.,416.,184.));
        float b = turn*dot(p,float3(-104.,80.,336.));
        float bend = sin(turn*dot(p,float3(15.,-29.,19.)));
        float h;
        if (Body < 1.5) {
            h = .035*sin(a + 1.4*bend) + .009*sin(2.*a+bend);
        } else if (Body < 2.5) {
            float shear = sin(turn*dot(p,float3(64.,-96.,48.))+.8*sin(turn*dot(p,float3(27.,13.,-43.))));
            float joint = min(abs(sin(.25*a+.98*bend+.55*shear)),abs(sin(.5*b-.71*bend+.35*cos(.25*a+.9*shear))));
            h = -.073*(1.-smoothstep(.02,.22,joint)) + .010*sin(.5*a);
        } else {
            float rope = .5+.5*cos(b+1.75*sin(.5*a+bend));
            h = .083*rope*rope*rope + .012*sin(.5*a-b);
        }
        float3 n = normalize(Parameters.TangentToWorld[2]);
        float3 dx = ddx(p), dy = ddy(p);
        float3 across = cross(dy,n), along = cross(n,dx);
        float det = dot(dx,across);
        float weight = 1.-smoothstep(.12,1.1,max(length(dx),length(dy)));
        float3 slope = (ddx(h)*across + ddy(h)*along) * sign(det)/max(abs(det),.000001);
        return normalize(n-weight*slope);
    """


def build_ground(surface):
    surface.set_editor_property("tangent_space_normal", False)
    tint = expression(surface, ue.MaterialExpressionVertexColor, -720, 0)
    xy = expression(surface, ue.MaterialExpressionTextureCoordinate, -720, 160)
    z = expression(surface, ue.MaterialExpressionTextureCoordinate, -720, 320)
    z.set_editor_property("coordinate_index", 1)
    grain = custom(surface, """
        struct Grain {
            float hash(float3 p) {
                p = frac(p * .1031); p += dot(p, p.yzx + 33.33);
                return frac((p.x + p.y) * p.z);
            }
            float noise(float3 q, float period) {
                float3 i = floor(q), f = frac(q); f = f*f*(3.-2.*f);
                float n = 0.;
                [unroll] for (int k = 0; k < 8; ++k) {
                    float3 b = float3(k&1, (k>>1)&1, (k>>2)&1);
                    float3 cell = i+b; cell -= period*floor(cell/period);
                    float3 w = lerp(1.-f, f, b);
                    n += hash(cell)*w.x*w.y*w.z;
                }
                return n;
            }
        };
        Grain g;
        float3 p = float3(XY, Z.x);
        float footprint = max(length(ddx(p)), length(ddy(p)));
        float beds = lerp(g.noise(p*.125,128.),.5,smoothstep(2.,8.,footprint));
        float grit = lerp(g.noise(p*4.,4096.),.5,smoothstep(.06,.25,footprint));
        return Tint.rgb * (.62 + .65*beds + .28*(grit-.5));
    """, [("Tint", tint, ""), ("XY", xy, ""), ("Z", z, "")])
    assert edit.connect_material_property(grain, "", ue.MaterialProperty.MP_BASE_COLOR)
    facies = expression(surface, ue.MaterialExpressionScalarParameter, -960, 510)
    facies.set_editor_property("parameter_name", "SurfaceFacies")
    facies.set_editor_property("default_value", 1.)
    relief = custom(surface, FIELD_RELIEF, [("XY", xy, ""), ("Z", z, ""), ("Body", facies, "")])
    assert edit.connect_material_property(relief, "", ue.MaterialProperty.MP_NORMAL)
    rough = expression(surface, ue.MaterialExpressionConstant, -280, 220)
    rough.set_editor_property("r", .92)
    assert edit.connect_material_property(rough, "", ue.MaterialProperty.MP_ROUGHNESS)


def build_stars(stars):
    stars.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    stars.set_editor_property("blend_mode",ue.BlendMode.BLEND_ADDITIVE)
    stars.set_editor_property("two_sided",True)
    level = expression(stars, ue.MaterialExpressionScalarParameter, -760, 0)
    level.set_editor_property("parameter_name", "StarLevel")
    level.set_editor_property("default_value", 1.)
    coords=expression(stars,ue.MaterialExpressionTextureCoordinate,-760,180)
    colour=expression(stars,ue.MaterialExpressionVertexColor,-760,320)
    starlight=custom(stars,"""
        float2 p=2.*UV-1.;
        float r2=dot(p,p);
        float energy=.19+1.95*Intensity;
        float width=max(.013,.16*dot(fwidth(p),fwidth(p)));
        float psf=exp2(-6.4*r2/(1.+width))/(1.+width);
        float halo=.082*Intensity*exp2(-3.8*r2);
        return Level*StarTint*energy*(psf+halo)*(1.-smoothstep(.67,1.,r2));
    """,[("Level",level,""),("UV",coords,""),("StarTint",colour,""),("Intensity",colour,"A")])
    assert edit.connect_material_property(starlight, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)


def build_horizon(night):
    night.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    night.set_editor_property("blend_mode", ue.BlendMode.BLEND_ADDITIVE)
    night.set_editor_property("two_sided", True)
    view = expression(night, ue.MaterialExpressionCameraVectorWS, -700, 0)
    up = expression(night, ue.MaterialExpressionVectorParameter, -700, 155)
    up.set_editor_property("parameter_name", "LocalUp")
    up.set_editor_property("default_value", ue.LinearColor(0.,0.,1.,1.))
    night_level = expression(night, ue.MaterialExpressionScalarParameter, -700, 310)
    night_level.set_editor_property("parameter_name", "NightLevel")
    night_level.set_editor_property("default_value", 1.)
    background = custom(night, """
        float zenith = saturate(dot(-normalize(ViewDir), normalize(Up.rgb)));
        return Level*lerp(float3(.0023,.0030,.0042),float3(.0008,.0011,.0018),zenith);
    """, [("ViewDir",view,""),("Up",up,""),("Level",night_level,"")])
    assert edit.connect_material_property(background, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)
    opacity = expression(night, ue.MaterialExpressionConstant, -250, 240)
    opacity.set_editor_property("r", 1.)
    assert edit.connect_material_property(opacity, "", ue.MaterialProperty.MP_OPACITY)


for name, build in (("M_FieldRegolith", build_ground),
                    ("M_SurveyStarlight", build_stars),
                    ("M_NightHorizon", build_horizon)):
    path = "/Game/Survey/" + name
    if assets.does_asset_exist(path):
        mat = ue.load_asset(path)
        assert mat
        if name=="M_SurveyStarlight":
            active = edit.get_material_property_input_node(mat,ue.MaterialProperty.MP_EMISSIVE_COLOR)
            if not isinstance(active,ue.MaterialExpressionCustom) or 'StarTint' not in active.get_editor_property('code'):
                build(mat)
                finish(mat)
        if name == "M_FieldRegolith":
            normal = edit.get_material_property_input_node(mat, ue.MaterialProperty.MP_NORMAL)
            assert isinstance(normal, ue.MaterialExpressionCustom), "Missing field relief material node"
            if normal.get_editor_property("code") != FIELD_RELIEF:
                normal.set_editor_property("code", FIELD_RELIEF)
                finish(mat)
        continue
    mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(name, "/Game/Survey", ue.Material, ue.MaterialFactoryNew())
    assert mat
    build(mat)
    finish(mat)
ue.log("FIELD_SURFACE_MATERIALS_SAVED")
