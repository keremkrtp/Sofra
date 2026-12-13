# Temel asset'leri olusturur: test haritasi ve duz renk materyali.
# Calistirma: UnrealEditor-Cmd.exe Sofra.uproject -run=pythonscript -script=Scripts/make_base_assets.py
import os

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


def import_placeholder_audio():
    # Scripts/make_placeholder_audio.py ciktilarini iceri alir. Dosya yoksa atlar.
    # Sescinin gercek WAV'i Content/Sofra/Audio/<isim>.wav olarak varsa gecici sesin yerine o alinir.
    src = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()) + "PlaceholderAudio/"
    real = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + "Sofra/Audio/"
    dest = "/Game/Sofra/Audio/Placeholder"
    tasks = []
    names = ["S_Music_Loop", "S_Bell", "S_Snuff", "S_Footstep", "S_Heartbeat_Loop", "S_Wrong", "S_Right", "S_Breath", "S_Bite"]
    for name in names:
        wav = real + name + ".wav"
        if not os.path.exists(wav):
            wav = src + name + ".wav"
        if not os.path.exists(wav):
            unreal.log(f"SOFRA_ASSET ses yok, atlandi: {wav}")
            continue
        task = unreal.AssetImportTask()
        task.filename = wav
        task.destination_path = dest
        task.automated = True
        task.replace_existing = True
        task.save = True
        tasks.append(task)
    if tasks:
        tools.import_asset_tasks(tasks)
    for name in ["S_Music_Loop", "S_Heartbeat_Loop"]:
        loop = eal.load_asset(dest + "/" + name)
        if loop:
            loop.set_editor_property("looping", True)
            eal.save_asset(dest + "/" + name)
    for name in names:
        unreal.log(f"SOFRA_ASSET ses {name}: {eal.does_asset_exist(dest + '/' + name)}")


def import_extra_audio():
    # Koda henuz baglanmamis gercek sesler: Content/Sofra/Audio -> /Game/Sofra/Audio.
    real = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + "Sofra/Audio/"
    dest = "/Game/Sofra/Audio"
    names = ["S_Room_Ambience_Loop", "S_Cough", "S_Cutlery_Eat", "S_Glass_Set", "S_Wine_Pour_Floor", "S_Door_Open", "S_Burn", "S_Music_Final",
             "S_Guest_Bite_1", "S_Guest_Bite_2", "S_Guest_Bite_3", "S_Guest_Spoon_1", "S_Guest_Spoon_2", "S_Guest_Spoon_3",
             "S_Heartbeat_Loop", "S_Breath"]
    tasks = []
    for name in names:
        wav = real + name + ".wav"
        if not os.path.exists(wav):
            continue
        task = unreal.AssetImportTask()
        task.filename = wav
        task.destination_path = dest
        task.automated = True
        task.replace_existing = True
        task.save = True
        tasks.append(task)
    if tasks:
        tools.import_asset_tasks(tasks)
    for lname in ["S_Room_Ambience_Loop", "S_Heartbeat_Loop"]:
        loop = eal.load_asset(dest + "/" + lname)
        if loop:
            loop.set_editor_property("looping", True)
            eal.save_asset(dest + "/" + lname)
    for name in names:
        unreal.log(f"SOFRA_ASSET ses {name}: {eal.does_asset_exist(dest + '/' + name)}")


make_flat_material()
make_test_map()
import_placeholder_audio()
import_extra_audio()
unreal.log("SOFRA_ASSET bitti")
