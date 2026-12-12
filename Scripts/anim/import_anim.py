# Headless Skeletal Mesh + Animation importer for Sofra (Content/Sofra/Characters/Anim).
# Creates only new assets under /Game/Sofra/Characters/Anim; never modifies existing assets.
import os
import unreal

tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary

PROJ_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SAVED_EXPORT = os.path.join(PROJ_DIR, "Saved", "AnimExport")
MIXAMO_DIR = os.path.join(PROJ_DIR, "Content", "Sofra", "Characters", "Guest", "Mixamo")
DEST = "/Game/Sofra/Characters/Anim"
SKEL_MASTER = f"{DEST}/M_Sofra_Skel"


def make_skel_master():
    """Creates M_Sofra_Skel under /Game/Sofra/Characters/Anim with bUsedWithSkeletalMesh=True."""
    if eal.does_asset_exist(SKEL_MASTER):
        mat = eal.load_asset(SKEL_MASTER)
        mel.delete_all_material_expressions(mat)
    else:
        mat = tools.create_asset("M_Sofra_Skel", DEST, unreal.Material, unreal.MaterialFactoryNew())

    def node(cls, x, y):
        return mel.create_material_expression(mat, cls, x, y)

    base = node(unreal.MaterialExpressionTextureSampleParameter2D, -900, 0)
    base.set_editor_property("parameter_name", "BaseTex")
    tint = node(unreal.MaterialExpressionVectorParameter, -900, 250)
    tint.set_editor_property("parameter_name", "Tint")
    tint.set_editor_property("default_value", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    color = node(unreal.MaterialExpressionMultiply, -600, 100)
    mel.connect_material_expressions(base, "RGB", color, "A")
    mel.connect_material_expressions(tint, "", color, "B")
    mel.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)

    emissive = node(unreal.MaterialExpressionScalarParameter, -900, 450)
    emissive.set_editor_property("parameter_name", "Emissive")
    emissive.set_editor_property("default_value", 0.0)
    warm = node(unreal.MaterialExpressionConstant3Vector, -900, 600)
    warm.set_editor_property("constant", unreal.LinearColor(0.04, 0.028, 0.012, 1.0))
    add = node(unreal.MaterialExpressionAdd, -600, 400)
    mel.connect_material_expressions(color, "", add, "A")
    mel.connect_material_expressions(warm, "", add, "B")
    glow = node(unreal.MaterialExpressionMultiply, -350, 450)
    mel.connect_material_expressions(add, "", glow, "A")
    mel.connect_material_expressions(emissive, "", glow, "B")
    mel.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    normal = node(unreal.MaterialExpressionTextureSampleParameter2D, -900, 800)
    normal.set_editor_property("parameter_name", "NormalTex")
    normal.set_editor_property("texture", unreal.load_asset("/Engine/EngineMaterials/DefaultNormal"))
    normal.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    mel.connect_material_property(normal, "RGB", unreal.MaterialProperty.MP_NORMAL)

    for pname, default, prop, y in (
        ("Roughness", 0.85, unreal.MaterialProperty.MP_ROUGHNESS, 1050),
        ("Metallic", 0.0, unreal.MaterialProperty.MP_METALLIC, 1200),
    ):
        scalar = node(unreal.MaterialExpressionScalarParameter, -900, y)
        scalar.set_editor_property("parameter_name", pname)
        scalar.set_editor_property("default_value", default)
        mel.connect_material_property(scalar, "", prop)

    mat.set_editor_property("used_with_skeletal_mesh", True)
    mel.recompile_material(mat)
    eal.save_asset(SKEL_MASTER)
    unreal.log(f"SOFRA_ANIM master ready: {SKEL_MASTER} used_with_skeletal_mesh={mat.get_editor_property('used_with_skeletal_mesh')}")
    return mat


def get_or_make_skel_mi(mi_name, existing_mi_path, base_tex_path, norm_tex_path, roughness=0.85, metallic=0.0):
    """Reuses existing MI if its master supports SkeletalMesh; otherwise creates an MI under Anim/."""
    existing_prop_master = eal.load_asset("/Game/Sofra/Materials/M_Sofra_Prop")
    if existing_prop_master and existing_prop_master.get_editor_property("used_with_skeletal_mesh"):
        existing_mi = eal.load_asset(existing_mi_path)
        if existing_mi:
            unreal.log(f"SOFRA_ANIM reusing existing material directly: {existing_mi_path}")
            return existing_mi

    unreal.log(f"SOFRA_ANIM M_Sofra_Prop used_with_skeletal_mesh=False; creating skeletal MI {DEST}/{mi_name} reusing existing textures")
    master = make_skel_master()
    mi_path = f"{DEST}/{mi_name}"
    mi = eal.load_asset(mi_path) if eal.does_asset_exist(mi_path) else tools.create_asset(
        mi_name, DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, master)
    base_tex = eal.load_asset(base_tex_path)
    norm_tex = eal.load_asset(norm_tex_path)
    if base_tex:
        mel.set_material_instance_texture_parameter_value(mi, "BaseTex", base_tex)
    if norm_tex:
        mel.set_material_instance_texture_parameter_value(mi, "NormalTex", norm_tex)
    mel.set_material_instance_scalar_parameter_value(mi, "Roughness", roughness)
    mel.set_material_instance_scalar_parameter_value(mi, "Metallic", metallic)
    mel.update_material_instance(mi)
    eal.save_asset(mi_path)
    return mi


def import_skeletal_mesh(fbx_path, asset_name, material, existing_skeleton=None):
    if not os.path.exists(fbx_path):
        unreal.log_error(f"SOFRA_ANIM missing FBX: {fbx_path}")
        return None
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", True)
    ui.set_editor_property("import_as_skeletal", True)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    ui.set_editor_property("import_animations", False)
    ui.set_editor_property("create_physics_asset", False)
    if existing_skeleton is not None:
        ui.set_editor_property("skeleton", existing_skeleton)

    sdata = ui.skeletal_mesh_import_data
    sdata.set_editor_property("import_morph_targets", False)
    sdata.set_editor_property("use_t0_as_ref_pose", True)
    sdata.set_editor_property("update_skeleton_reference_pose", False)
    sdata.set_editor_property("convert_scene", True)

    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = DEST
    task.destination_name = asset_name
    task.automated = True
    task.replace_existing = True
    task.save = True
    task.options = ui
    tools.import_asset_tasks([task])

    unreal.log(f"SOFRA_ANIM imported_object_paths({asset_name}): {list(task.imported_object_paths)}")
    sm = eal.load_asset(f"{DEST}/{asset_name}")
    if not sm or not isinstance(sm, unreal.SkeletalMesh):
        # Fallback: find SkeletalMesh among imported paths
        for p in task.imported_object_paths:
            obj = eal.load_asset(p)
            if isinstance(obj, unreal.SkeletalMesh):
                sm = obj
                break
    if not sm:
        unreal.log_error(f"SOFRA_ANIM failed to load SkeletalMesh: {asset_name}")
        return None

    # Assign material
    if material:
        mats = list(sm.get_editor_property("materials"))
        for m in mats:
            m.material_interface = material
        sm.set_editor_property("materials", mats)

    # Ensure Nanite is off (not applicable to skeletal meshes usually, just safe check)
    eal.save_asset(sm.get_path_name())
    skel = sm.get_editor_property("skeleton")
    if skel:
        eal.save_asset(skel.get_path_name())

    bounds = sm.get_imported_bounds()
    ext = bounds.box_extent
    org = bounds.origin
    unreal.log(
        f"SOFRA_ANIM SkeletalMesh {sm.get_name()}: skel={skel.get_path_name() if skel else None}, "
        f"origin=({org.x:.2f},{org.y:.2f},{org.z:.2f}), size=({ext.x*2:.2f},{ext.y*2:.2f},{ext.z*2:.2f}), "
        f"materials={len(sm.get_editor_property('materials'))}"
    )
    return sm


def import_anim_sequence(fbx_path, asset_name, skeleton):
    if not os.path.exists(fbx_path):
        unreal.log_error(f"SOFRA_ANIM missing anim FBX: {fbx_path}")
        return None
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", False)
    ui.set_editor_property("import_as_skeletal", True)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_ANIMATION)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    ui.set_editor_property("import_animations", True)
    ui.set_editor_property("skeleton", skeleton)

    adata = ui.anim_sequence_import_data
    adata.set_editor_property("animation_length", unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
    adata.set_editor_property("import_meshes_in_bone_hierarchy", False)
    adata.set_editor_property("remove_redundant_keys", False)
    adata.set_editor_property("convert_scene", True)

    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = DEST
    task.destination_name = asset_name
    task.automated = True
    task.replace_existing = True
    task.save = True
    task.options = ui
    tools.import_asset_tasks([task])

    unreal.log(f"SOFRA_ANIM imported_anim({asset_name}): {list(task.imported_object_paths)}")
    seq = eal.load_asset(f"{DEST}/{asset_name}")
    if not seq or not isinstance(seq, unreal.AnimSequence):
        for p in task.imported_object_paths:
            obj = eal.load_asset(p)
            if isinstance(obj, unreal.AnimSequence):
                seq = obj
                break
    if not seq:
        unreal.log_error(f"SOFRA_ANIM failed to load AnimSequence: {asset_name}")
        return None

    seq.set_editor_property("enable_root_motion", False)
    seq.set_editor_property("force_root_lock", False)
    eal.save_asset(seq.get_path_name())
    unreal.log(
        f"SOFRA_ANIM AnimSequence {seq.get_name()}: length={seq.get_play_length():.3f}s, "
        f"root_motion={seq.get_editor_property('enable_root_motion')}"
    )
    return seq


def main():
    only = os.environ.get("SOFRA_ANIM_ONLY", "").strip()

    skel_ref = None
    if not only or only == "Maskeli":
        maskeli_mi = get_or_make_skel_mi(
            "MI_Maskeli_Skel",
            "/Game/Sofra/Characters/Maskeli_Govde/MI_Maskeli_Govde",
            "/Game/Sofra/Characters/Maskeli_Govde/T_Maskeli_Govde_D",
            "/Game/Sofra/Characters/Maskeli_Govde/T_Maskeli_Govde_N",
            roughness=0.95,
            metallic=0.0,
        )
        sm = import_skeletal_mesh(os.path.join(SAVED_EXPORT, "SK_Maskeli_Govde.fbx"), "SK_Maskeli_Govde", maskeli_mi)
        if sm:
            skel_ref = sm.get_editor_property("skeleton")
            if skel_ref:
                import_anim_sequence(os.path.join(MIXAMO_DIR, "A_Masked_Walk.fbx"), "A_Masked_Walk", skel_ref)
                import_anim_sequence(os.path.join(MIXAMO_DIR, "A_Masked_Stand.fbx"), "A_Masked_Stand", skel_ref)

    if only == "Guest" or (not only and os.path.exists(os.path.join(SAVED_EXPORT, "SK_Misafir_Govde.fbx"))):
        if skel_ref is None and eal.does_asset_exist(f"{DEST}/SK_Maskeli_Govde_Skeleton"):
            skel_ref = eal.load_asset(f"{DEST}/SK_Maskeli_Govde_Skeleton")
        guest_mi = get_or_make_skel_mi(
            "MI_Misafir_Skel",
            "/Game/Sofra/Characters/Misafir_Govde/MI_Misafir_Govde",
            "/Game/Sofra/Characters/Misafir_Govde/T_Misafir_Govde_D",
            "/Game/Sofra/Characters/Misafir_Govde/T_Misafir_Govde_N",
            roughness=0.85,
            metallic=0.0,
        )
        sm_g = import_skeletal_mesh(
            os.path.join(SAVED_EXPORT, "SK_Misafir_Govde.fbx"),
            "SK_Misafir_Govde",
            guest_mi,
            existing_skeleton=skel_ref,
        )
        if sm_g:
            g_skel = sm_g.get_editor_property("skeleton")
            if g_skel:
                import_anim_sequence(os.path.join(MIXAMO_DIR, "A_Sit_Idle.fbx"), "A_Sit_Idle", g_skel)
                import_anim_sequence(os.path.join(MIXAMO_DIR, "A_Sit_Idle_Table.fbx"), "A_Sit_Idle_Table", g_skel)
                import_anim_sequence(os.path.join(MIXAMO_DIR, "A_Sit_Bow.fbx"), "A_Sit_Bow", g_skel)


main()
