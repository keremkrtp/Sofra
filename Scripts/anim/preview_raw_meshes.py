import math
import mathutils
import os
import bpy

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT_DIR = os.path.join(ROOT, "Saved", "AnimPreview")
os.makedirs(OUT_DIR, exist_ok=True)

def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)

def render_views(name, fbx_path, tex_path):
    clear_scene()
    # Import YBot armature for reference
    ybot_path = os.path.join(ROOT, "Content", "Sofra", "Characters", "Guest", "Mixamo", "SK_Guest_YBot.fbx")
    bpy.ops.import_scene.fbx(filepath=ybot_path)
    arm = None
    for obj in list(bpy.data.objects):
        if obj.type == 'ARMATURE':
            arm = obj
        else:
            bpy.data.objects.remove(obj, do_unlink=True)

    # Import Tripo mesh
    bpy.ops.import_scene.fbx(filepath=fbx_path)
    mesh_obj = [o for o in bpy.data.objects if o.type == 'MESH'][0]

    # Measure raw mesh bounds
    pts = [mesh_obj.matrix_world @ mathutils.Vector(c) for c in mesh_obj.bound_box]
    xs = [p.x for p in pts]; ys = [p.y for p in pts]; zs = [p.z for p in pts]
    h = max(zs) - min(zs)
    print(f"=== {name} raw bounds: X=[{min(xs):.3f},{max(xs):.3f}] Y=[{min(ys):.3f},{max(ys):.3f}] Z=[{min(zs):.3f},{max(zs):.3f}] h={h:.3f} ===")

    # Print width profile by Z fraction (in raw space where front is +X, width is Y)
    verts_w = [mesh_obj.matrix_world @ v.co for v in mesh_obj.data.vertices]
    for i in range(0, 11):
        z0 = min(zs) + h * (i / 10.0 - 0.03)
        z1 = min(zs) + h * (i / 10.0 + 0.03)
        sl = [v for v in verts_w if z0 <= v.z <= z1]
        if sl:
            print(f"  Z={i*10:3d}% ({min(zs)+h*i/10:.3f}): X=[{min(v.x for v in sl):.3f},{max(v.x for v in sl):.3f}] Y=[{min(v.y for v in sl):.3f},{max(v.y for v in sl):.3f}] n={len(sl)}")

    # Align mesh to YBot (-Y forward, height ~1.80m, feet at Z=0)
    # Tripo faces +X; rotate -90 deg around Z so +X -> -Y!
    scale_f = 1.80 / h
    mesh_obj.rotation_euler = (0.0, 0.0, -math.pi / 2.0)
    mesh_obj.scale = (scale_f, scale_f, scale_f)
    mesh_obj.location = (0.0, 0.0, -min(zs) * scale_f)
    bpy.context.view_layer.update()

    # Assign diffuse texture if present
    mat = bpy.data.materials.new(name + "_Mat")
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    if os.path.exists(tex_path):
        tex = nt.nodes.new("ShaderNodeTexImage")
        tex.image = bpy.data.images.load(tex_path)
        nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.85
    mesh_obj.data.materials.clear()
    mesh_obj.data.materials.append(mat)

    # Set up simple workbench/EEVEE render
    scene = bpy.context.scene
    scene.render.engine = 'BLENDER_WORKBENCH'
    scene.display.shading.light = 'STUDIO'
    scene.display.shading.color_type = 'TEXTURE' if os.path.exists(tex_path) else 'MATERIAL'
    scene.render.resolution_x = 640
    scene.render.resolution_y = 640
    scene.render.image_settings.file_format = 'PNG'

    cam_data = bpy.data.cameras.new("Cam")
    cam_data.type = 'ORTHO'
    cam_data.ortho_scale = 2.1
    cam = bpy.data.objects.new("Cam", cam_data)
    scene.collection.objects.link(cam)
    scene.camera = cam

    # Front view (looking from -Y toward +Y since character faces -Y)
    cam.location = (0.0, -3.0, 0.90)
    cam.rotation_euler = (math.pi / 2.0, 0.0, 0.0)
    scene.render.filepath = os.path.join(OUT_DIR, f"raw_{name}_front.png")
    bpy.ops.render.render(write_still=True)

    # Side view (looking from +X toward -X, character facing -Y = left)
    cam.location = (3.0, 0.0, 0.90)
    cam.rotation_euler = (math.pi / 2.0, 0.0, math.pi / 2.0)
    scene.render.filepath = os.path.join(OUT_DIR, f"raw_{name}_side.png")
    bpy.ops.render.render(write_still=True)

render_views("Maskeli",
             os.path.join(ROOT, "Content", "Sofra", "Characters", "Maskeli_Govde", "Maskeli_Govde.fbx"),
             os.path.join(ROOT, "Saved", "ModelTex", "T_Maskeli_Govde_D.jpg"))
render_views("Misafir",
             os.path.join(ROOT, "Content", "Sofra", "Characters", "Misafir_Govde", "Misafir_Govde.fbx"),
             os.path.join(ROOT, "Saved", "ModelTex", "T_Misafir_Govde_D.jpg"))
