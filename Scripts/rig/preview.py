"""Bir .blend ya da FBX'i birkac yonden Workbench ile goruntuler (kontrol icin).
Kullanim: blender -b --python preview.py -- <dosya> <cikti_oneki> [poz_animasyon_fbx kare]"""
import math
import sys
import bpy
from mathutils import Vector

args = sys.argv[sys.argv.index("--") + 1:]
src, out = args[0], args[1]

if src.lower().endswith(".blend"):
    bpy.ops.wm.open_mainfile(filepath=src)
else:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=src)

scene = bpy.context.scene
if len(args) > 3:
    frame = int(args[3])
    scene.frame_set(frame)
bpy.context.view_layer.update()

meshes = [o for o in scene.objects if o.type == "MESH" and o.visible_get()]
deps = bpy.context.evaluated_depsgraph_get()
pts = []
for o in meshes:
    ev = o.evaluated_get(deps)
    me = ev.to_mesh()
    pts += [o.matrix_world @ v.co for v in me.vertices]
    ev.to_mesh_clear()
mn = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
mx = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
center = (mn + mx) / 2
size = max(mx - mn)

scene.render.engine = "BLENDER_WORKBENCH"
scene.display.shading.light = "STUDIO"
scene.display.shading.color_type = "TEXTURE"
scene.render.resolution_x = 640
scene.render.resolution_y = 720
scene.render.film_transparent = False
scene.world = scene.world or bpy.data.worlds.new("W")

cam_data = bpy.data.cameras.new("Cam")
cam_data.type = "ORTHO"
cam_data.ortho_scale = size * 1.15
cam = bpy.data.objects.new("Cam", cam_data)
scene.collection.objects.link(cam)
scene.camera = cam

views = {"onX+": Vector((1, 0, 0)), "onX-": Vector((-1, 0, 0)), "onY-": Vector((0, -1, 0)), "capraz": Vector((0.7, -0.7, 0.25))}
for name, d in views.items():
    d = d.normalized()
    cam.location = center + d * size * 3
    rot = (center - cam.location).to_track_quat("-Z", "Y")
    cam.rotation_euler = rot.to_euler()
    scene.render.filepath = f"{out}_{name}.png"
    bpy.ops.render.render(write_still=True)
print("BITTI", mn, mx)
