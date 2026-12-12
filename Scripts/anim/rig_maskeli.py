import math
import mathutils
import os
import bpy

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
YBOT_FBX = os.path.join(ROOT, "Content", "Sofra", "Characters", "Guest", "Mixamo", "SK_Guest_YBot.fbx")
WALK_FBX = os.path.join(ROOT, "Content", "Sofra", "Characters", "Guest", "Mixamo", "A_Masked_Walk.fbx")
MESH_FBX = os.path.join(ROOT, "Content", "Sofra", "Characters", "Maskeli_Govde", "Maskeli_Govde.fbx")
TEX_PATH = os.path.join(ROOT, "Saved", "ModelTex", "T_Maskeli_Govde_D.jpg")
EXPORT_DIR = os.path.join(ROOT, "Saved", "AnimExport")
PREVIEW_DIR = os.path.join(ROOT, "Saved", "AnimPreview")
os.makedirs(EXPORT_DIR, exist_ok=True)
os.makedirs(PREVIEW_DIR, exist_ok=True)
OUT_FBX = os.path.join(EXPORT_DIR, "SK_Maskeli_Govde.fbx")


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def set_active(obj):
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj


def measure_mesh_arms_and_legs(mesh_obj):
    """Align mesh to YBot and measure arm angle and leg X positions in Blender world coords."""
    verts = [mesh_obj.matrix_world @ v.co for v in mesh_obj.data.vertices]
    # Left arm in world space is +X (since character faces -Y, left side is +X).
    # Sample wrist/hand area near max X
    arm_pts = [v for v in verts if v.x > 0.35 and 0.85 < v.z < 1.50]
    if arm_pts:
        tip = max(arm_pts, key=lambda v: v.x)
    else:
        tip = mathutils.Vector((0.52, 0.0, 1.00))
    # Shoulder area around X ~ 0.19
    sh_pts = [v for v in verts if 0.16 < v.x < 0.22 and 1.32 < v.z < 1.50]
    sh_z = sum(v.z for v in sh_pts) / len(sh_pts) if sh_pts else 1.43
    sh_y = sum(v.y for v in sh_pts) / len(sh_pts) if sh_pts else 0.02
    dx = tip.x - 0.19
    dz = tip.z - sh_z
    arm_down_angle = math.atan2(-dz, dx)  # positive radians downward from horizontal

    # Foot centers near Z=0.05..0.20
    lf_pts = [v for v in verts if v.x > 0.02 and 0.02 < v.z < 0.22]
    rf_pts = [v for v in verts if v.x < -0.02 and 0.02 < v.z < 0.22]
    lf_x = sum(v.x for v in lf_pts) / len(lf_pts) if lf_pts else 0.14
    rf_x = sum(v.x for v in rf_pts) / len(rf_pts) if rf_pts else -0.14
    print(f"MASKELI_MEASURE: sh=({0.19:.3f},{sh_y:.3f},{sh_z:.3f}) tip=({tip.x:.3f},{tip.y:.3f},{tip.z:.3f}) "
          f"arm_down_deg={math.degrees(arm_down_angle):.1f} lf_x={lf_x:.3f} rf_x={rf_x:.3f}")
    return arm_down_angle, lf_x, rf_x


def clean_weights(mesh_obj, arm_obj):
    """Clean automatic weights for kaftan skirt, separated boots/legs, and arms."""
    mesh = mesh_obj.data
    vgs = mesh_obj.vertex_groups

    def get_vg_idx(name):
        g = vgs.get(name)
        return g.index if g else -1

    arm_bones = {
        "mixamorig:LeftArm", "mixamorig:LeftForeArm", "mixamorig:LeftHand",
        "mixamorig:RightArm", "mixamorig:RightForeArm", "mixamorig:RightHand",
    }
    # Add all finger bones to arm_bones
    for g in vgs:
        if any(k in g.name for k in ("Thumb", "Index", "Middle", "Ring", "Pinky", "Hand", "ForeArm")):
            arm_bones.add(g.name)

    left_leg_bones = {"mixamorig:LeftUpLeg", "mixamorig:LeftLeg", "mixamorig:LeftFoot", "mixamorig:LeftToeBase"}
    right_leg_bones = {"mixamorig:RightUpLeg", "mixamorig:RightLeg", "mixamorig:RightFoot", "mixamorig:RightToeBase"}
    lower_leg_bones = {"mixamorig:LeftLeg", "mixamorig:LeftFoot", "mixamorig:LeftToeBase",
                       "mixamorig:RightLeg", "mixamorig:RightFoot", "mixamorig:RightToeBase"}
    spine_bones = {"mixamorig:Hips", "mixamorig:Spine", "mixamorig:Spine1", "mixamorig:Spine2",
                   "mixamorig:Neck", "mixamorig:Head"}

    idx_to_name = {g.index: g.name for g in vgs}
    hips_idx = get_vg_idx("mixamorig:Hips")
    lupleg_idx = get_vg_idx("mixamorig:LeftUpLeg")
    rupleg_idx = get_vg_idx("mixamorig:RightUpLeg")

    world_mat = mesh_obj.matrix_world

    # Pre-read all weights into python dicts for clean manipulation
    n_verts = len(mesh.vertices)
    for v in mesh.vertices:
        wpos = world_mat @ v.co
        x, y, z = wpos.x, wpos.y, wpos.z

        weights = {}
        for g in v.groups:
            if g.weight > 1e-5:
                weights[g.group] = g.weight

        # 1. Zero out finger weights -> move to Hand so hands/sleeves never spike
        lhand_idx = get_vg_idx("mixamorig:LeftHand")
        rhand_idx = get_vg_idx("mixamorig:RightHand")
        for gidx in list(weights.keys()):
            gname = idx_to_name.get(gidx, "")
            if any(k in gname for k in ("Thumb", "Index", "Middle", "Ring", "Pinky")):
                val = weights.pop(gidx)
                target = lhand_idx if "Left" in gname else rhand_idx
                if target >= 0:
                    weights[target] = weights.get(target, 0.0) + val

        # 2. Prevent arms/sleeves from grabbing torso/skirt or vice versa
        # In A-pose (before lifting to T-pose), torso/skirt is |x| < 0.21 below z=1.32, or |x| < 0.16 at shoulders.
        is_torso_or_skirt = (z < 1.28 and abs(x) < 0.22) or (z < 0.90)
        if is_torso_or_skirt:
            for gidx in list(weights.keys()):
                gname = idx_to_name.get(gidx, "")
                if gname in arm_bones or "Shoulder" in gname:
                    weights.pop(gidx, None)

        # 3. Separated legs & boots below kaftan hem (z < 0.44): strict left/right separation!
        if z < 0.44:
            for gidx in list(weights.keys()):
                gname = idx_to_name.get(gidx, "")
                if x >= 0.0 and gname in right_leg_bones:
                    weights.pop(gidx, None)
                elif x < 0.0 and gname in left_leg_bones:
                    weights.pop(gidx, None)
                elif gname in arm_bones or "Spine" in gname or "Neck" in gname or "Head" in gname:
                    weights.pop(gidx, None)

        # 4. Kaftan skirt zone (0.44 <= z <= 0.96, |x| < 0.26):
        # Prevent shin/foot from pulling the kaftan hem down sharply, and blend smoothly
        # between Hips, LeftUpLeg, and RightUpLeg so the robe flows cleanly without tearing!
        if 0.44 <= z <= 0.96 and abs(x) < 0.26:
            # Remove lower-leg / foot / arm bleed from the skirt
            for gidx in list(weights.keys()):
                gname = idx_to_name.get(gidx, "")
                if gname in lower_leg_bones or gname in arm_bones:
                    weights.pop(gidx, None)
            # Smooth analytical blend across skirt height and X:
            # At z=0.96 (waist), mostly Hips (0.90); at z=0.44 (hem), blend softly so front center doesn't jut out
            t_z = max(0.0, min(1.0, (z - 0.44) / (0.96 - 0.44)))  # 0 at hem, 1 at waist
            center_damp = max(0.0, 1.0 - abs(x) / 0.09)
            hips_share = min(0.92, 0.35 + 0.55 * (t_z ** 1.1) + 0.16 * center_damp * (1.0 - t_z))
            leg_share = 1.0 - hips_share
            # Smooth left/right thigh transition across X in [-0.13, +0.13]
            s = max(-1.0, min(1.0, x / 0.13))
            left_frac = 0.5 + 0.5 * math.sin(s * math.pi * 0.5)
            right_frac = 1.0 - left_frac
            # Preserve any Spine weight near the waist (z > 0.85)
            spine_w = sum(val for gi, val in weights.items() if idx_to_name.get(gi, "") == "mixamorig:Spine")
            spine_w = min(spine_w, 0.35 * max(0.0, (z - 0.84) / 0.12))
            rem = 1.0 - spine_w
            new_w = {}
            if spine_w > 1e-4:
                sp_idx = get_vg_idx("mixamorig:Spine")
                if sp_idx >= 0:
                    new_w[sp_idx] = spine_w
            if hips_idx >= 0:
                new_w[hips_idx] = rem * hips_share
            if lupleg_idx >= 0 and leg_share * left_frac > 1e-4:
                new_w[lupleg_idx] = rem * leg_share * left_frac
            if rupleg_idx >= 0 and leg_share * right_frac > 1e-4:
                new_w[rupleg_idx] = rem * leg_share * right_frac
            weights = new_w

        # 5. Upper body (z > 1.52): lock head/turban to Head/Neck so it doesn't deform weirdly
        if z > 1.54 and abs(x) < 0.15:
            head_idx = get_vg_idx("mixamorig:Head")
            neck_idx = get_vg_idx("mixamorig:Neck")
            t_h = max(0.0, min(1.0, (z - 1.54) / 0.08))
            weights = {}
            if head_idx >= 0 and t_h > 1e-4:
                weights[head_idx] = t_h
            if neck_idx >= 0 and (1.0 - t_h) > 1e-4:
                weights[neck_idx] = 1.0 - t_h

        # Fallback if a vertex lost all weights
        if not weights:
            if z < 0.44:
                fallback = get_vg_idx("mixamorig:LeftLeg" if x >= 0 else "mixamorig:RightLeg")
            else:
                fallback = hips_idx
            if fallback >= 0:
                weights[fallback] = 1.0

        # Normalize and write back
        total = sum(weights.values())
        if total > 1e-6:
            for gidx in list(weights.keys()):
                weights[gidx] /= total

        # Remove vertex from all groups, then assign cleaned weights
        for g in v.groups:
            if g.group not in weights:
                vgs[g.group].remove([v.index])
        for gidx, val in weights.items():
            vgs[gidx].add([v.index], val, 'REPLACE')

    # Smooth weights slightly on the whole mesh and enforce max 4 influences per vertex
    set_active(mesh_obj)
    bpy.ops.object.mode_set(mode='WEIGHT_PAINT')
    bpy.ops.object.vertex_group_smooth(group_select_mode='ALL', factor=0.35, repeat=2, expand=0.0)
    bpy.ops.object.vertex_group_limit_total(group_select_mode='ALL', limit=4)
    bpy.ops.object.vertex_group_normalize_all(group_select_mode='ALL', lock_active=False)
    bpy.ops.object.mode_set(mode='OBJECT')
    print(f"MASKELI_WEIGHTS: cleaned {n_verts} verts")


def build_rig():
    clear_scene()

    # 1. Import YBot armature (keep untouched rest pose!)
    bpy.ops.import_scene.fbx(filepath=YBOT_FBX)
    ybot_arm = None
    for obj in list(bpy.data.objects):
        if obj.type == 'ARMATURE':
            ybot_arm = obj
        else:
            bpy.data.objects.remove(obj, do_unlink=True)
    assert ybot_arm is not None, "YBot armature not found"
    # Clear any animation on YBot
    if ybot_arm.animation_data:
        ybot_arm.animation_data_clear()

    # 2. Import Maskeli_Govde mesh
    bpy.ops.import_scene.fbx(filepath=MESH_FBX)
    mesh_obj = [o for o in bpy.data.objects if o.type == 'MESH'][0]
    mesh_obj.name = "SK_Maskeli_Govde"

    # Decimate to ~16k tris to match SM_Maskeli_Govde budget and keep FBX/uasset compact
    orig_polys = len(mesh_obj.data.polygons)
    if orig_polys > 16500:
        set_active(mesh_obj)
        dec = mesh_obj.modifiers.new("Decimate", 'DECIMATE')
        dec.ratio = 16000.0 / float(orig_polys)
        dec.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier=dec.name)
    print(f"MASKELI_DECIMATE: {orig_polys} -> {len(mesh_obj.data.polygons)} polys")

    # Align Maskeli_Govde to YBot:
    # Tripo faces +X, YBot faces -Y -> rotate -90 deg around Z.
    # Scale so height = 1.80m (matching YBot 1.805m) and feet rest on Z=0.
    pts = [mesh_obj.matrix_world @ mathutils.Vector(c) for c in mesh_obj.bound_box]
    min_z = min(p.z for p in pts)
    max_z = max(p.z for p in pts)
    h = max_z - min_z
    scale_f = 1.80 / h
    mesh_obj.rotation_euler = (0.0, 0.0, -math.pi / 2.0)
    mesh_obj.scale = (scale_f, scale_f, scale_f)
    mesh_obj.location = (0.0, 0.0, -min_z * scale_f)
    set_active(mesh_obj)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    # Shift Y slightly so spine/hips align with YBot's Y center (~0.01)
    verts_w = [v.co for v in mesh_obj.data.vertices]
    torso_y = [v.y for v in verts_w if 0.90 < v.z < 1.45 and abs(v.x) < 0.15]
    if torso_y:
        avg_y = sum(torso_y) / len(torso_y)
        shift_y = 0.02 - avg_y
        mesh_obj.location.y = shift_y
        bpy.ops.object.transform_apply(location=True, rotation=False, scale=False)
        print(f"MASKELI_ALIGN: torso avg_y={avg_y:.4f} shifted by {shift_y:.4f}")

    arm_down_angle, lf_x, rf_x = measure_mesh_arms_and_legs(mesh_obj)

    # 3. Create temporary A-pose duplicate of YBot armature to bind A-pose mesh cleanly
    set_active(ybot_arm)
    bpy.ops.object.duplicate()
    apose_arm = bpy.context.active_object
    apose_arm.name = "Arm_APose"

    # Compute exact local rotation needed to swing LeftArm and RightArm downward from T-pose to A-pose
    # In Blender world space, LeftArm points along +X, RightArm points along -X.
    # Swinging LeftArm down by arm_down_angle rotates around world +Y by +arm_down_angle!
    # Swinging RightArm down by arm_down_angle rotates around world +Y by -arm_down_angle!
    # Also widen legs slightly in A-pose to match Maskeli's wider foot stance (YBot feet are at +-0.091, Maskeli at +-0.145)
    leg_out_angle = math.atan2(max(0.0, lf_x - 0.091), 0.85)
    print(f"MASKELI_POSE_FIT: arm_down_deg={math.degrees(arm_down_angle):.1f}, leg_out_deg={math.degrees(leg_out_angle):.1f}")

    set_active(apose_arm)
    bpy.ops.object.mode_set(mode='POSE')

    def rotate_pose_bone_world(arm_obj, bone_name, world_axis, angle_rad):
        pb = arm_obj.pose.bones[bone_name]
        pb.rotation_mode = 'QUATERNION'
        # Convert world rotation axis to bone local space
        bone_world = (arm_obj.matrix_world @ pb.matrix).to_3x3().normalized()
        local_axis = bone_world.inverted() @ mathutils.Vector(world_axis)
        q_delta = mathutils.Quaternion(local_axis.normalized(), angle_rad)
        pb.rotation_quaternion = q_delta @ pb.rotation_quaternion
        bpy.context.view_layer.update()
        return q_delta

    # Store deltas so we can invert back to exact T-pose later
    deltas = {}
    deltas["mixamorig:LeftArm"] = rotate_pose_bone_world(apose_arm, "mixamorig:LeftArm", (0, 1, 0), arm_down_angle)
    deltas["mixamorig:RightArm"] = rotate_pose_bone_world(apose_arm, "mixamorig:RightArm", (0, 1, 0), -arm_down_angle)
    if leg_out_angle > 0.01:
        deltas["mixamorig:LeftUpLeg"] = rotate_pose_bone_world(apose_arm, "mixamorig:LeftUpLeg", (0, 1, 0), -leg_out_angle)
        deltas["mixamorig:RightUpLeg"] = rotate_pose_bone_world(apose_arm, "mixamorig:RightUpLeg", (0, 1, 0), leg_out_angle)

    # Apply this A-pose as rest pose on apose_arm
    bpy.ops.pose.armature_apply(selected=False)
    bpy.ops.object.mode_set(mode='OBJECT')

    # 4. Bind Maskeli_Govde to apose_arm with Automatic Weights
    bpy.ops.object.select_all(action='DESELECT')
    mesh_obj.select_set(True)
    apose_arm.select_set(True)
    bpy.context.view_layer.objects.active = apose_arm
    bpy.ops.object.parent_set(type='ARMATURE_AUTO')

    # Clean weights while mesh is still in A-pose (matching our spatial coordinates!)
    clean_weights(mesh_obj, apose_arm)

    # 5. Rotate apose_arm BACK to exact YBot T-pose, and bake mesh into T-pose!
    set_active(apose_arm)
    bpy.ops.object.mode_set(mode='POSE')
    for bname, q_delta in deltas.items():
        pb = apose_arm.pose.bones[bname]
        pb.rotation_mode = 'QUATERNION'
        pb.rotation_quaternion = q_delta.inverted()
    bpy.context.view_layer.update()
    bpy.ops.object.mode_set(mode='OBJECT')

    # Apply the Armature modifier on mesh_obj so vertices are now permanently in T-pose!
    set_active(mesh_obj)
    for mod in list(mesh_obj.modifiers):
        if mod.type == 'ARMATURE':
            bpy.ops.object.modifier_apply(modifier=mod.name)
    # Unparent mesh_obj keeping transform, delete apose_arm
    bpy.ops.object.parent_clear(type='CLEAR_KEEP_TRANSFORM')
    bpy.data.objects.remove(apose_arm, do_unlink=True)

    # 6. Parent T-posed mesh_obj to the ORIGINAL untouched YBot T-pose armature!
    bpy.ops.object.select_all(action='DESELECT')
    mesh_obj.select_set(True)
    ybot_arm.select_set(True)
    bpy.context.view_layer.objects.active = ybot_arm
    bpy.ops.object.parent_set(type='ARMATURE')  # Keeps existing cleaned vertex groups!

    # Rename armature cleanly? Keep 'Armature' (same as Mixamo FBXs) so Unreal matches seamlessly!
    print(f"MASKELI_EXPORT: writing {OUT_FBX}")
    bpy.ops.object.select_all(action='DESELECT')
    ybot_arm.select_set(True)
    mesh_obj.select_set(True)
    bpy.context.view_layer.objects.active = ybot_arm
    bpy.ops.export_scene.fbx(
        filepath=OUT_FBX,
        use_selection=True,
        object_types={'ARMATURE', 'MESH'},
        use_mesh_modifiers=False,
        add_leaf_bones=False,
        bake_anim=False,
        mesh_smooth_type='FACE',
        path_mode='AUTO',
    )
    print(f"MASKELI_EXPORT: done, size={os.path.getsize(OUT_FBX)} bytes")

    # 7. Render Blender preview in A_Masked_Walk pose!
    # Import A_Masked_Walk.fbx just to grab its action and assign it to ybot_arm
    before_objs = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=WALK_FBX)
    walk_objs = [o for o in bpy.data.objects if o not in before_objs]
    walk_arm = [o for o in walk_objs if o.type == 'ARMATURE'][0]
    walk_action = walk_arm.animation_data.action
    if not ybot_arm.animation_data:
        ybot_arm.animation_data_create()
    ybot_arm.animation_data.action = walk_action
    if hasattr(walk_action, "slots") and len(walk_action.slots) > 0:
        ybot_arm.animation_data.action_slot = walk_action.slots[0]
    for o in walk_objs:
        bpy.data.objects.remove(o, do_unlink=True)

    # Assign diffuse texture for clear visual inspection
    mat = bpy.data.materials.new("PreviewMat")
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    if os.path.exists(TEX_PATH):
        tex = nt.nodes.new("ShaderNodeTexImage")
        tex.image = bpy.data.images.load(TEX_PATH)
        nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.85
    mesh_obj.data.materials.clear()
    mesh_obj.data.materials.append(mat)

    scene = bpy.context.scene
    scene.render.engine = 'BLENDER_WORKBENCH'
    scene.display.shading.light = 'STUDIO'
    scene.display.shading.color_type = 'TEXTURE' if os.path.exists(TEX_PATH) else 'MATERIAL'
    scene.render.resolution_x = 640
    scene.render.resolution_y = 640
    scene.render.image_settings.file_format = 'PNG'

    cam_data = bpy.data.cameras.new("Cam")
    cam_data.type = 'ORTHO'
    cam_data.ortho_scale = 2.15
    cam = bpy.data.objects.new("Cam", cam_data)
    scene.collection.objects.link(cam)
    scene.camera = cam

    # Measure foot travel (stride length) across the walk cycle for accurate Unreal play rate matching
    lf_ys = []
    rf_ys = []
    fr0, fr1 = int(walk_action.frame_range[0]), int(walk_action.frame_range[1])
    for f in range(fr0, fr1 + 1):
        scene.frame_set(f)
        bpy.context.view_layer.update()
        lf = ybot_arm.matrix_world @ ybot_arm.pose.bones["mixamorig:LeftFoot"].head
        rf = ybot_arm.matrix_world @ ybot_arm.pose.bones["mixamorig:RightFoot"].head
        lf_ys.append(lf.y)
        rf_ys.append(rf.y)
    # In-place walk: foot sweeps backward while planted; stride ~ 2 * (max(y) - min(y))
    lf_span = max(lf_ys) - min(lf_ys)
    rf_span = max(rf_ys) - min(rf_ys)
    cycle_sec = (fr1 - fr0) / 30.0
    print(f"MASKELI_STRIDE: frames={fr0}..{fr1} ({cycle_sec:.3f}s) lf_span={lf_span:.3f}m rf_span={rf_span:.3f}m "
          f"cycle_dist_180cm={(lf_span + rf_span):.3f}m speed_at_200cm={((lf_span + rf_span) * 200.0 / 1.80 / cycle_sec):.1f}cm/s")

    # Render side views at frames 1, 12, 23 and 3/4 front view at frame 12
    renders = [
        ("maskeli_walk_side_f01.png", 1, (3.0, 0.0, 0.90), (math.pi / 2.0, 0.0, math.pi / 2.0)),
        ("maskeli_walk_side_f12.png", 12, (3.0, 0.0, 0.90), (math.pi / 2.0, 0.0, math.pi / 2.0)),
        ("maskeli_walk_side_f23.png", 23, (3.0, 0.0, 0.90), (math.pi / 2.0, 0.0, math.pi / 2.0)),
        ("maskeli_walk_front34_f12.png", 12, (1.8, -2.4, 0.90), (math.pi / 2.0, 0.0, math.atan2(1.8, 2.4))),
    ]
    for fname, frame, loc, rot in renders:
        scene.frame_set(frame)
        bpy.context.view_layer.update()
        cam.location = loc
        cam.rotation_euler = rot
        scene.render.filepath = os.path.join(PREVIEW_DIR, fname)
        bpy.ops.render.render(write_still=True)


build_rig()
