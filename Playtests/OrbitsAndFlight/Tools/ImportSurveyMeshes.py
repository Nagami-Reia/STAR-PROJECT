"""Import a survey asset family from measured FBXs into the full Unreal Editor."""
import argparse
import hashlib
import json
from pathlib import Path
import runpy

import unreal


measure_mesh = runpy.run_path(str(Path(__file__).with_name("InspectUnrealMesh.py")))["measure"]


def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as source:
        for block in iter(lambda: source.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def reduction_options():
    levels = []
    for fraction, screen_size in ((1.,1.), (.30,.13), (.065,.037)):
        level = unreal.StaticMeshReductionSettings()
        level.percent_triangles = fraction
        level.screen_size = screen_size
        levels.append(level)
    options = unreal.StaticMeshReductionOptions()
    options.auto_compute_lod_screen_size = False
    options.reduction_settings = levels
    return options


def prepare(manifest_path):
    manifest = json.loads(manifest_path.read_text(encoding="utf-8-sig"))
    parent = manifest_path.parent
    root = (parent/manifest["root"]).resolve(strict=True)
    measurements = json.loads((parent/manifest["measurements"]).read_text(encoding="utf-8-sig"))["files"]
    folder = manifest["destination"].rstrip("/")
    if not folder.startswith("/Game/") or any(part in ("", ".", "..") for part in folder[1:].split("/")):
        raise ValueError(f"Expected a game content folder: {folder}")
    meshes, materials, names = [], {}, set()
    for relative, collision in manifest["meshes"].items():
        path = (root/relative).resolve(strict=True)
        if not path.is_relative_to(root) or path.suffix.lower() != ".fbx" or path.stem.casefold() in names:
            raise ValueError(f"Expected a distinct FBX inside {root}: {relative}")
        names.add(path.stem.casefold())
        source = measurements[path.relative_to(root).as_posix()]
        if digest(path) != source["sha256"]:
            raise ValueError(f"Run InspectBlenderExports.py again for the revised {path.name}")
        if collision not in ("authored", "none") or bool(source["collision"]) != (collision == "authored"):
            raise ValueError(f"FBX collision does not match the requested use of {path.name}: {collision}")
        slot_names = {slot for surface in source["surfaces"] for slot in surface["triangles_by_material"]}
        for name in slot_names:
            if name not in materials:
                target = manifest["materials"].get(name)
                material = unreal.load_asset(target) if target else None
                if not isinstance(material, unreal.MaterialInterface):
                    raise ValueError(f"{path.name} needs an Unreal material for FBX slot '{name}'")
                materials[name] = material
        meshes.append((path, source, slot_names))
    if not meshes:
        raise ValueError("The asset family has no FBX files")
    return folder, meshes, materials


def import_mesh(path, folder, surfaces):
    task = unreal.AssetImportTask()
    task.filename = str(path)
    task.destination_path = folder
    task.destination_name = path.stem
    task.automated = True
    task.replace_existing = True
    task.replace_existing_settings = True
    task.save = False
    options = unreal.FbxImportUI()
    options.import_materials = False
    options.import_textures = False
    options.import_as_skeletal = False
    options.static_mesh_import_data.combine_meshes = True
    options.static_mesh_import_data.auto_generate_collision = False
    options.static_mesh_import_data.one_convex_hull_per_ucx = True
    options.static_mesh_import_data.vertex_color_import_option = unreal.VertexColorImportOption.REPLACE
    options.static_mesh_import_data.normal_import_method = unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS
    if any(len(surface["uv_layers"]) > 1 for surface in surfaces):
        # The second authored channel may contain a bake registered to the surface.
        options.static_mesh_import_data.generate_lightmap_u_vs = False
    task.options = options
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    expected = f"{folder}/{path.stem}.{path.stem}"
    if expected not in [str(name) for name in task.imported_object_paths]:
        raise RuntimeError(f"The FBX importer did not produce {expected}")
    mesh = unreal.load_asset(expected)
    if not isinstance(mesh, unreal.StaticMesh):
        raise RuntimeError(f"Expected a static mesh at {expected}")
    return mesh


def check_mesh(mesh, source, slots):
    measured = measure_mesh(mesh)
    lo, hi = source["min_m"], source["max_m"]
    centre = [(lo[i]+hi[i])*50*(-1 if i == 1 else 1) for i in range(3)]
    extent = [(hi[i]-lo[i])*50 for i in range(3)]
    actual = measured["center_cm"] + measured["half_extent_cm"]
    error = max(abs(a-b) for a,b in zip(actual, centre+extent))
    if error > max(.05, max(extent)*1.e-6):
        raise ValueError(f"Mesh bounds differ from the Blender export by {error:g} cm: {mesh.get_name()}")
    shape_count = measured["simple_collision_shapes"] + measured["convex_collision_shapes"]
    if shape_count != len(source["collision"]):
        raise ValueError(f"{mesh.get_name()} has {shape_count} collision shapes for {len(source['collision'])} FBX hulls")
    levels = measured["levels"]
    if len(levels) != 3 or any(level["triangles"] <= 0 for level in levels):
        raise ValueError(f"Incomplete render LODs for {mesh.get_name()}")
    authored_channels = max(len(surface["uv_layers"]) for surface in source["surfaces"])
    if any(level["uv_channels"] < authored_channels for level in levels):
        raise ValueError(f"Expected {authored_channels} authored render UV channels for {mesh.get_name()}")
    for slot in measured["materials"]:
        if slot["material"] != slots[slot["imported_slot"]].get_path_name():
            raise ValueError(f"Unexpected material binding on {mesh.get_name()}: {slot}")
    measured["source_fbx_sha256"] = source["sha256"]
    measured["source_triangles"] = sum(surface["triangles"] for surface in source["surfaces"])
    measured["bounds_error_cm"] = error
    return measured


def import_family(manifest_path, receipt_path):
    editor = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    if not editor:
        raise RuntimeError("Run with -ExecutePythonScript in the full Unreal Editor")
    folder, inputs, materials = prepare(manifest_path)
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    saved, receipt = [], {}
    for path, source, expected_slots in inputs:
        mesh = import_mesh(path, folder, source["surfaces"])
        slots = list(mesh.get_editor_property("static_materials"))
        names = [str(slot.get_editor_property("imported_material_slot_name")) for slot in slots]
        if set(names) != expected_slots:
            raise ValueError(f"{path.name} has Unreal slots {names}, expected {sorted(expected_slots)}")
        for i,name in enumerate(names):
            mesh.set_material(i, materials[name])
        if editor.set_lods(mesh, reduction_options()) < 0:
            raise RuntimeError(f"Unreal could not build LODs for {path.name}")
        receipt[path.stem] = check_mesh(mesh, source, materials)
        saved.append(mesh)
    if not unreal.EditorAssetLibrary.save_loaded_assets(saved, only_if_is_dirty=False):
        raise RuntimeError(f"Unreal could not save the imported meshes to {folder}")
    receipt_path.parent.mkdir(parents=True, exist_ok=True)
    receipt_path.write_text(json.dumps(receipt, indent=2)+"\n", encoding="utf-8")
    unreal.log(f"Saved {len(saved)} survey meshes to {folder}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path)
    parser.add_argument("receipt", type=Path)
    args = parser.parse_args()
    import_family(args.manifest.resolve(), args.receipt.resolve())
