# Tripo modellerini (Content/Sofra/{Props,Characters}/<Ad>/<Ad>.fbx) static mesh olarak iceri alir.
# Cikti: SM_<Ad>, T_<Ad>_D, T_<Ad>_N, MI_<Ad> (ayni klasorde) ve /Game/Sofra/Materials/M_Sofra_Prop.
# Once Scripts/make_model_textures.py calismis olmali (Saved/ModelTex). Yeniden calistirilabilir.
# Oda dokulari da (Art/Room) ayni calismada alinir: M_Sofra_Tile ve /Game/Sofra/Room (yalniz oda: set SOFRA_ONLY=Room).
# Calistirma: Scripts\run_import_models.bat   (yalniz bazi modeller: set SOFRA_ONLY=Ekmek,Tabak)
import os

import unreal

tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary

CONTENT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir())
TEX_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()) + "ModelTex/"
MASTER = "/Game/Sofra/Materials/M_Sofra_Prop"

# (klasor, ad, hedef ucgen sayisi, metallic, roughness). Cok tekrarlanan proplar daha az ucgenle.
MODELS = [
    ("Props", "Ekmek", 2500, 0.0, 0.9),
    ("Props", "Tabak", 2000, 0.0, 0.45),
    ("Props", "Kase", 2500, 0.0, 0.45),
    ("Props", "Kasik", 1500, 0.0, 0.6),
    ("Props", "Kadeh", 2500, 0.6, 0.4),
    ("Props", "Tuzluk", 4000, 0.3, 0.45),
    ("Props", "Samdan", 3500, 0.6, 0.45),
    ("Props", "Can", 5000, 0.7, 0.35),
    ("Props", "Masa", 16000, 0.0, 0.7),
    ("Props", "Sandalye", 4000, 0.0, 0.75),
    ("Props", "Kapi", 10000, 0.0, 0.7),
    ("Props", "Kilim", 4000, 0.0, 0.95),
    ("Props", "Sini", 5000, 0.7, 0.4),
    ("Characters", "Maske_Misafir", 4000, 0.0, 0.6),
    ("Characters", "Maske_Maskeli", 6000, 0.0, 0.5),
    ("Characters", "Maske_Yasli", 8000, 0.0, 0.6),
    ("Characters", "Misafir_Govde", 12000, 0.0, 0.85),
    ("Characters", "Maskeli_Govde", 16000, 0.0, 0.85),
    # Eller ve kaftan kollari: kuresel el ve silindir kol yerine (oyuncu ve misafirler).
    ("Characters", "El_Sag", 3000, 0.0, 0.6),
    ("Characters", "El_Sol", 3000, 0.0, 0.6),
    ("Characters", "Kol_Koyu", 1500, 0.0, 0.9),
    ("Characters", "Kol_Kirmizi", 1500, 0.0, 0.9),
    # Oda susleri: duvar mumlugu (alti adet), ceyiz sandigi, asili bakir raf.
    ("Props", "Mumluk", 3000, 0.7, 0.4),
    ("Props", "Sandik", 6000, 0.0, 0.75),
    ("Props", "Raf", 9000, 0.3, 0.6),
]

# Oda dokulari (Art/Room/*.jpg, 1024, dikissiz): /Game/Sofra/Room/T_<Ad>_D ve MI_<Ad>.
# Duvar, zemin ve tavan dunya konumuna gore dosenir (M_Sofra_Tile; sahne kod AxisU, AxisV, TileCm verir).
# Yer kilimi tek parca resim: M_Sofra_Prop ile.
ROOM_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()) + "Art/Room/"
ROOM_DEST = "/Game/Sofra/Room"
TILE_MASTER = "/Game/Sofra/Materials/M_Sofra_Tile"
# (ad, doseme mi, roughness)
ROOM = [
    ("Duvar", True, 0.92),
    ("Zemin", True, 0.7),
    ("Tavan", True, 0.85),
    ("YerKilimi", False, 0.95),
]


# Govde materyali: M_Sofra_Prop ile ayni, ek olarak modelin yerel konumuna gore kirpar (Masked, cift yuzlu).
# Oturan misafirde A pozundaki kollar ve kafa boyle gizlenir; kafa ayni modelden ters kirpmayla ayri cizilir.
BODY_MASTER = "/Game/Sofra/Materials/M_Sofra_Body"
BODY_MODELS = ("Misafir_Govde",)


def add_clip(mat, node):
    world = node(unreal.MaterialExpressionWorldPosition, -900, 1400)
    local = node(unreal.MaterialExpressionTransformPosition, -700, 1400)
    local.set_editor_property("transform_source_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
    local.set_editor_property("transform_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
    mel.connect_material_expressions(world, "", local, "")

    def axis(g, b, y):
        mask = node(unreal.MaterialExpressionComponentMask, -500, y)
        for prop, value in (("r", False), ("g", g), ("b", b), ("a", False)):
            mask.set_editor_property(prop, value)
        mel.connect_material_expressions(local, "", mask, "")
        return mask

    def param(pname, default, y):
        scalar = node(unreal.MaterialExpressionScalarParameter, -500, y)
        scalar.set_editor_property("parameter_name", pname)
        scalar.set_editor_property("default_value", default)
        return scalar

    def binary(cls, a, b, x, y):
        out = node(cls, x, y)
        mel.connect_material_expressions(a, "", out, "A")
        mel.connect_material_expressions(b, "", out, "B")
        return out

    side = node(unreal.MaterialExpressionAbs, -350, 1400)
    mel.connect_material_expressions(axis(True, False, 1400), "", side, "")
    height = axis(False, True, 1550)
    # Uc mesafe de artiysa gorunur: |Y| < ClipY, ClipZMin < Z < ClipZMax (model birimi; model ~98 birim boyunda).
    inside_y = binary(unreal.MaterialExpressionSubtract, param("ClipY", 100000.0, 1700), side, -200, 1400)
    above = binary(unreal.MaterialExpressionSubtract, height, param("ClipZMin", -100000.0, 1800), -200, 1550)
    below = binary(unreal.MaterialExpressionSubtract, param("ClipZMax", 100000.0, 1900), height, -200, 1700)
    nearest = binary(unreal.MaterialExpressionMin, binary(unreal.MaterialExpressionMin, inside_y, above, 0, 1450), below, 150, 1550)
    mel.connect_material_property(nearest, "", unreal.MaterialProperty.MP_OPACITY_MASK)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("opacity_mask_clip_value", 0.01)


def make_master(master=MASTER, clip=False):
    path, name = master.rsplit("/", 1)
    if eal.does_asset_exist(master):
        mat = eal.load_asset(master)
        mel.delete_all_material_expressions(mat)
    else:
        mat = tools.create_asset(name, path, unreal.Material, unreal.MaterialFactoryNew())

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

    # Parlama: SofraInteractable "Emissive" skalerini oynatir. Koyu dokuda da okunsun diye kucuk sicak bir taban eklenir.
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
        ("Roughness", 0.8, unreal.MaterialProperty.MP_ROUGHNESS, 1050),
        ("Metallic", 0.0, unreal.MaterialProperty.MP_METALLIC, 1200),
    ):
        scalar = node(unreal.MaterialExpressionScalarParameter, -900, y)
        scalar.set_editor_property("parameter_name", pname)
        scalar.set_editor_property("default_value", default)
        mel.connect_material_property(scalar, "", prop)

    if clip:
        add_clip(mat, node)
    mel.recompile_material(mat)
    unreal.log(f"SOFRA_MODEL materyal: {master} kayit={eal.save_asset(master)}")
    return mat


def make_tile_master():
    """Dunya konumuna gore dosenen materyal: UV = (WorldPos . AxisU, WorldPos . AxisV) / TileCm."""
    path, name = TILE_MASTER.rsplit("/", 1)
    if eal.does_asset_exist(TILE_MASTER):
        mat = eal.load_asset(TILE_MASTER)
        mel.delete_all_material_expressions(mat)
    else:
        mat = tools.create_asset(name, path, unreal.Material, unreal.MaterialFactoryNew())

    def node(cls, x, y):
        return mel.create_material_expression(mat, cls, x, y)

    world = node(unreal.MaterialExpressionWorldPosition, -1500, 0)

    def axis(pname, default, y):
        vec = node(unreal.MaterialExpressionVectorParameter, -1500, y)
        vec.set_editor_property("parameter_name", pname)
        vec.set_editor_property("default_value", default)
        mask = node(unreal.MaterialExpressionComponentMask, -1300, y)
        for prop, value in (("r", True), ("g", True), ("b", True), ("a", False)):
            mask.set_editor_property(prop, value)
        mel.connect_material_expressions(vec, "", mask, "")
        dot = node(unreal.MaterialExpressionDotProduct, -1100, y)
        mel.connect_material_expressions(world, "", dot, "A")
        mel.connect_material_expressions(mask, "", dot, "B")
        return dot

    u = axis("AxisU", unreal.LinearColor(1.0, 0.0, 0.0, 0.0), 150)
    v = axis("AxisV", unreal.LinearColor(0.0, 1.0, 0.0, 0.0), 350)
    uv = node(unreal.MaterialExpressionAppendVector, -900, 250)
    mel.connect_material_expressions(u, "", uv, "A")
    mel.connect_material_expressions(v, "", uv, "B")
    tile = node(unreal.MaterialExpressionScalarParameter, -900, 450)
    tile.set_editor_property("parameter_name", "TileCm")
    tile.set_editor_property("default_value", 200.0)
    scaled = node(unreal.MaterialExpressionDivide, -700, 300)
    mel.connect_material_expressions(uv, "", scaled, "A")
    mel.connect_material_expressions(tile, "", scaled, "B")

    base = node(unreal.MaterialExpressionTextureSampleParameter2D, -500, 0)
    base.set_editor_property("parameter_name", "BaseTex")
    mel.connect_material_expressions(scaled, "", base, "UVs")
    tint = node(unreal.MaterialExpressionVectorParameter, -500, 250)
    tint.set_editor_property("parameter_name", "Tint")
    tint.set_editor_property("default_value", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    color = node(unreal.MaterialExpressionMultiply, -250, 100)
    mel.connect_material_expressions(base, "RGB", color, "A")
    mel.connect_material_expressions(tint, "", color, "B")
    mel.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)

    emissive = node(unreal.MaterialExpressionScalarParameter, -500, 450)
    emissive.set_editor_property("parameter_name", "Emissive")
    emissive.set_editor_property("default_value", 0.0)
    glow = node(unreal.MaterialExpressionMultiply, -250, 400)
    mel.connect_material_expressions(color, "", glow, "A")
    mel.connect_material_expressions(emissive, "", glow, "B")
    mel.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    rough = node(unreal.MaterialExpressionScalarParameter, -500, 600)
    rough.set_editor_property("parameter_name", "Roughness")
    rough.set_editor_property("default_value", 0.85)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)

    mel.recompile_material(mat)
    unreal.log(f"SOFRA_ROOM materyal: {TILE_MASTER} kayit={eal.save_asset(TILE_MASTER)}")
    return mat


def import_room(prop_master, tile_master):
    done = 0
    for name, tiled, roughness in ROOM:
        src = f"{ROOM_DIR}{name}.jpg"
        if not os.path.exists(src):
            unreal.log_warning(f"SOFRA_ROOM atlandi (doku yok): {src}")
            continue
        tex = import_file(src, ROOM_DEST, f"T_{name}_D")
        if not tex:
            unreal.log_error(f"SOFRA_ROOM doku gelmedi: {name}")
            continue
        if not tiled:
            tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
            tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
        eal.save_asset(f"{ROOM_DEST}/T_{name}_D")
        mi_path = f"{ROOM_DEST}/MI_{name}"
        mi = eal.load_asset(mi_path) if eal.does_asset_exist(mi_path) else tools.create_asset(
            f"MI_{name}", ROOM_DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, tile_master if tiled else prop_master)
        mel.set_material_instance_texture_parameter_value(mi, "BaseTex", tex)
        mel.set_material_instance_scalar_parameter_value(mi, "Roughness", roughness)
        mel.update_material_instance(mi)
        eal.save_asset(mi_path)
        unreal.log(f"SOFRA_ROOM {name}: hazir ({'doseme' if tiled else 'tek parca'})")
        done += 1
    unreal.log(f"SOFRA_ROOM bitti: {done} doku")


def import_file(filename, dest, name, options=None):
    task = unreal.AssetImportTask()
    task.filename = filename
    task.destination_path = dest
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = True
    if options:
        task.options = options
    tools.import_asset_tasks([task])
    return eal.load_asset(f"{dest}/{name}")


def import_texture(dest, name, suffix, is_normal):
    tex = import_file(f"{TEX_DIR}T_{name}_{suffix}.jpg", dest, f"T_{name}_{suffix}")
    if tex and is_normal:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
    if tex:
        eal.save_asset(f"{dest}/T_{name}_{suffix}")
    return tex


# Yatik gelmeyen modeller iceri alinirken dondurulur (roll, pitch, yaw). Kasik capraz duruyor: yatir, cukuru yukari.
IMPORT_ROTATION = {
    "Kasik": (-38.0, 90.0, 0.0),
}


def fbx_options(name=""):
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", True)
    ui.set_editor_property("import_as_skeletal", False)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    ui.set_editor_property("import_animations", False)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    data = ui.static_mesh_import_data
    data.set_editor_property("combine_meshes", True)
    data.set_editor_property("auto_generate_collision", False)
    data.set_editor_property("build_nanite", False)
    data.set_editor_property("generate_lightmap_u_vs", False)
    data.set_editor_property("remove_degenerates", True)
    if name in IMPORT_ROTATION:
        roll, pitch, yaw = IMPORT_ROTATION[name]
        data.set_editor_property("import_rotation", unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw))
    return ui


def import_model(cat, name, tris, metallic, roughness, master):
    dest = f"/Game/Sofra/{cat}/{name}"
    fbx = f"{CONTENT}Sofra/{cat}/{name}/{name}.fbx"
    if not os.path.exists(fbx) or not os.path.exists(f"{TEX_DIR}T_{name}_D.jpg"):
        unreal.log_warning(f"SOFRA_MODEL atlandi (fbx ya da doku yok): {name}")
        return False
    base = import_texture(dest, name, "D", False)
    normal = import_texture(dest, name, "N", True)

    mi_path = f"{dest}/MI_{name}"
    mi = eal.load_asset(mi_path) if eal.does_asset_exist(mi_path) else tools.create_asset(
        f"MI_{name}", dest, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, master)
    mel.set_material_instance_texture_parameter_value(mi, "BaseTex", base)
    mel.set_material_instance_texture_parameter_value(mi, "NormalTex", normal)
    mel.set_material_instance_scalar_parameter_value(mi, "Metallic", metallic)
    mel.set_material_instance_scalar_parameter_value(mi, "Roughness", roughness)
    mel.update_material_instance(mi)
    eal.save_asset(mi_path)

    mesh = import_file(fbx, dest, f"SM_{name}", fbx_options(name))
    if not mesh or not isinstance(mesh, unreal.StaticMesh):
        unreal.log_error(f"SOFRA_MODEL mesh gelmedi: {name} -> {mesh}")
        return False
    sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem) or unreal.StaticMeshEditorSubsystem()
    before = mesh.get_num_triangles(0)
    if before > tris:
        opts = unreal.StaticMeshReductionOptions()
        opts.set_editor_property("auto_compute_lod_screen_size", False)
        setting = unreal.StaticMeshReductionSettings()
        setting.set_editor_property("percent_triangles", float(tris) / float(before))
        setting.set_editor_property("screen_size", 1.0)
        opts.set_editor_property("reduction_settings", [setting])
        sms.set_lods(mesh, opts)
    nanite = mesh.get_editor_property("nanite_settings")
    nanite.set_editor_property("enabled", False)
    mesh.set_editor_property("nanite_settings", nanite)
    # Tiklama izi (Visibility) icin basit kutu carpisma.
    sms.remove_collisions(mesh)
    sms.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.BOX)
    for index in range(len(mesh.static_materials)):
        mesh.set_material(index, mi)
    eal.save_asset(f"{dest}/SM_{name}")
    box = mesh.get_bounding_box()
    size = box.max - box.min
    center = (box.max + box.min) * 0.5
    unreal.log(
        f"SOFRA_MODEL {name}: ucgen {before} -> {mesh.get_num_triangles(0)}, malzeme {len(mesh.static_materials)}, "
        f"boyut ({size.x:.3f}, {size.y:.3f}, {size.z:.3f}), merkez ({center.x:.3f}, {center.y:.3f}, {center.z:.3f})")
    return True


def main():
    only = [s for s in os.environ.get("SOFRA_ONLY", "").split(",") if s]
    master = make_master()
    body_master = make_master(BODY_MASTER, True)
    done = 0
    for cat, name, tris, metallic, roughness in MODELS:
        if only and name not in only:
            continue
        if import_model(cat, name, tris, metallic, roughness, body_master if name in BODY_MODELS else master):
            done += 1
    unreal.log(f"SOFRA_MODEL bitti: {done} model")
    if not only or "Room" in only:
        import_room(master, make_tile_master())


main()
