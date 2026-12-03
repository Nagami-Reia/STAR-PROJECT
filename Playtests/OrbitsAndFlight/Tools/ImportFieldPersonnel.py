"""Import the MetaHuman-derived civilian field staff as shippable static meshes.

Run in the full editor (MetaHuman plugin NOT required):
  UnrealEditor-Cmd.exe StarProject.uproject -unattended -nosplash -ExecutePythonScript="Tools/ImportFieldPersonnel.py"

Inputs come from ArtSource/FieldPersonnel (BuildFieldPersonnel.py output). Textures and materials go to
/Game/Survey/FieldPersonnel. The desk clerk replaces /Game/Survey/SettlementArt/SurveyDeskClerk in place so
both existing placements keep working; the archivist is /Game/Survey/StationArt/OrbitalArchivist. Both folders
are already always cooked, and the staff materials/textures are cooked as their dependencies. Nothing here
references /MetaHumanCharacter content, so packaged builds do not need the editor-only plugin.
"""
from pathlib import Path
import json
import sys
import unreal as ue

ROOT = Path(__file__).resolve().parents[1]
ART = ROOT / "ArtSource" / "FieldPersonnel"
FOLDER = "/Game/Survey/FieldPersonnel"
TEX = FOLDER + "/Textures"
E = ue.MaterialEditingLibrary
L = ue.EditorAssetLibrary
A = ue.AssetToolsHelpers.get_asset_tools()
P = ue.MaterialProperty
STAFF = {
    "SurveyDeskClerk": "/Game/Survey/SettlementArt",
    "OrbitalArchivist": "/Game/Survey/StationArt",
}


def create(name, folder, cls, factory):
    path = folder + "/" + name
    if L.does_asset_exist(path):
        return ue.load_asset(path)
    return A.create_asset(name, folder, cls, factory)


def import_texture(path, srgb=True, normal=False, mask=False):
    task = ue.AssetImportTask()
    task.filename = str(path)
    task.destination_path = TEX
    task.destination_name = path.stem
    task.automated = True
    task.replace_existing = True
    task.save = False
    A.import_asset_tasks([task])
    tex = ue.load_asset(TEX + "/" + path.stem)
    assert isinstance(tex, ue.Texture2D), path
    if normal:
        tex.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("flip_green_channel", False)
    elif mask:
        tex.set_editor_property("compression_settings", ue.TextureCompressionSettings.TC_MASKS)
        tex.set_editor_property("srgb", False)
    else:
        tex.set_editor_property("srgb", srgb)
    tex.set_editor_property("lod_group", ue.TextureGroup.TEXTUREGROUP_CHARACTER)
    assert L.save_loaded_asset(tex, False)
    return tex


def node(m, cls, x, y, **props):
    n = E.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        n.set_editor_property(k, v)
    return n


def link(a, b, pin, out=""):
    assert E.connect_material_expressions(a, out, b, pin), (a, b, pin, out)


def scalar(m, name, value, x, y):
    return node(m, ue.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=value)


def vector(m, name, rgb, x, y):
    return node(m, ue.MaterialExpressionVectorParameter, x, y, parameter_name=name,
                default_value=ue.LinearColor(rgb[0], rgb[1], rgb[2], 1.))


def texparam(m, name, tex, x, y, sampler=None):
    n = node(m, ue.MaterialExpressionTextureSampleParameter2D, x, y, parameter_name=name, texture=tex)
    if sampler is not None:
        n.set_editor_property("sampler_type", sampler)
    return n


def fresh(name, cls=ue.Material):
    path = FOLDER + "/" + name
    if L.does_asset_exist(path):
        L.delete_asset(path)
    m = A.create_asset(name, FOLDER, cls, ue.MaterialFactoryNew())
    m.set_editor_property("used_with_static_lighting", True)
    return m


def finish(m):
    E.recompile_material(m)
    assert L.save_loaded_asset(m, False)
    return m


def custom(m, x, y, code, inputs, out=ue.CustomMaterialOutputType.CMOT_FLOAT3):
    n = node(m, ue.MaterialExpressionCustom, x, y, code=code, output_type=out)
    pins = []
    for key in inputs:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", key)
        pins.append(pin)
    n.set_editor_property("inputs", pins)
    return n


def skin_master(micro, albedo_tex, detail_tex):
    """Pre-integrated skin: baked MetaHuman-region albedo, tiled MetaHuman micro normal, cavity roughness."""
    m = fresh("M_StaffSkin")
    m.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_PREINTEGRATED_SKIN)
    albedo = texparam(m, "Albedo", albedo_tex, -900, -300)
    detail = texparam(m, "Detail", detail_tex, -900, 0, ue.MaterialSamplerType.SAMPLERTYPE_MASKS)
    uv = node(m, ue.MaterialExpressionTextureCoordinate, -1250, 260)
    tile = scalar(m, "MicroTiling", 26., -1250, 360)
    mul = node(m, ue.MaterialExpressionMultiply, -1060, 300)
    link(uv, mul, "A"); link(tile, mul, "B")
    microtex = texparam(m, "Micro", micro, -900, 280, ue.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    link(mul, microtex, "UVs")
    strength = scalar(m, "MicroStrength", .45, -900, 520)
    sss = vector(m, "Subsurface", (.62, .16, .09), -420, 340)
    rough = scalar(m, "Roughness", .52, -900, 640)
    code = custom(m, -520, 120, """
        float3 n = Micro;
        n.xy *= Strength;
        return normalize(n);
    """, ("Micro", "Strength"))
    link(microtex, code, "Micro", "RGB"); link(strength, code, "Strength")
    rcode = custom(m, -520, 520, "return saturate(Rough + (Detail.g - .5) * .52 + Detail.b * .18);",
                   ("Rough", "Detail"), ue.CustomMaterialOutputType.CMOT_FLOAT1)
    link(rough, rcode, "Rough"); link(detail, rcode, "Detail", "RGB")
    ao = custom(m, -520, -120, "return Albedo * lerp(1.0, .72, Detail.r);", ("Albedo", "Detail"))
    link(albedo, ao, "Albedo", "RGB"); link(detail, ao, "Detail", "RGB")
    spec = scalar(m, "Specular", .42, -420, 620)
    for n, prop, pin in ((ao, P.MP_BASE_COLOR, ""), (code, P.MP_NORMAL, ""), (rcode, P.MP_ROUGHNESS, ""),
                         (sss, P.MP_SUBSURFACE_COLOR, ""), (spec, P.MP_SPECULAR, "")):
        assert E.connect_material_property(n, pin, prop)
    opacity = scalar(m, "SubsurfaceOpacity", .78, -420, 760)
    assert E.connect_material_property(opacity, "", P.MP_OPACITY)
    return finish(m)


def cloth_master(grain, relief):
    """Woven workwear: plate-derived grain tile, baked fold occlusion in vertex colour red, dust low on the body."""
    m = fresh("M_StaffCloth")
    m.set_editor_property("two_sided", False)
    uv = node(m, ue.MaterialExpressionTextureCoordinate, -1250, 0)
    tile = scalar(m, "Tiling", 6., -1250, 110)
    mul = node(m, ue.MaterialExpressionMultiply, -1060, 40)
    link(uv, mul, "A"); link(tile, mul, "B")
    g = texparam(m, "Grain", grain, -900, -250)
    r = texparam(m, "Relief", relief, -900, 120, ue.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    link(mul, g, "UVs"); link(mul, r, "UVs")
    tint = vector(m, "Pigment", (.48, .43, .36), -900, -480)
    grain_mean = vector(m, "GrainMean", (.60, .52, .45), -900, -620)
    vc = node(m, ue.MaterialExpressionVertexColor, -900, 420)
    dust = scalar(m, "Dust", .25, -900, 560)
    relief_s = scalar(m, "ReliefStrength", 1., -900, 660)
    base = custom(m, -480, -300, """
        float3 weave = Grain / max(Mean, 0.05);
        float3 c = Tint * lerp(1.0, weave, .85);
        c *= lerp(.55, 1.0, VC.r);
        return lerp(c, float3(.30,.215,.14), saturate(VC.g * Dust));
    """, ("Grain", "Mean", "Tint", "VC", "Dust"))
    link(g, base, "Grain", "RGB"); link(grain_mean, base, "Mean"); link(tint, base, "Tint")
    link(vc, base, "VC", "")
    link(dust, base, "Dust")
    nrm = custom(m, -480, 160, "return normalize(float3(R.xy*S,max(.04,R.z)));", ("R", "S"))
    link(r, nrm, "R", "RGB"); link(relief_s, nrm, "S")
    rough = scalar(m, "Roughness", .86, -480, 420)
    metal = scalar(m, "Metal", 0., -480, 520)
    for n, prop in ((base, P.MP_BASE_COLOR), (nrm, P.MP_NORMAL), (rough, P.MP_ROUGHNESS), (metal, P.MP_METALLIC)):
        assert E.connect_material_property(n, "", prop)
    return finish(m)


def plain_master():
    """Hardware, cap trim, boots, teeth and close-cropped hair: tinted, optional texture, vertex occlusion."""
    m = fresh("M_StaffPlain")
    tint = vector(m, "Pigment", (.2, .2, .2), -700, -200)
    tex = texparam(m, "Albedo", ue.load_asset("/Engine/EngineResources/WhiteSquareTexture"), -700, 0)
    vc = node(m, ue.MaterialExpressionVertexColor, -700, 250)
    base = custom(m, -380, -100, "return Tint * Tex * lerp(.5, 1.0, VC.r);", ("Tint", "Tex", "VC"))
    link(tint, base, "Tint"); link(tex, base, "Tex", "RGB"); link(vc, base, "VC", "")
    rough = scalar(m, "Roughness", .6, -380, 200)
    metal = scalar(m, "Metal", 0., -380, 300)
    for n, prop in ((base, P.MP_BASE_COLOR), (rough, P.MP_ROUGHNESS), (metal, P.MP_METALLIC)):
        assert E.connect_material_property(n, "", prop)
    return finish(m)


def eye_master(eye_tex):
    m = fresh("M_StaffEye")
    tex = texparam(m, "Albedo", eye_tex, -600, 0)
    rough = scalar(m, "Roughness", .08, -380, 200)
    spec = scalar(m, "Specular", .7, -380, 300)
    for n, prop, out in ((tex, P.MP_BASE_COLOR, "RGB"), (rough, P.MP_ROUGHNESS, ""), (spec, P.MP_SPECULAR, "")):
        assert E.connect_material_property(n, out, prop)
    return finish(m)


def lash_master(coverage):
    m = fresh("M_StaffLash")
    m.set_editor_property("blend_mode", ue.BlendMode.BLEND_MASKED)
    m.set_editor_property("two_sided", True)
    m.set_editor_property("opacity_mask_clip_value", .35)
    tex = texparam(m, "Coverage", coverage, -600, 100, ue.MaterialSamplerType.SAMPLERTYPE_MASKS)
    tint = vector(m, "Pigment", (.025, .018, .014), -600, -150)
    rough = scalar(m, "Roughness", .55, -380, 250)
    assert E.connect_material_property(tint, "", P.MP_BASE_COLOR)
    assert E.connect_material_property(tex, "R", P.MP_OPACITY_MASK)
    assert E.connect_material_property(rough, "", P.MP_ROUGHNESS)
    return finish(m)


def instance(name, parent, vectors=None, scalars=None, textures=None):
    mi = create(name, FOLDER, ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
    E.set_material_instance_parent(mi, parent)
    for k, v in (vectors or {}).items():
        E.set_material_instance_vector_parameter_value(mi, k, ue.LinearColor(v[0], v[1], v[2], 1.))
    for k, v in (scalars or {}).items():
        E.set_material_instance_scalar_parameter_value(mi, k, float(v))
    for k, v in (textures or {}).items():
        E.set_material_instance_texture_parameter_value(mi, k, v)
    assert L.save_loaded_asset(mi, False)
    return mi


def import_mesh(fbx, folder, name):
    task = ue.AssetImportTask()
    task.filename = str(fbx)
    task.destination_path = folder
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    ui = ue.FbxImportUI()
    ui.set_editor_property("automated_import_should_detect_type", False)
    ui.set_editor_property("mesh_type_to_import", ue.FBXImportType.FBXIT_STATIC_MESH)
    ui.set_editor_property("import_mesh", True)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    ui.set_editor_property("import_as_skeletal", False)
    data = ui.get_editor_property("static_mesh_import_data")
    data.set_editor_property("combine_meshes", True)
    data.set_editor_property("auto_generate_collision", False)
    data.set_editor_property("generate_lightmap_u_vs", False)
    data.set_editor_property("normal_import_method", ue.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS)
    data.set_editor_property("vertex_color_import_option", ue.VertexColorImportOption.REPLACE)
    data.set_editor_property("remove_degenerates", False)
    ui.set_editor_property("static_mesh_import_data", data)
    task.options = ui
    A.import_asset_tasks([task])
    mesh = ue.load_asset(folder + "/" + name)
    assert isinstance(mesh, ue.StaticMesh), task.imported_object_paths
    return mesh


def lods(mesh):
    ed = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    opts = ue.EditorScriptingMeshReductionOptions()
    settings = []
    for pct, screen in ((1., 1.), (.5, .42), (.22, .2), (.08, .08)):
        s = ue.EditorScriptingMeshReductionSettings()
        s.set_editor_property("percent_triangles", pct)
        s.set_editor_property("screen_size", screen)
        settings.append(s)
    opts.set_editor_property("reduction_settings", settings)
    opts.set_editor_property("auto_compute_lod_screen_size", False)
    assert ed.set_lods(mesh, opts) == 4
    return ed


def main(only=None):
    L.make_directory(FOLDER)
    L.make_directory(TEX)
    fin = ART / "Finishes"
    twill = import_texture(fin / "T_StaffTwillGrain.png")
    twill_n = import_texture(fin / "T_StaffTwillNormal.png", normal=True)
    rubber = import_texture(fin / "T_StaffRubberGrain.png")
    rubber_n = import_texture(fin / "T_StaffRubberNormal.png", normal=True)
    capmesh = import_texture(fin / "T_StaffCapMeshGrain.png")
    capmesh_n = import_texture(fin / "T_StaffCapMeshNormal.png", normal=True)
    micro = import_texture(fin / "T_StaffSkinMicroNormal.png", normal=True)
    lashes = import_texture(fin / "T_StaffLashCoverage.png", mask=True)
    spec = json.loads((ART / "Staff.json").read_text(encoding="utf-8"))
    per = {}
    for role, values in spec["staff"].items():
        key = values["texture_key"]
        per[role] = dict(
            skin=import_texture(ART / role / f"T_Staff{key}Skin.png"),
            detail=import_texture(ART / role / f"T_Staff{key}SkinDetail.png", mask=True),
            eye=import_texture(ART / role / f"T_Staff{key}Eye.png"))
    first = next(iter(per.values()))
    skin = skin_master(micro, first["skin"], first["detail"])
    cloth = cloth_master(twill, twill_n)
    plain = plain_master()
    eye = eye_master(first["eye"])
    lash = lash_master(lashes)
    shared = {
        "Staff_Lash": instance("MI_Staff_Lash", lash),
        "Staff_Teeth": instance("MI_Staff_Teeth", plain, {"Pigment": (.62, .57, .50)}, {"Roughness": .35}),
    }
    report = dict(materials={}, meshes={})
    for role, values in spec["staff"].items():
        if only and role not in only:
            continue
        key = values["texture_key"]
        t = per[role]
        palette = values["palette"]
        mats = dict(shared)
        mats["Staff_Skin"] = instance(f"MI_{key}_Skin", skin, {"Subsurface": values["subsurface"]},
                                      {"Roughness": values["skin_roughness"]},
                                      {"Albedo": t["skin"], "Detail": t["detail"]})
        mats["Staff_Eye"] = instance(f"MI_{key}_Eye", eye, textures={"Albedo": t["eye"]})
        mats["Staff_Twill"] = instance(f"MI_{key}_Twill", cloth, {"Pigment": palette["twill"], "GrainMean": (.60, .52, .45)},
                                       {"Tiling": 7., "Dust": values["dust"]}, {"Grain": twill, "Relief": twill_n})
        mats["Staff_Rubber"] = instance(f"MI_{key}_Rubber", cloth, {"Pigment": palette["rubber"], "GrainMean": (.57, .50, .43)},
                                        {"Tiling": 9., "Roughness": .74, "Dust": values["dust"] * 1.4}, {"Grain": rubber, "Relief": rubber_n})
        mats["Staff_Cap"] = instance(f"MI_{key}_Cap", cloth, {"Pigment": palette["cap"], "GrainMean": (.31, .25, .24)},
                                     {"Tiling": 10., "Roughness": .80, "Dust": .05, "ReliefStrength": 1.4},
                                     {"Grain": capmesh, "Relief": capmesh_n})
        mats["Staff_Hair"] = instance(f"MI_{key}_Hair", plain, {"Pigment": palette["hair"]}, {"Roughness": .62})
        mats["Staff_Boot"] = instance(f"MI_{key}_Boot", plain, {"Pigment": palette["boot"]}, {"Roughness": .7})
        mats["Staff_Metal"] = instance(f"MI_{key}_Metal", plain, {"Pigment": palette["metal"]}, {"Roughness": .34, "Metal": 1.})
        mats["Staff_Web"] = instance(f"MI_{key}_Web", cloth, {"Pigment": palette["web"], "GrainMean": (.57, .50, .43)},
                                     {"Tiling": 12., "Roughness": .9, "Dust": .1}, {"Grain": rubber, "Relief": rubber_n})
        folder = STAFF[role]
        mesh = import_mesh(ART / role / f"{role}.fbx", folder, role)
        unused = []
        for i, slot in enumerate(mesh.get_editor_property("static_materials")):
            name = str(slot.get_editor_property("imported_material_slot_name"))
            if name not in mats:
                raise ValueError(f"{role}: no staff finish for slot {name}")
            mesh.set_material(i, mats[name])
        ed = lods(mesh)
        mesh.set_editor_property("light_map_resolution", 64)
        assert L.save_loaded_asset(mesh, False)
        box = mesh.get_bounds()
        report["meshes"][role] = dict(asset=mesh.get_path_name(), height_cm=box.box_extent.z * 2.,
                                      center_cm=[box.origin.x, box.origin.y, box.origin.z],
                                      half_extent_cm=[box.box_extent.x, box.box_extent.y, box.box_extent.z],
                                      triangles=[mesh.get_num_triangles(l) for l in range(ed.get_lod_count(mesh))],
                                      slots=[str(s.get_editor_property("imported_material_slot_name")) + "=" +
                                             s.get_editor_property("material_interface").get_path_name()
                                             for s in mesh.get_editor_property("static_materials")])
        # The packaged game must never reach the editor-only MetaHuman plugin through this mesh.
        deps = ue.AssetRegistryHelpers.get_asset_registry().get_dependencies(
            mesh.get_outermost().get_name(), ue.AssetRegistryDependencyOptions())
        report["meshes"][role]["dependencies"] = sorted(str(d) for d in deps or [])
        bad = [str(d) for d in deps or [] if str(d).startswith("/MetaHuman")]
        assert not bad, bad
    L.save_directory(FOLDER, False, True)
    out = ROOT / "Build" / "FieldPersonnel" / "import_report.json"
    out.write_text(json.dumps(report, indent=2), encoding="utf-8")
    ue.log("FieldPersonnel import: " + json.dumps({k: v["height_cm"] for k, v in report["meshes"].items()}))


if __name__ in ("__main__","__builtin__"):
    args = [a for a in sys.argv[1:] if not a.startswith("-")]
    main(set(args) or None)
