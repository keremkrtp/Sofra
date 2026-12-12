# Alp'in arayuz PNG'lerini (Content/Sofra/UI/*.png) /Game/Sofra/UI altina doku olarak alir.
# Ayar: UI doku grubu, mipmap yok, sRGB acik, UserInterface2D sikistirma, kenarda kenetle (clamp).
# Not: TTF'yi UFontFace olarak almak bu commandlet'te Slate olmadigi icin cokuyor (STIX denendi);
# yazilar motorun Roboto'su ile cizilir.
# Yeniden calistirilabilir (var olan doku yeniden alinir). Calistirma: Scripts\ui\import_ui.bat
import os

import unreal

SRC = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + "Sofra/UI/"
DEST = "/Game/Sofra/UI"

NAMES = [
    "T_Main_Background", "T_End_Background", "T_Logo", "T_Pause_Panel", "T_Settings_Panel",
    "T_Button_normal", "T_Button_focus", "T_Button_pressed",
    "T_Slider_Track", "T_Slider_Fill", "T_Slider_Thumb",
    "T_Aim_idle", "T_Aim_target", "T_Aim_held", "T_Aim_pulse",
    "T_Blackout",
]

tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary

tasks = []
for name in NAMES:
    path = SRC + name + ".png"
    if not os.path.exists(path):
        unreal.log_error("UI: kaynak yok: " + path)
        continue
    task = unreal.AssetImportTask()
    task.filename = path
    task.destination_path = DEST
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    tasks.append(task)

tools.import_asset_tasks(tasks)

ok = 0
for name in NAMES:
    full = DEST + "/" + name
    tex = eal.load_asset(full)
    if not tex:
        unreal.log_error("UI: alinamadi: " + full)
        continue
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property("srgb", True)
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("never_stream", True)
    eal.save_asset(full, only_if_is_dirty=False)
    ok += 1
    unreal.log("UI: {} ({}x{})".format(full, tex.blueprint_get_size_x(), tex.blueprint_get_size_y()))

unreal.log("UI dokulari alindi: {}/{}".format(ok, len(NAMES)))

