"""Regenerate Meridian's native volume material in the Unreal Editor."""
from pathlib import Path

import unreal as u

name = "M_BasinCloud"
folder = "/Game/Survey/Atmosphere"
asset = folder + "/" + name
edit = u.MaterialEditingLibrary
assets = u.EditorAssetLibrary
m = assets.load_asset(asset) if assets.does_asset_exist(asset) else None
if m is None:
    m = u.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, u.Material, u.MaterialFactoryNew())
if m is None:
    raise RuntimeError(f"Could not create {asset}")
edit.delete_all_material_expressions(m)
m.set_editor_property("used_with_volumetric_cloud", True)
m.set_editor_property("blend_mode", u.BlendMode.BLEND_ADDITIVE)
m.set_editor_property("material_domain", u.MaterialDomain.MD_VOLUME)


def node(cls, x, y):
    return edit.create_material_expression(m, cls, x, y)


shader_folder = Path(__file__).resolve().parent / "SurfaceShaders"
source = "\n".join((shader_folder / name).read_text(encoding="utf-8")
                   for name in ["PlanetWeather.ush", "MeridianWeatherVolume.ush"])
density = node(u.MaterialExpressionCustom, -300, 0)
density.set_editor_property("output_type", u.CustomMaterialOutputType.CMOT_FLOAT1)
density.set_editor_property("code", "struct WeatherFunctions {\n" + source + """
};
WeatherFunctions W;
float3 km = (P - Center) * .00001;
return W.meridianWeatherDensity(km, Radius, Weather, Seconds);
""")
params = [
    ("P", u.MaterialExpressionWorldPosition, "", None, None),
    ("Seconds", u.MaterialExpressionTime, "", None, None),
    ("Center", u.MaterialExpressionVectorParameter, "RGB", "PlanetCenterCm", u.LinearColor(0, 0, 0, 0)),
    ("Radius", u.MaterialExpressionScalarParameter, "", "PlanetRadiusKm", 1500.),
    ("Weather", u.MaterialExpressionVectorParameter, "RGB", "Weather", u.LinearColor(.51, 21000, 0, 4.7)),
]
pins, nodes = [], []
for index, (key, cls, output, param, default) in enumerate(params):
    pin = u.CustomInput()
    pin.set_editor_property("input_name", key)
    pins.append(pin)
    src = node(cls, -800, index * 142)
    if param:
        src.set_editor_property("parameter_name", param)
        src.set_editor_property("default_value", default)
    nodes.append((src, output, key))

# Weather uses a fourth component for the altitude in kilometres.
src, _, key = nodes[-1]
vector = node(u.MaterialExpressionAppendVector, -535, 545)
assert edit.connect_material_expressions(src, "RGB", vector, "A")
assert edit.connect_material_expressions(src, "A", vector, "B")
nodes[-1] = (vector, "", key)
density.set_editor_property("inputs", pins)
for src, output, key in nodes:
    assert edit.connect_material_expressions(src, output, density, key), key
assert edit.connect_material_property(density, "", u.MaterialProperty.MP_SUBSURFACE_COLOR)

albedo = node(u.MaterialExpressionConstant3Vector, -300, -160)
albedo.set_editor_property("constant", u.LinearColor(.79,.735,.65,1))
assert edit.connect_material_property(albedo, "", u.MaterialProperty.MP_BASE_COLOR)
advanced = node(u.MaterialExpressionVolumetricAdvancedMaterialOutput, 0, 180)
advanced.set_editor_property("ray_march_volume_shadow", False)
ambient = node(u.MaterialExpressionMultiply, -60, 340)
tint = node(u.MaterialExpressionConstant3Vector, -300, 360)
tint.set_editor_property("constant", u.LinearColor(.11,.10,.087,1))
assert edit.connect_material_expressions(density, "", ambient, "A")
assert edit.connect_material_expressions(tint, "", ambient, "B")
assert edit.connect_material_property(ambient, "", u.MaterialProperty.MP_EMISSIVE_COLOR)
edit.recompile_material(m)
assert assets.save_loaded_asset(m, False)
u.log("MERIDIAN_CLOUD_SAVED")
