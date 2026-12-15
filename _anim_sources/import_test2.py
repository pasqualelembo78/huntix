import unreal, json, traceback

src = "/mnt/huntix/_anim_sources/motifect_extract/Animations/sit_down_chair.fbx"
dest = "/Game/Animations/_Source/Motifect"
unreal.EditorAssetLibrary.make_directory(dest)
out = {}

def attempt(name, mesh, anim, skel_path=None, dname=None):
    try:
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", src)
        task.set_editor_property("destination_path", dest)
        task.set_editor_property("destination_name", dname or name)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        opts = unreal.FbxImportUI()
        opts.set_editor_property("import_mesh", mesh)
        opts.set_editor_property("import_animations", anim)
        opts.set_editor_property("import_as_skeletal", True)
        if skel_path:
            skel = unreal.EditorAssetLibrary.load_asset(skel_path)
            opts.set_editor_property("skeleton", skel)
        task.set_editor_property("options", opts)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        paths = [p.package_name for p in task.get_editor_property("imported_object_paths")]
        out[name] = paths
    except Exception as e:
        out[name] = "EXC: " + str(e)

attempt("A_mesh_anim", True, True)
attempt("B_anim_only", False, True)
attempt("C_anim_on_remy", False, True, "/Game/Huntix/Characters/Remy/Remy_Skeleton.Remy_Skeleton", "SitDownChairRemy")

out["assets"] = {}
for p in ["/Game/Animations/_Source/Motifect/A_mesh_anim", "/Game/Animations/_Source/Motifect/A_mesh_anim_Skeleton",
          "/Game/Animations/_Source/Motifect/B_anim_only", "/Game/Animations/_Source/Motifect/C_anim_on_remy"]:
    out["assets"][p] = unreal.EditorAssetLibrary.does_asset_exist(p)

with open("/mnt/huntix/_anim_sources/import_test2.json", "w") as f:
    json.dump(out, f, indent=2)
print(json.dumps(out))
