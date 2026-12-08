#!/usr/bin/env python3
"""Converte i GLB del pack CC0 `Cozy Home Interiors` in FBX per Unreal.

I GLB usano KHR_mesh_quantization: i vertici vengono de-quantizzati e
trasformati secondo i nodi (riuso di `convert_one` di
`scripts/house_assets_import.py`), poi assimp converte OBJ -> FBX.

Output: `assets/house-interiors/cozy_home_fbx/<Nome>.fbx` + `index.json`
(nome, titolo, id, dimensioni in metri) per il layout della casa in C++.

Uso: python3 scripts/cozy_home_fbx.py
"""
import json
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
from house_assets_import import convert_one  # noqa: E402

PACK = os.path.join(ROOT, "assets", "house-interiors", "cozy_home")
MODELS = os.path.join(PACK, "models")
DEST = os.path.join(ROOT, "assets", "house-interiors", "cozy_home_fbx")
CACHE = "/tmp/opencode/cozy_home_obj"


def sanitize(title):
    t = title.replace("(Cozy Home Interiors)", "").strip()
    t = re.sub(r"[^A-Za-z0-9]+", "_", t).strip("_")
    t = re.sub(r"_+", "_", t)
    # "2 m" -> "2m" per nomi piu' compatti
    t = re.sub(r"_(\d+)_m(?=_|$)", r"_\1m", t)
    return t


def main():
    os.makedirs(DEST, exist_ok=True)
    os.makedirs(CACHE, exist_ok=True)
    assets = json.load(open(os.path.join(PACK, "manifest.json"), encoding="utf-8"))["data"]["assets"]
    index = []
    ok = 0
    for a in assets:
        name = sanitize(a["title"])
        src = os.path.join(MODELS, a["slug"] + ".glb")
        if not os.path.isfile(src):
            print("MANCANTE", a["slug"])
            continue
        obj = os.path.join(CACHE, name + ".obj")
        try:
            size = convert_one(src, obj, name)
        except Exception as exc:  # noqa: BLE001
            print("ERRORE conversione", name, exc)
            continue
        fbx = os.path.join(DEST, name + ".fbx")
        p = subprocess.run(["assimp", "export", obj, fbx],
                           stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        if p.returncode != 0 or not os.path.isfile(fbx):
            print("ERRORE assimp", name, p.stderr.decode()[:200])
            continue
        index.append({
            "name": name,
            "title": a["title"],
            "id": a["id"],
            "slug": a["slug"],
            "sizeMeters": a.get("stats", {}).get("sizeMeters"),
            "triangles": a.get("stats", {}).get("triangles"),
            "bytes": os.path.getsize(fbx),
        })
        ok += 1
    with open(os.path.join(DEST, "index.json"), "w", encoding="utf-8") as f:
        json.dump(index, f, indent=1, ensure_ascii=False)
    total = sum(e["bytes"] for e in index)
    print("Convertiti %d/%d modelli, %.2f MB in %s" % (ok, len(assets), total / 1048576.0, DEST))


if __name__ == "__main__":
    main()
