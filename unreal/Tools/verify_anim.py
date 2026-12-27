#!/usr/bin/env python3
"""Fase 4: verifica automatica della pipeline animazioni Remy.

Controlla che ogni ruolo del registro punti a un asset valido su Remy_Skeleton,
con root motion disattivato e senza drift orizzontale del root bone (in-place).

Uso:
  ./Engine/Binaries/Linux/UnrealEditor-Cmd Huntix.uproject \
    -run=pythonscript -script=unreal/Tools/verify_anim.py -unattended -nop4 -nosplash -nullrhi

Env:
  HUNTIX_ANIM_REGISTRY  percorso registry (default: Content/.../anim_registry.json)
  HUNTIX_ANIM_REPORT    report JSON (default: /tmp/huntix_anim_verify_report.json)
  HUNTIX_ANIM_ONLY      ruoli separati da virgola
  HUNTIX_ANIM_MAX_DRIFT_CM  soglia drift XY in cm (default: 1.5)
"""
import json
import os
import traceback
from pathlib import Path

import unreal

ROOT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())).parent
REGISTRY_PATH = Path(os.environ.get(
    "HUNTIX_ANIM_REGISTRY",
    ROOT / "unreal" / "Content" / "Huntix" / "Characters" / "Remy" / "Animations" / "anim_registry.json",
))
REPORT_PATH = Path(os.environ.get("HUNTIX_ANIM_REPORT", "/tmp/huntix_anim_verify_report.json"))
ONLY = {x.strip() for x in os.environ.get("HUNTIX_ANIM_ONLY", "").split(",") if x.strip()}
MAX_DRIFT = float(os.environ.get("HUNTIX_ANIM_MAX_DRIFT_CM", "1.5"))

AL = unreal.AnimationLibrary
EAL = unreal.EditorAssetLibrary


def s(v):
    if v is None or isinstance(v, (bool, int, float, str)):
        return v
    return str(v)


def vec2_len(x, y):
    return (float(x) ** 2 + float(y) ** 2) ** 0.5


def main():
    report = {"registry": str(REGISTRY_PATH), "ok": True, "roles": {}, "errors": []}
    try:
        reg = json.loads(REGISTRY_PATH.read_text())
        skeleton_path = reg.get("canonical_skeleton")
        root_bone = reg.get("root_bone", "Hips")
        report["canonical_skeleton"] = skeleton_path
        for role, cfg in reg.get("roles", {}).items():
            if ONLY and role not in ONLY:
                continue
            r = {"asset": cfg.get("asset"), "rig": cfg.get("rig"), "derived_from": cfg.get("derived_from")}
            report["roles"][role] = r
            try:
                seq = EAL.load_asset(cfg["asset"])
                if not seq:
                    r["error"] = "asset_not_found"
                    report["errors"].append(f"{role}: asset_not_found")
                    continue
                dm = seq.get_editor_property("data_model_interface")
                n = int(dm.get_number_of_frames())
                fr = dm.get_frame_rate()
                tracks = [str(x) for x in dm.get_bone_track_names()]
                skel = seq.get_skeleton()
                skel_path = str(skel.get_path_name()).split(".")[0] if skel else None
                fps = float(fr.numerator) / float(fr.denominator)
                length = float(seq.get_play_length())
                root_motion = bool(seq.get_editor_property("enable_root_motion"))
                info = {
                    "frames": n,
                    "fps": fps,
                    "length": length,
                    "num_tracks": len(tracks),
                    "skeleton": skel_path,
                    "root_motion": root_motion,
                }
                bone = root_bone if root_bone in tracks else ("pelvis" if "pelvis" in tracks else None)
                info["root_bone"] = bone
                if bone and n > 1:
                    p0 = AL.get_bone_pose_for_frame(seq, bone, 0, False)
                    pl = AL.get_bone_pose_for_frame(seq, bone, n - 1, False)
                    d = pl.translation - p0.translation
                    info["drift_xy_cm"] = [float(d.x), float(d.y)]
                    info["drift_xy_len_cm"] = vec2_len(d.x, d.y)
                    info["drift_z_cm"] = float(d.z)
                r["info"] = info

                problems = []
                if skel_path != skeleton_path:
                    problems.append(f"skeleton_mismatch:{skel_path}")
                if root_motion:
                    problems.append("root_motion_enabled")
                if n < 2:
                    problems.append("too_few_frames")
                if len(tracks) < 10:
                    problems.append(f"too_few_tracks:{len(tracks)}")
                if bone != root_bone and not cfg.get("derived_from"):
                    # derived roles share asset; root bone must still be canonical
                    problems.append(f"unexpected_root_bone:{bone}")
                drift = info.get("drift_xy_len_cm")
                if drift is not None and drift > MAX_DRIFT and not cfg.get("derived_from"):
                    problems.append(f"xy_drift_too_large:{drift:.2f}cm")
                # frame range validity for derived roles
                frange = cfg.get("frame_range")
                if frange:
                    if not (isinstance(frange, list) and len(frange) == 2):
                        problems.append("invalid_frame_range")
                    else:
                        a, b = int(frange[0]), int(frange[1])
                        if a < 0 or b >= n or a >= b:
                            problems.append(f"frame_range_out_of_bounds:{a}-{b} n={n}")
                r["problems"] = problems
                if problems:
                    report["errors"].extend([f"{role}: {p}" for p in problems])
            except Exception:
                r["error"] = traceback.format_exc()
                report["errors"].append(f"{role}: exception")
    except Exception:
        report["fatal"] = traceback.format_exc()
        report["errors"].append("fatal")

    report["ok"] = len(report["errors"]) == 0 and not report.get("fatal")
    REPORT_PATH.parent.mkdir(parents=True, exist_ok=True)
    REPORT_PATH.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n")
    unreal.log(f"[HuntixAnimVerify] ok={report['ok']} errors={len(report['errors'])} report={REPORT_PATH}")
    print("HUNTIX_ANIM_VERIFY " + ("OK" if report["ok"] else "FAIL") + f" errors={len(report['errors'])}")


main()
