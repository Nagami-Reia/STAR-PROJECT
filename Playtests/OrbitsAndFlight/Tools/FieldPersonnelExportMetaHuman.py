"""Export the installed Epic MetaHuman Creator template meshes and skin detail maps for the field staff.

Run with the installed MetaHuman Creator plugin:

  ./Tools/ExportFieldPersonnel.ps1 -EngineRoot "D:/Epic Games/UE_5.8"

The project file is not changed and no MetaHuman asset is saved into /Game; everything is written to
Build/FieldPersonnel/MetaHuman so that the shipped staff meshes carry no plugin references.
"""
from pathlib import Path
import json
import unreal as ue

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "Build" / "FieldPersonnel" / "MetaHuman"
PLUGIN = "/MetaHumanCharacter"

MESHES = {
    "SKM_Face": PLUGIN + "/Face/SKM_Face",
    "SKM_Body": PLUGIN + "/Body/IdentityTemplate/SKM_Body",
}
TEXTURES = [
    "/Lookdev_UHM/Skin/Textures/T_SkinMicroNormal",
    "/Lookdev_UHM/Skin/Textures/T_skinMicro3_CAV",
    "/Lookdev_UHM/Skin/Textures/T_Freckles_001",
    "/Lookdev_UHM/Skin/Textures/T_Freckles_002",
    "/Lookdev_UHM/Skin/Textures/Skin_Regions/T_region_face_A",
    "/Lookdev_UHM/Skin/Textures/Skin_Regions/T_region_face_B",
    "/Lookdev_UHM/Skin/Textures/Skin_Regions/T_region_face_C",
    "/Lookdev_UHM/Skin/Textures/Skin_Regions/T_region_face_D",
    "/Lookdev_UHM/Skin/Textures/Skin_Regions/T_region_body_A",
    "/Lookdev_UHM/Skin/Textures/Skin_Regions/T_region_noises",
    "/Lookdev_UHM/Skin/Textures/Skin_Regions/T_shadows",
    "/Lookdev_UHM/Skin/Textures/T_SkinAccentRegions_001",
    "/Lookdev_UHM/Skin/Textures/Scalable_Normals/T_Pores_Neutral_N",
    "/Lookdev_UHM/Eye/Textures/T_EyeSclera_D",
    "/Lookdev_UHM/Eye/Textures/T_Iris001_01_D",
    "/Lookdev_UHM/Eye/Textures/T_Shared_Eye_AO",
    "/Lookdev_UHM/Teeth/Textures/T_Teeth_BaseColor",
    "/Lookdev_UHM/Common/Textures/T_MH_BentNormal_AO",
    "/Textures/T_Gray_Head_D",
    "/Textures/T_Gray_Body_D",
    "/Textures/T_Gray_N",
    "/Textures/Eyelashes/T_Eyelashes_S_Fine_Coverage",
]


def export(asset, filename, exporter=None, options=None):
    task = ue.AssetExportTask()
    task.object = asset
    task.filename = str(filename)
    task.automated = True
    task.replace_identical = True
    task.prompt = False
    if exporter:
        task.exporter = exporter
    if options:
        task.options = options
    return ue.Exporter.run_asset_export_task(task)


def mesh_info(mesh):
    slots = [str(m.get_editor_property("material_slot_name")) for m in mesh.get_editor_property("materials")]
    box = mesh.get_bounds()
    return dict(slots=slots, center_cm=[box.origin.x, box.origin.y, box.origin.z],
                half_extent_cm=[box.box_extent.x, box.box_extent.y, box.box_extent.z])


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    report = dict(engine=ue.SystemLibrary.get_engine_version(), meshes={}, textures={}, creator={})
    fbx = ue.FbxExportOption()
    fbx.set_editor_property("fbx_export_compatibility", ue.FbxExportCompatibility.FBX_2020)
    fbx.set_editor_property("ascii", False)
    fbx.set_editor_property("level_of_detail", False)
    fbx.set_editor_property("export_morph_targets", False)
    fbx.set_editor_property("vertex_color", True)
    for name, path in MESHES.items():
        mesh = ue.load_asset(path)
        if not isinstance(mesh, ue.SkeletalMesh):
            report["meshes"][name] = dict(error="not loadable: " + path)
            continue
        target = OUT / (name + ".fbx")
        ok = target.exists() or export(mesh, target, ue.SkeletalMeshExporterFBX(), fbx)
        report["meshes"][name] = dict(source=path, file=str(target), exported=bool(ok and target.exists()),
                                      bytes=target.stat().st_size if target.exists() else 0, **mesh_info(mesh))
    tex_dir = OUT / "Textures"
    tex_dir.mkdir(exist_ok=True)
    for rel in TEXTURES:
        tex = ue.load_asset(PLUGIN + rel)
        name = rel.rsplit("/", 1)[-1]
        if not tex:
            report["textures"][name] = dict(error="missing")
            continue
        ok, target = False, None
        for ext in (".png", ".exr"):
            target = tex_dir / (name + ext)
            if target.exists():
                ok = True
                break
            # No explicit exporter: the registry only offers exporters that support this pixel format.
            ok = export(tex, target)
            if ok and target.exists():
                break
        report["textures"][name] = dict(source=PLUGIN + rel, file=target.name, exported=bool(ok and target.exists()),
                                        size=[tex.blueprint_get_size_x(), tex.blueprint_get_size_y()],
                                        srgb=bool(tex.get_editor_property("srgb")))
    # MetaHuman Creator availability for parametric identity editing (documented, not required).
    try:
        sub = ue.get_editor_subsystem(ue.MetaHumanCharacterEditorSubsystem)
        report["creator"]["subsystem"] = bool(sub)
    except Exception as exc:  # pragma: no cover - plugin dependent
        report["creator"]["subsystem_error"] = str(exc)
    optional = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.engine_plugins_dir())) / \
        "MetaHuman/MetaHumanCharacter/Content/Optional"
    report["creator"]["optional_content_dir"] = str(optional)
    report["creator"]["optional_content_present"] = optional.exists()
    # Dimensions the staff replacement must respect.
    report["existing"] = {}
    for path in ("/Game/Survey/SettlementArt/SurveyDeskClerk", "/Game/Survey/SettlementArt/FieldDesk",
                 "/Game/Survey/StationArt/ArchiveCounter", "/Game/Survey/SettlementArt/ExchangeArcade"):
        mesh = ue.load_asset(path)
        if isinstance(mesh, ue.StaticMesh):
            box = mesh.get_bounds()
            slots = [str(s.get_editor_property("material_slot_name")) + "=" +
                     (s.get_editor_property("material_interface").get_path_name()
                      if s.get_editor_property("material_interface") else "None")
                     for s in mesh.get_editor_property("static_materials")]
            report["existing"][path] = dict(center_cm=[box.origin.x, box.origin.y, box.origin.z],
                                            half_extent_cm=[box.box_extent.x, box.box_extent.y, box.box_extent.z],
                                            triangles=mesh.get_num_triangles(0), slots=slots)
            if path.endswith("SurveyDeskClerk"):
                export(mesh, OUT / "Existing_SurveyDeskClerk.fbx", ue.StaticMeshExporterFBX(), fbx)
    (OUT / "export_report.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    ue.log("FieldPersonnel MetaHuman export: " + json.dumps({k: v.get("exported") for k, v in report["meshes"].items()}))


main()
