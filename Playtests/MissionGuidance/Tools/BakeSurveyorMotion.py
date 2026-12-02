"""Bake Epic Game Animation Sample takes onto Surveyor in an editor project mounting
the sample's /Game/Characters and the game's /Game/Survey. Set STAR_MOTION_INDEX
to the game's Content/SurveyData/SurveyorMotion.csv when using a separate project.
"""
import csv
import math
import os
from pathlib import Path

import unreal as ue

RATE = 30
SOURCE = "/Game/Characters/UEFN_Mannequin/Animations/"
DEST = "/Game/Survey/Crew/Motion"
lib = ue.AnimPoseExtensions
world = ue.AnimPoseSpaces.WORLD
local = ue.AnimPoseSpaces.LOCAL
align = ue.Rotator(yaw=-90).quaternion()  # +Y on the UEFN rig is +X on Surveyor.
options = ue.AnimPoseEvaluationOptions()
mesh = ue.load_asset("/Game/Survey/Crew/Surveyor")
skeleton = mesh.skeleton
factory = ue.AnimSequenceFactory()
factory.target_skeleton = skeleton


def takes():
    yield "Idle", "Idle", "Idle/M_Neutral_Stand_Idle_Loop"
    for gait in ("Walk", "Run"):
        for direction in ("F", "FR", "RR", "BR", "B", "BL", "LL", "FL"):
            yield gait + direction, "Move", f"{gait}/M_Neutral_{gait}_Loop_{direction}"
        for action in ("Start", "Stop"):
            for side in ("L", "R"):
                yield gait + action + side, action, f"{gait}/M_Neutral_{gait}_{action}_F_{side}foot"
        for side in ("L", "R"):
            yield gait + "Pivot" + side, "Pivot", f"{gait}/M_Neutral_{gait}_Pivot_F_B_{side}foot"
    for side in ("L", "R"):
        yield "Turn" + side, "Turn", "Idle/M_Neutral_Stand_Turn_090_" + side
        for mode, action in (("Stand", "Stand"), ("Move", "Run")):
            yield "Launch"+mode+side, "Launch"+mode, f"Jump/M_Neutral_Jump_F_Start_{action}_{side}foot"
            yield "Land"+mode+side, "Land"+mode, f"Jump/M_Neutral_Jump_F_Land_{action}_Light_{side}foot"
    yield "Fall", "Fall", "Jump/M_Neutral_Jump_Loop_Fall"


parent = {"pelvis": "root", "spine": "pelvis", "chest": "spine", "neck": "chest", "head": "neck"}
for side in ("l", "r"):
    for chain in (("chest", "upperarm", "lowerarm", "hand"), ("pelvis", "thigh", "calf", "foot", "ball")):
        trail = chain[0]
        for stem in chain[1:]:
            bone = f"{stem}_{side}"
            parent[bone] = trail
            trail = bone
    for digit in ("index", "middle", "ring", "pinky", "thumb"):
        trail = "hand_" + side
        for i in range(1, 4):
            bone = f"{digit}_0{i}_{side}"
            parent[bone] = trail
            trail = bone

source_name = {n: n for n in parent}
source_name.update(spine="spine_02", chest="spine_05", neck="neck_02")


def basis(a, b):
    return ue.MathLibrary.make_rot_from_xy(a, b).quaternion()


def prepare(source_skeleton):
    src_pose = lib.get_reference_pose(source_skeleton)
    tgt_pose = lib.get_reference_pose(skeleton)
    src = {n: lib.get_bone_pose(src_pose, source_name.get(n, n), world) for n in ["root", *parent]}
    tgt = {n: lib.get_bone_pose(tgt_pose, n, world) for n in src}
    rest = {n: lib.get_bone_pose(tgt_pose, n, local) for n in src}
    correction = {}
    for n in parent:
        calibration = ue.Quat.IDENTITY
        stem, _, side = n.rpartition("_")
        child_stem = {"upperarm": "lowerarm", "lowerarm": "hand", "thigh": "calf", "calf": "foot", "foot": "ball"}.get(stem)
        if stem == "hand":
            # Palm roll is set by two rays so that the thumb stays on the radial side.
            mid, index = "middle_01_"+side, "index_01_"+side
            def palm(rig):
                return basis(rig[mid].translation-rig[n].translation, rig[index].translation-rig[mid].translation)
            calibration = align * palm(src) * palm(tgt).inversed()
        elif child_stem or stem.endswith(("_01", "_02")):
            child = (child_stem or (stem[:-1]+str(int(stem[-1])+1)))+"_"+side
            to = align.rotate_vector(src[child].translation-src[n].translation)
            calibration = ue.MathLibrary.quat_find_between_vectors(tgt[child].translation-tgt[n].translation, to)
        elif stem.endswith("_03") or stem == "ball":
            # The terminal joint follows its calibrated phalanx / ankle axes.
            prev = parent[n]
            calibration = align * src[prev].rotation * correction[prev] * tgt[prev].rotation.inversed()
        correction[n] = (align * src[n].rotation).inversed() * calibration * tgt[n].rotation
    return src, tgt, rest, correction


def bake(name, kind, source, rigs, writer):
    src, tgt, rest, correction = rigs
    seq = ue.load_asset(SOURCE+source)
    assert seq, source
    frames = round(seq.get_play_length()*RATE)
    options.incorporate_root_motion_into_pose = True
    asset = ue.load_asset(DEST+"/"+name) if ue.EditorAssetLibrary.does_asset_exist(DEST+"/"+name) else None
    if not asset:
        asset = ue.AssetToolsHelpers.get_asset_tools().create_asset(name, DEST, ue.AnimSequence, factory)
    assert asset and asset.get_skeleton() == skeleton
    positions = {n: [] for n in parent}
    rotations = {n: [] for n in parent}
    trajectory, feet, yaw = [], [], []
    pelvis_scale = (tgt["pelvis"].translation.z-tgt["foot_l"].translation.z)/(src["pelvis"].translation.z-src["foot_l"].translation.z)
    # Evaluate at original 30 Hz. Keep translations in cm; the suit FBX may carry scale on root.
    for i in range(frames+1):
        t = min(i/RATE, seq.get_play_length())
        pose = lib.get_anim_pose_at_time(seq, t, options)
        root = lib.get_bone_pose(pose, "root", world)
        to_suit = align * ue.Rotator(yaw=-root.rotation.rotator().yaw).quaternion()
        trajectory.append(align.rotate_vector(root.translation))
        yaw.append(root.rotation.rotator().yaw)
        component = {"root": tgt["root"].rotation}
        joint_pos = {"root": tgt["root"].translation}
        soles = []
        source_soles = []
        for n, p in parent.items():
            sample = lib.get_bone_pose(pose, source_name[n], world)
            component[n] = (to_suit * sample.rotation * correction[n]).normalized()
            rotations[n].append((component[p].inversed()*component[n]).normalized())
            pos = rest[n].translation
            if n == "pelvis":
                ref_offset = align.rotate_vector(src[n].translation-src["root"].translation)
                delta = to_suit.rotate_vector(sample.translation-root.translation)-ref_offset
                pos = pos + component[p].unrotate_vector(delta*pelvis_scale)/tgt[p].scale3d
            positions[n].append(pos)
            joint_pos[n] = joint_pos[p]+component[p].rotate_vector(pos*tgt[p].scale3d)
            if n.startswith(("foot_", "ball_")):
                projected = ue.Vector(0, 0, -tgt[n].translation.z)
                sole = joint_pos[n] + (component[n]*tgt[n].rotation.inversed()).rotate_vector(projected)
                soles.append(sole.z)
                src_pad = ue.Vector(0, 0, -src[n].translation.z)
                source_soles.append((sample.translation+(sample.rotation*src[n].rotation.inversed()).rotate_vector(src_pad)).z-root.translation.z)
        # Put the load-bearing sole on the same surface as in the recording. Preserve swing,
        # foot roll and the height difference between boots. Chaos supplies the flight of the root.
        floor_delta = max(0., min(source_soles)*pelvis_scale) - min(soles)
        positions["pelvis"][-1] += tgt["root"].rotation.unrotate_vector(ue.Vector(0, 0, floor_delta))/tgt["root"].scale3d
        feet.append([joint_pos["foot_"+s] + ue.Vector(0, 0, floor_delta) for s in ("l", "r")])

    ctrl = asset.controller
    ctrl.open_bracket("Retarget survey suit motion", False)
    try:
        ctrl.remove_all_bone_tracks(False)
        ctrl.set_frame_rate(ue.FrameRate(RATE, 1), False)
        ctrl.set_number_of_frames(ue.FrameNumber(frames), False)
        for n in parent:
            assert ctrl.add_bone_curve(n, False)
            assert ctrl.set_bone_track_keys(n, positions[n], rotations[n], [rest[n].scale3d]*(frames+1), False)
    finally:
        ctrl.close_bracket(False)
    assert ue.EditorAssetLibrary.save_loaded_asset(asset)
    def velocity(a, b):
        v = (trajectory[b]-trajectory[a])*(RATE/max(1,b-a))
        return ue.Rotator(yaw=-yaw[a]).quaternion().rotate_vector(v)
    for i in range(0, frames+1, 3):
        a, b, c = max(0, i-2), min(frames, i+2), min(frames, i+9)
        current, future = velocity(a,b), velocity(i,c)
        # Asymmetric clips include an approach or follow-through. Index the changing
        # velocity of the take instead of assigning a single gait speed to every frame.
        turn = ((yaw[b]-yaw[a]+180.)%360.-180.)*RATE/max(1,b-a)
        values = [i/RATE,current.x,current.y,future.x,future.y,turn,
                  *feet[i][0].to_tuple(),*feet[i][1].to_tuple(),
                  *((feet[b][0]-feet[a][0])*(RATE/max(1,b-a))).to_tuple(),
                  *((feet[b][1]-feet[a][1])*(RATE/max(1,b-a))).to_tuple()]
        writer.writerow([name,kind,*[f"{v:.3f}" for v in values]])
    ue.log(f"Surveyor recorded {name}: {frames+1} frames from {source}")


index = Path(os.environ.get("STAR_MOTION_INDEX", Path(ue.Paths.project_content_dir())/"SurveyData/SurveyorMotion.csv"))
index.parent.mkdir(parents=True, exist_ok=True)
clips = list(takes())
reference = ue.load_asset(SOURCE+clips[0][2])
rigs = prepare(reference.get_skeleton())
with index.with_suffix(".tmp").open("w", newline="", encoding="ascii") as f:
    writer = csv.writer(f)
    writer.writerow("clip kind time vx vy future_x future_y yaw_rate lx ly lz rx ry rz lvx lvy lvz rvx rvy rvz".split())
    for entry in clips:
        bake(*entry, rigs, writer)
index.with_suffix(".tmp").replace(index)
