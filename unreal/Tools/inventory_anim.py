#!/usr/bin/env python3
"""Fase 0: inventario read-only delle animazioni Huntix.

Rileva il rig di ogni FBX sorgente confrontando i nomi delle ossa con
Remy_Skeleton (67 ossa) e mappa gli asset UE referenziati dal codice.
Nessuna modifica ad asset o sorgenti.
"""
import json
import os
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]  # /root/giochi/huntix
BONES_FILE = ROOT / "_anim_sources" / "remy_bones.json"
ANIM_CONTENT = ROOT / "unreal" / "Content" / "Huntix" / "Characters" / "Remy" / "Animations"
CODE_FILES = [
    ROOT / "unreal" / "Source" / "Huntix" / "Private" / "HuntixCharacter.cpp",
    ROOT / "unreal" / "Source" / "Huntix" / "Private" / "HuntixLocomotionAssetBuilder.cpp",
    ROOT / "unreal" / "Source" / "Huntix" / "Private" / "HuntixInteractionAnimComponent.cpp",
]
OUT_JSON = ROOT / "docs" / "ANIM_INVENTORY.json"
OUT_MD = ROOT / "docs" / "ANIM_INVENTORY.md"

NAME_RE = re.compile(rb"[A-Za-z_][A-Za-z0-9_ ]{2,60}")


def strings_in_fbx(path: Path) -> set:
    with path.open("rb") as fh:
        data = fh.read()
    return {m.decode("ascii", "ignore").strip() for m in NAME_RE.findall(data[: min(len(data), 2_000_000)])}


def classify_rig(strings: set, remy_bones: set) -> str:
    hit = remy_bones & strings
    if len(hit) == len(remy_bones):
        return "Mixamo67"
    if "pelvis" in strings and "thigh_l" in strings:
        return "Manny/Cosindra"
    if "HipsCtrl" in strings or "LeftFootIK" in strings or "Root" in strings:
        return "ControlRig"
    if len(hit) > 0:
        return "PartialMixamo"
    return "Unknown"


def main() -> None:
    remy_bones = set(json.loads(BONES_FILE.read_text())["bones"])

    fbx_rows = []
    for path in sorted(ROOT.rglob("*.fbx")):
        if "app/" in str(path) or "Intermediate" in str(path):
            continue
        strings = strings_in_fbx(path)
        hit = remy_bones & strings
        rig = classify_rig(strings, remy_bones)
        fbx_rows.append({
            "file": str(path.relative_to(ROOT)),
            "size": path.stat().st_size,
            "rig": rig,
            "remy_bones": len(hit),
            "remy_total": len(remy_bones),
            "missing": sorted(remy_bones - hit)[:10] if rig != "Mixamo67" else [],
        })

    uasset_rows = []
    for path in sorted(ANIM_CONTENT.rglob("*.uasset")):
        uasset_rows.append({
            "asset": "/Game/" + str(path.relative_to(ROOT / "unreal" / "Content")).replace(os.sep, "/").removesuffix(".uasset"),
            "file": str(path.relative_to(ROOT)),
            "size": path.stat().st_size,
        })

    code_refs = {}
    for code in CODE_FILES:
        if not code.exists():
            continue
        text = code.read_text(errors="ignore")
        code_refs[str(code.relative_to(ROOT))] = sorted(set(re.findall(r"/Game/[A-Za-z0-9_/\-\.]+", text)))

    report = {
        "remy_bones": len(remy_bones),
        "fbx_sources": fbx_rows,
        "ue_assets": uasset_rows,
        "code_refs": code_refs,
    }
    OUT_JSON.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n")

    lines = [
        "# Inventario animazioni (Fase 0)",
        "",
        f"Schema di riferimento: `Remy_Skeleton` — {len(remy_bones)} ossa (Mixamo 67).",
        "",
        "## Sorgenti FBX per rig",
        "",
        "| Rig | File | Ossa Remy |",
        "|---|---|---|",
    ]
    for r in fbx_rows:
        lines.append(f"| {r['rig']} | `{r['file']}` | {r['remy_bones']}/{r['remy_total']} |")
    lines += ["", "## Asset UE in `/Game/Huntix/Characters/Remy/Animations`", ""]
    for r in uasset_rows:
        lines.append(f"- `{r['asset']}` ({r['size']} B)")
    lines += ["", "## Riferimenti hardcodati nel codice", ""]
    for file, refs in code_refs.items():
        lines.append(f"### `{file}`")
        for ref in refs:
            lines.append(f"- `{ref}`")
        lines.append("")
    OUT_MD.write_text("\n".join(lines) + "\n")
    print(f"inventario: {len(fbx_rows)} FBX, {len(uasset_rows)} uasset -> {OUT_MD}")


if __name__ == "__main__":
    main()
