import unreal, glob, os

SRC = '/root/giochi/huntix/assets/house-interiors/loafbrr_fbx'
DEST = '/Game/Loafbrr/Meshes'

unreal.log('HUNTIX-LOAFBRR-IMPORT start: ' + SRC)
files = sorted(glob.glob(os.path.join(SRC, '*.fbx')))
unreal.log('HUNTIX-LOAFBRR-IMPORT found %d fbx' % len(files))


def make_task(f):
    name = os.path.splitext(os.path.basename(f))[0]
    t = unreal.AssetImportTask()
    t.set_editor_property('filename', f)
    t.set_editor_property('destination_path', DEST)
    t.set_editor_property('destination_name', name)
    t.set_editor_property('automated', True)
    t.set_editor_property('replace_existing', True)
    t.set_editor_property('save', True)
    opt = unreal.FbxImportUI()
    opt.set_editor_property('import_materials', True)
    opt.set_editor_property('import_textures', False)
    opt.set_editor_property('import_animations', False)
    sm = unreal.FbxStaticMeshImportData()
    sm.set_editor_property('combine_meshes', True)
    sm.set_editor_property('auto_generate_collision', True)
    sm.set_editor_property('generate_lightmap_u_vs', True)
    sm.set_editor_property('import_uniform_scale', 100.0)
    opt.set_editor_property('static_mesh_import_data', sm)
    t.set_editor_property('options', opt)
    return t, name


if unreal.EditorAssetLibrary.does_directory_exist(DEST):
    unreal.EditorAssetLibrary.delete_directory(DEST)
    unreal.log('HUNTIX-LOAFBRR-IMPORT cartella precedente eliminata')

tasks = [make_task(f) for f in files]
tools = unreal.AssetToolsHelpers.get_asset_tools()
ok = 0
for i in range(0, len(tasks), 10):
    chunk = [t for t, _ in tasks[i:i + 10]]
    try:
        tools.import_asset_tasks(chunk)
        ok += len(chunk)
    except Exception as e:
        unreal.log_error('HUNTIX-LOAFBRR-IMPORT batch @%d fail: %s' % (i, e))
unreal.EditorAssetLibrary.save_directory(DEST, only_if_is_dirty=False, recursive=True)
unreal.log('HUNTIX-LOAFBRR-IMPORT imported %d/%d' % (ok, len(tasks)))
for probe in ('Wall_2m', 'Wall_2m_Door_A', 'FloorCeiling_2x2', 'Door_A_Door', 'Stairs_A_2x2'):
    m = unreal.load_asset(DEST + '/' + probe)
    if m:
        box = m.get_bounds().box_extent
        unreal.log('HUNTIX-LOAFBRR-IMPORT bounds %s = (%.1f, %.1f, %.1f) cm'
                   % (probe, box.x * 2, box.y * 2, box.z * 2))
    else:
        unreal.log('HUNTIX-LOAFBRR-IMPORT bounds %s = NON TROVATO' % probe)
print('HUNTIX-LOAFBRR-IMPORT DONE')
