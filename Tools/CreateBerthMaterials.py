"""Build the satin aluminium sandwich panels for the two axial berths in UE."""
import unreal as u

folder = "/Game/Survey/OrbitalStation"
name = "M_AxialComposite"
path = folder + "/" + name
edit = u.MaterialEditingLibrary
prop = u.MaterialProperty
finish_code = """
    float2 p = ST * float2(63, 1740);
    float blur = saturate(1 - 1.7 * fwidth(p.y));
    float striation = frac(52.982 * frac(dot(floor(p), float2(.06711,.00584))));
    return .91 + (striation - .5) * .095 * blur + .15 * (Wear - .5);
"""


def node(cls, x, y, **settings):
    n = edit.create_material_expression(mat, cls, x, y)
    for key, value in settings.items():
        n.set_editor_property(key, value)
    return n


def link(src, target, pin, output=""):
    assert edit.connect_material_expressions(src, output, target, pin)


def finish(src, channel):
    assert edit.connect_material_property(src, "", channel)


if u.EditorAssetLibrary.does_asset_exist(path):
    mat = u.load_asset(path)
    paint = edit.get_material_property_input_node(mat, prop.MP_BASE_COLOR)
    grain = next(n for n in edit.get_inputs_for_material_expression(mat, paint)
                 if isinstance(n, u.MaterialExpressionCustom))
    grain.set_editor_property("code", finish_code)
else:
    mat = u.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, u.Material, u.MaterialFactoryNew())
    # Use a continuous fine finish across the individual folded sheets. Structural
    # seams, rebates and rivets are modelled so their shadows follow the aperture.
    uv = node(u.MaterialExpressionTextureCoordinate, -1000, 120)
    wear = node(u.MaterialExpressionTextureSample, -785, 300,
                texture=u.load_asset(folder + "/T_PlateRough"),
                sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    inputs = []
    for key in ("ST", "Wear"):
        pin = u.CustomInput()
        pin.set_editor_property("input_name", key)
        inputs.append(pin)
    grain = node(u.MaterialExpressionCustom, -495, 125, inputs=inputs,
                 output_type=u.CustomMaterialOutputType.CMOT_FLOAT1, code=finish_code)
    link(uv, grain, "ST")
    link(wear, grain, "Wear", "R")
    paint = node(u.MaterialExpressionMultiply, -255, 0)
    link(node(u.MaterialExpressionVertexColor, -520, -100), paint, "A")
    link(grain, paint, "B")
    finish(paint, prop.MP_BASE_COLOR)
    fill = node(u.MaterialExpressionMultiply, 0, -165, const_b=.128)
    link(paint, fill, "A")
    finish(fill, prop.MP_EMISSIVE_COLOR)
    rough = node(u.MaterialExpressionLinearInterpolate, -225, 330, const_a=.29, const_b=.57)
    link(wear, rough, "Alpha", "R")
    finish(rough, prop.MP_ROUGHNESS)
    finish(node(u.MaterialExpressionConstant, -220, 520, r=.56), prop.MP_METALLIC)
edit.recompile_material(mat)
assert u.EditorAssetLibrary.save_loaded_asset(mat, False)
u.log("Axial composite saved " + path)
