import mathutils
import os
import sys
import bpy

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
FILES = [
    ("YBot", os.path.join(ROOT, "Content", "Sofra", "Characters", "Guest", "Mixamo", "SK_Guest_YBot.fbx")),
    ("A_Masked_Walk", os.path.join(ROOT, "Content", "Sofra", "Characters", "Guest", "Mixamo", "A_Masked_Walk.fbx")),
    ("A_Masked_Stand", os.path.join(ROOT, "Content", "Sofra", "Characters", "Guest", "Mixamo", "A_Masked_Stand.fbx")),
    ("A_Sit_Idle", os.path.join(ROOT, "Content", "Sofra", "Characters", "Guest", "Mixamo", "A_Sit_Idle.fbx")),
    ("A_Sit_Idle_Table", os.path.join(ROOT, "Content", "Sofra", "Characters", "Guest", "Mixamo", "A_Sit_Idle_Table.fbx")),
    ("A_Sit_Bow", os.path.join(ROOT, "Content", "Sofra", "Characters", "Guest", "Mixamo", "A_Sit_Bow.fbx")),
    ("Maskeli_Govde", os.path.join(ROOT, "Content", "Sofra", "Characters", "Maskeli_Govde", "Maskeli_Govde.fbx")),
    ("Misafir_Govde", os.path.join(ROOT, "Content", "Sofra", "Characters", "Misafir_Govde", "Misafir_Govde.fbx")),
]

def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)

def world_bbox(obj):
    pts = [obj.matrix_world @ mathutils.Vector(c) for c in obj.bound_box]
    xs = [p.x for p in pts]
    ys = [p.y for p in pts]
    zs = [p.z for p in pts]
    return (min(xs), max(xs)), (min(ys), max(ys)), (min(zs), max(zs))

for label, path in FILES:
    clear_scene()
    bpy.ops.import_scene.fbx(filepath=path)
    print(f"=== {label} ({os.path.basename(path)}) ===")
    for obj in bpy.data.objects:
        if obj.type == 'MESH':
            bx, by, bz = world_bbox(obj)
            print(f"  MESH {obj.name}: verts={len(obj.data.vertices)} polys={len(obj.data.polygons)} "
                  f"loc={tuple(round(v,4) for v in obj.location)} scale={tuple(round(v,4) for v in obj.scale)} "
                  f"rot={tuple(round(v,4) for v in obj.rotation_euler)} "
                  f"X=[{bx[0]:.4f},{bx[1]:.4f}] Y=[{by[0]:.4f},{by[1]:.4f}] Z=[{bz[0]:.4f},{bz[1]:.4f}] "
                  f"mats={[m.name for m in obj.data.materials]}")
        elif obj.type == 'ARMATURE':
            arm = obj.data
            bones = arm.bones
            print(f"  ARMATURE {obj.name}: bones={len(bones)} loc={tuple(round(v,4) for v in obj.location)} "
                  f"scale={tuple(round(v,4) for v in obj.scale)} rot={tuple(round(v,4) for v in obj.rotation_euler)}")
            key_names = ["mixamorig:Hips", "mixamorig:Spine", "mixamorig:Spine2", "mixamorig:Neck", "mixamorig:Head",
                         "mixamorig:LeftShoulder", "mixamorig:RightShoulder", "mixamorig:LeftArm", "mixamorig:RightArm",
                         "mixamorig:LeftUpLeg", "mixamorig:RightUpLeg", "mixamorig:LeftLeg", "mixamorig:RightLeg",
                         "mixamorig:LeftFoot", "mixamorig:RightFoot", "mixamorig:LeftToeBase", "mixamorig:RightToeBase"]
            for kn in key_names:
                b = bones.get(kn)
                if b:
                    h = obj.matrix_world @ b.head_local
                    t = obj.matrix_world @ b.tail_local
                    print(f"    bone {kn}: head=({h.x:.4f},{h.y:.4f},{h.z:.4f}) tail=({t.x:.4f},{t.y:.4f},{t.z:.4f})")
            if obj.animation_data and obj.animation_data.action:
                act = obj.animation_data.action
                fr = act.frame_range
                print(f"    action={act.name} frames={fr[0]:.1f}..{fr[1]:.1f}")
                # Check hips world location at frame start, mid, end
                for f in [int(fr[0]), int((fr[0]+fr[1])*0.5), int(fr[1])]:
                    bpy.context.scene.frame_set(f)
                    pb = obj.pose.bones.get("mixamorig:Hips")
                    lf = obj.pose.bones.get("mixamorig:LeftFoot")
                    rf = obj.pose.bones.get("mixamorig:RightFoot")
                    hd = obj.pose.bones.get("mixamorig:Head")
                    if pb:
                        hp = obj.matrix_world @ pb.head
                        lfp = obj.matrix_world @ lf.head if lf else mathutils.Vector()
                        rfp = obj.matrix_world @ rf.head if rf else mathutils.Vector()
                        hdp = obj.matrix_world @ hd.head if hd else mathutils.Vector()
                        print(f"      frame {f}: Hips=({hp.x:.3f},{hp.y:.3f},{hp.z:.3f}) LF=({lfp.x:.3f},{lfp.y:.3f},{lfp.z:.3f}) RF=({rfp.x:.3f},{rfp.y:.3f},{rfp.z:.3f}) Head=({hdp.x:.3f},{hdp.y:.3f},{hdp.z:.3f})")
