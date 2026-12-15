import unreal, json

out = {}
remy = unreal.load_asset("/Game/Huntix/Characters/Remy/Remy")
out["remy_path"] = remy.get_path_name() if remy else None
if remy:
    skel = remy.get_editor_property("skeleton")
    out["skeleton"] = skel.get_path_name() if skel else None
    if skel:
        try:
            pose = skel.get_reference_pose()
            out["bones"] = list(pose.get_bone_names())
        except Exception as e:
            out["bone_err"] = str(e)
with open("/mnt/huntix/_anim_sources/remy_bones.json", "w") as f:
    json.dump(out, f, indent=2, default=str)
print("WROTE", len(out.get("bones", [])))
