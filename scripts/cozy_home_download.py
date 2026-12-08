#!/usr/bin/env python3
"""Scarica i GLB del pack CC0 `Cozy Home Interiors` (3dassets.dev).

Legge `assets/house-interiors/cozy_home/manifest.json` e salva ogni asset in
`assets/house-interiors/cozy_home/models/<slug>.glb`. Idempotente: i file gia'
presenti e non vuoti vengono saltati. La `starter-scene.glb` (scena di test
"Home Connector Cases", non una casa) viene rimossa.

Uso: python3 scripts/cozy_home_download.py [--force]
"""
import json
import os
import sys
import urllib.request
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PACK = os.path.join(ROOT, "assets", "house-interiors", "cozy_home")
MANIFEST = os.path.join(PACK, "manifest.json")
DEST = os.path.join(PACK, "models")


def fetch(item):
    slug = item["slug"]
    url = item.get("cdnUrl")
    out = os.path.join(DEST, slug + ".glb")
    if not url:
        return ("SENZA-URL", slug, 0)
    if os.path.isfile(out) and os.path.getsize(out) > 0 and "--force" not in sys.argv:
        return ("OK", slug, os.path.getsize(out))
    req = urllib.request.Request(url, headers={"User-Agent": "Huntix-Asset-Fetch"})
    try:
        with urllib.request.urlopen(req, timeout=60) as r:
            data = r.read()
    except Exception as exc:  # noqa: BLE001
        return ("ERRORE", slug, repr(exc))
    if len(data) < 100:
        return ("TRONCATO", slug, len(data))
    tmp = out + ".tmp"
    with open(tmp, "wb") as f:
        f.write(data)
    os.replace(tmp, out)
    return ("OK", slug, len(data))


def main():
    os.makedirs(DEST, exist_ok=True)
    data = json.load(open(MANIFEST, encoding="utf-8"))["data"]
    assets = data["assets"]
    total = 0
    with ThreadPoolExecutor(max_workers=8) as pool:
        for status, slug, info in pool.map(fetch, assets):
            if status != "OK":
                print("%-9s %-60s %s" % (status, slug, info))
            total += 1
    starter = os.path.join(PACK, "starter-scene.glb")
    if os.path.isfile(starter):
        os.remove(starter)
        print("rimossa starter-scene.glb (scena di test, non una casa)")
    count = len([n for n in os.listdir(DEST) if n.endswith(".glb")])
    size = sum(os.path.getsize(os.path.join(DEST, n)) for n in os.listdir(DEST))
    print("Asset: %d/%d, %.2f MB in %s" % (count, total, size / 1048576.0, DEST))


if __name__ == "__main__":
    main()
