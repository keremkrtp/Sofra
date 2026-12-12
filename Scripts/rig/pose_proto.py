"""Oyundaki iskelet poz cozumunun Blender'daki ornegi: C++ (SofraGuest) ile ayni matematik.
Oturan misafir, masa (75 cm) ve tabak (66 cm onde) ile; koddaki el hedeflerine (aktor yerel, cm) uzanir.
Kullanim: blender -b --python pose_proto.py -- <Misafir_Rig.blend> <cikti_oneki>
"""
import math
import sys

import bpy
from mathutils import Matrix, Quaternion, Vector

args = sys.argv[sys.argv.index("--") + 1:]
BLEND, OUT = args[0], args[1]
P = "mixamorig:"
MESH_Z = -34.0     # iskeletli govdenin aktor icindeki yuksekligi (cm): kalca eklemi ~53 cm
PALM = 7.0         # bilekten avuc ortasina (cm)

bpy.ops.wm.open_mainfile(filepath=BLEND)
arm = bpy.data.objects["Armature"]
mesh = bpy.data.objects["SK_Misafir"]
scene = bpy.context.scene


def ue(p):
    """Aktor yerel cm (x ileri, y sag, z yukari) -> Blender iskelet uzayi (m, y sol)."""
    return Vector((p[0] / 100.0, -p[1] / 100.0, (p[2] - MESH_Z) / 100.0))


def frame(d, pole):
    d = d.normalized()
    p = (pole - d * pole.dot(d))
    if p.length < 1e-6:
        p = Vector((0, 0, 1)) - d * d.z
    p.normalize()
    return Matrix((d, p, d.cross(p))).transposed()


REST = {b.name: b.matrix_local.to_quaternion() for b in arm.data.bones}
RDIR = {b.name: (b.tail_local - b.head_local).normalized() for b in arm.data.bones}
RLEN = {b.name: (b.tail_local - b.head_local).length for b in arm.data.bones}


def set_rot(name, q):
    pb = arm.pose.bones[name]
    head = pb.head.copy()
    pb.matrix = Matrix.Translation(head) @ q.to_matrix().to_4x4()
    bpy.context.view_layer.update()


def aim(name, new_dir, new_pole, ref_pole):
    ref = frame(RDIR[name], ref_pole)
    new = frame(new_dir, new_pole)
    delta = (new @ ref.transposed()).to_quaternion()
    set_rot(name, delta @ REST[name])


def tilt(angle):
    return Vector((0, 0, 1)).rotation_difference(Vector((math.sin(angle), 0, math.cos(angle))))


def seat():
    for side in ("Left", "Right"):
        out = 1 if side == "Left" else -1
        aim(P + side + "UpLeg", Vector((1, 0.06 * out, -0.12)), Vector((0, 0, 1)), Vector((1, 0, 0)))
        aim(P + side + "Leg", Vector((0.08, 0.02 * out, -1)), Vector((1, 0, 0)), Vector((1, 0, 0)))
        aim(P + side + "Foot", Vector((1, 0.05 * out, -0.35)), Vector((0, 0, 1)), Vector((0, 0, 1)))


def solve(right_palm, left_palm, lean_extra=0.0, look=None, mouth_side=None):
    # Govde: el uzaktaysa one egilir (kollar modelde kisa: omuz-avuc ~49 cm).
    hips = arm.pose.bones[P + "Hips"].head.copy()
    reach = RLEN[P + "RightArm"] + RLEN[P + "RightForeArm"] + PALM / 100.0
    lean = 0.0
    for side, palm in (("Right", right_palm), ("Left", left_palm)):
        s = arm.data.bones[P + side + "Arm"].head_local
        excess = (ue(palm) - s).length - reach * 0.93
        if excess > 0:
            lean = max(lean, math.asin(min(excess / (s.z - hips.z), 0.5)))
    lean = min(lean + lean_extra, math.radians(32))
    for name, k in (("Spine", 0.3), ("Spine1", 0.65), ("Spine2", 1.0)):
        set_rot(P + name, tilt(lean * k) @ REST[P + name])
    spine_q = tilt(lean)

    for side, palm in (("Right", right_palm), ("Left", left_palm)):
        out = 1 if side == "Left" else -1
        target = ue(palm)
        clav = P + side + "Shoulder"
        s0 = arm.pose.bones[P + side + "Arm"].head.copy()
        lift = max(0.0, min((target.z - s0.z) / 0.35, 1.0))
        d = spine_q @ RDIR[clav]
        d = (d + Vector((0.12 * min(max((target - s0).x / 0.5, 0), 1), 0, 0.3 * lift))).normalized()
        aim(clav, d, spine_q @ Vector((1, 0, 0)), Vector((1, 0, 0)))

        s = arm.pose.bones[P + side + "Arm"].head.copy()
        arm_dir = target - s
        fwd = Vector((arm_dir.x, arm_dir.y, arm_dir.z * 0.3)).normalized()
        at_mouth = mouth_side == side
        fwd = (fwd + (Vector((0, -0.35 * out, 0.5)) if at_mouth else Vector((0, 0, -0.25)))).normalized()
        wrist = target - fwd * (PALM / 100.0)

        l1, l2 = RLEN[P + side + "Arm"], RLEN[P + side + "ForeArm"]
        delta = wrist - s
        dist = max(delta.length, 1e-4)
        dirv = delta / dist
        dist = min(max(dist, abs(l1 - l2) + 0.005), (l1 + l2) * 0.999)
        along = (l1 * l1 + dist * dist - l2 * l2) / (2 * dist)
        bend = math.sqrt(max(l1 * l1 - along * along, 0))
        hint = Vector((-0.3, 0.65 * out, -0.7))
        pole = hint - dirv * hint.dot(dirv)
        pole.normalize()
        elbow = s + dirv * along + pole * bend
        wrist = s + dirv * dist

        aim(P + side + "Arm", elbow - s, pole, Vector((-1, 0, 0)))
        aim(P + side + "ForeArm", wrist - elbow, pole, Vector((-1, 0, 0)))
        aim(P + side + "Hand", fwd, pole, Vector((-1, 0, 0)))

    # Bakis: boyun yarisini, kafa tamamini alir.
    if look is not None:
        head = arm.pose.bones[P + "Head"].head
        ld = (ue(look) - head).normalized()
        q_look = Vector((1, 0, 0)).rotation_difference(ld)
    else:
        q_look = Quaternion()
    set_rot(P + "Neck", spine_q.slerp(q_look, 0.5) @ REST[P + "Neck"])
    set_rot(P + "Head", q_look @ REST[P + "Head"])


def props():
    def box(name, loc, size, color):
        bpy.ops.mesh.primitive_cube_add(size=1, location=loc)
        o = bpy.context.active_object
        o.name = name
        o.scale = size
        mat = bpy.data.materials.new(name)
        mat.diffuse_color = color
        o.data.materials.append(mat)
        return o

    top = (75 - MESH_Z) / 100.0
    box("Masa", (0.43 + 0.5, 0, top - 0.02), (1.0, 1.4, 0.04), (0.35, 0.22, 0.12, 1))
    bpy.ops.mesh.primitive_cylinder_add(radius=0.12, depth=0.015, location=(0.66, 0, top + 0.008))
    plate = bpy.context.active_object
    pm = bpy.data.materials.new("Tabak")
    pm.diffuse_color = (0.75, 0.73, 0.68, 1)
    plate.data.materials.append(pm)
    box("Sandalye", (-0.12, 0, (42 - MESH_Z) / 100.0 - 0.02), (0.42, 0.44, 0.04), (0.25, 0.15, 0.08, 1))
    box("Zemin", (0.3, 0, (-MESH_Z) / 100.0 - 0.01), (2.0, 2.0, 0.02), (0.2, 0.2, 0.2, 1))


def camera():
    scene.render.engine = "BLENDER_WORKBENCH"
    scene.display.shading.light = "STUDIO"
    scene.display.shading.color_type = "TEXTURE"
    scene.render.resolution_x = 560
    scene.render.resolution_y = 600
    cam = bpy.data.objects.new("Cam", bpy.data.cameras.new("Cam"))
    scene.collection.objects.link(cam)
    scene.camera = cam
    cam.data.lens = 35
    return cam


def shoot(cam, name, loc, look_at):
    cam.location = loc
    cam.rotation_euler = (Vector(look_at) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
    scene.render.filepath = f"{OUT}_{name}.png"
    bpy.ops.render.render(write_still=True)


def pose(name, right, left, **kw):
    bpy.context.view_layer.objects.active = arm
    for pb in arm.pose.bones:
        pb.matrix_basis = Matrix()
    bpy.context.view_layer.update()
    seat()
    solve(right, left, **kw)
    shoot(cam, name + "_on", (1.55, -1.15, 1.75), (0.15, 0, 1.15))
    shoot(cam, name + "_yan", (0.35, -2.2, 1.3), (0.25, 0, 1.0))


for c in arm.pose.bones:
    c.constraints.clear() if hasattr(c.constraints, "clear") else None
props()
cam = camera()
TABLE_R, TABLE_L = (50, 13, 79), (50, -13, 79)
pose("bekleme", TABLE_R, TABLE_L, look=(100, 0, 70))
pose("tabak", (63, 6, 82), TABLE_L, look=(66, 0, 76))
pose("agiz", (19, 5.5, 98), TABLE_L, look=(100, 0, 95), mouth_side="Right")
pose("kadeh", (40, 16, 124), TABLE_L, look=(100, 0, 125))
pose("dokme", (4, 54, 104), TABLE_L, look=(20, 80, 85))
pose("egilme", (30, 11, 62), (30, -11, 62), lean_extra=math.radians(18), look=(40, 0, 50))
print("BITTI")
