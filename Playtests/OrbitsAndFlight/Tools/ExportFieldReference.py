"""Export the three playable off-world geological exposures from a running Unreal world."""
import json
import math
import os
from pathlib import Path
import time
import traceback

import unreal


WORLDS = {"Redbank": "Ferrum", "Coldstep": "Rime", "Ashgate": "Cinder"}
LAYERS = ("MineExposure", "FirstSampleFace", "SecondSampleFace")


def xyz(vector):
    return (vector.x, vector.y, vector.z)


def blender_point(vector):
    return (vector.x * .01, -vector.y * .01, vector.z * .01)


def evidence_lines(planet, layer, points):
    """Follow actual vertices on the cut face at each easting."""
    sections = {}
    for point in points:
        sections.setdefault(round(point[0], 5), set()).add(tuple(round(v, 6) for v in point))
    stacks = [sorted(section, key=lambda xyz: xyz[2]) for _, section in sorted(sections.items())]
    if planet == "Ferrum":
        if len(stacks) != 7 or any(len(stack) != 4 for stack in stacks):
            raise ValueError(f"Unexpected bench section in {layer}")
        return {"OreLower": [stack[1] for stack in stacks], "OreUpper": [stack[2] for stack in stacks]}
    if len(stacks) != 17 or any(len(stack) != 2 for stack in stacks):
        raise ValueError(f"Unexpected contact section on {planet}")
    return {"Junction": [stack[0] for stack in stacks], "Lip": [stack[1] for stack in stacks]}


def export_district(actor, planet_centres, directory):
    signs = {sign.get_name(): str(sign.get_editor_property("text"))
             for sign in actor.get_components_by_class(unreal.TextRenderComponent)}
    planet = WORLDS[signs["CityName"]]
    layers = {mesh.get_name(): mesh for mesh in actor.get_components_by_class(unreal.ProceduralMeshComponent)}
    rows = ["# Blender metres in the district frame. X east, -Y north, Z up."]
    summary = {}
    offset = 1
    for name in LAYERS:
        component = layers[name]
        if component.get_num_sections() == 0:
            if name != "SecondSampleFace" or planet == "Ferrum":
                raise ValueError(f"Empty {name} on {planet}")
            continue
        if component.get_num_sections() != 1:
            raise ValueError(f"Unexpected section count on {planet} {name}")
        positions, indices, normals, _, _ = unreal.ProceduralMeshLibrary.get_section_from_procedural_mesh(component, 0)
        points = list(map(blender_point, positions))
        indices = list(indices)
        if not points or len(indices) % 3 or not all(math.isfinite(v) for p in points for v in p):
            raise ValueError(f"Invalid {planet} {name} geometry")
        rows.append(f"o {planet}_{name}")
        rows.extend(f"v {x:.8f} {y:.8f} {z:.8f}" for x, y, z in points)
        for start in range(0, len(indices), 3):
            a, b, c = indices[start:start+3]
            # A right-handed Blender face must point along the reflected Unreal shading normal.
            ab = [v-u for u, v in zip(points[a], points[b])]
            ac = [v-u for u, v in zip(points[a], points[c])]
            cross = [ab[1]*ac[2]-ab[2]*ac[1], ab[2]*ac[0]-ab[0]*ac[2], ab[0]*ac[1]-ab[1]*ac[0]]
            normal = normals[a]
            dot = cross[0]*normal.x - cross[1]*normal.y + cross[2]*normal.z
            if abs(dot) < 1.e-9:
                raise ValueError(f"Degenerate face on {planet} {name}")
            if dot < 0:
                b, c = c, b
            rows.append(f"f {a+offset} {b+offset} {c+offset}")
        record = {"vertices": len(points), "triangles": len(indices)//3,
                  "min_m": [min(p[i] for p in points) for i in range(3)],
                  "max_m": [max(p[i] for p in points) for i in range(3)]}
        if name != "MineExposure":
            record["evidence_lines_m"] = evidence_lines(planet, name, points)
        summary[name] = record
        offset += len(points)
    (directory/f"{planet}.obj").write_text("\n".join(rows)+"\n", encoding="utf-8")
    origin = xyz(actor.get_actor_location())
    centre = min(planet_centres, key=lambda c: math.dist(c, origin))
    frame = {"district_origin_cm": origin, "planet_centre_cm": centre,
             "east": xyz(actor.get_actor_forward_vector()), "north": xyz(actor.get_actor_right_vector()),
             "up": xyz(actor.get_actor_up_vector())}
    radial = [p-c for p, c in zip(origin, centre)]
    if math.dist([v/math.hypot(*radial) for v in radial], frame["up"]) > 1.e-8:
        raise ValueError(f"The {planet} site is outside its radial reference frame")
    return planet, {"city": signs["CityName"], "actor": actor.get_path_name(), "world_frame": frame, "layers": summary}


def export(world, directory):
    actor_class = unreal.load_class(None, "/Script/StarProject.SurveyFieldDistrict")
    districts = unreal.GameplayStatics.get_all_actors_of_class(world, actor_class)
    if len(districts) != len(WORLDS):
        return False
    planet_class = unreal.load_class(None, "/Script/StarProject.SurveyPlanet")
    centres = [xyz(body.get_actor_location()) for body in unreal.GameplayStatics.get_all_actors_of_class(world, planet_class)]
    if len(centres) != 4:
        return False
    directory.mkdir(parents=True, exist_ok=True)
    result = dict(export_district(actor, centres, directory) for actor in districts)
    if set(result) != set(WORLDS.values()):
        raise ValueError("The three runtime districts did not have distinct planet identities")
    (directory/"FieldReferences.json").write_text(json.dumps(result, indent=2)+"\n", encoding="utf-8")
    return True


if __name__ == "__main__":
    destination = Path(os.environ["SURVEY_FIELD_REFERENCE_DIR"]).resolve()
    editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    worlds = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    deadline = time.monotonic()+90
    def tick(delta):
        try:
            world = worlds.get_game_world()
            if not world or not export(world, destination):
                if time.monotonic() < deadline:
                    return
                raise RuntimeError("The playable world did not install its three field districts")
            unreal.log(f"Exported field references to {destination}")
        except Exception:
            unreal.log_error(traceback.format_exc())
        unreal.unregister_slate_post_tick_callback(handle)
        editor.editor_request_end_play()
        unreal.EditorPythonScripting.set_keep_python_script_alive(False)
    editor.editor_play_simulate()
    unreal.EditorPythonScripting.set_keep_python_script_alive(True)
    handle = unreal.register_slate_post_tick_callback(tick)
