"""Rebuild the Meridian quarry mesh and its authored surfaces in the Unreal Editor."""
import argparse
import json
from pathlib import Path
import runpy

import unreal as ue


ROOT = Path(__file__).resolve().parents[1] / "ArtSource/Quarry04"
DEST = "/Game/Survey/Geology/Quarry04"
EDIT = ue.MaterialEditingLibrary
LIB = ue.EditorAssetLibrary


def save(asset):
    if not LIB.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError(f"Could not save {asset.get_path_name()}")


def asset_of_type(name, kind, factory):
    path = f"{DEST}/{name}"
    asset = LIB.load_asset(path) if LIB.does_asset_exist(path) else None
    if asset is None:
        asset = ue.AssetToolsHelpers.get_asset_tools().create_asset(name, DEST, kind, factory)
    if not isinstance(asset, kind):
        raise TypeError(f"Expected {kind.__name__} at {path}")
    return asset


def import_map(name, normal):
    path = ROOT / (name + ".png")
    task = ue.AssetImportTask()
    task.filename = str(path.resolve(strict=True))
    task.destination_path = DEST
    task.automated = True
    task.replace_existing = True
    task.save = False
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = LIB.load_asset(f"{DEST}/{name}")
    if not isinstance(texture, ue.Texture2D):
        raise ValueError(f"Texture import failed for {path}")
    texture.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_NORMALMAP
                                if normal else ue.TextureCompressionSettings.TC_MASKS)
    texture.set_editor_property("srgb", False)
    texture.set_editor_property("flip_green_channel", normal)
    if not normal:
        texture.set_editor_property("address_x", ue.TextureAddress.TA_CLAMP)
        texture.set_editor_property("address_y", ue.TextureAddress.TA_CLAMP)
    save(texture)
    return texture


def connect(output, channel, node, pin):
    if not EDIT.connect_material_expressions(output, channel, node, pin):
        raise ValueError(f"Could not connect {output.get_name()} to {node.get_name()}.{pin}")


def make_master(occlusion, rock):
    master = asset_of_type("M_QuarryBasalt", ue.Material, ue.MaterialFactoryNew())
    EDIT.delete_all_material_expressions(master)

    def node(kind, x, y):
        return EDIT.create_material_expression(master, kind, x, y)

    def scalar(name, default, x, y):
        param = node(ue.MaterialExpressionScalarParameter, x, y)
        param.set_editor_property("parameter_name", name)
        param.set_editor_property("default_value", default)
        return param

    def sample(name, texture, sampler, x, y):
        param = node(ue.MaterialExpressionTextureSampleParameter2D, x, y)
        param.set_editor_property("parameter_name", name)
        param.set_editor_property("texture", texture)
        param.set_editor_property("sampler_type", sampler)
        return param

    weathering = node(ue.MaterialExpressionVertexColor, -900, -265)
    # This FBX stores its weathering attribute as sRGB bytes. The vertex factory exposes their normalized values.
    linear = node(ue.MaterialExpressionCustom, -650, -265)
    paint = ue.CustomInput()
    paint.set_editor_property("input_name", "Paint")
    linear.set_editor_property("inputs", [paint])
    linear.set_editor_property("output_type", ue.CustomMaterialOutputType.CMOT_FLOAT3)
    linear.set_editor_property("include_file_paths", ["/Engine/Private/GammaCorrectionCommon.ush"])
    linear.set_editor_property("code", "return sRGBToLinear(Paint.rgb);")
    connect(weathering, "", linear, "Paint")
    atlas = node(ue.MaterialExpressionTextureCoordinate, -900, 0)
    atlas.set_editor_property("coordinate_index", 1)
    ao = sample("OcclusionAtlas", occlusion, ue.MaterialSamplerType.SAMPLERTYPE_MASKS, -650, 0)
    connect(atlas, "", ao, "")
    colour = node(ue.MaterialExpressionMultiply, -340, -120)
    connect(linear, "", colour, "A")
    connect(ao, "R", colour, "B")

    normal = sample("DetailNormal", rock, ue.MaterialSamplerType.SAMPLERTYPE_NORMAL, -890, 400)
    flat = node(ue.MaterialExpressionConstant3Vector, -890, 250)
    flat.set_editor_property("constant", ue.LinearColor(0, 0, 1, 1))
    blend = node(ue.MaterialExpressionLinearInterpolate, -520, 355)
    connect(flat, "", blend, "A")
    connect(normal, "RGB", blend, "B")
    connect(scalar("NormalStrength", 0.6, -890, 650), "", blend, "Alpha")
    unit = node(ue.MaterialExpressionNormalize, -320, 355)
    connect(blend, "", unit, "")
    for expression, output in (
        (colour, ue.MaterialProperty.MP_BASE_COLOR),
        (unit, ue.MaterialProperty.MP_NORMAL),
        (scalar("SurfaceRoughness", 0.86, -310, 100), ue.MaterialProperty.MP_ROUGHNESS),
        (scalar("SpecularLevel", 0.4, -310, 210), ue.MaterialProperty.MP_SPECULAR),
    ):
        if not EDIT.connect_material_property(expression, "", output):
            raise ValueError(f"Could not connect {output} on the quarry material")
    EDIT.recompile_material(master)
    save(master)
    return master


def import_quarry(receipt):
    ao = import_map("QuarryBasalt_AO", False)
    normals = {kind: import_map("QuarryBasalt_DetailNormal_" + kind, True) for kind in ("Rock", "Sawn")}
    master = make_master(ao, normals["Rock"])
    report = json.loads((ROOT / "QuarryBasalt_BuildReport.json").read_text(encoding="utf-8"))
    for slot, finish in report["materials"].items():
        instance = asset_of_type("MI_" + slot, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
        EDIT.set_material_instance_parent(instance, master)
        EDIT.set_material_instance_texture_parameter_value(instance, "DetailNormal", normals[finish["normal"]])
        EDIT.set_material_instance_scalar_parameter_value(instance, "SurfaceRoughness", finish["roughness"])
        EDIT.set_material_instance_scalar_parameter_value(instance, "SpecularLevel", finish["specular"])
        EDIT.set_material_instance_scalar_parameter_value(instance, "NormalStrength", finish["strength"])
        EDIT.update_material_instance(instance)
        save(instance)
    importer = runpy.run_path(str(Path(__file__).with_name("ImportSurveyMeshes.py")))
    importer["import_family"](ROOT / "Import.json", receipt)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("receipt", type=Path)
    import_quarry(parser.parse_args().receipt.resolve())
