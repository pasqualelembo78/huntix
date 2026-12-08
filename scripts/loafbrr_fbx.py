#!/usr/bin/env python3
"""Estrae i moduli architettonici del kit `loafbrr Interiors A` in FBX per Unreal.

Il pacchetto (itch.io, `Interiors_A_blend_fbx_gltf.zip`) contiene un unico FBX
con 500+ pezzi posati in una scena dimostrativa. Qui vengono selezionati i
moduli utili a una casa del vicinato (muri, pavimenti/soffitti, scale, porte),
si applica la trasformazione mondiale del nodo, si ricentra il pivot alla base
e si esporta un FBX per pezzo. Il colore di ogni materiale e' la media della
texture diffusa (aspetto flat coerente con il resto del gioco).

Sorgente attesa: /tmp/opencode/loaf/Interiors_A.fbx + /tmp/opencode/loaf/texture
Estratta da `assets/house-interiors/loafbrr_interiors_a.zip` con
`scripts/loafbrr_fetch.py` (o unzip manuale).

Output: `assets/house-interiors/loafbrr_fbx/<nome>.fbx` + `index.json`.
Uso: python3 scripts/loafbrr_fbx.py
"""
import json
import os
import subprocess

import numpy as np
import pyassimp
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC_FBX = "/tmp/opencode/loaf/Interiors_A.fbx"
TEX_ROOT = "/tmp/opencode/loaf/texture"
DEST = os.path.join(ROOT, "assets", "house-interiors", "loafbrr_fbx")
CACHE = "/tmp/opencode/loaf_obj"

# Pezzi selezionati (nome nodo -> nome asset Unreal).
SELECT = {
    "Wall_1m": "Wall_1m",
    "Wall_2m": "Wall_2m",
    "Wall_2m_Window_A": "Wall_2m_Window_A",
    "Wall_2m_Door_A": "Wall_2m_Door_A",
    "Wall_Corner_A": "Wall_Corner_A",
    "Wall_Trim_2m": "Wall_Trim_2m",
    "Wall_Bottom_2m": "Wall_Bottom_2m",
    "Wall_Pillar_A": "Wall_Pillar_A",
    "Floor_1x1": "Floor_1x1",
    "Floor_2x1": "Floor_2x1",
    "Floor_2x2": "Floor_2x2",
    "FloorCeiling_1x1": "FloorCeiling_1x1",
    "FloorCeiling_2x1": "FloorCeiling_2x1",
    "FloorCeiling_2x2": "FloorCeiling_2x2",
    "Floor_Edge_2m": "Floor_Edge_2m",
    "Stairs_A_2x2": "Stairs_A_2x2",
    "Stair_Rail_2m": "Stair_Rail_2m",
    "Door_A_Frame": "Door_A_Frame",
    "Door_A_Door": "Door_A_Door",
}


def mat_color(diffuse_path):
    """Colore medio della texture diffusa (fallback grigio chiaro)."""
    name = os.path.basename(diffuse_path)
    for sub in os.listdir(TEX_ROOT):
        cand = os.path.join(TEX_ROOT, sub, name)
        if os.path.isfile(cand):
            try:
                im = Image.open(cand).convert("RGB").resize((32, 32))
                a = np.asarray(im).reshape(-1, 3).mean(0) / 255.0
                return tuple(round(float(x), 3) for x in a)
            except Exception:  # noqa: BLE001
                pass
    return (0.75, 0.74, 0.72)


def mult(m, p):
    m = np.asarray(m, dtype=float).reshape(4, 4)
    return p @ m.T


def collect(node, parent, found, wanted):
    world = mult(parent, node.transformation)
    base = node.name.split(".")[0]
    if base in wanted and base not in found:
        found[base] = (node, world)
    for ch in node.children:
        collect(ch, world, found, wanted)


def write_obj(entry, out_obj, materials):
    node, world = entry
    verts, norms, faces = [], [], []
    mat_colors = {}
    base_v = 0
    for mesh in node.meshes:
        midx = mesh.materialindex
        mat_props = {}
        if midx is not None and midx < len(materials):
            mat_props = materials[midx].properties
        diffuse = mat_props.get("DiffuseColor|file") or mat_props.get("file")
        key = "matDefault"
        if diffuse:
            folder = os.path.basename(os.path.dirname(str(diffuse).replace("\\", "/")))
            key = folder or "matDefault"
            if key not in mat_colors:
                mat_colors[key] = mat_color(str(diffuse).replace("\\", "/"))
        v = np.asarray(mesh.vertices, dtype=float)
        vw = v @ np.asarray(world, dtype=float)[:3, :3].T + np.asarray(world, dtype=float)[:3, 3]
        verts.extend(vw.tolist())
        n = np.asarray(mesh.normals, dtype=float) if len(mesh.normals) else np.tile([0, 1, 0], (len(v), 1))
        nw = n @ np.linalg.inv(np.asarray(world, dtype=float)[:3, :3]).T
        norms.extend(nw.tolist())
        for f in mesh.faces:
            faces.append([base_v + int(i) for i in f] + [key])
        base_v += len(v)
    if not faces:
        raise ValueError("nessuna faccia in " + node.name)
    v = np.asarray(verts)
    lo, hi = v.min(axis=0), v.max(axis=0)
    center = np.array([(lo[0] + hi[0]) * 0.5, lo[1], (lo[2] + hi[2]) * 0.5])
    verts = v - center
    with open(out_obj, "w", encoding="utf-8") as f:
        f.write("o %s\n" % os.path.basename(out_obj)[:-4])
        for p in verts:
            f.write("v %.5f %.5f %.5f\n" % tuple(p))
        for p in norms:
            f.write("vn %.5f %.5f %.5f\n" % tuple(p))
        current = None
        for face in faces:
            key = face[-1]
            if key != current:
                f.write("usemtl %s\n" % key)
                current = key
            idx = face[:-1]
            for i in range(1, len(idx) - 1):
                a, b, c = idx[0], idx[i], idx[i + 1]
                f.write("f %d//%d %d//%d %d//%d\n" % (a + 1, a + 1, b + 1, b + 1, c + 1, c + 1))
    with open(out_obj + ".mtl", "w", encoding="utf-8") as f:
        for key, col in mat_colors.items():
            f.write("newmtl %s\nKd %.4f %.4f %.4f\nKs 0.05 0.05 0.05\nNs 20\n" % (key, *col))
        f.write("newmtl matDefault\nKd 0.75 0.72 0.68\n")
    return [round(float(x), 3) for x in (hi - lo)]


def main():
    os.makedirs(DEST, exist_ok=True)
    os.makedirs(CACHE, exist_ok=True)
    with pyassimp.load(SRC_FBX) as scene:
        found = {}
        collect(scene.rootnode, np.eye(4), found, set(SELECT))
        print("trovati %d/%d moduli" % (len(found), len(SELECT)))
        index = []
        for node_name, out_name in SELECT.items():
            if node_name not in found:
                print("MANCANTE", node_name)
                continue
            obj = os.path.join(CACHE, out_name + ".obj")
            size = write_obj(found[node_name], obj, scene.materials)
            fbx = os.path.join(DEST, out_name + ".fbx")
            p = subprocess.run(["assimp", "export", obj, fbx],
                               stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
            if p.returncode != 0 or not os.path.isfile(fbx):
                print("ERRORE assimp", out_name, p.stderr.decode()[:160])
                continue
            index.append({"name": out_name, "sizeMeters": size,
                          "bytes": os.path.getsize(fbx)})
            print("%-22s %8d byte  dim=%s" % (out_name, index[-1]["bytes"], size))
    with open(os.path.join(DEST, "index.json"), "w", encoding="utf-8") as f:
        json.dump(index, f, indent=1)
    print("Convertiti %d moduli in %s" % (len(index), DEST))


if __name__ == "__main__":
    main()
