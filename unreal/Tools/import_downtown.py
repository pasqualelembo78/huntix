import unreal, glob, os

SRC = "/root/giochi/huntix/_fab_assets/DowntownCityMegaKit/Exports/FBX (Unreal Engine)"
DEST = "/Game/DowntownKit/Meshes"

unreal.log("HUNTIX-IMPORT start: " + SRC)
files = sorted(glob.glob(os.path.join(SRC, "*.fbx")))
unreal.log("HUNTIX-IMPORT found %d fbx" % len(files))


def make_task(f):
    name = os.path.splitext(os.path.basename(f))[0]
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", f)
    t.set_editor_property("destination_path", DEST)
    t.set_editor_property("destination_name", name)
    t.set_editor_property("automated", True)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("save", True)
    try:
        opt = t.get_editor_property("options")
        opt.set_editor_property("import_materials", False)
        opt.set_editor_property("import_textures", False)
        opt.set_editor_property("import_animations", False)
        sm = opt.get_editor_property("static_mesh_import_data")
        sm.set_editor_property("combine_meshes", True)
        sm.set_editor_property("auto_generate_collision", True)
        sm.set_editor_property("generate_lightmap_u_vs", True)
        opt.set_editor_property("static_mesh_import_data", sm)
        t.set_editor_property("options", opt)
    except Exception as e:
        unreal.log_warning("HUNTIX-IMPORT opt fail %s: %s" % (name, e))
    return t


ok = 0
failed = 0
for i in range(0, len(files), 50):
    batch = files[i:i + 50]
    tasks = [make_task(f) for f in batch]
    try:
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
        ok += len(tasks)
        unreal.log("HUNTIX-IMPORT batch @%d ok (%d)" % (i, len(tasks)))
    except Exception as e:
        failed += len(tasks)
        unreal.log_error("HUNTIX-IMPORT batch @%d fail: %s" % (i, e))

unreal.EditorAssetLibrary.save_directory(DEST, only_if_is_dirty=False, recursive=True)
assets = unreal.EditorAssetLibrary.list_assets(DEST, recursive=True, include_folder=False)
unreal.log("HUNTIX-IMPORT DONE requested=%d failed=%d assets_in_dest=%d" % (ok, failed, len(assets)))
for a in assets[:8]:
    unreal.log("HUNTIX-IMPORT asset: " + str(a))
