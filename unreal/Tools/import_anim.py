#!/usr/bin/env python3
"""Fase 1: importer unico e additivo per le animazioni di Remy.

Esegue una sola regola per tutte le animazioni:
  - Mixamo67  -> import diretto FBX su Remy_Skeleton (nessun retarget manuale)
  - altri rig -> esclusivamente UE IK Retargeter (UIKRetargetProcessor tramite helper C++ editor, headless-safe)
  - sempre enable_root_motion=False, bake in-place (e chiusura loop se richiesta)

Uso (dentro UnrealEditor-Cmd / UnrealEditor):
  HUNTIX_ANIM_ONLY=locomotion.idle,jump.full HUNTIX_ANIM_CHECK=0 \
    ./Engine/Binaries/Linux/UnrealEditor-Cmd Huntix.uproject \
    -run=pythonscript -script=unreal/Tools/import_anim.py -unattended -nop4 -nosplash -nullrhi

Variabili d'ambiente:
  HUNTIX_ANIM_REGISTRY  percorso JSON registry (default: <repo>/unreal/Content/Huntix/Characters/Remy/Animations/anim_registry.json)
  HUNTIX_ANIM_ONLY      lista di ruoli separati da virgola (default: tutti)
  HUNTIX_ANIM_CHECK     1 = sola verifica/validazione, nessuna scrittura
  HUNTIX_ANIM_REPORT    percorso report JSON (default: /tmp/huntix_anim_import_report.json)
  HUNTIX_ANIM_IMPORT    1 = importa anche i sorgenti FBX se l'asset non esiste (default: 1 in modalita' non-check)
"""
import json
import os
import re
import traceback
from pathlib import Path

import unreal

ROOT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())).parent
REGISTRY_PATH = Path(os.environ.get(
    "HUNTIX_ANIM_REGISTRY",
    ROOT / "unreal" / "Content" / "Huntix" / "Characters" / "Remy" / "Animations" / "anim_registry.json",
))
REPORT_PATH = Path(os.environ.get("HUNTIX_ANIM_REPORT", "/tmp/huntix_anim_import_report.json"))
CHECK = os.environ.get("HUNTIX_ANIM_CHECK", "0") == "1"
DO_IMPORT = os.environ.get("HUNTIX_ANIM_IMPORT", "1") == "1"
ONLY = {x.strip() for x in os.environ.get("HUNTIX_ANIM_ONLY", "").split(",") if x.strip()}
FORCE_BAKE = os.environ.get("HUNTIX_ANIM_FORCE_BAKE", "0") == "1"
REIMPORT = os.environ.get("HUNTIX_ANIM_REIMPORT", "0") == "1"

NAME_RE = re.compile(rb"[A-Za-z_][A-Za-z0-9_ ]{2,60}")
AL = unreal.AnimationLibrary
EAL = unreal.EditorAssetLibrary


def s(v):
    """Rappresentazione JSON-sicura di oggetti UE."""
    if v is None or isinstance(v, (bool, int, float, str)):
        return v
    return str(v)


def vec_tuple(v):
    return (float(v.x), float(v.y), float(v.z))


def fbx_strings(path: Path) -> set:
    with path.open("rb") as fh:
        data = fh.read()[:2_000_000]
    return {m.decode("ascii", "ignore").strip() for m in NAME_RE.findall(data)}


def classify_rig(strings: set, remy_bones: set) -> str:
    hit = remy_bones & strings
    if len(hit) == len(remy_bones):
        return "Mixamo67"
    if "pelvis" in strings and "thigh_l" in strings:
        return "Manny/Cosindra"
    if "HipsCtrl" in strings or "LeftFootIK" in strings or "Root" in strings:
        return "ControlRig"
    if hit:
        return "PartialMixamo"
    return "Unknown"


def load_bones(ref_path: str) -> set:
    p = Path(ref_path)
    if not p.is_absolute():
        p = ROOT / p
    return set(json.loads(p.read_text())["bones"])


def asset_info(seq, root_bone="Hips"):
    m = seq.get_editor_property("data_model_interface")
    n = int(m.get_number_of_frames())
    fr = m.get_frame_rate()
    tracks = [str(x) for x in m.get_bone_track_names()]
    info = {
        "class": seq.get_class().get_name(),
        "skeleton": str(seq.get_skeleton()),
        "frames": n,
        "fps": float(fr.numerator) / float(fr.denominator),
        "length": float(seq.get_play_length()),
        "root_motion": bool(seq.get_editor_property("enable_root_motion")),
        "num_tracks": len(tracks),
    }
    bone = root_bone if root_bone in tracks else ("pelvis" if "pelvis" in tracks else None)
    info["root_bone"] = bone
    if bone and n > 1:
        p0 = AL.get_bone_pose_for_frame(seq, bone, 0, False)
        pl = AL.get_bone_pose_for_frame(seq, bone, n - 1, False)
        d = vec_tuple(pl.translation - p0.translation)
        info["root_drift_cm"] = list(d)
        info["root_drift_len_cm"] = (d[0] ** 2 + d[1] ** 2) ** 0.5
        info["native_speed_cm_s"] = info["root_drift_len_cm"] / info["length"] if info["length"] > 0 else 0.0
    return info


def bake_in_place(seq, cfg, registry, report):
    """Bake in-place su Hips + chiusura loop tramite IAnimationDataController (C++ editor)."""
    root_bone = registry.get("root_bone", "Hips")
    defaults = registry.get("defaults", {})
    in_place = cfg.get("in_place", defaults.get("in_place", True))
    close_loop = cfg.get("close_loop", defaults.get("close_loop", False))
    tail_frames = int(cfg.get("loop_tail_frames", defaults.get("loop_tail_frames", 4)))
    horizontal_only = bool(cfg.get("horizontal_only", True))

    m = seq.get_editor_property("data_model_interface")
    n = int(m.get_number_of_frames())
    if n < 3:
        report["skip"] = "too_few_frames"
        return False
    tracks = [str(x) for x in m.get_bone_track_names()]
    if root_bone not in tracks:
        report["skip"] = "missing_root_bone:" + root_bone
        return False

    hips = [AL.get_bone_pose_for_frame(seq, root_bone, i, False) for i in range(n)]
    origin = vec_tuple(hips[0].translation)
    dx = [h.translation.x - origin[0] for h in hips]
    dy = [h.translation.y - origin[1] for h in hips]
    report["drift_before_cm"] = [dx[-1], dy[-1]]

    ok = unreal.HuntixLocomotionAssetBuilder.bake_remy_animation_in_place(
        seq, bool(close_loop), bool(horizontal_only), tail_frames)
    report["baked"] = {
        "ok": bool(ok),
        "in_place": in_place,
        "close_loop": close_loop,
        "horizontal_only": horizontal_only,
        "tail_frames": tail_frames,
    }
    return bool(ok)


def import_direct(role, cfg, registry, report):
    """Import FBX Mixamo67 direttamente su Remy_Skeleton, senza creare uno scheletro nuovo."""
    source = Path(cfg.get("source", ""))
    if not source.is_absolute():
        source = ROOT / source
    if not source.is_file():
        report["error"] = "source_not_found:" + str(source)
        return None
    remy_bones = load_bones(registry["reference_bones"])
    rig = classify_rig(fbx_strings(source), remy_bones)
    report["source_rig"] = rig
    if rig != "Mixamo67":
        report["error"] = "rig_mismatch: expected Mixamo67 got " + rig
        return None

    skeleton_path = registry["canonical_skeleton"]
    skeleton = EAL.load_asset(skeleton_path)
    if not skeleton:
        report["error"] = "missing_skeleton:" + skeleton_path
        return None

    dest = cfg["asset"]
    folder, name = dest.rsplit("/", 1)
    EAL.make_directory(folder)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(source))
    task.set_editor_property("destination_path", folder)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", False)
    ui.set_editor_property("import_as_skeletal", True)
    ui.set_editor_property("import_animations", True)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_ANIMATION)
    ui.set_editor_property("skeleton", skeleton)
    task.set_editor_property("options", ui)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    report["imported_paths"] = [str(x) for x in task.get_editor_property("imported_object_paths")]
    seq = EAL.load_asset(dest)
    if seq:
        report["imported"] = True
    else:
        report["error"] = "import_failed:" + dest
    return seq


def import_via_ik_retarget(role, cfg, registry, report):
    """External rig: solo UE IK Retargeter (UIKRetargetProcessor via helper C++ editor)."""
    src_path = cfg.get("source", "")
    src = EAL.load_asset(src_path)
    if not src:
        report["error"] = "missing_source_asset:" + src_path
        return None
    rtg_path = registry["rigs"][cfg["rig"]].get("retargeter")
    rtg = EAL.load_asset(rtg_path) if rtg_path else None
    target_mesh = EAL.load_asset(registry["canonical_mesh"])
    src_mesh = EAL.load_asset(cfg.get("source_mesh", "/Game/Mannequin/Character/Mesh/SK_Mannequin"))
    if not rtg or not target_mesh or not src_mesh:
        report["error"] = "missing_retargeter_or_mesh:" + str(rtg_path)
        return None
    dst = cfg["asset"]
    folder, name = dst.rsplit("/", 1)
    EAL.make_directory(folder)
    ok = unreal.HuntixLocomotionAssetBuilder.retarget_external_animation(
        src, src_mesh, rtg, target_mesh, dst, True)
    report["ik_retarget_ok"] = bool(ok)
    if not ok:
        report["error"] = "ik_retarget_failed:" + dst
        return None
    return EAL.load_asset(dst)


def main():
    report = {
        "registry": str(REGISTRY_PATH),
        "check_only": CHECK,
        "roles": {},
    }
    try:
        registry = json.loads(REGISTRY_PATH.read_text())
        remy_bones = load_bones(registry["reference_bones"])
        skel = EAL.load_asset(registry["canonical_skeleton"])
        report["canonical_skeleton"] = str(skel)
        report["reference_bones"] = len(remy_bones)
        for role, cfg in registry["roles"].items():
            if ONLY and role not in ONLY:
                continue
            r = {"asset": cfg.get("asset"), "rig": cfg.get("rig"), "derived_from": cfg.get("derived_from")}
            report["roles"][role] = r
            try:
                if CHECK or cfg.get("derived_from"):
                    seq = EAL.load_asset(cfg["asset"])
                    if not seq:
                        r["error"] = "asset_not_found"
                        continue
                    r["before"] = asset_info(seq, registry.get("root_bone", "Hips"))
                    continue
                rig_cfg = registry["rigs"].get(cfg.get("rig"), {})
                strategy = rig_cfg.get("strategy", "reject")
                r["strategy"] = strategy
                if strategy == "reject":
                    r["error"] = "rig_rejected:" + str(cfg.get("rig"))
                    continue
                seq = EAL.load_asset(cfg["asset"])
                need_import = (not seq) or REIMPORT or (strategy == "ik_retarget" and DO_IMPORT)
                if need_import and DO_IMPORT:
                    if strategy == "direct":
                        seq = import_direct(role, cfg, registry, r)
                    elif strategy == "ik_retarget":
                        seq = import_via_ik_retarget(role, cfg, registry, r)
                if not seq:
                    r.setdefault("error", "asset_not_found_and_no_import")
                    continue
                r["before"] = asset_info(seq, registry.get("root_bone", "Hips"))
                if "source" in cfg and strategy == "direct" and not r.get("imported"):
                    r["source_rig"] = classify_rig(fbx_strings(ROOT / cfg["source"]), remy_bones)
                if strategy != "reject" and (r.get("imported") or cfg.get("force_bake") or FORCE_BAKE):
                    if not bake_in_place(seq, cfg, registry, r):
                        r.setdefault("error", "bake_failed")
                r["after"] = asset_info(seq, registry.get("root_bone", "Hips"))
            except Exception:
                r["error"] = traceback.format_exc()
    except Exception:
        report["fatal"] = traceback.format_exc()
    REPORT_PATH.parent.mkdir(parents=True, exist_ok=True)
    REPORT_PATH.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n")
    unreal.log("[HuntixAnimImport] report -> " + str(REPORT_PATH))
    if os.environ.get("HUNTIX_ANIM_QUIT", "1") == "1":
        try:
            unreal.SystemLibrary.quit_editor()
        except Exception:
            pass


main()
