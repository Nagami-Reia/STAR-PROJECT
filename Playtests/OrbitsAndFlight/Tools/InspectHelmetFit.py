"""Inspect the Surveyor mesh in Blender. Pass -- --measure to report a pre-change baseline."""
import math
import sys

import bpy
from mathutils import Quaternion, Vector
from mathutils.bvhtree import BVHTree

mesh = bpy.data.objects["Surveyor"]
arm = mesh.find_armature()
assert arm
geometry = mesh.data
coords = [v.co.copy() for v in geometry.vertices]
materials = [m.name for m in geometry.materials]
skin, glass, hardware = [], [], []
for face in geometry.polygons:
    if max(coords[i].z for i in face.vertices)<1.53:
        continue
    name = materials[face.material_index]
    group = skin if name=="Operator_Complexion" else glass if name in ("Visor_ClearBubble","Visor_GoldSun") else hardware
    group.append(list(face.vertices))
face_tree, pane_tree, frame_tree = [BVHTree.FromPolygons(coords, group) for group in (skin,glass,hardware)]
head_index = mesh.vertex_groups["head"].index
neck_index = mesh.vertex_groups["neck"].index
for i in {v for poly in glass for v in poly}:
    assert any(g.group==head_index and g.weight>.999 for g in geometry.vertices[i].groups)
for i in {v for poly in skin for v in poly}:
    weights = {g.group:g.weight for g in geometry.vertices[i].groups}
    assert weights.get(head_index,0.) + weights.get(neck_index,0.) > .999
    if coords[i].z >= 1.612:
        assert weights.get(head_index,0.) > .999


def on_face(u,v):
    origin = Vector((.5,(u-385.)*.00049,1.806-(v-4.)*.000505))
    point,normal,_,_ = face_tree.ray_cast(origin,Vector((-1.,0.,0.)),.7)
    assert point is not None, (u,v)
    return point,normal


points = {"left pupil":(329,220),"right pupil":(453,220),"bridge":(392,244),
          "tip":(394,281),"upper lip":(394,345),"lower lip":(394,362),"chin":(391,413)}
blocked, missed = [], []
clearance = []
for name,pixel in points.items():
    point,_ = on_face(*pixel)
    for yaw in (-25.,0.,25.):
        for elevation in (-6.,0.,9.):
            a,b = math.radians(yaw),math.radians(elevation)
            ray = Vector((math.cos(a)*math.cos(b),math.sin(a)*math.cos(b),math.sin(b)))
            origin = point+ray*.00005
            if frame_tree.ray_cast(origin,ray,.27)[0] is not None:
                blocked.append((name,yaw,elevation))
            _,_,index,d = pane_tree.ray_cast(origin,ray,.27)
            if index is None:missed.append((name,yaw,elevation))
            else:clearance.append(d*1000.)
# Negative Z on a forward-facing cheek normal measures a ledge casting a transverse shadow.
steepest = max(-on_face(u,v)[1].z for u in (303,315,470,482) for v in range(252,322,2))
tip = on_face(394,281)[0].x
cheeks = [on_face(u,281)[0].x for u in (303,482)]
print("HELMET: %d sightlines; %d hardware obstructions %s; %d outside glazing; min clearance %.1f mm" %
      (len(points)*9,len(blocked),blocked,len(missed),min(clearance)),flush=True)
print("HELMET: maximum downward cheek normal %.3f; nose tip stands %.1f mm ahead of cheek mean" %
      (steepest,1000*(tip-sum(cheeks)/2)),flush=True)
if "--measure" not in sys.argv:
    assert not blocked and not missed and min(clearance)>7., (blocked,missed,min(clearance))
    assert steepest<.42, steepest

    # Follow the anatomical neck up from inside the pressure seal. Its upper
    # end must overlap the jaw and its lower end the suit even in a full turn.
    skin_links = {}
    for poly in skin:
        for a,b in zip(poly,poly[1:]+poly[:1]):
            skin_links.setdefault(a,set()).add(b)
            skin_links.setdefault(b,set()).add(a)
    seed = min(skin_links,key=lambda i:coords[i].z)
    assert coords[seed].z < 1.55, "No neck extends into the collar"
    neck_vertices = {seed}
    stack = [seed]
    while stack:
        unseen = skin_links[stack.pop()] - neck_vertices
        neck_vertices.update(unseen)
        stack.extend(unseen)
    throat = [poly for poly in skin if poly[0] in neck_vertices]
    face = [poly for poly in skin if poly[0] not in neck_vertices]
    liner = [list(poly.vertices) for poly in geometry.polygons
             if materials[poly.material_index]=="Fabric_Convolute" and max(coords[i].z for i in poly.vertices)>1.515]
    for name, neck_yaw, head_yaw, head_pitch in (
            ("neutral",0,0,0), ("left",22,40,0), ("right",-22,-40,0), ("up",0,0,25), ("down",0,0,-25)):
        for bone_name, yaw, pitch in (("neck",neck_yaw,0),("head",head_yaw,head_pitch)):
            bone = arm.pose.bones[bone_name]
            basis = bone.bone.matrix_local.to_quaternion()
            rotation = Quaternion((0,0,1),math.radians(yaw)) @ Quaternion((0,1,0),math.radians(pitch))
            bone.rotation_mode = 'QUATERNION'
            bone.rotation_quaternion = basis.inverted() @ rotation @ basis
        bpy.context.view_layer.update()
        evaluated = mesh.evaluated_get(bpy.context.evaluated_depsgraph_get())
        deformed = [v.co.copy() for v in evaluated.data.vertices]
        jaw_tree, neck_tree, liner_tree = [BVHTree.FromPolygons(deformed,polys) for polys in (face,throat,liner)]
        assert neck_tree.overlap(jaw_tree), (name,"neck separated from jaw")
        assert neck_tree.overlap(liner_tree), (name,"neck separated from collar")
    print("HELMET: jaw, neck and pressure collar overlap in all five head poses",flush=True)
