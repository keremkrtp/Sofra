import math
import mathutils
import os
import bmesh
import bpy

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
YBOT_FBX = os.path.join(ROOT, "Content", "Sofra", "Characters", "Guest", "Mixamo", "SK_Guest_YBot.fbx")
WALK_FBX = os.path.join(ROOT, "Content", "Sofra", "Characters", "Guest", "Mixamo", "A_Masked_Walk.fbx")
STAND_FBX = os.path.join(ROOT, "Content", "Sofra", "Characters", "Guest", "Mixamo", "A_Masked_Stand.fbx")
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


def lerp(a, b, t):
    return a + (b - a) * t


def clamp(v, lo, hi):
    return max(lo, min(hi, v))


def smoothstep(e0, e1, x):
    t = clamp((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def add_lofted_tube(bm, uv_layer, rings, closed_u=True, cap_start=False, cap_end=False, u_scale=2.0, v_scale=1.5):
    """Add a lofted tube from a list of rings; each ring is a list of (x, y, z) tuples of equal length."""
    bm_rings = []
    n_u = len(rings[0])
    for ring in rings:
        bm_rings.append([bm.verts.new(p) for p in ring])

    n_v = len(bm_rings)
    for iv in range(n_v - 1):
        r0 = bm_rings[iv]
        r1 = bm_rings[iv + 1]
        v0 = iv / max(1, n_v - 1) * v_scale
        v1 = (iv + 1) / max(1, n_v - 1) * v_scale
        count = n_u if closed_u else (n_u - 1)
        for iu in range(count):
            inext = (iu + 1) % n_u
            u0 = iu / float(n_u) * u_scale
            u1 = (iu + 1) / float(n_u) * u_scale
            try:
                f = bm.faces.new((r0[iu], r0[inext], r1[inext], r1[iu]))
                f.smooth = True
                for loop, uv in zip(f.loops, ((u0, v0), (u1, v0), (u1, v1), (u0, v1))):
                    loop[uv_layer].uv = uv
            except ValueError:
                pass

    all_verts = [v for r in bm_rings for v in r]

    if cap_start and len(bm_rings[0]) >= 3:
        c = sum((v.co for v in bm_rings[0]), mathutils.Vector()) / len(bm_rings[0])
        vc = bm.verts.new(c)
        all_verts.append(vc)
        for iu in range(n_u):
            inext = (iu + 1) % n_u
            try:
                f = bm.faces.new((vc, bm_rings[0][inext], bm_rings[0][iu]))
                f.smooth = True
            except ValueError:
                pass

    if cap_end and len(bm_rings[-1]) >= 3:
        c = sum((v.co for v in bm_rings[-1]), mathutils.Vector()) / len(bm_rings[-1])
        vc = bm.verts.new(c)
        all_verts.append(vc)
        for iu in range(n_u):
            inext = (iu + 1) % n_u
            try:
                f = bm.faces.new((vc, bm_rings[-1][iu], bm_rings[-1][inext]))
                f.smooth = True
            except ValueError:
                pass

    return all_verts


def eval_profile(z, table):
    """Piecewise-linear interpolation of (z, rx, ry_front, ry_back, cy) profile table."""
    if z <= table[0][0]:
        return table[0][1:]
    if z >= table[-1][0]:
        return table[-1][1:]
    for i in range(len(table) - 1):
        z0 = table[i][0]
        z1 = table[i + 1][0]
        if z0 <= z <= z1:
            t = (z - z0) / max(1e-6, z1 - z0)
            # Smooth interpolation
            t = t * t * (3.0 - 2.0 * t)
            return tuple(lerp(table[i][k], table[i + 1][k], t) for k in range(1, 5))
    return table[-1][1:]


def build_cloak_and_mantle(bm, uv_layer):
    """
    Long near-black gothic cloak from shoulders (Z=1.55) down to ankles (Z=0.085),
    with thick inner hem lining and an upper draped shoulder mantle.
    Coordinate system: YBot rest pose, facing -Y, +X left, +Z up.
    """
    n_u = 40
    # (z, rx, ry_front, ry_back, cy)
    cloak_profile = [
        (0.085, 0.375, 0.285, 0.375, 0.035),
        (0.220, 0.355, 0.270, 0.345, 0.030),
        (0.420, 0.330, 0.255, 0.310, 0.025),
        (0.680, 0.300, 0.235, 0.275, 0.022),
        (0.950, 0.272, 0.210, 0.245, 0.024),
        (1.180, 0.258, 0.190, 0.222, 0.028),
        (1.360, 0.272, 0.185, 0.210, 0.030),
        (1.455, 0.268, 0.178, 0.198, 0.030),
        (1.515, 0.210, 0.155, 0.175, 0.028),
        (1.555, 0.148, 0.135, 0.150, 0.022),
    ]

    z_levels = [
        0.085, 0.125, 0.175, 0.235, 0.305, 0.385, 0.470, 0.560, 0.655, 0.750,
        0.845, 0.940, 1.030, 1.115, 1.200, 1.280, 1.350, 1.405, 1.445, 1.480,
        1.510, 1.535, 1.555,
    ]

    def cloak_ring(z, scale_r=1.0, hem_pinch=0.0):
        rx, ry_f, ry_b, cy = eval_profile(z, cloak_profile)
        # Organic fabric pleats: stronger toward ankle hem, calmer at shoulders
        fold_t = 1.0 - smoothstep(0.085, 1.42, z)
        ring = []
        for iu in range(n_u):
            # theta=0 is -Y (front), pi/2 is +X (left), pi is +Y (back)
            th = (2.0 * math.pi * iu) / n_u
            sx = math.sin(th)
            cf = math.cos(th)  # +1 front (-Y), -1 back (+Y)
            ry = ry_f if cf >= 0.0 else ry_b
            # Subtle heavy drapery pleats
            pleat = (
                0.013 * math.cos(7.0 * th + 0.35)
                + 0.008 * math.cos(11.0 * th - 0.6)
                + 0.007 * math.cos(5.0 * th + 1.1)
            ) * (0.18 + 1.15 * fold_t)
            # Back hem drops slightly lower than front so dark boots peek out cleanly in front
            z_mod = z
            if z < 0.25:
                back_drop = 0.028 * (1.0 - cf) * 0.5 * (1.0 - (z - 0.085) / 0.165)
                pleat_hem = 0.006 * math.cos(7.0 * th + 0.35) * (1.0 - (z - 0.085) / 0.165)
                z_mod = max(0.055, z - back_drop + pleat_hem)

            x = sx * (rx + pleat) * scale_r
            y = cy - cf * (ry + pleat) * scale_r
            ring.append((x, y, z_mod + hem_pinch))
        return ring

    # Build inner hem lining -> bottom hem lip -> outer cloak up to neck
    rings = []
    # Inner lining going down from Z=0.30 to Z=0.095 so bottom is completely dark/solid from below
    rings.append(cloak_ring(0.300, scale_r=0.86))
    rings.append(cloak_ring(0.180, scale_r=0.91))
    rings.append(cloak_ring(0.098, scale_r=0.955))
    rings.append(cloak_ring(0.085, scale_r=0.985, hem_pinch=-0.005))
    for z in z_levels:
        rings.append(cloak_ring(z, scale_r=1.0))

    add_lofted_tube(bm, uv_layer, rings, closed_u=True, cap_start=False, cap_end=False, u_scale=2.5, v_scale=2.5)

    # Draped upper gothic mantle / shoulder capelet (Z=1.10..1.54) for broad looming silhouette
    mantle_profile = [
        (1.120, 0.305, 0.212, 0.260, 0.032),
        (1.260, 0.298, 0.202, 0.242, 0.032),
        (1.390, 0.290, 0.192, 0.218, 0.032),
        (1.475, 0.260, 0.178, 0.196, 0.030),
        (1.535, 0.172, 0.148, 0.165, 0.024),
    ]
    mz_levels = [1.120, 1.190, 1.265, 1.340, 1.405, 1.455, 1.495, 1.535]
    m_rings = []
    # Smooth thick mantle hem bevel (no sharp pinch)
    for z, sr in [(1.148, 0.945), (1.125, 0.975)]:
        rx, ry_f, ry_b, cy = eval_profile(z, mantle_profile)
        ring = []
        for iu in range(n_u):
            th = (2.0 * math.pi * iu) / n_u
            sx = math.sin(th)
            cf = math.cos(th)
            ry = ry_f if cf >= 0.0 else ry_b
            pleat = (0.008 * math.cos(8.0 * th + 0.5) + 0.005 * math.cos(5.0 * th))
            drop = -0.075 * (1.0 - cf) * 0.5 - 0.035 * (sx * sx)
            ring.append((sx * (rx + pleat) * sr, cy - cf * (ry + pleat) * sr, z + drop))
        m_rings.append(ring)

    for z in mz_levels:
        rx, ry_f, ry_b, cy = eval_profile(z, mantle_profile)
        t_m = 1.0 - smoothstep(1.12, 1.53, z)
        ring = []
        for iu in range(n_u):
            th = (2.0 * math.pi * iu) / n_u
            sx = math.sin(th)
            cf = math.cos(th)
            ry = ry_f if cf >= 0.0 else ry_b
            pleat = (0.008 * math.cos(8.0 * th + 0.5) + 0.005 * math.cos(5.0 * th)) * t_m
            drop = (-0.075 * (1.0 - cf) * 0.5 - 0.035 * (sx * sx)) * t_m
            ring.append((sx * (rx + pleat), cy - cf * (ry + pleat), z + drop))
        m_rings.append(ring)

    add_lofted_tube(bm, uv_layer, m_rings, closed_u=True, cap_start=False, cap_end=False, u_scale=2.0, v_scale=0.8)


def build_deep_hood(bm, uv_layer):
    """
    Deep gothic hood & cowl framing the mask (mask sits recessed inside the hood opening).
    Hood is built as a parametric shell from the cowl throat up over the head and folded inward
    into a pitch-black inner cavity behind the mask.
    Head bone is at (0, 0.003, 1.601)..(0, 0.003, 1.797).
    """
    n_u = 36

    # Build the hood as a lofted shell along the arch from:
    # - inner back dome behind the mask -> inner rim -> outer brow/cheek/chin rim -> hood crown -> hood back drape -> cowl collar
    # We parameterize rings around the face opening (angle phi around the face ellipse:
    # phi=0 top brow, phi=pi/2 left cheek (+X), phi=pi chin, phi=3pi/2 right cheek (-X)).
    # For each cross-section step s along the hood depth (from inside cavity -> lip -> outside shell -> back tail):
    # (y_center, z_center, rx, rz_top, rz_bot, y_tilt_top, y_tilt_bot)
    # where front face opening faces -Y.
    sections = [
        # Deep inside dark cavity behind mask (closes cleanly behind head, no inner shelf)
        (0.065, 1.685, 0.015, 0.020, 0.020, 0.000, 0.000),
        (0.050, 1.685, 0.085, 0.115, 0.125, 0.000, 0.000),
        (0.015, 1.685, 0.122, 0.155, 0.165, -0.010, 0.005),
        (-0.055, 1.685, 0.130, 0.168, 0.172, -0.028, 0.004),
        (-0.125, 1.685, 0.134, 0.174, 0.174, -0.048, 0.000),
        # Crisp gothic hood opening: overhanging brow, narrow framing cheeks, V-tapered chin drape
        (-0.162, 1.685, 0.138, 0.180, 0.176, -0.062, 0.002),
        (-0.166, 1.688, 0.146, 0.192, 0.182, -0.058, 0.006),
        (-0.146, 1.690, 0.158, 0.204, 0.192, -0.042, 0.012),
        # Outer hood sweeping back over skull and draping smoothly into shoulder mantle
        (-0.082, 1.688, 0.172, 0.214, 0.206, -0.018, 0.022),
        (-0.002, 1.680, 0.180, 0.216, 0.218, 0.006, 0.032),
        (0.078, 1.668, 0.176, 0.208, 0.224, 0.026, 0.042),
        (0.148, 1.648, 0.154, 0.186, 0.218, 0.042, 0.052),
        (0.198, 1.618, 0.112, 0.144, 0.192, 0.052, 0.055),
        (0.225, 1.584, 0.056, 0.086, 0.140, 0.045, 0.040),
        (0.236, 1.552, 0.012, 0.022, 0.045, 0.020, 0.015),
    ]

    rings = []
    for idx, (yc, zc, rx, rzt, rzb, yt_top, yt_bot) in enumerate(sections):
        ring = []
        is_outer = idx >= 6
        for iu in range(n_u):
            phi = (2.0 * math.pi * iu) / n_u  # 0=top, pi/2=left(+X), pi=bottom, 3pi/2=right(-X)
            sp = math.sin(phi)
            cp = math.cos(phi)  # +1 top, -1 bottom
            rz = rzt if cp >= 0.0 else rzb
            # Pointed gothic arch peak at top of hood (both rim and outer shell)
            peak = 0.028 * (max(0.0, cp) ** 2.6) if (idx >= 5 and idx <= 11) else 0.0
            # V-taper below chin so the hood frames the pointed mask chin instead of a round O-ring
            chin_pinch = 1.0 - 0.28 * (max(0.0, -cp) ** 2.0) if (idx >= 4 and idx <= 8) else 1.0
            chin_drop = -0.024 * (max(0.0, -cp) ** 2.0) if (idx >= 5 and idx <= 9) else 0.0
            # Subtle cloth fold pleats on outer hood sides
            ripple = (0.006 * math.cos(7.0 * phi) + 0.004 * math.cos(4.0 * phi)) if (is_outer and 7 <= idx <= 12) else 0.0
            x = sp * (rx * chin_pinch + ripple)
            z = zc + cp * (rz + ripple) + peak + chin_drop
            # Lower outer drape flares smoothly down into the shoulder mantle (no gap at neck)
            if is_outer and cp < -0.15 and 7 <= idx <= 12:
                cowl_t = (-cp - 0.15) / 0.85
                x *= (1.0 + 0.28 * cowl_t)
                z -= 0.042 * cowl_t
            y = yc + (yt_top * cp if cp >= 0.0 else yt_bot * (-cp))
            ring.append((x, y, z))
        rings.append(ring)

    add_lofted_tube(bm, uv_layer, rings, closed_u=True, cap_start=True, cap_end=True, u_scale=1.5, v_scale=1.5)

    # Subtle lower neck cowl bridging below chin into upper cloak (stays below Z=1.51 so no shelf shows inside hood)
    cowl_rings = []
    cowl_levels = [
        (1.425, 0.242, 0.178, 0.198, 0.028),
        (1.465, 0.214, 0.168, 0.188, 0.025),
        (1.505, 0.185, 0.156, 0.175, 0.020),
    ]
    for z, rx, ry_f, ry_b, cy in cowl_levels:
        ring = []
        for iu in range(n_u):
            th = (2.0 * math.pi * iu) / n_u
            sx = math.sin(th)
            cf = math.cos(th)
            ry = ry_f if cf >= 0.0 else ry_b
            fold = 0.006 * math.cos(6.0 * th + 0.8)
            ring.append((sx * (rx + fold), cy - cf * (ry + fold), z))
        cowl_rings.append(ring)
    add_lofted_tube(bm, uv_layer, cowl_rings, closed_u=True, cap_start=False, cap_end=False, u_scale=1.5, v_scale=0.5)


def build_arms_and_gloves(bm, uv_layer, arm_obj):
    """
    Build dark cloaked robe sleeves and dark-gloved hands directly along YBot's exact T-pose arm bones.
    Returns list of (bm_vert, side_sign) for strict arm bone weighting (cleanly collapsible in Step 2!).
    """
    arm_verts_meta = []  # (vert, side_sign, x_dist)
    bones = arm_obj.data.bones
    wmat = arm_obj.matrix_world

    for side_sign, prefix in ((1.0, "mixamorig:Left"), (-1.0, "mixamorig:Right")):
        b_arm = bones[prefix + "Arm"]
        b_fore = bones[prefix + "ForeArm"]
        b_hand = bones[prefix + "Hand"]

        p_sh = wmat @ b_arm.head_local
        p_el = wmat @ b_fore.head_local
        p_wr = wmat @ b_hand.head_local
        p_tip = wmat @ b_hand.tail_local
        # Extend hand tip slightly to full gloved fingertips (~15 cm past wrist)
        hand_dir = (p_tip - p_wr).normalized()
        p_fing = p_wr + hand_dir * 0.165

        # 1. Loose dark robe sleeve from inside shoulder (p_sh - 0.025*dir) to wrist cuff (p_wr + 0.015*dir)
        arm_dir = (p_wr - p_sh).normalized()
        s_start = p_sh - arm_dir * 0.020
        s_end = p_wr + arm_dir * 0.015
        total_len = (s_end - s_start).length

        # (frac along sleeve, r_y_frontback, r_z_up, r_z_down_drape)
        sleeve_stations = [
            (0.00, 0.088, 0.088, 0.100),
            (0.15, 0.082, 0.080, 0.095),
            (0.35, 0.076, 0.072, 0.092),
            (0.50, 0.072, 0.068, 0.096),  # elbow
            (0.70, 0.072, 0.066, 0.105),
            (0.88, 0.076, 0.068, 0.118),  # flared medieval sleeve cuff
            (1.00, 0.078, 0.070, 0.124),
            # Fold cuff lip inward so sleeve opening is solid dark cloth
            (0.99, 0.068, 0.060, 0.105),
            (0.86, 0.050, 0.048, 0.065),
        ]

        n_u = 20
        s_rings = []
        for frac, ry, rzu, rzd in sleeve_stations:
            center = s_start + arm_dir * (frac * total_len)
            ring = []
            for iu in range(n_u):
                a = (2.0 * math.pi * iu) / n_u
                ca = math.cos(a)  # Y axis
                sa = math.sin(a)  # Z axis
                rz = rzu if sa >= 0.0 else rzd
                # Slight crease ripple near cuff
                ripple = 0.004 * math.cos(5.0 * a) * frac
                pt = mathutils.Vector((
                    center.x,
                    center.y + ca * (ry + ripple),
                    center.z + sa * (rz + ripple),
                ))
                ring.append(pt)
            s_rings.append(ring)

        # Ensure consistent outward winding for both +X and -X arms
        if side_sign < 0.0:
            s_rings = [list(reversed(r)) for r in s_rings]

        bm_s_verts = add_lofted_tube(bm, uv_layer, s_rings, closed_u=True, cap_start=True, cap_end=False, u_scale=1.0, v_scale=1.2)
        for v in bm_s_verts:
            arm_verts_meta.append((v, side_sign))

        # 2. Sleek dark-gloved hand emerging from inside the dark cuff (no bare skin!)
        # (frac along hand from wrist-0.03 to p_fing, r_y_width, r_z_thick, z_curve)
        g_start = p_wr - hand_dir * 0.035
        g_len = (p_fing - g_start).length
        glove_stations = [
            (0.00, 0.034, 0.030, 0.000),
            (0.22, 0.036, 0.026, -0.002),  # wrist
            (0.45, 0.044, 0.022, -0.005),  # palm
            (0.68, 0.040, 0.018, -0.011),  # knuckles
            (0.86, 0.030, 0.014, -0.020),  # curled fingers
            (1.00, 0.016, 0.010, -0.028),  # fingertips
        ]
        n_gu = 14
        g_rings = []
        for frac, ry, rz, zc in glove_stations:
            center = g_start + hand_dir * (frac * g_len)
            ring = []
            for iu in range(n_gu):
                a = (2.0 * math.pi * iu) / n_gu
                pt = mathutils.Vector((
                    center.x,
                    center.y + math.cos(a) * ry,
                    center.z + math.sin(a) * rz + zc,
                ))
                ring.append(pt)
            g_rings.append(ring)
        if side_sign < 0.0:
            g_rings = [list(reversed(r)) for r in g_rings]

        bm_g_verts = add_lofted_tube(bm, uv_layer, g_rings, closed_u=True, cap_start=True, cap_end=True, u_scale=0.6, v_scale=0.6)
        for v in bm_g_verts:
            arm_verts_meta.append((v, side_sign))

    return arm_verts_meta


def build_dark_boots(bm, uv_layer, arm_obj):
    """
    Sleek dark boots stepping cleanly out beneath the ankle-length cloak hem (Z=0.00..0.38).
    Returns list of (bm_vert, side_sign) for strict left/right lower-leg & foot weighting.
    """
    boot_verts_meta = []
    bones = arm_obj.data.bones
    wmat = arm_obj.matrix_world

    for side_sign, prefix in ((1.0, "mixamorig:Left"), (-1.0, "mixamorig:Right")):
        p_foot = wmat @ bones[prefix + "Foot"].head_local
        cx = p_foot.x

        # Upper boot shaft from Z=0.38 down to ankle Z=0.075 (completely hidden under cloak above Z=0.09)
        n_u = 16
        shaft_stations = [
            (0.380, 0.068, 0.074, 0.015),
            (0.280, 0.062, 0.068, 0.018),
            (0.180, 0.056, 0.062, 0.022),
            (0.105, 0.054, 0.064, 0.022),
            (0.065, 0.055, 0.075, 0.012),
        ]
        s_rings = []
        for z, rx, ry, cy in shaft_stations:
            ring = []
            for iu in range(n_u):
                th = (2.0 * math.pi * iu) / n_u
                ring.append((cx + math.sin(th) * rx, cy - math.cos(th) * ry, z))
            s_rings.append(ring)
        bm_shaft = add_lofted_tube(bm, uv_layer, s_rings, closed_u=True, cap_start=True, cap_end=False, u_scale=0.8, v_scale=0.8)
        for v in bm_shaft:
            boot_verts_meta.append((v, side_sign))

        # Boot foot from heel (Y=+0.075) forward to dark pointed boot toe (Y=-0.225), flat sole at Z=0.002
        foot_stations = [
            # (y, rx, z_bot, z_top)
            (0.075, 0.036, 0.012, 0.068),
            (0.045, 0.052, 0.000, 0.092),
            (-0.015, 0.054, 0.000, 0.082),
            (-0.085, 0.056, 0.000, 0.064),
            (-0.155, 0.052, 0.000, 0.050),
            (-0.205, 0.038, 0.004, 0.038),
            (-0.230, 0.018, 0.010, 0.026),
        ]
        f_rings = []
        for y, rx, zb, zt in foot_stations:
            zm = 0.5 * (zb + zt)
            rz = 0.5 * (zt - zb)
            ring = []
            for iu in range(n_u):
                a = (2.0 * math.pi * iu) / n_u
                sa = math.sin(a)
                ca = math.cos(a)
                # Flatten sole bottom cleanly
                z_pt = zb if sa < -0.35 else (zm + sa * rz)
                ring.append((cx + ca * rx, y, z_pt))
            f_rings.append(ring)
        bm_foot = add_lofted_tube(bm, uv_layer, f_rings, closed_u=True, cap_start=True, cap_end=True, u_scale=0.6, v_scale=0.6)
        for v in bm_foot:
            boot_verts_meta.append((v, side_sign))

    return boot_verts_meta


def assign_analytical_weights(mesh_obj, arm_obj, arm_v_indices, boot_v_indices):
    """Assign exact, smooth, artifact-free skin weights for every vertex of the cloaked Maskeli."""
    mesh = mesh_obj.data
    vgs = mesh_obj.vertex_groups
    vgs.clear()

    # Create vertex groups for all YBot bones
    for b in arm_obj.data.bones:
        vgs.new(name=b.name)

    def vg(name):
        return vgs[name].index

    bones = arm_obj.data.bones
    wmat = arm_obj.matrix_world

    # Reference arm X positions for Left (+X) and Right (-X)
    l_sh_x = (wmat @ bones["mixamorig:LeftArm"].head_local).x
    l_el_x = (wmat @ bones["mixamorig:LeftForeArm"].head_local).x
    l_wr_x = (wmat @ bones["mixamorig:LeftHand"].head_local).x

    arm_set = {idx: side for idx, side in arm_v_indices}
    boot_set = {idx: side for idx, side in boot_v_indices}

    for v in mesh.vertices:
        idx = v.index
        x, y, z = v.co.x, v.co.y, v.co.z
        w = {}

        if idx in arm_set:
            side = arm_set[idx]
            prefix = "mixamorig:Left" if side > 0 else "mixamorig:Right"
            ax = abs(x)
            # Strictly arm/forearm/hand ONLY so scaling *Arm bone to 0 hides the entire sleeve+hand cleanly!
            if ax < l_el_x - 0.045:
                w[vg(prefix + "Arm")] = 1.0
            elif ax < l_el_x + 0.045:
                t = smoothstep(l_el_x - 0.045, l_el_x + 0.045, ax)
                w[vg(prefix + "Arm")] = 1.0 - t
                w[vg(prefix + "ForeArm")] = t
            elif ax < l_wr_x - 0.030:
                w[vg(prefix + "ForeArm")] = 1.0
            elif ax < l_wr_x + 0.030:
                t = smoothstep(l_wr_x - 0.030, l_wr_x + 0.030, ax)
                w[vg(prefix + "ForeArm")] = 1.0 - t
                w[vg(prefix + "Hand")] = t
            else:
                w[vg(prefix + "Hand")] = 1.0

        elif idx in boot_set:
            side = boot_set[idx]
            prefix = "mixamorig:Left" if side > 0 else "mixamorig:Right"
            if z > 0.135:
                w[vg(prefix + "Leg")] = 1.0
            elif z > 0.085:
                t = smoothstep(0.085, 0.135, z)
                w[vg(prefix + "Leg")] = t
                w[vg(prefix + "Foot")] = 1.0 - t
            else:
                if y > -0.095:
                    w[vg(prefix + "Foot")] = 1.0
                elif y > -0.145:
                    t = smoothstep(-0.095, -0.145, y)
                    w[vg(prefix + "Foot")] = 1.0 - t
                    w[vg(prefix + "ToeBase")] = t
                else:
                    w[vg(prefix + "ToeBase")] = 1.0

        else:
            # Cloak, mantle, cowl, and deep hood!
            if z >= 1.545:
                # Hood: mostly Head, smoothly blending Neck at bottom cowl
                t_head = smoothstep(1.545, 1.625, z)
                # Back cowl tail stays slightly blended with Neck/Spine2 so it drapes smoothly when leaning
                back_damp = 0.25 * smoothstep(0.08, 0.20, y) * (1.0 - smoothstep(1.56, 1.72, z))
                hw = clamp(t_head - back_damp, 0.15, 1.0)
                w[vg("mixamorig:Head")] = hw
                if 1.0 - hw > 1e-4:
                    w[vg("mixamorig:Neck")] = 1.0 - hw

            elif z >= 1.445:
                # Cowl & upper shoulder mantle: smooth bridge Spine2 -> Neck -> Head
                t_up = smoothstep(1.445, 1.545, z)
                # Center throat/neck blends into Neck/Head; outer shoulders stay on Spine2 + subtle Shoulder
                r_neck = math.hypot(x, y - 0.02)
                cowl_factor = 1.0 - smoothstep(0.14, 0.23, r_neck)
                neck_w = t_up * (0.45 + 0.45 * cowl_factor)
                head_w = t_up * t_up * 0.22 * cowl_factor
                sp2_w = max(0.05, 1.0 - neck_w - head_w)
                # Gentle shoulder motion on outer mantle caps
                sh_w = 0.20 * smoothstep(0.16, 0.27, abs(x)) * (1.0 - t_up * 0.5)
                if sh_w > 1e-4:
                    sp2_w = max(0.05, sp2_w - sh_w)
                    w[vg("mixamorig:LeftShoulder" if x >= 0 else "mixamorig:RightShoulder")] = sh_w
                w[vg("mixamorig:Spine2")] = sp2_w
                if neck_w > 1e-4:
                    w[vg("mixamorig:Neck")] = neck_w
                if head_w > 1e-4:
                    w[vg("mixamorig:Head")] = head_w

            elif z >= 0.94:
                # Torso cloak & mantle (Z=0.94..1.445): smooth spine chain Hips -> Spine -> Spine1 -> Spine2
                # Spine centers: Hips=0.998, Spine=1.097, Spine1=1.214, Spine2=1.347
                if z < 1.10:
                    t = smoothstep(0.94, 1.10, z)
                    w[vg("mixamorig:Hips")] = 1.0 - t
                    w[vg("mixamorig:Spine")] = t
                elif z < 1.23:
                    t = smoothstep(1.10, 1.23, z)
                    w[vg("mixamorig:Spine")] = 1.0 - t
                    w[vg("mixamorig:Spine1")] = t
                elif z < 1.36:
                    t = smoothstep(1.23, 1.36, z)
                    w[vg("mixamorig:Spine1")] = 1.0 - t
                    w[vg("mixamorig:Spine2")] = t
                else:
                    w[vg("mixamorig:Spine2")] = 1.0
                    # Subtle outer shoulder drift on mantle flanks
                    sh_w = 0.16 * smoothstep(0.18, 0.29, abs(x)) * smoothstep(1.36, 1.44, z)
                    if sh_w > 1e-4:
                        w[vg("mixamorig:Spine2")] = 1.0 - sh_w
                        w[vg("mixamorig:LeftShoulder" if x >= 0 else "mixamorig:RightShoulder")] = sh_w

            else:
                # Long ankle-length cloak skirt (Z=0.055..0.94):
                # Smoothly sways with left/right leg stride while maintaining full draped bell silhouette!
                t_z = clamp((z - 0.085) / (0.94 - 0.085), 0.0, 1.0)  # 0 at ankle hem, 1 at hips
                hips_w = 0.20 + 0.75 * (t_z ** 1.35)
                leg_total = 1.0 - hips_w
                # Smooth left/right split across X so center hem flows smoothly between legs
                sx = clamp(x / 0.16, -1.0, 1.0)
                l_frac = 0.5 + 0.5 * math.sin(sx * math.pi * 0.5)
                r_frac = 1.0 - l_frac
                # Below knee (Z<0.52), transfer part of thigh influence to shin so hem swings gently with steps
                shin_frac = smoothstep(0.52, 0.09, z) * 0.48
                up_w = leg_total * (1.0 - shin_frac)
                sh_w = leg_total * shin_frac

                w[vg("mixamorig:Hips")] = hips_w
                if up_w * l_frac > 1e-4:
                    w[vg("mixamorig:LeftUpLeg")] = up_w * l_frac
                if up_w * r_frac > 1e-4:
                    w[vg("mixamorig:RightUpLeg")] = up_w * r_frac
                if sh_w * l_frac > 1e-4:
                    w[vg("mixamorig:LeftLeg")] = sh_w * l_frac
                if sh_w * r_frac > 1e-4:
                    w[vg("mixamorig:RightLeg")] = sh_w * r_frac

        # Keep top 4 influences and normalize
        items = sorted(w.items(), key=lambda kv: kv[1], reverse=True)[:4]
        total = sum(val for _, val in items)
        if total > 1e-6:
            for gidx, val in items:
                vgs[gidx].add([idx], val / total, 'REPLACE')


def build_rig():
    clear_scene()

    # 1. Import untouched YBot T-pose armature
    bpy.ops.import_scene.fbx(filepath=YBOT_FBX)
    ybot_arm = None
    for obj in list(bpy.data.objects):
        if obj.type == 'ARMATURE':
            ybot_arm = obj
        else:
            bpy.data.objects.remove(obj, do_unlink=True)
    assert ybot_arm is not None, "YBot armature not found"
    if ybot_arm.animation_data:
        ybot_arm.animation_data_clear()

    # 2. Construct the sculpted hooded cloak + mantle + dark sleeves/gloves + dark boots mesh
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")

    build_cloak_and_mantle(bm, uv_layer)
    build_deep_hood(bm, uv_layer)
    arm_meta = build_arms_and_gloves(bm, uv_layer, ybot_arm)
    boot_meta = build_dark_boots(bm, uv_layer, ybot_arm)

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.triangulate(bm, faces=bm.faces)

    # Record vertex indices for arms and boots before finalizing mesh
    bm.verts.ensure_lookup_table()
    arm_v_indices = [(v.index, side) for v, side in arm_meta if v.is_valid]
    boot_v_indices = [(v.index, side) for v, side in boot_meta if v.is_valid]

    mesh_data = bpy.data.meshes.new("SK_Maskeli_Govde")
    bm.to_mesh(mesh_data)
    bm.free()

    # Single material slot so MI_Maskeli_Skel binds cleanly to the whole robe/hood/gloves/boots
    mat = bpy.data.materials.new("MI_Maskeli_Skel")
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = (0.035, 0.042, 0.058, 1.0)
        bsdf.inputs["Roughness"].default_value = 0.85
    mesh_data.materials.append(mat)

    mesh_obj = bpy.data.objects.new("SK_Maskeli_Govde", mesh_data)
    bpy.context.scene.collection.objects.link(mesh_obj)

    # 3. Assign exact analytical weights and parent to untouched YBot armature
    assign_analytical_weights(mesh_obj, ybot_arm, arm_v_indices, boot_v_indices)

    bpy.ops.object.select_all(action='DESELECT')
    mesh_obj.select_set(True)
    ybot_arm.select_set(True)
    bpy.context.view_layer.objects.active = ybot_arm
    bpy.ops.object.parent_set(type='ARMATURE')

    # Print mesh stats & bounding box
    zs = [v.co.z for v in mesh_obj.data.vertices]
    xs = [v.co.x for v in mesh_obj.data.vertices]
    ys = [v.co.y for v in mesh_obj.data.vertices]
    print(f"MASKELI_MESH: verts={len(mesh_obj.data.vertices)} tris={len(mesh_obj.data.polygons)} "
          f"X=[{min(xs):.3f},{max(xs):.3f}] Y=[{min(ys):.3f},{max(ys):.3f}] Z=[{min(zs):.3f},{max(zs):.3f}]")

    # 4. Export FBX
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

    # 5. Measure exact stride & foot-plant phases on A_Masked_Walk + render Blender previews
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

    scene = bpy.context.scene
    fr0, fr1 = int(walk_action.frame_range[0]), int(walk_action.frame_range[1])
    lf_data, rf_data = [], []
    for f in range(fr0, fr1 + 1):
        scene.frame_set(f)
        bpy.context.view_layer.update()
        lf = ybot_arm.matrix_world @ ybot_arm.pose.bones["mixamorig:LeftFoot"].head
        rf = ybot_arm.matrix_world @ ybot_arm.pose.bones["mixamorig:RightFoot"].head
        lf_data.append((f, lf.y, lf.z))
        rf_data.append((f, rf.y, rf.z))

    # Measure planted ground travel per step: sum backward dy while foot is near ground (z < min_z + 0.035)
    lf_min_z = min(d[2] for d in lf_data)
    rf_min_z = min(d[2] for d in rf_data)
    lf_ground_travel = sum(
        max(0.0, lf_data[i + 1][1] - lf_data[i][1])
        for i in range(len(lf_data) - 1)
        if lf_data[i][2] <= lf_min_z + 0.035 and lf_data[i + 1][2] <= lf_min_z + 0.035
    )
    rf_ground_travel = sum(
        max(0.0, rf_data[i + 1][1] - rf_data[i][1])
        for i in range(len(rf_data) - 1)
        if rf_data[i][2] <= rf_min_z + 0.035 and rf_data[i + 1][2] <= rf_min_z + 0.035
    )
    lf_span = max(d[1] for d in lf_data) - min(d[1] for d in lf_data)
    rf_span = max(d[1] for d in rf_data) - min(d[1] for d in rf_data)
    # Foot plant frames: where foot reaches forward-most (-Y min) and touches ground
    lf_plant_f = min(lf_data, key=lambda d: d[1])[0]
    rf_plant_f = min(rf_data, key=lambda d: d[1])[0]
    cycle_sec = (fr1 - fr0) / 30.0
    print(f"MASKELI_STRIDE: frames={fr0}..{fr1} ({cycle_sec:.3f}s) "
          f"lf_span={lf_span:.3f}m rf_span={rf_span:.3f}m "
          f"lf_ground={lf_ground_travel:.3f}m rf_ground={rf_ground_travel:.3f}m "
          f"lf_plant={lf_plant_f} (phase={(lf_plant_f-fr0)/max(1,fr1-fr0):.3f}) "
          f"rf_plant={rf_plant_f} (phase={(rf_plant_f-fr0)/max(1,fr1-fr0):.3f})")

    scene.render.engine = 'BLENDER_WORKBENCH'
    scene.display.shading.light = 'STUDIO'
    scene.display.shading.color_type = 'MATERIAL'
    scene.render.resolution_x = 640
    scene.render.resolution_y = 640
    scene.render.image_settings.file_format = 'PNG'

    cam_data = bpy.data.cameras.new("Cam")
    cam_data.type = 'ORTHO'
    cam_data.ortho_scale = 2.25
    cam = bpy.data.objects.new("Cam", cam_data)
    scene.collection.objects.link(cam)
    scene.camera = cam

    renders = [
        ("maskeli_walk_side_f01.png", 1, (3.0, 0.0, 0.96), (math.pi / 2.0, 0.0, math.pi / 2.0)),
        ("maskeli_walk_side_f12.png", 12, (3.0, 0.0, 0.96), (math.pi / 2.0, 0.0, math.pi / 2.0)),
        ("maskeli_walk_side_f23.png", 23, (3.0, 0.0, 0.96), (math.pi / 2.0, 0.0, math.pi / 2.0)),
        ("maskeli_walk_front34_f12.png", 12, (1.8, -2.4, 0.96), (math.pi / 2.0, 0.0, math.atan2(1.8, 2.4))),
    ]
    for fname, frame, loc, rot in renders:
        scene.frame_set(frame)
        bpy.context.view_layer.update()
        cam.location = loc
        cam.rotation_euler = rot
        scene.render.filepath = os.path.join(PREVIEW_DIR, fname)
        bpy.ops.render.render(write_still=True)

    # Also preview standing front pose
    before_objs = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=STAND_FBX)
    stand_objs = [o for o in bpy.data.objects if o not in before_objs]
    stand_arm = [o for o in stand_objs if o.type == 'ARMATURE'][0]
    stand_act = stand_arm.animation_data.action
    ybot_arm.animation_data.action = stand_act
    if hasattr(stand_act, "slots") and len(stand_act.slots) > 0:
        ybot_arm.animation_data.action_slot = stand_act.slots[0]
    for o in stand_objs:
        bpy.data.objects.remove(o, do_unlink=True)
    scene.frame_set(1)
    bpy.context.view_layer.update()
    cam.location = (0.0, -3.0, 0.96)
    cam.rotation_euler = (math.pi / 2.0, 0.0, 0.0)
    scene.render.filepath = os.path.join(PREVIEW_DIR, "maskeli_stand_front.png")
    bpy.ops.render.render(write_still=True)


build_rig()
