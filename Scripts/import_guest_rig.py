# Iskeletli govdeleri iceri alir (FBX'ler Blender'da uretilir: Scripts/rig/rig_guest.py).
#   SK_Misafir: Content/Sofra/Characters/Guest/SK_Misafir/SK_Misafir.fbx  (dokular Misafir_Govde'den)
#   SK_Maskeli: Content/Sofra/Characters/Masked/SK_Maskeli/SK_Maskeli.fbx (dokular Maskeli_Govde'den)
# Her biri icin SK_<Ad>, SK_<Ad>_Skeleton ve MI_SK_<Ad>. Ortak materyal ustu: M_Sofra_Skin
# (M_Sofra_Prop'un kopyasi, skeletal mesh kullanimi acik). Yalniz biri: set SOFRA_ONLY=SK_Maskeli
# Calistirma: Scripts\run_import_guest_rig.bat
import os

import unreal

tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary

CONTENT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir())
SKIN_MASTER = "/Game/Sofra/Characters/Guest/M_Sofra_Skin"
PROP_MASTER = "/Game/Sofra/Materials/M_Sofra_Prop"
# (ad, klasor, doku modeli, roughness)
BODIES = [
    ("SK_Misafir", "Guest", "Misafir_Govde", 0.85),
    ("SK_Maskeli", "Masked", "Maskeli_Govde", 0.95),
]


def skin_master():
    if not eal.does_asset_exist(SKIN_MASTER):
        eal.duplicate_asset(PROP_MASTER, SKIN_MASTER)
    mat = eal.load_asset(SKIN_MASTER)
    mat.set_editor_property("used_with_skeletal_mesh", True)
    mel.recompile_material(mat)
    eal.save_asset(SKIN_MASTER)
    return mat


def material(master, dest, name, tex_model, roughness):
    path = f"{dest}/MI_{name}"
    tex = f"/Game/Sofra/Characters/{tex_model}"
    mi = eal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset(
        f"MI_{name}", dest, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, master)
    mel.set_material_instance_texture_parameter_value(mi, "BaseTex", eal.load_asset(f"{tex}/T_{tex_model}_D"))
    mel.set_material_instance_texture_parameter_value(mi, "NormalTex", eal.load_asset(f"{tex}/T_{tex_model}_N"))
    mel.set_material_instance_scalar_parameter_value(mi, "Metallic", 0.0)
    mel.set_material_instance_scalar_parameter_value(mi, "Roughness", roughness)
    mel.update_material_instance(mi)
    eal.save_asset(path)
    return mi


def import_mesh(fbx, dest, name):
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
    task.filename = fbx
    task.destination_path = dest
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = True
    task.options = ui
    tools.import_asset_tasks([task])
    return eal.load_asset(f"{dest}/{name}")


def import_body(master, name, folder, tex_model, roughness):
    dest = f"/Game/Sofra/Characters/{folder}/{name}"
    fbx = f"{CONTENT}Sofra/Characters/{folder}/{name}/{name}.fbx"
    if not os.path.exists(fbx):
        unreal.log_warning(f"SOFRA_RIG atlandi (fbx yok): {fbx}")
        return
    mi = material(master, dest, name, tex_model, roughness)
    mesh = import_mesh(fbx, dest, name)
    if not isinstance(mesh, unreal.SkeletalMesh):
        unreal.log_error(f"SOFRA_RIG skeletal mesh gelmedi: {name} -> {mesh}")
        return
    # Yuvalar kopya struct gelir: yenisi kurulup geri yazilir.
    mats = [unreal.SkeletalMaterial(material_interface=mi, material_slot_name=slot.get_editor_property("material_slot_name"))
            for slot in mesh.get_editor_property("materials")]
    mesh.set_editor_property("materials", mats)
    eal.save_asset(f"{dest}/{name}")
    box = mesh.get_bounds().box_extent
    origin = mesh.get_bounds().origin
    unreal.log_warning(f"SOFRA_RIG {name}: materyal {mesh.get_editor_property('materials')[0].get_editor_property('material_interface').get_name()}, "
                       f"merkez ({origin.x:.1f}, {origin.y:.1f}, {origin.z:.1f}), yari boyut ({box.x:.1f}, {box.y:.1f}, {box.z:.1f})")
    # Kemik yerleri: sol taraf -Y, ileri +X olmali (Unreal "mixamorig:" onekini atar).
    pose = mesh.skeleton.get_reference_pose()
    for bone in ("Head", "LeftArm", "LeftToeBase"):
        loc = pose.get_ref_bone_pose(bone, unreal.AnimPoseSpaces.WORLD).translation
        unreal.log_warning(f"SOFRA_RIG {name} kemik {bone}: ({loc.x:.1f}, {loc.y:.1f}, {loc.z:.1f})")


def main():
    only = [n for n in os.environ.get("SOFRA_ONLY", "").split(",") if n]
    master = skin_master()
    for name, folder, tex_model, roughness in BODIES:
        if not only or name in only:
            import_body(master, name, folder, tex_model, roughness)


main()
