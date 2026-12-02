"""Build the local rock and distant-planet materials used by the planetary terrain."""
import unreal as ue

edit = ue.MaterialEditingLibrary
assets = ue.EditorAssetLibrary


def material(name):
    path = "/Game/Survey/" + name
    existing = ue.load_asset(path) if assets.does_asset_exist(path) else None
    if existing:
        edit.delete_all_material_expressions(existing)
        return existing
    return ue.AssetToolsHelpers.get_asset_tools().create_asset(name, "/Game/Survey", ue.Material, ue.MaterialFactoryNew())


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


orbital = material("M_OrbitalTerrain")
orbital.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
normal = expression(orbital, ue.MaterialExpressionPixelNormalWS, -720, 0)
albedo = expression(orbital, ue.MaterialExpressionVertexColor, -720, 160)
sun = expression(orbital, ue.MaterialExpressionVectorParameter, -720, 320)
sun.set_editor_property("parameter_name", "DirectionToStar")
sun.set_editor_property("default_value", ue.LinearColor(1., 0., 0., 1.))
light = expression(orbital, ue.MaterialExpressionVectorParameter, -720, 480)
light.set_editor_property("parameter_name", "Starlight")
light.set_editor_property("default_value", ue.LinearColor(3.8, 3.4, 3., 1.))
shaded = custom(orbital, """
    float incident = saturate(dot(normalize(N), normalize(StarDir.rgb)));
    return Tint.rgb * (float3(.025, .031, .042) + Sun.rgb * incident);
""", [("N", normal, ""), ("Tint", albedo, ""), ("StarDir", sun, ""), ("Sun", light, "")])
assert edit.connect_material_property(shaded, "", ue.MaterialProperty.MP_EMISSIVE_COLOR)
finish(orbital)

surface = material("M_PlanetaryRegolith")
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
rough = expression(surface, ue.MaterialExpressionConstant, -280, 220)
rough.set_editor_property("r", .92)
assert edit.connect_material_property(rough, "", ue.MaterialProperty.MP_ROUGHNESS)
finish(surface)
ue.log("PLANETARY_MATERIALS_SAVED")
