#!/usr/bin/env python3
"""Converte il kit CC0 `Kenney Furniture Kit 2.0` (OBJ) in FBX per Unreal.

`kit/furniture.zip` contiene 140 modelli in `Models/OBJ format/`. I modelli sono
in metri e con asse Y in alto: assimp li converte in FBX con lo stesso flusso
usato per Cozy Home (importato poi in Unreal a scala 100).

Output: `assets/house-interiors/kenney_fbx/<nome>.fbx` + `index.json`.
Uso: python3 scripts/kenney_fbx.py
"""
import json
import os
import subprocess
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ZIP = os.path.join(ROOT, "kit", "furniture.zip")
OBJ_DIR = "/tmp/opencode/kenney/Models/OBJ format"
DEST = os.path.join(ROOT, "assets", "house-interiors", "kenney_fbx")


def bbox_obj(path):
    xs, ys, zs = [], [], []
    with open(path, encoding="utf-8", errors="ignore") as f:
        for line in f:
            if line.startswith("v "):
                p = line.split()
                if len(p) >= 4:
                    xs.append(float(p[1]))
                    ys.append(float(p[2]))
                    zs.append(float(p[3]))
    if not xs:
        return None
    return [round(max(xs) - min(xs), 3), round(max(ys) - min(ys), 3), round(max(zs) - min(zs), 3)]


def main():
    os.makedirs(DEST, exist_ok=True)
    os.makedirs(OBJ_DIR, exist_ok=True)
    with zipfile.ZipFile(ZIP) as z:
        for n in z.namelist():
            if n.startswith("Models/OBJ format/") and n.lower().endswith((".obj", ".mtl")):
                z.extract(n, "/tmp/opencode/kenney")
    index = []
    ok = 0
    for fn in sorted(os.listdir(OBJ_DIR)):
        if not fn.lower().endswith(".obj"):
            continue
        name = os.path.splitext(fn)[0]
        obj = os.path.join(OBJ_DIR, fn)
        fbx = os.path.join(DEST, name + ".fbx")
        p = subprocess.run(["assimp", "export", obj, fbx],
                           stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        if p.returncode != 0 or not os.path.isfile(fbx):
            print("ERRORE assimp", name, p.stderr.decode()[:160])
            continue
        index.append({"name": name, "sizeMeters": bbox_obj(obj),
                      "bytes": os.path.getsize(fbx)})
        ok += 1
    with open(os.path.join(DEST, "index.json"), "w", encoding="utf-8") as f:
        json.dump(index, f, indent=1)
    total = sum(e["bytes"] for e in index)
    print("Convertiti %d modelli, %.2f MB in %s" % (ok, total / 1048576.0, DEST))


if __name__ == "__main__":
    main()
