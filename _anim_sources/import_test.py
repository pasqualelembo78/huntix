import unreal, json

src = "/mnt/huntix/_anim_sources/motifect_extract/Animations/sit_down_chair.fbx"
dest = "/Game/Animations/_Source/Motifect"
unreal.EditorAssetLibrary.make_directory(dest)
task = unreal.AssetImportTask()
task.set_editor_property("filename", src)
task.set_editor_property("destination_path", dest)
task.set_editor_property("destination_name", "SitDownChair")
task.set_editor_property("automated", True)
task.set_editor_property("replace_existing", True)
task.set_editor_property("save", True)
opts = unreal.FbxImportUI()
opts.set_editor_property("import_mesh", False)
opts.set_editor_property("import_animations", True)
opts.set_editor_property("import_as_skeletal", True)
task.set_editor_property("options", opts)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
out = {"imported": [p.package_name for p in task.get_editor_property("imported_object_paths")]}
out["mesh"] = unreal.EditorAssetLibrary.does_asset_exist(dest + "/SitDownChair")
for p in [dest + "/SitDownChair_Anim", dest + "/SitDownChair_Skeleton"]:
    out[p] = unreal.EditorAssetLibrary.does_asset_exist(p)
with open("/mnt/huntix/_anim_sources/import_test.json", "w") as f:
    json.dump(out, f, indent=2)
print(json.dumps(out))
