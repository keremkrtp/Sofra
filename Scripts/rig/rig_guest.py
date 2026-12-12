"""Misafir_Govde (Tripo, A pozu) modelini Mixamo adli bir iskelete baglar ve Unreal icin FBX cikarir.

Calistirma (Blender 5.0):
  blender -b --factory-startup --python Scripts/rig/rig_guest.py -- <girdi.fbx> <cikti.fbx> <cikti.blend> [test_png_oneki]

- Model 175 cm'ye (SOFRA_RIG_HEIGHT) olceklenir; Maskeli_Govde ayni Tripo sablonundan, ayni eklemlerle rig'lenir, ~12k ucgene indirilir (oyundaki static mesh ile ayni yogunluk).
- Iskelet eklem yerleri modelin kesitlerinden olculdu (Scripts/rig/measure_body.py); model +X'e bakar, sol taraf +Y.
- Agirliklar Blender'in otomatik (isi) agirligiyla verilir.
- Test oneki verilirse oturan, sag eli agizda, sol eli masada bir pozla goruntu alinir (yalniz kontrol; FBX dinlenme pozunda cikar).
"""
import math
import os
import sys

import bpy
from mathutils import Vector

args = sys.argv[sys.argv.index("--") + 1:]
SRC, OUT_FBX, OUT_BLEND = args[0], args[1], args[2]
TEST = args[3] if len(args) > 3 else None

MODEL_HEIGHT = 0.981   # Tripo modelinin kendi boyu
# m (Unreal'da 175 cm). Maskeli icin: set SOFRA_RIG_HEIGHT=2.0 ve SOFRA_RIG_NAME=SK_Maskeli
TARGET_HEIGHT = float(os.environ.get("SOFRA_RIG_HEIGHT", "1.75"))
MESH_NAME = os.environ.get("SOFRA_RIG_NAME", "SK_Misafir")
TARGET_TRIS = 12000
S = TARGET_HEIGHT / MODEL_HEIGHT

# Eklemler model biriminde (x ileri, y sol, z yukari). Sol taraf verilir, sag taraf aynalanir.
CENTER = {
    "Hips": ((0.0, 0.0, 0.490), (0.0, 0.0, 0.550), None),
    "Spine": ((0.0, 0.0, 0.550), (0.0, 0.0, 0.620), "Hips"),
    "Spine1": ((0.0, 0.0, 0.620), (0.0, 0.0, 0.700), "Spine"),
    "Spine2": ((0.0, 0.0, 0.700), (0.0, 0.0, 0.825), "Spine1"),
    "Neck": ((0.0, 0.0, 0.825), (0.004, 0.0, 0.865), "Spine2"),
    "Head": ((0.004, 0.0, 0.865), (0.012, 0.0, 0.981), "Neck"),
}
SIDE = {
    "Shoulder": ((0.0, 0.028, 0.805), (0.0, 0.100, 0.785), "Spine2"),
    "Arm": ((0.0, 0.100, 0.785), (0.0, 0.176, 0.687), "Shoulder"),
    "ForeArm": ((0.0, 0.176, 0.687), (0.028, 0.247, 0.597), "Arm"),
    "Hand": ((0.028, 0.247, 0.597), (0.055, 0.293, 0.515), "ForeArm"),
    "UpLeg": ((0.0, 0.070, 0.490), (0.005, 0.085, 0.270), "Hips"),
    "Leg": ((0.005, 0.085, 0.270), (-0.005, 0.098, 0.060), "UpLeg"),
    "Foot": ((-0.005, 0.098, 0.060), (0.060, 0.105, 0.015), "Leg"),
    "ToeBase": ((0.060, 0.105, 0.015), (0.100, 0.110, 0.012), "Foot"),
}
PREFIX = "mixamorig:"


def scaled(p, mirror=False):
    return Vector((p[0], -p[1] if mirror else p[1], p[2])) * S


def build_armature():
    arm_data = bpy.data.armatures.new("Armature")
    arm = bpy.data.objects.new("Armature", arm_data)
    bpy.context.scene.collection.objects.link(arm)
    bpy.context.view_layer.objects.active = arm
    arm.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    eb = arm_data.edit_bones

    def add(name, head, tail, parent):
        b = eb.new(PREFIX + name)
        b.head, b.tail = head, tail
        # Rulo: kemigin X ekseni modelin ileri yonune yakin dursun (tutarli eksenler).
        b.align_roll(Vector((1.0, 0.0, 0.0)) if abs((tail - head).normalized().x) < 0.9 else Vector((0.0, 0.0, 1.0)))
        if parent:
            b.parent = eb[PREFIX + parent]
            b.use_connect = (b.parent.tail - head).length < 1e-4
        return b

    for name, (h, t, parent) in CENTER.items():
        add(name, scaled(h), scaled(t), parent)
    for side, mirror in (("Left", False), ("Right", True)):
        for name, (h, t, parent) in SIDE.items():
            par = parent if parent in CENTER else side + parent
            add(side + name, scaled(h, mirror), scaled(t, mirror), par)
    bpy.ops.object.mode_set(mode="OBJECT")
    return arm


def prepare_mesh():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=SRC)
    mesh = next(o for o in bpy.context.scene.objects if o.type == "MESH")
    for o in list(bpy.context.scene.objects):
        if o is not mesh:
            bpy.data.objects.remove(o, do_unlink=True)
    mesh.name = MESH_NAME
    mesh.data.name = MESH_NAME
    bpy.context.view_layer.objects.active = mesh
    mesh.select_set(True)
    mesh.scale = (mesh.scale[0] * S, mesh.scale[1] * S, mesh.scale[2] * S)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    # Yakin kopuk tepeleri birlestir: Tripo dikis yerleri isi agirliginda kopukluk yapmasin.
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.remove_doubles(threshold=0.0005)
    bpy.ops.object.mode_set(mode="OBJECT")

    tris = sum(len(p.vertices) - 2 for p in mesh.data.polygons)
    if tris > TARGET_TRIS:
        dec = mesh.modifiers.new("Decimate", "DECIMATE")
        dec.ratio = TARGET_TRIS / tris
        dec.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier=dec.name)
    print(f"RIG mesh ucgen {tris} -> {sum(len(p.vertices) - 2 for p in mesh.data.polygons)}, tepe {len(mesh.data.vertices)}")
    return mesh


def skin(mesh, arm):
    bpy.ops.object.select_all(action="DESELECT")
    mesh.select_set(True)
    arm.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.parent_set(type="ARMATURE_AUTO")
    groups = {g.index: g.name for g in mesh.vertex_groups}
    unweighted = 0
    per_bone = {name: 0 for name in groups.values()}
    for v in mesh.data.vertices:
        ws = [(g.group, g.weight) for g in v.groups if g.weight > 0.01]
        if not ws:
            unweighted += 1
            continue
        best = max(ws, key=lambda x: x[1])
        per_bone[groups[best[0]]] += 1
    print(f"RIG agirliksiz tepe: {unweighted} / {len(mesh.data.vertices)}")
    for name, count in sorted(per_bone.items()):
        print(f"RIG  {name}: {count}")
    return unweighted


def fix_unweighted(mesh, arm):
    """Isi agirligi bulamadigi tepelere en yakin kemigi verir."""
    bones = [(b.name, arm.matrix_world @ b.head_local, arm.matrix_world @ b.tail_local) for b in arm.data.bones]

    def seg_dist(p, a, b):
        ab = b - a
        t = max(0.0, min(1.0, (p - a).dot(ab) / max(ab.length_squared, 1e-9)))
        return (a + ab * t - p).length

    fixed = 0
    for v in mesh.data.vertices:
        if any(g.weight > 0.01 for g in v.groups):
            continue
        p = mesh.matrix_world @ v.co
        name = min(bones, key=lambda b: seg_dist(p, b[1], b[2]))[0]
        grp = mesh.vertex_groups.get(name) or mesh.vertex_groups.new(name=name)
        grp.add([v.index], 1.0, "REPLACE")
        fixed += 1
    print(f"RIG en yakin kemige verilen tepe: {fixed}")


def export(mesh, arm):
    bpy.ops.object.select_all(action="DESELECT")
    mesh.select_set(True)
    arm.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.export_scene.fbx(
        filepath=OUT_FBX, use_selection=True, object_types={"ARMATURE", "MESH"},
        apply_unit_scale=True, apply_scale_options="FBX_SCALE_ALL", bake_space_transform=False,
        add_leaf_bones=False, use_armature_deform_only=True, bake_anim=False,
        mesh_smooth_type="FACE", use_tspace=False, path_mode="STRIP", embed_textures=False,
        primary_bone_axis="Y", secondary_bone_axis="X")
    print("RIG FBX:", OUT_FBX)


def two_bone(arm, upper, lower, target, pole):
    """Test pozu icin IK kisiti (yalniz goruntu)."""
    pb = arm.pose.bones[PREFIX + lower]
    c = pb.constraints.new("IK")
    t = bpy.data.objects.new(lower + "_T", None)
    bpy.context.scene.collection.objects.link(t)
    t.location = target
    p = bpy.data.objects.new(lower + "_P", None)
    bpy.context.scene.collection.objects.link(p)
    p.location = pole
    c.target, c.pole_target, c.chain_count = t, p, 2
    c.pole_angle = math.radians(-90)


def test_pose(arm):
    """Oturan misafir: kalcalar 90 derece one, dizler 90 derece asagi; sag el agizda, sol el masada."""
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="POSE")
    for side in ("Left", "Right"):
        up = arm.pose.bones[PREFIX + side + "UpLeg"]
        up.rotation_mode = "XYZ"
        leg = arm.pose.bones[PREFIX + side + "Leg"]
        leg.rotation_mode = "XYZ"
        # Kemik ekseninde X: modelin ileri yonune yakin; dunya Y etrafinda donus icin yerel eksen bulunur.
        up.rotation_euler = (math.radians(90), 0, 0)
        leg.rotation_euler = (math.radians(-90), 0, 0)
    bpy.ops.object.mode_set(mode="OBJECT")
    # Omuz cm: ~ (0, -18, 140) * ; agiz ~ (14, 0, 152); masa ~ (40, 15, 108)
    mouth = Vector((0.13, -0.03, 1.48))
    two_bone(arm, "RightArm", "RightForeArm", mouth, Vector((-0.1, -0.6, 1.0)))
    two_bone(arm, "LeftArm", "LeftForeArm", Vector((0.36, 0.16, 1.10)), Vector((-0.1, 0.6, 1.0)))
    bpy.context.view_layer.update()


def main():
    mesh = prepare_mesh()
    arm = build_armature()
    if skin(mesh, arm):
        fix_unweighted(mesh, arm)
    for mod in mesh.modifiers:
        if mod.type == "ARMATURE":
            mod.use_deform_preserve_volume = False
    bpy.ops.wm.save_as_mainfile(filepath=OUT_BLEND)
    export(mesh, arm)
    if TEST:
        test_pose(arm)
        bpy.ops.wm.save_as_mainfile(filepath=TEST + "_poz.blend", copy=True)


main()
