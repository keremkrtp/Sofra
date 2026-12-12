import math
import mathutils
import os
import bmesh
import bpy

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
YBOT_FBX = os.path.join(ROOT, "Content", "Sofra", "Characters", "Guest", "Mixamo", "SK_Guest_YBot.fbx")
SIT_IDLE_FBX = os.path.join(ROOT, "Content", "Sofra", "Characters", "Guest", "Mixamo", "A_Sit_Idle.fbx")
SIT_TABLE_FBX = os.path.join(ROOT, "Content", "Sofra", "Characters", "Guest", "Mixamo", "A_Sit_Idle_Table.fbx")
SIT_BOW_FBX = os.path.join(ROOT, "Content", "Sofra", "Characters", "Guest", "Mixamo", "A_Sit_Bow.fbx")
MESH_FBX = os.path.join(ROOT, "Content", "Sofra", "Characters", "Misafir_Govde", "Misafir_Govde.fbx")
TEX_PATH = os.path.join(ROOT, "Saved", "ModelTex", "T_Misafir_Govde_D.jpg")
EXPORT_DIR = os.path.join(ROOT, "Saved", "AnimExport")
PREVIEW_DIR = os.path.join(ROOT, "Saved", "AnimPreview")
os.makedirs(EXPORT_DIR, exist_ok=True)
os.makedirs(PREVIEW_DIR, exist_ok=True)
OUT_FBX = os.path.join(EXPORT_DIR, "SK_Misafir_Govde.fbx")


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def set_active(obj):
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj


def _extract_boundary_loops(bm):
    """Return ordered vertex loops for all open boundary edges in bm."""
    boundary_edges = [e for e in bm.edges if e.is_boundary]
    adj = {}
    for e in boundary_edges:
        v0, v1 = e.verts[0], e.verts[1]
        adj.setdefault(v0, []).append((e, v1))
        adj.setdefault(v1, []).append((e, v0))

    visited_edges = set()
    loops = []
    for start_e in boundary_edges:
        if start_e in visited_edges:
            continue
        loop = [start_e.verts[0], start_e.verts[1]]
        visited_edges.add(start_e)
        cur = start_e.verts[1]
        while True:
            nxt = None
            for e, other in adj.get(cur, ()):
                if e not in visited_edges:
                    visited_edges.add(e)
                    nxt = other
                    break
            if nxt is None:
                break
            if nxt == loop[0]:
                break
            loop.append(nxt)
            cur = nxt
        if len(loop) >= 3:
            loops.append(loop)
    return loops


def _vert_uv(v, uv_layer):
    """Average UV of existing loops incident to vertex v."""
    if uv_layer is None:
        return mathutils.Vector((0.5, 0.5))
    acc = mathutils.Vector((0.0, 0.0))
    n = 0
    for l in v.link_loops:
        acc += l[uv_layer].uv
        n += 1
    return (acc / n) if n > 0 else mathutils.Vector((0.5, 0.5))


def _cap_loop_with_uv(bm, loop, uv_layer, center_offset=mathutils.Vector((0.0, 0.0, 0.0))):
    """Close an open boundary vertex loop with a triangulated fan to its centroid."""
    n = len(loop)
    if n < 3:
        return
    uvs = [_vert_uv(v, uv_layer) for v in loop]
    center_co = sum((v.co for v in loop), mathutils.Vector()) / n + center_offset
    center_uv = sum(uvs, mathutils.Vector((0.0, 0.0))) / n
    vc = bm.verts.new(center_co)
    for i in range(n):
        v0 = loop[i]
        v1 = loop[(i + 1) % n]
        try:
            f = bm.faces.new((v0, v1, vc))
            f.smooth = True
            if uv_layer is not None:
                f.loops[0][uv_layer].uv = uvs[i]
                f.loops[1][uv_layer].uv = uvs[(i + 1) % n]
                f.loops[2][uv_layer].uv = center_uv
        except ValueError:
            pass


def _close_collar_loop(bm, loop, uv_layer):
    """Extrude a smooth rolled cloth collar ring from the neck cut and cap the interior solidly."""
    n = len(loop)
    if n < 3:
        return
    uvs = [_vert_uv(v, uv_layer) for v in loop]
    c = sum((v.co for v in loop), mathutils.Vector()) / n

    # Build 2 inward-rolling rings: subtle rounded collar rim, then tucked down inside throat
    ring1 = []
    ring2 = []
    for v in loop:
        d = v.co - c
        p1 = mathutils.Vector((c.x + d.x * 0.86, c.y + d.y * 0.86, v.co.z + 0.004))
        p2 = mathutils.Vector((c.x + d.x * 0.58, c.y + d.y * 0.58, v.co.z - 0.024))
        ring1.append(bm.verts.new(p1))
        ring2.append(bm.verts.new(p2))

    for r_a, r_b in ((loop, ring1), (ring1, ring2)):
        for i in range(n):
            inext = (i + 1) % n
            try:
                f = bm.faces.new((r_a[i], r_a[inext], r_b[inext], r_b[i]))
                f.smooth = True
                if uv_layer is not None:
                    f.loops[0][uv_layer].uv = uvs[i]
                    f.loops[1][uv_layer].uv = uvs[inext]
                    f.loops[2][uv_layer].uv = uvs[inext]
                    f.loops[3][uv_layer].uv = uvs[i]
            except ValueError:
                pass

    # Cap inner throat disk solidly so no light can ever shine through the neck
    center_uv = sum(uvs, mathutils.Vector((0.0, 0.0))) / n
    vc = bm.verts.new(mathutils.Vector((c.x, c.y, c.z - 0.028)))
    for i in range(n):
        inext = (i + 1) % n
        try:
            f = bm.faces.new((ring2[i], ring2[inext], vc))
            f.smooth = True
            if uv_layer is not None:
                f.loops[0][uv_layer].uv = uvs[i]
                f.loops[1][uv_layer].uv = uvs[inext]
                f.loops[2][uv_layer].uv = center_uv
        except ValueError:
            pass


def trim_head_and_arms(mesh_obj):
    """Cleanly plane-bisect head and A-pose arms, roll a smooth cloth collar, and cap armhole openings."""
    set_active(mesh_obj)
    bm = bmesh.new()
    bm.from_mesh(mesh_obj.data)
    uv_layer = bm.loops.layers.uv.active
    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()

    # 1. Cleanly slice the head off right at the neck collar line (Z=1.532, above shoulders) -> zero jagged spikes!
    bmesh.ops.bisect_plane(
        bm,
        geom=list(bm.verts) + list(bm.edges) + list(bm.faces),
        plane_co=(0.0, 0.0, 1.532),
        plane_no=(0.0, 0.0, 1.0),
        clear_outer=True,
        clear_inner=False,
    )

    # 2. Cleanly slice A-pose sleeves off the upper torso (z > 0.90) along x = +-0.192 without touching the skirt.
    for side_sign in (1.0, -1.0):
        upper_faces = [
            f for f in bm.faces
            if f.calc_center_median().z > 0.90 and (f.calc_center_median().x * side_sign) > 0.08
        ]
        upper_edges = list({e for f in upper_faces for e in f.edges})
        upper_verts = list({v for f in upper_faces for v in f.verts})
        if upper_faces:
            bmesh.ops.bisect_plane(
                bm,
                geom=upper_verts + upper_edges + upper_faces,
                plane_co=(0.190 * side_sign, 0.0, 1.25),
                plane_no=(side_sign, 0.0, 0.0),
                clear_outer=True,
                clear_inner=False,
            )

    # Remove any detached forearm/hand vertices below z=0.96 that were outside the torso silhouette
    stray_arm = [v for v in bm.verts if 0.86 < v.co.z <= 0.96 and abs(v.co.x) > 0.220]
    if stray_arm:
        bmesh.ops.delete(bm, geom=stray_arm, context='VERTS')

    # Keep only the largest connected component so no detached sleeve/hand islands survive!
    visited = set()
    components = []
    for v in bm.verts:
        if v in visited:
            continue
        comp = []
        stack = [v]
        visited.add(v)
        while stack:
            cur = stack.pop()
            comp.append(cur)
            for e in cur.link_edges:
                other = e.other_vert(cur)
                if other not in visited:
                    visited.add(other)
                    stack.append(other)
        components.append(comp)
    components.sort(key=len, reverse=True)
    if len(components) > 1:
        stray = [v for c in components[1:] for v in c]
        bmesh.ops.delete(bm, geom=stray, context='VERTS')
        print(f"GUEST_TRIM: removed {len(stray)} stray island verts across {len(components)-1} islands")

    # 3. Inspect and close all upper open boundary loops: smooth rolled collar at neck, watertight caps at armholes!
    loops = _extract_boundary_loops(bm)
    print(f"GUEST_TRIM: found {len(loops)} boundary loops")
    for idx, loop in enumerate(loops):
        avg = sum((v.co for v in loop), mathutils.Vector()) / len(loop)
        print(f"  loop[{idx}]: len={len(loop)} avg=({avg.x:.3f}, {avg.y:.3f}, {avg.z:.3f})")
        if avg.z > 1.44 and abs(avg.x) < 0.09:
            _close_collar_loop(bm, loop, uv_layer)
            print(f"  -> closed as rolled cloth collar")
        elif avg.z > 0.85 and abs(avg.x) > 0.10:
            # Cap armhole solidly slightly tucked inward so shoulder cap has zero light leak behind it
            inward = mathutils.Vector((-0.015 if avg.x > 0 else 0.015, 0.0, 0.0))
            _cap_loop_with_uv(bm, loop, uv_layer, center_offset=inward)
            print(f"  -> capped armhole solidly")

    bmesh.ops.triangulate(bm, faces=bm.faces)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)

    bm.to_mesh(mesh_obj.data)
    bm.free()
    mesh_obj.data.update()
    print(f"GUEST_TRIM: remaining verts={len(mesh_obj.data.vertices)} polys={len(mesh_obj.data.polygons)}")


def clean_guest_weights(mesh_obj):
    """Clean weights for seated torso + kaftan skirt + legs; zero out all arm/head influences."""
    mesh = mesh_obj.data
    vgs = mesh_obj.vertex_groups
    idx_to_name = {g.index: g.name for g in vgs}

    def get_vg_idx(name):
        g = vgs.get(name)
        return g.index if g else -1

    hips_idx = get_vg_idx("mixamorig:Hips")
    spine_idx = get_vg_idx("mixamorig:Spine")
    spine1_idx = get_vg_idx("mixamorig:Spine1")
    spine2_idx = get_vg_idx("mixamorig:Spine2")
    neck_idx = get_vg_idx("mixamorig:Neck")
    shl_idx = get_vg_idx("mixamorig:LeftShoulder")
    shr_idx = get_vg_idx("mixamorig:RightShoulder")
    lupleg_idx = get_vg_idx("mixamorig:LeftUpLeg")
    rupleg_idx = get_vg_idx("mixamorig:RightUpLeg")
    lleg_idx = get_vg_idx("mixamorig:LeftLeg")
    rleg_idx = get_vg_idx("mixamorig:RightLeg")

    arm_or_head_bones = set()
    for g in vgs:
        if any(k in g.name for k in ("Arm", "Hand", "Thumb", "Index", "Middle", "Ring", "Pinky", "Head")):
            arm_or_head_bones.add(g.name)

    left_leg_bones = {"mixamorig:LeftUpLeg", "mixamorig:LeftLeg", "mixamorig:LeftFoot", "mixamorig:LeftToeBase"}
    right_leg_bones = {"mixamorig:RightUpLeg", "mixamorig:RightLeg", "mixamorig:RightFoot", "mixamorig:RightToeBase"}
    lower_leg_bones = {"mixamorig:LeftLeg", "mixamorig:LeftFoot", "mixamorig:LeftToeBase",
                       "mixamorig:RightLeg", "mixamorig:RightFoot", "mixamorig:RightToeBase"}

    for v in mesh.vertices:
        x, y, z = v.co.x, v.co.y, v.co.z
        weights = {}
        for g in v.groups:
            if g.weight > 1e-5:
                weights[g.group] = g.weight

        # 1. Remove ALL arm/hand/finger/head weights; redirect arm weights to Shoulder/Spine2, head to Neck
        for gidx in list(weights.keys()):
            gname = idx_to_name.get(gidx, "")
            if gname in arm_or_head_bones:
                val = weights.pop(gidx)
                if "Head" in gname:
                    if neck_idx >= 0:
                        weights[neck_idx] = weights.get(neck_idx, 0.0) + val
                elif "Left" in gname:
                    if shl_idx >= 0:
                        weights[shl_idx] = weights.get(shl_idx, 0.0) + val * 0.55
                    if spine2_idx >= 0:
                        weights[spine2_idx] = weights.get(spine2_idx, 0.0) + val * 0.45
                elif "Right" in gname:
                    if shr_idx >= 0:
                        weights[shr_idx] = weights.get(shr_idx, 0.0) + val * 0.55
                    if spine2_idx >= 0:
                        weights[spine2_idx] = weights.get(spine2_idx, 0.0) + val * 0.45

        # 2. Below kaftan hem (z < 0.44): strict left/right leg separation
        if z < 0.44:
            for gidx in list(weights.keys()):
                gname = idx_to_name.get(gidx, "")
                if x >= 0.0 and gname in right_leg_bones:
                    weights.pop(gidx, None)
                elif x < 0.0 and gname in left_leg_bones:
                    weights.pop(gidx, None)
                elif "Spine" in gname or "Shoulder" in gname or "Neck" in gname:
                    weights.pop(gidx, None)

        # 3. Kaftan skirt zone (0.44 <= z <= 0.96): smooth sitting drape over bent thighs & knees!
        # Waist (z~0.96) -> Hips/Spine; thigh (z~0.60..0.90) -> UpLeg + Hips;
        # knee hem (z~0.44..0.60) -> blend smoothly into Shin (LeftLeg/RightLeg) so hem drapes DOWN over knees!
        if 0.44 <= z <= 0.96:
            for gidx in list(weights.keys()):
                gname = idx_to_name.get(gidx, "")
                if "Foot" in gname or "Toe" in gname or "Shoulder" in gname or "Neck" in gname:
                    weights.pop(gidx, None)
            t_z = max(0.0, min(1.0, (z - 0.44) / (0.96 - 0.44)))  # 0 at knee hem, 1 at waist
            s = max(-1.0, min(1.0, x / 0.10))
            left_frac = 0.5 + 0.5 * math.sin(s * math.pi * 0.5)
            right_frac = 1.0 - left_frac

            spine_w = 0.25 * max(0.0, (z - 0.85) / 0.11)
            hips_w = (1.0 - spine_w) * (0.06 + 0.84 * (t_z ** 1.6))
            # Below z=0.60 (around knee), smoothly transfer weight from UpLeg to Shin so hem drops vertically
            shin_frac = max(0.0, min(1.0, (0.60 - z) / 0.16)) ** 1.2
            leg_total = max(0.0, 1.0 - spine_w - hips_w)
            upleg_w = leg_total * (1.0 - shin_frac)
            shin_w = leg_total * shin_frac

            new_w = {}
            if spine_w > 1e-4 and spine_idx >= 0:
                new_w[spine_idx] = spine_w
            if hips_w > 1e-4 and hips_idx >= 0:
                new_w[hips_idx] = hips_w
            if upleg_w * left_frac > 1e-4 and lupleg_idx >= 0:
                new_w[lupleg_idx] = upleg_w * left_frac
            if upleg_w * right_frac > 1e-4 and rupleg_idx >= 0:
                new_w[rupleg_idx] = upleg_w * right_frac
            if shin_w * left_frac > 1e-4 and lleg_idx >= 0:
                new_w[lleg_idx] = shin_w * left_frac
            if shin_w * right_frac > 1e-4 and rleg_idx >= 0:
                new_w[rleg_idx] = shin_w * right_frac
            weights = new_w

        # 4. Torso above waist (z > 0.96): ensure clean spine/shoulder weighting, no leg pull
        if z > 0.96:
            for gidx in list(weights.keys()):
                gname = idx_to_name.get(gidx, "")
                if gname in left_leg_bones or gname in right_leg_bones:
                    weights.pop(gidx, None)

        if not weights:
            fallback = lleg_idx if (z < 0.44 and x >= 0) else (rleg_idx if z < 0.44 else hips_idx)
            if fallback >= 0:
                weights[fallback] = 1.0

        total = sum(weights.values())
        if total > 1e-6:
            for gidx in list(weights.keys()):
                weights[gidx] /= total

        for g in v.groups:
            if g.group not in weights:
                vgs[g.group].remove([v.index])
        for gidx, val in weights.items():
            vgs[gidx].add([v.index], val, 'REPLACE')

    set_active(mesh_obj)
    bpy.ops.object.mode_set(mode='WEIGHT_PAINT')
    bpy.ops.object.vertex_group_smooth(group_select_mode='ALL', factor=0.40, repeat=3, expand=0.0)
    bpy.ops.object.vertex_group_limit_total(group_select_mode='ALL', limit=4)
    bpy.ops.object.vertex_group_normalize_all(group_select_mode='ALL', lock_active=False)
    bpy.ops.object.mode_set(mode='OBJECT')
    print(f"GUEST_WEIGHTS: cleaned {len(mesh.vertices)} verts")


def build_guest_rig():
    clear_scene()

    # 1. Import untouched YBot armature
    bpy.ops.import_scene.fbx(filepath=YBOT_FBX)
    ybot_arm = None
    for obj in list(bpy.data.objects):
        if obj.type == 'ARMATURE':
            ybot_arm = obj
        else:
            bpy.data.objects.remove(obj, do_unlink=True)
    assert ybot_arm is not None
    if ybot_arm.animation_data:
        ybot_arm.animation_data_clear()

    # 2. Import Misafir_Govde mesh and decimate to ~12k tris
    bpy.ops.import_scene.fbx(filepath=MESH_FBX)
    mesh_obj = [o for o in bpy.data.objects if o.type == 'MESH'][0]
    mesh_obj.name = "SK_Misafir_Govde"

    orig_polys = len(mesh_obj.data.polygons)
    if orig_polys > 13000:
        set_active(mesh_obj)
        dec = mesh_obj.modifiers.new("Decimate", 'DECIMATE')
        dec.ratio = 12500.0 / float(orig_polys)
        dec.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier=dec.name)
    print(f"GUEST_DECIMATE: {orig_polys} -> {len(mesh_obj.data.polygons)} polys")

    # Align to YBot (height 1.80m, facing -Y, feet on Z=0)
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

    verts_w = [v.co for v in mesh_obj.data.vertices]
    torso_y = [v.y for v in verts_w if 0.90 < v.z < 1.45 and abs(v.x) < 0.15]
    if torso_y:
        shift_y = 0.02 - (sum(torso_y) / len(torso_y))
        mesh_obj.location.y = shift_y
        bpy.ops.object.transform_apply(location=True, rotation=False, scale=False)

    # 3. Trim head and arms cleanly (arms & head stay code-driven!)
    trim_head_and_arms(mesh_obj)

    # 4. Bind directly to untouched YBot armature with automatic weights and clean them!
    bpy.ops.object.select_all(action='DESELECT')
    mesh_obj.select_set(True)
    ybot_arm.select_set(True)
    bpy.context.view_layer.objects.active = ybot_arm
    bpy.ops.object.parent_set(type='ARMATURE_AUTO')

    clean_guest_weights(mesh_obj)

    # 5. Export FBX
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
    print(f"GUEST_EXPORT: done, size={os.path.getsize(OUT_FBX)} bytes")

    # 6. Preview in all three sitting animations + print exact Neck/Shoulder/Hips positions!
    mat = bpy.data.materials.new("GuestPreviewMat")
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
    cam_data.ortho_scale = 1.65
    cam = bpy.data.objects.new("Cam", cam_data)
    scene.collection.objects.link(cam)
    scene.camera = cam

    for label, anim_path in [("sit_idle", SIT_IDLE_FBX), ("sit_table", SIT_TABLE_FBX), ("sit_bow", SIT_BOW_FBX)]:
        before = set(bpy.data.objects)
        bpy.ops.import_scene.fbx(filepath=anim_path)
        new_objs = [o for o in bpy.data.objects if o not in before]
        anim_arm = [o for o in new_objs if o.type == 'ARMATURE'][0]
        act = anim_arm.animation_data.action
        if not ybot_arm.animation_data:
            ybot_arm.animation_data_create()
        ybot_arm.animation_data.action = act
        if hasattr(act, "slots") and len(act.slots) > 0:
            ybot_arm.animation_data.action_slot = act.slots[0]
        for o in new_objs:
            bpy.data.objects.remove(o, do_unlink=True)

        scene.frame_set(15)
        bpy.context.view_layer.update()
        # Print key bone world locations (meters; remember facing -Y -> UE +X is -Y!)
        for bn in ("mixamorig:Hips", "mixamorig:Spine2", "mixamorig:Neck", "mixamorig:LeftShoulder", "mixamorig:RightShoulder", "mixamorig:LeftArm", "mixamorig:RightArm"):
            pb = ybot_arm.pose.bones.get(bn)
            if pb:
                p = ybot_arm.matrix_world @ pb.head
                print(f"  {label} {bn}: ({p.x:.3f}, {p.y:.3f}, {p.z:.3f})")

        # Front view
        cam.location = (0.0, -3.0, 0.72)
        cam.rotation_euler = (math.pi / 2.0, 0.0, 0.0)
        scene.render.filepath = os.path.join(PREVIEW_DIR, f"guest_{label}_front.png")
        bpy.ops.render.render(write_still=True)

        # Side view
        cam.location = (3.0, -0.1, 0.72)
        cam.rotation_euler = (math.pi / 2.0, 0.0, math.pi / 2.0)
        scene.render.filepath = os.path.join(PREVIEW_DIR, f"guest_{label}_side.png")
        bpy.ops.render.render(write_still=True)


build_guest_rig()
