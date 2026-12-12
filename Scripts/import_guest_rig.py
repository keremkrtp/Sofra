# Iskeletli misafir govdesini (Content/Sofra/Characters/Guest/SK_Misafir/SK_Misafir.fbx) iceri alir.
# Cikti: SK_Misafir (skeletal mesh), SK_Misafir_Skeleton, MI_SK_Misafir; materyal ustu: M_Sofra_Skin
# (M_Sofra_Prop'un kopyasi, skeletal mesh kullanimi acik). Dokular Misafir_Govde'den (T_Misafir_Govde_D/N).
# FBX Blender'da uretilir: Scripts/rig/rig_guest.py. Calistirma: Scripts\run_import_guest_rig.bat
import unreal

tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary

CONTENT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir())
DEST = "/Game/Sofra/Characters/Guest/SK_Misafir"
FBX = CONTENT + "Sofra/Characters/Guest/SK_Misafir/SK_Misafir.fbx"
SKIN_MASTER = "/Game/Sofra/Characters/Guest/M_Sofra_Skin"
PROP_MASTER = "/Game/Sofra/Materials/M_Sofra_Prop"
TEX = "/Game/Sofra/Characters/Misafir_Govde"


def skin_master():
    if not eal.does_asset_exist(SKIN_MASTER):
        eal.duplicate_asset(PROP_MASTER, SKIN_MASTER)
    mat = eal.load_asset(SKIN_MASTER)
    mat.set_editor_property("used_with_skeletal_mesh", True)
    mel.recompile_material(mat)
    eal.save_asset(SKIN_MASTER)
    return mat


def material(master):
    path = f"{DEST}/MI_SK_Misafir"
    mi = eal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset(
        "MI_SK_Misafir", DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, master)
    mel.set_material_instance_texture_parameter_value(mi, "BaseTex", eal.load_asset(f"{TEX}/T_Misafir_Govde_D"))
    mel.set_material_instance_texture_parameter_value(mi, "NormalTex", eal.load_asset(f"{TEX}/T_Misafir_Govde_N"))
    mel.set_material_instance_scalar_parameter_value(mi, "Metallic", 0.0)
    mel.set_material_instance_scalar_parameter_value(mi, "Roughness", 0.85)
    mel.update_material_instance(mi)
    eal.save_asset(path)
    return mi


def import_mesh():
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", True)
    ui.set_editor_property("import_as_skeletal", True)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    ui.set_editor_property("import_animations", False)
    ui.set_editor_property("create_physics_asset", False)
    data = ui.skeletal_mesh_import_data
    data.set_editor_property("import_morph_targets", False)
    data.set_editor_property("use_t0_as_ref_pose", False)
    task = unreal.AssetImportTask()
    task.filename = FBX
    task.destination_path = DEST
    task.destination_name = "SK_Misafir"
    task.automated = True
    task.replace_existing = True
    task.save = True
    task.options = ui
    tools.import_asset_tasks([task])
    return eal.load_asset(f"{DEST}/SK_Misafir")


def main():
    mi = material(skin_master())
    mesh = import_mesh()
    if not isinstance(mesh, unreal.SkeletalMesh):
        unreal.log_error(f"SOFRA_RIG skeletal mesh gelmedi: {mesh}")
        return
    mats = mesh.get_editor_property("materials")
    for slot in mats:
        slot.set_editor_property("material_interface", mi)
    mesh.set_editor_property("materials", mats)
    eal.save_asset(f"{DEST}/SK_Misafir")
    box = mesh.get_bounds().box_extent
    origin = mesh.get_bounds().origin
    unreal.log(f"SOFRA_RIG SK_Misafir: kemik {mesh.skeleton.get_editor_property('bone_tree').__len__() if mesh.skeleton else '?'}, "
               f"merkez ({origin.x:.1f}, {origin.y:.1f}, {origin.z:.1f}), yari boyut ({box.x:.1f}, {box.y:.1f}, {box.z:.1f})")
    # Kemik yerleri: sol taraf -Y, ileri +X olmali.
    ref = unreal.SkeletalMeshEditorSubsystem if hasattr(unreal, "SkeletalMeshEditorSubsystem") else None
    for name in ("mixamorig:Head", "mixamorig_Head", "mixamorig:LeftArm", "mixamorig_LeftArm", "mixamorig:LeftToeBase", "mixamorig_LeftToeBase"):
        try:
            loc = mesh.get_editor_property("skeleton").get_reference_pose().get_ref_bone_pose(name, unreal.AnimPoseSpaces.WORLD).translation
            unreal.log(f"SOFRA_RIG kemik {name}: ({loc.x:.1f}, {loc.y:.1f}, {loc.z:.1f})")
        except Exception as exc:  # noqa: BLE001 - yalniz bilgi
            unreal.log(f"SOFRA_RIG kemik {name}: okunamadi ({exc})")


main()
