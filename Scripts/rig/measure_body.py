"""Misafir_Govde modelinin kesitlerini yazar: kol, bacak, boyun profili (eklem yerlerini bulmak icin)."""
import sys
import bpy

path = sys.argv[sys.argv.index("--") + 1]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=path)
ob = next(o for o in bpy.context.scene.objects if o.type == "MESH")
P = [ob.matrix_world @ v.co for v in ob.data.vertices]

def stats(pts):
    if not pts:
        return "-"
    xs = [p.x for p in pts]; ys = [p.y for p in pts]; zs = [p.z for p in pts]
    return (f"n={len(pts):5d} x[{min(xs):+.3f},{max(xs):+.3f}] y[{min(ys):+.3f},{max(ys):+.3f}] "
            f"z[{min(zs):+.3f},{max(zs):+.3f}] c=({sum(xs)/len(xs):+.3f},{sum(ys)/len(ys):+.3f},{sum(zs)/len(zs):+.3f})")

print("KOL (sol, y>0), |y| dilimleri")
for i in range(6, 30):
    y0 = i * 0.01
    print(f" y={y0:.2f}", stats([p for p in P if y0 <= p.y < y0 + 0.01 and p.z > 0.45]))

print("GOVDE/BOYUN/KAFA, z dilimleri (|y|<0.12)")
for i in range(40, 99):
    z0 = i * 0.01
    print(f" z={z0:.2f}", stats([p for p in P if z0 <= p.z < z0 + 0.01 and abs(p.y) < 0.12]))

print("BACAK (sol, y>0), z dilimleri")
for i in range(0, 50):
    z0 = i * 0.01
    print(f" z={z0:.2f}", stats([p for p in P if z0 <= p.z < z0 + 0.01 and p.y > 0.0]))
