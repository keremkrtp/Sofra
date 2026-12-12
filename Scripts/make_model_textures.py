# Tripo dokularini (2K JPG) 1024'e kucultur ve Saved/ModelTex altina yazar.
# Yalniz taban renk (tripo_image_<8hex>_0.jpg ya da <Ad>_basecolor.jpg) ve normal (NormalGL_*.jpg ya da <Ad>_normal.jpg) alinir.
# Tek tek disa aktarilan Tripo modelleri dokulari <Ad>_basecolor/_normal adiyla verir.
# Normal dokusu OpenGL duzeninde gelir: yesil kanal burada ters cevrilir (Unreal DirectX duzeni ister).
# Calistirma: python Scripts/make_model_textures.py   (Pillow gerekir: pip install pillow)
import glob
import os
import re
import sys

from PIL import Image, ImageChops

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
OUT = os.path.join(ROOT, "Saved", "ModelTex")
SIZE = 1024


def find_models():
    for cat in ("Props", "Characters"):
        base = os.path.join(ROOT, "Content", "Sofra", cat)
        for name in sorted(os.listdir(base)):
            if os.path.isfile(os.path.join(base, name, name + ".fbx")):
                yield cat, name, os.path.join(base, name)


def pick(folder, pattern):
    for path in sorted(glob.glob(os.path.join(folder, "*.fbm", "*.jpg"))):
        if re.fullmatch(pattern, os.path.basename(path)):
            return path
    return None


def main():
    os.makedirs(OUT, exist_ok=True)
    count = 0
    for cat, name, folder in find_models():
        base = pick(folder, r"(tripo_image_[0-9a-f]{8}_0|.*_basecolor)\.jpg")
        normal = pick(folder, r"(NormalGL_.*|.*_normal)\.jpg")
        if not base or not normal:
            print(f"EKSIK doku: {name} taban={base} normal={normal}")
            continue
        img = Image.open(base).convert("RGB").resize((SIZE, SIZE), Image.Resampling.LANCZOS)
        img.save(os.path.join(OUT, f"T_{name}_D.jpg"), quality=90)
        nrm = Image.open(normal).convert("RGB").resize((SIZE, SIZE), Image.Resampling.LANCZOS)
        r, g, b = nrm.split()
        nrm = Image.merge("RGB", (r, ImageChops.invert(g), b))
        nrm.save(os.path.join(OUT, f"T_{name}_N.jpg"), quality=92)
        count += 1
        print(f"doku hazir: {cat}/{name}")
    print(f"MODEL_DOKU bitti: {count} model -> {OUT}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
