# Temel asset'leri olusturur: test haritasi ve duz renk materyali.
# Calistirma: UnrealEditor-Cmd.exe Sofra.uproject -run=pythonscript -script=Scripts/make_base_assets.py
import unreal

tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary


def make_flat_material():
    path, name = "/Game/Sofra/Materials", "M_Sofra_Flat"
    full = f"{path}/{name}"
    if eal.does_asset_exist(full):
        unreal.log(f"SOFRA_ASSET var: {full}")
        return
    mat = tools.create_asset(name, path, unreal.Material, unreal.MaterialFactoryNew())

    color = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -600, 0)
    color.set_editor_property("parameter_name", "Color")
    color.set_editor_property("default_value", unreal.LinearColor(0.5, 0.5, 0.5, 1.0))
    mel.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)

    emissive = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -600, 300)
    emissive.set_editor_property("parameter_name", "Emissive")
    emissive.set_editor_property("default_value", 0.0)
    mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -300, 250)
    mel.connect_material_expressions(color, "", mul, "A")
    mel.connect_material_expressions(emissive, "", mul, "B")
    mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    rough = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -600, 500)
    rough.set_editor_property("parameter_name", "Roughness")
    rough.set_editor_property("default_value", 0.85)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)

    mel.recompile_material(mat)
    ok = eal.save_asset(full)
    unreal.log(f"SOFRA_ASSET olustu: {full} kayit={ok}")


def make_test_map():
    path, name = "/Game/Sofra/Maps", "L_Test"
    full = f"{path}/{name}"
    if eal.does_asset_exist(full):
        unreal.log(f"SOFRA_ASSET var: {full}")
        return
    tools.create_asset(name, path, unreal.World, unreal.WorldFactory())
    ok = eal.save_asset(full)
    unreal.log(f"SOFRA_ASSET olustu: {full} kayit={ok}")


make_flat_material()
make_test_map()
unreal.log("SOFRA_ASSET bitti")
