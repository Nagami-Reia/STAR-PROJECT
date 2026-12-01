"""Generate both cooked proxy materials from the shared orbit shader."""
from pathlib import Path

import unreal as u

EDIT = u.MaterialEditingLibrary
FOLDER = "/Game/Survey/Orbit"
SOURCE = Path(__file__).resolve().parent / "SurfaceShaders" / "PlanetProxy.ush"


def generate(name, shell):
    path = FOLDER + "/" + name
    material = u.EditorAssetLibrary.load_asset(path) if u.EditorAssetLibrary.does_asset_exist(path) else None
    if material is None:
        material = u.AssetToolsHelpers.get_asset_tools().create_asset(
            name, FOLDER, u.Material, u.MaterialFactoryNew()
        )
    if material is None:
        raise RuntimeError(f"Could not create {path}")
    EDIT.delete_all_material_expressions(material)
    material.set_editor_property("shading_model", u.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("blend_mode", u.BlendMode.BLEND_ADDITIVE if shell else u.BlendMode.BLEND_OPAQUE)
    material.set_editor_property("two_sided", False)

    custom = EDIT.create_material_expression(material, u.MaterialExpressionCustom, -300, 0)
    custom.set_editor_property("output_type", u.CustomMaterialOutputType.CMOT_FLOAT3)
    call = (
        "return Proxy.proxyLimb(n, v, sun, Optical, Atmosphere, Art, Weather, WeatherTime);"
        if shell else
        "float footprint = max(length(ddx(n)), length(ddy(n)));\n"
        "float detail = 1. - smoothstep(.008, .030, footprint);\n"
        "float3 a = Proxy.proxyAlbedo(n, SharedAlbedo, Lowland.rgb, Highland.rgb, MockStyle, Art.y, detail);\n"
        "float3 ground = Proxy.proxySurface(n, v, sun, a, Optical, Atmosphere, Art);\n"
        "return Proxy.weatherOverSurface(ground, n, v, sun, Weather, WeatherTime);"
    )
    # Custom material expressions are compiled inside a function. HLSL local
    # struct methods let both materials use the same checkout-owned source.
    weather = SOURCE.with_name("PlanetWeather.ush").read_text(encoding="utf-8")
    custom.set_editor_property("code", "struct OrbitFunctions {\n" + weather + SOURCE.read_text(encoding="utf-8") +
        "\n};\nOrbitFunctions Proxy;\nfloat3 n = normalize(NormalWS);\n"
        "float3 v = normalize(ViewWS);\nfloat3 sun = normalize(ToStar.xyz);\n" + call)

    params = {
        "NormalWS": (u.MaterialExpressionPixelNormalWS, ""),
        "ViewWS": (u.MaterialExpressionCameraVectorWS, ""),
        "ToStar": (u.MaterialExpressionVectorParameter, "RGB"),
        "Optical": (u.MaterialExpressionVectorParameter, "RGB"),
        "Atmosphere": (u.MaterialExpressionVectorParameter, "RGB"),
        "Art": (u.MaterialExpressionVectorParameter, "RGB"),
        "Weather": (u.MaterialExpressionVectorParameter, "RGB"),
        "WeatherTime": (u.MaterialExpressionTime, ""),
    }
    if not shell:
        params.update({
            "SharedAlbedo": (u.MaterialExpressionVertexColor, "RGB"),
            "Lowland": (u.MaterialExpressionVectorParameter, "RGB"),
            "Highland": (u.MaterialExpressionVectorParameter, "RGB"),
            "MockStyle": (u.MaterialExpressionScalarParameter, ""),
        })
    # Material vector parameters expose separate RGB and alpha outputs.
    split_alpha = {"Optical", "Atmosphere", "Art", "Weather"}
    inputs = []
    nodes = {}
    for index, (key, (cls, output)) in enumerate(params.items()):
        node = EDIT.create_material_expression(material, cls, -800, index * 145)
        if cls in (u.MaterialExpressionVectorParameter, u.MaterialExpressionScalarParameter):
            node.set_editor_property("parameter_name", key)
        if key in split_alpha:
            append = EDIT.create_material_expression(material, u.MaterialExpressionAppendVector, -560, index * 145)
            assert EDIT.connect_material_expressions(node, "RGB", append, "A")
            assert EDIT.connect_material_expressions(node, "A", append, "B")
            node, output = append, ""
        pin = u.CustomInput()
        pin.set_editor_property("input_name", key)
        inputs.append(pin)
        nodes[key] = (node, output)
    custom.set_editor_property("inputs", inputs)
    for key, (node, output) in nodes.items():
        assert EDIT.connect_material_expressions(node, output, custom, key), key

    assert EDIT.connect_material_property(custom, "", u.MaterialProperty.MP_EMISSIVE_COLOR)
    if shell:
        opacity = EDIT.create_material_expression(material, u.MaterialExpressionConstant, -300, 250)
        opacity.set_editor_property("r", 1.)
        assert EDIT.connect_material_property(opacity, "", u.MaterialProperty.MP_OPACITY)
    EDIT.recompile_material(material)
    assert u.EditorAssetLibrary.save_loaded_asset(material, False), path
    u.log("PLANET_PROXY_MATERIAL_SAVED " + path)


generate("M_PlanetProxy", False)
generate("M_PlanetProxyAtmosphere", True)
