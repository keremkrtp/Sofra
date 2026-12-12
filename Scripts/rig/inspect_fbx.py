"""Blender'da FBX'leri acip olcu, nesne ve kemik bilgisi yazar (sadece inceleme)."""
import sys
import bpy
from mathutils import Vector

paths = sys.argv[sys.argv.index("--") + 1:]

for path in paths:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path)
    print("=" * 60)
    print("DOSYA", path)
    for ob in bpy.context.scene.objects:
        if ob.type == "MESH":
            ws = [ob.matrix_world @ v.co for v in ob.data.vertices]
            mn = Vector((min(p.x for p in ws), min(p.y for p in ws), min(p.z for p in ws)))
            mx = Vector((max(p.x for p in ws), max(p.y for p in ws), max(p.z for p in ws)))
            print(f"MESH {ob.name} verts={len(ob.data.vertices)} faces={len(ob.data.polygons)} min={tuple(round(c,3) for c in mn)} max={tuple(round(c,3) for c in mx)} parent={ob.parent.name if ob.parent else None} mods={[m.type for m in ob.modifiers]} vgroups={len(ob.vertex_groups)} mats={[m.name for m in ob.data.materials]}")
        elif ob.type == "ARMATURE":
            print(f"ARMATURE {ob.name} bones={len(ob.data.bones)} scale={tuple(round(c,4) for c in ob.scale)} rot={tuple(round(c,3) for c in ob.rotation_euler)}")
            for bone in ob.data.bones:
                h = ob.matrix_world @ bone.head_local
                t = ob.matrix_world @ bone.tail_local
                print(f"  BONE {bone.name} parent={bone.parent.name if bone.parent else None} head={tuple(round(c,3) for c in h)} tail={tuple(round(c,3) for c in t)}")
        else:
            print(f"{ob.type} {ob.name}")
