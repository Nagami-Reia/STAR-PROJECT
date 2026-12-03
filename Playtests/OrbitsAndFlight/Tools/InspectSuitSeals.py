"""Check the pressure bladder in the editable Surveyor.blend with Blender in background."""
import math
import bpy
from mathutils import Quaternion, Vector
from mathutils.bvhtree import BVHTree


mesh = bpy.data.objects["Surveyor"]
arm = mesh.find_armature()
assert arm
# Find the connected fabric shell that spans both legs, both shoulders and the neck.
links = [[] for _ in mesh.data.vertices]
for edge in mesh.data.edges:
    a, b = edge.vertices
    links[a].append(b)
    links[b].append(a)
remaining = set(range(len(links)))
liner = None
while remaining:
    seed = remaining.pop()
    island = {seed}
    stack = [seed]
    while stack:
        for other in links[stack.pop()]:
            if other in remaining:
                remaining.remove(other)
                island.add(other)
                stack.append(other)
    heights = [mesh.data.vertices[i].co.z for i in island]
    if min(heights) < .12 and max(heights) > 1.57:
        assert liner is None, "Multiple full-height skins"
        liner = island
assert liner
indices = sorted(liner)
index = {v:i for i,v in enumerate(indices)}
faces = [[index[v] for v in f.vertices] for f in mesh.data.polygons if f.vertices[0] in liner]
edges = {}
for f in faces:
    for a,b in zip(f, f[1:] + f[:1]):
        key = tuple(sorted((a,b)))
        edges[key] = edges.get(key, 0) + (1 if a < b else -1)
assert all(net == 0 for net in edges.values()), "Liner has an open or reversed seam"


def turn(bone, axis, degrees):
    joint = arm.pose.bones[bone]
    bind = joint.bone.matrix_local.to_quaternion()
    joint.rotation_mode = "QUATERNION"
    joint.rotation_quaternion = bind.inverted() @ Quaternion(axis, math.radians(degrees)) @ bind


samples = ("rest", "up-left", "down-right", "seat", "reach")
for action in samples:
    for bone in arm.pose.bones:
        bone.rotation_mode = "QUATERNION"
        bone.rotation_quaternion = Quaternion()
    if action != "rest":
        for side,sign in (("l",1.),("r",-1.)):
            supporting = (action == "up-left" and side == "l") or (action == "down-right" and side == "r")
            turn("upperarm_"+side, (0,1,0), -48 if action in ("seat","reach") else -18 if supporting else 12)
            turn("lowerarm_"+side, (0,1,0), -58 if supporting or action == "seat" else -20)
            turn("hand_"+side, (1,0,0), 38*sign if supporting else -18*sign)
            turn("thigh_"+side, (0,1,0), -78 if action=="seat" else -52 if supporting else 10)
            turn("calf_"+side, (0,1,0), 86 if action=="seat" else 61 if supporting else 18)
            turn("foot_"+side, (0,1,0), -18 if supporting else 9)
        turn("neck", (0,0,1), 22 if action=="reach" else -16)
        turn("head", (0,0,1), 26 if action=="reach" else -14)
    bpy.context.view_layer.update()
    evaluated = mesh.evaluated_get(bpy.context.evaluated_depsgraph_get())
    verts = [evaluated.data.vertices[i].co.copy() for i in indices]
    tree = BVHTree.FromPolygons(verts, faces)
    smallest = {}
    for name in ("neck","upperarm_l","upperarm_r","lowerarm_l","lowerarm_r","hand_l","hand_r",
                 "thigh_l","thigh_r","calf_l","calf_r","foot_l","foot_r"):
        bone = arm.pose.bones[name]
        origin = mesh.matrix_world.inverted() @ arm.matrix_world @ bone.head
        distance = 1.
        for ring in range(1,6):
            polar = math.pi*ring/6
            for spoke in range(16):
                theta = 2*math.pi*spoke/16
                ray = Vector((math.sin(polar)*math.cos(theta), math.sin(polar)*math.sin(theta), math.cos(polar)))
                # Bent limbs can cross the ray before it leaves the joint's sleeve.
                # Count oriented crossings so another overlapping fold is handled.
                start = origin
                winding = 0
                outer = 0.
                for _ in range(32):
                    point, normal, _, length = tree.ray_cast(start, ray, 2.)
                    if point is None:
                        break
                    winding += 1 if normal.dot(ray)>0. else -1
                    if winding==1 and outer==0.:
                        outer = (point-origin).length
                    start = point + ray*.00001
                assert winding >= 1, (action,name,"exposed joint",ring,spoke,winding)
                distance = min(distance, outer)
        assert distance > .012, (action,name,"collapsed skin",distance)
        smallest[name] = round(100*distance,2)
    print("PRESSURE SEALS",action,smallest,flush=True)
print("VERIFIED",len(faces),"liner faces,",len(samples)*13*80,"posed rays")
